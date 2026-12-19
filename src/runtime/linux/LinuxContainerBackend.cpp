#include "runtime/linux/LinuxContainerBackend.hpp"

#include <filesystem>
#include <sstream>

namespace a2d {

PreflightReport LinuxContainerBackend::preflight(const HostCapabilities& caps, const RuntimeConfig& config) const {
    PreflightReport report;
    namespace fs = std::filesystem;
    std::error_code ec;

#ifdef _WIN32
    report.ready = false;
    report.summary = "Linux container backend is not available on Windows.";
    report.checks.push_back({"platform", "Linux Host", CapabilityStatus::NotApplicable, report.summary});
    return report;
#else
    auto add = [&](std::string id, std::string name, CapabilityStatus st, std::string detail) {
        report.checks.push_back({std::move(id), std::move(name), st, std::move(detail)});
    };

    const bool binderOk = caps.hasBinderDevices || caps.hasBinderFsMounted;
    add("binder", "Binder IPC Devices",
        binderOk ? CapabilityStatus::Supported : (caps.hasBinderFsSupport ? CapabilityStatus::Degraded : CapabilityStatus::Missing),
        binderOk ? "Binder nodes present"
                 : (caps.hasBinderFsSupport ? "Kernel supports binderfs, but not mounted (requires privileged mount)"
                                            : "Binder IPC missing in kernel"));

    add("userns", "User Namespaces",
        caps.hasUserNamespaces ? CapabilityStatus::Supported : CapabilityStatus::Missing,
        caps.hasUserNamespaces ? "Available" : "Disabled");

    add("cgroups", "Cgroups v2",
        caps.hasCgroupsV2 ? CapabilityStatus::Supported : CapabilityStatus::Missing,
        caps.hasCgroupsV2 ? "Unified hierarchy mounted" : "Missing cgroup v2");

    add("wayland", "Wayland Compositor",
        caps.hasWayland ? CapabilityStatus::Supported : CapabilityStatus::Missing,
        caps.hasWayland ? "WAYLAND_DISPLAY detected" : "Requires active Wayland session");

    const bool toolsOk = !caps.lxcStartPath.empty() || !caps.waydroidPath.empty();
    add("tools", "Container Runtime (lxc-start / waydroid)",
        toolsOk ? CapabilityStatus::Supported : CapabilityStatus::Missing,
        toolsOk ? "Container launcher present" : "Install lxc or waydroid (or use Phase 2 native backend)");

    bool imageOk = false;
    std::string imageDetail = "No Android image directory configured";
    if (!config.androidImageDir.empty()) {
        const fs::path dir(config.androidImageDir);
        const bool sysExists = fs::exists(dir / "system.img", ec);
        const bool venExists = fs::exists(dir / "vendor.img", ec);
        if (sysExists && venExists) {
            imageOk = true;
            imageDetail = "system.img and vendor.img found";
        } else {
            imageDetail = "Missing system.img and/or vendor.img in " + config.androidImageDir;
        }
    }
    add("images", "Android Container Images",
        imageOk ? CapabilityStatus::Supported : CapabilityStatus::Missing,
        imageDetail);

    std::vector<std::string> blockers;
    for (const auto& c : report.checks) {
        if (c.status != CapabilityStatus::Supported) {
            blockers.push_back(c.name);
        }
    }

    report.ready = blockers.empty();
    if (report.ready) {
        report.summary = "All Linux container prerequisites satisfied.";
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
#endif
}

Result<void> LinuxContainerBackend::start(const HostCapabilities& caps, const RuntimeConfig& config) {
    const PreflightReport pf = preflight(caps, config);
    if (!pf.ready) {
        state_.store(RuntimeState::Error, std::memory_order_relaxed);
        return Result<void>::err("preflight_failed", pf.summary);
    }

    // Phase 2 implements container rootfs mount, binderfs wiring, cgroup limits, and process launch.
    state_.store(RuntimeState::Stopped, std::memory_order_relaxed);
    return Result<void>::err(
        "not_implemented",
        "Container launch lifecycle is scheduled for Phase 2. Preflight checks passed."
    );
}

Result<void> LinuxContainerBackend::stop() {
    state_.store(RuntimeState::Stopped, std::memory_order_relaxed);
    return Result<void>::ok();
}

Result<void> LinuxContainerBackend::restart(const HostCapabilities& caps, const RuntimeConfig& config) {
    (void)stop();
    return start(caps, config);
}

} // namespace a2d
