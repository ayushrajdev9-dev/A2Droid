#include "runtime/windows/WindowsQemuBackend.hpp"

#include <filesystem>
#include <sstream>

namespace a2d {

PreflightReport WindowsQemuBackend::preflight(const HostCapabilities& caps, const RuntimeConfig& config) const {
    PreflightReport report;
    namespace fs = std::filesystem;
    std::error_code ec;

    auto add = [&](std::string id, std::string name, CapabilityStatus st, std::string detail) {
        report.checks.push_back({std::move(id), std::move(name), st, std::move(detail)});
    };

#ifdef _WIN32
    const bool hwAccel = caps.hasWhpx;
    add("accel", "Hardware Acceleration (WHPX)",
        hwAccel ? CapabilityStatus::Supported : (config.allowSoftwareFallback ? CapabilityStatus::Degraded : CapabilityStatus::Missing),
        hwAccel ? "WHPX hypervisor present"
                : (config.allowSoftwareFallback ? "WHPX unavailable; software TCG explicitly allowed"
                                                : "WHPX unavailable; refusing silent software emulation fallback"));
#else
    const bool hwAccel = caps.hasKvm;
    add("accel", "Hardware Acceleration (WHPX/KVM)",
        CapabilityStatus::NotApplicable,
        hwAccel ? "Host is Linux (/dev/kvm detected; Windows WHPX backend inactive)"
                : "Host is Linux (Windows WHPX backend inactive)");
#endif

    const std::string qemuBin = !config.qemuExecutable.empty() ? config.qemuExecutable : caps.qemuPath;
    const bool qemuOk = !qemuBin.empty() && fs::exists(qemuBin, ec);
    add("qemu", "QEMU Executable",
        qemuOk ? CapabilityStatus::Supported : CapabilityStatus::Missing,
        qemuOk ? qemuBin : "qemu-system-x86_64 not found");

    bool diskOk = false;
    std::string diskDetail = "No Android guest disk image configured";
    if (!config.androidImageDir.empty()) {
        const fs::path dir(config.androidImageDir);
        if (fs::exists(dir / "android.qcow2", ec) || fs::exists(dir / "android.img", ec)) {
            diskOk = true;
            diskDetail = "Guest disk image found in " + config.androidImageDir;
        } else {
            diskDetail = "Missing android.qcow2 or android.img in " + config.androidImageDir;
        }
    }
    add("image", "Android Guest Disk Image",
        diskOk ? CapabilityStatus::Supported : CapabilityStatus::Missing,
        diskDetail);

    std::vector<std::string> blockers;
    for (const auto& c : report.checks) {
        if (c.status == CapabilityStatus::Missing || c.status == CapabilityStatus::NotApplicable) {
            blockers.push_back(c.name);
        }
    }
    report.ready = blockers.empty();
    if (report.ready) {
        report.summary = "All QEMU + WHPX prerequisites satisfied.";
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

Result<std::vector<std::string>> WindowsQemuBackend::buildCommandLine(
    const HostCapabilities& caps,
    const RuntimeConfig& config,
    const std::string& diskImagePath
) const {
    if (diskImagePath.empty()) {
        return Result<std::vector<std::string>>::err("missing_disk", "Guest disk image path is empty.");
    }

    std::string accel;
    if (caps.hasWhpx) {
        accel = "whpx";
    } else if (caps.hasKvm) {
        accel = "kvm";
    } else if (config.allowSoftwareFallback) {
        accel = "tcg";
    } else {
        return Result<std::vector<std::string>>::err(
            "no_hw_accel",
            "Hardware virtualization (WHPX/KVM) unavailable. Refusing silent slow TCG fallback."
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

    args.push_back("-device");
    args.push_back(config.graphics == GraphicsMode::Software ? "virtio-vga" : "virtio-vga-gl");
    args.push_back("-device");
    args.push_back("virtio-tablet-pci");
    args.push_back("-device");
    args.push_back("virtio-keyboard-pci");

    args.push_back("-drive");
    args.push_back("file=" + diskImagePath + ",if=virtio,format=qcow2");

    if (config.enableAdb) {
        args.push_back("-netdev");
        args.push_back("user,id=net0,hostfwd=tcp:127.0.0.1:" + std::to_string(config.adbPort) + "-:5555");
        args.push_back("-device");
        args.push_back("virtio-net-pci,netdev=net0");
    }

    return Result<std::vector<std::string>>::ok(std::move(args));
}

Result<void> WindowsQemuBackend::start(const HostCapabilities& caps, const RuntimeConfig& config) {
    const PreflightReport pf = preflight(caps, config);
    if (!pf.ready) {
        state_.store(RuntimeState::Error, std::memory_order_relaxed);
        return Result<void>::err("preflight_failed", pf.summary);
    }

    state_.store(RuntimeState::Stopped, std::memory_order_relaxed);
    return Result<void>::err(
        "not_implemented",
        "QEMU VM lifecycle (QMP + process supervision) is scheduled for Phase 2."
    );
}

Result<void> WindowsQemuBackend::stop() {
    state_.store(RuntimeState::Stopped, std::memory_order_relaxed);
    return Result<void>::ok();
}

Result<void> WindowsQemuBackend::restart(const HostCapabilities& caps, const RuntimeConfig& config) {
    (void)stop();
    return start(caps, config);
}

} // namespace a2d
