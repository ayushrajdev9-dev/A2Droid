#include "monitoring/ResourceMonitor.hpp"

#include <algorithm>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#else
#include <unistd.h>
#endif

namespace a2d {
namespace {

#ifndef _WIN32
std::uint64_t parseProcStatusKiB(const char* key) {
    std::ifstream in("/proc/self/status");
    std::string line;
    const std::string prefix(key);
    while (std::getline(in, line)) {
        if (line.rfind(prefix, 0) == 0) {
            std::istringstream iss(line.substr(prefix.size()));
            std::uint64_t val = 0;
            iss >> val;
            return val;
        }
    }
    return 0;
}

std::uint64_t readSelfCpuTicks() {
    std::ifstream in("/proc/self/stat");
    std::string content;
    std::getline(in, content);
    const auto closeParen = content.rfind(')');
    if (closeParen == std::string::npos) {
        return 0;
    }
    std::istringstream iss(content.substr(closeParen + 2));
    std::string token;
    std::uint64_t utime = 0;
    std::uint64_t stime = 0;
    // After ')': field 3=state is index 0, field 14=utime is index 11, field 15=stime is index 12.
    for (int i = 0; i < 13; ++i) {
        if (!(iss >> token)) {
            return 0;
        }
        if (i == 11) {
            utime = std::stoull(token);
        } else if (i == 12) {
            stime = std::stoull(token);
        }
    }
    return utime + stime;
}

void readSystemMemKiB(std::uint64_t& totalKiB, std::uint64_t& availableKiB) {
    totalKiB = 0;
    availableKiB = 0;
    std::ifstream in("/proc/meminfo");
    std::string line;
    while (std::getline(in, line)) {
        if (line.rfind("MemTotal:", 0) == 0) {
            std::istringstream iss(line.substr(9));
            iss >> totalKiB;
        } else if (line.rfind("MemAvailable:", 0) == 0) {
            std::istringstream iss(line.substr(13));
            iss >> availableKiB;
        }
        if (totalKiB > 0 && availableKiB > 0) {
            break;
        }
    }
}
#endif

} // namespace

ResourceMonitor::ResourceMonitor()
    : lastSampleTime_(std::chrono::steady_clock::now()),
      logicalCores_(std::max(1U, std::thread::hardware_concurrency())) {}

ResourceSnapshot ResourceMonitor::sample() {
    ResourceSnapshot snap;
    const auto now = std::chrono::steady_clock::now();

#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS pmc{};
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) {
        snap.hostProcessRssKiB = pmc.WorkingSetSize / 1024;
        snap.hostProcessPeakRssKiB = pmc.PeakWorkingSetSize / 1024;
    }

    MEMORYSTATUSEX mem{};
    mem.dwLength = sizeof(mem);
    if (GlobalMemoryStatusEx(&mem)) {
        snap.systemTotalRamKiB = mem.ullTotalPhys / 1024;
        snap.systemAvailableRamKiB = mem.ullAvailPhys / 1024;
    }

    FILETIME creation{}, exit{}, kernel{}, user{};
    if (GetProcessTimes(GetCurrentProcess(), &creation, &exit, &kernel, &user)) {
        ULARGE_INTEGER k{}, u{};
        k.LowPart = kernel.dwLowDateTime;
        k.HighPart = kernel.dwHighDateTime;
        u.LowPart = user.dwLowDateTime;
        u.HighPart = user.dwHighDateTime;
        const std::uint64_t ticks = k.QuadPart + u.QuadPart; // 100ns units
        if (hasPrev_) {
            const double wallNs = std::chrono::duration<double, std::nano>(now - lastSampleTime_).count();
            if (wallNs > 0.0 && ticks >= lastProcTicks_) {
                const double procNs = static_cast<double>(ticks - lastProcTicks_) * 100.0;
                snap.hostProcessCpuPercent = (procNs / wallNs) * 100.0 / static_cast<double>(logicalCores_);
            }
        }
        lastProcTicks_ = ticks;
        lastSampleTime_ = now;
        hasPrev_ = true;
    }
#else
    snap.hostProcessRssKiB = parseProcStatusKiB("VmRSS:");
    snap.hostProcessPeakRssKiB = parseProcStatusKiB("VmHWM:");
    readSystemMemKiB(snap.systemTotalRamKiB, snap.systemAvailableRamKiB);

    const std::uint64_t ticks = readSelfCpuTicks();
    const long hz = ::sysconf(_SC_CLK_TCK);
    if (hasPrev_ && hz > 0) {
        const double wallSec = std::chrono::duration<double>(now - lastSampleTime_).count();
        if (wallSec > 0.0 && ticks >= lastProcTicks_) {
            const double procSec = static_cast<double>(ticks - lastProcTicks_) / static_cast<double>(hz);
            snap.hostProcessCpuPercent = (procSec / wallSec) * 100.0 / static_cast<double>(logicalCores_);
        }
    }
    lastProcTicks_ = ticks;
    lastSampleTime_ = now;
    hasPrev_ = true;
#endif

    return snap;
}

} // namespace a2d
