#include "MainWindow.hpp"

#include "Icons.hpp"
#include "Widgets.hpp"
#include "platform/CapabilityDetector.hpp"
#include "runtime/QemuVmBackend.hpp"
#include "runtime/linux/LinuxContainerBackend.hpp"

#include <QAbstractItemView>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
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
#include <algorithm>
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

QFrame* makeHairline(QWidget* parent = nullptr) {
    auto* f = new QFrame(parent);
    f->setProperty("class", "HairlineDivider");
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

QColor dotColorForState(RuntimeState st) {
    switch (st) {
    case RuntimeState::Running:  return QColor("#22C55E");
    case RuntimeState::Starting:
    case RuntimeState::Stopping: return QColor("#F59E0B");
    case RuntimeState::Error:    return QColor("#EF4444");
    case RuntimeState::Stopped:  return QColor("#565E6E");
    }
    return QColor("#565E6E");
}

QString formatMiB(std::uint64_t kib) {
    return QString::number(static_cast<double>(kib) / 1024.0, 'f', 1) + " MiB";
}

QString backendShortLabel(BackendType b) {
    switch (b) {
    case BackendType::LinuxContainer: return "Container";
    case BackendType::LinuxKvm:       return "KVM";
    case BackendType::WindowsQemu:    return "WHPX";
    case BackendType::Auto:           return "Auto";
    }
    return "Unknown";
}

QLabel* makeGateNotice(const QString& text, QWidget* parent) {
    auto* l = makeLabel(text, "Muted", parent);
    l->setWordWrap(true);
    l->setStyleSheet(
        "background-color: rgba(245, 158, 11, 20);"
        "border-radius: 7px;"
        "padding: 9px 11px;"
        "color: #E7C278;"
        "font-size: 11px;"
    );
    return l;
}

QWidget* makeSettingRow(const QString& title, const QString& desc, QWidget* control, QWidget* parent) {
    auto* row = new QWidget(parent);
    row->setStyleSheet("background: transparent;");
    auto* lay = new QHBoxLayout(row);
    lay->setContentsMargins(0, 10, 0, 10);
    lay->setSpacing(16);

    auto* left = new QVBoxLayout();
    left->setSpacing(2);
    auto* t = makeLabel(title, "SectionTitle", row);
    left->addWidget(t);
    if (!desc.isEmpty()) {
        auto* d = makeLabel(desc, "Muted", row);
        d->setWordWrap(true);
        left->addWidget(d);
    }
    lay->addLayout(left, 1);
    lay->addWidget(control, 0, Qt::AlignRight | Qt::AlignVCenter);
    return row;
}

} // namespace

