#include "engine/export.h"

#include <cmath>
#include <cstdlib>
#include <fstream>
#include <string>
#include <system_error>

#include <unistd.h>

#include "engine/save.h"
#include "engine/video_info.h"

namespace storylab {

namespace fs = std::filesystem;

namespace {

constexpr int kSoundRate = 48000;

// Runs ffmpeg and reports how many frames it has saved. It can be stopped.
bool runCounting(std::vector<std::string> command, const std::function<void(long)>& saved) {
    command.insert(command.begin() + 1, {"-v", "error", "-y", "-nostats", "-progress", "pipe:1"});
    Stream ffmpeg(command, Stream::Direction::FromProgram);
    std::string line;
    try {
        for (char c; ffmpeg.read(&c, 1) == 1;) {
            if (c != '\n') {
                line += c;
                continue;
            }
            if (line.rfind("frame=", 0) == 0) saved(std::atol(line.c_str() + 6));
            line.clear();
        }
    } catch (...) {
        ffmpeg.stop();
        ffmpeg.finish();
        throw;
    }
    return ffmpeg.finish() == 0;
}

// Saves one clip in the shape of the finished video. All pieces are made exactly
// alike, so that they can be joined without saving the picture again. Sound is
// kept uncompressed until the end, because compressed pieces leave tiny gaps.
std::vector<std::string> pieceCommand(const Clip& clip, const VideoInfo& info, const fs::path& piece) {
    const std::string size = std::to_string(kExportWidth) + ":" + std::to_string(kExportHeight);
    const std::string length = std::to_string(double(exportFrames(clip)) / kExportRate);
    const std::string colours = ":out_color_matrix=bt709:out_range=tv";

    std::string picture = "[0:V:0]setpts=PTS-STARTPTS,fps=" + std::to_string(kExportRate);
    // The last picture is held if the clip ends a moment too early.
    picture += ",tpad=stop_mode=clone:stop_duration=1,setsar=1";
    if (clip.fit == Fit::Fill) {
        picture += ",scale=" + size + ":force_original_aspect_ratio=increase:flags=lanczos" + colours + ",crop=" + size;
    } else {
        // A tiny copy is quick to blur, and looks the same once it is big again.
        picture += ",split[a][b];[a]scale=108:192:force_original_aspect_ratio=increase" + colours +
                   ",crop=108:192,gblur=sigma=5,eq=brightness=-0.08,scale=" + size + ":flags=bicubic[back];[b]scale=" + size +
                   ":force_original_aspect_ratio=decrease:force_divisible_by=2:flags=lanczos" + colours +
                   "[front];[back][front]overlay=(W-w)/2:(H-h)/2";
    }
    picture += ",format=yuv420p,setsar=1[v]";

    std::vector<std::string> command = {"ffmpeg", "-ss", std::to_string(clip.start), "-i", ffmpegPath(clip.file)};
    std::string sound;
    if (info.hasSound) {
        sound = "[0:a:0]asetpts=PTS-STARTPTS,aresample=" + std::to_string(kSoundRate) + ":async=1:first_pts=0,";
    } else {
        command.insert(command.end(), {"-f", "lavfi", "-i", "anullsrc=r=" + std::to_string(kSoundRate) + ":cl=stereo"});
        sound = "[1:a:0]";
    }
    sound += "aformat=sample_fmts=s16:channel_layouts=stereo,apad,atrim=end=" + length + "[s]";
    const std::vector<std::string> more = {
        "-filter_complex", picture + ";" + sound, "-map", "[v]", "-map", "[s]", "-frames:v", std::to_string(exportFrames(clip)),
        "-c:v", "libx264", "-crf", "18", "-preset", "medium", "-profile:v", "high", "-g", "60", "-colorspace", "bt709",
        "-color_primaries", "bt709", "-color_trc", "bt709", "-video_track_timescale", "30000", "-c:a", "pcm_s16le",
        "-map_metadata", "-1", piece.string()};
    command.insert(command.end(), more.begin(), more.end());
    return command;
}

// A folder that is gone again when we are done, whatever happens.
struct WorkFolder {
    fs::path path;
    WorkFolder() {
        std::string pattern = (fs::temp_directory_path() / "storylab-export-XXXXXX").string();
        if (!mkdtemp(pattern.data())) throw Error("Could not make a temporary folder. Is the disk full?");
        path = pattern;
    }
    ~WorkFolder() {
        std::error_code ignored;
        fs::remove_all(path, ignored);
    }
};

}  // namespace

long exportFrames(const Clip& clip) { return std::max(1L, std::lround((clip.end - clip.start) * kExportRate)); }

void exportVideo(const std::vector<Clip>& clips, const fs::path& output, const Progress& progress) {
    if (clips.empty()) throw Error("There is nothing to export yet. Add a clip first.");
    std::error_code ignored;
    if (fs::exists(output, ignored)) throw Error("This file already exists, so it was left alone: " + output.string());

    long total = 0, before = 0;
    for (const Clip& clip : clips) {
        if (!(clip.end > clip.start) || clip.start < 0) throw Error("One of the clips has no length.");
        total += exportFrames(clip);
    }

    const WorkFolder folder;
    std::ofstream list(folder.path / "list.txt");
    for (size_t i = 0; i < clips.size(); ++i) {
        const fs::path piece = folder.path / (std::to_string(i) + ".mov");
        const VideoInfo info = readVideoInfo(clips[i].file);
        // Joining them at the end takes only a moment.
        const bool good = runCounting(pieceCommand(clips[i], info, piece), [&](long saved) {
            report(progress, 0.97 * double(before + std::min(saved, exportFrames(clips[i]))) / double(total));
        });
        if (!good || !fs::exists(piece, ignored)) {
            throw Error("Could not use this clip: " + clips[i].file.filename().string());
        }
        before += exportFrames(clips[i]);
        report(progress, 0.97 * double(before) / double(total));
        list << "file '" << i << ".mov'\n";
    }
    list.close();
    if (!list) throw Error("Could not write to the temporary folder. Is the disk full?");

    saveSafely(output, [&](const fs::path& file) {
        return runCounting({"ffmpeg", "-f", "concat", "-safe", "0", "-i", (folder.path / "list.txt").string(), "-map", "0:v:0",
                            "-map", "0:a:0", "-c:v", "copy", "-c:a", "aac", "-b:a", "192k", "-movflags", "+faststart",
                            ffmpegPath(file)},
                           [&](long) { report(progress, 0.98); });
    });
    report(progress, 1);
}

}  // namespace storylab
