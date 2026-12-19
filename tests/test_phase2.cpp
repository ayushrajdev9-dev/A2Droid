#include "core/Config.hpp"
#include "core/DeviceProfile.hpp"
#include "monitoring/ResourceMonitor.hpp"
#include "platform/CapabilityDetector.hpp"
#include "process/ManagedProcess.hpp"
#include "process/ProcessRunner.hpp"
#include "runtime/QmpClient.hpp"
#include "runtime/RuntimeManager.hpp"
#include "runtime/linux/LinuxContainerBackend.hpp"
#include "runtime/linux/LinuxKvmBackend.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <thread>
#include <unistd.h>

namespace fs = std::filesystem;

TEST(ManagedProcessTest, GracefulStopAndCrashCallback) {
    a2d::ManagedProcess proc;
    std::atomic<bool> exitFired{false};
    std::atomic<bool> wasExpected{true};

    proc.setExitCallback([&](int, bool expected) {
        wasExpected.store(expected);
        exitFired.store(true);
    });

    a2d::ManagedProcessOptions opts;
    opts.executable = "sleep";
    opts.args = {"10"};
    opts.logComponent = "test";
    ASSERT_TRUE(proc.start(opts).hasValue());
    EXPECT_TRUE(proc.isRunning());
    const auto pid = proc.pid();
    EXPECT_GT(pid, 0);

    // Trigger unexpected crash via SIGKILL
    ASSERT_EQ(::kill(static_cast<pid_t>(pid), SIGKILL), 0);
    for (int i = 0; i < 40 && !exitFired.load(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(25));
    }
    EXPECT_TRUE(exitFired.load());
    EXPECT_FALSE(wasExpected.load());
    EXPECT_FALSE(proc.isRunning());
}

TEST(QmpClientTest, UnixSocketHandshakeAndCommands) {
    const std::string sockPath = "/tmp/a2droid-qmp-test-" + std::to_string(::getpid()) + ".sock";
    std::error_code ec;
    fs::remove(sockPath, ec);

    int server = ::socket(AF_UNIX, SOCK_STREAM, 0);
    ASSERT_GE(server, 0);
    struct sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    std::strncpy(addr.sun_path, sockPath.c_str(), sizeof(addr.sun_path) - 1);
    ASSERT_EQ(::bind(server, reinterpret_cast<struct sockaddr*>(&addr), sizeof(addr)), 0);
    ASSERT_EQ(::listen(server, 1), 0);

    std::atomic<bool> sawQuit{false};
    std::thread srv([&]() {
        const int client = ::accept(server, nullptr, nullptr);
        if (client < 0) return;
        const char* greeting = "{\"QMP\":{\"version\":{\"qemu\":{\"micro\":1,\"minor\":1,\"major\":11}},\"capabilities\":[]}}\r\n";
        (void)::write(client, greeting, std::strlen(greeting));

        char buf[1024];
        std::string acc;
        for (;;) {
            const ssize_t n = ::read(client, buf, sizeof(buf));
            if (n <= 0) break;
            acc.append(buf, static_cast<std::size_t>(n));
            auto nl = acc.find('\n');
            while (nl != std::string::npos) {
                std::string cmd = acc.substr(0, nl);
                acc.erase(0, nl + 1);
                if (cmd.find("qmp_capabilities") != std::string::npos) {
                    const char* ok = "{\"return\":{}}\r\n";
                    (void)::write(client, ok, std::strlen(ok));
                } else if (cmd.find("query-status") != std::string::npos) {
                    const char* st = "{\"event\":\"RESUME\"}\r\n{\"return\":{\"running\":true,\"status\":\"running\"}}\r\n";
                    (void)::write(client, st, std::strlen(st));
                } else if (cmd.find("system_powerdown") != std::string::npos) {
                    const char* ok = "{\"return\":{}}\r\n";
                    (void)::write(client, ok, std::strlen(ok));
                } else if (cmd.find("quit") != std::string::npos) {
                    sawQuit.store(true);
                    const char* ok = "{\"return\":{}}\r\n";
                    (void)::write(client, ok, std::strlen(ok));
                    ::close(client);
                    return;
                }
                nl = acc.find('\n');
            }
        }
        ::close(client);
    });

    a2d::QmpClient qmp;
    ASSERT_TRUE(qmp.connect(sockPath, std::chrono::seconds(2)).hasValue());
    auto st = qmp.queryStatus();
    ASSERT_TRUE(st.hasValue());
    EXPECT_TRUE(st.value().running);
    EXPECT_EQ(st.value().state, "running");
    EXPECT_TRUE(qmp.systemPowerdown().hasValue());
    EXPECT_TRUE(qmp.quit().hasValue());
    qmp.disconnect();

    srv.join();
    ::close(server);
    fs::remove(sockPath, ec);
    EXPECT_TRUE(sawQuit.load());
}

TEST(DeviceStoreTest, TemplatesAndAtomicRoundTrip) {
    const auto templates = a2d::DeviceStore::builtinTemplates();
    ASSERT_GE(templates.size(), 5U);

    const fs::path tmpFile = fs::temp_directory_path() / "a2droid_devices_test.ini";
    std::error_code ec;
    fs::remove(tmpFile, ec);

    auto p1 = a2d::DeviceStore::createFromTemplate(templates[0], "Pixel QA", "/tmp/a2d-data");
    auto p2 = a2d::DeviceStore::createFromTemplate(templates[4], "Tablet QA", "/tmp/a2d-data");
    EXPECT_NE(p1.id, p2.id);
    EXPECT_NE(p1.runtime.dataDir, p2.runtime.dataDir);

    std::vector<a2d::DeviceProfile> list{p1, p2};
    ASSERT_TRUE(a2d::DeviceStore::save(tmpFile.string(), list).hasValue());
    auto loaded = a2d::DeviceStore::load(tmpFile.string());
    ASSERT_TRUE(loaded.hasValue());
    ASSERT_EQ(loaded.value().size(), 2U);
    EXPECT_EQ(loaded.value()[0].name, "Pixel QA");
    EXPECT_EQ(loaded.value()[1].name, "Tablet QA");
    EXPECT_EQ(loaded.value()[0].runtime.storageGiB, p1.runtime.storageGiB);

    fs::remove(tmpFile, ec);
}

