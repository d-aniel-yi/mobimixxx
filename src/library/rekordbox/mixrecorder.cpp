#include "library/rekordbox/mixrecorder.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QTimer>
#include <QtConcurrent>

#include "control/controlobject.h"
#include "control/controlpushbutton.h"
#include "library/rekordbox/stickwriter.h"
#include "moc_mixrecorder.cpp"
#include "recording/defs_recording.h"

namespace {

const QString kGroup = QStringLiteral("[mobimixxx]");
// REC FORMAT: WAV, FLAC, MP3
const char* const kFormats[] = {ENCODING_WAVE, ENCODING_FLAC, ENCODING_MP3};
// MP3 at 320 kbps: its place in Mixxx's list of bitrates
constexpr int kMp3Best = 11;
// Mixxx closes the file a moment after REC stops
constexpr int kCloseMillis = 1500;

QString mobimixxxFolder(const QString& name) {
    QString music = QStandardPaths::writableLocation(QStandardPaths::MusicLocation);
    if (music.isEmpty()) {
        music = QDir::homePath();
    }
    return QDir(music).filePath(QStringLiteral("mobimixxx/") + name);
}

QString timeText(qint64 seconds) {
    const qint64 hours = seconds / 3600;
    const QString minutesSeconds = QStringLiteral("%1:%2")
                                           .arg((seconds / 60) % 60, hours > 0 ? 2 : 1, 10, QLatin1Char('0'))
                                           .arg(seconds % 60, 2, 10, QLatin1Char('0'));
    return hours > 0 ? QStringLiteral("%1:%2").arg(hours).arg(minutesSeconds) : minutesSeconds;
}

/// Copies `file` to `folder` whole: written under a temporary name, then
/// renamed, so a stick pulled meanwhile never holds half a file under its name.
QString copyWhole(const QString& file, const QString& folder) {
    if (!QDir().mkpath(folder)) {
        return QObject::tr("Could not make %1").arg(folder);
    }
    const QString target = QDir(folder).filePath(QFileInfo(file).fileName());
    const QString part = target + QStringLiteral(".part");
    QFile::remove(part);
    if (!QFile::copy(file, part)) {
        QFile::remove(part);
        return QObject::tr("Could not copy %1").arg(QFileInfo(file).fileName());
    }
    QFile::remove(target);
    if (!QFile::rename(part, target)) {
        QFile::remove(part);
        return QObject::tr("Could not save %1").arg(QFileInfo(file).fileName());
    }
    return QString();
}

bool writeText(const QString& path, const QString& text) {
    QDir().mkpath(QFileInfo(path).path());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    file.write(text.toUtf8());
    return true;
}

} // namespace

MixRecorder::MixRecorder(UserSettingsPointer pConfig,
        StickWriter* pStickWriter,
        std::function<QString()> stickPath,
        std::function<QList<SetlistEntry>()> setlist,
        QObject* pParent)
        : QObject(pParent),
          m_pConfig(pConfig),
          m_pStickWriter(pStickWriter),
          m_stickPath(std::move(stickPath)),
          m_setlist(std::move(setlist)),
          m_status(ConfigKey(QStringLiteral(RECORDING_PREF_KEY), QStringLiteral("status")), this),
          m_recTo(ConfigKey(kGroup, QStringLiteral("rec_to")), this),
          m_recFormat(ConfigKey(kGroup, QStringLiteral("rec_format")), this),
          m_pExport(std::make_unique<ControlPushButton>(
                  ConfigKey(kGroup, QStringLiteral("export_tracklist")))) {
    applySettings();
    m_recFormat.connectValueChanged(this, [this](double) { applySettings(); });
    m_status.connectValueChanged(this, &MixRecorder::onStatus);
    connect(m_pExport.get(), &ControlObject::valueChanged, this, [this](double value) {
        if (value > 0) {
            exportTracklist();
        }
    });
    connect(&m_copyWatcher, &QFutureWatcher<QString>::finished, this, [this] {
        const QString error = m_copyWatcher.result();
        if (m_pStickWriter) {
            m_pStickWriter->notify(error.isEmpty()
                            ? tr("%1 saved to the USB stick").arg(m_copyWhat)
                            : error,
                    !error.isEmpty());
        }
    });
}

