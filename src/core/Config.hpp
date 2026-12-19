#pragma once

#include "core/Result.hpp"
#include "core/Types.hpp"

#include <string>

namespace a2d {

struct AppPaths {
    std::string configDir;
    std::string dataDir;
    std::string stateDir;
    std::string configFile;
    std::string logFile;
};

class ConfigStore {
public:
    static AppPaths resolvePaths();
    static RuntimeConfig defaultConfig();
    static Result<void> validate(const RuntimeConfig& config, std::uint32_t maxHostCores = 0, std::uint64_t maxHostRamMiB = 0);

    static Result<RuntimeConfig> load(const std::string& path);
    static Result<void> save(const std::string& path, const RuntimeConfig& config);
};

} // namespace a2d
