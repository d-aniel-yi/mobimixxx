#pragma once

#include <QList>
#include <QString>
#include <QVariant>

#include "library/rekordbox/rekordboxexport.h"

struct sqlite3;

namespace mixxx::rekordbox {

/// mobimixxx: the OneLibrary database of a stick (exportLibrary.db), which
/// newer players read. Opened with SQLCipher (lib/sqlcipher) and the key in
/// onelibrarykey.h.
class OneLibrary {
  public:
    /// exportLibrary.db of the stick at `stickPath`, if it has one
    static QString pathOf(const QString& stickPath);

    /// Opens `file`; check isOpen()
    explicit OneLibrary(const QString& file, bool writable = false);
    ~OneLibrary();
    OneLibrary(const OneLibrary&) = delete;
    OneLibrary& operator=(const OneLibrary&) = delete;

    bool isOpen() const {
        return m_pDb != nullptr;
    }
    QString error() const {
        return m_error;
    }

    /// The rows of `sql`, each a list of its columns
    QList<QVariantList> select(const QString& sql, const QVariantList& arguments = {});
    /// Runs `sql`; returns an error or nothing
    QString run(const QString& sql, const QVariantList& arguments = {});

  private:
    sqlite3* m_pDb{nullptr};
    QString m_error;
};

/// Sets the rating of `contentId` (the track id, the same as in export.pdb)
/// in the OneLibrary database in `pDatabase` (the whole file). Returns an
/// error or nothing; on an error `pDatabase` is left as it was.
QString setOneLibraryRating(QByteArray* pDatabase, quint32 contentId, int rating);

/// The menu set up in an open OneLibrary database: its category and sort
/// tables, with the kinds of its menuItem table
StickMenu readOneLibraryMenu(OneLibrary* pLibrary);

/// A hot cue of a track, in a hot cue bank list
struct HotCueBankCue {
    quint32 contentId{0}; // the track id, the same as in export.pdb
    qint64 startMicros{0};
    QString comment;
    int colorCode{0}; // rekordbox's hot cue colour, 0 for none
};

/// The colour of rekordbox hot cue colour `code` (1 to 62), or -1 for none
int rekordboxHotCueColor(int code);

/// A hot cue bank list made in rekordbox: up to 16 hot cues from any tracks,
/// for a player's hot cue buttons. Only OneLibrary has them.
struct HotCueBank {
    int id{0};
    QString name;
    QList<HotCueBankCue> cues;
};

/// The hot cue bank lists of an open OneLibrary database, in rekordbox's
/// order (folders left out), each with its cues in order
QList<HotCueBank> readHotCueBanks(OneLibrary* pLibrary);


} // namespace mixxx::rekordbox
