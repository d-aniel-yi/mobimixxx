#include "library/rekordbox/rekordboxexport.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QtEndian>

namespace mixxx::rekordbox {

namespace {

constexpr quint32 kTracksTable = 0;
constexpr int kFileHeaderTables = 0x1c;
constexpr int kTableSize = 16;
constexpr int kPageHeap = 0x28;
constexpr int kRowGroupSize = 0x24;
constexpr int kTrackRowId = 72;
constexpr int kTrackRowRating = 89;
constexpr int kTrackRowLength = 94;
constexpr int kMaxRating = 5;

const QString kTagListHeader = QStringLiteral("#mobimixxx tag list");

quint32 read32(const QByteArray& data, qsizetype at) {
    return qFromLittleEndian<quint32>(data.constData() + at);
}

quint16 read16(const QByteArray& data, qsizetype at) {
    return qFromLittleEndian<quint16>(data.constData() + at);
}

/// Where the row of track `trackId` starts in `pdb`, or -1
qsizetype findTrackRow(const QByteArray& pdb, quint32 trackId) {
    if (pdb.size() < kFileHeaderTables) {
        return -1;
    }
    const quint32 pageLength = read32(pdb, 4);
    const quint32 tables = read32(pdb, 8);
    if (pageLength < 512 || pageLength > 65536 ||
            pdb.size() < kFileHeaderTables + static_cast<qsizetype>(tables) * kTableSize) {
        return -1;
    }
    for (quint32 table = 0; table < tables; ++table) {
        const qsizetype at = kFileHeaderTables + table * kTableSize;
        if (read32(pdb, at) != kTracksTable) {
            continue;
        }
        quint32 page = read32(pdb, at + 8);
        const quint32 lastPage = read32(pdb, at + 12);
        // Each page once, in case the chain loops
        for (quint32 steps = 0; steps < 100000; ++steps) {
            const qsizetype pageStart = static_cast<qsizetype>(page) * pageLength;
            if (pageStart + pageLength > pdb.size()) {
                break;
            }
            const quint8 flags = static_cast<quint8>(pdb.at(pageStart + 0x1b));
            const bool dataPage = (flags & 0x40) == 0;
            if (dataPage && read32(pdb, pageStart + 8) == kTracksTable) {
                const quint32 bits = read32(pdb, pageStart + 0x18) & 0xffffff;
                const int rows = static_cast<int>(bits & 0x1fff);
                const int groups = rows > 0 ? (rows - 1) / 16 + 1 : 0;
                for (int group = 0; group < groups; ++group) {
                    const qsizetype base = pageStart + pageLength - group * kRowGroupSize;
                    const quint16 present = read16(pdb, base - 4);
                    for (int row = 0; row < 16; ++row) {
                        if (((present >> row) & 1) == 0) {
                            continue;
                        }
                        const qsizetype rowStart =
                                pageStart + kPageHeap + read16(pdb, base - 6 - 2 * row);
                        if (rowStart + kTrackRowLength > pageStart + pageLength) {
                            continue;
                        }
                        if (read32(pdb, rowStart + kTrackRowId) == trackId) {
                            return rowStart;
                        }
                    }
                }
            }
            if (page == lastPage) {
                break;
            }
            page = read32(pdb, pageStart + 12);
        }
    }
    return -1;
}

} // namespace

QString exportPdbPath(const QString& stickPath) {
    return stickPath + QStringLiteral("/PIONEER/rekordbox/export.pdb");
}

QString setTrackRating(QByteArray* pPdb, quint32 trackId, int rating) {
    if (rating < 0 || rating > kMaxRating) {
        return QStringLiteral("A rating is 0 to 5 stars");
    }
    const qsizetype row = findTrackRow(*pPdb, trackId);
    if (row < 0) {
        return QStringLiteral("The track is not in export.pdb");
    }
    (*pPdb)[row + kTrackRowRating] = static_cast<char>(rating);
    return {};
}

int trackRating(const QByteArray& pdb, quint32 trackId) {
    const qsizetype row = findTrackRow(pdb, trackId);
    return row < 0 ? -1 : static_cast<quint8>(pdb.at(row + kTrackRowRating));
}

QString tagListPath(const QString& stickPath) {
    return stickPath + QStringLiteral("/PIONEER/mobimixxx/taglist.m3u8");
}

QStringList readTagList(const QString& stickPath) {
    QFile file(tagListPath(stickPath));
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    const QDir folder = QFileInfo(file.fileName()).dir();
    QStringList locations;
    const auto lines = QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'));
    for (QString line : lines) {
        line = line.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#'))) {
            continue;
        }
        const QString location = QDir::cleanPath(folder.absoluteFilePath(line));
        // Only tracks that are on this stick
        if (location.startsWith(QDir::cleanPath(stickPath) + QLatin1Char('/')) &&
                !locations.contains(location) && locations.size() < kMaxTagListTracks) {
            locations.append(location);
        }
    }
    return locations;
}

QByteArray tagListFile(const QString& stickPath, const QStringList& locations) {
    QString text = QStringLiteral("#EXTM3U\n") + kTagListHeader + QLatin1Char('\n');
    const QString folder = QFileInfo(tagListPath(stickPath)).path();
    for (const auto& location : locations.mid(0, kMaxTagListTracks)) {
        text += QDir(folder).relativeFilePath(location) + QLatin1Char('\n');
    }
    return text.toUtf8();
}

QString historyPath(const QString& stickPath, const QDateTime& start) {
    return stickPath + QStringLiteral("/PIONEER/mobimixxx/history/HISTORY ") +
            start.toString(QStringLiteral("yyyy-MM-dd HHmm")) + QStringLiteral(".m3u8");
}

QByteArray historyFile(const QString& stickPath,
        const QString& filePath,
        const QStringList& locations) {
    Q_UNUSED(stickPath);
    QString text = QStringLiteral("#EXTM3U\n");
    const QString folder = QFileInfo(filePath).path();
    for (const auto& location : locations.mid(0, kMaxHistoryTracks)) {
        text += QDir(folder).relativeFilePath(location) + QLatin1Char('\n');
    }
    return text.toUtf8();
}

} // namespace mixxx::rekordbox
