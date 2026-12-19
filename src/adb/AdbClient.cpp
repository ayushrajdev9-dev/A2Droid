#include "adb/AdbClient.hpp"

#include "process/ProcessRunner.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <sstream>

namespace a2d {
namespace {

bool isSafeToken(const std::string& s) noexcept {
    return !s.empty() && s.size() <= 512 &&
           std::none_of(s.begin(), s.end(), [](unsigned char c) { return c < 0x20 || c == 0x7F; });
}

} // namespace

AdbClient::AdbClient(std::string adbBinary)
    : adbPath_(adbBinary.empty() ? ProcessRunner::findInPath("adb") : std::move(adbBinary)) {}

bool AdbClient::isAvailable() const {
    return !adbPath_.empty() && !ProcessRunner::findInPath(adbPath_).empty();
}

bool AdbClient::isValidPackageName(const std::string& pkg) noexcept {
    if (pkg.empty() || pkg.size() > 255) {
        return false;
    }
    return std::all_of(pkg.begin(), pkg.end(), [](unsigned char c) {
        return std::isalnum(c) || c == '.' || c == '_';
    });
}

bool AdbClient::isValidRemotePath(const std::string& path) noexcept {
    return !path.empty() && path.front() == '/' && isSafeToken(path);
}

std::vector<std::string> AdbClient::baseArgs(const std::string& serial) const {
    std::vector<std::string> args;
    if (!serial.empty()) {
        args.push_back("-s");
        args.push_back(serial);
    }
    return args;
}

Result<std::string> AdbClient::exec(const std::vector<std::string>& args, int timeoutSec) const {
    if (!isAvailable()) {
        return Result<std::string>::err("missing_adb", "adb executable not found in PATH.");
    }
    auto res = ProcessRunner::run(adbPath_, args, std::chrono::seconds(timeoutSec));
    if (!res) {
        return Result<std::string>::err(res.error());
    }
    if (res.value().timedOut) {
        return Result<std::string>::err("timeout", "ADB command timed out.");
    }
    if (res.value().exitCode != 0) {
        const std::string errText = res.value().stderrData.empty() ? res.value().stdoutData : res.value().stderrData;
        return Result<std::string>::err("adb_error", errText.empty() ? "ADB exited with non-zero status." : errText);
    }
    return Result<std::string>::ok(res.value().stdoutData);
}

Result<std::vector<AdbDevice>> AdbClient::devices() const {
    auto res = exec({"devices", "-l"}, 6);
    if (!res) {
        return Result<std::vector<AdbDevice>>::err(res.error());
    }
    std::vector<AdbDevice> list;
    std::istringstream iss(res.value());
    std::string line;
    while (std::getline(iss, line)) {
        if (line.empty() || line.rfind("List of devices", 0) == 0 || line.front() == '*') {
            continue;
        }
        std::istringstream ls(line);
        AdbDevice d;
        if (!(ls >> d.serial >> d.state)) {
            continue;
        }
        std::getline(ls, d.detail);
        while (!d.detail.empty() && d.detail.front() == ' ') {
            d.detail.erase(d.detail.begin());
        }
        list.push_back(std::move(d));
    }
    return Result<std::vector<AdbDevice>>::ok(std::move(list));
}

Result<std::string> AdbClient::connectLocal(std::uint16_t port) const {
    if (port < 1024) {
        return Result<std::string>::err("invalid_port", "ADB loopback port must be >= 1024.");
    }
    // Loopback only — never expose ADB publicly by default.
    return exec({"connect", "127.0.0.1:" + std::to_string(port)}, 8);
}

Result<std::string> AdbClient::disconnect(const std::string& serial) const {
    if (!isSafeToken(serial)) {
        return Result<std::string>::err("invalid_serial", "Invalid ADB serial.");
    }
    return exec({"disconnect", serial}, 6);
}

Result<std::string> AdbClient::installApk(const std::string& serial, const std::string& apkPath) const {
    if (!isSafeToken(apkPath)) {
        return Result<std::string>::err("invalid_path", "Invalid APK path.");
    }
    auto args = baseArgs(serial);
    args.push_back("install");
    args.push_back("-r");
    args.push_back(apkPath);
    return exec(args, 120);
}

Result<std::string> AdbClient::installSplitApks(const std::string& serial,
                                                const std::vector<std::string>& apkPaths) const {
    if (apkPaths.empty()) {
        return Result<std::string>::err("empty_list", "No split APK files provided.");
    }
    auto args = baseArgs(serial);
    args.push_back("install-multiple");
    args.push_back("-r");
    for (const auto& p : apkPaths) {
        if (!isSafeToken(p)) {
            return Result<std::string>::err("invalid_path", "Invalid split APK path: " + p);
        }
        args.push_back(p);
    }
    return exec(args, 180);
}

Result<std::string> AdbClient::uninstallPackage(const std::string& serial, const std::string& packageName) const {
    if (!isValidPackageName(packageName)) {
        return Result<std::string>::err("invalid_package", "Invalid Android package name.");
    }
    auto args = baseArgs(serial);
    args.push_back("uninstall");
    args.push_back(packageName);
    return exec(args, 30);
}

Result<std::vector<std::string>> AdbClient::listPackages(const std::string& serial, bool thirdPartyOnly) const {
    auto args = baseArgs(serial);
    args.push_back("shell");
    args.push_back("pm");
    args.push_back("list");
    args.push_back("packages");
    if (thirdPartyOnly) {
        args.push_back("-3");
    }
    auto res = exec(args, 15);
    if (!res) {
        return Result<std::vector<std::string>>::err(res.error());
    }
    std::vector<std::string> pkgs;
    std::istringstream iss(res.value());
    std::string line;
    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("package:", 0) == 0) {
            pkgs.push_back(line.substr(8));
        }
    }
    std::sort(pkgs.begin(), pkgs.end());
    return Result<std::vector<std::string>>::ok(std::move(pkgs));
}

