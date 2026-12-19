#include "MainWindow.hpp"

#include "platform/CapabilityDetector.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QHideEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMetaObject>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QShowEvent>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStyle>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <fstream>

namespace a2d::ui {
namespace {

constexpr int kPageDashboard = 0;
constexpr int kPageRuntime = 1;
constexpr int kPageDisplay = 2;
constexpr int kPageResources = 3;
constexpr int kPageSettings = 4;
constexpr int kPageDiagnostics = 5;

QFrame* makeCard(QWidget* parent = nullptr) {
    auto* frame = new QFrame(parent);
    frame->setProperty("class", "Card");
    return frame;
}

QLabel* makeLabel(const QString& text, const char* cssClass, QWidget* parent = nullptr) {
    auto* label = new QLabel(text, parent);
    if (cssClass != nullptr) {
        label->setProperty("class", cssClass);
    }
    return label;
}

void setBadgeStyle(QLabel* label, const QString& text, const char* cssClass) {
    label->setText(text);
    label->setProperty("class", cssClass);
    label->style()->unpolish(label);
    label->style()->polish(label);
}

const char* badgeClassForStatus(CapabilityStatus st) {
    switch (st) {
    case CapabilityStatus::Supported:     return "BadgeOk";
    case CapabilityStatus::Degraded:      return "BadgeWarn";
    case CapabilityStatus::Missing:       return "BadgeErr";
    case CapabilityStatus::Unknown:       return "BadgeWarn";
    case CapabilityStatus::NotApplicable: return "Muted";
    }
    return "Muted";
}

QString formatMiB(std::uint64_t kib) {
    return QString::number(static_cast<double>(kib) / 1024.0, 'f', 1) + " MiB";
}

} // namespace

MainWindow::MainWindow(const AppPaths& paths, QWidget* parent)
    : QMainWindow(parent),
      paths_(paths) {
    setWindowTitle("A2Droid — Android Runtime Manager");
    resize(1040, 680);
    setMinimumSize(820, 540);

    auto loaded = ConfigStore::load(paths_.configFile);
    if (loaded) {
        config_ = std::move(loaded.value());
        A2D_LOG_INFO("config", "Loaded config from " + paths_.configFile);
    } else {
        config_ = ConfigStore::defaultConfig();
        A2D_LOG_INFO("config", "Using default configuration (" + loaded.error().message + ")");
    }

    caps_ = CapabilityDetector::detect();
    runtimeManager_.setCapabilities(caps_);

    buildUi();
    applyConfigToUi();
    updateCapabilityViews();
    updateRuntimeStatusView(runtimeManager_.status());
    loadInitialLogs();

    runtimeManager_.setStateListener([this](const RuntimeStatus& st) {
        QMetaObject::invokeMethod(this, [this, st]() {
            updateRuntimeStatusView(st);
        }, Qt::QueuedConnection);
    });

    logListenerId_ = Logger::instance().addListener([this](const LogEntry& entry) {
        QMetaObject::invokeMethod(this, [this, entry]() {
            appendLogEntry(entry);
        }, Qt::QueuedConnection);
    });

    // Event-driven: timer only ticks while Resource Monitor page is active and visible.
    monitorTimer_ = new QTimer(this);
    monitorTimer_->setInterval(1500);
    connect(monitorTimer_, &QTimer::timeout, this, &MainWindow::onRefreshResources);

    A2D_LOG_INFO("ui", std::string("A2Droid v") + A2DROID_VERSION_STR + " initialized");
}

MainWindow::~MainWindow() {
    if (monitorTimer_ != nullptr) {
        monitorTimer_->stop();
    }
    if (logListenerId_ != 0) {
        Logger::instance().removeListener(logListenerId_);
        logListenerId_ = 0;
    }
    runtimeManager_.setStateListener(nullptr);
}

void MainWindow::hideEvent(QHideEvent* event) {
    if (monitorTimer_ != nullptr) {
        monitorTimer_->stop();
    }
    QMainWindow::hideEvent(event);
}

void MainWindow::showEvent(QShowEvent* event) {
    QMainWindow::showEvent(event);
    updateMonitorTimerState();
}

void MainWindow::buildUi() {
    auto* central = new QWidget(this);
    auto* root = new QHBoxLayout(central);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // Sidebar
    auto* sidebar = new QWidget(central);
    sidebar->setObjectName("Sidebar");
    sidebar->setFixedWidth(210);
    auto* sideLayout = new QVBoxLayout(sidebar);
    sideLayout->setContentsMargins(12, 16, 12, 12);
    sideLayout->setSpacing(10);

    auto* brandTitle = new QLabel("A2Droid", sidebar);
    brandTitle->setObjectName("BrandTitle");
    auto* brandSub = new QLabel(QString("v%1 · Lightweight Runtime").arg(A2DROID_VERSION_STR), sidebar);
    brandSub->setObjectName("BrandSubtitle");
    sideLayout->addWidget(brandTitle);
    sideLayout->addWidget(brandSub);

    navList_ = new QListWidget(sidebar);
    navList_->setObjectName("NavList");
    navList_->addItems({
        "Dashboard",
        "Runtime Status",
        "Android Display",
        "Resource Monitor",
        "Settings",
        "Diagnostics"
    });
    navList_->setCurrentRow(0);
    sideLayout->addWidget(navList_, 1);

    sidebarStateLabel_ = makeLabel("State: Stopped", "Muted", sidebar);
    sideLayout->addWidget(sidebarStateLabel_);

    // Pages
    pages_ = new QStackedWidget(central);
    pages_->addWidget(createDashboardPage());
    pages_->addWidget(createRuntimeStatusPage());
    pages_->addWidget(createDisplayPage());
    pages_->addWidget(createResourceMonitorPage());
    pages_->addWidget(createSettingsPage());
    pages_->addWidget(createDiagnosticsPage());

    root->addWidget(sidebar);
    root->addWidget(pages_, 1);
    setCentralWidget(central);

    connect(navList_, &QListWidget::currentRowChanged, this, &MainWindow::onNavigationChanged);
}

QWidget* MainWindow::createDashboardPage() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(24, 20, 24, 20);
    layout->setSpacing(16);

