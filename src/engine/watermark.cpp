#include "engine/watermark.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <numeric>

// How the watermark is found
//
// Instagram draws its logo with the creator's handle underneath, in one of two
// places: right of centre near the top, or left of centre lower down. It
// starts on the right and swaps sides every few seconds with a quick fade.
//
//   1. We know exactly what the logo looks like and how far across it sits, so
//      we slide a drawing of it down both sides and see where it fits best.
//   2. For every frame, the side where the logo fits better is the one in use.
//   3. The handle is different for every creator. Its letters stay bright while
//      the video behind them changes, so a pixel that is bright in nearly every
//      frame belongs to a letter. The same handle appears in both places, so
//      the two are lined up and must agree.
//
// Only the pixels of the letters and lines are filled in, not a whole box, so
// as much of the real picture as possible is kept.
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

constexpr double kFadeSeconds = 0.45;     // a side switch, with some room to spare

// At the start, the logo pops up first. Then the handle and song name slide up.
constexpr double kLogoSettled = 0.55;
constexpr double kTextAppears = 0.7;
constexpr double kTextSettled = 1.25;
constexpr double kSlide = 30;  // how far they slide

double lengthOf(double x, double y) { return std::sqrt(x * x + y * y); }

// True if a point is on the logo's lines. The point is measured from the
// centre of the logo, and "grow" makes the lines thicker.
bool onLogo(double x, double y, double grow) {
    const double corner = 18;
    const double outsideX = std::max(std::abs(x) - (kLogoHalf - corner), 0.0);
    const double outsideY = std::max(std::abs(y) - (kLogoHalf - corner), 0.0);
    const double inside = std::max(std::abs(x), std::abs(y)) - (kLogoHalf - corner);
    const double edge = (outsideX > 0 || outsideY > 0 ? lengthOf(outsideX, outsideY) : inside) - corner;
    if (edge <= grow && edge >= -6.5 - grow) return true;               // rounded square
    const double ring = lengthOf(x, y);
    if (ring <= 17 + grow && ring >= 10.5 - grow) return true;          // circle
    return lengthOf(x - 17.5, y + 17.5) <= 4.5 + grow;                  // dot
}

// A small grayscale picture.
struct Patch {
    int width = 0, height = 0;
    std::vector<float> pixels;
    float& at(int x, int y) { return pixels[size_t(y) * width + x]; }
    float at(int x, int y) const { return pixels[size_t(y) * width + x]; }
};

Patch makePatch(int width, int height) { return {width, height, std::vector<float>(size_t(width) * height)}; }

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
    const size_t step = std::max<size_t>(1, strips.size() / 100);
    const int rows = strips.front().height - logo.size;
    for (int up = 0; up <= rows; ++up) {
        for (int left = 0; left <= 2 * kStripMargin; ++left) {
            float total = 0;
            int counted = 0;
            for (size_t i = 0; i < strips.size(); i += step, ++counted) total += fit(logo, strips[i], left, up);
            if (total / counted > best.score) best = {left, up, total / counted};
        }
    }
    return best;
}

