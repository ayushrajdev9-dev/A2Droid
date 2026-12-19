#include "adb/AdbClient.hpp"
#include "core/DeviceProfile.hpp"
#include "images/ImageManager.hpp"
#include "instances/InstanceOps.hpp"
#include "process/ProcessRunner.hpp"
#include "security/Sha256.hpp"
#include "snapshots/SnapshotManager.hpp"

#include <filesystem>
#include <gtest/gtest.h>
#include <unistd.h>

namespace fs = std::filesystem;

TEST(Sha256Test, StandardFipsVectors) {
    EXPECT_EQ(a2d::Sha256::hashString(""),
              "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    EXPECT_EQ(a2d::Sha256::hashString("abc"),
              "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
}

TEST(ImageManagerTest, ReferenceCatalogHasNoFabricatedUrls) {
    const auto cat = a2d::ImageManager::referenceCatalog();
    ASSERT_GE(cat.size(), 3U);
    for (const auto& entry : cat) {
        EXPECT_TRUE(entry.sourceUrl.empty());
        EXPECT_TRUE(entry.sha256.empty());
        EXPECT_FALSE(entry.license.empty());
    }
}

TEST(ImageManagerTest, InspectVerifyAndRegistryRoundTrip) {
    const std::string qemuImg = a2d::ProcessRunner::findInPath("qemu-img");
    if (qemuImg.empty()) {
        GTEST_SKIP() << "qemu-img not available.";
    }
    const fs::path dir = fs::current_path() / ("a2d-v2-img-" + std::to_string(::getpid()));
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir, ec);

    const fs::path qcow = dir / "disk.qcow2";
    auto cr = a2d::ProcessRunner::run(qemuImg, {"create", "-f", "qcow2", qcow.string(), "16M"});
    ASSERT_TRUE(cr.hasValue());
    ASSERT_EQ(cr.value().exitCode, 0);

    auto entryRes = a2d::ImageManager::inspectFile(qcow.string());
    ASSERT_TRUE(entryRes.hasValue());
    auto entry = entryRes.value();
    EXPECT_EQ(entry.format, a2d::ImageFormat::Qcow2);
    EXPECT_EQ(entry.virtualSizeBytes, 16ULL * 1024ULL * 1024ULL);

    auto verOk = a2d::ImageManager::verifyChecksum(entry);
    ASSERT_TRUE(verOk.hasValue());
    EXPECT_TRUE(verOk.value());
    EXPECT_EQ(entry.sha256.size(), 64U);

    auto verBad = a2d::ImageManager::verifyChecksum(entry, "0000000000000000");
    ASSERT_TRUE(verBad.hasValue());
    EXPECT_FALSE(verBad.value());

    const fs::path reg = dir / "images.ini";
    ASSERT_TRUE(a2d::ImageManager::saveRegistry(reg.string(), {entry}).hasValue());
    auto loaded = a2d::ImageManager::loadRegistry(reg.string());
    ASSERT_TRUE(loaded.hasValue());
    ASSERT_EQ(loaded.value().size(), 1U);
    EXPECT_EQ(loaded.value()[0].path, entry.path);

    fs::remove_all(dir, ec);
}

TEST(SnapshotManagerTest, RealQcow2SnapshotLifecycleAndSafety) {
    const std::string qemuImg = a2d::ProcessRunner::findInPath("qemu-img");
    if (qemuImg.empty()) {
        GTEST_SKIP() << "qemu-img not available.";
    }
    const fs::path dir = fs::current_path() / ("a2d-v2-snap-" + std::to_string(::getpid()));
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir, ec);

    const fs::path qcow = dir / "userdata.qcow2";
    ASSERT_EQ(a2d::ProcessRunner::run(qemuImg, {"create", "-f", "qcow2", qcow.string(), "16M"}).value().exitCode, 0);

    // Must refuse running VM and unsafe snapshot names.
    EXPECT_FALSE(a2d::SnapshotManager::create(qcow.string(), "snap1", "", true).hasValue());
    EXPECT_FALSE(a2d::SnapshotManager::create(qcow.string(), "bad name;rm", "", false).hasValue());

    ASSERT_TRUE(a2d::SnapshotManager::create(qcow.string(), "snap-v1", "base", false).hasValue());
    auto list = a2d::SnapshotManager::list(qcow.string());
    ASSERT_TRUE(list.hasValue());
    ASSERT_EQ(list.value().size(), 1U);
    EXPECT_EQ(list.value()[0].name, "snap-v1");
    EXPECT_EQ(list.value()[0].kind, a2d::SnapshotKind::DiskOnly);

    ASSERT_TRUE(a2d::SnapshotManager::restore(qcow.string(), "snap-v1", false).hasValue());
    ASSERT_TRUE(a2d::SnapshotManager::remove(qcow.string(), "snap-v1", false).hasValue());

    auto after = a2d::SnapshotManager::list(qcow.string());
    ASSERT_TRUE(after.hasValue());
    EXPECT_TRUE(after.value().empty());

    fs::remove_all(dir, ec);
}

