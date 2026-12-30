#include "engine/clean.h"

#include <algorithm>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "engine/end_card.h"
#include "engine/frames.h"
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

// Saves the frames we keep with the watermark filled in. One ffmpeg reads the
// original, we change each frame, and a second ffmpeg saves the result
// together with the original sound.
bool saveWithoutWatermark(const FrameSource& source, const fs::path& output, const VideoInfo& info,
                          const Watermark& watermark, double cutAt) {
    Command command = {"ffmpeg", "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", "yuv420p",
                       "-s", std::to_string(source.width) + "x" + std::to_string(source.height),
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
    std::vector<uint8_t> frame(size_t(source.width) * source.height * 3 / 2);
    std::vector<uint8_t> before;
    size_t saved = 0;
    while (reader.read(frame.data(), frame.size()) == frame.size()) {
        removeWatermark(watermark, saved, frame.data(), source.width, source.height, before);
        if (!writer.write(frame.data(), frame.size())) break;
        ++saved;
    }
    const bool readAll = reader.finish() == 0;
    const bool wroteAll = writer.finish() == 0;
    return readAll && wroteAll && saved == watermark.spotAtFrame.size();
}

// Saves under a temporary name first, so a failure never leaves half a video
// that looks finished.
void saveSafely(const fs::path& output, const std::function<bool(const fs::path&)>& save) {
    fs::path unfinished = output;
    unfinished.replace_filename("." + output.stem().string() + ".unfinished" + output.extension().string());

    std::error_code ignored;
    if (!save(unfinished)) {
        fs::remove(unfinished, ignored);
        throw Error("Could not save the new video: " + output.string());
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
    if (options.secondsToCut) {
        cutAt = end - *options.secondsToCut;
        result.secondsCut = *options.secondsToCut;
    } else if (const std::optional<EndCard> card = findEndCard(input, info)) {
        cutAt = card->start;
        result.secondsCut = card->length;
    }

    // Half a millisecond of slack keeps rounding from adding or losing a frame.
    cutAt -= 0.0005;
    const size_t framesToKeep =
        static_cast<size_t>(std::lower_bound(times.begin(), times.end(), cutAt) - times.begin());
    if (framesToKeep == 0) throw Error("That would cut away the whole video. Choose a shorter time.");

    std::optional<Watermark> watermark;
    FrameSource source;
    if (!options.keepWatermark) {
        source = FrameSource::open(input, info, framesToKeep);
        watermark = findWatermark(source);
    }
    if (!watermark && result.secondsCut == 0) return result;

    result.output = options.output ? *options.output : freeOutputName(input);
    const bool copy = !watermark && canCopyExactly(info, framesToKeep, cutAt);
    saveSafely(result.output, [&](const fs::path& file) {
        return watermark ? saveWithoutWatermark(source, file, info, *watermark, cutAt)
                         : saveTrimmed(input, file, info, framesToKeep, cutAt, copy);
    });
    result.watermarkRemoved = watermark.has_value();
    result.reencoded = !copy;
    result.cleaned = true;
    return result;
}

}  // namespace storylab
