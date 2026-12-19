#include "downloads/DownloadManager.hpp"

#include "security/Sha256.hpp"

#include <QFileInfo>
#include <QNetworkRequest>
#include <QUrl>
#include <filesystem>

namespace a2d {

DownloadManager::DownloadManager(QObject* parent) : QObject(parent) {}

DownloadManager::~DownloadManager() {
    cancel();
}

bool DownloadManager::startDownload(const QString& url, const QString& destPath, const QString& expectedSha256) {
    if (reply_ != nullptr) {
        emit statusTextChanged("A download is already in progress.");
        return false;
    }
    const QUrl parsed(url);
    if (!parsed.isValid() || (parsed.scheme() != "https" && parsed.scheme() != "http")) {
        emit finished(false, "URL must use http:// or https://.", {}, {});
        return false;
    }

    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path target(destPath.toStdString());
    if (!target.parent_path().empty()) {
        fs::create_directories(target.parent_path(), ec);
        if (ec) {
            emit finished(false, "Failed to create destination folder.", {}, {});
            return false;
        }
        const auto sp = fs::space(target.parent_path(), ec);
        if (!ec && sp.available < 256ULL * 1024ULL * 1024ULL) {
            emit finished(false, "Insufficient disk space (<256 MiB free).", {}, {});
            return false;
        }
    }

    url_ = url;
    destPath_ = destPath;
    partPath_ = destPath + ".part";
    expectedSha256_ = expectedSha256.trimmed().toLower();
    paused_ = false;
    cancelled_ = false;

    qint64 existing = 0;
    QFileInfo fi(partPath_);
    if (fi.exists()) {
        existing = fi.size();
    }
    beginRequest(existing);
    return true;
}

void DownloadManager::beginRequest(qint64 resumeOffset) {
    resumeOffset_ = resumeOffset;
    bytesWrittenSinceStart_ = 0;

    file_.setFileName(partPath_);
    const auto mode = (resumeOffset > 0) ? (QIODevice::WriteOnly | QIODevice::Append) : (QIODevice::WriteOnly | QIODevice::Truncate);
    if (!file_.open(mode)) {
        emit finished(false, "Failed opening partial file for writing: " + partPath_, {}, {});
        return;
    }

    QNetworkRequest req{QUrl(url_)};
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setRawHeader("User-Agent", "A2Droid/" A2DROID_VERSION_STR);
    if (resumeOffset > 0) {
        req.setRawHeader("Range", QByteArray("bytes=") + QByteArray::number(resumeOffset) + "-");
        emit statusTextChanged("Resuming from " + QString::number(resumeOffset / (1024 * 1024)) + " MiB…");
    } else {
        emit statusTextChanged("Connecting…");
    }

    timer_.restart();
    reply_ = nam_.get(req);
    connect(reply_, &QNetworkReply::readyRead, this, &DownloadManager::onReadyRead);
    connect(reply_, &QNetworkReply::downloadProgress, this, &DownloadManager::onDownloadProgress);
    connect(reply_, &QNetworkReply::finished, this, &DownloadManager::onReplyFinished);
}

void DownloadManager::pause() {
    if (reply_ == nullptr) {
        return;
    }
    paused_ = true;
    reply_->abort();
}

void DownloadManager::cancel() {
    if (reply_ == nullptr) {
        return;
    }
    cancelled_ = true;
    reply_->abort();
}

void DownloadManager::onReadyRead() {
    if (reply_ == nullptr || !file_.isOpen()) {
        return;
    }
    const QByteArray chunk = reply_->readAll();
    if (!chunk.isEmpty()) {
        file_.write(chunk);
        bytesWrittenSinceStart_ += chunk.size();
    }
}

void DownloadManager::onDownloadProgress(qint64 received, qint64 total) {
    const double elapsed = static_cast<double>(std::max<qint64>(1, timer_.elapsed())) / 1000.0;
    const double bps = static_cast<double>(bytesWrittenSinceStart_) / elapsed;
    const qint64 fullRec = resumeOffset_ + received;
    const qint64 fullTot = (total > 0) ? (resumeOffset_ + total) : 0;
    int eta = -1;
    if (fullTot > fullRec && bps > 1.0) {
        eta = static_cast<int>(static_cast<double>(fullTot - fullRec) / bps);
    }
    emit progressChanged(fullRec, fullTot, bps, eta);
}

void DownloadManager::onReplyFinished() {
    if (reply_ == nullptr) {
        return;
    }
    QNetworkReply* r = reply_;
    reply_ = nullptr;

    if (file_.isOpen()) {
        const QByteArray tail = r->readAll();
        if (!tail.isEmpty()) {
            file_.write(tail);
        }
        file_.flush();
        file_.close();
    }

    const auto err = r->error();
    const QString errStr = r->errorString();
    r->deleteLater();

    if (paused_) {
        paused_ = false;
        emit statusTextChanged("Paused (partial file preserved for resume).");
        emit finished(false, "Paused.", {}, {});
        return;
    }

    if (cancelled_) {
        cancelled_ = false;
        QFile::remove(partPath_);
        emit statusTextChanged("Cancelled.");
        emit finished(false, "Cancelled.", {}, {});
        return;
    }

    if (err != QNetworkReply::NoError) {
        emit statusTextChanged("Error: " + errStr);
        emit finished(false, errStr, {}, {});
        return;
    }

    emit statusTextChanged("Verifying SHA-256 checksum…");
    auto digest = Sha256::hashFile(partPath_.toStdString());
    if (!digest) {
        emit finished(false, QString::fromStdString(digest.error().message), {}, {});
        return;
    }
    const QString gotHex = QString::fromStdString(digest.value());
    if (!expectedSha256_.isEmpty() && gotHex != expectedSha256_) {
        emit finished(false, "SHA-256 mismatch! Partial file retained for inspection.", {}, gotHex);
        return;
    }

    QFile::remove(destPath_);
    if (!QFile::rename(partPath_, destPath_)) {
        emit finished(false, "Failed finalizing downloaded image file.", {}, gotHex);
        return;
    }

    emit statusTextChanged("Download complete & verified.");
    emit finished(true, "Verified and ready.", destPath_, gotHex);
}

} // namespace a2d
