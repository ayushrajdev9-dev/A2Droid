#include "MainWindow.hpp"

#include "Icons.hpp"
#include "Widgets.hpp"
#include "instances/InstanceOps.hpp"
#include "platform/CapabilityDetector.hpp"
#include "runtime/QemuVmBackend.hpp"
#include "runtime/linux/LinuxContainerBackend.hpp"
#include "snapshots/SnapshotManager.hpp"

#include <QAbstractItemView>
#include <QButtonGroup>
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
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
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

constexpr int kPageDashboard = 0;
constexpr int kPageInstances = 1;
constexpr int kPageImages = 2;
constexpr int kPageApkStudio = 3;
constexpr int kPageDeviceStudio = 4;
constexpr int kPageSnapshots = 5;
constexpr int kPageFiles = 6;
constexpr int kPageNetwork = 7;
constexpr int kPagePerformance = 8;
constexpr int kPageBackup = 9;
constexpr int kPageSettings = 10;
constexpr int kPageDiagnostics = 11;

QFrame* makeFrame(const char* cssClass, QWidget* parent = nullptr) {
    auto* f = new QFrame(parent);
    if (cssClass != nullptr) f->setProperty("class", cssClass);
    return f;
}

QFrame* makeHairline(QWidget* parent = nullptr) {
    auto* f = new QFrame(parent);
    f->setProperty("class", "HairlineDivider");
    return f;
}

QLabel* makeLabel(const QString& text, const char* cssClass = nullptr, QWidget* parent = nullptr) {
    auto* l = new QLabel(text, parent);
    if (cssClass != nullptr) l->setProperty("class", cssClass);
    return l;
}

void setPill(QLabel* label, const QString& text, const char* cssClass) {
    if (label == nullptr) return;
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
    case RuntimeState::Running:  return QColor("#5f8787");
    case RuntimeState::Starting:
    case RuntimeState::Stopping: return QColor("#e78a53");
    case RuntimeState::Error:    return QColor("#e05d5d");
    case RuntimeState::Stopped:  return QColor("#555555");
    }
    return QColor("#555555");
}

QString formatMiB(std::uint64_t kib) {
    return QString::number(static_cast<double>(kib) / 1024.0, 'f', 1) + " MiB";
}

QString formatBytes(std::uint64_t bytes) {
    if (bytes >= 1024ULL * 1024ULL * 1024ULL) {
        return QString::number(static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0), 'f', 2) + " GiB";
    }
    if (bytes >= 1024ULL * 1024ULL) {
        return QString::number(static_cast<double>(bytes) / (1024.0 * 1024.0), 'f', 1) + " MiB";
    }
    return QString::number(static_cast<double>(bytes) / 1024.0, 'f', 1) + " KiB";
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

QLabel* makeNotice(const QString& text, QWidget* parent) {
    auto* l = makeLabel(text, "Muted", parent);
    l->setWordWrap(true);
    l->setStyleSheet(
        "background-color: rgba(231, 138, 83, 22);"
        "border: 1px solid rgba(231, 138, 83, 60);"
        "border-radius: 8px;"
        "padding: 8px 11px;"
        "color: #fbcb97;"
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
    left->addWidget(makeLabel(title, "SectionTitle", row));
    if (!desc.isEmpty()) {
        auto* d = makeLabel(desc, "Muted", row);
        d->setWordWrap(true);
        left->addWidget(d);
    }
    lay->addLayout(left, 1);
    lay->addWidget(control, 0, Qt::AlignRight | Qt::AlignVCenter);
    return row;
}

std::vector<std::string> splitArgv(const QString& line) {
    std::vector<std::string> args;
    std::string cur;
    bool inQuotes = false;
    for (QChar ch : line) {
        if (ch == '"') {
            inQuotes = !inQuotes;
        } else if (ch.isSpace() && !inQuotes) {
            if (!cur.empty()) {
                args.push_back(cur);
                cur.clear();
            }
        } else {
            cur.append(QString(ch).toUtf8().constData());
        }
    }
    if (!cur.empty()) args.push_back(cur);
    return args;
}

QWidget* makePillCell(const QString& text, const char* cssClass, QWidget* parent) {
    auto* wrap = new QWidget(parent);
    wrap->setStyleSheet("background:transparent;");
    auto* wl = new QHBoxLayout(wrap);
    wl->setContentsMargins(6, 2, 6, 2);
    auto* pill = makeLabel(text, cssClass, wrap);
    pill->setAlignment(Qt::AlignCenter);
    pill->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    wl->addWidget(pill, 0, Qt::AlignLeft | Qt::AlignVCenter);
    return wrap;
}

} // namespace

MainWindow::MainWindow(const AppPaths& paths, QWidget* parent)
    : QMainWindow(parent),
      paths_(paths),
      devicesFilePath_((std::filesystem::path(paths.configDir) / "devices.ini").string()),
      imagesFilePath_((std::filesystem::path(paths.configDir) / "images.ini").string()),
      downloader_(this) {
    setWindowTitle("A2Droid 2.0");
    setWindowIcon(icons::make(icons::Kind::Logo, Qt::white, 32));
    resize(1240, 800);
    setMinimumSize(720, 560);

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
    loadImages();
    buildUi();

    // Wire downloader signals
    connect(&downloader_, &DownloadManager::statusTextChanged, this, [this](const QString& t) {
        dlStatusLabel_->setText(t);
    });
    connect(&downloader_, &DownloadManager::progressChanged, this,
            [this](qint64 rec, qint64 tot, double bps, int eta) {
        if (tot > 0) {
            dlProgressBar_->setRange(0, 100);
            dlProgressBar_->setValue(static_cast<int>((rec * 100) / tot));
        } else {
            dlProgressBar_->setRange(0, 0);
        }
        const QString speed = QString::number(bps / (1024.0 * 1024.0), 'f', 2) + " MiB/s";
        const QString etaStr = (eta >= 0) ? (QString::number(eta) + "s ETA") : "—";
        dlStatusLabel_->setText(QString("%1 / %2 · %3 · %4")
            .arg(formatBytes(static_cast<std::uint64_t>(rec)))
            .arg(tot > 0 ? formatBytes(static_cast<std::uint64_t>(tot)) : "?")
            .arg(speed, etaStr));
    });
    connect(&downloader_, &DownloadManager::finished, this,
            [this](bool ok, const QString& msg, const QString& finalPath, const QString& sha) {
        dlStartBtn_->setEnabled(true);
        dlPauseBtn_->setEnabled(false);
        dlCancelBtn_->setEnabled(false);
        dlProgressBar_->setRange(0, 100);
        dlStatusLabel_->setText(msg);
        if (ok) {
            auto info = ImageManager::inspectFile(finalPath.toStdString());
            if (info) {
                info.value().sha256 = sha.toStdString();
                info.value().checksumVerified = true;
                images_.push_back(std::move(info.value()));
                saveImages();
                rebuildImageTable();
                refreshDashboard();
            }
            A2D_LOG_INFO("download", "Verified image saved: " + finalPath.toStdString());
        } else {
            A2D_LOG_WARN("download", msg.toStdString());
        }
    });

    rebuildDeviceTable();
    rebuildImageTable();
    applyActiveConfigToUi();
    updateBezelPreview();
    updateCapabilityViews();
    updateRuntimeStatusView(runtimeManager_.status());
    refreshDashboard();
    onRefreshResources();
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

    // Zero idle polling: timer ticks ONLY when Performance page is active & visible.
    monitorTimer_ = new QTimer(this);
    monitorTimer_->setInterval(1500);
    connect(monitorTimer_, &QTimer::timeout, this, &MainWindow::onRefreshResources);

    A2D_LOG_INFO("ui", std::string("A2Droid v") + A2DROID_VERSION_STR + " ready (Darkmatter theme)");
}

MainWindow::~MainWindow() {
    if (monitorTimer_ != nullptr) monitorTimer_->stop();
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
    navList_->setCurrentRow(kPageDashboard);     save("01_dashboard.png");
    navList_->setCurrentRow(kPageInstances);     save("02_instances.png");
    navList_->setCurrentRow(kPageImages);        save("03_images.png");
    navList_->setCurrentRow(kPageApkStudio);     save("04_apk_studio.png");
    navList_->setCurrentRow(kPageDeviceStudio);  save("05_device_studio.png");
    navList_->setCurrentRow(kPageSnapshots);     save("06_snapshots.png");
    navList_->setCurrentRow(kPagePerformance);   onRefreshResources(); save("07_performance.png");
    navList_->setCurrentRow(kPageSettings);      save("08_settings.png");
    navList_->setCurrentRow(kPageDiagnostics);   save("09_diagnostics.png");
}

void MainWindow::hideEvent(QHideEvent* event) {
    if (monitorTimer_ != nullptr) monitorTimer_->stop();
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
    (void)DeviceStore::save(devicesFilePath_, devices_);
}

void MainWindow::loadImages() {
    auto res = ImageManager::loadRegistry(imagesFilePath_);
    if (res) {
        images_ = std::move(res.value());
    }
}

void MainWindow::saveImages() {
    (void)ImageManager::saveRegistry(imagesFilePath_, images_);
}

DeviceProfile* MainWindow::activeDevice() {
    for (auto& d : devices_) {
        if (d.id == activeDeviceId_) return &d;
    }
    return devices_.empty() ? nullptr : &devices_.front();
}

const DeviceProfile* MainWindow::activeDevice() const {
    for (const auto& d : devices_) {
        if (d.id == activeDeviceId_) return &d;
    }
    return devices_.empty() ? nullptr : &devices_.front();
}

std::string MainWindow::activeUserdataPath() const {
    return QemuVmBackend::resolveUserdataPath(config_);
}

std::string MainWindow::selectedAdbSerial() const {
    if (adbDeviceCombo_ == nullptr || adbDeviceCombo_->count() == 0) return {};
    return adbDeviceCombo_->currentData().toString().toStdString();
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

    auto* sidebar = new QWidget(central);
    sidebar->setObjectName("Sidebar");
    sidebar->setFixedWidth(188);
    auto* sideLay = new QVBoxLayout(sidebar);
    sideLay->setContentsMargins(0, 4, 0, 12);
    sideLay->setSpacing(6);

    navList_ = new QListWidget(sidebar);
    navList_->setObjectName("NavList");
    navList_->setIconSize(QSize(15, 15));
    auto addNav = [&](const QString& label, icons::Kind icon) {
        auto* item = new QListWidgetItem(icons::make(icon, QColor("#888888"), 15), label, navList_);
        item->setSizeHint(QSize(0, 32));
    };
    addNav("Dashboard", icons::Kind::Runtime);
    addNav("Instances", icons::Kind::Devices);
    addNav("Image Center", icons::Kind::Folder);
    addNav("APK Studio", icons::Kind::Apps);
    addNav("Device Studio", icons::Kind::Emulator);
    addNav("Snapshots", icons::Kind::Snapshot);
    addNav("File Manager", icons::Kind::Files);
    addNav("Network", icons::Kind::Network);
    addNav("Performance", icons::Kind::Performance);
    addNav("Backups", icons::Kind::Export);
    addNav("Settings", icons::Kind::Settings);
    addNav("Diagnostics", icons::Kind::Diagnostics);
    navList_->setCurrentRow(0);
    sideLay->addWidget(navList_, 1);

    auto* footer = new QFrame(sidebar);
    footer->setObjectName("SidebarFooter");
    auto* fLay = new QVBoxLayout(footer);
    fLay->setContentsMargins(14, 10, 12, 0);
    fLay->setSpacing(2);
    sidebarStateLabel_ = makeLabel("Stopped", "SectionTitle", footer);
    sidebarStateLabel_->setStyleSheet("font-size:11px; color:#c1c1c1; background:transparent;");
    sidebarHostSummary_ = makeLabel("", "Muted", footer);
    sidebarHostSummary_->setWordWrap(true);
    sidebarHostSummary_->setStyleSheet("font-size:11px; color:#777777; background:transparent;");
    fLay->addWidget(sidebarStateLabel_);
    fLay->addWidget(sidebarHostSummary_);
    sideLay->addWidget(footer);

    pages_ = new QStackedWidget(central);
    pages_->addWidget(createDashboardPage());
    pages_->addWidget(createInstancesPage());
    pages_->addWidget(createImageCenterPage());
    pages_->addWidget(createApkStudioPage());
    pages_->addWidget(createDeviceStudioPage());
    pages_->addWidget(createSnapshotsPage());
    pages_->addWidget(createFileManagerPage());
    pages_->addWidget(createNetworkPage());
    pages_->addWidget(createPerformancePage());
    pages_->addWidget(createBackupPage());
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
    topBackendPill_ = makeLabel("KVM", "PillInfo", bar);
    topBackendPill_->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);

    lay->addWidget(logo, 0, Qt::AlignVCenter);
    lay->addWidget(brand, 0, Qt::AlignVCenter);
    lay->addWidget(sep, 0, Qt::AlignVCenter);
    lay->addWidget(topDevicePill_, 0, Qt::AlignVCenter);
    lay->addWidget(topStateDot_, 0, Qt::AlignVCenter);
    lay->addWidget(topStatePill_, 0, Qt::AlignVCenter);
    lay->addWidget(topBackendPill_, 0, Qt::AlignVCenter);
    lay->addStretch(1);

    topStartBtn_ = new QPushButton(icons::make(icons::Kind::Play, QColor("#121113"), 12), "Start", bar);
    topStartBtn_->setProperty("class", "Primary");
    topStartBtn_->setFixedHeight(28);
    topStopBtn_ = new QPushButton(icons::make(icons::Kind::Stop, QColor("#f08a8a"), 11), "Stop", bar);
    topStopBtn_->setProperty("class", "Danger");
    topStopBtn_->setFixedHeight(28);
    topRestartBtn_ = new QPushButton(icons::make(icons::Kind::Restart, QColor("#999999"), 13), "", bar);
    topRestartBtn_->setProperty("class", "Ghost");
    topRestartBtn_->setToolTip("Restart Active Instance");
    topRestartBtn_->setFixedSize(28, 28);

    lay->addWidget(topStartBtn_, 0, Qt::AlignVCenter);
    lay->addWidget(topStopBtn_, 0, Qt::AlignVCenter);
    lay->addWidget(topRestartBtn_, 0, Qt::AlignVCenter);

    connect(topStartBtn_, &QPushButton::clicked, this, &MainWindow::onStartClicked);
    connect(topStopBtn_, &QPushButton::clicked, this, &MainWindow::onStopClicked);
    connect(topRestartBtn_, &QPushButton::clicked, this, &MainWindow::onRestartClicked);
    return bar;
}