TEST(InstanceOpsTest, CloneResizeBackupAndOvercommit) {
    const std::string qemuImg = a2d::ProcessRunner::findInPath("qemu-img");
    if (qemuImg.empty()) {
        GTEST_SKIP() << "qemu-img not available.";
    }
    const fs::path dir = fs::current_path() / ("a2d-v2-inst-" + std::to_string(::getpid()));
    std::error_code ec;
    fs::remove_all(dir, ec);

    a2d::DeviceProfile src;
    src.id = "src-dev";
    src.name = "Source VM";
    src.runtime.ramMiB = 6144;
    src.runtime.cpuCores = 4;
    src.runtime.storageGiB = 1;
    src.runtime.dataDir = (dir / "devices" / "src-dev").string();
    fs::create_directories(src.runtime.dataDir, ec);

    const fs::path ud = fs::path(src.runtime.dataDir) / "userdata.qcow2";
    ASSERT_EQ(a2d::ProcessRunner::run(qemuImg, {"create", "-f", "qcow2", ud.string(), "1G"}).value().exitCode, 0);

    // Clone refused while running.
    EXPECT_FALSE(a2d::InstanceOps::fullClone(src, "Fail", dir.string(), true).hasValue());

    auto full = a2d::InstanceOps::fullClone(src, "Full Copy", dir.string(), false);
    ASSERT_TRUE(full.hasValue());
    EXPECT_TRUE(fs::exists(fs::path(full.value().runtime.dataDir) / "userdata.qcow2", ec));

    auto linked = a2d::InstanceOps::linkedClone(src, "Linked Copy", dir.string(), false);
    ASSERT_TRUE(linked.hasValue());
    EXPECT_TRUE(fs::exists(fs::path(linked.value().runtime.dataDir) / "userdata.qcow2", ec));

    // Resize refuses shrink, allows growth.
    EXPECT_FALSE(a2d::InstanceOps::resizeUserdataUp(ud.string(), 2, 1, false).hasValue());
    EXPECT_TRUE(a2d::InstanceOps::resizeUserdataUp(ud.string(), 1, 2, false).hasValue());

    // Backup export + verify (refuses running).
    const fs::path tarPath = dir / "backup.tar";
    EXPECT_FALSE(a2d::InstanceOps::exportBackup(src, tarPath.string(), true).hasValue());
    auto bkp = a2d::InstanceOps::exportBackup(src, tarPath.string(), false);
    ASSERT_TRUE(bkp.hasValue());
    EXPECT_EQ(bkp.value().size(), 64U);
    EXPECT_TRUE(a2d::InstanceOps::verifyBackupArchive(tarPath.string()).hasValue());

    // Overcommit warning.
    a2d::HostCapabilities caps;
    caps.totalRamMiB = 8192;
    caps.availableRamMiB = 4096;
    caps.logicalCores = 4;
    const auto oc = a2d::InstanceOps::assessOvercommit({src, full.value()}, caps);
    EXPECT_TRUE(oc.ramOvercommitted);
    EXPECT_TRUE(oc.cpuOvercommitted);
    EXPECT_FALSE(oc.warning.empty());

    fs::remove_all(dir, ec);
}

TEST(AdbClientTest, InputValidation) {
    EXPECT_TRUE(a2d::AdbClient::isValidPackageName("org.example.app_1"));
    EXPECT_FALSE(a2d::AdbClient::isValidPackageName("bad;rm -rf /"));
    EXPECT_TRUE(a2d::AdbClient::isValidRemotePath("/sdcard/Download"));
    EXPECT_FALSE(a2d::AdbClient::isValidRemotePath("relative/path"));
    EXPECT_FALSE(a2d::AdbClient::isValidRemotePath("/bad\npath"));

    a2d::AdbClient adb;
    EXPECT_FALSE(adb.connectLocal(80).hasValue());
}
