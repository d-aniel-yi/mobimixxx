#include "widget/wbrowsecategories.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QTimer>
#include <algorithm>

#include "control/controlobject.h"
#include "moc_wbrowsecategories.cpp"

namespace {

// In the numbers of [mobimixxx],browse_category
const char* const kNames[] = {
        "PLAYLIST",
        "MATCHING",
        "ARTIST",
        "ALBUM",
        "TRACK",
        "KEY",
        "BPM",
        "HISTORY",
        "TAG LIST",
        "GENRE",
        "YEAR",
};
constexpr int kMatching = 1;
constexpr int kHistory = 7;
constexpr int kTagList = 8;
constexpr int kGenre = 9;
constexpr int kYear = 10;
// From the top, as on a player
constexpr int kOrder[] = {0, kMatching, kGenre, 2, 3, 4, kYear, 5, 6, kHistory, kTagList};
constexpr int kCount = static_cast<int>(std::size(kOrder));
constexpr int kRefreshMillis = 100;

ConfigKey key(const char* item) {
    return ConfigKey(QStringLiteral("[mobimixxx]"), QString::fromLatin1(item));
}

/// Line drawings in a square from 0 to 24
void drawIcon(QPainter* pPainter, int category) {
    const auto text = [pPainter](const QString& label) {
        pPainter->drawRoundedRect(QRectF(1, 3, 22, 18), 2, 2);
        QFont font = pPainter->font();
        font.setPixelSize(label.size() > 2 ? 9 : 13);
        font.setBold(true);
        pPainter->setFont(font);
        pPainter->drawText(QRectF(1, 3, 22, 18), Qt::AlignCenter, label);
    };
    switch (category) {
    case 0: // lines of a list
        pPainter->drawRoundedRect(QRectF(2, 2, 20, 20), 2, 2);
        for (const double y : {7.5, 12.0, 16.5}) {
            pPainter->drawPoint(QPointF(6, y));
            pPainter->drawLine(QPointF(9.5, y), QPointF(18.5, y));
        }
        break;
    case kMatching:
        pPainter->drawEllipse(QPointF(9, 12), 6.5, 6.5);
        pPainter->drawEllipse(QPointF(15, 12), 6.5, 6.5);
        break;
    case 2: { // a person
        pPainter->drawEllipse(QPointF(12, 8), 4.5, 4.5);
        QPainterPath shoulders(QPointF(3.5, 21));
        shoulders.cubicTo(QPointF(4, 13), QPointF(20, 13), QPointF(20.5, 21));
        pPainter->drawPath(shoulders);
        break;
    }
    case 3: // a record in its sleeve
        pPainter->drawRoundedRect(QRectF(2, 2, 20, 20), 2, 2);
        pPainter->drawEllipse(QPointF(12, 12), 6.5, 6.5);
        pPainter->drawEllipse(QPointF(12, 12), 1.5, 1.5);
        break;
    case 4: { // a note
        pPainter->drawEllipse(QPointF(8.5, 18), 3.5, 2.7);
        QPainterPath stem(QPointF(12, 18));
        stem.lineTo(12, 3);
        stem.cubicTo(QPointF(13, 7), QPointF(18, 8), QPointF(17, 13));
        pPainter->drawPath(stem);
        break;
    }
    case 5:
        text(QStringLiteral("b#"));
        break;
    case 6:
        text(QStringLiteral("BPM"));
        break;
    case kHistory: // a clock
        pPainter->drawEllipse(QPointF(12, 12), 9.5, 9.5);
        pPainter->drawLine(QPointF(12, 12), QPointF(12, 6));
        pPainter->drawLine(QPointF(12, 12), QPointF(16, 14));
        break;
    case kGenre: { // a guitar
        pPainter->drawEllipse(QPointF(8.5, 16), 5.5, 5.5);
        pPainter->drawEllipse(QPointF(8.5, 16), 1.5, 1.5);
        pPainter->drawLine(QPointF(12.5, 12), QPointF(20.5, 4));
        pPainter->drawLine(QPointF(18.5, 3), QPointF(21.5, 6));
        break;
    }
    case kYear: // a calendar
        pPainter->drawRoundedRect(QRectF(3, 5, 18, 16), 2, 2);
        pPainter->drawLine(QPointF(3, 10), QPointF(21, 10));
        pPainter->drawLine(QPointF(8, 3), QPointF(8, 7));
        pPainter->drawLine(QPointF(16, 3), QPointF(16, 7));
        break;
    case kTagList: { // a label
        QPainterPath label(QPointF(3, 3));
        label.lineTo(12, 3);
        label.lineTo(21.5, 12.5);
        label.lineTo(12.5, 21.5);
        label.lineTo(3, 12);
        label.closeSubpath();
        pPainter->drawPath(label);
        pPainter->drawEllipse(QPointF(7.5, 7.5), 1.5, 1.5);
        break;
    }
    }
}

} // namespace

