#include "widget/wbrowsecategories.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QTimer>
#include <algorithm>
#include <cmath>
#include <numbers>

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
        "RATING",
        "SEARCH",
        "FOLDER",
        "DATE ADDED",
        "LABEL",
        "REMIXER",
        "ORIG. ARTIST",
        "COLOR",
        "TIME",
        "BITRATE",
        "FILE NAME",
        "COMMENTS",
        "PLAY COUNT",
        "HOT CUE BANK",
};
constexpr int kMatching = 1;
constexpr int kHistory = 7;
constexpr int kTagList = 8;
constexpr int kGenre = 9;
constexpr int kYear = 10;
constexpr int kRating = 11;
constexpr int kSearch = 12;
constexpr int kFolder = 13;
constexpr int kDateAdded = 14;
constexpr int kLabel = 15;
constexpr int kRemixer = 16;
constexpr int kOriginalArtist = 17;
constexpr int kColor = 18;
constexpr int kTime = 19;
constexpr int kBitrate = 20;
constexpr int kFileName = 21;
constexpr int kComments = 22;
constexpr int kPlayCount = 23;
constexpr int kHotCueBank = 24;
constexpr int kCategories = static_cast<int>(std::size(kNames));
// All of them, from the top, until the menu of a stick says otherwise
constexpr int kAllOrder[] = {
        0, kMatching, kSearch, kGenre, 2, 3, 4, kYear, 5, 6, kRating, kHistory, kTagList};
constexpr int kMaxMenu = 16;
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
    case kRating: { // a star
        QPainterPath star;
        for (int point = 0; point < 10; ++point) {
            const double radius = point % 2 == 0 ? 10.0 : 4.2;
            const double angle = -std::numbers::pi / 2 + point * std::numbers::pi / 5;
            const QPointF at(12 + radius * std::cos(angle), 12.5 + radius * std::sin(angle));
            if (point == 0) {
                star.moveTo(at);
            } else {
                star.lineTo(at);
            }
        }
        star.closeSubpath();
        pPainter->drawPath(star);
        break;
    }
    case kSearch: // a magnifying glass
        pPainter->drawEllipse(QPointF(10, 10), 6.5, 6.5);
        pPainter->drawLine(QPointF(14.8, 14.8), QPointF(21, 21));
        break;
    case kFolder: { // a folder
        QPainterPath folder(QPointF(2, 6));
        folder.lineTo(9, 6);
        folder.lineTo(11, 8.5);
        folder.lineTo(22, 8.5);
        folder.lineTo(22, 20);
        folder.lineTo(2, 20);
        folder.closeSubpath();
        pPainter->drawPath(folder);
        break;
    }
    case kDateAdded: // a calendar with a plus
        pPainter->drawRoundedRect(QRectF(3, 5, 18, 16), 2, 2);
        pPainter->drawLine(QPointF(3, 10), QPointF(21, 10));
        pPainter->drawLine(QPointF(12, 12.5), QPointF(12, 19));
        pPainter->drawLine(QPointF(8.75, 15.75), QPointF(15.25, 15.75));
        break;
    case kLabel: // a record
        pPainter->drawEllipse(QPointF(12, 12), 9.5, 9.5);
        pPainter->drawEllipse(QPointF(12, 12), 3.5, 3.5);
        break;
    case kRemixer: { // two arrows round
        pPainter->drawArc(QRectF(3, 3, 18, 18), 30 * 16, 150 * 16);
        pPainter->drawArc(QRectF(3, 3, 18, 18), 210 * 16, 150 * 16);
        pPainter->drawLine(QPointF(19.8, 7.5), QPointF(20.5, 2.5));
        pPainter->drawLine(QPointF(4.2, 16.5), QPointF(3.5, 21.5));
        break;
    }
    case kOriginalArtist: { // a person and a dot
        pPainter->drawEllipse(QPointF(10, 8), 4.2, 4.2);
        QPainterPath shoulders(QPointF(2, 21));
        shoulders.cubicTo(QPointF(2.5, 13.5), QPointF(17.5, 13.5), QPointF(18, 21));
        pPainter->drawPath(shoulders);
        pPainter->drawEllipse(QPointF(20, 5), 1.8, 1.8);
        break;
    }
    case kColor: // three dots
        pPainter->drawEllipse(QPointF(7, 8), 4, 4);
        pPainter->drawEllipse(QPointF(17, 8), 4, 4);
        pPainter->drawEllipse(QPointF(12, 17), 4, 4);
        break;
    case kTime: // an hourglass
        pPainter->drawLine(QPointF(5, 3), QPointF(19, 3));
        pPainter->drawLine(QPointF(5, 21), QPointF(19, 21));
        pPainter->drawLine(QPointF(6.5, 3), QPointF(17.5, 21));
        pPainter->drawLine(QPointF(17.5, 3), QPointF(6.5, 21));
        break;
    case kBitrate: // bars
        for (int bar = 0; bar < 4; ++bar) {
            pPainter->drawLine(QPointF(5 + bar * 4.7, 21), QPointF(5 + bar * 4.7, 15 - bar * 3.5));
        }
        break;
    case kFileName: { // a page
        QPainterPath page(QPointF(5, 2));
        page.lineTo(14, 2);
        page.lineTo(19, 7);
        page.lineTo(19, 22);
        page.lineTo(5, 22);
        page.closeSubpath();
        pPainter->drawPath(page);
        pPainter->drawLine(QPointF(14, 2), QPointF(14, 7));
        pPainter->drawLine(QPointF(14, 7), QPointF(19, 7));
        break;
    }
    case kComments: { // a speech bubble
        QPainterPath bubble;
        bubble.addRoundedRect(QRectF(2, 3, 20, 14), 3, 3);
        pPainter->drawPath(bubble);
        pPainter->drawLine(QPointF(7, 17), QPointF(6, 22));
        pPainter->drawLine(QPointF(6, 22), QPointF(12, 17));
        break;
    }
    case kPlayCount: { // a play sign
        QPainterPath play(QPointF(7, 4));
        play.lineTo(20, 12);
        play.lineTo(7, 20);
        play.closeSubpath();
        pPainter->drawPath(play);
        break;
    }
    case kHotCueBank: { // eight pads
        for (int row = 0; row < 2; ++row) {
            for (int column = 0; column < 4; ++column) {
                pPainter->drawRoundedRect(QRectF(1.5 + column * 5.5, 6 + row * 7, 4.5, 5), 1, 1);
            }
        }
        break;
    }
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

