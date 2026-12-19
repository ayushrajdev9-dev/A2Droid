#include "runtime/RuntimeManager.hpp"

#include "core/Config.hpp"
#include "core/Logger.hpp"
#include "runtime/linux/LinuxContainerBackend.hpp"
#include "runtime/linux/LinuxKvmBackend.hpp"
#include "runtime/windows/WindowsQemuBackend.hpp"

namespace a2d {

RuntimeManager::RuntimeManager()
    : linuxBackend_(std::make_unique<LinuxContainerBackend>()),
      linuxKvmBackend_(std::make_unique<LinuxKvmBackend>()),
      windowsBackend_(std::make_unique<WindowsQemuBackend>()) {
    status_.backendName = "None";
    status_.statusMessage = "Idle";
    wireCrashCallback(linuxBackend_.get());
    wireCrashCallback(linuxKvmBackend_.get());
    wireCrashCallback(windowsBackend_.get());
}

RuntimeManager::~RuntimeManager() {
    if (active_ != nullptr && active_->state() != RuntimeState::Stopped) {
        (void)active_->stop();
    }
}

void RuntimeManager::wireCrashCallback(IRuntimeBackend* backend) {
    if (backend == nullptr) {
        return;
    }
    backend->setUnexpectedExitCallback([this, backend](int /*code*/, const std::string& detail) {
        StateListener cb;
        RuntimeStatus copy;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (active_ == backend) {
                active_ = nullptr;
            }
            status_.state = RuntimeState::Error;
            status_.activeBackend = backend->type();
            status_.backendName = backend->name();
            status_.statusMessage = detail;
            status_.guestPid = 0;
            cb = listener_;
            copy = status_;
        }
        if (cb) {
            cb(copy);
        }
    });
}

void RuntimeManager::setCapabilities(HostCapabilities caps) {
    std::lock_guard<std::mutex> lock(mutex_);
    caps_ = std::move(caps);
}

HostCapabilities RuntimeManager::capabilities() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return caps_;
}

BackendType RuntimeManager::resolveBackend(BackendType requested) const noexcept {
    if (requested != BackendType::Auto) {
        return requested;
    }
#ifdef _WIN32
    return BackendType::WindowsQemu;
#else
    if (caps_.containerReady) {
        return BackendType::LinuxContainer;
    }
    if (caps_.vmReady) {
        return BackendType::LinuxKvm;
    }
    return BackendType::LinuxContainer;
#endif
}

IRuntimeBackend* RuntimeManager::backendFor(BackendType type) const noexcept {
    switch (type) {
    case BackendType::LinuxContainer: return linuxBackend_.get();
    case BackendType::LinuxKvm:       return linuxKvmBackend_.get();
    case BackendType::WindowsQemu:    return windowsBackend_.get();
    case BackendType::Auto:           return backendFor(resolveBackend(type));
    }
    return nullptr;
}

PreflightReport RuntimeManager::runPreflight(const RuntimeConfig& config) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const BackendType chosen = resolveBackend(config.backend);
    IRuntimeBackend* backend = backendFor(chosen);
    if (backend == nullptr) {
        return {false, {}, "No runtime backend available."};
    }
    return backend->preflight(caps_, config);
}

Result<void> RuntimeManager::start(const RuntimeConfig& config) {
    HostCapabilities capsCopy;
    BackendType chosen = BackendType::Auto;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        capsCopy = caps_;
        if (status_.state == RuntimeState::Running || status_.state == RuntimeState::Starting) {
            return Result<void>::err("already_running", "Runtime is already active.");
        }
        chosen = resolveBackend(config.backend);
    }

    auto valid = ConfigStore::validate(config, capsCopy.logicalCores, capsCopy.totalRamMiB);
    if (!valid) {
        A2D_LOG_ERROR("runtime", "Invalid config: " + valid.error().message);
        return valid;
    }

    IRuntimeBackend* backend = backendFor(chosen);
    if (backend == nullptr) {
        return Result<void>::err("no_backend", "No runtime backend available for this platform.");
    }

    setStatus(RuntimeState::Starting, chosen, backend->name(), "Running preflight checks...", 0);
    auto res = backend->start(capsCopy, config);
    if (!res) {
        A2D_LOG_WARN("runtime", std::string(backend->name()) + " start blocked: " + res.error().message);
        setStatus(RuntimeState::Error, chosen, backend->name(), res.error().message, 0);
        return res;
    }

    {
        std::lock_guard<std::mutex> lock(mutex_);
        active_ = backend;
    }
    setStatus(RuntimeState::Running, chosen, backend->name(), "Running", backend->guestPid());
    return Result<void>::ok();
}

Result<void> RuntimeManager::stop() {
    IRuntimeBackend* current = nullptr;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        current = active_;
    }
    if (current == nullptr) {
        setStatus(RuntimeState::Stopped, BackendType::Auto, "None", "Stopped", 0);
        return Result<void>::ok();
    }

    setStatus(RuntimeState::Stopping, current->type(), current->name(), "Stopping runtime...", current->guestPid());
    auto res = current->stop();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        active_ = nullptr;
    }
    if (!res) {
        setStatus(RuntimeState::Error, current->type(), current->name(), res.error().message, 0);
        return res;
    }
    setStatus(RuntimeState::Stopped, current->type(), current->name(), "Stopped", 0);
    return Result<void>::ok();
}

Result<void> RuntimeManager::restart(const RuntimeConfig& config) {
    if (active_ != nullptr) {
        auto stopRes = stop();
        if (!stopRes) {
            return stopRes;
        }
    }
    return start(config);
}

RuntimeStatus RuntimeManager::status() const {
    std::lock_guard<std::mutex> lock(mutex_);
    RuntimeStatus copy = status_;
    if (active_ != nullptr) {
        copy.guestPid = active_->guestPid();
    }
    return copy;
}

std::int64_t RuntimeManager::guestPid() const noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    return active_ != nullptr ? active_->guestPid() : 0;
}

void RuntimeManager::setStateListener(StateListener listener) {
    std::lock_guard<std::mutex> lock(mutex_);
    listener_ = std::move(listener);
}

void RuntimeManager::setStatus(RuntimeState state, BackendType backend, std::string backendName,
                               std::string message, std::int64_t guestPid) {
    StateListener cb;
    RuntimeStatus copy;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        status_.state = state;
        status_.activeBackend = backend;
        status_.backendName = std::move(backendName);
        status_.statusMessage = std::move(message);
        status_.guestPid = guestPid;
        copy = status_;
        cb = listener_;
    }
    if (cb) {
        cb(copy);
    }
}

} // namespace a2d
