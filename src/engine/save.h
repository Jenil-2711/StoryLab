#pragma once

#include <filesystem>
#include <functional>

namespace storylab {

// Saves under a temporary name first, so a failure never leaves half a video
// that looks finished. An existing file is never replaced. Throws Error if it fails.
void saveSafely(const std::filesystem::path& output, const std::function<bool(const std::filesystem::path&)>& save);

}  // namespace storylab
