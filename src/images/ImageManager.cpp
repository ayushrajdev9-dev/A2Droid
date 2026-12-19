#include "images/ImageManager.hpp"

#include "core/DeviceProfile.hpp"
#include "process/ProcessRunner.hpp"
#include "security/Sha256.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace a2d {
namespace {

namespace fs = std::filesystem;

std::string toLower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return s;
}

std::string trim(std::string_view sv) {
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) sv.remove_prefix(1);
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) sv.remove_suffix(1);
    return std::string(sv);
}

ImageFormat parseFormat(const std::string& s) {
    if (s == "ISO") return ImageFormat::Iso;
    if (s == "QCOW2") return ImageFormat::Qcow2;
    if (s == "RAW") return ImageFormat::Raw;
    if (s == "IMG") return ImageFormat::Img;
    return ImageFormat::Unknown;
}

std::uint64_t extractJsonNumber(const std::string& json, const std::string& key) {
    // Parse only top-level keys (brace depth == 1) so child "file" objects in qemu-img 11+ JSON are ignored.
    const std::string pat = "\"" + key + "\"";
    int depth = 0;
    bool inStr = false;
    bool escape = false;
    for (std::size_t i = 0; i < json.size(); ++i) {
        const char ch = json[i];
        if (escape) { escape = false; continue; }
        if (ch == '\\' && inStr) { escape = true; continue; }
        if (ch == '"') {
            if (!inStr && depth == 1 && json.compare(i, pat.size(), pat) == 0) {
                std::size_t pos = json.find(':', i + pat.size());
                if (pos == std::string::npos) return 0;
                ++pos;
                while (pos < json.size() && (json[pos] == ' ' || json[pos] == '\t' || json[pos] == '\r' || json[pos] == '\n')) ++pos;
                std::uint64_t val = 0;
                bool any = false;
                while (pos < json.size() && std::isdigit(static_cast<unsigned char>(json[pos]))) {
                    any = true;
                    val = val * 10 + static_cast<std::uint64_t>(json[pos] - '0');
                    ++pos;
                }
                return any ? val : 0;
            }
            inStr = !inStr;
            continue;
        }
        if (!inStr) {
            if (ch == '{' || ch == '[') ++depth;
            else if (ch == '}' || ch == ']') --depth;
        }
    }
    return 0;
}

} // namespace

const char* toString(ImageFormat fmt) noexcept {
    switch (fmt) {
    case ImageFormat::Iso:     return "ISO";
    case ImageFormat::Qcow2:   return "QCOW2";
    case ImageFormat::Raw:     return "RAW";
    case ImageFormat::Img:     return "IMG";
    case ImageFormat::Unknown: return "Unknown";
    }
    return "Unknown";
}

ImageFormat ImageManager::detectFormat(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (in.is_open()) {
        unsigned char magic[4]{};
        in.read(reinterpret_cast<char*>(magic), 4);
        if (in.gcount() == 4 && magic[0] == 'Q' && magic[1] == 'F' && magic[2] == 'I' && magic[3] == 0xFB) {
            return ImageFormat::Qcow2;
        }
        // Check ISO 9660 signature "CD001" at offset 0x8001.
        in.seekg(0x8001, std::ios::beg);
        char isoSig[5]{};
        if (in.read(isoSig, 5) && std::string_view(isoSig, 5) == "CD001") {
            return ImageFormat::Iso;
        }
    }

    const std::string ext = toLower(fs::path(path).extension().string());
    if (ext == ".qcow2") return ImageFormat::Qcow2;
    if (ext == ".iso") return ImageFormat::Iso;
    if (ext == ".raw") return ImageFormat::Raw;
    if (ext == ".img") return ImageFormat::Img;
    return ImageFormat::Unknown;
}

