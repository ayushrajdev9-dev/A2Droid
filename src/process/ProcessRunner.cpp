#include "process/ProcessRunner.hpp"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <sstream>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <cerrno>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace a2d {
namespace {

#ifndef _WIN32
struct FdGuard {
    int fd = -1;
    explicit FdGuard(int f = -1) noexcept : fd(f) {}
    ~FdGuard() { reset(); }
    FdGuard(const FdGuard&) = delete;
    FdGuard& operator=(const FdGuard&) = delete;
    FdGuard(FdGuard&& other) noexcept : fd(other.fd) { other.fd = -1; }
    FdGuard& operator=(FdGuard&& other) noexcept {
        if (this != &other) {
            reset();
            fd = other.fd;
            other.fd = -1;
        }
        return *this;
    }
    void reset(int next = -1) noexcept {
        if (fd >= 0) {
            ::close(fd);
        }
        fd = next;
    }
    int release() noexcept {
        const int tmp = fd;
        fd = -1;
        return tmp;
    }
};

void setNonBlocking(int fd) noexcept {
    const int flags = ::fcntl(fd, F_GETFL, 0);
    if (flags >= 0) {
        (void)::fcntl(fd, F_SETFL, flags | O_NONBLOCK);
    }
}

void readAvailable(int fd, std::string& target, std::size_t maxBytes, bool& eof) {
    char buf[4096];
    for (;;) {
        const ssize_t n = ::read(fd, buf, sizeof(buf));
        if (n > 0) {
            const auto count = static_cast<std::size_t>(n);
            if (target.size() < maxBytes) {
                const std::size_t keep = std::min(count, maxBytes - target.size());
                target.append(buf, keep);
            }
        } else if (n == 0) {
            eof = true;
            return;
        } else {
            if (errno == EINTR) {
                continue;
            }
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                return;
            }
            eof = true;
            return;
        }
    }
}
#endif

} // namespace

std::string ProcessRunner::findInPath(const std::string& executableName) {
    if (executableName.empty()) {
        return {};
    }
    namespace fs = std::filesystem;
    std::error_code ec;

    const fs::path input(executableName);
    if (input.is_absolute() || executableName.find('/') != std::string::npos
#ifdef _WIN32
        || executableName.find('\\') != std::string::npos
#endif
    ) {
        if (fs::exists(input, ec) && fs::is_regular_file(input, ec)) {
#ifndef _WIN32
            if (::access(input.c_str(), X_OK) == 0) {
                return input.string();
            }
#else
            return input.string();
#endif
        }
        return {};
    }

    const char* pathEnv = std::getenv("PATH");
    if (pathEnv == nullptr || pathEnv[0] == '\0') {
        return {};
    }

#ifdef _WIN32
    constexpr char sep = ';';
#else
    constexpr char sep = ':';
#endif
    std::stringstream ss(pathEnv);
    std::string dir;
    while (std::getline(ss, dir, sep)) {
        if (dir.empty()) {
            continue;
        }
        fs::path candidate = fs::path(dir) / executableName;
#ifdef _WIN32
        if (!candidate.has_extension()) {
            fs::path exeCandidate = candidate;
            exeCandidate.replace_extension(".exe");
            if (fs::exists(exeCandidate, ec) && fs::is_regular_file(exeCandidate, ec)) {
                return exeCandidate.string();
            }
        }
#endif
        if (fs::exists(candidate, ec) && fs::is_regular_file(candidate, ec)) {
#ifndef _WIN32
            if (::access(candidate.c_str(), X_OK) == 0) {
                return candidate.string();
            }
#else
            return candidate.string();
#endif
        }
    }
    return {};
}

