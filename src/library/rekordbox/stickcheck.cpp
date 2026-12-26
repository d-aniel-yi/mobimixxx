#include "library/rekordbox/stickcheck.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QStorageInfo>
#include <QtEndian>
#include <cmath>

#include "library/rekordbox/rekordboxstems.h"

namespace mixxx {
namespace rekordbox {

namespace {

// Room to keep free: a backup and a new copy of each database, and the cue
// files of a night's tracks
constexpr qint64 kSpareBytes = 64LL * 1024 * 1024;
// A stem file this many seconds from its track is for another version of it
constexpr double kStemSlackSeconds = 2.0;

QString nameOf(const StickCheckTrack& track) {
    if (track.title.isEmpty()) {
        return QFileInfo(track.location).fileName();
    }
    return track.artist.isEmpty() ? track.title : track.artist + QStringLiteral(" - ") + track.title;
}

QByteArray readAll(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return file.readAll();
}

bool readable(const QString& path) {
    QFile file(path);
    return file.size() > 0 && file.open(QIODevice::ReadOnly) && !file.read(4096).isEmpty();
}

/// The boxes of an MP4 part: type and where its content starts and ends
void walkBoxes(QFile& file, qint64 from, qint64 to, Mp4Summary* pSummary, int depth) {
    qint64 at = from;
    while (at + 8 <= to && depth < 6) {
        file.seek(at);
        const QByteArray head = file.read(16);
        if (head.size() < 8) {
            return;
        }
        qint64 size = qFromBigEndian<quint32>(head.constData());
        const QByteArray type = head.mid(4, 4);
        qint64 headSize = 8;
        if (size == 1 && head.size() >= 16) {
            size = static_cast<qint64>(qFromBigEndian<quint64>(head.constData() + 8));
            headSize = 16;
        } else if (size == 0) {
            size = to - at;
        }
        if (size < headSize || at + size > to) {
            return;
        }
        if (type == "moov") {
            walkBoxes(file, at + headSize, at + size, pSummary, depth + 1);
        } else if (type == "trak") {
            ++pSummary->tracks;
        } else if (type == "mvhd") {
            file.seek(at + headSize);
            const QByteArray body = file.read(32);
            if (body.size() >= 20) {
                const bool wide = body.at(0) == 1;
                const char* const p = body.constData();
                const quint32 scale = qFromBigEndian<quint32>(p + (wide ? 20 : 12));
                const quint64 length = wide && body.size() >= 32
                        ? qFromBigEndian<quint64>(p + 24)
                        : qFromBigEndian<quint32>(p + 16);
                if (scale > 0) {
                    pSummary->seconds = static_cast<double>(length) / scale;
                }
            }
        }
        at += size;
    }
}

} // namespace

Mp4Summary readMp4Summary(const QString& path) {
    Mp4Summary summary;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return summary;
    }
    walkBoxes(file, 0, file.size(), &summary, 0);
    return summary;
}

int StickCheckReport::problems() const {
    return static_cast<int>(missing.size() + unreadable.size() + noAnalysis.size() +
                   noGrid.size() + noWaveform.size() + stems.size() + database.size()) +
            (lowSpace() ? 1 : 0);
}

QString StickCheckReport::text() const {
    QStringList lines;
    const auto mb = [](qint64 bytes) {
        return QString::number(std::llround(bytes / (1024.0 * 1024.0)));
    };
    lines.append(problems() == 0
                    ? QObject::tr("%1 tracks checked: ready to play.").arg(tracks)
                    : QObject::tr("%1 tracks checked: %2 to look at.").arg(tracks).arg(problems()));
    if (freeBytes >= 0) {
        lines.append(lowSpace()
                        ? QObject::tr("Free space: %1 MB, less than the %2 MB that writing back needs.")
                                  .arg(mb(freeBytes), mb(neededBytes))
                        : QObject::tr("Free space: %1 MB.").arg(mb(freeBytes)));
    }
    const auto section = [&lines](const QString& heading, const QStringList& items) {
        if (items.isEmpty()) {
            return;
        }
        lines.append(QString());
        lines.append(QStringLiteral("%1 (%2)").arg(heading).arg(items.size()));
        for (const auto& item : items) {
            lines.append(QStringLiteral("  ") + item);
        }
    };
    section(QObject::tr("Database"), database);
    section(QObject::tr("Missing files: will not load"), missing);
    section(QObject::tr("Files that cannot be read: will not load"), unreadable);
    section(QObject::tr("No analysis from rekordbox: no grid, waveform or cues"), noAnalysis);
    section(QObject::tr("No beat grid from rekordbox: no SYNC, QUANTIZE or BEAT JUMP on a player"), noGrid);
    section(QObject::tr("No waveform from rekordbox: none on a player (mobimixxx draws its own)"), noWaveform);
    section(QObject::tr("Stem files that are broken or do not match their track"), stems);
    section(QObject::tr("Stem files with no track (not a problem)"), unusedStems);
    return lines.join(QLatin1Char('\n'));
}

StickCheckReport checkStick(const QString& stickPath, const QList<StickCheckTrack>& tracks) {
    StickCheckReport report;
    report.stick = stickPath;
    report.tracks = static_cast<int>(tracks.size());
    const QDir stick(stickPath);

    // The databases, which writing back replaces whole
    const QString pdb = stick.filePath(QStringLiteral("PIONEER/rekordbox/export.pdb"));
    const QString oneLibrary = stick.filePath(QStringLiteral("PIONEER/rekordbox/exportLibrary.db"));
    if (!QFileInfo::exists(pdb) && !QFileInfo::exists(oneLibrary)) {
        report.database.append(QObject::tr("No export.pdb or exportLibrary.db: export the stick again from rekordbox"));
    }
    for (const auto& file : {pdb, oneLibrary}) {
        if (QFileInfo::exists(file) && !readable(file)) {
            report.database.append(QObject::tr("%1 cannot be read").arg(QFileInfo(file).fileName()));
        }
    }
    report.neededBytes = kSpareBytes + 2 * (QFileInfo(pdb).size() + QFileInfo(oneLibrary).size());
    const QStorageInfo storage(stickPath);
    if (storage.isValid()) {
        report.freeBytes = storage.bytesAvailable();
    }

    // Each track: its file, then rekordbox's analysis of it
    QHash<QString, const StickCheckTrack*> byName;
    for (const auto& track : tracks) {
        const QString name = nameOf(track);
        byName.insert(QFileInfo(track.location).completeBaseName().toLower(), &track);
        if (!QFileInfo::exists(track.location)) {
            report.missing.append(name);
            continue;
        }
        if (!readable(track.location)) {
            report.unreadable.append(name);
            continue;
        }
        const QString dat = track.analyzePath;
        if (dat.isEmpty() || !QFileInfo::exists(dat)) {
            report.noAnalysis.append(name);
            continue;
        }
        const QByteArray datBytes = readAll(dat);
        QString ext = dat;
        ext.replace(ext.size() - 3, 3, QStringLiteral("EXT"));
        const QByteArray extBytes = readAll(ext);
        if (!datBytes.contains("PQTZ") && !extBytes.contains("PQT2")) {
            report.noGrid.append(name);
        }
        if (!datBytes.contains("PWAV") && !extBytes.contains("PWV3") &&
                !extBytes.contains("PWV5")) {
            report.noWaveform.append(name);
        }
    }

    // Stem files: each should be a stem (five tracks) as long as its track
    const QDir stems(stick.filePath(kStemDirectory));
    if (stems.exists()) {
        QDirIterator it(stems.path(), QDir::Files | QDir::Readable, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString path = it.next();
            QString name = it.fileName().toLower();
            if (!name.endsWith(QStringLiteral(".stem.mp4")) && !name.endsWith(QStringLiteral(".stem.m4a"))) {
                continue;
            }
            name.chop(9);
            const StickCheckTrack* pTrack = byName.value(name);
            if (!pTrack) {
                report.unusedStems.append(it.fileName());
                continue;
            }
            const Mp4Summary summary = readMp4Summary(path);
            if (summary.seconds < 0) {
                report.stems.append(QObject::tr("%1: cannot be read").arg(it.fileName()));
            } else if (summary.tracks < 5) {
                report.stems.append(QObject::tr("%1: not a stem file (%2 audio parts of the 5 a stem has)")
                                            .arg(it.fileName())
                                            .arg(summary.tracks));
            } else if (pTrack->durationSeconds > 0 &&
                    std::abs(summary.seconds - pTrack->durationSeconds) > kStemSlackSeconds) {
                report.stems.append(QObject::tr("%1: %2 s long, its track %3 s")
                                            .arg(it.fileName())
                                            .arg(std::lround(summary.seconds))
                                            .arg(pTrack->durationSeconds));
            }
        }
    }
    for (auto* pList : {&report.missing, &report.unreadable, &report.noAnalysis,
                 &report.noGrid, &report.noWaveform, &report.stems, &report.unusedStems}) {
        pList->sort(Qt::CaseInsensitive);
    }
    return report;
}

} // namespace rekordbox
} // namespace mixxx
