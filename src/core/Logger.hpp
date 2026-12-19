#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <fstream>
#include <functional>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace a2d {

enum class LogLevel : std::uint8_t {
    Debug = 0,
    Info = 1,
    Warn = 2,
    Error = 3
};

struct LogEntry {
    std::string timestamp;
    LogLevel level = LogLevel::Info;
    std::string component;
    std::string message;
};

[[nodiscard]] const char* toString(LogLevel level) noexcept;

class Logger {
public:
    using Callback = std::function<void(const LogEntry&)>;

    static Logger& instance();

    void setMinLevel(LogLevel level) noexcept;
    [[nodiscard]] LogLevel minLevel() const noexcept;

    bool setLogFile(const std::string& path);
    void closeLogFile();

    void setMaxEntries(std::size_t maxEntries);
    void log(LogLevel level, std::string_view component, std::string_view message);

    std::uint64_t addListener(Callback cb);
    void removeListener(std::uint64_t id);

    [[nodiscard]] std::vector<LogEntry> recentEntries() const;
    void clear();

private:
    Logger() = default;
    ~Logger() = default;

    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;

    static std::string currentTimestamp();

    std::atomic<LogLevel> minLevel_{LogLevel::Info};
    mutable std::mutex mutex_;
    std::deque<LogEntry> buffer_;
    std::size_t maxEntries_ = 1000;
    std::ofstream file_;
    std::uint64_t nextListenerId_ = 1;
    std::unordered_map<std::uint64_t, Callback> listeners_;
};

#define A2D_LOG_DEBUG(component, msg) ::a2d::Logger::instance().log(::a2d::LogLevel::Debug, (component), (msg))
#define A2D_LOG_INFO(component, msg)  ::a2d::Logger::instance().log(::a2d::LogLevel::Info, (component), (msg))
#define A2D_LOG_WARN(component, msg)  ::a2d::Logger::instance().log(::a2d::LogLevel::Warn, (component), (msg))
#define A2D_LOG_ERROR(component, msg) ::a2d::Logger::instance().log(::a2d::LogLevel::Error, (component), (msg))

} // namespace a2d
