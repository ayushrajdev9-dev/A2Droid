#include "MainWindow.hpp"

#include "Icons.hpp"
#include "platform/CapabilityDetector.hpp"
#include "runtime/QemuVmBackend.hpp"
#include "runtime/linux/LinuxContainerBackend.hpp"

#include <QAbstractItemView>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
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
#include <QScrollArea>
#include <QShowEvent>
#include <QSlider>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStyle>
#include <QTableWidget>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace a2d::ui {
namespace {

constexpr int kPageDevices = 0;
constexpr int kPageEmulator = 1;
constexpr int kPageRuntime = 2;
constexpr int kPagePerformance = 3;
constexpr int kPageSettings = 4;
constexpr int kPageDiagnostics = 5;

QFrame* makeFrame(const char* cssClass, QWidget* parent = nullptr) {
    auto* f = new QFrame(parent);
    if (cssClass != nullptr) {
        f->setProperty("class", cssClass);
    }
    return f;
}

QLabel* makeLabel(const QString& text, const char* cssClass = nullptr, QWidget* parent = nullptr) {
    auto* l = new QLabel(text, parent);
    if (cssClass != nullptr) {
        l->setProperty("class", cssClass);
    }
    return l;
}

void setPill(QLabel* label, const QString& text, const char* cssClass) {
    if (label == nullptr) {
        return;
    }
    label->setText(text);
    label->setProperty("class", cssClass);
    label->style()->unpolish(label);
    label->style()->polish(label);
}

const char* pillClassForStatus(CapabilityStatus st) {
    switch (st) {
    case CapabilityStatus::Supported:     return "PillOk";
    case CapabilityStatus::Degraded:      return "PillWarn";
    case CapabilityStatus::Missing:       return "PillErr";
    case CapabilityStatus::Unknown:       return "PillWarn";
    case CapabilityStatus::NotApplicable: return "PillNeutral";
    }
    return "PillNeutral";
}

QString formatMiB(std::uint64_t kib) {
    return QString::number(static_cast<double>(kib) / 1024.0, 'f', 1) + " MiB";
}

QString backendShortLabel(BackendType b) {
    switch (b) {
    case BackendType::LinuxContainer: return "Linux Container";
    case BackendType::LinuxKvm:       return "Linux KVM";
    case BackendType::WindowsQemu:    return "Windows WHPX";
    case BackendType::Auto:           return "Auto";
    }
    return "Unknown";
}

QLabel* makeGateNotice(const QString& text, QWidget* parent) {
    auto* l = makeLabel(text, "Muted", parent);
    l->setWordWrap(true);
    l->setStyleSheet("background-color:#1D1A14; border:1px solid #4A3A20; border-radius:6px; padding:8px 10px; color:#E8C47C;");
    return l;
}

} // namespace

