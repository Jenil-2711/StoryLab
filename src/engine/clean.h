#pragma once

#include <filesystem>
#include <optional>

namespace storylab {

struct CleanOptions {
    std::optional<std::filesystem::path> output;  // empty: "<name>_clean" beside the original
    std::optional<double> secondsToCut;           // empty: find the end card automatically
};

struct CleanResult {
    bool cleaned = false;           // false: no end card was found, so nothing was saved
    std::filesystem::path output;   // the new file
    double secondsCut = 0;
    bool reencoded = false;         // true: the video had to be saved again to cut exactly
};

// Saves a copy of the reel without its end card. The original file is never
// changed, and an existing file is never replaced.
CleanResult cleanReel(const std::filesystem::path& input, const CleanOptions& options);

}  // namespace storylab
