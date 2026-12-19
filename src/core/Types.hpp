#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace a2d {

enum class RuntimeState {
    Stopped,
    Starting,
    Running,
    Stopping,
    Error
};

enum class BackendType {
    Auto,
    LinuxContainer,
    LinuxKvm,
    WindowsQemu
};

enum class GraphicsMode {
    Auto,
    Vulkan,
    OpenGL,
    VirGL,
    Software
};

enum class CapabilityStatus {
    Supported,
    Missing,
    Degraded,
    Unknown,
    NotApplicable
};

struct CapabilityItem {
    std::string id;
    std::string name;
    CapabilityStatus status = CapabilityStatus::Unknown;
    std::string detail;
};

struct HostCapabilities {
    std::string osName;
    std::string kernelVersion;
    std::string architecture;
    std::string cpuModel;
    std::uint32_t logicalCores = 0;
    std::uint64_t totalRamMiB = 0;
    std::uint64_t availableRamMiB = 0;

    bool hasBinderDevices = false;
    bool hasBinderFsSupport = false;
    bool hasBinderFsMounted = false;
    bool hasUserNamespaces = false;
    bool hasCgroupsV2 = false;
    bool hasOverlayFs = false;
    bool hasSquashFs = false;
    bool hasWayland = false;
    bool hasX11 = false;
    bool hasKvm = false;
    bool hasWhpx = false;
    bool hasRenderNode = false;
    bool hasVulkanLoader = false;
    std::vector<std::string> vulkanIcds;
    std::string gpuInfo;

    std::string adbPath;
    std::string adbVersion;
    std::string qemuPath;
    std::string qemuVersion;
    std::string qemuImgPath;
    std::string lxcStartPath;
    std::string waydroidPath;

    bool containerReady = false;
    bool vmReady = false;

    std::vector<CapabilityItem> checks;
};

struct RuntimeConfig {
    BackendType backend = BackendType::Auto;
    GraphicsMode graphics = GraphicsMode::Auto;
    std::uint32_t ramMiB = 2048;
    std::uint32_t cpuCores = 2;
    std::uint32_t storageGiB = 8;
    std::uint32_t width = 1280;
    std::uint32_t height = 720;
    std::uint32_t dpi = 240;
    bool enableAdb = true;
    std::uint16_t adbPort = 5555;
    bool allowSoftwareFallback = false;
    bool headless = false;
    std::uint32_t maxCrashRestarts = 1;

    std::string androidImageDir;
    std::string diskImagePath;
    std::string dataDir;
    std::string logDir;
    std::string qemuExecutable;
};

[[nodiscard]] inline const char* toString(RuntimeState state) noexcept {
    switch (state) {
    case RuntimeState::Stopped:  return "Stopped";
    case RuntimeState::Starting: return "Starting";
    case RuntimeState::Running:  return "Running";
    case RuntimeState::Stopping: return "Stopping";
    case RuntimeState::Error:    return "Error";
    }
    return "Unknown";
}

[[nodiscard]] inline const char* toString(BackendType backend) noexcept {
    switch (backend) {
    case BackendType::Auto:           return "Auto";
    case BackendType::LinuxContainer: return "LinuxContainer";
    case BackendType::LinuxKvm:       return "LinuxKvm";
    case BackendType::WindowsQemu:    return "WindowsQemu";
    }
    return "Unknown";
}

[[nodiscard]] inline const char* toString(GraphicsMode mode) noexcept {
    switch (mode) {
    case GraphicsMode::Auto:     return "Auto";
    case GraphicsMode::Vulkan:   return "Vulkan";
    case GraphicsMode::OpenGL:   return "OpenGL";
    case GraphicsMode::VirGL:    return "VirGL";
    case GraphicsMode::Software: return "Software";
    }
    return "Unknown";
}

[[nodiscard]] inline const char* toString(CapabilityStatus status) noexcept {
    switch (status) {
    case CapabilityStatus::Supported:     return "Supported";
    case CapabilityStatus::Missing:       return "Missing";
    case CapabilityStatus::Degraded:      return "Degraded";
    case CapabilityStatus::Unknown:       return "Unknown";
    case CapabilityStatus::NotApplicable: return "N/A";
    }
    return "Unknown";
}

} // namespace a2d
