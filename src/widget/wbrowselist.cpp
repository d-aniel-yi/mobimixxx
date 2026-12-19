#include "widget/wbrowselist.h"

#include <QKeyEvent>

#include "moc_wbrowselist.cpp"
#include "widget/touchscroll.h"

WBrowseList::WBrowseList(QWidget* pParent)
        : QListWidget(pParent),
          WBaseWidget(this) {
    setFocusPolicy(Qt::StrongFocus);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setUniformItemSizes(true);
    setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    new TouchScroll(this);
}

void WBrowseList::setSizes(int fontPoints, int rowHeight) {
    setStyleSheet(QStringLiteral(
            "QListView { font-size: %1pt; } "
            "QListView::item { height: %2px; padding-left: 12px; }")
                          .arg(QString::number(fontPoints), QString::number(rowHeight)));
}

void WBrowseList::keyPressEvent(QKeyEvent* pEvent) {
    if (pEvent->key() == Qt::Key_Return || pEvent->key() == Qt::Key_Enter) {
        emit entered();
        return;
    }
    QListWidget::keyPressEvent(pEvent);
}