// static
QString WBrowseCategories::name(int category) {
    return category >= 0 && category < kCategories ? QString::fromLatin1(kNames[category])
                                                   : QString();
}

// static
QList<int> WBrowseCategories::allCategories() {
    return QList<int>(std::begin(kAllOrder), std::end(kAllOrder));
}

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
    QList<int> order;
    const int count = std::clamp(static_cast<int>(ControlObject::get(key("menu_count"))), 0, kMaxMenu);
    for (int i = 0; i < count; ++i) {
        const int entry = static_cast<int>(
                ControlObject::get(ConfigKey(QStringLiteral("[mobimixxx]"),
                        QStringLiteral("menu_%1").arg(i))));
        if (entry >= 0 && entry < kCategories) {
            order.append(entry);
        }
    }
    if (order.isEmpty()) {
        order = allCategories();
    }
    if (category != m_category || tags != m_tags || played != m_played || order != m_order) {
        m_category = category;
        m_tags = tags;
        m_played = played;
        m_order = order;
        update();
    }
}

void WBrowseCategories::mousePressEvent(QMouseEvent* pEvent) {
    const int count = static_cast<int>(m_order.size());
    const int row = pEvent->pos().y() * count / std::max(1, height());
    if (pEvent->button() != Qt::LeftButton || row < 0 || row >= count) {
        return;
    }
    const int category = m_order[row];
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
    const int count = std::max(1, static_cast<int>(m_order.size()));
    const double step = static_cast<double>(height()) / count;
    constexpr double kLabelHeight = 16;
    const double icon = std::clamp(step - kLabelHeight - 14, 12.0, 34.0);
    for (int row = 0; row < m_order.size(); ++row) {
        const int i = m_order[row];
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