QWidget* MainWindow::createDashboardPage() {
    auto* page = new QWidget(this);
    auto* lay = new QVBoxLayout(page);
    lay->setContentsMargins(28, 24, 28, 20);
    lay->setSpacing(18);

    auto* hdr = new QHBoxLayout();
    hdr->addWidget(makeLabel("Dashboard", "PageTitle", page));
    hdr->addStretch(1);
    auto* newVmBtn = new QPushButton(icons::make(icons::Kind::Plus, QColor("#121113"), 12), "New VM", page);
    newVmBtn->setProperty("class", "Primary");
    auto* impImgBtn = new QPushButton("Import Image", page);
    hdr->addWidget(impImgBtn);
    hdr->addWidget(newVmBtn);
    lay->addLayout(hdr);

    // Summary counters (compact, planar)
    auto* statGrid = new QGridLayout();
    statGrid->setSpacing(12);
    auto addCounter = [&](const QString& label, QLabel*& out, int col) {
        auto* card = makeFrame("Panel", page);
        auto* cl = new QVBoxLayout(card);
        cl->setContentsMargins(16, 12, 16, 12);
        cl->setSpacing(2);
        cl->addWidget(makeLabel(label.toUpper(), "SpecKey", card));
        out = makeLabel("0", "MetricValue", card);
        cl->addWidget(out);
        statGrid->addWidget(card, 0, col);
    };
    addCounter("Total Instances", dashTotalVal_, 0);
    addCounter("Running", dashRunningVal_, 1);
    addCounter("Stopped", dashStoppedVal_, 2);
    addCounter("Local Images", dashImagesVal_, 3);
    lay->addLayout(statGrid);

    // 21st.dev Resource Usage semicircular radial arc gauges
    auto* gaugeRow = new QHBoxLayout();
    gaugeRow->setSpacing(12);
    dashRamGauge_ = new RadialGauge("Host RAM Used", QColor("#e78a53"), page);
    dashAllocRamGauge_ = new RadialGauge("Configured RAM / Host", QColor("#5f8787"), page);
    dashAllocCpuGauge_ = new RadialGauge("Configured vCPU / Host", QColor("#fbcb97"), page);
    gaugeRow->addWidget(dashRamGauge_, 1);
    gaugeRow->addWidget(dashAllocRamGauge_, 1);
    gaugeRow->addWidget(dashAllocCpuGauge_, 1);
    lay->addLayout(gaugeRow);

    dashOvercommitBanner_ = makeNotice("", page);
    dashOvercommitBanner_->setVisible(false);
    lay->addWidget(dashOvercommitBanner_);

    // Quick actions strip
    auto* qa = makeFrame("Panel", page);
    auto* qaLay = new QHBoxLayout(qa);
    qaLay->setContentsMargins(16, 14, 16, 14);
    qaLay->setSpacing(10);
    qaLay->addWidget(makeLabel("Quick Actions", "SectionTitle", qa));
    qaLay->addStretch(1);
    auto* openApk = new QPushButton("APK Studio", qa);
    auto* openSnap = new QPushButton("Snapshots", qa);
    auto* openDev = new QPushButton("Device Studio", qa);
    auto* openDiag = new QPushButton("Diagnostics", qa);
    qaLay->addWidget(openApk);
    qaLay->addWidget(openSnap);
    qaLay->addWidget(openDev);
    qaLay->addWidget(openDiag);
    lay->addWidget(qa);
    lay->addStretch(1);

    connect(newVmBtn, &QPushButton::clicked, this, [this]() {
        navList_->setCurrentRow(kPageInstances);
        newDevPanel_->setVisible(true);
    });
    connect(impImgBtn, &QPushButton::clicked, this, [this]() {
        navList_->setCurrentRow(kPageImages);
        onImportLocalImage();
    });
    connect(openApk, &QPushButton::clicked, this, [this]() { navList_->setCurrentRow(kPageApkStudio); });
    connect(openSnap, &QPushButton::clicked, this, [this]() { navList_->setCurrentRow(kPageSnapshots); });
    connect(openDev, &QPushButton::clicked, this, [this]() { navList_->setCurrentRow(kPageDeviceStudio); });
    connect(openDiag, &QPushButton::clicked, this, [this]() { navList_->setCurrentRow(kPageDiagnostics); });
    return page;
}

QWidget* MainWindow::createInstancesPage() {
    auto* page = new QWidget(this);
    auto* lay = new QVBoxLayout(page);
    lay->setContentsMargins(28, 24, 28, 0);
    lay->setSpacing(12);

    auto* hdr = new QHBoxLayout();
    hdr->addWidget(makeLabel("Instances", "PageTitle", page));
    hdr->addStretch(1);
    auto* refreshBtn = new QPushButton(icons::make(icons::Kind::Refresh, QColor("#999999"), 13), "Refresh", page);
    refreshBtn->setProperty("class", "Ghost");
    auto* newBtn = new QPushButton(icons::make(icons::Kind::Plus, QColor("#121113"), 13), "Create VM", page);
    newBtn->setProperty("class", "Primary");
    hdr->addWidget(refreshBtn);
    hdr->addWidget(newBtn);
    lay->addLayout(hdr);

    devSearchEdit_ = new QLineEdit(page);
    devSearchEdit_->setPlaceholderText("Filter virtual machines…");
    devSearchEdit_->setClearButtonEnabled(true);
    lay->addWidget(devSearchEdit_);

    // Inline VM Creation Wizard Panel
    newDevPanel_ = makeFrame("Panel", page);
    newDevPanel_->setVisible(false);
    auto* nLay = new QVBoxLayout(newDevPanel_);
    nLay->setContentsMargins(16, 14, 16, 14);
    nLay->setSpacing(10);
    nLay->addWidget(makeLabel("Create Virtual Machine", "SectionTitle", newDevPanel_));

    auto* form = new QFormLayout();
    form->setSpacing(8);
    newDevMethodCombo_ = new QComboBox(newDevPanel_);
    newDevMethodCombo_->addItems({
        "From Device Template",
        "Use Local QCOW2 / RAW Image",
        "Install from Local ISO",
        "Empty VM (Manual Install)"
    });
    newDevTemplateCombo_ = new QComboBox(newDevPanel_);
    for (const auto& t : DeviceStore::builtinTemplates()) {
        newDevTemplateCombo_->addItem(QString("%1 · %2×%3 (%4)")
            .arg(QString::fromStdString(t.name))
            .arg(t.runtime.width).arg(t.runtime.height)
            .arg(QString::fromStdString(t.androidVersion)));
    }
    newDevNameEdit_ = new QLineEdit(newDevPanel_);
    newDevNameEdit_->setPlaceholderText("e.g. Android 14 Dev");
    auto* specRow = new QHBoxLayout();
    newDevRamSpin_ = new QSpinBox(newDevPanel_);
    newDevRamSpin_->setRange(512, 131072);
    newDevRamSpin_->setSingleStep(256);
    newDevRamSpin_->setValue(2048);
    newDevRamSpin_->setSuffix(" MiB");
    newDevCpuSpin_ = new QSpinBox(newDevPanel_);
    newDevCpuSpin_->setRange(1, 128);
    newDevCpuSpin_->setValue(2);
    newDevCpuSpin_->setSuffix(" vCPU");
    newDevStorageSpin_ = new QSpinBox(newDevPanel_);
    newDevStorageSpin_->setRange(2, 512);
    newDevStorageSpin_->setValue(8);
    newDevStorageSpin_->setSuffix(" GiB");
    specRow->addWidget(newDevRamSpin_);
    specRow->addWidget(newDevCpuSpin_);
    specRow->addWidget(newDevStorageSpin_);

    form->addRow("Method", newDevMethodCombo_);
    form->addRow("Template", newDevTemplateCombo_);
    form->addRow("Name", newDevNameEdit_);
    form->addRow("Allocation", specRow);
    nLay->addLayout(form);

    auto* nBtns = new QHBoxLayout();
    nBtns->addStretch();
    auto* cancelNewBtn = new QPushButton("Cancel", newDevPanel_);
    cancelNewBtn->setProperty("class", "Ghost");
    auto* createBtn = new QPushButton("Create Instance", newDevPanel_);
    createBtn->setProperty("class", "Primary");
    nBtns->addWidget(cancelNewBtn);
    nBtns->addWidget(createBtn);
    nLay->addLayout(nBtns);
    lay->addWidget(newDevPanel_);

    // Scrollable 21st.dev Server Card list
    auto* scroll = new QScrollArea(page);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    devListContainer_ = new QWidget(scroll);
    devListContainer_->setObjectName("DeviceListWrap");
    devListLayout_ = new QVBoxLayout(devListContainer_);
    devListLayout_->setContentsMargins(0, 0, 2, 16);
    devListLayout_->setSpacing(10);
    scroll->setWidget(devListContainer_);
    lay->addWidget(scroll, 1);

    // Bottom action strip
    auto* strip = makeFrame("QuietStrip", page);
    auto* sLay = new QHBoxLayout(strip);
    sLay->setContentsMargins(0, 10, 0, 12);
    sLay->setSpacing(6);
    devSummaryLabel_ = makeLabel("", "Muted", strip);
    devLaunchBtn_ = new QPushButton("Device Studio", strip);
    devLaunchBtn_->setProperty("class", "Ghost");
    devCloneBtn_ = new QPushButton("Full Clone", strip);
    devCloneBtn_->setProperty("class", "Ghost");
    devLinkedCloneBtn_ = new QPushButton("Linked Clone", strip);
    devLinkedCloneBtn_->setProperty("class", "Ghost");
    devDeleteBtn_ = new QPushButton("Delete", strip);
    devDeleteBtn_->setProperty("class", "Ghost");
    devDeleteBtn_->setStyleSheet("color:#f08a8a;");
    sLay->addWidget(devSummaryLabel_, 1);
    sLay->addWidget(devLaunchBtn_);
    sLay->addWidget(devCloneBtn_);
    sLay->addWidget(devLinkedCloneBtn_);
    sLay->addWidget(devDeleteBtn_);
    lay->addWidget(strip);

    connect(newBtn, &QPushButton::clicked, this, &MainWindow::onToggleNewDevicePanel);
    connect(cancelNewBtn, &QPushButton::clicked, this, &MainWindow::onToggleNewDevicePanel);
    connect(createBtn, &QPushButton::clicked, this, &MainWindow::onCreateDeviceFromTemplate);
    connect(refreshBtn, &QPushButton::clicked, this, &MainWindow::onRefreshCapabilities);
    connect(devSearchEdit_, &QLineEdit::textChanged, this, &MainWindow::onDeviceFilterChanged);
    connect(devLaunchBtn_, &QPushButton::clicked, this, [this]() { navList_->setCurrentRow(kPageDeviceStudio); });
    connect(devCloneBtn_, &QPushButton::clicked, this, &MainWindow::onFullCloneDevice);
    connect(devLinkedCloneBtn_, &QPushButton::clicked, this, &MainWindow::onLinkedCloneDevice);
    connect(devDeleteBtn_, &QPushButton::clicked, this, &MainWindow::onDeleteSelectedDevice);
    return page;
}

