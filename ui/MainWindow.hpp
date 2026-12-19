#pragma once

#include "core/Config.hpp"
#include "core/DeviceProfile.hpp"
#include "core/Logger.hpp"
#include "core/Types.hpp"
#include "monitoring/ResourceMonitor.hpp"
#include "runtime/RuntimeManager.hpp"

#include <QMainWindow>
#include <QVector>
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
    void onBrowseImageDir();
    void onBrowseDiskImage();
    void onClearLogs();
    void onExportDiagnostics();

    // Device Manager
    void onDeviceFilterChanged(const QString& text);
    void onToggleNewDevicePanel();
    void onCreateDeviceFromTemplate();
    void onCloneSelectedDevice();
    void onDeleteSelectedDevice();

    // Emulator Studio & Hardware Rail
    void onToolRailClicked(int id);
    void onRotateOrientation();
    void onGpsPresetChanged(int idx);
    void onBrowseApk();

    // Logs
    void onLogFilterChanged();

private:
    void buildUi();
    QWidget* createTopBar();
    QWidget* createDevicesPage();
    QWidget* createEmulatorPage();
    QWidget* createToolDrawer();
    QWidget* createRuntimePage();
    QWidget* createPerformancePage();
    QWidget* createSettingsPage();
    QWidget* createDiagnosticsPage();

    void loadDevices();
    void saveDevices();
    void rebuildDeviceTable();
    void selectDeviceById(const std::string& id);
    DeviceProfile* activeDevice();
    const DeviceProfile* activeDevice() const;

    void applyActiveConfigToUi();
    void updateBezelPreview();
    void updateCapabilityViews();
    void updateRuntimeStatusView(const RuntimeStatus& status);
    void updateCommandPreview();
    void updateSnapshotInfo();
    void updateMonitorTimerState();
    void appendLogEntry(const LogEntry& entry);
    void rebuildLogView();

    AppPaths paths_;
    std::string devicesFilePath_;
    std::vector<DeviceProfile> devices_;
    std::string activeDeviceId_;
    RuntimeConfig config_;
    HostCapabilities caps_;
    RuntimeManager runtimeManager_;
    ResourceMonitor monitor_;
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

    // Devices page
    QLineEdit* devSearchEdit_ = nullptr;
    QWidget* devListContainer_ = nullptr;
    QVBoxLayout* devListLayout_ = nullptr;
    QFrame* newDevPanel_ = nullptr;
    QComboBox* newDevTemplateCombo_ = nullptr;
    QLineEdit* newDevNameEdit_ = nullptr;
    QSpinBox* newDevRamSpin_ = nullptr;
    QSpinBox* newDevCpuSpin_ = nullptr;
    QSpinBox* newDevStorageSpin_ = nullptr;
    QLabel* devSummaryLabel_ = nullptr;
    QPushButton* devCloneBtn_ = nullptr;
    QPushButton* devDeleteBtn_ = nullptr;
    QPushButton* devLaunchBtn_ = nullptr;

    // Emulator Studio
    DeviceChassis* phoneBezel_ = nullptr;
    QFrame* phoneScreen_ = nullptr;
    QLabel* emuScreenTitle_ = nullptr;
    QLabel* emuScreenDetail_ = nullptr;
    QLabel* emuScreenBadge_ = nullptr;
    QLabel* emuFooterNote_ = nullptr;
    QButtonGroup* toolRailGroup_ = nullptr;
    QFrame* toolDrawer_ = nullptr;
    QStackedWidget* toolDrawerPages_ = nullptr;
    QLabel* toolDrawerTitle_ = nullptr;
    QLabel* snapshotStatusLabel_ = nullptr;

    // Staged hardware controls
    QComboBox* gpsPresetCombo_ = nullptr;
    QDoubleSpinBox* gpsLatSpin_ = nullptr;
    QDoubleSpinBox* gpsLonSpin_ = nullptr;
    QSlider* batterySlider_ = nullptr;
    QLabel* batteryValLabel_ = nullptr;
    QLineEdit* apkPathEdit_ = nullptr;

    // Runtime page
    QLabel* rtStateValue_ = nullptr;
    QLabel* rtBackendValue_ = nullptr;
    QLabel* rtGuestPidValue_ = nullptr;
    QLabel* rtSummaryValue_ = nullptr;
    QTableWidget* rtPreflightTable_ = nullptr;
    QPlainTextEdit* rtCommandPreview_ = nullptr;

    // Performance page
    QLabel* monHostRssLabel_ = nullptr;
    QLabel* monHostPeakLabel_ = nullptr;
    QLabel* monHostCpuLabel_ = nullptr;
    QLabel* monGuestRssLabel_ = nullptr;
    QLabel* monGuestCpuLabel_ = nullptr;
    QLabel* monSysRamLabel_ = nullptr;
    QProgressBar* monSysRamBar_ = nullptr;
    QLabel* monGuestStateLabel_ = nullptr;
    QTimer* monitorTimer_ = nullptr;

    // Settings page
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

    // Diagnostics page
    QTableWidget* diagTable_ = nullptr;
    QComboBox* diagLevelFilter_ = nullptr;
    QLineEdit* diagTextFilter_ = nullptr;
    QPlainTextEdit* diagLogView_ = nullptr;
};

} // namespace a2d::ui
