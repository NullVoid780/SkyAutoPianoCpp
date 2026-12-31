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
constexpr int kWorkMaxHeight = 300;
constexpr double kMinContrast = 4.0;
constexpr int kMaxCandidatesPerScale = 160;
constexpr int kScaleSteps = 14;
constexpr int kTopVoteBins = 5;

struct LayoutSpec {
    int rows = 0;
    int cols = 0;
    int needed = 0;
};

constexpr std::array<LayoutSpec, 2> kLayouts = {{
    {3, 5, kInstrumentKeysNeeded},
    {2, 4, kInstrumentSmallKeysNeeded},
}};

constexpr std::array<double, 3> kLegacyRowCenters = {0.180, 0.378, 0.576};
constexpr int kLegacyColumns = 5;
constexpr double kLegacyColumnStep = 0.178;

struct GridCandidate {
    int found = 0;
    int expected = kInstrumentKeyCount;
    int needed = kInstrumentKeysNeeded;
    double stepX = 0.0;
    double stepY = 0.0;
    double centerX = 0.0;
    double topRowY = 0.0;
};

struct PointScore {
    int x = 0;
    int y = 0;
    float score = 0.0F;
};

struct GrayImage {
    int width = 0;
    int height = 0;
    std::vector<float> pixels;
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

template <typename T>
struct IntegralImage {
    int width = 0;
    int height = 0;
    int stride = 0;
    std::vector<T> data;

