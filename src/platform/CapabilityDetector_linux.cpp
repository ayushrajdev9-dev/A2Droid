#include "platform/CapabilityDetector.hpp"

#include "process/ProcessRunner.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <sys/utsname.h>
#include <thread>
#include <unistd.h>

#ifdef A2DROID_HAVE_ZLIB
#include <zlib.h>
#endif

namespace a2d {
namespace {

namespace fs = std::filesystem;

std::string readTextFile(const std::string& path) {
    std::ifstream in(path);
    if (!in.is_open()) {
        return {};
    }
    std::ostringstream oss;
    oss << in.rdbuf();
    return oss.str();
}

std::string readFirstLine(const std::string& text) {
    const auto nl = text.find('\n');
    std::string line = (nl == std::string::npos) ? text : text.substr(0, nl);
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) {
        line.pop_back();
    }
    return line;
}

std::string readKernelConfig(const std::string& release) {
#ifdef A2DROID_HAVE_ZLIB
    if (gzFile gz = ::gzopen("/proc/config.gz", "rb"); gz != nullptr) {
        std::string out;
        char buf[8192];
        int n = 0;
        while ((n = ::gzread(gz, buf, sizeof(buf))) > 0) {
            out.append(buf, static_cast<std::size_t>(n));
            if (out.size() > 2 * 1024 * 1024) {
                break;
            }
        }
        ::gzclose(gz);
        if (!out.empty()) {
            return out;
        }
    }
#endif
    const std::string bootCfg = "/boot/config-" + release;
    if (std::string content = readTextFile(bootCfg); !content.empty()) {
        return content;
    }
    return {};
}

bool configEnabled(const std::string& kconfig, const std::string& key) {
    const std::string needleY = key + "=y";
    const std::string needleM = key + "=m";
    std::istringstream iss(kconfig);
    std::string line;
    while (std::getline(iss, line)) {
        if (line == needleY || line == needleM) {
            return true;
        }
    }
    return false;
}

std::string detectOsName() {
    const std::string osRelease = readTextFile("/etc/os-release");
    std::istringstream iss(osRelease);
    std::string line;
    while (std::getline(iss, line)) {
        if (line.rfind("PRETTY_NAME=", 0) == 0) {
            std::string val = line.substr(12);
            if (val.size() >= 2 && val.front() == '"' && val.back() == '"') {
                val = val.substr(1, val.size() - 2);
            }
            return val;
        }
    }
    return "Linux";
}

std::string detectCpuModel() {
    const std::string cpuinfo = readTextFile("/proc/cpuinfo");
    std::istringstream iss(cpuinfo);
    std::string line;
    while (std::getline(iss, line)) {
        if (line.rfind("model name", 0) == 0) {
            const auto colon = line.find(':');
            if (colon != std::string::npos) {
                std::string val = line.substr(colon + 1);
                while (!val.empty() && val.front() == ' ') {
                    val.erase(val.begin());
                }
                return val;
            }
        }
    }
    return "Unknown CPU";
}

void detectMemory(std::uint64_t& totalMiB, std::uint64_t& availMiB) {
    totalMiB = 0;
    availMiB = 0;
    const std::string meminfo = readTextFile("/proc/meminfo");
    std::istringstream iss(meminfo);
    std::string line;
    while (std::getline(iss, line)) {
        if (line.rfind("MemTotal:", 0) == 0) {
            std::istringstream ls(line.substr(9));
            std::uint64_t kib = 0;
            ls >> kib;
            totalMiB = kib / 1024;
        } else if (line.rfind("MemAvailable:", 0) == 0) {
            std::istringstream ls(line.substr(13));
            std::uint64_t kib = 0;
            ls >> kib;
            availMiB = kib / 1024;
        }
    }
}

bool filesystemRegistered(const std::string& fsName) {
    const std::string content = readTextFile("/proc/filesystems");
    std::istringstream iss(content);
    std::string line;
    while (std::getline(iss, line)) {
        std::istringstream ls(line);
        std::string col1, col2;
        ls >> col1 >> col2;
        if (col1 == fsName || col2 == fsName) {
            return true;
        }
    }
    return false;
}

bool binderfsMounted() {
    const std::string mounts = readTextFile("/proc/mounts");
    std::istringstream iss(mounts);
    std::string line;
    while (std::getline(iss, line)) {
        std::istringstream ls(line);
        std::string dev, mnt, type;
        ls >> dev >> mnt >> type;
        if (type == "binder") {
            return true;
        }
    }
    return false;
}

bool checkPathReadableWritable(const char* path) {
    return ::access(path, R_OK | W_OK) == 0;
}

std::string detectGpuSummary() {
    std::error_code ec;
    const fs::path drmDir("/sys/class/drm");
    if (!fs::exists(drmDir, ec)) {
        return "DRM unavailable";
    }
    for (const auto& entry : fs::directory_iterator(drmDir, ec)) {
        const std::string name = entry.path().filename().string();
        if (name.rfind("renderD", 0) != 0) {
            continue;
        }
        const fs::path devPath = entry.path() / "device";
        const std::string vendor = readFirstLine(readTextFile((devPath / "vendor").string()));
        const std::string device = readFirstLine(readTextFile((devPath / "device").string()));
        std::string driver = "unknown";
        const fs::path drvLink = devPath / "driver";
        if (fs::is_symlink(drvLink, ec)) {
            driver = fs::read_symlink(drvLink, ec).filename().string();
        }
        return name + " (vendor=" + (vendor.empty() ? "?" : vendor) +
               " device=" + (device.empty() ? "?" : device) +
               " driver=" + driver + ")";
    }
    return "No render node found";
}

std::vector<std::string> detectVulkanIcds() {
    std::vector<std::string> icds;
    std::error_code ec;
    for (const char* dir : {"/usr/share/vulkan/icd.d", "/etc/vulkan/icd.d"}) {
        const fs::path p(dir);
        if (!fs::exists(p, ec)) {
            continue;
        }
        for (const auto& entry : fs::directory_iterator(p, ec)) {
            if (entry.path().extension() == ".json") {
                icds.push_back(entry.path().filename().string());
            }
        }
    }
    std::sort(icds.begin(), icds.end());
    icds.erase(std::unique(icds.begin(), icds.end()), icds.end());
    return icds;
}

std::string queryToolVersion(const std::string& path, const std::vector<std::string>& args) {
    if (path.empty()) {
        return {};
    }
    auto res = ProcessRunner::run(path, args, std::chrono::seconds(2), 4096);
    if (!res || res.value().timedOut || res.value().exitCode != 0) {
        return {};
    }
    return readFirstLine(res.value().stdoutData.empty() ? res.value().stderrData : res.value().stdoutData);
}

void pushCheck(HostCapabilities& caps, std::string id, std::string name, CapabilityStatus status, std::string detail) {
    caps.checks.push_back({std::move(id), std::move(name), status, std::move(detail)});
}

} // namespace

