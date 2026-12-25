#include "library/rekordbox/onelibrary.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QUrl>

#include "library/rekordbox/onelibrarykey.h"

// SQLCipher's SQLite, under its own names. It is a static library here: Mixxx's
// SQLite package may define SQLITE_API as a DLL import for the whole build.
#include "sqlcipher_names.h"
#ifdef SQLITE_API
#undef SQLITE_API
#endif
#define SQLITE_API
#include "sqlite3.h"

namespace mixxx::rekordbox {

namespace {

const QStringList kOneLibraryPaths = {
        QStringLiteral("PIONEER/rekordbox/exportLibrary.db"),
        QStringLiteral(".PIONEER/rekordbox/exportLibrary.db"),
};

/// Binds `arguments` to `pStatement`, from 1
void bind(sqlite3_stmt* pStatement, const QVariantList& arguments) {
    int index = 1;
    for (const auto& argument : arguments) {
        if (argument.isNull()) {
            sqlite3_bind_null(pStatement, index);
        } else if (argument.typeId() == QMetaType::Int ||
                argument.typeId() == QMetaType::UInt ||
                argument.typeId() == QMetaType::LongLong ||
                argument.typeId() == QMetaType::ULongLong ||
                argument.typeId() == QMetaType::Bool) {
            sqlite3_bind_int64(pStatement, index, argument.toLongLong());
        } else if (argument.typeId() == QMetaType::Double) {
            sqlite3_bind_double(pStatement, index, argument.toDouble());
        } else {
            const QByteArray text = argument.toString().toUtf8();
            sqlite3_bind_text(pStatement, index, text.constData(), static_cast<int>(text.size()), SQLITE_TRANSIENT);
        }
        ++index;
    }
}

} // namespace

// static
QString OneLibrary::pathOf(const QString& stickPath) {
    const QDir stick(stickPath);
    for (const auto& path : kOneLibraryPaths) {
        const QFileInfo file(stick.filePath(path));
        if (file.isFile()) {
            return file.filePath();
        }
    }
    return {};
}

OneLibrary::OneLibrary(const QString& file, bool writable) {
    // Read-only, it is opened as immutable: the database is in WAL mode, and
    // SQLite would otherwise make -shm and -wal files next to it on the stick
    QUrl url = QUrl::fromLocalFile(QFileInfo(file).absoluteFilePath());
    url.setQuery(writable ? QStringLiteral("mode=rw") : QStringLiteral("mode=ro&immutable=1"));
    const QByteArray path = url.toEncoded();
    sqlite3* pDb = nullptr;
    const int flags = (writable ? SQLITE_OPEN_READWRITE : SQLITE_OPEN_READONLY) | SQLITE_OPEN_URI;
    if (sqlite3_open_v2(path.constData(), &pDb, flags, nullptr) != SQLITE_OK) {
        m_error = QString::fromUtf8(pDb ? sqlite3_errmsg(pDb) : "cannot open");
        sqlite3_close(pDb);
        return;
    }
    m_pDb = pDb;
    // The key is a passphrase; SQLCipher 4's own settings, as rekordbox uses
    const QString keyError = run(
            QStringLiteral("PRAGMA key = '%1'").arg(oneLibraryKey()));
    if (!keyError.isEmpty() ||
            select(QStringLiteral("SELECT count(*) FROM sqlite_master")).isEmpty()) {
        m_error = keyError.isEmpty() ? QStringLiteral("the key does not open it") : keyError;
        sqlite3_close(m_pDb);
        m_pDb = nullptr;
    }
}

OneLibrary::~OneLibrary() {
    if (m_pDb) {
        sqlite3_close(m_pDb);
    }
}

QList<QVariantList> OneLibrary::select(const QString& sql, const QVariantList& arguments) {
    QList<QVariantList> rows;
    if (!m_pDb) {
        return rows;
    }
    sqlite3_stmt* pStatement = nullptr;
    const QByteArray query = sql.toUtf8();
    if (sqlite3_prepare_v2(m_pDb, query.constData(), -1, &pStatement, nullptr) != SQLITE_OK) {
        m_error = QString::fromUtf8(sqlite3_errmsg(m_pDb));
        return rows;
    }
    bind(pStatement, arguments);
    const int columns = sqlite3_column_count(pStatement);
    int step;
    while ((step = sqlite3_step(pStatement)) == SQLITE_ROW) {
        QVariantList row;
        row.reserve(columns);
        for (int column = 0; column < columns; ++column) {
            switch (sqlite3_column_type(pStatement, column)) {
            case SQLITE_INTEGER:
                row.append(static_cast<qlonglong>(sqlite3_column_int64(pStatement, column)));
                break;
            case SQLITE_FLOAT:
                row.append(sqlite3_column_double(pStatement, column));
                break;
            case SQLITE_NULL:
                row.append(QVariant());
                break;
            default:
                row.append(QString::fromUtf8(reinterpret_cast<const char*>(
                                                     sqlite3_column_text(pStatement, column)),
                        sqlite3_column_bytes(pStatement, column)));
                break;
            }
        }
        rows.append(row);
    }
    if (step != SQLITE_DONE) {
        m_error = QString::fromUtf8(sqlite3_errmsg(m_pDb));
    }
    sqlite3_finalize(pStatement);
    return rows;
}

QString OneLibrary::run(const QString& sql, const QVariantList& arguments) {
    if (!m_pDb) {
        return m_error;
    }
    sqlite3_stmt* pStatement = nullptr;
    const QByteArray query = sql.toUtf8();
    if (sqlite3_prepare_v2(m_pDb, query.constData(), -1, &pStatement, nullptr) != SQLITE_OK) {
        return QString::fromUtf8(sqlite3_errmsg(m_pDb));
    }
    bind(pStatement, arguments);
    int step;
    while ((step = sqlite3_step(pStatement)) == SQLITE_ROW) {
    }
    sqlite3_finalize(pStatement);
    return step == SQLITE_DONE ? QString() : QString::fromUtf8(sqlite3_errmsg(m_pDb));
}

QString setOneLibraryRating(QByteArray* pDatabase, quint32 contentId, int rating) {
    if (rating < 0 || rating > 5) {
        return QStringLiteral("A rating is 0 to 5 stars");
    }
    // Changed in a copy on this computer; the stick gets the whole file back
    QTemporaryDir folder;
    if (!folder.isValid()) {
        return QStringLiteral("No room for a copy of exportLibrary.db");
    }
    const QString copy = folder.filePath(QStringLiteral("exportLibrary.db"));
    {
        QFile file(copy);
        if (!file.open(QIODevice::WriteOnly) || file.write(*pDatabase) != pDatabase->size()) {
            return QStringLiteral("Cannot copy exportLibrary.db");
        }
    }
    {
        OneLibrary library(copy, true);
        if (!library.isOpen()) {
            return QStringLiteral("Cannot open exportLibrary.db: %1").arg(library.error());
        }
        const auto found = library.select(
                QStringLiteral("SELECT count(*) FROM content WHERE content_id = ?"),
                {contentId});
        if (found.isEmpty() || found.first().value(0).toInt() != 1) {
            return QStringLiteral("The track is not in exportLibrary.db");
        }
        if (const QString error = library.run(
                    QStringLiteral("UPDATE content SET rating = ? WHERE content_id = ?"),
                    {rating, contentId});
                !error.isEmpty()) {
            return error;
        }
    }
    QFile file(copy);
    if (!file.open(QIODevice::ReadOnly)) {
        return QStringLiteral("Cannot read the changed copy");
    }
    *pDatabase = file.readAll();
    return {};
}

StickMenu readOneLibraryMenu(OneLibrary* pLibrary) {
    StickMenu menu;
    if (!pLibrary || !pLibrary->isOpen()) {
        return menu;
    }
    const auto categories = pLibrary->select(QStringLiteral(
            "SELECT m.kind FROM category c JOIN menuItem m "
            "ON m.menuItem_id = c.menuItem_id "
            "WHERE c.isVisible = 1 AND c.sequenceNo > 0 ORDER BY c.sequenceNo"));
    for (const auto& row : categories) {
        menu.categories.append(row.value(0).toInt());
    }
    const auto column = pLibrary->select(QStringLiteral(
            "SELECT m.kind FROM sort s JOIN menuItem m "
            "ON m.menuItem_id = s.menuItem_id "
            "WHERE s.isSelectedAsSubColumn = 1 LIMIT 1"));
    if (!column.isEmpty()) {
        menu.subColumn = column.first().value(0).toInt();
    }
    return menu;
}

int rekordboxHotCueColor(int code) {
    // rekordbox's hot cue colours, as listed in Beat Link's CueList
    // (Deep Symmetry, EPL 2.0)
    static constexpr int kColors[] = {
    0x305AFF, 0x5073FF, 0x508CFF, 0x50A0FF, 0x50B4FF, 0x50B0F2, 0x50AEE8, 0x45ACDB,
    0x00E0FF, 0x19DAF0, 0x32D2E6, 0x21B4B9, 0x20AAA0, 0x1FA392, 0x19A08C, 0x14A584,
    0x14AA7D, 0x10B176, 0x30D26E, 0x37DE5A, 0x3CEB50, 0x28E214, 0x7DC13D, 0x8CC832,
    0x9BD723, 0xA5E116, 0xA5DC0A, 0xAAD208, 0xB4C805, 0xB4BE04, 0xBAB404, 0xC3AF04,
    0xE1AA00, 0xFFA000, 0xFF9600, 0xFF8C00, 0xFF7500, 0xE0641B, 0xE0461E, 0xE0301E,
    0xE02823, 0xE62828, 0xFF376F, 0xFF2D6F, 0xFF127B, 0xF51E8C, 0xEB2DA0, 0xE637B4,
    0xDE44CF, 0xDE448D, 0xE630B4, 0xE619DC, 0xE600FF, 0xDC00FF, 0xCC00FF, 0xB432FF,
    0xB93CFF, 0xC542FF, 0xAA5AFF, 0xAA72FF, 0x8272FF, 0x6473FF,
    };
    return code >= 1 && code <= static_cast<int>(std::size(kColors)) ? kColors[code - 1] : -1;
}

QList<HotCueBank> readHotCueBanks(OneLibrary* pLibrary) {
    constexpr int kMaxCues = 16;
    QList<HotCueBank> banks;
    if (!pLibrary || !pLibrary->isOpen()) {
        return banks;
    }
    // A list with lists in it is a folder; only lists hold cues
    const auto lists = pLibrary->select(QStringLiteral(
            "SELECT b.hotCueBankList_id, b.name FROM hotCueBankList b "
            "WHERE NOT EXISTS (SELECT 1 FROM hotCueBankList c "
            "WHERE c.hotCueBankList_id_parent = b.hotCueBankList_id) "
            "ORDER BY b.sequenceNo, b.hotCueBankList_id"));
    for (const auto& list : lists) {
        HotCueBank bank;
        bank.id = list.value(0).toInt();
        bank.name = list.value(1).toString();
        const auto cues = pLibrary->select(QStringLiteral(
                "SELECT c.content_id, c.inUsec, c.cueComment, c.colorTableIndex "
                "FROM hotCueBankList_cue b "
                "JOIN cue c ON c.cue_id = b.cue_id "
                "WHERE b.hotCueBankList_id = ? ORDER BY b.sequenceNo"),
                {bank.id});
        for (const auto& cue : cues) {
            if (bank.cues.size() >= kMaxCues) {
                break;
            }
            bank.cues.append({static_cast<quint32>(cue.value(0).toLongLong()),
                    cue.value(1).toLongLong(),
                    cue.value(2).toString(),
                    cue.value(3).toInt()});
        }
        banks.append(bank);
    }
    return banks;
}

} // namespace mixxx::rekordbox