    layout->addWidget(makeLabel("Dashboard", "PageTitle", page));

    // Controls card
    auto* ctrlCard = makeCard(page);
    auto* ctrlLayout = new QVBoxLayout(ctrlCard);
    ctrlLayout->setContentsMargins(16, 16, 16, 16);
    ctrlLayout->setSpacing(12);

    auto* topRow = new QHBoxLayout();
    auto* statusCol = new QVBoxLayout();
    statusCol->addWidget(makeLabel("Android Runtime", "SectionTitle", ctrlCard));
    dashBackendLabel_ = makeLabel("Backend: Auto", "Muted", ctrlCard);
    statusCol->addWidget(dashBackendLabel_);
    topRow->addLayout(statusCol, 1);

    dashStateBadge_ = makeLabel("STOPPED", "BadgeWarn", ctrlCard);
    topRow->addWidget(dashStateBadge_);
    ctrlLayout->addLayout(topRow);

    dashMessageLabel_ = makeLabel("Ready for preflight checks.", "Muted", ctrlCard);
    dashMessageLabel_->setWordWrap(true);
    ctrlLayout->addWidget(dashMessageLabel_);

    auto* btnRow = new QHBoxLayout();
    startBtn_ = new QPushButton("Start Android", ctrlCard);
    startBtn_->setProperty("class", "Primary");
    stopBtn_ = new QPushButton("Stop", ctrlCard);
    stopBtn_->setProperty("class", "Danger");
    restartBtn_ = new QPushButton("Restart", ctrlCard);
    auto* refreshBtn = new QPushButton("Re-probe Host", ctrlCard);

    btnRow->addWidget(startBtn_);
    btnRow->addWidget(stopBtn_);
    btnRow->addWidget(restartBtn_);
    btnRow->addStretch();
    btnRow->addWidget(refreshBtn);
    ctrlLayout->addLayout(btnRow);
    layout->addWidget(ctrlCard);

    // Readiness grid
    auto* grid = new QGridLayout();
    grid->setSpacing(12);