MainWindow::MainWindow(const AppPaths& paths, QWidget* parent)
    : QMainWindow(parent),
      paths_(paths),
      devicesFilePath_((std::filesystem::path(paths.configDir) / "devices.ini").string()) {
    setWindowTitle("A2Droid Studio — Virtual Android Device Manager");
    setWindowIcon(icons::make(icons::Kind::Logo, Qt::white, 32));
    resize(1240, 780);
    setMinimumSize(640, 540);

    auto loaded = ConfigStore::load(paths_.configFile);
    if (loaded) {
        config_ = std::move(loaded.value());
        A2D_LOG_INFO("config", "Loaded config from " + paths_.configFile);
    } else {
        config_ = ConfigStore::defaultConfig();
        A2D_LOG_INFO("config", "Using default config (" + loaded.error().message + ")");
    }

    caps_ = CapabilityDetector::detect();
    // Keep conservative default RAM on low-memory hosts.
    if (!loaded && caps_.totalRamMiB > 0 && caps_.totalRamMiB < 4096) {
        config_.ramMiB = std::max<std::uint32_t>(1024, static_cast<std::uint32_t>(caps_.totalRamMiB / 2));
    }
    runtimeManager_.setCapabilities(caps_);

    loadDevices();
    buildUi();
    rebuildDeviceTable();
    applyActiveConfigToUi();
    updateBezelPreview();
    updateCapabilityViews();
    updateRuntimeStatusView(runtimeManager_.status());
    updateCommandPreview();
    updateSnapshotInfo();
    rebuildLogView();

    const ResourceSnapshot initialSnap = monitor_.sample(0);
    topRamLabel_->setText("Host " + formatMiB(initialSnap.hostProcessRssKiB));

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

    // Event-driven: timer only ticks while Performance page is active and visible.
    monitorTimer_ = new QTimer(this);
    monitorTimer_->setInterval(1500);
    connect(monitorTimer_, &QTimer::timeout, this, &MainWindow::onRefreshResources);

    A2D_LOG_INFO("ui", std::string("A2Droid Studio v") + A2DROID_VERSION_STR + " initialized");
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

void MainWindow::loadDevices() {
    auto res = DeviceStore::load(devicesFilePath_);
    if (res && !res.value().empty()) {
        devices_ = std::move(res.value());
        activeDeviceId_ = devices_.front().id;
        config_ = devices_.front().runtime;
        return;
    }

    // Seed with two clean default profiles (no fake running state, no user data touched).
    const auto templates = DeviceStore::builtinTemplates();
    DeviceProfile pixel = DeviceStore::createFromTemplate(templates[0], "Pixel 8 Dev", config_.dataDir);
    pixel.runtime = config_;
    pixel.runtime.width = 1080;
    pixel.runtime.height = 2400;
    pixel.runtime.dpi = 420;
    if (!config_.dataDir.empty()) {
        pixel.runtime.dataDir = (std::filesystem::path(config_.dataDir) / "devices" / pixel.id).string();
    }

    DeviceProfile tablet = DeviceStore::createFromTemplate(templates[4], "Tablet QA", config_.dataDir);
    tablet.runtime.ramMiB = std::min<std::uint32_t>(config_.ramMiB, 3072);
    tablet.runtime.cpuCores = std::max<std::uint32_t>(1, std::min<std::uint32_t>(config_.cpuCores, caps_.logicalCores));

    devices_.push_back(std::move(pixel));
    devices_.push_back(std::move(tablet));
    activeDeviceId_ = devices_.front().id;
    config_ = devices_.front().runtime;
    saveDevices();
}

void MainWindow::saveDevices() {
    auto res = DeviceStore::save(devicesFilePath_, devices_);
    if (!res) {
        A2D_LOG_WARN("devices", "Failed saving devices: " + res.error().message);
    }
}

DeviceProfile* MainWindow::activeDevice() {
    for (auto& d : devices_) {
        if (d.id == activeDeviceId_) {
            return &d;
        }
    }
    return devices_.empty() ? nullptr : &devices_.front();
}

const DeviceProfile* MainWindow::activeDevice() const {
    for (const auto& d : devices_) {
        if (d.id == activeDeviceId_) {
            return &d;
        }
    }
    return devices_.empty() ? nullptr : &devices_.front();
}

void MainWindow::buildUi() {
    auto* central = new QWidget(this);
    auto* outer = new QVBoxLayout(central);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    outer->addWidget(createTopBar());

    auto* body = new QHBoxLayout();
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(0);

    // Left Navigation Rail
    auto* sidebar = new QWidget(central);
    sidebar->setObjectName("Sidebar");
    sidebar->setFixedWidth(174);
    auto* sideLay = new QVBoxLayout(sidebar);
    sideLay->setContentsMargins(8, 10, 8, 12);
    sideLay->setSpacing(8);

    navList_ = new QListWidget(sidebar);
    navList_->setObjectName("NavList");
    navList_->setIconSize(QSize(17, 17));

    auto addNav = [&](const QString& label, icons::Kind icon) {
        auto* item = new QListWidgetItem(icons::make(icon, QColor("#A5B0C4"), 17), label, navList_);
        item->setSizeHint(QSize(0, 36));
    };
    addNav("Devices", icons::Kind::Devices);
    addNav("Emulator", icons::Kind::Emulator);
    addNav("Runtime", icons::Kind::Runtime);
    addNav("Performance", icons::Kind::Performance);
    addNav("Settings", icons::Kind::Settings);
    addNav("Diagnostics", icons::Kind::Diagnostics);
    navList_->setCurrentRow(0);
    sideLay->addWidget(navList_, 1);

    auto* footer = new QFrame(sidebar);
    footer->setObjectName("SidebarFooter");
    auto* fLay = new QVBoxLayout(footer);
    fLay->setContentsMargins(10, 10, 10, 2);
    fLay->setSpacing(4);
    sidebarStateLabel_ = makeLabel("Runtime: Stopped", "Muted", footer);
    sidebarHostSummary_ = makeLabel("", "Muted", footer);
    sidebarHostSummary_->setWordWrap(true);
    fLay->addWidget(sidebarStateLabel_);
    fLay->addWidget(sidebarHostSummary_);
    sideLay->addWidget(footer);

    // Stacked pages
    pages_ = new QStackedWidget(central);
    pages_->addWidget(createDevicesPage());
    pages_->addWidget(createEmulatorPage());
    pages_->addWidget(createRuntimePage());
    pages_->addWidget(createPerformancePage());
    pages_->addWidget(createSettingsPage());
    pages_->addWidget(createDiagnosticsPage());

    body->addWidget(sidebar);
    body->addWidget(pages_, 1);
    outer->addLayout(body, 1);
    setCentralWidget(central);

    connect(navList_, &QListWidget::currentRowChanged, this, &MainWindow::onNavigationChanged);
}

QWidget* MainWindow::createTopBar() {
    auto* bar = new QFrame(this);
    bar->setObjectName("TopBar");
    bar->setFixedHeight(48);
    auto* lay = new QHBoxLayout(bar);
    lay->setContentsMargins(12, 0, 12, 0);
    lay->setSpacing(8);

    auto* logo = new QLabel(bar);
    logo->setPixmap(icons::make(icons::Kind::Logo, Qt::white, 22).pixmap(22, 22));
    auto* brand = new QLabel("A2Droid", bar);
    brand->setObjectName("TopBrand");
    lay->addWidget(logo, 0, Qt::AlignVCenter);
    lay->addWidget(brand, 0, Qt::AlignVCenter);

    topDevicePill_ = new QLabel("No Device", bar);
    topDevicePill_->setObjectName("ActiveDevicePill");
    topDevicePill_->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    topDevicePill_->setMaximumWidth(150);
    lay->addWidget(topDevicePill_, 0, Qt::AlignVCenter);

    topBackendPill_ = makeLabel("Auto", "PillInfo", bar);
    topBackendPill_->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    topStatePill_ = makeLabel("STOPPED", "PillNeutral", bar);
    topStatePill_->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    lay->addWidget(topBackendPill_, 0, Qt::AlignVCenter);
    lay->addWidget(topStatePill_, 0, Qt::AlignVCenter);

    lay->addStretch(1);

    topRamLabel_ = new QLabel("Host —", bar);
    topRamLabel_->setObjectName("TopMetric");
    topRamLabel_->setVisible(false); // Shown on Performance screen & sidebar footer to avoid crowding narrow tiles
    lay->addWidget(topRamLabel_, 0, Qt::AlignVCenter);

    topStartBtn_ = new QPushButton(icons::make(icons::Kind::Play, QColor("#FFFFFF"), 13), "Start", bar);
    topStartBtn_->setProperty("class", "Primary");
    topStartBtn_->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    topStopBtn_ = new QPushButton(icons::make(icons::Kind::Stop, QColor("#FFFFFF"), 12), "Stop", bar);
    topStopBtn_->setProperty("class", "Danger");
    topStopBtn_->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    topRestartBtn_ = new QPushButton(icons::make(icons::Kind::Restart, QColor("#DCE2EC"), 13), "", bar);
    topRestartBtn_->setToolTip("Restart Active Device");
    topRestartBtn_->setFixedSize(32, 28);

    lay->addWidget(topStartBtn_, 0, Qt::AlignVCenter);
    lay->addWidget(topStopBtn_, 0, Qt::AlignVCenter);
    lay->addWidget(topRestartBtn_, 0, Qt::AlignVCenter);

    connect(topStartBtn_, &QPushButton::clicked, this, &MainWindow::onStartClicked);
    connect(topStopBtn_, &QPushButton::clicked, this, &MainWindow::onStopClicked);
    connect(topRestartBtn_, &QPushButton::clicked, this, &MainWindow::onRestartClicked);
    return bar;
}

QWidget* MainWindow::createDevicesPage() {
    auto* page = new QWidget(this);
    auto* lay = new QVBoxLayout(page);
    lay->setContentsMargins(20, 18, 20, 16);
    lay->setSpacing(12);

    // Header row (no crowding — search sits cleanly below)
    auto* hdr = new QHBoxLayout();
    hdr->setSpacing(8);
    hdr->addWidget(makeLabel("Virtual Devices", "PageTitle", page));
    hdr->addStretch(1);

    auto* refreshBtn = new QPushButton(icons::make(icons::Kind::Refresh, QColor("#C6CEDB"), 13), "Re-probe", page);
    auto* newBtn = new QPushButton(icons::make(icons::Kind::Plus, QColor("#FFFFFF"), 13), "New Device", page);
    newBtn->setProperty("class", "Primary");
    refreshBtn->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    newBtn->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    hdr->addWidget(refreshBtn);
    hdr->addWidget(newBtn);
    lay->addLayout(hdr);

    devSearchEdit_ = new QLineEdit(page);
    devSearchEdit_->setPlaceholderText("Search virtual devices by name or template…");
    devSearchEdit_->setClearButtonEnabled(true);
    lay->addWidget(devSearchEdit_);

    // Inline New Device Wizard Panel
    newDevPanel_ = makeFrame("Surface", page);
    newDevPanel_->setVisible(false);
    auto* nLay = new QVBoxLayout(newDevPanel_);
    nLay->setContentsMargins(14, 12, 14, 12);
    nLay->setSpacing(10);
    nLay->addWidget(makeLabel("Create Virtual Device from Template", "SectionTitle", newDevPanel_));

    auto* form = new QFormLayout();
    form->setSpacing(8);
    newDevTemplateCombo_ = new QComboBox(newDevPanel_);
    for (const auto& t : DeviceStore::builtinTemplates()) {
        newDevTemplateCombo_->addItem(
            QString("%1 — %2×%3 (%4)").arg(
                QString::fromStdString(t.name),
                QString::number(t.runtime.width),
                QString::number(t.runtime.height),
                QString::fromStdString(t.androidVersion)
            )
        );
    }
    newDevNameEdit_ = new QLineEdit(newDevPanel_);
    newDevNameEdit_->setPlaceholderText("Device name (e.g. Pixel 8 Test)");
    auto* specRow = new QHBoxLayout();
    newDevRamSpin_ = new QSpinBox(newDevPanel_);
    newDevRamSpin_->setRange(512, 65536);
    newDevRamSpin_->setSingleStep(256);
    newDevRamSpin_->setValue(2048);
    newDevRamSpin_->setSuffix(" MiB");
    newDevCpuSpin_ = new QSpinBox(newDevPanel_);
    newDevCpuSpin_->setRange(1, 128);
    newDevCpuSpin_->setValue(2);
    newDevCpuSpin_->setSuffix(" C");
    newDevStorageSpin_ = new QSpinBox(newDevPanel_);
    newDevStorageSpin_->setRange(2, 512);
    newDevStorageSpin_->setValue(8);
    newDevStorageSpin_->setSuffix(" GiB");
    specRow->addWidget(newDevRamSpin_);
    specRow->addWidget(newDevCpuSpin_);
    specRow->addWidget(newDevStorageSpin_);

    form->addRow("Template", newDevTemplateCombo_);
    form->addRow("Name", newDevNameEdit_);
    form->addRow("Resources", specRow);
    nLay->addLayout(form);

    auto* nBtns = new QHBoxLayout();
    nBtns->addStretch();
    auto* cancelNewBtn = new QPushButton("Cancel", newDevPanel_);
    auto* createBtn = new QPushButton("Create Device", newDevPanel_);
    createBtn->setProperty("class", "Primary");
    nBtns->addWidget(cancelNewBtn);
    nBtns->addWidget(createBtn);
    nLay->addLayout(nBtns);
    lay->addWidget(newDevPanel_);

    // Genymotion-style Device Cards Scroll Area (never clips horizontally at any width!)
    auto* scroll = new QScrollArea(page);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    devListContainer_ = new QWidget(scroll);
    devListLayout_ = new QVBoxLayout(devListContainer_);
    devListLayout_->setContentsMargins(0, 2, 2, 2);
    devListLayout_->setSpacing(8);
    scroll->setWidget(devListContainer_);
    lay->addWidget(scroll, 1);

    // Compact bottom action bar for active device
    auto* actionBar = makeFrame("SubSurface", page);
    auto* aOuter = new QVBoxLayout(actionBar);
    aOuter->setContentsMargins(12, 10, 12, 10);
    aOuter->setSpacing(8);

    devSummaryLabel_ = makeLabel("Select a virtual device.", "Muted", actionBar);
    devSummaryLabel_->setWordWrap(true);
    aOuter->addWidget(devSummaryLabel_);

    auto* aLay = new QHBoxLayout();
    aLay->setSpacing(8);
    devLaunchBtn_ = new QPushButton(icons::make(icons::Kind::Emulator, QColor("#C6CEDB"), 13), "Open Emulator", actionBar);
    auto* cfgBtn = new QPushButton(icons::make(icons::Kind::Settings, QColor("#C6CEDB"), 13), "Configure", actionBar);
    devCloneBtn_ = new QPushButton(icons::make(icons::Kind::Clone, QColor("#C6CEDB"), 13), "Clone", actionBar);
    devDeleteBtn_ = new QPushButton(icons::make(icons::Kind::Trash, QColor("#F48A8A"), 13), "Delete", actionBar);
    aLay->addWidget(devLaunchBtn_);
    aLay->addWidget(cfgBtn);
    aLay->addWidget(devCloneBtn_);
    aLay->addStretch(1);
    aLay->addWidget(devDeleteBtn_);
    aOuter->addLayout(aLay);
    lay->addWidget(actionBar);

    connect(newBtn, &QPushButton::clicked, this, &MainWindow::onToggleNewDevicePanel);
    connect(cancelNewBtn, &QPushButton::clicked, this, &MainWindow::onToggleNewDevicePanel);
    connect(createBtn, &QPushButton::clicked, this, &MainWindow::onCreateDeviceFromTemplate);
    connect(refreshBtn, &QPushButton::clicked, this, &MainWindow::onRefreshCapabilities);
    connect(devSearchEdit_, &QLineEdit::textChanged, this, &MainWindow::onDeviceFilterChanged);
    connect(devLaunchBtn_, &QPushButton::clicked, this, [this]() { navList_->setCurrentRow(kPageEmulator); });
    connect(cfgBtn, &QPushButton::clicked, this, [this]() { navList_->setCurrentRow(kPageSettings); });
    connect(devCloneBtn_, &QPushButton::clicked, this, &MainWindow::onCloneSelectedDevice);
    connect(devDeleteBtn_, &QPushButton::clicked, this, &MainWindow::onDeleteSelectedDevice);
    return page;
}

QWidget* MainWindow::createEmulatorPage() {
    auto* page = new QWidget(this);
    auto* root = new QHBoxLayout(page);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // Center stage + bottom nav controls
    auto* centerWrap = new QWidget(page);
    auto* cLay = new QVBoxLayout(centerWrap);
    cLay->setContentsMargins(20, 16, 20, 16);
    cLay->setSpacing(12);

    auto* stage = new QFrame(centerWrap);
    stage->setObjectName("DeviceStage");
    auto* stageLay = new QVBoxLayout(stage);
    stageLay->setAlignment(Qt::AlignCenter);

    phoneBezel_ = new QFrame(stage);
    phoneBezel_->setObjectName("PhoneBezel");
    auto* bzLay = new QVBoxLayout(phoneBezel_);
    bzLay->setContentsMargins(10, 18, 10, 16);
    bzLay->setSpacing(0);

    phoneScreen_ = new QFrame(phoneBezel_);
    phoneScreen_->setObjectName("PhoneScreen");
    auto* scLay = new QVBoxLayout(phoneScreen_);
    scLay->setAlignment(Qt::AlignCenter);
    scLay->setContentsMargins(18, 18, 18, 18);
    scLay->setSpacing(10);

    emuScreenBadge_ = makeLabel("OFFLINE", "PillNeutral", phoneScreen_);
    emuScreenBadge_->setAlignment(Qt::AlignCenter);
    emuScreenBadge_->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);
    emuScreenTitle_ = makeLabel("Pixel 8 Dev", "SectionTitle", phoneScreen_);
    emuScreenTitle_->setAlignment(Qt::AlignCenter);
    emuScreenDetail_ = makeLabel(
        "No active Android display attached.\nConfigure a compatible disk image or rootfs, then press Start.",
        "Muted",
        phoneScreen_
    );
    emuScreenDetail_->setAlignment(Qt::AlignCenter);
    emuScreenDetail_->setWordWrap(true);

    auto* screenStartBtn = new QPushButton(icons::make(icons::Kind::Play, QColor("#FFFFFF"), 14), "Start Device", phoneScreen_);
    screenStartBtn->setProperty("class", "Primary");
    auto* openPreflightBtn = new QPushButton("View Preflight", phoneScreen_);

    scLay->addWidget(emuScreenBadge_, 0, Qt::AlignCenter);
    scLay->addWidget(emuScreenTitle_);
    scLay->addWidget(emuScreenDetail_);
    scLay->addSpacing(6);
    scLay->addWidget(screenStartBtn, 0, Qt::AlignCenter);
    scLay->addWidget(openPreflightBtn, 0, Qt::AlignCenter);
    bzLay->addWidget(phoneScreen_, 1);
    stageLay->addWidget(phoneBezel_, 0, Qt::AlignCenter);
    cLay->addWidget(stage, 1);

    // Bottom Android hardware bar
    auto* navBar = new QFrame(centerWrap);
    navBar->setObjectName("NavControlsBar");
    auto* nbLay = new QHBoxLayout(navBar);
    nbLay->setContentsMargins(12, 6, 12, 6);
    nbLay->setSpacing(6);

    auto addHardwareBtn = [&](icons::Kind k, const QString& tip) {
        auto* b = new QPushButton(icons::make(k, QColor("#C6CEDB"), 16), "", navBar);
        b->setProperty("class", "Ghost");
        b->setToolTip(tip);
        b->setFixedSize(36, 30);
        return b;
    };

    auto* rotateBtn = addHardwareBtn(icons::Kind::Rotate, "Rotate Preview Orientation");
    auto* volDownBtn = addHardwareBtn(icons::Kind::VolDown, "Volume Down (requires Phase 3 ADB)");
    auto* volUpBtn = addHardwareBtn(icons::Kind::VolUp, "Volume Up (requires Phase 3 ADB)");
    auto* backBtn = addHardwareBtn(icons::Kind::Back, "Android Back (requires Phase 3 ADB)");
    auto* homeBtn = addHardwareBtn(icons::Kind::Home, "Android Home (requires Phase 3 ADB)");
    auto* recBtn = addHardwareBtn(icons::Kind::Recents, "Android Recents (requires Phase 3 ADB)");
    auto* pwrBtn = addHardwareBtn(icons::Kind::Power, "Power / ACPI Shutdown");

    nbLay->addWidget(rotateBtn);
    nbLay->addWidget(volDownBtn);
    nbLay->addWidget(volUpBtn);
    nbLay->addStretch();
    nbLay->addWidget(backBtn);
    nbLay->addWidget(homeBtn);
    nbLay->addWidget(recBtn);
    nbLay->addStretch();
    nbLay->addWidget(pwrBtn);

    emuFooterNote_ = makeLabel("Preview only · Phase 4 attaches live guest display", "Muted", centerWrap);
    emuFooterNote_->setAlignment(Qt::AlignCenter);
    cLay->addWidget(navBar);
    cLay->addWidget(emuFooterNote_);

    // Right inspector drawer (collapsible)
    QWidget* drawer = createToolDrawer();

    // Genymotion-style 46px vertical tool rail
    auto* strip = new QFrame(page);
    strip->setObjectName("ToolStrip");
    strip->setFixedWidth(48);
    auto* sLay = new QVBoxLayout(strip);
    sLay->setContentsMargins(6, 10, 6, 10);
    sLay->setSpacing(6);

    toolRailGroup_ = new QButtonGroup(this);
    toolRailGroup_->setExclusive(false);

    struct ToolDef { int id; icons::Kind icon; const char* tip; };
    const ToolDef tools[] = {
        {0, icons::Kind::Gps,      "GPS & Location"},
        {1, icons::Kind::Battery,  "Battery & Power"},
        {2, icons::Kind::Network,  "Network & Cellular"},
        {3, icons::Kind::Camera,   "Camera & Media"},
        {4, icons::Kind::Sensors,  "Sensors & Identifiers"},
        {5, icons::Kind::Apps,     "Apps & APK Installer"},
        {6, icons::Kind::Files,    "File Transfer & Clipboard"},
        {7, icons::Kind::Snapshot, "Storage & Snapshots"},
    };
    for (const auto& t : tools) {
        auto* btn = new QToolButton(strip);
        btn->setProperty("class", "RailBtn");
        btn->setIcon(icons::make(t.icon, QColor("#C6CEDB"), 18));
        btn->setIconSize(QSize(18, 18));
        btn->setToolTip(t.tip);
        btn->setCheckable(true);
        btn->setFixedSize(34, 34);
        toolRailGroup_->addButton(btn, t.id);
        sLay->addWidget(btn);
    }
    sLay->addStretch();

    root->addWidget(centerWrap, 1);
    root->addWidget(drawer);
    root->addWidget(strip);

    connect(toolRailGroup_, &QButtonGroup::idClicked, this, &MainWindow::onToolRailClicked);
    connect(rotateBtn, &QPushButton::clicked, this, &MainWindow::onRotateOrientation);
    connect(pwrBtn, &QPushButton::clicked, this, [this]() {
        if (runtimeManager_.status().state == RuntimeState::Running) {
            onStopClicked();
        } else {
            onStartClicked();
        }
    });
    connect(screenStartBtn, &QPushButton::clicked, this, &MainWindow::onStartClicked);
    connect(openPreflightBtn, &QPushButton::clicked, this, [this]() { navList_->setCurrentRow(kPageRuntime); });
    return page;
}