MixRecorder::~MixRecorder() {
    m_copyWatcher.waitForFinished();
}

QString MixRecorder::recordingsFolder() {
    return mobimixxxFolder(QStringLiteral("Recordings"));
}

QString MixRecorder::tracklistsFolder() {
    return mobimixxxFolder(QStringLiteral("Tracklists"));
}

void MixRecorder::applySettings() {
    // Never while recording: Mixxx reads these when REC starts
    if (m_recording) {
        return;
    }
    const int format = std::clamp(static_cast<int>(m_recFormat.get()), 0, 2);
    m_pConfig->set(ConfigKey(QStringLiteral(RECORDING_PREF_KEY), QStringLiteral("Directory")),
            ConfigValue(recordingsFolder()));
    m_pConfig->set(ConfigKey(QStringLiteral(RECORDING_PREF_KEY), QStringLiteral("Encoding")),
            ConfigValue(QString::fromLatin1(kFormats[format])));
    m_pConfig->set(ConfigKey(QStringLiteral(RECORDING_PREF_KEY), QStringLiteral("MP3_Quality")),
            ConfigValue(kMp3Best));
    m_pConfig->set(ConfigKey(QStringLiteral(RECORDING_PREF_KEY), QStringLiteral("CueEnabled")),
            ConfigValue(1));
}

void MixRecorder::onStatus(double status) {
    if (status != RECORD_OFF && !m_recording) {
        m_recording = true;
        m_started = QDateTime::currentDateTime();
        m_path = m_pConfig->getValueString(
                ConfigKey(QStringLiteral(RECORDING_PREF_KEY), QStringLiteral("Path")));
    } else if (status == RECORD_OFF && m_recording) {
        m_recording = false;
        QTimer::singleShot(kCloseMillis, this, &MixRecorder::finishRecording);
    }
}

void MixRecorder::finishRecording() {
    applySettings();
    const QString path = m_path;
    if (path.isEmpty() || !QFileInfo::exists(path)) {
        return;
    }
    // The tracklist, timed from REC
    const QFileInfo info(path);
    const QString base = QDir(info.path()).filePath(info.completeBaseName());
    const QString heading = tr("Recorded %1").arg(m_started.toString(QStringLiteral("yyyy-MM-dd hh:mm")));
    QList<SetlistEntry> entries;
    const QDateTime stopped = QDateTime::currentDateTime();
    for (const auto& entry : m_setlist()) {
        if (entry.started <= stopped) {
            entries.append(entry);
        }
    }
    QStringList files = {path};
    if (writeText(base + QStringLiteral(".txt"), tracklistText(entries, m_started, heading))) {
        files.append(base + QStringLiteral(".txt"));
    }
    // Mixxx's cue sheet, timed as the tracklist is
    if (writeText(base + QStringLiteral(".cue"), cueSheet(entries, m_started, info.fileName()))) {
        files.append(base + QStringLiteral(".cue"));
    }
    if (m_pStickWriter) {
        m_pStickWriter->notify(tr("Recording saved: %1").arg(info.fileName()), false);
    }
    if (m_recTo.get() > 0) {
        copyToStick(files, tr("Recording"));
    }
}

void MixRecorder::exportTracklist() {
    const QList<SetlistEntry> entries = m_setlist();
    if (entries.isEmpty()) {
        if (m_pStickWriter) {
            m_pStickWriter->notify(tr("Nothing played yet"), false);
        }
        return;
    }
    const QDateTime first = entries.first().started;
    const QString name = first.toString(QStringLiteral("yyyy-MM-dd_hh-mm")) + QStringLiteral(".txt");
    const QString path = QDir(tracklistsFolder()).filePath(name);
    const QString heading = tr("Set %1").arg(first.toString(QStringLiteral("yyyy-MM-dd hh:mm")));
    if (!writeText(path, tracklistText(entries, QDateTime(), heading))) {
        if (m_pStickWriter) {
            m_pStickWriter->notify(tr("Could not save the tracklist"), true);
        }
        return;
    }
    if (m_pStickWriter) {
        m_pStickWriter->notify(tr("Tracklist saved: %1").arg(name), false);
    }
    if (!m_stickPath().isEmpty()) {
        copyToStick({path}, tr("Tracklist"));
    }
}

