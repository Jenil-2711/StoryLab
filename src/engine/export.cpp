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

// The filters for how loud something is. "length" is in seconds.
std::string loudness(double volume, double fadeIn, double fadeOut, double length) {
    std::string filters;
    if (std::abs(volume - 1) > 0.001) filters += ",volume=" + std::to_string(std::max(0.0, volume));
    if (fadeIn > 0) filters += ",afade=t=in:st=0:d=" + std::to_string(fadeIn);
    if (fadeOut > 0) filters += ",afade=t=out:st=" + std::to_string(std::max(0.0, length - fadeOut)) + ":d=" + std::to_string(fadeOut);
    return filters;
}

// Puts the joined clips and the music together, and saves the result.
std::vector<std::string> joinCommand(const fs::path& list, const std::vector<Music>& music, double length, const fs::path& output) {
    std::vector<std::string> command = {"ffmpeg", "-f", "concat", "-safe", "0", "-i", list.string()};
    std::string filters, mixed = "[0:a:0]";
    int count = 1;
    for (const Music& piece : music) {
        const double lasts = std::min(piece.end - piece.start, length - piece.at);  // not past the end of the video
        if (lasts <= 0 || piece.volume <= 0) continue;
        command.insert(command.end(), {"-ss", std::to_string(piece.start), "-t", std::to_string(lasts), "-i", ffmpegPath(piece.file)});
        const std::string name = "[m" + std::to_string(count) + "]";
        filters += "[" + std::to_string(count) + ":a:0]aresample=" + std::to_string(kSoundRate) + ",aformat=sample_fmts=fltp:channel_layouts=stereo,asetpts=PTS-STARTPTS" +
                   loudness(piece.volume, piece.fadeIn, piece.fadeOut, lasts) + ",adelay=" + std::to_string(std::lround(piece.at * 1000)) + ":all=1" + name + ";";
        mixed += name;
        ++count;
    }
    if (count > 1) {
        // Loud moments of both together are held back, instead of crackling.
        filters += mixed + "amix=inputs=" + std::to_string(count) + ":duration=first:dropout_transition=0:normalize=0,alimiter=limit=0.97:level=0[s]";
        command.insert(command.end(), {"-filter_complex", filters, "-map", "0:v:0", "-map", "[s]"});
    } else {
        command.insert(command.end(), {"-map", "0:v:0", "-map", "0:a:0"});
    }
    command.insert(command.end(), {"-c:v", "copy", "-c:a", "aac", "-b:a", "192k", "-t", std::to_string(length), "-movflags", "+faststart", ffmpegPath(output)});
    return command;
}

// Saves one clip in the shape of the finished video. All pieces are made exactly
// alike, so that they can be joined without saving the picture again. Sound is
// kept uncompressed until the end, because compressed pieces leave tiny gaps.
//
// "first" is the number of its first frame in the finished video. The parts of
// the overlays that fall into this piece are laid on top.
std::vector<std::string> pieceCommand(const Clip& clip, const VideoInfo& info, const std::vector<Overlay>& overlays, long first,
                                      const fs::path& piece) {
    const std::string size = std::to_string(kExportWidth) + ":" + std::to_string(kExportHeight);
    const std::string length = std::to_string(double(exportFrames(clip)) / kExportRate);
    // Some videos do not say how their colours are meant. Players then go by the
    // size: big ones are bt709. Guessing otherwise would change the colours.
    const bool big = std::max(info.width, info.height) >= 1280 || info.height > 576;
    const std::string meant = !info.colourSpace.empty() ? "" : big ? ":in_color_matrix=bt709" : ":in_color_matrix=bt601";
    const std::string colours = meant + ":out_color_matrix=bt709:out_range=tv";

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
    picture += ",format=yuv420p,setsar=1[v0]";

    std::vector<std::string> command = {"ffmpeg", "-ss", std::to_string(clip.start), "-i", ffmpegPath(clip.file)};
    int inputs = 1, layers = 0;
    const auto add = [&](const std::vector<std::string>& more) { command.insert(command.end(), more.begin(), more.end()); };
    std::string sound;
    if (info.hasSound) {
        sound = "[0:a:0]asetpts=PTS-STARTPTS,aresample=" + std::to_string(kSoundRate) + ":async=1:first_pts=0,";
    } else {
        add({"-f", "lavfi", "-i", "anullsrc=r=" + std::to_string(kSoundRate) + ":cl=stereo"});
        ++inputs;
        sound = "[1:a:0]";
    }
    sound += "aformat=sample_fmts=fltp:channel_layouts=stereo,apad,atrim=end=" + length + loudness(clip.volume, clip.fadeIn, clip.fadeOut, clip.end - clip.start) + "[s]";

    const long frames = exportFrames(clip);
    for (const Overlay& overlay : overlays) {
        const long begin = std::lround(overlay.at * kExportRate), whole = std::max(1L, std::lround(overlay.length * kExportRate));
        const long from = std::max(begin, first), to = std::min(begin + whole, first + frames);
        if (from >= to) continue;
        add({"-loop", "1", "-framerate", std::to_string(kExportRate), "-t", std::to_string(double(whole) / kExportRate + 0.5), "-i", ffmpegPath(overlay.picture)});
        // It fades over its own whole length first. Then only the part for this
        // piece is taken, so that a fade can go on across a cut.
        std::string layer = ";[" + std::to_string(inputs++) + ":v]format=yuva444p";
        const long in = std::lround(overlay.fadeIn * kExportRate), out = std::lround(overlay.fadeOut * kExportRate);
        if (in > 0) layer += ",fade=t=in:s=0:n=" + std::to_string(in) + ":alpha=1";
        if (out > 0) layer += ",fade=t=out:s=" + std::to_string(std::max(0L, whole - out)) + ":n=" + std::to_string(out) + ":alpha=1";
        layer += ",trim=start_frame=" + std::to_string(from - begin) + ":end_frame=" + std::to_string(to - begin) + ",setpts=PTS-STARTPTS+" +
                 std::to_string(double(from - first) / kExportRate) + "/TB[o" + std::to_string(layers) + "]";
        layer += ";[v" + std::to_string(layers) + "][o" + std::to_string(layers) + "]overlay=" + std::to_string(overlay.x) + ":" + std::to_string(overlay.y) +
                 ":eof_action=pass:enable='between(t," + std::to_string((double(from - first) - 0.5) / kExportRate) + "," +
                 std::to_string((double(to - first) - 0.5) / kExportRate) + ")':format=yuv420[v" + std::to_string(layers + 1) + "]";
        picture += layer;
        ++layers;
    }
    const std::vector<std::string> more = {
        "-filter_complex", picture + ";" + sound, "-map", "[v" + std::to_string(layers) + "]", "-map", "[s]", "-frames:v", std::to_string(frames),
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

double fadeAt(double into, double length, double fadeIn, double fadeOut) {
    double there = into < 0 || into > length ? 0 : 1;
    if (fadeIn > 0) there = std::min(there, into / fadeIn);
    if (fadeOut > 0) there = std::min(there, (length - into) / fadeOut);
    return std::max(0.0, there);
}

void exportVideo(const Composition& video, const fs::path& output, const Progress& progress) {
    const std::vector<Clip>& clips = video.clips;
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
        const bool good = runCounting(pieceCommand(clips[i], info, video.overlays, before, piece), [&](long saved) {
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
        return runCounting(joinCommand(folder.path / "list.txt", video.music, double(total) / kExportRate, file), [&](long) { report(progress, 0.98); });
    });
    report(progress, 1);
}

}  // namespace storylab
