#pragma once

#include <QDateTime>
#include <QFutureWatcher>
#include <QList>
#include <QObject>
#include <QString>
#include <functional>
#include <memory>

#include "control/controlproxy.h"
#include "preferences/usersettings.h"

class ControlObject;
class ControlPushButton;
class StickWriter;

/// A track of the set: when it started playing on the master deck
struct SetlistEntry {
    QDateTime started;
    QString artist;
    QString title;
};

/// REC and tracklists, for mobimixxx.
///
/// - REC (Mixxx's recorder) always records to this computer, in
///   Music/mobimixxx/Recordings, as WAV, FLAC or MP3 (REC FORMAT on
///   UTILITY). A cue sheet and a text tracklist are written next to it.
/// - With REC TO set to USB, the finished recording and its tracklists are
///   then copied whole to mobimixxx/Recordings on the open stick, so the stick
///   is never written to while playing, and a pulled stick loses nothing.
/// - EXPORT TRACKLIST writes the set so far, without a recording, to
///   Music/mobimixxx/Tracklists and, if one is open, to the stick.
class MixRecorder : public QObject {
    Q_OBJECT
  public:
    MixRecorder(UserSettingsPointer pConfig,
            StickWriter* pStickWriter,
            std::function<QString()> stickPath,
            std::function<QList<SetlistEntry>()> setlist,
            QObject* pParent);
    ~MixRecorder() override;

    /// Whether a recording or tracklist is being copied to the stick
    bool isCopying() const {
        return m_copyWatcher.isRunning();
    }

    /// The folders on this computer
    static QString recordingsFolder();
    static QString tracklistsFolder();

    /// The tracklist of `entries` as text, times from `start` (from the first
    /// entry when not valid); a track playing at `start` is at 0:00
    static QString tracklistText(const QList<SetlistEntry>& entries,
            const QDateTime& start,
            const QString& heading);

    /// A cue sheet for `audioFile`, with the same times as tracklistText
    static QString cueSheet(const QList<SetlistEntry>& entries,
            const QDateTime& start,
            const QString& audioFile);

  private:
    void applySettings();
    void onStatus(double status);
    void finishRecording();
    void exportTracklist();
    /// Copies `files` whole to `folder` on the stick, in the background
    void copyToStick(const QStringList& files, const QString& what);

    const UserSettingsPointer m_pConfig;
    StickWriter* const m_pStickWriter;
    const std::function<QString()> m_stickPath;
    const std::function<QList<SetlistEntry>()> m_setlist;

    ControlProxy m_status;
    ControlProxy m_recTo;
    ControlProxy m_recFormat;
    std::unique_ptr<ControlPushButton> m_pExport;
    QFutureWatcher<QString> m_copyWatcher;
    QString m_copyWhat;

    bool m_recording{false};
    QDateTime m_started;
    QString m_path;
};
