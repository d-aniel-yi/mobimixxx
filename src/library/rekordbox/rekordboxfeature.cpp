#include "library/rekordbox/rekordboxfeature.h"

#include <mp3guessenc.h>
#include <rekordbox_anlz.h>
#include <rekordbox_pdb.h>

#include <QApplication>
#include <QDir>
#include <QMap>
#include <QMessageBox>
#include <QSettings>
#include <QString>
#include <QStringList>
#include <QTextCodec>
#include <QtDebug>
#include <algorithm>
#include <QFileInfo>
#include <QStandardPaths>
#include <QHeaderView>
#include <cstdint>

#include "control/controlobject.h"
#include "control/controlproxy.h"
#include "engine/engine.h"
#include "engine/readaheadmanager.h"
#include "library/dao/trackschema.h"
#include "library/library.h"
#include "library/library_decl.h"
#include "library/queryutil.h"
#include "library/rekordbox/rekordboxconstants.h"
#include "library/rekordbox/rekordboxcues.h"
#include "library/rekordbox/onelibrary.h"
#include "library/rekordbox/rekordboxexport.h"
#include "widget/choicepanel.h"
#include "util/ejectdrive.h"
#include "util/stickcache.h"
#include "library/starrating.h"
#include "library/rekordbox/rekordboxmysettings.h"
#include "library/rekordbox/rekordboxphrases.h"
#include "library/rekordbox/rekordboxpreview.h"
#include "library/rekordbox/rekordboxstems.h"
#include "library/rekordbox/rekordboxwaveform.h"
#include "library/trackcollection.h"
#include "library/trackcollectionmanager.h"
#include "library/treeitem.h"
#include "mixer/playerinfo.h"
#include "moc_rekordboxfeature.cpp"
#include "track/beats.h"
#include "track/cue.h"
#include "track/keyfactory.h"
#include "track/keyutils.h"
#include "track/track.h"
#include "util/color/color.h"
#include "util/db/dbconnectionpooled.h"
#include "util/db/dbconnectionpooler.h"
#include "util/defs.h"
#include "util/sandbox.h"
#include "waveform/waveform.h"
#include "widget/stickcheckpanel.h"
#include "widget/touchscroll.h"
#include "widget/wbrowsecategories.h"
#include "widget/wbrowselist.h"
#include "widget/wlibrary.h"
#include "widget/wlibrarysidebar.h"
#include "widget/wlibrarytextbrowser.h"
#include "widget/wplaylistbank.h"
#include "widget/wtracktableview.h"

#define IS_RECORDBOX_DEVICE "::isRecordboxDevice::"
#define IS_NOT_RECORDBOX_DEVICE "::isNotRecordboxDevice::"

namespace {

/// mobimixxx: with "browse_touch" off, touches and clicks on the lists of the
/// browse screen do nothing, so only the browse knob moves through them, as
/// on a player without a touch screen
class BrowseTouchFilter : public QObject {
  public:
    BrowseTouchFilter(ControlProxy* pTouch, QObject* pParent)
            : QObject(pParent),
              m_pTouch(pTouch) {
    }

  protected:
    bool eventFilter(QObject* pObject, QEvent* pEvent) override {
        switch (pEvent->type()) {
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonRelease:
        case QEvent::MouseButtonDblClick:
        case QEvent::MouseMove:
        case QEvent::TouchBegin:
        case QEvent::TouchUpdate:
        case QEvent::TouchEnd:
        case QEvent::Wheel:
            return m_pTouch->get() <= 0;
        default:
            return QObject::eventFilter(pObject, pEvent);
        }
    }

  private:
    ControlProxy* m_pTouch;
};

} // namespace

namespace {

const QString kRekordboxLibraryTable = QStringLiteral("rekordbox_library");
const QString kRekordboxPlaylistsTable = QStringLiteral("rekordbox_playlists");
const QString kRekordboxPlaylistTracksTable = QStringLiteral("rekordbox_playlist_tracks");

// depending on the filesystem of the external media, rekordbox seems
// to store its metadata in different paths:
const QStringList kPdbPaths = {
        QStringLiteral("PIONEER/rekordbox/export.pdb"),  // FAT32/exFat
        QStringLiteral(".PIONEER/rekordbox/export.pdb"), // HFS+ media
};
// mobimixxx: keep memory cues and loops off the 16 hot cue pads. They follow in
// the slots after the pads, where CUE/LOOP CALL on a controller finds them.
constexpr int kFirstMemoryCueIndex = 16;

// mobimixxx: lists of this session, stored next to the playlists of the sticks
constexpr int kTagListId = 1000001;
constexpr int kHistoryId = 1000002;
// The list of each deck for CONTINUE, from this id on
constexpr int kContinueId = 1000010;
constexpr int kCategoryId = 1000003;
// For finding the track of a hot cue bank pad
constexpr int kBankTrackId = 1000030;
constexpr int kBankDecks = 4;
// Ticks of the bank timer after a track loads before its jump
constexpr int kBankSettleTicks = 3;
const QString kArtworkPathColumn = QStringLiteral("artwork_path");
const QString kPreviewGroup = QStringLiteral("[PreviewDeck1]");
const QString kTagListName = QStringLiteral("mobimixxx tag list");
const QString kHistoryName = QStringLiteral("mobimixxx history");
const QString kCategoryName = QStringLiteral("mobimixxx category");
constexpr int kDevicePollMillis = 500;
// With a stick in, look for changes only this often, and leave it alone
// while it has music to deliver
constexpr int kPollsWithStick = 4;

/// Reads a whole file once, so that the system has it in memory and a slow
/// moment of the USB stick is not heard. Runs in a thread of its own.
void readAhead(const QString& location, const std::atomic<bool>& stopping) {
    constexpr qint64 kBlockBytes = 512 * 1024;
    constexpr qint64 kMaxBytes = 400 * 1024 * 1024;
    constexpr int kLoadMillis = 1500;
    // The deck itself goes first, also in between
    for (int waited = 0; waited < kLoadMillis && !stopping; waited += 50) {
        QThread::msleep(50);
    }
    QFile file(location);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Unbuffered)) {
        return;
    }
    QByteArray block(kBlockBytes, Qt::Uninitialized);
    for (qint64 total = 0; total < kMaxBytes && !stopping;) {
        const qint64 bytes = file.read(block.data(), block.size());
        if (bytes <= 0) {
            break;
        }
        total += bytes;
        QThread::msleep(15);
    }
}
const QString kPLaylistPathDelimiter = QStringLiteral("-->");

/// mobimixxx: a rekordbox stick has export.pdb, OneLibrary, or both
bool isRekordboxStick(const QString& devicePath);

QString findRekordboxPdbPath(const QString& devicePath) {
    const QDir deviceDir(devicePath);
    for (const auto& pdbPath : kPdbPaths) {
        const QFileInfo pdbFileInfo(deviceDir.filePath(pdbPath));
        if (pdbFileInfo.exists() && pdbFileInfo.isFile()) {
            return pdbFileInfo.filePath();
        }
    }
    return {};
}

bool isRekordboxStick(const QString& devicePath) {
    return !findRekordboxPdbPath(devicePath).isEmpty() ||
            !mixxx::rekordbox::OneLibrary::pathOf(devicePath).isEmpty();
}

enum class IDForColor : uint8_t {
    Pink = 1,
    Red,
    Orange,
    Yellow,
    Green,
    Aqua,
    Blue,
    Purple
};

constexpr mixxx::RgbColor kColorForIDPink(0xF870F8);
constexpr mixxx::RgbColor kColorForIDRed(0xF80000);
constexpr mixxx::RgbColor kColorForIDOrange(0xF8A030);
constexpr mixxx::RgbColor kColorForIDYellow(0xF8E331);
constexpr mixxx::RgbColor kColorForIDGreen(0x1EE000);
constexpr mixxx::RgbColor kColorForIDAqua(0x16C0F8);
constexpr mixxx::RgbColor kColorForIDBlue(0x0150F8);
constexpr mixxx::RgbColor kColorForIDPurple(0x9808F8);
constexpr mixxx::RgbColor kColorForIDNoColor(0x0);

struct memory_cue_loop_t {
    mixxx::audio::FramePos startPosition;
    mixxx::audio::FramePos endPosition;
    QString comment;
    mixxx::RgbColor::optional_t color;
};

bool createLibraryTable(QSqlDatabase& database, const QString& tableName) {
    qDebug() << "Creating Rekordbox library table: " << tableName;

    QSqlQuery query(database);
    query.prepare(
            "CREATE TABLE IF NOT EXISTS " + tableName +
            " ("
            "    id INTEGER PRIMARY KEY AUTOINCREMENT,"
            "    rb_id INTEGER,"
            "    artist TEXT,"
            "    title TEXT,"
            "    album TEXT,"
            "    year INTEGER,"
            "    genre TEXT,"
            "    tracknumber TEXT,"
            "    location TEXT UNIQUE,"
            "    comment TEXT,"
            "    duration INTEGER,"
            "    bitrate TEXT,"
            "    bpm FLOAT,"
            "    key TEXT,"
            "    key_id INTEGER,"
            "    rating INTEGER,"
            "    analyze_path TEXT,"
            "    artwork_path TEXT,"
            "    device TEXT,"
            "    color INTEGER,"
            // mobimixxx: for the less used browse categories
            "    label TEXT,"
            "    remixer TEXT,"
            "    original_artist TEXT,"
            "    date_added TEXT,"
            "    play_count INTEGER,"
            "    folder TEXT,"
            "    filename TEXT"
            ");");

    if (!query.exec()) {
        LOG_FAILED_QUERY(query);
        return false;
    }

    return true;
}

bool createPlaylistsTable(QSqlDatabase& database, const QString& tableName) {
    qDebug() << "Creating Rekordbox playlists table: " << tableName;

    QSqlQuery query(database);
    query.prepare(
            "CREATE TABLE IF NOT EXISTS " + tableName +
            " ("
            "    id INTEGER PRIMARY KEY,"
            "    name TEXT UNIQUE"
            ");");

    if (!query.exec()) {
        LOG_FAILED_QUERY(query);
        return false;
    }

    return true;
}

bool createPlaylistTracksTable(QSqlDatabase& database, const QString& tableName) {
    qDebug() << "Creating Rekordbox playlist tracks table: " << tableName;

    QSqlQuery query(database);
    query.prepare(
            "CREATE TABLE IF NOT EXISTS " + tableName +
            " ("
            "    id INTEGER PRIMARY KEY AUTOINCREMENT,"
            "    playlist_id INTEGER REFERENCES rekordbox_playlists(id),"
            "    track_id INTEGER REFERENCES rekordbox_library(id),"
            "    position INTEGER"
            ");");

    if (!query.exec()) {
        LOG_FAILED_QUERY(query);
        return false;
    }

    return true;
}

bool dropTable(QSqlDatabase& database, const QString& tableName) {
    qDebug() << "Dropping Rekordbox table: " << tableName;

    QSqlQuery query(database);
    query.prepare("DROP TABLE IF EXISTS " + tableName);

    if (!query.exec()) {
        LOG_FAILED_QUERY(query);
        return false;
    }

    return true;
}

// This function is executed in a separate thread other than the main thread
// The returned list owns the pointers, but we can't use a unique_ptr because
// the result is passed by a const reference inside QFuture and than copied
// to the main thread requiring a copy-able object.
// mobimixxx: the sticks that are plugged in now. Cheap enough to run often.
QStringList findRekordboxDevicePaths() {
    QStringList paths;
#if defined(__WINDOWS__)
    const auto drives = QDir::drives();
    for (const auto& drive : drives) {
        if (isRekordboxStick(drive.filePath())) {
            paths << drive.filePath();
        }
    }
#elif defined(__LINUX__)
    const QString user = QString::fromLocal8Bit(qgetenv("USER"));
    const QStringList roots = {QStringLiteral("/media"),
            QStringLiteral("/media/") + user,
            QStringLiteral("/run/media/") + user};
#else
    const QStringList roots = {QStringLiteral("/Volumes")};
#endif
#if !defined(__WINDOWS__)
    for (const auto& root : roots) {
        const auto devices = QDir(root).entryInfoList(QDir::AllDirs | QDir::NoDotAndDotDot);
        for (const auto& device : devices) {
            if (isRekordboxStick(device.filePath())) {
                paths << device.filePath();
            }
        }
    }
#endif
    return paths;
}

QList<TreeItem*> findRekordboxDevices() {
    QThread* thisThread = QThread::currentThread();
    thisThread->setPriority(QThread::LowPriority);

    QList<TreeItem*> foundDevices;

#if defined(__WINDOWS__)
    // Repopulate drive list
    QFileInfoList drives = QDir::drives();
    // show drive letters
    foreach (QFileInfo drive, drives) {
        // Using drive.filePath() instead of drive.canonicalPath() as it
        // freezes interface too much if there is a network share mounted
        // (drive letter assigned) but unavailable
        //
        // drive.canonicalPath() make a system call to the underlying filesystem
        // introducing delay if it is unreadable.
        // drive.filePath() doesn't make any access to the filesystem and consequently
        // shorten the delay

        if (isRekordboxStick(drive.filePath())) {
            QString displayPath = drive.filePath();
            if (displayPath.endsWith("/")) {
                displayPath.chop(1);
            }
            QList<QString> data;
            data << drive.filePath();
            data << IS_RECORDBOX_DEVICE;
            auto* pFoundDevice = new TreeItem(
                    std::move(displayPath),
                    QVariant(data));
            foundDevices << pFoundDevice;
        }
    }
#elif defined(__LINUX__)
    // To get devices on Linux, we look for directories under /media and
    // /run/media/$USER.
    QFileInfoList devices;

    // Add folders under /media to devices.
    devices += QDir(QStringLiteral("/media")).entryInfoList(QDir::AllDirs | QDir::NoDotAndDotDot);

    // Add folders under /media/$USER to devices.
    QDir mediaUserDir(QStringLiteral("/media/") + QString::fromLocal8Bit(qgetenv("USER")));
    devices += mediaUserDir.entryInfoList(
            QDir::AllDirs | QDir::NoDotAndDotDot);

    // Add folders under /run/media/$USER to devices.
    QDir runMediaUserDir(QStringLiteral("/run/media/") + QString::fromLocal8Bit(qgetenv("USER")));
    devices += runMediaUserDir.entryInfoList(
            QDir::AllDirs | QDir::NoDotAndDotDot);

    foreach (QFileInfo device, devices) {
        if (isRekordboxStick(device.filePath())) {
            auto* pFoundDevice = new TreeItem(
                    device.fileName(),
                    QVariant(QList<QString>{device.filePath(), IS_RECORDBOX_DEVICE}));
            foundDevices << pFoundDevice;
        }
    }
#else // __APPLE__
    QFileInfoList devices = QDir(QStringLiteral("/Volumes")).entryInfoList(QDir::AllDirs | QDir::NoDotAndDotDot);

    foreach (QFileInfo device, devices) {
        if (isRekordboxStick(device.filePath())) {
            QList<QString> data;
            data << device.filePath();
            data << IS_RECORDBOX_DEVICE;
            auto* pFoundDevice = new TreeItem(
                    device.fileName(),
                    QVariant(data));
            foundDevices << pFoundDevice;
        }
    }
#endif

    return foundDevices;
}

template<typename Base, typename T>
inline bool instanceof (const T* ptr) {
    return dynamic_cast<const Base*>(ptr) != nullptr;
}

QString fromUtf16LeString(const std::string& toConvert) {
    // Kaitai uses std::string as single container for all string encodings.
    return QTextCodec::codecForName("UTF-16LE")
            ->toUnicode(toConvert.data(), static_cast<int>(toConvert.length()));
}

QString fromUtf16BeString(const std::string& toConvert) {
    // Kaitai uses std::string as single container for all string encodings.
    int length = static_cast<int>(toConvert.length()) - 2; // strip off trailing nullbyte
    return QTextCodec::codecForName("UTF-16BE")->toUnicode(toConvert.data(), length);
}

// Functions getText and parseDeviceDB are roughly based on the following Java file:
// https://github.com/Deep-Symmetry/crate-digger/commit/f09fa9fc097a2a428c43245ddd542ac1370c1adc
// getText is needed because the strings in the PDB file "have a variety of obscure representations".

QString getText(rekordbox_pdb_t::device_sql_string_t* deviceString) {
    QString text;

    if (instanceof <rekordbox_pdb_t::device_sql_short_ascii_t>(deviceString->body())) {
        rekordbox_pdb_t::device_sql_short_ascii_t* shortAsciiString =
                static_cast<rekordbox_pdb_t::device_sql_short_ascii_t*>(deviceString->body());
        text = QString::fromStdString(shortAsciiString->text());
    } else if (instanceof <rekordbox_pdb_t::device_sql_long_ascii_t>(deviceString->body())) {
        rekordbox_pdb_t::device_sql_long_ascii_t* longAsciiString =
                static_cast<rekordbox_pdb_t::device_sql_long_ascii_t*>(deviceString->body());
        text = QString::fromStdString(longAsciiString->text());
    } else if (instanceof <rekordbox_pdb_t::device_sql_long_utf16le_t>(deviceString->body())) {
        rekordbox_pdb_t::device_sql_long_utf16le_t* longUtf16leString =
                static_cast<rekordbox_pdb_t::device_sql_long_utf16le_t*>(deviceString->body());
        text = fromUtf16LeString(longUtf16leString->text());
    }

    // Some strings read from Rekordbox *.PDB files contain random null characters
    // which if not removed cause Mixxx to crash when attempting to read file paths
    return text.remove(QChar('\x0'));
}

int createDevicePlaylist(QSqlDatabase& database, const QString& devicePath) {
    int playlistID = kInvalidPlaylistId;

    QSqlQuery queryInsertIntoDevicePlaylist(database);
    queryInsertIntoDevicePlaylist.prepare(
            "INSERT INTO " + kRekordboxPlaylistsTable +
            " (name) "
            "VALUES (:name)");

    queryInsertIntoDevicePlaylist.bindValue(":name", devicePath);

    if (!queryInsertIntoDevicePlaylist.exec()) {
        LOG_FAILED_QUERY(queryInsertIntoDevicePlaylist)
                << "devicePath: " << devicePath;
        return playlistID;
    }

    QSqlQuery idQuery(database);
    idQuery.prepare("select id from " + kRekordboxPlaylistsTable + " where name=:path");
    idQuery.bindValue(":path", devicePath);

    if (!idQuery.exec()) {
        LOG_FAILED_QUERY(idQuery)
                << "devicePath: " << devicePath;
        return playlistID;
    }

    while (idQuery.next()) {
        playlistID = idQuery.value(idQuery.record().indexOf("id")).toInt();
    }

    return playlistID;
}

mixxx::RgbColor colorFromID(int colorID) {
    switch (static_cast<IDForColor>(colorID)) {
    case IDForColor::Pink:
        return kColorForIDPink;
    case IDForColor::Red:
        return kColorForIDRed;
    case IDForColor::Orange:
        return kColorForIDOrange;
    case IDForColor::Yellow:
        return kColorForIDYellow;
    case IDForColor::Green:
        return kColorForIDGreen;
    case IDForColor::Aqua:
        return kColorForIDAqua;
    case IDForColor::Blue:
        return kColorForIDBlue;
    case IDForColor::Purple:
        return kColorForIDPurple;
    }
    return kColorForIDNoColor;
}

// mobimixxx: a track as both export.pdb and OneLibrary describe it
struct StickTrack {
    int rbId{0};
    QString title;
    QString artist;
    QString album;
    QString year;
    QString genre;
    QString location;
    float bpm{0};
    int bitrate{0};
    QString key;
    int duration{0};
    int rating{0};
    QString comment;
    QString trackNumber;
    QString analyzePath;
    QString artworkPath;
    int colorId{0};
    QString label;
    QString remixer;
    QString originalArtist;
    QString dateAdded;
    int playCount{0};
};

void insertTrack(
        QSqlDatabase& database,
        const StickTrack& track,
        QSqlQuery& query,
        QSqlQuery& queryInsertIntoDevicePlaylistTracks,
        const QString& device,
        int audioFilesCount);

void insertTrack(
        QSqlDatabase& database,
        rekordbox_pdb_t::track_row_t* track,
        QSqlQuery& query,
        QSqlQuery& queryInsertIntoDevicePlaylistTracks,
        QMap<uint32_t, QString>& artistsMap,
        QMap<uint32_t, QString>& albumsMap,
        QMap<uint32_t, QString>& genresMap,
        QMap<uint32_t, QString>& keysMap,
        QMap<uint32_t, QString>& artworkMap,
        const QMap<uint32_t, QString>& labelsMap,
        const QString& devicePath,
        const QString& device,
        int audioFilesCount) {
    StickTrack fields;
    fields.rbId = static_cast<int>(track->id());
    fields.title = getText(track->title());
    fields.artist = artistsMap[track->artist_id()];
    fields.album = albumsMap[track->album_id()];
    fields.year = QString::number(track->year());
    fields.genre = genresMap[track->genre_id()];
    fields.location = devicePath + getText(track->file_path());
    fields.bpm = static_cast<float>(track->tempo() / 100.0);
    fields.bitrate = static_cast<int>(track->bitrate());
    fields.key = keysMap[track->key_id()];
    fields.duration = static_cast<int>(track->duration());
    fields.rating = static_cast<int>(track->rating());
    fields.comment = getText(track->comment());
    fields.trackNumber = QString::number(track->track_number());
    fields.analyzePath = devicePath + getText(track->analyze_path());
    const QString artwork = artworkMap.value(track->artwork_id());
    fields.artworkPath = artwork.isEmpty() ? QString() : devicePath + artwork;
    fields.colorId = static_cast<int>(track->color_id());
    fields.label = labelsMap.value(track->label_id());
    fields.remixer = artistsMap.value(track->remixer_id());
    fields.originalArtist = artistsMap.value(track->original_artist_id());
    fields.dateAdded = getText(track->date_added());
    fields.playCount = static_cast<int>(track->play_count());
    insertTrack(database,
            fields,
            query,
            queryInsertIntoDevicePlaylistTracks,
            device,
            audioFilesCount);
}

void insertTrack(
        QSqlDatabase& database,
        const StickTrack& track,
        QSqlQuery& query,
        QSqlQuery& queryInsertIntoDevicePlaylistTracks,
        const QString& device,
        int audioFilesCount) {
    const int rbID = track.rbId;
    const QString& title = track.title;
    const QString& artist = track.artist;
    const QString& album = track.album;
    const QString& year = track.year;
    const QString& genre = track.genre;
    const QString& location = track.location;
    const float bpm = track.bpm;
    const int bitrate = track.bitrate;
    const QString& key = track.key;
    const int playtime = track.duration;
    const int rating = track.rating;
    const QString& comment = track.comment;
    const QString& tracknumber = track.trackNumber;
    const QString& anlzPath = track.analyzePath;

    query.bindValue(":rb_id", rbID);
    query.bindValue(":artist", artist);
    query.bindValue(":title", title);
    query.bindValue(":album", album);
    query.bindValue(":genre", genre);
    query.bindValue(":year", year);
    query.bindValue(":duration", playtime);
    query.bindValue(":location", location);
    query.bindValue(":rating", rating);
    query.bindValue(":comment", comment);
    query.bindValue(":tracknumber", tracknumber);
    query.bindValue(":key", key);
    // Store the semantic key alongside its Rekordbox spelling: it is what the
    // Key column is sorted by, and it lets the column be rendered in the
    // notation the user picked. Invalid keys fall back to the text above.
    query.bindValue(":key_id",
            static_cast<int>(KeyUtils::guessKeyFromText(key)));
    query.bindValue(":bpm", bpm);
    query.bindValue(":bitrate", bitrate);
    query.bindValue(":analyze_path", anlzPath);
    query.bindValue(":artwork_path", track.artworkPath);
    query.bindValue(":device", device);
    query.bindValue(":color", mixxx::RgbColor::toQVariant(colorFromID(track.colorId)));
    query.bindValue(":label", track.label);
    query.bindValue(":remixer", track.remixer);
    query.bindValue(":original_artist", track.originalArtist);
    query.bindValue(":date_added", track.dateAdded);
    query.bindValue(":play_count", track.playCount);
    // FOLDER lists the folders on the stick, as paths from its top
    const QFileInfo file(location);
    query.bindValue(":folder", file.path());
    query.bindValue(":filename", file.fileName());

    if (!query.exec()) {
        LOG_FAILED_QUERY(query);
    }

    int trackID = -1;
    QSqlQuery finderQuery(database);
    finderQuery.prepare("select id from " + kRekordboxLibraryTable +
            " where rb_id=:rb_id and device=:device");
    finderQuery.bindValue(":rb_id", rbID);
    finderQuery.bindValue(":device", device);

    if (!finderQuery.exec()) {
        LOG_FAILED_QUERY(finderQuery)
                << "rbID:" << rbID;
    }

    if (finderQuery.next()) {
        trackID = finderQuery.value(finderQuery.record().indexOf("id")).toInt();
    }

    // Insert into device all tracks playlist
    queryInsertIntoDevicePlaylistTracks.bindValue(":track_id", trackID);
    // Numbered from 1, like every other playlist
    queryInsertIntoDevicePlaylistTracks.bindValue(":position", audioFilesCount + 1);

    if (!queryInsertIntoDevicePlaylistTracks.exec()) {
        LOG_FAILED_QUERY(queryInsertIntoDevicePlaylistTracks)
                << "trackID:" << trackID
                << "position:" << audioFilesCount;
    }
}

