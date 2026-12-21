#include "widget/wplaylistbank.h"

#include <QMouseEvent>
#include <QPainter>

#include "moc_wplaylistbank.cpp"

namespace {

const QColor kFilled(0xEE, 0xF2, 0xF8);
const QColor kEmpty(0x5A, 0x5A, 0x5A);
const QColor kBlue(0x1E, 0x86, 0xFF);
const QColor kRed(0xFF, 0x3B, 0x1E);
constexpr int kBinWidth = 56;
constexpr int kGap = 4;

} // namespace

WPlaylistBank::WPlaylistBank(QWidget* pParent)
        : QWidget(pParent),
          WBaseWidget(this) {
    setAttribute(Qt::WA_AcceptTouchEvents);
}

void WPlaylistBank::setNames(const QStringList& names) {
    if (names != m_names) {
        m_names = names;
        update();
    }
}

QRect WPlaylistBank::cell(int index) const {
    // Two rows of two, the bin beside them
    const int width = (this->width() - kBinWidth - 2 * kGap) / 2;
    const int height = (this->height() - kGap) / 2;
    if (index == kBanks) {
        return QRect(this->width() - kBinWidth, 0, kBinWidth, this->height());
    }
    return QRect((index % 2) * (width + kGap), (index / 2) * (height + kGap), width, height);
}

void WPlaylistBank::paintEvent(QPaintEvent* pEvent) {
    Q_UNUSED(pEvent);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    QFont font = painter.font();
    for (int bank = 0; bank < kBanks; ++bank) {
        const QRect rect = cell(bank);
        const QString name = m_names.value(bank);
        painter.setPen(m_removing && !name.isEmpty() ? kRed : QColor(0x3A, 0x3A, 0x3A));
        painter.setBrush(QColor(0x16, 0x16, 0x16));
        painter.drawRoundedRect(QRectF(rect).adjusted(0.5, 0.5, -0.5, -0.5), 3, 3);
        // The number, then the playlist
        font.setPixelSize(13);
        font.setBold(true);
        painter.setFont(font);
        painter.setPen(name.isEmpty() ? kEmpty : kBlue);
        const QRect number(rect.left() + 8, rect.top(), 22, rect.height());
        painter.drawText(number, Qt::AlignVCenter | Qt::AlignLeft, QString::number(bank + 1));
        font.setPixelSize(14);
        font.setBold(false);
        painter.setFont(font);
        painter.setPen(name.isEmpty() ? kEmpty : kFilled);
        const QRect text = rect.adjusted(28, 0, -6, 0);
        const QString shown = name.isEmpty() ? tr("EMPTY") : name;
        painter.drawText(text,
                Qt::AlignVCenter | Qt::AlignLeft,
                painter.fontMetrics().elidedText(shown, Qt::ElideRight, text.width()));
        if (m_removing && !name.isEmpty()) {
            painter.setPen(QPen(kRed, 2));
            const QPointF corner(rect.right() - 12, rect.top() + 10);
            painter.drawLine(corner + QPointF(-4, -4), corner + QPointF(4, 4));
            painter.drawLine(corner + QPointF(-4, 4), corner + QPointF(4, -4));
        }
    }
    // A bin
    const QRect bin = cell(kBanks);
    painter.setPen(QColor(0x3A, 0x3A, 0x3A));
    painter.setBrush(m_removing ? kRed : QColor(0x16, 0x16, 0x16));
    painter.drawRoundedRect(QRectF(bin).adjusted(0.5, 0.5, -0.5, -0.5), 3, 3);
    painter.setPen(QPen(m_removing ? Qt::white : QColor(0xC8, 0xC8, 0xC8), 1.6));
    painter.setBrush(Qt::NoBrush);
    const QPointF center = QRectF(bin).center();
    painter.drawLine(center + QPointF(-9, -8), center + QPointF(9, -8));
    painter.drawLine(center + QPointF(-3, -11), center + QPointF(3, -11));
    painter.drawRoundedRect(QRectF(center + QPointF(-7, -6), center + QPointF(7, 11)), 1.5, 1.5);
    for (const double x : {-3.0, 0.0, 3.0}) {
        painter.drawLine(center + QPointF(x, -3), center + QPointF(x, 8));
    }
}

void WPlaylistBank::mousePressEvent(QMouseEvent* pEvent) {
    if (pEvent->button() != Qt::LeftButton) {
        return;
    }
    if (cell(kBanks).contains(pEvent->pos())) {
        m_removing = !m_removing;
        update();
        return;
    }
    for (int bank = 0; bank < kBanks; ++bank) {
        if (!cell(bank).contains(pEvent->pos())) {
            continue;
        }
        if (m_removing) {
            m_removing = false;
            update();
            if (!m_names.value(bank).isEmpty()) {
                emit removeRequested(bank);
            }
        } else {
            emit touched(bank);
        }
        return;
    }
}
