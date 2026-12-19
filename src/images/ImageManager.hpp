#pragma once

#include "core/Result.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace a2d {

enum class ImageFormat {
    Unknown,
    Iso,
    Qcow2,
    Raw,
    Img
};

struct ImageEntry {
    std::string id;
    std::string name;
    std::string distribution;
    std::string androidVersion;
    std::string architecture = "x86_64";
    ImageFormat format = ImageFormat::Unknown;
    std::string path;
    std::string sourceUrl;
    std::string license;
    std::string sha256;
    std::string notes;
    std::uint64_t fileSizeBytes = 0;
    std::uint64_t virtualSizeBytes = 0;
    bool checksumVerified = false;
    bool requiresInstall = false;
};

[[nodiscard]] const char* toString(ImageFormat fmt) noexcept;

class ImageManager {
public:
    static ImageFormat detectFormat(const std::string& path);
    static Result<ImageEntry> inspectFile(const std::string& path);
    static Result<bool> verifyChecksum(ImageEntry& entry, const std::string& expectedHex = {});

    static std::vector<ImageEntry> referenceCatalog();

    static Result<std::vector<ImageEntry>> loadRegistry(const std::string& path);
    static Result<void> saveRegistry(const std::string& path, const std::vector<ImageEntry>& entries);

    static std::uint64_t totalDiskUsageBytes(const std::vector<ImageEntry>& entries);
};

} // namespace a2d
