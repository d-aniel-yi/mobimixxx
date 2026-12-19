#include "widget/wdeckinfo.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QStorageInfo>
#include <algorithm>
#include <cmath>

#include "control/controlobject.h"
#include "mixer/basetrackplayer.h"
#include "mixer/playermanager.h"
#include "moc_wdeckinfo.cpp"
#include "skin/legacy/skincontext.h"
#include "track/keyutils.h"
#include "track/track.h"
#include "widget/choicepanel.h"

namespace {

constexpr int kInfoMillis = 33;
constexpr int kSideMillis = 100;
constexpr int kDecks = 4;
// The size that the row of the deck panel is laid out in
constexpr double kInfoWidth = 625;
constexpr double kInfoHeight = 82;
constexpr double kBoxWidth = 120;
// Below this the side list leaves out what is also on the FLX10
constexpr int kFullSideHeight = 190;
// Beside it, the value of quantize can be chosen
constexpr int kQuantizeSwitchWidth = 50;

const QColor kBlue(0x1E, 0x86, 0xFF);
const QColor kOrange(0xF0, 0x7A, 0x1E);
const QColor kRed(0xFF, 0x3B, 0x1E);
const QColor kRange(0xE8, 0x10, 0x10);
const QColor kGreen(0x3C, 0xF0, 0x6A);
const QColor kCaption(0xB4, 0xB4, 0xB4);
const QColor kDim(0x6A, 0x6A, 0x6A);

const ConfigKey kRemainKey(
        QStringLiteral("[Controls]"), QStringLiteral("ShowDurationRemaining"));

const ConfigKey kQuantizeBeatKey(
        QStringLiteral("[mobimixxx]"), QStringLiteral("quantize_beat"));
constexpr double kQuantizeBeats[] = {0.125, 0.25, 0.5, 1};
constexpr double kJumpBeats[] = {0.5, 1, 2, 4, 8, 16, 32, 64};
// Semitones up and down, as far as the pads of KEY SHIFT go
constexpr int kShifts = 6;

QString beatsText(double beats) {
    if (beats >= 1 || beats <= 0) {
        return QString::number(beats);
    }
    return QStringLiteral("1/%1").arg(std::round(1 / beats));
}

/// `baseline` is where the text stands. Returns where it ends.
double drawText(QPainter* pPainter,
        double x,
        double baseline,
        const QString& text,
        int size,
        const QColor& color,
        int weight = QFont::Normal) {
    QFont font = pPainter->font();
    font.setPixelSize(size);
    font.setWeight(static_cast<QFont::Weight>(weight));
    pPainter->setFont(font);
    pPainter->setPen(color);
    pPainter->drawText(QPointF(x, baseline), text);
    return x + QFontMetricsF(font).horizontalAdvance(text);
}

double textWidth(const QPainter& painter, const QString& text, int size) {
    QFont font = painter.font();
    font.setPixelSize(size);
    font.setWeight(QFont::Normal);
    return QFontMetricsF(font).horizontalAdvance(text);
}

void drawTab(QPainter* pPainter,
        const QRectF& rect,
        const QString& text,
        const QColor& background,
        const QColor& color) {
    pPainter->fillRect(rect, background);
    QFont font = pPainter->font();
    font.setPixelSize(static_cast<int>(rect.height() * 0.78));
    font.setWeight(QFont::Bold);
    pPainter->setFont(font);
    pPainter->setPen(color);
    pPainter->drawText(rect, Qt::AlignCenter, text);
}

} // namespace

WDeckInfo::WDeckInfo(const QString& group, PlayerManager* pPlayerManager, QWidget* pParent)
        : WWidget(pParent),
          m_group(group),
          m_pPlayerManager(pPlayerManager) {
    connect(&m_timer, &QTimer::timeout, this, &WDeckInfo::tick);
}

void WDeckInfo::setup(const QDomNode& node, const SkinContext& context) {
    m_side = context.selectString(node, QStringLiteral("Part")) == QStringLiteral("side");
    m_timer.start(m_side ? kSideMillis : kInfoMillis);
}

double WDeckInfo::get(const char* item) const {
    return ControlObject::get(ConfigKey(m_group, QString::fromLatin1(item)));
}

void WDeckInfo::set(const char* item, double value) {
    ControlObject::set(ConfigKey(m_group, QString::fromLatin1(item)), value);
}

