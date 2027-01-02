#include "engine/watermark.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <numeric>

#include "engine/fill.h"

// How the watermark is found
//
// Instagram draws its logo with the creator's handle underneath, in one of two
// places: right of centre near the top, or left of centre lower down. It
// starts on the right and swaps sides every few seconds with a quick fade.
//
//   1. We know what the logo looks like and how far across it sits, so we
//      slide a drawing of it down both sides and see where it fits best.
//   2. For every frame, the side where the logo fits better is the one in use.
//   3. The handle is different for every creator. Its letters stay bright while
//      the video behind them changes, so a pixel that is bright in nearly every
//      frame belongs to a letter. How bright tells us how solid it is.
//
// How it is removed
//
// The watermark is white paint that is partly see-through, with a soft shadow:
//
//     what we see = picture x (1 - shadow) x (1 - white) + white
//
// Knowing "white" and "shadow" for a pixel, we can work out the picture again.
// Only where the paint is nearly solid is there nothing left to work out.
// Those few pixels are filled in from the picture on both sides of the line.
//
// All sizes below are for a video 1080 pixels wide, and are scaled to fit.

namespace storylab {

namespace {

constexpr double kDesignWidth = 1080;
constexpr double kLogoAcross[2] = {971.5, 161.5};  // centre of the logo: right side, left side
constexpr double kLogoHalf = 32;
constexpr double kTextTop = 72;      // distances below the centre of the logo
constexpr double kTextBottom = 116;
constexpr double kSongTop = 124;
constexpr double kSongBottom = 172;
constexpr double kTextLength = 640;  // room for the longest handles

constexpr float kDarkEnough = 0.35f;

constexpr double kFadeSeconds = 0.4;      // half of a side switch, with some room to spare

// At the start, the logo pops up first. Then the handle and song name slide up.
constexpr double kLogoSettled = 0.55;
constexpr double kLogoAppears = 0.12;
constexpr double kTextAppears = 0.79;
constexpr double kTextSettled = 1.15;
constexpr double kSlide = 26;  // how far they slide

// A little later the logo turns pink for a moment.
constexpr double kPinkStarts = 2.1;
constexpr double kPinkEnds = 4.7;

// True if a point is on the logo's lines. The point is measured from the
// centre of the logo, and "grow" makes the lines thicker.
bool onLogo(double x, double y, double grow) {
    const double corner = 18;
    const double outsideX = std::max(std::abs(x) - (kLogoHalf - corner), 0.0);
    const double outsideY = std::max(std::abs(y) - (kLogoHalf - corner), 0.0);
    const double inside = std::max(std::abs(x), std::abs(y)) - (kLogoHalf - corner);
    const double edge = (outsideX > 0 || outsideY > 0 ? std::hypot(outsideX, outsideY) : inside) - corner;
    if (edge <= grow && edge >= -6.5 - grow) return true;               // rounded square
    const double ring = std::hypot(x, y);
    if (ring <= 17 + grow && ring >= 10.5 - grow) return true;          // circle
    return std::hypot(x - 17.5, y + 17.5) <= 4.5 + grow;                  // dot
}

// The tall strip on each side that the logo must be in, at reduced size.
struct Strip {
    int width = 0, height = 0;
    std::vector<uint8_t> pixels;
};

constexpr double kStripUnit = 3;  // strips use one pixel for every 3 design pixels
constexpr int kStripMargin = 2;

struct LogoDrawing {
    int size = 0;
    std::vector<float> pixels;  // average 0, total square 1
};

LogoDrawing drawLogo() {
    LogoDrawing logo;
    logo.size = static_cast<int>(std::lround(2 * (kLogoHalf + 7) / kStripUnit));
    for (int y = 0; y < logo.size; ++y) {
        for (int x = 0; x < logo.size; ++x) {
            int hits = 0;
            for (int sub = 0; sub < 9; ++sub) {
                const double px = (x + (sub % 3 + 0.5) / 3 - logo.size / 2.0) * kStripUnit;
                const double py = (y + (sub / 3 + 0.5) / 3 - logo.size / 2.0) * kStripUnit;
                hits += onLogo(px, py, 0);
            }
            logo.pixels.push_back(hits / 9.0f);
        }
    }
    const float mean = std::accumulate(logo.pixels.begin(), logo.pixels.end(), 0.0f) / logo.pixels.size();
    float squares = 0;
    for (float& p : logo.pixels) {
        p -= mean;
        squares += p * p;
    }
    for (float& p : logo.pixels) p /= std::sqrt(squares);
    return logo;
}

// Shrinks one side of the frame into a strip around where the logo must be.
Strip cutStrip(const uint8_t* gray, int width, int height, int side, int logoSize) {
    const double unit = kStripUnit * width / kDesignWidth;
    Strip strip;
    strip.width = logoSize + 2 * kStripMargin;
    strip.height = static_cast<int>(height / unit);
    strip.pixels.resize(size_t(strip.width) * strip.height);
    const double left = kLogoAcross[side] * width / kDesignWidth - strip.width / 2.0 * unit;
    for (int y = 0; y < strip.height; ++y) {
        const int y0 = int(y * unit), y1 = std::min(height, std::max(y0 + 1, int((y + 1) * unit)));
        for (int x = 0; x < strip.width; ++x) {
            const int x0 = std::clamp(int(left + x * unit), 0, width - 1);
            const int x1 = std::clamp(int(left + (x + 1) * unit), x0 + 1, width);
            int total = 0;
            for (int yy = y0; yy < y1; ++yy) {
                for (int xx = x0; xx < x1; ++xx) total += gray[size_t(yy) * width + xx];
            }
            strip.pixels[size_t(y) * strip.width + x] = uint8_t(total / ((y1 - y0) * (x1 - x0)));
        }
    }
    return strip;
}

// How well the logo fits at one place: 1 is perfect, 0 is not at all.
float fit(const LogoDrawing& logo, const Strip& strip, int left, int up) {
    float sum = 0, squares = 0, match = 0;
    for (int y = 0; y < logo.size; ++y) {
        const uint8_t* row = &strip.pixels[size_t(up + y) * strip.width + left];
        const float* drawing = &logo.pixels[size_t(y) * logo.size];
        for (int x = 0; x < logo.size; ++x) {
            sum += row[x];
            squares += float(row[x]) * row[x];
            match += row[x] * drawing[x];
        }
    }
    const float spread = squares - sum * sum / (logo.size * logo.size);
    // The small extra amount stops noise in a nearly flat area from counting.
    return std::max(0.0f, match / std::sqrt(spread + 25.0f * logo.size * logo.size));
}

struct LogoPlace {
    int left = 0, up = 0;
    float score = 0;
};

LogoPlace findLogo(const LogoDrawing& logo, const std::vector<Strip>& strips) {
    LogoPlace best;
    const size_t step = std::max<size_t>(1, strips.size() / 120);
    const int rows = strips.front().height - logo.size;
    std::vector<float> scores;
    for (int up = 0; up <= rows; ++up) {
        for (int left = 0; left <= 2 * kStripMargin; ++left) {
            scores.clear();
            for (size_t i = 0; i < strips.size(); i += step) scores.push_back(fit(logo, strips[i], left, up));
            // Go by the frames where it fits best, because a side may only be
            // used for a short time.
            const size_t top = std::max<size_t>(3, scores.size() / 15);
            if (scores.size() > top) {
                std::nth_element(scores.begin(), scores.begin() + long(top), scores.end(), std::greater<float>());
                scores.resize(top);
            }
            const float score = std::accumulate(scores.begin(), scores.end(), 0.0f) / scores.size();
            if (score > best.score) best = {left, up, score};
        }
    }
    return best;
}

// Chooses the side for every frame. Changing sides costs something, so one
// odd frame does not cause a switch.
std::vector<uint8_t> chooseSides(const std::vector<float> (&scores)[2]) {
    const size_t count = scores[0].size();
    const float switchCost = 2.5f;
    std::vector<uint8_t> cameFrom[2] = {std::vector<uint8_t>(count), std::vector<uint8_t>(count)};
    float total[2] = {0, 0};
    for (size_t i = 0; i < count; ++i) {
        float next[2];
        for (int side = 0; side < 2; ++side) {
            const bool change = total[1 - side] - switchCost > total[side];
            cameFrom[side][i] = uint8_t(change ? 1 - side : side);
            next[side] = (change ? total[1 - side] - switchCost : total[side]) + scores[side][i];
        }
        total[0] = next[0];
        total[1] = next[1];
    }
    std::vector<uint8_t> sides(count);
    int side = total[1] > total[0] ? 1 : 0;
    for (size_t i = count; i-- > 0;) {
        sides[i] = uint8_t(side);
        side = cameFrom[side][i];
    }
    return sides;
}

// Where each part of the watermark is, for a logo centred at (x, y).
Box textBox(int side, double x, double y, double from, double to, double unit) {
    const double edge = side == 0 ? x + (kLogoHalf + 4) * unit : x - (kLogoHalf + 4) * unit;
    const double left = side == 0 ? edge - kTextLength * unit : edge;
    return {int(std::lround(left)), int(std::lround(y + from * unit)), int(std::lround(kTextLength * unit)),
            int(std::lround((to - from) * unit))};
}

uint8_t pixelAt(const std::vector<uint8_t>& frame, int width, int height, int x, int y) {
    return x < 0 || y < 0 || x >= width || y >= height ? 0 : frame[size_t(y) * width + x];
}

// The value each pixel stays above in 7 frames out of 8.
Patch steadyBrightness(const std::vector<const std::vector<uint8_t>*>& frames, int width, int height, const Box& box) {
    Patch steady = makePatch(box.width, box.height);
    std::vector<uint8_t> values(frames.size());
    for (int y = 0; y < box.height; ++y) {
        for (int x = 0; x < box.width; ++x) {
            for (size_t i = 0; i < frames.size(); ++i) {
                values[i] = pixelAt(*frames[i], width, height, box.x + x, box.y + y);
            }
            const auto low = values.begin() + long(values.size() / 8);
            std::nth_element(values.begin(), low, values.end());
            steady.at(x, y) = *low;
        }
    }
    return steady;
}

// Lines up the handle on the right side, which ends at the right edge, with
// the one on the left side, which begins at the left edge. The answer is how
// far to move the left one so that it covers the right one.
struct Alignment {
    int shift = 0;
    float score = 0;
};

Alignment alignHandles(const Patch& right, const Patch& left, double unit) {
    Alignment best;
    for (int shift = right.width - int(40 * unit); shift >= 0; --shift) {
        const int overlap = right.width - shift;
        double sumA = 0, sumB = 0, sumAA = 0, sumBB = 0, sumAB = 0;
        for (int y = 0; y < right.height; ++y) {
            for (int x = 0; x < overlap; ++x) {
                const double a = right.at(shift + x, y), b = left.at(x, y);
                sumA += a;
                sumB += b;
                sumAA += a * a;
                sumBB += b * b;
                sumAB += a * b;
            }
        }
        const double n = double(overlap) * right.height;
        const double spread = std::sqrt(std::max(0.0, sumAA - sumA * sumA / n) * std::max(0.0, sumBB - sumB * sumB / n));
        const float score = float((sumAB - sumA * sumB / n) / (spread + 100 * n));
        if (score > best.score) best = {shift, score};
    }
    return best;
}

// 1 if two pictures show the same shapes, 0 if they have nothing in common.
double similarity(const Patch& one, const Patch& two) {
    double sumA = 0, sumB = 0, sumAA = 0, sumBB = 0, sumAB = 0;
    const double n = double(one.pixels.size());
    for (size_t i = 0; i < one.pixels.size(); ++i) {
        const double a = one.pixels[i], b = two.pixels[i];
        sumA += a;
        sumB += b;
        sumAA += a * a;
        sumBB += b * b;
        sumAB += a * b;
    }
    const double spread = std::sqrt(std::max(0.0, sumAA - sumA * sumA / n) * std::max(0.0, sumBB - sumB * sumB / n));
    return (sumAB - sumA * sumB / n) / (spread + n);
}

struct Offset {
    int x = 0, y = 0;
};

// Finds the small move that makes a shape fit a steady picture best.
Offset bestOffset(const Patch& shape, const Patch& steady, int reach) {
    Offset best;
    double bestScore = 0;
    for (int dy = -reach; dy <= reach; ++dy) {
        for (int dx = -reach; dx <= reach; ++dx) {
            double sumA = 0, sumB = 0, sumBB = 0, sumAB = 0, n = 0;
            for (int y = reach; y < shape.height - reach; ++y) {
                for (int x = reach; x < shape.width - reach; ++x) {
                    const double a = shape.at(x - dx, y - dy), b = steady.at(x, y) / 255;
                    sumA += a;
                    sumB += b;
                    sumBB += b * b;
                    sumAB += a * b;
                    ++n;
                }
            }
            const double score = (sumAB - sumA * sumB / n) / std::sqrt(std::max(0.0, sumBB - sumB * sumB / n) + 0.001 * n);
            // Prefer no move unless another place is clearly better.
            const double handicap = dx == 0 && dy == 0 ? 1.0 : 0.995;
            if (score * handicap > bestScore) {
                bestScore = score * handicap;
                best = {dx, dy};
            }
        }
    }
    return best;
}

Patch shifted(const Patch& from, int across) {
    Patch to = makePatch(from.width, from.height);
    for (int y = 0; y < from.height; ++y) {
        for (int x = std::max(0, -across); x < std::min(from.width, from.width - across); ++x) {
            to.at(x + across, y) = from.at(x, y);
        }
    }
    return to;
}

// Letters are bright and stand out from what is around them.
std::vector<uint8_t> findLetters(const Patch& steady, double unit) {
    std::vector<uint8_t> letters(steady.pixels.size());
    const int reach = std::max(4, int(24 * unit));
    for (int x = 0; x < steady.width; ++x) {
        float total = 0;
        int counted = 0;
        for (int xx = std::max(0, x - reach); xx < std::min(steady.width, x + reach + 1); ++xx) {
            for (int y = 0; y < steady.height; ++y, ++counted) total += steady.at(xx, y);
        }
        const float around = total / counted;
        for (int y = 0; y < steady.height; ++y) {
            const float value = steady.at(x, y);
            letters[size_t(y) * steady.width + x] = value > 120 && value > around + 25;
        }
    }
    return letters;
}

// Marks the thin bright strokes in part of one frame: pixels clearly brighter
// than what is left once everything thinner than a letter is taken away.
std::vector<uint8_t> thinBrightStrokes(const uint8_t* gray, int width, const Box& box, double unit, int brighter = 14) {
    const int reach = std::max(1, int(std::lround(5 * unit)));
    const auto spread = [&](const std::vector<uint8_t>& from, bool darkest) {
        std::vector<uint8_t> half(from.size()), full(from.size());
        for (int pass = 0; pass < 2; ++pass) {
            const std::vector<uint8_t>& in = pass == 0 ? from : half;
            std::vector<uint8_t>& out = pass == 0 ? half : full;
            for (int y = 0; y < box.height; ++y) {
                for (int x = 0; x < box.width; ++x) {
                    uint8_t value = in[size_t(y) * box.width + x];
                    for (int d = -reach; d <= reach; ++d) {
                        const int xx = pass == 0 ? std::clamp(x + d, 0, box.width - 1) : x;
                        const int yy = pass == 1 ? std::clamp(y + d, 0, box.height - 1) : y;
                        const uint8_t other = in[size_t(yy) * box.width + xx];
                        value = darkest ? std::min(value, other) : std::max(value, other);
                    }
                    out[size_t(y) * box.width + x] = value;
                }
            }
        }
        return full;
    };
    std::vector<uint8_t> area(size_t(box.width) * box.height);
    for (int y = 0; y < box.height; ++y) {
        std::copy_n(gray + size_t(box.y + y) * width + box.x, box.width, area.begin() + long(y) * box.width);
    }
    const std::vector<uint8_t> without = spread(spread(area, true), false);
    std::vector<uint8_t> marks(area.size());
    for (size_t i = 0; i < area.size(); ++i) marks[i] = area[i] > without[i] + brighter;
    return marks;
}

double share(const std::vector<uint8_t>& marks) {
    return marks.empty() ? 0 : double(std::count(marks.begin(), marks.end(), 1)) / marks.size();
}

// A soft blur, used to work out the shadow from the shape that casts it.
std::vector<float> blur(const std::vector<float>& from, int width, int height, double size) {
    const int reach = int(3 * size) + 1;
    std::vector<float> weights;
    for (int d = -reach; d <= reach; ++d) weights.push_back(float(std::exp(-d * d / (2 * size * size))));
    const float sum = std::accumulate(weights.begin(), weights.end(), 0.0f);
    for (float& weight : weights) weight /= sum;
    std::vector<float> half(from.size()), full(from.size());
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            for (int d = std::max(-reach, -x); d <= std::min(reach, width - 1 - x); ++d) {
                half[size_t(y) * width + x] += from[size_t(y) * width + x + d] * weights[d + reach];
            }
        }
    }
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            for (int d = std::max(-reach, -y); d <= std::min(reach, height - 1 - y); ++d) {
                full[size_t(y) * width + x] += half[size_t(y + d) * width + x] * weights[d + reach];
            }
        }
    }
    return full;
}