    auto* containerCard = makeCard(page);
    auto* cLay = new QVBoxLayout(containerCard);
    cLay->setContentsMargins(16, 14, 16, 14);
    cLay->addWidget(makeLabel("Linux Container Backend", "SectionTitle", containerCard));
    dashContainerBadge_ = makeLabel("Checking...", "BadgeWarn", containerCard);
    dashContainerBadge_->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);
    cLay->addWidget(dashContainerBadge_);
    cLay->addWidget(makeLabel("Binder / Namespaces / Cgroups v2 / Wayland", "Muted", containerCard));
    grid->addWidget(containerCard, 0, 0);

    auto* vmCard = makeCard(page);
    auto* vLay = new QVBoxLayout(vmCard);
    vLay->setContentsMargins(16, 14, 16, 14);
    vLay->addWidget(makeLabel("Hardware VM Backend", "SectionTitle", vmCard));
    dashVmBadge_ = makeLabel("Checking...", "BadgeWarn", vmCard);
    dashVmBadge_->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);
    vLay->addWidget(dashVmBadge_);
    vLay->addWidget(makeLabel("WHPX (Windows) / KVM (Linux) + QEMU", "Muted", vmCard));
    grid->addWidget(vmCard, 0, 1);

    layout->addLayout(grid);

    // Host summary card
    auto* hostCard = makeCard(page);
    auto* hLay = new QVBoxLayout(hostCard);
    hLay->setContentsMargins(16, 14, 16, 14);
    hLay->addWidget(makeLabel("Host Summary", "SectionTitle", hostCard));
    dashHostSummary_ = makeLabel("", "Muted", hostCard);
    dashHostSummary_->setWordWrap(true);
    hLay->addWidget(dashHostSummary_);
    layout->addWidget(hostCard);

    layout->addStretch();

    connect(startBtn_, &QPushButton::clicked, this, &MainWindow::onStartClicked);
    connect(stopBtn_, &QPushButton::clicked, this, &MainWindow::onStopClicked);
    connect(restartBtn_, &QPushButton::clicked, this, &MainWindow::onRestartClicked);
    connect(refreshBtn, &QPushButton::clicked, this, &MainWindow::onRefreshCapabilities);
    return page;
}

QWidget* MainWindow::createRuntimeStatusPage() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(24, 20, 24, 20);
    layout->setSpacing(14);

    layout->addWidget(makeLabel("Runtime Status", "PageTitle", page));

    auto* infoCard = makeCard(page);
    auto* form = new QFormLayout(infoCard);
    form->setContentsMargins(16, 14, 16, 14);
    rtStateValue_ = makeLabel("Stopped", nullptr, infoCard);
    rtBackendValue_ = makeLabel("None", nullptr, infoCard);
    rtSummaryValue_ = makeLabel("", "Muted", infoCard);
    rtSummaryValue_->setWordWrap(true);
    form->addRow("State:", rtStateValue_);
    form->addRow("Active Backend:", rtBackendValue_);
    form->addRow("Preflight Summary:", rtSummaryValue_);
    layout->addWidget(infoCard);

    layout->addWidget(makeLabel("Active Backend Preflight Checks", "SectionTitle", page));

    rtPreflightTable_ = new QTableWidget(0, 3, page);
    rtPreflightTable_->setHorizontalHeaderLabels({"Check", "Status", "Detail"});
    rtPreflightTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    rtPreflightTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    rtPreflightTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    rtPreflightTable_->verticalHeader()->setVisible(false);
    rtPreflightTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    rtPreflightTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    rtPreflightTable_->setAlternatingRowColors(true);
    layout->addWidget(rtPreflightTable_, 1);

    return page;
}

QWidget* MainWindow::createDisplayPage() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(24, 20, 24, 20);
    layout->setSpacing(14);

    layout->addWidget(makeLabel("Android Display", "PageTitle", page));

    auto* surface = makeCard(page);
    auto* sLay = new QVBoxLayout(surface);
    sLay->setContentsMargins(24, 24, 24, 24);
    sLay->setAlignment(Qt::AlignCenter);
    auto* title = makeLabel("No Active Display Surface", "SectionTitle", surface);
    title->setAlignment(Qt::AlignCenter);
    auto* desc = makeLabel(
        "Display surface integration (Wayland subsurface / SDL3 / VirGL) is scheduled for Phase 4.\n"
        "Start a runtime backend once configured in Phase 2 to attach guest output here.",
        "Muted",
        surface
    );
    desc->setAlignment(Qt::AlignCenter);
    desc->setWordWrap(true);
    sLay->addWidget(title);
    sLay->addWidget(desc);

    layout->addWidget(surface, 1);
    return page;
}