Result<std::string> AdbClient::launchPackage(const std::string& serial, const std::string& packageName) const {
    if (!isValidPackageName(packageName)) {
        return Result<std::string>::err("invalid_package", "Invalid Android package name.");
    }
    auto args = baseArgs(serial);
    args.push_back("shell");
    args.push_back("monkey");
    args.push_back("-p");
    args.push_back(packageName);
    args.push_back("-c");
    args.push_back("android.intent.category.LAUNCHER");
    args.push_back("1");
    return exec(args, 15);
}

Result<std::vector<GuestFileEntry>> AdbClient::listFiles(const std::string& serial, const std::string& remoteDir) const {
    if (!isValidRemotePath(remoteDir)) {
        return Result<std::vector<GuestFileEntry>>::err("invalid_path", "Remote path must be absolute and contain no control characters.");
    }
    auto args = baseArgs(serial);
    args.push_back("shell");
    args.push_back("ls");
    args.push_back("-la");
    args.push_back(remoteDir);
    auto res = exec(args, 15);
    if (!res) {
        return Result<std::vector<GuestFileEntry>>::err(res.error());
    }
    std::vector<GuestFileEntry> entries;
    std::istringstream iss(res.value());
    std::string line;
    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line.rfind("total ", 0) == 0) continue;
        std::istringstream ls(line);
        std::string perms, links, owner, group, sizeStr, date, time, name;
        if (!(ls >> perms >> links >> owner >> group >> sizeStr >> date >> time >> name)) {
            continue;
        }
        if (name == "." || name == "..") continue;
        GuestFileEntry e;
        e.permissions = perms;
        e.isDirectory = (!perms.empty() && perms[0] == 'd');
        e.name = name;
        try { e.sizeBytes = std::stoull(sizeStr); } catch (...) {}
        entries.push_back(std::move(e));
    }
    return Result<std::vector<GuestFileEntry>>::ok(std::move(entries));
}

Result<std::string> AdbClient::pushFile(const std::string& serial, const std::string& localPath, const std::string& remotePath) const {
    if (!isSafeToken(localPath) || !isValidRemotePath(remotePath)) {
        return Result<std::string>::err("invalid_path", "Invalid source or destination path.");
    }
    auto args = baseArgs(serial);
    args.push_back("push");
    args.push_back(localPath);
    args.push_back(remotePath);
    return exec(args, 120);
}

Result<std::string> AdbClient::pullFile(const std::string& serial, const std::string& remotePath, const std::string& localPath) const {
    if (!isValidRemotePath(remotePath) || !isSafeToken(localPath)) {
        return Result<std::string>::err("invalid_path", "Invalid source or destination path.");
    }
    auto args = baseArgs(serial);
    args.push_back("pull");
    args.push_back(remotePath);
    args.push_back(localPath);
    return exec(args, 120);
}

Result<std::string> AdbClient::makeDir(const std::string& serial, const std::string& remoteDir) const {
    if (!isValidRemotePath(remoteDir)) {
        return Result<std::string>::err("invalid_path", "Invalid remote directory.");
    }
    auto args = baseArgs(serial);
    args.push_back("shell");
    args.push_back("mkdir");
    args.push_back("-p");
    args.push_back(remoteDir);
    return exec(args, 15);
}

Result<std::string> AdbClient::removeFile(const std::string& serial, const std::string& remotePath) const {
    if (!isValidRemotePath(remotePath) || remotePath == "/") {
        return Result<std::string>::err("invalid_path", "Refusing unsafe remote deletion path.");
    }
    auto args = baseArgs(serial);
    args.push_back("shell");
    args.push_back("rm");
    args.push_back("-f");
    args.push_back(remotePath);
    return exec(args, 15);
}

Result<std::string> AdbClient::logcatDump(const std::string& serial, std::uint32_t maxLines) const {
    auto args = baseArgs(serial);
    args.push_back("logcat");
    args.push_back("-d");
    args.push_back("-t");
    args.push_back(std::to_string(std::clamp<std::uint32_t>(maxLines, 10, 5000)));
    return exec(args, 15);
}

Result<std::string> AdbClient::deviceInfo(const std::string& serial) const {
    auto args = baseArgs(serial);
    args.push_back("shell");
    args.push_back("getprop");
    args.push_back("ro.build.version.release");
    return exec(args, 10);
}

Result<std::string> AdbClient::runSafeCommand(const std::string& serial, const std::vector<std::string>& argv) const {
    if (argv.empty()) {
        return Result<std::string>::err("empty_command", "No ADB command arguments provided.");
    }
    for (const auto& a : argv) {
        if (!isSafeToken(a)) {
            return Result<std::string>::err("invalid_arg", "Command argument contains control characters.");
        }
    }
    auto args = baseArgs(serial);
    args.insert(args.end(), argv.begin(), argv.end());
    return exec(args, 30);
}

} // namespace a2d
