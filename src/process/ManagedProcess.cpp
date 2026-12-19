#include "process/ManagedProcess.hpp"

#include "core/Logger.hpp"
#include "process/ProcessRunner.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <sstream>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <poll.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace a2d {
namespace {

void emitLines(std::string& pending, const char* data, std::size_t len, bool isStderr,
               const std::function<void(const std::string&, bool)>& onLine) {
    pending.append(data, len);
    for (;;) {
        const auto nl = pending.find('\n');
        if (nl == std::string::npos) {
            if (pending.size() > 8192) {
                onLine(pending, isStderr);
                pending.clear();
            }
            break;
        }
        std::string line = pending.substr(0, nl);
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        pending.erase(0, nl + 1);
        if (!line.empty()) {
            onLine(line, isStderr);
        }
    }
}

} // namespace

ManagedProcess::~ManagedProcess() {
    if (running_.load(std::memory_order_acquire)) {
        (void)stop(std::chrono::seconds(2));
    }
    joinThreads();
}

void ManagedProcess::setExitCallback(ExitCallback cb) {
    std::lock_guard<std::mutex> lock(mutex_);
    exitCallback_ = std::move(cb);
}

void ManagedProcess::setOutputCallback(OutputCallback cb) {
    std::lock_guard<std::mutex> lock(mutex_);
    outputCallback_ = std::move(cb);
}

bool ManagedProcess::isRunning() const noexcept {
    return running_.load(std::memory_order_acquire);
}

std::int64_t ManagedProcess::pid() const noexcept {
    return pid_.load(std::memory_order_acquire);
}

int ManagedProcess::lastExitCode() const noexcept {
    return lastExitCode_.load(std::memory_order_acquire);
}

std::string ManagedProcess::recentStderr() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return recentStderr_;
}

void ManagedProcess::recordStderrLine(const std::string& line) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!recentStderr_.empty()) {
        recentStderr_.push_back('\n');
    }
    recentStderr_.append(line);
    if (recentStderr_.size() > maxRecentStderrBytes_) {
        recentStderr_.erase(0, recentStderr_.size() - maxRecentStderrBytes_);
    }
}

void ManagedProcess::joinThreads() {
    if (monitorThread_.joinable() && monitorThread_.get_id() != std::this_thread::get_id()) {
        monitorThread_.join();
    }
}

