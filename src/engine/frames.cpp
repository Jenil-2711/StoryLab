#include "engine/frames.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace storylab {

namespace fs = std::filesystem;

FrameSource FrameSource::open(const fs::path& file, const VideoInfo& info, size_t framesToKeep) {
    FrameSource source;
    source.file = file;
    source.frames = framesToKeep;
    if (info.frameRate > 0) source.frameRate = info.frameRate;

    std::vector<double> times = info.frameTimes;
    std::sort(times.begin(), times.end());
    source.startTime = std::max(0.0, times.front());
    for (size_t i = 0; i < framesToKeep; ++i) {
        const double expected = times.front() + i / source.frameRate;
        if (std::abs(times[i] - expected) > 0.6 / source.frameRate) source.evenTiming = false;
    }
    if (!source.evenTiming) {
        const double length = times[framesToKeep - 1] - times.front();
        source.frames = static_cast<size_t>(std::lround(length * source.frameRate)) + 1;
    }

    // Ask for one small header to learn the size after rotation. Odd sizes are
    // trimmed to even ones, which video files need.
    const ProcessResult first = run({"ffmpeg", "-v", "error", "-i", ffmpegPath(file), "-map", "0:V:0", "-frames:v", "1",
                                     "-vf", "crop=trunc(iw/2)*2:trunc(ih/2)*2", "-f", "image2pipe", "-c:v", "ppm", "-"});
    if (std::sscanf(first.output.c_str(), "P6 %d %d", &source.width, &source.height) != 2) {
        throw Error("Could not read the pictures in this video: " + file.string());
    }
    return source;
}

std::vector<std::string> FrameSource::readCommand(const std::string& pixelFormat) const {
    std::vector<std::string> command = {"ffmpeg", "-v", "error", "-i", ffmpegPath(file), "-map", "0:V:0",
                                        "-vf", "crop=trunc(iw/2)*2:trunc(ih/2)*2"};
    if (evenTiming) {
        command.insert(command.end(), {"-fps_mode", "passthrough"});
    } else {
        command.insert(command.end(), {"-fps_mode", "cfr", "-r", std::to_string(frameRate)});
    }
    command.insert(command.end(),
                   {"-frames:v", std::to_string(frames), "-pix_fmt", pixelFormat, "-f", "rawvideo", "-"});
    return command;
}

std::vector<float> FrameSource::averageBetween(double from, double to) const {
    const size_t size = size_t(width) * height * 3 / 2;
    std::vector<float> total(size);
    std::vector<unsigned char> frame(size);
    int count = 0;
    Stream video({"ffmpeg", "-v", "error", "-ss", std::to_string(from), "-i", ffmpegPath(file), "-map", "0:V:0", "-t",
                  std::to_string(to - from), "-vf", "crop=trunc(iw/2)*2:trunc(ih/2)*2", "-pix_fmt", "yuv420p", "-f",
                  "rawvideo", "-"},
                 Stream::Direction::FromProgram);
    for (; video.read(frame.data(), size) == size; ++count) {
        for (size_t i = 0; i < size; ++i) total[i] += frame[i];
    }
    if (count == 0) return {};
    for (float& value : total) value /= float(count);
    return total;
}

}  // namespace storylab
