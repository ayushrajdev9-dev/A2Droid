#pragma once

#include <QElapsedTimer>
#include <QFile>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QObject>
#include <QString>
#include <cstdint>

namespace a2d {

class DownloadManager final : public QObject {
    Q_OBJECT

public:
    explicit DownloadManager(QObject* parent = nullptr);
    ~DownloadManager() override;

    bool startDownload(const QString& url, const QString& destPath, const QString& expectedSha256 = {});
    void pause();
    void cancel();
    [[nodiscard]] bool isActive() const noexcept { return reply_ != nullptr; }
    [[nodiscard]] QString currentDestination() const { return destPath_; }

signals:
    void progressChanged(qint64 bytesReceived, qint64 bytesTotal, double bytesPerSec, int etaSeconds);
    void statusTextChanged(const QString& text);
    void finished(bool success, const QString& message, const QString& finalPath, const QString& sha256Hex);

private:
    void beginRequest(qint64 resumeOffset);
    void onReadyRead();
    void onDownloadProgress(qint64 received, qint64 total);
    void onReplyFinished();

    QNetworkAccessManager nam_;
    QNetworkReply* reply_ = nullptr;
    QFile file_;
    QElapsedTimer timer_;

    QString url_;
    QString destPath_;
    QString partPath_;
    QString expectedSha256_;
    qint64 resumeOffset_ = 0;
    qint64 bytesWrittenSinceStart_ = 0;
    bool paused_ = false;
    bool cancelled_ = false;
};

} // namespace a2d