QWidget* MainWindow::createImageCenterPage() {
    auto* page = new QWidget(this);
    auto* lay = new QVBoxLayout(page);
    lay->setContentsMargins(28, 24, 28, 20);
    lay->setSpacing(14);

    auto* hdr = new QHBoxLayout();
    hdr->addWidget(makeLabel("Image Center", "PageTitle", page));
    hdr->addStretch(1);
    auto* impBtn = new QPushButton(icons::make(icons::Kind::Plus, QColor("#121113"), 12), "Import Local Image", page);
    impBtn->setProperty("class", "Primary");
    auto* verBtn = new QPushButton("Verify SHA-256", page);
    auto* rmBtn = new QPushButton("Remove Entry", page);
    hdr->addWidget(verBtn);
    hdr->addWidget(rmBtn);
    hdr->addWidget(impBtn);
    lay->addLayout(hdr);

    imgSummaryLabel_ = makeLabel("No local images imported.", "Muted", page);
    lay->addWidget(imgSummaryLabel_);

    imgTable_ = new QTableWidget(0, 5, page);
    imgTable_->setHorizontalHeaderLabels({"Name", "Format", "Size", "SHA-256", "Notes"});
    imgTable_->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    imgTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    imgTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Fixed);
    imgTable_->setColumnWidth(1, 76);
    imgTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    imgTable_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    imgTable_->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
    imgTable_->verticalHeader()->setVisible(false);
    imgTable_->verticalHeader()->setDefaultSectionSize(38);
    imgTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    imgTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    imgTable_->setShowGrid(false);
    lay->addWidget(imgTable_, 1);

    // Real streaming Download Manager (HTTP Range resume + SHA-256 verify)
    auto* dlPanel = makeFrame("Panel", page);
    auto* dlLay = new QVBoxLayout(dlPanel);
    dlLay->setContentsMargins(16, 14, 16, 14);
    dlLay->setSpacing(8);
    dlLay->addWidget(makeLabel("Download Image (Async Streaming + SHA-256)", "SectionTitle", dlPanel));
    dlLay->addWidget(makeNotice("Supply an official verified HTTP/HTTPS image URL (e.g. Android-x86 / Bliss OS / LineageOS). No URLs are fabricated.", dlPanel));

    dlUrlEdit_ = new QLineEdit(dlPanel);
    dlUrlEdit_->setPlaceholderText("https://example.org/android-x86.iso");
    dlShaEdit_ = new QLineEdit(dlPanel);
    dlShaEdit_->setPlaceholderText("Optional expected SHA-256 checksum (hex)");
    auto* dlBtns = new QHBoxLayout();
    dlStartBtn_ = new QPushButton("Download", dlPanel);
    dlStartBtn_->setProperty("class", "Primary");
    dlPauseBtn_ = new QPushButton("Pause", dlPanel);
    dlPauseBtn_->setEnabled(false);
    dlCancelBtn_ = new QPushButton("Cancel", dlPanel);
    dlCancelBtn_->setEnabled(false);
    dlStatusLabel_ = makeLabel("Idle", "Muted", dlPanel);
    dlBtns->addWidget(dlStartBtn_);
    dlBtns->addWidget(dlPauseBtn_);
    dlBtns->addWidget(dlCancelBtn_);
    dlBtns->addWidget(dlStatusLabel_, 1);

    dlProgressBar_ = new QProgressBar(dlPanel);
    dlProgressBar_->setRange(0, 100);
    dlProgressBar_->setValue(0);

    dlLay->addWidget(dlUrlEdit_);
    dlLay->addWidget(dlShaEdit_);
    dlLay->addLayout(dlBtns);
    dlLay->addWidget(dlProgressBar_);
    lay->addWidget(dlPanel);

    connect(impBtn, &QPushButton::clicked, this, &MainWindow::onImportLocalImage);
    connect(verBtn, &QPushButton::clicked, this, &MainWindow::onVerifySelectedImage);
    connect(rmBtn, &QPushButton::clicked, this, &MainWindow::onRemoveSelectedImage);
    connect(dlStartBtn_, &QPushButton::clicked, this, &MainWindow::onStartDownload);
    connect(dlPauseBtn_, &QPushButton::clicked, this, &MainWindow::onPauseDownload);
    connect(dlCancelBtn_, &QPushButton::clicked, this, &MainWindow::onCancelDownload);
    return page;
}

QWidget* MainWindow::createApkStudioPage() {
    auto* page = new QWidget(this);
    auto* lay = new QVBoxLayout(page);
    lay->setContentsMargins(28, 24, 28, 20);
    lay->setSpacing(12);

    auto* hdr = new QHBoxLayout();
    hdr->addWidget(makeLabel("APK Studio", "PageTitle", page));
    hdr->addStretch(1);
    adbDeviceCombo_ = new QComboBox(page);
    adbDeviceCombo_->setMinimumWidth(200);
    auto* scanBtn = new QPushButton("Scan ADB", page);
    auto* connBtn = new QPushButton("Connect Loopback", page);
    hdr->addWidget(adbDeviceCombo_);
    hdr->addWidget(scanBtn);
    hdr->addWidget(connBtn);
    lay->addLayout(hdr);

    auto* instRow = new QHBoxLayout();
    apkPathEdit_ = new QLineEdit(page);
    apkPathEdit_->setPlaceholderText("Path to .apk file (or select multiple for split APKs)…");
    auto* browseBtn = new QPushButton("Browse APK", page);
    auto* installBtn = new QPushButton("Install APK", page);
    installBtn->setProperty("class", "Primary");
    instRow->addWidget(apkPathEdit_, 1);
    instRow->addWidget(browseBtn);
    instRow->addWidget(installBtn);
    lay->addLayout(instRow);

    auto* pkgHdr = new QHBoxLayout();
    pkgHdr->addWidget(makeLabel("Installed Packages (3rd-party)", "SectionTitle", page));
    pkgHdr->addStretch(1);
    auto* listBtn = new QPushButton("Refresh List", page);
    auto* launchBtn = new QPushButton("Launch App", page);
    auto* uninstBtn = new QPushButton("Uninstall", page);
    uninstBtn->setProperty("class", "Danger");
    pkgHdr->addWidget(listBtn);
    pkgHdr->addWidget(launchBtn);
    pkgHdr->addWidget(uninstBtn);
    lay->addLayout(pkgHdr);

    pkgTable_ = new QTableWidget(0, 1, page);
    pkgTable_->setHorizontalHeaderLabels({"Package Name"});
    pkgTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    pkgTable_->verticalHeader()->setVisible(false);
    pkgTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    pkgTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    pkgTable_->setShowGrid(false);
    lay->addWidget(pkgTable_, 1);

    apkOutput_ = new QPlainTextEdit(page);
    apkOutput_->setReadOnly(true);
    apkOutput_->setFixedHeight(96);
    apkOutput_->setPlaceholderText("Real ADB command output appears here…");
    lay->addWidget(apkOutput_);

    connect(scanBtn, &QPushButton::clicked, this, &MainWindow::onRefreshAdbDevices);
    connect(connBtn, &QPushButton::clicked, this, &MainWindow::onConnectLocalAdb);
    connect(browseBtn, &QPushButton::clicked, this, &MainWindow::onBrowseApk);
    connect(installBtn, &QPushButton::clicked, this, &MainWindow::onInstallApk);
    connect(listBtn, &QPushButton::clicked, this, &MainWindow::onRefreshPackages);
    connect(launchBtn, &QPushButton::clicked, this, &MainWindow::onLaunchSelectedPackage);
    connect(uninstBtn, &QPushButton::clicked, this, &MainWindow::onUninstallSelectedPackage);
    return page;
}

QWidget* MainWindow::createDeviceStudioPage() {
    auto* page = new QWidget(this);
    auto* root = new QHBoxLayout(page);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto* stage = new StudioBackdrop(page);
    auto* cLay = new QVBoxLayout(stage);
    cLay->setContentsMargins(20, 20, 20, 16);
    cLay->setSpacing(12);
    cLay->addStretch(1);

    phoneBezel_ = new DeviceChassis(stage);
    auto* bzLay = new QVBoxLayout(phoneBezel_);
    bzLay->setContentsMargins(12, 26, 12, 16);
    phoneScreen_ = new QFrame(phoneBezel_);
    phoneScreen_->setObjectName("PhoneScreen");
    auto* scLay = new QVBoxLayout(phoneScreen_);
    scLay->setAlignment(Qt::AlignCenter);
    scLay->setContentsMargins(20, 20, 20, 20);
    scLay->setSpacing(10);

    emuScreenBadge_ = makeLabel("STOPPED", "PillNeutral", phoneScreen_);
    emuScreenTitle_ = makeLabel("Pixel 8 Dev", "PageTitle", phoneScreen_);
    emuScreenTitle_->setAlignment(Qt::AlignCenter);
    emuScreenTitle_->setStyleSheet("font-size:17px; font-weight:600; color:#f0eeea; background:transparent;");
    emuScreenDetail_ = makeLabel("Attach an Android disk image in Image Center or Settings, then press Start.", "Muted", phoneScreen_);
    emuScreenDetail_->setAlignment(Qt::AlignCenter);
    emuScreenDetail_->setWordWrap(true);
    auto* startBtn = new QPushButton(icons::make(icons::Kind::Play, QColor("#121113"), 12), "Start Instance", phoneScreen_);
    startBtn->setProperty("class", "Primary");
    scLay->addWidget(emuScreenBadge_, 0, Qt::AlignCenter);
    scLay->addWidget(emuScreenTitle_);
    scLay->addWidget(emuScreenDetail_);
    scLay->addSpacing(6);
    scLay->addWidget(startBtn, 0, Qt::AlignCenter);
    bzLay->addWidget(phoneScreen_, 1);
    cLay->addWidget(phoneBezel_, 0, Qt::AlignCenter);
    cLay->addStretch(1);

    auto* dock = new QFrame(stage);
    dock->setObjectName("NavDock");
    dock->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    auto* dLay = new QHBoxLayout(dock);
    dLay->setContentsMargins(10, 5, 10, 5);
    dLay->setSpacing(4);
    auto addDockBtn = [&](icons::Kind k, const QString& tip) {
        auto* b = new QPushButton(icons::make(k, QColor("#c1c1c1"), 16), "", dock);
        b->setProperty("class", "Ghost");
        b->setToolTip(tip);
        b->setFixedSize(34, 30);
        return b;
    };
    auto* rotateBtn = addDockBtn(icons::Kind::Rotate, "Rotate Preview Orientation");
    auto* volDownBtn = addDockBtn(icons::Kind::VolDown, "Volume Down (via ADB)");
    auto* volUpBtn = addDockBtn(icons::Kind::VolUp, "Volume Up (via ADB)");
    auto* backBtn = addDockBtn(icons::Kind::Back, "Back (via ADB)");
    auto* homeBtn = addDockBtn(icons::Kind::Home, "Home (via ADB)");
    auto* recBtn = addDockBtn(icons::Kind::Recents, "Recents (via ADB)");
    auto* pwrBtn = addDockBtn(icons::Kind::Power, "Start / Shutdown");
    dLay->addWidget(rotateBtn);
    dLay->addWidget(volDownBtn);
    dLay->addWidget(volUpBtn);
    dLay->addSpacing(10);
    dLay->addWidget(backBtn);
    dLay->addWidget(homeBtn);
    dLay->addWidget(recBtn);
    dLay->addSpacing(10);
    dLay->addWidget(pwrBtn);
    cLay->addWidget(dock, 0, Qt::AlignCenter);

    QWidget* drawer = createToolDrawer();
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
        {0, icons::Kind::Gps,     "GPS & Location"},
        {1, icons::Kind::Battery, "Battery & Power"},
        {2, icons::Kind::Network, "Network Profile"},
        {3, icons::Kind::Camera,  "Camera"},
        {4, icons::Kind::Sensors, "Sensors"},
    };
    for (const auto& t : tools) {
        auto* btn = new QToolButton(strip);
        btn->setProperty("class", "RailBtn");
        btn->setIcon(icons::make(t.icon, QColor("#a8a6a2"), 17));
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
    connect(startBtn, &QPushButton::clicked, this, &MainWindow::onStartClicked);
    connect(pwrBtn, &QPushButton::clicked, this, [this]() {
        if (runtimeManager_.status().state == RuntimeState::Running) onStopClicked();
        else onStartClicked();
    });
    auto sendKey = [this](const char* keycode) {
        const auto serial = selectedAdbSerial();
        if (!serial.empty()) (void)adb_.runSafeCommand(serial, {"shell", "input", "keyevent", keycode});
    };
    connect(backBtn, &QPushButton::clicked, this, [sendKey]() { sendKey("4"); });
    connect(homeBtn, &QPushButton::clicked, this, [sendKey]() { sendKey("3"); });
    connect(recBtn, &QPushButton::clicked, this, [sendKey]() { sendKey("187"); });
    connect(volUpBtn, &QPushButton::clicked, this, [sendKey]() { sendKey("24"); });
    connect(volDownBtn, &QPushButton::clicked, this, [sendKey]() { sendKey("25"); });
    return page;
}

