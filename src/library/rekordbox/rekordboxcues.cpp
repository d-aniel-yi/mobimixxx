#include "library/rekordbox/rekordboxcues.h"

#include <QHash>
#include <QMutex>
#include <QtEndian>
#include <algorithm>
#include <cmath>

#include "track/cue.h"
#include "track/track.h"

namespace mixxx {
namespace rekordbox {

namespace {

// The first memory cue after the 16 hot cue pads, as the stick is read
constexpr int kFirstMemoryCueIndex = 16;
constexpr int kHotCues = 16;
constexpr quint32 kHotCueList = 1;
constexpr quint32 kMemoryList = 0;
constexpr quint32 kNoTime = 0xFFFFFFFF;

QMutex s_mutex;
QHash<QString, Analysis> s_analyses;

quint32 read32(const QByteArray& data, int position) {
    return qFromBigEndian<quint32>(data.constData() + position);
}

quint16 read16(const QByteArray& data, int position) {
    return qFromBigEndian<quint16>(data.constData() + position);
}

void put32(QByteArray* pData, int position, quint32 value) {
    qToBigEndian(value, pData->data() + position);
}

void put16(QByteArray* pData, int position, quint16 value) {
    qToBigEndian(value, pData->data() + position);
}

struct Tag {
    QByteArray fourcc;
    int start;
    int length;
};

/// The tags of an ANLZ file after its header, or nothing if it is not one
std::optional<QList<Tag>> tagsOf(const QByteArray& file) {
    if (file.size() < 12 || file.left(4) != "PMAI") {
        return std::nullopt;
    }
    QList<Tag> tags;
    int position = static_cast<int>(read32(file, 4));
    while (position + 12 <= file.size()) {
        const int length = static_cast<int>(read32(file, position + 8));
        if (length < 12 || position + length > file.size()) {
            return std::nullopt;
        }
        tags.append({file.mid(position, 4), position, length});
        position += length;
    }
    return tags;
}

/// A PCPT entry, for the plain lists
QByteArray plainEntry(const SavedCue& cue) {
    QByteArray entry(56, '\0');
    entry.replace(0, 4, "PCPT");
    put32(&entry, 4, 28);
    put32(&entry, 8, 56);
    put32(&entry, 12, static_cast<quint32>(cue.hotCue));
    put32(&entry, 16, 4); // enabled
    put32(&entry, 20, 0x10000);
    entry[28] = static_cast<char>(cue.loop ? 2 : 1);
    put16(&entry, 30, 1000);
    put32(&entry, 32, cue.timeMillis);
    put32(&entry, 36, cue.loop ? cue.loopMillis : kNoTime);
    return entry;
}

/// A PCP2 entry, for the extended lists, without a colour or comment
QByteArray extendedEntry(const SavedCue& cue) {
    QByteArray entry(56, '\0');
    entry.replace(0, 4, "PCP2");
    put32(&entry, 4, 16);
    put32(&entry, 8, 56);
    put32(&entry, 12, static_cast<quint32>(cue.hotCue));
    entry[16] = static_cast<char>(cue.loop ? 2 : 1);
    put32(&entry, 20, cue.timeMillis);
    put32(&entry, 24, cue.loop ? cue.loopMillis : kNoTime);
    // No comment, then the colour code and RGB: 0 is the player's default
    put32(&entry, 40, 0);
    return entry;
}

QList<SavedCue> readList(const QByteArray& file, const Tag& tag, bool extended) {
    QList<SavedCue> cues;
    // Where the entries start, as the players read it, whatever the header says
    const int headerLength = extended ? 20 : 24;
    const quint32 listType = read32(file, tag.start + 12);
    const int count = extended ? read16(file, tag.start + 16) : read16(file, tag.start + 18);
    int position = tag.start + headerLength;
    const int end = tag.start + tag.length;
    for (int i = 0; i < count && position + 12 <= end; ++i) {
        const int length = static_cast<int>(read32(file, position + 8));
        if (length < (extended ? 28 : 40) || position + length > end) {
            break;
        }
        SavedCue cue;
        cue.hotCue = static_cast<int>(read32(file, position + 12));
        if (listType == kMemoryList) {
            cue.hotCue = 0;
        }
        const int typeAt = extended ? 16 : 28;
        const int timeAt = extended ? 20 : 32;
        cue.loop = file.at(position + typeAt) == 2;
        cue.timeMillis = read32(file, position + timeAt);
        cue.loopMillis = cue.loop ? read32(file, position + timeAt + 4) : 0;
        (extended ? cue.entry2 : cue.entry) = file.mid(position, length);
        // A disabled plain entry is not a cue
        if (extended || read32(file, position + 16) != 0) {
            cues.append(cue);
        }
        position += length;
    }
    return cues;
}

QByteArray listTag(const QList<SavedCue>& cues,
        bool hot,
        bool extended,
        const QByteArray& oldTag) {
    QByteArray body;
    QList<const SavedCue*> listed;
    for (const auto& cue : cues) {
        if ((cue.hotCue > 0) == hot) {
            listed.append(&cue);
        }
    }
    for (int i = 0; i < listed.size(); ++i) {
        const SavedCue& cue = *listed.at(i);
        QByteArray entry = extended ? cue.entry2 : cue.entry;
        if (entry.isEmpty()) {
            entry = extended ? extendedEntry(cue) : plainEntry(cue);
        }
        if (!extended) {
            // The entries of a plain list are linked to their neighbours
            put16(&entry, 24, i == 0 ? 0xFFFF : static_cast<quint16>(i - 1));
            put16(&entry, 26, i + 1 == listed.size() ? 0xFFFF : static_cast<quint16>(i + 1));
        }
        body.append(entry);
    }
    const int headerLength = extended ? 20 : 24;
    QByteArray tag(headerLength, '\0');
    tag.replace(0, 4, extended ? "PCO2" : "PCOB");
    put32(&tag, 4, static_cast<quint32>(headerLength));
    put32(&tag, 8, static_cast<quint32>(headerLength + body.size()));
    put32(&tag, 12, hot ? kHotCueList : kMemoryList);
    if (extended) {
        put16(&tag, 16, static_cast<quint16>(listed.size()));
        if (oldTag.size() >= 20) {
            tag.replace(18, 2, oldTag.mid(18, 2));
        }
    } else {
        put16(&tag, 18, static_cast<quint16>(listed.size()));
        if (oldTag.size() >= 24) {
            tag.replace(16, 2, oldTag.mid(16, 2));
            // Where it held the number of entries, it does so again
            const bool counted = read32(oldTag, 20) == read16(oldTag, 18);
            put32(&tag, 20, counted ? static_cast<quint32>(listed.size()) : read32(oldTag, 20));
        } else {
            put32(&tag, 20, hot ? 0xFFFFFFFF : static_cast<quint32>(listed.size()));
        }
    }
    return tag + body;
}

} // namespace

bool SavedCue::sameAs(const SavedCue& other) const {
    const auto within = [](quint32 a, quint32 b) {
        return (a > b ? a - b : b - a) <= 1;
    };
    return hotCue == other.hotCue && loop == other.loop && within(timeMillis, other.timeMillis) &&
            (!loop || within(loopMillis, other.loopMillis));
}

void rememberAnalysis(const QString& location, const Analysis& analysis) {
    const QMutexLocker lock(&s_mutex);
    s_analyses.insert(location, analysis);
}

std::optional<Analysis> analysisOf(const QString& location) {
    const QMutexLocker lock(&s_mutex);
    const auto found = s_analyses.constFind(location);
    if (found == s_analyses.constEnd()) {
        return std::nullopt;
    }
    return *found;
}

namespace {

/// Hot cues by pad, then memory cues by time, as rekordbox lists them
void sortCues(QList<SavedCue>* pCues) {
    std::sort(pCues->begin(), pCues->end(), [](const SavedCue& a, const SavedCue& b) {
        if ((a.hotCue == 0) != (b.hotCue == 0)) {
            return a.hotCue != 0;
        }
        return a.hotCue != 0 ? a.hotCue < b.hotCue : a.timeMillis < b.timeMillis;
    });
}

} // namespace

QList<SavedCue> cuesOfTrack(const TrackPointer& pTrack, int timingOffset) {
    QList<SavedCue> cues;
    const double millisPerFrame = 1000.0 / pTrack->getSampleRate().value();
    const auto millis = [&](audio::FramePos position) {
        return static_cast<quint32>(
                std::max(0.0, std::round(position.value() * millisPerFrame)) + timingOffset);
    };
    for (const CuePointer& pCue : pTrack->getCuePoints()) {
        const int index = pCue->getHotCue();
        const auto type = pCue->getType();
        if (index == Cue::kNoHotCue ||
                (type != CueType::HotCue && type != CueType::Loop) ||
                (index >= kHotCues && index < kFirstMemoryCueIndex)) {
            continue;
        }
        const auto [start, end] = pCue->getStartAndEndPosition();
        if (!start.isValid()) {
            continue;
        }
        SavedCue cue;
        cue.hotCue = index < kHotCues ? index + 1 : 0;
        cue.loop = type == CueType::Loop && end.isValid() && end > start;
        cue.timeMillis = millis(start);
        cue.loopMillis = cue.loop ? millis(end) : 0;
        cues.append(cue);
    }
    // Hot cues by pad, memory cues by time, as rekordbox lists them
    sortCues(&cues);
    return cues;
}

QList<SavedCue> withSavedHotCues(QList<SavedCue> cues, const QList<SavedCue>& saved) {
    for (const auto& cue : saved) {
        if (cue.hotCue == 0) {
            continue;
        }
        const bool padUsed = std::any_of(cues.cbegin(), cues.cend(), [&cue](const SavedCue& other) {
            return other.hotCue == cue.hotCue;
        });
        if (!padUsed) {
            cues.append(cue);
        }
    }
    sortCues(&cues);
    return cues;
}

QList<SavedCue> readSavedCues(const QByteArray& file) {
    const auto tags = tagsOf(file);
    if (!tags) {
        return {};
    }
    QList<SavedCue> plain;
    QList<SavedCue> extended;
    for (const auto& tag : *tags) {
        if (tag.fourcc == "PCOB") {
            plain += readList(file, tag, false);
        } else if (tag.fourcc == "PCO2") {
            extended += readList(file, tag, true);
        }
    }
    if (extended.isEmpty()) {
        return plain;
    }
    // Keep the plain entries of the same cues too, to write them back as they were
    for (auto& cue : extended) {
        for (const auto& other : std::as_const(plain)) {
            if (cue.sameAs(other)) {
                cue.entry = other.entry;
                break;
            }
        }
    }
    return extended;
}

bool cuesDiffer(const QList<SavedCue>& a, const QList<SavedCue>& b) {
    if (a.size() != b.size()) {
        return true;
    }
    for (const auto& cue : a) {
        if (std::none_of(b.begin(), b.end(), [&](const SavedCue& other) {
                return cue.sameAs(other);
            })) {
            return true;
        }
    }
    return false;
}

QByteArray replaceCues(const QByteArray& file,
        const QList<SavedCue>& cues,
        const QList<SavedCue>& old) {
    const auto tags = tagsOf(file);
    if (!tags) {
        return {};
    }
    // Unchanged cues as they were, with their colours and comments
    QList<SavedCue> merged;
    for (const auto& cue : cues) {
        SavedCue entry = cue;
        for (const auto& previous : old) {
            if (cue.sameAs(previous)) {
                entry.entry = previous.entry;
                entry.entry2 = previous.entry2;
                entry.timeMillis = previous.timeMillis;
                entry.loopMillis = previous.loopMillis;
                break;
            }
        }
        merged.append(entry);
    }
    const int headerLength = static_cast<int>(read32(file, 4));
    QByteArray result = file.left(headerLength);
    bool plainDone = false;
    bool extendedDone = false;
    const bool hasExtended = std::any_of(tags->begin(), tags->end(), [](const Tag& tag) {
        return tag.fourcc == "PCO2";
    });
    QByteArray oldPlain[2];
    QByteArray oldExtended[2];
    for (const auto& tag : *tags) {
        const QByteArray body = file.mid(tag.start, tag.length);
        const int hot = read32(file, tag.start + 12) == kHotCueList ? 1 : 0;
        if (tag.fourcc == "PCOB") {
            oldPlain[hot] = body;
        } else if (tag.fourcc == "PCO2") {
            oldExtended[hot] = body;
        }
    }
    const auto writePlain = [&] {
        result += listTag(merged, true, false, oldPlain[1]);
        result += listTag(merged, false, false, oldPlain[0]);
        plainDone = true;
    };
    const auto writeExtended = [&] {
        result += listTag(merged, true, true, oldExtended[1]);
        result += listTag(merged, false, true, oldExtended[0]);
        extendedDone = true;
    };
    for (const auto& tag : *tags) {
        if (tag.fourcc == "PCOB") {
            if (!plainDone) {
                writePlain();
            }
            continue;
        }
        if (tag.fourcc == "PCO2") {
            if (!extendedDone) {
                writeExtended();
            }
            continue;
        }
        // Lists that were not there go before the waveforms
        if (!plainDone && tag.fourcc.startsWith("PW")) {
            writePlain();
        }
        if (hasExtended && !extendedDone && tag.fourcc.startsWith("PW")) {
            writeExtended();
        }
        result += file.mid(tag.start, tag.length);
    }
    if (!plainDone) {
        writePlain();
    }
    put32(&result, 8, static_cast<quint32>(result.size()));
    return result;
}

} // namespace rekordbox
} // namespace mixxx