QWidget* MainWindow::createToolDrawer() {
    toolDrawer_ = new QFrame(this);
    toolDrawer_->setObjectName("ToolDrawer");
    toolDrawer_->setFixedWidth(290);
    toolDrawer_->setVisible(false);

    auto* dLay = new QVBoxLayout(toolDrawer_);
    dLay->setContentsMargins(14, 14, 14, 14);
    dLay->setSpacing(10);

    auto* hdr = new QHBoxLayout();
    toolDrawerTitle_ = makeLabel("GPS & Location", "SectionTitle", toolDrawer_);
    auto* closeBtn = new QPushButton("×", toolDrawer_);
    closeBtn->setProperty("class", "Ghost");
    closeBtn->setFixedSize(26, 26);
    hdr->addWidget(toolDrawerTitle_, 1);
    hdr->addWidget(closeBtn);
    dLay->addLayout(hdr);

    toolDrawerPages_ = new QStackedWidget(toolDrawer_);

    // 0: GPS
    {
        auto* w = new QWidget();
        auto* f = new QVBoxLayout(w);
        f->setContentsMargins(0, 0, 0, 0);
        f->setSpacing(8);
        f->addWidget(makeGateNotice("Values staged locally. Live GPS injection requires Phase 3 ADB/agent bridge.", w));
        gpsPresetCombo_ = new QComboBox(w);
        gpsPresetCombo_->addItems({"Custom", "San Francisco", "New York", "London", "Tokyo", "Bengaluru"});
        gpsLatSpin_ = new QDoubleSpinBox(w);
        gpsLatSpin_->setRange(-90.0, 90.0);
        gpsLatSpin_->setDecimals(5);
        gpsLatSpin_->setValue(37.77490);
        gpsLonSpin_ = new QDoubleSpinBox(w);
        gpsLonSpin_->setRange(-180.0, 180.0);
        gpsLonSpin_->setDecimals(5);
        gpsLonSpin_->setValue(-122.41940);
        auto* form = new QFormLayout();
        form->addRow("Preset", gpsPresetCombo_);
        form->addRow("Latitude", gpsLatSpin_);
        form->addRow("Longitude", gpsLonSpin_);
        f->addLayout(form);
        auto* apply = new QPushButton("Apply Location", w);
        apply->setEnabled(false);
        f->addWidget(apply);
        f->addStretch();
        toolDrawerPages_->addWidget(w);
        connect(gpsPresetCombo_, &QComboBox::currentIndexChanged, this, &MainWindow::onGpsPresetChanged);
    }

    // 1: Battery
    {
        auto* w = new QWidget();
        auto* f = new QVBoxLayout(w);
        f->setContentsMargins(0, 0, 0, 0);
        f->setSpacing(8);
        f->addWidget(makeGateNotice("Battery simulation requires live ADB/agent bridge (Phase 3).", w));
        batteryValLabel_ = makeLabel("Charge Level: 85%", "SectionTitle", w);
        batterySlider_ = new QSlider(Qt::Horizontal, w);
        batterySlider_->setRange(0, 100);
        batterySlider_->setValue(85);
        auto* stateCombo = new QComboBox(w);
        stateCombo->addItems({"Discharging", "Charging (AC)", "Charging (USB)", "Full"});
        f->addWidget(batteryValLabel_);
        f->addWidget(batterySlider_);
        f->addWidget(makeLabel("Power Source", "Muted", w));
        f->addWidget(stateCombo);
        f->addStretch();
        toolDrawerPages_->addWidget(w);
        connect(batterySlider_, &QSlider::valueChanged, this, [this](int v) {
            batteryValLabel_->setText(QString("Charge Level: %1%").arg(v));
        });
    }

    // 2: Network
    {
        auto* w = new QWidget();
        auto* f = new QVBoxLayout(w);
        f->setContentsMargins(0, 0, 0, 0);
        f->setSpacing(8);
        f->addWidget(makeGateNotice("Live traffic shaping requires Phase 3 guest network control.", w));
        auto* profile = new QComboBox(w);
        profile->addItems({"Full Speed (VirtIO)", "4G LTE", "3G HSPA+", "Edge", "GPRS", "Offline"});
        auto* signal = new QComboBox(w);
        signal->addItems({"Excellent (4/4)", "Good (3/4)", "Moderate (2/4)", "Poor (1/4)", "None"});
        auto* form = new QFormLayout();
        form->addRow("Profile", profile);
        form->addRow("Signal", signal);
        f->addLayout(form);
        f->addStretch();
        toolDrawerPages_->addWidget(w);
    }

    // 3: Camera
    {
        auto* w = new QWidget();
        auto* f = new QVBoxLayout(w);
        f->setContentsMargins(0, 0, 0, 0);
        f->setSpacing(8);
        f->addWidget(makeGateNotice("Camera passthrough (v4l2 / MediaFoundation) is not wired yet.", w));
        auto* front = new QComboBox(w);
        front->addItems({"Disabled", "Test Pattern"});
        auto* rear = new QComboBox(w);
        rear->addItems({"Disabled", "Test Pattern"});
        auto* form = new QFormLayout();
        form->addRow("Front", front);
        form->addRow("Rear", rear);
        f->addLayout(form);
        f->addStretch();
        toolDrawerPages_->addWidget(w);
    }

    // 4: Sensors & IDs
    {
        auto* w = new QWidget();
        auto* f = new QVBoxLayout(w);
        f->setContentsMargins(0, 0, 0, 0);
        f->setSpacing(8);
        f->addWidget(makeGateNotice("Sensor injection requires Phase 3 guest agent.", w));
        auto* rotBtn = new QPushButton(icons::make(icons::Kind::Rotate, QColor("#C6CEDB"), 14), "Rotate Preview", w);
        f->addWidget(rotBtn);
        auto* imei = new QLineEdit("000000000000000", w);
        imei->setReadOnly(true);
        auto* form = new QFormLayout();
        form->addRow("Staged IMEI", imei);
        f->addLayout(form);
        f->addStretch();
        toolDrawerPages_->addWidget(w);
        connect(rotBtn, &QPushButton::clicked, this, &MainWindow::onRotateOrientation);
    }

    // 5: Apps & APK
    {
        auto* w = new QWidget();
        auto* f = new QVBoxLayout(w);
        f->setContentsMargins(0, 0, 0, 0);
        f->setSpacing(8);
        f->addWidget(makeGateNotice("APK install/uninstall & app list activate once ADB integration ships in Phase 3.", w));
        apkPathEdit_ = new QLineEdit(w);
        apkPathEdit_->setPlaceholderText("Select .apk package…");
        auto* browse = new QPushButton(icons::make(icons::Kind::Folder, QColor("#C6CEDB"), 14), "Browse APK…", w);
        auto* install = new QPushButton("Install APK (Phase 3)", w);
        install->setEnabled(false);
        f->addWidget(apkPathEdit_);
        f->addWidget(browse);
        f->addWidget(install);
        f->addStretch();
        toolDrawerPages_->addWidget(w);
        connect(browse, &QPushButton::clicked, this, &MainWindow::onBrowseApk);
    }

    // 6: Files & Clipboard
    {
        auto* w = new QWidget();
        auto* f = new QVBoxLayout(w);
        f->setContentsMargins(0, 0, 0, 0);
        f->setSpacing(8);
        f->addWidget(makeGateNotice("ADB push/pull and host clipboard sync ship in Phase 3.", w));
        auto* clipCheck = new QCheckBox("Sync host clipboard (Phase 3)", w);
        clipCheck->setEnabled(false);
        f->addWidget(clipCheck);
        f->addStretch();
        toolDrawerPages_->addWidget(w);
    }

    // 7: Snapshots & Persistent Storage
    {
        auto* w = new QWidget();
        auto* f = new QVBoxLayout(w);
        f->setContentsMargins(0, 0, 0, 0);
        f->setSpacing(8);
        snapshotStatusLabel_ = makeLabel("Checking userdata.qcow2…", "Muted", w);
        snapshotStatusLabel_->setWordWrap(true);
        f->addWidget(snapshotStatusLabel_);
        f->addWidget(makeGateNotice("A2Droid never overwrites an existing userdata.qcow2. Snapshot UI commands arrive next.", w));
        auto* createSnap = new QPushButton("Create Snapshot (Pending)", w);
        createSnap->setEnabled(false);
        f->addWidget(createSnap);
        f->addStretch();
        toolDrawerPages_->addWidget(w);
    }

    dLay->addWidget(toolDrawerPages_, 1);
    connect(closeBtn, &QPushButton::clicked, this, [this]() {
        toolDrawer_->setVisible(false);
        for (auto* b : toolRailGroup_->buttons()) {
            b->setChecked(false);
        }
    });
    return toolDrawer_;
}

