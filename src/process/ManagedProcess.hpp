#pragma once

#include "core/Result.hpp"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace a2d {

struct ManagedProcessOptions {
    std::string executable;
    std::vector<std::string> args;
    std::string workingDirectory;
    std::string logComponent = "process";
    std::vector<std::pair<std::string, std::string>> envOverrides;
};

class ManagedProcess {
public:
    using ExitCallback = std::function<void(int exitCode, bool expected)>;
    using OutputCallback = std::function<void(std::string_view line, bool isStderr)>;

    ManagedProcess() = default;
    ~ManagedProcess();

    ManagedProcess(const ManagedProcess&) = delete;
    ManagedProcess& operator=(const ManagedProcess&) = delete;

    void setExitCallback(ExitCallback cb);
    void setOutputCallback(OutputCallback cb);

    Result<void> start(const ManagedProcessOptions& options);
    Result<void> stop(std::chrono::milliseconds gracePeriod = std::chrono::seconds(5));
    Result<void> sendSignalTerminate();

    [[nodiscard]] bool isRunning() const noexcept;
    [[nodiscard]] std::int64_t pid() const noexcept;
    [[nodiscard]] int lastExitCode() const noexcept;
    [[nodiscard]] std::string recentStderr() const;

private:
    void monitorLoop(std::string logComponent);
    void recordStderrLine(const std::string& line);
    void joinThreads();

    mutable std::mutex mutex_;
    ExitCallback exitCallback_;
    OutputCallback outputCallback_;

    std::atomic<bool> running_{false};
    std::atomic<bool> stopRequested_{false};
    std::atomic<std::int64_t> pid_{0};
    std::atomic<int> lastExitCode_{0};

    std::string recentStderr_;
    std::size_t maxRecentStderrBytes_ = 16 * 1024;

#ifdef _WIN32
    void* processHandle_ = nullptr;
    void* stdoutRead_ = nullptr;
    void* stderrRead_ = nullptr;
#else
    int stdoutFd_ = -1;
    int stderrFd_ = -1;
#endif
    std::thread monitorThread_;
};

} // namespace a2d
