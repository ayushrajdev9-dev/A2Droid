#pragma once

#include "runtime/QemuVmBackend.hpp"

#include <string>
#include <vector>

namespace a2d {

class WindowsQemuBackend final : public QemuVmBackend {
public:
    WindowsQemuBackend();

    // Backwards-compatible Phase 1 helper signature.
    using QemuVmBackend::buildCommandLine;
    [[nodiscard]] Result<std::vector<std::string>> buildCommandLine(
        const HostCapabilities& caps,
        const RuntimeConfig& config,
        const std::string& diskImagePath
    ) const;
};

} // namespace a2d