QWidget* MainWindow::createToolDrawer() {
    toolDrawer_ = new QFrame(this);
    toolDrawer_->setObjectName("ToolDrawer");
    toolDrawer_->setFixedWidth(256);
    toolDrawer_->setVisible(false);
    auto* dLay = new QVBoxLayout(toolDrawer_);
    dLay->setContentsMargins(16, 16, 16, 16);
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
    {
        auto* w = new QWidget(); w->setStyleSheet("background:transparent;");
        auto* f = new QVBoxLayout(w); f->setContentsMargins(0, 0, 0, 0); f->setSpacing(8);
        f->addWidget(makeNotice("Staged locally. Live GPS mock requires guest mock-location provider.", w));
        gpsPresetCombo_ = new QComboBox(w);
        gpsPresetCombo_->addItems({"Custom", "San Francisco", "New York", "London", "Tokyo", "Bengaluru"});
        gpsLatSpin_ = new QDoubleSpinBox(w); gpsLatSpin_->setRange(-90, 90); gpsLatSpin_->setDecimals(5); gpsLatSpin_->setValue(37.77490);
        gpsLonSpin_ = new QDoubleSpinBox(w); gpsLonSpin_->setRange(-180, 180); gpsLonSpin_->setDecimals(5); gpsLonSpin_->setValue(-122.41940);
        auto* form = new QFormLayout();
        form->addRow("Preset", gpsPresetCombo_);
        form->addRow("Lat", gpsLatSpin_);
        form->addRow("Lon", gpsLonSpin_);
        f->addLayout(form); f->addStretch();
        toolDrawerPages_->addWidget(w);
        connect(gpsPresetCombo_, &QComboBox::currentIndexChanged, this, &MainWindow::onGpsPresetChanged);
    }
    {
        auto* w = new QWidget(); w->setStyleSheet("background:transparent;");
        auto* f = new QVBoxLayout(w); f->setContentsMargins(0, 0, 0, 0); f->setSpacing(8);
        f->addWidget(makeNotice("Battery override uses ADB dumpsys when connected.", w));
        batteryValLabel_ = makeLabel("Charge: 85%", "SectionTitle", w);
        batterySlider_ = new QSlider(Qt::Horizontal, w); batterySlider_->setRange(0, 100); batterySlider_->setValue(85);
        auto* applyBat = new QPushButton("Apply via ADB", w);
        f->addWidget(batteryValLabel_); f->addWidget(batterySlider_); f->addWidget(applyBat); f->addStretch();
        toolDrawerPages_->addWidget(w);
        connect(batterySlider_, &QSlider::valueChanged, this, [this](int v) {
            batteryValLabel_->setText(QString("Charge: %1%").arg(v));
        });
        connect(applyBat, &QPushButton::clicked, this, [this]() {
            const auto serial = selectedAdbSerial();
            if (!serial.empty()) {
                (void)adb_.runSafeCommand(serial, {"shell", "dumpsys", "battery", "set", "level",
                    std::to_string(batterySlider_->value())});
            }
        });
    }
    for (const char* note : {
        "Guest traffic shaping requires tc/netem or QEMU slirp limits (planned).",
        "Host camera passthrough (v4l2/MediaFoundation) is not yet enabled.",
        "Live sensor injection requires a guest-side helper app."
    }) {
        auto* w = new QWidget(); w->setStyleSheet("background:transparent;");
        auto* f = new QVBoxLayout(w); f->setContentsMargins(0, 0, 0, 0);
        f->addWidget(makeNotice(note, w)); f->addStretch();
        toolDrawerPages_->addWidget(w);
    }
    dLay->addWidget(toolDrawerPages_, 1);
    connect(closeBtn, &QPushButton::clicked, this, [this]() {
        toolDrawer_->setVisible(false);
        for (auto* b : toolRailGroup_->buttons()) b->setChecked(false);
    });
    return toolDrawer_;
}

QWidget* MainWindow::createSnapshotsPage() {
    auto* page = new QWidget(this);
    auto* lay = new QVBoxLayout(page);
    lay->setContentsMargins(28, 24, 28, 20);
    lay->setSpacing(12);

    auto* hdr = new QHBoxLayout();
    hdr->addWidget(makeLabel("Snapshots", "PageTitle", page));
    hdr->addStretch(1);
    auto* refBtn = new QPushButton("Refresh", page);
    auto* resBtn = new QPushButton("Restore", page);
    auto* delBtn = new QPushButton("Delete", page);
    delBtn->setProperty("class", "Danger");
    hdr->addWidget(refBtn);
    hdr->addWidget(resBtn);
    hdr->addWidget(delBtn);
    lay->addLayout(hdr);

    snapDiskLabel_ = makeLabel("Active disk: —", "Mono", page);
    lay->addWidget(snapDiskLabel_);
    lay->addWidget(makeNotice("Disk-only QCOW2 snapshots capture virtual disk state only (NOT RAM). Stop the VM before snapshot operations.", page));

    auto* createRow = new QHBoxLayout();
    snapNameEdit_ = new QLineEdit(page);
    snapNameEdit_->setPlaceholderText("Snapshot name (e.g. clean-install-v1)");
    auto* createBtn = new QPushButton("Create Snapshot", page);
    createBtn->setProperty("class", "Primary");
    createRow->addWidget(snapNameEdit_, 1);
    createRow->addWidget(createBtn);
    lay->addLayout(createRow);

    snapTable_ = new QTableWidget(0, 4, page);
    snapTable_->setHorizontalHeaderLabels({"ID", "Name", "Type", "Created"});
    snapTable_->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    snapTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    snapTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    snapTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Fixed);
    snapTable_->setColumnWidth(2, 108);
    snapTable_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    snapTable_->verticalHeader()->setVisible(false);
    snapTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    snapTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    snapTable_->setShowGrid(false);
    lay->addWidget(snapTable_, 1);

    snapFeedbackLabel_ = makeLabel("", "Muted", page);
    lay->addWidget(snapFeedbackLabel_);

    connect(refBtn, &QPushButton::clicked, this, &MainWindow::onRefreshSnapshots);
    connect(createBtn, &QPushButton::clicked, this, &MainWindow::onCreateSnapshot);
    connect(resBtn, &QPushButton::clicked, this, &MainWindow::onRestoreSnapshot);
    connect(delBtn, &QPushButton::clicked, this, &MainWindow::onDeleteSnapshot);
    return page;
}

QWidget* MainWindow::createFileManagerPage() {
    auto* page = new QWidget(this);
    auto* lay = new QVBoxLayout(page);
    lay->setContentsMargins(28, 24, 28, 20);
    lay->setSpacing(12);

    auto* hdr = new QHBoxLayout();
    hdr->addWidget(makeLabel("File Manager", "PageTitle", page));
    hdr->addStretch(1);
    auto* upBtn = new QPushButton("Upload File", page);
    upBtn->setProperty("class", "Primary");
    auto* dnBtn = new QPushButton("Download", page);
    auto* mkBtn = new QPushButton("New Folder", page);
    auto* rmBtn = new QPushButton("Delete", page);
    rmBtn->setProperty("class", "Danger");
    hdr->addWidget(upBtn);
    hdr->addWidget(dnBtn);
    hdr->addWidget(mkBtn);
    hdr->addWidget(rmBtn);
    lay->addLayout(hdr);

    auto* pathRow = new QHBoxLayout();
    fmRemoteDirEdit_ = new QLineEdit("/sdcard", page);
    auto* goBtn = new QPushButton("Browse", page);
    pathRow->addWidget(fmRemoteDirEdit_, 1);
    pathRow->addWidget(goBtn);
    lay->addLayout(pathRow);

    fmTable_ = new QTableWidget(0, 4, page);
    fmTable_->setHorizontalHeaderLabels({"Name", "Type", "Size", "Permissions"});
    fmTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    fmTable_->verticalHeader()->setVisible(false);
    fmTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    fmTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    fmTable_->setShowGrid(false);
    lay->addWidget(fmTable_, 1);

    fmStatusLabel_ = makeLabel("Connect an ADB device in APK Studio to browse accessible guest paths.", "Muted", page);
    lay->addWidget(fmStatusLabel_);

    connect(goBtn, &QPushButton::clicked, this, &MainWindow::onBrowseGuestFiles);
    connect(upBtn, &QPushButton::clicked, this, &MainWindow::onUploadGuestFile);
    connect(dnBtn, &QPushButton::clicked, this, &MainWindow::onDownloadGuestFile);
    connect(mkBtn, &QPushButton::clicked, this, &MainWindow::onCreateGuestDir);
    connect(rmBtn, &QPushButton::clicked, this, &MainWindow::onDeleteGuestFile);
    return page;
}

QWidget* MainWindow::createNetworkPage() {
    auto* page = new QWidget(this);
    auto* lay = new QVBoxLayout(page);
    lay->setContentsMargins(28, 24, 28, 20);
    lay->setSpacing(14);
    lay->addWidget(makeLabel("Network Manager", "PageTitle", page));
    lay->addWidget(makeNotice("ADB and QMP management endpoints bind to loopback (127.0.0.1) only. Never exposed publicly by default.", page));
    netSummaryLabel_ = makeLabel("", "Mono", page);
    netSummaryLabel_->setWordWrap(true);
    lay->addWidget(netSummaryLabel_);
    auto* card = makeFrame("Panel", page);
    auto* cl = new QVBoxLayout(card);
    cl->setContentsMargins(16, 14, 16, 14);
    cl->setSpacing(6);
    cl->addWidget(makeLabel("Supported Modes", "SectionTitle", card));
    cl->addWidget(makeLabel("• NAT (User-mode VirtIO-net): Active default — requires zero root privileges.", "Muted", card));
    cl->addWidget(makeLabel("• Port Forwarding: Configure loopback ADB port in Settings.", "Muted", card));
    cl->addWidget(makeLabel("• Bridged / Isolated TAP: Requires OS bridge/TAP privileges (planned helper).", "Muted", card));
    lay->addWidget(card);
    lay->addStretch(1);
    return page;
}

QWidget* MainWindow::createPerformancePage() {
    auto* page = new QWidget(this);
    auto* lay = new QVBoxLayout(page);
    lay->setContentsMargins(28, 24, 28, 20);
    lay->setSpacing(16);

    auto* hdr = new QHBoxLayout();
    hdr->addWidget(makeLabel("Performance", "PageTitle", page));
    hdr->addStretch(1);
    auto* refreshBtn = new QPushButton(icons::make(icons::Kind::Refresh, QColor("#999999"), 13), "Refresh", page);
    refreshBtn->setProperty("class", "Ghost");
    hdr->addWidget(refreshBtn);
    lay->addLayout(hdr);

    auto* gaugeRow = new QHBoxLayout();
    gaugeRow->setSpacing(12);
    perfHostRamGauge_ = new RadialGauge("Host RAM", QColor("#e78a53"), page);
    perfSwapGauge_ = new RadialGauge("Host Swap", QColor("#5f8787"), page);
    perfGuestAllocGauge_ = new RadialGauge("VM RAM / Host", QColor("#fbcb97"), page);
    gaugeRow->addWidget(perfHostRamGauge_, 1);
    gaugeRow->addWidget(perfSwapGauge_, 1);
    gaugeRow->addWidget(perfGuestAllocGauge_, 1);
    lay->addLayout(gaugeRow);

    auto* grid = new QGridLayout();
    grid->setHorizontalSpacing(24);
    grid->setVerticalSpacing(14);
    auto makeMetric = [&](const QString& label, QLabel*& valOut, int r, int c) {
        auto* col = new QWidget(page);
        col->setStyleSheet("background:transparent;");
        auto* l = new QVBoxLayout(col);
        l->setContentsMargins(0, 4, 0, 8);
        l->setSpacing(4);
        l->addWidget(makeLabel(label.toUpper(), "SpecKey", col));
        valOut = makeLabel("—", "MetricValue", col);
        l->addWidget(valOut);
        l->addWidget(makeHairline(col));
        grid->addWidget(col, r, c);
    };
    makeMetric("A2Droid UI RSS", monHostRssLabel_, 0, 0);
    makeMetric("Peak RSS (VmHWM)", monHostPeakLabel_, 0, 1);
    makeMetric("Host UI CPU", monHostCpuLabel_, 0, 2);
    makeMetric("Guest RSS", monGuestRssLabel_, 1, 0);
    makeMetric("Guest CPU", monGuestCpuLabel_, 1, 1);
    makeMetric("Committed_AS", monCommitLabel_, 1, 2);
    lay->addLayout(grid);

    monGuestStateLabel_ = makeLabel("No guest running", "Muted", page);
    lay->addWidget(monGuestStateLabel_);
    lay->addStretch(1);

    connect(refreshBtn, &QPushButton::clicked, this, &MainWindow::onRefreshResources);
    return page;
}

