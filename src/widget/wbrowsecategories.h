#pragma once

#include "widget/wwidget.h"

/// mobimixxx: the column of buttons that chooses how the stick is browsed. The
/// numbers are those of RekordboxFeature::Category.
class WBrowseCategories : public WWidget {
    Q_OBJECT
  public:
    explicit WBrowseCategories(QWidget* pParent);

  protected:
    void paintEvent(QPaintEvent* pEvent) override;
    void mousePressEvent(QMouseEvent* pEvent) override;

  private:
    void tick();

    int m_category{-1};
    int m_tags{0};
    int m_played{0};
};
