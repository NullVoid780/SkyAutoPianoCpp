#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "services/playback/instrument_detector.hpp"

namespace {

struct Canvas {
    int width;
    int height;
    std::vector<std::uint8_t> pixels;

    Canvas(int w, int h, double brightness)
        : width(w), height(h), pixels(static_cast<std::size_t>(w) * h * 4) {
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const double wave = 0.5 + 0.5 * std::sin(x * 0.07) * std::cos(y * 0.05);
                set(x, y, brightness * (0.35 + 0.15 * wave), brightness * (0.55 + 0.2 * wave),
                    brightness * (0.85 + 0.15 * wave));
            }
        }
    }

    void set(int x, int y, double r, double g, double b) {
        std::uint8_t *p = &pixels[(static_cast<std::size_t>(y) * width + x) * 4];
        p[0] = static_cast<std::uint8_t>(std::clamp(b * 255.0, 0.0, 255.0));
        p[1] = static_cast<std::uint8_t>(std::clamp(g * 255.0, 0.0, 255.0));
        p[2] = static_cast<std::uint8_t>(std::clamp(r * 255.0, 0.0, 255.0));
        p[3] = 255;
    }

    void darken(int x, int y) {
        std::uint8_t *p = &pixels[(static_cast<std::size_t>(y) * width + x) * 4];
        for (int c = 0; c < 3; ++c) {
            p[c] = static_cast<std::uint8_t>(p[c] * 0.45 + 18);
        }
    }

    void drawKey(double cx, double cy, double scale) {
        const double half = 0.044 * scale;
        const double ring = 0.029 * scale;
        const double stroke = 0.003 * scale + 0.5;
        for (int y = static_cast<int>(cy - half); y <= static_cast<int>(cy + half); ++y) {
            for (int x = static_cast<int>(cx - half); x <= static_cast<int>(cx + half); ++x) {
                const double distance = std::hypot(x - cx, y - cy);
                if (std::abs(distance - ring) <= stroke) {
                    set(x, y, 0.97, 0.92, 0.90);
                } else {
                    darken(x, y);
                }
            }
        }
    }

    void drawInstrument(double scale, int keys = 15) {
        const double rows[] = {0.180, 0.378, 0.576};
        int drawn = 0;
        for (const double row : rows) {
            for (int column = 0; column < 5 && drawn < keys; ++column, ++drawn) {
                drawKey(width / 2.0 + (column - 2) * 0.178 * scale,
                        height / 2.0 + (row - 0.5) * scale, scale);
            }
        }
    }

    sky::InstrumentScan scan() const {
        return sky::scanInstrument({width, height, width * 4, pixels.data()});
    }
};

}  // namespace

TEST_CASE("the instrument is found when all fifteen keys are on screen", "[instrument]") {
    for (const double brightness : {0.45, 0.8, 1.0}) {
        Canvas canvas(960, 540, brightness);
        canvas.drawInstrument(540);
        const sky::InstrumentScan scan = canvas.scan();
        CHECK(scan.view == sky::InstrumentView::Shown);
        CHECK(scan.keysFound == sky::kInstrumentKeyCount);
    }
}

TEST_CASE("the instrument is missing when no keys are on screen", "[instrument]") {
    for (const double brightness : {0.45, 0.8, 1.0}) {
        Canvas canvas(960, 540, brightness);
        const sky::InstrumentScan scan = canvas.scan();
        CHECK(scan.view == sky::InstrumentView::Hidden);
        CHECK(scan.keysFound < sky::kInstrumentKeysNeeded);
    }
}

TEST_CASE("a few key-like shapes are not taken for the instrument", "[instrument]") {
    Canvas canvas(960, 540, 0.8);
    canvas.drawInstrument(540, 5);
    CHECK(canvas.scan().view == sky::InstrumentView::Hidden);
}

TEST_CASE("the instrument is found on narrower screens laid out by width", "[instrument]") {
    Canvas canvas(864, 540, 0.8);
    canvas.drawInstrument(864 * 9.0 / 16.0);
    CHECK(canvas.scan().view == sky::InstrumentView::Shown);
}

TEST_CASE("a blank or unusable capture is reported as unknown", "[instrument]") {
    std::vector<std::uint8_t> black(960 * 540 * 4, 0);
    CHECK(sky::scanInstrument({960, 540, 960 * 4, black.data()}).view ==
          sky::InstrumentView::Unknown);
    CHECK(sky::scanInstrument({960, 540, 960 * 4, nullptr}).view == sky::InstrumentView::Unknown);
    CHECK(sky::scanInstrument({100, 60, 100 * 4, black.data()}).view ==
          sky::InstrumentView::Unknown);
}
