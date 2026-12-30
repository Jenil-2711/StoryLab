#include "engine/clean.h"

#include <algorithm>
#include <string>
#include <vector>

#include "engine/end_card.h"
#include "engine/process.h"
#include "engine/video_info.h"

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

void saveFirstPart(const fs::path& input, const fs::path& output, const VideoInfo& info, size_t framesToKeep,
                   double cutAt, bool copy) {
    // Write to a temporary name first, so a failure never leaves half a video
    // that looks finished.
    fs::path unfinished = output;
    unfinished.replace_filename("." + output.stem().string() + ".unfinished" + output.extension().string());

    std::vector<std::string> command = {"ffmpeg", "-v", "error", "-y", "-i", ffmpegPath(input),
                                        "-map", "0:V:0", "-map", "0:a?", "-map_metadata", "0"};
    const auto add = [&command](std::vector<std::string> more) {
        command.insert(command.end(), more.begin(), more.end());
    };
    if (copy) {
        add({"-c", "copy"});
        if (info.videoCodec == "hevc") add({"-tag:v", "hvc1"});  // so QuickTime can play it
    } else {
        add({"-c:v", "libx264", "-crf", "17", "-preset", "medium", "-pix_fmt", "yuv420p", "-fps_mode", "passthrough",
             "-c:a", "copy"});
    }
    add({"-frames:v", std::to_string(framesToKeep), "-t", std::to_string(cutAt), "-movflags", "+faststart",
         ffmpegPath(unfinished)});

    std::error_code ignored;
    if (run(command).exitCode != 0) {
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
    double cutAt = 0;
    if (options.secondsToCut) {
        const double end = times.back() + (info.frameRate > 0 ? 1 / info.frameRate : 0);
        cutAt = end - *options.secondsToCut;
        result.secondsCut = *options.secondsToCut;
    } else {
        const std::optional<EndCard> card = findEndCard(input, info);
        if (!card) return result;
        cutAt = card->start;
        result.secondsCut = card->length;
    }

    // Half a millisecond of slack keeps rounding from adding or losing a frame.
    cutAt -= 0.0005;
    const size_t framesToKeep =
        static_cast<size_t>(std::lower_bound(times.begin(), times.end(), cutAt) - times.begin());
    if (framesToKeep == 0) throw Error("That would cut away the whole video. Choose a shorter time.");

    result.output = options.output ? *options.output : freeOutputName(input);
    const bool copy = canCopyExactly(info, framesToKeep, cutAt);
    saveFirstPart(input, result.output, info, framesToKeep, cutAt, copy);
    result.reencoded = !copy;
    result.cleaned = true;
    return result;
}

}  // namespace storylab
