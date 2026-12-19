#include "core/Logger.hpp"

#include <chrono>
#include <ctime>
#include <filesystem>
#include <iomanip>
#include <sstream>

namespace a2d {

const char* toString(LogLevel level) noexcept {
    switch (level) {
    case LogLevel::Debug: return "DEBUG";
    case LogLevel::Info:  return "INFO";
    case LogLevel::Warn:  return "WARN";
    case LogLevel::Error: return "ERROR";
    }
    return "INFO";
}

Logger& Logger::instance() {
    static Logger logger;
    return logger;
}

void Logger::setMinLevel(LogLevel level) noexcept {
    minLevel_.store(level, std::memory_order_relaxed);
}

LogLevel Logger::minLevel() const noexcept {
    return minLevel_.load(std::memory_order_relaxed);
}

bool Logger::setLogFile(const std::string& path) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (path.empty()) {
        file_.close();
        return false;
    }

    std::error_code ec;
    const auto parent = std::filesystem::path(path).parent_path();
    if (!parent.empty()) {
        std::filesystem::create_directories(parent, ec);
        if (ec) {
            return false;
        }
    }

    std::ofstream next(path, std::ios::out | std::ios::app);
    if (!next.is_open()) {
        return false;
    }
    file_ = std::move(next);
    return true;
}

void Logger::closeLogFile() {
    std::lock_guard<std::mutex> lock(mutex_);
    file_.close();
}

void Logger::setMaxEntries(std::size_t maxEntries) {
    std::lock_guard<std::mutex> lock(mutex_);
    maxEntries_ = maxEntries == 0 ? 1 : maxEntries;
    while (buffer_.size() > maxEntries_) {
        buffer_.pop_front();
    }
}

std::string Logger::currentTimestamp() {
    using namespace std::chrono;
    const auto now = system_clock::now();
    const auto ms = duration_cast<milliseconds>(now.time_since_epoch()) % 1000;
    const std::time_t tt = system_clock::to_time_t(now);
    std::tm tmBuf{};
#ifdef _WIN32
    localtime_s(&tmBuf, &tt);
#else
    localtime_r(&tt, &tmBuf);
#endif
    std::ostringstream oss;
    oss << std::put_time(&tmBuf, "%Y-%m-%d %H:%M:%S")
        << '.' << std::setw(3) << std::setfill('0') << ms.count();
    return oss.str();
}

void Logger::log(LogLevel level, std::string_view component, std::string_view message) {
    if (static_cast<std::uint8_t>(level) <
        static_cast<std::uint8_t>(minLevel_.load(std::memory_order_relaxed))) {
        return;
    }

    LogEntry entry{
        currentTimestamp(),
        level,
        std::string(component),
        std::string(message)
    };

    std::vector<Callback> callbacksCopy;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (buffer_.size() >= maxEntries_) {
            buffer_.pop_front();
        }
        buffer_.push_back(entry);

        if (file_.is_open()) {
            file_ << entry.timestamp << " [" << toString(entry.level) << "] ["
                  << entry.component << "] " << entry.message << '\n';
            file_.flush();
        }

        callbacksCopy.reserve(listeners_.size());
        for (const auto& [_, cb] : listeners_) {
            callbacksCopy.push_back(cb);
        }
    }

    for (const auto& cb : callbacksCopy) {
        cb(entry);
    }
}

std::uint64_t Logger::addListener(Callback cb) {
    std::lock_guard<std::mutex> lock(mutex_);
    const std::uint64_t id = nextListenerId_++;
    listeners_.emplace(id, std::move(cb));
    return id;
}

void Logger::removeListener(std::uint64_t id) {
    std::lock_guard<std::mutex> lock(mutex_);
    listeners_.erase(id);
}

std::vector<LogEntry> Logger::recentEntries() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return {buffer_.begin(), buffer_.end()};
}

void Logger::clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    buffer_.clear();
}

} // namespace a2d
