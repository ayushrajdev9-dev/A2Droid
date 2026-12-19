#include "runtime/QmpClient.hpp"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <thread>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#endif

namespace a2d {
namespace {

constexpr std::size_t kMaxQmpLineBytes = 128 * 1024;

std::string extractJsonStringField(const std::string& json, const std::string& key) {
    const std::string pattern = "\"" + key + "\"";
    auto pos = json.find(pattern);
    if (pos == std::string::npos) {
        return {};
    }
    pos = json.find(':', pos + pattern.size());
    if (pos == std::string::npos) {
        return {};
    }
    pos = json.find('"', pos + 1);
    if (pos == std::string::npos) {
        return {};
    }
    const auto end = json.find('"', pos + 1);
    if (end == std::string::npos) {
        return {};
    }
    return json.substr(pos + 1, end - pos - 1);
}

bool extractJsonBoolField(const std::string& json, const std::string& key, bool& out) {
    const std::string pattern = "\"" + key + "\"";
    auto pos = json.find(pattern);
    if (pos == std::string::npos) {
        return false;
    }
    pos = json.find(':', pos + pattern.size());
    if (pos == std::string::npos) {
        return false;
    }
    ++pos;
    while (pos < json.size() && (json[pos] == ' ' || json[pos] == '\t')) {
        ++pos;
    }
    if (json.compare(pos, 4, "true") == 0) {
        out = true;
        return true;
    }
    if (json.compare(pos, 5, "false") == 0) {
        out = false;
        return true;
    }
    return false;
}

} // namespace

QmpClient::~QmpClient() {
    disconnect();
}

bool QmpClient::isConnected() const noexcept {
#ifdef _WIN32
    return pipeHandle_ != nullptr;
#else
    return fd_ >= 0;
#endif
}

void QmpClient::disconnect() noexcept {
#ifdef _WIN32
    if (pipeHandle_ != nullptr) {
        CloseHandle(static_cast<HANDLE>(pipeHandle_));
        pipeHandle_ = nullptr;
    }
#else
    if (fd_ >= 0) {
        ::close(fd_);
        fd_ = -1;
    }
#endif
    readBuffer_.clear();
}

Result<void> QmpClient::connect(const std::string& endpoint, std::chrono::milliseconds timeout) {
    disconnect();
    if (endpoint.empty()) {
        return Result<void>::err("invalid_endpoint", "QMP endpoint path is empty.");
    }

    const auto deadline = std::chrono::steady_clock::now() + timeout;

#ifdef _WIN32
    HANDLE pipe = INVALID_HANDLE_VALUE;
    while (std::chrono::steady_clock::now() < deadline) {
        pipe = CreateFileA(endpoint.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        if (pipe != INVALID_HANDLE_VALUE) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    if (pipe == INVALID_HANDLE_VALUE) {
        return Result<void>::err("connect_failed", "Failed to connect to QMP pipe: " + endpoint);
    }
    pipeHandle_ = pipe;
#else
    struct sockaddr_un addr{};
    if (endpoint.size() >= sizeof(addr.sun_path)) {
        return Result<void>::err("invalid_endpoint", "QMP Unix socket path too long.");
    }
    addr.sun_family = AF_UNIX;
    std::strncpy(addr.sun_path, endpoint.c_str(), sizeof(addr.sun_path) - 1);

    int sock = -1;
    std::string lastErr;
    while (std::chrono::steady_clock::now() < deadline) {
        sock = ::socket(AF_UNIX, SOCK_STREAM, 0);
        if (sock < 0) {
            lastErr = std::strerror(errno);
            break;
        }
        if (::connect(sock, reinterpret_cast<struct sockaddr*>(&addr), sizeof(addr)) == 0) {
            break;
        }
        lastErr = std::strerror(errno);
        ::close(sock);
        sock = -1;
        std::this_thread::sleep_for(std::chrono::milliseconds(40));
    }

    if (sock < 0) {
        return Result<void>::err("connect_failed", "Failed to connect to QMP socket " + endpoint + ": " + lastErr);
    }
    (void)::fcntl(sock, F_SETFD, FD_CLOEXEC);
    fd_ = sock;
#endif

    const auto remaining = std::max(
        std::chrono::milliseconds(200),
        std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now())
    );

    auto greet = readLine(remaining);
    if (!greet) {
        disconnect();
        return Result<void>::err(greet.error());
    }
    if (greet.value().find("\"QMP\"") == std::string::npos) {
        disconnect();
        return Result<void>::err("protocol_error", "Unexpected QMP greeting: " + greet.value());
    }
    greeting_ = std::move(greet.value());

    auto caps = execute("{\"execute\":\"qmp_capabilities\"}", remaining);
    if (!caps) {
        disconnect();
        return Result<void>::err(caps.error());
    }
    return Result<void>::ok();
}

Result<std::string> QmpClient::readLine(std::chrono::milliseconds timeout) {
    if (!isConnected()) {
        return Result<std::string>::err("not_connected", "QMP client is not connected.");
    }

    const auto deadline = std::chrono::steady_clock::now() + timeout;
    for (;;) {
        const auto nl = readBuffer_.find('\n');
        if (nl != std::string::npos) {
            std::string line = readBuffer_.substr(0, nl);
            readBuffer_.erase(0, nl + 1);
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            return Result<std::string>::ok(std::move(line));
        }

        if (readBuffer_.size() > kMaxQmpLineBytes) {
            return Result<std::string>::err("protocol_error", "QMP message exceeded size limit.");
        }

        const auto now = std::chrono::steady_clock::now();
        if (now >= deadline) {
            return Result<std::string>::err("timeout", "Timed out waiting for QMP response.");
        }
        const int waitMs = static_cast<int>(
            std::clamp<std::int64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now).count(), 1, 200)
        );

#ifdef _WIN32
        HANDLE pipe = static_cast<HANDLE>(pipeHandle_);
        DWORD avail = 0;
        if (!PeekNamedPipe(pipe, nullptr, 0, nullptr, &avail, nullptr)) {
            return Result<std::string>::err("io_error", "QMP pipe closed.");
        }
        if (avail == 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(std::min(waitMs, 25)));
            continue;
        }
        char buf[4096];
        DWORD readBytes = 0;
        if (!ReadFile(pipe, buf, sizeof(buf), &readBytes, nullptr) || readBytes == 0) {
            return Result<std::string>::err("io_error", "QMP pipe read failed.");
        }
        readBuffer_.append(buf, readBytes);
#else
        struct pollfd pfd{fd_, POLLIN | POLLHUP | POLLERR, 0};
        const int pr = ::poll(&pfd, 1, waitMs);
        if (pr < 0) {
            if (errno == EINTR) {
                continue;
            }
            return Result<std::string>::err("io_error", std::string("QMP poll failed: ") + std::strerror(errno));
        }
        if (pr == 0) {
            continue;
        }
        char buf[4096];
        const ssize_t n = ::read(fd_, buf, sizeof(buf));
        if (n > 0) {
            readBuffer_.append(buf, static_cast<std::size_t>(n));
        } else if (n == 0) {
            return Result<std::string>::err("eof", "QMP socket closed by peer.");
        } else if (errno != EINTR && errno != EAGAIN && errno != EWOULDBLOCK) {
            return Result<std::string>::err("io_error", std::string("QMP read failed: ") + std::strerror(errno));
        }
#endif
    }
}