HostCapabilities CapabilityDetector::detect() {
    HostCapabilities caps;
    caps.osName = detectOsName();
    caps.cpuModel = detectCpuModel();
    caps.logicalCores = std::max(1U, std::thread::hardware_concurrency());
    detectMemory(caps.totalRamMiB, caps.availableRamMiB);

    struct utsname uts{};
    if (::uname(&uts) == 0) {
        caps.kernelVersion = uts.release;
        caps.architecture = uts.machine;
    }

    const std::string kconfig = readKernelConfig(caps.kernelVersion);
    std::error_code ec;

    // Binder IPC & binderfs
    caps.hasBinderDevices = fs::exists("/dev/binder", ec) &&
                            fs::exists("/dev/hwbinder", ec) &&
                            fs::exists("/dev/vndbinder", ec);
    caps.hasBinderFsSupport = filesystemRegistered("binder") ||
                              configEnabled(kconfig, "CONFIG_ANDROID_BINDER_IPC") ||
                              configEnabled(kconfig, "CONFIG_ANDROID_BINDER_IPC_RUST");
    caps.hasBinderFsMounted = binderfsMounted() || fs::exists("/dev/binderfs/binder-control", ec);

    // Namespaces & cgroups
    if (fs::exists("/proc/sys/kernel/unprivileged_userns_clone", ec)) {
        const std::string v = readFirstLine(readTextFile("/proc/sys/kernel/unprivileged_userns_clone"));
        caps.hasUserNamespaces = (v == "1");
    } else if (!kconfig.empty()) {
        caps.hasUserNamespaces = configEnabled(kconfig, "CONFIG_USER_NS");
    } else {
        caps.hasUserNamespaces = fs::exists("/proc/self/ns/user", ec);
    }

    caps.hasCgroupsV2 = fs::exists("/sys/fs/cgroup/cgroup.controllers", ec);
    caps.hasOverlayFs = filesystemRegistered("overlay") || configEnabled(kconfig, "CONFIG_OVERLAY_FS");
    caps.hasSquashFs = filesystemRegistered("squashfs") || configEnabled(kconfig, "CONFIG_SQUASHFS");

    // Display servers
    const char* wayland = std::getenv("WAYLAND_DISPLAY");
    const char* display = std::getenv("DISPLAY");
    caps.hasWayland = (wayland != nullptr && wayland[0] != '\0');
    caps.hasX11 = (display != nullptr && display[0] != '\0');

    // KVM
    caps.hasKvm = fs::exists("/dev/kvm", ec) && checkPathReadableWritable("/dev/kvm");

    // GPU & Vulkan
    caps.hasRenderNode = fs::exists("/dev/dri/renderD128", ec);
    caps.gpuInfo = detectGpuSummary();
    caps.vulkanIcds = detectVulkanIcds();
    caps.hasVulkanLoader = fs::exists("/usr/lib/libvulkan.so.1", ec) ||
                           fs::exists("/usr/lib/x86_64-linux-gnu/libvulkan.so.1", ec) ||
                           fs::exists("/usr/lib64/libvulkan.so.1", ec) ||
                           !caps.vulkanIcds.empty();

    // Tools via PATH
    caps.adbPath = ProcessRunner::findInPath("adb");
    caps.adbVersion = queryToolVersion(caps.adbPath, {"version"});
    caps.qemuPath = ProcessRunner::findInPath("qemu-system-x86_64");
    caps.qemuVersion = queryToolVersion(caps.qemuPath, {"--version"});
    caps.qemuImgPath = ProcessRunner::findInPath("qemu-img");
    caps.lxcStartPath = ProcessRunner::findInPath("lxc-start");
    caps.waydroidPath = ProcessRunner::findInPath("waydroid");

    // Aggregate readiness
    caps.containerReady = (caps.hasBinderDevices || caps.hasBinderFsMounted) &&
                          caps.hasUserNamespaces &&
                          caps.hasCgroupsV2 &&
                          caps.hasWayland &&
                          (!caps.lxcStartPath.empty() || !caps.waydroidPath.empty());
    caps.vmReady = caps.hasKvm && !caps.qemuPath.empty();

    // Detailed checks
    if (caps.hasBinderDevices || caps.hasBinderFsMounted) {
        pushCheck(caps, "binder", "Android Binder IPC", CapabilityStatus::Supported,
                  caps.hasBinderDevices ? "/dev/{binder,hwbinder,vndbinder} present" : "binderfs mounted");
    } else if (caps.hasBinderFsSupport) {
        pushCheck(caps, "binder", "Android Binder IPC", CapabilityStatus::Degraded,
                  "Kernel supports binderfs, but no binder devices are mounted");
    } else {
        pushCheck(caps, "binder", "Android Binder IPC", CapabilityStatus::Missing,
                  "No binder devices or binderfs support detected in kernel");
    }

    pushCheck(caps, "userns", "Linux User Namespaces",
              caps.hasUserNamespaces ? CapabilityStatus::Supported : CapabilityStatus::Missing,
              caps.hasUserNamespaces ? "Available" : "Disabled or unavailable");

    pushCheck(caps, "cgroups", "Cgroups v2",
              caps.hasCgroupsV2 ? CapabilityStatus::Supported : CapabilityStatus::Missing,
              caps.hasCgroupsV2 ? "/sys/fs/cgroup/cgroup.controllers present" : "cgroup v2 unified hierarchy not detected");

    pushCheck(caps, "overlay_squash", "OverlayFS / SquashFS",
              (caps.hasOverlayFs && caps.hasSquashFs) ? CapabilityStatus::Supported : CapabilityStatus::Degraded,
              std::string("overlay=") + (caps.hasOverlayFs ? "yes" : "no") +
              ", squashfs=" + (caps.hasSquashFs ? "yes" : "no"));

    pushCheck(caps, "wayland", "Wayland Session",
              caps.hasWayland ? CapabilityStatus::Supported : CapabilityStatus::Missing,
              caps.hasWayland ? std::string("WAYLAND_DISPLAY=") + wayland : "WAYLAND_DISPLAY not set");

    pushCheck(caps, "container_tools", "Container Tooling (LXC / Waydroid)",
              (!caps.lxcStartPath.empty() || !caps.waydroidPath.empty()) ? CapabilityStatus::Supported : CapabilityStatus::Missing,
              (!caps.lxcStartPath.empty() || !caps.waydroidPath.empty())
                  ? ("lxc=" + (caps.lxcStartPath.empty() ? "missing" : caps.lxcStartPath) +
                     ", waydroid=" + (caps.waydroidPath.empty() ? "missing" : caps.waydroidPath))
                  : "Neither lxc-start nor waydroid found in PATH");

    pushCheck(caps, "kvm", "KVM Virtualization",
              caps.hasKvm ? CapabilityStatus::Supported : CapabilityStatus::Missing,
              caps.hasKvm ? "/dev/kvm readable and writable" : "/dev/kvm missing or inaccessible");

    pushCheck(caps, "qemu", "QEMU (x86_64)",
              !caps.qemuPath.empty() ? CapabilityStatus::Supported : CapabilityStatus::Missing,
              !caps.qemuPath.empty() ? (caps.qemuPath + (caps.qemuVersion.empty() ? "" : " (" + caps.qemuVersion + ")"))
                                     : "qemu-system-x86_64 not found in PATH");

    pushCheck(caps, "gpu", "GPU Render Node",
              caps.hasRenderNode ? CapabilityStatus::Supported : CapabilityStatus::Missing,
              caps.gpuInfo);

    pushCheck(caps, "vulkan", "Vulkan Loader / ICDs",
              caps.hasVulkanLoader ? CapabilityStatus::Supported : CapabilityStatus::Missing,
              caps.vulkanIcds.empty() ? "No ICD JSON files detected"
                                      : (std::to_string(caps.vulkanIcds.size()) + " ICD(s) detected"));

    pushCheck(caps, "adb", "ADB Tool",
              !caps.adbPath.empty() ? CapabilityStatus::Supported : CapabilityStatus::Missing,
              !caps.adbPath.empty() ? (caps.adbPath + (caps.adbVersion.empty() ? "" : " (" + caps.adbVersion + ")"))
                                    : "adb not found in PATH");

    return caps;
}

std::string CapabilityDetector::formatReport(const HostCapabilities& caps) {
    std::ostringstream oss;
    oss << "A2Droid Host Capability Report\n"
        << "==============================\n"
        << "OS: " << caps.osName << " (" << caps.kernelVersion << ", " << caps.architecture << ")\n"
        << "CPU: " << caps.cpuModel << " (" << caps.logicalCores << " threads)\n"
        << "RAM: " << caps.availableRamMiB << " MiB available / " << caps.totalRamMiB << " MiB total\n"
        << "GPU: " << caps.gpuInfo << "\n"
        << "Container Ready: " << (caps.containerReady ? "YES" : "NO") << "\n"
        << "VM (KVM+QEMU) Ready: " << (caps.vmReady ? "YES" : "NO") << "\n\n";

    for (const auto& item : caps.checks) {
        oss << "[" << toString(item.status) << "] " << item.name << ": " << item.detail << "\n";
    }
    return oss.str();
}

} // namespace a2d
