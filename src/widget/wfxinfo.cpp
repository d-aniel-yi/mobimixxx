#include "widget/wfxinfo.h"

#include <QMouseEvent>
#include <QPainter>
#include <QTimer>
#include <cmath>

#include "control/controlobject.h"
#include "effects/effectchain.h"
#include "effects/effectsmanager.h"
#include "mixer/playerinfo.h"
#include "moc_wfxinfo.cpp"

namespace {

struct Beats {
    const char* text;
    double value;
};
// In step with BEATS in mobimixxx-DDJ-FLX10-scripts.js
constexpr Beats kBeats[] = {
        {"1/16", 1.0 / 16},
        {"1/8", 1.0 / 8},
        {"1/4", 1.0 / 4},
        {"1/2", 1.0 / 2},
        {"3/4", 3.0 / 4},
        {"1", 1},
        {"2", 2},
        {"4", 4},
        {"8", 8},
        {"16", 16},
        {"32", 32},
};
constexpr int kBeatCount = static_cast<int>(std::size(kBeats));
constexpr int kDecks = 4;
constexpr int kRefreshMillis = 100;

ConfigKey key(const char* item) {
    return ConfigKey(QStringLiteral("[mobimixxx]"), QString::fromLatin1(item));
}

} // namespace

WFxInfo::WFxInfo(EffectsManager* pEffectsManager, QWidget* pParent)
        : WWidget(pParent),
          m_pEffectsManager(pEffectsManager) {
    auto* pTimer = new QTimer(this);
    connect(pTimer, &QTimer::timeout, this, &WFxInfo::tick);
    pTimer->start(kRefreshMillis);
}

void WFxInfo::tick() {
    if (!isVisible()) {
        return;
    }
    const EffectChainPointer pChain = m_pEffectsManager->getStandardEffectChain(0);
    const QString name = pChain ? pChain->presetName() : QString();
    // The tempo of the channel it is on, or else of the deck that is heard
    const int target = static_cast<int>(ControlObject::get(key("beat_fx_target")));
    const int deck = target < kDecks ? target + 1
                                     : PlayerInfo::instance().getCurrentPlayingDeck() + 1;
    const double bpm = deck >= 1 && deck <= kDecks
            ? std::round(ControlObject::get(ConfigKey(QStringLiteral("[Channel%1]").arg(deck),
                                 QStringLiteral("bpm"))) *
                      10) /
                    10
            : 0;
    const int beats = static_cast<int>(ControlObject::get(key("beat_fx_beats")));
    if (name != m_name || bpm != m_bpm || beats != m_beats) {
        m_name = name;
        m_bpm = bpm;
        m_beats = beats;
        update();
    }
}

QRectF WFxInfo::cells() const {
    return QRectF(0, height() * 0.49, width(), height() * 0.25);
}

void WFxInfo::mousePressEvent(QMouseEvent* pEvent) {
    if (pEvent->button() != Qt::LeftButton || !cells().contains(pEvent->pos())) {
        return;
    }
    const int cell = pEvent->pos().x() * 3 / std::max(1, width());
    if (cell != 1) {
        const ConfigKey step = key(cell == 0 ? "touch_fx_shorter" : "touch_fx_longer");
        ControlObject::set(step, 1);
        ControlObject::set(step, 0);
    }
}

void WFxInfo::paintEvent(QPaintEvent* pEvent) {
    Q_UNUSED(pEvent);
    QPainter painter(this);
    const auto text = [&painter, this](const QRectF& rect,
                              int flags,
                              const QString& string,
                              double size,
                              const QColor& color) {
        QFont drawn = font();
        drawn.setPixelSize(static_cast<int>(size));
        // Long names have to fit the panel
        while (drawn.pixelSize() > 10 &&
                QFontMetricsF(drawn).horizontalAdvance(string) > rect.width()) {
            drawn.setPixelSize(drawn.pixelSize() - 1);
        }
        painter.setFont(drawn);
        painter.setPen(color);
        painter.drawText(rect, flags, string);
    };
    const double w = width();
    const double h = height();
    text(QRectF(8, 0, w * 0.62, h * 0.22),
            Qt::AlignRight | Qt::AlignVCenter,
            m_bpm > 0 ? QString::number(m_bpm, 'f', 1) : QStringLiteral("---"),
            h * 0.16,
            Qt::white);
    const QRectF automatic(w * 0.72, h * 0.04, w * 0.22, h * 0.075);
    painter.fillRect(automatic, Qt::white);
    text(automatic, Qt::AlignCenter, QStringLiteral("AUTO"), h * 0.065, Qt::black);
    text(QRectF(w * 0.72, h * 0.115, w * 0.22, h * 0.09),
            Qt::AlignCenter,
            QStringLiteral("BPM"),
            h * 0.07,
            QColor(0xB4, 0xB4, 0xB4));
    text(QRectF(6, h * 0.23, w - 12, h * 0.23),
            Qt::AlignCenter,
            m_name,
            h * 0.17,
            Qt::white);
    const QRectF row = cells();
    const double cell = row.width() / 3;
    for (int i = -1; i <= 1; ++i) {
        const QRectF rect(row.left() + (i + 1) * cell, row.top(), cell, row.height());
        painter.fillRect(rect, i == 0 ? QColor(Qt::white) : QColor(0x1C, 0x1C, 0x1C));
        const int index = m_beats + i;
        if (index >= 0 && index < kBeatCount) {
            text(rect,
                    Qt::AlignCenter,
                    QString::fromLatin1(kBeats[index].text),
                    h * 0.12,
                    i == 0 ? QColor(Qt::black) : QColor(0xC4, 0xC4, 0xC4));
        }
    }
    text(QRectF(10, h * 0.78, w * 0.3, h * 0.2),
            Qt::AlignLeft | Qt::AlignVCenter,
            QStringLiteral("TIME"),
            h * 0.075,
            QColor(0xB4, 0xB4, 0xB4));
    if (m_bpm > 0 && m_beats >= 0 && m_beats < kBeatCount) {
        text(QRectF(w * 0.3, h * 0.78, w * 0.66, h * 0.2),
                Qt::AlignRight | Qt::AlignVCenter,
                QStringLiteral("%1 ms").arg(std::round(kBeats[m_beats].value * 60000 / m_bpm)),
                h * 0.12,
                Qt::white);
    }
}
