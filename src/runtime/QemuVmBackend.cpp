#include "runtime/QemuVmBackend.hpp"

#include "core/Logger.hpp"
#include "process/ProcessRunner.hpp"

#include <atomic>
#include <chrono>
#include <filesystem>
#include <sstream>
#include <thread>

#ifndef _WIN32
#include <unistd.h>
#endif

namespace a2d {
namespace {

namespace fs = std::filesystem;

std::atomic<std::uint64_t> gNextQmpInstance{1};

bool isIsoFile(const std::string& path) {
    const std::string ext = fs::path(path).extension().string();
    return ext == ".iso" || ext == ".ISO";
}

bool isRawImage(const std::string& path) {
    const std::string ext = fs::path(path).extension().string();
    return ext == ".img" || ext == ".raw";
}

std::string resolveQemuBinary(const HostCapabilities& caps, const RuntimeConfig& config) {
    if (!config.qemuExecutable.empty()) {
        return ProcessRunner::findInPath(config.qemuExecutable);
    }
    if (!caps.qemuPath.empty()) {
        return caps.qemuPath;
    }
    return ProcessRunner::findInPath("qemu-system-x86_64");
}

} // namespace

QemuVmBackend::QemuVmBackend(QemuPlatformMode mode) : mode_(mode) {
    process_.setExitCallback([this](int exitCode, bool expected) {
        handleProcessExit(exitCode, expected);
    });
}

QemuVmBackend::~QemuVmBackend() {
    (void)stop();
}

BackendType QemuVmBackend::type() const noexcept {
    return mode_ == QemuPlatformMode::LinuxKvm ? BackendType::LinuxKvm : BackendType::WindowsQemu;
}

const char* QemuVmBackend::name() const noexcept {
    return mode_ == QemuPlatformMode::LinuxKvm ? "Linux KVM (QEMU)" : "Windows WHPX (QEMU)";
}

RuntimeState QemuVmBackend::state() const noexcept {
    return state_.load(std::memory_order_acquire);
}

std::int64_t QemuVmBackend::guestPid() const noexcept {
    return process_.pid();
}

void QemuVmBackend::setUnexpectedExitCallback(UnexpectedExitCallback cb) {
    std::lock_guard<std::mutex> lock(mutex_);
    exitCb_ = std::move(cb);
}

std::string QemuVmBackend::resolveDiskImage(const RuntimeConfig& config) {
    std::error_code ec;
    if (!config.diskImagePath.empty() && fs::exists(config.diskImagePath, ec) &&
        fs::is_regular_file(config.diskImagePath, ec)) {
        return config.diskImagePath;
    }
    if (config.androidImageDir.empty()) {
        return {};
    }
    const fs::path dir(config.androidImageDir);
    for (const char* candidate : {"android.qcow2", "system.qcow2", "android.img", "system.img", "android.iso"}) {
        const fs::path p = dir / candidate;
        if (fs::exists(p, ec) && fs::is_regular_file(p, ec)) {
            return p.string();
        }
    }
    return {};
}

std::string QemuVmBackend::resolveUserdataPath(const RuntimeConfig& config) {
    if (config.dataDir.empty()) {
        return {};
    }
    return (fs::path(config.dataDir) / "userdata.qcow2").string();
}

std::string QemuVmBackend::makeQmpEndpoint(const RuntimeConfig& config, std::uint64_t instanceId) {
#ifdef _WIN32
    (void)config;
    return "a2droid-qmp-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(instanceId);
#else
    const std::string tag = "a2droid-qmp-" + std::to_string(::getpid()) + "-" + std::to_string(instanceId) + ".sock";
    if (!config.dataDir.empty()) {
        const std::string preferred = (fs::path(config.dataDir) / tag).string();
        if (preferred.size() < 96) {
            return preferred;
        }
    }
    return "/tmp/" + tag;
#endif
}

Result<std::string> QemuVmBackend::ensureUserdataImage(const HostCapabilities& caps, const RuntimeConfig& config) {
    const std::string target = resolveUserdataPath(config);
    if (target.empty()) {
        return Result<std::string>::ok({});
    }

    std::error_code ec;
    if (fs::exists(target, ec)) {
        A2D_LOG_INFO("qemu", "Using existing persistent userdata image: " + target);
        return Result<std::string>::ok(target);
    }

    const fs::path parent = fs::path(target).parent_path();
    if (!parent.empty()) {
        fs::create_directories(parent, ec);
        if (ec) {
            return Result<std::string>::err("io_error", "Failed to create data directory: " + ec.message());
        }
    }

    // Reserve at least 512 MiB free on host before creating a sparse qcow2 image.
    const auto sp = fs::space(parent, ec);
    constexpr std::uintmax_t kMinFreeBytes = 512ULL * 1024ULL * 1024ULL;
    if (!ec && sp.available < kMinFreeBytes) {
        return Result<std::string>::err("low_disk", "Insufficient free disk space (<512 MiB) in " + parent.string());
    }

    const std::string qemuImg = !caps.qemuImgPath.empty() ? caps.qemuImgPath : ProcessRunner::findInPath("qemu-img");
    if (qemuImg.empty()) {
        return Result<std::string>::err("missing_qemu_img", "qemu-img not found; cannot create persistent userdata.qcow2");
    }

    const std::string sizeArg = std::to_string(config.storageGiB) + "G";
    auto res = ProcessRunner::run(qemuImg, {"create", "-f", "qcow2", target, sizeArg}, std::chrono::seconds(10));
    if (!res || res.value().timedOut || res.value().exitCode != 0) {
        std::string msg = res ? res.value().stderrData : res.error().message;
        return Result<std::string>::err("qemu_img_failed", "Failed to create userdata.qcow2: " + msg);
    }

    A2D_LOG_INFO("qemu", "Created sparse persistent userdata image (" + sizeArg + "): " + target);
    return Result<std::string>::ok(target);
}

PreflightReport QemuVmBackend::preflight(const HostCapabilities& caps, const RuntimeConfig& config) const {
    PreflightReport report;
    auto add = [&](std::string id, std::string label, CapabilityStatus st, std::string detail) {
        report.checks.push_back({std::move(id), std::move(label), st, std::move(detail)});
    };

#ifdef _WIN32
    if (mode_ == QemuPlatformMode::LinuxKvm) {
        report.ready = false;
        report.summary = "Linux KVM backend is not available on Windows.";
        add("platform", "Linux Host", CapabilityStatus::NotApplicable, report.summary);
        return report;
    }
    const bool hwAccel = caps.hasWhpx;
    add("accel", "Hardware Acceleration (WHPX)",
        hwAccel ? CapabilityStatus::Supported
                : (config.allowSoftwareFallback ? CapabilityStatus::Degraded : CapabilityStatus::Missing),
        hwAccel ? "WHPX hypervisor present"
                : (config.allowSoftwareFallback ? "WHPX unavailable; software TCG explicitly enabled"
                                                : "WHPX unavailable; refusing silent TCG fallback"));
#else
    if (mode_ == QemuPlatformMode::WindowsWhpx) {
        report.ready = false;
        report.summary = "Windows WHPX backend is inactive on Linux; use Linux KVM (QEMU).";
        add("platform", "Windows Host", CapabilityStatus::NotApplicable, report.summary);
        return report;
    }
    const bool hwAccel = caps.hasKvm;
    add("accel", "Hardware Acceleration (KVM)",
        hwAccel ? CapabilityStatus::Supported
                : (config.allowSoftwareFallback ? CapabilityStatus::Degraded : CapabilityStatus::Missing),
        hwAccel ? "/dev/kvm accessible"
                : (config.allowSoftwareFallback ? "/dev/kvm unavailable; software TCG explicitly enabled"
                                                : "/dev/kvm unavailable; refusing silent TCG fallback"));
#endif

    const std::string qemuBin = resolveQemuBinary(caps, config);
    add("qemu", "QEMU Executable",
        !qemuBin.empty() ? CapabilityStatus::Supported : CapabilityStatus::Missing,
        !qemuBin.empty() ? qemuBin : "qemu-system-x86_64 not found in PATH");

    const std::string disk = resolveDiskImage(config);
    add("image", "Android Guest Disk Image",
        !disk.empty() ? CapabilityStatus::Supported : CapabilityStatus::Missing,
        !disk.empty() ? disk : "Configure disk image path or androidImageDir with android.qcow2/android.img/android.iso");

    std::error_code ec;
    const std::string qemuImg = !caps.qemuImgPath.empty() ? caps.qemuImgPath : ProcessRunner::findInPath("qemu-img");
    const std::string userdata = resolveUserdataPath(config);
    const bool userdataExists = !userdata.empty() && fs::exists(userdata, ec);
    add("storage", "Persistent Storage (userdata.qcow2)",
        (userdataExists || !qemuImg.empty()) ? CapabilityStatus::Supported : CapabilityStatus::Degraded,
        userdataExists ? ("Existing: " + userdata)
                       : (!qemuImg.empty() ? ("Will create sparse " + std::to_string(config.storageGiB) + "G qcow2 on first start")
                                           : "qemu-img missing; persistent userdata creation unavailable"));

    add("graphics", "GPU / Display",
        (config.headless || caps.hasRenderNode) ? CapabilityStatus::Supported : CapabilityStatus::Degraded,
        config.headless ? "Headless mode (-display none)"
                        : (caps.hasRenderNode ? "DRI render node present (virtio-vga-gl / GTK GL)"
                                              : "No render node; GTK software display fallback"));

    std::vector<std::string> blockers;
    for (const auto& c : report.checks) {
        if (c.status == CapabilityStatus::Missing || c.status == CapabilityStatus::NotApplicable) {
            blockers.push_back(c.name);
        }
    }

    report.ready = blockers.empty();
    if (report.ready) {
        report.summary = std::string(name()) + " prerequisites satisfied.";
    } else {
        std::ostringstream oss;
        oss << "Blocked (" << blockers.size() << "): ";
        for (std::size_t i = 0; i < blockers.size(); ++i) {
            if (i > 0) oss << ", ";
            oss << blockers[i];
        }
        report.summary = oss.str();
    }
    return report;
}

Result<std::vector<std::string>> QemuVmBackend::buildCommandLine(
    const HostCapabilities& caps,
    const RuntimeConfig& config,
    const std::string& diskImagePath,
    const std::string& userdataImagePath,
    const std::string& qmpEndpoint
) const {
    if (diskImagePath.empty()) {
        return Result<std::vector<std::string>>::err("missing_disk", "Guest disk image path is empty.");
    }

    std::string accel;
    if (mode_ == QemuPlatformMode::WindowsWhpx && caps.hasWhpx) {
        accel = "whpx";
    } else if (mode_ == QemuPlatformMode::LinuxKvm && caps.hasKvm) {
        accel = "kvm";
    } else if (config.allowSoftwareFallback) {
        accel = "tcg";
    } else {
        return Result<std::vector<std::string>>::err(
            "no_hw_accel",
            "Hardware virtualization (KVM/WHPX) unavailable. Refusing silent slow TCG fallback."
        );
    }

    std::vector<std::string> args;
    args.push_back("-machine");
    args.push_back("q35");
    args.push_back("-accel");
    args.push_back(accel);
    args.push_back("-cpu");
    args.push_back(accel == "tcg" ? "max" : "host");
    args.push_back("-smp");
    args.push_back(std::to_string(config.cpuCores));
    args.push_back("-m");
    args.push_back(std::to_string(config.ramMiB));

    const bool useGl = !config.headless &&
                       config.graphics != GraphicsMode::Software &&
                       (mode_ == QemuPlatformMode::WindowsWhpx || caps.hasRenderNode);

    args.push_back("-device");
    args.push_back(useGl ? "virtio-vga-gl" : "virtio-vga");
    args.push_back("-display");
    if (config.headless) {
        args.push_back("none");
    } else if (useGl) {
        args.push_back("gtk,gl=on");
    } else {
        args.push_back("gtk");
    }

    args.push_back("-device");
    args.push_back("virtio-tablet-pci");
    args.push_back("-device");
    args.push_back("virtio-keyboard-pci");

    if (isIsoFile(diskImagePath)) {
        args.push_back("-cdrom");
        args.push_back(diskImagePath);
        args.push_back("-boot");
        args.push_back("d");
    } else {
        const std::string fmt = isRawImage(diskImagePath) ? "raw" : "qcow2";
        args.push_back("-drive");
        args.push_back("file=" + diskImagePath + ",if=virtio,format=" + fmt);
    }

    if (!userdataImagePath.empty() && userdataImagePath != diskImagePath) {
        args.push_back("-drive");
        args.push_back("file=" + userdataImagePath + ",if=virtio,format=qcow2");
    }

    if (config.enableAdb) {
        args.push_back("-netdev");
        args.push_back("user,id=net0,hostfwd=tcp:127.0.0.1:" + std::to_string(config.adbPort) + "-:5555");
        args.push_back("-device");
        args.push_back("virtio-net-pci,netdev=net0");
    }

    if (!qmpEndpoint.empty()) {
        args.push_back("-qmp");
#ifdef _WIN32
        args.push_back("pipe:" + qmpEndpoint + ",server=on,wait=off");
#else
        args.push_back("unix:" + qmpEndpoint + ",server=on,wait=off");
#endif
    }

    return Result<std::vector<std::string>>::ok(std::move(args));
}

void QemuVmBackend::cleanupQmpSocket() noexcept {
    qmp_.disconnect();
    std::string ep;
    bool isUnix = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        ep = qmpEndpoint_;
        isUnix = qmpIsUnixSocket_;
        qmpEndpoint_.clear();
        qmpIsUnixSocket_ = false;
    }
    if (isUnix && !ep.empty()) {
        std::error_code ec;
        fs::remove(ep, ec);
    }
}