QWidget* MainWindow::createResourceMonitorPage() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(24, 20, 24, 20);
    layout->setSpacing(14);

    auto* headerRow = new QHBoxLayout();
    headerRow->addWidget(makeLabel("Resource Monitor", "PageTitle", page));
    headerRow->addStretch();
    auto* refreshBtn = new QPushButton("Refresh Now", page);
    headerRow->addWidget(refreshBtn);
    layout->addLayout(headerRow);

    layout->addWidget(makeLabel(
        "Sampling runs only while this screen is visible. Host app memory is measured separately from guest RAM.",
        "Muted",
        page
    ));

    auto* grid = new QGridLayout();
    grid->setSpacing(12);

    auto* rssCard = makeCard(page);
    auto* rLay = new QVBoxLayout(rssCard);
    rLay->setContentsMargins(16, 14, 16, 14);
    rLay->addWidget(makeLabel("Host App RSS", "Muted", rssCard));
    monHostRssLabel_ = makeLabel("—", "MetricValue", rssCard);
    rLay->addWidget(monHostRssLabel_);
    grid->addWidget(rssCard, 0, 0);

    auto* peakCard = makeCard(page);
    auto* pLay = new QVBoxLayout(peakCard);
    pLay->setContentsMargins(16, 14, 16, 14);
    pLay->addWidget(makeLabel("Host App Peak RSS (VmHWM)", "Muted", peakCard));
    monHostPeakLabel_ = makeLabel("—", "MetricValue", peakCard);
    pLay->addWidget(monHostPeakLabel_);
    grid->addWidget(peakCard, 0, 1);

    auto* cpuCard = makeCard(page);
    auto* cLay = new QVBoxLayout(cpuCard);
    cLay->setContentsMargins(16, 14, 16, 14);
    cLay->addWidget(makeLabel("Host App CPU", "Muted", cpuCard));
    monHostCpuLabel_ = makeLabel("—", "MetricValue", cpuCard);
    cLay->addWidget(monHostCpuLabel_);
    grid->addWidget(cpuCard, 0, 2);

    layout->addLayout(grid);

    auto* sysCard = makeCard(page);
    auto* sysLay = new QVBoxLayout(sysCard);
    sysLay->setContentsMargins(16, 14, 16, 14);
    sysLay->addWidget(makeLabel("System Memory", "SectionTitle", sysCard));
    monSysRamLabel_ = makeLabel("—", "Muted", sysCard);
    monSysRamBar_ = new QProgressBar(sysCard);
    monSysRamBar_->setRange(0, 100);
    sysLay->addWidget(monSysRamLabel_);
    sysLay->addWidget(monSysRamBar_);
    layout->addWidget(sysCard);

    auto* guestCard = makeCard(page);
    auto* gLay = new QVBoxLayout(guestCard);
    gLay->setContentsMargins(16, 14, 16, 14);
    gLay->addWidget(makeLabel("Android Guest Memory", "SectionTitle", guestCard));
    monGuestStateLabel_ = makeLabel("No guest running (0.0 MiB)", "Muted", guestCard);
    gLay->addWidget(monGuestStateLabel_);
    layout->addWidget(guestCard);

    layout->addStretch();
    connect(refreshBtn, &QPushButton::clicked, this, &MainWindow::onRefreshResources);
    return page;
}

