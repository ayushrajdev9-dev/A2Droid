#include "core/Config.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string_view>

namespace a2d {
namespace {

std::string getEnv(const char* name) {
    if (const char* val = std::getenv(name); val != nullptr && val[0] != '\0') {
        return std::string(val);
    }
    return {};
}

std::string trim(std::string_view sv) {
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) {
        sv.remove_prefix(1);
    }
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) {
        sv.remove_suffix(1);
    }
    return std::string(sv);
}

bool parseBool(const std::string& val, bool& out) {
    if (val == "true" || val == "1" || val == "yes") {
        out = true;
        return true;
    }
    if (val == "false" || val == "0" || val == "no") {
        out = false;
        return true;
    }
    return false;
}

bool parseU32(const std::string& val, std::uint32_t& out) {
    if (val.empty()) {
        return false;
    }
    try {
        std::size_t idx = 0;
        const unsigned long parsed = std::stoul(val, &idx, 10);
        if (idx != val.size() || parsed > 0xFFFFFFFFUL) {
            return false;
        }
        out = static_cast<std::uint32_t>(parsed);
        return true;
    } catch (...) {
        return false;
    }
}

BackendType parseBackend(const std::string& val) {
    if (val == "LinuxContainer") return BackendType::LinuxContainer;
    if (val == "LinuxKvm") return BackendType::LinuxKvm;
    if (val == "WindowsQemu") return BackendType::WindowsQemu;
    return BackendType::Auto;
}

GraphicsMode parseGraphics(const std::string& val) {
    if (val == "Vulkan") return GraphicsMode::Vulkan;
    if (val == "OpenGL") return GraphicsMode::OpenGL;
    if (val == "VirGL") return GraphicsMode::VirGL;
    if (val == "Software") return GraphicsMode::Software;
    return GraphicsMode::Auto;
}

bool hasControlChars(const std::string& s) {
    return std::any_of(s.begin(), s.end(), [](unsigned char c) { return c < 0x20 || c == 0x7F; });
}

} // namespace

AppPaths ConfigStore::resolvePaths() {
    namespace fs = std::filesystem;
    AppPaths paths;

#ifdef _WIN32
    const std::string appData = getEnv("APPDATA");
    const std::string localAppData = getEnv("LOCALAPPDATA");
    const fs::path baseCfg = appData.empty() ? fs::current_path() / "a2droid_config" : fs::path(appData) / "A2Droid";
    const fs::path baseData = localAppData.empty() ? baseCfg : fs::path(localAppData) / "A2Droid";
    paths.configDir = baseCfg.string();
    paths.dataDir = (baseData / "data").string();
    paths.stateDir = (baseData / "state").string();
#else
    const std::string home = getEnv("HOME");
    const std::string xdgConfig = getEnv("XDG_CONFIG_HOME");
    const std::string xdgData = getEnv("XDG_DATA_HOME");
    const std::string xdgState = getEnv("XDG_STATE_HOME");

    const fs::path configRoot = !xdgConfig.empty() ? fs::path(xdgConfig)
        : (!home.empty() ? fs::path(home) / ".config" : fs::current_path());
    const fs::path dataRoot = !xdgData.empty() ? fs::path(xdgData)
        : (!home.empty() ? fs::path(home) / ".local/share" : fs::current_path());
    const fs::path stateRoot = !xdgState.empty() ? fs::path(xdgState)
        : (!home.empty() ? fs::path(home) / ".local/state" : fs::current_path());

    paths.configDir = (configRoot / "a2droid").string();
    paths.dataDir = (dataRoot / "a2droid").string();
    paths.stateDir = (stateRoot / "a2droid").string();
#endif

    paths.configFile = (fs::path(paths.configDir) / "config.ini").string();
    paths.logFile = (fs::path(paths.stateDir) / "a2droid.log").string();
    return paths;
}

RuntimeConfig ConfigStore::defaultConfig() {
    const auto paths = resolvePaths();
    RuntimeConfig cfg;
    cfg.dataDir = paths.dataDir;
    cfg.logDir = paths.stateDir;
    return cfg;
}

