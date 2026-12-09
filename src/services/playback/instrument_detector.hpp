#pragma once

#include <cstdint>

namespace sky {

struct InstrumentFrame {
    int width = 0;
    int height = 0;
    int stride = 0;
    const std::uint8_t *bgra = nullptr;
};

enum class InstrumentView { Unknown, Shown, Hidden };

struct InstrumentScan {
    InstrumentView view = InstrumentView::Unknown;
    int keysFound = 0;
};

inline constexpr int kInstrumentKeyCount = 15;
inline constexpr int kInstrumentKeysNeeded = 9;

InstrumentScan scanInstrument(const InstrumentFrame &frame);

}  // namespace sky