WBrowseCategories::WBrowseCategories(QWidget* pParent)
        : WWidget(pParent) {
    auto* pTimer = new QTimer(this);
    connect(pTimer, &QTimer::timeout, this, &WBrowseCategories::tick);
    pTimer->start(kRefreshMillis);
}

void WBrowseCategories::tick() {
    const int category = static_cast<int>(ControlObject::get(key("browse_category")));
    const int tags = static_cast<int>(ControlObject::get(key("tag_count")));
    const int played = static_cast<int>(ControlObject::get(key("history_count")));
    if (category != m_category || tags != m_tags || played != m_played) {
        m_category = category;
        m_tags = tags;
        m_played = played;
        update();
    }
}

void WBrowseCategories::mousePressEvent(QMouseEvent* pEvent) {
    const int row = pEvent->pos().y() * kCount / std::max(1, height());
    if (pEvent->button() != Qt::LeftButton || row < 0 || row >= kCount) {
        return;
    }
    const int category = kOrder[row];
    if (category == m_category) {
        // Again: back to its list
        ControlObject::set(key("browse_back"), 1);
        ControlObject::set(key("browse_back"), 0);
    } else {
        ControlObject::set(key("browse_category"), category);
    }
    tick();
}

void WBrowseCategories::paintEvent(QPaintEvent* pEvent) {
    Q_UNUSED(pEvent);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const double step = static_cast<double>(height()) / kCount;
    constexpr double kLabelHeight = 16;
    const double icon = std::clamp(step - kLabelHeight - 14, 12.0, 34.0);
    for (int row = 0; row < kCount; ++row) {
        const int i = kOrder[row];
        const QRectF rect(0, row * step, width(), step - 1);
        const bool chosen = i == m_category;
        painter.fillRect(rect, chosen ? QColor(0x64, 0x64, 0x6E) : QColor(0x2E, 0x2E, 0x2E));
        const QColor color = chosen ? QColor(Qt::white) : QColor(0xC4, 0xC4, 0xC4);
        const double top = rect.top() + (step - icon - kLabelHeight - 3) / 2;
        painter.save();
        painter.translate(rect.center().x() - icon / 2, top);
        painter.scale(icon / 24, icon / 24);
        QPen pen(color, 1.5);
        pen.setCapStyle(Qt::RoundCap);
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);
        drawIcon(&painter, i);
        painter.restore();
        painter.setPen(color);
        painter.setFont(font());
        painter.drawText(QRectF(0, top + icon + 3, width(), kLabelHeight),
                Qt::AlignCenter,
                QString::fromLatin1(kNames[i]));
        const int count = i == kTagList ? m_tags : (i == kHistory ? m_played : 0);
        if (count > 0) {
            painter.setPen(QColor(0xFF, 0x9D, 0x1F));
            painter.drawText(rect.adjusted(0, 4, -8, 0),
                    Qt::AlignRight | Qt::AlignTop,
                    QString::number(count));
        }
    }
}