struct Shape {
    Patch white;       // how solid the white is
    float backdrop = 1;  // how bright the video behind it stayed: lower is better
};

// Turns steady brightness into how solid the white is. "marks" says roughly
// where the shape is, and what is left behind it is worked out and taken away.
Shape solidity(const Patch& steady, const std::vector<uint8_t>& marks) {
    Shape shape;
    shape.white = steady;
    for (float& value : shape.white.pixels) value /= 255;
    Patch behind = shape.white;
    fillIn(behind, marks);
    double total = 0;
    int counted = 0;
    for (size_t i = 0; i < marks.size(); ++i) {
        float& value = shape.white.pixels[i];
        if (!marks[i]) {
            value = 0;
            continue;
        }
        total += behind.pixels[i];
        ++counted;
        value = std::clamp((value - behind.pixels[i]) / std::max(0.05f, 1 - behind.pixels[i]), 0.0f, 1.0f);
        if (value < 0.03f) value = 0;
    }
    shape.backdrop = counted > 0 ? float(total / counted) : 1;
    return shape;
}

// Adds the soft shadow and moves the shape to its place in the frame.
Layer makeLayer(const Patch& white, int x, int y, double shadowSize, double shadowStrength, double unit) {
    int left = white.width, right = -1;
    for (int yy = 0; yy < white.height; ++yy) {
        for (int xx = 0; xx < white.width; ++xx) {
            if (white.at(xx, yy) <= 0) continue;
            left = std::min(left, xx);
            right = std::max(right, xx);
        }
    }
    Layer layer;
    if (right < left) return layer;
    const int room = int(std::ceil(20 * unit)), down = int(std::lround(unit));
    layer.box = {x + left - room, y - room, right - left + 1 + 2 * room, white.height + 2 * room};
    layer.white.resize(size_t(layer.box.width) * layer.box.height);
    for (int yy = 0; yy < white.height; ++yy) {
        for (int xx = left; xx <= right; ++xx) {
            layer.white[size_t(yy + room) * layer.box.width + xx - left + room] = white.at(xx, yy);
        }
    }
    const std::vector<float> soft = blur(layer.white, layer.box.width, layer.box.height, shadowSize * unit);
    layer.shadow.resize(soft.size());
    for (int yy = down; yy < layer.box.height; ++yy) {
        for (int xx = 0; xx < layer.box.width; ++xx) {
            layer.shadow[size_t(yy) * layer.box.width + xx] =
                float(shadowStrength * soft[size_t(yy - down) * layer.box.width + xx]);
        }
    }
    return layer;
}

