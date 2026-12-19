#pragma once

#include "adb/AdbClient.hpp"
#include "core/Config.hpp"
#include "core/DeviceProfile.hpp"
#include "core/Logger.hpp"
#include "core/Types.hpp"
#include "downloads/DownloadManager.hpp"
#include "images/ImageManager.hpp"
#include "monitoring/ResourceMonitor.hpp"
#include "runtime/RuntimeManager.hpp"

#include <QMainWindow>
#include <cstdint>
#include <string>
#include <vector>

class QButtonGroup;
class QComboBox;
class QDoubleSpinBox;
class QFrame;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QSlider;
class QSpinBox;
class QStackedWidget;
class QTableWidget;
class QTimer;
class QToolButton;
class QVBoxLayout;

namespace a2d::ui {

class DeviceChassis;
class RadialGauge;
class StatusDot;
class ToggleSwitch;

class MainWindow final : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(const AppPaths& paths, QWidget* parent = nullptr);
    ~MainWindow() override;

    void captureAllViews(const QString& outputDir);

protected:
    void hideEvent(QHideEvent* event) override;
    void showEvent(QShowEvent* event) override;

private slots:
    void onNavigationChanged(int row);
    void onStartClicked();
    void onStopClicked();
    void onRestartClicked();
    void onRefreshCapabilities();
    void onRefreshResources();
    void onSaveSettings();
    void onApplyPreset(int idx);
    void onBrowseImageDir();
    void onBrowseDiskImage();
    void onClearLogs();
    void onExportDiagnostics();

    // Instances / VM Manager
    void onDeviceFilterChanged(const QString& text);
    void onToggleNewDevicePanel();
    void onCreateDeviceFromTemplate();
    void onFullCloneDevice();
    void onLinkedCloneDevice();
    void onDeleteSelectedDevice();

    // Image Center & Download Manager
    void onImportLocalImage();
    void onVerifySelectedImage();
    void onRemoveSelectedImage();
    void onStartDownload();
    void onPauseDownload();
    void onCancelDownload();

    // Snapshots
    void onRefreshSnapshots();
    void onCreateSnapshot();
    void onRestoreSnapshot();
    void onDeleteSnapshot();

    // ADB / APK Studio / File Manager / Terminal
    void onRefreshAdbDevices();
    void onConnectLocalAdb();
    void onInstallApk();
    void onRefreshPackages();
    void onLaunchSelectedPackage();
    void onUninstallSelectedPackage();
    void onBrowseGuestFiles();
    void onUploadGuestFile();
    void onDownloadGuestFile();
    void onCreateGuestDir();
    void onDeleteGuestFile();
    void onRunAdbTerminal();
    void onFetchLogcat();

    // Backup Manager
    void onExportBackup();
    void onVerifyBackup();

    // Device Studio & Hardware Rail
    void onToolRailClicked(int id);
    void onRotateOrientation();
    void onGpsPresetChanged(int idx);
    void onBrowseApk();

    // Logs
    void onLogFilterChanged();

private:
    void buildUi();
    QWidget* createTopBar();
    QWidget* createDashboardPage();
    QWidget* createInstancesPage();
    QWidget* createImageCenterPage();
    QWidget* createApkStudioPage();
    QWidget* createDeviceStudioPage();
    QWidget* createToolDrawer();
    QWidget* createSnapshotsPage();
    QWidget* createFileManagerPage();
    QWidget* createNetworkPage();
    QWidget* createPerformancePage();
    QWidget* createBackupPage();
    QWidget* createSettingsPage();
    QWidget* createDiagnosticsPage();

    void loadDevices();
    void saveDevices();
    void loadImages();
    void saveImages();
    void rebuildDeviceTable();
    void rebuildImageTable();
    void refreshDashboard();
    void selectDeviceById(const std::string& id);
    DeviceProfile* activeDevice();
    const DeviceProfile* activeDevice() const;
    std::string activeUserdataPath() const;
    std::string selectedAdbSerial() const;

    void applyActiveConfigToUi();
    void updateBezelPreview();
    void updateCapabilityViews();
    void updateRuntimeStatusView(const RuntimeStatus& status);
    void updateCommandPreview();
    void updateMonitorTimerState();
    void appendLogEntry(const LogEntry& entry);
    void rebuildLogView();

    AppPaths paths_;
    std::string devicesFilePath_;
    std::string imagesFilePath_;
    std::vector<DeviceProfile> devices_;
    std::vector<ImageEntry> images_;
    std::string activeDeviceId_;
    RuntimeConfig config_;
    HostCapabilities caps_;
    RuntimeManager runtimeManager_;
    ResourceMonitor monitor_;
    AdbClient adb_;
    DownloadManager downloader_;
    std::uint64_t logListenerId_ = 0;
    bool landscape_ = false;

    // Top bar
    QLabel* topDevicePill_ = nullptr;
    QLabel* topBackendPill_ = nullptr;
    StatusDot* topStateDot_ = nullptr;
    QLabel* topStatePill_ = nullptr;
    QPushButton* topStartBtn_ = nullptr;
    QPushButton* topStopBtn_ = nullptr;
    QPushButton* topRestartBtn_ = nullptr;

    // Sidebar + pages
    QListWidget* navList_ = nullptr;
    QStackedWidget* pages_ = nullptr;
    QLabel* sidebarStateLabel_ = nullptr;
    QLabel* sidebarHostSummary_ = nullptr;

    // Dashboard
    QLabel* dashTotalVal_ = nullptr;
    QLabel* dashRunningVal_ = nullptr;
    QLabel* dashStoppedVal_ = nullptr;
    QLabel* dashImagesVal_ = nullptr;
    QLabel* dashOvercommitBanner_ = nullptr;
    RadialGauge* dashRamGauge_ = nullptr;
    RadialGauge* dashAllocRamGauge_ = nullptr;
    RadialGauge* dashAllocCpuGauge_ = nullptr;

