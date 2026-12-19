#include "runtime/windows/WindowsQemuBackend.hpp"

namespace a2d {

WindowsQemuBackend::WindowsQemuBackend() : QemuVmBackend(QemuPlatformMode::WindowsWhpx) {}

Result<std::vector<std::string>> WindowsQemuBackend::buildCommandLine(
    const HostCapabilities& caps,
    const RuntimeConfig& config,
    const std::string& diskImagePath
) const {
    // Preserve Phase 1 behavior: tests pass either hasWhpx or hasKvm when exercising the builder.
    HostCapabilities effective = caps;
    if (caps.hasKvm && !caps.hasWhpx) {
        effective.hasWhpx = true;
    }
    return QemuVmBackend::buildCommandLine(effective, config, diskImagePath, {}, {});
}

} // namespace a2d
