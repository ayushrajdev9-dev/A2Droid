#pragma once

#include "core/Result.hpp"
#include "core/Types.hpp"

#include <string>
#include <vector>

namespace a2d {

struct PreflightReport {
    bool ready = false;
    std::vector<CapabilityItem> checks;
    std::string summary;
};

class IRuntimeBackend {
public:
    virtual ~IRuntimeBackend() = default;

    [[nodiscard]] virtual BackendType type() const noexcept = 0;
    [[nodiscard]] virtual const char* name() const noexcept = 0;
    [[nodiscard]] virtual PreflightReport preflight(const HostCapabilities& caps, const RuntimeConfig& config) const = 0;

    virtual Result<void> start(const HostCapabilities& caps, const RuntimeConfig& config) = 0;
    virtual Result<void> stop() = 0;
    virtual Result<void> restart(const HostCapabilities& caps, const RuntimeConfig& config) = 0;
    [[nodiscard]] virtual RuntimeState state() const noexcept = 0;
};

} // namespace a2d
