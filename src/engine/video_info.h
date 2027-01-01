#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace storylab {

struct VideoInfo {
    double duration = 0;  // seconds
    int width = 0;
    int height = 0;
    double frameRate = 0;
    std::string videoCodec;
    bool hasSound = false;

    // How colours are stored. Empty if the file does not say.
    std::string colourSpace;
    std::string colourPrimaries;
    std::string colourTransfer;

    // When each frame is stored in the file, in seconds, in file order.
    // Some videos store frames in a different order from how they are shown.
    std::vector<double> frameTimes;
};

// Reads the details of a video. Throws Error if the file is missing or is
// not a video.
VideoInfo readVideoInfo(const std::filesystem::path& file);

// A path that ffmpeg cannot mistake for an option or a web address.
std::string ffmpegPath(const std::filesystem::path& file);

// True if the name of a file looks like a video we can open.
bool isVideoName(const std::filesystem::path& file);

// The videos directly inside a folder, in order of name. Clean copies that
// StoryLab made ("..._clean.mp4") are left out.
std::vector<std::filesystem::path> videosIn(const std::filesystem::path& folder);

}  // namespace storylab