QWidget* MainWindow::createRuntimePage() {
    auto* page = new QWidget(this);
    auto* lay = new QVBoxLayout(page);
    lay->setContentsMargins(24, 20, 24, 20);
    lay->setSpacing(14);

    auto* hdr = new QHBoxLayout();
    hdr->addWidget(makeLabel("Runtime & Preflight", "PageTitle", page));
    hdr->addStretch();
    auto* reprobe = new QPushButton(icons::make(icons::Kind::Refresh, QColor("#C6CEDB"), 14), "Re-probe", page);
    hdr->addWidget(reprobe);
    lay->addLayout(hdr);

    auto* infoCard = makeFrame("Surface", page);
    auto* form = new QFormLayout(infoCard);
    form->setContentsMargins(16, 14, 16, 14);
    form->setSpacing(8);
    rtStateValue_ = makeLabel("Stopped", nullptr, infoCard);
    rtBackendValue_ = makeLabel("None", nullptr, infoCard);
    rtGuestPidValue_ = makeLabel("—", "Mono", infoCard);
    rtSummaryValue_ = makeLabel("", "Muted", infoCard);
    rtSummaryValue_->setWordWrap(true);
    form->addRow("State", rtStateValue_);
    form->addRow("Backend", rtBackendValue_);
    form->addRow("Guest PID", rtGuestPidValue_);
    form->addRow("Preflight Summary", rtSummaryValue_);
    lay->addWidget(infoCard);

    lay->addWidget(makeLabel("Preflight Checks", "SectionTitle", page));
    rtPreflightTable_ = new QTableWidget(0, 3, page);
    rtPreflightTable_->setHorizontalHeaderLabels({"Check", "Status", "Detail"});
    rtPreflightTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    rtPreflightTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    rtPreflightTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    rtPreflightTable_->verticalHeader()->setVisible(false);
    rtPreflightTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    rtPreflightTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    rtPreflightTable_->setAlternatingRowColors(true);
    lay->addWidget(rtPreflightTable_, 1);

    lay->addWidget(makeLabel("Generated Launch Configuration Preview", "SectionTitle", page));
    rtCommandPreview_ = new QPlainTextEdit(page);
    rtCommandPreview_->setReadOnly(true);
    rtCommandPreview_->setFixedHeight(110);
    lay->addWidget(rtCommandPreview_);

    connect(reprobe, &QPushButton::clicked, this, &MainWindow::onRefreshCapabilities);
    return page;
}