QWidget* MainWindow::createBackupPage() {
    auto* page = new QWidget(this);
    auto* lay = new QVBoxLayout(page);
    lay->setContentsMargins(28, 24, 28, 20);
    lay->setSpacing(14);
    lay->addWidget(makeLabel("Backup Manager", "PageTitle", page));
    lay->addWidget(makeNotice("Active instances cannot be exported until stopped to guarantee consistent disk backups.", page));

    auto* btnRow = new QHBoxLayout();
    auto* expBtn = new QPushButton("Export Active Instance (.tar)", page);
    expBtn->setProperty("class", "Primary");
    auto* verBtn = new QPushButton("Verify Backup Archive", page);
    btnRow->addWidget(expBtn);
    btnRow->addWidget(verBtn);
    btnRow->addStretch(1);
    lay->addLayout(btnRow);

    backupStatusLabel_ = makeLabel("Ready.", "Muted", page);
    lay->addWidget(backupStatusLabel_);
    backupLog_ = new QPlainTextEdit(page);
    backupLog_->setReadOnly(true);
    lay->addWidget(backupLog_, 1);

    connect(expBtn, &QPushButton::clicked, this, &MainWindow::onExportBackup);
    connect(verBtn, &QPushButton::clicked, this, &MainWindow::onVerifyBackup);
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
    hdr->addWidget(setFeedbackLabel_);
    hdr->addWidget(saveBtn);
    lay->addLayout(hdr);

    auto addGroup = [&](const QString& title) {
        lay->addSpacing(12);
        lay->addWidget(makeLabel(title.toUpper(), "SpecKey", inner));
    };

    addGroup("Resource Presets");
    setPresetCombo_ = new QComboBox(inner);
    setPresetCombo_->setMinimumWidth(220);
    setPresetCombo_->addItems({"Custom", "Lightweight (1C / 1024 MiB / 4G)", "Balanced (2C / 2048 MiB / 8G)", "Performance (4C / 4096 MiB / 16G)"});
    lay->addWidget(makeSettingRow("Preset", "Quick resource allocation profile.", setPresetCombo_, inner));
    lay->addWidget(makeHairline(inner));

    addGroup("Virtualization");
    setBackendCombo_ = new QComboBox(inner);
    setBackendCombo_->setMinimumWidth(220);
    setBackendCombo_->addItem("Auto", static_cast<int>(BackendType::Auto));
    setBackendCombo_->addItem("Linux KVM (QEMU)", static_cast<int>(BackendType::LinuxKvm));
    setBackendCombo_->addItem("Linux Container (LXC)", static_cast<int>(BackendType::LinuxContainer));
    setBackendCombo_->addItem("Windows WHPX (QEMU)", static_cast<int>(BackendType::WindowsQemu));
    lay->addWidget(makeSettingRow("Backend", "Auto picks Container when ready, else KVM/WHPX.", setBackendCombo_, inner));
    lay->addWidget(makeHairline(inner));

    setGraphicsCombo_ = new QComboBox(inner);
    setGraphicsCombo_->setMinimumWidth(220);
    setGraphicsCombo_->addItem("Auto", static_cast<int>(GraphicsMode::Auto));
    setGraphicsCombo_->addItem("Vulkan", static_cast<int>(GraphicsMode::Vulkan));
    setGraphicsCombo_->addItem("OpenGL", static_cast<int>(GraphicsMode::OpenGL));
    setGraphicsCombo_->addItem("VirGL", static_cast<int>(GraphicsMode::VirGL));
    setGraphicsCombo_->addItem("Software", static_cast<int>(GraphicsMode::Software));
    lay->addWidget(makeSettingRow("Graphics", "Preferred acceleration mode.", setGraphicsCombo_, inner));
    lay->addWidget(makeHairline(inner));

    setHeadlessCheck_ = new ToggleSwitch(inner);
    lay->addWidget(makeSettingRow("Headless Mode", "Run QEMU with -display none.", setHeadlessCheck_, inner));
    lay->addWidget(makeHairline(inner));

    setSoftFallbackCheck_ = new ToggleSwitch(inner);
    lay->addWidget(makeSettingRow("Allow Software TCG", "Explicit opt-in for slow CPU emulation.", setSoftFallbackCheck_, inner));
    lay->addWidget(makeHairline(inner));

    addGroup("Resources (Overcommit Allowed)");
    setRamSpin_ = new QSpinBox(inner); setRamSpin_->setRange(512, 131072); setRamSpin_->setSingleStep(256); setRamSpin_->setSuffix(" MiB"); setRamSpin_->setMinimumWidth(140);
    lay->addWidget(makeSettingRow("Virtual RAM", "May exceed physical RAM (swap warning shown on Dashboard).", setRamSpin_, inner));
    lay->addWidget(makeHairline(inner));

    setCpuSpin_ = new QSpinBox(inner); setCpuSpin_->setRange(1, 128); setCpuSpin_->setSuffix(" vCPU"); setCpuSpin_->setMinimumWidth(140);
    lay->addWidget(makeSettingRow("Virtual CPUs", "Virtual cores allocated to active guest.", setCpuSpin_, inner));
    lay->addWidget(makeHairline(inner));

    setStorageSpin_ = new QSpinBox(inner); setStorageSpin_->setRange(2, 512); setStorageSpin_->setSuffix(" GiB"); setStorageSpin_->setMinimumWidth(140);
    lay->addWidget(makeSettingRow("Userdata Storage", "Sparse QCOW2 created on first boot only.", setStorageSpin_, inner));
    lay->addWidget(makeHairline(inner));

    auto* resWrap = new QWidget(inner); resWrap->setStyleSheet("background:transparent;");
    auto* resRow = new QHBoxLayout(resWrap); resRow->setContentsMargins(0, 0, 0, 0); resRow->setSpacing(6);
    setWidthSpin_ = new QSpinBox(resWrap); setWidthSpin_->setRange(320, 7680);
    setHeightSpin_ = new QSpinBox(resWrap); setHeightSpin_->setRange(240, 4320);
    setDpiSpin_ = new QSpinBox(resWrap); setDpiSpin_->setRange(72, 640); setDpiSpin_->setSuffix(" dpi");
    resRow->addWidget(setWidthSpin_); resRow->addWidget(makeLabel("×", "Muted", resWrap));
    resRow->addWidget(setHeightSpin_); resRow->addWidget(setDpiSpin_);
    lay->addWidget(makeSettingRow("Display", "Resolution and pixel density.", resWrap, inner));
    lay->addWidget(makeHairline(inner));

    addGroup("Connectivity & Paths");
    setAdbCheck_ = new ToggleSwitch(inner);
    lay->addWidget(makeSettingRow("ADB Forwarding", "Loopback only: 127.0.0.1:<port> → :5555.", setAdbCheck_, inner));
    lay->addWidget(makeHairline(inner));
    setAdbPortSpin_ = new QSpinBox(inner); setAdbPortSpin_->setRange(1024, 65535); setAdbPortSpin_->setMinimumWidth(120);
    lay->addWidget(makeSettingRow("ADB Port", "", setAdbPortSpin_, inner));
    lay->addWidget(makeHairline(inner));
    setRestartLimitSpin_ = new QSpinBox(inner); setRestartLimitSpin_->setRange(0, 5); setRestartLimitSpin_->setMinimumWidth(120);
    lay->addWidget(makeSettingRow("Crash Restart Limit", "", setRestartLimitSpin_, inner));
    lay->addWidget(makeHairline(inner));

    auto* imgWrap = new QWidget(inner); imgWrap->setStyleSheet("background:transparent;");
    auto* imgRow = new QHBoxLayout(imgWrap); imgRow->setContentsMargins(0, 0, 0, 0);
    setImageDirEdit_ = new QLineEdit(imgWrap); setImageDirEdit_->setMinimumWidth(200);
    auto* bImg = new QPushButton("Browse", imgWrap);
    imgRow->addWidget(setImageDirEdit_, 1); imgRow->addWidget(bImg);
    lay->addWidget(makeSettingRow("Image Directory", "", imgWrap, inner));
    lay->addWidget(makeHairline(inner));

    auto* diskWrap = new QWidget(inner); diskWrap->setStyleSheet("background:transparent;");
    auto* diskRow = new QHBoxLayout(diskWrap); diskRow->setContentsMargins(0, 0, 0, 0);
    setDiskImageEdit_ = new QLineEdit(diskWrap); setDiskImageEdit_->setMinimumWidth(200);
    auto* bDisk = new QPushButton("Browse", diskWrap);
    diskRow->addWidget(setDiskImageEdit_, 1); diskRow->addWidget(bDisk);
    lay->addWidget(makeSettingRow("Explicit Disk Image", "", diskWrap, inner));
    lay->addWidget(makeHairline(inner));

    setDataDirEdit_ = new QLineEdit(inner); setDataDirEdit_->setMinimumWidth(260);
    lay->addWidget(makeSettingRow("Data Directory", "", setDataDirEdit_, inner));
    lay->addWidget(makeHairline(inner));
    setQemuEdit_ = new QLineEdit(inner); setQemuEdit_->setMinimumWidth(260); setQemuEdit_->setPlaceholderText("Auto (PATH)");
    lay->addWidget(makeSettingRow("QEMU Binary", "", setQemuEdit_, inner));
    lay->addStretch(1);

    scroll->setWidget(inner);
    auto* outer = new QVBoxLayout(page);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->addWidget(scroll);

    connect(setPresetCombo_, &QComboBox::currentIndexChanged, this, &MainWindow::onApplyPreset);
    connect(bImg, &QPushButton::clicked, this, &MainWindow::onBrowseImageDir);
    connect(bDisk, &QPushButton::clicked, this, &MainWindow::onBrowseDiskImage);
    connect(saveBtn, &QPushButton::clicked, this, &MainWindow::onSaveSettings);
    return page;
}