Result<ProcessOutput> ProcessRunner::run(
    const std::string& executable,
    const std::vector<std::string>& args,
    std::chrono::milliseconds timeout,
    std::size_t maxOutputBytes
) {
    if (executable.empty()) {
        return Result<ProcessOutput>::err("invalid_executable", "Executable path is empty.");
    }

    const std::string resolved = findInPath(executable);
    if (resolved.empty()) {
        return Result<ProcessOutput>::err("not_found", "Executable not found: " + executable);
    }

#ifdef _WIN32
    auto quoteArg = [](const std::string& arg) -> std::string {
        std::string out = "\"";
        for (char c : arg) {
            if (c == '\"') {
                out += "\\\"";
            } else {
                out += c;
            }
        }
        out += "\"";
        return out;
    };

    std::string cmdLine = quoteArg(resolved);
    for (const auto& a : args) {
        cmdLine += ' ';
        cmdLine += quoteArg(a);
    }

    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE outRead = nullptr, outWrite = nullptr;
    HANDLE errRead = nullptr, errWrite = nullptr;
    if (!CreatePipe(&outRead, &outWrite, &sa, 0) || !CreatePipe(&errRead, &errWrite, &sa, 0)) {
        if (outRead) CloseHandle(outRead);
        if (outWrite) CloseHandle(outWrite);
        if (errRead) CloseHandle(errRead);
        if (errWrite) CloseHandle(errWrite);
        return Result<ProcessOutput>::err("pipe_error", "Failed to create process pipes.");
    }
    SetHandleInformation(outRead, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(errRead, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOA si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = outWrite;
    si.hStdError = errWrite;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);

    PROCESS_INFORMATION pi{};
    const BOOL ok = CreateProcessA(
        resolved.c_str(),
        cmdLine.data(),
        nullptr,
        nullptr,
        TRUE,
        CREATE_NO_WINDOW,
        nullptr,
        nullptr,
        &si,
        &pi
    );
    CloseHandle(outWrite);
    CloseHandle(errWrite);

    if (!ok) {
        CloseHandle(outRead);
        CloseHandle(errRead);
        return Result<ProcessOutput>::err("spawn_error", "CreateProcessA failed.");
    }

    ProcessOutput output;
    const auto deadline = std::chrono::steady_clock::now() + timeout;

    auto drainPipe = [&](HANDLE h, std::string& dst) {
        DWORD avail = 0;
        while (PeekNamedPipe(h, nullptr, 0, nullptr, &avail, nullptr) && avail > 0) {
            char buf[4096];
            DWORD readBytes = 0;
            if (!ReadFile(h, buf, sizeof(buf), &readBytes, nullptr) || readBytes == 0) {
                break;
            }
            if (dst.size() < maxOutputBytes) {
                dst.append(buf, std::min<std::size_t>(readBytes, maxOutputBytes - dst.size()));
            }
        }
    };

    for (;;) {
        drainPipe(outRead, output.stdoutData);
        drainPipe(errRead, output.stderrData);
        const DWORD waitRes = WaitForSingleObject(pi.hProcess, 15);
        if (waitRes == WAIT_OBJECT_0) {
            break;
        }
        if (std::chrono::steady_clock::now() >= deadline) {
            output.timedOut = true;
            TerminateProcess(pi.hProcess, 1);
            WaitForSingleObject(pi.hProcess, 1000);
            break;
        }
    }
    drainPipe(outRead, output.stdoutData);
    drainPipe(errRead, output.stderrData);

    DWORD code = 0;
    if (GetExitCodeProcess(pi.hProcess, &code)) {
        output.exitCode = static_cast<int>(code);
    }
    CloseHandle(outRead);
    CloseHandle(errRead);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return Result<ProcessOutput>::ok(std::move(output));
#else
    int outPipe[2]{-1, -1};
    int errPipe[2]{-1, -1};
    if (::pipe(outPipe) != 0) {
        return Result<ProcessOutput>::err("pipe_error", std::string("stdout pipe failed: ") + std::strerror(errno));
    }
    if (::pipe(errPipe) != 0) {
        ::close(outPipe[0]);
        ::close(outPipe[1]);
        return Result<ProcessOutput>::err("pipe_error", std::string("stderr pipe failed: ") + std::strerror(errno));
    }

    FdGuard outRead(outPipe[0]);
    FdGuard outWrite(outPipe[1]);
    FdGuard errRead(errPipe[0]);
    FdGuard errWrite(errPipe[1]);

    ::fcntl(outRead.fd, F_SETFD, FD_CLOEXEC);
    ::fcntl(errRead.fd, F_SETFD, FD_CLOEXEC);

    std::vector<char*> argv;
    argv.reserve(args.size() + 2);
    argv.push_back(const_cast<char*>(resolved.c_str()));
    for (const auto& arg : args) {
        argv.push_back(const_cast<char*>(arg.c_str()));
    }
    argv.push_back(nullptr);

    const pid_t pid = ::fork();
    if (pid < 0) {
        return Result<ProcessOutput>::err("spawn_error", std::string("fork failed: ") + std::strerror(errno));
    }

    if (pid == 0) {
        ::setpgid(0, 0);
        const int devNull = ::open("/dev/null", O_RDONLY);
        if (devNull >= 0) {
            ::dup2(devNull, STDIN_FILENO);
            if (devNull > STDERR_FILENO) {
                ::close(devNull);
            }
        }
        ::dup2(outWrite.fd, STDOUT_FILENO);
        ::dup2(errWrite.fd, STDERR_FILENO);
        ::close(outRead.fd);
        ::close(outWrite.fd);
        ::close(errRead.fd);
        ::close(errWrite.fd);
        ::execv(resolved.c_str(), argv.data());
        _exit(127);
    }

    outWrite.reset();
    errWrite.reset();
    setNonBlocking(outRead.fd);
    setNonBlocking(errRead.fd);

    ProcessOutput output;
    bool outEof = false;
    bool errEof = false;
    bool exited = false;
    int status = 0;

    const auto deadline = std::chrono::steady_clock::now() + timeout;

    while (!exited || !outEof || !errEof) {
        if (!exited) {
            const pid_t r = ::waitpid(pid, &status, WNOHANG);
            if (r == pid) {
                exited = true;
            }
        }

        const auto now = std::chrono::steady_clock::now();
        if (!exited && now >= deadline) {
            output.timedOut = true;
            ::kill(-pid, SIGTERM);
            const auto killDeadline = now + std::chrono::milliseconds(500);
            while (std::chrono::steady_clock::now() < killDeadline) {
                if (::waitpid(pid, &status, WNOHANG) == pid) {
                    exited = true;
                    break;
                }
                ::poll(nullptr, 0, 15);
            }
            if (!exited) {
                ::kill(-pid, SIGKILL);
                (void)::waitpid(pid, &status, 0);
                exited = true;
            }
        }

        struct pollfd fds[2]{};
        nfds_t count = 0;
        int outIdx = -1;
        int errIdx = -1;
        if (!outEof) {
            outIdx = static_cast<int>(count);
            fds[count++] = {outRead.fd, POLLIN | POLLHUP | POLLERR, 0};
        }
        if (!errEof) {
            errIdx = static_cast<int>(count);
            fds[count++] = {errRead.fd, POLLIN | POLLHUP | POLLERR, 0};
        }

        if (count > 0) {
            int waitMs = 50;
            if (!exited) {
                const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now());
                waitMs = static_cast<int>(std::clamp<std::int64_t>(remaining.count(), 1, 50));
            }
            const int pr = ::poll(fds, count, waitMs);
            if (pr > 0) {
                if (outIdx >= 0 && (fds[outIdx].revents & (POLLIN | POLLHUP | POLLERR))) {
                    readAvailable(outRead.fd, output.stdoutData, maxOutputBytes, outEof);
                }
                if (errIdx >= 0 && (fds[errIdx].revents & (POLLIN | POLLHUP | POLLERR))) {
                    readAvailable(errRead.fd, output.stderrData, maxOutputBytes, errEof);
                }
            } else if (pr == 0 && exited) {
                readAvailable(outRead.fd, output.stdoutData, maxOutputBytes, outEof);
                readAvailable(errRead.fd, output.stderrData, maxOutputBytes, errEof);
            }
        } else if (!exited) {
            ::poll(nullptr, 0, 15);
        }
    }

    if (WIFEXITED(status)) {
        output.exitCode = WEXITSTATUS(status);
    } else if (WIFSIGNALED(status)) {
        output.exitCode = 128 + WTERMSIG(status);
    }

    return Result<ProcessOutput>::ok(std::move(output));
#endif
}

} // namespace a2d
