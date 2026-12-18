#pragma once

#include <QString>
#include <memory>
#include <vector>

/// mobimixxx: the phrases (intro, verse, chorus, ...) that rekordbox found.
namespace mixxx {
namespace rekordbox {

enum class PhraseKind {
    Intro,
    Up,
    Down,
    Verse,
    Bridge,
    Chorus,
    Outro,
};

struct Phrase {
    double startSeconds;
    double endSeconds;
    PhraseKind kind;
    QString name;
};

using Phrases = std::vector<Phrase>;

/// Reads the phrases from the `.EXT` file next to the `.DAT` file at
/// `anlzPath`. They are counted in beats of the grid in the `.DAT` file.
Phrases readPhrases(const QString& anlzPath, int timingOffsetMillis);

/// Remembers the phrases of a track while the app runs. Mixxx has no place
/// for them in its own track data.
void setPhrases(const QString& trackLocation, Phrases phrases);

/// Returns null if none are known
std::shared_ptr<const Phrases> phrasesOf(const QString& trackLocation);

} // namespace rekordbox
} // namespace mixxx
