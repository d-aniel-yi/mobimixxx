#include "library/rekordbox/rekordboxexport.h"

#include <QDir>
#include <algorithm>
#include <QFile>
#include <QFileInfo>
#include <QHash>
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

// The pages and tables of export.pdb, as players write them. Each table is a
// chain of pages: an index page first, then data pages, and the last data page
// points at a spare page (the table's "empty candidate") that the next data
// page of the table is made from.
constexpr quint32 kHistoryPlaylistsTable = 11;
constexpr quint32 kHistoryEntriesTable = 12;
constexpr int kFileNextUnusedPage = 0x0c;
constexpr int kFileSequence = 0x14;
constexpr int kPageIndex = 0x04;
constexpr int kPageType = 0x08;
constexpr int kPageNext = 0x0c;
constexpr int kPageSequence = 0x10;
constexpr int kPageRowCounts = 0x18; // 13 bits offsets, 11 bits rows
constexpr int kPageFlags = 0x1b;
constexpr int kPageFree = 0x1c;
constexpr int kPageUsed = 0x1e;
constexpr int kPageLastRowsAdded = 0x20;
constexpr int kPageLastRowAdded = 0x22;
constexpr quint8 kIndexPageFlag = 0x40;
constexpr quint8 kHistoryDataPageFlags = 0x34;
// The index page lists its data pages after a short header
constexpr int kIndexNextPage = kPageHeap + 4;
constexpr int kIndexCount = kPageHeap + 16;
constexpr int kIndexEntries = kPageHeap + 20;
constexpr int kRowsPerGroup = 16;
constexpr int kMaxOffsets = 0x1fff;

void write32(QByteArray* pData, qsizetype at, quint32 value) {
    qToLittleEndian(value, pData->data() + at);
}

void write16(QByteArray* pData, qsizetype at, quint16 value) {
    qToLittleEndian(value, pData->data() + at);
}

/// A table of the file: where its entry is, and its pages
struct Table {
    qsizetype entry{-1};
    quint32 emptyCandidate{0};
    quint32 first{0};
    quint32 last{0};
};

Table findTable(const QByteArray& pdb, quint32 type) {
    const quint32 tables = read32(pdb, 8);
    for (quint32 table = 0; table < tables; ++table) {
        const qsizetype at = kFileHeaderTables + table * kTableSize;
        if (read32(pdb, at) == type) {
            return {at, read32(pdb, at + 4), read32(pdb, at + 8), read32(pdb, at + 12)};
        }
    }
    return {};
}

/// The rows of a data page, present or deleted, by index
struct PageRows {
    int offsets{0};
    int present{0};
    int used{0};
};

PageRows pageRows(const QByteArray& pdb, qsizetype pageStart) {
    const quint32 bits = read32(pdb, pageStart + kPageRowCounts) & 0xffffff;
    return {static_cast<int>(bits & 0x1fff),
            static_cast<int>(bits >> 13),
            read16(pdb, pageStart + kPageUsed)};
}

/// Calls `visit` with the start of each row on the data pages of a table,
/// deleted ones too, and whether it is present
template<typename Visit>
void forEachRow(const QByteArray& pdb, quint32 pageLength, const Table& table, Visit visit) {
    quint32 page = table.first;
    for (int steps = 0; steps < 100000; ++steps) {
        const qsizetype pageStart = static_cast<qsizetype>(page) * pageLength;
        if (pageStart + pageLength > pdb.size()) {
            return;
        }
        if ((static_cast<quint8>(pdb.at(pageStart + kPageFlags)) & kIndexPageFlag) == 0) {
            const PageRows rows = pageRows(pdb, pageStart);
            for (int row = 0; row < rows.offsets; ++row) {
                const qsizetype base = pageStart + pageLength - (row / kRowsPerGroup) * kRowGroupSize;
                const bool present = (read16(pdb, base - 4) >> (row % kRowsPerGroup)) & 1;
                visit(pageStart + kPageHeap + read16(pdb, base - 6 - 2 * (row % kRowsPerGroup)),
                        present);
            }
        }
        if (page == table.last) {
            return;
        }
        page = read32(pdb, pageStart + kPageNext);
    }
}

