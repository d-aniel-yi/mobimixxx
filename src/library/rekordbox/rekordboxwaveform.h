#pragma once

#include <QString>
#include <vector>

#include "track/track_decl.h"
#include "waveform/waveform.h"

/// mobimixxx: shows the waveforms that rekordbox saved on the USB stick, so a
/// track can be drawn as soon as it loads, without decoding the whole file.
namespace mixxx {
namespace rekordbox {

/// One column of a scrolling waveform. rekordbox stores 150 a second.
struct WaveformColumn {
    unsigned char low = 0;
    unsigned char mid = 0;
    unsigned char high = 0;
};

/// Reads the waveform saved next to the `.DAT` file at `anlzPath`: the three
/// band one from the `.2EX` if there is one, else the colour one from the
/// `.EXT`. Returns an empty list if there is neither or they are unreadable.
std::vector<WaveformColumn> readWaveform(const QString& anlzPath);

/// Puts that waveform on a track that has none. `timingOffsetMillis` is what
/// cues and beats of the same track are shifted by. Returns true on success.
bool applyWaveform(const TrackPointer& pTrack,
        const QString& anlzPath,
        int timingOffsetMillis);

/// Whether a waveform was made by applyWaveform()
bool isRekordboxWaveform(const ConstWaveformPointer& pWaveform);

} // namespace rekordbox
} // namespace mixxx
