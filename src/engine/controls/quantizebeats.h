#pragma once

#include <algorithm>
#include <cmath>

#include "audio/frame.h"
#include "control/pollingcontrolproxy.h"

/// mobimixxx: what quantize snaps to, as set on a player: 1/8, 1/4, 1/2 or 1 beat
class QuantizeBeats {
  public:
    QuantizeBeats()
            : m_choice(ConfigKey(QStringLiteral("[mobimixxx]"),
                               QStringLiteral("quantize_beat")),
                      ControlFlag::AllowMissingOrInvalid) {
    }

    /// Into how many parts a beat is divided
    int parts() const {
        constexpr int kWhole = 3;
        if (!m_choice.valid()) {
            return 1;
        }
        return 1 << (kWhole - std::clamp(static_cast<int>(m_choice.get()), 0, kWhole));
    }

    /// The closest of these parts to `position` between two beats
    mixxx::audio::FramePos closest(mixxx::audio::FramePos position,
            mixxx::audio::FramePos previousBeat,
            mixxx::audio::FramePos nextBeat) const {
        const int count = parts();
        const double length = nextBeat - previousBeat;
        if (length <= 0) {
            return previousBeat;
        }
        const double part = std::floor((position - previousBeat) / length * count + 0.5);
        // The beats themselves exactly, without rounding
        if (part <= 0) {
            return previousBeat;
        } else if (part >= count) {
            return nextBeat;
        }
        return previousBeat + length * part / count;
    }

  private:
    PollingControlProxy m_choice;
};
