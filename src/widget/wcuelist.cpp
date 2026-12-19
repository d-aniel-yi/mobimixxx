#include "widget/wcuelist.h"

#include <QMouseEvent>
#include <QPainter>
#include <algorithm>

#include "control/controlobject.h"
#include "mixer/basetrackplayer.h"
#include "mixer/playermanager.h"
#include "moc_wcuelist.cpp"
#include "skin/legacy/skincontext.h"
#include "track/cue.h"
#include "track/track.h"

namespace {

constexpr int kRefreshMillis = 200;
constexpr int kHotCues = 8;
// See kFirstMemoryCueIndex in rekordboxfeature.cpp. The twenty slots after the
// hot cues hold memory cues.
constexpr int kFirstMemoryCue = 16;
constexpr int kMemoryCues = 20;
constexpr int kMaxRowHeight = 36;
constexpr int kGap = 2;
constexpr int kGridColumns = 4;

QString timeText(double seconds) {
    const int whole = static_cast<int>(std::max(0.0, seconds));
    return QStringLiteral("%1:%2").arg(whole / 60).arg(whole % 60, 2, 10, QChar('0'));
}

} // namespace

WCueList::WCueList(const QString& group, PlayerManager* pPlayerManager, QWidget* pParent)
        : WWidget(pParent),
          m_group(group),
          m_pPlayerManager(pPlayerManager) {
    connect(&m_timer, &QTimer::timeout, this, &WCueList::tick);
    m_timer.start(kRefreshMillis);
}

void WCueList::setup(const QDomNode& node, const SkinContext& context) {
    m_grid = context.selectBool(node, "Grid", false);
}

void WCueList::tick() {
    if (!isVisible()) {
        release();
        return;
    }
    const BaseTrackPlayer* pPlayer = m_pPlayerManager->getPlayer(m_group);
    const TrackPointer pTrack = pPlayer ? pPlayer->getLoadedTrack() : TrackPointer();
    Entries hotCues;
    Entries memoryCues;
    if (pTrack && pTrack->getSampleRate().isValid()) {
        const auto cues = pTrack->getCuePoints();
        for (const auto& pCue : cues) {
            const int index = pCue->getHotCue();
            const bool memory = index >= kFirstMemoryCue &&
                    index < kFirstMemoryCue + kMemoryCues;
            if (!pCue->getPosition().isValid() || index < 0 || (!memory && index >= kHotCues)) {
                continue;
            }
            (memory ? memoryCues : hotCues).push_back({
                    index + 1,
                    pCue->getPosition().value() / pTrack->getSampleRate(),
                    pCue->getType() == mixxx::CueType::Loop,
                    mixxx::RgbColor::toQColor(pCue->getColor()),
                    pCue->getLabel(),
            });
        }
        std::sort(hotCues.begin(), hotCues.end(), [](const Entry& a, const Entry& b) {
            return a.number < b.number;
        });
        std::sort(memoryCues.begin(), memoryCues.end(), [](const Entry& a, const Entry& b) {
            return a.seconds < b.seconds;
        });
    }
    if (hotCues == m_hotCues && memoryCues == m_memoryCues) {
        return;
    }
    m_hotCues = std::move(hotCues);
    m_memoryCues = std::move(memoryCues);
    update();
}

int WCueList::rows() const {
    // Hot cues keep their place, so that A to H are always found where they were
    return std::max(kHotCues, height() / kMaxRowHeight);
}

const WCueList::Entry* WCueList::entryAt(const QPoint& position) const {
    if (m_grid) {
        const int number = position.x() * kGridColumns / std::max(1, width()) +
                (position.y() * 2 >= height() ? kGridColumns : 0) + 1;
        const auto it = std::find_if(m_hotCues.begin(),
                m_hotCues.end(),
                [number](const Entry& entry) { return entry.number == number; });
        return it != m_hotCues.end() ? &*it : nullptr;
    }
    const int row = position.y() * rows() / std::max(1, height());
    if (position.x() < width() / 2) {
        for (const auto& entry : m_hotCues) {
            if (entry.number == row + 1) {
                return &entry;
            }
        }
        return nullptr;
    }
    return row >= 0 && row < static_cast<int>(m_memoryCues.size()) ? &m_memoryCues[row] : nullptr;
}

void WCueList::mousePressEvent(QMouseEvent* pEvent) {
    const Entry* pEntry = entryAt(pEvent->pos());
    if (!pEntry || pEvent->button() != Qt::LeftButton) {
        return;
    }
    const auto hotCue = [this, pEntry](const char* action) {
        return ConfigKey(m_group,
                QStringLiteral("hotcue_%1_%2")
                        .arg(QString::number(pEntry->number), QString::fromLatin1(action)));
    };
    if (pEntry->number <= kHotCues) {
        release();
        m_pressed = pEntry->number;
        ControlObject::set(hotCue("activate"), 1);
    } else if (ControlObject::get(ConfigKey(m_group, QStringLiteral("play"))) <= 0) {
        ControlObject::set(hotCue("gotoandstop"), 1);
        ControlObject::set(hotCue("gotoandstop"), 0);
        // The cue that was called becomes the cue point, once the deck is there
        QTimer::singleShot(60, this, [this] {
            const ConfigKey cueSet(m_group, QStringLiteral("cue_set"));
            ControlObject::set(cueSet, 1);
            ControlObject::set(cueSet, 0);
        });
    }
}

