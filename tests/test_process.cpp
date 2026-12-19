#include "process/ProcessRunner.hpp"

#include <gtest/gtest.h>

TEST(ProcessRunnerTest, CapturesStdoutWithoutShell) {
    auto res = a2d::ProcessRunner::run("echo", {"hello", "$(should_not_exec)"});
    ASSERT_TRUE(res.hasValue());
    EXPECT_FALSE(res.value().timedOut);
    EXPECT_EQ(res.value().exitCode, 0);
    EXPECT_EQ(res.value().stdoutData, "hello $(should_not_exec)\n");
}

TEST(ProcessRunnerTest, ReturnsErrorForMissingBinary) {
    auto res = a2d::ProcessRunner::run("definitely_nonexistent_binary_a2droid", {});
    EXPECT_FALSE(res.hasValue());
    EXPECT_EQ(res.error().code, "not_found");
}

TEST(ProcessRunnerTest, KillsTimedOutProcess) {
    auto res = a2d::ProcessRunner::run("sleep", {"5"}, std::chrono::milliseconds(150));
    ASSERT_TRUE(res.hasValue());
    EXPECT_TRUE(res.value().timedOut);
}
