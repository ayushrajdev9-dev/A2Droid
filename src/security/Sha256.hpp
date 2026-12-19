#pragma once

#include "core/Result.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace a2d {

// Pure C++20 FIPS 180-4 streaming SHA-256 (zero external dependencies, 64 KB file buffer).
class Sha256 {
public:
    Sha256();

    void update(const void* data, std::size_t len) noexcept;
    [[nodiscard]] std::array<std::uint8_t, 32> finalize() noexcept;
    [[nodiscard]] std::string finalizeHex();

    static std::string hashString(std::string_view input);
    static Result<std::string> hashFile(const std::string& path);

private:
    void processBlock(const std::uint8_t block[64]) noexcept;

    std::array<std::uint32_t, 8> state_{};
    std::array<std::uint8_t, 64> buffer_{};
    std::uint64_t bitCount_ = 0;
    std::size_t bufferLen_ = 0;
    bool finalized_ = false;
};

} // namespace a2d
