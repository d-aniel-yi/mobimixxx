#pragma once

#include <QList>

#include "widget/wwidget.h"

/// mobimixxx: the column of buttons that chooses how the stick is browsed. The
/// numbers are those of RekordboxFeature::Category.
class WBrowseCategories : public WWidget {
    Q_OBJECT
  public:
    explicit WBrowseCategories(QWidget* pParent);

    /// The name of a category, as on its button
    static QString name(int category);
    /// Every category, in the order shown when a stick does not choose
    static QList<int> allCategories();

  protected:
    void paintEvent(QPaintEvent* pEvent) override;
    void mousePressEvent(QMouseEvent* pEvent) override;

  private:
    void tick();

    int m_category{-1};
    int m_tags{0};
    int m_played{0};
    QList<int> m_order;
};
