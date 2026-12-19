#pragma once

#include <QTimer>
#include <vector>

#include "track/track_decl.h"
#include "widget/wwidget.h"

class PlayerManager;
class QDomNode;
class SkinContext;

/// mobimixxx: the hot cues and memory cues of a deck with their names and
/// times. Touching a hot cue plays from it. Touching a memory cue goes there
/// and waits, and is ignored while the deck plays. With `Grid` it is the strip
/// of a player's waveform screen instead: A to D above E to H, with times.
class WCueList : public WWidget {
    Q_OBJECT
  public:
    WCueList(const QString& group, PlayerManager* pPlayerManager, QWidget* pParent);

    void setup(const QDomNode& node, const SkinContext& context);

  protected:
    void paintEvent(QPaintEvent* pEvent) override;
    void mousePressEvent(QMouseEvent* pEvent) override;
    void mouseReleaseEvent(QMouseEvent* pEvent) override;

  private:
    struct Entry {
        int number; // of the hot cue control, from 1
        double seconds;
        bool loop;
        QColor color;
        QString name;

        bool operator==(const Entry& other) const = default;
    };
    using Entries = std::vector<Entry>;

    void tick();
    void release();
    int rows() const;
    void paintGrid(QPainter* pPainter);
    const Entry* entryAt(const QPoint& position) const;

    const QString m_group;
    PlayerManager* const m_pPlayerManager;
    QTimer m_timer;
    Entries m_hotCues;
    Entries m_memoryCues;
    int m_pressed{0};
    bool m_grid{false};
};