void buildPlaylistTree(
        QSqlDatabase& database,
        TreeItem* parent,
        uint32_t parentID,
        QMap<uint32_t, QString>& playlistNameMap,
        QMap<uint32_t, bool>& playlistIsFolderMap,
        QMap<uint32_t, QMap<uint32_t, uint32_t>>& playlistTreeMap,
        QMap<uint32_t, QMap<uint32_t, uint32_t>>& playlistTrackMap,
        const QString& playlistPath,
        const QString& device);

/// mobimixxx: reads the tracks and playlists of a stick's OneLibrary database
/// into the same tables as export.pdb. Returns whether it could be read.
bool parseOneLibrary(QSqlDatabase& database,
        TreeItem* deviceItem,
        const QString& oneLibraryPath,
        QSqlQuery& query,
        QSqlQuery& queryInsertIntoDevicePlaylistTracks,
        const QString& devicePath,
        const QString& device) {
    mixxx::rekordbox::OneLibrary library(oneLibraryPath);
    if (!library.isOpen()) {
        qWarning() << "Cannot open" << oneLibraryPath << library.error();
        return false;
    }
    const auto names = [&library](const QString& sql) {
        QMap<uint32_t, QString> map;
        const auto rows = library.select(sql);
        for (const auto& row : rows) {
            map[static_cast<uint32_t>(row.value(0).toLongLong())] = row.value(1).toString();
        }
        return map;
    };
    QMap<uint32_t, QString> artistsMap = names(QStringLiteral("SELECT artist_id, name FROM artist"));
    QMap<uint32_t, QString> albumsMap = names(QStringLiteral("SELECT album_id, name FROM album"));
    QMap<uint32_t, QString> genresMap = names(QStringLiteral("SELECT genre_id, name FROM genre"));
    QMap<uint32_t, QString> keysMap = names(QStringLiteral("SELECT key_id, name FROM key"));
    QMap<uint32_t, QString> artworkMap = names(QStringLiteral("SELECT image_id, path FROM image"));
    QMap<uint32_t, QString> labelsMap = names(QStringLiteral("SELECT label_id, name FROM label"));

    int audioFilesCount = 0;
    const auto tracks = library.select(QStringLiteral(
            "SELECT content_id, title, artist_id_artist, album_id, releaseYear, genre_id, "
            "path, bpmx100, bitrate, key_id, length, rating, djComment, trackNo, "
            "analysisDataFilePath, image_id, color_id, label_id, artist_id_remixer, "
            "artist_id_originalArtist, dateAdded, djPlayCount FROM content ORDER BY content_id"));
    for (const auto& row : tracks) {
        StickTrack track;
        track.rbId = row.value(0).toInt();
        track.title = row.value(1).toString();
        track.artist = artistsMap.value(row.value(2).toUInt());
        track.album = albumsMap.value(row.value(3).toUInt());
        track.year = row.value(4).isNull() ? QStringLiteral("0") : row.value(4).toString();
        track.genre = genresMap.value(row.value(5).toUInt());
        track.location = devicePath + row.value(6).toString();
        track.bpm = static_cast<float>(row.value(7).toDouble() / 100.0);
        track.bitrate = row.value(8).toInt();
        track.key = keysMap.value(row.value(9).toUInt());
        track.duration = row.value(10).toInt();
        track.rating = row.value(11).toInt();
        track.comment = row.value(12).toString();
        track.trackNumber = QString::number(row.value(13).toInt());
        track.analyzePath = devicePath + row.value(14).toString();
        const QString artwork = artworkMap.value(row.value(15).toUInt());
        track.artworkPath = artwork.isEmpty() ? QString() : devicePath + artwork;
        track.colorId = row.value(16).toInt();
        track.label = labelsMap.value(row.value(17).toUInt());
        track.remixer = artistsMap.value(row.value(18).toUInt());
        track.originalArtist = artistsMap.value(row.value(19).toUInt());
        track.dateAdded = row.value(20).toString();
        track.playCount = row.value(21).toInt();
        insertTrack(database,
                track,
                query,
                queryInsertIntoDevicePlaylistTracks,
                device,
                audioFilesCount);
        ++audioFilesCount;
    }

    // Playlists and folders in their order, numbered from 0 under each folder,
    // and their tracks from 1, as from export.pdb
    QMap<uint32_t, QString> playlistNameMap;
    QMap<uint32_t, bool> playlistIsFolderMap;
    QMap<uint32_t, QMap<uint32_t, uint32_t>> playlistTreeMap;
    QMap<uint32_t, QMap<uint32_t, uint32_t>> playlistTrackMap;
    const auto playlists = library.select(QStringLiteral(
            "SELECT playlist_id, name, attribute, playlist_id_parent FROM playlist "
            "ORDER BY playlist_id_parent, sequenceNo, playlist_id"));
    for (const auto& row : playlists) {
        const auto id = static_cast<uint32_t>(row.value(0).toLongLong());
        const auto parent = static_cast<uint32_t>(row.value(3).toLongLong());
        playlistNameMap[id] = row.value(1).toString().trimmed();
        playlistIsFolderMap[id] = row.value(2).toInt() == 1;
        auto& children = playlistTreeMap[parent];
        children[static_cast<uint32_t>(children.size())] = id;
    }
    const auto entries = library.select(QStringLiteral(
            "SELECT playlist_id, content_id FROM playlist_content "
            "ORDER BY playlist_id, sequenceNo"));
    for (const auto& row : entries) {
        auto& playlistTracks = playlistTrackMap[static_cast<uint32_t>(row.value(0).toLongLong())];
        playlistTracks[static_cast<uint32_t>(playlistTracks.size() + 1)] =
                static_cast<uint32_t>(row.value(1).toLongLong());
    }
    if (audioFilesCount > 0 || !playlistNameMap.isEmpty()) {
        buildPlaylistTree(database,
                deviceItem,
                0,
                playlistNameMap,
                playlistIsFolderMap,
                playlistTreeMap,
                playlistTrackMap,
                devicePath,
                device);
    }
    qInfo() << "Found" << audioFilesCount << "tracks in the OneLibrary database of" << device;
    return true;
}

// mobimixxx: the audio files on the stick that rekordbox did not export, for
// FOLDER, as a player shows every file. Added with rekordbox id 0, which every
// other category, the stick check and writing back leave out.
void addLooseFiles(QSqlDatabase& database, const QString& devicePath, const QString& device) {
    static const QStringList kAudio = {QStringLiteral("*.mp3"),
            QStringLiteral("*.m4a"),
            QStringLiteral("*.aac"),
            QStringLiteral("*.mp4"),
            QStringLiteral("*.wav"),
            QStringLiteral("*.aif"),
            QStringLiteral("*.aiff"),
            QStringLiteral("*.flac")};
    // Folders of the stick's system, rekordbox's and the stems
    static const QStringList kSkipped = {QStringLiteral("PIONEER"),
            QStringLiteral("STEMS"),
            QStringLiteral("System Volume Information"),
            QStringLiteral("$RECYCLE.BIN")};
    constexpr int kMaxFiles = 20000;

    QSet<QString> known;
    {
        QSqlQuery query(database);
        query.prepare("SELECT location FROM " + kRekordboxLibraryTable + " WHERE device=:device");
        query.bindValue(":device", device);
        if (query.exec()) {
            while (query.next()) {
                known.insert(query.value(0).toString());
            }
        }
    }
    QSqlQuery insert(database);
    insert.prepare("INSERT INTO " + kRekordboxLibraryTable +
            " (rb_id, artist, title, location, device, folder, filename, analyze_path) "
            "VALUES (0, '', :title, :location, :device, :folder, :filename, '')");
    const QDir top(devicePath);
    QStringList folders = {top.path()};
    int added = 0;
    while (!folders.isEmpty() && added < kMaxFiles) {
        const QDir dir(folders.takeFirst());
        for (const auto& sub : dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks)) {
            if (!sub.fileName().startsWith(QLatin1Char('.')) &&
                    !(dir == top && kSkipped.contains(sub.fileName(), Qt::CaseInsensitive))) {
                folders.append(sub.filePath());
            }
        }
        for (const auto& file : dir.entryInfoList(kAudio, QDir::Files)) {
            const QString location = file.filePath();
            if (file.fileName().startsWith(QLatin1Char('.')) ||
                    file.fileName().contains(QStringLiteral(".stem."), Qt::CaseInsensitive) ||
                    known.contains(location)) {
                continue;
            }
            insert.bindValue(":title", file.completeBaseName());
            insert.bindValue(":location", location);
            insert.bindValue(":device", device);
            insert.bindValue(":folder", file.path());
            insert.bindValue(":filename", file.fileName());
            if (!insert.exec()) {
                LOG_FAILED_QUERY(insert);
                return;
            }
            ++added;
        }
    }
    qDebug() << "mobimixxx: " << added << " audio files not exported by rekordbox on " << device;
}

QString parseDeviceDB(mixxx::DbConnectionPoolPtr dbConnectionPool, TreeItem* deviceItem) {
    QString device = deviceItem->getLabel();
    QString devicePath = deviceItem->getData().toList().at(0).toString();

    qDebug() << "parseDeviceDB device: " << device << " devicePath: " << devicePath;

    const QString dbPath = findRekordboxPdbPath(devicePath);
    // mobimixxx: a stick may have only the OneLibrary database
    const QString oneLibraryPath = mixxx::rekordbox::OneLibrary::pathOf(devicePath);

    if (dbPath.isEmpty() && oneLibraryPath.isEmpty()) {
        return devicePath;
    }

    // The pooler limits the lifetime all thread-local connections,
    // that should be closed immediately before exiting this function.
    const mixxx::DbConnectionPooler dbConnectionPooler(dbConnectionPool);
    QSqlDatabase database = mixxx::DbConnectionPooled(dbConnectionPool);

    //Open the database connection in this thread.
    VERIFY_OR_DEBUG_ASSERT(database.isOpen()) {
        qDebug() << "Failed to open database for Rekordbox parser."
                 << database.lastError();
        return QString();
    }

    //Give thread a low priority
    QThread* thisThread = QThread::currentThread();
    thisThread->setPriority(QThread::LowPriority);

    ScopedTransaction transaction(database);

    QSqlQuery query(database);
    query.prepare("INSERT INTO " + kRekordboxLibraryTable +
            " (rb_id, artist, title, album, year,"
            "genre,comment,tracknumber,bpm, bitrate,duration, location,"
            "rating,key,key_id,analyze_path,artwork_path,device,color,"
            "label,remixer,original_artist,date_added,play_count,folder,filename) "
            "VALUES (:rb_id, :artist, "
            ":title, :album, :year,:genre,"
            ":comment, :tracknumber,:bpm, :bitrate,:duration, :location,"
            ":rating,:key,:key_id,:analyze_path,:artwork_path,:device,:color,"
            ":label,:remixer,:original_artist,:date_added,:play_count,:folder,:filename)");

    int audioFilesCount = 0;

    // Create a playlist for all the tracks on a device
    int playlistID = createDevicePlaylist(database, devicePath);

    QSqlQuery queryInsertIntoDevicePlaylistTracks(database);
    queryInsertIntoDevicePlaylistTracks.prepare(
            "INSERT INTO " + kRekordboxPlaylistTracksTable +
            " (playlist_id, track_id, position) "
            "VALUES (:playlist_id, :track_id, :position)");

    queryInsertIntoDevicePlaylistTracks.bindValue(":playlist_id", playlistID);

    if (dbPath.isEmpty()) {
        // mobimixxx: no export.pdb; the same, from OneLibrary
        if (!parseOneLibrary(database,
                    deviceItem,
                    oneLibraryPath,
                    query,
                    queryInsertIntoDevicePlaylistTracks,
                    devicePath,
                    device)) {
            return devicePath;
        }
        addLooseFiles(database, devicePath, device);
        transaction.commit();
        return devicePath;
    }

    // Access to the device was requested on the main thread before this
    // worker started (see RekordboxFeature::activateChild()); no dialogs can
    // be shown here. Keep the security token open while the database is read.
    mixxx::FileInfo fileInfo(dbPath);
    const auto securityToken = Sandbox::openSecurityToken(&fileInfo, true);
    if (!Sandbox::canAccess(&fileInfo)) {
        return QString();
    }
    std::ifstream ifs(dbPath.toStdString(), std::ifstream::binary);
    kaitai::kstream ks(&ifs);

    rekordbox_pdb_t rekordboxDB = rekordbox_pdb_t(&ks);

    // There are other types of tables (eg. COLOR), these are the only ones we are
    // interested at the moment. Perhaps when/if
    // https://github.com/mixxxdj/mixxx/issues/6852
    // is completed, this can be revisited.
    // Attempt was made to also recover HISTORY
    // playlists (which are found on removable Rekordbox devices), however
    // they didn't appear to contain valid row_ref_t structures.
    constexpr int totalTables = 10;

    rekordbox_pdb_t::page_type_t tableOrder[totalTables] = {
            rekordbox_pdb_t::PAGE_TYPE_LABELS,
            rekordbox_pdb_t::PAGE_TYPE_ARTWORK,
            rekordbox_pdb_t::PAGE_TYPE_KEYS,
            rekordbox_pdb_t::PAGE_TYPE_GENRES,
            rekordbox_pdb_t::PAGE_TYPE_ARTISTS,
            rekordbox_pdb_t::PAGE_TYPE_ALBUMS,
            rekordbox_pdb_t::PAGE_TYPE_PLAYLIST_ENTRIES,
            rekordbox_pdb_t::PAGE_TYPE_TRACKS,
            rekordbox_pdb_t::PAGE_TYPE_PLAYLIST_TREE,
            rekordbox_pdb_t::PAGE_TYPE_HISTORY};

    QMap<uint32_t, QString> keysMap;
    QMap<uint32_t, QString> artworkMap;
    QMap<uint32_t, QString> genresMap;
    QMap<uint32_t, QString> artistsMap;
    QMap<uint32_t, QString> albumsMap;
    QMap<uint32_t, QString> labelsMap;
    QMap<uint32_t, QString> playlistNameMap;
    QMap<uint32_t, bool> playlistIsFolderMap;
    QMap<uint32_t, QMap<uint32_t, uint32_t>> playlistTreeMap;
    QMap<uint32_t, QMap<uint32_t, uint32_t>> playlistTrackMap;

    bool folderOrPlaylistFound = false;

    for (int tableOrderIndex = 0; tableOrderIndex < totalTables; tableOrderIndex++) {
        for (const auto& table : *rekordboxDB.tables()) {
            if (table->type() == tableOrder[tableOrderIndex]) {
                uint16_t lastIndex = table->last_page()->index();
                rekordbox_pdb_t::page_ref_t* currentRef = table->first_page();

                while (true) {
                    rekordbox_pdb_t::page_t* page = currentRef->body();

                    if (page->is_data_page()) {
                        for (const auto& rowgroup : *page->row_groups()) {
                            for (const auto& rowRef : *rowgroup->rows()) {
                                if (rowRef->present()) {
                                    switch (tableOrder[tableOrderIndex]) {
                                    case rekordbox_pdb_t::PAGE_TYPE_LABELS: {
                                        auto* label =
                                                static_cast<rekordbox_pdb_t::label_row_t*>(
                                                        rowRef->body());
                                        labelsMap[label->id()] = getText(label->name());
                                    } break;
                                    case rekordbox_pdb_t::PAGE_TYPE_ARTWORK: {
                                        auto* artwork =
                                                static_cast<rekordbox_pdb_t::artwork_row_t*>(
                                                        rowRef->body());
                                        artworkMap[artwork->id()] = getText(artwork->path());
                                    } break;
                                    case rekordbox_pdb_t::PAGE_TYPE_KEYS: {
                                        auto* key =
                                                static_cast<rekordbox_pdb_t::key_row_t*>(
                                                        rowRef->body());
                                        keysMap[key->id()] = getText(key->name());
                                    } break;
                                    case rekordbox_pdb_t::PAGE_TYPE_GENRES: {
                                        auto* genre =
                                                static_cast<rekordbox_pdb_t::genre_row_t*>(
                                                        rowRef->body());
                                        genresMap[genre->id()] = getText(genre->name());
                                    } break;
                                    case rekordbox_pdb_t::PAGE_TYPE_ARTISTS: {
                                        auto* artist =
                                                static_cast<rekordbox_pdb_t::artist_row_t*>(
                                                        rowRef->body());
                                        artistsMap[artist->id()] = getText(artist->name());
                                    } break;
                                    case rekordbox_pdb_t::PAGE_TYPE_ALBUMS: {
                                        auto* album =
                                                static_cast<rekordbox_pdb_t::album_row_t*>(
                                                        rowRef->body());
                                        albumsMap[album->id()] = getText(album->name());
                                    } break;
                                    case rekordbox_pdb_t::PAGE_TYPE_PLAYLIST_ENTRIES: {
                                        auto* playlistEntry =
                                                static_cast<rekordbox_pdb_t::playlist_entry_row_t*>(
                                                        rowRef->body());
                                        playlistTrackMap
                                                [playlistEntry->playlist_id()]
                                                [playlistEntry->entry_index()] =
                                                        playlistEntry
                                                                ->track_id();
                                    } break;
                                    case rekordbox_pdb_t::PAGE_TYPE_TRACKS: {
                                        insertTrack(database,
                                                static_cast<rekordbox_pdb_t::track_row_t*>(
                                                        rowRef->body()),
                                                query,
                                                queryInsertIntoDevicePlaylistTracks,
                                                artistsMap,
                                                albumsMap,
                                                genresMap,
                                                keysMap,
                                                artworkMap,
                                                labelsMap,
                                                devicePath,
                                                device,
                                                audioFilesCount);

                                        audioFilesCount++;
                                    } break;
                                    case rekordbox_pdb_t::PAGE_TYPE_PLAYLIST_TREE: {
                                        auto* playlistTree =
                                                static_cast<rekordbox_pdb_t::playlist_tree_row_t*>(
                                                        rowRef->body());

                                        playlistNameMap[playlistTree->id()] =
                                                getText(playlistTree->name());
                                        playlistIsFolderMap[playlistTree
                                                                    ->id()] =
                                                playlistTree->is_folder();
                                        playlistTreeMap
                                                [playlistTree->parent_id()]
                                                [playlistTree->sort_order()] =
                                                        playlistTree->id();

                                        folderOrPlaylistFound = true;
                                    } break;
                                    default:
                                        // we currently don't handle any other
                                        // data, even though there is more.
                                        break;
                                    }
                                }
                            }
                        }
                    }

                    if (currentRef->index() == lastIndex) {
                        break;
                    } else {
                        currentRef = page->next_page();
                    }
                }
            }
        }
    }

    if (audioFilesCount > 0 || folderOrPlaylistFound) {
        // If we have found anything, recursively build playlist/folder TreeItem children
        // for the original device TreeItem
        buildPlaylistTree(database,
                deviceItem,
                0,
                playlistNameMap,
                playlistIsFolderMap,
                playlistTreeMap,
                playlistTrackMap,
                devicePath,
                device);
    }

    qDebug() << "Found: " << audioFilesCount << " audio files in Rekordbox device " << device;

    addLooseFiles(database, devicePath, device);
    transaction.commit();

    return devicePath;
}

void buildPlaylistTree(
        QSqlDatabase& database,
        TreeItem* parent,
        uint32_t parentID,
        QMap<uint32_t, QString>& playlistNameMap,
        QMap<uint32_t, bool>& playlistIsFolderMap,
        QMap<uint32_t, QMap<uint32_t, uint32_t>>& playlistTreeMap,
        QMap<uint32_t, QMap<uint32_t, uint32_t>>& playlistTrackMap,
        const QString& playlistPath,
        const QString& device) {
    for (uint32_t childIndex = 0;
            childIndex < (uint32_t)playlistTreeMap[parentID].size();
            childIndex++) {
        uint32_t childID = playlistTreeMap[parentID][childIndex];
        if (childID == 0) {
            continue;
        }
        QString playlistItemName = playlistNameMap[childID];

        QString currentPath = playlistPath + kPLaylistPathDelimiter + playlistItemName;

        TreeItem* child = parent->appendChild(playlistItemName,
                QVariant(QList<QString>{currentPath, IS_NOT_RECORDBOX_DEVICE}));

        // Create a playlist for this child
        QSqlQuery queryInsertIntoPlaylist(database);
        queryInsertIntoPlaylist.prepare(
                "INSERT INTO " + kRekordboxPlaylistsTable +
                " (name) "
                "VALUES (:name)");

        queryInsertIntoPlaylist.bindValue(":name", currentPath);

        if (!queryInsertIntoPlaylist.exec()) {
            LOG_FAILED_QUERY(queryInsertIntoPlaylist)
                    << "currentPath" << currentPath;
            return;
        }

        QSqlQuery idQuery(database);
        idQuery.prepare("select id from " + kRekordboxPlaylistsTable + " where name=:path");
        idQuery.bindValue(":path", currentPath);

        if (!idQuery.exec()) {
            LOG_FAILED_QUERY(idQuery)
                    << "currentPath" << currentPath;
            return;
        }

        int playlistID = kInvalidPlaylistId;
        while (idQuery.next()) {
            playlistID = idQuery.value(idQuery.record().indexOf("id")).toInt();
        }

        QSqlQuery queryInsertIntoPlaylistTracks(database);
        queryInsertIntoPlaylistTracks.prepare(
                "INSERT INTO " + kRekordboxPlaylistTracksTable +
                " (playlist_id, track_id, position) "
                "VALUES (:playlist_id, :track_id, :position)");

        if (playlistTrackMap.contains(childID)) {
            // Add playlist tracks for children
            for (uint32_t trackIndex = 1; trackIndex <=
                    static_cast<uint32_t>(playlistTrackMap[childID].size());
                    trackIndex++) {
                uint32_t rbTrackID = playlistTrackMap[childID][trackIndex];

                int trackID = -1;
                QSqlQuery finderQuery(database);
                finderQuery.prepare("select id from " + kRekordboxLibraryTable +
                        " where rb_id=:rb_id and device=:device");
                finderQuery.bindValue(":rb_id", rbTrackID);
                finderQuery.bindValue(":device", device);

                if (!finderQuery.exec()) {
                    LOG_FAILED_QUERY(finderQuery)
                            << "rbTrackID:" << rbTrackID
                            << "device:" << device;
                    return;
                }

                if (finderQuery.next()) {
                    trackID = finderQuery.value(finderQuery.record().indexOf("id")).toInt();
                }

                queryInsertIntoPlaylistTracks.bindValue(":playlist_id", playlistID);
                queryInsertIntoPlaylistTracks.bindValue(":track_id", trackID);
                queryInsertIntoPlaylistTracks.bindValue(":position", static_cast<int>(trackIndex));

                if (!queryInsertIntoPlaylistTracks.exec()) {
                    LOG_FAILED_QUERY(queryInsertIntoPlaylistTracks)
                            << "playlistID:" << playlistID
                            << "trackID:" << trackID
                            << "trackIndex:" << trackIndex;

                    return;
                }
            }
        }

        if (playlistIsFolderMap[childID]) {
            // If this child is a folder (playlists are only leaf nodes), build playlist tree for it
            buildPlaylistTree(database,
                    child,
                    childID,
                    playlistNameMap,
                    playlistIsFolderMap,
                    playlistTreeMap,
                    playlistTrackMap,
                    currentPath,
                    device);
        }
    }
}

