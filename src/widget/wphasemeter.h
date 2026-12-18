#pragma once

#include <QTimer>
#include <array>
#include <optional>

#include "control/pollingcontrolproxy.h"
#include "widget/wwidget.h"

class PlayerManager;
class QDomNode;
class SkinContext;

/// mobimixxx: shows where two decks are within the bar. The lower row is the
/// deck of this widget and the upper row the deck it would be mixed with: the
/// sync leader, or else the first other deck that plays. When the lit blocks
/// are above each other the bars line up.
class WPhaseMeter : public WWidget {
    Q_OBJECT
  public:
    WPhaseMeter(const QString& group, PlayerManager* pPlayerManager, QWidget* pParent);

    void setup(const QDomNode& node, const SkinContext& context);

  protected:
    void paintEvent(QPaintEvent* pEvent) override;

  private:
    static constexpr int kDecks = 4;
    static constexpr int kBeatsPerBar = 4;

    struct Deck {
        explicit Deck(int number);
        QString group;
        PollingControlProxy playPosition;
        PollingControlProxy trackSamples;
        PollingControlProxy play;
        PollingControlProxy syncLeader;
    };

    /// Beats since the start of the bar, from 0 up to but not including 4
    std::optional<double> phase(const Deck& deck) const;
    const Deck* referenceDeck() const;
    void tick();

    PlayerManager* const m_pPlayerManager;
    std::array<Deck, kDecks> m_decks;
    int m_own;
    QTimer m_timer;
    std::optional<double> m_ownPhase;
    std::optional<double> m_referencePhase;
    QColor m_ownColor;
    QColor m_referenceColor;
    QColor m_offColor;
};
