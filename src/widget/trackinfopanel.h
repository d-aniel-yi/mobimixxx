#pragma once

#include <QFrame>
#include <QString>
#include <QVariant>
#include <functional>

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

    /// Over the window of `pSkinWidget`, styled as it is, for deck `deck` from 1
    static void open(QWidget* pSkinWidget, int deck, JumpFunction jump);

  private:
    TrackInfoPanel(QWidget* pSkinWidget, int deck, JumpFunction jump);
};
