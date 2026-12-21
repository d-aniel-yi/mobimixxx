#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <utility>
#include <optional>

/// mobimixxx: the player settings ("My Settings") that rekordbox saves on a
/// USB stick, as far as Mixxx has something like them.
namespace mixxx {
namespace rekordbox {

struct MySettings {
    std::optional<bool> quantize;
    /// 0 to 3: 1/8, 1/4, 1/2, 1 beat
    std::optional<int> quantizeBeat;
    std::optional<bool> sync;
    std::optional<bool> autoCue;
    /// 0 Memory Cue, 2 to 9: -78 to -36 dB
    std::optional<int> autoCueLevel;
    std::optional<bool> masterTempo;
    std::optional<bool> vinylMode;
    std::optional<bool> timeRemain;
    std::optional<double> tempoRange;
    std::optional<double> beatJumpBeats;
};

/// Returns nothing if the stick has no readable settings. Files with a wrong
/// checksum and values out of range are left out.
std::optional<MySettings> readMySettings(const QString& devicePath);

/// The files to write to save `settings` on the stick, with what is not set
/// kept as it is in the files there, or as rekordbox would write it
QList<std::pair<QString, QByteArray>> mySettingsFiles(
        const QString& devicePath, const MySettings& settings);

} // namespace rekordbox
} // namespace mixxx