Result<ImageEntry> ImageManager::inspectFile(const std::string& path) {
    std::error_code ec;
    const fs::path p(path);
    if (!fs::exists(p, ec) || !fs::is_regular_file(p, ec)) {
        return Result<ImageEntry>::err("not_found", "Image file does not exist: " + path);
    }

    ImageEntry entry;
    entry.id = DeviceStore::makeUniqueId(p.stem().string());
    entry.name = p.filename().string();
    entry.distribution = "Custom Local Image";
    entry.androidVersion = "Unknown (inspect before boot)";
    entry.path = fs::absolute(p, ec).string();
    entry.format = detectFormat(entry.path);
    entry.fileSizeBytes = fs::file_size(p, ec);
    entry.virtualSizeBytes = entry.fileSizeBytes;
    entry.requiresInstall = (entry.format == ImageFormat::Iso);
    entry.license = "User-supplied";
    entry.notes = entry.requiresInstall
        ? "ISO image: typically requires installation to a virtual QCOW2 disk before persistent boot."
        : "Direct disk image (non-destructive import; original file is never modified).";

    const std::string qemuImg = ProcessRunner::findInPath("qemu-img");
    if (!qemuImg.empty() && (entry.format == ImageFormat::Qcow2 || entry.format == ImageFormat::Raw || entry.format == ImageFormat::Img)) {
        auto info = ProcessRunner::run(qemuImg, {"info", "--output=json", entry.path}, std::chrono::seconds(5));
        if (info && info.value().exitCode == 0) {
            const std::uint64_t vs = extractJsonNumber(info.value().stdoutData, "virtual-size");
            if (vs > 0) {
                entry.virtualSizeBytes = vs;
            }
        }
    }
    return Result<ImageEntry>::ok(std::move(entry));
}

Result<bool> ImageManager::verifyChecksum(ImageEntry& entry, const std::string& expectedHex) {
    auto digest = Sha256::hashFile(entry.path);
    if (!digest) {
        return Result<bool>::err(digest.error());
    }
    const std::string got = toLower(digest.value());
    const std::string want = toLower(expectedHex.empty() ? entry.sha256 : expectedHex);
    entry.sha256 = got;
    if (want.empty()) {
        entry.checksumVerified = true;
        return Result<bool>::ok(true);
    }
    const bool match = (got == want);
    entry.checksumVerified = match;
    return Result<bool>::ok(match);
}

std::vector<ImageEntry> ImageManager::referenceCatalog() {
    // Honest catalog entries with NO fabricated download URLs or fake checksums.
    std::vector<ImageEntry> cat;

    ImageEntry bliss;
    bliss.id = "cat-bliss-os";
    bliss.name = "Bliss OS (x86_64)";
    bliss.distribution = "Bliss OS";
    bliss.androidVersion = "Android 13/14 (user-supplied)";
    bliss.architecture = "x86_64";
    bliss.format = ImageFormat::Iso;
    bliss.license = "Apache 2.0 / GPL-2.0";
    bliss.requiresInstall = true;
    bliss.notes = "Supply an official verified ISO URL or import locally. Requires install to QCOW2 disk.";
    cat.push_back(std::move(bliss));

    ImageEntry ax86;
    ax86.id = "cat-android-x86";
    ax86.name = "Android-x86 (x86_64)";
    ax86.distribution = "Android-x86";
    ax86.androidVersion = "Android 9+ (user-supplied)";
    ax86.architecture = "x86_64";
    ax86.format = ImageFormat::Iso;
    ax86.license = "Apache 2.0 / GPL-2.0";
    ax86.requiresInstall = true;
    ax86.notes = "Supply an official ISO URL or import locally. ISO boots installer into virtual disk.";
    cat.push_back(std::move(ax86));

    ImageEntry lineage;
    lineage.id = "cat-waydroid-lineage";
    lineage.name = "LineageOS Container Image (Vanilla)";
    lineage.distribution = "LineageOS / Waydroid";
    lineage.androidVersion = "Android 13 (LineageOS 20)";
    lineage.architecture = "x86_64";
    lineage.format = ImageFormat::Img;
    lineage.license = "Apache 2.0 (userspace) / GPL-3.0 (host tooling)";
    lineage.requiresInstall = false;
    lineage.notes = "For Linux Container backend only (requires Binder/binderfs + LXC).";
    cat.push_back(std::move(lineage));

    return cat;
}

