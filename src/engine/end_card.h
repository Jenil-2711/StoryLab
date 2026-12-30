#pragma once

#include <filesystem>
#include <optional>

#include "engine/video_info.h"

namespace storylab {

struct EndCard {
    int frames = 0;      // how many frames the end card lasts
    double start = 0;    // when it starts, in seconds
    double length = 0;   // how long it lasts, in seconds
};

// Looks for the Instagram end card. Returns nothing if there is none.
std::optional<EndCard> findEndCard(const std::filesystem::path& file, const VideoInfo& info);

}  // namespace storylab
