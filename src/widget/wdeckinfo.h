#pragma once

#include <QTimer>

#include "proto/keys.pb.h"
#include "track/track_decl.h"
#include "widget/wwidget.h"

class PlayerManager;
class QDomNode;
class SkinContext;

/// mobimixxx: what a player shows about a loaded track. Either the row with
/// track number, time, tempo and BPM of the deck panel, or (`Part` is "side")
/// the list next to the scrolling waveform with stick, key, beat jump, loop
/// and quantize. The values that can be changed react to a touch.
class WDeckInfo : public WWidget {
    Q_OBJECT
  public:
    WDeckInfo(const QString& group, PlayerManager* pPlayerManager, QWidget* pParent);

    void setup(const QDomNode& node, const SkinContext& context);

  protected:
    void paintEvent(QPaintEvent* pEvent) override;
    void mousePressEvent(QMouseEvent* pEvent) override;

  private:
    struct Values {
        bool loaded{false};
        QString number;
        QString device;
        QString key;
        bool keyMatches{false};
        int millis{0};
        bool remaining{false};
        double tempo{0};
        double range{0};
        double bpm{0};
        bool quantize{false};
        bool keylock{false};
        bool slip{false};
        bool sync{false};
        bool leader{false};
        bool playing{false};
        bool looping{false};
        double jump{0};
        double loop{0};
        int quantizeBeat{3};
        int shift{0};

        bool operator==(const Values& other) const = default;
    };
    enum class Row {
        Deck,
        Device,
        Key,
        Jump,
        Loop,
        Quantize,
    };

    void tick();
    double get(const char* item) const;
    void set(const char* item, double value);
    void toggle(const char* item);
    QList<Row> rows() const;
    void chooseKey(const QRect& touched);
    void chooseJump(const QRect& touched);
    void chooseQuantize(const QRect& touched);
    QList<mixxx::track::io::key::ChromaticKey> leaderKeys() const;
    double infoScale() const;
    void paintInfo(QPainter* pPainter);
    void paintSide(QPainter* pPainter);

    const QString m_group;
    PlayerManager* const m_pPlayerManager;
    QTimer m_timer;
    bool m_side{false};
    QString m_location;
    QString m_device;
    Values m_values;
};