Result<std::vector<ImageEntry>> ImageManager::loadRegistry(const std::string& path) {
    std::ifstream in(path);
    if (!in.is_open()) {
        return Result<std::vector<ImageEntry>>::err("not_found", "Image registry not found.");
    }

    std::vector<ImageEntry> list;
    ImageEntry cur;
    bool inSection = false;
    std::string line;

    auto flush = [&]() {
        if (inSection && !cur.id.empty() && !cur.path.empty()) {
            list.push_back(std::move(cur));
        }
        cur = ImageEntry{};
        inSection = false;
    };

    while (std::getline(in, line)) {
        const std::string t = trim(line);
        if (t.empty() || t[0] == '#' || t[0] == ';') continue;
        if (t.front() == '[' && t.back() == ']') {
            flush();
            inSection = true;
            cur.id = trim(std::string_view(t).substr(1, t.size() - 2));
            continue;
        }
        if (!inSection) continue;
        const auto eq = t.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = trim(std::string_view(t).substr(0, eq));
        const std::string v = trim(std::string_view(t).substr(eq + 1));
        try {
            if (k == "name") cur.name = v;
            else if (k == "distribution") cur.distribution = v;
            else if (k == "android_version") cur.androidVersion = v;
            else if (k == "architecture") cur.architecture = v;
            else if (k == "format") cur.format = parseFormat(v);
            else if (k == "path") cur.path = v;
            else if (k == "source_url") cur.sourceUrl = v;
            else if (k == "license") cur.license = v;
            else if (k == "sha256") cur.sha256 = v;
            else if (k == "notes") cur.notes = v;
            else if (k == "file_size") cur.fileSizeBytes = std::stoull(v);
            else if (k == "virtual_size") cur.virtualSizeBytes = std::stoull(v);
            else if (k == "verified") cur.checksumVerified = (v == "true" || v == "1");
            else if (k == "requires_install") cur.requiresInstall = (v == "true" || v == "1");
        } catch (...) {}
    }
    flush();
    return Result<std::vector<ImageEntry>>::ok(std::move(list));
}

Result<void> ImageManager::saveRegistry(const std::string& path, const std::vector<ImageEntry>& entries) {
    std::error_code ec;
    const fs::path target(path);
    if (!target.parent_path().empty()) {
        fs::create_directories(target.parent_path(), ec);
        if (ec) {
            return Result<void>::err("io_error", "Failed creating image registry dir: " + ec.message());
        }
    }
    const fs::path tmp = target.string() + ".tmp";
    {
        std::ofstream out(tmp, std::ios::out | std::ios::trunc);
        if (!out.is_open()) {
            return Result<void>::err("io_error", "Failed writing image registry: " + tmp.string());
        }
        for (const auto& e : entries) {
            out << "[" << e.id << "]\n"
                << "name=" << e.name << '\n'
                << "distribution=" << e.distribution << '\n'
                << "android_version=" << e.androidVersion << '\n'
                << "architecture=" << e.architecture << '\n'
                << "format=" << toString(e.format) << '\n'
                << "path=" << e.path << '\n'
                << "source_url=" << e.sourceUrl << '\n'
                << "license=" << e.license << '\n'
                << "sha256=" << e.sha256 << '\n'
                << "notes=" << e.notes << '\n'
                << "file_size=" << e.fileSizeBytes << '\n'
                << "virtual_size=" << e.virtualSizeBytes << '\n'
                << "verified=" << (e.checksumVerified ? "true" : "false") << '\n'
                << "requires_install=" << (e.requiresInstall ? "true" : "false") << "\n\n";
        }
        out.flush();
        if (!out.good()) {
            return Result<void>::err("io_error", "Failed flushing image registry.");
        }
    }
    fs::rename(tmp, target, ec);
    if (ec) {
        fs::remove(tmp, ec);
        return Result<void>::err("io_error", "Failed finalizing image registry: " + ec.message());
    }
    return Result<void>::ok();
}

std::uint64_t ImageManager::totalDiskUsageBytes(const std::vector<ImageEntry>& entries) {
    std::uint64_t total = 0;
    for (const auto& e : entries) {
        total += e.fileSizeBytes;
    }
    return total;
}

} // namespace a2d
