#pragma once

#include <QString>
#include <QStringList>

namespace mixxx {

/// mobimixxx: keeps the track of each deck on this computer while it is
/// loaded, so a stick pulled out (or the wrong one) does not stop the music.
/// A deck reads the copy; the track keeps the location on the stick, so its
/// cues and the rest are still saved there.
class StickCache {
  public:
    /// The roots of the sticks that are plugged in
    static void setSticks(const QStringList& roots);

    /// For `group` (a deck), the file to read `location` from: a copy on this
    /// computer if it is on a stick, else `location`. Copies, so it takes a
    /// moment; call it where a deck loads its track, off the main thread.
    /// The copy of the track the deck had before is removed.
    static QString readFrom(const QString& group, const QString& location);

    /// Whether `group` reads `location` from a copy
    static bool hasCopy(const QString& group, const QString& location);

    /// Removes all copies, as at start
    static void clear();
};

} // namespace mixxx