QWidget* MainWindow::createDiagnosticsPage() {
    auto* page = new QWidget(this);
    auto* lay = new QVBoxLayout(page);
    lay->setContentsMargins(28, 24, 28, 20);
    lay->setSpacing(10);

    auto* hdr = new QHBoxLayout();
    hdr->addWidget(makeLabel("Diagnostics & ADB Terminal", "PageTitle", page));
    hdr->addStretch(1);
    auto* reprobeBtn = new QPushButton("Re-probe", page); reprobeBtn->setProperty("class", "Ghost");
    auto* exportBtn = new QPushButton("Export", page); exportBtn->setProperty("class", "Ghost");
    auto* clearBtn = new QPushButton("Clear Logs", page); clearBtn->setProperty("class", "Ghost");
    hdr->addWidget(reprobeBtn); hdr->addWidget(exportBtn); hdr->addWidget(clearBtn);
    lay->addLayout(hdr);

    diagTable_ = new QTableWidget(0, 3, page);
    diagTable_->setHorizontalHeaderLabels({"Capability", "Status", "Details"});
    diagTable_->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    diagTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    diagTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Fixed);
    diagTable_->setColumnWidth(1, 108);
    diagTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    diagTable_->verticalHeader()->setVisible(false);
    diagTable_->verticalHeader()->setDefaultSectionSize(38);
    diagTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    diagTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    diagTable_->setShowGrid(false);
    lay->addWidget(diagTable_, 1);

    // Built-in Safe ADB Terminal (argv split, zero shell concatenation)
    auto* termRow = new QHBoxLayout();
    adbTermEdit_ = new QLineEdit(page);
    adbTermEdit_->setPlaceholderText("Safe ADB args (e.g. devices -l  or  shell getprop ro.build.version.release)");
    auto* runBtn = new QPushButton("Run ADB", page);
    auto* logcatBtn = new QPushButton("Dump Logcat", page);
    termRow->addWidget(adbTermEdit_, 1);
    termRow->addWidget(runBtn);
    termRow->addWidget(logcatBtn);
    lay->addLayout(termRow);

    adbTermOut_ = new QPlainTextEdit(page);
    adbTermOut_->setReadOnly(true);
    adbTermOut_->setFixedHeight(86);
    adbTermOut_->setPlaceholderText("ADB terminal output…");
    lay->addWidget(adbTermOut_);

    auto* logHdr = new QHBoxLayout();
    logHdr->addWidget(makeLabel("Runtime Logs", "SectionTitle", page));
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
    diagLogView_->setFixedHeight(110);
    lay->addWidget(diagLogView_);

    connect(reprobeBtn, &QPushButton::clicked, this, &MainWindow::onRefreshCapabilities);
    connect(exportBtn, &QPushButton::clicked, this, &MainWindow::onExportDiagnostics);
    connect(clearBtn, &QPushButton::clicked, this, &MainWindow::onClearLogs);
    connect(runBtn, &QPushButton::clicked, this, &MainWindow::onRunAdbTerminal);
    connect(logcatBtn, &QPushButton::clicked, this, &MainWindow::onFetchLogcat);
    connect(diagLevelFilter_, &QComboBox::currentIndexChanged, this, &MainWindow::onLogFilterChanged);
    connect(diagTextFilter_, &QLineEdit::textChanged, this, &MainWindow::onLogFilterChanged);
    return page;
}

void MainWindow::refreshDashboard() {
    if (dashTotalVal_ == nullptr) return;
    const auto st = runtimeManager_.status();
    const int running = (st.state == RuntimeState::Running) ? 1 : 0;
    dashTotalVal_->setText(QString::number(devices_.size()));
    dashRunningVal_->setText(QString::number(running));
    dashStoppedVal_->setText(QString::number(std::max<int>(0, static_cast<int>(devices_.size()) - running)));
    dashImagesVal_->setText(QString::number(images_.size()));

    const auto oc = InstanceOps::assessOvercommit(devices_, caps_);
    const double hostUsedPct = caps_.totalRamMiB > 0
        ? (static_cast<double>(caps_.totalRamMiB - caps_.availableRamMiB) * 100.0 / static_cast<double>(caps_.totalRamMiB))
        : 0.0;
    const double allocRamPct = caps_.totalRamMiB > 0
        ? (static_cast<double>(oc.totalConfiguredRamMiB) * 100.0 / static_cast<double>(caps_.totalRamMiB))
        : 0.0;
    const double allocCpuPct = caps_.logicalCores > 0
        ? (static_cast<double>(oc.totalConfiguredVcpus) * 100.0 / static_cast<double>(caps_.logicalCores))
        : 0.0;

    dashRamGauge_->setValue(hostUsedPct,
        QString("%1 / %2 MiB").arg(caps_.totalRamMiB - caps_.availableRamMiB).arg(caps_.totalRamMiB));
    dashAllocRamGauge_->setValue(std::min(100.0, allocRamPct),
        QString("%1 / %2 MiB").arg(oc.totalConfiguredRamMiB).arg(caps_.totalRamMiB));
    dashAllocCpuGauge_->setValue(std::min(100.0, allocCpuPct),
        QString("%1 / %2 vCPU").arg(oc.totalConfiguredVcpus).arg(caps_.logicalCores));

    if (!oc.warning.empty()) {
        dashOvercommitBanner_->setText(QString::fromStdString(oc.warning));
        dashOvercommitBanner_->setVisible(true);
    } else {
        dashOvercommitBanner_->setVisible(false);
    }
}

void MainWindow::rebuildDeviceTable() {
    if (devListLayout_ == nullptr) return;
    while (QLayoutItem* child = devListLayout_->takeAt(0)) {
        if (QWidget* w = child->widget()) w->deleteLater();
        delete child;
    }

    const QString filter = devSearchEdit_ ? devSearchEdit_->text().trimmed().toLower() : QString();
    const auto rtStatus = runtimeManager_.status();

    for (const auto& d : devices_) {
        const QString nameQ = QString::fromStdString(d.name);
        const QString tplQ = QString::fromStdString(d.templateName);
        if (!filter.isEmpty() && !nameQ.toLower().contains(filter) && !tplQ.toLower().contains(filter)) continue;

        const bool isActive = (d.id == activeDeviceId_);
        const bool isRunning = (isActive && rtStatus.state == RuntimeState::Running);
        const bool isError = (isActive && rtStatus.state == RuntimeState::Error);
        const bool isTablet = d.runtime.width > d.runtime.height;
        const BackendType resolved = runtimeManager_.resolveBackend(d.runtime.backend);

        // 21st.dev Server Card layout (thumbnail + header/status + 3-col specs + threshold meter)
        auto* card = new DeviceRowFrame(isActive, devListContainer_);
        auto* vLay = new QVBoxLayout(card);
        vLay->setContentsMargins(14, 12, 14, 12);
        vLay->setSpacing(10);

        auto* topRow = new QHBoxLayout();
        topRow->setSpacing(12);
        topRow->addWidget(new DeviceThumbnail(isTablet, isActive, isRunning, card), 0, Qt::AlignVCenter);

        auto* titleCol = new QVBoxLayout();
        titleCol->setSpacing(2);
        auto* nameRow = new QHBoxLayout();
        nameRow->setSpacing(8);
        nameRow->addWidget(makeLabel(nameQ, "DeviceName", card));
        nameRow->addWidget(makeLabel(isRunning ? "Online" : (isError ? "Error" : "Offline"),
            isRunning ? "PillOk" : (isError ? "PillErr" : "PillNeutral"), card));
        nameRow->addStretch(1);
        titleCol->addLayout(nameRow);
        titleCol->addWidget(makeLabel(QString("%1  ·  %2  ·  %3")
            .arg(tplQ, QString::fromStdString(d.androidVersion), backendShortLabel(resolved)), "DeviceMeta", card));
        topRow->addLayout(titleCol, 1);

        auto* openBtn = new QPushButton(isActive ? "Studio" : "Select", card);
        openBtn->setProperty("class", isActive ? "Primary" : "");
        openBtn->setFixedSize(78, 28);
        topRow->addWidget(openBtn, 0, Qt::AlignVCenter);
        vLay->addLayout(topRow);

        // 3-column Server Card spec grid
        auto* specs = new QGridLayout();
        specs->setSpacing(8);
        auto addSpec = [&](const QString& key, const QString& val, int col) {
            auto* sc = new QVBoxLayout();
            sc->setSpacing(1);
            sc->addWidget(makeLabel(key, "SpecKey", card));
            sc->addWidget(makeLabel(val, "SpecVal", card));
            specs->addLayout(sc, 0, col);
        };
        addSpec("CPU", QString("%1 vCPU").arg(d.runtime.cpuCores), 0);
        addSpec("MEMORY", QString("%1 MiB").arg(d.runtime.ramMiB), 1);
        addSpec("STORAGE", QString("%1 GiB").arg(d.runtime.storageGiB), 2);
        vLay->addLayout(specs);

        // Threshold-tinted usage meter showing VM RAM share of host RAM
        const double ramShare = caps_.totalRamMiB > 0
            ? (static_cast<double>(d.runtime.ramMiB) * 100.0 / static_cast<double>(caps_.totalRamMiB))
            : 0.0;
        vLay->addWidget(new UsageMeter("Configured RAM share of host", ramShare, card));

        const std::string devId = d.id;
        connect(card, &DeviceRowFrame::clicked, this, [this, devId]() {
            if (devId != activeDeviceId_) {
                selectDeviceById(devId);
                rebuildDeviceTable();
            }
        });
        connect(openBtn, &QPushButton::clicked, this, [this, devId, isActive]() {
            selectDeviceById(devId);
            rebuildDeviceTable();
            if (isActive) navList_->setCurrentRow(kPageDeviceStudio);
        });
        devListLayout_->addWidget(card);
    }

    devListLayout_->addStretch(1);
    const bool hasSel = activeDevice() != nullptr;
    devCloneBtn_->setEnabled(hasSel);
    devLinkedCloneBtn_->setEnabled(hasSel);
    devDeleteBtn_->setEnabled(hasSel && devices_.size() > 1);
    if (const auto* dev = activeDevice()) {
        topDevicePill_->setText(QString::fromStdString(dev->name));
        devSummaryLabel_->setText(QString("%1 instance(s) · Active: %2").arg(devices_.size()).arg(QString::fromStdString(dev->name)));
    }
}

void MainWindow::rebuildImageTable() {
    if (imgTable_ == nullptr) return;
    imgTable_->setRowCount(static_cast<int>(images_.size()));
    for (int i = 0; i < static_cast<int>(images_.size()); ++i) {
        const auto& e = images_[static_cast<std::size_t>(i)];
        imgTable_->setItem(i, 0, new QTableWidgetItem(QString::fromStdString(e.name)));
        imgTable_->setItem(i, 1, new QTableWidgetItem(toString(e.format)));
        imgTable_->setItem(i, 2, new QTableWidgetItem(formatBytes(e.fileSizeBytes)));
        const QString sha = e.sha256.empty() ? "Unverified"
            : (QString::fromStdString(e.sha256.substr(0, std::min<std::size_t>(16, e.sha256.size()))) + "…");
        imgTable_->setItem(i, 3, new QTableWidgetItem(sha));
        imgTable_->setItem(i, 4, new QTableWidgetItem(QString::fromStdString(e.notes)));
    }
    const std::uint64_t total = ImageManager::totalDiskUsageBytes(images_);
    imgSummaryLabel_->setText(QString("%1 local image(s) · Total size: %2 · Reference catalog includes Android-x86, Bliss OS, and LineageOS (user-supplied URLs).")
        .arg(images_.size()).arg(formatBytes(total)));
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
    onRefreshSnapshots();
    refreshDashboard();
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
    if (netSummaryLabel_ != nullptr) {
        netSummaryLabel_->setText(QString("Active mode: NAT (VirtIO-net)\nADB Loopback Forward: %1")
            .arg(config_.enableAdb ? ("127.0.0.1:" + QString::number(config_.adbPort) + " → guest :5555") : "Disabled"));
    }
}

void MainWindow::updateBezelPreview() {
    if (phoneBezel_ == nullptr) return;
    const auto* dev = activeDevice();
    const double baseW = static_cast<double>(config_.width > 0 ? config_.width : 1080);
    const double baseH = static_cast<double>(config_.height > 0 ? config_.height : 2400);
    const double w = landscape_ ? std::max(baseW, baseH) : std::min(baseW, baseH);
    const double h = landscape_ ? std::min(baseW, baseH) : std::max(baseW, baseH);
    const double aspect = w / h;
    int boxH = landscape_ ? 310 : 470;
    int boxW = static_cast<int>(boxH * aspect);
    if (boxW > 540) { boxW = 540; boxH = static_cast<int>(boxW / aspect); }
    if (boxW < 236) boxW = 236;
    phoneBezel_->setLandscape(landscape_);
    phoneBezel_->setFixedSize(boxW + 24, boxH + 42);
    emuScreenTitle_->setText(dev ? QString::fromStdString(dev->name) : "No Device");
}

void MainWindow::updateCapabilityViews() {
    const BackendType resolved = runtimeManager_.resolveBackend(config_.backend);
    setPill(topBackendPill_, backendShortLabel(resolved),
            resolved == BackendType::LinuxKvm || caps_.containerReady || caps_.vmReady ? "PillInfo" : "PillWarn");
    sidebarHostSummary_->setText(QString("%1C · %2M free\nKVM %3 · Binder %4")
        .arg(caps_.logicalCores).arg(caps_.availableRamMiB)
        .arg(caps_.hasKvm ? "on" : "off")
        .arg((caps_.hasBinderDevices || caps_.hasBinderFsMounted) ? "on"
             : (caps_.hasBinderFsSupport ? "unmounted" : "off")));

    diagTable_->setRowCount(static_cast<int>(caps_.checks.size()));
    for (int i = 0; i < static_cast<int>(caps_.checks.size()); ++i) {
        const auto& item = caps_.checks[static_cast<std::size_t>(i)];
        diagTable_->setItem(i, 0, new QTableWidgetItem(QString::fromStdString(item.name)));
        diagTable_->setCellWidget(i, 1, makePillCell(toString(item.status), pillClassForStatus(item.status), diagTable_));
        diagTable_->setItem(i, 2, new QTableWidgetItem(QString::fromStdString(item.detail)));
    }
}

