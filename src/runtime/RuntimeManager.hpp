#pragma once

#include "core/Result.hpp"
#include "core/Types.hpp"
#include "runtime/IRuntimeBackend.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>

namespace a2d {

struct RuntimeStatus {
    RuntimeState state = RuntimeState::Stopped;
    BackendType activeBackend = BackendType::Auto;
    std::string backendName;
    std::string statusMessage;
    std::int64_t guestPid = 0;
};

class RuntimeManager {
public:
    using StateListener = std::function<void(const RuntimeStatus&)>;

    RuntimeManager();
    ~RuntimeManager();

    RuntimeManager(const RuntimeManager&) = delete;
    RuntimeManager& operator=(const RuntimeManager&) = delete;

    void setCapabilities(HostCapabilities caps);
    [[nodiscard]] HostCapabilities capabilities() const;

    [[nodiscard]] BackendType resolveBackend(BackendType requested) const noexcept;
    [[nodiscard]] PreflightReport runPreflight(const RuntimeConfig& config) const;

    Result<void> start(const RuntimeConfig& config);
    Result<void> stop();
    Result<void> restart(const RuntimeConfig& config);

    [[nodiscard]] RuntimeStatus status() const;
    [[nodiscard]] std::int64_t guestPid() const noexcept;

    void setStateListener(StateListener listener);

private:
    IRuntimeBackend* backendFor(BackendType type) const noexcept;
    void wireCrashCallback(IRuntimeBackend* backend);
    void setStatus(RuntimeState state, BackendType backend, std::string backendName,
                   std::string message, std::int64_t guestPid = 0);

    mutable std::mutex mutex_;
    HostCapabilities caps_;
    std::unique_ptr<IRuntimeBackend> linuxBackend_;
    std::unique_ptr<IRuntimeBackend> linuxKvmBackend_;
    std::unique_ptr<IRuntimeBackend> windowsBackend_;
    IRuntimeBackend* active_ = nullptr;

    RuntimeStatus status_;
    StateListener listener_;
};

} // namespace a2d
