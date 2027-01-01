#include "engine/score.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

#include <sys/resource.h>

#include "engine/frames.h"
#include "engine/video_info.h"
#include "engine/watermark.h"

namespace storylab {

namespace fs = std::filesystem;

namespace {

// How clearly a layer shows in a frame: 1 if every step between light and dark
// is where the layer has one, 0 if they have nothing in common.
double visible(const Layer& layer, const std::vector<uint8_t>& picture, int width, int height) {
    double sumA = 0, sumB = 0, sumAA = 0, sumBB = 0, sumAB = 0, n = 0;
    const auto step = [&](float a, int b) {
        sumA += a;
        sumB += b;
        sumAA += double(a) * a;
        sumBB += double(b) * b;
        sumAB += double(a) * b;
        ++n;
    };
    for (int y = 0; y + 1 < layer.box.height; ++y) {
        for (int x = 0; x + 1 < layer.box.width; ++x) {
            const int px = layer.box.x + x, py = layer.box.y + y;
            if (px < 0 || py < 0 || px + 1 >= width || py + 1 >= height) continue;
            const float* white = &layer.white[size_t(y) * layer.box.width + x];
            const uint8_t* seen = &picture[size_t(py) * width + px];
            step(white[1] - white[0], seen[1] - seen[0]);
            step(white[layer.box.width] - white[0], seen[width] - seen[0]);
        }
    }
    if (n == 0) return 0;
    const double a = sumAA - sumA * sumA / n, b = sumBB - sumB * sumB / n;
    // The small extra amount stops noise in a plain area from counting.
    return std::max(0.0, (sumAB - sumA * sumB / n) / std::sqrt(std::max(1e-9, a) * (b + 4 * n)));
}

bool inside(const std::vector<Box>& areas, int x, int y, int room) {
    return std::any_of(areas.begin(), areas.end(), [&](const Box& box) {
        return x >= box.x - room && y >= box.y - room && x < box.x + box.width + room && y < box.y + box.height + room;
    });
}

// One line for every piece of sound, without the times.
std::vector<std::string> soundOf(const fs::path& file) {
    const ProcessResult result = run({"ffmpeg", "-v", "error", "-i", ffmpegPath(file), "-map", "0:a:0?", "-c", "copy", "-f",
                                      "framemd5", "-"});
    std::vector<std::string> pieces;
    for (size_t start = 0; start < result.output.size();) {
        size_t end = result.output.find('\n', start);
        if (end == std::string::npos) end = result.output.size();
        const std::string line = result.output.substr(start, end - start);
        if (!line.empty() && line[0] != '#') pieces.push_back(line.substr(line.rfind(',') + 1));
        start = end + 1;
    }
    return pieces;
}

}  // namespace

Score scoreReel(const fs::path& original, const fs::path& clean, const Progress& progress) {
    const VideoInfo before = readVideoInfo(original), after = readVideoInfo(clean);
    const FrameSource one = FrameSource::open(original, before, std::min(before.frameTimes.size(), after.frameTimes.size()));
    const FrameSource two = FrameSource::open(clean, after, after.frameTimes.size());
    if (one.width != two.width || one.height != two.height) {
        throw Error("The two videos have different sizes, so they cannot be compared.");
    }

    Score score;
    const std::optional<Watermark> watermark =
        findWatermark(one, [&](double done) { return !progress || progress(done * 0.5); });
    score.hasWatermark = watermark.has_value();

    const int width = one.width, height = one.height;
    const size_t size = size_t(width) * height;
    Stream first(one.readCommand("gray"), Stream::Direction::FromProgram);
    Stream second(two.readCommand("gray"), Stream::Direction::FromProgram);
    std::vector<uint8_t> a(size), b(size), earlier;
    double leftBefore = 0, leftAfter = 0, change = 0;
    double flickerIn = 0, flickerAround = 0;
    size_t looked = 0, compared = 0;
    for (; first.read(a.data(), size) == size && second.read(b.data(), size) == size; ++score.frames) {
        const size_t frame = score.frames;
        report(progress, 0.5 + 0.5 * double(frame) / double(one.frames));
        const std::vector<Box> areas = watermark ? watermarkAreas(*watermark, frame, width, height) : std::vector<Box>();
        if (watermark && frame / watermark->frameRate > 1.2) {
            const WatermarkSpot& spot = watermark->spots[watermark->spotAtFrame[std::min(frame, watermark->spotAtFrame.size() - 1)]];
            for (const Layer* layer : {&spot.logo, &spot.handle}) {
                if (layer->empty()) continue;
                leftBefore += visible(*layer, a, width, height);
                leftAfter += visible(*layer, b, width, height);
                ++looked;
            }
        }
        const int room = width / 24;
        double in = 0, around = 0;
        size_t inCount = 0, aroundCount = 0;
        for (int y = 0; y < height; y += 3) {
            for (int x = y % 2; x < width; x += 3) {
                const size_t i = size_t(y) * width + x;
                const bool covered = inside(areas, x, y, 0), near = covered || inside(areas, x, y, room);
                if (!near) {
                    change += std::abs(int(a[i]) - int(b[i]));
                    ++compared;
                }
                if (!near || earlier.empty()) continue;
                // How much more this pixel changes than it did in the original
                // tells nothing under the watermark, so compare with around it.
                const int moved = std::abs(int(b[i]) - int(earlier[i]));
                (covered ? in : around) += moved;
                ++(covered ? inCount : aroundCount);
            }
        }
        if (inCount > 0 && aroundCount > 0) {
            flickerIn += in / double(inCount);
            flickerAround += around / double(aroundCount);
        }
        earlier = b;
    }
    if (score.frames == 0) throw Error("Could not read the pictures in this video: " + clean.string());
    if (looked > 0) {
        score.leftBefore = 100 * leftBefore / double(looked);
        score.leftAfter = 100 * leftAfter / double(looked);
    }
    score.flicker = (flickerIn + 0.5) / (flickerAround + 0.5);
    score.pictureChange = compared > 0 ? change / double(compared) : 0;

    const std::vector<std::string> wanted = soundOf(original), got = soundOf(clean);
    score.soundSame = got.size() <= wanted.size() && std::equal(got.begin(), got.end(), wanted.begin()) &&
                      (wanted.empty() || !got.empty());
    return score;
}

double peakMemory() {
    rusage used = {};
    getrusage(RUSAGE_SELF, &used);
#ifdef __APPLE__
    return double(used.ru_maxrss) / (1024 * 1024);  // a Mac counts bytes, Linux kilobytes
#else
    return double(used.ru_maxrss) / 1024;
#endif
}

}  // namespace storylab
