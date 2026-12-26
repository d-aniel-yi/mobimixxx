// This feature reads tracks, playlists and folders from removable Recordbox
// prepared devices (USB drives, etc), by parsing the binary *.PDB files
// stored on each removable device. It does not read the locally stored
// Rekordbox database (Collection).

// It draws heavily from the hard work completed here:

//      https://github.com/Deep-Symmetry/crate-digger

// And uses the C++ Kaitai Struct binary parsing libraries:

//      http://kaitai.io
//      https://github.com/kaitai-io/kaitai_struct
//      https://github.com/kaitai-io/kaitai_struct_cpp_stl_runtime

// The *.PDB C++ files:

//      rekordbox_pdb.h
//      rekordbox_pdb.cpp

// Were generated from the following structure definition file:

//      https://github.com/Deep-Symmetry/crate-digger/blob/master/src/main/kaitai/rekordbox_pdb.ksy

#pragma once

#include <QDateTime>
#include <QHash>
#include <QFuture>
#include <QFutureWatcher>
#include <QPointer>
#include <QSet>
#include <QStringList>
#include <QStringListModel>
#include <QThreadPool>
#include <QTableView>
#include <QTimer>
#include <QtConcurrentRun>
#include <atomic>
#include <fstream>

#include "library/rekordbox/mixrecorder.h"
#include "library/rekordbox/onelibrary.h"
#include "library/rekordbox/stickcheck.h"

#include "control/controlobject.h"
#include "control/controlpushbutton.h"
#include "library/baseexternallibraryfeature.h"
#include "library/baseexternalplaylistmodel.h"
#include "library/baseexternaltrackmodel.h"
#include "library/treeitemmodel.h"
#include "proto/keys.pb.h"
#include "util/parented_ptr.h"
#include "library/rekordbox/rekordboxexport.h"
#include "library/rekordbox/stickwriter.h"
#include "widget/trackinfopanel.h"

class TrackCollectionManager;
class BaseExternalPlaylistModel;

class ControlProxy;
class WBrowseList;
class WPlaylistBank;
class WLibrary;

class RekordboxPlaylistModel : public BaseExternalPlaylistModel {
    Q_OBJECT
  public:
    RekordboxPlaylistModel(QObject* parent,
            TrackCollectionManager* pTrackCollectionManager,
            QSharedPointer<BaseTrackCache> trackSource);
    TrackPointer getTrack(const QModelIndex& index) const override;
    bool isColumnHiddenByDefault(int column) override;
    bool isColumnInternal(int column) override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;

    /// mobimixxx: the column with the waveform and the artwork
    QAbstractItemDelegate* delegateForColumn(int column, QObject* pParent) override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;
    int leadingColumn() const override;
    bool isColumnSortable(int column) const override;

    /// mobimixxx: the key of the master deck. Keys that mix with it are green.
    void setMasterKey(mixxx::track::io::key::ChromaticKey key);
    /// mobimixxx: locations of tracks to mark as tagged and as played
    void setMarkedTracks(const QStringList& tagged, const QStringList& played);
    /// mobimixxx: the column beside the title chosen in rekordbox, as a menu
    /// item kind (StickMenu)
    void setStickSubColumn(int kind);

  signals:
    void previewPressed(const QModelIndex& index, double fraction);
    void previewReleased();

  protected:
    void initSortColumnMapping() override;

  private:
    void repaintAll();
    /// The columns the browse settings ask for: all, or the title and one
    void applyColumns(QTableView* pView);
    /// The column shown beside the title when only one is
    int subColumnField() const;

    QSet<int> m_matchingKeys;
    int m_stickSubColumn{0};
    bool m_oneColumn{false};
    QPointer<QTableView> m_pView;
    QSet<QString> m_tagged;
    QSet<QString> m_played;

#ifdef __STEM__
    /// mobimixxx: the stem version of the track from the STEMS folder, if any
    TrackPointer getStemTrack(const QModelIndex& index, const QString& location) const;
#endif
};

class RekordboxFeature : public BaseExternalLibraryFeature {
    Q_OBJECT
  public:
    RekordboxFeature(Library* pLibrary, UserSettingsPointer pConfig);
    ~RekordboxFeature() override;

    QVariant title() override;
    static bool isSupported();
    void bindLibraryWidget(WLibrary* libraryWidget,
            KeyboardEventFilter* keyboard) override;

    TreeItemModel* sidebarModel() const override;

  public slots:
    void activate() override;
    void activateChild(const QModelIndex& index) override;
    void refreshLibraryModels();
    void onRekordboxDevicesFound();
    void onTracksFound();

  private slots:
    void htmlLinkClicked(const QUrl& link);
    void pollDevices();
    void onDevicesPolled();

  private:
    QString formatRootViewHtml() const;
    void openPendingDevice();
    void startEmergencyLoops(const QString& devicePath);
    void findMySettings(const QStringList& devicePaths);
    void applyMySettings();

