#include "waveform/renderers/allshader/waveformrenderbackground.h"
#include "waveform/renderers/mobimixxxbackground.h"

#include "waveform/renderers/waveformwidgetrenderer.h"

namespace allshader {

WaveformRenderBackground::WaveformRenderBackground(
        WaveformWidgetRenderer* waveformWidgetRenderer)
        : WaveformRenderer(waveformWidgetRenderer),
          m_backgroundColor(0, 0, 0) {
}

void WaveformRenderBackground::setup(const QDomNode& node,
        const SkinContext& skinContext) {
    m_backgroundColor = m_pWaveformRenderer->getWaveformSignalColors()->getBgColor();

    QString backgroundPixmapPath = skinContext.selectString(node, "BgPixmap");
    if (!backgroundPixmapPath.isEmpty()) {
        qWarning() << "WaveformView BgPixmap is not supported by "
                      "allshader::WaveformRenderBackground";
    }
}

void WaveformRenderBackground::paintGL() {
    // mobimixxx: UTILITY > BACKGROUND
    const QColor background = mobimixxx::screenBackground(m_backgroundColor);
    glClearColor(static_cast<float>(background.redF()),
            static_cast<float>(background.greenF()),
            static_cast<float>(background.blueF()),
            1.f);
    glClear(GL_COLOR_BUFFER_BIT);
}

} // namespace allshader
