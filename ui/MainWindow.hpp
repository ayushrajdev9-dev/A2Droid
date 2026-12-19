#pragma once

#include "core/Config.hpp"
#include "core/Logger.hpp"
#include "core/Types.hpp"
#include "monitoring/ResourceMonitor.hpp"
#include "runtime/RuntimeManager.hpp"

#include <QMainWindow>
#include <cstdint>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QSpinBox;
class QStackedWidget;
class QTableWidget;
class QTimer;

namespace a2d::ui {

class MainWindow final : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(const AppPaths& paths, QWidget* parent = nullptr);
    ~MainWindow() override;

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
    void onClearLogs();
    void onExportDiagnostics();

private:
    void buildUi();
    QWidget* createDashboardPage();
    QWidget* createRuntimeStatusPage();
    QWidget* createDisplayPage();
    QWidget* createResourceMonitorPage();
    QWidget* createSettingsPage();
    QWidget* createDiagnosticsPage();

    void applyConfigToUi();
    void updateCapabilityViews();
    void updateRuntimeStatusView(const RuntimeStatus& status);
    void updateMonitorTimerState();
    void appendLogEntry(const LogEntry& entry);
    void loadInitialLogs();

    AppPaths paths_;
    RuntimeConfig config_;
    HostCapabilities caps_;
    RuntimeManager runtimeManager_;
    ResourceMonitor monitor_;
    std::uint64_t logListenerId_ = 0;

    // Navigation
    QListWidget* navList_ = nullptr;
    QStackedWidget* pages_ = nullptr;
    QLabel* sidebarStateLabel_ = nullptr;

    // Dashboard widgets
    QLabel* dashStateBadge_ = nullptr;
    QLabel* dashBackendLabel_ = nullptr;
    QLabel* dashHostSummary_ = nullptr;
    QLabel* dashContainerBadge_ = nullptr;
    QLabel* dashVmBadge_ = nullptr;
    QLabel* dashMessageLabel_ = nullptr;
    QPushButton* startBtn_ = nullptr;
    QPushButton* stopBtn_ = nullptr;
    QPushButton* restartBtn_ = nullptr;

    // Runtime Status widgets
    QLabel* rtStateValue_ = nullptr;
    QLabel* rtBackendValue_ = nullptr;
    QLabel* rtSummaryValue_ = nullptr;
    QTableWidget* rtPreflightTable_ = nullptr;

    // Resource Monitor widgets
    QLabel* monHostRssLabel_ = nullptr;
    QLabel* monHostPeakLabel_ = nullptr;
    QLabel* monHostCpuLabel_ = nullptr;
    QLabel* monSysRamLabel_ = nullptr;
    QProgressBar* monSysRamBar_ = nullptr;
    QLabel* monGuestStateLabel_ = nullptr;
    QTimer* monitorTimer_ = nullptr;

    // Settings widgets
    QComboBox* setBackendCombo_ = nullptr;
    QComboBox* setGraphicsCombo_ = nullptr;
    QSpinBox* setRamSpin_ = nullptr;
    QSpinBox* setCpuSpin_ = nullptr;
    QSpinBox* setWidthSpin_ = nullptr;
    QSpinBox* setHeightSpin_ = nullptr;
    QSpinBox* setDpiSpin_ = nullptr;
    QCheckBox* setAdbCheck_ = nullptr;
    QSpinBox* setAdbPortSpin_ = nullptr;
    QCheckBox* setSoftFallbackCheck_ = nullptr;
    QLineEdit* setImageDirEdit_ = nullptr;
    QLineEdit* setDataDirEdit_ = nullptr;
    QLineEdit* setQemuEdit_ = nullptr;
    QLabel* setFeedbackLabel_ = nullptr;

    // Diagnostics widgets
    QTableWidget* diagTable_ = nullptr;
    QPlainTextEdit* diagLogView_ = nullptr;
};

} // namespace a2d::ui