QWidget* MainWindow::createSettingsPage() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(24, 20, 24, 20);
    layout->setSpacing(14);

    layout->addWidget(makeLabel("Settings", "PageTitle", page));

    auto* card = makeCard(page);
    auto* form = new QFormLayout(card);
    form->setContentsMargins(18, 16, 18, 16);
    form->setSpacing(10);

    setBackendCombo_ = new QComboBox(card);
    setBackendCombo_->addItem("Auto", static_cast<int>(BackendType::Auto));
    setBackendCombo_->addItem("Linux Container", static_cast<int>(BackendType::LinuxContainer));
    setBackendCombo_->addItem("Windows QEMU + WHPX", static_cast<int>(BackendType::WindowsQemu));

    setGraphicsCombo_ = new QComboBox(card);
    setGraphicsCombo_->addItem("Auto", static_cast<int>(GraphicsMode::Auto));
    setGraphicsCombo_->addItem("Vulkan", static_cast<int>(GraphicsMode::Vulkan));
    setGraphicsCombo_->addItem("OpenGL", static_cast<int>(GraphicsMode::OpenGL));
    setGraphicsCombo_->addItem("VirGL", static_cast<int>(GraphicsMode::VirGL));
    setGraphicsCombo_->addItem("Software", static_cast<int>(GraphicsMode::Software));

    setRamSpin_ = new QSpinBox(card);
    setRamSpin_->setRange(512, 65536);
    setRamSpin_->setSingleStep(256);
    setRamSpin_->setSuffix(" MiB");

    setCpuSpin_ = new QSpinBox(card);
    setCpuSpin_->setRange(1, 128);

    auto* resRow = new QHBoxLayout();
    setWidthSpin_ = new QSpinBox(card);
    setWidthSpin_->setRange(320, 7680);
    setHeightSpin_ = new QSpinBox(card);
    setHeightSpin_->setRange(240, 4320);
    setDpiSpin_ = new QSpinBox(card);
    setDpiSpin_->setRange(72, 640);
    resRow->addWidget(setWidthSpin_);
    resRow->addWidget(new QLabel("×", card));
    resRow->addWidget(setHeightSpin_);
    resRow->addWidget(new QLabel("DPI:", card));
    resRow->addWidget(setDpiSpin_);

    setAdbCheck_ = new QCheckBox("Enable ADB forwarding", card);
    setAdbPortSpin_ = new QSpinBox(card);
    setAdbPortSpin_->setRange(1024, 65535);
    setSoftFallbackCheck_ = new QCheckBox("Allow slow software emulation fallback (explicit opt-in)", card);

    auto* imgRow = new QHBoxLayout();
    setImageDirEdit_ = new QLineEdit(card);
    setImageDirEdit_->setPlaceholderText("Path containing system.img/vendor.img or android.qcow2");
    auto* browseBtn = new QPushButton("Browse…", card);
    imgRow->addWidget(setImageDirEdit_, 1);
    imgRow->addWidget(browseBtn);

    setDataDirEdit_ = new QLineEdit(card);
    setQemuEdit_ = new QLineEdit(card);
    setQemuEdit_->setPlaceholderText("Leave empty to resolve qemu-system-x86_64 via PATH");

    form->addRow("Backend:", setBackendCombo_);
    form->addRow("Graphics Mode:", setGraphicsCombo_);
    form->addRow("Android RAM:", setRamSpin_);
    form->addRow("Android CPU Cores:", setCpuSpin_);
    form->addRow("Resolution:", resRow);
    form->addRow("ADB:", setAdbCheck_);
    form->addRow("ADB Port:", setAdbPortSpin_);
    form->addRow("Image Directory:", imgRow);
    form->addRow("Data Directory:", setDataDirEdit_);
    form->addRow("QEMU Executable:", setQemuEdit_);
    form->addRow("", setSoftFallbackCheck_);

    layout->addWidget(card);

    auto* saveRow = new QHBoxLayout();
    auto* saveBtn = new QPushButton("Save Settings", page);
    saveBtn->setProperty("class", "Primary");
    setFeedbackLabel_ = makeLabel("", "Muted", page);
    saveRow->addWidget(saveBtn);
    saveRow->addWidget(setFeedbackLabel_, 1);
    layout->addLayout(saveRow);
    layout->addWidget(makeLabel(QString("Config file: %1").arg(QString::fromStdString(paths_.configFile)), "Muted", page));
    layout->addStretch();

    connect(browseBtn, &QPushButton::clicked, this, &MainWindow::onBrowseImageDir);
    connect(saveBtn, &QPushButton::clicked, this, &MainWindow::onSaveSettings);
    return page;
}