// Finds black bars above and below the picture. Only the left and right sides of
// each row are looked at, because titles in a bar rarely reach that far.
Bars findBars(const std::vector<std::pair<size_t, std::vector<uint8_t>>>& samples, int width, int height) {
    const int strip = std::max(4, width / 18);
    std::vector<int> brightest, lit;
    brightest.resize(size_t(height));
    lit.resize(size_t(height));
    for (const auto& [n, picture] : samples) {
        for (int y = 0; y < height; ++y) {
            const auto row = picture.begin() + long(y) * width;
            const int left = std::accumulate(row, row + strip, 0) / strip, right = std::accumulate(row + width - strip, row + width, 0) / strip;
            brightest[size_t(y)] = std::max({brightest[size_t(y)], left, right});
            lit[size_t(y)] += std::max(left, right) > 36;
        }
    }
    // A bar is black from the first moment to the last, and right beside it the
    // picture is not. Otherwise it may just be a dark video.
    const auto isBar = [&](int y) { return brightest[size_t(y)] <= 24; };
    const auto isPicture = [&](int y) { return y >= 0 && y < height && lit[size_t(y)] * 3 > int(samples.size()); };
    Bars bars;
    int top = 0, bottom = height;
    while (top < height && isBar(top)) ++top;
    while (bottom > top && isBar(bottom - 1)) --bottom;
    if (top > height / 40 && isPicture(top + 3)) bars.top = top;
    bars.bottom = bottom < height - height / 40 && isPicture(bottom - 4) ? bottom : height;
    return bars;
}

}  // namespace

