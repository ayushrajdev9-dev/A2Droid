#pragma once

#include "process/ManagedProcess.hpp"
#include "runtime/IRuntimeBackend.hpp"

#include <atomic>
#include <mutex>
#include <string>

namespace a2d {

class LinuxContainerBackend final : public IRuntimeBackend {
public:
    LinuxContainerBackend();
    ~LinuxContainerBackend() override;

    [[nodiscard]] BackendType type() const noexcept override { return BackendType::LinuxContainer; }
    [[nodiscard]] const char* name() const noexcept override { return "Linux Container (LXC/Binder/Wayland)"; }

    [[nodiscard]] PreflightReport preflight(const HostCapabilities& caps, const RuntimeConfig& config) const override;

    Result<void> start(const HostCapabilities& caps, const RuntimeConfig& config) override;
    Result<void> stop() override;
    Result<void> restart(const HostCapabilities& caps, const RuntimeConfig& config) override;
    [[nodiscard]] RuntimeState state() const noexcept override { return state_.load(std::memory_order_acquire); }
    [[nodiscard]] std::int64_t guestPid() const noexcept override { return process_.pid(); }
    void setUnexpectedExitCallback(UnexpectedExitCallback cb) override;

    // Generates an LXC configuration without mutating any existing user data.
    [[nodiscard]] static std::string generateLxcConfig(const RuntimeConfig& config,
                                                         const std::string& containerRoot,
                                                         const std::string& waylandSocketPath);

private:
    void handleProcessExit(int exitCode, bool expected);

    std::atomic<RuntimeState> state_{RuntimeState::Stopped};
    std::atomic<bool> stopping_{false};
    mutable std::mutex mutex_;
    std::string containerName_ = "a2droid-android";
    std::string lxcPathDir_;
    UnexpectedExitCallback exitCb_;
    ManagedProcess process_;
};

} // namespace a2d
