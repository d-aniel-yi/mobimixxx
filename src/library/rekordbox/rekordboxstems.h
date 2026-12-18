#pragma once

#include <QString>

/// mobimixxx: finds the stem version of a track on the same USB stick.
namespace mixxx {
namespace rekordbox {

/// The folder at the top of the stick that holds the stem files
inline const QString kStemDirectory = QStringLiteral("STEMS");

/// Looks in the STEMS folder of the stick that `location` is on for a file
/// with the same name and the ending `.stem.mp4` or `.stem.m4a`. Subfolders
/// are searched and upper or lower case does not matter. Returns an empty
/// string if there is none.
QString findStemFile(const QString& devicePath, const QString& location);

} // namespace rekordbox
} // namespace mixxx
