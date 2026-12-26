#pragma once

#include <QList>
#include <QString>
#include <QStringList>

/// mobimixxx: checks a USB stick before a gig, so problems show at home and
/// not at the venue. Only reads; changes nothing on the stick.
namespace mixxx {
namespace rekordbox {

/// A track of the stick, as the library has it
struct StickCheckTrack {
    QString title;
    QString artist;
    QString location;
    QString analyzePath; // the DAT file, empty if rekordbox gave none
    int durationSeconds{0};
};

struct StickCheckReport {
    QString stick;
    int tracks{0};
    // Each a list of "Artist - Title" (or file) with the problem
    QStringList missing;    // the file is not there
    QStringList unreadable; // there, but empty or cannot be read
    QStringList noAnalysis; // no ANLZ files: no grid, waveform or cues
    QStringList noGrid;     // no beat grid
    QStringList noWaveform; // no waveform for the players
    QStringList stems;      // stem files that are broken or do not match
    QStringList unusedStems; // stem files for no track (a note, not a problem)
    QStringList database;   // export.pdb / OneLibrary
    qint64 freeBytes{-1};
    qint64 neededBytes{0};  // for writing back to the stick and backups

    bool lowSpace() const {
        return freeBytes >= 0 && freeBytes < neededBytes;
    }
    int problems() const;
    /// The report as text, for the screen and the saved file
    QString text() const;
};

/// Checks the stick at `stickPath` with its `tracks`. Slow: run it away from
/// the GUI thread.
StickCheckReport checkStick(const QString& stickPath, const QList<StickCheckTrack>& tracks);

/// The length of an MP4 file in seconds from its movie header, and how many
/// tracks it holds (a stem file holds five); -1 seconds if it cannot be read
struct Mp4Summary {
    double seconds{-1};
    int tracks{0};
};
Mp4Summary readMp4Summary(const QString& path);

} // namespace rekordbox
} // namespace mixxx
