#include "util/playerupdater.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QNetworkReply>
#include <QProcess>
#include <QPushButton>
#include <QUrl>
#include <QVersionNumber>

#include "control/controlobject.h"
#include "moc_playerupdater.cpp"

namespace {

const QString kLatestRelease = QStringLiteral(
        "https://api.github.com/repos/d-aniel-yi/mobimixxx/releases/latest");
// The same names as in mobimixxx-release.yml and in the update script
#if defined(Q_OS_WINDOWS)
const QString kAssetName = QStringLiteral("mobimixxx-windows-x64.zip");
#elif defined(Q_OS_MACOS)
const QString kAssetName = QStringLiteral("mobimixxx-macos-arm64.dmg");
#elif defined(Q_PROCESSOR_ARM_64)
const QString kAssetName = QStringLiteral("mobimixxx-linux-arm64.deb");
#else
const QString kAssetName = QStringLiteral("mobimixxx-linux-x64.deb");
#endif
constexpr int kTimeoutMillis = 15000;
constexpr int kMaxNotes = 1200;
constexpr int kDecks = 4;
constexpr int kSamplers = 16;

bool isPlaying(const QString& groups, int count) {
    for (int i = 1; i <= count; ++i) {
        if (ControlObject::get(ConfigKey(groups.arg(i), QStringLiteral("play"))) > 0) {
            return true;
        }
    }
    return false;
}

} // namespace

PlayerUpdater::PlayerUpdater(const QString& resourcePath, QWidget* pParent)
        : QObject(pParent),
          m_scriptPath(QDir(QCoreApplication::applicationDirPath())
                          .filePath(QStringLiteral("update-mobimixxx.ps1"))),
          m_pParent(pParent) {
    QFile file(QDir(resourcePath).filePath(QStringLiteral("skins/mobimixxx/version.txt")));
    if (file.open(QIODevice::ReadOnly)) {
        m_version = QString::fromUtf8(file.readAll()).trimmed();
    }
}

PlayerUpdater::Release PlayerUpdater::parseRelease(const QByteArray& json) {
    const QJsonObject object = QJsonDocument::fromJson(json).object();
    Release release;
    const auto assets = object.value(QStringLiteral("assets")).toArray();
    for (const auto& value : assets) {
        const QJsonObject asset = value.toObject();
        if (asset.value(QStringLiteral("name")).toString() == kAssetName) {
            release.bytes = asset.value(QStringLiteral("size")).toInteger();
            release.version = object.value(QStringLiteral("tag_name")).toString();
            release.notes = object.value(QStringLiteral("body")).toString().trimmed();
            release.page = object.value(QStringLiteral("html_url")).toString();
        }
    }
    if (release.version.startsWith(QChar('v'))) {
        release.version.remove(0, 1);
    }
    return release;
}

bool PlayerUpdater::isNewer(const QString& version, const QString& than) {
    return QVersionNumber::fromString(version) > QVersionNumber::fromString(than);
}

void PlayerUpdater::check() {
    if (m_pReply) {
        return;
    }
    // For tests
    const QString url = qEnvironmentVariable("MOBIMIXXX_UPDATE_URL", kLatestRelease);
    QNetworkRequest request{QUrl(url)};
    request.setTransferTimeout(kTimeoutMillis);
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setRawHeader("User-Agent", "mobimixxx");
    m_pReply = m_network.get(request);
    connect(m_pReply, &QNetworkReply::finished, this, [this] {
        QNetworkReply* pReply = m_pReply;
        m_pReply = nullptr;
        pReply->deleteLater();
        showAnswer(pReply);
    });
}

void PlayerUpdater::showAnswer(QNetworkReply* pReply) {
    const int status = pReply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const Release release = pReply->error() == QNetworkReply::NoError
            ? parseRelease(pReply->readAll())
            : Release();
    if (!release.isValid()) {
        qWarning() << "Looking for an update failed:" << status << pReply->errorString();
        ask(tr("No answer"),
                status == 0 ? tr("GitHub could not be reached. Is this computer online?")
                            : tr("GitHub has no version to download right now. "
                                 "Try again later."),
                tr("OK"));
        return;
    }
    if (!isNewer(release.version, m_version)) {
        ask(tr("Up to date"), tr("This is the latest version, %1.").arg(m_version), tr("OK"));
        return;
    }
    QString notes = release.notes;
    if (notes.length() > kMaxNotes) {
        notes = notes.left(kMaxNotes) + QStringLiteral(" ...");
    }
#ifdef Q_OS_WINDOWS
    const QString text = tr("Version %1 is available. This is %2.\n\n%3\n\n"
                            "The download is %4 MB. The app closes and opens again. "
                            "Settings are kept, and so is this version, to go back to.")
#else
    // macOS and Linux: downloaded from the release page, and installed by hand
    m_page = release.page;
    const QString text = tr("Version %1 is available. This is %2.\n\n%3\n\n"
                            "The download (%4 MB) opens in your browser. Install it over "
                            "this one; settings are kept.")
#endif
                                 .arg(release.version,
                                         m_version,
                                         notes,
                                         QString::number(release.bytes / 1000000));
    if (ask(tr("Update"), text, tr("UPDATE NOW"), tr("LATER"))) {
        install();
    }
}

void PlayerUpdater::install() {
    if (isPlaying(QStringLiteral("[Channel%1]"), kDecks) ||
            isPlaying(QStringLiteral("[Sampler%1]"), kSamplers)) {
        ask(tr("Music is playing"),
                tr("Stop all decks and samplers first, then update."),
                tr("OK"));
        return;
    }
#ifdef Q_OS_WINDOWS
    const QStringList arguments = {
            QStringLiteral("-NoProfile"),
            QStringLiteral("-ExecutionPolicy"),
            QStringLiteral("Bypass"),
            QStringLiteral("-File"),
            QDir::toNativeSeparators(m_scriptPath),
            QStringLiteral("-WaitFor"),
            QString::number(QCoreApplication::applicationPid()),
    };
    // Not in the app's own folder, which could not be renamed then
    if (QFile::exists(m_scriptPath) &&
            QProcess::startDetached(
                    QStringLiteral("powershell.exe"), arguments, QDir::tempPath())) {
        emit installing();
        return;
    }
    ask(tr("Update"),
            tr("The update could not be started. Open \"Update mobimixxx.bat\" in the "
               "folder of the app instead."),
            tr("OK"));
#else
    if (m_page.isEmpty() || !QDesktopServices::openUrl(QUrl(m_page))) {
        ask(tr("Update"),
                tr("Download the new version from github.com/d-aniel-yi/mobimixxx/releases."),
                tr("OK"));
    }
#endif
}

bool PlayerUpdater::ask(const QString& title,
        const QString& text,
        const QString& yes,
        const QString& no) {
    QMessageBox box(m_pParent);
    box.setObjectName(QStringLiteral("PlayerDialog"));
    box.setWindowTitle(title);
    // Release notes are text from the network
    box.setTextFormat(Qt::PlainText);
    box.setText(text);
    QPushButton* pYes = box.addButton(yes, QMessageBox::AcceptRole);
    if (!no.isEmpty()) {
        box.addButton(no, QMessageBox::RejectRole);
    }
    box.setStyleSheet(QStringLiteral(
            "QMessageBox { background-color: #0f1420; }"
            "QLabel { color: #ffffff; font-size: 16px; min-width: 480px; }"
            "QPushButton { color: #ffffff; background-color: #1668bd; border: none;"
            " border-radius: 4px; font-size: 16px; font-weight: bold;"
            " min-width: 150px; min-height: 52px; }"));
    box.exec();
    return box.clickedButton() == pYes;
}