void WCueList::mouseReleaseEvent(QMouseEvent* pEvent) {
    Q_UNUSED(pEvent);
    release();
}

void WCueList::release() {
    if (m_pressed > 0) {
        ControlObject::set(
                ConfigKey(m_group, QStringLiteral("hotcue_%1_activate").arg(m_pressed)), 0);
        m_pressed = 0;
    }
}

void WCueList::paintGrid(QPainter* pPainter) {
    constexpr int kGridGap = 6;
    const double cellWidth = (width() - (kGridColumns - 1) * kGridGap) /
            static_cast<double>(kGridColumns);
    const double cellHeight = (height() - kGridGap) / 2.0;
    for (int i = 0; i < kHotCues; ++i) {
        const QRectF rect((i % kGridColumns) * (cellWidth + kGridGap),
                (i / kGridColumns) * (cellHeight + kGridGap),
                cellWidth,
                cellHeight);
        pPainter->fillRect(rect, QColor(0x24, 0x24, 0x24));
        const QString letter(QChar('A' + i));
        const auto it = std::find_if(m_hotCues.begin(),
                m_hotCues.end(),
                [i](const Entry& entry) { return entry.number == i + 1; });
        if (it == m_hotCues.end()) {
            pPainter->setPen(QColor(0xB4, 0xB4, 0xB4));
            pPainter->drawText(rect, Qt::AlignCenter, letter);
            continue;
        }
        const QRectF badge(rect.left(), rect.top(), rect.height(), rect.height());
        pPainter->fillRect(badge, it->color);
        pPainter->setPen(Qt::black);
        pPainter->drawText(badge, Qt::AlignCenter, letter);
        pPainter->setPen(Qt::white);
        const QString text = it->name.isEmpty()
                ? timeText(it->seconds)
                : QStringLiteral("%1  %2").arg(timeText(it->seconds), it->name);
        const QRectF textRect = rect.adjusted(badge.width() + 4, 0, -4, 0);
        pPainter->drawText(textRect,
                Qt::AlignCenter,
                pPainter->fontMetrics().elidedText(
                        text, Qt::ElideRight, static_cast<int>(textRect.width())));
    }
}

void WCueList::paintEvent(QPaintEvent* pEvent) {
    Q_UNUSED(pEvent);
    QPainter painter(this);
    painter.setFont(font());
    if (m_grid) {
        paintGrid(&painter);
        return;
    }
    const double rowHeight = static_cast<double>(height()) / rows();
    const double columnWidth = (width() - kGap) / 2.0;
    const auto drawEntry = [&](int row, int column, const QString& badge, const Entry* pEntry) {
        const QRectF rect(column * (columnWidth + kGap),
                row * rowHeight,
                columnWidth,
                rowHeight - kGap);
        painter.fillRect(rect, QColor(0x12, 0x18, 0x24));
        const QRectF badgeRect(rect.left(), rect.top(), 24, rect.height());
        if (pEntry) {
            painter.fillRect(badgeRect, pEntry->color);
        }
        painter.setPen(pEntry ? Qt::white : QColor(0x4A, 0x54, 0x68));
        painter.drawText(badgeRect, Qt::AlignCenter, badge);
        if (!pEntry) {
            return;
        }
        const QString name = pEntry->name.isEmpty() && pEntry->loop
                ? QStringLiteral("LOOP")
                : pEntry->name;
        const QString time = timeText(pEntry->seconds);
        const QRectF text = rect.adjusted(30, 0, -6, 0);
        const int timeWidth = painter.fontMetrics().horizontalAdvance(time) + 6;
        painter.drawText(text, Qt::AlignRight | Qt::AlignVCenter, time);
        painter.drawText(text,
                Qt::AlignLeft | Qt::AlignVCenter,
                painter.fontMetrics().elidedText(name,
                        Qt::ElideRight,
                        static_cast<int>(text.width()) - timeWidth));
    };
    for (int row = 0; row < kHotCues; ++row) {
        const auto it = std::find_if(m_hotCues.begin(),
                m_hotCues.end(),
                [row](const Entry& entry) { return entry.number == row + 1; });
        drawEntry(row, 0, QString(QChar('A' + row)), it != m_hotCues.end() ? &*it : nullptr);
    }
    for (int row = 0; row < rows() && row < static_cast<int>(m_memoryCues.size()); ++row) {
        drawEntry(row, 1, QString(QChar(0x25BC)), &m_memoryCues[row]);
    }
}
