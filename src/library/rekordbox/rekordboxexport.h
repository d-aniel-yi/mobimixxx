#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QString>
#include <QStringList>

/// mobimixxx: small changes to what a rekordbox stick holds besides the
/// analysis files.
namespace mixxx::rekordbox {

/// export.pdb of a stick
QString exportPdbPath(const QString& stickPath);

/// Sets the rating (0 to 5 stars) of track `trackId` in the export.pdb in
/// `pdb`. The row keeps its size, so only that byte changes. Returns an error
/// or nothing.
QString setTrackRating(QByteArray* pPdb, quint32 trackId, int rating);

/// The rating of track `trackId` in `pdb`, or -1 if it is not there
int trackRating(const QByteArray& pdb, quint32 trackId);

/// How a stick's owner set up browsing in rekordbox (Preferences > Device):
/// the categories of the top menu in order, and the column shown beside the
/// title. Both use rekordbox's numbers for menu items (0x80 GENRE, 0x81
/// ARTIST, ... as in the "columns" table of export.pdb and OneLibrary's
/// menuItem.kind).
struct StickMenu {
    QList<int> categories;
    int subColumn{0};
    bool isValid() const {
        return !categories.isEmpty();
    }
};
namespace menu {
constexpr int kGenre = 0x80;
constexpr int kArtist = 0x81;
constexpr int kAlbum = 0x82;
constexpr int kTrack = 0x83;
constexpr int kPlaylist = 0x84;
constexpr int kBpm = 0x85;
constexpr int kRating = 0x86;
constexpr int kYear = 0x87;
constexpr int kRemixer = 0x88;
constexpr int kLabel = 0x89;
constexpr int kOriginalArtist = 0x8a;
constexpr int kDateAdded = 0x8c;
constexpr int kColor = 0x8e;
constexpr int kFolder = 0x90;
constexpr int kFileName = 0x94;
constexpr int kPlayCount = 0x97;
constexpr int kHotCueBank = 0x98;
constexpr int kKey = 0x8b;
constexpr int kTime = 0x92;
constexpr int kBitrate = 0x93;
constexpr int kSearch = 0x91;
constexpr int kHistory = 0x95;
constexpr int kComments = 0x96;
constexpr int kMatching = 0xaa;
} // namespace menu

/// The menu set up in the export.pdb in `pdb`, from its tables 16 (menu
/// items), 17 (categories) and 18 (sort orders, one marked as the column)
StickMenu readStickMenu(const QByteArray& pdb);

/// A player keeps one tag list per stick, of up to this many tracks
constexpr int kMaxTagListTracks = 100;
/// And a history of up to this many
constexpr int kMaxHistoryTracks = 999;

/// Where the tag list of a stick is kept
QString tagListPath(const QString& stickPath);
/// The tracks of the tag list file on a stick, as full paths
QStringList readTagList(const QString& stickPath);
/// The tag list file for `locations` (full paths on the stick)
QByteArray tagListFile(const QString& stickPath, const QStringList& locations);

/// Adds a history playlist of `trackIds` (in the order played) to the
/// export.pdb in `pPdb`, as a player does: the next "HISTORY nnn" in the
/// history playlists and its entries, which rekordbox imports. Only rows and
/// free pages are added; nothing else in the file changes. Returns an error
/// or nothing; on an error `pPdb` is left as it was.
QString addHistoryPlaylist(QByteArray* pPdb, const QList<quint32>& trackIds, QString* pName);

/// Where the history of a session that started at `start` goes
QString historyPath(const QString& stickPath, const QDateTime& start);
/// A playlist (M3U8, paths relative to the file) of `locations`
QByteArray historyFile(const QString& stickPath,
        const QString& filePath,
        const QStringList& locations);

} // namespace mixxx::rekordbox