void WDeckInfo::toggle(const char* item) {
    set(item, get(item) > 0 ? 0 : 1);
}

void WDeckInfo::tick() {
    if (!isVisible()) {
        return;
    }
    const BaseTrackPlayer* pPlayer = m_pPlayerManager->getPlayer(m_group);
    const TrackPointer pTrack = pPlayer ? pPlayer->getLoadedTrack() : TrackPointer();
    Values values;
    values.loaded = static_cast<bool>(pTrack);
    values.quantize = get("quantize") > 0;
    values.keylock = get("keylock") > 0;
    values.slip = get("slip_enabled") > 0;
    values.sync = get("sync_enabled") > 0;
    values.leader = get("sync_leader") > 0;
    values.range = get("rateRange");
    values.jump = get("beatjump_size");
    values.loop = get("beatloop_size");
    values.quantizeBeat = std::clamp(
            static_cast<int>(ControlObject::get(kQuantizeBeatKey)), 0, 3);
    if (pTrack) {
        const QString location = pTrack->getLocation();
        if (location != m_location) {
            m_location = location;
            const QStorageInfo storage(location);
            m_device = storage.isValid() && !storage.isRoot() ? storage.displayName() : QString();
            if (m_device.isEmpty() || m_device.contains(QChar('/'))) {
                m_device = QStringLiteral("USB");
            }
        }
        values.device = m_device;
        values.number = pTrack->getTrackNumber();
        values.playing = get("play") > 0;
        values.looping = get("loop_enabled") > 0;
        values.tempo = std::round((get("rate_ratio") - 1) * 10000) / 100;
        values.bpm = std::round(get("bpm") * 10) / 10;
        values.remaining = ControlObject::get(kRemainKey) > 0;
        const double duration = get("duration");
        const double elapsed = get("playposition") * duration;
        values.millis = static_cast<int>(
                std::round((values.remaining ? duration - elapsed : elapsed) * 1000));
        const auto key = KeyUtils::keyFromNumericValue(get("key"));
        values.key = KeyUtils::keyToString(key);
        values.keyMatches = leaderKeys().contains(key);
        values.shift = static_cast<int>(std::round(get("pitch")));
    } else {
        m_location.clear();
    }
    if (!(values == m_values)) {
        m_values = values;
        update();
    }
}

QList<mixxx::track::io::key::ChromaticKey> WDeckInfo::leaderKeys() const {
    for (int deck = 1; deck <= kDecks; ++deck) {
        const QString group = QStringLiteral("[Channel%1]").arg(deck);
        if (group != m_group &&
                ControlObject::get(ConfigKey(group, QStringLiteral("sync_leader"))) > 0) {
            return KeyUtils::getCompatibleKeys(KeyUtils::keyFromNumericValue(
                    ControlObject::get(ConfigKey(group, QStringLiteral("key")))));
        }
    }
    return {};
}

void WDeckInfo::chooseKey(const QRect& touched) {
    if (!m_values.loaded) {
        return;
    }
    // The higher ones on the first row, the original key in both
    const auto original = KeyUtils::keyFromNumericValue(get("file_key"));
    const auto matching = leaderKeys();
    QList<ChoicePanel::Choice> choices;
    QList<int> steps;
    for (const int direction : {1, -1}) {
        for (int i = 0; i <= kShifts; ++i) {
            const int step = direction * i;
            const auto key = KeyUtils::scaleKeySteps(original, step);
            const QString shift = step == 0 ? QStringLiteral("RESET")
                                            : QStringLiteral("%1%2").arg(step > 0 ? "+" : "\u2212").arg(i);
            choices.append({shift + QChar('\n') + KeyUtils::keyToString(key),
                    step == m_values.shift,
                    matching.contains(key)});
            steps.append(step);
        }
    }
    ChoicePanel::open(this,
            touched,
            tr("KEY SHIFT"),
            choices,
            kShifts + 1,
            [this, steps](int choice) { set("pitch", steps.at(choice)); });
}

void WDeckInfo::chooseJump(const QRect& touched) {
    QList<ChoicePanel::Choice> choices;
    for (const double beats : kJumpBeats) {
        choices.append({beatsText(beats), beats == m_values.jump});
    }
    ChoicePanel::open(this, touched, tr("BEAT JUMP, BEATS"), choices, 4, [this](int choice) {
        set("beatjump_size", kJumpBeats[choice]);
    });
}

