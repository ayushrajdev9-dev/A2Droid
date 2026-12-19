#include "core/Config.hpp"
#include "runtime/RuntimeManager.hpp"
#include "runtime/windows/WindowsQemuBackend.hpp"

#include <algorithm>
#include <gtest/gtest.h>

TEST(RuntimeManagerTest, LinuxContainerHonestPreflightFailure) {
    a2d::HostCapabilities caps;
    caps.logicalCores = 4;
    caps.totalRamMiB = 8192;
    caps.hasBinderDevices = false;
    caps.hasBinderFsMounted = false;
    caps.hasBinderFsSupport = true;
    caps.hasUserNamespaces = true;
    caps.hasCgroupsV2 = true;
    caps.hasWayland = true;

    auto cfg = a2d::ConfigStore::defaultConfig();
    cfg.backend = a2d::BackendType::LinuxContainer;

    a2d::RuntimeManager mgr;
    mgr.setCapabilities(caps);
    auto res = mgr.start(cfg);
    ASSERT_FALSE(res.hasValue());
    EXPECT_EQ(res.error().code, "preflight_failed");
    EXPECT_EQ(mgr.status().state, a2d::RuntimeState::Error);
}

TEST(WindowsQemuBackendTest, RefusesSilentSoftwareFallback) {
    a2d::WindowsQemuBackend backend;
    a2d::HostCapabilities caps;
    caps.hasWhpx = false;
    caps.hasKvm = false;

    auto cfg = a2d::ConfigStore::defaultConfig();
    cfg.allowSoftwareFallback = false;

    auto denied = backend.buildCommandLine(caps, cfg, "/tmp/android.qcow2");
    ASSERT_FALSE(denied.hasValue());
    EXPECT_EQ(denied.error().code, "no_hw_accel");

    cfg.allowSoftwareFallback = true;
    auto allowed = backend.buildCommandLine(caps, cfg, "/tmp/android.qcow2");
    ASSERT_TRUE(allowed.hasValue());
    EXPECT_NE(std::find(allowed.value().begin(), allowed.value().end(), "tcg"), allowed.value().end());
}

TEST(WindowsQemuBackendTest, UsesWhpxWhenAvailable) {
    a2d::WindowsQemuBackend backend;
    a2d::HostCapabilities caps;
    caps.hasWhpx = true;

    auto cfg = a2d::ConfigStore::defaultConfig();
    cfg.ramMiB = 2048;
    cfg.cpuCores = 2;
    cfg.adbPort = 5555;

    auto cmd = backend.buildCommandLine(caps, cfg, "C:\\android.qcow2");
    ASSERT_TRUE(cmd.hasValue());
    const auto& args = cmd.value();
    EXPECT_NE(std::find(args.begin(), args.end(), "whpx"), args.end());
    EXPECT_NE(std::find(args.begin(), args.end(), "virtio-vga-gl"), args.end());
    EXPECT_NE(std::find(args.begin(), args.end(), "user,id=net0,hostfwd=tcp:127.0.0.1:5555-:5555"), args.end());
}
