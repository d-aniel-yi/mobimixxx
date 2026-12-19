#include "widget/wphrasebar.h"

#include <QPainter>

#include "mixer/basetrackplayer.h"
#include "mixer/playermanager.h"
#include "moc_wphrasebar.cpp"
#include "skin/legacy/skincontext.h"
#include "track/track.h"
#include "waveform/visualplayposition.h"
#include "waveform/waveformwidgetfactory.h"

namespace {

double playheadPosition() {
    return WaveformWidgetFactory::instance()->getPlayMarkerPosition();
}

constexpr int kScrollMillis = 16;
constexpr int kOverviewMillis = 200;
// What the waveform widgets are made with, see AnalyzerWaveform
constexpr double kVisualSampleRate = 441;

QColor phraseColor(mixxx::rekordbox::PhraseKind kind) {
    using mixxx::rekordbox::PhraseKind;
    switch (kind) {
    case PhraseKind::Intro:
        return QColor(0xD8, 0x3A, 0x4A);
    case PhraseKind::Up:
        return QColor(0x8A, 0x4F, 0xD8);
    case PhraseKind::Down:
        return QColor(0x8F, 0x68, 0x3A);
    case PhraseKind::Verse:
        return QColor(0x3F, 0x66, 0xD8);
    case PhraseKind::Bridge:
        return QColor(0xC9, 0xA2, 0x27);
    case PhraseKind::Chorus:
        return QColor(0x2F, 0xA6, 0x4E);
    case PhraseKind::Outro:
        return QColor(0x4A, 0x86, 0xA8);
    }
    return QColor(Qt::gray);
}

} // namespace

WPhraseBar::WPhraseBar(const QString& group,
        PlayerManager* pPlayerManager,
        QWidget* pParent)
        : WWidget(pParent),
          m_group(group),
          m_pPlayerManager(pPlayerManager),
          m_playPosition(group, QStringLiteral("playposition")),
          m_trackSamples(group, QStringLiteral("track_samples")),
          m_sampleRate(group, QStringLiteral("track_samplerate")),
          m_zoom(group, QStringLiteral("waveform_zoom")),
          m_rateRatio(group, QStringLiteral("rate_ratio")),
          m_fileBpm(group, QStringLiteral("file_bpm")) {
    connect(&m_timer, &QTimer::timeout, this, &WPhraseBar::tick);
}

void WPhraseBar::setup(const QDomNode& node, const SkinContext& context) {
    m_scrolling = context.selectBool(node, "Scrolling", false);
    m_beatNumbers = context.selectBool(node, "BeatNumbers", false);
    m_timer.start(m_scrolling ? kScrollMillis : kOverviewMillis);
}

void WPhraseBar::tick() {
    if (!isVisible()) {
        return;
    }
    if (m_beatNumbers) {
        const double bpm = m_fileBpm.get();
        const double pixelsPerBeat = bpm > 0
                ? kVisualSampleRate / std::max(0.01, m_zoom.get() * m_rateRatio.get()) * 60 / bpm
                : 0;
        if (pixelsPerBeat != m_pixelsPerBeat) {
            m_pixelsPerBeat = pixelsPerBeat;
            update();
        }
        return;
    }
    const BaseTrackPlayer* pPlayer = m_pPlayerManager->getPlayer(m_group);
    const TrackPointer pTrack = pPlayer ? pPlayer->getLoadedTrack() : TrackPointer();
    const double sampleRate = m_sampleRate.get();
    const double seconds = sampleRate > 0 ? m_trackSamples.get() / 2 / sampleRate : 0;
    std::shared_ptr<const mixxx::rekordbox::Phrases> pPhrases;
    double firstSecond = 0;
    double pixelsPerSecond = 0;
    if (pTrack && seconds > 0) {
        pPhrases = mixxx::rekordbox::phrasesOf(pTrack->getLocation());
    }
    if (pPhrases && m_scrolling) {
        pixelsPerSecond = kVisualSampleRate / std::max(0.01, m_zoom.get() * m_rateRatio.get());
        const auto pPosition = VisualPlayPosition::getVisualPlayPosition(m_group);
        const double position = pPosition->isValid() ? pPosition->getEnginePlayPos()
                                                     : m_playPosition.get();
        firstSecond = position * seconds - width() * playheadPosition() / pixelsPerSecond;
    } else if (pPhrases) {
        pixelsPerSecond = width() / seconds;
    }
    if (pPhrases == m_pPhrases && firstSecond == m_firstSecond &&
            pixelsPerSecond == m_pixelsPerSecond) {
        return;
    }
    m_pPhrases = std::move(pPhrases);
    m_firstSecond = firstSecond;
    m_pixelsPerSecond = pixelsPerSecond;
    update();
}

void WPhraseBar::paintEvent(QPaintEvent* pEvent) {
    Q_UNUSED(pEvent);
    if (m_beatNumbers) {
        QPainter painter(this);
        painter.setFont(font());
        painter.setPen(QColor(0xC4, 0xC4, 0xC4));
        for (const int beats : {8, 16, 32, 64}) {
            const double x = width() * playheadPosition() + beats * m_pixelsPerBeat;
            if (m_pixelsPerBeat > 0 && x < width() - 12) {
                painter.drawText(QRectF(x - 20, 0, 40, height()),
                        Qt::AlignCenter,
                        QString::number(beats));
            }
        }
        return;
    }
    if (!m_pPhrases) {
        return;
    }
    QPainter painter(this);
    painter.setFont(font());
    for (const auto& phrase : *m_pPhrases) {
        const double left = (phrase.startSeconds - m_firstSecond) * m_pixelsPerSecond;
        const double right = (phrase.endSeconds - m_firstSecond) * m_pixelsPerSecond;
        if (right <= 0 || left >= width()) {
            continue;
        }
        const QRectF rect(left, 0, std::max(1.0, right - left - 1), height());
        painter.fillRect(rect, phraseColor(phrase.kind));
        if (!m_scrolling) {
            continue;
        }
        // Keep the name in view while its phrase passes
        const QRectF textRect = rect.intersected(QRectF(this->rect())).adjusted(6, 0, -6, 0);
        if (textRect.width() > painter.fontMetrics().horizontalAdvance(phrase.name)) {
            painter.setPen(Qt::white);
            painter.drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter, phrase.name);
        }
    }
}