QWidget* MainWindow::createDiagnosticsPage() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(24, 20, 24, 20);
    layout->setSpacing(12);

    auto* topRow = new QHBoxLayout();
    topRow->addWidget(makeLabel("Diagnostics", "PageTitle", page));
    topRow->addStretch();
    auto* reprobeBtn = new QPushButton("Re-probe", page);
    auto* exportBtn = new QPushButton("Export Report…", page);
    auto* clearBtn = new QPushButton("Clear Logs", page);
    topRow->addWidget(reprobeBtn);
    topRow->addWidget(exportBtn);
    topRow->addWidget(clearBtn);
    layout->addLayout(topRow);

    diagTable_ = new QTableWidget(0, 3, page);
    diagTable_->setHorizontalHeaderLabels({"Capability", "Status", "Details"});
    diagTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    diagTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    diagTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    diagTable_->verticalHeader()->setVisible(false);
    diagTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    diagTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    diagTable_->setAlternatingRowColors(true);
    layout->addWidget(diagTable_, 1);

    layout->addWidget(makeLabel("Runtime Logs", "SectionTitle", page));
    diagLogView_ = new QPlainTextEdit(page);
    diagLogView_->setReadOnly(true);
    diagLogView_->setMaximumBlockCount(1000);
    layout->addWidget(diagLogView_, 1);

    connect(reprobeBtn, &QPushButton::clicked, this, &MainWindow::onRefreshCapabilities);
    connect(exportBtn, &QPushButton::clicked, this, &MainWindow::onExportDiagnostics);
    connect(clearBtn, &QPushButton::clicked, this, &MainWindow::onClearLogs);
    return page;
}

void MainWindow::applyConfigToUi() {
    setBackendCombo_->setCurrentIndex(setBackendCombo_->findData(static_cast<int>(config_.backend)));
    setGraphicsCombo_->setCurrentIndex(setGraphicsCombo_->findData(static_cast<int>(config_.graphics)));
    setRamSpin_->setValue(static_cast<int>(config_.ramMiB));
    setCpuSpin_->setValue(static_cast<int>(config_.cpuCores));
    setWidthSpin_->setValue(static_cast<int>(config_.width));
    setHeightSpin_->setValue(static_cast<int>(config_.height));
    setDpiSpin_->setValue(static_cast<int>(config_.dpi));
    setAdbCheck_->setChecked(config_.enableAdb);
    setAdbPortSpin_->setValue(static_cast<int>(config_.adbPort));
    setSoftFallbackCheck_->setChecked(config_.allowSoftwareFallback);
    setImageDirEdit_->setText(QString::fromStdString(config_.androidImageDir));
    setDataDirEdit_->setText(QString::fromStdString(config_.dataDir));
    setQemuEdit_->setText(QString::fromStdString(config_.qemuExecutable));
}

void MainWindow::updateCapabilityViews() {
    const QString summary = QString("%1  ·  Kernel %2 (%3)\nCPU: %4 (%5 threads)  ·  RAM: %6 MiB available / %7 MiB total\nGPU: %8")
        .arg(QString::fromStdString(caps_.osName))
        .arg(QString::fromStdString(caps_.kernelVersion))
        .arg(QString::fromStdString(caps_.architecture))
        .arg(QString::fromStdString(caps_.cpuModel))
        .arg(caps_.logicalCores)
        .arg(caps_.availableRamMiB)
        .arg(caps_.totalRamMiB)
        .arg(QString::fromStdString(caps_.gpuInfo));
    dashHostSummary_->setText(summary);

    setBadgeStyle(dashContainerBadge_,
                  caps_.containerReady ? "READY" : "MISSING PREREQS",
                  caps_.containerReady ? "BadgeOk" : "BadgeWarn");
    setBadgeStyle(dashVmBadge_,
                  caps_.vmReady ? "READY" : "UNAVAILABLE",
                  caps_.vmReady ? "BadgeOk" : "BadgeErr");

    const BackendType active = runtimeManager_.resolveBackend(config_.backend);
    dashBackendLabel_->setText(QString("Backend: %1").arg(toString(active)));

    // Populate diagnostics capability table
    diagTable_->setRowCount(static_cast<int>(caps_.checks.size()));
    for (int i = 0; i < static_cast<int>(caps_.checks.size()); ++i) {
        const auto& item = caps_.checks[static_cast<std::size_t>(i)];
        diagTable_->setItem(i, 0, new QTableWidgetItem(QString::fromStdString(item.name)));
        auto* statusItem = new QTableWidgetItem(toString(item.status));
        diagTable_->setItem(i, 1, statusItem);
        diagTable_->setItem(i, 2, new QTableWidgetItem(QString::fromStdString(item.detail)));
        (void)badgeClassForStatus(item.status);
    }

    // Populate runtime preflight table
    const PreflightReport pf = runtimeManager_.runPreflight(config_);
    rtSummaryValue_->setText(QString::fromStdString(pf.summary));
    rtPreflightTable_->setRowCount(static_cast<int>(pf.checks.size()));
    for (int i = 0; i < static_cast<int>(pf.checks.size()); ++i) {
        const auto& item = pf.checks[static_cast<std::size_t>(i)];
        rtPreflightTable_->setItem(i, 0, new QTableWidgetItem(QString::fromStdString(item.name)));
        rtPreflightTable_->setItem(i, 1, new QTableWidgetItem(toString(item.status)));
        rtPreflightTable_->setItem(i, 2, new QTableWidgetItem(QString::fromStdString(item.detail)));
    }
}

