#include "instances/InstanceOps.hpp"

#include "core/Config.hpp"
#include "process/ProcessRunner.hpp"
#include "security/Sha256.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace a2d {
namespace {

namespace fs = std::filesystem;

} // namespace

Result<DeviceProfile> InstanceOps::fullClone(const DeviceProfile& source, const std::string& newName,
                                             const std::string& baseDataDir, bool isRunning) {
    if (isRunning) {
        return Result<DeviceProfile>::err("guest_running", "Stop the instance before performing a full clone.");
    }
    DeviceProfile copy = source;
    copy.name = newName;
    copy.id = DeviceStore::makeUniqueId(newName);
    copy.runtime.dataDir = (fs::path(baseDataDir) / "devices" / copy.id).string();

    std::error_code ec;
    fs::create_directories(copy.runtime.dataDir, ec);
    if (ec) {
        return Result<DeviceProfile>::err("io_error", "Failed to create clone data directory: " + ec.message());
    }

    const fs::path srcUd = fs::path(source.runtime.dataDir) / "userdata.qcow2";
    const fs::path dstUd = fs::path(copy.runtime.dataDir) / "userdata.qcow2";
    if (!source.runtime.dataDir.empty() && fs::exists(srcUd, ec)) {
        fs::copy_file(srcUd, dstUd, fs::copy_options::none, ec);
        if (ec) {
            return Result<DeviceProfile>::err("io_error", "Failed copying userdata.qcow2: " + ec.message());
        }
    }
    return Result<DeviceProfile>::ok(std::move(copy));
}

Result<DeviceProfile> InstanceOps::linkedClone(const DeviceProfile& source, const std::string& newName,
                                               const std::string& baseDataDir, bool isRunning) {
    if (isRunning) {
        return Result<DeviceProfile>::err("guest_running", "Stop the instance before creating a linked clone.");
    }
    const fs::path srcUd = fs::path(source.runtime.dataDir) / "userdata.qcow2";
    std::error_code ec;
    if (source.runtime.dataDir.empty() || !fs::exists(srcUd, ec)) {
        return Result<DeviceProfile>::err("missing_base", "Source instance has no userdata.qcow2 backing file yet.");
    }
    const std::string qemuImg = ProcessRunner::findInPath("qemu-img");
    if (qemuImg.empty()) {
        return Result<DeviceProfile>::err("missing_qemu_img", "qemu-img not found in PATH.");
    }

    DeviceProfile copy = source;
    copy.name = newName;
    copy.id = DeviceStore::makeUniqueId(newName);
    copy.runtime.dataDir = (fs::path(baseDataDir) / "devices" / copy.id).string();
    fs::create_directories(copy.runtime.dataDir, ec);
    if (ec) {
        return Result<DeviceProfile>::err("io_error", "Failed to create linked clone directory: " + ec.message());
    }

    const fs::path dstUd = fs::path(copy.runtime.dataDir) / "userdata.qcow2";
    auto res = ProcessRunner::run(
        qemuImg,
        {"create", "-f", "qcow2", "-b", srcUd.string(), "-F", "qcow2", dstUd.string()},
        std::chrono::seconds(10)
    );
    if (!res || res.value().timedOut || res.value().exitCode != 0) {
        return Result<DeviceProfile>::err(
            "qemu_img_failed",
            "Linked clone failed: " + (res ? res.value().stderrData : res.error().message)
        );
    }
    return Result<DeviceProfile>::ok(std::move(copy));
}

Result<void> InstanceOps::resizeUserdataUp(const std::string& qcow2Path, std::uint32_t currentGiB,
                                           std::uint32_t targetGiB, bool isRunning) {
    if (isRunning) {
        return Result<void>::err("guest_running", "Stop the instance before resizing virtual storage.");
    }
    if (targetGiB <= currentGiB) {
        return Result<void>::err("refuse_shrink", "Only upward storage expansion is permitted to protect existing data.");
    }
    std::error_code ec;
    if (!fs::exists(qcow2Path, ec)) {
        return Result<void>::err("not_found", "QCOW2 file not found: " + qcow2Path);
    }
    const std::string qemuImg = ProcessRunner::findInPath("qemu-img");
    if (qemuImg.empty()) {
        return Result<void>::err("missing_qemu_img", "qemu-img not found in PATH.");
    }
    auto res = ProcessRunner::run(
        qemuImg, {"resize", qcow2Path, std::to_string(targetGiB) + "G"}, std::chrono::seconds(15)
    );
    if (!res || res.value().timedOut || res.value().exitCode != 0) {
        return Result<void>::err(
            "resize_failed",
            "qemu-img resize failed: " + (res ? res.value().stderrData : res.error().message)
        );
    }
    return Result<void>::ok();
}

