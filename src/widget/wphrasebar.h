#pragma once

#include <QTimer>
#include <memory>

#include "control/pollingcontrolproxy.h"
#include "library/rekordbox/rekordboxphrases.h"
#include "widget/wwidget.h"

class PlayerManager;
class QDomNode;
class SkinContext;

/// mobimixxx: a coloured strip with the phrases of a track. Either the whole
/// track, to go with the overview, or the part that the scrolling waveform
/// next to it shows.
class WPhraseBar : public WWidget {
    Q_OBJECT
  public:
    WPhraseBar(const QString& group, PlayerManager* pPlayerManager, QWidget* pParent);

    void setup(const QDomNode& node, const SkinContext& context);

  protected:
    void paintEvent(QPaintEvent* pEvent) override;

  private:
    void tick();

    const QString m_group;
    PlayerManager* const m_pPlayerManager;
    PollingControlProxy m_playPosition;
    PollingControlProxy m_trackSamples;
    PollingControlProxy m_sampleRate;
    PollingControlProxy m_zoom;
    PollingControlProxy m_rateRatio;
    QTimer m_timer;
    bool m_scrolling{false};

    std::shared_ptr<const mixxx::rekordbox::Phrases> m_pPhrases;
    double m_firstSecond{0};
    double m_pixelsPerSecond{0};
};
