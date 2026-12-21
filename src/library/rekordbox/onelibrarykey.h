#pragma once

#include <QString>

namespace mixxx::rekordbox {

/// The SQLCipher key of the OneLibrary database of a stick
/// (PIONEER/rekordbox/exportLibrary.db), so that mobimixxx can read it and
/// write cues, ratings and the rest where newer players such as the XDJ-AZ
/// look for them.
///
/// The key is the one published by pyrekordbox (MIT License,
/// https://github.com/dylanljones/pyrekordbox), in
/// pyrekordbox/onelibrary/database.py.
inline QString oneLibraryKey() {
    return QStringLiteral("r8gddnr4k847830ar6cqzbkk0el6qytmb3trbbx805jm74vez64i5o8fnrqryqls");
}

} // namespace mixxx::rekordbox
