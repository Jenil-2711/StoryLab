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
    double volume = 1;  // 0 is silent
    double fadeIn = 0;  // of the sound, in seconds
    double fadeOut = 0;
};

// A picture that lies on top of the video for a while, such as a text.
struct Overlay {
    std::filesystem::path picture;  // a PNG, already in its final size
    int x = 0, y = 0;               // its left top corner in the finished video
    double at = 0, length = 0;      // when it is shown, in seconds
    double fadeIn = 0, fadeOut = 0;
};

// A piece of a song under the video.
struct Music {
    std::filesystem::path file;
    double start = 0, end = 0;  // which piece of the song
    double at = 0;              // when it begins in the finished video
    double volume = 1;
    double fadeIn = 0, fadeOut = 0;
};

// Everything that makes up one finished video.
struct Composition {
    std::vector<Clip> clips;
    std::vector<Overlay> overlays = {};  // later ones lie on top
    std::vector<Music> music = {};
};

// How much of something is there, from 0 to 1, while it fades in and out. "into"
// is how long it has been going on.
double fadeAt(double into, double length, double fadeIn, double fadeOut);

// Every finished video is upright, like a reel.
constexpr int kExportWidth = 1080;
constexpr int kExportHeight = 1920;
constexpr int kExportRate = 30;  // frames per second

// How many frames a clip gets in the finished video.
long exportFrames(const Clip& clip);

// Makes one video out of everything. Nothing that goes in is changed, and an existing file is
// never replaced. Throws Error if something goes wrong, and Cancelled if
// "progress" stopped it.
void exportVideo(const Composition& video, const std::filesystem::path& output, const Progress& progress = nullptr);

}  // namespace storylab
