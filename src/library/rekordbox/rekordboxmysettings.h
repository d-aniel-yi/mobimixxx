#pragma once

#include <QString>
#include <optional>

/// mobimixxx: the player settings ("My Settings") that rekordbox saves on a
/// USB stick, as far as Mixxx has something like them.
namespace mixxx {
namespace rekordbox {

struct MySettings {
    std::optional<bool> quantize;
    std::optional<bool> sync;
    std::optional<bool> masterTempo;
    std::optional<bool> vinylMode;
    std::optional<bool> timeRemain;
    std::optional<double> tempoRange;
    std::optional<double> beatJumpBeats;
};

/// Returns nothing if the stick has no readable settings. Files with a wrong
/// checksum and values out of range are left out.
std::optional<MySettings> readMySettings(const QString& devicePath);

} // namespace rekordbox
} // namespace mixxx