MainWindow::MainWindow(const AppPaths& paths, QWidget* parent)
    : QMainWindow(parent),
      paths_(paths),
      devicesFilePath_((std::filesystem::path(paths.configDir) / "devices.ini").string()) {
    setWindowTitle("A2Droid");
    setWindowIcon(icons::make(icons::Kind::Logo, Qt::white, 32));
    resize(1180, 760);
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

    // Zero idle polling: timer runs only when Performance page is visible.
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

void MainWindow::captureAllViews(const QString& outputDir) {
    QDir().mkpath(outputDir);
    auto save = [&](const QString& name) {
        QCoreApplication::processEvents();
        repaint();
        QCoreApplication::processEvents();
        grab().save(outputDir + "/" + name);
    };

    navList_->setCurrentRow(kPageDevices);
    save("01_devices.png");

    navList_->setCurrentRow(kPageEmulator);
    save("02_emulator.png");

    onToolRailClicked(0); // Open GPS drawer
    save("03_emulator_gps.png");
    onToolRailClicked(0); // Close

    navList_->setCurrentRow(kPageRuntime);
    save("04_runtime.png");

    navList_->setCurrentRow(kPagePerformance);
    onRefreshResources();
    save("05_performance.png");

    navList_->setCurrentRow(kPageSettings);
    save("06_settings.png");

    navList_->setCurrentRow(kPageDiagnostics);
    save("07_diagnostics.png");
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

    // Quiet Left Navigation Rail
    auto* sidebar = new QWidget(central);
    sidebar->setObjectName("Sidebar");
    sidebar->setFixedWidth(182);
    auto* sideLay = new QVBoxLayout(sidebar);
    sideLay->setContentsMargins(0, 4, 0, 12);
    sideLay->setSpacing(8);

    navList_ = new QListWidget(sidebar);
    navList_->setObjectName("NavList");
    navList_->setIconSize(QSize(16, 16));

    auto addNav = [&](const QString& label, icons::Kind icon) {
        auto* item = new QListWidgetItem(icons::make(icon, QColor("#8F98AA"), 16), label, navList_);
        item->setSizeHint(QSize(0, 34));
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
    fLay->setContentsMargins(14, 12, 12, 0);
    fLay->setSpacing(3);
    sidebarStateLabel_ = makeLabel("Stopped", "SectionTitle", footer);
    sidebarStateLabel_->setStyleSheet("font-size:11px; color:#A3AAB8; background:transparent;");
    sidebarHostSummary_ = makeLabel("", "Muted", footer);
    sidebarHostSummary_->setWordWrap(true);
    sidebarHostSummary_->setStyleSheet("font-size:11px; color:#666E7E; background:transparent;");
    fLay->addWidget(sidebarStateLabel_);
    fLay->addWidget(sidebarHostSummary_);
    sideLay->addWidget(footer);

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
    lay->setContentsMargins(14, 0, 14, 0);
    lay->setSpacing(8);

    auto* logo = new QLabel(bar);
    logo->setPixmap(icons::make(icons::Kind::Logo, Qt::white, 22).pixmap(22, 22));
    logo->setStyleSheet("background:transparent;");
    auto* brand = new QLabel("A2Droid", bar);
    brand->setObjectName("TopBrand");
    auto* sep = new QLabel("/", bar);
    sep->setObjectName("TopBreadcrumbSep");

    topDevicePill_ = new QLabel("Pixel 8 Dev", bar);
    topDevicePill_->setObjectName("ActiveDevicePill");
    topDevicePill_->setMaximumWidth(160);

    topStateDot_ = new StatusDot(dotColorForState(RuntimeState::Stopped), false, bar);
    topStatePill_ = makeLabel("Stopped", "Muted", bar);
    topStatePill_->setStyleSheet("font-size:11px; color:#8A92A3; background:transparent;");

    topBackendPill_ = makeLabel("KVM", "PillNeutral", bar);
    topBackendPill_->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);

    lay->addWidget(logo, 0, Qt::AlignVCenter);
    lay->addWidget(brand, 0, Qt::AlignVCenter);
    lay->addWidget(sep, 0, Qt::AlignVCenter);
    lay->addWidget(topDevicePill_, 0, Qt::AlignVCenter);
    lay->addSpacing(4);
    lay->addWidget(topStateDot_, 0, Qt::AlignVCenter);
    lay->addWidget(topStatePill_, 0, Qt::AlignVCenter);
    lay->addWidget(topBackendPill_, 0, Qt::AlignVCenter);

    lay->addStretch(1);

    topStartBtn_ = new QPushButton(icons::make(icons::Kind::Play, QColor("#0D0F13"), 12), "Start", bar);
    topStartBtn_->setProperty("class", "Primary");
    topStartBtn_->setFixedHeight(28);
    topStopBtn_ = new QPushButton(icons::make(icons::Kind::Stop, QColor("#F87171"), 11), "Stop", bar);
    topStopBtn_->setProperty("class", "Danger");
    topStopBtn_->setFixedHeight(28);
    topRestartBtn_ = new QPushButton(icons::make(icons::Kind::Restart, QColor("#9AA2B2"), 13), "", bar);
    topRestartBtn_->setProperty("class", "Ghost");
    topRestartBtn_->setToolTip("Restart Device");
    topRestartBtn_->setFixedSize(28, 28);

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
    lay->setContentsMargins(28, 24, 28, 0);
    lay->setSpacing(14);

    // Header row — clean, breathable
    auto* hdr = new QHBoxLayout();
    hdr->setSpacing(8);
    hdr->addWidget(makeLabel("Devices", "PageTitle", page));
    hdr->addStretch(1);

    auto* refreshBtn = new QPushButton(icons::make(icons::Kind::Refresh, QColor("#9AA2B2"), 13), "Refresh", page);
    refreshBtn->setProperty("class", "Ghost");
    auto* newBtn = new QPushButton(icons::make(icons::Kind::Plus, QColor("#FFFFFF"), 13), "New Device", page);
    newBtn->setProperty("class", "Accent");
    newBtn->setFixedHeight(30);
    hdr->addWidget(refreshBtn);
    hdr->addWidget(newBtn);
    lay->addLayout(hdr);

    devSearchEdit_ = new QLineEdit(page);
    devSearchEdit_->setPlaceholderText("Search devices by name or template…");
    devSearchEdit_->setClearButtonEnabled(true);
    lay->addWidget(devSearchEdit_);

    // Inline collapsible New Device panel (no awkward modal)
    newDevPanel_ = makeFrame("Panel", page);
    newDevPanel_->setVisible(false);
    auto* nLay = new QVBoxLayout(newDevPanel_);
    nLay->setContentsMargins(16, 14, 16, 14);
    nLay->setSpacing(10);
    nLay->addWidget(makeLabel("New Virtual Device", "SectionTitle", newDevPanel_));

    auto* form = new QFormLayout();
    form->setSpacing(8);
    newDevTemplateCombo_ = new QComboBox(newDevPanel_);
    for (const auto& t : DeviceStore::builtinTemplates()) {
        newDevTemplateCombo_->addItem(
            QString("%1 · %2×%3 (%4)").arg(
                QString::fromStdString(t.name),
                QString::number(t.runtime.width),
                QString::number(t.runtime.height),
                QString::fromStdString(t.androidVersion)
            )
        );
    }
    newDevNameEdit_ = new QLineEdit(newDevPanel_);
    newDevNameEdit_->setPlaceholderText("e.g. Pixel 8 QA");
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
    cancelNewBtn->setProperty("class", "Ghost");
    auto* createBtn = new QPushButton("Create", newDevPanel_);
    createBtn->setProperty("class", "Primary");
    nBtns->addWidget(cancelNewBtn);
    nBtns->addWidget(createBtn);
    nLay->addLayout(nBtns);
    lay->addWidget(newDevPanel_);

    // Borderless hairline list of visual device rows
    auto* scroll = new QScrollArea(page);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    devListContainer_ = new QWidget(scroll);
    devListContainer_->setObjectName("DeviceListWrap");
    devListLayout_ = new QVBoxLayout(devListContainer_);
    devListLayout_->setContentsMargins(0, 0, 2, 16);
    devListLayout_->setSpacing(4);
    scroll->setWidget(devListContainer_);
    lay->addWidget(scroll, 1);

    // Quiet bottom action bar (no heavy outer card border!)
    auto* strip = makeFrame("QuietStrip", page);
    auto* sLay = new QHBoxLayout(strip);
    sLay->setContentsMargins(0, 12, 0, 14);
    sLay->setSpacing(6);

    devSummaryLabel_ = makeLabel("", "Muted", strip);
    devSummaryLabel_->setStyleSheet("font-size:11px; color:#777F90; background:transparent;");
    devLaunchBtn_ = new QPushButton(icons::make(icons::Kind::Emulator, QColor("#C6CEDB"), 13), "Open", strip);
    devLaunchBtn_->setProperty("class", "Ghost");
    auto* cfgBtn = new QPushButton(icons::make(icons::Kind::Settings, QColor("#C6CEDB"), 13), "Configure", strip);
    cfgBtn->setProperty("class", "Ghost");
    devCloneBtn_ = new QPushButton(icons::make(icons::Kind::Clone, QColor("#C6CEDB"), 13), "Clone", strip);
    devCloneBtn_->setProperty("class", "Ghost");
    devDeleteBtn_ = new QPushButton(icons::make(icons::Kind::Trash, QColor("#F87171"), 13), "Delete", strip);
    devDeleteBtn_->setProperty("class", "Ghost");
    devDeleteBtn_->setStyleSheet("color:#F87171;");

    sLay->addWidget(devSummaryLabel_, 1);
    sLay->addWidget(devLaunchBtn_);
    sLay->addWidget(cfgBtn);
    sLay->addWidget(devCloneBtn_);
    sLay->addWidget(devDeleteBtn_);
    lay->addWidget(strip);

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

    // Dot-grid Studio Canvas + hardware-modeled DeviceChassis
    auto* stage = new StudioBackdrop(page);
    auto* cLay = new QVBoxLayout(stage);
    cLay->setContentsMargins(20, 20, 20, 16);
    cLay->setSpacing(14);
    cLay->addStretch(1);

    phoneBezel_ = new DeviceChassis(stage);
    auto* bzLay = new QVBoxLayout(phoneBezel_);
    bzLay->setContentsMargins(12, 26, 12, 16);

    phoneScreen_ = new QFrame(phoneBezel_);
    phoneScreen_->setObjectName("PhoneScreen");
    auto* scLay = new QVBoxLayout(phoneScreen_);
    scLay->setAlignment(Qt::AlignCenter);
    scLay->setContentsMargins(22, 22, 22, 22);
    scLay->setSpacing(10);

    emuScreenBadge_ = makeLabel("OFFLINE", "PillNeutral", phoneScreen_);
    emuScreenTitle_ = makeLabel("Pixel 8 Dev", "PageTitle", phoneScreen_);
    emuScreenTitle_->setAlignment(Qt::AlignCenter);
    emuScreenTitle_->setStyleSheet("font-size:17px; font-weight:600; color:#F2F4F8; background:transparent;");
    emuScreenDetail_ = makeLabel(
        "No disk image attached.\nConfigure an Android image or rootfs, then press Start.",
        "Muted",
        phoneScreen_
    );
    emuScreenDetail_->setAlignment(Qt::AlignCenter);
    emuScreenDetail_->setWordWrap(true);

    auto* screenStartBtn = new QPushButton(icons::make(icons::Kind::Play, QColor("#0D0F13"), 12), "Start Device", phoneScreen_);
    screenStartBtn->setProperty("class", "Primary");
    screenStartBtn->setFixedHeight(32);
    auto* openPreflightBtn = new QPushButton("Preflight Checks", phoneScreen_);
    openPreflightBtn->setProperty("class", "Ghost");

    scLay->addWidget(emuScreenBadge_, 0, Qt::AlignCenter);
    scLay->addSpacing(4);
    scLay->addWidget(emuScreenTitle_);
    scLay->addWidget(emuScreenDetail_);
    scLay->addSpacing(10);
    scLay->addWidget(screenStartBtn, 0, Qt::AlignCenter);
    scLay->addWidget(openPreflightBtn, 0, Qt::AlignCenter);
    bzLay->addWidget(phoneScreen_, 1);
    cLay->addWidget(phoneBezel_, 0, Qt::AlignCenter);
    cLay->addStretch(1);

    // Floating rounded Android hardware dock
    auto* dock = new QFrame(stage);
    dock->setObjectName("NavDock");
    dock->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    auto* dLay = new QHBoxLayout(dock);
    dLay->setContentsMargins(10, 5, 10, 5);
    dLay->setSpacing(4);

    auto addDockBtn = [&](icons::Kind k, const QString& tip) {
        auto* b = new QPushButton(icons::make(k, QColor("#B4BAC6"), 16), "", dock);
        b->setProperty("class", "Ghost");
        b->setToolTip(tip);
        b->setFixedSize(34, 30);
        return b;
    };

    auto* rotateBtn = addDockBtn(icons::Kind::Rotate, "Rotate Preview Orientation");
    auto* volDownBtn = addDockBtn(icons::Kind::VolDown, "Volume Down (Phase 3 ADB)");
    auto* volUpBtn = addDockBtn(icons::Kind::VolUp, "Volume Up (Phase 3 ADB)");
    auto* backBtn = addDockBtn(icons::Kind::Back, "Back (Phase 3 ADB)");
    auto* homeBtn = addDockBtn(icons::Kind::Home, "Home (Phase 3 ADB)");
    auto* recBtn = addDockBtn(icons::Kind::Recents, "Recents (Phase 3 ADB)");
    auto* pwrBtn = addDockBtn(icons::Kind::Power, "Start / ACPI Shutdown");

    dLay->addWidget(rotateBtn);
    dLay->addWidget(volDownBtn);
    dLay->addWidget(volUpBtn);
    dLay->addSpacing(10);
    dLay->addWidget(backBtn);
    dLay->addWidget(homeBtn);
    dLay->addWidget(recBtn);
    dLay->addSpacing(10);
    dLay->addWidget(pwrBtn);

    emuFooterNote_ = makeLabel("Hardware chassis preview · Live guest display attaches in Phase 4", "Muted", stage);
    emuFooterNote_->setAlignment(Qt::AlignCenter);
    emuFooterNote_->setStyleSheet("font-size:11px; color:#5F6675; background:transparent;");
    cLay->addWidget(dock, 0, Qt::AlignCenter);
    cLay->addWidget(emuFooterNote_);

    QWidget* drawer = createToolDrawer();

    // Right vertical Genymotion tool rail
    auto* strip = new QFrame(page);
    strip->setObjectName("ToolStrip");
    strip->setFixedWidth(48);
    auto* sLay = new QVBoxLayout(strip);
    sLay->setContentsMargins(6, 12, 6, 12);
    sLay->setSpacing(6);

    toolRailGroup_ = new QButtonGroup(this);
    toolRailGroup_->setExclusive(false);

    struct ToolDef { int id; icons::Kind icon; const char* tip; };
    const ToolDef tools[] = {
        {0, icons::Kind::Gps,      "GPS & Location"},
        {1, icons::Kind::Battery,  "Battery & Power"},
        {2, icons::Kind::Network,  "Network & Cellular"},
        {3, icons::Kind::Camera,   "Camera & Media"},
        {4, icons::Kind::Sensors,  "Sensors & IDs"},
        {5, icons::Kind::Apps,     "Apps & APK Installer"},
        {6, icons::Kind::Files,    "Files & Clipboard"},
        {7, icons::Kind::Snapshot, "Storage & Snapshots"},
    };
    for (const auto& t : tools) {
        auto* btn = new QToolButton(strip);
        btn->setProperty("class", "RailBtn");
        btn->setIcon(icons::make(t.icon, QColor("#A5AEBF"), 17));
        btn->setIconSize(QSize(17, 17));
        btn->setToolTip(t.tip);
        btn->setCheckable(true);
        btn->setFixedSize(34, 34);
        toolRailGroup_->addButton(btn, t.id);
        sLay->addWidget(btn);
    }
    sLay->addStretch();

    root->addWidget(stage, 1);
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
    toolDrawer_->setFixedWidth(264);
    toolDrawer_->setVisible(false);

    auto* dLay = new QVBoxLayout(toolDrawer_);
    dLay->setContentsMargins(16, 16, 16, 16);
    dLay->setSpacing(12);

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
        w->setStyleSheet("background:transparent;");
        auto* f = new QVBoxLayout(w);
        f->setContentsMargins(0, 0, 0, 0);
        f->setSpacing(10);
        f->addWidget(makeGateNotice("Staged locally. Live GPS injection requires Phase 3 ADB bridge.", w));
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
        form->setSpacing(8);
        form->addRow("Preset", gpsPresetCombo_);
        form->addRow("Lat", gpsLatSpin_);
        form->addRow("Lon", gpsLonSpin_);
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
        w->setStyleSheet("background:transparent;");
        auto* f = new QVBoxLayout(w);
        f->setContentsMargins(0, 0, 0, 0);
        f->setSpacing(10);
        f->addWidget(makeGateNotice("Battery simulation activates with Phase 3 ADB bridge.", w));
        batteryValLabel_ = makeLabel("Charge: 85%", "SectionTitle", w);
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
            batteryValLabel_->setText(QString("Charge: %1%").arg(v));
        });
    }

    // 2: Network
    {
        auto* w = new QWidget();
        w->setStyleSheet("background:transparent;");
        auto* f = new QVBoxLayout(w);
        f->setContentsMargins(0, 0, 0, 0);
        f->setSpacing(10);
        f->addWidget(makeGateNotice("Traffic shaping activates with Phase 3 guest agent.", w));
        auto* profile = new QComboBox(w);
        profile->addItems({"Full Speed (VirtIO)", "4G LTE", "3G HSPA+", "Edge", "GPRS", "Offline"});
        auto* signal = new QComboBox(w);
        signal->addItems({"Excellent (4/4)", "Good (3/4)", "Moderate (2/4)", "Poor (1/4)", "None"});
        auto* form = new QFormLayout();
        form->setSpacing(8);
        form->addRow("Profile", profile);
        form->addRow("Signal", signal);
        f->addLayout(form);
        f->addStretch();
        toolDrawerPages_->addWidget(w);
    }

    // 3: Camera
    {
        auto* w = new QWidget();
        w->setStyleSheet("background:transparent;");
        auto* f = new QVBoxLayout(w);
        f->setContentsMargins(0, 0, 0, 0);
        f->setSpacing(10);
        f->addWidget(makeGateNotice("Camera passthrough (v4l2 / MediaFoundation) pending.", w));
        auto* front = new QComboBox(w);
        front->addItems({"Disabled", "Test Pattern"});
        auto* rear = new QComboBox(w);
        rear->addItems({"Disabled", "Test Pattern"});
        auto* form = new QFormLayout();
        form->setSpacing(8);
        form->addRow("Front", front);
        form->addRow("Rear", rear);
        f->addLayout(form);
        f->addStretch();
        toolDrawerPages_->addWidget(w);
    }

    // 4: Sensors
    {
        auto* w = new QWidget();
        w->setStyleSheet("background:transparent;");
        auto* f = new QVBoxLayout(w);
        f->setContentsMargins(0, 0, 0, 0);
        f->setSpacing(10);
        f->addWidget(makeGateNotice("Sensor injection requires Phase 3 guest agent.", w));
        auto* rotBtn = new QPushButton(icons::make(icons::Kind::Rotate, QColor("#C6CEDB"), 14), "Rotate Preview", w);
        f->addWidget(rotBtn);
        auto* imei = new QLineEdit("000000000000000", w);
        imei->setReadOnly(true);
        auto* form = new QFormLayout();
        form->addRow("IMEI", imei);
        f->addLayout(form);
        f->addStretch();
        toolDrawerPages_->addWidget(w);
        connect(rotBtn, &QPushButton::clicked, this, &MainWindow::onRotateOrientation);
    }

    // 5: Apps & APK
    {
        auto* w = new QWidget();
        w->setStyleSheet("background:transparent;");
        auto* f = new QVBoxLayout(w);
        f->setContentsMargins(0, 0, 0, 0);
        f->setSpacing(10);
        f->addWidget(makeGateNotice("APK install/uninstall activates with Phase 3 ADB.", w));
        apkPathEdit_ = new QLineEdit(w);
        apkPathEdit_->setPlaceholderText("Select .apk package…");
        auto* browse = new QPushButton(icons::make(icons::Kind::Folder, QColor("#C6CEDB"), 14), "Browse APK…", w);
        auto* install = new QPushButton("Install APK", w);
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
        w->setStyleSheet("background:transparent;");
        auto* f = new QVBoxLayout(w);
        f->setContentsMargins(0, 0, 0, 0);
        f->setSpacing(10);
        f->addWidget(makeGateNotice("ADB push/pull and clipboard sync ship in Phase 3.", w));
        auto* clipRow = makeSettingRow("Clipboard Sync", "Phase 3", new ToggleSwitch(w), w);
        clipRow->setEnabled(false);
        f->addWidget(clipRow);
        f->addStretch();
        toolDrawerPages_->addWidget(w);
    }

    // 7: Snapshots
    {
        auto* w = new QWidget();
        w->setStyleSheet("background:transparent;");
        auto* f = new QVBoxLayout(w);
        f->setContentsMargins(0, 0, 0, 0);
        f->setSpacing(10);
        snapshotStatusLabel_ = makeLabel("Checking userdata.qcow2…", "Muted", w);
        snapshotStatusLabel_->setWordWrap(true);
        f->addWidget(snapshotStatusLabel_);
        f->addWidget(makeGateNotice("Existing userdata.qcow2 is never overwritten.", w));
        auto* snapBtn = new QPushButton("Create Snapshot", w);
        snapBtn->setEnabled(false);
        f->addWidget(snapBtn);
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
    lay->setContentsMargins(28, 24, 28, 20);
    lay->setSpacing(14);

    auto* hdr = new QHBoxLayout();
    hdr->addWidget(makeLabel("Runtime & Preflight", "PageTitle", page));
    hdr->addStretch(1);
    auto* reprobe = new QPushButton(icons::make(icons::Kind::Refresh, QColor("#9AA2B2"), 13), "Re-probe", page);
    reprobe->setProperty("class", "Ghost");
    hdr->addWidget(reprobe);
    lay->addLayout(hdr);

    // Flat summary row separated by hairline — no heavy card box
    auto* summaryRow = new QHBoxLayout();
    summaryRow->setSpacing(24);
    auto addStat = [&](const QString& label, QLabel*& out, const char* cls) {
        auto* col = new QVBoxLayout();
        col->setSpacing(2);
        col->addWidget(makeLabel(label, "Muted", page));
        out = makeLabel("—", cls, page);
        col->addWidget(out);
        summaryRow->addLayout(col);
    };
    addStat("State", rtStateValue_, "SectionTitle");
    addStat("Backend", rtBackendValue_, "SectionTitle");
    addStat("Guest PID", rtGuestPidValue_, "Mono");
    summaryRow->addStretch(1);
    lay->addLayout(summaryRow);

    rtSummaryValue_ = makeLabel("", "Muted", page);
    rtSummaryValue_->setWordWrap(true);
    lay->addWidget(rtSummaryValue_);
    lay->addWidget(makeHairline(page));

    rtPreflightTable_ = new QTableWidget(0, 3, page);
    rtPreflightTable_->setHorizontalHeaderLabels({"Check", "Status", "Detail"});
    rtPreflightTable_->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    rtPreflightTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    rtPreflightTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Fixed);
    rtPreflightTable_->setColumnWidth(1, 108);
    rtPreflightTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    rtPreflightTable_->verticalHeader()->setVisible(false);
    rtPreflightTable_->verticalHeader()->setDefaultSectionSize(42);
    rtPreflightTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    rtPreflightTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    rtPreflightTable_->setShowGrid(false);
    lay->addWidget(rtPreflightTable_, 1);

    lay->addWidget(makeLabel("Launch Command Preview", "SectionTitle", page));
    rtCommandPreview_ = new QPlainTextEdit(page);
    rtCommandPreview_->setReadOnly(true);
    rtCommandPreview_->setFixedHeight(92);
    lay->addWidget(rtCommandPreview_);

    connect(reprobe, &QPushButton::clicked, this, &MainWindow::onRefreshCapabilities);
    return page;
}

