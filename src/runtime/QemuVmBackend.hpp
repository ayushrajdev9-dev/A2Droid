#pragma once

#include "process/ManagedProcess.hpp"
#include "runtime/IRuntimeBackend.hpp"
#include "runtime/QmpClient.hpp"

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace a2d {

enum class QemuPlatformMode {
    LinuxKvm,
    WindowsWhpx
};

class QemuVmBackend : public IRuntimeBackend {
public:
    explicit QemuVmBackend(QemuPlatformMode mode);
    ~QemuVmBackend() override;

    [[nodiscard]] BackendType type() const noexcept override;
    [[nodiscard]] const char* name() const noexcept override;
    [[nodiscard]] PreflightReport preflight(const HostCapabilities& caps, const RuntimeConfig& config) const override;

    [[nodiscard]] Result<std::vector<std::string>> buildCommandLine(
        const HostCapabilities& caps,
        const RuntimeConfig& config,
        const std::string& diskImagePath,
        const std::string& userdataImagePath,
        const std::string& qmpEndpoint
    ) const;

    Result<void> start(const HostCapabilities& caps, const RuntimeConfig& config) override;
    Result<void> stop() override;
    Result<void> restart(const HostCapabilities& caps, const RuntimeConfig& config) override;
    [[nodiscard]] RuntimeState state() const noexcept override;
    [[nodiscard]] std::int64_t guestPid() const noexcept override;
    void setUnexpectedExitCallback(UnexpectedExitCallback cb) override;

    [[nodiscard]] Result<QmpStatus> queryVmStatus();
    Result<void> resetVm();

    [[nodiscard]] static std::string resolveDiskImage(const RuntimeConfig& config);
    [[nodiscard]] static std::string resolveUserdataPath(const RuntimeConfig& config);
    [[nodiscard]] static std::string makeQmpEndpoint(const RuntimeConfig& config, std::uint64_t instanceId);

    // Creates userdata.qcow2 ONLY if missing; never overwrites existing user data.
    [[nodiscard]] static Result<std::string> ensureUserdataImage(
        const HostCapabilities& caps,
        const RuntimeConfig& config
    );

protected:
    QemuPlatformMode mode_;

private:
    void cleanupQmpSocket() noexcept;
    void handleProcessExit(int exitCode, bool expected);

    std::atomic<RuntimeState> state_{RuntimeState::Stopped};
    std::atomic<bool> stopping_{false};
    std::atomic<std::uint32_t> crashCount_{0};

    mutable std::mutex mutex_;
    HostCapabilities lastCaps_;
    RuntimeConfig lastConfig_;
    std::string qmpEndpoint_;
    bool qmpIsUnixSocket_ = false;
    UnexpectedExitCallback exitCb_;

    ManagedProcess process_;
    QmpClient qmp_;
};

} // namespace a2d