void WDeckInfo::chooseQuantize(const QRect& touched) {
    QList<ChoicePanel::Choice> choices;
    for (int i = 0; i < static_cast<int>(std::size(kQuantizeBeats)); ++i) {
        choices.append({beatsText(kQuantizeBeats[i]), i == m_values.quantizeBeat});
    }
    ChoicePanel::open(this, touched, tr("QUANTIZE ALL DECKS TO, BEATS"), choices, 4, [](int choice) {
        ControlObject::set(kQuantizeBeatKey, choice);
    });
}

double WDeckInfo::infoScale() const {
    return std::min(width() / kInfoWidth, height() / kInfoHeight);
}

QList<WDeckInfo::Row> WDeckInfo::rows() const {
    if (height() < kFullSideHeight) {
        return {Row::Deck, Row::Key, Row::Loop, Row::Quantize};
    }
    return {Row::Deck, Row::Device, Row::Key, Row::Jump, Row::Loop, Row::Quantize};
}

void WDeckInfo::mousePressEvent(QMouseEvent* pEvent) {
    if (pEvent->button() != Qt::LeftButton) {
        return;
    }
    if (m_side) {
        const auto shown = rows();
        const int row = pEvent->pos().y() * static_cast<int>(shown.size()) /
                std::max(1, height());
        const int rowHeight = height() / static_cast<int>(shown.size());
        const QRect touched(0, row * rowHeight, width(), rowHeight);
        switch (shown.value(row)) {
        case Row::Deck:
            // As on a player, a playing track stays
            if (m_values.loaded && !m_values.playing && pEvent->pos().x() > width() * 2 / 3) {
                set("eject", 1);
                set("eject", 0);
            }
            break;
        case Row::Loop:
            set("beatloop_activate", 1);
            set("beatloop_activate", 0);
            break;
        case Row::Key:
            chooseKey(touched);
            break;
        case Row::Jump:
            chooseJump(touched);
            break;
        case Row::Quantize:
            if (pEvent->pos().x() < kQuantizeSwitchWidth) {
                toggle("quantize");
            } else {
                chooseQuantize(touched);
            }
            break;
        default:
            break;
        }
    } else {
        const double scale = infoScale();
        const double x = pEvent->pos().x() / scale;
        const double y = pEvent->pos().y() / scale;
        const double box = width() / scale - kBoxWidth;
        if (x >= box) {
            toggle(y < 24 ? "sync_leader" : "sync_enabled");
        } else if (x >= box - 85 && y < 34) {
            constexpr double kRanges[] = {0.06, 0.10, 0.16, 1.00};
            const auto* pNext = std::find_if(std::begin(kRanges),
                    std::end(kRanges),
                    [this](double range) { return range > m_values.range + 0.001; });
            set("rateRange", pNext == std::end(kRanges) ? kRanges[0] : *pNext);
        } else if (x >= box - 160) {
            toggle("keylock");
        } else if (x < 105) {
            toggle("quantize");
        } else {
            ControlObject::set(kRemainKey, m_values.remaining ? 0 : 1);
        }
    }
    tick();
}

void WDeckInfo::paintEvent(QPaintEvent* pEvent) {
    Q_UNUSED(pEvent);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setFont(font());
    if (m_side) {
        paintSide(&painter);
    } else {
        paintInfo(&painter);
    }
}

