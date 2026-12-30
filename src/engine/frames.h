#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

#include "engine/process.h"
#include "engine/video_info.h"

namespace storylab {

// How a video is read as plain pictures. Every step that looks at frames uses
// the same settings, so frame number 100 is the same picture everywhere.
struct FrameSource {
    std::filesystem::path file;
    int width = 0;   // as shown, after any rotation stored in the file
    int height = 0;
    double frameRate = 30;
    size_t frames = 0;       // how many frames to read from the start
    bool evenTiming = true;  // false: frames are repeated or dropped to even them out
    double startTime = 0;    // when the first frame is shown

    static FrameSource open(const std::filesystem::path& file, const VideoInfo& info, size_t framesToKeep);

    // Starts reading. "gray" gives one byte per pixel, "yuv420p" gives full
    // brightness followed by two quarter-size colour planes.
    std::vector<std::string> readCommand(const std::string& pixelFormat) const;

    // The average of the yuv420p frames between two moments. Averaging frames
    // that show the same picture removes noise. Empty if there are none.
    std::vector<float> averageBetween(double from, double to) const;
};

}  // namespace storylab
