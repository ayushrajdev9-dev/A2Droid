#include "MainWindow.hpp"
#include "Theme.hpp"
#include "core/Config.hpp"
#include "core/Logger.hpp"

#include <QApplication>
#include <QString>
#include <QStyleFactory>
#include <QTimer>

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    app.setApplicationName("A2Droid");
    app.setApplicationVersion(A2DROID_VERSION_STR);
    app.setOrganizationName("A2Droid");
    app.setStyle(QStyleFactory::create("Fusion"));
    app.setStyleSheet(a2d::ui::kDarkStylesheet);

    QString captureDir;
    for (int i = 1; i + 1 < argc; ++i) {
        if (QString::fromLocal8Bit(argv[i]) == "--capture-views") {
            captureDir = QString::fromLocal8Bit(argv[i + 1]);
            break;
        }
    }

    const a2d::AppPaths paths = a2d::ConfigStore::resolvePaths();
    a2d::Logger::instance().setMinLevel(a2d::LogLevel::Info);
    (void)a2d::Logger::instance().setLogFile(paths.logFile);

    a2d::ui::MainWindow window(paths);
    window.show();

    if (!captureDir.isEmpty()) {
        QTimer::singleShot(250, &window, [&window, &app, captureDir]() {
            window.captureAllViews(captureDir);
            app.quit();
        });
    }

    const int rc = app.exec();
    a2d::Logger::instance().closeLogFile();
    return rc;
}
