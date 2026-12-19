#include "platform/CapabilityDetector.hpp"

#include "process/ProcessRunner.hpp"

#include <cstdlib>
#include <sstream>
#include <thread>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhvplatform.h>

namespace a2d {
namespace {

bool checkWhpxPresent() {
    WHV_CAPABILITY cap{};
    UINT32 written = 0;
    const HRESULT hr = WHvGetCapability(WHvCapabilityCodeHypervisorPresent, &cap, sizeof(cap), &written);
    return SUCCEEDED(hr) && cap.HypervisorPresent == TRUE;
}

std::string detectOsVersion() {
    return "Windows (x64)";
}

} // namespace

HostCapabilities CapabilityDetector::detect() {
    HostCapabilities caps;
    caps.osName = detectOsVersion();
    caps.architecture = "x86_64";
    caps.logicalCores = std::max(1U, std::thread::hardware_concurrency());

    MEMORYSTATUSEX mem{};
    mem.dwLength = sizeof(mem);
    if (GlobalMemoryStatusEx(&mem)) {
        caps.totalRamMiB = mem.ullTotalPhys / (1024 * 1024);
        caps.availableRamMiB = mem.ullAvailPhys / (1024 * 1024);
    }

    caps.hasWhpx = checkWhpxPresent();
    caps.adbPath = ProcessRunner::findInPath("adb");
    caps.qemuPath = ProcessRunner::findInPath("qemu-system-x86_64");
    caps.qemuImgPath = ProcessRunner::findInPath("qemu-img");
    caps.vmReady = caps.hasWhpx && !caps.qemuPath.empty();

    caps.checks.push_back({"whpx", "Windows Hypervisor Platform (WHPX)",
                           caps.hasWhpx ? CapabilityStatus::Supported : CapabilityStatus::Missing,
                           caps.hasWhpx ? "WHPX hypervisor present" : "Enable Windows Hypervisor Platform feature"});
    caps.checks.push_back({"qemu", "QEMU (x86_64)",
                           !caps.qemuPath.empty() ? CapabilityStatus::Supported : CapabilityStatus::Missing,
                           !caps.qemuPath.empty() ? caps.qemuPath : "qemu-system-x86_64.exe not found in PATH"});
    caps.checks.push_back({"adb", "ADB Tool",
                           !caps.adbPath.empty() ? CapabilityStatus::Supported : CapabilityStatus::Missing,
                           !caps.adbPath.empty() ? caps.adbPath : "adb.exe not found in PATH"});
    return caps;
}

std::string CapabilityDetector::formatReport(const HostCapabilities& caps) {
    std::ostringstream oss;
    oss << "A2Droid Host Capability Report\n"
        << "==============================\n"
        << "OS: " << caps.osName << " (" << caps.architecture << ")\n"
        << "CPU Threads: " << caps.logicalCores << "\n"
        << "RAM: " << caps.availableRamMiB << " MiB available / " << caps.totalRamMiB << " MiB total\n"
        << "VM (WHPX+QEMU) Ready: " << (caps.vmReady ? "YES" : "NO") << "\n\n";
    for (const auto& item : caps.checks) {
        oss << "[" << toString(item.status) << "] " << item.name << ": " << item.detail << "\n";
    }
    return oss.str();
}

} // namespace a2d