Result<void> QemuVmBackend::start(const HostCapabilities& caps, const RuntimeConfig& config) {
    if (process_.isRunning()) {
        return Result<void>::err("already_running", "QEMU VM is already running.");
    }

    const PreflightReport pf = preflight(caps, config);
    if (!pf.ready) {
        state_.store(RuntimeState::Error, std::memory_order_release);
        return Result<void>::err("preflight_failed", pf.summary);
    }

    const std::string qemuBin = resolveQemuBinary(caps, config);
    const std::string diskPath = resolveDiskImage(config);

    std::string userdataPath;
    if (!isIsoFile(diskPath) && !config.dataDir.empty()) {
        auto ud = ensureUserdataImage(caps, config);
        if (!ud) {
            state_.store(RuntimeState::Error, std::memory_order_release);
            return Result<void>::err(ud.error());
        }
        userdataPath = std::move(ud.value());
    }

    const std::uint64_t instanceId = gNextQmpInstance.fetch_add(1, std::memory_order_relaxed);
    const std::string endpoint = makeQmpEndpoint(config, instanceId);
#ifdef _WIN32
    const std::string clientEndpoint = "\\\\.\\pipe\\" + endpoint;
    const bool isUnix = false;
#else
    const std::string clientEndpoint = endpoint;
    const bool isUnix = true;
    {
        std::error_code ec;
        fs::remove(endpoint, ec);
    }
#endif

    auto argsRes = buildCommandLine(caps, config, diskPath, userdataPath, endpoint);
    if (!argsRes) {
        state_.store(RuntimeState::Error, std::memory_order_release);
        return Result<void>::err(argsRes.error());
    }

    {
        std::lock_guard<std::mutex> lock(mutex_);
        lastCaps_ = caps;
        lastConfig_ = config;
        qmpEndpoint_ = endpoint;
        qmpIsUnixSocket_ = isUnix;
    }
    stopping_.store(false, std::memory_order_release);
    state_.store(RuntimeState::Starting, std::memory_order_release);

    ManagedProcessOptions opts;
    opts.executable = qemuBin;
    opts.args = std::move(argsRes.value());
    opts.logComponent = "qemu";

    auto startRes = process_.start(opts);
    if (!startRes) {
        cleanupQmpSocket();
        state_.store(RuntimeState::Error, std::memory_order_release);
        return startRes;
    }

    // Wait for QMP handshake to confirm QEMU actually initialized the VM.
    auto qmpRes = qmp_.connect(clientEndpoint, std::chrono::seconds(6));
    if (!qmpRes) {
        const std::string detail = process_.recentStderr();
        stopping_.store(true, std::memory_order_release);
        (void)process_.stop(std::chrono::seconds(2));
        cleanupQmpSocket();
        state_.store(RuntimeState::Error, std::memory_order_release);
        return Result<void>::err(
            "qmp_connect_failed",
            "QEMU started but QMP handshake failed: " + qmpRes.error().message +
            (detail.empty() ? "" : " | stderr: " + detail)
        );
    }

    auto statusRes = qmp_.queryStatus();
    if (!statusRes) {
        stopping_.store(true, std::memory_order_release);
        (void)qmp_.quit();
        (void)process_.stop(std::chrono::seconds(2));
        cleanupQmpSocket();
        state_.store(RuntimeState::Error, std::memory_order_release);
        return Result<void>::err("qmp_status_failed", "QMP query-status failed: " + statusRes.error().message);
    }

    A2D_LOG_INFO("qemu", std::string(name()) + " QMP ready (status=" + statusRes.value().state +
                 ", running=" + (statusRes.value().running ? "true" : "false") + ")");
    crashCount_.store(0, std::memory_order_release);
    state_.store(RuntimeState::Running, std::memory_order_release);
    return Result<void>::ok();
}