std::optional<Watermark> findWatermark(const FrameSource& source, const Progress& progress) {
    const int width = source.width, height = source.height;
    const double unit = width / kDesignWidth;
    const LogoDrawing logo = drawLogo();
    if (source.frames == 0 || height < 200 * unit || width < 200) return std::nullopt;

    // Read the video once. Keep a small strip from every frame, and a sample
    // of whole frames for finding the handle.
    std::vector<Strip> strips[2];
    std::vector<std::pair<size_t, std::vector<uint8_t>>> samples;
    const size_t sampleStep = std::max<size_t>(1, source.frames / 90);
    std::vector<uint8_t> frame(size_t(width) * height);
    Stream video(source.readCommand("gray"), Stream::Direction::FromProgram);
    for (size_t n = 0; video.read(frame.data(), frame.size()) == frame.size(); ++n) {
        for (int side = 0; side < 2; ++side) strips[side].push_back(cutStrip(frame.data(), width, height, side, logo.size));
        report(progress, double(n) / source.frames);
        if (n % sampleStep == 0 || n + 3 >= source.frames) samples.emplace_back(n, frame);
    }
    if (video.finish() != 0 || strips[0].empty()) {
        throw Error("Could not read the pictures in this video: " + source.file.string());
    }

    const size_t count = strips[0].size();
    LogoPlace places[2];
    std::vector<float> scores[2];
    for (int side = 0; side < 2; ++side) {
        places[side] = findLogo(logo, strips[side]);
        for (const Strip& strip : strips[side]) scores[side].push_back(fit(logo, strip, places[side].left, places[side].up));
    }

    Watermark watermark;
    watermark.frameRate = source.frameRate;
    watermark.spotAtFrame = chooseSides(scores);
    watermark.bars = findBars(samples, width, height);
    double total = 0;
    for (size_t i = 0; i < count; ++i) total += scores[watermark.spotAtFrame[i]][i];
    if (total / count < 0.3) return std::nullopt;
    for (size_t i = 1; i < count; ++i) {
        if (watermark.spotAtFrame[i] != watermark.spotAtFrame[i - 1]) watermark.switches.push_back(i);
    }

    // Group the sample frames by side, leaving out fades, the arrival and the
    // time when the logo is pink.
    std::vector<const std::vector<uint8_t>*> steadyFrames[2];
    const double fade = kFadeSeconds * source.frameRate;
    for (const auto& [n, picture] : samples) {
        const double seconds = n / source.frameRate;
        bool settled = seconds > kTextSettled && (seconds < kPinkStarts || seconds > kPinkEnds);
        for (size_t change : watermark.switches) settled = settled && std::abs(double(n) - double(change)) > fade;
        if (settled) steadyFrames[watermark.spotAtFrame[n]].push_back(&picture);
    }
    if (steadyFrames[0].empty() && steadyFrames[1].empty()) return std::nullopt;
    // If the reel ends just after a switch, one side has no settled frames. Its
    // last frames still show where the logo and handle are.
    for (int side = 0; side < 2; ++side) {
        if (!steadyFrames[side].empty()) continue;
        for (auto sample = samples.rbegin(); sample != samples.rend() && steadyFrames[side].size() < 3; ++sample) {
            if (watermark.spotAtFrame[sample->first] != side) break;
            steadyFrames[side].push_back(&sample->second);
        }
    }

    // The logo and handle look the same on both sides. Each side uses its own
    // shape if the video behind it was dark enough to measure it well.
    // Otherwise it borrows the shape from the other side.
    const auto usable = [&](int side) { return steadyFrames[side].size() >= 5 || steadyFrames[1 - side].size() < 5; };
    Box logoBox[2], text[2];
    Patch steadyLogo[2], steadyText[2];
    Shape logoShape[2], textShape[2];
    const double toPixels = kStripUnit * unit;
    const int half = int(std::ceil((kLogoHalf + 6) * unit));
    for (int side = 0; side < 2; ++side) {
        double x = kLogoAcross[side] * unit + (places[side].left - kStripMargin) * toPixels;
        double y = (places[side].up + logo.size / 2.0) * toPixels;
        const auto boxAround = [&] { return Box{int(std::lround(x)) - half, int(std::lround(y)) - half, 2 * half, 2 * half}; };
        logoBox[side] = boxAround();
        if (!steadyFrames[side].empty()) {
            // The place is only known roughly so far. Pin it down to the pixel.
            Patch drawing = makePatch(2 * half, 2 * half);
            for (int yy = 0; yy < 2 * half; ++yy) {
                for (int xx = 0; xx < 2 * half; ++xx) {
                    drawing.at(xx, yy) = onLogo((xx + 0.5 - half) / unit, (yy + 0.5 - half) / unit, 0);
                }
            }
            steadyLogo[side] = steadyBrightness(steadyFrames[side], width, height, logoBox[side]);
            const Offset offset = bestOffset(drawing, steadyLogo[side], 4);
            x += offset.x;
            y += offset.y;
            logoBox[side] = boxAround();
        }
        text[side] = textBox(side, x, y, kTextTop, kTextBottom, unit);
        if (steadyFrames[side].empty()) continue;

        steadyLogo[side] = steadyBrightness(steadyFrames[side], width, height, logoBox[side]);
        std::vector<uint8_t> marks(steadyLogo[side].pixels.size());
        for (int yy = 0; yy < 2 * half; ++yy) {
            for (int xx = 0; xx < 2 * half; ++xx) {
                marks[size_t(yy) * 2 * half + xx] = onLogo((xx + 0.5 - half) / unit, (yy + 0.5 - half) / unit, 3.5);
            }
        }
        logoShape[side] = solidity(steadyLogo[side], marks);

        steadyText[side] = steadyBrightness(steadyFrames[side], width, height, text[side]);
        std::vector<uint8_t> letters = findLetters(steadyText[side], unit);
        grow(letters, text[side].width, text[side].height, std::max(1, int(std::lround(2 * unit))));
        textShape[side] = solidity(steadyText[side], letters);
    }
    const auto better = [&](const Shape(&shapes)[2]) {
        if (!usable(0)) return 1;
        if (!usable(1)) return 0;
        return shapes[1].backdrop < shapes[0].backdrop ? 1 : 0;
    };
    const int bestLogo = better(logoShape), bestText = better(textShape);
    const bool both = !steadyFrames[0].empty() && !steadyFrames[1].empty();
    const Alignment aligned = both ? alignHandles(steadyText[0], steadyText[1], unit) : Alignment();
    for (int side = 0; side < 2; ++side) {
        WatermarkSpot spot;
        Box place = logoBox[side];
        const bool ownLogo = side == bestLogo || (usable(side) && logoShape[side].backdrop < kDarkEnough);
        const bool ownText = side == bestText || (usable(side) && textShape[side].backdrop < kDarkEnough);
        if (!ownLogo && !steadyFrames[side].empty()) {
            const Offset offset = bestOffset(logoShape[bestLogo].white, steadyLogo[side], 4);
            place.x += offset.x;
            place.y += offset.y;
        }
        spot.logo = makeLayer(logoShape[ownLogo ? side : bestLogo].white, place.x, place.y, 8, 0.16, unit);

        if (ownText) {
            spot.handle = makeLayer(textShape[side].white, text[side].x, text[side].y, 6, 0.127, unit);
        } else if (aligned.score > 0.3) {
            const int across = side == 0 ? aligned.shift : -aligned.shift;
            const Patch moved = shifted(textShape[bestText].white, across);
            const Offset offset = bestOffset(moved, steadyText[side], 5);
            spot.handle = makeLayer(moved, text[side].x + offset.x, text[side].y + offset.y, 6, 0.127, unit);
        } else if (!steadyFrames[side].empty()) {
            spot.handle = makeLayer(textShape[side].white, text[side].x, text[side].y, 6, 0.127, unit);
        }

        Box song = textBox(side, place.x + half, place.y + half, kSongTop, kSongBottom, unit);
        // The song name scrolls inside a window about 310 design pixels wide.
        const int window = int(std::lround(330 * unit));
        if (side == 0) song.x += song.width - window;
        song.width = window;
        spot.songArea = clip(song, width, height);
        watermark.spots.push_back(std::move(spot));
    }

    // A song name is a line of thin bright strokes that is there in most frames
    // before the first switch, and gone from the same place afterwards.
    const size_t firstSwitch = watermark.switches.empty() ? count : watermark.switches.front();
    const int firstSide = watermark.spotAtFrame.front();
    std::vector<double> before, after;
    for (const auto& [n, picture] : samples) {
        if (n < kTextSettled * source.frameRate) continue;
        const Box& box = watermark.spots[firstSide].songArea;
        if (box.width == 0 || box.height == 0) break;
        (n < firstSwitch ? before : after).push_back(share(thinBrightStrokes(picture.data(), width, box, unit)));
    }
    if (!before.empty()) {
        std::nth_element(before.begin(), before.begin() + long(before.size() / 5), before.end());
        watermark.hasSongName = before[before.size() / 5] > 0.10;
    }
    if (watermark.hasSongName) {
        // A short song name stands still, and can be measured like the handle.
        std::vector<const std::vector<uint8_t>*> frames;
        for (const auto& [n, picture] : samples) {
            if (n > kTextSettled * source.frameRate && n + fade < firstSwitch) frames.push_back(&picture);
        }
        WatermarkSpot& spot = watermark.spots[firstSide];
        if (frames.size() >= 5) {
            const Patch steady = steadyBrightness(frames, width, height, spot.songArea);
            // If it stands still, it looks the same early and late.
            const long third = long(frames.size() / 3) + 1;
            const Patch early = steadyBrightness({frames.begin(), frames.begin() + third}, width, height, spot.songArea);
            const Patch late = steadyBrightness({frames.end() - third, frames.end()}, width, height, spot.songArea);
            std::vector<uint8_t> gray(steady.pixels.begin(), steady.pixels.end());
            std::vector<uint8_t> marks =
                thinBrightStrokes(gray.data(), steady.width, {0, 0, steady.width, steady.height}, unit);
            if (share(marks) > 0.08 && similarity(early, late) > 0.75) {
                grow(marks, steady.width, steady.height, std::max(1, int(std::lround(2 * unit))));
                spot.song = makeLayer(solidity(steady, marks).white, spot.songArea.x, spot.songArea.y, 6, 0.127, unit);
            }
        }
    }
    return watermark;
}