void MainWindow::updateCommandPreview() {}

void MainWindow::updateRuntimeStatusView(const RuntimeStatus& status) {
    const QString stateStr = QString::fromLatin1(toString(status.state));
    sidebarStateLabel_->setText(stateStr);
    topStateDot_->setStateColor(dotColorForState(status.state), status.state == RuntimeState::Running);
    topStatePill_->setText(stateStr);
    const char* pill = (status.state == RuntimeState::Running) ? "PillOk"
        : (status.state == RuntimeState::Error ? "PillErr" : "PillNeutral");
    setPill(emuScreenBadge_, stateStr.toUpper(), pill);
    emuScreenDetail_->setText(QString::fromStdString(status.statusMessage));

    const bool running = (status.state == RuntimeState::Running);
    topStartBtn_->setEnabled(!running);
    topStopBtn_->setEnabled(running);
    topRestartBtn_->setEnabled(running);
    rebuildDeviceTable();
    refreshDashboard();
}

void MainWindow::updateMonitorTimerState() {
    if (monitorTimer_ == nullptr) return;
    const bool poll = isVisible() && pages_->currentIndex() == kPagePerformance;
    if (poll) {
        onRefreshResources();
        if (!monitorTimer_->isActive()) monitorTimer_->start();
    } else if (monitorTimer_->isActive()) {
        monitorTimer_->stop();
    }
}

void MainWindow::appendLogEntry(const LogEntry& entry) {
    if (diagLogView_ == nullptr) return;
    const int minIdx = diagLevelFilter_ ? diagLevelFilter_->currentIndex() : 0;
    if (minIdx > 0 && static_cast<int>(entry.level) < minIdx) return;
    const QString line = QString("%1 [%2] [%3] %4")
        .arg(QString::fromStdString(entry.timestamp))
        .arg(toString(entry.level))
        .arg(QString::fromStdString(entry.component))
        .arg(QString::fromStdString(entry.message));
    const QString f = diagTextFilter_ ? diagTextFilter_->text().trimmed() : QString();
    if (!f.isEmpty() && !line.contains(f, Qt::CaseInsensitive)) return;
    diagLogView_->appendPlainText(line);
}

void MainWindow::rebuildLogView() {
    if (diagLogView_ == nullptr) return;
    diagLogView_->clear();
    for (const auto& entry : Logger::instance().recentEntries()) appendLogEntry(entry);
}

void MainWindow::onNavigationChanged(int row) {
    pages_->setCurrentIndex(row);
    updateMonitorTimerState();
    if (row == kPageDashboard) refreshDashboard();
    if (row == kPageSnapshots) onRefreshSnapshots();
    if (row == kPageApkStudio) onRefreshAdbDevices();
}

void MainWindow::onStartClicked() {
    auto res = runtimeManager_.start(config_);
    if (!res) emuScreenDetail_->setText(QString::fromStdString(res.error().message));
    updateCapabilityViews();
}

void MainWindow::onStopClicked() { (void)runtimeManager_.stop(); }
void MainWindow::onRestartClicked() { (void)runtimeManager_.restart(config_); }

void MainWindow::onRefreshCapabilities() {
    caps_ = CapabilityDetector::detect();
    runtimeManager_.setCapabilities(caps_);
    updateCapabilityViews();
    refreshDashboard();
}

void MainWindow::onRefreshResources() {
    const std::int64_t gPid = runtimeManager_.guestPid();
    const ResourceSnapshot s = monitor_.sample(gPid);
    monHostRssLabel_->setText(formatMiB(s.hostProcessRssKiB));
    monHostPeakLabel_->setText(formatMiB(s.hostProcessPeakRssKiB));
    monHostCpuLabel_->setText(QString::number(s.hostProcessCpuPercent, 'f', 2) + "%");
    monGuestRssLabel_->setText(s.guestRunning ? formatMiB(s.guestRssKiB) : "0.0 MiB");
    monGuestCpuLabel_->setText(s.guestRunning ? QString::number(s.guestCpuPercent, 'f', 2) + "%" : "—");
    monCommitLabel_->setText(formatMiB(s.systemCommittedAsKiB));
    monGuestStateLabel_->setText(s.guestRunning ? QString("Guest PID %1 active").arg(gPid) : "No guest running");

    const std::uint64_t ramUsed = s.systemTotalRamKiB > s.systemAvailableRamKiB
        ? (s.systemTotalRamKiB - s.systemAvailableRamKiB) : 0;
    const double ramPct = s.systemTotalRamKiB > 0
        ? (static_cast<double>(ramUsed) * 100.0 / static_cast<double>(s.systemTotalRamKiB)) : 0.0;
    perfHostRamGauge_->setValue(ramPct, formatMiB(ramUsed) + " / " + formatMiB(s.systemTotalRamKiB));

    const std::uint64_t swapUsed = s.systemSwapTotalKiB > s.systemSwapFreeKiB
        ? (s.systemSwapTotalKiB - s.systemSwapFreeKiB) : 0;
    const double swapPct = s.systemSwapTotalKiB > 0
        ? (static_cast<double>(swapUsed) * 100.0 / static_cast<double>(s.systemSwapTotalKiB)) : 0.0;
    perfSwapGauge_->setValue(swapPct, formatMiB(swapUsed) + " / " + formatMiB(s.systemSwapTotalKiB));

    const auto oc = InstanceOps::assessOvercommit(devices_, caps_);
    const double allocPct = caps_.totalRamMiB > 0
        ? (static_cast<double>(oc.totalConfiguredRamMiB) * 100.0 / static_cast<double>(caps_.totalRamMiB)) : 0.0;
    perfGuestAllocGauge_->setValue(std::min(100.0, allocPct),
        QString("%1 / %2 MiB").arg(oc.totalConfiguredRamMiB).arg(caps_.totalRamMiB));
}

void MainWindow::onApplyPreset(int idx) {
    if (idx == 1) { setCpuSpin_->setValue(1); setRamSpin_->setValue(1024); setStorageSpin_->setValue(4); }
    else if (idx == 2) { setCpuSpin_->setValue(2); setRamSpin_->setValue(2048); setStorageSpin_->setValue(8); }
    else if (idx == 3) { setCpuSpin_->setValue(4); setRamSpin_->setValue(4096); setStorageSpin_->setValue(16); }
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

    auto saved = ConfigStore::save(paths_.configFile, next);
    if (!saved) {
        setFeedbackLabel_->setText("Error: " + QString::fromStdString(saved.error().message));
        return;
    }
    config_ = std::move(next);
    if (auto* dev = activeDevice()) { dev->runtime = config_; saveDevices(); }
    setFeedbackLabel_->setText("Saved");
    rebuildDeviceTable();
    applyActiveConfigToUi();
    updateBezelPreview();
    updateCapabilityViews();
    refreshDashboard();
}

void MainWindow::onBrowseImageDir() {
    const QString d = QFileDialog::getExistingDirectory(this, "Image Directory", setImageDirEdit_->text());
    if (!d.isEmpty()) setImageDirEdit_->setText(d);
}
void MainWindow::onBrowseDiskImage() {
    const QString f = QFileDialog::getOpenFileName(this, "Disk Image", setDiskImageEdit_->text(), "Images (*.qcow2 *.img *.raw *.iso);;All (*)");
    if (!f.isEmpty()) setDiskImageEdit_->setText(f);
}
void MainWindow::onClearLogs() { Logger::instance().clear(); diagLogView_->clear(); }
void MainWindow::onExportDiagnostics() {
    const QString target = QFileDialog::getSaveFileName(this, "Export Diagnostics", "a2droid-diagnostics.txt", "Text (*.txt)");
    if (target.isEmpty()) return;
    std::ofstream out(target.toStdString(), std::ios::out | std::ios::trunc);
    if (out.is_open()) out << CapabilityDetector::formatReport(caps_) << "\nPreflight:\n" << runtimeManager_.runPreflight(config_).summary << "\n";
}

void MainWindow::onDeviceFilterChanged(const QString&) { rebuildDeviceTable(); }
void MainWindow::onToggleNewDevicePanel() { newDevPanel_->setVisible(!newDevPanel_->isVisible()); }

void MainWindow::onCreateDeviceFromTemplate() {
    const auto templates = DeviceStore::builtinTemplates();
    const int idx = std::clamp(newDevTemplateCombo_->currentIndex(), 0, static_cast<int>(templates.size()) - 1);
    QString name = newDevNameEdit_->text().trimmed();
    if (name.isEmpty()) name = QString::fromStdString(templates[static_cast<std::size_t>(idx)].name) + " " + QString::number(devices_.size() + 1);
    DeviceProfile created = DeviceStore::createFromTemplate(templates[static_cast<std::size_t>(idx)], name.toStdString(), paths_.dataDir);
    created.runtime.ramMiB = static_cast<std::uint32_t>(newDevRamSpin_->value());
    created.runtime.cpuCores = static_cast<std::uint32_t>(newDevCpuSpin_->value());
    created.runtime.storageGiB = static_cast<std::uint32_t>(newDevStorageSpin_->value());
    devices_.push_back(created);
    saveDevices();
    newDevNameEdit_->clear();
    newDevPanel_->setVisible(false);
    selectDeviceById(created.id);
    rebuildDeviceTable();
}

void MainWindow::onFullCloneDevice() {
    const auto* src = activeDevice();
    if (!src) return;
    const bool running = (runtimeManager_.status().state == RuntimeState::Running);
    auto res = InstanceOps::fullClone(*src, src->name + " Clone", paths_.dataDir, running);
    if (!res) { QMessageBox::warning(this, "Full Clone Blocked", QString::fromStdString(res.error().message)); return; }
    devices_.push_back(res.value());
    saveDevices();
    selectDeviceById(res.value().id);
    rebuildDeviceTable();
}

void MainWindow::onLinkedCloneDevice() {
    const auto* src = activeDevice();
    if (!src) return;
    const bool running = (runtimeManager_.status().state == RuntimeState::Running);
    auto res = InstanceOps::linkedClone(*src, src->name + " Linked", paths_.dataDir, running);
    if (!res) { QMessageBox::warning(this, "Linked Clone Blocked", QString::fromStdString(res.error().message)); return; }
    devices_.push_back(res.value());
    saveDevices();
    selectDeviceById(res.value().id);
    rebuildDeviceTable();
}

void MainWindow::onDeleteSelectedDevice() {
    if (devices_.size() <= 1) return;
    if (runtimeManager_.status().state == RuntimeState::Running) {
        QMessageBox::warning(this, "Instance Running", "Stop the running instance before deleting it.");
        return;
    }
    const auto reply = QMessageBox::question(this, "Delete Instance Profile",
        "Remove this instance profile from A2Droid? Existing disk data is preserved on disk.");
    if (reply != QMessageBox::Yes) return;
    const std::string removeId = activeDeviceId_;
    devices_.erase(std::remove_if(devices_.begin(), devices_.end(), [&](const DeviceProfile& d) {
        return d.id == removeId;
    }), devices_.end());
    saveDevices();
    selectDeviceById(devices_.front().id);
    rebuildDeviceTable();
}

void MainWindow::onImportLocalImage() {
    const QString file = QFileDialog::getOpenFileName(this, "Import Android Image", {}, "Images (*.iso *.qcow2 *.raw *.img);;All (*)");
    if (file.isEmpty()) return;
    auto info = ImageManager::inspectFile(file.toStdString());
    if (!info) { QMessageBox::warning(this, "Import Failed", QString::fromStdString(info.error().message)); return; }
    images_.push_back(std::move(info.value()));
    saveImages();
    rebuildImageTable();
    refreshDashboard();
}

void MainWindow::onVerifySelectedImage() {
    const int row = imgTable_->currentRow();
    if (row < 0 || static_cast<std::size_t>(row) >= images_.size()) return;
    auto res = ImageManager::verifyChecksum(images_[static_cast<std::size_t>(row)]);
    if (!res) { QMessageBox::warning(this, "Verify Failed", QString::fromStdString(res.error().message)); return; }
    saveImages();
    rebuildImageTable();
}

void MainWindow::onRemoveSelectedImage() {
    const int row = imgTable_->currentRow();
    if (row < 0 || static_cast<std::size_t>(row) >= images_.size()) return;
    images_.erase(images_.begin() + row);
    saveImages();
    rebuildImageTable();
    refreshDashboard();
}

