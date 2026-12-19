#pragma once

#include "widget/wwidget.h"

class EffectsManager;

/// mobimixxx: the upper part of a player's BEAT FX panel: the tempo it runs
/// at, the effect, its beats and what they are in milliseconds. Touching the
/// left or the right beat value chooses it.
class WFxInfo : public WWidget {
    Q_OBJECT
  public:
    WFxInfo(EffectsManager* pEffectsManager, QWidget* pParent);

  protected:
    void paintEvent(QPaintEvent* pEvent) override;
    void mousePressEvent(QMouseEvent* pEvent) override;

  private:
    void tick();
    QRectF cells() const;

    EffectsManager* const m_pEffectsManager;
    QString m_name;
    double m_bpm{0};
    int m_beats{0};
};