    T sum(int x0, int y0, int x1, int y1) const {
        x0 = std::clamp(x0, 0, width);
        y0 = std::clamp(y0, 0, height);
        x1 = std::clamp(x1, 0, width);
        y1 = std::clamp(y1, 0, height);
        if (x1 <= x0 || y1 <= y0) {
            return T{0};
        }
        return data[static_cast<std::size_t>(y1) * stride + x1] -
               data[static_cast<std::size_t>(y0) * stride + x1] -
               data[static_cast<std::size_t>(y1) * stride + x0] +
               data[static_cast<std::size_t>(y0) * stride + x0];
    }
};

IntegralImage<double> buildIntegral(const GrayImage &img) {
    IntegralImage<double> ii;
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

IntegralImage<int> buildStrokeIntegral(const GrayImage &img, const IntegralImage<double> &lumaIi) {
    const int br = std::max(3, static_cast<int>(std::lround(0.025 * img.height)));
    IntegralImage<int> sii;
    sii.width = img.width;
    sii.height = img.height;
    sii.stride = img.width + 1;
    sii.data.assign(static_cast<std::size_t>(sii.height + 1) * sii.stride, 0);
    for (int y = 0; y < img.height; ++y) {
        const int y0 = std::max(0, y - br);
        const int y1 = std::min(img.height, y + br + 1);
        int rowSum = 0;
        const float *src = img.pixels.data() + static_cast<std::ptrdiff_t>(y) * img.width;
        const int *prev = sii.data.data() + static_cast<std::ptrdiff_t>(y) * sii.stride;
        int *curr = sii.data.data() + static_cast<std::ptrdiff_t>(y + 1) * sii.stride;
        for (int x = 0; x < img.width; ++x) {
            const int x0 = std::max(0, x - br);
            const int x1 = std::min(img.width, x + br + 1);
            const double area = static_cast<double>((x1 - x0) * (y1 - y0));
            const float mean = static_cast<float>(lumaIi.sum(x0, y0, x1, y1) / area);
            const float thr = std::clamp((255.0F - mean) * 0.22F, 8.0F, 26.0F);
            rowSum += (src[x] - mean > thr) ? 1 : 0;
            curr[x + 1] = prev[x + 1] + rowSum;
        }
    }
    return sii;
}

bool verifyKey(const InstrumentFrame &frame, double cx, double cy, double keyScale,
               std::vector<std::uint8_t> &lumas) {
    const int half = static_cast<int>(std::lround(0.37 * keyScale));
    const int icx = static_cast<int>(std::lround(cx));
    const int icy = static_cast<int>(std::lround(cy));
    const int x0 = icx - half;
    const int x1 = icx + half;
    const int y0 = icy - half;
    const int y1 = icy + half;
    if (half < 8 || x0 < 0 || y0 < 0 || x1 >= frame.width || y1 >= frame.height) {
        return false;
    }
    const int cols = x1 - x0 + 1;
    lumas.clear();
    lumas.reserve(static_cast<std::size_t>(cols) * (y1 - y0 + 1));
    std::array<int, 256> hist{};
    for (int y = y0; y <= y1; ++y) {
        const std::uint8_t *row = frame.bgra + static_cast<std::ptrdiff_t>(y) * frame.stride +
                                  static_cast<std::ptrdiff_t>(x0) * 4;
        for (int x = 0; x < cols; ++x) {
            const std::uint8_t *p = row + x * 4;
            const auto lum = static_cast<std::uint8_t>((77U * p[2] + 150U * p[1] + 29U * p[0]) >> 8U);
            lumas.push_back(lum);
            ++hist[lum];
        }
    }
    const std::size_t total = lumas.size();
    const std::size_t midTarget = total / 2;
    const std::size_t p98Target = (total * 98) / 100;
    std::size_t acc = 0;
    int medianInt = 0;
    int p98Int = 0;
    bool gotMedian = false;
    for (int v = 0; v < 256; ++v) {
        acc += static_cast<std::size_t>(hist[v]);
        if (!gotMedian && acc > midTarget) {
            medianInt = v;
            gotMedian = true;
        }
        if (acc > p98Target) {
            p98Int = v;
            break;
        }
    }
    const float median = static_cast<float>(medianInt);
    const float p98 = static_cast<float>(p98Int);

    // Adaptive luminance threshold capped below 255 so bright/snowy scenes still pass.
    // Uses luminance only (no hard saturation gate) so Night Light / warm tints pass.
    const float diffCap = std::clamp(255.0F - median, 12.0F, 65.0F);
    if (p98 - median < std::max(16.0F, 0.30F * diffCap)) {
        return false;
    }
    const int threshold = static_cast<int>(median + 0.42F * diffCap);
    const double invScale = 1.0 / keyScale;

    int innerTotal = 0;
    int innerStroke = 0;
    int cornerTotal = 0;
    int cornerStroke = 0;
    int ringTotal = 0;
    int ringStroke = 0;
    int diamTotal = 0;
    int diamStroke = 0;
    std::array<int, 4> ringQuadTotal{};
    std::array<int, 4> ringQuadStroke{};
    std::array<int, 4> diamQuadTotal{};
    std::array<int, 4> diamQuadStroke{};

    std::size_t idx = 0;
    for (int y = y0; y <= y1; ++y) {
        const double dy = y - cy;
        const double uy = std::abs(dy) * invScale;
        const double uy2 = uy * uy;
        const int qy = dy > 0.0 ? 2 : 0;
        for (int x = x0; x <= x1; ++x, ++idx) {
            const double dx = x - cx;
            const double ux = std::abs(dx) * invScale;
            const double eu2 = ux * ux + uy2;
            const double l1 = ux + uy;
            const int stroke = lumas[idx] > threshold ? 1 : 0;
            const int q = qy + (dx > 0.0 ? 1 : 0);
            const bool hasSide = dx != 0.0 && dy != 0.0;

            if (eu2 < 0.0121) {  // 0.11^2
                ++innerTotal;
                innerStroke += stroke;
            }
            if (ux >= 0.22 && uy >= 0.22 && ux <= 0.35 && uy <= 0.35) {
                ++cornerTotal;
                cornerStroke += stroke;
            }
            if (eu2 >= 0.0196 && eu2 <= 0.0900) {  // 0.14^2 .. 0.30^2
                ++ringTotal;
                ringStroke += stroke;
                if (hasSide) {
                    ++ringQuadTotal[q];
                    ringQuadStroke[q] += stroke;
                }
            }
            if (l1 >= 0.24 && l1 <= 0.37) {
                ++diamTotal;
                diamStroke += stroke;
                if (hasSide) {
                    ++diamQuadTotal[q];
                    diamQuadStroke[q] += stroke;
                }
            }
        }
    }
    if (innerTotal == 0 || ringTotal == 0 || diamTotal == 0) {
        return false;
    }
    const double innerFill = static_cast<double>(innerStroke) / innerTotal;
    const double cornerFill =
        cornerTotal == 0 ? 0.0 : static_cast<double>(cornerStroke) / cornerTotal;
    const double ringFill = static_cast<double>(ringStroke) / ringTotal;
    const double diamFill = static_cast<double>(diamStroke) / diamTotal;
    const bool useRing = ringFill >= diamFill;
    const double bestFill = useRing ? ringFill : diamFill;

    if (bestFill < 0.08 || bestFill > 0.78) {
        return false;
    }
    if (innerFill > 0.10 || bestFill < 3.0 * innerFill + 0.04) {
        return false;
    }
    if (cornerFill > 0.18 || bestFill < 1.8 * cornerFill + 0.04) {
        return false;
    }
    const auto &qTotal = useRing ? ringQuadTotal : diamQuadTotal;
    const auto &qStroke = useRing ? ringQuadStroke : diamQuadStroke;
    for (int q = 0; q < 4; ++q) {
        if (qTotal[q] == 0 || static_cast<double>(qStroke[q]) / qTotal[q] < 0.04) {
            return false;
        }
    }
    return true;
}

int countGridKeys(const InstrumentFrame &frame, const LayoutSpec &layout, double centerX,
                  double topRowY, double stepX, double stepY, double keyScale,
                  std::vector<std::uint8_t> &lumas, int minTarget = 0) {
    int found = 0;
    int remaining = layout.rows * layout.cols;
    for (int r = 0; r < layout.rows; ++r) {
        const double cy = topRowY + r * stepY;
        for (int c = 0; c < layout.cols; ++c) {
            const double cx = centerX + (c - (layout.cols - 1) * 0.5) * stepX;
            found += verifyKey(frame, cx, cy, keyScale, lumas) ? 1 : 0;
            --remaining;
            if (found + remaining < minTarget) {
                return found;
            }
        }
    }
    return found;
}

int considerGrid(const InstrumentFrame &frame, const LayoutSpec &layout, double centerX,
                 double topRowY, double stepX, double stepY, double keyScale, GridCandidate &best,
                 std::vector<std::uint8_t> &lumas, int minTarget = 0) {
    const int found =
        countGridKeys(frame, layout, centerX, topRowY, stepX, stepY, keyScale, lumas, minTarget);
    const bool curPass = found >= layout.needed;
    const bool bestPass = best.found >= best.needed;
    const int curExpected = layout.rows * layout.cols;
    const bool better =
        (curPass && !bestPass) ||
        (curPass == bestPass &&
         (found > best.found || (found == best.found && curExpected > best.expected)));
    if (better) {
        best = {found, curExpected, layout.needed, stepX, stepY, centerX, topRowY};
    }
    return found;
}

void tryLegacyFallback(const InstrumentFrame &frame, GridCandidate &best,
                       std::vector<std::uint8_t> &lumas) {
    const LayoutSpec legacyLayout{3, kLegacyColumns, kInstrumentKeysNeeded};
    const double byHeight = frame.height;
    const double byWidth = frame.width * 9.0 / 16.0;
    const auto checkScale = [&](double scale) {
        const double stepX = kLegacyColumnStep * scale;
        const double stepY = (kLegacyRowCenters[1] - kLegacyRowCenters[0]) * scale;
        const double topRowY = frame.height * 0.5 + (kLegacyRowCenters[0] - 0.5) * scale;
        const double keyScale = 0.120 * scale;
        considerGrid(frame, legacyLayout, frame.width * 0.5, topRowY, stepX, stepY, keyScale, best,
                     lumas);
    };
    checkScale(byHeight);
    if (byWidth < byHeight - 1.0) {
        checkScale(byWidth);
    }
}

struct VotePeak {
    int bx = 0;
    int by = 0;
    int count = 0;
};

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

    const IntegralImage<double> lumaIi = buildIntegral(work);
    const IntegralImage<int> strokeIi = buildStrokeIntegral(work, lumaIi);
    const double toFull = static_cast<double>(frame.height) / work.height;

    const double minScale = std::max(0.08 * work.height, 20.0);
    const double maxScale = std::min(0.24 * work.height, 0.22 * work.width);
    GridCandidate best{};
    std::vector<PointScore> candidates;
    std::vector<int> voteGrid;
    std::vector<int> touched;
    std::array<VotePeak, kTopVoteBins> topBins{};
    std::vector<std::uint8_t> lumas;

    if (maxScale > minScale) {
        const double ratio = std::pow(maxScale / minScale, 1.0 / (kScaleSteps - 1));
        for (int si = 0; si < kScaleSteps; ++si) {
            const double s = minScale * std::pow(ratio, si);
            const int cR = std::max(1, static_cast<int>(std::lround(0.10 * s)));
            const int aIn = std::max(cR + 1, static_cast<int>(std::lround(0.15 * s)));
            const int aOut = static_cast<int>(std::lround(0.35 * s));
            const int aW = std::max(2, static_cast<int>(std::lround(0.10 * s)));
            const int stridePx = std::max(2, static_cast<int>(std::lround(0.03 * s)));
            const int yMin = aOut + 2;
            const int yMax =
                std::min(work.height - aOut - 2, static_cast<int>(0.80 * work.height));
            const int xMin = aOut + 2;
            const int xMax = work.width - aOut - 2;
            if (yMax <= yMin || xMax <= xMin) {
                continue;
            }
            const float cArea = static_cast<float>((2 * cR + 1) * (2 * cR + 1));
            const float armArea = static_cast<float>(std::max(1, (aOut - aIn) * (2 * aW + 1)));

            candidates.clear();
            for (int y = yMin; y < yMax; y += stridePx) {
                for (int x = xMin; x < xMax; x += stridePx) {
                    const float cFill =
                        static_cast<float>(strokeIi.sum(x - cR, y - cR, x + cR + 1, y + cR + 1)) /
                        cArea;
                    if (cFill >= 0.08F) {
                        continue;
                    }
                    const int top = strokeIi.sum(x - aW, y - aOut, x + aW + 1, y - aIn);
                    const int bot = strokeIi.sum(x - aW, y + aIn, x + aW + 1, y + aOut + 1);
                    const int lef = strokeIi.sum(x - aOut, y - aW, x - aIn, y + aW + 1);
                    const int rig = strokeIi.sum(x + aIn, y - aW, x + aOut + 1, y + aW + 1);
                    const float armFill =
                        static_cast<float>(std::min({top, bot, lef, rig})) / armArea;
                    if (armFill > 0.05F) {
                        candidates.push_back({x, y, armFill - 2.0F * cFill});
                    }
                }
            }
            if (candidates.size() < 3) {
                continue;
            }
            if (static_cast<int>(candidates.size()) > kMaxCandidatesPerScale) {
                const auto nth = candidates.begin() + kMaxCandidatesPerScale;
                std::nth_element(
                    candidates.begin(), nth, candidates.end(),
                    [](const PointScore &a, const PointScore &b) { return a.score > b.score; });
                candidates.resize(kMaxCandidatesPerScale);
            }

            const double binSize = std::max(3.0, 0.08 * s);
            const int gridW = static_cast<int>(work.width / binSize) + 2;
            const int gridH = static_cast<int>(work.height / binSize) + 2;
            const std::size_t gridCells = static_cast<std::size_t>(gridW) * gridH;
            if (voteGrid.size() < gridCells) {
                voteGrid.assign(gridCells, 0);
            }
            const double fullStep = s * toFull;

            for (const LayoutSpec &layout : kLayouts) {
                touched.clear();
                for (const PointScore &pt : candidates) {
                    for (int r = 0; r < layout.rows; ++r) {
                        const double gy = pt.y - r * s;
                        if (gy < 0.04 * work.height ||
                            gy + (layout.rows - 1) * s > 0.96 * work.height) {
                            continue;
                        }
                        const int by = std::clamp(static_cast<int>(std::lround(gy / binSize)), 0,
                                                  gridH - 1);
                        const int rowOffset = by * gridW;
                        for (int c = 0; c < layout.cols; ++c) {
                            const double gx = pt.x - (c - (layout.cols - 1) * 0.5) * s;
                            if (gx < 0.15 * work.width || gx > 0.85 * work.width) {
                                continue;
                            }
                            const int bx = std::clamp(static_cast<int>(std::lround(gx / binSize)),
                                                      0, gridW - 1);
                            const int cell = rowOffset + bx;
                            if (voteGrid[cell] == 0) {
                                touched.push_back(cell);
                            }
                            ++voteGrid[cell];
                        }
                    }
                }
                if (touched.empty()) {
                    continue;
                }

                topBins.fill({});
                const int minVotes = std::max(4, layout.needed - 3);
                for (const int cell : touched) {
                    const int count = voteGrid[cell];
                    voteGrid[cell] = 0;
                    if (count < minVotes) {
                        continue;
                    }
                    if (count <= topBins.back().count) {
                        continue;
                    }
                    VotePeak peak{cell % gridW, cell / gridW, count};
                    topBins.back() = peak;
                    for (int i = kTopVoteBins - 1; i > 0 && topBins[i].count > topBins[i - 1].count;
                         --i) {
                        std::swap(topBins[i], topBins[i - 1]);
                    }
                }

                for (const VotePeak &peak : topBins) {
                    if (peak.count < minVotes) {
                        break;
                    }
                    const double baseX = peak.bx * binSize * toFull;
                    const double baseY = peak.by * binSize * toFull;
                    int probeBest =
                        considerGrid(frame, layout, baseX, baseY, fullStep, fullStep, fullStep,
                                     best, lumas, 2);
                    if (probeBest < 2) {
                        continue;
                    }
                    double bestX = baseX;
                    double bestY = baseY;
                    for (double dy : {-0.03 * fullStep, 0.0, 0.03 * fullStep}) {
                        for (double dx : {-0.03 * fullStep, 0.0, 0.03 * fullStep}) {
                            if (dx == 0.0 && dy == 0.0) {
                                continue;
                            }
                            const int f = considerGrid(frame, layout, baseX + dx, baseY + dy,
                                                       fullStep, fullStep, fullStep, best, lumas,
                                                       std::max(2, probeBest));
                            if (f > probeBest) {
                                probeBest = f;
                                bestX = baseX + dx;
                                bestY = baseY + dy;
                            }
                        }
                    }
                    if (probeBest >= 4) {
                        for (double sf : {0.96, 1.04}) {
                            const double step = fullStep * sf;
                            for (double dy : {-0.03 * step, 0.0, 0.03 * step}) {
                                for (double dx : {-0.03 * step, 0.0, 0.03 * step}) {
                                    considerGrid(frame, layout, bestX + dx, bestY + dy, step, step,
                                                 step, best, lumas, std::max(4, probeBest));
                                }
                            }
                        }
                    }
                }
                if (best.found >= best.expected - 1 && best.expected == kInstrumentKeyCount) {
                    break;
                }
            }
            if (best.found >= best.expected - 1 && best.expected == kInstrumentKeyCount) {
                break;
            }
        }
    }

    if (best.found < best.needed) {
        tryLegacyFallback(frame, best, lumas);
    }

    InstrumentScan result;
    result.keysFound = best.found;
    result.keysExpected = best.expected;
    result.keysNeeded = best.needed;
    result.view = best.found >= best.needed ? InstrumentView::Shown : InstrumentView::Hidden;
    if (best.found > 0) {
        result.stepRatio = best.stepX / static_cast<double>(frame.height);
        result.centerX = best.centerX / static_cast<double>(frame.width);
        result.topRowY = best.topRowY / static_cast<double>(frame.height);
    }
    return result;
}

}  // namespace sky
