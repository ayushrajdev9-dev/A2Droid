#pragma once

#include "core/Result.hpp"

#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

namespace a2d {

struct ProcessOutput {
    int exitCode = -1;
    bool timedOut = false;
    std::string stdoutData;
    std::string stderrData;
};

class ProcessRunner {
public:
    static std::string findInPath(const std::string& executableName);

    static Result<ProcessOutput> run(
        const std::string& executable,
        const std::vector<std::string>& args,
        std::chrono::milliseconds timeout = std::chrono::seconds(5),
        std::size_t maxOutputBytes = 256 * 1024
    );
};

} // namespace a2d