namespace {

// Everything the watermark does to one part of a frame.
struct Cover {
    Box box;
    std::vector<float> white;    // white that was added
    std::vector<float> through;  // how much of the picture still shows
    std::vector<float> fullThrough;  // the same, if it were not fading
};

void addLayer(Cover& cover, const Layer& layer, int down, float strength) {
    for (int y = 0; y < layer.box.height; ++y) {
        const int cy = layer.box.y + y + down - cover.box.y;
        if (cy < 0 || cy >= cover.box.height) continue;
        for (int x = 0; x < layer.box.width; ++x) {
            const int cx = layer.box.x + x - cover.box.x;
            if (cx < 0 || cx >= cover.box.width) continue;
            const size_t from = size_t(y) * layer.box.width + x, to = size_t(cy) * cover.box.width + cx;
            const float white = strength * layer.white[from], shadow = strength * layer.shadow[from];
            cover.white[to] = cover.white[to] * (1 - shadow) * (1 - white) + white;
            cover.through[to] *= (1 - shadow) * (1 - white);
            cover.fullThrough[to] *= (1 - layer.shadow[from]) * (1 - layer.white[from]);
        }
    }
}

// Treats a layer as completely solid, for when its colour is not known.
void addSolid(Cover& cover, const Layer& layer) {
    std::vector<uint8_t> marks(layer.white.size());
    for (size_t i = 0; i < marks.size(); ++i) marks[i] = layer.white[i] > 0.04f;
    grow(marks, layer.box.width, layer.box.height, 1);
    for (int y = 0; y < layer.box.height; ++y) {
        const int cy = layer.box.y + y - cover.box.y;
        for (int x = 0; x < layer.box.width; ++x) {
            const int cx = layer.box.x + x - cover.box.x;
            if (cy < 0 || cy >= cover.box.height || cx < 0 || cx >= cover.box.width) continue;
            const size_t from = size_t(y) * layer.box.width + x, to = size_t(cy) * cover.box.width + cx;
            cover.through[to] = marks[from] ? 0 : cover.through[to] * (1 - layer.shadow[from]);
            cover.fullThrough[to] = cover.through[to];
        }
    }
}

// Video brightness runs from 16 for black to 235 for white.
float fromVideo(uint8_t value) { return (value - 16) / 219.0f; }

// Measures how strongly a layer shows in this frame, from 0 to 1. It compares
// the pixels of its lines with the picture right beside them. "expected" is
// used where that says little, such as white lines on a white picture.
float measureStrength(const Layer& layer, int down, float expected, const uint8_t* picture, int width, int height) {
    const Box box = clip({layer.box.x, layer.box.y + down, layer.box.width, layer.box.height}, width, height);
    Patch area = makePatch(box.width, box.height);
    std::vector<uint8_t> marks(area.pixels.size());
    const auto index = [&](int x, int y) {
        return size_t(box.y + y - layer.box.y - down) * layer.box.width + (box.x + x - layer.box.x);
    };
    for (int y = 0; y < box.height; ++y) {
        for (int x = 0; x < box.width; ++x) {
            area.at(x, y) = fromVideo(picture[size_t(box.y + y) * width + box.x + x]);
            marks[size_t(y) * box.width + x] = layer.white[index(x, y)] > 0.05f;
        }
    }
    Patch behind = area;
    fillIn(behind, marks);
    double match = 0, size = 0;
    int counted = 0;
    for (int y = 0; y < box.height; ++y) {
        for (int x = 0; x < box.width; ++x) {
            const float white = layer.white[index(x, y)];
            if (white < 0.5f) continue;
            const double change = white * (1 - behind.at(x, y));  // what full strength would add
            match += (area.at(x, y) - behind.at(x, y)) * change;
            size += change * change;
            ++counted;
        }
    }
    const double trust = 0.01 * counted + 1e-6;
    return float(std::clamp((match + trust * expected) / (size + trust), 0.0, 1.0));
}

// How well a layer matches the frame when moved down by some pixels. It compares
// the steps from each pixel to the next one across, because letters have many
// and the straight top or bottom edge of a picture has none.
float matchAt(const Layer& layer, int down, const uint8_t* picture, int width, int height) {
    double sumA = 0, sumB = 0, sumAA = 0, sumBB = 0, sumAB = 0, n = 0;
    for (int y = 0; y < layer.box.height; ++y) {
        const int py = layer.box.y + y + down;
        for (int x = 0; x + 1 < layer.box.width; ++x) {
            const int px = layer.box.x + x;
            if (px < 0 || py < 0 || px + 1 >= width || py >= height) continue;
            const float* from = &layer.white[size_t(y) * layer.box.width + x];
            const uint8_t* seen = &picture[size_t(py) * width + px];
            const double a = from[1] - from[0], b = (seen[1] - seen[0]) / 219.0;
            sumA += a;
            sumB += b;
            sumAA += a * a;
            sumBB += b * b;
            sumAB += a * b;
            ++n;
        }
    }
    if (n == 0) return 0;
    const double spread = std::sqrt(std::max(0.0, sumAA - sumA * sumA / n) * std::max(0.0, sumBB - sumB * sumB / n));
    return float((sumAB - sumA * sumB / n) / (spread + 0.0001 * n));
}

// How far we can believe what we work out for a pixel.
enum Kind : uint8_t {
    kClear = 0,   // real picture, perhaps a little darkened by the shadow
    kBeside = 1,  // right next to a line, so slightly spoiled by video compression
    kEdge = 2,    // at the edge of a line, where white and picture are mixed
    kLine = 3,    // under a line
};

std::vector<uint8_t> sortPixels(const std::vector<float>& through, int width, int height, float jump) {
    std::vector<uint8_t> kinds(through.size());
    const auto each = [&](const auto& action) {
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) action(x, y, size_t(y) * width + x);
        }
    };
    const auto neighbours = [&](int x, int y, const auto& action) {
        for (int yy = std::max(0, y - 1); yy <= std::min(height - 1, y + 1); ++yy) {
            for (int xx = std::max(0, x - 1); xx <= std::min(width - 1, x + 1); ++xx) action(size_t(yy) * width + xx);
        }
    };
    each([&](int x, int y, size_t i) {
        float least = 1, most = 0;
        neighbours(x, y, [&](size_t n) {
            least = std::min(least, through[n]);
            most = std::max(most, through[n]);
        });
        kinds[i] = most - least > jump ? kEdge : through[i] < 0.75f ? kLine : kClear;
    });
    const std::vector<uint8_t> lines = kinds;
    each([&](int x, int y, size_t i) {
        if (lines[i] == kClear) neighbours(x, y, [&](size_t n) { if (lines[n] != kClear) kinds[i] = kBeside; });
    });
    return kinds;
}

// Our measurement of the watermark is never perfect, which would leave a faint
// ghost of it behind. A ghost shows as pixels of one kind all being a little too
// dark or too bright compared with the picture around them, while real detail
// goes both ways. So the average difference nearby is taken away.
void removeGhost(Patch& seen, const Patch& filled, const std::vector<uint8_t>& kinds,
                 const std::vector<float>& fullThrough, int reach) {
    const int width = seen.width, height = seen.height, wide = width + 1;
    const auto group = [&](size_t i) {
        return kinds[i] == kEdge ? 3 + std::clamp(int(fullThrough[i] * 5), 0, 4) : int(kinds[i]) == kLine ? 2 : 1;
    };
    // Big differences are real detail, such as text, so they count for little.
    const auto difference = [&](size_t i) {
        const float d = seen.pixels[i] - filled.pixels[i];
        return std::abs(d) < 0.12f ? d : 0.0f;
    };
    std::vector<float> correction(seen.pixels.size());
    for (int wanted = 1; wanted <= 7; ++wanted) {
        // Running totals make it quick to add up any rectangle.
        std::vector<double> sums(size_t(wide) * (height + 1)), counts(sums.size());
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                const size_t i = size_t(y) * width + x, t = size_t(y + 1) * wide + x + 1;
                const bool mine = kinds[i] != kClear && group(i) == wanted;
                sums[t] = sums[t - 1] + sums[t - wide] - sums[t - wide - 1] + (mine ? difference(i) : 0);
                counts[t] = counts[t - 1] + counts[t - wide] - counts[t - wide - 1] + mine;
            }
        }
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                const size_t i = size_t(y) * width + x;
                if (kinds[i] == kClear || group(i) != wanted) continue;
                const int x0 = std::max(0, x - reach), x1 = std::min(width, x + reach + 1);
                const int y0 = std::max(0, y - reach), y1 = std::min(height, y + reach + 1);
                const auto within = [&](const std::vector<double>& t) {
                    return t[size_t(y1) * wide + x1] - t[size_t(y0) * wide + x1] - t[size_t(y1) * wide + x0] +
                           t[size_t(y0) * wide + x0];
                };
                correction[i] = float(within(sums) / (within(counts) + 3));
            }
        }
    }
    for (size_t i = 0; i < correction.size(); ++i) seen.pixels[i] -= correction[i];
}