TEST(LinuxKvmBackendTest, NeverOverwritesExistingUserdata) {
    const fs::path dir = fs::temp_directory_path() / ("a2droid-ud-" + std::to_string(::getpid()));
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir, ec);

    const fs::path ud = dir / "userdata.qcow2";
    {
        std::ofstream out(ud, std::ios::binary | std::ios::trunc);
        out << "SENTINEL_USER_DATA";
    }

    auto caps = a2d::CapabilityDetector::detect();
    auto cfg = a2d::ConfigStore::defaultConfig();
    cfg.dataDir = dir.string();
    cfg.storageGiB = 4;

    auto res = a2d::QemuVmBackend::ensureUserdataImage(caps, cfg);
    ASSERT_TRUE(res.hasValue());
    EXPECT_EQ(res.value(), ud.string());

    std::ifstream in(ud, std::ios::binary);
    std::string content;
    std::getline(in, content);
    EXPECT_EQ(content, "SENTINEL_USER_DATA");

    fs::remove_all(dir, ec);
}

TEST(LinuxKvmBackendTest, RealQemuKvmQmpLifecycle) {
    const auto caps = a2d::CapabilityDetector::detect();
    if (!caps.hasKvm || caps.qemuPath.empty() || caps.qemuImgPath.empty()) {
        GTEST_SKIP() << "Host lacks /dev/kvm, qemu-system-x86_64, or qemu-img.";
    }

    const fs::path baseTmp = fs::current_path() / "a2d-tmp";
    const fs::path dir = baseTmp / ("kvm-it-" + std::to_string(::getpid()));
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir, ec);

    const fs::path disk = dir / "empty-test.qcow2";
    auto imgRes = a2d::ProcessRunner::run(caps.qemuImgPath, {"create", "-f", "qcow2", disk.string(), "64M"});
    ASSERT_TRUE(imgRes.hasValue());
    ASSERT_EQ(imgRes.value().exitCode, 0);

    auto cfg = a2d::ConfigStore::defaultConfig();
    cfg.backend = a2d::BackendType::LinuxKvm;
    cfg.diskImagePath = disk.string();
    cfg.dataDir = dir.string();
    cfg.ramMiB = 512;
    cfg.cpuCores = 1;
    cfg.storageGiB = 2;
    cfg.headless = true;
    cfg.enableAdb = false;
    cfg.graphics = a2d::GraphicsMode::Software;

    a2d::LinuxKvmBackend backend;
    auto pf = backend.preflight(caps, cfg);
    ASSERT_TRUE(pf.ready) << pf.summary;

    // Lifecycle check ONLY (empty disk — does NOT boot Android).
    auto startRes = backend.start(caps, cfg);
    ASSERT_TRUE(startRes.hasValue()) << startRes.error().message;
    EXPECT_EQ(backend.state(), a2d::RuntimeState::Running);
    EXPECT_GT(backend.guestPid(), 0);

    auto vmStatus = backend.queryVmStatus();
    ASSERT_TRUE(vmStatus.hasValue()) << vmStatus.error().message;
    EXPECT_FALSE(vmStatus.value().state.empty());

    a2d::ResourceMonitor mon;
    const auto snap = mon.sample(backend.guestPid());
    EXPECT_TRUE(snap.guestRunning);
    EXPECT_GT(snap.guestRssKiB, 0U);

    EXPECT_TRUE(backend.stop().hasValue());
    EXPECT_EQ(backend.state(), a2d::RuntimeState::Stopped);
    EXPECT_EQ(backend.guestPid(), 0);

    // Ensure no stale QMP sockets left behind.
    for (const auto& entry : fs::directory_iterator(dir, ec)) {
        EXPECT_NE(entry.path().extension(), ".sock");
    }

    fs::remove_all(baseTmp, ec);
}

TEST(LinuxContainerBackendTest, GeneratesLxcConfigWithLimits) {
    auto cfg = a2d::ConfigStore::defaultConfig();
    cfg.ramMiB = 2048;
    cfg.cpuCores = 2;
    const std::string text = a2d::LinuxContainerBackend::generateLxcConfig(cfg, "/tmp/croot", "/run/user/1000/wayland-1");
    EXPECT_NE(text.find("lxc.cgroup2.memory.max = 2147483648"), std::string::npos);
    EXPECT_NE(text.find("lxc.cgroup2.cpu.max = 200000 100000"), std::string::npos);
    EXPECT_NE(text.find("wayland-1"), std::string::npos);
}

TEST(RuntimeManagerPhase2Test, AutoSelectsKvmWhenContainerUnavailable) {
    a2d::HostCapabilities caps;
    caps.containerReady = false;
    caps.vmReady = true;
    caps.hasKvm = true;

    a2d::RuntimeManager mgr;
    mgr.setCapabilities(caps);
    EXPECT_EQ(mgr.resolveBackend(a2d::BackendType::Auto), a2d::BackendType::LinuxKvm);
}