/// Free bytes of a data page with `offsets` rows: the heap grows up, the
/// row index down, in groups of 16
int freeBytes(quint32 pageLength, int used, int offsets) {
    const int groups = offsets > 0 ? (offsets - 1) / kRowsPerGroup + 1 : 0;
    return static_cast<int>(pageLength) - kPageHeap - used - groups * kRowGroupSize;
}

/// Makes the spare page of `pTable` its next data page, and a new spare page
/// from the end of the file. Returns the new page, or 0.
quint32 addDataPage(QByteArray* pPdb, quint32 pageLength, quint32 type, Table* pTable, quint32 sequence) {
    QByteArray& pdb = *pPdb;
    const quint32 page = pTable->emptyCandidate;
    const quint32 spare = read32(pdb, kFileNextUnusedPage);
    if (page == 0 || spare <= page) {
        return 0;
    }
    // A page past the end of the file is blank; the file grows to hold it.
    // The spare page need not exist, as in files players write.
    const qsizetype needed = static_cast<qsizetype>(page + 1) * pageLength;
    if (pdb.size() < needed) {
        pdb.append(QByteArray(needed - pdb.size(), '\0'));
    }
    const qsizetype start = static_cast<qsizetype>(page) * pageLength;
    if (read32(pdb, start + kPageType) != 0 || read32(pdb, start + kPageIndex) != 0) {
        // Not a blank page; leave the file alone
        return 0;
    }
    write32(&pdb, start + kPageIndex, page);
    write32(&pdb, start + kPageType, type);
    write32(&pdb, start + kPageNext, spare);
    write32(&pdb, start + kPageSequence, sequence);
    pdb[start + kPageFlags] = static_cast<char>(kHistoryDataPageFlags);
    write16(&pdb, start + kPageFree, static_cast<quint16>(pageLength - kPageHeap));
    // The index page lists it
    const qsizetype index = static_cast<qsizetype>(pTable->first) * pageLength;
    const quint16 count = read16(pdb, index + kIndexCount);
    const qsizetype entry = index + kIndexEntries + 4 * count;
    if ((static_cast<quint8>(pdb.at(index + kPageFlags)) & kIndexPageFlag) == 0 ||
            entry + 4 > index + pageLength - kRowGroupSize) {
        return 0;
    }
    if (count == 0) {
        write32(&pdb, index + kIndexNextPage, page);
    }
    write32(&pdb, entry, page << 3);
    write16(&pdb, index + kIndexCount, count + 1);
    write32(&pdb, index + kPageSequence, sequence);
    // The last data page went on to the spare page already; now it is a
    // data page, and the new spare page follows it
    pTable->last = page;
    pTable->emptyCandidate = spare;
    write32(&pdb, pTable->entry + 4, spare);
    write32(&pdb, pTable->entry + 12, page);
    write32(&pdb, kFileNextUnusedPage, spare + 1);
    return page;
}