Result<std::string> InstanceOps::exportBackup(const DeviceProfile& device, const std::string& outputTarPath,
                                              bool isRunning) {
    if (isRunning) {
        return Result<std::string>::err("guest_running", "Stop the instance before exporting a consistent backup.");
    }
    const std::string tarBin = ProcessRunner::findInPath("tar");
    if (tarBin.empty()) {
        return Result<std::string>::err("missing_tar", "tar utility not found in PATH.");
    }
    if (device.runtime.dataDir.empty()) {
        return Result<std::string>::err("no_data_dir", "Device has no data directory.");
    }

    std::error_code ec;
    fs::create_directories(device.runtime.dataDir, ec);
    const fs::path manifestPath = fs::path(device.runtime.dataDir) / "backup-manifest.txt";
    {
        std::ofstream mf(manifestPath, std::ios::out | std::ios::trunc);
        mf << "a2droid_backup_version=2\n"
           << "instance_id=" << device.id << '\n'
           << "name=" << device.name << '\n'
           << "android_version=" << device.androidVersion << '\n'
           << "ram_mib=" << device.runtime.ramMiB << '\n'
           << "cpu_cores=" << device.runtime.cpuCores << '\n'
           << "storage_gib=" << device.runtime.storageGiB << '\n';
        const fs::path ud = fs::path(device.runtime.dataDir) / "userdata.qcow2";
        if (fs::exists(ud, ec)) {
            auto h = Sha256::hashFile(ud.string());
            if (h) {
                mf << "userdata_sha256=" << h.value() << '\n';
            }
        }
    }

    const fs::path dataPath(device.runtime.dataDir);
    auto res = ProcessRunner::run(
        tarBin,
        {"-cf", outputTarPath, "-C", dataPath.parent_path().string(), dataPath.filename().string()},
        std::chrono::seconds(120)
    );
    if (!res || res.value().timedOut || res.value().exitCode != 0) {
        return Result<std::string>::err(
            "backup_failed",
            "tar export failed: " + (res ? res.value().stderrData : res.error().message)
        );
    }

    auto archiveHash = Sha256::hashFile(outputTarPath);
    if (!archiveHash) {
        return Result<std::string>::err(archiveHash.error());
    }
    return Result<std::string>::ok(archiveHash.value());
}

Result<void> InstanceOps::verifyBackupArchive(const std::string& tarPath) {
    const std::string tarBin = ProcessRunner::findInPath("tar");
    if (tarBin.empty()) {
        return Result<void>::err("missing_tar", "tar utility not found in PATH.");
    }
    std::error_code ec;
    if (!fs::exists(tarPath, ec)) {
        return Result<void>::err("not_found", "Backup archive not found: " + tarPath);
    }
    auto res = ProcessRunner::run(tarBin, {"-tf", tarPath}, std::chrono::seconds(30));
    if (!res || res.value().timedOut || res.value().exitCode != 0) {
        return Result<void>::err("corrupt_archive", "Archive listing failed; backup may be corrupt.");
    }
    if (res.value().stdoutData.find("backup-manifest.txt") == std::string::npos) {
        return Result<void>::err("invalid_backup", "Archive does not contain backup-manifest.txt.");
    }
    return Result<void>::ok();
}

OvercommitAssessment InstanceOps::assessOvercommit(const std::vector<DeviceProfile>& devices,
                                                   const HostCapabilities& caps) {
    OvercommitAssessment a;
    a.hostTotalRamMiB = caps.totalRamMiB;
    a.hostAvailableRamMiB = caps.availableRamMiB;
    a.hostLogicalCores = caps.logicalCores;

    for (const auto& d : devices) {
        a.totalConfiguredRamMiB += d.runtime.ramMiB;
        a.totalConfiguredVcpus += d.runtime.cpuCores;
    }
    a.ramOvercommitted = (a.hostTotalRamMiB > 0 && a.totalConfiguredRamMiB > a.hostTotalRamMiB);
    a.cpuOvercommitted = (a.hostLogicalCores > 0 && a.totalConfiguredVcpus > a.hostLogicalCores);

    std::ostringstream oss;
    if (a.ramOvercommitted) {
        oss << "Total configured RAM (" << a.totalConfiguredRamMiB << " MiB) exceeds host RAM ("
            << a.hostTotalRamMiB << " MiB). Concurrent boot may cause swapping or OOM termination. ";
    }
    if (a.cpuOvercommitted) {
        oss << "Total virtual CPUs (" << a.totalConfiguredVcpus << ") exceed physical threads ("
            << a.hostLogicalCores << "). Overcommit allowed; performance scales with contention.";
    }
    a.warning = oss.str();
    return a;
}

} // namespace a2d
