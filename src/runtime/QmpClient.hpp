#pragma once

#include "core/Result.hpp"

#include <chrono>
#include <cstdint>
#include <string>

namespace a2d {

struct QmpStatus {
    bool running = false;
    std::string state;
    std::string rawJson;
};

class QmpClient {
public:
    QmpClient() = default;
    ~QmpClient();

    QmpClient(const QmpClient&) = delete;
    QmpClient& operator=(const QmpClient&) = delete;

    // On Linux: Unix domain socket path. On Windows: named pipe path (\\.\pipe\...).
    Result<void> connect(const std::string& endpoint,
                         std::chrono::milliseconds timeout = std::chrono::seconds(5));
    void disconnect() noexcept;
    [[nodiscard]] bool isConnected() const noexcept;

    Result<std::string> execute(const std::string& commandJson,
                                std::chrono::milliseconds timeout = std::chrono::seconds(3));

    Result<QmpStatus> queryStatus();
    Result<void> systemPowerdown();
    Result<void> systemReset();
    Result<void> quit();

    [[nodiscard]] const std::string& greeting() const noexcept { return greeting_; }

private:
    Result<std::string> readLine(std::chrono::milliseconds timeout);
    Result<void> writeAll(const std::string& data, std::chrono::milliseconds timeout);
    Result<std::string> readResponseSkippingEvents(std::chrono::milliseconds timeout);

    std::string readBuffer_;
    std::string greeting_;

#ifdef _WIN32
    void* pipeHandle_ = nullptr;
#else
    int fd_ = -1;
#endif
};

} // namespace a2d
