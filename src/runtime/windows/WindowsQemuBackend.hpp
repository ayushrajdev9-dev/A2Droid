#pragma once

#include "runtime/IRuntimeBackend.hpp"

#include <atomic>
#include <string>
#include <vector>

namespace a2d {

class WindowsQemuBackend final : public IRuntimeBackend {
public:
    [[nodiscard]] BackendType type() const noexcept override { return BackendType::WindowsQemu; }
    [[nodiscard]] const char* name() const noexcept override { return "QEMU + WHPX"; }

    [[nodiscard]] PreflightReport preflight(const HostCapabilities& caps, const RuntimeConfig& config) const override;
    [[nodiscard]] Result<std::vector<std::string>> buildCommandLine(
        const HostCapabilities& caps,
        const RuntimeConfig& config,
        const std::string& diskImagePath
    ) const;

    Result<void> start(const HostCapabilities& caps, const RuntimeConfig& config) override;
    Result<void> stop() override;
    Result<void> restart(const HostCapabilities& caps, const RuntimeConfig& config) override;
    [[nodiscard]] RuntimeState state() const noexcept override { return state_.load(std::memory_order_relaxed); }

private:
    std::atomic<RuntimeState> state_{RuntimeState::Stopped};
};

} // namespace a2d
