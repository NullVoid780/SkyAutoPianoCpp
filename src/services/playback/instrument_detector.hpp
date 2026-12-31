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

inline constexpr int kInstrumentKeyCount = 15;
inline constexpr int kInstrumentKeysNeeded = 9;
inline constexpr int kInstrumentSmallKeyCount = 8;
inline constexpr int kInstrumentSmallKeysNeeded = 6;

struct InstrumentScan {
    InstrumentView view = InstrumentView::Unknown;
    int keysFound = 0;
    int keysExpected = kInstrumentKeyCount;
    int keysNeeded = kInstrumentKeysNeeded;
    double stepRatio = 0.0;
    double centerX = 0.0;
    double topRowY = 0.0;
};

InstrumentScan scanInstrument(const InstrumentFrame &frame);

}  // namespace sky