// Takes the cover off one plane of the frame. "fullThrough" is how much would
// show through if the watermark were not fading.
void uncover(uint8_t* plane, int width, const Box& box, const std::vector<float>& white,
             const std::vector<float>& through, const std::vector<float>& fullThrough, bool colour) {
    const float zero = colour ? 128 : 16, scale = colour ? 224 : 219;
    const float lowest = colour ? -0.5f : 0, highest = colour ? 0.5f : 1;
    Patch seen = makePatch(box.width, box.height);
    const std::vector<uint8_t> kinds = sortPixels(fullThrough, box.width, box.height, 0.08f);
    for (int y = 0; y < box.height; ++y) {
        for (int x = 0; x < box.width; ++x) {
            const size_t i = size_t(y) * box.width + x;
            const float value = (plane[size_t(box.y + y) * width + box.x + x] - zero) / scale;
            seen.pixels[i] = std::clamp((value - white[i]) / std::max(through[i], 0.02f), lowest, highest);
        }
    }
    Patch filled = seen;
    // Differences in colour are smaller numbers than differences in brightness.
    fillIn(filled, kinds, colour ? 500 : 130);
    smoothMarked(filled, kinds, 3);
    if (!colour) removeGhost(seen, filled, kinds, fullThrough, std::max(6, width / 70));
    for (int y = 0; y < box.height; ++y) {
        for (int x = 0; x < box.width; ++x) {
            const size_t i = size_t(y) * box.width + x;
            if (kinds[i] == kClear && through[i] > 0.998f) continue;
            float trust = 1;
            if (kinds[i] != kClear) {
                // The more of the picture shows through, the more we trust it.
                // Colour is stored too coarsely to trust near a thin line.
                const float clear = through[i] * through[i];
                const float doubt = kinds[i] == kBeside ? 0.35f : kinds[i] == kEdge ? 1.0f : 0.3f;
                trust = colour ? 0 : clear / (clear + doubt);
            }
            const float value = filled.pixels[i] + trust * (seen.pixels[i] - filled.pixels[i]);
            plane[size_t(box.y + y) * width + box.x + x] =
                uint8_t(std::clamp(std::lround(value * scale + zero), 0L, 255L));
        }
    }
}

// Where the picture around the watermark is plain, such as black bars or a flat
// colour, there is no detail to bring back. What is left there is only noise,
// too faint to notice on a dim screen but visible on a bright one. So those
// areas are given the plain colour of the picture around them.
//
// This is decided for small tiles, and blended between them. Returns which pixels were settled this way.
std::vector<uint8_t> smoothPlainAreas(uint8_t* plane, int width, const Box& box, const std::vector<float>& fullThrough,
                                      int tile, double unit) {
    const int across = (box.width + tile - 1) / tile, down = (box.height + tile - 1) / tile;
    const auto value = [&](int x, int y) -> uint8_t& { return plane[size_t(box.y + y) * width + box.x + x]; };
    const auto open = [&](int x, int y) { return fullThrough[size_t(y) * box.width + x]; };
    std::vector<float> plain(size_t(across) * down), colour(plain.size());
    const int reach = std::max(8, int(44 * unit));

    for (int ty = 0; ty < down; ++ty) {
        for (int tx = 0; tx < across; ++tx) {
            // Look at a square around this tile, and at a flat and a tall strip.
            // Next to a straight edge, a strip along it is plain when the square
            // is not.
            const int shapes[3][2] = {{1, 1}, {5, 0}, {0, 5}};
            float same = 0;
            int middle = 0;
            for (const auto& shape : shapes) {
                int seen[256] = {0}, count = 0;
                for (int y = std::max(0, (ty - shape[1]) * tile); y < std::min(box.height, (ty + shape[1] + 1) * tile); ++y) {
                    for (int x = std::max(0, (tx - shape[0]) * tile); x < std::min(box.width, (tx + shape[0] + 1) * tile); ++x) {
                        if (open(x, y) < 0.9f) continue;
                        ++seen[value(x, y)];
                        ++count;
                    }
                }
                if (count < 12) continue;
                int usual = 0;
                for (int total = seen[0]; total * 2 < count; total += seen[usual]) ++usual;
                int close = 0;
                for (int v = std::max(0, usual - 5); v <= std::min(255, usual + 5); ++v) close += seen[v];
                const float enough = &shape == &shapes[0] ? 0.75f : 0.9f;
                const float plainness = std::clamp((float(close) / count - enough) / (0.92f - enough + 0.05f), 0.0f, 1.0f);
                if (plainness > same) {
                    same = plainness;
                    middle = usual;
                }
                if (same >= 1) break;
            }
            if (same <= 0) continue;

            // The exact colour comes from further out, clear of the watermark.
            int far[11] = {0}, found = 0;
            const int cx = tx * tile + tile / 2, cy = ty * tile + tile / 2;
            for (int y = std::max(0, cy - reach); y < std::min(box.height, cy + reach); y += 2) {
                for (int x = std::max(0, cx - reach); x < std::min(box.width, cx + reach); x += 2) {
                    const int offset = int(value(x, y)) - middle + 5;
                    if (open(x, y) < 0.997f || offset < 0 || offset > 10) continue;
                    ++far[offset];
                    ++found;
                }
            }
            if (found < 20) continue;
            plain[size_t(ty) * across + tx] = same;
            int half = 0;
            for (int total = far[0]; total * 2 < found; total += far[half]) ++half;
            colour[size_t(ty) * across + tx] = float(middle - 5 + half);
        }
    }

    std::vector<uint8_t> settled(size_t(box.width) * box.height), before(settled.size());
    for (int y = 0; y < box.height; ++y) std::copy_n(&value(0, y), box.width, before.begin() + long(y) * box.width);
    // Real detail is more than a lone speck: its neighbours differ as well.
    const auto isDetail = [&](int x, int y, float base) {
        int different = 0;
        for (int yy = std::max(0, y - 1); yy <= std::min(box.height - 1, y + 1); ++yy) {
            for (int xx = std::max(0, x - 1); xx <= std::min(box.width - 1, x + 1); ++xx) {
                different += open(xx, yy) > 0.9f && std::abs(before[size_t(yy) * box.width + xx] - base) > 7;
            }
        }
        return different >= 4;
    };
    for (int y = 0; y < box.height; ++y) {
        for (int x = 0; x < box.width; ++x) {
            const float fx = (x + 0.5f) / tile - 0.5f, fy = (y + 0.5f) / tile - 0.5f;
            const int x0 = int(std::floor(fx)), y0 = int(std::floor(fy));
            float weight = 0, mixed = 0;
            for (int cornerY = 0; cornerY < 2; ++cornerY) {
                for (int cornerX = 0; cornerX < 2; ++cornerX) {
                    const int tx = std::clamp(x0 + cornerX, 0, across - 1), ty = std::clamp(y0 + cornerY, 0, down - 1);
                    // Do not let a colour spread across the edge of a picture.
                    if (std::abs(colour[size_t(ty) * across + tx] - value(x, y)) > 40) continue;
                    const float part = (cornerX ? fx - x0 : 1 - fx + x0) * (cornerY ? fy - y0 : 1 - fy + y0) *
                                       plain[size_t(ty) * across + tx];
                    weight += part;
                    mixed += part * colour[size_t(ty) * across + tx];
                }
            }
            if (weight <= 0) continue;
            uint8_t& pixel = value(x, y);
            mixed /= weight;
            if (open(x, y) > 0.9f && std::abs(pixel - mixed) > 7 && isDetail(x, y, mixed)) continue;
            pixel = uint8_t(std::clamp(std::lround(pixel + weight * (mixed - pixel)), 0L, 255L));
            settled[size_t(y) * box.width + x] = weight > 0.9f;
        }
    }
    return settled;
}

