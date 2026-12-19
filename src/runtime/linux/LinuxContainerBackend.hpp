#pragma once

#include "runtime/IRuntimeBackend.hpp"

#include <atomic>

namespace a2d {

class LinuxContainerBackend final : public IRuntimeBackend {
public:
    [[nodiscard]] BackendType type() const noexcept override { return BackendType::LinuxContainer; }
    [[nodiscard]] const char* name() const noexcept override { return "Linux Container (LXC/Binder/Wayland)"; }

    [[nodiscard]] PreflightReport preflight(const HostCapabilities& caps, const RuntimeConfig& config) const override;

    Result<void> start(const HostCapabilities& caps, const RuntimeConfig& config) override;
    Result<void> stop() override;
    Result<void> restart(const HostCapabilities& caps, const RuntimeConfig& config) override;
    [[nodiscard]] RuntimeState state() const noexcept override { return state_.load(std::memory_order_relaxed); }

private:
    std::atomic<RuntimeState> state_{RuntimeState::Stopped};
};

} // namespace a2d
