#include "runtime/RuntimeManager.hpp"

#include "core/Config.hpp"
#include "core/Logger.hpp"
#include "runtime/linux/LinuxContainerBackend.hpp"
#include "runtime/windows/WindowsQemuBackend.hpp"

namespace a2d {

RuntimeManager::RuntimeManager()
    : linuxBackend_(std::make_unique<LinuxContainerBackend>()),
      windowsBackend_(std::make_unique<WindowsQemuBackend>()) {
    status_.backendName = "None";
    status_.statusMessage = "Idle";
}

RuntimeManager::~RuntimeManager() {
    if (active_ != nullptr && active_->state() != RuntimeState::Stopped) {
        (void)active_->stop();
    }
}

void RuntimeManager::setCapabilities(HostCapabilities caps) {
    std::lock_guard<std::mutex> lock(mutex_);
    caps_ = std::move(caps);
}

const HostCapabilities& RuntimeManager::capabilities() const noexcept {
    return caps_;
}

BackendType RuntimeManager::resolveBackend(BackendType requested) const noexcept {
    if (requested != BackendType::Auto) {
        return requested;
    }
#ifdef _WIN32
    return BackendType::WindowsQemu;
#else
    return BackendType::LinuxContainer;
#endif
}

IRuntimeBackend* RuntimeManager::backendFor(BackendType type) const noexcept {
    switch (type) {
    case BackendType::LinuxContainer: return linuxBackend_.get();
    case BackendType::WindowsQemu:    return windowsBackend_.get();
    case BackendType::Auto:           return backendFor(resolveBackend(type));
    }
    return nullptr;
}

PreflightReport RuntimeManager::runPreflight(const RuntimeConfig& config) const {
    const BackendType chosen = resolveBackend(config.backend);
    IRuntimeBackend* backend = backendFor(chosen);
    if (backend == nullptr) {
        return {false, {}, "No runtime backend available."};
    }
    std::lock_guard<std::mutex> lock(mutex_);
    return backend->preflight(caps_, config);
}

Result<void> RuntimeManager::start(const RuntimeConfig& config) {
    auto valid = ConfigStore::validate(config, caps_.logicalCores, caps_.totalRamMiB);
    if (!valid) {
        A2D_LOG_ERROR("runtime", "Invalid config: " + valid.error().message);
        return valid;
    }

    const BackendType chosen = resolveBackend(config.backend);
    IRuntimeBackend* backend = backendFor(chosen);
    if (backend == nullptr) {
        return Result<void>::err("no_backend", "No runtime backend available for this platform.");
    }

    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (status_.state == RuntimeState::Running || status_.state == RuntimeState::Starting) {
            return Result<void>::err("already_running", "Runtime is already active.");
        }
    }

    setStatus(RuntimeState::Starting, chosen, backend->name(), "Running preflight checks...");
    auto res = backend->start(caps_, config);
    if (!res) {
        A2D_LOG_WARN("runtime", std::string(backend->name()) + " start blocked: " + res.error().message);
        setStatus(RuntimeState::Error, chosen, backend->name(), res.error().message);
        return res;
    }

    active_ = backend;
    setStatus(RuntimeState::Running, chosen, backend->name(), "Running");
    return Result<void>::ok();
}

Result<void> RuntimeManager::stop() {
    IRuntimeBackend* current = active_;
    if (current == nullptr) {
        setStatus(RuntimeState::Stopped, BackendType::Auto, "None", "Stopped");
        return Result<void>::ok();
    }

    setStatus(RuntimeState::Stopping, current->type(), current->name(), "Stopping runtime...");
    auto res = current->stop();
    active_ = nullptr;
    if (!res) {
        setStatus(RuntimeState::Error, current->type(), current->name(), res.error().message);
        return res;
    }
    setStatus(RuntimeState::Stopped, current->type(), current->name(), "Stopped");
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
    return status_;
}

void RuntimeManager::setStateListener(StateListener listener) {
    std::lock_guard<std::mutex> lock(mutex_);
    listener_ = std::move(listener);
}

void RuntimeManager::setStatus(RuntimeState state, BackendType backend, std::string backendName, std::string message) {
    StateListener cb;
    RuntimeStatus copy;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        status_.state = state;
        status_.activeBackend = backend;
        status_.backendName = std::move(backendName);
        status_.statusMessage = std::move(message);
        copy = status_;
        cb = listener_;
    }
    if (cb) {
        cb(copy);
    }
}

} // namespace a2d
