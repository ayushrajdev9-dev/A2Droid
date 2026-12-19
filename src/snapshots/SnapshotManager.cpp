#include "snapshots/SnapshotManager.hpp"

#include "process/ProcessRunner.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <filesystem>
#include <sstream>

namespace a2d {
namespace {

namespace fs = std::filesystem;

std::string findQemuImg() {
    return ProcessRunner::findInPath("qemu-img");
}

bool ensureQcow2Exists(const std::string& path, std::string& err) {
    std::error_code ec;
    if (path.empty() || !fs::exists(path, ec)) {
        err = "QCOW2 disk image not found: " + path;
        return false;
    }
    return true;
}

std::vector<SnapshotInfo> parseQemuImgSnapshots(const std::string& output) {
    std::vector<SnapshotInfo> list;
    std::istringstream iss(output);
    std::string line;
    bool inRows = false;
    while (std::getline(iss, line)) {
        if (line.find("ID") != std::string::npos && line.find("TAG") != std::string::npos) {
            inRows = true;
            continue;
        }
        if (!inRows || line.empty()) {
            continue;
        }
        std::istringstream ls(line);
        SnapshotInfo info;
        std::string vmSize, date, time, vmClock;
        if (!(ls >> info.id >> info.name >> vmSize >> date >> time)) {
            continue;
        }
        info.vmSize = vmSize;
        info.createdAt = date + " " + time;
        info.kind = (vmSize == "0B" || vmSize == "0") ? SnapshotKind::DiskOnly : SnapshotKind::VmState;
        list.push_back(std::move(info));
    }
    return list;
}

} // namespace

bool SnapshotManager::isValidSnapshotName(const std::string& name) noexcept {
    if (name.empty() || name.size() > 64) {
        return false;
    }
    return std::all_of(name.begin(), name.end(), [](unsigned char c) {
        return std::isalnum(c) || c == '-' || c == '_' || c == '.';
    });
}

Result<std::vector<SnapshotInfo>> SnapshotManager::list(const std::string& qcow2Path) {
    std::string err;
    if (!ensureQcow2Exists(qcow2Path, err)) {
        return Result<std::vector<SnapshotInfo>>::err("not_found", err);
    }
    const std::string qemuImg = findQemuImg();
    if (qemuImg.empty()) {
        return Result<std::vector<SnapshotInfo>>::err("missing_qemu_img", "qemu-img not found in PATH.");
    }
    auto res = ProcessRunner::run(qemuImg, {"snapshot", "-l", qcow2Path}, std::chrono::seconds(8));
    if (!res || res.value().timedOut || res.value().exitCode != 0) {
        return Result<std::vector<SnapshotInfo>>::err(
            "snapshot_failed",
            "qemu-img snapshot -l failed: " + (res ? res.value().stderrData : res.error().message)
        );
    }
    return Result<std::vector<SnapshotInfo>>::ok(parseQemuImgSnapshots(res.value().stdoutData));
}

Result<void> SnapshotManager::create(const std::string& qcow2Path, const std::string& name,
                                     const std::string& /*description*/, bool guestRunning) {
    if (guestRunning) {
        return Result<void>::err("guest_running", "Stop the VM before creating a disk-only QCOW2 snapshot.");
    }
    if (!isValidSnapshotName(name)) {
        return Result<void>::err("invalid_name", "Snapshot name must match [A-Za-z0-9._-]{1,64}.");
    }
    std::string err;
    if (!ensureQcow2Exists(qcow2Path, err)) {
        return Result<void>::err("not_found", err);
    }
    const std::string qemuImg = findQemuImg();
    if (qemuImg.empty()) {
        return Result<void>::err("missing_qemu_img", "qemu-img not found in PATH.");
    }
    auto res = ProcessRunner::run(qemuImg, {"snapshot", "-c", name, qcow2Path}, std::chrono::seconds(15));
    if (!res || res.value().timedOut || res.value().exitCode != 0) {
        return Result<void>::err(
            "snapshot_failed",
            "qemu-img snapshot -c failed: " + (res ? res.value().stderrData : res.error().message)
        );
    }
    return Result<void>::ok();
}

Result<void> SnapshotManager::restore(const std::string& qcow2Path, const std::string& name, bool guestRunning) {
    if (guestRunning) {
        return Result<void>::err("guest_running", "Stop the VM before restoring a disk snapshot.");
    }
    if (!isValidSnapshotName(name)) {
        return Result<void>::err("invalid_name", "Invalid snapshot name.");
    }
    std::string err;
    if (!ensureQcow2Exists(qcow2Path, err)) {
        return Result<void>::err("not_found", err);
    }
    const std::string qemuImg = findQemuImg();
    if (qemuImg.empty()) {
        return Result<void>::err("missing_qemu_img", "qemu-img not found in PATH.");
    }
    auto res = ProcessRunner::run(qemuImg, {"snapshot", "-a", name, qcow2Path}, std::chrono::seconds(15));
    if (!res || res.value().timedOut || res.value().exitCode != 0) {
        return Result<void>::err(
            "snapshot_failed",
            "qemu-img snapshot -a failed: " + (res ? res.value().stderrData : res.error().message)
        );
    }
    return Result<void>::ok();
}

Result<void> SnapshotManager::remove(const std::string& qcow2Path, const std::string& name, bool guestRunning) {
    if (guestRunning) {
        return Result<void>::err("guest_running", "Stop the VM before deleting a snapshot.");
    }
    if (!isValidSnapshotName(name)) {
        return Result<void>::err("invalid_name", "Invalid snapshot name.");
    }
    std::string err;
    if (!ensureQcow2Exists(qcow2Path, err)) {
        return Result<void>::err("not_found", err);
    }
    const std::string qemuImg = findQemuImg();
    if (qemuImg.empty()) {
        return Result<void>::err("missing_qemu_img", "qemu-img not found in PATH.");
    }
    auto res = ProcessRunner::run(qemuImg, {"snapshot", "-d", name, qcow2Path}, std::chrono::seconds(15));
    if (!res || res.value().timedOut || res.value().exitCode != 0) {
        return Result<void>::err(
            "snapshot_failed",
            "qemu-img snapshot -d failed: " + (res ? res.value().stderrData : res.error().message)
        );
    }
    return Result<void>::ok();
}

} // namespace a2d
