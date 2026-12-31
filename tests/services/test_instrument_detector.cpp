#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "services/playback/instrument_detector.hpp"

namespace {

enum class Glyph { Circle, Diamond, Both, Squished };

struct Canvas {
    int width;
    int height;
    std::vector<std::uint8_t> pixels;

    Canvas(int w, int h, double brightness, double rTint = 1.0, double gTint = 1.0,
           double bTint = 1.0)
        : width(w), height(h), pixels(static_cast<std::size_t>(w) * h * 4) {
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const double wave = 0.5 + 0.5 * std::sin(x * 0.07) * std::cos(y * 0.05);
                set(x, y, brightness * rTint * (0.35 + 0.15 * wave),
                    brightness * gTint * (0.55 + 0.2 * wave),
                    brightness * bTint * (0.85 + 0.15 * wave));
            }
        }
    }

    void set(int x, int y, double r, double g, double b) {
        if (x < 0 || y < 0 || x >= width || y >= height) {
            return;
        }
        std::uint8_t *p = &pixels[(static_cast<std::size_t>(y) * width + x) * 4];
        p[0] = static_cast<std::uint8_t>(std::clamp(b * 255.0, 0.0, 255.0));
        p[1] = static_cast<std::uint8_t>(std::clamp(g * 255.0, 0.0, 255.0));
        p[2] = static_cast<std::uint8_t>(std::clamp(r * 255.0, 0.0, 255.0));
        p[3] = 255;
    }

    void darken(int x, int y, double factor = 0.35) {
        if (x < 0 || y < 0 || x >= width || y >= height) {
            return;
        }
        std::uint8_t *p = &pixels[(static_cast<std::size_t>(y) * width + x) * 4];
        for (int c = 0; c < 3; ++c) {
            p[c] = static_cast<std::uint8_t>(std::clamp(p[c] * factor + 10.0, 0.0, 255.0));
        }
    }

    void drawSolidTile(double cx, double cy, double half, double r, double g, double b) {
        for (int y = static_cast<int>(cy - half); y <= static_cast<int>(cy + half); ++y) {
            for (int x = static_cast<int>(cx - half); x <= static_cast<int>(cx + half); ++x) {
                set(x, y, r, g, b);
            }
        }
    }

    void drawGlow(double cx, double cy, double radius, double intensity) {
        for (int y = static_cast<int>(cy - radius); y <= static_cast<int>(cy + radius); ++y) {
            for (int x = static_cast<int>(cx - radius); x <= static_cast<int>(cx + radius); ++x) {
                const double d = std::hypot(x - cx, y - cy) / radius;
                if (d < 1.0 && x >= 0 && y >= 0 && x < width && y < height) {
                    const double boost = intensity * (1.0 - d * d);
                    std::uint8_t *p = &pixels[(static_cast<std::size_t>(y) * width + x) * 4];
                    p[0] = static_cast<std::uint8_t>(std::min(255.0, p[0] + boost * 255.0));
                    p[1] = static_cast<std::uint8_t>(std::min(255.0, p[1] + boost * 255.0));
                    p[2] = static_cast<std::uint8_t>(std::min(255.0, p[2] + boost * 255.0));
                }
            }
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
                    darken(x, y, 0.45);
                }
            }
        }
    }

    void drawSkyKey(double cx, double cy, double step, Glyph glyph, double strokeR = 0.97,
                    double strokeG = 0.92, double strokeB = 0.90, double iconScale = 1.0,
                    bool withCenterLetter = false) {
        const double half = 0.41 * step;
        const double ringR = 0.245 * step * iconScale;
        const double diamR = 0.335 * step * iconScale;
        const double stroke = std::max(1.2, 0.018 * step * iconScale);
        for (int y = static_cast<int>(cy - half); y <= static_cast<int>(cy + half); ++y) {
            for (int x = static_cast<int>(cx - half); x <= static_cast<int>(cx + half); ++x) {
                const double dx = x - cx;
                const double dy = y - cy;
                const double eu = std::hypot(dx, dy);
                const double l1 = std::abs(dx) + std::abs(dy);
                bool onStroke = false;
                if (glyph == Glyph::Circle || glyph == Glyph::Both) {
                    onStroke = onStroke || std::abs(eu - ringR) <= stroke;
                }
                if (glyph == Glyph::Diamond || glyph == Glyph::Both) {
                    onStroke = onStroke || std::abs(l1 - diamR) <= stroke;
                }
                if (glyph == Glyph::Squished) {
                    const double el = std::hypot(dx * 3.5, dy);
                    onStroke = std::abs(el - ringR) <= stroke;
                }
                if (withCenterLetter && eu <= 0.36 * ringR) {
                    // Simulate a bright keyboard legend ('Y', 'H', 'K', etc.) centered in the key.
                    onStroke = onStroke || (std::abs(dx) <= 0.10 * ringR) ||
                               (std::abs(dy) <= 0.10 * ringR && dy < 0.0);
                }
                if (onStroke) {
                    set(x, y, strokeR, strokeG, strokeB);
                } else {
                    darken(x, y, 0.25);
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

    void drawSquareInstrument(int rows, int cols, double step, double centerX, double topRowY,
                              bool mixedGlyphs = true, int keys = -1, bool squishLast = false,
                              double strokeR = 0.97, double strokeG = 0.92, double strokeB = 0.90) {
        const int limit = keys < 0 ? rows * cols : keys;
        int drawn = 0;
        for (int r = 0; r < rows; ++r) {
            for (int c = 0; c < cols && drawn < limit; ++c, ++drawn) {
                Glyph glyph = Glyph::Circle;
                if (mixedGlyphs) {
                    const int slot = (r * cols + c) % 7;
                    if (slot == 0) {
                        glyph = Glyph::Both;
                    } else if (slot % 2 == 1) {
                        glyph = Glyph::Diamond;
                    }
                }
                if (squishLast && drawn == limit - 1) {
                    glyph = Glyph::Squished;
                }
                drawSkyKey(centerX + (c - (cols - 1) * 0.5) * step, topRowY + r * step, step, glyph,
                           strokeR, strokeG, strokeB);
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

TEST_CASE("the compact square 3x5 layout with circles and diamonds is found", "[instrument]") {
    Canvas canvas(960, 540, 0.35);
    canvas.drawSquareInstrument(3, 5, 540 * 0.144, 480.0, 540 * 0.161, true, 15, true);
    const sky::InstrumentScan scan = canvas.scan();
    CHECK(scan.view == sky::InstrumentView::Shown);
    CHECK(scan.keysExpected == sky::kInstrumentKeyCount);
    CHECK(scan.keysFound >= 13);
}

TEST_CASE("the instrument is found across aspect ratios and window sizes", "[instrument]") {
    struct Case {
        int w;
        int h;
        double stepRatio;
        double topRatio;
        double xOffsetRatio;
    };
    const std::vector<Case> cases = {
        {1046, 540, 0.144, 0.161, 0.0},   // 1920x991 maximized windowed mode
        {1260, 540, 0.145, 0.17, 0.0},    // ~21:9 ultrawide
        {864, 540, 0.142, 0.18, 0.0},     // 16:10
        {720, 540, 0.135, 0.22, 0.0},     // 4:3
        {960, 540, 0.115, 0.20, 0.05},    // smaller shifted grid
        {960, 540, 0.195, 0.14, -0.04},   // larger shifted grid
    };
    for (const Case &c : cases) {
        CAPTURE(c.w, c.h, c.stepRatio, c.topRatio, c.xOffsetRatio);
        Canvas canvas(c.w, c.h, 0.45);
        canvas.drawSquareInstrument(3, 5, c.h * c.stepRatio, c.w * (0.5 + c.xOffsetRatio),
                                    c.h * c.topRatio);
        const sky::InstrumentScan scan = canvas.scan();
        CHECK(scan.view == sky::InstrumentView::Shown);
        CHECK(scan.keysFound >= sky::kInstrumentKeysNeeded);
    }
}

TEST_CASE("the PC 3x5 layout with small icons and center key letters is found", "[instrument]") {
    Canvas canvas(1028, 540, 0.45);
    const double stepX = 540 * 0.190;
    const double stepY = 540 * 0.198;
    const double centerX = 514.0;
    const double topRowY = 540 * 0.170;
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 5; ++c) {
            const int slot = (r * 5 + c) % 7;
            const Glyph glyph = slot == 0 ? Glyph::Both : (slot % 2 == 1 ? Glyph::Diamond : Glyph::Circle);
            canvas.drawSkyKey(centerX + (c - 2) * stepX, topRowY + r * stepY, stepY, glyph, 0.97,
                              0.92, 0.90, 0.54, true);
        }
    }
    const sky::InstrumentScan scan = canvas.scan();
    CHECK(scan.view == sky::InstrumentView::Shown);
    CHECK(scan.keysExpected == sky::kInstrumentKeyCount);
    CHECK(scan.keysFound == sky::kInstrumentKeyCount);
}

TEST_CASE("the instrument is found under Night Light warm tint and bright snow", "[instrument]") {
    Canvas nightLight(960, 540, 0.45, 1.0, 0.72, 0.45);
    nightLight.drawSquareInstrument(3, 5, 540 * 0.144, 480.0, 540 * 0.161, true, 15, false, 1.0,
                                    0.72, 0.45);
    CHECK(nightLight.scan().view == sky::InstrumentView::Shown);

    Canvas brightSnow(960, 540, 1.0, 1.0, 1.0, 1.0);
    // Lift entire frame into very bright [190..255] tones.
    for (std::size_t i = 0; i < brightSnow.pixels.size(); i += 4) {
        for (int c = 0; c < 3; ++c) {
            brightSnow.pixels[i + c] =
                static_cast<std::uint8_t>(190 + brightSnow.pixels[i + c] * 35 / 255);
        }
    }
    brightSnow.drawSquareInstrument(3, 5, 540 * 0.144, 480.0, 540 * 0.161, true, 15, false, 1.0,
                                    1.0, 1.0);
    CHECK(brightSnow.scan().view == sky::InstrumentView::Shown);
}

TEST_CASE("an eight-key 2x4 instrument is found", "[instrument]") {
    Canvas canvas(960, 540, 0.4);
    canvas.drawSquareInstrument(2, 4, 540 * 0.155, 480.0, 540 * 0.24);
    const sky::InstrumentScan scan = canvas.scan();
    CHECK(scan.view == sky::InstrumentView::Shown);
    CHECK(scan.keysExpected == sky::kInstrumentSmallKeyCount);
    CHECK(scan.keysFound == sky::kInstrumentSmallKeyCount);
}

TEST_CASE("the instrument is missing when no keys or only scenery are on screen", "[instrument]") {
    for (const double brightness : {0.45, 0.8, 1.0}) {
        Canvas canvas(960, 540, brightness);
        const sky::InstrumentScan scan = canvas.scan();
        CHECK(scan.view == sky::InstrumentView::Hidden);
        CHECK(scan.keysFound < sky::kInstrumentKeysNeeded);
    }

    Canvas glare(960, 540, 0.25);
    glare.drawGlow(480, 320, 110, 0.9);
    glare.drawGlow(200, 150, 45, 0.7);
    glare.drawGlow(740, 180, 60, 0.6);
    CHECK(glare.scan().view == sky::InstrumentView::Hidden);

    Canvas uiBoxes(960, 540, 0.25);
    const double step = 540 * 0.144;
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 5; ++c) {
            uiBoxes.drawSolidTile(480 + (c - 2) * step, 540 * 0.161 + r * step, step * 0.32, 0.92,
                                  0.92, 0.92);
        }
    }
    CHECK(uiBoxes.scan().view == sky::InstrumentView::Hidden);
}

TEST_CASE("a few key-like shapes are not taken for the instrument", "[instrument]") {
    Canvas canvas(960, 540, 0.8);
    canvas.drawInstrument(540, 5);
    CHECK(canvas.scan().view == sky::InstrumentView::Hidden);

    Canvas fewSquare(960, 540, 0.4);
    fewSquare.drawSquareInstrument(3, 5, 540 * 0.144, 480.0, 540 * 0.161, true, 4);
    CHECK(fewSquare.scan().view == sky::InstrumentView::Hidden);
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
