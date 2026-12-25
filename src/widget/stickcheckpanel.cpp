#include "widget/stickcheckpanel.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QScroller>
#include <QVBoxLayout>

#include "moc_stickcheckpanel.cpp"

namespace {

constexpr int kTopBarHeight = 48;

} // namespace

void StickCheckPanel::open(QWidget* pSkinWidget,
        const QString& title,
        const QString& report,
        bool problems,
        const QString& saved) {
    if (!pSkinWidget) {
        return;
    }
    auto* pPanel = new StickCheckPanel(pSkinWidget, title, report, problems, saved);
    pPanel->show();
}

StickCheckPanel::StickCheckPanel(QWidget* pSkinWidget,
        const QString& title,
        const QString& report,
        bool problems,
        const QString& saved)
        : QFrame(pSkinWidget, Qt::Popup) {
    QWidget* const pWindow = pSkinWidget->window();
    setAttribute(Qt::WA_DeleteOnClose);
    setObjectName(QStringLiteral("StickCheck"));
    const QRect area = pWindow->rect().adjusted(0, kTopBarHeight, 0, 0);
    setGeometry(QRect(pWindow->mapToGlobal(area.topLeft()), area.size()));

    auto* pLayout = new QVBoxLayout(this);
    pLayout->setContentsMargins(24, 12, 24, 16);
    pLayout->setSpacing(10);

    auto* pBar = new QHBoxLayout();
    auto* pTitle = new QLabel(title, this);
    pTitle->setObjectName(QStringLiteral("StickCheckTitle"));
    pBar->addWidget(pTitle, 1);
    auto* pClose = new QPushButton(tr("CLOSE"), this);
    pClose->setObjectName(QStringLiteral("StickCheckClose"));
    pClose->setFixedSize(120, 44);
    connect(pClose, &QPushButton::clicked, this, &QWidget::close);
    pBar->addWidget(pClose);
    pLayout->addLayout(pBar);

    // The summary: the lines before the first empty one
    QStringList lines = report.split(QLatin1Char('\n'));
    QStringList summary;
    while (!lines.isEmpty() && !lines.first().isEmpty()) {
        summary.append(lines.takeFirst());
    }
    auto* pSummary = new QLabel(summary.join(QLatin1Char('\n')), this);
    pSummary->setObjectName(problems ? QStringLiteral("StickCheckBad")
                                     : QStringLiteral("StickCheckGood"));
    pSummary->setWordWrap(true);
    pLayout->addWidget(pSummary);

    auto* pList = new QListWidget(this);
    pList->setObjectName(QStringLiteral("StickCheckList"));
    pList->setSelectionMode(QAbstractItemView::NoSelection);
    pList->setFocusPolicy(Qt::NoFocus);
    pList->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    QScroller::grabGesture(pList->viewport(), QScroller::LeftMouseButtonGesture);
    for (const auto& line : std::as_const(lines)) {
        if (line.isEmpty()) {
            continue;
        }
        auto* pItem = new QListWidgetItem(line.trimmed(), pList);
        if (!line.startsWith(QLatin1Char(' '))) {
            // A heading
            QFont font = pItem->font();
            font.setBold(true);
            pItem->setFont(font);
            pItem->setForeground(QColor(0x1e, 0x86, 0xff));
        }
    }
    pList->setVisible(pList->count() > 0);
    pLayout->addWidget(pList, 1);
    if (pList->count() == 0) {
        pLayout->addStretch(1);
    }

    auto* pSaved = new QLabel(tr("Saved to %1").arg(saved), this);
    pSaved->setObjectName(QStringLiteral("StickCheckSaved"));
    pSaved->setWordWrap(true);
    pLayout->addWidget(pSaved);
}
