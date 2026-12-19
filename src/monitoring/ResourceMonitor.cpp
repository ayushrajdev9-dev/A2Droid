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
std::uint64_t parseProcStatusKiB(const std::string& path, const char* key) {
    std::ifstream in(path);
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

std::uint64_t readProcCpuTicks(const std::string& path) {
    std::ifstream in(path);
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
    try {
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
    } catch (...) {
        return 0;
    }
    return utime + stime;
}

void readSystemMemKiB(std::uint64_t& totalKiB, std::uint64_t& availableKiB,
                      std::uint64_t& swapTotalKiB, std::uint64_t& swapFreeKiB,
                      std::uint64_t& committedKiB) {
    totalKiB = 0;
    availableKiB = 0;
    swapTotalKiB = 0;
    swapFreeKiB = 0;
    committedKiB = 0;
    std::ifstream in("/proc/meminfo");
    std::string line;
    while (std::getline(in, line)) {
        if (line.rfind("MemTotal:", 0) == 0) {
            std::istringstream iss(line.substr(9));
            iss >> totalKiB;
        } else if (line.rfind("MemAvailable:", 0) == 0) {
            std::istringstream iss(line.substr(13));
            iss >> availableKiB;
        } else if (line.rfind("SwapTotal:", 0) == 0) {
            std::istringstream iss(line.substr(10));
            iss >> swapTotalKiB;
        } else if (line.rfind("SwapFree:", 0) == 0) {
            std::istringstream iss(line.substr(9));
            iss >> swapFreeKiB;
        } else if (line.rfind("Committed_AS:", 0) == 0) {
            std::istringstream iss(line.substr(13));
            iss >> committedKiB;
        }
    }
}
#endif

} // namespace

ResourceMonitor::ResourceMonitor()
    : lastSampleTime_(std::chrono::steady_clock::now()),
      logicalCores_(std::max(1U, std::thread::hardware_concurrency())) {}

ResourceSnapshot ResourceMonitor::sample(std::int64_t guestPid) {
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
    }

    if (guestPid > 0) {
        HANDLE gh = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ, FALSE, static_cast<DWORD>(guestPid));
        if (gh != nullptr) {
            PROCESS_MEMORY_COUNTERS gpmc{};
            if (GetProcessMemoryInfo(gh, &gpmc, sizeof(gpmc))) {
                snap.guestRunning = true;
                snap.guestRssKiB = gpmc.WorkingSetSize / 1024;
            }
            FILETIME gc{}, ge{}, gk{}, gu{};
            if (GetProcessTimes(gh, &gc, &ge, &gk, &gu)) {
                ULARGE_INTEGER k{}, u{};
                k.LowPart = gk.dwLowDateTime;
                k.HighPart = gk.dwHighDateTime;
                u.LowPart = gu.dwLowDateTime;
                u.HighPart = gu.dwHighDateTime;
                const std::uint64_t gticks = k.QuadPart + u.QuadPart;
                if (hasPrev_ && guestPid == lastGuestPid_) {
                    const double wallNs = std::chrono::duration<double, std::nano>(now - lastSampleTime_).count();
                    if (wallNs > 0.0 && gticks >= lastGuestTicks_) {
                        const double procNs = static_cast<double>(gticks - lastGuestTicks_) * 100.0;
                        snap.guestCpuPercent = (procNs / wallNs) * 100.0 / static_cast<double>(logicalCores_);
                    }
                }
                lastGuestTicks_ = gticks;
                lastGuestPid_ = guestPid;
            }
            CloseHandle(gh);
        }
    } else {
        lastGuestPid_ = 0;
        lastGuestTicks_ = 0;
    }
    lastSampleTime_ = now;
    hasPrev_ = true;
#else
    snap.hostProcessRssKiB = parseProcStatusKiB("/proc/self/status", "VmRSS:");
    snap.hostProcessPeakRssKiB = parseProcStatusKiB("/proc/self/status", "VmHWM:");
    readSystemMemKiB(snap.systemTotalRamKiB, snap.systemAvailableRamKiB,
                     snap.systemSwapTotalKiB, snap.systemSwapFreeKiB,
                     snap.systemCommittedAsKiB);

    const std::uint64_t ticks = readProcCpuTicks("/proc/self/stat");
    const long hz = ::sysconf(_SC_CLK_TCK);
    const double wallSec = std::chrono::duration<double>(now - lastSampleTime_).count();
    if (hasPrev_ && hz > 0 && wallSec > 0.0 && ticks >= lastProcTicks_) {
        const double procSec = static_cast<double>(ticks - lastProcTicks_) / static_cast<double>(hz);
        snap.hostProcessCpuPercent = (procSec / wallSec) * 100.0 / static_cast<double>(logicalCores_);
    }
    lastProcTicks_ = ticks;

    if (guestPid > 0) {
        const std::string base = "/proc/" + std::to_string(guestPid);
        const std::uint64_t gRss = parseProcStatusKiB(base + "/status", "VmRSS:");
        if (gRss > 0) {
            snap.guestRunning = true;
            snap.guestRssKiB = gRss;
            const std::uint64_t gTicks = readProcCpuTicks(base + "/stat");
            if (hasPrev_ && guestPid == lastGuestPid_ && hz > 0 && wallSec > 0.0 && gTicks >= lastGuestTicks_) {
                const double procSec = static_cast<double>(gTicks - lastGuestTicks_) / static_cast<double>(hz);
                snap.guestCpuPercent = (procSec / wallSec) * 100.0 / static_cast<double>(logicalCores_);
            }
            lastGuestTicks_ = gTicks;
            lastGuestPid_ = guestPid;
        }
    } else {
        lastGuestPid_ = 0;
        lastGuestTicks_ = 0;
    }

    lastSampleTime_ = now;
    hasPrev_ = true;
#endif

    return snap;
}

} // namespace a2d
