#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <optional>

#include "track/track_decl.h"

/// mobimixxx: hot cues and memory cues as rekordbox keeps them in the ANLZ
/// files of a stick, to save the ones set while playing back to it.
namespace mixxx {
namespace rekordbox {

struct SavedCue {
    /// 1 to 16 for a hot cue, 0 for a memory cue
    int hotCue{0};
    bool loop{false};
    quint32 timeMillis{0};
    quint32 loopMillis{0};
    /// The whole entry as read, kept for a cue that did not change
    QByteArray entry;
    QByteArray entry2;

    bool sameAs(const SavedCue& other) const;
};

/// Where a track's cues are kept and how its times are shifted, remembered
/// when it is loaded from a stick
struct Analysis {
    QString datPath;
    int timingOffset{0};
    // Off with HOT CUE AUTO LOAD: the stick's hot cues stay there untouched
    bool hotCuesLoaded{true};
};
void rememberAnalysis(const QString& location, const Analysis& analysis);
std::optional<Analysis> analysisOf(const QString& location);

/// The cues of a track, in the form of the stick
QList<SavedCue> cuesOfTrack(const TrackPointer& pTrack, int timingOffset);
/// `cues` with the hot cues of `saved` on the pads `cues` leaves free
QList<SavedCue> withSavedHotCues(QList<SavedCue> cues, const QList<SavedCue>& saved);

/// The cues in an ANLZ file. The extended ones, if there are, else the others.
QList<SavedCue> readSavedCues(const QByteArray& file);

/// Whether the cues differ, ignoring a millisecond of rounding
bool cuesDiffer(const QList<SavedCue>& a, const QList<SavedCue>& b);

/// The file with its cue lists replaced, or nothing if it cannot be read.
/// Cues that did not change keep their entries from `old`.
QByteArray replaceCues(const QByteArray& file,
        const QList<SavedCue>& cues,
        const QList<SavedCue>& old);

} // namespace rekordbox
} // namespace mixxx
