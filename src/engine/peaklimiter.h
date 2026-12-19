#pragma once

#include <algorithm>
#include <cmath>

#include "util/types.h"

/// mobimixxx: keeps the main output below full scale, as the limiter of a DJ
/// mixer does, so that two loud tracks together do not crackle. Leaves
/// everything below the ceiling as it is.
class PeakLimiter {
  public:
    void process(CSAMPLE* pBuffer, std::size_t bufferSize, double sampleRate) {
        constexpr CSAMPLE kCeiling = 0.97f;
        constexpr double kReleaseSeconds = 0.08;
        const auto release = static_cast<CSAMPLE>(
                std::exp(-1.0 / (kReleaseSeconds * std::max(8000.0, sampleRate))));
        for (std::size_t i = 0; i + 1 < bufferSize; i += 2) {
            const CSAMPLE peak = std::max(std::abs(pBuffer[i]), std::abs(pBuffer[i + 1]));
            // Falls back to the ceiling, not to silence, as nothing happens below
            m_level = std::max(peak, kCeiling + (m_level - kCeiling) * release);
            if (m_level > kCeiling) {
                const CSAMPLE gain = kCeiling / m_level;
                pBuffer[i] *= gain;
                pBuffer[i + 1] *= gain;
            }
        }
    }

  private:
    CSAMPLE m_level{0};
};
