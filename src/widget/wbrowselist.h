#pragma once

#include <QListWidget>

#include "widget/wbasewidget.h"

/// mobimixxx: the artists, albums, keys or tempos on a stick, filled in by
/// RekordboxFeature. The browse knob steps through it when it has the focus.
class WBrowseList : public QListWidget, public WBaseWidget {
    Q_OBJECT
  public:
    explicit WBrowseList(QWidget* pParent = nullptr);

    void setSizes(int fontPoints, int rowHeight);

  signals:
    /// The knob, or Return, was pressed on an entry
    void entered();

  protected:
    void keyPressEvent(QKeyEvent* pEvent) override;
};
