#pragma once

#include <chrono>
#include <cstdint>

namespace a2d {

struct ResourceSnapshot {
    std::uint64_t hostProcessRssKiB = 0;
    std::uint64_t hostProcessPeakRssKiB = 0;
    double hostProcessCpuPercent = 0.0;

    std::uint64_t systemTotalRamKiB = 0;
    std::uint64_t systemAvailableRamKiB = 0;

    bool guestRunning = false;
    std::uint64_t guestRssKiB = 0;
    double guestCpuPercent = 0.0;
};

class ResourceMonitor {
public:
    ResourceMonitor();

    [[nodiscard]] ResourceSnapshot sample();

private:
    std::uint64_t lastProcTicks_ = 0;
    std::chrono::steady_clock::time_point lastSampleTime_;
    std::uint32_t logicalCores_ = 1;
    bool hasPrev_ = false;
};

} // namespace a2d