    /// What the browse screen lists, in the order of the buttons of
    /// WBrowseCategories. The tag list and the history last until the app is
    /// closed, as nothing is written to a stick.
    enum class Category {
        Playlist = 0,
        Matching,
        Artist,
        Album,
        Track,
        Key,
        Bpm,
        History,
        TagList,
        Genre,
        Year,
        Rating,
        Search,
        // Offered when rekordbox's menu for the stick has them
        Folder,
        DateAdded,
        Label,
        Remixer,
        OriginalArtist,
        Color,
        Time,
        Bitrate,
        FileName,
        Comments,
        PlayCount,
        // Only on sticks with OneLibrary
        HotCueBank,
    };
    /// The categories offered, as rekordbox set them up for the stick or all
    QList<int> menuCategories() const;
    /// Reads how the stick's owner set up browsing, see StickMenu
    void loadStickMenu();
    /// Offers the categories of menuCategories()
    void applyMenu();
    /// The list of categories a player shows when BACK is pressed in a list
    void showRoot();
    void openRootEntry();
    bool isListMenu() const;
    bool isListFocused() const;
    void updatePanel();
    void applyBackground();
    /// Makes the lists of the browse screen ignore touches when that is set
    void installTouchFilters();
    void showOpenStick();
    Category category() const;
    static bool hasList(Category category);
    /// Puts the artists, albums, keys or tempos of the stick in the list
    void fillList();
    void showListEntry();
    /// What BACK on a player does: from the tracks to the list they are from
    void openCategory();
    void goBack();
    void focusList();
    void setListOpen(bool open);
    WBrowseList* browseList();
    void storeCategoryTracks(const QString& condition, const QVariant& value, const QString& order);
    void startPreview(const QModelIndex& index, double fraction);
    void stopPreview();
    void applyFontSize();
    /// Information Jump: the tracks of the stick that share this with a track
    void informationJump(TrackInfoPanel::Jump jump, const QVariant& value);
    void openTrackInfo();
    void saveMySettings();
    /// Asks to save the cues of a track that leaves a deck, if they changed
    void saveCues(const TrackPointer& pTrack);
    /// EXIT: saves what is on the decks, the tag lists and the history, then quits
    void exit();
    /// The stars of a track were touched on INFO
    void rate(const TrackPointer& pTrack, int rating);
    /// Asks to save the tag list of each stick whose list changed, or of
    /// `onlyStick`
    void saveTagLists(const QString& onlyStick = QString());
    /// Asks to save what was played from each stick this session, or from
    /// `onlyStick`
    void saveHistory(const QString& onlyStick = QString());
    /// EJECT USB: the sticks to choose from
    void openEject();
    /// Saves what belongs on `stickPath`, takes its tracks off the decks and
    /// makes it safe to pull out
    void ejectStick(const QString& stickPath);
    /// Adds the tag list kept on `stickPath`, once per stick
    void loadTagList(const QString& stickPath);
    /// The stick a track of a stick is on, or nothing
    QString stickOf(const QString& location) const;
    /// CONTINUE: a deck whose track ended plays the next one of its list
    void playNextTracks();
    WPlaylistBank* playlistBank();
    /// The playlists in the banks, without the stick they are on
    QString bankEntry(int bank) const;
    void showBanks();
    void touchBank(int bank);
    void setUpBrowsing();
    void showCategory();
    void toggleTag();
    void addToHistory(const TrackPointer& pTrack);
    void storeSessionList(int playlistId, const QString& name, const QStringList& locations);
    void followMasterDeck();
    void updateFilter();
    std::unique_ptr<BaseSqlTableModel> createPlaylistModelForPlaylist(
            const QVariant& data) override;

    parented_ptr<TreeItemModel> m_pSidebarModel;
    parented_ptr<RekordboxPlaylistModel> m_pRekordboxPlaylistModel;

    QFutureWatcher<QList<TreeItem*>> m_devicesFutureWatcher;
    QFuture<QList<TreeItem*>> m_devicesFuture;
    QFutureWatcher<QString> m_tracksFutureWatcher;
    QFuture<QString> m_tracksFuture;
    QString m_title;

    QTimer m_pollTimer;
    QFutureWatcher<QStringList> m_pollFutureWatcher;
    QStringList m_knownDevicePaths;
    QString m_openDevicePath;
    QString m_mySettingsPath;
    ControlPushButton m_loadMySettings;
    ControlObject m_mySettingsState;
    ControlObject m_mySettingsPrompt;
    ControlObject m_jogMode;

