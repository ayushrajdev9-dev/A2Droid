#pragma once

#include "core/Result.hpp"
#include "core/Types.hpp"

#include <cstdint>
#include <functional>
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
    using UnexpectedExitCallback = std::function<void(int exitCode, const std::string& detail)>;

    virtual ~IRuntimeBackend() = default;

    [[nodiscard]] virtual BackendType type() const noexcept = 0;
    [[nodiscard]] virtual const char* name() const noexcept = 0;
    [[nodiscard]] virtual PreflightReport preflight(const HostCapabilities& caps, const RuntimeConfig& config) const = 0;

    virtual Result<void> start(const HostCapabilities& caps, const RuntimeConfig& config) = 0;
    virtual Result<void> stop() = 0;
    virtual Result<void> restart(const HostCapabilities& caps, const RuntimeConfig& config) = 0;
    [[nodiscard]] virtual RuntimeState state() const noexcept = 0;
    [[nodiscard]] virtual std::int64_t guestPid() const noexcept { return 0; }
    virtual void setUnexpectedExitCallback(UnexpectedExitCallback /*cb*/) {}
};

} // namespace a2d