QWidget* MainWindow::createPerformancePage() {
    auto* page = new QWidget(this);
    auto* lay = new QVBoxLayout(page);
    lay->setContentsMargins(24, 20, 24, 20);
    lay->setSpacing(14);

    auto* hdr = new QHBoxLayout();
    hdr->addWidget(makeLabel("Performance", "PageTitle", page));
    hdr->addStretch();
    auto* refreshBtn = new QPushButton(icons::make(icons::Kind::Refresh, QColor("#C6CEDB"), 14), "Refresh Now", page);
    hdr->addWidget(refreshBtn);
    lay->addLayout(hdr);

    lay->addWidget(makeLabel(
        "Sampling executes only while this screen is visible (0% polling overhead when idle elsewhere). Host and guest metrics are measured separately.",
        "Muted", page
    ));

    auto* grid = new QGridLayout();
    grid->setSpacing(12);
    auto makeMetric = [&](const QString& label, QLabel*& valOut, int r, int c) {
        auto* card = makeFrame("Surface", page);
        auto* l = new QVBoxLayout(card);
        l->setContentsMargins(16, 14, 16, 14);
        l->addWidget(makeLabel(label, "Muted", card));
        valOut = makeLabel("—", "MetricValue", card);
        l->addWidget(valOut);
        grid->addWidget(card, r, c);
    };

    makeMetric("Host App RSS", monHostRssLabel_, 0, 0);
    makeMetric("Host Peak RSS (VmHWM)", monHostPeakLabel_, 0, 1);
    makeMetric("Host App CPU", monHostCpuLabel_, 0, 2);
    makeMetric("Guest Process RSS", monGuestRssLabel_, 1, 0);
    makeMetric("Guest Process CPU", monGuestCpuLabel_, 1, 1);

    auto* stateCard = makeFrame("Surface", page);
    auto* stL = new QVBoxLayout(stateCard);
    stL->setContentsMargins(16, 14, 16, 14);
    stL->addWidget(makeLabel("Guest Status", "Muted", stateCard));
    monGuestStateLabel_ = makeLabel("No guest running", "SectionTitle", stateCard);
    stL->addWidget(monGuestStateLabel_);
    grid->addWidget(stateCard, 1, 2);
    lay->addLayout(grid);

    auto* sysCard = makeFrame("Surface", page);
    auto* sysLay = new QVBoxLayout(sysCard);
    sysLay->setContentsMargins(16, 14, 16, 14);
    sysLay->setSpacing(8);
    sysLay->addWidget(makeLabel("Host System Memory", "SectionTitle", sysCard));
    monSysRamLabel_ = makeLabel("—", "Muted", sysCard);
    monSysRamBar_ = new QProgressBar(sysCard);
    monSysRamBar_->setRange(0, 100);
    sysLay->addWidget(monSysRamLabel_);
    sysLay->addWidget(monSysRamBar_);
    lay->addWidget(sysCard);
    lay->addStretch();

    connect(refreshBtn, &QPushButton::clicked, this, &MainWindow::onRefreshResources);
    return page;
}

QWidget* MainWindow::createSettingsPage() {
    auto* page = new QWidget(this);
    auto* scroll = new QScrollArea(page);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);

    auto* inner = new QWidget(scroll);
    auto* lay = new QVBoxLayout(inner);
    lay->setContentsMargins(24, 20, 24, 20);
    lay->setSpacing(14);
    lay->addWidget(makeLabel("Settings", "PageTitle", inner));

    auto* card = makeFrame("Surface", inner);
    auto* form = new QFormLayout(card);
    form->setContentsMargins(18, 16, 18, 16);
    form->setSpacing(10);

    setBackendCombo_ = new QComboBox(card);
    setBackendCombo_->addItem("Auto (Container if ready, else KVM/WHPX)", static_cast<int>(BackendType::Auto));
    setBackendCombo_->addItem("Linux KVM (QEMU)", static_cast<int>(BackendType::LinuxKvm));
    setBackendCombo_->addItem("Linux Container (LXC / Binder)", static_cast<int>(BackendType::LinuxContainer));
    setBackendCombo_->addItem("Windows WHPX (QEMU)", static_cast<int>(BackendType::WindowsQemu));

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

    setStorageSpin_ = new QSpinBox(card);
    setStorageSpin_->setRange(2, 512);
    setStorageSpin_->setSuffix(" GiB (sparse qcow2)");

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

    setAdbCheck_ = new QCheckBox("Enable ADB TCP forwarding (127.0.0.1:<port> → guest :5555)", card);
    setAdbPortSpin_ = new QSpinBox(card);
    setAdbPortSpin_->setRange(1024, 65535);
    setHeadlessCheck_ = new QCheckBox("Headless mode (-display none)", card);
    setRestartLimitSpin_ = new QSpinBox(card);
    setRestartLimitSpin_->setRange(0, 5);
    setSoftFallbackCheck_ = new QCheckBox("Explicitly allow slow TCG software emulation when KVM/WHPX is absent", card);

    auto* imgRow = new QHBoxLayout();
    setImageDirEdit_ = new QLineEdit(card);
    setImageDirEdit_->setPlaceholderText("Directory with android.qcow2 / android.img / android.iso / rootfs/init");
    auto* browseImgBtn = new QPushButton("Browse…", card);
    imgRow->addWidget(setImageDirEdit_, 1);
    imgRow->addWidget(browseImgBtn);

    auto* diskRow = new QHBoxLayout();
    setDiskImageEdit_ = new QLineEdit(card);
    setDiskImageEdit_->setPlaceholderText("Optional explicit path to a .qcow2 / .img / .iso file");
    auto* browseDiskBtn = new QPushButton("Browse…", card);
    diskRow->addWidget(setDiskImageEdit_, 1);
    diskRow->addWidget(browseDiskBtn);

    setDataDirEdit_ = new QLineEdit(card);
    setQemuEdit_ = new QLineEdit(card);
    setQemuEdit_->setPlaceholderText("Leave empty to resolve qemu-system-x86_64 via PATH");

    form->addRow("Backend", setBackendCombo_);
    form->addRow("Graphics Mode", setGraphicsCombo_);
    form->addRow("RAM Allocation", setRamSpin_);
    form->addRow("CPU Cores", setCpuSpin_);
    form->addRow("Userdata Storage", setStorageSpin_);
    form->addRow("Display", resRow);
    form->addRow("ADB", setAdbCheck_);
    form->addRow("ADB Port", setAdbPortSpin_);
    form->addRow("Headless", setHeadlessCheck_);
    form->addRow("Max Crash Restarts", setRestartLimitSpin_);
    form->addRow("Image Directory", imgRow);
    form->addRow("Explicit Disk Image", diskRow);
    form->addRow("Device Data Dir", setDataDirEdit_);
    form->addRow("QEMU Executable", setQemuEdit_);
    form->addRow("", setSoftFallbackCheck_);
    lay->addWidget(card);

    auto* saveRow = new QHBoxLayout();
    auto* saveBtn = new QPushButton("Save Settings", inner);
    saveBtn->setProperty("class", "Primary");
    setFeedbackLabel_ = makeLabel("", "Muted", inner);
    saveRow->addWidget(saveBtn);
    saveRow->addWidget(setFeedbackLabel_, 1);
    lay->addLayout(saveRow);
    lay->addWidget(makeLabel(QString("Global config: %1  ·  Devices: %2")
        .arg(QString::fromStdString(paths_.configFile))
        .arg(QString::fromStdString(devicesFilePath_)), "Muted", inner));
    lay->addStretch();

    scroll->setWidget(inner);
    auto* outer = new QVBoxLayout(page);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->addWidget(scroll);

    connect(browseImgBtn, &QPushButton::clicked, this, &MainWindow::onBrowseImageDir);
    connect(browseDiskBtn, &QPushButton::clicked, this, &MainWindow::onBrowseDiskImage);
    connect(saveBtn, &QPushButton::clicked, this, &MainWindow::onSaveSettings);
    return page;
}

