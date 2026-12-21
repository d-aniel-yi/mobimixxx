#pragma once

#include <QString>

namespace mixxx {

/// mobimixxx: makes the drive mounted at `mountPath` safe to pull out, as
/// "Eject" does in the file manager: what is waiting is written, the drive is
/// taken out of use and, where the system can, switched off. Returns an error
/// or nothing. Blocks for a moment, so call it off the main thread.
///
/// With MOBIMIXXX_TEST_EJECT set, a test stick that is only a folder is
/// hidden instead (renamed to .<name>.ejected), as if it had been pulled.
QString ejectDrive(const QString& mountPath);

} // namespace mixxx
