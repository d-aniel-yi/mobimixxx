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
