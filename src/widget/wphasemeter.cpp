#include "widget/wphasemeter.h"

#include <QPainter>

#include "mixer/basetrackplayer.h"
#include "mixer/playermanager.h"
#include "moc_wphasemeter.cpp"
#include "skin/legacy/skincontext.h"
#include "track/track.h"

namespace {
constexpr int kRefreshMillis = 33;
} // namespace

WPhaseMeter::Deck::Deck(int number)
        : group(QStringLiteral("[Channel%1]").arg(number)),
          playPosition(group, QStringLiteral("playposition")),
          trackSamples(group, QStringLiteral("track_samples")),
          play(group, QStringLiteral("play")),
          syncLeader(group, QStringLiteral("sync_leader")) {
}

WPhaseMeter::WPhaseMeter(const QString& group,
        PlayerManager* pPlayerManager,
        QWidget* pParent)
        : WWidget(pParent),
          m_pPlayerManager(pPlayerManager),
          m_decks{Deck(1), Deck(2), Deck(3), Deck(4)},
          m_own(0) {
    for (int i = 0; i < kDecks; ++i) {
        if (m_decks[i].group == group) {
            m_own = i;
        }
    }
    connect(&m_timer, &QTimer::timeout, this, &WPhaseMeter::tick);
    m_timer.start(kRefreshMillis);
}

void WPhaseMeter::setup(const QDomNode& node, const SkinContext& context) {
    m_ownColor = context.selectColor(node, "OwnColor");
    m_referenceColor = context.selectColor(node, "ReferenceColor");
    m_offColor = context.selectColor(node, "OffColor");
}

std::optional<double> WPhaseMeter::phase(const Deck& deck) const {
    const BaseTrackPlayer* pPlayer = m_pPlayerManager->getPlayer(deck.group);
    const TrackPointer pTrack = pPlayer ? pPlayer->getLoadedTrack() : TrackPointer();
    const mixxx::BeatsPointer pBeats = pTrack ? pTrack->getBeats() : mixxx::BeatsPointer();
    const double samples = deck.trackSamples.get();
    if (!pBeats || samples <= 0) {
        return std::nullopt;
    }
    return pBeats->barPhase(mixxx::audio::FramePos::fromEngineSamplePos(
            deck.playPosition.get() * samples));
}

const WPhaseMeter::Deck* WPhaseMeter::referenceDeck() const {
    const Deck* pPlaying = nullptr;
    for (int i = 0; i < kDecks; ++i) {
        if (i == m_own) {
            continue;
        }
        if (m_decks[i].syncLeader.toBool()) {
            return &m_decks[i];
        }
        if (!pPlaying && m_decks[i].play.toBool()) {
            pPlaying = &m_decks[i];
        }
    }
    return pPlaying;
}

void WPhaseMeter::tick() {
    if (!isVisible()) {
        return;
    }
    const auto ownPhase = phase(m_decks[m_own]);
    const Deck* pReference = referenceDeck();
    const auto referencePhase = pReference ? phase(*pReference) : std::nullopt;
    if (ownPhase == m_ownPhase && referencePhase == m_referencePhase) {
        return;
    }
    m_ownPhase = ownPhase;
    m_referencePhase = referencePhase;
    update();
}

void WPhaseMeter::paintEvent(QPaintEvent* pEvent) {
    Q_UNUSED(pEvent);
    QPainter painter(this);
    constexpr double kGap = 2.0;
    const double blockWidth = (width() - kGap * (kBeatsPerBar - 1)) / kBeatsPerBar;
    const double blockHeight = (height() - kGap) / 2.0;
    const auto drawRow = [&](double top, const std::optional<double>& phase, const QColor& color) {
        const int current = phase ? static_cast<int>(*phase) : -1;
        for (int beat = 0; beat < kBeatsPerBar; ++beat) {
            painter.fillRect(
                    QRectF(beat * (blockWidth + kGap), top, blockWidth, blockHeight),
                    beat == current ? color : m_offColor);
        }
    };
    drawRow(0, m_referencePhase, m_referenceColor);
    drawRow(blockHeight + kGap, m_ownPhase, m_ownColor);
}