Result<void> QmpClient::writeAll(const std::string& data, std::chrono::milliseconds timeout) {
    if (!isConnected()) {
        return Result<void>::err("not_connected", "QMP client is not connected.");
    }

    const auto deadline = std::chrono::steady_clock::now() + timeout;
    std::size_t sent = 0;
    while (sent < data.size()) {
        if (std::chrono::steady_clock::now() >= deadline) {
            return Result<void>::err("timeout", "Timed out writing to QMP endpoint.");
        }
#ifdef _WIN32
        DWORD written = 0;
        if (!WriteFile(static_cast<HANDLE>(pipeHandle_), data.data() + sent,
                       static_cast<DWORD>(data.size() - sent), &written, nullptr)) {
            return Result<void>::err("io_error", "QMP pipe write failed.");
        }
        sent += written;
#else
        const ssize_t n = ::write(fd_, data.data() + sent, data.size() - sent);
        if (n > 0) {
            sent += static_cast<std::size_t>(n);
        } else if (n < 0 && errno == EINTR) {
            continue;
        } else {
            return Result<void>::err("io_error", std::string("QMP write failed: ") + std::strerror(errno));
        }
#endif
    }
    return Result<void>::ok();
}

Result<std::string> QmpClient::readResponseSkippingEvents(std::chrono::milliseconds timeout) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    for (int i = 0; i < 64; ++i) {
        const auto rem = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now());
        if (rem.count() <= 0) {
            return Result<std::string>::err("timeout", "Timed out waiting for QMP command reply.");
        }
        auto line = readLine(rem);
        if (!line) {
            return line;
        }
        if (line.value().find("\"event\"") != std::string::npos) {
            continue;
        }
        if (line.value().find("\"error\"") != std::string::npos) {
            const std::string desc = extractJsonStringField(line.value(), "desc");
            return Result<std::string>::err("qmp_error", desc.empty() ? line.value() : desc);
        }
        return line;
    }
    return Result<std::string>::err("protocol_error", "Too many consecutive QMP events without response.");
}

Result<std::string> QmpClient::execute(const std::string& commandJson, std::chrono::milliseconds timeout) {
    std::string payload = commandJson;
    if (payload.empty() || payload.back() != '\n') {
        payload.push_back('\n');
    }
    auto wr = writeAll(payload, timeout);
    if (!wr) {
        return Result<std::string>::err(wr.error());
    }
    return readResponseSkippingEvents(timeout);
}

Result<QmpStatus> QmpClient::queryStatus() {
    auto res = execute("{\"execute\":\"query-status\"}");
    if (!res) {
        return Result<QmpStatus>::err(res.error());
    }
    QmpStatus st;
    st.rawJson = res.value();
    (void)extractJsonBoolField(st.rawJson, "running", st.running);
    st.state = extractJsonStringField(st.rawJson, "status");
    return Result<QmpStatus>::ok(std::move(st));
}

Result<void> QmpClient::systemPowerdown() {
    auto res = execute("{\"execute\":\"system_powerdown\"}");
    if (!res) {
        return Result<void>::err(res.error());
    }
    return Result<void>::ok();
}

Result<void> QmpClient::systemReset() {
    auto res = execute("{\"execute\":\"system_reset\"}");
    if (!res) {
        return Result<void>::err(res.error());
    }
    return Result<void>::ok();
}

Result<void> QmpClient::quit() {
    auto res = execute("{\"execute\":\"quit\"}");
    if (!res && res.error().code != "eof") {
        return Result<void>::err(res.error());
    }
    return Result<void>::ok();
}

} // namespace a2d