    // Instances (VM Manager)
    QLineEdit* devSearchEdit_ = nullptr;
    QWidget* devListContainer_ = nullptr;
    QVBoxLayout* devListLayout_ = nullptr;
    QFrame* newDevPanel_ = nullptr;
    QComboBox* newDevMethodCombo_ = nullptr;
    QComboBox* newDevTemplateCombo_ = nullptr;
    QLineEdit* newDevNameEdit_ = nullptr;
    QSpinBox* newDevRamSpin_ = nullptr;
    QSpinBox* newDevCpuSpin_ = nullptr;
    QSpinBox* newDevStorageSpin_ = nullptr;
    QLabel* devSummaryLabel_ = nullptr;
    QPushButton* devCloneBtn_ = nullptr;
    QPushButton* devLinkedCloneBtn_ = nullptr;
    QPushButton* devDeleteBtn_ = nullptr;
    QPushButton* devLaunchBtn_ = nullptr;

    // Image Center
    QTableWidget* imgTable_ = nullptr;
    QLabel* imgSummaryLabel_ = nullptr;
    QLineEdit* dlUrlEdit_ = nullptr;
    QLineEdit* dlShaEdit_ = nullptr;
    QProgressBar* dlProgressBar_ = nullptr;
    QLabel* dlStatusLabel_ = nullptr;
    QPushButton* dlStartBtn_ = nullptr;
    QPushButton* dlPauseBtn_ = nullptr;
    QPushButton* dlCancelBtn_ = nullptr;

    // APK Studio
    QComboBox* adbDeviceCombo_ = nullptr;
    QLineEdit* apkPathEdit_ = nullptr;
    QTableWidget* pkgTable_ = nullptr;
    QPlainTextEdit* apkOutput_ = nullptr;

    // Device Studio
    DeviceChassis* phoneBezel_ = nullptr;
    QFrame* phoneScreen_ = nullptr;
    QLabel* emuScreenTitle_ = nullptr;
    QLabel* emuScreenDetail_ = nullptr;
    QLabel* emuScreenBadge_ = nullptr;
    QButtonGroup* toolRailGroup_ = nullptr;
    QFrame* toolDrawer_ = nullptr;
    QStackedWidget* toolDrawerPages_ = nullptr;
    QLabel* toolDrawerTitle_ = nullptr;
    QComboBox* gpsPresetCombo_ = nullptr;
    QDoubleSpinBox* gpsLatSpin_ = nullptr;
    QDoubleSpinBox* gpsLonSpin_ = nullptr;
    QSlider* batterySlider_ = nullptr;
    QLabel* batteryValLabel_ = nullptr;

    // Snapshots
    QLabel* snapDiskLabel_ = nullptr;
    QLineEdit* snapNameEdit_ = nullptr;
    QTableWidget* snapTable_ = nullptr;
    QLabel* snapFeedbackLabel_ = nullptr;

    // File Manager
    QLineEdit* fmRemoteDirEdit_ = nullptr;
    QTableWidget* fmTable_ = nullptr;
    QLabel* fmStatusLabel_ = nullptr;

    // Network
    QLabel* netSummaryLabel_ = nullptr;

    // Performance
    RadialGauge* perfHostRamGauge_ = nullptr;
    RadialGauge* perfSwapGauge_ = nullptr;
    RadialGauge* perfGuestAllocGauge_ = nullptr;
    QLabel* monHostRssLabel_ = nullptr;
    QLabel* monHostPeakLabel_ = nullptr;
    QLabel* monHostCpuLabel_ = nullptr;
    QLabel* monGuestRssLabel_ = nullptr;
    QLabel* monGuestCpuLabel_ = nullptr;
    QLabel* monCommitLabel_ = nullptr;
    QLabel* monGuestStateLabel_ = nullptr;
    QTimer* monitorTimer_ = nullptr;

    // Backup
    QLabel* backupStatusLabel_ = nullptr;
    QPlainTextEdit* backupLog_ = nullptr;

    // Settings
    QComboBox* setPresetCombo_ = nullptr;
    QComboBox* setBackendCombo_ = nullptr;
    QComboBox* setGraphicsCombo_ = nullptr;
    QSpinBox* setRamSpin_ = nullptr;
    QSpinBox* setCpuSpin_ = nullptr;
    QSpinBox* setStorageSpin_ = nullptr;
    QSpinBox* setWidthSpin_ = nullptr;
    QSpinBox* setHeightSpin_ = nullptr;
    QSpinBox* setDpiSpin_ = nullptr;
    ToggleSwitch* setAdbCheck_ = nullptr;
    QSpinBox* setAdbPortSpin_ = nullptr;
    ToggleSwitch* setHeadlessCheck_ = nullptr;
    QSpinBox* setRestartLimitSpin_ = nullptr;
    ToggleSwitch* setSoftFallbackCheck_ = nullptr;
    QLineEdit* setImageDirEdit_ = nullptr;
    QLineEdit* setDiskImageEdit_ = nullptr;
    QLineEdit* setDataDirEdit_ = nullptr;
    QLineEdit* setQemuEdit_ = nullptr;
    QLabel* setFeedbackLabel_ = nullptr;

    // Diagnostics & Terminal
    QTableWidget* diagTable_ = nullptr;
    QLineEdit* adbTermEdit_ = nullptr;
    QPlainTextEdit* adbTermOut_ = nullptr;
    QComboBox* diagLevelFilter_ = nullptr;
    QLineEdit* diagTextFilter_ = nullptr;
    QPlainTextEdit* diagLogView_ = nullptr;
};

} // namespace a2d::ui
