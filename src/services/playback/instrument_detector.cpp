#include "services/playback/instrument_detector.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace sky {

namespace {

constexpr int kMinHeight = 200;
constexpr double kMinContrast = 4.0;
constexpr std::array<double, 3> kRowCenters = {0.180, 0.378, 0.576};
constexpr int kColumns = 5;
constexpr double kColumnStep = 0.178;
constexpr double kBoxRadius = 0.044;
constexpr double kRingInner = 0.020;
constexpr double kRingOuter = 0.038;
constexpr double kCornerNear = 0.026;
constexpr double kCornerFar = 0.034;
constexpr float kMaxStrokeSaturation = 80.0F;
constexpr double kMinRingFill = 0.05;
constexpr double kRingOverCorner = 2.5;
constexpr double kRingMargin = 0.02;

struct Pixel {
    float luma = 0.0F;
    float saturation = 0.0F;
};

Pixel pixelAt(const InstrumentFrame &frame, int x, int y) {
    x = std::clamp(x, 0, frame.width - 1);
    y = std::clamp(y, 0, frame.height - 1);
    const std::uint8_t *p = frame.bgra + static_cast<std::ptrdiff_t>(y) * frame.stride + x * 4;
    const float b = p[0];
    const float g = p[1];
    const float r = p[2];
    return {0.299F * r + 0.587F * g + 0.114F * b, std::max({r, g, b}) - std::min({r, g, b})};
}

bool hasContrast(const InstrumentFrame &frame) {
    double sum = 0.0;
    double squares = 0.0;
    int count = 0;
    for (int y = 0; y < frame.height; y += 8) {
        for (int x = 0; x < frame.width; x += 8) {
            const double luma = pixelAt(frame, x, y).luma;
            sum += luma;
            squares += luma * luma;
            ++count;
        }
    }
    const double mean = sum / count;
    return std::sqrt(std::max(0.0, squares / count - mean * mean)) >= kMinContrast;
}

bool keyAt(const InstrumentFrame &frame, double cx, double cy, double scale,
           std::vector<Pixel> &box, std::vector<float> &lumas) {
    const double radius = kBoxRadius * scale;
    const int x0 = static_cast<int>(cx - radius);
    const int x1 = static_cast<int>(cx + radius);
    const int y0 = static_cast<int>(cy - radius);
    const int y1 = static_cast<int>(cy + radius);
    const int columns = x1 - x0 + 1;
    box.clear();
    lumas.clear();
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            const Pixel pixel = pixelAt(frame, x, y);
            box.push_back(pixel);
            lumas.push_back(pixel.luma);
        }
    }
    if (box.empty()) {
        return false;
    }
    const auto middle = lumas.begin() + static_cast<std::ptrdiff_t>(lumas.size() / 2);
    std::nth_element(lumas.begin(), middle, lumas.end());
    const float median = *middle;
    const float threshold = std::max(median * 1.3F + 12.0F, median + 25.0F);

    const double ringInner = kRingInner * scale;
    const double ringOuter = kRingOuter * scale;
    const double cornerNear = kCornerNear * scale;
    const double cornerFar = kCornerFar * scale;
    int ringTotal = 0;
    int ringStroke = 0;
    int cornerTotal = 0;
    int cornerStroke = 0;
    for (std::size_t i = 0; i < box.size(); ++i) {
        const double dx = std::abs(x0 + static_cast<int>(i) % columns - cx);
        const double dy = std::abs(y0 + static_cast<int>(i) / columns - cy);
        const bool stroke = box[i].luma > threshold && box[i].saturation < kMaxStrokeSaturation;
        const double distance = std::sqrt(dx * dx + dy * dy);
        if (distance >= ringInner && distance <= ringOuter) {
            ++ringTotal;
            ringStroke += stroke ? 1 : 0;
        }
        if (dx >= cornerNear && dx <= cornerFar && dy >= cornerNear && dy <= cornerFar) {
            ++cornerTotal;
            cornerStroke += stroke ? 1 : 0;
        }
    }
    if (ringTotal == 0) {
        return false;
    }
    const double ringFill = static_cast<double>(ringStroke) / ringTotal;
    const double cornerFill =
        cornerTotal == 0 ? 0.0 : static_cast<double>(cornerStroke) / cornerTotal;
    return ringFill >= kMinRingFill && ringFill >= kRingOverCorner * cornerFill + kRingMargin;
}

int keysAtScale(const InstrumentFrame &frame, double scale, std::vector<Pixel> &box,
                std::vector<float> &lumas) {
    int found = 0;
    for (const double row : kRowCenters) {
        const double cy = frame.height / 2.0 + (row - 0.5) * scale;
        for (int column = 0; column < kColumns; ++column) {
            const double cx = frame.width / 2.0 + (column - kColumns / 2) * kColumnStep * scale;
            found += keyAt(frame, cx, cy, scale, box, lumas) ? 1 : 0;
        }
    }
    return found;
}

}  // namespace

InstrumentScan scanInstrument(const InstrumentFrame &frame) {
    if (!frame.bgra || frame.width < kMinHeight || frame.height < kMinHeight ||
        frame.stride < frame.width * 4 || !hasContrast(frame)) {
        return {};
    }
    std::vector<Pixel> box;
    std::vector<float> lumas;
    const double byHeight = frame.height;
    const double byWidth = frame.width * 9.0 / 16.0;
    int found = keysAtScale(frame, byHeight, box, lumas);
    if (byWidth < byHeight - 1.0) {
        found = std::max(found, keysAtScale(frame, byWidth, box, lumas));
    }
    return {found >= kInstrumentKeysNeeded ? InstrumentView::Shown : InstrumentView::Hidden, found};
}

}  // namespace sky