Result<void> ManagedProcess::start(const ManagedProcessOptions& options) {
    if (running_.load(std::memory_order_acquire)) {
        return Result<void>::err("already_running", "Process is already running.");
    }
    joinThreads();

    const std::string resolved = ProcessRunner::findInPath(options.executable);
    if (resolved.empty()) {
        return Result<void>::err("not_found", "Executable not found: " + options.executable);
    }

    {
        std::lock_guard<std::mutex> lock(mutex_);
        recentStderr_.clear();
    }
    stopRequested_.store(false, std::memory_order_release);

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
    for (const auto& a : options.args) {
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
        return Result<void>::err("pipe_error", "Failed to create child pipes.");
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
    const char* cwd = options.workingDirectory.empty() ? nullptr : options.workingDirectory.c_str();
    const BOOL ok = CreateProcessA(
        resolved.c_str(),
        cmdLine.data(),
        nullptr,
        nullptr,
        TRUE,
        CREATE_NO_WINDOW | CREATE_NEW_PROCESS_GROUP,
        nullptr,
        cwd,
        &si,
        &pi
    );
    CloseHandle(outWrite);
    CloseHandle(errWrite);

    if (!ok) {
        CloseHandle(outRead);
        CloseHandle(errRead);
        return Result<void>::err("spawn_error", "CreateProcessA failed for " + resolved);
    }
    CloseHandle(pi.hThread);

    processHandle_ = pi.hProcess;
    stdoutRead_ = outRead;
    stderrRead_ = errRead;
    pid_.store(static_cast<std::int64_t>(pi.dwProcessId), std::memory_order_release);
    running_.store(true, std::memory_order_release);
#else
    int outPipe[2]{-1, -1};
    int errPipe[2]{-1, -1};
    if (::pipe(outPipe) != 0) {
        return Result<void>::err("pipe_error", std::string("stdout pipe failed: ") + std::strerror(errno));
    }
    if (::pipe(errPipe) != 0) {
        ::close(outPipe[0]);
        ::close(outPipe[1]);
        return Result<void>::err("pipe_error", std::string("stderr pipe failed: ") + std::strerror(errno));
    }

    ::fcntl(outPipe[0], F_SETFD, FD_CLOEXEC);
    ::fcntl(errPipe[0], F_SETFD, FD_CLOEXEC);

    std::vector<char*> argv;
    argv.reserve(options.args.size() + 2);
    argv.push_back(const_cast<char*>(resolved.c_str()));
    for (const auto& a : options.args) {
        argv.push_back(const_cast<char*>(a.c_str()));
    }
    argv.push_back(nullptr);

    const pid_t child = ::fork();
    if (child < 0) {
        ::close(outPipe[0]);
        ::close(outPipe[1]);
        ::close(errPipe[0]);
        ::close(errPipe[1]);
        return Result<void>::err("spawn_error", std::string("fork failed: ") + std::strerror(errno));
    }

    if (child == 0) {
        ::setpgid(0, 0);
        if (!options.workingDirectory.empty()) {
            (void)::chdir(options.workingDirectory.c_str());
        }
        for (const auto& [k, v] : options.envOverrides) {
            (void)::setenv(k.c_str(), v.c_str(), 1);
        }
        const int devNull = ::open("/dev/null", O_RDONLY);
        if (devNull >= 0) {
            ::dup2(devNull, STDIN_FILENO);
            if (devNull > STDERR_FILENO) {
                ::close(devNull);
            }
        }
        ::dup2(outPipe[1], STDOUT_FILENO);
        ::dup2(errPipe[1], STDERR_FILENO);
        ::close(outPipe[0]);
        ::close(outPipe[1]);
        ::close(errPipe[0]);
        ::close(errPipe[1]);
        ::execv(resolved.c_str(), argv.data());
        _exit(127);
    }

    ::close(outPipe[1]);
    ::close(errPipe[1]);
    (void)::fcntl(outPipe[0], F_SETFL, ::fcntl(outPipe[0], F_GETFL, 0) | O_NONBLOCK);
    (void)::fcntl(errPipe[0], F_SETFL, ::fcntl(errPipe[0], F_GETFL, 0) | O_NONBLOCK);

    stdoutFd_ = outPipe[0];
    stderrFd_ = errPipe[0];
    pid_.store(static_cast<std::int64_t>(child), std::memory_order_release);
    running_.store(true, std::memory_order_release);
#endif

    A2D_LOG_INFO(options.logComponent, "Started PID " + std::to_string(pid_.load()) + ": " + resolved);
    monitorThread_ = std::thread(&ManagedProcess::monitorLoop, this, options.logComponent);
    return Result<void>::ok();
}

void ManagedProcess::monitorLoop(std::string logComponent) {
    std::string outPending;
    std::string errPending;

    auto handleLine = [this, &logComponent](const std::string& line, bool isStderr) {
        if (isStderr) {
            recordStderrLine(line);
            A2D_LOG_WARN(logComponent, line);
        } else {
            A2D_LOG_INFO(logComponent, line);
        }
        OutputCallback cb;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            cb = outputCallback_;
        }
        if (cb) {
            cb(line, isStderr);
        }
    };

    int exitCode = 0;

#ifdef _WIN32
    HANDLE proc = static_cast<HANDLE>(processHandle_);
    HANDLE outH = static_cast<HANDLE>(stdoutRead_);
    HANDLE errH = static_cast<HANDLE>(stderrRead_);

    auto drain = [&](HANDLE h, std::string& pending, bool isErr) {
        DWORD avail = 0;
        while (h != nullptr && PeekNamedPipe(h, nullptr, 0, nullptr, &avail, nullptr) && avail > 0) {
            char buf[4096];
            DWORD readBytes = 0;
            if (!ReadFile(h, buf, sizeof(buf), &readBytes, nullptr) || readBytes == 0) {
                break;
            }
            emitLines(pending, buf, readBytes, isErr, handleLine);
        }
    };

    for (;;) {
        drain(outH, outPending, false);
        drain(errH, errPending, true);
        if (WaitForSingleObject(proc, 40) == WAIT_OBJECT_0) {
            drain(outH, outPending, false);
            drain(errH, errPending, true);
            break;
        }
    }
    DWORD code = 0;
    if (GetExitCodeProcess(proc, &code)) {
        exitCode = static_cast<int>(code);
    }
    CloseHandle(outH);
    CloseHandle(errH);
    CloseHandle(proc);
    processHandle_ = nullptr;
    stdoutRead_ = nullptr;
    stderrRead_ = nullptr;
#else
    const pid_t child = static_cast<pid_t>(pid_.load(std::memory_order_acquire));
    bool outEof = (stdoutFd_ < 0);
    bool errEof = (stderrFd_ < 0);
    bool exited = false;
    int status = 0;

    auto readFd = [&](int fd, std::string& pending, bool isErr, bool& eof) {
        char buf[4096];
        for (;;) {
            const ssize_t n = ::read(fd, buf, sizeof(buf));
            if (n > 0) {
                emitLines(pending, buf, static_cast<std::size_t>(n), isErr, handleLine);
            } else if (n == 0) {
                eof = true;
                return;
            } else if (errno == EINTR) {
                continue;
            } else if (errno == EAGAIN || errno == EWOULDBLOCK) {
                return;
            } else {
                eof = true;
                return;
            }
        }
    };

    while (!exited || !outEof || !errEof) {
        struct pollfd fds[2]{};
        nfds_t count = 0;
        int outIdx = -1;
        int errIdx = -1;
        if (!outEof) {
            outIdx = static_cast<int>(count);
            fds[count++] = {stdoutFd_, POLLIN | POLLHUP | POLLERR, 0};
        }
        if (!errEof) {
            errIdx = static_cast<int>(count);
            fds[count++] = {stderrFd_, POLLIN | POLLHUP | POLLERR, 0};
        }

        if (count > 0) {
            const int pr = ::poll(fds, count, 100);
            if (pr > 0) {
                if (outIdx >= 0 && (fds[outIdx].revents & (POLLIN | POLLHUP | POLLERR))) {
                    readFd(stdoutFd_, outPending, false, outEof);
                }
                if (errIdx >= 0 && (fds[errIdx].revents & (POLLIN | POLLHUP | POLLERR))) {
                    readFd(stderrFd_, errPending, true, errEof);
                }
            }
        } else {
            ::poll(nullptr, 0, 50);
        }

        if (!exited) {
            const pid_t r = ::waitpid(child, &status, WNOHANG);
            if (r == child) {
                exited = true;
            } else if (r < 0 && errno != EINTR) {
                exited = true;
            }
        }
    }

    if (stdoutFd_ >= 0) {
        ::close(stdoutFd_);
        stdoutFd_ = -1;
    }
    if (stderrFd_ >= 0) {
        ::close(stderrFd_);
        stderrFd_ = -1;
    }

    if (WIFEXITED(status)) {
        exitCode = WEXITSTATUS(status);
    } else if (WIFSIGNALED(status)) {
        exitCode = 128 + WTERMSIG(status);
    }
#endif

    if (!outPending.empty()) {
        handleLine(outPending, false);
    }
    if (!errPending.empty()) {
        handleLine(errPending, true);
    }

    lastExitCode_.store(exitCode, std::memory_order_release);
    const bool expected = stopRequested_.load(std::memory_order_acquire);
    pid_.store(0, std::memory_order_release);
    running_.store(false, std::memory_order_release);

    A2D_LOG_INFO(logComponent,
                 "Process exited (code=" + std::to_string(exitCode) +
                 ", expected=" + (expected ? "true" : "false") + ")");

    ExitCallback cb;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        cb = exitCallback_;
    }
    if (cb) {
        cb(exitCode, expected);
    }
}