Result<void> QemuVmBackend::stop() {
    stopping_.store(true, std::memory_order_release);
    if (!process_.isRunning()) {
        cleanupQmpSocket();
        state_.store(RuntimeState::Stopped, std::memory_order_release);
        return Result<void>::ok();
    }

    state_.store(RuntimeState::Stopping, std::memory_order_release);

    if (qmp_.isConnected()) {
        (void)qmp_.systemPowerdown();
        const auto powerDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
        while (process_.isRunning() && std::chrono::steady_clock::now() < powerDeadline) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        if (process_.isRunning()) {
            (void)qmp_.quit();
            const auto quitDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
            while (process_.isRunning() && std::chrono::steady_clock::now() < quitDeadline) {
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
            }
        }
    }

    auto res = process_.stop(std::chrono::seconds(3));
    cleanupQmpSocket();
    state_.store(RuntimeState::Stopped, std::memory_order_release);
    return res;
}

Result<void> QemuVmBackend::restart(const HostCapabilities& caps, const RuntimeConfig& config) {
    (void)stop();
    return start(caps, config);
}

Result<QmpStatus> QemuVmBackend::queryVmStatus() {
    if (!qmp_.isConnected()) {
        return Result<QmpStatus>::err("not_connected", "QMP is not connected.");
    }
    return qmp_.queryStatus();
}

Result<void> QemuVmBackend::resetVm() {
    if (!qmp_.isConnected()) {
        return Result<void>::err("not_connected", "QMP is not connected.");
    }
    return qmp_.systemReset();
}

void QemuVmBackend::handleProcessExit(int exitCode, bool expected) {
    const bool intentionallyStopping = expected || stopping_.load(std::memory_order_acquire);
    if (intentionallyStopping) {
        return;
    }

    cleanupQmpSocket();
    state_.store(RuntimeState::Error, std::memory_order_release);

    std::uint32_t maxRestarts = 0;
    UnexpectedExitCallback cb;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        maxRestarts = lastConfig_.maxCrashRestarts;
        cb = exitCb_;
    }

    const std::uint32_t attempt = crashCount_.load(std::memory_order_acquire);
    const std::string detail = "QEMU exited unexpectedly (code=" + std::to_string(exitCode) +
                               ", crash_count=" + std::to_string(attempt + 1) + "/" +
                               std::to_string(maxRestarts) + ")";
    A2D_LOG_ERROR("qemu", detail);

    if (cb) {
        cb(exitCode, detail);
    }
}

} // namespace a2d