/// Adds `rows` (each a whole row) to the end of a table
bool appendRows(QByteArray* pPdb,
        quint32 pageLength,
        quint32 type,
        const QList<QByteArray>& rows,
        quint32 sequence) {
    QByteArray& pdb = *pPdb;
    Table table = findTable(pdb, type);
    if (table.entry < 0) {
        return false;
    }
    for (const auto& row : rows) {
        qsizetype pageStart = static_cast<qsizetype>(table.last) * pageLength;
        const bool dataPage = pageStart + pageLength <= pdb.size() &&
                (static_cast<quint8>(pdb.at(pageStart + kPageFlags)) & kIndexPageFlag) == 0;
        PageRows counts = dataPage ? pageRows(pdb, pageStart) : PageRows{};
        if (!dataPage || counts.offsets >= kMaxOffsets ||
                freeBytes(pageLength, counts.used + row.size(), counts.offsets + 1) < 0) {
            const quint32 page = addDataPage(&pdb, pageLength, type, &table, sequence);
            if (page == 0) {
                return false;
            }
            pageStart = static_cast<qsizetype>(page) * pageLength;
            counts = {};
        }
        // The row on the heap, its offset in the index
        pdb.replace(pageStart + kPageHeap + counts.used, row.size(), row);
        const int index = counts.offsets;
        const qsizetype base = pageStart + pageLength - (index / kRowsPerGroup) * kRowGroupSize;
        const int bit = index % kRowsPerGroup;
        write16(&pdb, base - 6 - 2 * bit, static_cast<quint16>(counts.used));
        write16(&pdb, base - 4, read16(pdb, base - 4) | (1 << bit));
        // The last row written of the page is marked, as players do
        for (int group = 0; group <= index / kRowsPerGroup; ++group) {
            write16(&pdb, pageStart + pageLength - group * kRowGroupSize - 2, 0);
        }
        write16(&pdb, base - 2, static_cast<quint16>(1 << bit));
        const int offsets = index + 1;
        const int present = counts.present + 1;
        const int used = counts.used + static_cast<int>(row.size());
        const quint32 bits = static_cast<quint32>(offsets) | (static_cast<quint32>(present) << 13);
        pdb[pageStart + kPageRowCounts] = static_cast<char>(bits & 0xff);
        pdb[pageStart + kPageRowCounts + 1] = static_cast<char>((bits >> 8) & 0xff);
        pdb[pageStart + kPageRowCounts + 2] = static_cast<char>((bits >> 16) & 0xff);
        const int groups = (offsets - 1) / kRowsPerGroup + 1;
        // Free as players count it: the index takes 2 bytes a row, 4 a group
        write16(&pdb,
                pageStart + kPageFree,
                static_cast<quint16>(static_cast<int>(pageLength) - kPageHeap - used -
                        2 * offsets - 4 * groups));
        write16(&pdb, pageStart + kPageUsed, static_cast<quint16>(used));
        write16(&pdb, pageStart + kPageLastRowsAdded, 1);
        write16(&pdb, pageStart + kPageLastRowAdded, static_cast<quint16>(index));
        write32(&pdb, pageStart + kPageSequence, sequence);
    }
    return true;
}

/// A short ASCII string of export.pdb
QByteArray shortString(const QString& text) {
    const QByteArray ascii = text.toLatin1();
    QByteArray string;
    string.append(static_cast<char>(((ascii.size() + 1) << 1) | 1));
    string.append(ascii);
    return string;
}

} // namespace

StickMenu readStickMenu(const QByteArray& pdb) {
    constexpr quint32 kMenuItemsTable = 16;
    constexpr quint32 kCategoriesTable = 17;
    constexpr quint32 kSortTable = 18;
    constexpr int kRowLength = 8;
    constexpr quint8 kSubColumn = 2;
    StickMenu menu;
    if (pdb.size() < kFileHeaderTables) {
        return menu;
    }
    const quint32 pageLength = read32(pdb, 4);
    if (pageLength < 512 || pageLength > 65536) {
        return menu;
    }
    const auto rowFits = [&pdb](qsizetype row) {
        return row >= 0 && row + kRowLength <= pdb.size();
    };
    // Menu item id to its kind
    QHash<int, int> kinds;
    const Table items = findTable(pdb, kMenuItemsTable);
    if (items.entry < 0) {
        return menu;
    }
    forEachRow(pdb, pageLength, items, [&](qsizetype row, bool present) {
        if (present && rowFits(row)) {
            kinds.insert(read16(pdb, row), read16(pdb, row + 2));
        }
    });
    // Categories: menu item, category, ?, visibility, position (0: not shown)
    QList<std::pair<int, int>> shown;
    const Table categories = findTable(pdb, kCategoriesTable);
    if (categories.entry >= 0) {
        forEachRow(pdb, pageLength, categories, [&](qsizetype row, bool present) {
            if (!present || !rowFits(row)) {
                return;
            }
            const int position = read16(pdb, row + 6);
            const int kind = kinds.value(read16(pdb, row), 0);
            if (position > 0 && kind != 0) {
                shown.append({position, kind});
            }
        });
    }
    std::sort(shown.begin(), shown.end());
    for (const auto& [position, kind] : shown) {
        menu.categories.append(kind);
    }
    // Sort orders: menu item, sort id, flags (2: the column), position
    const Table sorts = findTable(pdb, kSortTable);
    if (sorts.entry >= 0) {
        forEachRow(pdb, pageLength, sorts, [&](qsizetype row, bool present) {
            if (present && rowFits(row) &&
                    static_cast<quint8>(pdb.at(row + 4)) == kSubColumn) {
                menu.subColumn = kinds.value(read16(pdb, row), 0);
            }
        });
    }
    return menu;
}

