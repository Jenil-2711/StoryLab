#include "engine/clean.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <string>
#include <thread>
#include <vector>

#include "engine/end_card.h"
#include "engine/frames.h"
#include "engine/healer.h"
#include "engine/parallel.h"
#include "engine/process.h"
#include "engine/video_info.h"
#include "engine/watermark.h"

namespace storylab {

namespace fs = std::filesystem;

namespace {

// "reel.mp4" becomes "reel_clean.mp4", or "reel_clean_2.mp4" if that is taken.
fs::path freeOutputName(const fs::path& input) {
    const std::string base = input.stem().string() + "_clean";
    fs::path output = input.parent_path() / (base + input.extension().string());
    for (int n = 2; fs::exists(output); ++n) {
        output = input.parent_path() / (base + "_" + std::to_string(n) + input.extension().string());
    }
    return output;
}

// Video can only be copied as it is when the frames we keep are stored before
// all the frames we drop. That is not so when frames are stored out of order.
bool canCopyExactly(const VideoInfo& info, size_t framesToKeep, double cutAt) {
    for (size_t i = 0; i < framesToKeep; ++i) {
        if (info.frameTimes[i] >= cutAt) return false;
    }
    return true;
}

using Command = std::vector<std::string>;

void add(Command& command, const Command& more) { command.insert(command.end(), more.begin(), more.end()); }

const Command kHighQuality = {"-c:v", "libx264", "-crf", "18", "-preset", "medium", "-pix_fmt", "yuv420p"};

// Saves the frames we keep, without changing the picture.
bool saveTrimmed(const fs::path& input, const fs::path& output, const VideoInfo& info, size_t framesToKeep,
                 double cutAt, bool copy) {
    Command command = {"ffmpeg", "-v", "error", "-y", "-i", ffmpegPath(input),
                       "-map", "0:V:0", "-map", "0:a?", "-map_metadata", "0"};
    if (copy) {
        add(command, {"-c", "copy"});
        if (info.videoCodec == "hevc") add(command, {"-tag:v", "hvc1"});  // so QuickTime can play it
    } else {
        add(command, kHighQuality);
        add(command, {"-fps_mode", "passthrough", "-c:a", "copy"});
    }
    add(command, {"-frames:v", std::to_string(framesToKeep), "-t", std::to_string(cutAt), "-movflags", "+faststart",
                  ffmpegPath(output)});
    return run(command).exitCode == 0;
}

// The end card is the last frame, frozen and darkened, without the watermark in
// the corner. Brightened again, it shows what the watermark hid in that frame.
// Returns nothing if it does not match the last frame.
std::vector<uint8_t> lastFrameFromEndCard(const FrameSource& source, const EndCard& card,
                                          const std::vector<uint8_t>& lastFrame, const Box& middle) {
    const std::vector<float> dark = source.averageBetween(card.start + 0.3, card.start + 1.3);
    if (dark.size() != lastFrame.size()) return {};
    const size_t full = size_t(source.width) * source.height;
    const auto black = [&](size_t i) { return i < full ? 16.0f : 128.0f; };

    // How dark it was made, for brightness and for colour.
    double match[2] = {0, 0}, size[2] = {0, 0};
    for (size_t i = 0; i < full; i += 7) {
        const int x = int(i % size_t(source.width)), y = int(i / size_t(source.width));
        if (x >= middle.x && x < middle.x + middle.width && y >= middle.y && y < middle.y + middle.height) continue;
        const double before = lastFrame[i] - 16.0;
        match[0] += before * (dark[i] - 16);
        size[0] += before * before;
    }
    for (size_t i = full; i < dark.size(); i += 3) {
        const double before = lastFrame[i] - 128.0;
        match[1] += before * (dark[i] - 128);
        size[1] += before * before;
    }
    const double light = size[0] > 0 ? match[0] / size[0] : 0;
    double colour = size[1] > 0 ? match[1] / size[1] : 0;
    if (light < 0.15 || light > 0.5) return {};
    if (colour < 0.15 || colour > 0.5) colour = light;

    std::vector<uint8_t> bright(dark.size());
    double wrong = 0;
    for (size_t i = 0; i < dark.size(); ++i) {
        const double value = (dark[i] - black(i)) / (i < full ? light : colour) + black(i);
        bright[i] = uint8_t(std::clamp(std::lround(value), 0L, 255L));
        if (i < full) wrong += std::min(40, std::abs(int(bright[i]) - int(lastFrame[i])));
    }
    return wrong / full < 8 ? bright : std::vector<uint8_t>();
}

// Keeps only one part of a yuv420p picture.
void cutOut(std::vector<uint8_t>& picture, int width, int height, const Box& keep) {
    if (keep.width == width && keep.height == height) return;
    std::vector<uint8_t> part;
    part.reserve(size_t(keep.width) * keep.height * 3 / 2);
    const size_t full = size_t(width) * height;
    const auto copy = [&](size_t start, int across, const Box& box) {
        for (int y = box.y; y < box.y + box.height; ++y) {
            const auto row = picture.begin() + long(start + size_t(y) * across + box.x);
            part.insert(part.end(), row, row + box.width);
        }
    };
    const Box small = {keep.x / 2, keep.y / 2, keep.width / 2, keep.height / 2};
    copy(0, width, keep);
    copy(full, width / 2, small);
    copy(full + full / 4, width / 2, small);
    picture.swap(part);
}

// What has to happen to the picture of every frame.
struct Work {
    size_t frames = 0;  // how many there are
    // Changes a frame, and returns which pixels were only guessed.
    std::function<std::vector<Mask>(size_t, std::vector<uint8_t>&)> change;
    std::function<bool(size_t)> alone;  // true: this frame and later ones can be done at the same time
    Box keep;                           // the part of the picture to save
};

// Saves the frames we keep with the watermark gone. One ffmpeg reads the
// original, we change each frame, and a second ffmpeg saves the result
// together with the original sound.
bool saveChanged(const FrameSource& source, const fs::path& output, const VideoInfo& info, const Work& work,
                 double cutAt, const std::optional<EndCard>& card, const Progress& progress) {
    Command command = {"ffmpeg", "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", "yuv420p",
                       "-s", std::to_string(work.keep.width) + "x" + std::to_string(work.keep.height),
                       "-r", std::to_string(source.frameRate), "-itsoffset", std::to_string(source.startTime), "-i", "-",
                       "-i", ffmpegPath(source.file), "-map", "0:v", "-map", "1:a?", "-map_metadata", "1"};
    // Plain frames carry no colour details, so pass the original ones on.
    std::string colour = "setparams=range=tv";
    if (!info.colourSpace.empty()) colour += ":colorspace=" + info.colourSpace;
    if (!info.colourPrimaries.empty()) colour += ":color_primaries=" + info.colourPrimaries;
    if (!info.colourTransfer.empty()) colour += ":color_trc=" + info.colourTransfer;
    add(command, {"-vf", colour});
    add(command, kHighQuality);
    add(command, {"-c:a", "copy", "-t", std::to_string(cutAt), "-movflags", "+faststart", ffmpegPath(output)});

    Stream reader(source.readCommand("yuv420p"), Stream::Direction::FromProgram);
    Stream writer(command, Stream::Direction::ToProgram);
    const size_t frameSize = size_t(source.width) * source.height * 3 / 2;
    std::vector<uint8_t> frame, finished;
    Healer healer(source.width, source.height);
    size_t number = 0, saved = 0;
    bool listening = true;
    const auto saveFinished = [&](bool noMoreFrames) {
        while (listening && healer.take(finished, noMoreFrames)) {
            cutOut(finished, source.width, source.height, work.keep);
            listening = writer.write(finished.data(), finished.size());
            if (listening) ++saved;
        }
    };
    // Frames are read in small groups, so that every core can clean one.
    const size_t cores = std::clamp(std::thread::hardware_concurrency(), 1u, 16u);
    std::vector<std::vector<uint8_t>> group(cores);
    std::vector<std::vector<Mask>> guesses(cores);
    while (listening) {
        // The first frames lean on the one before them, so they go one by one.
        const size_t wanted = work.alone(number) ? cores : 1;
        size_t count = 0;
        for (; count < wanted; ++count) {
            group[count].resize(frameSize);
            if (reader.read(group[count].data(), frameSize) != frameSize) break;
        }
        if (count == 0) break;
        inParallel(count, [&](size_t i) {
            guesses[i] = work.change(number + i, group[i]);
        });
        for (size_t i = 0; i < count && listening; ++i) {
            if (i + 1 == count) frame = group[i];
            healer.add(std::move(group[i]), guesses[i]);
            saveFinished(false);
            ++number;
            report(progress, double(number) / source.frames);
        }
    }
    if (card && listening && number > 0) {
        // The end card's own logo and handle are in the middle.
        const int half = source.width / 6;
        const Box middle = {0, source.height / 2 - half, source.width, 2 * half};
        std::vector<uint8_t> ending = lastFrameFromEndCard(source, *card, frame, middle);
        if (!ending.empty()) healer.addSource(std::move(ending), middle);
    }
    saveFinished(true);
    const bool readAll = reader.finish() == 0;
    const bool wroteAll = writer.finish() == 0;
    return readAll && wroteAll && saved == work.frames;
}

// Saves under a temporary name first, so a failure never leaves half a video
// that looks finished.
void saveSafely(const fs::path& output, const std::function<bool(const fs::path&)>& save) {
    fs::path unfinished = output;
    unfinished.replace_filename("." + output.stem().string() + ".unfinished" + output.extension().string());

    std::error_code ignored;
    try {
        if (!save(unfinished)) throw Error("Could not save the new video: " + output.string());
    } catch (...) {
        fs::remove(unfinished, ignored);
        throw;
    }

    // A hard link fails if the name was taken meanwhile, where a rename would
    // replace that file. Some drives have no hard links, so check and rename there.
    std::error_code failed;
    fs::create_hard_link(unfinished, output, failed);
    if (failed && !fs::exists(output, ignored)) {
        fs::rename(unfinished, output, failed);
    }
    fs::remove(unfinished, ignored);
    if (failed) throw Error("Could not save the new video: " + output.string());
}

}  // namespace

CleanResult cleanReel(const fs::path& input, const CleanOptions& options) {
    const auto started = std::chrono::steady_clock::now();
    const VideoInfo info = readVideoInfo(input);
    std::vector<double> times = info.frameTimes;
    std::sort(times.begin(), times.end());

    if (options.output) {
        std::error_code ignored;
        if (fs::exists(*options.output, ignored)) {
            throw Error("This file already exists, so it was left alone: " + options.output->string());
        }
        const fs::path folder = options.output->parent_path();
        if (!folder.empty() && !fs::is_directory(folder, ignored)) {
            throw Error("This folder does not exist: " + folder.string());
        }
    }

    CleanResult result;
    const double end = times.back() + (info.frameRate > 0 ? 1 / info.frameRate : 1 / 30.0);
    double cutAt = end;
    std::optional<EndCard> card;
    if (options.secondsToCut) {
        cutAt = end - *options.secondsToCut;
        result.secondsCut = *options.secondsToCut;
    } else if (!options.keepEndCard && (card = findEndCard(input, info))) {
        cutAt = card->start;
        result.secondsCut = card->length;
    }

    // Half a millisecond of slack keeps rounding from adding or losing a frame.
    cutAt -= 0.0005;
    const size_t framesToKeep =
        static_cast<size_t>(std::lower_bound(times.begin(), times.end(), cutAt) - times.begin());
    if (framesToKeep == 0) throw Error("That would cut away the whole video. Choose a shorter time.");

    std::optional<Watermark> watermark;
    std::vector<MarkedArea> marked;
    std::vector<uint8_t> before;  // used by removeWatermark() in the first moments
    FrameSource source;
    Work work;
    const auto part = [&](double start, double size) -> Progress {
        return [&, start, size](double done) { return !options.progress || options.progress(start + done * size); };
    };
    const bool change = [&] {
        if (options.keepWatermark) return false;
        // Finding it takes about a sixth of the time, removing it the rest.
        source = FrameSource::open(input, info, framesToKeep);
        if (!options.marks.empty()) {
            marked = readMarks(options.marks, source, options.method == Method::Rebuild, work.frames, part(0, 0.15));
            return true;
        }
        watermark = findWatermark(source, part(0, 0.15));
        if (watermark) work.frames = watermark->spotAtFrame.size();
        return watermark.has_value();
    }();
    if (!change && result.secondsCut == 0) return result;

    if (change) {
        const int width = source.width, height = source.height;
        const auto areasAt = [&, width, height](size_t frame) {
            return watermark ? watermarkAreas(*watermark, frame, width, height) : markedAreas(marked, frame);
        };
        work.keep = {0, 0, width, height};
        work.alone = [&](size_t frame) { return !watermark || eachFrameAlone(*watermark, frame); };
        if (options.method == Method::Crop) {
            std::vector<Box> areas;
            for (size_t frame = 0; frame < work.frames; ++frame) {
                for (const Box& area : areasAt(frame)) {
                    const bool known = std::any_of(areas.begin(), areas.end(), [&](const Box& other) {
                        return other.x == area.x && other.y == area.y && other.width == area.width && other.height == area.height;
                    });
                    if (!known) areas.push_back(area);
                }
            }
            work.keep = biggestFreePart(areas, width, height);
            if (double(work.keep.width) * work.keep.height < 0.3 * width * height) {
                throw Error("The watermark is too near the middle to crop it away: less than a third of the picture "
                            "would be left. Please rebuild or blur it instead.");
            }
            work.change = [](size_t, std::vector<uint8_t>&) { return std::vector<Mask>(); };
        } else {
            work.change = [&, areasAt, width, height](size_t frame, std::vector<uint8_t>& picture) {
                std::vector<Mask> guesses =
                    watermark ? removeWatermark(*watermark, frame, picture.data(), width, height, before)
                              : fillMarks(marked, frame, picture.data(), width, height);
                if (options.method == Method::Blur) {
                    blurAreas(areasAt(frame), picture.data(), width, height);
                    guesses.clear();
                }
                return guesses;
            };
        }
    }

    result.output = options.output ? *options.output : freeOutputName(input);
    const bool copy = !change && canCopyExactly(info, framesToKeep, cutAt);
    saveSafely(result.output, [&](const fs::path& file) {
        return change ? saveChanged(source, file, info, work, cutAt, card, part(0.15, 0.85))
                      : saveTrimmed(input, file, info, framesToKeep, cutAt, copy);
    });
    result.watermarkRemoved = change;
    result.reencoded = !copy;
    result.cleaned = true;
    result.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    return result;
}

}  // namespace storylab
