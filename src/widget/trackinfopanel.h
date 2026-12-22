#pragma once

#include <QFrame>
#include <QString>
#include <QVariant>
#include <functional>

#include "track/track_decl.h"

/// mobimixxx: the INFO screen of a player. The details of the track on a
/// deck; touching the artist, album, genre, BPM or key shows the tracks of the
/// stick that share it.
class TrackInfoPanel : public QFrame {
    Q_OBJECT
  public:
    enum class Jump {
        Artist,
        Album,
        Genre,
        Bpm,
        Key,
    };
    using JumpFunction = std::function<void(Jump, const QVariant&)>;
    /// Called when the stars of a track are touched, with its new rating
    using RateFunction = std::function<void(const TrackPointer&, int)>;

    /// Over the window of `pSkinWidget`, styled as it is, for deck `deck` from 1
    static void open(QWidget* pSkinWidget, int deck, JumpFunction jump, RateFunction rate);
    /// The same for a track chosen on the browse screen
    static void openTrack(QWidget* pSkinWidget,
            const TrackPointer& pTrack,
            JumpFunction jump,
            RateFunction rate);

  private:
    TrackInfoPanel(QWidget* pSkinWidget,
            int deck,
            TrackPointer pBrowseTrack,
            JumpFunction jump,
            RateFunction rate);
};
