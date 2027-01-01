#pragma once

#include <filesystem>
#include <optional>

#include "engine/process.h"

namespace storylab {

struct CleanOptions {
    std::optional<std::filesystem::path> output;  // empty: "<name>_clean" beside the original
    std::optional<double> secondsToCut;           // empty: find the end card automatically
    bool keepEndCard = false;
    bool keepWatermark = false;
    Progress progress;                            // empty: nobody is listening
};

struct CleanResult {
    bool cleaned = false;           // false: there was nothing to clean, so nothing was saved
    std::filesystem::path output;   // the new file
    double secondsCut = 0;          // 0: no end card was found
    bool watermarkRemoved = false;
    bool reencoded = false;         // true: the picture was saved again instead of copied
};

// Saves a copy of the reel without its end card and watermark. The original file is never
// changed, and an existing file is never replaced. Throws Error if something
// goes wrong, and Cancelled if "progress" stopped it.
CleanResult cleanReel(const std::filesystem::path& input, const CleanOptions& options);

}  // namespace storylab