QString addHistoryPlaylist(QByteArray* pPdb, const QList<quint32>& trackIds, QString* pName) {
    if (trackIds.isEmpty()) {
        return QStringLiteral("Nothing was played");
    }
    QByteArray pdb = *pPdb;
    if (pdb.size() < kFileHeaderTables) {
        return QStringLiteral("export.pdb is too short");
    }
    const quint32 pageLength = read32(pdb, 4);
    if (pageLength < 512 || pageLength > 65536 || pdb.size() % pageLength != 0) {
        return QStringLiteral("export.pdb has an unknown layout");
    }
    const Table playlists = findTable(pdb, kHistoryPlaylistsTable);
    const Table entries = findTable(pdb, kHistoryEntriesTable);
    if (playlists.entry < 0 || entries.entry < 0) {
        return QStringLiteral("export.pdb has no history tables");
    }
    // The next id, deleted rows included, and the next HISTORY number
    quint32 lastId = 0;
    int lastNumber = 0;
    forEachRow(pdb, pageLength, playlists, [&](qsizetype row, bool present) {
        lastId = std::max(lastId, read32(pdb, row));
        const quint8 length = static_cast<quint8>(pdb.at(row + 4));
        if (present && (length & 1) == 1) {
            const QString name = QString::fromLatin1(pdb.mid(row + 5, (length >> 1) - 1));
            if (name.startsWith(QStringLiteral("HISTORY "))) {
                lastNumber = std::max(lastNumber, name.mid(8).toInt());
            }
        }
    });
    const quint32 id = lastId + 1;
    const QString name = QStringLiteral("HISTORY %1").arg(lastNumber + 1, 3, 10, QLatin1Char('0'));
    QByteArray playlistRow(4, '\0');
    qToLittleEndian(id, playlistRow.data());
    playlistRow.append(shortString(name));
    while (playlistRow.size() % 4 != 0) {
        playlistRow.append('\0');
    }
    QList<QByteArray> entryRows;
    quint32 position = 0;
    for (const quint32 trackId : trackIds) {
        QByteArray entryRow(12, '\0');
        qToLittleEndian(trackId, entryRow.data());
        qToLittleEndian(id, entryRow.data() + 4);
        qToLittleEndian(++position, entryRow.data() + 8);
        entryRows.append(entryRow);
    }
    const quint32 sequence = read32(pdb, kFileSequence) + 1;
    if (!appendRows(&pdb, pageLength, kHistoryPlaylistsTable, {playlistRow}, sequence) ||
            !appendRows(&pdb, pageLength, kHistoryEntriesTable, entryRows, sequence)) {
        return QStringLiteral("export.pdb has no room the way players add it");
    }
    write32(&pdb, kFileSequence, sequence);
    *pPdb = pdb;
    if (pName) {
        *pName = name;
    }
    return {};
}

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