    ControlPushButton m_tagTrack;
    ControlObject m_browseCategory;
    ControlPushButton m_browseBack;
    ControlObject m_browseListOpen;
    ControlObject m_lateReads;
    ControlPushButton m_trackInfo;
    ControlPushButton m_saveMySettings;
    ControlPushButton m_exit;
    ControlPushButton m_ejectUsb;
    bool m_exiting{false};
    QFutureWatcher<QString> m_ejectWatcher;
    QString m_ejectingStick;
    // Tracks of each stick's history saved already this session
    QHash<QString, int> m_savedHistoryCount;
    // Ejected with EJECT USB, so not pulled out by mistake
    QSet<QString> m_ejectedSticks;
    StickWriter* m_pStickWriter;
    // Reads the files of loaded tracks ahead, see readAhead()
    QThreadPool m_readAheadPool;
    std::atomic<bool> m_stopping{false};
    int m_quietPolls{0};
    ControlObject m_fontSize;
    std::unique_ptr<ControlProxy> m_pFocusedWidget;
    QPointer<WBrowseList> m_pBrowseList;
    QPointer<WPlaylistBank> m_pPlaylistBank;
    QTimer m_previewTimer;
    QString m_previewLocation;
    double m_previewFraction{0};
    int m_previewTries{0};
    QString m_stickPath;
    ControlPushButton m_filterKey;
    ControlPushButton m_filterBpm;
    ControlObject m_tagCount;
    ControlObject m_historyCount;
    QPointer<WLibrary> m_pLibraryWidget;
    QString m_stickPlaylist;
    QStringList m_tagList;
    QStringList m_history;
    // The set: each track of HISTORY with when it started, for tracklists
    QList<SetlistEntry> m_setlist;
    MixRecorder* m_pMixRecorder{nullptr};
    // CHECK USB STICK
    std::unique_ptr<ControlPushButton> m_pCheckStick;
    QFutureWatcher<mixxx::rekordbox::StickCheckReport> m_checkWatcher;
    void checkStick();
    // CONTINUE: the list each deck's track was loaded from, and which decks
    // were playing at the last look
    QHash<QString, QStringList> m_deckLists;
    QSet<QString> m_playingDecks;
    QTimer m_endTimer;
    parented_ptr<RekordboxPlaylistModel> m_pContinueModel;
    // The tag list of each stick as it is on the stick
    QHash<QString, QStringList> m_savedTagLists;
    const QDateTime m_sessionStart{QDateTime::currentDateTime()};
    mixxx::track::io::key::ChromaticKey m_masterKey;
    double m_masterBpm;

    QSharedPointer<BaseTrackCache> m_trackSource;

    // How browsing is set up (UTILITY > BROWSE AND SCREEN)
    std::unique_ptr<ControlProxy> m_pBrowseCategories;
    std::unique_ptr<ControlProxy> m_pBrowseMenu;
    std::unique_ptr<ControlProxy> m_pBrowseTouch;
    std::unique_ptr<ControlProxy> m_pInfoSource;
    std::unique_ptr<ControlProxy> m_pBackground;
    QObject* m_pTouchFilter{nullptr};
    mixxx::rekordbox::StickMenu m_stickMenu;
    QFutureWatcher<std::pair<QString, mixxx::rekordbox::StickMenu>> m_menuWatcher;

    // FOLDER, as a tree: the folder whose folders the list shows (the top of
    // the stick when empty)
    QString m_folder;
    /// The folders of the stick's tracks, and every folder above them
    QStringList stickFolders() const;
    /// The folders just inside `folder`
    QStringList foldersIn(const QString& folder) const;
    QString topFolder() const;

    // HOT CUE BANK: rekordbox's hot cue bank lists. A track loaded from one
    // puts the list on its deck, whose HOT CUE pads then load each cue's
    // track and jump to the cue, until a track comes from elsewhere.
    QList<mixxx::rekordbox::HotCueBank> m_hotCueBanks;
    QFutureWatcher<std::pair<QString, QList<mixxx::rekordbox::HotCueBank>>> m_bankWatcher;
    /// The bank shown in the browse list, or -1
    int m_shownBank{-1};
    /// The bank of each deck, by group, as an index into m_hotCueBanks
    QHash<QString, int> m_deckBanks;
    /// A bank pad's jump, waiting for its track to load, by deck
    struct BankJump {
        QString location;
        qint64 micros{0};
        bool play{false};
        int settled{0};
    };
    QHash<QString, BankJump> m_bankJumps;
    QTimer m_bankJumpTimer;
    int m_bankJumpTries{0};
    std::vector<std::unique_ptr<ControlObject>> m_bankControls;
    std::vector<std::unique_ptr<ControlObject>> m_bankColors;
    /// The tracks of bank `index`, as locations on the open stick, one per cue
    /// (empty where a track is missing)
    QStringList bankLocations(int index) const;
    void setDeckBank(const QString& group, int index);
    void pressBankPad(int deck, int number);
    void jumpToBankCues();
    // Showing the list of categories that BACK goes to
    bool m_atRoot{false};
    QPointer<QWidget> m_pSkinRoot;
    QString m_baseStyle;
};
