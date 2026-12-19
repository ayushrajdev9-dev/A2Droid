#include "monitoring/ResourceMonitor.hpp"
#include "platform/CapabilityDetector.hpp"

#include <gtest/gtest.h>

TEST(CapabilityDetectorTest, ReportsRealHostInfo) {
    const auto caps = a2d::CapabilityDetector::detect();
    EXPECT_FALSE(caps.osName.empty());
    EXPECT_FALSE(caps.architecture.empty());
    EXPECT_GT(caps.logicalCores, 0U);
    EXPECT_GT(caps.totalRamMiB, 0U);
    EXPECT_FALSE(caps.checks.empty());

    const std::string report = a2d::CapabilityDetector::formatReport(caps);
    EXPECT_NE(report.find("A2Droid Host Capability Report"), std::string::npos);
}

TEST(ResourceMonitorTest, SamplesHostProcessMemory) {
    a2d::ResourceMonitor mon;
    const auto s1 = mon.sample();
    EXPECT_GT(s1.hostProcessRssKiB, 0U);
    EXPECT_GT(s1.systemTotalRamKiB, 0U);
    EXPECT_FALSE(s1.guestRunning);

    const auto s2 = mon.sample();
    EXPECT_GE(s2.hostProcessCpuPercent, 0.0);
}