void WDeckInfo::paintInfo(QPainter* pPainter) {
    const double scale = infoScale();
    pPainter->scale(scale, scale);
    const double right = width() / scale;
    const QColor value = m_values.loaded ? QColor(Qt::white) : kDim;

    drawText(pPainter, 15, 15, QStringLiteral("TRACK"), 13, kCaption);
    const QString number = m_values.loaded && !m_values.number.isEmpty()
            ? m_values.number.rightJustified(2, QChar('0'))
            : QStringLiteral("--");
    drawText(pPainter, 14, 49, number, 34, value);
    drawText(pPainter,
            14,
            70,
            QStringLiteral("QUANTIZE"),
            13,
            m_values.quantize ? kRed : QColor(0x3A, 0x3A, 0x3A),
            QFont::DemiBold);

    double x = drawText(pPainter,
            118,
            15,
            QStringLiteral("REMAIN"),
            13,
            m_values.remaining ? QColor(Qt::white) : kDim);
    x = drawText(pPainter, x, 15, QStringLiteral(" / "), 13, kDim);
    x = drawText(pPainter,
            x,
            15,
            QStringLiteral("TIME"),
            13,
            m_values.remaining ? kDim : QColor(Qt::white));
    if (m_values.slip) {
        drawText(pPainter, x + 18, 15, QStringLiteral("SLIP"), 13, kRed, QFont::Bold);
    }
    const int millis = std::abs(m_values.millis);
    const QString minutes = QStringLiteral("%1%2:%3")
                                    .arg(m_values.millis < 0 ? QStringLiteral("-") : QString())
                                    .arg(millis / 60000, 2, 10, QChar('0'))
                                    .arg(millis / 1000 % 60, 2, 10, QChar('0'));
    x = drawText(pPainter,
            115,
            66,
            m_values.loaded ? minutes : QStringLiteral("--:--"),
            56,
            value);
    if (m_values.loaded) {
        drawText(pPainter,
                x + 1,
                66,
                QStringLiteral(".%1").arg(millis % 1000, 3, 10, QChar('0')),
                26,
                value);
    }

    const double box = right - kBoxWidth;
    drawText(pPainter, box - 148, 15, QStringLiteral("TEMPO"), 13, kCaption);
    const int percent = static_cast<int>(std::round(m_values.range * 100));
    drawTab(pPainter,
            QRectF(box - 80, 2, 64, 24),
            percent >= 50 ? QStringLiteral("WIDE") : QStringLiteral("\u00B1%1").arg(percent),
            kRange,
            Qt::black);
    const QRectF keylock(box - 148, 47, 30, 18);
    pPainter->setPen(QPen(m_values.keylock ? kRed : QColor(0x3A, 0x3A, 0x3A), 1));
    pPainter->setBrush(Qt::NoBrush);
    pPainter->drawRect(keylock);
    QFont smallFont = pPainter->font();
    smallFont.setPixelSize(13);
    smallFont.setWeight(QFont::Bold);
    pPainter->setFont(smallFont);
    pPainter->drawText(keylock, Qt::AlignCenter, QStringLiteral("MT"));
    const QString tempo = QStringLiteral("%1%2").arg(
            m_values.tempo < 0 ? QStringLiteral("-") : QStringLiteral("+"),
            QString::number(std::abs(m_values.tempo), 'f', 2));
    const double tempoWidth = textWidth(*pPainter, tempo, 30);
    drawText(pPainter, box - 30 - tempoWidth, 66, tempo, 30, value);
    drawText(pPainter, box - 28, 66, QStringLiteral("%"), 13, value);

    // The BPM is orange on the deck that the others follow
    const QColor bpmColor = m_values.leader ? kOrange : value;
    const QRectF frame(box + 0.5, 1.5, kBoxWidth - 3, kInfoHeight - 8);
    pPainter->setPen(QPen(m_values.leader ? kOrange : QColor(0xB4, 0xB4, 0xB4), 1.2));
    pPainter->setBrush(Qt::NoBrush);
    pPainter->drawRect(frame);
    drawText(pPainter, box + 7, 17, QStringLiteral("BPM"), 13, bpmColor);
    const QRectF tab(frame.right() - 70, frame.top(), 70, 18);
    if (m_values.leader) {
        drawTab(pPainter, tab, QStringLiteral("MASTER"), kOrange, Qt::black);
    } else if (m_values.sync) {
        drawTab(pPainter, tab, QStringLiteral("SYNC"), kBlue, Qt::black);
    }
    if (m_values.loaded) {
        const int tenths = static_cast<int>(std::round(m_values.bpm * 10));
        const QString whole = QString::number(tenths / 10);
        const QString rest = QStringLiteral(".%1").arg(tenths % 10);
        const double restWidth = textWidth(*pPainter, rest, 28);
        const double wholeWidth = textWidth(*pPainter, whole, 42);
        const double start = frame.right() - 6 - restWidth - wholeWidth;
        drawText(pPainter, start, 63, whole, 42, bpmColor);
        drawText(pPainter, start + wholeWidth, 63, rest, 28, bpmColor);
    } else {
        drawText(pPainter, frame.right() - 66, 63, QStringLiteral("---"), 42, kDim);
    }
}