// While the logo is growing we cannot tell its exact shape. But the frame just
// before it had none, so that piece of picture is carried forward, following
// any small movement of the camera. Returns false if the scene has changed.
bool carryForward(const std::vector<uint8_t>& before, uint8_t* picture, int width, int height, const Box& hole, double unit) {
    if (before.empty()) return false;
    const int ring = std::max(4, int(14 * unit)), reach = 4;
    const Box area = {hole.x - ring, hole.y - ring, hole.width + 2 * ring, hole.height + 2 * ring};
    if (area.x < reach || area.y < reach || area.x + area.width + reach > width || area.y + area.height + reach > height) {
        return false;
    }
    double best = 1e18;
    Offset move;
    for (int dy = -reach; dy <= reach; ++dy) {
        for (int dx = -reach; dx <= reach; ++dx) {
            double total = 0;
            int counted = 0;
            for (int y = area.y; y < area.y + area.height; ++y) {
                for (int x = area.x; x < area.x + area.width; ++x) {
                    if (x >= hole.x && x < hole.x + hole.width && y >= hole.y && y < hole.y + hole.height) continue;
                    total += std::abs(int(picture[size_t(y) * width + x]) - int(before[size_t(y + dy) * width + x + dx]));
                    ++counted;
                }
            }
            total /= counted;
            if (dx != 0 || dy != 0) total += 0.05;  // prefer standing still
            if (total < best) {
                best = total;
                move = {dx, dy};
            }
        }
    }
    if (best > 6) return false;
    for (int y = hole.y; y < hole.y + hole.height; ++y) {
        std::copy_n(before.begin() + long(size_t(y + move.y) * width + hole.x + move.x), hole.width,
                    picture + size_t(y) * width + hole.x);
    }
    const size_t full = size_t(width) * height;
    for (size_t start : {full, full + full / 4}) {
        for (int y = hole.y / 2; y < (hole.y + hole.height) / 2; ++y) {
            for (int x = hole.x / 2; x < (hole.x + hole.width) / 2; ++x) {
                const int fromX = x + int(std::lround(move.x / 2.0)), fromY = y + int(std::lround(move.y / 2.0));
                picture[start + size_t(y) * (width / 2) + x] = before[start + size_t(fromY) * (width / 2) + fromX];
            }
        }
    }
    return true;
}

// Right beside a black bar, the first rows of the picture are a little darker,
// because the line between them is soft. How much darker is measured beside the
// letters, and used for what was under them.
void softenEdge(uint8_t* plane, int width, const Box& part, const std::vector<float>& fullThrough, bool atTop, float zero) {
    constexpr int kSoft = 2, kInside = 4;
    if (part.height <= kInside) return;
    for (int i = 0; i < kSoft; ++i) {
        const int y = atTop ? i : part.height - 1 - i, inner = atTop ? kInside : part.height - 1 - kInside;
        uint8_t* const row = &plane[size_t(part.y + y) * width + part.x];
        const uint8_t* const further = &plane[size_t(part.y + inner) * width + part.x];
        const auto clear = [&](int x) { return fullThrough[size_t(y) * part.width + x] > 0.997f; };
        double match = 0, size = 0;
        for (int x = 0; x < part.width; ++x) {
            if (!clear(x)) continue;
            match += (row[x] - zero) * (further[x] - zero);
            size += double(further[x] - zero) * (further[x] - zero);
        }
        if (size < 1) continue;
        const double dark = std::clamp(match / size, 0.0, 1.0);
        for (int x = 0; x < part.width; ++x) {
            if (!clear(x)) row[x] = uint8_t(std::clamp(std::lround(zero + dark * (further[x] - zero)), 0L, 255L));
        }
    }
}

Box joined(const Box& a, const Box& b) {
    if (a.width == 0 || a.height == 0) return b;
    if (b.width == 0 || b.height == 0) return a;
    const int x = std::min(a.x, b.x), y = std::min(a.y, b.y);
    return {x, y, std::max(a.x + a.width, b.x + b.width) - x, std::max(a.y + a.height, b.y + b.height) - y};
}

}  // namespace

