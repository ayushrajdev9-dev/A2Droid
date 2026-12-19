#include "core/DeviceProfile.hpp"

#include "core/Config.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string_view>

namespace a2d {
namespace {

std::string sanitizeSlug(std::string_view input) {
    std::string out;
    out.reserve(input.size());
    for (char c : input) {
        if (std::isalnum(static_cast<unsigned char>(c))) {
            out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
        } else if (c == '-' || c == '_' || c == ' ') {
            if (!out.empty() && out.back() != '-') {
                out.push_back('-');
            }
        }
    }
    while (!out.empty() && out.back() == '-') {
        out.pop_back();
    }
    return out.empty() ? "device" : out;
}

std::string trim(std::string_view sv) {
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) sv.remove_prefix(1);
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) sv.remove_suffix(1);
    return std::string(sv);
}

BackendType parseBackendStr(const std::string& v) {
    if (v == "LinuxContainer") return BackendType::LinuxContainer;
    if (v == "LinuxKvm") return BackendType::LinuxKvm;
    if (v == "WindowsQemu") return BackendType::WindowsQemu;
    return BackendType::Auto;
}

GraphicsMode parseGraphicsStr(const std::string& v) {
    if (v == "Vulkan") return GraphicsMode::Vulkan;
    if (v == "OpenGL") return GraphicsMode::OpenGL;
    if (v == "VirGL") return GraphicsMode::VirGL;
    if (v == "Software") return GraphicsMode::Software;
    return GraphicsMode::Auto;
}

} // namespace

std::string DeviceStore::makeUniqueId(const std::string& seed) {
    const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
    const std::string base = sanitizeSlug(seed);
    return base + "-" + std::to_string(static_cast<unsigned long long>(now) & 0xFFFFFFULL);
}

std::vector<DeviceProfile> DeviceStore::builtinTemplates() {
    auto make = [](const char* id, const char* name, const char* tpl, const char* api,
                   std::uint32_t w, std::uint32_t h, std::uint32_t dpi,
                   std::uint32_t ram, std::uint32_t cpu, std::uint32_t storage) {
        DeviceProfile p;
        p.id = id;
        p.name = name;
        p.templateName = tpl;
        p.androidVersion = api;
        p.runtime.width = w;
        p.runtime.height = h;
        p.runtime.dpi = dpi;
        p.runtime.ramMiB = ram;
        p.runtime.cpuCores = cpu;
        p.runtime.storageGiB = storage;
        p.runtime.backend = BackendType::Auto;
        p.runtime.graphics = GraphicsMode::Auto;
        p.runtime.enableAdb = true;
        p.runtime.adbPort = 5555;
        return p;
    };

    return {
        make("tpl-pixel8", "Pixel 8", "Google Pixel 8", "Android 14 (API 34)", 1080, 2400, 420, 2048, 2, 8),
        make("tpl-pixel7", "Pixel 7", "Google Pixel 7", "Android 13 (API 33)", 1080, 2400, 420, 2048, 2, 8),
        make("tpl-s24", "Galaxy S24", "Samsung Galaxy S24", "Android 14 (API 34)", 1080, 2340, 420, 2048, 2, 8),
        make("tpl-compact", "Compact Phone", "720p Dev Phone", "Android 13 (API 33)", 720, 1280, 320, 1536, 2, 6),
        make("tpl-tablet", "Pixel Tablet", "10\" Android Tablet", "Android 14 (API 34)", 2560, 1600, 320, 3072, 2, 12),
        make("tpl-custom", "Custom Device", "Custom Profile", "User Image", 1280, 720, 240, 2048, 2, 8),
    };
}

DeviceProfile DeviceStore::createFromTemplate(const DeviceProfile& tpl, const std::string& name,
                                                const std::string& baseDataDir) {
    DeviceProfile p = tpl;
    p.id = makeUniqueId(name);
    p.name = name;
    if (!baseDataDir.empty()) {
        p.runtime.dataDir = (std::filesystem::path(baseDataDir) / "devices" / p.id).string();
    }
    return p;
}

