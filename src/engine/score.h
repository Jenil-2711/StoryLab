#pragma once

#include <filesystem>

#include "engine/process.h"

namespace storylab {

// How well a reel was cleaned, measured the same way for every reel.
struct Score {
    bool hasWatermark = false;    // false: there was none, so the first three say nothing
    double leftBefore = 0;        // how clearly the watermark shows, from 0 to 100
    double leftAfter = 0;
    double flicker = 0;           // how much the cleaned part flickers, where 1 is the same as around it
    double pictureChange = 0;     // average change outside the watermark, out of 255
    bool soundSame = false;       // the sound is an exact copy, up to where it was cut
    size_t frames = 0;
};

// Compares a clean reel with its original. Throws Error if they do not belong together.
Score scoreReel(const std::filesystem::path& original, const std::filesystem::path& clean, const Progress& progress = nullptr);

// The most memory this program has used so far, in megabytes.
double peakMemory();

}  // namespace storylab