std::vector<Mask> removeWatermark(const Watermark& watermark, size_t frame, uint8_t* picture, int width, int height,
                                  std::vector<uint8_t>& before) {
    std::vector<Mask> guesses;
    if (watermark.spotAtFrame.empty()) return guesses;
    const double unit = width / kDesignWidth, rate = watermark.frameRate, seconds = frame / rate;
    const size_t last = watermark.spotAtFrame.size() - 1;
    const int current = watermark.spotAtFrame[std::min(frame, last)];
    // Remember the latest clean frame for as long as the logo is growing.
    const auto remember = [&] {
        if (seconds < kLogoSettled) before.assign(picture, picture + size_t(width) * height * 3 / 2);
    };
    if (seconds < kLogoAppears) {
        remember();
        return guesses;
    }

    // How strong the watermark should be: it fades out and in around a switch.
    double nearest = 1e9;
    for (size_t change : watermark.switches) nearest = std::min(nearest, std::abs(double(frame) - double(change)));
    const bool fading = nearest <= kFadeSeconds * rate;
    const float usual = float(std::clamp(nearest / (rate / 3), 0.0, 1.0));

    for (int side = 0; side < 2; ++side) {
        if (side != current && !fading) continue;
        const WatermarkSpot& spot = watermark.spots[side];
        const float expected = side == current ? usual : 0;
        const bool pink = seconds > kPinkStarts && seconds < kPinkEnds;
        const bool logoArriving = seconds < kLogoSettled;
        const bool textShown = seconds >= kTextAppears;
        const bool songShown = watermark.hasSongName && textShown && side == watermark.spotAtFrame.front() &&
                               (watermark.switches.empty() || frame < watermark.switches.front() + kFadeSeconds * rate);

        const int slide = int(std::ceil((kSlide + 6) * unit));
        Box box = joined(spot.logo.box, spot.handle.box);
        if (songShown) box = joined(box, joined(spot.song.box, spot.songArea));
        if (textShown && seconds < kTextSettled) box.height += slide;
        // Leave a margin so there is real picture on every side, and start on
        // an even pixel because the colour planes are half size.
        const int room = int(std::ceil(20 * unit)) + 2;
        box = clip({(box.x - room) & ~1, (box.y - room) & ~1, (box.width + 2 * room + 3) & ~1,
                    (box.height + 2 * room + 3) & ~1}, width, height);
        if (box.width == 0 || box.height == 0) continue;

        Cover cover = {box, std::vector<float>(size_t(box.width) * box.height),
                       std::vector<float>(size_t(box.width) * box.height, 1.0f),
                       std::vector<float>(size_t(box.width) * box.height, 1.0f)};
        const auto addMeasured = [&](const Layer& layer) {
            if (layer.empty()) return;
            int down = 0;
            float guess = expected;
            if (seconds < kTextSettled && &layer != &spot.logo) {
                // Sliding in: look for it near where it usually is by now.
                guess = float(std::clamp((seconds - 0.8) / 0.2, 0.0, 1.0));
                const int usualDown = int(std::lround(std::clamp(1 - (seconds - 0.867) / 0.2, 0.0, 1.0) * kSlide * unit));
                down = usualDown;
                float best = 0.15f;
                for (int d = std::max(0, usualDown - int(7 * unit)); d <= usualDown + int(7 * unit); ++d) {
                    const float match = matchAt(layer, d, picture, width, height);
                    if (match > best) {
                        best = match;
                        down = d;
                    }
                }
            }
            float strength = measureStrength(layer, down, guess, picture, width, height);
            if (strength > 0.9f) strength = 1;
            if (strength > 0.03f) addLayer(cover, layer, down, strength);
        };

        Box carried;
        if (logoArriving) {
            const int inset = int(15 * unit);
            const Box& logo = spot.logo.box;
            const Box hole = clip({(logo.x + inset) & ~1, (logo.y + inset) & ~1, (logo.width - 2 * inset + 1) & ~1,
                                   (logo.height - 2 * inset + 1) & ~1}, width, height);
            carried = carryForward(before, picture, width, height, hole, unit) ? hole : Box();
            if (carried.width == 0) {
                for (int y = 0; y < hole.height; ++y) {
                    for (int x = 0; x < hole.width; ++x) {
                        const size_t i = size_t(hole.y + y - box.y) * box.width + hole.x + x - box.x;
                        cover.through[i] = cover.fullThrough[i] = 0;
                    }
                }
            }
        } else if (pink && !fading) {
            addSolid(cover, spot.logo);
        } else {
            addMeasured(spot.logo);
        }
        if (textShown) addMeasured(spot.handle);
        if (songShown && !spot.song.empty()) {
            addMeasured(spot.song);
        } else if (songShown) {
            // A scrolling name moves, so its letters are found in every frame.
            Box area = spot.songArea;
            const bool arriving = seconds < kTextSettled;
            if (arriving) area.height = std::min(height - area.y, area.height + slide);
            std::vector<uint8_t> marks = thinBrightStrokes(picture, width, area, unit, arriving ? 5 : 12);
            grow(marks, area.width, area.height, std::max(1, int(std::lround(2 * unit))));
            for (int y = 0; y < area.height; ++y) {
                for (int x = 0; x < area.width; ++x) {
                    if (!marks[size_t(y) * area.width + x]) continue;
                    const int cx = area.x + x - box.x, cy = area.y + y - box.y;
                    if (cx >= 0 && cy >= 0 && cx < box.width && cy < box.height) {
                        cover.through[size_t(cy) * box.width + cx] = 0;
                        cover.fullThrough[size_t(cy) * box.width + cx] = 0;
                    }
                }
            }
        }

        // The bars and the picture are worked out apart, or the straight line
        // between them would get smeared.
        Mask guess = {box, std::vector<uint8_t>(cover.white.size())};
        const auto eachPart = [&](const Box& whole, int smaller, const auto& action) {
            const int ends[] = {whole.y, std::clamp((watermark.bars.top + smaller - 1) / smaller, whole.y, whole.y + whole.height),
                                std::clamp(watermark.bars.bottom / smaller, whole.y, whole.y + whole.height), whole.y + whole.height};
            for (int i = 0; i < 3; ++i) {
                const Box part = {whole.x, ends[i], whole.width, ends[i + 1] - ends[i]};
                if (part.height > 0) action(part, size_t(part.y - whole.y) * whole.width, size_t(part.height) * whole.width, i == 1);
            }
        };
        const auto rows = [](const std::vector<float>& from, size_t start, size_t size) {
            return std::vector<float>(from.begin() + long(start), from.begin() + long(start + size));
        };
        const auto softRow = [&](int y) {
            return (watermark.bars.top > 0 && y < watermark.bars.top + 2) || (watermark.bars.bottom < height && y >= watermark.bars.bottom - 2);
        };
        const auto softenEdges = [&](uint8_t* plane, int across, const Box& part, const std::vector<float>& full, int smaller, bool inPicture) {
            if (!inPicture) return;
            const float zero = smaller == 1 ? 16 : 128;
            if (watermark.bars.top > 0 && part.y == (watermark.bars.top + smaller - 1) / smaller) softenEdge(plane, across, part, full, true, zero);
            if (watermark.bars.bottom < height && part.y + part.height == watermark.bars.bottom / smaller) softenEdge(plane, across, part, full, false, zero);
        };
        eachPart(box, 1, [&](const Box& part, size_t start, size_t size, bool inPicture) {
            const std::vector<float> full = rows(cover.fullThrough, start, size);
            uncover(picture, width, part, rows(cover.white, start, size), rows(cover.through, start, size), full, false);
            const std::vector<uint8_t> kinds = sortPixels(full, part.width, part.height, 0.08f);
            const std::vector<uint8_t> plain = smoothPlainAreas(picture, width, part, full, 8, unit);
            for (size_t i = 0; i < size; ++i) guess.pixels[start + i] = inPicture && kinds[i] != kClear && !plain[i] && !softRow(part.y + int(i) / part.width);
            softenEdges(picture, width, part, full, 1, inPicture);
        });
        // What was carried forward may lag behind a moving picture.
        for (int y = carried.y; y < carried.y + carried.height; ++y) {
            std::fill_n(guess.pixels.begin() + long(y - box.y) * box.width + carried.x - box.x, carried.width, uint8_t(1));
        }
        guesses.push_back(std::move(guess));

        // The colour planes are half as wide and half as tall. White has no
        // colour, so it only makes the colours weaker.
        const Box small = {box.x / 2, box.y / 2, box.width / 2, box.height / 2};
        const auto halved = [&](const std::vector<float>& from) {
            std::vector<float> to(size_t(small.width) * small.height);
            for (int y = 0; y < small.height; ++y) {
                for (int x = 0; x < small.width; ++x) {
                    const size_t i = size_t(2 * y) * box.width + 2 * x;
                    to[size_t(y) * small.width + x] =
                        (from[i] + from[i + 1] + from[i + box.width] + from[i + box.width + 1]) / 4;
                }
            }
            return to;
        };
        const std::vector<float> none(size_t(small.width) * small.height);
        const std::vector<float> through = halved(cover.through), fullThrough = halved(cover.fullThrough);
        const size_t full = size_t(width) * height;
        for (uint8_t* plane : {picture + full, picture + full + full / 4}) {
            eachPart(small, 2, [&](const Box& part, size_t start, size_t size, bool inPicture) {
                const std::vector<float> full = rows(fullThrough, start, size);
                uncover(plane, width / 2, part, rows(none, start, size), rows(through, start, size), full, true);
                smoothPlainAreas(plane, width / 2, part, full, 4, unit / 2);
                softenEdges(plane, width / 2, part, full, 2, inPicture);
            });
        }
    }
    remember();
    return guesses;
}

bool eachFrameAlone(const Watermark& watermark, size_t frame) {
    return frame / watermark.frameRate >= kLogoSettled;
}

std::vector<Box> watermarkAreas(const Watermark& watermark, size_t frame, int width, int height) {
    std::vector<Box> areas;
    if (watermark.spotAtFrame.empty()) return areas;
    const double unit = width / kDesignWidth, seconds = frame / watermark.frameRate;
    const int current = watermark.spotAtFrame[std::min(frame, watermark.spotAtFrame.size() - 1)];
    double nearest = 1e9;
    for (size_t change : watermark.switches) nearest = std::min(nearest, std::abs(double(frame) - double(change)));
    const bool fading = nearest <= kFadeSeconds * watermark.frameRate;

    // The part of a layer that has any white in it.
    const auto inked = [](const Layer& layer) {
        int left = layer.box.width, right = 0, top = layer.box.height, bottom = 0;
        for (int y = 0; y < layer.box.height; ++y) {
            for (int x = 0; x < layer.box.width; ++x) {
                if (layer.white[size_t(y) * layer.box.width + x] < 0.05f) continue;
                left = std::min(left, x);
                right = std::max(right, x + 1);
                top = std::min(top, y);
                bottom = std::max(bottom, y + 1);
            }
        }
        return right > left ? Box{layer.box.x + left, layer.box.y + top, right - left, bottom - top} : Box();
    };
    for (int side = 0; side < 2; ++side) {
        if (side != current && !fading) continue;
        const WatermarkSpot& spot = watermark.spots[side];
        Box area = joined(inked(spot.logo), inked(spot.handle));
        if (watermark.hasSongName && side == watermark.spotAtFrame.front() &&
            (watermark.switches.empty() || frame < watermark.switches.front() + kFadeSeconds * watermark.frameRate)) {
            area = joined(area, spot.songArea);
        }
        // At the start, the letters slide up from a little lower.
        if (seconds < kTextSettled) area.height += int(kSlide * unit);
        const int room = int(std::ceil(8 * unit));
        areas.push_back(clip({area.x - room, area.y - room, area.width + 2 * room, area.height + 2 * room}, width, height));
    }
    return areas;
}

}  // namespace storylab