void MixRecorder::copyToStick(const QStringList& files, const QString& what) {
    const QString stick = m_stickPath();
    if (stick.isEmpty()) {
        if (m_pStickWriter) {
            m_pStickWriter->notify(tr("No USB stick: %1 kept on this computer").arg(what.toLower()), true);
        }
        return;
    }
    if (m_copyWatcher.isRunning()) {
        m_copyWatcher.waitForFinished();
    }
    qint64 size = 0;
    for (const auto& file : files) {
        size += QFileInfo(file).size();
    }
    if (QStorageInfo(stick).bytesAvailable() < size) {
        if (m_pStickWriter) {
            m_pStickWriter->notify(tr("Not enough room on the USB stick: %1 kept on this computer")
                                           .arg(what.toLower()),
                    true);
        }
        return;
    }
    const QString folder = QDir(stick).filePath(
            what == tr("Tracklist") ? QStringLiteral("mobimixxx/Tracklists")
                                    : QStringLiteral("mobimixxx/Recordings"));
    m_copyWhat = what;
    m_copyWatcher.setFuture(QtConcurrent::run([files, folder] {
        for (const auto& file : files) {
            const QString error = copyWhole(file, folder);
            if (!error.isEmpty()) {
                return error;
            }
        }
        return QString();
    }));
}

namespace {

/// The entries that count from `zero`: those after it, and the one playing then
QList<QPair<qint64, SetlistEntry>> timedEntries(
        const QList<SetlistEntry>& entries, const QDateTime& zero) {
    QList<QPair<qint64, SetlistEntry>> timed;
    for (int index = 0; index < entries.size(); ++index) {
        const SetlistEntry& entry = entries.at(index);
        if (entry.started < zero && index + 1 < entries.size() &&
                entries.at(index + 1).started <= zero) {
            continue;
        }
        timed.append({std::max<qint64>(0, zero.msecsTo(entry.started)), entry});
    }
    return timed;
}

QString cueText(QString text) {
    return text.replace(QLatin1Char('"'), QLatin1Char('\''));
}

} // namespace

QString MixRecorder::cueSheet(const QList<SetlistEntry>& entries,
        const QDateTime& start,
        const QString& audioFile) {
    const QString type = audioFile.endsWith(QStringLiteral(".mp3"), Qt::CaseInsensitive)
            ? QStringLiteral("MP3")
            : QStringLiteral("WAVE");
    QStringList lines = {QStringLiteral("FILE \"%1\" %2").arg(cueText(audioFile), type)};
    int number = 0;
    for (const auto& [millis, entry] : timedEntries(entries, start)) {
        // mm:ss:ff, 75 frames a second
        const qint64 frames = millis * 75 / 1000;
        lines.append(QStringLiteral("  TRACK %1 AUDIO").arg(++number, 2, 10, QLatin1Char('0')));
        lines.append(QStringLiteral("    TITLE \"%1\"").arg(cueText(entry.title)));
        if (!entry.artist.isEmpty()) {
            lines.append(QStringLiteral("    PERFORMER \"%1\"").arg(cueText(entry.artist)));
        }
        lines.append(QStringLiteral("    INDEX 01 %1:%2:%3")
                        .arg(frames / 75 / 60, 2, 10, QLatin1Char('0'))
                        .arg(frames / 75 % 60, 2, 10, QLatin1Char('0'))
                        .arg(frames % 75, 2, 10, QLatin1Char('0')));
    }
    return lines.join(QStringLiteral("\r\n")) + QStringLiteral("\r\n");
}

QString MixRecorder::tracklistText(const QList<SetlistEntry>& entries,
        const QDateTime& start,
        const QString& heading) {
    QStringList lines = {heading, QString()};
    const QDateTime zero = start.isValid() || entries.isEmpty() ? start : entries.first().started;
    for (const auto& [millis, entry] : timedEntries(entries, zero)) {
        const QString name = entry.artist.isEmpty()
                ? entry.title
                : entry.artist + QStringLiteral(" - ") + entry.title;
        lines.append(timeText(millis / 1000) + QStringLiteral("  ") + name);
    }
    return lines.join(QLatin1Char('\n')) + QLatin1Char('\n');
}
