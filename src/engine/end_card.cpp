#include "engine/end_card.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "engine/process.h"

// How the end card is recognised
//
// Instagram freezes the last frame of the reel, darkens it, and shows its logo
// and the creator's handle in the middle for about 3.9 seconds. Meanwhile the
// logo fades from white to pink and back to white. So we look for two things:
//
//   1. Everything around the middle is frozen for the last 3 to 5 seconds.
//   2. The logo spot turns colourful during that time and ends up white.
//
// Both must be true. A reel that simply ends on a still picture passes the
// first test but not the second, so it is left alone.

namespace storylab {

namespace {

constexpr int kSmallWidth = 180;       // frames are shrunk to this width first
constexpr double kSecondsToCheck = 8;  // only the end of the reel matters
constexpr double kShortestCard = 3.0;
constexpr double kLongestCard = 5.0;

struct Picture {
    int width = 0;
    int height = 0;
    const unsigned char* pixels = nullptr;  // red, green, blue, red, green, ...

    const unsigned char* at(int x, int y) const { return pixels + 3 * (y * width + x); }
};

// ffmpeg hands us small pictures one after another: "P6 180 320 255" + pixels.
std::vector<Picture> splitPictures(const std::string& data) {
    std::vector<Picture> pictures;
    size_t position = 0;
    while (position < data.size()) {
        Picture picture;
        int highest = 0;
        int headerLength = 0;
        const char* text = data.c_str() + position;
        if (std::sscanf(text, "P6 %d %d %d%n", &picture.width, &picture.height, &highest, &headerLength) != 3) break;
        position += static_cast<size_t>(headerLength) + 1;
        const size_t size = 3 * static_cast<size_t>(picture.width) * static_cast<size_t>(picture.height);
        if (position + size > data.size()) break;
        picture.pixels = reinterpret_cast<const unsigned char*>(data.data()) + position;
        pictures.push_back(picture);
        position += size;
    }
    return pictures;
}

// The middle of the picture, where the logo and handle are drawn. All
// distances are fractions of the width, for tall and wide videos alike.
bool isMiddle(const Picture& p, int x, int y) {
    const double across = (x - p.width / 2.0) / p.width;
    const double down = (y - p.height / 2.0) / p.width;
    return std::abs(across) < 0.40 && down > -0.17 && down < 0.17;
}

int brightness(const unsigned char* pixel) { return (pixel[0] + 2 * pixel[1] + pixel[2]) / 4; }

// True if two pictures are the same outside the middle, apart from the small
// noise that video compression adds.
bool sameSurroundings(const Picture& a, const Picture& b) {
    if (a.width != b.width || a.height != b.height) return false;
    long total = 0;
    int counted = 0;
    int changed = 0;
    for (int y = 0; y < a.height; ++y) {
        for (int x = 0; x < a.width; ++x) {
            if (isMiddle(a, x, y)) continue;
            const int difference = std::abs(brightness(a.at(x, y)) - brightness(b.at(x, y)));
            total += difference;
            changed += difference > 30;
            ++counted;
        }
    }
    if (counted == 0) return false;
    return total < 2L * counted && changed * 2000L < counted;
}

// How colourful the logo spot is: 0 for white, grey and black.
double logoColour(const Picture& p) {
    const double half = 0.074 * p.width;
    const double centreX = p.width / 2.0;
    const double centreY = p.height / 2.0 - 0.059 * p.width;
    double total = 0;
    int counted = 0;
    for (int y = std::max(0, int(centreY - half)); y < std::min(p.height, int(centreY + half)); ++y) {
        for (int x = std::max(0, int(centreX - half)); x < std::min(p.width, int(centreX + half)); ++x) {
            const unsigned char* c = p.at(x, y);
            total += std::max({c[0], c[1], c[2]}) - std::min({c[0], c[1], c[2]});
            ++counted;
        }
    }
    return counted > 0 ? total / counted : 0;
}

}  // namespace

std::optional<EndCard> findEndCard(const std::filesystem::path& file, const VideoInfo& info) {
    std::vector<double> times = info.frameTimes;
    std::sort(times.begin(), times.end());
    const double from = std::max(0.0, times.back() - kSecondsToCheck);

    const ProcessResult result =
        run({"ffmpeg", "-v", "error", "-ss", std::to_string(from), "-i", ffmpegPath(file), "-map", "0:V:0",
             "-fps_mode", "passthrough", "-vf", "scale=" + std::to_string(kSmallWidth) + ":-2", "-f", "image2pipe",
             "-c:v", "ppm", "-"});
    const std::vector<Picture> pictures = splitPictures(result.output);
    if (result.exitCode != 0 || pictures.empty()) {
        throw Error("Could not read the end of this video: " + file.string());
    }

    // Walk back from the last picture for as long as the surroundings match it.
    const int count = static_cast<int>(pictures.size());
    int first = count - 1;
    while (first > 0 && sameSurroundings(pictures[first - 1], pictures[count - 1])) --first;

    EndCard card;
    card.frames = count - first;
    if (card.frames >= static_cast<int>(times.size())) return std::nullopt;
    card.start = times[times.size() - card.frames];
    const double frameLength = info.frameRate > 0 ? 1 / info.frameRate : 0;
    card.length = times.back() - card.start + frameLength;
    if (card.length < kShortestCard || card.length > kLongestCard) return std::nullopt;

    const double colourMidway = logoColour(pictures[first + card.frames * 4 / 10]);
    const double colourAtEnd = logoColour(pictures[count - 1]);
    if (colourMidway - colourAtEnd < 15) return std::nullopt;
    return card;
}

}  // namespace storylab
