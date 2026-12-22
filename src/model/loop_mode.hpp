#pragma once

#include <QMetaType>

namespace sky {

enum class LoopMode { Off, All, One, Shuffle };

// The one cycle order every surface steps through: the main window's loop
// button and the mini player's expanded card alike.
inline LoopMode nextLoopMode(LoopMode mode) {
    switch (mode) {
    case LoopMode::Off:
        return LoopMode::All;
    case LoopMode::All:
        return LoopMode::One;
    case LoopMode::One:
        return LoopMode::Shuffle;
    case LoopMode::Shuffle:
    default:
        return LoopMode::Off;
    }
}

}  // namespace sky

Q_DECLARE_METATYPE(sky::LoopMode)
