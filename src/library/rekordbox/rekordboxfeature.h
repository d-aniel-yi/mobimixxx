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

#include <QFuture>
#include <QFutureWatcher>
#include <QPointer>
#include <QSet>
#include <QStringList>
#include <QStringListModel>
#include <QTimer>
#include <QtConcurrentRun>
#include <fstream>

#include "control/controlobject.h"
#include "control/controlpushbutton.h"
#include "library/baseexternallibraryfeature.h"
#include "library/baseexternalplaylistmodel.h"
#include "library/baseexternaltrackmodel.h"
#include "library/treeitemmodel.h"
#include "proto/keys.pb.h"
#include "util/parented_ptr.h"

class TrackCollectionManager;
class BaseExternalPlaylistModel;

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

    /// mobimixxx: the key of the master deck. Keys that mix with it are green.
    void setMasterKey(mixxx::track::io::key::ChromaticKey key);
    /// mobimixxx: locations of tracks to mark as tagged and as played
    void setMarkedTracks(const QStringList& tagged, const QStringList& played);

  protected:
    void initSortColumnMapping() override;

  private:
    void repaintAll();

    QSet<int> m_matchingKeys;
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

    /// What the track list shows. The tag list and the history last until the
    /// app is closed, as nothing is written to a stick.
    enum class Source {
        Stick = 0,
        TagList = 1,
        History = 2,
    };
    void setUpBrowsing();
    void showSource();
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
    ControlObject m_browseSource;
    ControlPushButton m_filterKey;
    ControlPushButton m_filterBpm;
    ControlObject m_tagCount;
    ControlObject m_historyCount;
    QPointer<WLibrary> m_pLibraryWidget;
    QString m_stickPlaylist;
    QStringList m_tagList;
    QStringList m_history;
    mixxx::track::io::key::ChromaticKey m_masterKey;
    double m_masterBpm;

    QSharedPointer<BaseTrackCache> m_trackSource;
};
