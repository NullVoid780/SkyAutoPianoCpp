#include "services/playback/instrument_detector.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace sky {

namespace {

constexpr int kMinFrameDim = 200;
constexpr int kWorkMaxHeight = 360;
constexpr double kMinContrast = 4.0;
constexpr int kRadiusSteps = 10;
constexpr int kRingSamples = 24;
constexpr double kPi = 3.14159265358979323846;

struct LayoutSpec {
    int rows = 0;
    int cols = 0;
    int needed = 0;
};

constexpr std::array<LayoutSpec, 2> kLayouts = {{
    {3, 5, kInstrumentKeysNeeded},
    {2, 4, kInstrumentSmallKeysNeeded},
}};

struct GrayImage {
    int width = 0;
    int height = 0;
    std::vector<float> pixels;
};

struct IntegralDouble {
    int width = 0;
    int height = 0;
    int stride = 0;
    std::vector<double> data;

    double sum(int x0, int y0, int x1, int y1) const {
        x0 = std::clamp(x0, 0, width);
        y0 = std::clamp(y0, 0, height);
        x1 = std::clamp(x1, 0, width);
        y1 = std::clamp(y1, 0, height);
        if (x1 <= x0 || y1 <= y0) {
            return 0.0;
        }
        return data[static_cast<std::size_t>(y1) * stride + x1] -
               data[static_cast<std::size_t>(y0) * stride + x1] -
               data[static_cast<std::size_t>(y1) * stride + x0] +
               data[static_cast<std::size_t>(y0) * stride + x0];
    }
};

struct IntegralInt {
    int width = 0;
    int height = 0;
    int stride = 0;
    std::vector<int> data;