QWidget* MainWindow::createDiagnosticsPage() {
    auto* page = new QWidget(this);
    auto* lay = new QVBoxLayout(page);
    lay->setContentsMargins(24, 20, 24, 20);
    lay->setSpacing(12);

    auto* hdr = new QHBoxLayout();
    hdr->addWidget(makeLabel("Diagnostics & Logs", "PageTitle", page));
    hdr->addStretch();
    auto* reprobeBtn = new QPushButton(icons::make(icons::Kind::Refresh, QColor("#C6CEDB"), 14), "Re-probe", page);
    auto* exportBtn = new QPushButton(icons::make(icons::Kind::Export, QColor("#C6CEDB"), 14), "Export Report…", page);
    auto* clearBtn = new QPushButton("Clear Logs", page);
    hdr->addWidget(reprobeBtn);
    hdr->addWidget(exportBtn);
    hdr->addWidget(clearBtn);
    lay->addLayout(hdr);

    diagTable_ = new QTableWidget(0, 3, page);
    diagTable_->setHorizontalHeaderLabels({"Capability", "Status", "Details"});
    diagTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    diagTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    diagTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    diagTable_->verticalHeader()->setVisible(false);
    diagTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    diagTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    diagTable_->setAlternatingRowColors(true);
    lay->addWidget(diagTable_, 1);

    auto* logHdr = new QHBoxLayout();
    logHdr->addWidget(makeLabel("Runtime Logs", "SectionTitle", page));
    logHdr->addStretch();
    diagLevelFilter_ = new QComboBox(page);
    diagLevelFilter_->addItems({"All Levels", "Info+", "Warn+", "Errors Only"});
    diagTextFilter_ = new QLineEdit(page);
    diagTextFilter_->setPlaceholderText("Filter log text…");
    diagTextFilter_->setFixedWidth(220);
    logHdr->addWidget(diagLevelFilter_);
    logHdr->addWidget(diagTextFilter_);
    lay->addLayout(logHdr);

    diagLogView_ = new QPlainTextEdit(page);
    diagLogView_->setReadOnly(true);
    diagLogView_->setMaximumBlockCount(1000);
    lay->addWidget(diagLogView_, 1);

    connect(reprobeBtn, &QPushButton::clicked, this, &MainWindow::onRefreshCapabilities);
    connect(exportBtn, &QPushButton::clicked, this, &MainWindow::onExportDiagnostics);
    connect(clearBtn, &QPushButton::clicked, this, &MainWindow::onClearLogs);
    connect(diagLevelFilter_, &QComboBox::currentIndexChanged, this, &MainWindow::onLogFilterChanged);
    connect(diagTextFilter_, &QLineEdit::textChanged, this, &MainWindow::onLogFilterChanged);
    return page;
}

void MainWindow::rebuildDeviceTable() {
    if (devListLayout_ == nullptr) {
        return;
    }
    while (QLayoutItem* child = devListLayout_->takeAt(0)) {
        if (QWidget* w = child->widget()) {
            w->deleteLater();
        }
        delete child;
    }

    const QString filter = devSearchEdit_ ? devSearchEdit_->text().trimmed().toLower() : QString();
    const auto rtStatus = runtimeManager_.status();
    int count = 0;

    for (const auto& d : devices_) {
        const QString nameQ = QString::fromStdString(d.name);
        const QString tplQ = QString::fromStdString(d.templateName);
        if (!filter.isEmpty() &&
            !nameQ.toLower().contains(filter) &&
            !tplQ.toLower().contains(filter)) {
            continue;
        }
        ++count;

        const bool isActive = (d.id == activeDeviceId_);
        const bool isTablet = d.runtime.width > d.runtime.height;
        const BackendType resolved = runtimeManager_.resolveBackend(d.runtime.backend);

        auto* card = makeFrame(isActive ? "DeviceCardActive" : "DeviceCard", devListContainer_);
        auto* cLay = new QHBoxLayout(card);
        cLay->setContentsMargins(14, 12, 14, 12);
        cLay->setSpacing(12);

        auto* iconLbl = new QLabel(card);
        iconLbl->setPixmap(icons::make(
            isTablet ? icons::Kind::Tablet : icons::Kind::Phone,
            isActive ? QColor("#60A5FA") : QColor("#9AA4B5"),
            28
        ).pixmap(28, 28));
        iconLbl->setStyleSheet("background: transparent;");
        cLay->addWidget(iconLbl, 0, Qt::AlignVCenter);

        auto* infoCol = new QVBoxLayout();
        infoCol->setSpacing(3);
        auto* titleRow = new QHBoxLayout();
        titleRow->setSpacing(8);
        titleRow->addWidget(makeLabel(nameQ, "DeviceName", card));

        QString stText = "STOPPED";
        const char* pillCls = "PillNeutral";
        if (isActive && rtStatus.state == RuntimeState::Running) {
            stText = "RUNNING";
            pillCls = "PillOk";
        } else if (isActive && rtStatus.state == RuntimeState::Error) {
            stText = "ERROR";
            pillCls = "PillErr";
        }
        auto* stPill = makeLabel(stText, pillCls, card);
        stPill->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
        titleRow->addWidget(stPill);
        titleRow->addStretch(1);
        infoCol->addLayout(titleRow);

        infoCol->addWidget(makeLabel(
            QString("%1  ·  %2").arg(tplQ, QString::fromStdString(d.androidVersion)),
            "Muted", card
        ));
        auto* metaLbl = infoCol->itemAt(1)->widget();
        if (auto* ml = qobject_cast<QLabel*>(metaLbl)) {
            ml->setWordWrap(true);
        }
        auto* specLbl = makeLabel(
            QString("%1×%2 · %3 dpi · %4C · %5 MiB · %6G · %7")
                .arg(d.runtime.width).arg(d.runtime.height).arg(d.runtime.dpi)
                .arg(d.runtime.cpuCores).arg(d.runtime.ramMiB).arg(d.runtime.storageGiB)
                .arg(backendShortLabel(resolved)),
            "Muted", card
        );
        specLbl->setWordWrap(true);
        infoCol->addWidget(specLbl);
        cLay->addLayout(infoCol, 1);

        auto* rightCol = new QVBoxLayout();
        rightCol->setSpacing(6);
        rightCol->setContentsMargins(4, 0, 0, 0);
        auto* selBtn = new QPushButton(isActive ? "Active" : "Select", card);
        selBtn->setEnabled(!isActive);
        selBtn->setFixedWidth(74);
        auto* openBtn = new QPushButton(icons::make(icons::Kind::Play, QColor("#FFFFFF"), 12), "Open", card);
        openBtn->setProperty("class", isActive ? "Primary" : "");
        openBtn->setFixedWidth(74);
        rightCol->addWidget(selBtn, 0, Qt::AlignRight);
        rightCol->addWidget(openBtn, 0, Qt::AlignRight);
        cLay->addLayout(rightCol, 0);

        const std::string devId = d.id;
        connect(selBtn, &QPushButton::clicked, this, [this, devId]() {
            selectDeviceById(devId);
            rebuildDeviceTable();
        });
        connect(openBtn, &QPushButton::clicked, this, [this, devId]() {
            selectDeviceById(devId);
            rebuildDeviceTable();
            navList_->setCurrentRow(kPageEmulator);
        });

        devListLayout_->addWidget(card);
    }

    if (count == 0) {
        devListLayout_->addWidget(makeLabel("No virtual devices match your filter.", "Muted", devListContainer_));
    }
    devListLayout_->addStretch(1);

    const bool hasSel = activeDevice() != nullptr;
    devCloneBtn_->setEnabled(hasSel);
    devDeleteBtn_->setEnabled(hasSel && devices_.size() > 1);
    devLaunchBtn_->setEnabled(hasSel);
    if (const auto* dev = activeDevice()) {
        topDevicePill_->setText(QString::fromStdString(dev->name));
        devSummaryLabel_->setText(QString("Active: %1  ·  %2×%3 @ %4 dpi  ·  %5C / %6 MiB / %7 GiB")
            .arg(QString::fromStdString(dev->name))
            .arg(dev->runtime.width).arg(dev->runtime.height).arg(dev->runtime.dpi)
            .arg(dev->runtime.cpuCores).arg(dev->runtime.ramMiB).arg(dev->runtime.storageGiB));
    }
}

void MainWindow::selectDeviceById(const std::string& id) {
    activeDeviceId_ = id;
    if (auto* dev = activeDevice()) {
        config_ = dev->runtime;
        topDevicePill_->setText(QString::fromStdString(dev->name));
        devSummaryLabel_->setText(QString("%1  ·  %2×%3 @ %4 dpi  ·  %5 cores / %6 MiB / %7 GiB")
            .arg(QString::fromStdString(dev->name))
            .arg(dev->runtime.width).arg(dev->runtime.height).arg(dev->runtime.dpi)
            .arg(dev->runtime.cpuCores).arg(dev->runtime.ramMiB).arg(dev->runtime.storageGiB));
    }
    applyActiveConfigToUi();
    updateBezelPreview();
    updateCapabilityViews();
    updateCommandPreview();
    updateSnapshotInfo();
}

void MainWindow::applyActiveConfigToUi() {
    setBackendCombo_->setCurrentIndex(setBackendCombo_->findData(static_cast<int>(config_.backend)));
    setGraphicsCombo_->setCurrentIndex(setGraphicsCombo_->findData(static_cast<int>(config_.graphics)));
    setRamSpin_->setValue(static_cast<int>(config_.ramMiB));
    setCpuSpin_->setValue(static_cast<int>(config_.cpuCores));
    setStorageSpin_->setValue(static_cast<int>(config_.storageGiB));
    setWidthSpin_->setValue(static_cast<int>(config_.width));
    setHeightSpin_->setValue(static_cast<int>(config_.height));
    setDpiSpin_->setValue(static_cast<int>(config_.dpi));
    setAdbCheck_->setChecked(config_.enableAdb);
    setAdbPortSpin_->setValue(static_cast<int>(config_.adbPort));
    setHeadlessCheck_->setChecked(config_.headless);
    setRestartLimitSpin_->setValue(static_cast<int>(config_.maxCrashRestarts));
    setSoftFallbackCheck_->setChecked(config_.allowSoftwareFallback);
    setImageDirEdit_->setText(QString::fromStdString(config_.androidImageDir));
    setDiskImageEdit_->setText(QString::fromStdString(config_.diskImagePath));
    setDataDirEdit_->setText(QString::fromStdString(config_.dataDir));
    setQemuEdit_->setText(QString::fromStdString(config_.qemuExecutable));
}