// Chooses the side for every frame. Changing sides costs something, so one
// odd frame does not cause a switch.
std::vector<uint8_t> chooseSides(const std::vector<float> (&scores)[2]) {
    const size_t count = scores[0].size();
    const float switchCost = 6;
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

Box clip(Box box, int width, int height) {
    const int right = std::clamp(box.x + box.width, 0, width), bottom = std::clamp(box.y + box.height, 0, height);
    box.x = std::clamp(box.x, 0, width);
    box.y = std::clamp(box.y, 0, height);
    box.width = right - box.x;
    box.height = bottom - box.y;
    return box;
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

// The value each pixel stays above in 9 frames out of 10.
Patch steadyBrightness(const std::vector<const std::vector<uint8_t>*>& frames, int width, int height, const Box& box) {
    Patch steady = makePatch(box.width, box.height);
    std::vector<uint8_t> values(frames.size());
    for (int y = 0; y < box.height; ++y) {
        for (int x = 0; x < box.width; ++x) {
            for (size_t i = 0; i < frames.size(); ++i) {
                values[i] = pixelAt(*frames[i], width, height, box.x + x, box.y + y);
            }
            const auto tenth = values.begin() + long(values.size() / 10);
            std::nth_element(values.begin(), tenth, values.end());
            steady.at(x, y) = *tenth;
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

// Makes every marked area bigger by "reach" pixels in all directions.
void grow(std::vector<uint8_t>& marks, int width, int height, int reach) {
    std::vector<uint8_t> result(marks.size());
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            if (!marks[size_t(y) * width + x]) continue;
            for (int yy = std::max(0, y - reach); yy <= std::min(height - 1, y + reach); ++yy) {
                for (int xx = std::max(0, x - reach); xx <= std::min(width - 1, x + reach); ++xx) {
                    result[size_t(yy) * width + xx] = 1;
                }
            }
        }
    }
    marks.swap(result);
}

// Marks tiny gaps between marked areas too, so no stray specks are left.
void closeGaps(std::vector<uint8_t>& marks, int width, int height, int reach) {
    const auto flip = [&marks] { for (uint8_t& mark : marks) mark = !mark; };
    grow(marks, width, height, reach);
    flip();
    grow(marks, width, height, reach);
    flip();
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

WatermarkSpot makeSpot(int side, double x, double y, const std::vector<uint8_t>& letters, const Box& text, double unit,
                       int width, int height) {
    // The box holds the logo, the handle, and room for the handle to slide in.
    const int slide = int(std::lround(kSlide * unit));
    const int left = std::min(text.x, int(x - (kLogoHalf + 6) * unit));
    const int right = std::max(text.x + text.width, int(x + (kLogoHalf + 6) * unit) + 1);
    const int upper = int(y - (kLogoHalf + 6) * unit);
    const Box box = clip({left, upper, right - left, text.y + text.height + slide - upper}, width, height);

    WatermarkSpot spot;
    spot.shape = {box, std::vector<uint8_t>(size_t(box.width) * box.height)};
    spot.logoArriving = spot.logo = spot.textArriving = spot.shape;
    const double spare = std::max(2.5, 2 / unit);
    for (int yy = 0; yy < box.height; ++yy) {
        for (int xx = 0; xx < box.width; ++xx) {
            const double dx = (box.x + xx + 0.5 - x) / unit, dy = (box.y + yy + 0.5 - y) / unit;
            const size_t i = size_t(yy) * box.width + xx;
            spot.shape.pixels[i] = spot.logo.pixels[i] = spot.textArriving.pixels[i] = onLogo(dx, dy, spare);
            spot.logoArriving.pixels[i] = std::max(std::abs(dx), std::abs(dy)) <= kLogoHalf + 3;
        }
    }
    for (int ty = 0; ty < text.height; ++ty) {
        for (int tx = 0; tx < text.width; ++tx) {
            if (!letters[size_t(ty) * text.width + tx]) continue;
            const int xx = text.x + tx - box.x;
            for (int down = 0; down <= slide; ++down) {
                const int yy = text.y + ty + down - box.y;
                if (xx < 0 || yy < 0 || xx >= box.width || yy >= box.height) continue;
                const size_t i = size_t(yy) * box.width + xx;
                if (down == 0) spot.shape.pixels[i] = 1;
                spot.textArriving.pixels[i] = 1;
            }
        }
    }
    closeGaps(spot.shape.pixels, box.width, box.height, std::max(1, int(std::lround(2 * unit))));
    Box song = textBox(side, x, y, kSongTop, kSongBottom, unit);
    // The song name scrolls inside a window about 310 design pixels wide.
    const int window = int(std::lround(330 * unit));
    if (side == 0) song.x += song.width - window;
    song.width = window;
    spot.songName = clip(song, width, height);
    return spot;
}

}  // namespace

std::optional<Watermark> findWatermark(const FrameSource& source) {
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
        if (n % sampleStep == 0) samples.emplace_back(n, frame);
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
    double total = 0;
    for (size_t i = 0; i < count; ++i) total += scores[watermark.spotAtFrame[i]][i];
    if (total / count < 0.3) return std::nullopt;
    for (size_t i = 1; i < count; ++i) {
        if (watermark.spotAtFrame[i] != watermark.spotAtFrame[i - 1]) watermark.switches.push_back(i);
    }

    // Group the sample frames by side, leaving out fades and the arrival.
    std::vector<const std::vector<uint8_t>*> steadyFrames[2];
    const double fade = kFadeSeconds * source.frameRate;
    for (const auto& [n, picture] : samples) {
        bool settled = n > kTextSettled * source.frameRate;
        for (size_t change : watermark.switches) settled = settled && std::abs(double(n) - double(change)) > fade;
        if (settled) steadyFrames[watermark.spotAtFrame[n]].push_back(&picture);
    }

    double x[2], y[2];
    Box text[2];
    Patch steady[2];
    for (int side = 0; side < 2; ++side) {
        const double toPixels = kStripUnit * unit;
        x[side] = kLogoAcross[side] * unit + (places[side].left - kStripMargin) * toPixels;
        y[side] = (places[side].up + logo.size / 2.0) * toPixels;
        text[side] = textBox(side, x[side], y[side], kTextTop, kTextBottom, unit);
        if (!steadyFrames[side].empty()) steady[side] = steadyBrightness(steadyFrames[side], width, height, text[side]);
    }

    std::vector<uint8_t> letters[2];
    const bool both = steadyFrames[0].size() >= 5 && steadyFrames[1].size() >= 5;
    const Alignment alignment = both ? alignHandles(steady[0], steady[1], unit) : Alignment();
    if (alignment.score > 0.3) {
        // A letter must be bright in both places.
        Patch agreed = makePatch(steady[1].width, steady[1].height);
        for (int yy = 0; yy < agreed.height; ++yy) {
            for (int xx = 0; xx + alignment.shift < agreed.width; ++xx) {
                agreed.at(xx, yy) = std::min(steady[1].at(xx, yy), steady[0].at(xx + alignment.shift, yy));
            }
        }
        letters[1] = findLetters(agreed, unit);
        letters[0].assign(letters[1].size(), 0);
        for (int yy = 0; yy < agreed.height; ++yy) {
            for (int xx = 0; xx + alignment.shift < agreed.width; ++xx) {
                const size_t row = size_t(yy) * agreed.width;
                letters[0][row + xx + alignment.shift] = letters[1][row + xx];
            }
        }
    } else {
        for (int side = 0; side < 2; ++side) {
            if (steadyFrames[side].empty()) {
                letters[side].assign(size_t(text[side].width) * text[side].height, 0);
            } else {
                letters[side] = findLetters(steady[side], unit);
            }
        }
    }

    for (int side = 0; side < 2; ++side) {
        grow(letters[side], text[side].width, text[side].height, std::max(2, int(std::lround(3 * unit))));
        watermark.spots.push_back(makeSpot(side, x[side], y[side], letters[side], text[side], unit, width, height));
    }

    // A song name is a line of thin bright strokes that is there in most frames
    // before the first switch, and gone from the same place afterwards.
    const size_t firstSwitch = watermark.switches.empty() ? count : watermark.switches.front();
    const int firstSide = watermark.spotAtFrame.front();
    std::vector<double> before, after;
    for (const auto& [n, picture] : samples) {
        if (n < kTextSettled * source.frameRate) continue;
        const Box& box = watermark.spots[firstSide].songName;
        if (box.width == 0 || box.height == 0) break;
        (n < firstSwitch ? before : after).push_back(share(thinBrightStrokes(picture.data(), width, box, unit)));
    }
    if (!before.empty()) {
        std::nth_element(before.begin(), before.begin() + long(before.size() / 5), before.end());
        watermark.hasSongName = before[before.size() / 5] > 0.10;
    }
    return watermark;
}

namespace {

// Fills in the marked pixels. From each one we look both ways along eight
// lines until we meet real picture. Where the two ends of a line look alike,
// the line most likely runs along an edge or across a plain area, so it counts
// for much more. This keeps edges sharp where a simple blur would smear them.
void fillIn(uint8_t* plane, int width, int height, const Box& box, const std::vector<uint8_t>& marks) {
    const int directions[8][2] = {{1, 0}, {0, 1}, {1, 1}, {1, -1}, {2, 1}, {2, -1}, {1, 2}, {1, -2}};
    const auto marked = [&](int x, int y) {
        const int bx = x - box.x, by = y - box.y;
        return bx >= 0 && by >= 0 && bx < box.width && by < box.height && marks[size_t(by) * box.width + bx];
    };
    const auto inside = [&](int x, int y) { return x >= 0 && y >= 0 && x < width && y < height; };

    struct End {
        bool found = false;
        float value = 0;
        float distance = 0;
    };
    const auto look = [&](int x, int y, int dx, int dy) {
        End end;
        int steps = 0;
        do {
            x += dx;
            y += dy;
            ++steps;
        } while (inside(x, y) && marked(x, y));
        if (!inside(x, y)) return end;
        end.found = true;
        end.distance = float(steps * lengthOf(dx, dy));
        // Average with the next pixel along, so that noise matters less.
        end.value = plane[size_t(y) * width + x];
        const int nx = x + dx, ny = y + dy;
        if (inside(nx, ny) && !marked(nx, ny)) end.value = (end.value + plane[size_t(ny) * width + nx]) / 2;
        return end;
    };

    std::vector<std::pair<size_t, uint8_t>> filled;
    for (int by = 0; by < box.height; ++by) {
        for (int bx = 0; bx < box.width; ++bx) {
            if (!marks[size_t(by) * box.width + bx]) continue;
            const int x = box.x + bx, y = box.y + by;
            float total = 0, weights = 0;
            for (const auto& direction : directions) {
                const End one = look(x, y, direction[0], direction[1]);
                const End two = look(x, y, -direction[0], -direction[1]);
                float value = 0, weight = 0;
                if (one.found && two.found) {
                    const float length = one.distance + two.distance;
                    value = (one.value * two.distance + two.value * one.distance) / length;
                    const float cost = length * (1 + std::abs(one.value - two.value) / 6);
                    weight = 1 / (cost * cost);
                } else if (one.found || two.found) {
                    const End& end = one.found ? one : two;
                    value = end.value;
                    weight = 0.02f / (end.distance * end.distance);
                }
                total += value * weight;
                weights += weight;
            }
            if (weights > 0) {
                filled.emplace_back(size_t(y) * width + x, uint8_t(std::clamp(std::lround(total / weights), 0L, 255L)));
            }
        }
    }
    for (const auto& [i, value] : filled) plane[i] = value;
}

void fillInAllPlanes(const Mask& mask, uint8_t* picture, int width, int height) {
    if (mask.box.width == 0 || mask.box.height == 0) return;
    fillIn(picture, width, height, mask.box, mask.pixels);

    // The colour planes are half as wide and half as tall.
    const int x0 = mask.box.x / 2, y0 = mask.box.y / 2;
    const Box small = {x0, y0, (mask.box.x + mask.box.width + 1) / 2 - x0, (mask.box.y + mask.box.height + 1) / 2 - y0};
    std::vector<uint8_t> marks(size_t(small.width) * small.height);
    for (int y = 0; y < mask.box.height; ++y) {
        for (int x = 0; x < mask.box.width; ++x) {
            if (!mask.pixels[size_t(y) * mask.box.width + x]) continue;
            marks[size_t((mask.box.y + y) / 2 - y0) * small.width + (mask.box.x + x) / 2 - x0] = 1;
        }
    }
    grow(marks, small.width, small.height, 1);  // colour bleeds a little further
    const size_t full = size_t(width) * height;
    fillIn(picture + full, width / 2, height / 2, small, marks);
    fillIn(picture + full + full / 4, width / 2, height / 2, small, marks);
}

}  // namespace

void removeWatermark(const Watermark& watermark, size_t frame, uint8_t* picture, int width, int height) {
    if (watermark.spotAtFrame.empty()) return;
    const double unit = width / kDesignWidth;
    const size_t last = watermark.spotAtFrame.size() - 1;
    const int side = watermark.spotAtFrame[std::min(frame, last)];
    const double rate = watermark.frameRate;

    bool use[2] = {side == 0, side == 1};
    for (size_t change : watermark.switches) {
        if (std::abs(double(frame) - double(change)) <= kFadeSeconds * rate) use[0] = use[1] = true;
    }
    const size_t firstSwitch = watermark.switches.empty() ? last + 1 : watermark.switches.front();
    const double seconds = frame / rate;
    if (watermark.hasSongName && seconds >= kTextAppears && frame < firstSwitch + kFadeSeconds * rate) {
        // The song name moves, so its letters are found again in every frame.
        // While it slides in it is fainter and lower down.
        Box box = watermark.spots[watermark.spotAtFrame.front()].songName;
        const bool arriving = seconds < kTextSettled;
        if (arriving) box.height = std::min(height - box.y, box.height + int(kSlide * unit));
        Mask song = {box, thinBrightStrokes(picture, width, box, unit, arriving ? 5 : 14)};
        grow(song.pixels, box.width, box.height, std::max(2, int(std::lround(3 * unit))));
        fillInAllPlanes(song, picture, width, height);
    }
    for (int s = 0; s < 2; ++s) {
        if (!use[s]) continue;
        const WatermarkSpot& spot = watermark.spots[s];
        const Mask& mask = seconds < kLogoSettled   ? spot.logoArriving
                           : seconds < kTextAppears ? spot.logo
                           : seconds < kTextSettled ? spot.textArriving
                                                    : spot.shape;
        fillInAllPlanes(mask, picture, width, height);
    }
}

}  // namespace storylab