Result<std::vector<DeviceProfile>> DeviceStore::load(const std::string& path) {
    std::ifstream in(path);
    if (!in.is_open()) {
        return Result<std::vector<DeviceProfile>>::err("not_found", "No saved devices file.");
    }

    std::vector<DeviceProfile> list;
    DeviceProfile current;
    bool inSection = false;
    std::string line;

    auto flush = [&]() {
        if (inSection && !current.id.empty() && !current.name.empty()) {
            list.push_back(std::move(current));
        }
        current = DeviceProfile{};
        inSection = false;
    };

    while (std::getline(in, line)) {
        const std::string t = trim(line);
        if (t.empty() || t[0] == '#' || t[0] == ';') {
            continue;
        }
        if (t.front() == '[' && t.back() == ']') {
            flush();
            inSection = true;
            current.id = trim(std::string_view(t).substr(1, t.size() - 2));
            continue;
        }
        if (!inSection) {
            continue;
        }
        const auto eq = t.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        const std::string k = trim(std::string_view(t).substr(0, eq));
        const std::string v = trim(std::string_view(t).substr(eq + 1));

        try {
            if (k == "name") current.name = v;
            else if (k == "template") current.templateName = v;
            else if (k == "android_version") current.androidVersion = v;
            else if (k == "backend") current.runtime.backend = parseBackendStr(v);
            else if (k == "graphics") current.runtime.graphics = parseGraphicsStr(v);
            else if (k == "ram_mib") current.runtime.ramMiB = static_cast<std::uint32_t>(std::stoul(v));
            else if (k == "cpu_cores") current.runtime.cpuCores = static_cast<std::uint32_t>(std::stoul(v));
            else if (k == "storage_gib") current.runtime.storageGiB = static_cast<std::uint32_t>(std::stoul(v));
            else if (k == "width") current.runtime.width = static_cast<std::uint32_t>(std::stoul(v));
            else if (k == "height") current.runtime.height = static_cast<std::uint32_t>(std::stoul(v));
            else if (k == "dpi") current.runtime.dpi = static_cast<std::uint32_t>(std::stoul(v));
            else if (k == "adb_port") current.runtime.adbPort = static_cast<std::uint16_t>(std::stoul(v));
            else if (k == "enable_adb") current.runtime.enableAdb = (v == "true" || v == "1");
            else if (k == "headless") current.runtime.headless = (v == "true" || v == "1");
            else if (k == "allow_software_fallback") current.runtime.allowSoftwareFallback = (v == "true" || v == "1");
            else if (k == "image_dir") current.runtime.androidImageDir = v;
            else if (k == "disk_image") current.runtime.diskImagePath = v;
            else if (k == "data_dir") current.runtime.dataDir = v;
            else if (k == "qemu_exec") current.runtime.qemuExecutable = v;
        } catch (...) {
            // Skip malformed numeric field and keep profile load resilient.
        }
    }
    flush();
    return Result<std::vector<DeviceProfile>>::ok(std::move(list));
}

Result<void> DeviceStore::save(const std::string& path, const std::vector<DeviceProfile>& devices) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path target(path);
    if (!target.parent_path().empty()) {
        fs::create_directories(target.parent_path(), ec);
        if (ec) {
            return Result<void>::err("io_error", "Failed to create config dir: " + ec.message());
        }
    }

    const fs::path tmp = target.string() + ".tmp";
    {
        std::ofstream out(tmp, std::ios::out | std::ios::trunc);
        if (!out.is_open()) {
            return Result<void>::err("io_error", "Failed to write devices file: " + tmp.string());
        }
        for (const auto& d : devices) {
            out << "[" << d.id << "]\n"
                << "name=" << d.name << '\n'
                << "template=" << d.templateName << '\n'
                << "android_version=" << d.androidVersion << '\n'
                << "backend=" << toString(d.runtime.backend) << '\n'
                << "graphics=" << toString(d.runtime.graphics) << '\n'
                << "ram_mib=" << d.runtime.ramMiB << '\n'
                << "cpu_cores=" << d.runtime.cpuCores << '\n'
                << "storage_gib=" << d.runtime.storageGiB << '\n'
                << "width=" << d.runtime.width << '\n'
                << "height=" << d.runtime.height << '\n'
                << "dpi=" << d.runtime.dpi << '\n'
                << "adb_port=" << d.runtime.adbPort << '\n'
                << "enable_adb=" << (d.runtime.enableAdb ? "true" : "false") << '\n'
                << "headless=" << (d.runtime.headless ? "true" : "false") << '\n'
                << "allow_software_fallback=" << (d.runtime.allowSoftwareFallback ? "true" : "false") << '\n'
                << "image_dir=" << d.runtime.androidImageDir << '\n'
                << "disk_image=" << d.runtime.diskImagePath << '\n'
                << "data_dir=" << d.runtime.dataDir << '\n'
                << "qemu_exec=" << d.runtime.qemuExecutable << "\n\n";
        }
        out.flush();
        if (!out.good()) {
            return Result<void>::err("io_error", "Failed flushing devices file.");
        }
    }

    fs::rename(tmp, target, ec);
    if (ec) {
        fs::remove(tmp, ec);
        return Result<void>::err("io_error", "Failed finalizing devices file: " + ec.message());
    }
    return Result<void>::ok();
}

} // namespace a2d
