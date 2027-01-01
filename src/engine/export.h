#pragma once

#include <filesystem>
#include <vector>

#include "engine/process.h"

namespace storylab {

// What to do when a clip has another shape than the finished video.
enum class Fit {
    ShowAll,  // all of it, on a soft blurred background
    Fill,     // fill the picture, and cut off the sides that stick out
};

// A piece of a video, from "start" to "end" in seconds.
struct Clip {
    std::filesystem::path file;
    double start = 0;
    double end = 0;
    Fit fit = Fit::ShowAll;
};

// Every finished video is upright, like a reel.
constexpr int kExportWidth = 1080;
constexpr int kExportHeight = 1920;
constexpr int kExportRate = 30;  // frames per second

// How many frames a clip gets in the finished video.
long exportFrames(const Clip& clip);

// Joins clips into one video. The clips are not changed, and an existing file is
// never replaced. Throws Error if something goes wrong, and Cancelled if
// "progress" stopped it.
void exportVideo(const std::vector<Clip>& clips, const std::filesystem::path& output, const Progress& progress = nullptr);

}  // namespace storylab