void MainWindow::updateBezelPreview() {
    if (phoneBezel_ == nullptr) {
        return;
    }
    const auto* dev = activeDevice();
    const double baseW = static_cast<double>(config_.width > 0 ? config_.width : 1080);
    const double baseH = static_cast<double>(config_.height > 0 ? config_.height : 2400);
    double w = landscape_ ? std::max(baseW, baseH) : std::min(baseW, baseH);
    double h = landscape_ ? std::min(baseW, baseH) : std::max(baseW, baseH);
    const double aspect = w / h;

    int boxH = landscape_ ? 340 : 470;
    int boxW = static_cast<int>(boxH * aspect);
    if (boxW > 540) {
        boxW = 540;
        boxH = static_cast<int>(boxW / aspect);
    }
    if (boxW < 230) {
        boxW = 230;
    }
    phoneBezel_->setFixedSize(boxW + 20, boxH + 34);
    emuScreenTitle_->setText(dev ? QString::fromStdString(dev->name) : "No Device");
}

void MainWindow::updateCapabilityViews() {
    const BackendType resolved = runtimeManager_.resolveBackend(config_.backend);
    setPill(topBackendPill_, backendShortLabel(resolved),
            resolved == BackendType::LinuxKvm || caps_.containerReady || caps_.vmReady ? "PillInfo" : "PillWarn");

    sidebarHostSummary_->setText(QString("%1C · %2 MiB free\nKVM: %3 · Binder: %4")
        .arg(caps_.logicalCores)
        .arg(caps_.availableRamMiB)
        .arg(caps_.hasKvm ? "OK" : "No")
        .arg((caps_.hasBinderDevices || caps_.hasBinderFsMounted) ? "OK"
             : (caps_.hasBinderFsSupport ? "Unmounted" : "No")));

    // Diagnostics table with real status pills
    diagTable_->setRowCount(static_cast<int>(caps_.checks.size()));
    for (int i = 0; i < static_cast<int>(caps_.checks.size()); ++i) {
        const auto& item = caps_.checks[static_cast<std::size_t>(i)];
        diagTable_->setItem(i, 0, new QTableWidgetItem(QString::fromStdString(item.name)));
        auto* pill = makeLabel(toString(item.status), pillClassForStatus(item.status), diagTable_);
        pill->setAlignment(Qt::AlignCenter);
        auto* wrap = new QWidget(diagTable_);
        auto* wl = new QHBoxLayout(wrap);
        wl->setContentsMargins(6, 2, 6, 2);
        wl->addWidget(pill, 0, Qt::AlignLeft | Qt::AlignVCenter);
        diagTable_->setCellWidget(i, 1, wrap);
        diagTable_->setItem(i, 2, new QTableWidgetItem(QString::fromStdString(item.detail)));
    }

    // Active backend preflight table
    const PreflightReport pf = runtimeManager_.runPreflight(config_);
    rtSummaryValue_->setText(QString::fromStdString(pf.summary));
    rtPreflightTable_->setRowCount(static_cast<int>(pf.checks.size()));
    for (int i = 0; i < static_cast<int>(pf.checks.size()); ++i) {
        const auto& item = pf.checks[static_cast<std::size_t>(i)];
        rtPreflightTable_->setItem(i, 0, new QTableWidgetItem(QString::fromStdString(item.name)));
        auto* pill = makeLabel(toString(item.status), pillClassForStatus(item.status), rtPreflightTable_);
        pill->setAlignment(Qt::AlignCenter);
        auto* wrap = new QWidget(rtPreflightTable_);
        auto* wl = new QHBoxLayout(wrap);
        wl->setContentsMargins(6, 2, 6, 2);
        wl->addWidget(pill, 0, Qt::AlignLeft | Qt::AlignVCenter);
        rtPreflightTable_->setCellWidget(i, 1, wrap);
        rtPreflightTable_->setItem(i, 2, new QTableWidgetItem(QString::fromStdString(item.detail)));
    }
}

void MainWindow::updateCommandPreview() {
    if (rtCommandPreview_ == nullptr) {
        return;
    }
    const BackendType resolved = runtimeManager_.resolveBackend(config_.backend);
    if (resolved == BackendType::LinuxContainer) {
        rtCommandPreview_->setPlainText(QString::fromStdString(
            LinuxContainerBackend::generateLxcConfig(config_, config_.dataDir, "$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY")
        ));
        return;
    }

    QemuVmBackend preview(resolved == BackendType::WindowsQemu ? QemuPlatformMode::WindowsWhpx : QemuPlatformMode::LinuxKvm);
    std::string disk = QemuVmBackend::resolveDiskImage(config_);
    if (disk.empty()) {
        disk = "<disk-image.qcow2>";
    }
    auto cmd = preview.buildCommandLine(caps_, config_, disk, QemuVmBackend::resolveUserdataPath(config_), "<qmp-endpoint>");
    if (!cmd) {
        rtCommandPreview_->setPlainText("Blocked: " + QString::fromStdString(cmd.error().message));
        return;
    }
    std::ostringstream oss;
    oss << (config_.qemuExecutable.empty() ? "qemu-system-x86_64" : config_.qemuExecutable);
    for (const auto& a : cmd.value()) {
        oss << ' ' << a;
    }
    rtCommandPreview_->setPlainText(QString::fromStdString(oss.str()));
}

void MainWindow::updateSnapshotInfo() {
    if (snapshotStatusLabel_ == nullptr) {
        return;
    }
    const std::string ud = QemuVmBackend::resolveUserdataPath(config_);
    if (ud.empty()) {
        snapshotStatusLabel_->setText("No device data directory configured.");
        return;
    }
    std::error_code ec;
    if (std::filesystem::exists(ud, ec)) {
        const auto sz = std::filesystem::file_size(ud, ec);
        snapshotStatusLabel_->setText(QString("Persistent userdata.qcow2 exists (%1 MiB on disk):\n%2")
            .arg(QString::number(static_cast<double>(sz) / (1024.0 * 1024.0), 'f', 1))
            .arg(QString::fromStdString(ud)));
    } else {
        snapshotStatusLabel_->setText(QString("No userdata.qcow2 yet. Will allocate sparse %1 GiB on first VM start:\n%2")
            .arg(config_.storageGiB)
            .arg(QString::fromStdString(ud)));
    }
}

void MainWindow::updateRuntimeStatusView(const RuntimeStatus& status) {
    const QString stateStr = QString::fromLatin1(toString(status.state));
    sidebarStateLabel_->setText("Runtime: " + stateStr);
    rtStateValue_->setText(stateStr);
    rtBackendValue_->setText(QString::fromStdString(status.backendName));
    rtGuestPidValue_->setText(status.guestPid > 0 ? QString::number(status.guestPid) : "—");

    const char* pill = "PillNeutral";
    if (status.state == RuntimeState::Running) {
        pill = "PillOk";
    } else if (status.state == RuntimeState::Error) {
        pill = "PillErr";
    } else if (status.state == RuntimeState::Starting || status.state == RuntimeState::Stopping) {
        pill = "PillWarn";
    }
    setPill(topStatePill_, stateStr.toUpper(), pill);
    setPill(emuScreenBadge_, stateStr.toUpper(), pill);

    emuScreenDetail_->setText(QString::fromStdString(status.statusMessage));

    const bool running = (status.state == RuntimeState::Running);
    topStartBtn_->setEnabled(!running);
    topStopBtn_->setEnabled(running);
    topRestartBtn_->setEnabled(running);
    rebuildDeviceTable();
}

void MainWindow::updateMonitorTimerState() {
    if (monitorTimer_ == nullptr) {
        return;
    }
    const bool shouldPoll = isVisible() && pages_->currentIndex() == kPagePerformance;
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
    const int minIdx = diagLevelFilter_ ? diagLevelFilter_->currentIndex() : 0;
    const auto lv = static_cast<int>(entry.level);
    if (minIdx > 0 && lv < minIdx) {
        return;
    }
    const QString line = QString("%1 [%2] [%3] %4")
        .arg(QString::fromStdString(entry.timestamp))
        .arg(toString(entry.level))
        .arg(QString::fromStdString(entry.component))
        .arg(QString::fromStdString(entry.message));
    const QString f = diagTextFilter_ ? diagTextFilter_->text().trimmed() : QString();
    if (!f.isEmpty() && !line.contains(f, Qt::CaseInsensitive)) {
        return;
    }
    diagLogView_->appendPlainText(line);
}

void MainWindow::rebuildLogView() {
    if (diagLogView_ == nullptr) {
        return;
    }
    diagLogView_->clear();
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
        emuScreenDetail_->setText(QString::fromStdString(res.error().message));
    }
    updateCapabilityViews();
    updateSnapshotInfo();
}

