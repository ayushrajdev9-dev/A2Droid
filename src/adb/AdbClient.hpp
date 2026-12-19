#pragma once

#include "core/Result.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace a2d {

struct AdbDevice {
    std::string serial;
    std::string state;
    std::string detail;
};

struct GuestFileEntry {
    std::string name;
    bool isDirectory = false;
    std::string permissions;
    std::uint64_t sizeBytes = 0;
};

class AdbClient {
public:
    explicit AdbClient(std::string adbBinary = {});

    [[nodiscard]] bool isAvailable() const;
    [[nodiscard]] Result<std::vector<AdbDevice>> devices() const;
    [[nodiscard]] Result<std::string> connectLocal(std::uint16_t port) const;
    [[nodiscard]] Result<std::string> disconnect(const std::string& serial) const;

    [[nodiscard]] Result<std::string> installApk(const std::string& serial, const std::string& apkPath) const;
    [[nodiscard]] Result<std::string> installSplitApks(const std::string& serial,
                                                       const std::vector<std::string>& apkPaths) const;
    [[nodiscard]] Result<std::string> uninstallPackage(const std::string& serial, const std::string& packageName) const;
    [[nodiscard]] Result<std::vector<std::string>> listPackages(const std::string& serial, bool thirdPartyOnly = true) const;
    [[nodiscard]] Result<std::string> launchPackage(const std::string& serial, const std::string& packageName) const;

    [[nodiscard]] Result<std::vector<GuestFileEntry>> listFiles(const std::string& serial, const std::string& remoteDir) const;
    [[nodiscard]] Result<std::string> pushFile(const std::string& serial, const std::string& localPath, const std::string& remotePath) const;
    [[nodiscard]] Result<std::string> pullFile(const std::string& serial, const std::string& remotePath, const std::string& localPath) const;
    [[nodiscard]] Result<std::string> makeDir(const std::string& serial, const std::string& remoteDir) const;
    [[nodiscard]] Result<std::string> removeFile(const std::string& serial, const std::string& remotePath) const;

    [[nodiscard]] Result<std::string> logcatDump(const std::string& serial, std::uint32_t maxLines = 200) const;
    [[nodiscard]] Result<std::string> deviceInfo(const std::string& serial) const;
    [[nodiscard]] Result<std::string> runSafeCommand(const std::string& serial, const std::vector<std::string>& argv) const;

    static bool isValidPackageName(const std::string& pkg) noexcept;
    static bool isValidRemotePath(const std::string& path) noexcept;

private:
    std::vector<std::string> baseArgs(const std::string& serial) const;
    Result<std::string> exec(const std::vector<std::string>& args, int timeoutSec = 20) const;

    std::string adbPath_;
};

} // namespace a2d