Result<void> ManagedProcess::sendSignalTerminate() {
    if (!running_.load(std::memory_order_acquire)) {
        return Result<void>::ok();
    }
    stopRequested_.store(true, std::memory_order_release);

#ifdef _WIN32
    const auto dwPid = static_cast<DWORD>(pid_.load(std::memory_order_acquire));
    if (dwPid != 0) {
        (void)GenerateConsoleCtrlEvent(CTRL_BREAK_EVENT, dwPid);
    }
#else
    const pid_t child = static_cast<pid_t>(pid_.load(std::memory_order_acquire));
    if (child > 0) {
        if (::kill(-child, SIGTERM) != 0 && errno != ESRCH) {
            (void)::kill(child, SIGTERM);
        }
    }
#endif
    return Result<void>::ok();
}

Result<void> ManagedProcess::stop(std::chrono::milliseconds gracePeriod) {
    stopRequested_.store(true, std::memory_order_release);
    if (!running_.load(std::memory_order_acquire)) {
        joinThreads();
        return Result<void>::ok();
    }

    const auto deadline = std::chrono::steady_clock::now() + gracePeriod;
    (void)sendSignalTerminate();

    while (running_.load(std::memory_order_acquire) && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(25));
    }

    if (running_.load(std::memory_order_acquire)) {
#ifdef _WIN32
        if (processHandle_ != nullptr) {
            (void)TerminateProcess(static_cast<HANDLE>(processHandle_), 1);
        }
#else
        const pid_t child = static_cast<pid_t>(pid_.load(std::memory_order_acquire));
        if (child > 0) {
            if (::kill(-child, SIGKILL) != 0 && errno != ESRCH) {
                (void)::kill(child, SIGKILL);
            }
        }
#endif
    }

    joinThreads();
    return Result<void>::ok();
}

} // namespace a2d