void WDeckInfo::paintSide(QPainter* pPainter) {
    const auto shown = rows();
    const double step = static_cast<double>(height()) / static_cast<double>(shown.size());
    const int valueSize = static_cast<int>(std::clamp(step * 0.46, 13.0, 23.0));
    const QColor value = m_values.loaded ? QColor(Qt::white) : kDim;
    for (int i = 0; i < shown.size(); ++i) {
        const QRectF rect(0, i * step, width(), step - 1);
        pPainter->fillRect(rect, QColor(0x24, 0x24, 0x24));
        const double middle = rect.center().y();
        const double baseline = middle + valueSize * 0.36;
        const auto caption = [&](const QString& first, const QString& second = QString()) {
            if (second.isEmpty()) {
                drawText(pPainter, 10, middle + 4, first, 11, kCaption, QFont::DemiBold);
            } else {
                drawText(pPainter, 10, middle - 1, first, 11, kCaption, QFont::DemiBold);
                drawText(pPainter, 10, middle + 10, second, 11, kCaption, QFont::DemiBold);
            }
        };
        constexpr double kValueLeft = 56;
        switch (shown[i]) {
        case Row::Deck: {
            const double size = std::min(16.0, rect.height() * 0.5);
            pPainter->fillRect(QRectF(0, middle - size / 2, size, size), kBlue);
            drawText(pPainter,
                    size + 8,
                    middle + 6,
                    QStringLiteral("DECK %1").arg(m_group.at(m_group.length() - 2)),
                    17,
                    kBlue,
                    QFont::DemiBold);
            if (m_values.loaded) {
                // Eject. Grey while the track plays, as it stays then.
                const double x = width() - 24;
                QPainterPath triangle(QPointF(x - 7, middle + 1));
                triangle.lineTo(x, middle - 7);
                triangle.lineTo(x + 7, middle + 1);
                triangle.closeSubpath();
                const QColor color = m_values.playing ? kDim : QColor(Qt::white);
                pPainter->fillPath(triangle, color);
                pPainter->fillRect(QRectF(x - 7, middle + 3, 14, 3), color);
            }
            break;
        }
        case Row::Device: {
            pPainter->setPen(QPen(value, 1.4));
            pPainter->setBrush(Qt::NoBrush);
            pPainter->drawRoundedRect(QRectF(11, middle - 4, 12, 12), 2, 2);
            pPainter->drawRect(QRectF(13.5, middle - 10, 7, 6));
            if (m_values.loaded) {
                QFont font = pPainter->font();
                font.setPixelSize(valueSize - 4);
                font.setWeight(QFont::Normal);
                drawText(pPainter,
                        32,
                        middle + valueSize * 0.32,
                        QFontMetricsF(font).elidedText(
                                m_values.device, Qt::ElideRight, width() - 38),
                        valueSize - 4,
                        value);
            }
            break;
        }
        case Row::Key:
            caption(QStringLiteral("KEY"));
            drawText(pPainter,
                    kValueLeft,
                    baseline,
                    m_values.key,
                    valueSize,
                    m_values.keyMatches ? kGreen : value);
            if (m_values.shift != 0) {
                drawText(pPainter,
                        width() - 42,
                        baseline,
                        QStringLiteral("%1%2").arg(m_values.shift > 0 ? "+" : "\u2212").arg(std::abs(m_values.shift)),
                        valueSize - 3,
                        kOrange);
            }
            break;
        case Row::Jump:
            caption(QStringLiteral("BEAT"), QStringLiteral("JUMP"));
            drawText(pPainter, kValueLeft, baseline, beatsText(m_values.jump), valueSize, value);
            break;
        case Row::Loop:
            if (m_values.looping) {
                pPainter->fillRect(rect, kOrange);
            }
            caption(QStringLiteral("LOOP"));
            drawText(pPainter,
                    kValueLeft,
                    baseline,
                    beatsText(m_values.loop),
                    valueSize,
                    m_values.looping ? QColor(Qt::black) : value);
            break;
        case Row::Quantize:
            drawText(pPainter,
                    12,
                    baseline,
                    QStringLiteral("Q"),
                    valueSize,
                    m_values.quantize ? kRed : kDim,
                    QFont::DemiBold);
            drawText(pPainter,
                    kValueLeft,
                    baseline,
                    beatsText(kQuantizeBeats[m_values.quantizeBeat]),
                    valueSize,
                    m_values.quantize ? kRed : kDim);
            break;
        }
    }
}