void clearDeviceTables(QSqlDatabase& database, TreeItem* child) {
    ScopedTransaction transaction(database);

    int trackID = -1;
    int playlistID = kInvalidPlaylistId;
    QSqlQuery tracksQuery(database);
    tracksQuery.prepare("select id from " + kRekordboxLibraryTable + " where device=:device");
    tracksQuery.bindValue(":device", child->getLabel());

    QSqlQuery deletePlaylistsQuery(database);
    deletePlaylistsQuery.prepare("delete from " + kRekordboxPlaylistsTable + " where id=:id");

    QSqlQuery deletePlaylistTracksQuery(database);
    deletePlaylistTracksQuery.prepare("delete from " +
            kRekordboxPlaylistTracksTable + " where playlist_id=:playlist_id");

    if (!tracksQuery.exec()) {
        LOG_FAILED_QUERY(tracksQuery)
                << "device:" << child->getLabel();
    }

    while (tracksQuery.next()) {
        trackID = tracksQuery.value(tracksQuery.record().indexOf("id")).toInt();

        QSqlQuery playlistTracksQuery(database);
        playlistTracksQuery.prepare("select playlist_id from " +
                kRekordboxPlaylistTracksTable + " where track_id=:track_id");
        playlistTracksQuery.bindValue(":track_id", trackID);

        if (!playlistTracksQuery.exec()) {
            LOG_FAILED_QUERY(playlistTracksQuery)
                    << "trackID:" << trackID;
        }

        while (playlistTracksQuery.next()) {
            playlistID = playlistTracksQuery
                                 .value(playlistTracksQuery.record().indexOf(
                                         "playlist_id"))
                                 .toInt();

            deletePlaylistsQuery.bindValue(":id", playlistID);

            if (!deletePlaylistsQuery.exec()) {
                LOG_FAILED_QUERY(deletePlaylistsQuery)
                        << "playlistID:" << playlistID;
            }

            deletePlaylistTracksQuery.bindValue(":playlist_id", playlistID);

            if (!deletePlaylistTracksQuery.exec()) {
                LOG_FAILED_QUERY(deletePlaylistTracksQuery)
                        << "playlistID:" << playlistID;
            }
        }
    }

    QSqlQuery deleteTracksQuery(database);
    deleteTracksQuery.prepare("delete from " + kRekordboxLibraryTable + " where device=:device");
    deleteTracksQuery.bindValue(":device", child->getLabel());

    if (!deleteTracksQuery.exec()) {
        LOG_FAILED_QUERY(deleteTracksQuery)
                << "device:" << child->getLabel();
    }

    transaction.commit();
}

mixxx::audio::FramePos anlzLoopEndFrame(
        uint32_t time, int timingOffset, double sampleRateKhz) {
    const double offsetTime = std::max(1.0, static_cast<double>(time) - timingOffset);
    return mixxx::audio::FramePos(sampleRateKhz * offsetTime);
}

void setHotCue(TrackPointer track,
        mixxx::audio::FramePos startPosition,
        mixxx::audio::FramePos endPosition,
        int id,
        const QString& label,
        mixxx::RgbColor::optional_t color) {
    CuePointer pCue;
    const QList<CuePointer> cuePoints = track->getCuePoints();
    for (const CuePointer& trackCue : cuePoints) {
        if (trackCue->getHotCue() == id) {
            pCue = trackCue;
            break;
        }
    }

    mixxx::CueType type = mixxx::CueType::HotCue;
    if (endPosition.isValid()) {
        type = mixxx::CueType::Loop;
    }

    if (pCue) {
        if (type == mixxx::CueType::HotCue) {
            pCue->setType(type);
        }
        pCue->setStartAndEndPosition(startPosition, endPosition);
        if (type == mixxx::CueType::Loop) {
            pCue->setType(type);
        }
    } else {
        pCue = track->createAndAddCue(
                type,
                id,
                startPosition,
                endPosition);
    }
    pCue->setLabel(label);
    if (color) {
        pCue->setColor(*color);
    }
}

/// mobimixxx: rekordbox stores each beat in whole milliseconds. Taken one by one
/// the tempo wobbles, and 124 BPM comes out as 124.2. When the whole track has
/// one tempo this fits a straight line through all beats instead. Returns null
/// if the tempo changes, or if any beat is not where the line says.
mixxx::BeatsPointer constantTempoBeats(const rekordbox_anlz_t::beat_grid_tag_t& tag,
        mixxx::audio::SampleRate sampleRate,
        int timingOffset) {
    const auto& beats = *tag.beats();
    const auto count = static_cast<int>(beats.size());
    constexpr int kMinBeats = 16;
    constexpr double kMaxDeviationMillis = 2.0;
    constexpr double kMaxBpmDeviation = 0.02;
    if (count < kMinBeats || beats.front()->tempo() == 0) {
        return nullptr;
    }
    const auto tempo = beats.front()->tempo();
    double sumTime = 0;
    for (const auto& beat : beats) {
        if (beat->tempo() != tempo) {
            return nullptr;
        }
        sumTime += static_cast<double>(beat->time());
    }
    const double meanIndex = (count - 1) / 2.0;
    const double meanTime = sumTime / count;
    double numerator = 0;
    double denominator = 0;
    for (int i = 0; i < count; ++i) {
        const double x = i - meanIndex;
        numerator += x * (static_cast<double>(beats[i]->time()) - meanTime);
        denominator += x * x;
    }
    const double fittedLength = numerator / denominator;
    const double storedBpm = tempo / 100.0;
    if (fittedLength <= 0 || std::abs(60000.0 / fittedLength - storedBpm) > kMaxBpmDeviation) {
        return nullptr;
    }
    const auto fits = [&](double beatLength) {
        const double start = meanTime - meanIndex * beatLength;
        for (int i = 0; i < count; ++i) {
            if (std::abs(start + i * beatLength - static_cast<double>(beats[i]->time())) >
                    kMaxDeviationMillis) {
                return false;
            }
        }
        return true;
    };
    // Prefer the tempo that rekordbox shows. It is rounded to two decimals, so
    // over a long track the fitted one can be the better match.
    double beatLength = 60000.0 / storedBpm;
    if (!fits(beatLength)) {
        beatLength = fittedLength;
        if (!fits(beatLength)) {
            return nullptr;
        }
    }
    // Anchor the grid on the first beat of a bar, so that bars can be told from
    // beats later. See Beats::isBarStart().
    int firstBarStart = 0;
    while (firstBarStart < count && beats[firstBarStart]->beat_number() != 1) {
        ++firstBarStart;
    }
    const double startMillis = meanTime + (firstBarStart % 4 - meanIndex) * beatLength -
            timingOffset;
    return mixxx::Beats::fromConstTempo(sampleRate,
            mixxx::audio::FramePos(startMillis * sampleRate / 1000.0),
            mixxx::Bpm(60000.0 / beatLength),
            mixxx::rekordboxconstants::beatsSubversion);
}

void readAnalyze(TrackPointer track,
        mixxx::audio::SampleRate sampleRate,
        int timingOffset,
        bool ignoreCues,
        const QString& anlzPath) {
    if (!QFile(anlzPath).exists()) {
        return;
    }

    qDebug() << "Rekordbox ANLZ path:" << anlzPath << " for: " << track->getTitle();

    // Hold sandbox access for the ANLZ file while it is read.
    mixxx::FileInfo anlzFileInfo(anlzPath);
    const auto securityToken = Sandbox::openSecurityToken(&anlzFileInfo, true);
    std::ifstream ifs(anlzPath.toStdString(), std::ifstream::binary);
    kaitai::kstream ks(&ifs);

    rekordbox_anlz_t anlz = rekordbox_anlz_t(&ks);

    const double sampleRateKhz = sampleRate / 1000.0;

    QList<memory_cue_loop_t> memoryCuesAndLoops;
    int lastHotCueIndex = 0;

    for (const auto& section : *anlz.sections()) {
        switch (section->fourcc()) {
        case rekordbox_anlz_t::SECTION_TAGS_BEAT_GRID: {
            if (!ignoreCues) {
                break;
            }

            auto* beatGridTag =
                    static_cast<rekordbox_anlz_t::beat_grid_tag_t*>(
                            section->body());

            QVector<mixxx::audio::FramePos> beats;

            for (const auto& beat : *beatGridTag->beats()) {
                int time = static_cast<int>(beat->time()) - timingOffset;
                // Ensure no offset times are less than 1
                if (time < 1) {
                    time = 1;
                }
                beats << mixxx::audio::FramePos(sampleRateKhz * static_cast<double>(time));
            }

            auto pBeats = constantTempoBeats(
                    *beatGridTag, sampleRate, timingOffset);
            if (!pBeats) {
                pBeats = mixxx::Beats::fromBeatPositions(
                        sampleRate,
                        beats,
                        mixxx::rekordboxconstants::beatsSubversion);
            }
            track->trySetBeats(pBeats);
        } break;
        case rekordbox_anlz_t::SECTION_TAGS_CUES: {
            if (ignoreCues) {
                break;
            }

            auto* cuesTag =
                    static_cast<rekordbox_anlz_t::cue_tag_t*>(
                            section->body());

            for (const auto& cueEntry : *cuesTag->cues()) {
                int time = static_cast<int>(cueEntry->time()) - timingOffset;
                // Ensure no offset times are less than 1
                if (time < 1) {
                    time = 1;
                }
                const auto position = mixxx::audio::FramePos(
                        sampleRateKhz * static_cast<double>(time));

                switch (cuesTag->type()) {
                case rekordbox_anlz_t::CUE_LIST_TYPE_MEMORY_CUES: {
                    switch (cueEntry->type()) {
                    case rekordbox_anlz_t::CUE_ENTRY_TYPE_MEMORY_CUE: {
                        memory_cue_loop_t memoryCue;
                        memoryCue.startPosition = position;
                        memoryCue.endPosition = mixxx::audio::kInvalidFramePos;
                        memoryCue.color = mixxx::RgbColor::nullopt();
                        memoryCuesAndLoops << memoryCue;
                    } break;
                    case rekordbox_anlz_t::CUE_ENTRY_TYPE_LOOP: {
                        int endTime = static_cast<int>(cueEntry->loop_time()) - timingOffset;
                        // Ensure no offset times are less than 1
                        if (endTime < 1) {
                            endTime = 1;
                        }

                        memory_cue_loop_t loop;
                        loop.startPosition = position;
                        loop.endPosition = mixxx::audio::FramePos(
                                sampleRateKhz * static_cast<double>(endTime));
                        loop.color = mixxx::RgbColor::nullopt();
                        memoryCuesAndLoops << loop;
                    } break;
                    }
                } break;
                case rekordbox_anlz_t::CUE_LIST_TYPE_HOT_CUES: {
                    auto endPosition = mixxx::audio::kInvalidFramePos;
                    if (cueEntry->type() == rekordbox_anlz_t::CUE_ENTRY_TYPE_LOOP) {
                        endPosition = anlzLoopEndFrame(
                                cueEntry->loop_time(), timingOffset, sampleRateKhz);
                        if (endPosition <= position) {
                            break;
                        }
                    }
                    int hotCueIndex = static_cast<int>(cueEntry->hot_cue() - 1);
                    if (hotCueIndex > lastHotCueIndex) {
                        lastHotCueIndex = hotCueIndex;
                    }
                    setHotCue(
                            track,
                            position,
                            endPosition,
                            hotCueIndex,
                            QString(),
                            mixxx::RgbColor::nullopt());
                } break;
                }
            }
        } break;
        case rekordbox_anlz_t::SECTION_TAGS_CUES_2: {
            if (ignoreCues) {
                break;
            }

            auto* cuesExtendedTag =
                    static_cast<rekordbox_anlz_t::cue_extended_tag_t*>(
                            section->body());

            for (const auto& cueExtendedEntry : *cuesExtendedTag->cues()) {
                int time = static_cast<int>(cueExtendedEntry->time()) - timingOffset;
                // Ensure no offset times are less than 1
                if (time < 1) {
                    time = 1;
                }
                const auto position = mixxx::audio::FramePos(
                        sampleRateKhz * static_cast<double>(time));

                switch (cuesExtendedTag->type()) {
                case rekordbox_anlz_t::CUE_LIST_TYPE_MEMORY_CUES: {
                    switch (cueExtendedEntry->type()) {
                    case rekordbox_anlz_t::CUE_ENTRY_TYPE_MEMORY_CUE: {
                        memory_cue_loop_t memoryCue;
                        memoryCue.startPosition = position;
                        memoryCue.endPosition = mixxx::audio::kInvalidFramePos;
                        memoryCue.comment = fromUtf16BeString(cueExtendedEntry->comment());
                        memoryCue.color = colorFromID(static_cast<int>(
                                cueExtendedEntry->color_id()));
                        memoryCuesAndLoops << memoryCue;
                    } break;
                    case rekordbox_anlz_t::CUE_ENTRY_TYPE_LOOP: {
                        int endTime =
                                static_cast<int>(
                                        cueExtendedEntry->loop_time()) -
                                timingOffset;
                        // Ensure no offset times are less than 1
                        if (endTime < 1) {
                            endTime = 1;
                        }

                        memory_cue_loop_t loop;
                        loop.startPosition = position;
                        loop.endPosition = mixxx::audio::FramePos(
                                sampleRateKhz * static_cast<double>(endTime));
                        loop.comment = fromUtf16BeString(cueExtendedEntry->comment());
                        loop.color = colorFromID(static_cast<int>(cueExtendedEntry->color_id()));
                        memoryCuesAndLoops << loop;
                    } break;
                    }
                } break;
                case rekordbox_anlz_t::CUE_LIST_TYPE_HOT_CUES: {
                    auto endPosition = mixxx::audio::kInvalidFramePos;
                    if (cueExtendedEntry->type() ==
                            rekordbox_anlz_t::CUE_ENTRY_TYPE_LOOP) {
                        endPosition = anlzLoopEndFrame(
                                cueExtendedEntry->loop_time(), timingOffset, sampleRateKhz);
                        if (endPosition <= position) {
                            break;
                        }
                    }
                    int hotCueIndex = static_cast<int>(cueExtendedEntry->hot_cue() - 1);
                    if (hotCueIndex > lastHotCueIndex) {
                        lastHotCueIndex = hotCueIndex;
                    }
                    setHotCue(track,
                            position,
                            endPosition,
                            hotCueIndex,
                            fromUtf16BeString(cueExtendedEntry->comment()),
                            mixxx::RgbColor(qRgb(
                                    static_cast<int>(
                                            cueExtendedEntry->color_red()),
                                    static_cast<int>(
                                            cueExtendedEntry->color_green()),
                                    static_cast<int>(cueExtendedEntry
                                                    ->color_blue()))));
                } break;
                }
            }
        } break;
        default:
            break;
        }
    }

    if (memoryCuesAndLoops.size() > 0) {
        std::sort(memoryCuesAndLoops.begin(),
                memoryCuesAndLoops.end(),
                [](const memory_cue_loop_t& a, const memory_cue_loop_t& b)
                        -> bool { return a.startPosition < b.startPosition; });
        // mobimixxx: a file can have the same cues in a plain and an extended
        // list. Keep each once, the extended one with its colour and comment.
        for (int i = memoryCuesAndLoops.size() - 1; i > 0; --i) {
            const auto& a = memoryCuesAndLoops[i - 1];
            const auto& b = memoryCuesAndLoops[i];
            if (a.startPosition == b.startPosition && a.endPosition == b.endPosition) {
                memoryCuesAndLoops.removeAt(b.color || !b.comment.isEmpty() ? i - 1 : i);
            }
        }

        bool mainCueFound = false;
        lastHotCueIndex = std::max(lastHotCueIndex, kFirstMemoryCueIndex - 1);

        // Add memory cues and loops
        for (int memoryCueOrLoopIndex = 0;
                memoryCueOrLoopIndex < memoryCuesAndLoops.size();
                memoryCueOrLoopIndex++) {
            memory_cue_loop_t memoryCueOrLoop = memoryCuesAndLoops[memoryCueOrLoopIndex];

            if (lastHotCueIndex + 1 >= kMaxNumberOfHotcues) {
                break;
            }
            if (!mainCueFound && !memoryCueOrLoop.endPosition.isValid()) {
                // Set first chronological memory cue as Mixxx MainCue
                track->setMainCuePosition(memoryCueOrLoop.startPosition);
                CuePointer pMainCue = track->findCueByType(mixxx::CueType::MainCue);
                pMainCue->setLabel(memoryCueOrLoop.comment);
                if (memoryCueOrLoop.color) {
                    pMainCue->setColor(*memoryCueOrLoop.color);
                }
                mainCueFound = true;
            }
            {
                // Mixxx v2.4 will feature multiple loops, so these saved here will be usable
                // For 2.3, Mixxx treats them as hotcues and the first one will be loaded as the single loop Mixxx supports
                lastHotCueIndex++;
                setHotCue(
                        track,
                        memoryCueOrLoop.startPosition,
                        memoryCueOrLoop.endPosition,
                        lastHotCueIndex,
                        memoryCueOrLoop.comment,
                        memoryCueOrLoop.color);
            }
        }
    }
}

} // anonymous namespace

RekordboxPlaylistModel::RekordboxPlaylistModel(QObject* parent,
        TrackCollectionManager* trackCollectionManager,
        QSharedPointer<BaseTrackCache> trackSource)
        : BaseExternalPlaylistModel(parent,
                  trackCollectionManager,
                  "mixxx.db.model.rekordbox.playlistmodel.mobimixxx",
                  kRekordboxPlaylistsTable,
                  kRekordboxPlaylistTracksTable,
                  trackSource) {
}

QVariant RekordboxPlaylistModel::data(const QModelIndex& index, int role) const {
    if (role == Qt::CheckStateRole &&
            index.column() == fieldIndex(ColumnCache::COLUMN_LIBRARYTABLE_BPM)) {
        // Without the box that locks it, which means nothing on a stick
        return {};
    }
    if (role == Qt::ForegroundRole) {
        // The colors that the players use
        static const QBrush kMatching(QColor(0x3C, 0xF0, 0x6A));
        static const QBrush kTagged(QColor(0xFF, 0x9D, 0x1F));
        static const QBrush kPlayed(QColor(0x2F, 0xA6, 0x4E));
        if (index.column() == fieldIndex(ColumnCache::COLUMN_LIBRARYTABLE_KEY)) {
            if (!m_matchingKeys.isEmpty() &&
                    m_matchingKeys.contains(getFieldVariant(
                            index, ColumnCache::COLUMN_LIBRARYTABLE_KEY_ID)
                                    .toInt())) {
                return kMatching;
            }
        } else if (index.column() == fieldIndex(ColumnCache::COLUMN_LIBRARYTABLE_TITLE)) {
            if (!m_tagged.isEmpty() || !m_played.isEmpty()) {
                const QString location = getTrackLocation(index);
                if (m_tagged.contains(location)) {
                    return kTagged;
                }
                if (m_played.contains(location)) {
                    return kPlayed;
                }
            }
        }
    }
    return BaseExternalPlaylistModel::data(index, role);
}

QAbstractItemDelegate* RekordboxPlaylistModel::delegateForColumn(
        int column, QObject* pParent) {
    if (column == fieldIndex(ColumnCache::COLUMN_LIBRARYTABLE_BPM)) {
        // Mixxx's own draws the box that locks it, see data()
        return nullptr;
    }
    auto* pTableView = qobject_cast<QTableView*>(pParent);
    if (column != leadingColumn() || !pTableView) {
        return BaseExternalPlaylistModel::delegateForColumn(column, pParent);
    }
    auto* pDelegate = new RekordboxPreviewDelegate(
            pTableView, column, fieldIndex(kArtworkPathColumn));
    connect(pDelegate,
            &RekordboxPreviewDelegate::pressed,
            this,
            &RekordboxPlaylistModel::previewPressed);
    connect(pDelegate,
            &RekordboxPreviewDelegate::released,
            this,
            &RekordboxPlaylistModel::previewReleased);
    // PREVIEW on the browse screen. Later at first, as the header is not ready.
    auto* pShow = new ControlProxy(QStringLiteral("[mobimixxx]"),
            QStringLiteral("show_preview"),
            pDelegate);
    const auto apply = [pShow, pTableView, column] {
        pTableView->setColumnHidden(column, !pShow->toBool());
    };
    pShow->connectValueChanged(pDelegate, apply);
    QTimer::singleShot(0, pDelegate, apply);
    // All the columns, or the title and one more, as on a player
    m_pView = pTableView;
    const auto applyAll = [this, pTableView] {
        applyColumns(pTableView);
    };
    for (const auto* item : {"browse_columns", "sub_column"}) {
        auto* pSetting = new ControlProxy(
                QStringLiteral("[mobimixxx]"), QString::fromLatin1(item), pDelegate);
        pSetting->connectValueChanged(pDelegate, applyAll);
    }
    QTimer::singleShot(0, pDelegate, applyAll);
    return pDelegate;
}

void RekordboxPlaylistModel::setStickSubColumn(int kind) {
    m_stickSubColumn = kind;
    if (m_pView) {
        applyColumns(m_pView);
    }
}

int RekordboxPlaylistModel::subColumnField() const {
    namespace menu = mixxx::rekordbox::menu;
    // As UTILITY numbers them, after 0 (as set up in rekordbox)
    static const int kChoices[] = {menu::kBpm,
            menu::kKey,
            menu::kArtist,
            menu::kRating,
            menu::kTime,
            menu::kGenre,
            menu::kAlbum,
            menu::kComments};
    const int choice = static_cast<int>(ControlObject::get(
            ConfigKey(QStringLiteral("[mobimixxx]"), QStringLiteral("sub_column"))));
    const int kind = choice >= 1 && choice <= static_cast<int>(std::size(kChoices))
            ? kChoices[choice - 1]
            : m_stickSubColumn;
    switch (kind) {
    case menu::kArtist:
        return fieldIndex(ColumnCache::COLUMN_LIBRARYTABLE_ARTIST);
    case menu::kAlbum:
        return fieldIndex(ColumnCache::COLUMN_LIBRARYTABLE_ALBUM);
    case menu::kGenre:
        return fieldIndex(ColumnCache::COLUMN_LIBRARYTABLE_GENRE);
    case menu::kKey:
        return fieldIndex(ColumnCache::COLUMN_LIBRARYTABLE_KEY);
    case menu::kRating:
        return fieldIndex(ColumnCache::COLUMN_LIBRARYTABLE_RATING);
    case menu::kYear:
        return fieldIndex(ColumnCache::COLUMN_LIBRARYTABLE_YEAR);
    case menu::kTime:
        return fieldIndex(ColumnCache::COLUMN_LIBRARYTABLE_DURATION);
    case menu::kBitrate:
        return fieldIndex(ColumnCache::COLUMN_LIBRARYTABLE_BITRATE);
    case menu::kComments:
        return fieldIndex(ColumnCache::COLUMN_LIBRARYTABLE_COMMENT);
    default:
        // Not set, or a column the stick's tracks do not have here
        return fieldIndex(ColumnCache::COLUMN_LIBRARYTABLE_BPM);
    }
}

void RekordboxPlaylistModel::applyColumns(QTableView* pView) {
    if (!pView || pView->model() != this) {
        return;
    }
    const bool one = ControlObject::get(ConfigKey(
                             QStringLiteral("[mobimixxx]"), QStringLiteral("browse_columns"))) > 0;
    const int title = fieldIndex(ColumnCache::COLUMN_LIBRARYTABLE_TITLE);
    if (one || m_oneColumn) {
        // Back to all: those shown unless hidden by default. Left alone
        // otherwise, so columns hidden by hand stay hidden.
        const int sub = subColumnField();
        for (int column = 0; column < columnCount(); ++column) {
            if (column == leadingColumn() || isColumnInternal(column)) {
                continue;
            }
            pView->setColumnHidden(column,
                    one ? column != title && column != sub
                        : isColumnHiddenByDefault(column));
        }
    }
    const bool wasOne = m_oneColumn;
    m_oneColumn = one;
    if (title >= 0 && title < columnCount()) {
        pView->horizontalHeader()->setSectionResizeMode(
                title, one ? QHeaderView::Stretch : QHeaderView::Interactive);
        if (wasOne && !one) {
            // Stretching took its width away
            pView->setColumnWidth(title, headerData(title, Qt::Horizontal, kHeaderWidthRole).toInt());
        }
    }
}

QVariant RekordboxPlaylistModel::headerData(
        int section, Qt::Orientation orientation, int role) const {
    if (orientation == Qt::Horizontal) {
        if (section == leadingColumn() && role == Qt::DisplayRole) {
            return tr("Preview");
        }
        if (role == kHeaderWidthRole) {
            // In the proportions of a player's list
            const QList<std::pair<ColumnCache::Column, int>> widths = {
                    {ColumnCache::COLUMN_REKORDBOX_ANALYZE_PATH, 250},
                    {ColumnCache::COLUMN_PLAYLISTTRACKSTABLE_POSITION, 64},
                    {ColumnCache::COLUMN_LIBRARYTABLE_TITLE, 360},
                    {ColumnCache::COLUMN_LIBRARYTABLE_ARTIST, 320},
                    {ColumnCache::COLUMN_LIBRARYTABLE_BPM, 96},
                    {ColumnCache::COLUMN_LIBRARYTABLE_KEY, 84},
                    {ColumnCache::COLUMN_LIBRARYTABLE_DURATION, 80},
                    {ColumnCache::COLUMN_LIBRARYTABLE_RATING, 120},
                    {ColumnCache::COLUMN_LIBRARYTABLE_GENRE, 180},
                    {ColumnCache::COLUMN_LIBRARYTABLE_COMMENT, 260},
            };
            for (const auto& [column, width] : widths) {
                if (section == fieldIndex(column)) {
                    return width;
                }
            }
        }
    }
    return BaseExternalPlaylistModel::headerData(section, orientation, role);
}

int RekordboxPlaylistModel::leadingColumn() const {
    return fieldIndex(ColumnCache::COLUMN_REKORDBOX_ANALYZE_PATH);
}

bool RekordboxPlaylistModel::isColumnSortable(int column) const {
    return column != leadingColumn() && BaseExternalPlaylistModel::isColumnSortable(column);
}