void MainWindow::updateRuntimeStatusView(const RuntimeStatus& status) {
    const QString stateStr = QString::fromLatin1(toString(status.state));
    sidebarStateLabel_->setText("State: " + stateStr);
    rtStateValue_->setText(stateStr);
    rtBackendValue_->setText(QString::fromStdString(status.backendName));
    dashMessageLabel_->setText(QString::fromStdString(status.statusMessage));

    const char* badge = "BadgeWarn";
    if (status.state == RuntimeState::Running) {
        badge = "BadgeOk";
    } else if (status.state == RuntimeState::Error) {
        badge = "BadgeErr";
    }
    setBadgeStyle(dashStateBadge_, stateStr.toUpper(), badge);

    const bool running = (status.state == RuntimeState::Running);
    startBtn_->setEnabled(!running);
    stopBtn_->setEnabled(running);
    restartBtn_->setEnabled(running);
}

void MainWindow::updateMonitorTimerState() {
    if (monitorTimer_ == nullptr) {
        return;
    }
    const bool shouldPoll = isVisible() && pages_->currentIndex() == kPageResources;
    if (shouldPoll) {
        onRefreshResources();
        if (!monitorTimer_->isActive()) {
            monitorTimer_->start();
        }
    } else if (monitorTimer_->isActive()) {
        monitorTimer_->stop();
    }
}

void MainWindow::appendLogEntry(const LogEntry& entry) {
    if (diagLogView_ == nullptr) {
        return;
    }
    diagLogView_->appendPlainText(QString("%1 [%2] [%3] %4")
        .arg(QString::fromStdString(entry.timestamp))
        .arg(toString(entry.level))
        .arg(QString::fromStdString(entry.component))
        .arg(QString::fromStdString(entry.message)));
}

void MainWindow::loadInitialLogs() {
    for (const auto& entry : Logger::instance().recentEntries()) {
        appendLogEntry(entry);
    }
}

void MainWindow::onNavigationChanged(int row) {
    pages_->setCurrentIndex(row);
    updateMonitorTimerState();
}

void MainWindow::onStartClicked() {
    auto res = runtimeManager_.start(config_);
    if (!res) {
        dashMessageLabel_->setText(QString::fromStdString(res.error().message));
    }
    updateCapabilityViews();
}

void MainWindow::onStopClicked() {
    auto res = runtimeManager_.stop();
    if (!res) {
        dashMessageLabel_->setText(QString::fromStdString(res.error().message));
    }
}

void MainWindow::onRestartClicked() {
    auto res = runtimeManager_.restart(config_);
    if (!res) {
        dashMessageLabel_->setText(QString::fromStdString(res.error().message));
    }
}

void MainWindow::onRefreshCapabilities() {
    caps_ = CapabilityDetector::detect();
    runtimeManager_.setCapabilities(caps_);
    updateCapabilityViews();
    A2D_LOG_INFO("platform", "Host capabilities re-probed");
}

