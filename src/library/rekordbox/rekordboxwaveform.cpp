#include "library/rekordbox/rekordboxwaveform.h"

#include <rekordbox_anlz.h>

#include <QFileInfo>
#include <QtDebug>
#include <algorithm>
#include <array>
#include <cmath>
#include <exception>
#include <fstream>

#include "track/track.h"

namespace mixxx {
namespace rekordbox {

namespace {

const QString kWaveformVersion = QStringLiteral("mobimixxx-rekordbox-1");
constexpr double kColumnsPerSecond = 150.0;

// The same resolutions as AnalyzerWaveform, which the renderers expect
constexpr int kVisualSampleRate = 441;
constexpr int kSummaryVisualSamples = 2 * 1920;

// How tall the bands are drawn next to each other on a player. The high band
// is stored much louder than it is shown.
constexpr double kBandWeightLow = 1.0;
constexpr double kBandWeightMid = 0.75;
constexpr double kBandWeightHigh = 0.15;
constexpr double kPeakHeight = 235.0;

std::vector<WaveformColumn> normalize(const std::vector<std::array<double, 3>>& bands) {
    double peak = 0;
    for (const auto& column : bands) {
        peak = std::max(peak, *std::max_element(column.begin(), column.end()));
    }
    std::vector<WaveformColumn> columns(bands.size());
    if (peak <= 0) {
        return columns;
    }
    const double scale = kPeakHeight / peak;
    const auto toByte = [scale](double value) {
        return static_cast<unsigned char>(std::clamp(value * scale, 0.0, 255.0));
    };
    std::transform(bands.begin(), bands.end(), columns.begin(), [&toByte](const auto& band) {
        return WaveformColumn{toByte(band[0]), toByte(band[1]), toByte(band[2])};
    });
    return columns;
}

std::vector<WaveformColumn> readFile(const QString& path) {
    if (!QFileInfo(path).isFile()) {
        return {};
    }
#ifdef __WINDOWS__
    std::ifstream ifs(path.toStdWString(), std::ifstream::binary);
#else
    std::ifstream ifs(path.toStdString(), std::ifstream::binary);
#endif
    kaitai::kstream ks(&ifs);
    rekordbox_anlz_t anlz(&ks);

    std::vector<std::array<double, 3>> bands;
    for (const auto& section : *anlz.sections()) {
        if (section->fourcc() == rekordbox_anlz_t::SECTION_TAGS_WAVE_3BAND_SCROLL) {
            auto* pTag = static_cast<rekordbox_anlz_t::wave_3band_scroll_tag_t*>(
                    section->body());
            const std::string entries = pTag->entries();
            if (pTag->len_entry_bytes() != 3) {
                continue;
            }
            bands.reserve(entries.size() / 3);
            for (std::size_t i = 0; i + 2 < entries.size(); i += 3) {
                // Stored in the order mid, high, low
                bands.push_back({
                        static_cast<unsigned char>(entries[i + 2]) * kBandWeightLow,
                        static_cast<unsigned char>(entries[i]) * kBandWeightMid,
                        static_cast<unsigned char>(entries[i + 1]) * kBandWeightHigh,
                });
            }
            return normalize(bands);
        }
        if (section->fourcc() == rekordbox_anlz_t::SECTION_TAGS_WAVE_COLOR_SCROLL) {
            auto* pTag = static_cast<rekordbox_anlz_t::wave_color_scroll_tag_t*>(
                    section->body());
            const std::string entries = pTag->entries();
            if (pTag->len_entry_bytes() != 2) {
                continue;
            }
            bands.reserve(entries.size() / 2);
            for (std::size_t i = 0; i + 1 < entries.size(); i += 2) {
                // Big endian: 3 bits each of red, green and blue, 5 bits of
                // height, 2 unused. Red stands for bass and blue for treble.
                const int value = (static_cast<unsigned char>(entries[i]) << 8) |
                        static_cast<unsigned char>(entries[i + 1]);
                const double height = (value >> 2) & 0x1F;
                const double red = (value >> 13) & 0x7;
                const double green = (value >> 10) & 0x7;
                const double blue = (value >> 7) & 0x7;
                const double brightest = std::max({red, green, blue, 1.0});
                bands.push_back({height * red / brightest,
                        height * green / brightest * kBandWeightMid,
                        height * blue / brightest * kBandWeightMid});
            }
            return normalize(bands);
        }
    }
    return {};
}

void fill(Waveform* pWaveform,
        double sampleRate,
        const std::vector<WaveformColumn>& columns,
        double offsetSeconds) {
    const double visualRate = sampleRate / pWaveform->getAudioVisualRatio();
    const int visualSamples = pWaveform->getDataSize() / 2;
    const int count = static_cast<int>(columns.size());
    WaveformData* pData = pWaveform->data();
    for (int i = 0; i < visualSamples; ++i) {
        const double from = (i / visualRate + offsetSeconds) * kColumnsPerSecond;
        const double to = ((i + 1) / visualRate + offsetSeconds) * kColumnsPerSecond;
        const int first = std::max(0, static_cast<int>(std::floor(from)));
        const int last = std::min(count, std::max(first + 1, static_cast<int>(std::ceil(to))));
        // The loudest column that this sample covers, as the analyzer does
        WaveformFilteredData peak = {0, 0, 0, 0};
        for (int column = first; column < last; ++column) {
            peak.low = std::max(peak.low, columns[column].low);
            peak.mid = std::max(peak.mid, columns[column].mid);
            peak.high = std::max(peak.high, columns[column].high);
        }
        peak.all = std::max({peak.low, peak.mid, peak.high});
        pData[2 * i].filtered = peak;
        pData[2 * i + 1].filtered = peak;
    }
    pWaveform->setCompletion(pWaveform->getDataSize());
}

} // anonymous namespace

std::vector<WaveformColumn> readWaveform(const QString& anlzPath) {
    if (anlzPath.length() < 4) {
        return {};
    }
    const QString base = anlzPath.left(anlzPath.length() - 3);
    for (const auto& extension : {QStringLiteral("2EX"), QStringLiteral("EXT")}) {
        try {
            auto columns = readFile(base + extension);
            if (!columns.empty()) {
                return columns;
            }
        } catch (const std::exception& error) {
            qWarning() << "Could not read the rekordbox waveform in"
                       << base + extension << error.what();
        }
    }
    return {};
}

bool isRekordboxWaveform(const ConstWaveformPointer& pWaveform) {
    return pWaveform && pWaveform->getVersion() == kWaveformVersion;
}

bool applyWaveform(const TrackPointer& pTrack,
        const QString& anlzPath,
        int timingOffsetMillis) {
    if (!pTrack || pTrack->getWaveform()) {
        return false;
    }
    const double sampleRate = pTrack->getSampleRate().toDouble();
    // The duration in the metadata is rounded to a millisecond. Staying half a
    // millisecond short keeps the waveform from being longer than the audio.
    const auto frames = static_cast<SINT>(
            std::max(0.0, pTrack->getDuration() - 0.0005) * sampleRate);
    if (sampleRate <= 0 || frames <= 0) {
        return false;
    }
    const auto columns = readWaveform(anlzPath);
    if (columns.empty()) {
        return false;
    }
    const auto make = [&](int maxVisualSamples) {
        auto pWaveform = WaveformPointer::create(static_cast<int>(sampleRate),
                frames,
                kVisualSampleRate,
                maxVisualSamples,
                0);
        pWaveform->setVersion(kWaveformVersion);
        pWaveform->setDescription(QStringLiteral("rekordbox"));
        // Comes from the stick every time, so there is no need to store it
        pWaveform->setSaveState(Waveform::SaveState::Saved);
        fill(pWaveform.data(), sampleRate, columns, timingOffsetMillis / 1000.0);
        return pWaveform;
    };
    pTrack->setWaveform(make(-1));
    pTrack->setWaveformSummary(make(kSummaryVisualSamples));
    return true;
}

} // namespace rekordbox
} // namespace mixxx
