#pragma once

#include <filesystem>
#include <optional>
#include <vector>

#include "engine/marks.h"
#include "engine/process.h"

namespace storylab {

// What to do with the watermark.
enum class Method {
    Rebuild,  // bring back the picture behind it
    Blur,     // make it unreadable
    Crop,     // cut off the sides of the video that it is on
};

struct CleanOptions {
    std::optional<std::filesystem::path> output;  // empty: "<name>_clean" beside the original
    std::optional<double> secondsToCut;           // empty: find the end card automatically
    bool keepEndCard = false;
    bool keepWatermark = false;
    Method method = Method::Rebuild;
    std::vector<Mark> marks;                      // empty: find the watermark automatically
    Progress progress;                            // empty: nobody is listening
};

struct CleanResult {
    bool cleaned = false;           // false: there was nothing to clean, so nothing was saved
    std::filesystem::path output;   // the new file
    double secondsCut = 0;          // 0: no end card was found
    bool watermarkRemoved = false;
    double seconds = 0;             // how long it took
    bool reencoded = false;         // true: the picture was saved again instead of copied
};

// Saves a copy of the reel without its end card and watermark. The original file is never
// changed, and an existing file is never replaced. Throws Error if something
// goes wrong, and Cancelled if "progress" stopped it.
CleanResult cleanReel(const std::filesystem::path& input, const CleanOptions& options);

}  // namespace storylab