void MainWindow::onRefreshResources() {
    const ResourceSnapshot snap = monitor_.sample();
    monHostRssLabel_->setText(formatMiB(snap.hostProcessRssKiB));
    monHostPeakLabel_->setText(formatMiB(snap.hostProcessPeakRssKiB));
    monHostCpuLabel_->setText(QString::number(snap.hostProcessCpuPercent, 'f', 2) + "%");

    if (snap.systemTotalRamKiB > 0) {
        const std::uint64_t usedKiB = snap.systemTotalRamKiB > snap.systemAvailableRamKiB
            ? (snap.systemTotalRamKiB - snap.systemAvailableRamKiB) : 0;
        const int pct = static_cast<int>((usedKiB * 100) / snap.systemTotalRamKiB);
        monSysRamBar_->setValue(pct);
        monSysRamLabel_->setText(QString("%1 used / %2 total (%3 available)")
            .arg(formatMiB(usedKiB))
            .arg(formatMiB(snap.systemTotalRamKiB))
            .arg(formatMiB(snap.systemAvailableRamKiB)));
    }

    monGuestStateLabel_->setText(snap.guestRunning
        ? QString("Guest RSS: %1 · CPU: %2%")
              .arg(formatMiB(snap.guestRssKiB))
              .arg(QString::number(snap.guestCpuPercent, 'f', 1))
        : "No guest running (0.0 MiB)");
}

void MainWindow::onSaveSettings() {
    RuntimeConfig next = config_;
    next.backend = static_cast<BackendType>(setBackendCombo_->currentData().toInt());
    next.graphics = static_cast<GraphicsMode>(setGraphicsCombo_->currentData().toInt());
    next.ramMiB = static_cast<std::uint32_t>(setRamSpin_->value());
    next.cpuCores = static_cast<std::uint32_t>(setCpuSpin_->value());
    next.width = static_cast<std::uint32_t>(setWidthSpin_->value());
    next.height = static_cast<std::uint32_t>(setHeightSpin_->value());
    next.dpi = static_cast<std::uint32_t>(setDpiSpin_->value());
    next.enableAdb = setAdbCheck_->isChecked();
    next.adbPort = static_cast<std::uint16_t>(setAdbPortSpin_->value());
    next.allowSoftwareFallback = setSoftFallbackCheck_->isChecked();
    next.androidImageDir = setImageDirEdit_->text().trimmed().toStdString();
    next.dataDir = setDataDirEdit_->text().trimmed().toStdString();
    next.qemuExecutable = setQemuEdit_->text().trimmed().toStdString();

    auto valid = ConfigStore::validate(next, caps_.logicalCores, caps_.totalRamMiB);
    if (!valid) {
        setFeedbackLabel_->setText("Error: " + QString::fromStdString(valid.error().message));
        return;
    }

    auto saved = ConfigStore::save(paths_.configFile, next);
    if (!saved) {
        setFeedbackLabel_->setText("Save failed: " + QString::fromStdString(saved.error().message));
        A2D_LOG_ERROR("config", saved.error().message);
        return;
    }

    config_ = std::move(next);
    setFeedbackLabel_->setText("Saved.");
    A2D_LOG_INFO("config", "Settings saved to " + paths_.configFile);
    updateCapabilityViews();
}

void MainWindow::onBrowseImageDir() {
    const QString dir = QFileDialog::getExistingDirectory(this, "Select Android Image Directory", setImageDirEdit_->text());
    if (!dir.isEmpty()) {
        setImageDirEdit_->setText(dir);
    }
}

void MainWindow::onClearLogs() {
    Logger::instance().clear();
    diagLogView_->clear();
}

void MainWindow::onExportDiagnostics() {
    const QString target = QFileDialog::getSaveFileName(this, "Export Diagnostics Report", "a2droid-diagnostics.txt", "Text Files (*.txt)");
    if (target.isEmpty()) {
        return;
    }
    std::ofstream out(target.toStdString(), std::ios::out | std::ios::trunc);
    if (!out.is_open()) {
        A2D_LOG_ERROR("diagnostics", "Failed to write report to " + target.toStdString());
        return;
    }
    out << CapabilityDetector::formatReport(caps_) << "\nPreflight:\n"
        << runtimeManager_.runPreflight(config_).summary << "\n";
    A2D_LOG_INFO("diagnostics", "Exported report to " + target.toStdString());
}

} // namespace a2d::ui
