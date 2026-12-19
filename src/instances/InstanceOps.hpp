#pragma once

#include "core/DeviceProfile.hpp"
#include "core/Result.hpp"

#include <cstdint>
#include <string>

namespace a2d {

struct OvercommitAssessment {
    bool ramOvercommitted = false;
    bool cpuOvercommitted = false;
    std::uint64_t totalConfiguredRamMiB = 0;
    std::uint64_t hostTotalRamMiB = 0;
    std::uint64_t hostAvailableRamMiB = 0;
    std::uint32_t totalConfiguredVcpus = 0;
    std::uint32_t hostLogicalCores = 0;
    std::string warning;
};

class InstanceOps {
public:
    static Result<DeviceProfile> fullClone(const DeviceProfile& source, const std::string& newName,
                                           const std::string& baseDataDir, bool isRunning);
    static Result<DeviceProfile> linkedClone(const DeviceProfile& source, const std::string& newName,
                                             const std::string& baseDataDir, bool isRunning);

    // Safe upward-only QCOW2 resize (never shrinks destructively).
    static Result<void> resizeUserdataUp(const std::string& qcow2Path, std::uint32_t currentGiB,
                                         std::uint32_t targetGiB, bool isRunning);

    // Exports an inactive instance directory + metadata + SHA-256 manifest to a .tar archive.
    static Result<std::string> exportBackup(const DeviceProfile& device, const std::string& outputTarPath,
                                            bool isRunning);
    static Result<void> verifyBackupArchive(const std::string& tarPath);

    static OvercommitAssessment assessOvercommit(const std::vector<DeviceProfile>& devices,
                                                 const HostCapabilities& caps);
};

} // namespace a2d