Result<void> ConfigStore::validate(const RuntimeConfig& cfg, std::uint32_t maxHostCores, std::uint64_t maxHostRamMiB) {
    if (cfg.ramMiB < 512 || cfg.ramMiB > 65536) {
        return Result<void>::err("invalid_ram", "RAM allocation must be between 512 MiB and 65536 MiB.");
    }
    if (maxHostRamMiB > 0 && cfg.ramMiB > maxHostRamMiB) {
        return Result<void>::err("ram_exceeds_host", "Configured RAM exceeds total host RAM.");
    }
    if (cfg.cpuCores < 1 || cfg.cpuCores > 128) {
        return Result<void>::err("invalid_cpu", "CPU core count must be between 1 and 128.");
    }
    if (cfg.storageGiB < 2 || cfg.storageGiB > 512) {
        return Result<void>::err("invalid_storage", "Storage allocation must be between 2 GiB and 512 GiB.");
    }
    if (cfg.maxCrashRestarts > 5) {
        return Result<void>::err("invalid_restart_limit", "max_crash_restarts must be between 0 and 5.");
    }
    if (maxHostCores > 0 && cfg.cpuCores > maxHostCores) {
        return Result<void>::err("cpu_exceeds_host", "Configured CPU cores exceed host logical cores.");
    }
    if (cfg.width < 320 || cfg.width > 7680 || cfg.height < 240 || cfg.height > 4320) {
        return Result<void>::err("invalid_resolution", "Resolution must be within 320x240 to 7680x4320.");
    }
    if (cfg.dpi < 72 || cfg.dpi > 640) {
        return Result<void>::err("invalid_dpi", "DPI must be between 72 and 640.");
    }
    if (cfg.adbPort < 1024) {
        return Result<void>::err("invalid_adb_port", "ADB port must be >= 1024.");
    }
    if (hasControlChars(cfg.androidImageDir) || hasControlChars(cfg.diskImagePath) ||
        hasControlChars(cfg.dataDir) || hasControlChars(cfg.logDir) || hasControlChars(cfg.qemuExecutable)) {
        return Result<void>::err("invalid_path", "Paths must not contain control characters.");
    }
    return Result<void>::ok();
}

Result<RuntimeConfig> ConfigStore::load(const std::string& path) {
    std::ifstream in(path);
    if (!in.is_open()) {
        return Result<RuntimeConfig>::err("not_found", "Configuration file not found: " + path);
    }

    RuntimeConfig cfg = defaultConfig();
    std::string line;
    std::size_t lineNo = 0;

    while (std::getline(in, line)) {
        ++lineNo;
        const std::string t = trim(line);
        if (t.empty() || t[0] == '#' || t[0] == ';' || t[0] == '[') {
            continue;
        }
        const auto eq = t.find('=');
        if (eq == std::string::npos) {
            return Result<RuntimeConfig>::err("parse_error", "Malformed line " + std::to_string(lineNo));
        }

        const std::string key = trim(std::string_view(t).substr(0, eq));
        const std::string val = trim(std::string_view(t).substr(eq + 1));

        if (key == "backend") {
            cfg.backend = parseBackend(val);
        } else if (key == "graphics") {
            cfg.graphics = parseGraphics(val);
        } else if (key == "ram_mib") {
            if (!parseU32(val, cfg.ramMiB)) {
                return Result<RuntimeConfig>::err("parse_error", "Invalid ram_mib value on line " + std::to_string(lineNo));
            }
        } else if (key == "cpu_cores") {
            if (!parseU32(val, cfg.cpuCores)) {
                return Result<RuntimeConfig>::err("parse_error", "Invalid cpu_cores value on line " + std::to_string(lineNo));
            }
        } else if (key == "storage_gib") {
            if (!parseU32(val, cfg.storageGiB)) {
                return Result<RuntimeConfig>::err("parse_error", "Invalid storage_gib value on line " + std::to_string(lineNo));
            }
        } else if (key == "max_crash_restarts") {
            if (!parseU32(val, cfg.maxCrashRestarts)) {
                return Result<RuntimeConfig>::err("parse_error", "Invalid max_crash_restarts value on line " + std::to_string(lineNo));
            }
        } else if (key == "headless") {
            if (!parseBool(val, cfg.headless)) {
                return Result<RuntimeConfig>::err("parse_error", "Invalid headless value on line " + std::to_string(lineNo));
            }
        } else if (key == "width") {
            if (!parseU32(val, cfg.width)) {
                return Result<RuntimeConfig>::err("parse_error", "Invalid width value on line " + std::to_string(lineNo));
            }
        } else if (key == "height") {
            if (!parseU32(val, cfg.height)) {
                return Result<RuntimeConfig>::err("parse_error", "Invalid height value on line " + std::to_string(lineNo));
            }
        } else if (key == "dpi") {
            if (!parseU32(val, cfg.dpi)) {
                return Result<RuntimeConfig>::err("parse_error", "Invalid dpi value on line " + std::to_string(lineNo));
            }
        } else if (key == "adb_port") {
            std::uint32_t port = 0;
            if (!parseU32(val, port) || port > 65535) {
                return Result<RuntimeConfig>::err("parse_error", "Invalid adb_port value on line " + std::to_string(lineNo));
            }
            cfg.adbPort = static_cast<std::uint16_t>(port);
        } else if (key == "enable_adb") {
            if (!parseBool(val, cfg.enableAdb)) {
                return Result<RuntimeConfig>::err("parse_error", "Invalid enable_adb value on line " + std::to_string(lineNo));
            }
        } else if (key == "allow_software_fallback") {
            if (!parseBool(val, cfg.allowSoftwareFallback)) {
                return Result<RuntimeConfig>::err("parse_error", "Invalid allow_software_fallback value on line " + std::to_string(lineNo));
            }
        } else if (key == "android_image_dir") {
            cfg.androidImageDir = val;
        } else if (key == "disk_image_path") {
            cfg.diskImagePath = val;
        } else if (key == "data_dir") {
            cfg.dataDir = val;
        } else if (key == "log_dir") {
            cfg.logDir = val;
        } else if (key == "qemu_executable") {
            cfg.qemuExecutable = val;
        }
    }

    auto valid = validate(cfg);
    if (!valid) {
        return Result<RuntimeConfig>::err(valid.error());
    }
    return Result<RuntimeConfig>::ok(std::move(cfg));
}