QWidget* MainWindow::createPerformancePage() {
    auto* page = new QWidget(this);
    auto* lay = new QVBoxLayout(page);
    lay->setContentsMargins(28, 24, 28, 20);
    lay->setSpacing(18);

    auto* hdr = new QHBoxLayout();
    hdr->addWidget(makeLabel("Performance", "PageTitle", page));
    hdr->addStretch(1);
    auto* refreshBtn = new QPushButton(icons::make(icons::Kind::Refresh, QColor("#9AA2B2"), 13), "Refresh", page);
    refreshBtn->setProperty("class", "Ghost");
    hdr->addWidget(refreshBtn);
    lay->addLayout(hdr);

    lay->addWidget(makeLabel(
        "Polls only while this screen is visible. Zero idle CPU elsewhere.",
        "Muted", page
    ));

    auto* grid = new QGridLayout();
    grid->setHorizontalSpacing(24);
    grid->setVerticalSpacing(18);
    auto makeMetric = [&](const QString& label, QLabel*& valOut, int r, int c) {
        auto* col = new QWidget(page);
        col->setStyleSheet("background:transparent;");
        auto* l = new QVBoxLayout(col);
        l->setContentsMargins(0, 4, 0, 10);
        l->setSpacing(4);
        l->addWidget(makeLabel(label, "Muted", col));
        valOut = makeLabel("—", "MetricValue", col);
        l->addWidget(valOut);
        l->addWidget(makeHairline(col));
        grid->addWidget(col, r, c);
    };

    makeMetric("Host App RSS", monHostRssLabel_, 0, 0);
    makeMetric("Peak RSS (VmHWM)", monHostPeakLabel_, 0, 1);
    makeMetric("Host App CPU", monHostCpuLabel_, 0, 2);
    makeMetric("Guest RSS", monGuestRssLabel_, 1, 0);
    makeMetric("Guest CPU", monGuestCpuLabel_, 1, 1);

    auto* stateCol = new QWidget(page);
    stateCol->setStyleSheet("background:transparent;");
    auto* stL = new QVBoxLayout(stateCol);
    stL->setContentsMargins(0, 4, 0, 10);
    stL->setSpacing(4);
    stL->addWidget(makeLabel("Guest Status", "Muted", stateCol));
    monGuestStateLabel_ = makeLabel("No guest running", "SectionTitle", stateCol);
    stL->addWidget(monGuestStateLabel_);
    stL->addStretch(1);
    stL->addWidget(makeHairline(stateCol));
    grid->addWidget(stateCol, 1, 2);
    lay->addLayout(grid);

    auto* sysLay = new QVBoxLayout();
    sysLay->setSpacing(8);
    sysLay->addWidget(makeLabel("Host System Memory", "SectionTitle", page));
    monSysRamLabel_ = makeLabel("—", "Muted", page);
    monSysRamBar_ = new QProgressBar(page);
    monSysRamBar_->setRange(0, 100);
    sysLay->addWidget(monSysRamLabel_);
    sysLay->addWidget(monSysRamBar_);
    lay->addLayout(sysLay);
    lay->addStretch(1);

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
    lay->setContentsMargins(28, 24, 28, 24);
    lay->setSpacing(6);

    auto* hdr = new QHBoxLayout();
    hdr->addWidget(makeLabel("Settings", "PageTitle", inner));
    hdr->addStretch(1);
    setFeedbackLabel_ = makeLabel("", "Muted", inner);
    auto* saveBtn = new QPushButton("Save Changes", inner);
    saveBtn->setProperty("class", "Primary");
    saveBtn->setFixedHeight(30);
    hdr->addWidget(setFeedbackLabel_);
    hdr->addWidget(saveBtn);
    lay->addLayout(hdr);
    lay->addSpacing(8);

    auto addGroupTitle = [&](const QString& title) {
        lay->addSpacing(12);
        auto* l = makeLabel(title, "Muted", inner);
        l->setStyleSheet("font-size:11px; font-weight:600; color:#6D7586; letter-spacing:0.6px; text-transform:uppercase; background:transparent;");
        lay->addWidget(l);
        lay->addSpacing(2);
    };

    // Runtime group
    addGroupTitle("Runtime");
    setBackendCombo_ = new QComboBox(inner);
    setBackendCombo_->setMinimumWidth(210);
    setBackendCombo_->addItem("Auto", static_cast<int>(BackendType::Auto));
    setBackendCombo_->addItem("Linux KVM (QEMU)", static_cast<int>(BackendType::LinuxKvm));
    setBackendCombo_->addItem("Linux Container (LXC)", static_cast<int>(BackendType::LinuxContainer));
    setBackendCombo_->addItem("Windows WHPX (QEMU)", static_cast<int>(BackendType::WindowsQemu));
    lay->addWidget(makeSettingRow("Backend", "Auto picks Container when ready, else KVM/WHPX.", setBackendCombo_, inner));
    lay->addWidget(makeHairline(inner));

    setGraphicsCombo_ = new QComboBox(inner);
    setGraphicsCombo_->setMinimumWidth(210);
    setGraphicsCombo_->addItem("Auto", static_cast<int>(GraphicsMode::Auto));
    setGraphicsCombo_->addItem("Vulkan", static_cast<int>(GraphicsMode::Vulkan));
    setGraphicsCombo_->addItem("OpenGL", static_cast<int>(GraphicsMode::OpenGL));
    setGraphicsCombo_->addItem("VirGL", static_cast<int>(GraphicsMode::VirGL));
    setGraphicsCombo_->addItem("Software", static_cast<int>(GraphicsMode::Software));
    lay->addWidget(makeSettingRow("Graphics", "Preferred acceleration mode.", setGraphicsCombo_, inner));
    lay->addWidget(makeHairline(inner));

    setHeadlessCheck_ = new ToggleSwitch(inner);
    lay->addWidget(makeSettingRow("Headless Mode", "Run QEMU with -display none (no host window).", setHeadlessCheck_, inner));
    lay->addWidget(makeHairline(inner));

    setSoftFallbackCheck_ = new ToggleSwitch(inner);
    lay->addWidget(makeSettingRow("Allow Software TCG", "Explicit opt-in for slow CPU emulation without KVM/WHPX.", setSoftFallbackCheck_, inner));
    lay->addWidget(makeHairline(inner));

    // Resources group
    addGroupTitle("Resources");
    setRamSpin_ = new QSpinBox(inner);
    setRamSpin_->setRange(512, 65536);
    setRamSpin_->setSingleStep(256);
    setRamSpin_->setSuffix(" MiB");
    setRamSpin_->setMinimumWidth(140);
    lay->addWidget(makeSettingRow("Memory Allocation", "RAM assigned to the active Android guest.", setRamSpin_, inner));
    lay->addWidget(makeHairline(inner));

    setCpuSpin_ = new QSpinBox(inner);
    setCpuSpin_->setRange(1, 128);
    setCpuSpin_->setSuffix(" cores");
    setCpuSpin_->setMinimumWidth(140);
    lay->addWidget(makeSettingRow("CPU Cores", "Virtual cores allocated to the guest.", setCpuSpin_, inner));
    lay->addWidget(makeHairline(inner));

    setStorageSpin_ = new QSpinBox(inner);
    setStorageSpin_->setRange(2, 512);
    setStorageSpin_->setSuffix(" GiB");
    setStorageSpin_->setMinimumWidth(140);
    lay->addWidget(makeSettingRow("Userdata Storage", "Sparse qcow2 size created on first boot only.", setStorageSpin_, inner));
    lay->addWidget(makeHairline(inner));

    auto* resWrap = new QWidget(inner);
    resWrap->setStyleSheet("background:transparent;");
    auto* resRow = new QHBoxLayout(resWrap);
    resRow->setContentsMargins(0, 0, 0, 0);
    resRow->setSpacing(6);
    setWidthSpin_ = new QSpinBox(resWrap);
    setWidthSpin_->setRange(320, 7680);
    setHeightSpin_ = new QSpinBox(resWrap);
    setHeightSpin_->setRange(240, 4320);
    setDpiSpin_ = new QSpinBox(resWrap);
    setDpiSpin_->setRange(72, 640);
    setDpiSpin_->setSuffix(" dpi");
    resRow->addWidget(setWidthSpin_);
    resRow->addWidget(makeLabel("×", "Muted", resWrap));
    resRow->addWidget(setHeightSpin_);
    resRow->addWidget(setDpiSpin_);
    lay->addWidget(makeSettingRow("Display", "Resolution and pixel density.", resWrap, inner));
    lay->addWidget(makeHairline(inner));

    // Connectivity & Paths group
    addGroupTitle("ADB & Images");
    setAdbCheck_ = new ToggleSwitch(inner);
    lay->addWidget(makeSettingRow("ADB Forwarding", "Forward 127.0.0.1 port to guest :5555.", setAdbCheck_, inner));
    lay->addWidget(makeHairline(inner));

    setAdbPortSpin_ = new QSpinBox(inner);
    setAdbPortSpin_->setRange(1024, 65535);
    setAdbPortSpin_->setMinimumWidth(120);
    lay->addWidget(makeSettingRow("ADB Port", "Local loopback port for adb connect.", setAdbPortSpin_, inner));
    lay->addWidget(makeHairline(inner));

    setRestartLimitSpin_ = new QSpinBox(inner);
    setRestartLimitSpin_->setRange(0, 5);
    setRestartLimitSpin_->setMinimumWidth(120);
    lay->addWidget(makeSettingRow("Crash Restart Limit", "Bounded recovery attempts on unexpected exit.", setRestartLimitSpin_, inner));
    lay->addWidget(makeHairline(inner));

    auto* imgWrap = new QWidget(inner);
    imgWrap->setStyleSheet("background:transparent;");
    auto* imgRow = new QHBoxLayout(imgWrap);
    imgRow->setContentsMargins(0, 0, 0, 0);
    setImageDirEdit_ = new QLineEdit(imgWrap);
    setImageDirEdit_->setMinimumWidth(200);
    setImageDirEdit_->setPlaceholderText("Folder with android.qcow2 / rootfs");
    auto* browseImgBtn = new QPushButton("Browse", imgWrap);
    imgRow->addWidget(setImageDirEdit_, 1);
    imgRow->addWidget(browseImgBtn);
    lay->addWidget(makeSettingRow("Image Directory", "", imgWrap, inner));
    lay->addWidget(makeHairline(inner));

    auto* diskWrap = new QWidget(inner);
    diskWrap->setStyleSheet("background:transparent;");
    auto* diskRow = new QHBoxLayout(diskWrap);
    diskRow->setContentsMargins(0, 0, 0, 0);
    setDiskImageEdit_ = new QLineEdit(diskWrap);
    setDiskImageEdit_->setMinimumWidth(200);
    setDiskImageEdit_->setPlaceholderText("Explicit .qcow2 / .img / .iso");
    auto* browseDiskBtn = new QPushButton("Browse", diskWrap);
    diskRow->addWidget(setDiskImageEdit_, 1);
    diskRow->addWidget(browseDiskBtn);
    lay->addWidget(makeSettingRow("Disk Image Path", "", diskWrap, inner));
    lay->addWidget(makeHairline(inner));

    setDataDirEdit_ = new QLineEdit(inner);
    setDataDirEdit_->setMinimumWidth(260);
    lay->addWidget(makeSettingRow("Data Directory", "Isolated persistent storage root.", setDataDirEdit_, inner));
    lay->addWidget(makeHairline(inner));

    setQemuEdit_ = new QLineEdit(inner);
    setQemuEdit_->setMinimumWidth(260);
    setQemuEdit_->setPlaceholderText("Auto (PATH)");
    lay->addWidget(makeSettingRow("QEMU Binary", "Optional override for qemu-system-x86_64.", setQemuEdit_, inner));
    lay->addSpacing(12);

    lay->addWidget(makeLabel(QString("Config: %1").arg(QString::fromStdString(paths_.configFile)), "Mono", inner));
    lay->addStretch(1);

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
    lay->setContentsMargins(28, 24, 28, 20);
    lay->setSpacing(12);

    auto* hdr = new QHBoxLayout();
    hdr->addWidget(makeLabel("Diagnostics", "PageTitle", page));
    hdr->addStretch(1);
    auto* reprobeBtn = new QPushButton(icons::make(icons::Kind::Refresh, QColor("#9AA2B2"), 13), "Re-probe", page);
    reprobeBtn->setProperty("class", "Ghost");
    auto* exportBtn = new QPushButton(icons::make(icons::Kind::Export, QColor("#9AA2B2"), 13), "Export", page);
    exportBtn->setProperty("class", "Ghost");
    auto* clearBtn = new QPushButton("Clear", page);
    clearBtn->setProperty("class", "Ghost");
    hdr->addWidget(reprobeBtn);
    hdr->addWidget(exportBtn);
    hdr->addWidget(clearBtn);
    lay->addLayout(hdr);

    diagTable_ = new QTableWidget(0, 3, page);
    diagTable_->setHorizontalHeaderLabels({"Capability", "Status", "Details"});
    diagTable_->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    diagTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    diagTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Fixed);
    diagTable_->setColumnWidth(1, 108);
    diagTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    diagTable_->verticalHeader()->setVisible(false);
    diagTable_->verticalHeader()->setDefaultSectionSize(40);
    diagTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    diagTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    diagTable_->setShowGrid(false);
    lay->addWidget(diagTable_, 1);

    auto* logHdr = new QHBoxLayout();
    logHdr->addWidget(makeLabel("Logs", "SectionTitle", page));
    logHdr->addStretch(1);
    diagLevelFilter_ = new QComboBox(page);
    diagLevelFilter_->addItems({"All Levels", "Info+", "Warn+", "Errors"});
    diagTextFilter_ = new QLineEdit(page);
    diagTextFilter_->setPlaceholderText("Filter…");
    diagTextFilter_->setFixedWidth(180);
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
        const bool isRunning = (isActive && rtStatus.state == RuntimeState::Running);
        const bool isError = (isActive && rtStatus.state == RuntimeState::Error);
        const bool isTablet = d.runtime.width > d.runtime.height;
        const BackendType resolved = runtimeManager_.resolveBackend(d.runtime.backend);

        auto* row = new DeviceRowFrame(isActive, devListContainer_);
        auto* rLay = new QHBoxLayout(row);
        rLay->setContentsMargins(12, 10, 14, 10);
        rLay->setSpacing(14);

        auto* thumb = new DeviceThumbnail(isTablet, isActive, isRunning, row);
        rLay->addWidget(thumb, 0, Qt::AlignVCenter);

        auto* infoCol = new QVBoxLayout();
        infoCol->setSpacing(3);
        auto* titleRow = new QHBoxLayout();
        titleRow->setSpacing(8);
        titleRow->addWidget(makeLabel(nameQ, "DeviceName", row));

        QColor dotClr = isRunning ? QColor("#22C55E") : (isError ? QColor("#EF4444") : QColor("#565E6E"));
        auto* dot = new StatusDot(dotClr, isRunning, row);
        titleRow->addWidget(dot, 0, Qt::AlignVCenter);

        if (isRunning) {
            titleRow->addWidget(makeLabel("Running", "PillOk", row));
        } else if (isError) {
            titleRow->addWidget(makeLabel("Error", "PillErr", row));
        }
        titleRow->addStretch(1);
        infoCol->addLayout(titleRow);

        auto* meta = makeLabel(QString("%1  ·  %2").arg(tplQ, QString::fromStdString(d.androidVersion)), "DeviceMeta", row);
        meta->setWordWrap(true);
        infoCol->addWidget(meta);

        auto* spec = makeLabel(
            QString("%1×%2 · %3C · %4M · %5G · %6")
                .arg(d.runtime.width).arg(d.runtime.height)
                .arg(d.runtime.cpuCores).arg(d.runtime.ramMiB).arg(d.runtime.storageGiB)
                .arg(backendShortLabel(resolved)),
            "DeviceSpec", row
        );
        spec->setWordWrap(true);
        infoCol->addWidget(spec);
        rLay->addLayout(infoCol, 1);

        auto* openBtn = new QPushButton(
            icons::make(icons::Kind::Play, isActive ? QColor("#0D0F13") : QColor("#C6CEDB"), 11),
            "Open", row
        );
        openBtn->setProperty("class", isActive ? "Primary" : "");
        openBtn->setFixedSize(74, 30);
        rLay->addWidget(openBtn, 0, Qt::AlignVCenter);

        const std::string devId = d.id;
        connect(row, &DeviceRowFrame::clicked, this, [this, devId]() {
            if (devId != activeDeviceId_) {
                selectDeviceById(devId);
                rebuildDeviceTable();
            }
        });
        connect(openBtn, &QPushButton::clicked, this, [this, devId]() {
            selectDeviceById(devId);
            rebuildDeviceTable();
            navList_->setCurrentRow(kPageEmulator);
        });

        devListLayout_->addWidget(row);
    }

    if (count == 0) {
        auto* empty = makeLabel("No devices match your search.", "Muted", devListContainer_);
        empty->setContentsMargins(12, 24, 12, 24);
        devListLayout_->addWidget(empty);
    }
    devListLayout_->addStretch(1);

    const bool hasSel = activeDevice() != nullptr;
    devCloneBtn_->setEnabled(hasSel);
    devDeleteBtn_->setEnabled(hasSel && devices_.size() > 1);
    devLaunchBtn_->setEnabled(hasSel);
    if (const auto* dev = activeDevice()) {
        topDevicePill_->setText(QString::fromStdString(dev->name));
        devSummaryLabel_->setText(QString("%1 device(s) · Selected: %2")
            .arg(devices_.size())
            .arg(QString::fromStdString(dev->name)));
    }
}

