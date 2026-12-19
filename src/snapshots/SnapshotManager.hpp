#pragma once

#include "core/Result.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace a2d {

enum class SnapshotKind {
    DiskOnly,
    VmState
};

struct SnapshotInfo {
    std::string id;
    std::string name;
    std::string description;
    std::string vmSize;
    std::string createdAt;
    SnapshotKind kind = SnapshotKind::DiskOnly;
};

[[nodiscard]] inline const char* toString(SnapshotKind kind) noexcept {
    return kind == SnapshotKind::VmState ? "VM State" : "Disk Only";
}

class SnapshotManager {
public:
    static Result<std::vector<SnapshotInfo>> list(const std::string& qcow2Path);
    static Result<void> create(const std::string& qcow2Path, const std::string& name,
                               const std::string& description, bool guestRunning);
    static Result<void> restore(const std::string& qcow2Path, const std::string& name, bool guestRunning);
    static Result<void> remove(const std::string& qcow2Path, const std::string& name, bool guestRunning);

    static bool isValidSnapshotName(const std::string& name) noexcept;
};

} // namespace a2d
