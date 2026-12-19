#pragma once

#include "core/Result.hpp"
#include "core/Types.hpp"
#include "runtime/IRuntimeBackend.hpp"

#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace a2d {

struct RuntimeStatus {
    RuntimeState state = RuntimeState::Stopped;
    BackendType activeBackend = BackendType::Auto;
    std::string backendName;
    std::string statusMessage;
};

class RuntimeManager {
public:
    using StateListener = std::function<void(const RuntimeStatus&)>;

    RuntimeManager();
    ~RuntimeManager();

    RuntimeManager(const RuntimeManager&) = delete;
    RuntimeManager& operator=(const RuntimeManager&) = delete;

    void setCapabilities(HostCapabilities caps);
    [[nodiscard]] const HostCapabilities& capabilities() const noexcept;

    [[nodiscard]] BackendType resolveBackend(BackendType requested) const noexcept;
    [[nodiscard]] PreflightReport runPreflight(const RuntimeConfig& config) const;

    Result<void> start(const RuntimeConfig& config);
    Result<void> stop();
    Result<void> restart(const RuntimeConfig& config);

    [[nodiscard]] RuntimeStatus status() const;

    void setStateListener(StateListener listener);

private:
    IRuntimeBackend* backendFor(BackendType type) const noexcept;
    void setStatus(RuntimeState state, BackendType backend, std::string backendName, std::string message);

    HostCapabilities caps_;
    std::unique_ptr<IRuntimeBackend> linuxBackend_;
    std::unique_ptr<IRuntimeBackend> windowsBackend_;
    IRuntimeBackend* active_ = nullptr;

    mutable std::mutex mutex_;
    RuntimeStatus status_;
    StateListener listener_;
};

} // namespace a2d