    int sum(int x0, int y0, int x1, int y1) const {
        x0 = std::clamp(x0, 0, width);
        y0 = std::clamp(y0, 0, height);
        x1 = std::clamp(x1, 0, width);
        y1 = std::clamp(y1, 0, height);
        if (x1 <= x0 || y1 <= y0) {
            return 0;
        }
        return data[static_cast<std::size_t>(y1) * stride + x1] -
               data[static_cast<std::size_t>(y0) * stride + x1] -
               data[static_cast<std::size_t>(y1) * stride + x0] +
               data[static_cast<std::size_t>(y0) * stride + x0];
    }
};

struct SampleOffsets {
    std::array<int, kRingSamples> cx{};
    std::array<int, kRingSamples> cy{};
    std::array<int, kRingSamples> dx{};
    std::array<int, kRingSamples> dy{};
    std::array<int, kRingSamples> mx{};
    std::array<int, kRingSamples> my{};
    std::array<int, kRingSamples> ox{};
    std::array<int, kRingSamples> oy{};
    std::array<int, 4> kx{};
    std::array<int, 4> ky{};
    int margin = 0;
};

struct KeyDetection {
    float x = 0.0F;
    float y = 0.0F;
    float r = 0.0F;
    float score = 0.0F;
};

struct GridMatch {
    int found = 0;
    int expected = kInstrumentKeyCount;
    int needed = kInstrumentKeysNeeded;
    double stepX = 0.0;
    double stepY = 0.0;
    double centerX = 0.0;
    double topRowY = 0.0;
};

float lumaAt(const InstrumentFrame &frame, int x, int y) {
    x = std::clamp(x, 0, frame.width - 1);
    y = std::clamp(y, 0, frame.height - 1);
    const std::uint8_t *p = frame.bgra + static_cast<std::ptrdiff_t>(y) * frame.stride +
                            static_cast<std::ptrdiff_t>(x) * 4;
    return 0.299F * static_cast<float>(p[2]) + 0.587F * static_cast<float>(p[1]) +
           0.114F * static_cast<float>(p[0]);
}

bool hasContrast(const GrayImage &img) {
    double sum = 0.0;
    double squares = 0.0;
    int count = 0;
    for (int y = 0; y < img.height; y += 4) {
        for (int x = 0; x < img.width; x += 4) {
            const double v = img.pixels[static_cast<std::size_t>(y) * img.width + x];
            sum += v;
            squares += v * v;
            ++count;
        }
    }
    if (count == 0) {
        return false;
    }
    const double mean = sum / count;
    return std::sqrt(std::max(0.0, squares / count - mean * mean)) >= kMinContrast;
}

GrayImage buildGray(const InstrumentFrame &frame, int maxHeight) {
    GrayImage out;
    if (frame.height <= maxHeight) {
        out.width = frame.width;
        out.height = frame.height;
        out.pixels.resize(static_cast<std::size_t>(out.width) * out.height);
        for (int y = 0; y < out.height; ++y) {
            const std::uint8_t *row = frame.bgra + static_cast<std::ptrdiff_t>(y) * frame.stride;
            float *dst = out.pixels.data() + static_cast<std::ptrdiff_t>(y) * out.width;
            for (int x = 0; x < out.width; ++x) {
                const std::uint8_t *p = row + x * 4;
                dst[x] = 0.299F * static_cast<float>(p[2]) + 0.587F * static_cast<float>(p[1]) +
                         0.114F * static_cast<float>(p[0]);
            }
        }
        return out;
    }
    out.height = maxHeight;
    out.width = std::max(1, static_cast<int>(std::lround(static_cast<double>(frame.width) *
                                                         out.height / frame.height)));
    out.pixels.resize(static_cast<std::size_t>(out.width) * out.height);
    const double sx = static_cast<double>(frame.width) / out.width;
    const double sy = static_cast<double>(frame.height) / out.height;
    for (int y = 0; y < out.height; ++y) {
        const double fy = (y + 0.5) * sy - 0.5;
        const int y0 = std::clamp(static_cast<int>(std::floor(fy)), 0, frame.height - 1);
        const int y1 = std::min(y0 + 1, frame.height - 1);
        const float wy = static_cast<float>(std::clamp(fy - y0, 0.0, 1.0));
        float *dst = out.pixels.data() + static_cast<std::ptrdiff_t>(y) * out.width;
        for (int x = 0; x < out.width; ++x) {
            const double fx = (x + 0.5) * sx - 0.5;
            const int x0 = std::clamp(static_cast<int>(std::floor(fx)), 0, frame.width - 1);
            const int x1 = std::min(x0 + 1, frame.width - 1);
            const float wx = static_cast<float>(std::clamp(fx - x0, 0.0, 1.0));
            const float top = lumaAt(frame, x0, y0) * (1.0F - wx) + lumaAt(frame, x1, y0) * wx;
            const float bot = lumaAt(frame, x0, y1) * (1.0F - wx) + lumaAt(frame, x1, y1) * wx;
            dst[x] = top * (1.0F - wy) + bot * wy;
        }
    }
    return out;
}

IntegralDouble buildIntegral(const GrayImage &img) {
    IntegralDouble ii;
    ii.width = img.width;
    ii.height = img.height;
    ii.stride = img.width + 1;
    ii.data.assign(static_cast<std::size_t>(ii.height + 1) * ii.stride, 0.0);
    for (int y = 0; y < img.height; ++y) {
        double rowSum = 0.0;
        const float *src = img.pixels.data() + static_cast<std::ptrdiff_t>(y) * img.width;
        const double *prev = ii.data.data() + static_cast<std::ptrdiff_t>(y) * ii.stride;
        double *curr = ii.data.data() + static_cast<std::ptrdiff_t>(y + 1) * ii.stride;
        for (int x = 0; x < img.width; ++x) {
            rowSum += static_cast<double>(src[x]);
            curr[x + 1] = prev[x + 1] + rowSum;
        }
    }
    return ii;
}

SampleOffsets makeOffsets(double r) {
    SampleOffsets o;
    const double d = 1.41421356 * r;
    int maxOff = 0;
    for (int i = 0; i < kRingSamples; ++i) {
        const double theta = (2.0 * kPi * i) / kRingSamples;
        const double ct = std::cos(theta);
        const double st = std::sin(theta);
        const double l1 = std::abs(ct) + std::abs(st);
        o.cx[i] = static_cast<int>(std::lround(r * ct));
        o.cy[i] = static_cast<int>(std::lround(r * st));
        o.dx[i] = static_cast<int>(std::lround((ct / l1) * d));
        o.dy[i] = static_cast<int>(std::lround((st / l1) * d));
        o.mx[i] = static_cast<int>(std::lround(0.65 * r * ct));
        o.my[i] = static_cast<int>(std::lround(0.65 * r * st));
        o.ox[i] = static_cast<int>(std::lround(1.58 * r * ct));
        o.oy[i] = static_cast<int>(std::lround(1.58 * r * st));
        maxOff = std::max({maxOff, std::abs(o.ox[i]), std::abs(o.oy[i]), std::abs(o.dx[i]),
                           std::abs(o.dy[i])});
    }
    const int k = static_cast<int>(std::lround(1.02 * r));
    o.kx = {-k, k, -k, k};
    o.ky = {-k, -k, k, k};
    maxOff = std::max(maxOff, k);
    o.margin = maxOff + 2;
    return o;
}

float scoreKeyIcon(const GrayImage &img, const std::vector<std::uint8_t> &stroke,
                   const std::vector<std::uint8_t> &dilated, int w, int h, int x, int y,
                   const SampleOffsets &o) {
    if (x - o.margin < 0 || y - o.margin < 0 || x + o.margin >= w || y + o.margin >= h) {
        return -1.0F;
    }

    int moatHits = 0;
    float moatLuma = 0.0F;
    for (int i = 0; i < kRingSamples; ++i) {
        const auto idx = static_cast<std::size_t>(y + o.my[i]) * w + (x + o.mx[i]);
        moatHits += stroke[idx];
        moatLuma += img.pixels[idx];
    }
    const float moatFill = static_cast<float>(moatHits) / kRingSamples;
    if (moatFill > 0.17F) {
        return -1.0F;
    }

    std::array<int, 4> cQuad{};
    std::array<int, 4> dQuad{};
    int cTotal = 0;
    int dTotal = 0;
    for (int i = 0; i < kRingSamples; ++i) {
        const int q = i / (kRingSamples / 4);
        const int ch = dilated[static_cast<std::size_t>(y + o.cy[i]) * w + (x + o.cx[i])];
        const int dh = dilated[static_cast<std::size_t>(y + o.dy[i]) * w + (x + o.dx[i])];
        cTotal += ch;
        dTotal += dh;
        cQuad[q] += ch;
        dQuad[q] += dh;
    }

    const int qMinC = std::min({cQuad[0], cQuad[1], cQuad[2], cQuad[3]});
    const int qMinD = std::min({dQuad[0], dQuad[1], dQuad[2], dQuad[3]});
    const float cFill = static_cast<float>(cTotal) / kRingSamples;
    const float dFill = static_cast<float>(dTotal) / kRingSamples;
    const bool circleOk = cFill >= 0.70F && qMinC >= 3;
    const bool diamOk = dFill >= 0.70F && qMinD >= 3;
    if (!circleOk && !diamOk) {
        return -1.0F;
    }

    const float bestFill = std::max(circleOk ? cFill : 0.0F, diamOk ? dFill : 0.0F);
    if (bestFill < moatFill + 0.45F) {
        return -1.0F;
    }

    int cornerHits = 0;
    for (int i = 0; i < 4; ++i) {
        cornerHits += stroke[static_cast<std::size_t>(y + o.ky[i]) * w + (x + o.kx[i])];
    }
    if (cornerHits > 2) {
        return -1.0F;
    }

    int outerHits = 0;
    float outerLuma = 0.0F;
    for (int i = 0; i < kRingSamples; ++i) {
        const auto idx = static_cast<std::size_t>(y + o.oy[i]) * w + (x + o.ox[i]);
        outerHits += stroke[idx];
        outerLuma += img.pixels[idx];
    }
    const float outerFill = static_cast<float>(outerHits) / kRingSamples;
    if (outerFill > 0.34F) {
        return -1.0F;
    }


    const float meanMoat = moatLuma / kRingSamples;
    const float meanOuter = outerLuma / kRingSamples;
    if (meanMoat - meanOuter > 30.0F) {
        return -1.0F;
    }

    return bestFill - moatFill - 0.35F * outerFill - 0.05F * static_cast<float>(cornerHits);
}


GridMatch matchBestGrid(const std::vector<KeyDetection> &keys, int workW, int workH) {
    GridMatch best{};
    const int n = static_cast<int>(keys.size());
    if (n < kInstrumentSmallKeysNeeded) {
        return best;
    }

    std::vector<int> indices;
    indices.reserve(n);
    std::vector<float> stepXs;
    std::vector<float> stepYs;
    std::vector<std::uint8_t> used;

    for (int seed = 0; seed < n; ++seed) {
        const float rRef = keys[seed].r;
        indices.clear();
        for (int i = 0; i < n; ++i) {
            const float ratio = keys[i].r / rRef;
            if (ratio >= 0.72F && ratio <= 1.38F) {
                indices.push_back(i);
            }
        }
        const int m = static_cast<int>(indices.size());
        if (m < kInstrumentSmallKeysNeeded) {
            continue;
        }

        const float tol = std::max(5.0F, 0.72F * rRef);
        const float minStep = 2.1F * rRef;
        const float maxStep = std::min(0.28F * static_cast<float>(workH), 10.5F * rRef);

        stepXs.clear();
        stepYs.clear();
        for (int a = 0; a < m; ++a) {
            const KeyDetection &ka = keys[indices[a]];
            for (int b = a + 1; b < m; ++b) {
                const KeyDetection &kb = keys[indices[b]];
                const float dx = std::abs(ka.x - kb.x);
                const float dy = std::abs(ka.y - kb.y);
                if (dy <= tol && dx >= minStep && dx <= maxStep) {
                    stepXs.push_back(dx);
                }
                if (dx <= tol && dy >= minStep && dy <= maxStep) {
                    stepYs.push_back(dy);
                }
            }
        }
        if (stepXs.empty() || stepYs.empty()) {
            continue;
        }

        const auto extractSteps = [&](std::vector<float> &raw) {
            std::sort(raw.begin(), raw.end());
            std::vector<std::pair<int, float>> peaks;
            std::size_t i = 0;
            while (i < raw.size()) {
                std::size_t j = i + 1;
                double sum = raw[i];
                while (j < raw.size() && raw[j] - raw[i] <= tol) {
                    sum += raw[j];
                    ++j;
                }
                const int count = static_cast<int>(j - i);
                if (count >= 2) {
                    peaks.emplace_back(count, static_cast<float>(sum / count));
                }
                i = j;
            }
            std::sort(peaks.begin(), peaks.end(),
                      [](const auto &a, const auto &b) { return a.first > b.first; });
            if (peaks.size() > 4) {
                peaks.resize(4);
            }
            return peaks;
        };

        const auto candX = extractSteps(stepXs);
        const auto candY = extractSteps(stepYs);
        if (candX.empty() || candY.empty()) {
            continue;
        }

        used.assign(static_cast<std::size_t>(m), 0);
        for (const auto &[cxCount, stepX] : candX) {
            (void)cxCount;
            for (const auto &[cyCount, stepY] : candY) {
                (void)cyCount;
                const float aspect = stepX / stepY;
                if (aspect < 0.78F || aspect > 1.32F) {
                    continue;
                }
                for (const LayoutSpec &layout : kLayouts) {
                    const int expected = layout.rows * layout.cols;
                    for (int ai = 0; ai < m; ++ai) {
                        const KeyDetection &anchor = keys[indices[ai]];
                        for (int ar = 0; ar < layout.rows; ++ar) {
                            const double topY = anchor.y - ar * stepY;
                            if (topY < 0.0 ||
                                topY + (layout.rows - 1) * stepY >= workH) {
                                continue;
                            }
                            for (int ac = 0; ac < layout.cols; ++ac) {
                                const double centerX =
                                    anchor.x - (ac - (layout.cols - 1) * 0.5) * stepX;
                                if (centerX - (layout.cols - 1) * 0.5 * stepX < 0.0 ||
                                    centerX + (layout.cols - 1) * 0.5 * stepX >= workW) {
                                    continue;
                                }

                                int matched = 0;
                                double sumDx = 0.0;
                                double sumDy = 0.0;
                                int occupiedRows = 0;
                                int occupiedCols = 0;
                                std::fill(used.begin(), used.end(), 0);
                                for (int r = 0; r < layout.rows; ++r) {
                                    const double gy = topY + r * stepY;
                                    for (int c = 0; c < layout.cols; ++c) {
                                        const double gx =
                                            centerX + (c - (layout.cols - 1) * 0.5) * stepX;
                                        int bestIdx = -1;
                                        float bestD2 = tol * tol;
                                        for (int k = 0; k < m; ++k) {
                                            if (used[k]) {
                                                continue;
                                            }
                                            const KeyDetection &kd = keys[indices[k]];
                                            const float ex = static_cast<float>(kd.x - gx);
                                            const float ey = static_cast<float>(kd.y - gy);
                                            const float d2 = ex * ex + ey * ey;
                                            if (d2 <= bestD2) {
                                                bestD2 = d2;
                                                bestIdx = k;
                                            }
                                        }
                                        if (bestIdx >= 0) {
                                            used[bestIdx] = 1;
                                            ++matched;
                                            occupiedRows |= (1 << r);
                                            occupiedCols |= (1 << c);
                                            sumDx += keys[indices[bestIdx]].x - gx;
                                            sumDy += keys[indices[bestIdx]].y - gy;
                                        }
                                    }
                                }

                                int rowSpan = 0;
                                for (int r = 0; r < layout.rows; ++r) {
                                    rowSpan += (occupiedRows >> r) & 1;
                                }
                                int colSpan = 0;
                                for (int c = 0; c < layout.cols; ++c) {
                                    colSpan += (occupiedCols >> c) & 1;
                                }
                                if (rowSpan < 2 || colSpan < 3) {
                                    continue;
                                }

                                const bool curPass = matched >= layout.needed;
                                const bool bestPass = best.found >= best.needed;
                                const bool better =
                                    (curPass && !bestPass) ||
                                    (curPass == bestPass &&
                                     (matched > best.found ||
                                      (matched == best.found && expected > best.expected)));
                                if (better) {
                                    best.found = matched;
                                    best.expected = expected;
                                    best.needed = layout.needed;
                                    best.stepX = stepX;
                                    best.stepY = stepY;
                                    best.centerX = centerX + sumDx / std::max(1, matched);
                                    best.topRowY = topY + sumDy / std::max(1, matched);
                                }
                            }
                        }
                    }
                }
            }
        }
        if (best.found >= best.expected - 1 && best.expected == kInstrumentKeyCount) {
            break;
        }
    }
    return best;
}

}  // namespace