void MainWindow::onStopClicked() {
    auto res = runtimeManager_.stop();
    if (!res) {
        emuScreenDetail_->setText(QString::fromStdString(res.error().message));
    }
}

void MainWindow::onRestartClicked() {
    auto res = runtimeManager_.restart(config_);
    if (!res) {
        emuScreenDetail_->setText(QString::fromStdString(res.error().message));
    }
}

void MainWindow::onRefreshCapabilities() {
    caps_ = CapabilityDetector::detect();
    runtimeManager_.setCapabilities(caps_);
    updateCapabilityViews();
    updateCommandPreview();
    A2D_LOG_INFO("platform", "Host capabilities re-probed");
}

void MainWindow::onRefreshResources() {
    const std::int64_t gPid = runtimeManager_.guestPid();
    const ResourceSnapshot snap = monitor_.sample(gPid);
    topRamLabel_->setText("Host " + formatMiB(snap.hostProcessRssKiB));
    monHostRssLabel_->setText(formatMiB(snap.hostProcessRssKiB));
    monHostPeakLabel_->setText(formatMiB(snap.hostProcessPeakRssKiB));
    monHostCpuLabel_->setText(QString::number(snap.hostProcessCpuPercent, 'f', 2) + "%");
    monGuestRssLabel_->setText(snap.guestRunning ? formatMiB(snap.guestRssKiB) : "0.0 MiB");
    monGuestCpuLabel_->setText(snap.guestRunning ? QString::number(snap.guestCpuPercent, 'f', 2) + "%" : "—");
    monGuestStateLabel_->setText(snap.guestRunning
        ? QString("PID %1 active").arg(gPid)
        : "No guest running");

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
}

void MainWindow::onSaveSettings() {
    RuntimeConfig next = config_;
    next.backend = static_cast<BackendType>(setBackendCombo_->currentData().toInt());
    next.graphics = static_cast<GraphicsMode>(setGraphicsCombo_->currentData().toInt());
    next.ramMiB = static_cast<std::uint32_t>(setRamSpin_->value());
    next.cpuCores = static_cast<std::uint32_t>(setCpuSpin_->value());
    next.storageGiB = static_cast<std::uint32_t>(setStorageSpin_->value());
    next.width = static_cast<std::uint32_t>(setWidthSpin_->value());
    next.height = static_cast<std::uint32_t>(setHeightSpin_->value());
    next.dpi = static_cast<std::uint32_t>(setDpiSpin_->value());
    next.enableAdb = setAdbCheck_->isChecked();
    next.adbPort = static_cast<std::uint16_t>(setAdbPortSpin_->value());
    next.headless = setHeadlessCheck_->isChecked();
    next.maxCrashRestarts = static_cast<std::uint32_t>(setRestartLimitSpin_->value());
    next.allowSoftwareFallback = setSoftFallbackCheck_->isChecked();
    next.androidImageDir = setImageDirEdit_->text().trimmed().toStdString();
    next.diskImagePath = setDiskImageEdit_->text().trimmed().toStdString();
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
    if (auto* dev = activeDevice()) {
        dev->runtime = config_;
        saveDevices();
    }
    setFeedbackLabel_->setText("Saved.");
    A2D_LOG_INFO("config", "Settings saved");
    rebuildDeviceTable();
    updateBezelPreview();
    updateCapabilityViews();
    updateCommandPreview();
    updateSnapshotInfo();
}

void MainWindow::onBrowseImageDir() {
    const QString dir = QFileDialog::getExistingDirectory(this, "Select Android Image Directory", setImageDirEdit_->text());
    if (!dir.isEmpty()) {
        setImageDirEdit_->setText(dir);
    }
}

void MainWindow::onBrowseDiskImage() {
    const QString file = QFileDialog::getOpenFileName(
        this, "Select Disk Image", setDiskImageEdit_->text(), "Disk Images (*.qcow2 *.img *.raw *.iso);;All Files (*)"
    );
    if (!file.isEmpty()) {
        setDiskImageEdit_->setText(file);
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
        A2D_LOG_ERROR("diagnostics", "Failed writing report: " + target.toStdString());
        return;
    }
    out << CapabilityDetector::formatReport(caps_) << "\nPreflight:\n"
        << runtimeManager_.runPreflight(config_).summary << "\n";
    A2D_LOG_INFO("diagnostics", "Exported report to " + target.toStdString());
}

void MainWindow::onDeviceFilterChanged(const QString&) {
    rebuildDeviceTable();
}

void MainWindow::onToggleNewDevicePanel() {
    newDevPanel_->setVisible(!newDevPanel_->isVisible());
    if (newDevPanel_->isVisible()) {
        newDevNameEdit_->setFocus();
    }
}

void MainWindow::onCreateDeviceFromTemplate() {
    const auto templates = DeviceStore::builtinTemplates();
    const int idx = newDevTemplateCombo_->currentIndex();
    if (idx < 0 || static_cast<std::size_t>(idx) >= templates.size()) {
        return;
    }
    QString name = newDevNameEdit_->text().trimmed();
    if (name.isEmpty()) {
        name = QString::fromStdString(templates[static_cast<std::size_t>(idx)].name) + " " + QString::number(devices_.size() + 1);
    }
    DeviceProfile created = DeviceStore::createFromTemplate(
        templates[static_cast<std::size_t>(idx)], name.toStdString(), paths_.dataDir
    );
    created.runtime.ramMiB = static_cast<std::uint32_t>(newDevRamSpin_->value());
    created.runtime.cpuCores = static_cast<std::uint32_t>(newDevCpuSpin_->value());
    created.runtime.storageGiB = static_cast<std::uint32_t>(newDevStorageSpin_->value());
    created.runtime.androidImageDir = config_.androidImageDir;
    created.runtime.diskImagePath = config_.diskImagePath;
    devices_.push_back(created);
    saveDevices();
    newDevNameEdit_->clear();
    newDevPanel_->setVisible(false);
    selectDeviceById(created.id);
    rebuildDeviceTable();
    A2D_LOG_INFO("devices", "Created virtual device: " + created.name);
}

void MainWindow::onCloneSelectedDevice() {
    const auto* src = activeDevice();
    if (src == nullptr) {
        return;
    }
    DeviceProfile copy = *src;
    copy.name = src->name + " Copy";
    copy.id = DeviceStore::makeUniqueId(copy.name);
    copy.runtime.dataDir = (std::filesystem::path(paths_.dataDir) / "devices" / copy.id).string();
    devices_.push_back(copy);
    saveDevices();
    selectDeviceById(copy.id);
    rebuildDeviceTable();
    A2D_LOG_INFO("devices", "Cloned device profile: " + copy.name + " (isolated data dir, original untouched)");
}

void MainWindow::onDeleteSelectedDevice() {
    if (devices_.size() <= 1) {
        return;
    }
    const std::string removeId = activeDeviceId_;
    devices_.erase(std::remove_if(devices_.begin(), devices_.end(), [&](const DeviceProfile& d) {
        return d.id == removeId;
    }), devices_.end());
    saveDevices();
    activeDeviceId_ = devices_.front().id;
    selectDeviceById(activeDeviceId_);
    rebuildDeviceTable();
    A2D_LOG_INFO("devices", "Removed device profile (data directory preserved on disk)");
}

void MainWindow::onToolRailClicked(int id) {
    static const char* const kTitles[] = {
        "GPS & Location",
        "Battery & Power",
        "Network & Cellular",
        "Camera & Media",
        "Sensors & Identifiers",
        "Apps & APK Installer",
        "File Transfer & Clipboard",
        "Storage & Snapshots"
    };
    const bool alreadyOpen = toolDrawer_->isVisible() && toolDrawerPages_->currentIndex() == id;
    for (auto* b : toolRailGroup_->buttons()) {
        b->setChecked(!alreadyOpen && toolRailGroup_->id(b) == id);
    }
    if (alreadyOpen) {
        toolDrawer_->setVisible(false);
        return;
    }
    toolDrawerPages_->setCurrentIndex(id);
    toolDrawerTitle_->setText(kTitles[id]);
    toolDrawer_->setVisible(true);
    if (id == 7) {
        updateSnapshotInfo();
    }
}

void MainWindow::onRotateOrientation() {
    landscape_ = !landscape_;
    updateBezelPreview();
}

void MainWindow::onGpsPresetChanged(int idx) {
    struct Coord { double lat; double lon; };
    static const Coord kCoords[] = {
        {37.77490, -122.41940},
        {37.77490, -122.41940},
        {40.71280, -74.00600},
        {51.50740, -0.12780},
        {35.67620, 139.65030},
        {12.97160, 77.59460},
    };
    if (idx > 0 && idx < 6) {
        gpsLatSpin_->setValue(kCoords[idx].lat);
        gpsLonSpin_->setValue(kCoords[idx].lon);
    }
}

void MainWindow::onBrowseApk() {
    const QString file = QFileDialog::getOpenFileName(this, "Select APK File", {}, "Android Package (*.apk)");
    if (!file.isEmpty()) {
        apkPathEdit_->setText(file);
    }
}

void MainWindow::onLogFilterChanged() {
    rebuildLogView();
}

} // namespace a2d::ui