void RekordboxPlaylistModel::setMasterKey(mixxx::track::io::key::ChromaticKey key) {
    m_matchingKeys.clear();
    const auto keys = KeyUtils::getCompatibleKeys(key);
    for (const auto matching : keys) {
        m_matchingKeys.insert(static_cast<int>(matching));
    }
    repaintAll();
}

void RekordboxPlaylistModel::setMarkedTracks(
        const QStringList& tagged, const QStringList& played) {
    m_tagged = QSet<QString>(tagged.begin(), tagged.end());
    m_played = QSet<QString>(played.begin(), played.end());
    repaintAll();
}

void RekordboxPlaylistModel::repaintAll() {
    if (rowCount() > 0) {
        emit dataChanged(index(0, 0),
                index(rowCount() - 1, columnCount() - 1),
                {Qt::ForegroundRole});
    }
}

void RekordboxPlaylistModel::initSortColumnMapping() {
    // Add a bijective mapping between the SortColumnIds and column indices
    for (int i = 0; i < static_cast<int>(TrackModel::SortColumnId::IdMax); ++i) {
        m_columnIndexBySortColumnId[i] = -1;
    }

    m_columnIndexBySortColumnId[static_cast<int>(
            TrackModel::SortColumnId::Artist)] =
            fieldIndex(ColumnCache::COLUMN_LIBRARYTABLE_ARTIST);
    m_columnIndexBySortColumnId[static_cast<int>(
            TrackModel::SortColumnId::Title)] =
            fieldIndex(ColumnCache::COLUMN_LIBRARYTABLE_TITLE);
    m_columnIndexBySortColumnId[static_cast<int>(
            TrackModel::SortColumnId::Album)] =
            fieldIndex(ColumnCache::COLUMN_LIBRARYTABLE_ALBUM);
    m_columnIndexBySortColumnId[static_cast<int>(
            TrackModel::SortColumnId::AlbumArtist)] =
            fieldIndex(ColumnCache::COLUMN_LIBRARYTABLE_ALBUMARTIST);
    m_columnIndexBySortColumnId[static_cast<int>(
            TrackModel::SortColumnId::Year)] =
            fieldIndex(ColumnCache::COLUMN_LIBRARYTABLE_YEAR);
    m_columnIndexBySortColumnId[static_cast<int>(
            TrackModel::SortColumnId::Genre)] =
            fieldIndex(ColumnCache::COLUMN_LIBRARYTABLE_GENRE);
    m_columnIndexBySortColumnId[static_cast<int>(
            TrackModel::SortColumnId::Composer)] =
            fieldIndex(ColumnCache::COLUMN_LIBRARYTABLE_COMPOSER);
    m_columnIndexBySortColumnId[static_cast<int>(
            TrackModel::SortColumnId::Grouping)] =
            fieldIndex(ColumnCache::COLUMN_LIBRARYTABLE_GROUPING);
    m_columnIndexBySortColumnId[static_cast<int>(
            TrackModel::SortColumnId::TrackNumber)] =
            fieldIndex(ColumnCache::COLUMN_LIBRARYTABLE_TRACKNUMBER);
    m_columnIndexBySortColumnId[static_cast<int>(
            TrackModel::SortColumnId::FileType)] =
            fieldIndex(ColumnCache::COLUMN_LIBRARYTABLE_FILETYPE);
    m_columnIndexBySortColumnId[static_cast<int>(
            TrackModel::SortColumnId::NativeLocation)] =
            fieldIndex(ColumnCache::COLUMN_TRACKLOCATIONSTABLE_LOCATION);
    m_columnIndexBySortColumnId[static_cast<int>(
            TrackModel::SortColumnId::Comment)] =
            fieldIndex(ColumnCache::COLUMN_LIBRARYTABLE_COMMENT);
    m_columnIndexBySortColumnId[static_cast<int>(
            TrackModel::SortColumnId::Duration)] =
            fieldIndex(ColumnCache::COLUMN_LIBRARYTABLE_DURATION);
    m_columnIndexBySortColumnId[static_cast<int>(
            TrackModel::SortColumnId::BitRate)] =
            fieldIndex(ColumnCache::COLUMN_LIBRARYTABLE_BITRATE);
    m_columnIndexBySortColumnId[static_cast<int>(
            TrackModel::SortColumnId::Bpm)] =
            fieldIndex(ColumnCache::COLUMN_LIBRARYTABLE_BPM);
    m_columnIndexBySortColumnId[static_cast<int>(
            TrackModel::SortColumnId::ReplayGain)] =
            fieldIndex(ColumnCache::COLUMN_LIBRARYTABLE_REPLAYGAIN);
    m_columnIndexBySortColumnId[static_cast<int>(
            TrackModel::SortColumnId::DateTimeAdded)] =
            fieldIndex(ColumnCache::COLUMN_LIBRARYTABLE_DATETIMEADDED);
    m_columnIndexBySortColumnId[static_cast<int>(
            TrackModel::SortColumnId::TimesPlayed)] =
            fieldIndex(ColumnCache::COLUMN_LIBRARYTABLE_TIMESPLAYED);
    m_columnIndexBySortColumnId[static_cast<int>(
            TrackModel::SortColumnId::LastPlayedAt)] =
            fieldIndex(ColumnCache::COLUMN_LIBRARYTABLE_LAST_PLAYED_AT);
    m_columnIndexBySortColumnId[static_cast<int>(
            TrackModel::SortColumnId::Rating)] =
            fieldIndex(ColumnCache::COLUMN_LIBRARYTABLE_RATING);
    m_columnIndexBySortColumnId[static_cast<int>(
            TrackModel::SortColumnId::Key)] =
            fieldIndex(ColumnCache::COLUMN_LIBRARYTABLE_KEY);
    m_columnIndexBySortColumnId[static_cast<int>(
            TrackModel::SortColumnId::Preview)] =
            fieldIndex(ColumnCache::COLUMN_LIBRARYTABLE_PREVIEW);
    m_columnIndexBySortColumnId[static_cast<int>(
            TrackModel::SortColumnId::Color)] =
            fieldIndex(ColumnCache::COLUMN_LIBRARYTABLE_COLOR);
    m_columnIndexBySortColumnId[static_cast<int>(
            TrackModel::SortColumnId::CoverArt)] =
            fieldIndex(ColumnCache::COLUMN_LIBRARYTABLE_COVERART);
    m_columnIndexBySortColumnId[static_cast<int>(
            TrackModel::SortColumnId::Position)] =
            fieldIndex(ColumnCache::COLUMN_PLAYLISTTRACKSTABLE_POSITION);
    m_columnIndexBySortColumnId[static_cast<int>(
            TrackModel::SortColumnId::PlaylistDateTimeAdded)] =
            fieldIndex(ColumnCache::COLUMN_PLAYLISTTRACKSTABLE_DATETIMEADDED);

    m_sortColumnIdByColumnIndex.clear();
    for (int i = static_cast<int>(TrackModel::SortColumnId::IdMin);
            i < static_cast<int>(TrackModel::SortColumnId::IdMax);
            ++i) {
        TrackModel::SortColumnId sortColumn = static_cast<TrackModel::SortColumnId>(i);
        m_sortColumnIdByColumnIndex.insert(
                m_columnIndexBySortColumnId[static_cast<int>(sortColumn)],
                sortColumn);
    }
}

#ifdef __STEM__
TrackPointer RekordboxPlaylistModel::getStemTrack(
        const QModelIndex& index, const QString& location) const {
    // GIG PROFILE with MATCH THE PLAYERS: no stems, as on the players
    if (ControlObject::get(ConfigKey(QStringLiteral("[mobimixxx]"), QStringLiteral("stems_allowed"))) == 0) {
        return {};
    }
    // Audio files are in <stick>/Contents
    const auto contents = location.indexOf(QStringLiteral("/Contents/"), 0, Qt::CaseInsensitive);
    if (contents < 0) {
        return {};
    }
    const QString stemLocation = mixxx::rekordbox::findStemFile(
            location.left(contents + 1), location);
    if (stemLocation.isEmpty()) {
        return {};
    }
    qDebug() << "Using the stem version of" << location << stemLocation;
    TrackPointer pTrack = m_pTrackCollectionManager->getOrAddTrack(
            TrackRef::fromFilePath(stemLocation));
    if (!pTrack) {
        return {};
    }
    pTrack->setArtist(getFieldString(index, ColumnCache::COLUMN_LIBRARYTABLE_ARTIST));
    pTrack->setTitle(getFieldString(index, ColumnCache::COLUMN_LIBRARYTABLE_TITLE));
    pTrack->setAlbum(getFieldString(index, ColumnCache::COLUMN_LIBRARYTABLE_ALBUM));
    return pTrack;
}
#endif

TrackPointer RekordboxPlaylistModel::getTrack(const QModelIndex& index) const {
    qDebug() << "RekordboxTrackModel::getTrack";

    QString location = getFieldVariant(
            index, ColumnCache::COLUMN_TRACKLOCATIONSTABLE_LOCATION)
                               .toString();
    TrackPointer track;
#ifdef __STEM__
    track = getStemTrack(index, location);
    const bool isStemVersion = static_cast<bool>(track);
#else
    constexpr bool isStemVersion = false;
#endif
    if (!track) {
        track = BaseExternalPlaylistModel::getTrack(index);
    }

    if (!track || !QFile(location).exists()) {
        return track;
    }
    // mobimixxx: a player shows the place in the list as the track number
    track->setTrackNumber(getFieldVariant(
            index, ColumnCache::COLUMN_PLAYLISTTRACKSTABLE_POSITION)
                                  .toString());
    // The stars on the stick, as a player shows them
    const QVariant ratingValue = getFieldVariant(index, ColumnCache::COLUMN_LIBRARYTABLE_RATING);
    track->setRating(ratingValue.canConvert<StarRating>()
                    ? ratingValue.value<StarRating>().starCount()
                    : ratingValue.toInt());

    // The following code accounts for timing offsets required to
    // correctly align timing information (cue points, loops, beatgrids)
    // exported from Rekordbox. This is caused by different MP3
    // decoders treating MP3s encoded in a variety of different cases
    // differently. The mp3guessenc library is used to determine which
    // case the MP3 is classified in. See the following PR for more
    // detailed information:
    // https://github.com/mixxxdj/mixxx/pull/2119

    int timingOffset = 0;

    // Stem files are made from decoded audio, which has no such offset
    if (!isStemVersion && location.endsWith(".mp3", Qt::CaseInsensitive)) {
        int timingShiftCase = mp3guessenc_timing_shift_case(location.toStdString().c_str());

        qDebug() << "Timing shift case:" << timingShiftCase << "for MP3 file:" << location;

        switch (timingShiftCase) {
#ifdef __COREAUDIO__
        case EXIT_CODE_CASE_A:
            timingOffset = 12;
            break;
        case EXIT_CODE_CASE_B:
            timingOffset = 13;
            break;
        case EXIT_CODE_CASE_C:
            timingOffset = 26;
            break;
        case EXIT_CODE_CASE_D:
            timingOffset = 50;
            break;
#elif defined(__MAD__)
        case EXIT_CODE_CASE_A:
        case EXIT_CODE_CASE_D:
            timingOffset = 26;
            break;
#elif defined(__FFMPEG__)
        case EXIT_CODE_CASE_D:
            timingOffset = 26;
            break;
#endif
        }
    }

#ifdef __COREAUDIO__
    if (location.toLower().endsWith(".m4a")) {
        timingOffset = 48;
    }
#endif

    mixxx::audio::SampleRate sampleRate = track->getSampleRate();

    QString anlzPath =
            getFieldVariant(index, ColumnCache::COLUMN_REKORDBOX_ANALYZE_PATH)
                    .toString();
    QString anlzPathExt = anlzPath.left(anlzPath.length() - 3) + "EXT";

    // mobimixxx: HOT CUE AUTO LOAD on UTILITY
    const ConfigKey autoLoadKey(QStringLiteral("[mobimixxx]"), QStringLiteral("hotcue_auto_load"));
    const bool loadHotCues =
            !ControlObject::exists(autoLoadKey) || ControlObject::get(autoLoadKey) > 0;
    // mobimixxx: a file rekordbox did not export (FOLDER) has no analysis:
    // Mixxx analyses it, and nothing is written back for it
    if (anlzPath.isEmpty()) {
        return track;
    }
    // mobimixxx: to save cues set while playing back to the stick
    mixxx::rekordbox::rememberAnalysis(
            track->getLocation(), {anlzPath, timingOffset, loadHotCues});

    if (QFile(anlzPathExt).exists()) {
        // Beatgrids appear to be only correct in legacy ANLZ file
        readAnalyze(track, sampleRate, timingOffset, true, anlzPath);
        readAnalyze(track, sampleRate, timingOffset, false, anlzPathExt);
    } else {
        readAnalyze(track, sampleRate, timingOffset, false, anlzPath);
    }
    if (!loadHotCues) {
        // Also those the library kept from an earlier load
        const auto cuePoints = track->getCuePoints();
        for (const auto& pCue : cuePoints) {
            const int index = pCue->getHotCue();
            if (index >= 0 && index < kFirstMemoryCueIndex &&
                    (pCue->getType() == mixxx::CueType::HotCue ||
                            pCue->getType() == mixxx::CueType::Loop)) {
                track->removeCue(pCue);
            }
        }
    }
    mixxx::rekordbox::applyWaveform(track, anlzPath, timingOffset);
    mixxx::rekordbox::setPhrases(track->getLocation(),
            mixxx::rekordbox::readPhrases(anlzPath, timingOffset));

    // Assume that the key of the file the has been analyzed in Recordbox is correct
    // and prevent the AnalyzerKey from re-analyzing.
    // Form 5.4.3 Key format depends on the preferences option:
    // Classic: Abm,B,Ebm,F#,Bbm,Db,Fm,Ab,…,F#m,A,Dbm,E
    // Alphanumeric (Camelot): 1A,1B,2A,2B,3A,3B,4A,4B,…,11A,11B,12A,12B
    // Not reckognized: 1m, 01A
    // Earlier versions allow any format
    // Decision: We normalize the KeyText here to not write garbage to the
    // file metadata and it is unlikely to loose extra info.
    track->setKeys(KeyFactory::makeBasicKeysNormalized(
            getFieldVariant(index, ColumnCache::COLUMN_LIBRARYTABLE_KEY).toString(),
            mixxx::track::io::key::USER));

    track->setColor(mixxx::RgbColor::fromQVariant(
            getFieldVariant(index, ColumnCache::COLUMN_LIBRARYTABLE_COLOR)));

    return track;
}

bool RekordboxPlaylistModel::isColumnHiddenByDefault(int column) {
    if (column == fieldIndex(ColumnCache::COLUMN_LIBRARYTABLE_BITRATE) ||
            column == fieldIndex(ColumnCache::COLUMN_LIBRARYTABLE_ALBUM) ||
            column == fieldIndex(ColumnCache::COLUMN_LIBRARYTABLE_YEAR) ||
            column == fieldIndex(ColumnCache::COLUMN_LIBRARYTABLE_TRACKNUMBER) ||
            column == fieldIndex(ColumnCache::COLUMN_TRACKLOCATIONSTABLE_LOCATION) ||
            column == fieldIndex(ColumnCache::COLUMN_LIBRARYTABLE_PREVIEW)) {
        return true;
    }
    return BaseSqlTableModel::isColumnHiddenByDefault(column);
}

bool RekordboxPlaylistModel::isColumnInternal(int column) {
    return column == fieldIndex(kArtworkPathColumn) ||
            column == fieldIndex(ColumnCache::COLUMN_LIBRARYTABLE_KEY_ID) ||
            BaseExternalPlaylistModel::isColumnInternal(column);
}

