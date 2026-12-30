#include "engine/video_info.h"

#include <cstdlib>
#include <map>
#include <sstream>

#include "engine/process.h"

namespace storylab {

namespace fs = std::filesystem;

namespace {

// Turns lines like "width=1080" into a map.
std::map<std::string, std::string> readFields(const std::string& text) {
    std::map<std::string, std::string> fields;
    std::istringstream lines(text);
    for (std::string line; std::getline(lines, line);) {
        const size_t equals = line.find('=');
        if (equals != std::string::npos) fields.emplace(line.substr(0, equals), line.substr(equals + 1));
    }
    return fields;
}

double number(const std::string& text) { return std::strtod(text.c_str(), nullptr); }

// Frame rates arrive as fractions such as "30000/1001".
double fraction(const std::string& text) {
    const size_t slash = text.find('/');
    if (slash == std::string::npos) return number(text);
    const double below = number(text.substr(slash + 1));
    return below > 0 ? number(text.substr(0, slash)) / below : 0;
}

}  // namespace

std::string ffmpegPath(const fs::path& file) { return "file:" + file.string(); }

VideoInfo readVideoInfo(const fs::path& file) {
    std::error_code ignored;
    if (!fs::exists(file, ignored)) throw Error("File not found: " + file.string());
    if (!fs::is_regular_file(file, ignored)) throw Error("Not a file: " + file.string());

    const std::string path = ffmpegPath(file);
    const Error notAVideo("This does not look like a working video: " + file.string());

    const ProcessResult video = run({"ffprobe", "-v", "error", "-select_streams", "V:0", "-show_entries",
                                     "stream=codec_name,width,height,avg_frame_rate,color_space,color_primaries,color_transfer:format=duration", "-of",
                                     "default=noprint_wrappers=1", path});
    auto fields = readFields(video.output);
    if (video.exitCode != 0 || fields["codec_name"].empty()) throw notAVideo;

    VideoInfo info;
    info.videoCodec = fields["codec_name"];
    info.width = static_cast<int>(number(fields["width"]));
    info.height = static_cast<int>(number(fields["height"]));
    info.frameRate = fraction(fields["avg_frame_rate"]);
    const auto known = [](const std::string& value) {
        return value == "unknown" || value == "reserved" || value == "N/A" ? std::string() : value;
    };
    info.colourSpace = known(fields["color_space"]);
    info.colourPrimaries = known(fields["color_primaries"]);
    info.colourTransfer = known(fields["color_transfer"]);
    info.duration = number(fields["duration"]);

    const ProcessResult sound = run({"ffprobe", "-v", "error", "-select_streams", "a", "-show_entries",
                                     "stream=index", "-of", "csv=p=0", path});
    info.hasSound = !sound.output.empty();

    const ProcessResult frames = run({"ffprobe", "-v", "error", "-select_streams", "V:0", "-show_entries",
                                      "packet=pts_time", "-of", "csv=p=0", path});
    std::istringstream lines(frames.output);
    for (std::string line; std::getline(lines, line);) {
        if (!line.empty() && line[0] != 'N') info.frameTimes.push_back(number(line));
    }
    if (info.frameTimes.empty() || info.width <= 0 || info.height <= 0) throw notAVideo;
    return info;
}

}  // namespace storylab