void MainWindow::onStartDownload() {
    const QString url = dlUrlEdit_->text().trimmed();
    if (url.isEmpty()) return;
    const QString fileName = QFileInfo(QUrl(url).path()).fileName().isEmpty()
        ? "android-image.iso" : QFileInfo(QUrl(url).path()).fileName();
    const QString dest = QString::fromStdString(paths_.dataDir) + "/images/" + fileName;
    if (downloader_.startDownload(url, dest, dlShaEdit_->text())) {
        dlStartBtn_->setEnabled(false);
        dlPauseBtn_->setEnabled(true);
        dlCancelBtn_->setEnabled(true);
    }
}
void MainWindow::onPauseDownload() { downloader_.pause(); }
void MainWindow::onCancelDownload() { downloader_.cancel(); }

void MainWindow::onRefreshSnapshots() {
    const std::string ud = activeUserdataPath();
    snapDiskLabel_->setText("Active disk: " + QString::fromStdString(ud.empty() ? "—" : ud));
    snapTable_->setRowCount(0);
    auto res = SnapshotManager::list(ud);
    if (!res) { snapFeedbackLabel_->setText(QString::fromStdString(res.error().message)); return; }
    snapTable_->setRowCount(static_cast<int>(res.value().size()));
    for (int i = 0; i < static_cast<int>(res.value().size()); ++i) {
        const auto& s = res.value()[static_cast<std::size_t>(i)];
        snapTable_->setItem(i, 0, new QTableWidgetItem(QString::fromStdString(s.id)));
        snapTable_->setItem(i, 1, new QTableWidgetItem(QString::fromStdString(s.name)));
        snapTable_->setCellWidget(i, 2, makePillCell(toString(s.kind), s.kind == SnapshotKind::DiskOnly ? "PillNeutral" : "PillOk", snapTable_));
        snapTable_->setItem(i, 3, new QTableWidgetItem(QString::fromStdString(s.createdAt)));
    }
    snapFeedbackLabel_->setText(QString("%1 snapshot(s) found.").arg(res.value().size()));
}

void MainWindow::onCreateSnapshot() {
    const bool running = (runtimeManager_.status().state == RuntimeState::Running);
    auto res = SnapshotManager::create(activeUserdataPath(), snapNameEdit_->text().trimmed().toStdString(), {}, running);
    snapFeedbackLabel_->setText(res ? "Disk-only snapshot created." : QString::fromStdString(res.error().message));
    if (res) { snapNameEdit_->clear(); onRefreshSnapshots(); }
}

void MainWindow::onRestoreSnapshot() {
    const int row = snapTable_->currentRow();
    if (row < 0) return;
    const QString name = snapTable_->item(row, 1)->text();
    const bool running = (runtimeManager_.status().state == RuntimeState::Running);
    auto res = SnapshotManager::restore(activeUserdataPath(), name.toStdString(), running);
    snapFeedbackLabel_->setText(res ? ("Restored " + name) : QString::fromStdString(res.error().message));
}

void MainWindow::onDeleteSnapshot() {
    const int row = snapTable_->currentRow();
    if (row < 0) return;
    const QString name = snapTable_->item(row, 1)->text();
    const bool running = (runtimeManager_.status().state == RuntimeState::Running);
    auto res = SnapshotManager::remove(activeUserdataPath(), name.toStdString(), running);
    snapFeedbackLabel_->setText(res ? ("Deleted " + name) : QString::fromStdString(res.error().message));
    if (res) onRefreshSnapshots();
}

void MainWindow::onRefreshAdbDevices() {
    adbDeviceCombo_->clear();
    auto res = adb_.devices();
    if (!res) { apkOutput_->setPlainText(QString::fromStdString(res.error().message)); return; }
    for (const auto& d : res.value()) {
        adbDeviceCombo_->addItem(QString("%1 (%2)").arg(QString::fromStdString(d.serial), QString::fromStdString(d.state)),
                                 QString::fromStdString(d.serial));
    }
    if (res.value().empty()) apkOutput_->setPlainText("No ADB devices connected.");
}

void MainWindow::onConnectLocalAdb() {
    auto res = adb_.connectLocal(config_.adbPort);
    apkOutput_->setPlainText(QString::fromStdString(res ? res.value() : res.error().message));
    onRefreshAdbDevices();
}

void MainWindow::onInstallApk() {
    const auto serial = selectedAdbSerial();
    const QString path = apkPathEdit_->text().trimmed();
    if (path.isEmpty()) return;
    auto res = adb_.installApk(serial, path.toStdString());
    apkOutput_->setPlainText(QString::fromStdString(res ? res.value() : res.error().message));
    if (res) onRefreshPackages();
}

void MainWindow::onRefreshPackages() {
    pkgTable_->setRowCount(0);
    auto res = adb_.listPackages(selectedAdbSerial(), true);
    if (!res) { apkOutput_->setPlainText(QString::fromStdString(res.error().message)); return; }
    pkgTable_->setRowCount(static_cast<int>(res.value().size()));
    for (int i = 0; i < static_cast<int>(res.value().size()); ++i) {
        pkgTable_->setItem(i, 0, new QTableWidgetItem(QString::fromStdString(res.value()[static_cast<std::size_t>(i)])));
    }
}

void MainWindow::onLaunchSelectedPackage() {
    const int row = pkgTable_->currentRow();
    if (row < 0) return;
    auto res = adb_.launchPackage(selectedAdbSerial(), pkgTable_->item(row, 0)->text().toStdString());
    apkOutput_->setPlainText(QString::fromStdString(res ? res.value() : res.error().message));
}

void MainWindow::onUninstallSelectedPackage() {
    const int row = pkgTable_->currentRow();
    if (row < 0) return;
    const QString pkg = pkgTable_->item(row, 0)->text();
    if (QMessageBox::question(this, "Uninstall Package", "Uninstall " + pkg + "?") != QMessageBox::Yes) return;
    auto res = adb_.uninstallPackage(selectedAdbSerial(), pkg.toStdString());
    apkOutput_->setPlainText(QString::fromStdString(res ? res.value() : res.error().message));
    if (res) onRefreshPackages();
}

void MainWindow::onBrowseGuestFiles() {
    fmTable_->setRowCount(0);
    auto res = adb_.listFiles(selectedAdbSerial(), fmRemoteDirEdit_->text().trimmed().toStdString());
    if (!res) { fmStatusLabel_->setText(QString::fromStdString(res.error().message)); return; }
    fmTable_->setRowCount(static_cast<int>(res.value().size()));
    for (int i = 0; i < static_cast<int>(res.value().size()); ++i) {
        const auto& e = res.value()[static_cast<std::size_t>(i)];
        fmTable_->setItem(i, 0, new QTableWidgetItem(QString::fromStdString(e.name)));
        fmTable_->setItem(i, 1, new QTableWidgetItem(e.isDirectory ? "Folder" : "File"));
        fmTable_->setItem(i, 2, new QTableWidgetItem(formatBytes(e.sizeBytes)));
        fmTable_->setItem(i, 3, new QTableWidgetItem(QString::fromStdString(e.permissions)));
    }
    fmStatusLabel_->setText(QString("%1 item(s)").arg(res.value().size()));
}

void MainWindow::onUploadGuestFile() {
    const QString local = QFileDialog::getOpenFileName(this, "Upload File to Android");
    if (local.isEmpty()) return;
    const QString remote = fmRemoteDirEdit_->text().trimmed() + "/" + QFileInfo(local).fileName();
    auto res = adb_.pushFile(selectedAdbSerial(), local.toStdString(), remote.toStdString());
    fmStatusLabel_->setText(QString::fromStdString(res ? res.value() : res.error().message));
    if (res) onBrowseGuestFiles();
}

void MainWindow::onDownloadGuestFile() {
    const int row = fmTable_->currentRow();
    if (row < 0) return;
    const QString name = fmTable_->item(row, 0)->text();
    const QString local = QFileDialog::getSaveFileName(this, "Download File", name);
    if (local.isEmpty()) return;
    const QString remote = fmRemoteDirEdit_->text().trimmed() + "/" + name;
    auto res = adb_.pullFile(selectedAdbSerial(), remote.toStdString(), local.toStdString());
    fmStatusLabel_->setText(QString::fromStdString(res ? res.value() : res.error().message));
}

void MainWindow::onCreateGuestDir() {
    const QString name = QInputDialog::getText(this, "New Folder", "Folder name:");
    if (name.trimmed().isEmpty()) return;
    const QString remote = fmRemoteDirEdit_->text().trimmed() + "/" + name.trimmed();
    auto res = adb_.makeDir(selectedAdbSerial(), remote.toStdString());
    fmStatusLabel_->setText(QString::fromStdString(res ? "Created." : res.error().message));
    if (res) onBrowseGuestFiles();
}

void MainWindow::onDeleteGuestFile() {
    const int row = fmTable_->currentRow();
    if (row < 0) return;
    const QString name = fmTable_->item(row, 0)->text();
    if (QMessageBox::question(this, "Delete Guest File", "Delete " + name + "?") != QMessageBox::Yes) return;
    const QString remote = fmRemoteDirEdit_->text().trimmed() + "/" + name;
    auto res = adb_.removeFile(selectedAdbSerial(), remote.toStdString());
    fmStatusLabel_->setText(QString::fromStdString(res ? "Deleted." : res.error().message));
    if (res) onBrowseGuestFiles();
}

void MainWindow::onRunAdbTerminal() {
    const auto argv = splitArgv(adbTermEdit_->text().trimmed());
    auto res = adb_.runSafeCommand(selectedAdbSerial(), argv);
    adbTermOut_->setPlainText(QString::fromStdString(res ? res.value() : res.error().message));
}

void MainWindow::onFetchLogcat() {
    auto res = adb_.logcatDump(selectedAdbSerial(), 200);
    adbTermOut_->setPlainText(QString::fromStdString(res ? res.value() : res.error().message));
}

void MainWindow::onExportBackup() {
    const auto* dev = activeDevice();
    if (!dev) return;
    const QString target = QFileDialog::getSaveFileName(this, "Export Instance Backup",
        QString::fromStdString(dev->id) + ".tar", "Archive (*.tar)");
    if (target.isEmpty()) return;
    const bool running = (runtimeManager_.status().state == RuntimeState::Running);
    auto res = InstanceOps::exportBackup(*dev, target.toStdString(), running);
    if (!res) {
        backupStatusLabel_->setText("Blocked: " + QString::fromStdString(res.error().message));
        return;
    }
    backupStatusLabel_->setText("Exported & hashed.");
    backupLog_->appendPlainText("Exported: " + target + "\nSHA-256: " + QString::fromStdString(res.value()));
}

void MainWindow::onVerifyBackup() {
    const QString target = QFileDialog::getOpenFileName(this, "Verify Backup Archive", {}, "Archive (*.tar)");
    if (target.isEmpty()) return;
    auto res = InstanceOps::verifyBackupArchive(target.toStdString());
    backupStatusLabel_->setText(res ? "Backup archive verified (manifest present)." : QString::fromStdString(res.error().message));
}

void MainWindow::onToolRailClicked(int id) {
    static const char* const kTitles[] = {"GPS & Location", "Battery & Power", "Network Profile", "Camera", "Sensors"};
    const bool alreadyOpen = toolDrawer_->isVisible() && toolDrawerPages_->currentIndex() == id;
    for (auto* b : toolRailGroup_->buttons()) b->setChecked(!alreadyOpen && toolRailGroup_->id(b) == id);
    if (alreadyOpen) { toolDrawer_->setVisible(false); return; }
    toolDrawerPages_->setCurrentIndex(id);
    toolDrawerTitle_->setText(kTitles[id]);
    toolDrawer_->setVisible(true);
}

void MainWindow::onRotateOrientation() { landscape_ = !landscape_; updateBezelPreview(); }

void MainWindow::onGpsPresetChanged(int idx) {
    struct Coord { double lat; double lon; };
    static const Coord kCoords[] = {{37.77490, -122.41940}, {37.77490, -122.41940}, {40.71280, -74.00600},
                                    {51.50740, -0.12780}, {35.67620, 139.65030}, {12.97160, 77.59460}};
    if (idx > 0 && idx < 6) { gpsLatSpin_->setValue(kCoords[idx].lat); gpsLonSpin_->setValue(kCoords[idx].lon); }
}

void MainWindow::onBrowseApk() {
    const QString f = QFileDialog::getOpenFileName(this, "Select APK", {}, "APK (*.apk)");
    if (!f.isEmpty()) apkPathEdit_->setText(f);
}

void MainWindow::onLogFilterChanged() { rebuildLogView(); }

} // namespace a2d::ui
