#include "library/rekordbox/rekordboxphrases.h"

#include <rekordbox_anlz.h>

#include <QFileInfo>
#include <QHash>
#include <QMutex>
#include <QtDebug>
#include <algorithm>
#include <exception>
#include <fstream>

namespace mixxx {
namespace rekordbox {

namespace {

std::ifstream openFile(const QString& path) {
#ifdef __WINDOWS__
    return std::ifstream(path.toStdWString(), std::ifstream::binary);
#else
    return std::ifstream(path.toStdString(), std::ifstream::binary);
#endif
}

std::vector<double> readBeatSeconds(const QString& path, int timingOffsetMillis) {
    std::vector<double> seconds;
    auto ifs = openFile(path);
    kaitai::kstream ks(&ifs);
    rekordbox_anlz_t anlz(&ks);
    for (const auto& section : *anlz.sections()) {
        if (section->fourcc() != rekordbox_anlz_t::SECTION_TAGS_BEAT_GRID) {
            continue;
        }
        auto* pTag = static_cast<rekordbox_anlz_t::beat_grid_tag_t*>(section->body());
        for (const auto& beat : *pTag->beats()) {
            seconds.push_back((static_cast<double>(beat->time()) - timingOffsetMillis) / 1000.0);
        }
        break;
    }
    return seconds;
}

struct PhraseType {
    PhraseKind kind;
    QString name;
};

PhraseType phraseType(int mood, int id, int k1, int k2, int k3) {
    constexpr int kHigh = 1;
    constexpr int kLow = 3;
    if (mood == kHigh) {
        switch (id) {
        case 1:
            return {PhraseKind::Intro, QStringLiteral("INTRO %1").arg(k1 ? 1 : 2)};
        case 2:
            return {PhraseKind::Up,
                    QStringLiteral("UP %1").arg(k2 ? (k3 ? 0 : 3) : (k3 ? 2 : 1))};
        case 3:
            return {PhraseKind::Down, QStringLiteral("DOWN")};
        case 5:
            return {PhraseKind::Chorus, QStringLiteral("CHORUS %1").arg(k1 ? 1 : 2)};
        default:
            return {PhraseKind::Outro, QStringLiteral("OUTRO %1").arg(k1 ? 1 : 2)};
        }
    }
    switch (id) {
    case 1:
        return {PhraseKind::Intro, QStringLiteral("INTRO")};
    case 8:
        return {PhraseKind::Bridge, QStringLiteral("BRIDGE")};
    case 9:
        return {PhraseKind::Chorus, QStringLiteral("CHORUS")};
    case 10:
        return {PhraseKind::Outro, QStringLiteral("OUTRO")};
    default:
        // Two to seven. The low mood has three variants each of two verses.
        return {PhraseKind::Verse,
                QStringLiteral("VERSE %1").arg(mood == kLow ? (id < 5 ? 1 : 2) : id - 1)};
    }
}

Phrases read(const QString& anlzPath, int timingOffsetMillis) {
    const QString extPath = anlzPath.left(anlzPath.length() - 3) + QStringLiteral("EXT");
    if (!QFileInfo(extPath).isFile() || !QFileInfo(anlzPath).isFile()) {
        return {};
    }
    auto ifs = openFile(extPath);
    kaitai::kstream ks(&ifs);
    rekordbox_anlz_t anlz(&ks);
    for (const auto& section : *anlz.sections()) {
        if (section->fourcc() != rekordbox_anlz_t::SECTION_TAGS_SONG_STRUCTURE) {
            continue;
        }
        const std::vector<double> beats = readBeatSeconds(anlzPath, timingOffsetMillis);
        if (beats.empty()) {
            return {};
        }
        // Beats are counted from one
        const auto secondsAt = [&beats](int beat) {
            const int last = static_cast<int>(beats.size());
            return beats[std::clamp(beat, 1, last) - 1];
        };
        auto* pBody = static_cast<rekordbox_anlz_t::song_structure_tag_t*>(
                section->body())
                              ->body();
        const int mood = static_cast<int>(pBody->mood());
        Phrases phrases;
        for (const auto& entry : *pBody->entries()) {
            int id = 0;
            // Which of the three classes it is depends on the mood. All of
            // them hold just the number.
            if (mood == 1) {
                id = static_cast<rekordbox_anlz_t::phrase_high_t*>(entry->kind())->id();
            } else if (mood == 3) {
                id = static_cast<rekordbox_anlz_t::phrase_low_t*>(entry->kind())->id();
            } else {
                id = static_cast<rekordbox_anlz_t::phrase_mid_t*>(entry->kind())->id();
            }
            const auto type = phraseType(mood, id, entry->k1(), entry->k2(), entry->k3());
            const double start = secondsAt(entry->beat());
            if (!phrases.empty()) {
                phrases.back().endSeconds = start;
            }
            phrases.push_back({start, start, type.kind, type.name});
        }
        if (!phrases.empty()) {
            phrases.back().endSeconds = secondsAt(pBody->end_beat());
        }
        return phrases;
    }
    return {};
}

QMutex s_mutex;
QHash<QString, std::shared_ptr<const Phrases>> s_phrases;

} // namespace

Phrases readPhrases(const QString& anlzPath, int timingOffsetMillis) {
    try {
        return read(anlzPath, timingOffsetMillis);
    } catch (const std::exception& e) {
        qWarning() << "Failed to read the phrases next to" << anlzPath << e.what();
        return {};
    }
}

void setPhrases(const QString& trackLocation, Phrases phrases) {
    const QMutexLocker locker(&s_mutex);
    if (phrases.empty()) {
        s_phrases.remove(trackLocation);
    } else {
        s_phrases.insert(trackLocation, std::make_shared<const Phrases>(std::move(phrases)));
    }
}

std::shared_ptr<const Phrases> phrasesOf(const QString& trackLocation) {
    const QMutexLocker locker(&s_mutex);
    return s_phrases.value(trackLocation);
}

} // namespace rekordbox
} // namespace mixxx
