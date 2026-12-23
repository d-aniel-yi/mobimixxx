#pragma once

#include <QColor>

#include "control/controlobject.h"

namespace mobimixxx {

/// mobimixxx: the colour behind the waveforms. A skin colour of plain black
/// follows UTILITY > BACKGROUND (black, grey, navy, brown), the same colours
/// the browse screen and panels get; any other skin colour stays as it is.
inline QColor screenBackground(const QColor& skinColor) {
    if (skinColor.alpha() != 255 || skinColor.rgb() != qRgb(0, 0, 0)) {
        return skinColor;
    }
    static ControlObject* s_pBackground = nullptr;
    if (!s_pBackground) {
        s_pBackground = ControlObject::getControl(
                ConfigKey(QStringLiteral("[mobimixxx]"), QStringLiteral("background")),
                ControlFlag::AllowMissingOrInvalid);
        if (!s_pBackground) {
            return skinColor;
        }
    }
    static const QRgb kColors[] = {
            qRgb(0x00, 0x00, 0x00), // BLACK
            qRgb(0x1c, 0x1c, 0x1e), // GREY
            qRgb(0x07, 0x10, 0x1f), // NAVY
            qRgb(0x17, 0x0f, 0x08), // BROWN
    };
    const int choice = static_cast<int>(s_pBackground->get());
    return choice > 0 && choice < 4 ? QColor(kColors[choice]) : skinColor;
}

} // namespace mobimixxx