InstrumentScan scanInstrument(const InstrumentFrame &frame) {
    if (!frame.bgra || frame.width < kMinFrameDim || frame.height < kMinFrameDim ||
        frame.stride < frame.width * 4) {
        return {};
    }
    const GrayImage work = buildGray(frame, kWorkMaxHeight);
    if (!hasContrast(work)) {
        return {};
    }

    const int w = work.width;
    const int h = work.height;
    const std::size_t pixelsCount = static_cast<std::size_t>(w) * h;


    const IntegralDouble lumaIi = buildIntegral(work);
    const int br = std::max(3, static_cast<int>(std::lround(0.012 * h)));
    std::vector<std::uint8_t> stroke(pixelsCount, 0);
    for (int y = 0; y < h; ++y) {
        const int y0 = std::max(0, y - br);
        const int y1 = std::min(h, y + br + 1);
        const float *src = work.pixels.data() + static_cast<std::ptrdiff_t>(y) * w;
        std::uint8_t *dst = stroke.data() + static_cast<std::ptrdiff_t>(y) * w;
        for (int x = 0; x < w; ++x) {
            const int x0 = std::max(0, x - br);
            const int x1 = std::min(w, x + br + 1);
            const double area = static_cast<double>((x1 - x0) * (y1 - y0));
            const float mean = static_cast<float>(lumaIi.sum(x0, y0, x1, y1) / area);
            const float thr = std::clamp(mean * 0.08F + 6.0F, 7.0F, 14.0F);
            dst[x] = (src[x] - mean > thr) ? 1 : 0;
        }
    }

    std::vector<std::uint8_t> dilated = stroke;
    for (int y = 0; y < h; ++y) {
        const int y0 = std::max(0, y - 1);
        const int y1 = std::min(h - 1, y + 1);
        std::uint8_t *dst = dilated.data() + static_cast<std::ptrdiff_t>(y) * w;
        for (int x = 0; x < w; ++x) {
            if (dst[x]) {
                continue;
            }
            const int x0 = std::max(0, x - 1);
            const int x1 = std::min(w - 1, x + 1);
            for (int ny = y0; ny <= y1; ++ny) {
                const std::uint8_t *srow = stroke.data() + static_cast<std::ptrdiff_t>(ny) * w;
                if (srow[x0] || srow[x] || srow[x1]) {
                    dst[x] = 1;
                    break;
                }
            }
        }
    }

    IntegralInt strokeIi;
    strokeIi.width = w;
    strokeIi.height = h;
    strokeIi.stride = w + 1;
    strokeIi.data.assign(static_cast<std::size_t>(h + 1) * strokeIi.stride, 0);
    for (int y = 0; y < h; ++y) {
        int rowSum = 0;
        const std::uint8_t *src = stroke.data() + static_cast<std::ptrdiff_t>(y) * w;
        const int *prev = strokeIi.data.data() + static_cast<std::ptrdiff_t>(y) * strokeIi.stride;
        int *curr = strokeIi.data.data() + static_cast<std::ptrdiff_t>(y + 1) * strokeIi.stride;
        for (int x = 0; x < w; ++x) {
            rowSum += src[x];
            curr[x + 1] = prev[x + 1] + rowSum;
        }
    }

    const double rMin = std::max(6.0, 0.019 * h);
    const double rMax = std::min(0.055 * h, 0.048 * w);
    std::vector<KeyDetection> rawKeys;
    if (rMax > rMin) {
        const double ratio = std::pow(rMax / rMin, 1.0 / (kRadiusSteps - 1));
        for (int ri = 0; ri < kRadiusSteps; ++ri) {
            const double r = rMin * std::pow(ratio, ri);
            const SampleOffsets offsets = makeOffsets(r);
            const int aIn = std::max(2, static_cast<int>(std::lround(0.82 * r)));
            const int aOut = static_cast<int>(std::lround(1.52 * r));
            const int aW = std::max(2, static_cast<int>(std::lround(0.45 * r)));
            const int stridePx = std::max(2, static_cast<int>(std::lround(0.18 * r)));
            const int yMin = offsets.margin;
            const int yMax = std::min(h - offsets.margin, static_cast<int>(0.86 * h));
            const int xMin = offsets.margin;
            const int xMax = w - offsets.margin;
            if (yMax <= yMin || xMax <= xMin) {
                continue;
            }
            for (int y = yMin; y < yMax; y += stridePx) {
                for (int x = xMin; x < xMax; x += stridePx) {
                    if (strokeIi.sum(x - aW, y - aOut, x + aW + 1, y - aIn + 1) < 2) {
                        continue;
                    }
                    if (strokeIi.sum(x - aW, y + aIn, x + aW + 1, y + aOut + 1) < 2) {
                        continue;
                    }
                    if (strokeIi.sum(x - aOut, y - aW, x - aIn + 1, y + aW + 1) < 2) {
                        continue;
                    }
                    if (strokeIi.sum(x + aIn, y - aW, x + aOut + 1, y + aW + 1) < 2) {
                        continue;
                    }
                    const float sc = scoreKeyIcon(work, stroke, dilated, w, h, x, y, offsets);
                    if (sc > 0.0F) {
                        rawKeys.push_back(
                            {static_cast<float>(x), static_cast<float>(y), static_cast<float>(r), sc});
                    }
                }
            }
        }
    }

    std::sort(rawKeys.begin(), rawKeys.end(),
              [](const KeyDetection &a, const KeyDetection &b) { return a.score > b.score; });
    std::vector<KeyDetection> kept;
    kept.reserve(64);
    for (const KeyDetection &cand : rawKeys) {
        bool overlaps = false;
        for (const KeyDetection &e : kept) {
            const float minDist = 1.8F * std::max(cand.r, e.r);
            const float dx = cand.x - e.x;
            const float dy = cand.y - e.y;
            if (dx * dx + dy * dy <= minDist * minDist) {
                overlaps = true;
                break;
            }
        }
        if (!overlaps) {
            kept.push_back(cand);
        }
    }

    const GridMatch best = matchBestGrid(kept, w, h);

    InstrumentScan result;
    result.keysFound = best.found;
    result.keysExpected = best.expected;
    result.keysNeeded = best.needed;
    result.view = best.found >= best.needed ? InstrumentView::Shown : InstrumentView::Hidden;
    if (best.found > 0) {
        result.stepRatio = best.stepX / static_cast<double>(h);
        result.centerX = best.centerX / static_cast<double>(w);
        result.topRowY = best.topRowY / static_cast<double>(h);
    }
    return result;
}

}  // namespace sky