Result<void> ConfigStore::save(const std::string& path, const RuntimeConfig& cfg) {
    auto valid = validate(cfg);
    if (!valid) {
        return valid;
    }

    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path target(path);
    if (!target.parent_path().empty()) {
        fs::create_directories(target.parent_path(), ec);
        if (ec) {
            return Result<void>::err("io_error", "Failed to create config directory: " + ec.message());
        }
    }

    const fs::path tmpPath = target.string() + ".tmp";
    {
        std::ofstream out(tmpPath, std::ios::out | std::ios::trunc);
        if (!out.is_open()) {
            return Result<void>::err("io_error", "Failed to write temporary config file: " + tmpPath.string());
        }
        out << "[runtime]\n"
            << "backend=" << toString(cfg.backend) << '\n'
            << "graphics=" << toString(cfg.graphics) << '\n'
            << "ram_mib=" << cfg.ramMiB << '\n'
            << "cpu_cores=" << cfg.cpuCores << '\n'
            << "storage_gib=" << cfg.storageGiB << '\n'
            << "width=" << cfg.width << '\n'
            << "height=" << cfg.height << '\n'
            << "dpi=" << cfg.dpi << '\n'
            << "enable_adb=" << (cfg.enableAdb ? "true" : "false") << '\n'
            << "adb_port=" << cfg.adbPort << '\n'
            << "allow_software_fallback=" << (cfg.allowSoftwareFallback ? "true" : "false") << '\n'
            << "headless=" << (cfg.headless ? "true" : "false") << '\n'
            << "max_crash_restarts=" << cfg.maxCrashRestarts << '\n'
            << "android_image_dir=" << cfg.androidImageDir << '\n'
            << "disk_image_path=" << cfg.diskImagePath << '\n'
            << "data_dir=" << cfg.dataDir << '\n'
            << "log_dir=" << cfg.logDir << '\n'
            << "qemu_executable=" << cfg.qemuExecutable << '\n';
        out.flush();
        if (!out.good()) {
            return Result<void>::err("io_error", "Failed while flushing configuration file.");
        }
    }

    fs::rename(tmpPath, target, ec);
    if (ec) {
        fs::remove(tmpPath, ec);
        return Result<void>::err("io_error", "Failed to finalize config file atomically: " + ec.message());
    }
    return Result<void>::ok();
}

} // namespace a2d