RekordboxFeature::RekordboxFeature(
        Library* pLibrary,
        UserSettingsPointer pConfig)
        : BaseExternalLibraryFeature(pLibrary, pConfig, QStringLiteral("rekordbox")),
          m_pSidebarModel(make_parented<TreeItemModel>(this)),
          m_loadMySettings(ConfigKey(QStringLiteral("[mobimixxx]"),
                  QStringLiteral("load_my_settings"))),
          m_mySettingsState(ConfigKey(QStringLiteral("[mobimixxx]"),
                  QStringLiteral("my_settings_state"))),
          m_mySettingsPrompt(ConfigKey(QStringLiteral("[mobimixxx]"),
                  QStringLiteral("my_settings_prompt"))),
          m_jogMode(ConfigKey(QStringLiteral("[mobimixxx]"),
                  QStringLiteral("jog_mode"))),
          m_tagTrack(ConfigKey(QStringLiteral("[mobimixxx]"), QStringLiteral("tag_track"))),
          m_browseCategory(ConfigKey(
                  QStringLiteral("[mobimixxx]"), QStringLiteral("browse_category"))),
          m_browseBack(ConfigKey(QStringLiteral("[mobimixxx]"), QStringLiteral("browse_back"))),
          m_browseListOpen(ConfigKey(
                  QStringLiteral("[mobimixxx]"), QStringLiteral("browse_list_open"))),
          m_lateReads(ConfigKey(
                  QStringLiteral("[mobimixxx]"), QStringLiteral("late_reads"))),
          m_trackInfo(ConfigKey(
                  QStringLiteral("[mobimixxx]"), QStringLiteral("track_info"))),
          m_saveMySettings(ConfigKey(
                  QStringLiteral("[mobimixxx]"), QStringLiteral("save_my_settings"))),
          m_exit(ConfigKey(QStringLiteral("[mobimixxx]"), QStringLiteral("exit"))),
          m_ejectUsb(ConfigKey(QStringLiteral("[mobimixxx]"), QStringLiteral("eject_usb"))),
          m_pStickWriter(new StickWriter(pConfig, this)),
          m_fontSize(ConfigKey(QStringLiteral("[mobimixxx]"), QStringLiteral("font_size")),
                  true,
                  false,
                  true,
                  1),
          m_filterKey(ConfigKey(QStringLiteral("[mobimixxx]"), QStringLiteral("filter_key"))),
          m_filterBpm(ConfigKey(QStringLiteral("[mobimixxx]"), QStringLiteral("filter_bpm"))),
          m_tagCount(ConfigKey(QStringLiteral("[mobimixxx]"), QStringLiteral("tag_count"))),
          m_historyCount(ConfigKey(QStringLiteral("[mobimixxx]"), QStringLiteral("history_count"))),
          m_masterKey(mixxx::track::io::key::INVALID),
          m_masterBpm(0) {
    m_pCheckStick = std::make_unique<ControlPushButton>(
            ConfigKey(QStringLiteral("[mobimixxx]"), QStringLiteral("check_stick")));
    connect(m_pCheckStick.get(), &ControlObject::valueChanged, this, [this](double value) {
        if (value > 0) {
            checkStick();
        }
    });
    connect(&m_checkWatcher,
            &QFutureWatcher<mixxx::rekordbox::StickCheckReport>::finished,
            this,
            [this] {
                const auto report = m_checkWatcher.result();
                const QString name = QDir(report.stick).dirName();
                // Kept on this computer, to look at again
                QString music = QStandardPaths::writableLocation(QStandardPaths::MusicLocation);
                if (music.isEmpty()) {
                    music = QDir::homePath();
                }
                const QString folder = QDir(music).filePath(QStringLiteral("mobimixxx/Stick checks"));
                QDir().mkpath(folder);
                const QString saved = QDir(folder).filePath(QStringLiteral("%1 %2.txt").arg(name,
                        QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd hh-mm"))));
                QFile file(saved);
                if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                    file.write((tr("USB stick %1").arg(name) + QStringLiteral("\n") +
                                       report.text() + QStringLiteral("\n"))
                                       .toUtf8());
                }
                StickCheckPanel::open(m_pLibraryWidget,
                        tr("USB STICK CHECK: %1").arg(name),
                        report.text(),
                        report.problems() > 0,
                        QDir::toNativeSeparators(saved));
            });
    m_pMixRecorder = new MixRecorder(
            pConfig,
            m_pStickWriter,
            [this] { return m_stickPath; },
            [this] { return m_setlist; },
            this);
    m_jogMode.set(1);
    connect(&m_loadMySettings,
            &ControlObject::valueChanged,
            this,
            [this](double value) {
                if (value > 0) {
                    applyMySettings();
                }
            });
    QString tableName = kRekordboxLibraryTable;
    QString idColumn = LIBRARYTABLE_ID;
    QStringList columns = {
            LIBRARYTABLE_ID,
            // mobimixxx: in the order a player shows them
            LIBRARYTABLE_TITLE,
            LIBRARYTABLE_ARTIST,
            LIBRARYTABLE_BPM,
            LIBRARYTABLE_KEY,
            LIBRARYTABLE_DURATION,
            LIBRARYTABLE_RATING,
            LIBRARYTABLE_GENRE,
            LIBRARYTABLE_COMMENT,
            LIBRARYTABLE_ALBUM,
            LIBRARYTABLE_YEAR,
            LIBRARYTABLE_TRACKNUMBER,
            TRACKLOCATIONSTABLE_LOCATION,
            LIBRARYTABLE_BITRATE,
            LIBRARYTABLE_KEY_ID,
            LIBRARYTABLE_COLOR,
            REKORDBOX_ANALYZE_PATH,
            kArtworkPathColumn};

    const QStringList searchColumns = {
            LIBRARYTABLE_ARTIST,
            LIBRARYTABLE_TITLE,
            LIBRARYTABLE_ALBUM,
            LIBRARYTABLE_GENRE,
            LIBRARYTABLE_TRACKNUMBER,
            TRACKLOCATIONSTABLE_LOCATION,
            LIBRARYTABLE_COMMENT};

    m_trackSource = QSharedPointer<BaseTrackCache>::create(
            m_pTrackCollection,
            tableName,
            std::move(idColumn),
            std::move(columns),
            std::move(searchColumns),
            false);
    m_pRekordboxPlaylistModel = make_parented<RekordboxPlaylistModel>(
            this, pLibrary->trackCollectionManager(), m_trackSource);
    m_pContinueModel = make_parented<RekordboxPlaylistModel>(
            this, pLibrary->trackCollectionManager(), m_trackSource);

    setUpBrowsing();

    m_title = tr("Rekordbox");

    QSqlDatabase database = m_pTrackCollection->database();
    ScopedTransaction transaction(database);
    // Drop any leftover temporary Rekordbox database tables if they exist
    dropTable(database, kRekordboxPlaylistTracksTable);
    dropTable(database, kRekordboxPlaylistsTable);
    dropTable(database, kRekordboxLibraryTable);

    // Create new temporary Rekordbox database tables
    createLibraryTable(database, kRekordboxLibraryTable);
    createPlaylistsTable(database, kRekordboxPlaylistsTable);
    createPlaylistTracksTable(database, kRekordboxPlaylistTracksTable);
    transaction.commit();

    connect(&m_devicesFutureWatcher,
            &QFutureWatcher<QList<TreeItem*>>::finished,
            this,
            &RekordboxFeature::onRekordboxDevicesFound);
    connect(&m_tracksFutureWatcher,
            &QFutureWatcher<QString>::finished,
            this,
            &RekordboxFeature::onTracksFound);

    // mobimixxx: open a stick when it is plugged in
    connect(&m_pollFutureWatcher,
            &QFutureWatcher<QStringList>::finished,
            this,
            &RekordboxFeature::onDevicesPolled);
    connect(&m_pollTimer, &QTimer::timeout, this, &RekordboxFeature::pollDevices);
    m_pollTimer.start(kDevicePollMillis);
    // Copies of decks' tracks from an earlier run
    mixxx::StickCache::clear();
    connect(&m_endTimer, &QTimer::timeout, this, &RekordboxFeature::playNextTracks);
    m_endTimer.start(100);
    // initialize the model
    m_pSidebarModel->setRootItem(TreeItem::newRoot(this));
}

RekordboxFeature::~RekordboxFeature() {
    m_pollTimer.stop();
    m_stopping = true;
    m_readAheadPool.clear();
    m_readAheadPool.waitForDone();
    m_pollFutureWatcher.waitForFinished();
    m_devicesFuture.waitForFinished();
    m_tracksFuture.waitForFinished();

    // Drop temporary Rekordbox database tables on shutdown
    QSqlDatabase database = m_pTrackCollection->database();
    ScopedTransaction transaction(database);
    dropTable(database, kRekordboxPlaylistTracksTable);
    dropTable(database, kRekordboxPlaylistsTable);
    dropTable(database, kRekordboxLibraryTable);
    transaction.commit();
}

void RekordboxFeature::bindLibraryWidget(WLibrary* pLibraryWidget,
        KeyboardEventFilter* keyboard) {
    Q_UNUSED(keyboard);
    m_pLibraryWidget = pLibraryWidget;
    m_pStickWriter->setSkinWidget(pLibraryWidget);
    // Once the skin is built
    QTimer::singleShot(0, this, [this] {
        applyMenu();
        applyBackground();
        installTouchFilters();
        updatePanel();
    });
    parented_ptr<WLibraryTextBrowser> pEdit = make_parented<WLibraryTextBrowser>(pLibraryWidget);
    pEdit->setHtml(formatRootViewHtml());
    pEdit->setOpenLinks(false);
    connect(pEdit, &WLibraryTextBrowser::anchorClicked, this, &RekordboxFeature::htmlLinkClicked);
    pLibraryWidget->registerView("REKORDBOXHOME", pEdit);

    // mobimixxx: choosing a track gives the whole width to the tracks. The
    // skin is complete, and the focus control exists, once this returned.
    m_pBrowseList = nullptr;
    QTimer::singleShot(0, this, [this] {
        m_pFocusedWidget = std::make_unique<ControlProxy>(QStringLiteral("[Library]"),
                QStringLiteral("focused_widget"),
                this);
        m_pFocusedWidget->connectValueChanged(this, [this](double value) {
            const auto tracksFocused = [](double focused) {
                return static_cast<FocusWidget>(static_cast<int>(focused)) ==
                        FocusWidget::TracksTable;
            };
            if (!tracksFocused(value)) {
                return;
            }
            // After a touch, wait for a second one, so that a double tap does
            // not land on something else when the tracks move
            const bool touched = QApplication::mouseButtons() != Qt::NoButton ||
                    TouchScroll::touchedLately();
            auto* pTimer = new QTimer(this);
            pTimer->setSingleShot(true);
            connect(pTimer, &QTimer::timeout, this, [this, pTimer, tracksFocused] {
                if (TouchScroll::touchedLately()) {
                    // Not while a finger is swiping
                    pTimer->start(200);
                    return;
                }
                if (tracksFocused(m_pFocusedWidget->get())) {
                    setListOpen(false);
                }
                pTimer->deleteLater();
            });
            pTimer->start(touched ? 600 : 0);
        });
        applyFontSize();
    });
}

void RekordboxFeature::htmlLinkClicked(const QUrl& link) {
    if (QString(link.path()) == "refresh") {
        activate();
    } else {
        qDebug() << "Unknown link clicked" << link;
    }
}

std::unique_ptr<BaseSqlTableModel>
RekordboxFeature::createPlaylistModelForPlaylist(const QVariant& data) {
    VERIFY_OR_DEBUG_ASSERT(data.canConvert<QVariantList>()) {
        return {};
    }
    QVariantList playlists = data.toList();
    VERIFY_OR_DEBUG_ASSERT(playlists.size() > 0) {
        return {};
    }
    auto pModel = std::make_unique<RekordboxPlaylistModel>(
            this, m_pLibrary->trackCollectionManager(), m_trackSource);
    pModel->setPlaylist(playlists.at(0).toString());
    return pModel;
}

QVariant RekordboxFeature::title() {
    return m_title;
}

bool RekordboxFeature::isSupported() {
    return true;
}

TreeItemModel* RekordboxFeature::sidebarModel() const {
    return m_pSidebarModel;
}

QString RekordboxFeature::formatRootViewHtml() const {
    // mobimixxx: this is what the browser shows while no stick is plugged in
    if (m_pConfig->getValue(ConfigKey(QStringLiteral("[mobimixxx]"),
                                    QStringLiteral("UsbOnly")),
                false)) {
        return QStringLiteral("<h2>%1</h2><p>%2</p>")
                .arg(tr("No USB stick"),
                        tr("Plug in a stick that was exported from rekordbox. "
                           "It opens here by itself."));
    }
    QString title = tr("Rekordbox");
    QString summary = tr(
            "Reads databases exported for Pioneer CDJ / XDJ players using "
            "the Rekordbox Export mode.<br/>"
            "Rekordbox can only export to USB or SD devices with a FAT or "
            "HFS file system.<br/>"
            "Mixxx can read a database from any device that contains the "
            "database folders (<tt>PIONEER</tt> and <tt>Contents</tt>).<br/>"
            "Not supported are Rekordbox databases that have been moved to "
            "an external device via<br/>"
            "<i>Preferences > Advanced > Database management</i>.<br/>"
            "<br/>"
            "The following data is read:");

    QStringList items;

    items
            << tr("Folders")
            << tr("Playlists")
            << tr("Beatgrids")
            << tr("Hot cues")
            << tr("Memory cues")
            << tr("Loops (only the first loop is currently usable in Mixxx)");

    QString html;
    QString refreshLink = tr("Check for attached Rekordbox USB / SD devices (refresh)");
    html.append(QString("<h2>%1</h2>").arg(title));
    html.append(QString("<p>%1</p>").arg(summary));
    html.append(QString("<ul>"));
    for (const auto& item : std::as_const(items)) {
        html.append(QString("<li>%1</li>").arg(item));
    }
    html.append(QString("</ul>"));

    //Colorize links in lighter blue, instead of QT default dark blue.
    //Links are still different from regular text, but readable on dark/light backgrounds.
    //https://github.com/mixxxdj/mixxx/issues/9103
    html.append(QString("<a style=\"color:#0496FF;\" href=\"refresh\">%1</a>")
                        .arg(refreshLink));
    return html;
}

void RekordboxFeature::pollDevices() {
    if (m_pollFutureWatcher.isRunning() || m_devicesFutureWatcher.isRunning() ||
            m_tracksFutureWatcher.isRunning()) {
        return;
    }
    if (!m_knownDevicePaths.isEmpty() && ++m_quietPolls < kPollsWithStick) {
        return;
    }
    m_quietPolls = 0;
    m_pollFutureWatcher.setFuture(QtConcurrent::run(findRekordboxDevicePaths));
}

void RekordboxFeature::onDevicesPolled() {
    const QStringList paths = m_pollFutureWatcher.result();
    if (paths == m_knownDevicePaths) {
        return;
    }
    const bool hadDevice = !m_knownDevicePaths.isEmpty();
    for (const auto& path : paths) {
        // Open the first stick. A second one only joins the list, so it does
        // not take the screen away from someone who is browsing.
        if (!hadDevice && !m_knownDevicePaths.contains(path)) {
            m_openDevicePath = path;
            break;
        }
    }
    for (const auto& path : std::as_const(m_knownDevicePaths)) {
        if (!paths.contains(path)) {
            startEmergencyLoops(path);
        }
    }
    qInfo() << "Rekordbox devices changed from" << m_knownDevicePaths << "to" << paths;
    m_knownDevicePaths = paths;
    mixxx::StickCache::setSticks(paths);
    for (const auto& path : paths) {
        m_ejectedSticks.remove(path);
    }
    findMySettings(paths);
    m_devicesFuture = QtConcurrent::run(findRekordboxDevices);
    m_devicesFutureWatcher.setFuture(m_devicesFuture);
}

void RekordboxFeature::startEmergencyLoops(const QString& devicePath) {
    // mobimixxx: the last seconds that were played are still in memory, the
    // rest of the track is gone with the stick. Repeat the last four beats, as
    // a player does, so the room does not go quiet.
    constexpr int kDecks = 4;
    constexpr int kLoopBeats = 4;
    constexpr double kLoopSeconds = 2.0; // without a beatgrid
    // By now playback may be past the last part that could be read
    constexpr double kLateSeconds = 1.0;
    for (int deck = 1; deck <= kDecks; ++deck) {
        const QString group = QStringLiteral("[Channel%1]").arg(deck);
        const TrackPointer pTrack = PlayerInfo::instance().getTrackInfo(group);
        const auto key = [&group](const char* item) {
            return ConfigKey(group, QString::fromLatin1(item));
        };
        if (!pTrack || !pTrack->getLocation().startsWith(devicePath)) {
            continue;
        }
        // Read from a copy on this computer: it plays on as if nothing happened
        if (mixxx::StickCache::hasCopy(group, pTrack->getLocation())) {
            if (!m_ejectedSticks.contains(devicePath)) {
                m_pStickWriter->notify(
                        tr("%1 was pulled out. Deck %2 plays on from this computer.")
                                .arg(QDir(devicePath).dirName())
                                .arg(deck),
                        true);
            }
            continue;
        }
        if (ControlObject::get(key("play")) <= 0 ||
                ControlObject::get(key("loop_enabled")) > 0) {
            continue;
        }
        const double samples = ControlObject::get(key("track_samples"));
        const double sampleRate = ControlObject::get(key("track_samplerate"));
        if (samples <= 0 || sampleRate <= 0) {
            continue;
        }
        const double position = ControlObject::get(key("playposition")) * samples;
        const auto pBeats = pTrack->getBeats();
        const double bpm = pBeats
                ? pBeats->getBpmAroundPosition(
                                mixxx::audio::FramePos::fromEngineSamplePos(position),
                                kLoopBeats)
                          .valueOr(0)
                : 0;
        const double seconds = bpm > 0 ? kLoopBeats * 60.0 / bpm : kLoopSeconds;
        const double length = seconds * sampleRate * 2;
        // A whole number of loops back, so the beat carries on
        const double back = std::ceil(kLateSeconds / seconds) * length;
        const double target = position - back;
        const double start = target - length / 2;
        if (start < 0) {
            continue;
        }
        qWarning() << "The stick of" << group << "is gone. Looping what is in memory.";
        ControlObject::set(key("loop_start_position"), start);
        ControlObject::set(key("loop_end_position"), start + length);
        ControlObject::set(key("loop_enabled"), 1);
        ControlObject::set(key("playposition"), target / samples);
        ControlObject::set(ConfigKey(QStringLiteral("[mobimixxx]"),
                                   QStringLiteral("emergency_loop")),
                deck);
    }
}

void RekordboxFeature::setUpBrowsing() {
    const auto setting = [this](const char* item) {
        return std::make_unique<ControlProxy>(
                QStringLiteral("[mobimixxx]"), QString::fromLatin1(item), this);
    };
    m_pBrowseCategories = setting("browse_categories");
    m_pBrowseMenu = setting("browse_menu");
    m_pBrowseTouch = setting("browse_touch");
    m_pInfoSource = setting("info_source");
    m_pBackground = setting("background");
    m_pBrowseCategories->connectValueChanged(this, [this] {
        applyMenu();
    });
    m_pBrowseMenu->connectValueChanged(this, [this] {
        if (m_stickPath.isEmpty()) {
            updatePanel();
        } else if (isListMenu()) {
            showRoot();
        } else {
            openCategory();
        }
    });
    m_pBrowseTouch->connectValueChanged(this, [this] {
        installTouchFilters();
    });
    m_pBackground->connectValueChanged(this, [this] {
        applyBackground();
    });
    m_pTouchFilter = new BrowseTouchFilter(m_pBrowseTouch.get(), this);
    connect(&m_menuWatcher,
            &QFutureWatcher<std::pair<QString, mixxx::rekordbox::StickMenu>>::finished,
            this,
            [this] {
                const auto [stick, menu] = m_menuWatcher.result();
                if (stick != m_stickPath) {
                    return;
                }
                m_stickMenu = menu;
                m_pRekordboxPlaylistModel->setStickSubColumn(menu.subColumn);
                applyMenu();
            });
    connect(&m_bankWatcher,
            &QFutureWatcher<std::pair<QString, QList<mixxx::rekordbox::HotCueBank>>>::finished,
            this,
            [this] {
                const auto [stick, banks] = m_bankWatcher.result();
                if (stick != m_stickPath) {
                    return;
                }
                m_hotCueBanks = banks;
                applyMenu();
            });
    // For the mapping: per deck, how many cues its bank has (0: none), the
    // pad pressed, and which pad's track is on the deck
    for (int deck = 1; deck <= kBankDecks; ++deck) {
        for (const char* name : {"hot_cue_bank_%1", "hot_cue_bank_press_%1", "hot_cue_bank_on_%1"}) {
            m_bankControls.push_back(std::make_unique<ControlObject>(
                    ConfigKey(QStringLiteral("[mobimixxx]"), QString::fromLatin1(name).arg(deck))));
        }
        ControlObject* pPress = m_bankControls[m_bankControls.size() - 2].get();
        // and each pad's colour (-1: none)
        for (int pad = 1; pad <= 16; ++pad) {
            m_bankColors.push_back(std::make_unique<ControlObject>(
                    ConfigKey(QStringLiteral("[mobimixxx]"),
                            QStringLiteral("hot_cue_bank_color_%1_%2").arg(deck).arg(pad))));
            m_bankColors.back()->set(-1);
        }
        connect(pPress, &ControlObject::valueChanged, this, [this, deck, pPress](double value) {
            if (value > 0) {
                pressBankPad(deck, static_cast<int>(value));
                pPress->set(0);
            }
        });
    }
    m_bankJumpTimer.setInterval(20);
    connect(&m_bankJumpTimer, &QTimer::timeout, this, &RekordboxFeature::jumpToBankCues);
    for (auto* pButton : {&m_filterKey, &m_filterBpm}) {
        pButton->setButtonMode(mixxx::control::ButtonMode::Toggle);
        connect(pButton, &ControlObject::valueChanged, this, &RekordboxFeature::updateFilter);
    }
    connect(&m_tagTrack, &ControlObject::valueChanged, this, [this](double value) {
        if (value > 0) {
            toggleTag();
        }
    });
    connect(&m_browseCategory,
            &ControlObject::valueChanged,
            this,
            &RekordboxFeature::openCategory);
    connect(&m_exit, &ControlObject::valueChanged, this, [this](double value) {
        if (value > 0) {
            exit();
        }
    });
    connect(m_pStickWriter, &StickWriter::idle, this, [this] {
        if (m_exiting) {
            ControlObject::set(ConfigKey(QStringLiteral("[mobimixxx]"), QStringLiteral("quit")), 1);
        }
    });
    connect(&m_saveMySettings, &ControlObject::valueChanged, this, [this](double value) {
        if (value > 0) {
            saveMySettings();
        }
    });
    connect(&m_ejectUsb, &ControlObject::valueChanged, this, [this](double value) {
        if (value > 0) {
            openEject();
        }
    });
    connect(&m_ejectWatcher, &QFutureWatcher<QString>::finished, this, [this] {
        const QString error = m_ejectWatcher.result();
        const QString name = QDir(m_ejectingStick).dirName();
        m_pStickWriter->notify(error.isEmpty()
                        ? tr("%1 can be pulled out now").arg(name)
                        : tr("%1 was not ejected: %2").arg(name, error),
                !error.isEmpty());
        if (error.isEmpty()) {
            m_ejectedSticks.insert(m_ejectingStick);
        }
        m_ejectingStick.clear();
        // Notice it is gone at once
        m_quietPolls = kPollsWithStick;
        pollDevices();
    });
    connect(&m_trackInfo, &ControlObject::valueChanged, this, [this](double value) {
        if (value > 0) {
            openTrackInfo();
        }
    });
    connect(&m_browseBack, &ControlObject::valueChanged, this, [this](double value) {
        if (value > 0) {
            goBack();
        }
    });
    m_browseListOpen.set(1);
    connect(&m_pollTimer, &QTimer::timeout, this, [this] {
        m_lateReads.set(ReadAheadManager::lateReads());
    });
    m_readAheadPool.setMaxThreadCount(1);
    m_readAheadPool.setThreadPriority(QThread::LowestPriority);
    connect(&PlayerInfo::instance(),
            &PlayerInfo::trackChanged,
            this,
            [this](const QString& group,
                    const TrackPointer& pNewTrack,
                    const TrackPointer& pOldTrack) {
                if (pOldTrack && group.startsWith(QStringLiteral("[Channel"))) {
                    saveCues(pOldTrack);
                }
                if (group.startsWith(QStringLiteral("[Channel")) && !m_bankJumps.contains(group)) {
                    // A track from the bank shown puts the bank on the deck;
                    // one from anywhere else takes it off
                    const QString loaded = pNewTrack ? pNewTrack->getLocation() : QString();
                    const int deckBank = m_deckBanks.value(group, -1);
                    if (category() == Category::HotCueBank && m_shownBank >= 0 &&
                            !loaded.isEmpty() && bankLocations(m_shownBank).contains(loaded)) {
                        setDeckBank(group, m_shownBank);
                    } else if (deckBank >= 0) {
                        setDeckBank(group, -1);
                    }
                }
                if (group.startsWith(QStringLiteral("[Channel"))) {
                    // The list shown when a track is loaded is the one
                    // CONTINUE follows; a track it loaded keeps that list
                    const QString loaded = pNewTrack ? pNewTrack->getLocation() : QString();
                    QStringList shown;
                    for (int row = 0; row < m_pRekordboxPlaylistModel->rowCount(); ++row) {
                        shown.append(m_pRekordboxPlaylistModel->getTrackLocation(
                                m_pRekordboxPlaylistModel->index(row, 0)));
                    }
                    if (!loaded.isEmpty() && shown.contains(loaded)) {
                        m_deckLists.insert(group, shown);
                    } else if (!m_deckLists.value(group).contains(loaded)) {
                        m_deckLists.remove(group);
                    }
                }
                if (pNewTrack && group != kPreviewGroup &&
                        !mixxx::StickCache::hasCopy(group, pNewTrack->getLocation())) {
                    // A deck that reads a copy has read the whole file already
                    const QString location = pNewTrack->getLocation();
                    m_readAheadPool.start([this, location] { readAhead(location, m_stopping); });
                }
            });
    connect(&m_fontSize, &ControlObject::valueChanged, this, &RekordboxFeature::applyFontSize);
    connect(m_pRekordboxPlaylistModel.get(),
            &RekordboxPlaylistModel::previewPressed,
            this,
            &RekordboxFeature::startPreview);
    connect(m_pRekordboxPlaylistModel.get(),
            &RekordboxPlaylistModel::previewReleased,
            this,
            &RekordboxFeature::stopPreview);
    connect(&PlayerInfo::instance(),
            &PlayerInfo::currentPlayingTrackChanged,
            this,
            [this](const TrackPointer& pTrack) {
                // Checking a track for a moment does not count as playing it
                constexpr int kPlayedMillis = 30000;
                const QDateTime started = QDateTime::currentDateTime();
                QTimer::singleShot(kPlayedMillis, this, [this, pTrack, started] {
                    if (PlayerInfo::instance().getCurrentPlayingTrack() == pTrack) {
                        if (!m_history.contains(pTrack->getLocation())) {
                            m_setlist.append({started, pTrack->getArtist(), pTrack->getTitle()});
                        }
                        addToHistory(pTrack);
                    }
                });
            });
    connect(&m_pollTimer, &QTimer::timeout, this, &RekordboxFeature::followMasterDeck);
    // The preview deck plays once the track is there, for as long as it is held
    connect(&m_previewTimer, &QTimer::timeout, this, [this] {
        constexpr int kMaxTries = 250;
        const TrackPointer pTrack = PlayerInfo::instance().getTrackInfo(kPreviewGroup);
        const bool loaded = ControlObject::get(ConfigKey(
                                    kPreviewGroup, QStringLiteral("track_loaded"))) > 0;
        if (loaded && pTrack && pTrack->getLocation() == m_previewLocation) {
            m_previewTimer.stop();
            ControlObject::set(ConfigKey(kPreviewGroup, QStringLiteral("playposition")),
                    m_previewFraction);
            ControlObject::set(ConfigKey(kPreviewGroup, QStringLiteral("play")), 1);
        } else if (++m_previewTries > kMaxTries) {
            m_previewTimer.stop();
        }
    });
}

void RekordboxFeature::storeSessionList(
        int playlistId, const QString& name, const QStringList& locations) {
    QSqlDatabase database = m_pTrackCollection->database();
    ScopedTransaction transaction(database);
    QSqlQuery query(database);
    query.prepare(QStringLiteral("DELETE FROM %1 WHERE playlist_id=:id")
                    .arg(kRekordboxPlaylistTracksTable));
    query.bindValue(":id", playlistId);
    if (!query.exec()) {
        LOG_FAILED_QUERY(query);
        return;
    }
    query.prepare(QStringLiteral("INSERT OR REPLACE INTO %1 (id, name) VALUES (:id, :name)")
                    .arg(kRekordboxPlaylistsTable));
    query.bindValue(":id", playlistId);
    query.bindValue(":name", name);
    if (!query.exec()) {
        LOG_FAILED_QUERY(query);
        return;
    }
    // Tracks of a stick that is gone are not in the library, so they are left
    // out until it is back
    query.prepare(QStringLiteral(
            "INSERT INTO %1 (playlist_id, track_id, position) "
            "SELECT :id, id, :position FROM %2 WHERE location=:location")
                    .arg(kRekordboxPlaylistTracksTable, kRekordboxLibraryTable));
    int position = 0;
    for (const auto& location : locations) {
        query.bindValue(":id", playlistId);
        query.bindValue(":position", ++position);
        query.bindValue(":location", location);
        if (!query.exec()) {
            LOG_FAILED_QUERY(query);
        }
    }
    transaction.commit();
}

RekordboxFeature::Category RekordboxFeature::category() const {
    return static_cast<Category>(static_cast<int>(m_browseCategory.get()));
}

bool RekordboxFeature::hasList(Category category) {
    return category == Category::Playlist || category == Category::Artist ||
            category == Category::Album || category == Category::Key ||
            category == Category::Genre || category == Category::Year ||
            category == Category::Bpm || category == Category::Rating ||
            (category >= Category::Folder && category <= Category::PlayCount &&
                    category != Category::FileName) ||
            category == Category::HotCueBank;
}

WBrowseList* RekordboxFeature::browseList() {
    if (!m_pBrowseList && m_pLibraryWidget) {
        m_pBrowseList = m_pLibraryWidget->window()->findChild<WBrowseList*>();
        if (m_pBrowseList) {
            connect(m_pBrowseList,
                    &WBrowseList::currentRowChanged,
                    this,
                    &RekordboxFeature::showListEntry);
            // The knob was pressed, so go on to the tracks
            connect(m_pBrowseList, &WBrowseList::entered, this, [this] {
                if (m_atRoot) {
                    openRootEntry();
                    return;
                }
                if (category() == Category::Folder && m_pBrowseList->currentItem()) {
                    const QString folder =
                            m_pBrowseList->currentItem()->data(Qt::UserRole).toString();
                    if (!foldersIn(folder).isEmpty()) {
                        m_folder = folder;
                        fillList();
                        showListEntry();
                        return;
                    }
                }
                ControlObject::set(ConfigKey(QStringLiteral("[Library]"),
                                           QStringLiteral("focused_widget")),
                        static_cast<double>(FocusWidget::TracksTable));
            });
            // A touch on the list of categories opens one
            connect(m_pBrowseList, &QListWidget::itemClicked, this, [this] {
                if (m_atRoot) {
                    openRootEntry();
                }
            });
        }
    }
    return m_pBrowseList;
}

void RekordboxFeature::setListOpen(bool open) {
    m_browseListOpen.set(open && hasList(category()) ? 1 : 0);
}

void RekordboxFeature::focusList() {
    const ConfigKey focusKey(
            QStringLiteral("[Library]"), QStringLiteral("focused_widget"));
    if (category() == Category::Playlist) {
        ControlObject::set(focusKey, static_cast<double>(FocusWidget::Sidebar));
    } else if (hasList(category()) && browseList()) {
        browseList()->setFocus();
    } else {
        ControlObject::set(focusKey, static_cast<double>(FocusWidget::TracksTable));
    }
}

void RekordboxFeature::openCategory() {
    m_atRoot = false;
    fillList();
    showCategory();
    setListOpen(true);
    updatePanel();
    focusList();
}

void RekordboxFeature::goBack() {
    // In a folder: up one, with the folder come from chosen
    if (category() == Category::Folder && !m_atRoot && isListFocused() &&
            m_folder.size() > topFolder().size()) {
        const QString from = m_folder;
        m_folder = QFileInfo(m_folder).path();
        fillList();
        if (WBrowseList* pList = browseList()) {
            for (int row = 0; row < pList->count(); ++row) {
                if (pList->item(row)->data(Qt::UserRole).toString() == from) {
                    const QSignalBlocker blocker(pList);
                    pList->setCurrentRow(row);
                }
            }
        }
        showListEntry();
        return;
    }
    if (isListMenu()) {
        // As on older players: from a list, or a category without one, BACK
        // goes to the list of categories
        if (m_atRoot || !hasList(category()) || isListFocused()) {
            showRoot();
            return;
        }
    }
    if (!hasList(category())) {
        m_browseCategory.set(static_cast<int>(Category::Playlist));
        openCategory();
        return;
    }
    setListOpen(true);
    focusList();
}

namespace {

ConfigKey bankKey(int bank) {
    return ConfigKey(QStringLiteral("[mobimixxx]"), QStringLiteral("playlist_bank_%1").arg(bank + 1));
}

} // namespace

WPlaylistBank* RekordboxFeature::playlistBank() {
    if (!m_pPlaylistBank && m_pLibraryWidget) {
        m_pPlaylistBank = m_pLibraryWidget->window()->findChild<WPlaylistBank*>();
        if (m_pPlaylistBank) {
            connect(m_pPlaylistBank, &WPlaylistBank::touched, this, &RekordboxFeature::touchBank);
            connect(m_pPlaylistBank, &WPlaylistBank::removeRequested, this, [this](int bank) {
                m_pConfig->remove(bankKey(bank));
                showBanks();
            });
            showBanks();
        }
    }
    return m_pPlaylistBank;
}

QString RekordboxFeature::bankEntry(int bank) const {
    return m_pConfig->getValueString(bankKey(bank));
}

void RekordboxFeature::showBanks() {
    WPlaylistBank* pBank = playlistBank();
    if (!pBank) {
        return;
    }
    QStringList names;
    QSqlQuery query(m_pTrackCollection->database());
    query.prepare(QStringLiteral("SELECT id FROM %1 WHERE name=:name").arg(kRekordboxPlaylistsTable));
    for (int bank = 0; bank < WPlaylistBank::kBanks; ++bank) {
        const QString entry = bankEntry(bank);
        bool found = false;
        if (!entry.isEmpty() && !m_stickPath.isEmpty()) {
            query.bindValue(QStringLiteral(":name"), QString(m_stickPath + entry));
            found = query.exec() && query.next();
            // Else the database stays locked
            query.finish();
        }
        names << (found ? entry.section(kPLaylistPathDelimiter, -1) : QString());
    }
    pBank->setNames(names);
}

void RekordboxFeature::touchBank(int bank) {
    if (m_stickPath.isEmpty()) {
        return;
    }
    const QString entry = bankEntry(bank);
    QSqlQuery query(m_pTrackCollection->database());
    query.prepare(QStringLiteral("SELECT id FROM %1 WHERE name=:name").arg(kRekordboxPlaylistsTable));
    query.bindValue(QStringLiteral(":name"), QString(m_stickPath + entry));
    const bool found = !entry.isEmpty() && query.exec() && query.next();
    query.finish();
    if (found) {
        // Its tracks, as if it was chosen among the folders
        m_stickPlaylist = m_stickPath + entry;
        m_pRekordboxPlaylistModel->setPlaylist(m_stickPlaylist);
        emit showTrackModel(m_pRekordboxPlaylistModel);
        return;
    }
    // A grey one takes the playlist that is chosen, not the whole stick
    if (m_stickPlaylist.startsWith(m_stickPath + kPLaylistPathDelimiter)) {
        m_pConfig->setValue(bankKey(bank), m_stickPlaylist.mid(m_stickPath.size()));
        showBanks();
    }
}

void RekordboxFeature::saveMySettings() {
    // As the players would start: from deck 1, and what all decks share
    const QString deck = QStringLiteral("[Channel1]");
    const auto get = [](const QString& group, const char* item) {
        return ControlObject::get(ConfigKey(group, QString::fromLatin1(item)));
    };
    const QString mobimixxx = QStringLiteral("[mobimixxx]");
    mixxx::rekordbox::MySettings settings;
    settings.quantize = get(deck, "quantize") > 0;
    settings.quantizeBeat = static_cast<int>(get(mobimixxx, "quantize_beat"));
    settings.autoCue = get(mobimixxx, "auto_cue") > 0;
    settings.autoCueLevel = static_cast<int>(get(mobimixxx, "auto_cue_level"));
    settings.masterTempo = get(deck, "keylock") > 0;
    settings.tempoRange = get(deck, "rateRange");
    settings.beatJumpBeats = get(deck, "beatjump_size");
    settings.timeRemain = get(QStringLiteral("[Controls]"), "ShowDurationRemaining") > 0;
    settings.vinylMode = m_jogMode.get() > 0;
    const QString stick = m_stickPath;
    m_pStickWriter->request(StickWriter::Item::MySettings,
            stick,
            tr("MY SETTINGS: quantize, beat jump, master tempo, tempo range, time "
               "and Auto Cue, for the players."),
            [stick, settings](StickWriter* pWriter) {
                for (const auto& [path, content] :
                        mixxx::rekordbox::mySettingsFiles(stick, settings)) {
                    if (const QString error = pWriter->replaceFile(stick, path, content);
                            !error.isEmpty()) {
                        return error;
                    }
                }
                return QString();
            });
}

void RekordboxFeature::saveCues(const TrackPointer& pTrack) {
    const auto analysis = mixxx::rekordbox::analysisOf(pTrack->getLocation());
    if (!analysis || !m_pStickWriter->enabled(StickWriter::Item::Cues)) {
        return;
    }
    const int pioneer = analysis->datPath.indexOf(QStringLiteral("/PIONEER/"), 0, Qt::CaseInsensitive);
    if (pioneer < 0) {
        return;
    }
    const QString stick = analysis->datPath.left(pioneer);
    // Ejected or pulled out: nothing to save to
    if (!QFileInfo::exists(stick)) {
        return;
    }
    const QString datPath = analysis->datPath;
    const QString extPath = datPath.left(datPath.size() - 3) + QStringLiteral("EXT");
    const auto readFile = [](const QString& path) {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    };
    const bool hasExt = QFile::exists(extPath);
    const auto saved = mixxx::rekordbox::readSavedCues(readFile(hasExt ? extPath : datPath));
    // Hot cues that were not loaded are kept as they are on the stick
    const bool hotCuesLoaded = analysis->hotCuesLoaded;
    auto cues = mixxx::rekordbox::cuesOfTrack(pTrack, analysis->timingOffset);
    if (!hotCuesLoaded) {
        cues = mixxx::rekordbox::withSavedHotCues(cues, saved);
    }
    if (!mixxx::rekordbox::cuesDiffer(cues, saved)) {
        return;
    }
    int hot = 0;
    for (const auto& cue : cues) {
        hot += cue.hotCue > 0 ? 1 : 0;
    }
    m_pStickWriter->request(StickWriter::Item::Cues,
            stick,
            tr("Cues of %1: %2 hot cues, %3 memory cues.")
                    .arg(pTrack->getTitle())
                    .arg(hot)
                    .arg(cues.size() - hot),
            [stick, datPath, extPath, hasExt, cues, hotCuesLoaded, readFile](
                    StickWriter* pWriter) {
                QStringList paths{datPath};
                if (hasExt) {
                    paths << extPath;
                }
                // Both files read again, in case the stick changed meanwhile.
                // A file without cue lists takes the cues of the other one.
                const auto reference =
                        mixxx::rekordbox::readSavedCues(readFile(hasExt ? extPath : datPath));
                const auto toWrite = hotCuesLoaded
                        ? cues
                        : mixxx::rekordbox::withSavedHotCues(cues, reference);
                for (const auto& path : paths) {
                    const QByteArray file = readFile(path);
                    auto old = mixxx::rekordbox::readSavedCues(file);
                    if (old.isEmpty()) {
                        old = reference;
                    }
                    const QByteArray changed = mixxx::rekordbox::replaceCues(file, toWrite, old);
                    if (changed.isEmpty()) {
                        return tr("a file of the track could not be read");
                    }
                    if (const QString error = pWriter->replaceFile(stick, path, changed);
                            !error.isEmpty()) {
                        return error;
                    }
                }
                return QString();
            });
}

void RekordboxFeature::exit() {
    m_exiting = true;
    constexpr int kDecks = 4;
    for (int deck = 1; deck <= kDecks; ++deck) {
        const TrackPointer pTrack =
                PlayerInfo::instance().getTrackInfo(QStringLiteral("[Channel%1]").arg(deck));
        if (pTrack) {
            saveCues(pTrack);
        }
    }
    saveTagLists();
    saveHistory();
    if (m_pStickWriter->isIdle()) {
        emit m_pStickWriter->idle();
    }
}

void RekordboxFeature::openTrackInfo() {
    if (!m_pLibraryWidget) {
        return;
    }
    const auto jumpTo = [pThis = QPointer<RekordboxFeature>(this)](
                                TrackInfoPanel::Jump jump, const QVariant& value) {
        if (pThis) {
            pThis->informationJump(jump, value);
        }
    };
    const auto rateIt = [pThis = QPointer<RekordboxFeature>(this)](
                                const TrackPointer& pTrack, int rating) {
        if (pThis) {
            pThis->rate(pTrack, rating);
        }
    };
    // On the browse screen, the track chosen there, as a player does
    if (m_pInfoSource && m_pInfoSource->get() <= 0 &&
            ControlObject::get(ConfigKey(QStringLiteral("[Skin]"),
                    QStringLiteral("show_maximized_library"))) > 0) {
        WTrackTableView* pView = m_pLibraryWidget->getCurrentTrackTableView();
        if (pView && pView->model() == m_pRekordboxPlaylistModel.get() &&
                pView->currentIndex().isValid()) {
            const TrackPointer pTrack = m_pRekordboxPlaylistModel->getTrack(pView->currentIndex());
            if (pTrack) {
                TrackInfoPanel::openTrack(m_pLibraryWidget, pTrack, jumpTo, rateIt);
                return;
            }
        }
    }
    // The master deck first, else the one that plays, else the first
    int deck = PlayerInfo::instance().getCurrentPlayingDeck() + 1;
    for (int other = 1; other <= 4; ++other) {
        if (ControlObject::get(ConfigKey(QStringLiteral("[Channel%1]").arg(other),
                    QStringLiteral("sync_leader"))) > 0) {
            deck = other;
        }
    }
    TrackInfoPanel::open(m_pLibraryWidget,
            std::max(1, deck),
            [pThis = QPointer<RekordboxFeature>(this)](
                    TrackInfoPanel::Jump jump, const QVariant& value) {
                if (pThis) {
                    pThis->informationJump(jump, value);
                }
            },
            [pThis = QPointer<RekordboxFeature>(this)](const TrackPointer& pTrack, int rating) {
                if (pThis) {
                    pThis->rate(pTrack, rating);
                }
            });
}

QString RekordboxFeature::stickOf(const QString& location) const {
    if (const auto analysis = mixxx::rekordbox::analysisOf(location)) {
        const int pioneer = analysis->datPath.indexOf(QStringLiteral("/PIONEER/"));
        if (pioneer > 0) {
            return analysis->datPath.left(pioneer);
        }
    }
    if (!m_stickPath.isEmpty() && location.startsWith(m_stickPath + QLatin1Char('/'))) {
        return m_stickPath;
    }
    return {};
}

void RekordboxFeature::rate(const TrackPointer& pTrack, int rating) {
    const QString location = pTrack->getLocation();
    pTrack->setRating(rating);
    QSqlDatabase database = m_pTrackCollection->database();
    QSqlQuery query(database);
    query.prepare(QStringLiteral("UPDATE %1 SET rating=:rating WHERE location=:location")
                    .arg(kRekordboxLibraryTable));
    query.bindValue(":rating", rating);
    query.bindValue(":location", location);
    if (!query.exec()) {
        LOG_FAILED_QUERY(query);
    }
    query.finish();
    QSqlQuery idQuery(database);
    idQuery.prepare(QStringLiteral("SELECT rb_id FROM %1 WHERE location=:location")
                    .arg(kRekordboxLibraryTable));
    idQuery.bindValue(":location", location);
    quint32 trackId = 0;
    if (idQuery.exec() && idQuery.next()) {
        trackId = idQuery.value(0).toUInt();
    }
    idQuery.finish();
    m_pRekordboxPlaylistModel->select();
    const QString stick = stickOf(location);
    if (stick.isEmpty() || trackId == 0 || !m_pStickWriter->enabled(StickWriter::Item::Rating)) {
        return;
    }
    m_pStickWriter->request(StickWriter::Item::Rating,
            stick,
            tr("Rating of %1: %2 of 5 stars.").arg(pTrack->getTitle()).arg(rating),
            [stick, trackId, rating](StickWriter* pWriter) {
                // Into export.pdb and the OneLibrary database, whichever the
                // stick has; the same track id in both
                const auto readAll = [](const QString& path) {
                    QFile file(path);
                    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
                };
                const QString pdbPath = mixxx::rekordbox::exportPdbPath(stick);
                const QString oneLibraryPath = mixxx::rekordbox::OneLibrary::pathOf(stick);
                if (!QFileInfo::exists(pdbPath) && oneLibraryPath.isEmpty()) {
                    return QStringLiteral("The stick has no rekordbox database");
                }
                if (QFileInfo::exists(pdbPath)) {
                    QByteArray pdb = readAll(pdbPath);
                    if (const QString error = mixxx::rekordbox::setTrackRating(&pdb, trackId, rating);
                            !error.isEmpty()) {
                        return error;
                    }
                    if (const QString error = pWriter->replaceFile(stick, pdbPath, pdb);
                            !error.isEmpty()) {
                        return error;
                    }
                }
                if (!oneLibraryPath.isEmpty()) {
                    QByteArray database = readAll(oneLibraryPath);
                    if (const QString error =
                                    mixxx::rekordbox::setOneLibraryRating(&database, trackId, rating);
                            !error.isEmpty()) {
                        return QStringLiteral("OneLibrary: %1").arg(error);
                    }
                    return pWriter->replaceFile(stick, oneLibraryPath, database);
                }
                return QString();
            });
}

void RekordboxFeature::playNextTracks() {
    constexpr int kDecks = 4;
    // A track ends when its deck stops at the very end
    constexpr double kEnd = 0.999;
    for (int deck = 1; deck <= kDecks; ++deck) {
        const QString group = QStringLiteral("[Channel%1]").arg(deck);
        const bool playing = ControlObject::get(ConfigKey(group, QStringLiteral("play"))) > 0;
        const bool wasPlaying = m_playingDecks.contains(group);
        if (playing) {
            m_playingDecks.insert(group);
            continue;
        }
        m_playingDecks.remove(group);
        if (!wasPlaying ||
                ControlObject::get(ConfigKey(QStringLiteral("[mobimixxx]"),
                        QStringLiteral("play_mode"))) <= 0 ||
                ControlObject::get(ConfigKey(group, QStringLiteral("playposition"))) < kEnd) {
            continue;
        }
        const TrackPointer pTrack = PlayerInfo::instance().getTrackInfo(group);
        const QStringList list = m_deckLists.value(group);
        const int row = pTrack ? static_cast<int>(list.indexOf(pTrack->getLocation())) : -1;
        if (row < 0 || row + 1 >= list.size()) {
            continue;
        }
        // The list as it was, so that the track number is its place in it
        const int playlistId = kContinueId + deck;
        storeSessionList(playlistId, QStringLiteral("CONTINUE %1").arg(deck), list);
        m_pContinueModel->setPlaylistById(playlistId);
        m_pContinueModel->select();
        for (int next = 0; next < m_pContinueModel->rowCount(); ++next) {
            const QModelIndex index = m_pContinueModel->index(next, 0);
            if (m_pContinueModel->getTrackLocation(index) != list.at(row + 1)) {
                continue;
            }
            const TrackPointer pNext = m_pContinueModel->getTrack(index);
            if (pNext) {
#ifdef __STEM__
                emit loadTrackToPlayer(pNext, group, mixxx::StemChannelSelection(), true);
#else
                emit loadTrackToPlayer(pNext, group, true);
#endif
            }
            break;
        }
    }
}

void RekordboxFeature::openEject() {
    if (!m_pLibraryWidget || !m_ejectingStick.isEmpty()) {
        return;
    }
    const QStringList sticks = m_knownDevicePaths;
    if (sticks.isEmpty()) {
        m_pStickWriter->notify(tr("No USB stick to eject"), false);
        return;
    }
    if (m_pMixRecorder && m_pMixRecorder->isCopying()) {
        m_pStickWriter->notify(tr("Saving to the USB stick: eject when it is done"), false);
        return;
    }
    QList<ChoicePanel::Choice> choices;
    for (const auto& stick : sticks) {
        choices.append({QDir(stick).dirName(), stick == m_stickPath, false});
    }
    const QRect touched(m_pLibraryWidget->width() - 1, 0, 1, 1);
    ChoicePanel::open(m_pLibraryWidget,
            touched,
            tr("EJECT USB"),
            choices,
            1,
            [pThis = QPointer<RekordboxFeature>(this), sticks](int chosen) {
                if (pThis && chosen >= 0 && chosen < sticks.size()) {
                    pThis->ejectStick(sticks.at(chosen));
                }
            });
}

void RekordboxFeature::ejectStick(const QString& stickPath) {
    constexpr int kDecks = 4;
    const auto onStick = [&stickPath](const TrackPointer& pTrack) {
        return pTrack && pTrack->getLocation().startsWith(stickPath + QLatin1Char('/'));
    };
    // Reading the stick itself, not a copy on this computer
    const auto readsStick = [onStick](const QString& group) {
        const TrackPointer pTrack = PlayerInfo::instance().getTrackInfo(group);
        return onStick(pTrack) && !mixxx::StickCache::hasCopy(group, pTrack->getLocation());
    };
    // A track that plays from it would stop
    for (int deck = 1; deck <= kDecks; ++deck) {
        const QString group = QStringLiteral("[Channel%1]").arg(deck);
        if (readsStick(group) &&
                ControlObject::get(ConfigKey(group, QStringLiteral("play"))) > 0) {
            m_pStickWriter->notify(
                    tr("Deck %1 plays from %2. Stop it first.")
                            .arg(deck)
                            .arg(QDir(stickPath).dirName()),
                    true);
            return;
        }
    }
    m_ejectingStick = stickPath;
    // What belongs on the stick first
    for (int deck = 1; deck <= kDecks; ++deck) {
        const TrackPointer pTrack =
                PlayerInfo::instance().getTrackInfo(QStringLiteral("[Channel%1]").arg(deck));
        if (onStick(pTrack)) {
            saveCues(pTrack);
        }
    }
    saveTagLists(stickPath);
    saveHistory(stickPath);
    const auto finish = [this, stickPath, onStick, readsStick] {
        // Nothing may read from it any more. Decks that read a copy keep
        // their track.
        stopPreview();
        for (const QString& group : {QStringLiteral("[Channel1]"),
                     QStringLiteral("[Channel2]"),
                     QStringLiteral("[Channel3]"),
                     QStringLiteral("[Channel4]"),
                     kPreviewGroup}) {
            const bool reads = group == kPreviewGroup
                    ? onStick(PlayerInfo::instance().getTrackInfo(group))
                    : readsStick(group);
            if (reads) {
                ControlObject::set(ConfigKey(group, QStringLiteral("play")), 0);
                ControlObject::set(ConfigKey(group, QStringLiteral("eject")), 1);
                ControlObject::set(ConfigKey(group, QStringLiteral("eject")), 0);
            }
        }
        // Give the decks a moment to let go of their files
        constexpr int kLetGoMillis = 500;
        QTimer::singleShot(kLetGoMillis, this, [this, stickPath] {
            m_ejectWatcher.setFuture(QtConcurrent::run(mixxx::ejectDrive, stickPath));
        });
    };
    if (m_pStickWriter->isIdle()) {
        finish();
        return;
    }
    auto pConnection = std::make_shared<QMetaObject::Connection>();
    *pConnection = connect(m_pStickWriter, &StickWriter::idle, this, [pConnection, finish] {
        QObject::disconnect(*pConnection);
        finish();
    });
}

void RekordboxFeature::loadTagList(const QString& stickPath) {
    if (stickPath.isEmpty() || m_savedTagLists.contains(stickPath)) {
        return;
    }
    const QStringList saved = mixxx::rekordbox::readTagList(stickPath);
    m_savedTagLists.insert(stickPath, saved);
    for (const auto& location : saved) {
        if (!m_tagList.contains(location)) {
            m_tagList.append(location);
        }
    }
    m_tagCount.set(m_tagList.size());
    m_pRekordboxPlaylistModel->setMarkedTracks(m_tagList, m_history);
}

void RekordboxFeature::saveTagLists(const QString& onlyStick) {
    if (!m_pStickWriter->enabled(StickWriter::Item::TagList)) {
        return;
    }
    for (auto it = m_savedTagLists.constBegin(); it != m_savedTagLists.constEnd(); ++it) {
        const QString stick = it.key();
        if (!onlyStick.isEmpty() && stick != onlyStick) {
            continue;
        }
        QStringList tracks;
        for (const auto& location : std::as_const(m_tagList)) {
            if (location.startsWith(stick + QLatin1Char('/'))) {
                tracks.append(location);
            }
        }
        if (tracks == it.value() || !QFileInfo::exists(stick)) {
            continue;
        }
        m_pStickWriter->request(StickWriter::Item::TagList,
                stick,
                tr("TAG LIST: %n track(s).", "", static_cast<int>(tracks.size())),
                [this, stick, tracks](StickWriter* pWriter) {
                    const QString error = pWriter->replaceFile(stick,
                            mixxx::rekordbox::tagListPath(stick),
                            mixxx::rekordbox::tagListFile(stick, tracks));
                    if (error.isEmpty()) {
                        m_savedTagLists.insert(stick, tracks);
                    }
                    return error;
                });
    }
}

void RekordboxFeature::saveHistory(const QString& onlyStick) {
    if (!m_pStickWriter->enabled(StickWriter::Item::History)) {
        return;
    }
    // What was played, by stick, in order
    QHash<QString, QStringList> played;
    QStringList sticks;
    for (const auto& location : std::as_const(m_history)) {
        const QString stick = stickOf(location);
        if (stick.isEmpty()) {
            continue;
        }
        if (!sticks.contains(stick)) {
            sticks.append(stick);
        }
        played[stick].append(location);
    }
    for (const auto& stick : std::as_const(sticks)) {
        if (!onlyStick.isEmpty() && stick != onlyStick) {
            continue;
        }
        // Saved once already this session (EJECT, then EXIT): only what came after
        const QStringList tracks = played.value(stick).mid(m_savedHistoryCount.value(stick));
        if (tracks.isEmpty() || !QFileInfo::exists(stick)) {
            continue;
        }
        // The ids of the tracks in the stick's export.pdb
        QList<quint32> trackIds;
        {
            QSqlQuery query(m_pTrackCollection->database());
            query.prepare(QStringLiteral("SELECT rb_id FROM %1 WHERE location=:location")
                            .arg(kRekordboxLibraryTable));
            for (const auto& location : tracks) {
                query.bindValue(":location", location);
                if (query.exec() && query.next() && query.value(0).toUInt() > 0) {
                    trackIds.append(query.value(0).toUInt());
                }
            }
            query.finish();
        }
        const int count = static_cast<int>(played.value(stick).size());
        const QString path = mixxx::rekordbox::historyPath(stick, m_sessionStart);
        m_pStickWriter->request(StickWriter::Item::History,
                stick,
                tr("HISTORY: %n track(s) played from this stick.",
                        "",
                        static_cast<int>(tracks.size())),
                [this, stick, path, tracks, trackIds, count](StickWriter* pWriter) {
                    // As a player writes it: a HISTORY playlist in export.pdb,
                    // which rekordbox imports
                    const QString pdbPath = mixxx::rekordbox::exportPdbPath(stick);
                    QFile file(pdbPath);
                    QString error;
                    if (trackIds.size() == tracks.size() && file.open(QIODevice::ReadOnly)) {
                        QByteArray pdb = file.readAll();
                        file.close();
                        QString name;
                        error = mixxx::rekordbox::addHistoryPlaylist(&pdb, trackIds, &name);
                        if (error.isEmpty()) {
                            error = pWriter->replaceFile(stick, pdbPath, pdb);
                            if (error.isEmpty()) {
                                m_savedHistoryCount.insert(stick, count);
                                return error;
                            }
                        }
                    }
                    // Else a playlist file next to it
                    error = pWriter->replaceFile(stick,
                            path,
                            mixxx::rekordbox::historyFile(stick, path, tracks));
                    if (error.isEmpty()) {
                        m_savedHistoryCount.insert(stick, count);
                    }
                    return error;
                });
    }
}

void RekordboxFeature::informationJump(TrackInfoPanel::Jump jump, const QVariant& value) {
    if (m_stickPath.isEmpty()) {
        return;
    }
    ControlObject::set(ConfigKey(QStringLiteral("[Skin]"), QStringLiteral("show_maximized_library")),
            1);
    Category category = Category::Artist;
    switch (jump) {
    case TrackInfoPanel::Jump::Album:
        category = Category::Album;
        break;
    case TrackInfoPanel::Jump::Genre:
        category = Category::Genre;
        break;
    case TrackInfoPanel::Jump::Bpm:
        category = Category::Bpm;
        break;
    case TrackInfoPanel::Jump::Key:
        category = Category::Key;
        break;
    default:
        break;
    }
    m_browseCategory.set(static_cast<int>(category));
    fillList();
    WBrowseList* pList = browseList();
    if (pList) {
        for (int row = 0; row < pList->count(); ++row) {
            if (pList->item(row)->data(Qt::UserRole) == value) {
                const QSignalBlocker blocker(pList);
                pList->setCurrentRow(row);
                pList->scrollToItem(pList->item(row), QAbstractItemView::PositionAtCenter);
                break;
            }
        }
    }
    showListEntry();
    setListOpen(true);
    ControlObject::set(ConfigKey(QStringLiteral("[Library]"), QStringLiteral("focused_widget")),
            static_cast<double>(FocusWidget::TracksTable));
}

void RekordboxFeature::applyFontSize() {
    // S, M and L, as on a player
    struct Size {
        int points;
        int rowHeight;
    };
    constexpr Size kSizes[] = {{12, 38}, {15, 46}, {18, 54}};
    const auto& size = kSizes[std::clamp(static_cast<int>(m_fontSize.get()), 0, 2)];
    QFont font = m_pLibrary->getTrackTableFont();
    font.setPointSize(size.points);
    m_pLibrary->setFont(font);
    m_pLibrary->setRowHeight(size.rowHeight);
    if (browseList()) {
        browseList()->setSizes(size.points, size.rowHeight);
    }
}

void RekordboxFeature::fillList() {
    WBrowseList* pList = browseList();
    if (!pList || category() == Category::Playlist || !hasList(category())) {
        return;
    }
    if (category() == Category::Folder) {
        // As a player: the folders in the one opened, from the top of the stick
        if (m_folder.isEmpty() || !m_folder.startsWith(topFolder())) {
            m_folder = topFolder();
        }
        const QSignalBlocker blocker(pList);
        pList->clear();
        // Files right in this folder, as a player lists them among its folders
        {
            QSqlQuery query(m_pTrackCollection->database());
            query.prepare(QStringLiteral("SELECT 1 FROM %1 WHERE rtrim(folder, '/') = :folder LIMIT 1")
                            .arg(kRekordboxLibraryTable));
            query.bindValue(QStringLiteral(":folder"), m_folder);
            if (query.exec() && query.next() && !foldersIn(m_folder).isEmpty()) {
                auto* pItem = new QListWidgetItem(tr("\u266a files here"), pList);
                pItem->setData(Qt::UserRole, QString(QStringLiteral("=") + m_folder));
            }
        }
        const QStringList folders = foldersIn(m_folder);
        for (const auto& folder : folders) {
            const bool more = !foldersIn(folder).isEmpty();
            auto* pItem = new QListWidgetItem(
                    QFileInfo(folder).fileName() + (more ? QStringLiteral("  ›") : QString()),
                    pList);
            pItem->setData(Qt::UserRole, folder);
        }
        pList->setCurrentRow(0);
        return;
    }
    if (category() == Category::HotCueBank) {
        const QSignalBlocker blocker(pList);
        pList->clear();
        for (int index = 0; index < m_hotCueBanks.size(); ++index) {
            auto* pItem = new QListWidgetItem(m_hotCueBanks.at(index).name, pList);
            pItem->setData(Qt::UserRole, index);
        }
        pList->setCurrentRow(0);
        return;
    }
    QString sql;
    switch (category()) {
    case Category::Artist:
        sql = QStringLiteral("SELECT DISTINCT artist, artist FROM %1 WHERE %2 ORDER BY artist COLLATE NOCASE");
        break;
    case Category::Album:
        sql = QStringLiteral("SELECT DISTINCT album, album FROM %1 WHERE %2 ORDER BY album COLLATE NOCASE");
        break;
    case Category::Key:
        sql = QStringLiteral("SELECT key, key_id FROM %1 WHERE %2 GROUP BY key_id ORDER BY key_id");
        break;
    case Category::Genre:
        sql = QStringLiteral("SELECT DISTINCT genre, genre FROM %1 WHERE %2 ORDER BY genre COLLATE NOCASE");
        break;
    case Category::Year:
        sql = QStringLiteral("SELECT DISTINCT year, year FROM %1 WHERE %2 ORDER BY year DESC");
        break;
    case Category::Rating:
        sql = QStringLiteral(
                "SELECT DISTINCT rating, rating FROM %1 WHERE %2 ORDER BY rating DESC");
        break;
    case Category::Folder:
        sql = QStringLiteral(
                "SELECT DISTINCT folder, folder FROM %1 WHERE %2 ORDER BY folder COLLATE NOCASE");
        break;
    case Category::DateAdded:
        sql = QStringLiteral(
                "SELECT DISTINCT date_added, date_added FROM %1 WHERE %2 ORDER BY date_added DESC");
        break;
    case Category::Label:
        sql = QStringLiteral("SELECT DISTINCT label, label FROM %1 WHERE %2 ORDER BY label COLLATE NOCASE");
        break;
    case Category::Remixer:
        sql = QStringLiteral(
                "SELECT DISTINCT remixer, remixer FROM %1 WHERE %2 ORDER BY remixer COLLATE NOCASE");
        break;
    case Category::OriginalArtist:
        sql = QStringLiteral(
                "SELECT DISTINCT original_artist, original_artist FROM %1 WHERE %2 "
                "ORDER BY original_artist COLLATE NOCASE");
        break;
    case Category::Color:
        sql = QStringLiteral("SELECT DISTINCT color, color FROM %1 WHERE %2");
        break;
    case Category::Time:
        // Whole minutes
        sql = QStringLiteral(
                "SELECT DISTINCT duration / 60, duration / 60 FROM %1 WHERE %2 ORDER BY 1");
        break;
    case Category::Bitrate:
        sql = QStringLiteral(
                "SELECT DISTINCT bitrate, bitrate FROM %1 WHERE %2 "
                "ORDER BY CAST(bitrate AS INTEGER) DESC");
        break;
    case Category::Comments:
        sql = QStringLiteral(
                "SELECT DISTINCT comment, comment FROM %1 WHERE %2 ORDER BY comment COLLATE NOCASE");
        break;
    case Category::PlayCount:
        sql = QStringLiteral(
                "SELECT DISTINCT coalesce(play_count, 0), coalesce(play_count, 0) FROM %1 "
                "WHERE %2 ORDER BY 1 DESC");
        break;
    default:
        // Whole beats a minute, as on a player
        sql = QStringLiteral(
                "SELECT DISTINCT CAST(bpm AS INTEGER), CAST(bpm AS INTEGER) "
                "FROM %1 WHERE %2 ORDER BY 1");
        break;
    }
    QSqlQuery query(m_pTrackCollection->database());
    query.prepare(sql.arg(kRekordboxLibraryTable,
            category() == Category::Folder
                    ? QStringLiteral("substr(location, 1, length(:stick))=:stick")
                    : QStringLiteral("substr(location, 1, length(:stick))=:stick AND rb_id > 0")));
    query.bindValue(QStringLiteral(":stick"), m_stickPath);
    if (!query.exec()) {
        LOG_FAILED_QUERY(query);
        return;
    }
    const QSignalBlocker blocker(pList);
    pList->clear();
    // rekordbox's track colours, in its order
    static const char* const kColorNames[] = {
            "PINK", "RED", "ORANGE", "YELLOW", "GREEN", "AQUA", "BLUE", "PURPLE"};
    QList<std::pair<int, QListWidgetItem*>> colors;
    while (query.next()) {
        QString text = query.value(0).toString();
        if (category() == Category::Rating) {
            // Stars, as on a player
            const int stars = std::clamp(query.value(1).toInt(), 0, 5);
            text = QString(stars, QChar(0x2605)) + QString(5 - stars, QChar(0x2606));
        } else if (category() == Category::Folder) {
            // From the top of the stick
            text = text.mid(m_stickPath.size());
            if (text.isEmpty()) {
                text = QStringLiteral("/");
            }
        } else if (category() == Category::Time) {
            text = tr("%1 min").arg(query.value(1).toInt());
        } else if (category() == Category::Bitrate) {
            text = text.isEmpty() || text == QLatin1String("0") ? QString() : tr("%1 kbps").arg(text);
        } else if (category() == Category::Color) {
            int order = 99;
            text = QString();
            for (int id = 1; id <= 8; ++id) {
                const QVariant color = mixxx::RgbColor::toQVariant(colorFromID(id));
                if (!query.value(1).isNull() && color.isValid() &&
                        color.toLongLong() == query.value(1).toLongLong()) {
                    order = id;
                    text = QString::fromLatin1(kColorNames[id - 1]);
                }
            }
            auto* pItem = new QListWidgetItem(text.isEmpty() ? tr("(none)") : text);
            pItem->setData(Qt::UserRole, query.value(1));
            if (order != 99) {
                pItem->setForeground(QColor(static_cast<QRgb>(query.value(1).toLongLong())));
            }
            colors.append({order, pItem});
            continue;
        }
        auto* pItem = new QListWidgetItem(text.isEmpty() ? tr("(none)") : text, pList);
        pItem->setData(Qt::UserRole, query.value(1));
    }
    std::stable_sort(colors.begin(), colors.end(), [](const auto& a, const auto& b) {
        return a.first < b.first;
    });
    for (const auto& [order, pItem] : std::as_const(colors)) {
        pList->addItem(pItem);
    }
    pList->setCurrentRow(0);
}

void RekordboxFeature::storeCategoryTracks(
        const QString& condition, const QVariant& value, const QString& order) {
    storeSessionList(kCategoryId, kCategoryName, {});
    QSqlDatabase database = m_pTrackCollection->database();
    ScopedTransaction transaction(database);
    QSqlQuery query(database);
    query.prepare(QStringLiteral(
            "INSERT INTO %1 (playlist_id, track_id, position) "
            "SELECT %2, id, ROW_NUMBER() OVER (ORDER BY %3) FROM %4 "
            "WHERE substr(location, 1, length(:stick))=:stick AND (%5) %6")
                    .arg(kRekordboxPlaylistTracksTable,
                            QString::number(kCategoryId),
                            order,
                            kRekordboxLibraryTable,
                            condition,
                            // Files rekordbox did not export: in FOLDER only
                            category() == Category::Folder ? QString()
                                                           : QStringLiteral("AND rb_id > 0")));
    query.bindValue(QStringLiteral(":stick"), m_stickPath);
    if (value.isValid()) {
        query.bindValue(QStringLiteral(":value"), value);
    }
    if (!query.exec()) {
        LOG_FAILED_QUERY(query);
    }
    transaction.commit();
}

void RekordboxFeature::showListEntry() {
    if (m_atRoot) {
        // Moving through the categories shows nothing yet
        return;
    }
    const QString byTitle = QStringLiteral("title COLLATE NOCASE");
    const QListWidgetItem* pItem = browseList() ? browseList()->currentItem() : nullptr;
    const QVariant value = pItem ? pItem->data(Qt::UserRole) : QVariant();
    m_shownBank = -1;
    if (category() == Category::HotCueBank) {
        // One row per cue, in the bank's order
        m_shownBank = pItem ? value.toInt() : -1;
        QStringList locations = bankLocations(m_shownBank);
        locations.removeAll(QString());
        storeSessionList(kCategoryId, kCategoryName, locations);
    } else if (!pItem) {
        storeCategoryTracks(QStringLiteral("0"), QVariant(), byTitle);
    } else if (category() == Category::Artist) {
        storeCategoryTracks(QStringLiteral("artist IS :value"), value, byTitle);
    } else if (category() == Category::Album) {
        storeCategoryTracks(QStringLiteral("album IS :value"),
                value,
                QStringLiteral("CAST(tracknumber AS INTEGER), ") + byTitle);
    } else if (category() == Category::Key) {
        storeCategoryTracks(QStringLiteral("key_id IS :value"), value, QStringLiteral("bpm"));
    } else if (category() == Category::Bpm) {
        storeCategoryTracks(QStringLiteral("CAST(bpm AS INTEGER)=:value"), value, byTitle);
    } else if (category() == Category::Genre) {
        storeCategoryTracks(QStringLiteral("genre IS :value"), value, byTitle);
    } else if (category() == Category::Year) {
        storeCategoryTracks(QStringLiteral("year IS :value"), value, byTitle);
    } else if (category() == Category::Rating) {
        storeCategoryTracks(QStringLiteral("coalesce(rating, 0) = coalesce(:value, 0)"),
                value,
                byTitle);
    } else if (category() == Category::Folder && value.toString().startsWith(QLatin1Char('='))) {
        // "files here": the folder's own files only
        storeCategoryTracks(QStringLiteral("rtrim(folder, '/') = :value"),
                value.toString().mid(1),
                QStringLiteral("filename COLLATE NOCASE"));
    } else if (category() == Category::Folder) {
        // The folder's tracks and those of the folders in it
        storeCategoryTracks(QStringLiteral("rtrim(folder, '/') = :value OR "
                                           "substr(folder, 1, length(:value) + 1) = :value || '/'"),
                value,
                QStringLiteral("filename COLLATE NOCASE"));
    } else if (category() == Category::DateAdded) {
        storeCategoryTracks(QStringLiteral("date_added IS :value"), value, byTitle);
    } else if (category() == Category::Label) {
        storeCategoryTracks(QStringLiteral("label IS :value"), value, byTitle);
    } else if (category() == Category::Remixer) {
        storeCategoryTracks(QStringLiteral("remixer IS :value"), value, byTitle);
    } else if (category() == Category::OriginalArtist) {
        storeCategoryTracks(QStringLiteral("original_artist IS :value"), value, byTitle);
    } else if (category() == Category::Color) {
        storeCategoryTracks(QStringLiteral("color IS :value"), value, byTitle);
    } else if (category() == Category::Time) {
        storeCategoryTracks(QStringLiteral("duration / 60 = :value"), value, QStringLiteral("duration"));
    } else if (category() == Category::Bitrate) {
        storeCategoryTracks(QStringLiteral("bitrate IS :value"), value, byTitle);
    } else if (category() == Category::Comments) {
        storeCategoryTracks(QStringLiteral("comment IS :value"), value, byTitle);
    } else if (category() == Category::PlayCount) {
        storeCategoryTracks(QStringLiteral("coalesce(play_count, 0) = :value"), value, byTitle);
    }
    m_pRekordboxPlaylistModel->setPlaylist(kCategoryName);
    emit showTrackModel(m_pRekordboxPlaylistModel, false);
}

void RekordboxFeature::showCategory() {
    QString playlist = m_stickPlaylist;
    switch (category()) {
    case Category::Playlist:
        break;
    case Category::Matching: {
        // What goes with the master deck: its key, or one that mixes with it,
        // and a tempo within the usual range of the fader
        constexpr double kRange = 0.06;
        QStringList keys;
        const auto matching = KeyUtils::getCompatibleKeys(m_masterKey);
        for (const auto key : matching) {
            keys << QString::number(static_cast<int>(key));
        }
        playlist = kCategoryName;
        if (m_masterBpm > 0 && !keys.isEmpty()) {
            storeCategoryTracks(
                    QStringLiteral("key_id IN (%1) AND abs(bpm/:value - 1) <= %2")
                            .arg(keys.join(QChar(',')), QString::number(kRange)),
                    m_masterBpm,
                    QStringLiteral("title COLLATE NOCASE"));
        } else {
            storeCategoryTracks(QStringLiteral("0"), QVariant(), QStringLiteral("title"));
        }
        break;
    }
    case Category::Track:
        playlist = kCategoryName;
        storeCategoryTracks(
                QStringLiteral("1"), QVariant(), QStringLiteral("title COLLATE NOCASE"));
        break;
    case Category::FileName:
        // Every track, by the name of its file
        playlist = kCategoryName;
        storeCategoryTracks(
                QStringLiteral("1"), QVariant(), QStringLiteral("filename COLLATE NOCASE"));
        break;
    case Category::Search:
        // Every track, narrowed down by what is typed
        playlist = kCategoryName;
        storeCategoryTracks(
                QStringLiteral("1"), QVariant(), QStringLiteral("title COLLATE NOCASE"));
        QTimer::singleShot(0, this, [] {
            ControlObject::set(ConfigKey(QStringLiteral("[Library]"),
                                       QStringLiteral("focused_widget")),
                    static_cast<double>(FocusWidget::Searchbar));
        });
        break;
    case Category::TagList:
        playlist = kTagListName;
        storeSessionList(kTagListId, kTagListName, m_tagList);
        break;
    case Category::History:
        playlist = kHistoryName;
        storeSessionList(kHistoryId, kHistoryName, m_history);
        break;
    default:
        if (!m_stickPath.isEmpty()) {
            showListEntry();
        }
        return;
    }
    if (playlist.isEmpty() || m_stickPath.isEmpty()) {
        return;
    }
    m_pRekordboxPlaylistModel->setPlaylist(playlist);
    emit showTrackModel(m_pRekordboxPlaylistModel, false);
}

void RekordboxFeature::startPreview(const QModelIndex& index, double fraction) {
    stopPreview();
    const TrackPointer pTrack = m_pRekordboxPlaylistModel->getTrack(index);
    if (!pTrack) {
        return;
    }
    m_previewLocation = pTrack->getLocation();
    m_previewFraction = fraction;
    m_previewTries = 0;
#ifdef __STEM__
    emit loadTrackToPlayer(pTrack, kPreviewGroup, mixxx::StemChannelSelection(), false);
#else
    emit loadTrackToPlayer(pTrack, kPreviewGroup, false);
#endif
    m_previewTimer.start(20);
}

void RekordboxFeature::stopPreview() {
    m_previewTimer.stop();
    ControlObject::set(ConfigKey(kPreviewGroup, QStringLiteral("play")), 0);
}

void RekordboxFeature::toggleTag() {
    WTrackTableView* pView = m_pLibraryWidget
            ? m_pLibraryWidget->getCurrentTrackTableView()
            : nullptr;
    if (!pView || pView->model() != m_pRekordboxPlaylistModel.get()) {
        return;
    }
    const QModelIndex index = pView->currentIndex();
    if (!index.isValid()) {
        return;
    }
    const QString location = m_pRekordboxPlaylistModel->getTrackLocation(index);
    if (m_tagList.removeAll(location) == 0) {
        // Up to 100 tracks from each stick, as on a player
        const QString stick = stickOf(location);
        const auto onStick = std::count_if(m_tagList.cbegin(),
                m_tagList.cend(),
                [&stick](const QString& tagged) {
                    return !stick.isEmpty() && tagged.startsWith(stick + QLatin1Char('/'));
                });
        if (onStick >= mixxx::rekordbox::kMaxTagListTracks) {
            return;
        }
        m_tagList.append(location);
    }
    m_tagCount.set(m_tagList.size());
    m_pRekordboxPlaylistModel->setMarkedTracks(m_tagList, m_history);
    if (category() == Category::TagList) {
        showCategory();
    }
}

void RekordboxFeature::addToHistory(const TrackPointer& pTrack) {
    if (!pTrack || m_history.contains(pTrack->getLocation())) {
        return;
    }
    m_history.append(pTrack->getLocation());
    m_historyCount.set(m_history.size());
    m_pRekordboxPlaylistModel->setMarkedTracks(m_tagList, m_history);
    if (category() == Category::History) {
        showCategory();
    }
}

void RekordboxFeature::followMasterDeck() {
    constexpr int kDecks = 4;
    int master = PlayerInfo::instance().getCurrentPlayingDeck() + 1;
    for (int deck = 1; deck <= kDecks; ++deck) {
        const QString group = QStringLiteral("[Channel%1]").arg(deck);
        if (ControlObject::get(ConfigKey(group, QStringLiteral("sync_leader"))) > 0 &&
                ControlObject::get(ConfigKey(group, QStringLiteral("play"))) > 0) {
            master = deck;
        }
    }
    if (master < 1 || master > kDecks) {
        // Keep what the last one had, so that nothing changes during a pause
        return;
    }
    const QString group = QStringLiteral("[Channel%1]").arg(master);
    const auto key = KeyUtils::keyFromNumericValue(
            ControlObject::get(ConfigKey(group, QStringLiteral("key"))));
    const double bpm = std::round(ControlObject::get(ConfigKey(group, QStringLiteral("bpm"))));
    const bool newKey = key != m_masterKey;
    const bool newBpm = bpm != m_masterBpm;
    m_masterKey = key;
    m_masterBpm = bpm;
    if (newKey) {
        m_pRekordboxPlaylistModel->setMasterKey(key);
    }
    if ((newKey || newBpm) && category() == Category::Matching) {
        showCategory();
    }
    if ((newKey && m_filterKey.toBool()) || (newBpm && m_filterBpm.toBool())) {
        updateFilter();
    }
}

void RekordboxFeature::updateFilter() {
    // In the language of the search box
    QStringList filters;
    if (m_filterKey.toBool() && m_masterKey != mixxx::track::io::key::INVALID) {
        filters << QStringLiteral("~key:%1").arg(KeyUtils::keyToString(
                m_masterKey, KeyUtils::KeyNotation::Traditional));
    }
    if (m_filterBpm.toBool() && m_masterBpm > 0) {
        // What the tempo fader reaches at its usual range
        constexpr double kRange = 0.06;
        filters << QStringLiteral("bpm:%1-%2")
                           .arg(m_masterBpm * (1 - kRange), 0, 'f', 1)
                           .arg(m_masterBpm * (1 + kRange), 0, 'f', 1);
    }
    m_pRekordboxPlaylistModel->setExtraFilter(filters.join(QChar(' ')));
    m_pRekordboxPlaylistModel->select();
}

void RekordboxFeature::findMySettings(const QStringList& devicePaths) {
    if (devicePaths.contains(m_mySettingsPath)) {
        return;
    }
    m_mySettingsPath.clear();
    for (const auto& path : devicePaths) {
        if (mixxx::rekordbox::readMySettings(path)) {
            m_mySettingsPath = path;
            break;
        }
    }
    const bool found = !m_mySettingsPath.isEmpty();
    m_mySettingsState.set(found ? 1 : 0);
    const bool automatic = ControlObject::get(ConfigKey(
                                   QStringLiteral("[mobimixxx]"),
                                   QStringLiteral("my_settings_auto"))) > 0;
    if (found && automatic) {
        applyMySettings();
    } else {
        m_mySettingsPrompt.forceSet(found ? 1 : 0);
    }
}

void RekordboxFeature::applyMySettings() {
    const auto settings = mixxx::rekordbox::readMySettings(m_mySettingsPath);
    if (m_mySettingsPath.isEmpty() || !settings) {
        return;
    }
    const auto set = [](const QString& group, const char* item, const auto& value) {
        if (value) {
            ControlObject::set(ConfigKey(group, QString::fromLatin1(item)),
                    static_cast<double>(*value));
        }
    };
    constexpr int kDecks = 4;
    for (int deck = 1; deck <= kDecks; ++deck) {
        const QString group = QStringLiteral("[Channel%1]").arg(deck);
        set(group, "quantize", settings->quantize);
        set(group, "beatjump_size", settings->beatJumpBeats);
        // These would be heard on a deck that plays
        if (ControlObject::get(ConfigKey(group, QStringLiteral("play"))) <= 0) {
            set(group, "keylock", settings->masterTempo);
            set(group, "rateRange", settings->tempoRange);
            set(group, "sync_enabled", settings->sync);
        }
    }
    set(QStringLiteral("[mobimixxx]"), "quantize_beat", settings->quantizeBeat);
    set(QStringLiteral("[mobimixxx]"), "auto_cue", settings->autoCue);
    set(QStringLiteral("[mobimixxx]"), "auto_cue_level", settings->autoCueLevel);
    set(QStringLiteral("[Controls]"), "ShowDurationRemaining", settings->timeRemain);
    if (settings->vinylMode) {
        // For the controller mapping, which keeps this per deck
        m_jogMode.forceSet(*settings->vinylMode ? 1 : 0);
    }
    m_mySettingsState.set(2);
    m_mySettingsPrompt.forceSet(0);
}

void RekordboxFeature::openPendingDevice() {
    if (m_openDevicePath.isEmpty()) {
        return;
    }
    const QString path = m_openDevicePath;
    m_openDevicePath.clear();
    ControlObject::set(ConfigKey(QStringLiteral("[mobimixxx]"),
                               QStringLiteral("emergency_loop")),
            0);
    TreeItem* pRoot = m_pSidebarModel->getRootItem();
    for (int row = 0; row < pRoot->childRows(); ++row) {
        const QVariantList data = pRoot->child(row)->getData().toList();
        if (!data.isEmpty() && data.first().toString() == path) {
            const QModelIndex index = m_pSidebarModel->index(row, 0);
            activateChild(index);
            // As on a player, plugging in a stick goes to its track list
            ControlObject::set(
                    ConfigKey(QStringLiteral("[Skin]"),
                            QStringLiteral("show_maximized_library")),
                    1.0);
            return;
        }
    }
}

void RekordboxFeature::refreshLibraryModels() {
}

void RekordboxFeature::showOpenStick() {
    // After a new skin (another SCREEN), show the stick that is open again
    emit m_pSidebarModel->layoutChanged();
    TreeItem* pRoot = m_pSidebarModel->getRootItem();
    for (int row = 0; row < pRoot->childRows(); ++row) {
        const QVariantList data = pRoot->child(row)->getData().toList();
        if (!data.isEmpty() && data.first().toString() == m_stickPath) {
            emit featureSelect(this, m_pSidebarModel->index(row, 0));
        }
    }
    emit showTrackModel(m_pRekordboxPlaylistModel);
    if (isListMenu()) {
        showRoot();
    } else {
        openCategory();
    }
}

void RekordboxFeature::activate() {
    qDebug() << "RekordboxFeature::activate()";

    // Let a worker thread do the XML parsing
    m_devicesFuture = QtConcurrent::run(findRekordboxDevices);
    m_devicesFutureWatcher.setFuture(m_devicesFuture);
    m_title = tr("(loading) Rekordbox");
    //calls a slot in the sidebar model such that 'Rekordbox (isLoading)' is displayed.
    emit featureIsLoading(this, true);

    emit enableCoverArtDisplay(true);
    if (!m_stickPath.isEmpty()) {
        // mobimixxx: a stick is open, as when the skin was loaded again
        QTimer::singleShot(0, this, &RekordboxFeature::showOpenStick);
        return;
    }
    emit switchToView("REKORDBOXHOME");
    emit disableSearch();
}

void RekordboxFeature::activateChild(const QModelIndex& index) {
    if (!index.isValid()) {
        return;
    }

    //access underlying TreeItem object
    TreeItem* item = static_cast<TreeItem*>(index.internalPointer());
    if (!(item && item->getData().isValid())) {
        return;
    }

    // TreeItem list data holds 2 values in a QList and have different meanings.
    // If the 2nd QList element IS_RECORDBOX_DEVICE, the 1st element is the
    // filesystem device path, and the parseDeviceDB concurrent thread to parse
    // the Rekcordbox database is initiated. If the 2nd element is
    // IS_NOT_RECORDBOX_DEVICE, the 1st element is the playlist path and it is
    // activated.
    QList<QVariant> data = item->getData().toList();
    QString playlist = data[0].toString();
    bool doParseDeviceDB = data[1].toString() == IS_RECORDBOX_DEVICE;

    qDebug() << "RekordboxFeature::activateChild " << item->getLabel()
             << " playlist: " << playlist << " doParseDeviceDB: " << doParseDeviceDB;

    if (doParseDeviceDB) {
        qDebug() << "Parse Rekordbox Device DB: " << playlist;

        // parseDeviceDB() runs on a worker thread, which must not show the
        // sandbox permission dialogs, so ask for access here. Ask for the
        // whole device (playlist holds its path): that also covers the ANLZ
        // files and the tracks, so loading a track from it doesn't ask again.
        mixxx::FileInfo deviceInfo(playlist);
        if (!Sandbox::askForAccess(&deviceInfo)) {
            return;
        }

        // Let a worker thread do the XML parsing
        m_tracksFuture = QtConcurrent::run(parseDeviceDB, static_cast<Library*>(parent())->dbConnectionPool(), item);
        m_tracksFutureWatcher.setFuture(m_tracksFuture);

        // This device is now a playlist element, future activations should treat is
        // as such
        data[1] = QVariant(IS_NOT_RECORDBOX_DEVICE);
        item->setData(QVariant(data));
    } else {
        qDebug() << "Activate Rekordbox Playlist: " << playlist;
        m_stickPlaylist = playlist;
        m_stickPath = playlist.section(kPLaylistPathDelimiter, 0, 0);
        loadTagList(m_stickPath);
        // Not through showCategory(), as this is called for every step of the
        // knob and must not take the focus
        m_browseCategory.set(static_cast<int>(Category::Playlist));
        m_pRekordboxPlaylistModel->setPlaylist(playlist);
        emit showTrackModel(m_pRekordboxPlaylistModel);
    }
}

void RekordboxFeature::onRekordboxDevicesFound() {
    const QList<TreeItem*> result = m_devicesFuture.result();
    auto foundDevices = std::vector<std::unique_ptr<TreeItem>>(result.cbegin(), result.cend());

    clearLastRightClickedIndex();

    TreeItem* root = m_pSidebarModel->getRootItem();
    QSqlDatabase database = m_pTrackCollection->database();

    if (foundDevices.size() == 0) {
        // No Rekordbox devices found
        ScopedTransaction transaction(database);

        dropTable(database, kRekordboxPlaylistTracksTable);
        dropTable(database, kRekordboxPlaylistsTable);
        dropTable(database, kRekordboxLibraryTable);

        // Create new temporary Rekordbox database tables
        createLibraryTable(database, kRekordboxLibraryTable);
        createPlaylistsTable(database, kRekordboxPlaylistsTable);
        createPlaylistTracksTable(database, kRekordboxPlaylistTracksTable);

        transaction.commit();

        if (root->childRows() > 0) {
            // Devices have since been unmounted
            m_pSidebarModel->removeRows(0, root->childRows());
            // Do not leave a track list on screen that can no longer be played
            emit switchToView(QStringLiteral("REKORDBOXHOME"));
        }
    } else {
        for (int deviceIndex = 0; deviceIndex < root->childRows(); deviceIndex++) {
            TreeItem* child = root->child(deviceIndex);
            bool removeChild = true;

            for (const auto& pDeviceFound : foundDevices) {
                if (pDeviceFound->getLabel() == child->getLabel()) {
                    removeChild = false;
                    break;
                }
            }

            if (removeChild) {
                // Device has since been unmounted, cleanup DB
                clearDeviceTables(database, child);

                m_pSidebarModel->removeRows(deviceIndex, 1);
            }
        }

        std::vector<std::unique_ptr<TreeItem>> childrenToAdd;

        for (auto&& pDeviceFound : foundDevices) {
            bool addNewChild = true;
            for (int deviceIndex = 0; deviceIndex < root->childRows(); deviceIndex++) {
                TreeItem* child = root->child(deviceIndex);

                if (pDeviceFound->getLabel() == child->getLabel()) {
                    // This device already exists in the TreeModel, don't add or parse is again
                    addNewChild = false;
                }
            }

            if (addNewChild) {
                childrenToAdd.push_back(std::move(pDeviceFound));
            }
        }

        if (!childrenToAdd.empty()) {
            m_pSidebarModel->insertTreeItemRows(std::move(childrenToAdd), 0);
        }
    }

    // calls a slot in the sidebarmodel such that 'isLoading' is removed from the feature title.
    m_title = tr("Rekordbox");
    emit featureLoadingFinished(this);
    openPendingDevice();
}

QList<int> RekordboxFeature::menuCategories() const {
    namespace menu = mixxx::rekordbox::menu;
    if (!m_pBrowseCategories || m_pBrowseCategories->get() <= 0 || !m_stickMenu.isValid()) {
        QList<int> all = WBrowseCategories::allCategories();
        // Offered when the stick has hot cue bank lists
        if (!m_hotCueBanks.isEmpty()) {
            all.append(static_cast<int>(Category::HotCueBank));
        }
        return all;
    }
    static const QHash<int, Category> kCategories = {
            {menu::kGenre, Category::Genre},
            {menu::kArtist, Category::Artist},
            {menu::kAlbum, Category::Album},
            {menu::kTrack, Category::Track},
            {menu::kPlaylist, Category::Playlist},
            {menu::kBpm, Category::Bpm},
            {menu::kRating, Category::Rating},
            {menu::kYear, Category::Year},
            {menu::kKey, Category::Key},
            {menu::kHistory, Category::History},
            {menu::kMatching, Category::Matching},
            {menu::kSearch, Category::Search},
            {menu::kFolder, Category::Folder},
            {menu::kDateAdded, Category::DateAdded},
            {menu::kLabel, Category::Label},
            {menu::kRemixer, Category::Remixer},
            {menu::kOriginalArtist, Category::OriginalArtist},
            {menu::kColor, Category::Color},
            {menu::kTime, Category::Time},
            {menu::kBitrate, Category::Bitrate},
            {menu::kFileName, Category::FileName},
            {menu::kComments, Category::Comments},
            {menu::kPlayCount, Category::PlayCount},
            {menu::kHotCueBank, Category::HotCueBank},
    };
    QList<int> categories;
    for (const int kind : m_stickMenu.categories) {
        // Others (FOLDER, DATE ADDED, LABEL...) are not offered here yet
        const auto found = kCategories.constFind(kind);
        if (found != kCategories.constEnd() && !categories.contains(static_cast<int>(*found))) {
            categories.append(static_cast<int>(*found));
        }
    }
    // The tag list has its own button on a player
    if (!categories.contains(static_cast<int>(Category::TagList))) {
        categories.append(static_cast<int>(Category::TagList));
    }
    return categories;
}

void RekordboxFeature::loadStickMenu() {
    const QString stick = m_stickPath;
    if (stick.isEmpty()) {
        return;
    }
    m_menuWatcher.setFuture(QtConcurrent::run([stick] {
        mixxx::rekordbox::StickMenu menu;
        QFile pdb(mixxx::rekordbox::exportPdbPath(stick));
        if (pdb.open(QIODevice::ReadOnly)) {
            menu = mixxx::rekordbox::readStickMenu(pdb.readAll());
        }
        if (!menu.isValid()) {
            const QString file = mixxx::rekordbox::OneLibrary::pathOf(stick);
            if (!file.isEmpty()) {
                mixxx::rekordbox::OneLibrary library(file);
                menu = mixxx::rekordbox::readOneLibraryMenu(&library);
            }
        }
        return std::make_pair(stick, menu);
    }));
    m_hotCueBanks.clear();
    for (int deck = 1; deck <= kBankDecks; ++deck) {
        setDeckBank(QStringLiteral("[Channel%1]").arg(deck), -1);
    }
    m_bankWatcher.setFuture(QtConcurrent::run([stick] {
        QList<mixxx::rekordbox::HotCueBank> banks;
        const QString file = mixxx::rekordbox::OneLibrary::pathOf(stick);
        if (!file.isEmpty()) {
            mixxx::rekordbox::OneLibrary library(file);
            banks = mixxx::rekordbox::readHotCueBanks(&library);
        }
        return std::make_pair(stick, banks);
    }));
}

void RekordboxFeature::checkStick() {
    if (m_stickPath.isEmpty()) {
        m_pStickWriter->notify(tr("No USB stick to check"), false);
        return;
    }
    if (m_checkWatcher.isRunning()) {
        return;
    }
    QList<mixxx::rekordbox::StickCheckTrack> tracks;
    QSqlQuery query(m_pTrackCollection->database());
    query.prepare(QStringLiteral("SELECT title, artist, location, analyze_path, duration FROM %1 "
                                 "WHERE substr(location, 1, length(:stick))=:stick AND rb_id > 0")
                    .arg(kRekordboxLibraryTable));
    query.bindValue(QStringLiteral(":stick"), m_stickPath);
    if (query.exec()) {
        while (query.next()) {
            tracks.append({query.value(0).toString(),
                    query.value(1).toString(),
                    query.value(2).toString(),
                    query.value(3).toString(),
                    query.value(4).toInt()});
        }
    }
    m_pStickWriter->notify(tr("Checking %1 tracks...").arg(tracks.size()), false);
    const QString stick = m_stickPath;
    m_checkWatcher.setFuture(QtConcurrent::run([stick, tracks] {
        return mixxx::rekordbox::checkStick(stick, tracks);
    }));
}

QString RekordboxFeature::topFolder() const {
    return QDir::cleanPath(m_stickPath);
}

QStringList RekordboxFeature::stickFolders() const {
    QStringList folders;
    QSqlQuery query(m_pTrackCollection->database());
    query.prepare(QStringLiteral("SELECT DISTINCT folder FROM %1 WHERE "
                                 "substr(location, 1, length(:stick))=:stick")
                    .arg(kRekordboxLibraryTable));
    query.bindValue(QStringLiteral(":stick"), m_stickPath);
    if (!query.exec()) {
        return folders;
    }
    const QString top = topFolder();
    while (query.next()) {
        // The folder, and those above it up to the top of the stick
        QString folder = QDir::cleanPath(query.value(0).toString());
        while (folder.size() > top.size() && folder.startsWith(top) && !folders.contains(folder)) {
            folders.append(folder);
            folder = QFileInfo(folder).path();
        }
    }
    return folders;
}

QStringList RekordboxFeature::foldersIn(const QString& folder) const {
    QStringList inside;
    const QStringList folders = stickFolders();
    for (const auto& candidate : folders) {
        if (QFileInfo(candidate).path() == folder) {
            inside.append(candidate);
        }
    }
    std::sort(inside.begin(), inside.end(), [](const QString& a, const QString& b) {
        return QString::compare(a, b, Qt::CaseInsensitive) < 0;
    });
    return inside;
}

QStringList RekordboxFeature::bankLocations(int index) const {
    QStringList locations;
    if (index < 0 || index >= m_hotCueBanks.size()) {
        return locations;
    }
    QSqlQuery query(m_pTrackCollection->database());
    query.prepare(QStringLiteral("SELECT location FROM %1 WHERE rb_id=:id AND "
                                 "substr(location, 1, length(:stick))=:stick LIMIT 1")
                    .arg(kRekordboxLibraryTable));
    for (const auto& cue : m_hotCueBanks.at(index).cues) {
        query.bindValue(QStringLiteral(":id"), cue.contentId);
        query.bindValue(QStringLiteral(":stick"), m_stickPath);
        locations.append(query.exec() && query.next() ? query.value(0).toString() : QString());
    }
    return locations;
}

void RekordboxFeature::setDeckBank(const QString& group, int index) {
    const int deck = group.mid(8, 1).toInt();
    if (deck < 1 || deck > kBankDecks || m_bankControls.size() < static_cast<size_t>(deck) * 3) {
        return;
    }
    const bool valid = index >= 0 && index < m_hotCueBanks.size();
    if (valid) {
        m_deckBanks.insert(group, index);
    } else {
        m_deckBanks.remove(group);
    }
    auto* pCount = m_bankControls[(deck - 1) * 3].get();
    auto* pOn = m_bankControls[(deck - 1) * 3 + 2].get();
    for (int pad = 1; pad <= 16 && m_bankColors.size() >= static_cast<size_t>(deck) * 16; ++pad) {
        int color = -1;
        if (valid && pad <= m_hotCueBanks.at(index).cues.size()) {
            color = mixxx::rekordbox::rekordboxHotCueColor(
                    m_hotCueBanks.at(index).cues.at(pad - 1).colorCode);
        }
        m_bankColors[(deck - 1) * 16 + pad - 1]->set(color);
    }
    pCount->set(valid ? static_cast<double>(m_hotCueBanks.at(index).cues.size()) : 0);
    // The pad whose track is on the deck
    int on = 0;
    const TrackPointer pTrack = PlayerInfo::instance().getTrackInfo(group);
    if (valid && pTrack) {
        on = static_cast<int>(bankLocations(index).indexOf(pTrack->getLocation())) + 1;
    }
    pOn->set(on);
}

void RekordboxFeature::pressBankPad(int deck, int number) {
    const QString group = QStringLiteral("[Channel%1]").arg(deck);
    const int index = m_deckBanks.value(group, -1);
    if (index < 0 || index >= m_hotCueBanks.size() || number < 1 ||
            number > m_hotCueBanks.at(index).cues.size()) {
        return;
    }
    const QString location = bankLocations(index).value(number - 1);
    if (location.isEmpty()) {
        return;
    }
    const qint64 micros = m_hotCueBanks.at(index).cues.at(number - 1).startMicros;
    const bool playing = ControlObject::get(ConfigKey(group, QStringLiteral("play"))) > 0;
    m_bankJumps.insert(group, {location, micros, playing, 0});
    m_bankJumpTries = 0;
    const TrackPointer pLoaded = PlayerInfo::instance().getTrackInfo(group);
    if (pLoaded && pLoaded->getLocation() == location) {
        // The same track: at once
        m_bankJumps[group].settled = kBankSettleTicks;
        jumpToBankCues();
        return;
    }
    // The track, found as the browse lists find theirs, so its cues come too
    storeSessionList(kBankTrackId, QStringLiteral("HOT CUE BANK"), {location});
    m_pContinueModel->setPlaylistById(kBankTrackId);
    m_pContinueModel->select();
    const TrackPointer pTrack = m_pContinueModel->rowCount() > 0
            ? m_pContinueModel->getTrack(m_pContinueModel->index(0, 0))
            : TrackPointer();
    if (!pTrack) {
        m_bankJumps.remove(group);
        return;
    }
    // Loaded stopped, moved to the cue, then started if the deck was playing
#ifdef __STEM__
    emit loadTrackToPlayer(pTrack, group, mixxx::StemChannelSelection(), false);
#else
    emit loadTrackToPlayer(pTrack, group, false);
#endif
    m_bankJumpTimer.start();
}

void RekordboxFeature::jumpToBankCues() {
    constexpr int kMaxTries = 250;
    for (auto it = m_bankJumps.begin(); it != m_bankJumps.end();) {
        const QString& group = it.key();
        BankJump& jump = it.value();
        const TrackPointer pTrack = PlayerInfo::instance().getTrackInfo(group);
        const double duration = ControlObject::get(ConfigKey(group, QStringLiteral("duration")));
        const bool loaded = ControlObject::get(ConfigKey(group, QStringLiteral("track_loaded"))) > 0;
        // Its own track, loaded, and past the deck's move to its cue on loading
        if (!pTrack || pTrack->getLocation() != jump.location || !loaded || duration <= 0 ||
                ++jump.settled < kBankSettleTicks) {
            ++it;
            continue;
        }
        ControlObject::set(ConfigKey(group, QStringLiteral("playposition")),
                std::clamp(static_cast<double>(jump.micros) / 1e6 / duration, 0.0, 1.0));
        if (jump.play) {
            ControlObject::set(ConfigKey(group, QStringLiteral("play")), 1);
        }
        setDeckBank(group, m_deckBanks.value(group, -1));
        it = m_bankJumps.erase(it);
    }
    if (m_bankJumps.isEmpty() || ++m_bankJumpTries > kMaxTries) {
        m_bankJumps.clear();
        m_bankJumpTimer.stop();
    }
}

void RekordboxFeature::applyMenu() {
    constexpr int kMaxMenu = 16;
    const QList<int> categories = menuCategories();
    const int count = std::min(static_cast<int>(categories.size()), kMaxMenu);
    for (int i = 0; i < kMaxMenu; ++i) {
        ControlObject::set(ConfigKey(QStringLiteral("[mobimixxx]"), QStringLiteral("menu_%1").arg(i)),
                i < count ? categories[i] : 0);
    }
    ControlObject::set(ConfigKey(QStringLiteral("[mobimixxx]"), QStringLiteral("menu_count")),
            count);
    if (m_stickPath.isEmpty() || categories.isEmpty()) {
        return;
    }
    if (m_atRoot) {
        showRoot();
    } else if (!categories.contains(static_cast<int>(category()))) {
        m_browseCategory.set(categories.first());
        openCategory();
    }
}

bool RekordboxFeature::isListMenu() const {
    return m_pBrowseMenu && m_pBrowseMenu->get() > 0;
}

bool RekordboxFeature::isListFocused() const {
    if (category() == Category::Playlist) {
        return static_cast<int>(ControlObject::get(ConfigKey(
                       QStringLiteral("[Library]"), QStringLiteral("focused_widget")))) ==
                static_cast<int>(FocusWidget::Sidebar);
    }
    return m_pBrowseList && m_pBrowseList->hasFocus();
}

void RekordboxFeature::updatePanel() {
    // Beside the tracks: the playlists, or the list of the category (or of
    // the categories)
    ControlObject::set(ConfigKey(QStringLiteral("[mobimixxx]"), QStringLiteral("browse_panel")),
            m_atRoot || category() != Category::Playlist ? 1 : 0);
}

void RekordboxFeature::showRoot() {
    WBrowseList* pList = browseList();
    if (!pList || !isListMenu()) {
        return;
    }
    m_atRoot = true;
    {
        const QSignalBlocker blocker(pList);
        pList->clear();
        const QList<int> categories = menuCategories();
        for (const int entry : categories) {
            auto* pItem = new QListWidgetItem(WBrowseCategories::name(entry), pList);
            pItem->setData(Qt::UserRole, entry);
            if (entry == static_cast<int>(category())) {
                pList->setCurrentItem(pItem);
            }
        }
        if (!pList->currentItem()) {
            pList->setCurrentRow(0);
        }
    }
    m_browseListOpen.set(1);
    updatePanel();
    pList->setFocus();
}

void RekordboxFeature::openRootEntry() {
    const QListWidgetItem* pItem = m_pBrowseList ? m_pBrowseList->currentItem() : nullptr;
    if (!m_atRoot || !pItem) {
        return;
    }
    m_atRoot = false;
    m_browseCategory.set(pItem->data(Qt::UserRole).toInt());
    openCategory();
}

void RekordboxFeature::applyBackground() {
    if (!m_pLibraryWidget) {
        return;
    }
    if (!m_pSkinRoot) {
        // The skin's own top widget holds its style
        for (QWidget* pWidget = m_pLibraryWidget; pWidget; pWidget = pWidget->parentWidget()) {
            if (pWidget->objectName() == QLatin1String("Mixxx")) {
                m_pSkinRoot = pWidget;
                m_baseStyle = pWidget->styleSheet();
                break;
            }
        }
        if (!m_pSkinRoot) {
            return;
        }
    }
    struct Colors {
        const char* background;
        const char* alternate;
    };
    // BLACK, GREY, NAVY, BROWN
    constexpr Colors kColors[] = {{"#000000", "#242424"},
            {"#1c1c1e", "#2e2e32"},
            {"#07101f", "#152238"},
            {"#170f08", "#2a1e12"}};
    const int choice = std::clamp(static_cast<int>(m_pBackground->get()), 0, 3);
    QString style = m_baseStyle;
    if (choice > 0) {
        const QString background = QString::fromLatin1(kColors[choice].background);
        const QString alternate = QString::fromLatin1(kColors[choice].alternate);
        style += QStringLiteral(
                "\n/* BACKGROUND on UTILITY */\n"
                "#Mixxx, #Lane, #Utility, #TrackInfo, #WaveBox, #BeatNumbers, #PhraseNames, "
                "#CueBox, #Deck { background-color: %1; }\n"
                "WTrackTableView { background-color: %1; alternate-background-color: %2; }\n"
                "WBrowseList { background-color: %1; alternate-background-color: %2; }\n"
                "WLibrarySidebar, QTextBrowser, WLibraryTextBrowser { background-color: %1; }\n")
                         .arg(background, alternate);
    }
    if (m_pSkinRoot->styleSheet() != style) {
        m_pSkinRoot->setStyleSheet(style);
    }
}

void RekordboxFeature::installTouchFilters() {
    if (!m_pLibraryWidget || !m_pTouchFilter) {
        return;
    }
    QWidget* pWindow = m_pLibraryWidget->window();
    QList<QWidget*> targets;
    const auto tables = pWindow->findChildren<WTrackTableView*>();
    for (auto* pTable : tables) {
        targets.append(pTable->viewport());
    }
    const auto lists = pWindow->findChildren<WBrowseList*>();
    for (auto* pList : lists) {
        targets.append(pList->viewport());
    }
    const auto sidebars = pWindow->findChildren<WLibrarySidebar*>();
    for (auto* pSidebar : sidebars) {
        targets.append(pSidebar->viewport());
    }
    const auto categories = pWindow->findChildren<WBrowseCategories*>();
    for (auto* pCategories : categories) {
        targets.append(pCategories);
    }
    const auto banks = pWindow->findChildren<WPlaylistBank*>();
    for (auto* pBank : banks) {
        targets.append(pBank);
    }
    static const char* const kInstalled = "mobimixxxTouchFilter";
    for (QWidget* pTarget : std::as_const(targets)) {
        if (pTarget && !pTarget->property(kInstalled).toBool()) {
            pTarget->installEventFilter(m_pTouchFilter);
            pTarget->setProperty(kInstalled, true);
        }
    }
}

void RekordboxFeature::onTracksFound() {
    qDebug() << "onTracksFound";
    m_pSidebarModel->triggerRepaint();

    QString devicePlaylist;
    try {
        devicePlaylist = m_tracksFuture.result();
    } catch (const std::exception& e) {
        qWarning() << "Failed to load Rekordbox database:" << e.what();
        return;
    }

    qDebug() << "Show Rekordbox Device Playlist: " << devicePlaylist;

    m_stickPlaylist = devicePlaylist;
    m_stickPath = devicePlaylist;
    loadTagList(m_stickPath);
    showBanks();
    m_stickMenu = {};
    m_pRekordboxPlaylistModel->setStickSubColumn(0);
    loadStickMenu();
    m_browseCategory.set(static_cast<int>(Category::Playlist));
    m_atRoot = false;
    setListOpen(true);
    updatePanel();
    m_pRekordboxPlaylistModel->setPlaylist(devicePlaylist);
    emit showTrackModel(m_pRekordboxPlaylistModel);

    // mobimixxx: the playlists were added behind the sidebar's back, so let it
    // look again, and select the stick they belong to.
    emit m_pSidebarModel->layoutChanged();
    TreeItem* pRoot = m_pSidebarModel->getRootItem();
    for (int row = 0; row < pRoot->childRows(); ++row) {
        const QVariantList data = pRoot->child(row)->getData().toList();
        if (!data.isEmpty() && data.first().toString() == devicePlaylist) {
            emit featureSelect(this, m_pSidebarModel->index(row, 0));
            // Show its playlists, without another step to open it
            if (m_pLibraryWidget) {
                QTimer::singleShot(0, this, [this] {
                    auto* pSidebar = m_pLibraryWidget
                            ? m_pLibraryWidget->window()->findChild<WLibrarySidebar*>()
                            : nullptr;
                    if (pSidebar && pSidebar->currentIndex().isValid()) {
                        pSidebar->expand(pSidebar->currentIndex());
                    }
                });
            }
            break;
        }
    }
    installTouchFilters();
    if (isListMenu()) {
        // A player starts at its list of categories
        QTimer::singleShot(0, this, &RekordboxFeature::showRoot);
    }
}