void MainWindow::selectDeviceById(const std::string& id) {
    activeDeviceId_ = id;
    if (auto* dev = activeDevice()) {
        config_ = dev->runtime;
        topDevicePill_->setText(QString::fromStdString(dev->name));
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
    const double w = landscape_ ? std::max(baseW, baseH) : std::min(baseW, baseH);
    const double h = landscape_ ? std::min(baseW, baseH) : std::max(baseW, baseH);
    const double aspect = w / h;

    int boxH = landscape_ ? 310 : 480;
    int boxW = static_cast<int>(boxH * aspect);
    if (boxW > 540) {
        boxW = 540;
        boxH = static_cast<int>(boxW / aspect);
    }
    if (boxW < 236) {
        boxW = 236;
    }
    phoneBezel_->setLandscape(landscape_);
    phoneBezel_->setFixedSize(boxW + 24, boxH + 42);
    emuScreenTitle_->setText(dev ? QString::fromStdString(dev->name) : "No Device");
}

void MainWindow::updateCapabilityViews() {
    const BackendType resolved = runtimeManager_.resolveBackend(config_.backend);
    setPill(topBackendPill_, backendShortLabel(resolved),
            resolved == BackendType::LinuxKvm || caps_.containerReady || caps_.vmReady ? "PillInfo" : "PillWarn");

    sidebarHostSummary_->setText(QString("%1C · %2M free\nKVM %3 · Binder %4")
        .arg(caps_.logicalCores)
        .arg(caps_.availableRamMiB)
        .arg(caps_.hasKvm ? "on" : "off")
        .arg((caps_.hasBinderDevices || caps_.hasBinderFsMounted) ? "on"
             : (caps_.hasBinderFsSupport ? "unmounted" : "off")));

    diagTable_->setRowCount(static_cast<int>(caps_.checks.size()));
    for (int i = 0; i < static_cast<int>(caps_.checks.size()); ++i) {
        const auto& item = caps_.checks[static_cast<std::size_t>(i)];
        diagTable_->setItem(i, 0, new QTableWidgetItem(QString::fromStdString(item.name)));
        auto* pill = makeLabel(toString(item.status), pillClassForStatus(item.status), diagTable_);
        pill->setAlignment(Qt::AlignCenter);
        pill->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
        auto* wrap = new QWidget(diagTable_);
        wrap->setStyleSheet("background:transparent;");
        auto* wl = new QHBoxLayout(wrap);
        wl->setContentsMargins(6, 2, 6, 2);
        wl->addWidget(pill, 0, Qt::AlignLeft | Qt::AlignVCenter);
        diagTable_->setCellWidget(i, 1, wrap);
        diagTable_->setItem(i, 2, new QTableWidgetItem(QString::fromStdString(item.detail)));
    }

    const PreflightReport pf = runtimeManager_.runPreflight(config_);
    rtSummaryValue_->setText(QString::fromStdString(pf.summary));
    rtPreflightTable_->setRowCount(static_cast<int>(pf.checks.size()));
    for (int i = 0; i < static_cast<int>(pf.checks.size()); ++i) {
        const auto& item = pf.checks[static_cast<std::size_t>(i)];
        rtPreflightTable_->setItem(i, 0, new QTableWidgetItem(QString::fromStdString(item.name)));
        auto* pill = makeLabel(toString(item.status), pillClassForStatus(item.status), rtPreflightTable_);
        pill->setAlignment(Qt::AlignCenter);
        pill->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
        auto* wrap = new QWidget(rtPreflightTable_);
        wrap->setStyleSheet("background:transparent;");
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
        snapshotStatusLabel_->setText(QString("Existing userdata.qcow2 (%1 MiB):\n%2")
            .arg(QString::number(static_cast<double>(sz) / (1024.0 * 1024.0), 'f', 1))
            .arg(QString::fromStdString(ud)));
    } else {
        snapshotStatusLabel_->setText(QString("Sparse %1 GiB userdata.qcow2 will be created on first start:\n%2")
            .arg(config_.storageGiB)
            .arg(QString::fromStdString(ud)));
    }
}

void MainWindow::updateRuntimeStatusView(const RuntimeStatus& status) {
    const QString stateStr = QString::fromLatin1(toString(status.state));
    sidebarStateLabel_->setText(stateStr);
    rtStateValue_->setText(stateStr);
    rtBackendValue_->setText(QString::fromStdString(status.backendName));
    rtGuestPidValue_->setText(status.guestPid > 0 ? QString::number(status.guestPid) : "—");

    topStateDot_->setStateColor(dotColorForState(status.state), status.state == RuntimeState::Running);
    topStatePill_->setText(stateStr);

    const char* pill = "PillNeutral";
    if (status.state == RuntimeState::Running) pill = "PillOk";
    else if (status.state == RuntimeState::Error) pill = "PillErr";
    else if (status.state == RuntimeState::Starting || status.state == RuntimeState::Stopping) pill = "PillWarn";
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
    if (minIdx > 0 && static_cast<int>(entry.level) < minIdx) {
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
    monHostRssLabel_->setText(formatMiB(snap.hostProcessRssKiB));
    monHostPeakLabel_->setText(formatMiB(snap.hostProcessPeakRssKiB));
    monHostCpuLabel_->setText(QString::number(snap.hostProcessCpuPercent, 'f', 2) + "%");
    monGuestRssLabel_->setText(snap.guestRunning ? formatMiB(snap.guestRssKiB) : "0.0 MiB");
    monGuestCpuLabel_->setText(snap.guestRunning ? QString::number(snap.guestCpuPercent, 'f', 2) + "%" : "—");
    monGuestStateLabel_->setText(snap.guestRunning ? QString("PID %1 active").arg(gPid) : "No guest running");

    if (snap.systemTotalRamKiB > 0) {
        const std::uint64_t usedKiB = snap.systemTotalRamKiB > snap.systemAvailableRamKiB
            ? (snap.systemTotalRamKiB - snap.systemAvailableRamKiB) : 0;
        monSysRamBar_->setValue(static_cast<int>((usedKiB * 100) / snap.systemTotalRamKiB));
        monSysRamLabel_->setText(QString("%1 used of %2 (%3 free)")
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
        return;
    }

    config_ = std::move(next);
    if (auto* dev = activeDevice()) {
        dev->runtime = config_;
        saveDevices();
    }
    setFeedbackLabel_->setText("Saved");
    A2D_LOG_INFO("config", "Settings saved");
    rebuildDeviceTable();
    updateBezelPreview();
    updateCapabilityViews();
    updateCommandPreview();
    updateSnapshotInfo();
}

void MainWindow::onBrowseImageDir() {
    const QString dir = QFileDialog::getExistingDirectory(this, "Select Android Image Directory", setImageDirEdit_->text());
    if (!dir.isEmpty()) setImageDirEdit_->setText(dir);
}

void MainWindow::onBrowseDiskImage() {
    const QString file = QFileDialog::getOpenFileName(
        this, "Select Disk Image", setDiskImageEdit_->text(), "Disk Images (*.qcow2 *.img *.raw *.iso);;All Files (*)"
    );
    if (!file.isEmpty()) setDiskImageEdit_->setText(file);
}

void MainWindow::onClearLogs() {
    Logger::instance().clear();
    diagLogView_->clear();
}

void MainWindow::onExportDiagnostics() {
    const QString target = QFileDialog::getSaveFileName(this, "Export Diagnostics", "a2droid-diagnostics.txt", "Text Files (*.txt)");
    if (target.isEmpty()) return;
    std::ofstream out(target.toStdString(), std::ios::out | std::ios::trunc);
    if (!out.is_open()) return;
    out << CapabilityDetector::formatReport(caps_) << "\nPreflight:\n"
        << runtimeManager_.runPreflight(config_).summary << "\n";
}

void MainWindow::onDeviceFilterChanged(const QString&) {
    rebuildDeviceTable();
}

void MainWindow::onToggleNewDevicePanel() {
    newDevPanel_->setVisible(!newDevPanel_->isVisible());
    if (newDevPanel_->isVisible()) newDevNameEdit_->setFocus();
}

void MainWindow::onCreateDeviceFromTemplate() {
    const auto templates = DeviceStore::builtinTemplates();
    const int idx = newDevTemplateCombo_->currentIndex();
    if (idx < 0 || static_cast<std::size_t>(idx) >= templates.size()) return;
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
    if (src == nullptr) return;
    DeviceProfile copy = *src;
    copy.name = src->name + " Copy";
    copy.id = DeviceStore::makeUniqueId(copy.name);
    copy.runtime.dataDir = (std::filesystem::path(paths_.dataDir) / "devices" / copy.id).string();
    devices_.push_back(copy);
    saveDevices();
    selectDeviceById(copy.id);
    rebuildDeviceTable();
}

void MainWindow::onDeleteSelectedDevice() {
    if (devices_.size() <= 1) return;
    const std::string removeId = activeDeviceId_;
    devices_.erase(std::remove_if(devices_.begin(), devices_.end(), [&](const DeviceProfile& d) {
        return d.id == removeId;
    }), devices_.end());
    saveDevices();
    activeDeviceId_ = devices_.front().id;
    selectDeviceById(activeDeviceId_);
    rebuildDeviceTable();
}

void MainWindow::onToolRailClicked(int id) {
    static const char* const kTitles[] = {
        "GPS & Location",
        "Battery & Power",
        "Network & Cellular",
        "Camera & Media",
        "Sensors & IDs",
        "Apps & APK",
        "Files & Clipboard",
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
    if (id == 7) updateSnapshotInfo();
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
    if (!file.isEmpty()) apkPathEdit_->setText(file);
}

void MainWindow::onLogFilterChanged() {
    rebuildLogView();
}

} // namespace a2d::ui
