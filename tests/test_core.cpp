#include "core/Config.hpp"
#include "core/Logger.hpp"
#include "core/Result.hpp"

#include <filesystem>
#include <gtest/gtest.h>

TEST(ResultTest, ValueAndError) {
    auto ok = a2d::Result<int>::ok(42);
    ASSERT_TRUE(ok.hasValue());
    EXPECT_EQ(ok.value(), 42);

    auto err = a2d::Result<int>::err("bad", "failed");
    ASSERT_FALSE(err.hasValue());
    EXPECT_EQ(err.error().code, "bad");
    EXPECT_EQ(err.error().message, "failed");

    auto vok = a2d::Result<void>::ok();
    EXPECT_TRUE(vok.hasValue());
    auto verr = a2d::Result<void>::err("x", "y");
    EXPECT_FALSE(verr.hasValue());
}

TEST(ConfigTest, ValidationRejectsBadValues) {
    auto cfg = a2d::ConfigStore::defaultConfig();
    EXPECT_TRUE(a2d::ConfigStore::validate(cfg, 4, 8192).hasValue());

    cfg.ramMiB = 128;
    EXPECT_FALSE(a2d::ConfigStore::validate(cfg).hasValue());

    cfg = a2d::ConfigStore::defaultConfig();
    cfg.ramMiB = 16384;
    // Intentional overcommit is allowed in A2Droid 2.0 (warned in OvercommitAssessment).
    EXPECT_TRUE(a2d::ConfigStore::validate(cfg, 4, 8192).hasValue());

    cfg = a2d::ConfigStore::defaultConfig();
    cfg.ramMiB = 262144;
    EXPECT_FALSE(a2d::ConfigStore::validate(cfg, 4, 8192).hasValue());

    cfg = a2d::ConfigStore::defaultConfig();
    cfg.cpuCores = 16;
    EXPECT_TRUE(a2d::ConfigStore::validate(cfg, 4, 8192).hasValue());

    cfg = a2d::ConfigStore::defaultConfig();
    cfg.cpuCores = 0;
    EXPECT_FALSE(a2d::ConfigStore::validate(cfg, 4, 8192).hasValue());

    cfg = a2d::ConfigStore::defaultConfig();
    cfg.adbPort = 80;
    EXPECT_FALSE(a2d::ConfigStore::validate(cfg).hasValue());

    cfg = a2d::ConfigStore::defaultConfig();
    cfg.androidImageDir = "/tmp/bad\npath";
    EXPECT_FALSE(a2d::ConfigStore::validate(cfg).hasValue());
}

TEST(ConfigTest, AtomicSaveAndLoadRoundTrip) {
    const auto tmpFile = std::filesystem::temp_directory_path() / "a2droid_test_config.ini";
    std::error_code ec;
    std::filesystem::remove(tmpFile, ec);

    auto cfg = a2d::ConfigStore::defaultConfig();
    cfg.ramMiB = 3072;
    cfg.cpuCores = 3;
    cfg.width = 1920;
    cfg.height = 1080;
    cfg.dpi = 320;
    cfg.graphics = a2d::GraphicsMode::Vulkan;
    cfg.androidImageDir = "/opt/android-images";
    cfg.allowSoftwareFallback = true;

    ASSERT_TRUE(a2d::ConfigStore::save(tmpFile.string(), cfg).hasValue());
    auto loaded = a2d::ConfigStore::load(tmpFile.string());
    ASSERT_TRUE(loaded.hasValue());
    EXPECT_EQ(loaded.value().ramMiB, 3072U);
    EXPECT_EQ(loaded.value().cpuCores, 3U);
    EXPECT_EQ(loaded.value().width, 1920U);
    EXPECT_EQ(loaded.value().height, 1080U);
    EXPECT_EQ(loaded.value().dpi, 320U);
    EXPECT_EQ(loaded.value().graphics, a2d::GraphicsMode::Vulkan);
    EXPECT_EQ(loaded.value().androidImageDir, "/opt/android-images");
    EXPECT_TRUE(loaded.value().allowSoftwareFallback);

    std::filesystem::remove(tmpFile, ec);
}

TEST(LoggerTest, RingBufferAndLevelFilter) {
    auto& logger = a2d::Logger::instance();
    logger.clear();
    logger.setMaxEntries(3);
    logger.setMinLevel(a2d::LogLevel::Info);

    int callbackCount = 0;
    const auto id = logger.addListener([&](const a2d::LogEntry&) { ++callbackCount; });

    logger.log(a2d::LogLevel::Debug, "t", "ignored");
    logger.log(a2d::LogLevel::Info, "t", "one");
    logger.log(a2d::LogLevel::Warn, "t", "two");
    logger.log(a2d::LogLevel::Error, "t", "three");
    logger.log(a2d::LogLevel::Info, "t", "four");

    logger.removeListener(id);

    const auto entries = logger.recentEntries();
    ASSERT_EQ(entries.size(), 3U);
    EXPECT_EQ(entries[0].message, "two");
    EXPECT_EQ(entries[1].message, "three");
    EXPECT_EQ(entries[2].message, "four");
    EXPECT_EQ(callbackCount, 4);

    logger.setMaxEntries(1000);
    logger.clear();
}
