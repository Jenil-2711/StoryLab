#include <cmath>
#include <cstdio>
#include <exception>
#include <iostream>
#include <string>
#include <vector>

#include "engine/clean.h"
#include "engine/process.h"
#include "engine/video_info.h"

namespace {

const char* const kHelp =
    "StoryLab cleans saved reels.\n"
    "\n"
    "  storylab clean <video>    Cut the end card, remove the watermark and save a\n"
    "                            clean copy\n"
    "  storylab info <video>     Show the details of a video\n"
    "  storylab --version        Show the version\n"
    "\n"
    "Options for clean:\n"
    "  --end <seconds>           Cut this many seconds from the end instead of\n"
    "                            finding the end card automatically\n"
    "  --keep-watermark          Only cut the end card. This is faster and keeps the\n"
    "                            picture exactly as it was\n"
    "  -o <file>                 Choose the name of the new file\n"
    "\n"
    "Your original video is never changed.\n";

double readSeconds(const std::string& text) {
    size_t used = 0;
    double seconds = 0;
    try {
        seconds = std::stod(text, &used);
    } catch (const std::exception&) {
        used = 0;
    }
    if (used == 0 || used != text.size() || !std::isfinite(seconds) || seconds <= 0) {
        throw storylab::Error("--end needs a number of seconds above 0, such as --end 3.9");
    }
    return seconds;
}

int clean(const std::vector<std::string>& args) {
    std::string input;
    storylab::CleanOptions options;
    for (size_t i = 0; i < args.size(); ++i) {
        const bool hasNext = i + 1 < args.size();
        if (args[i] == "--end") {
            options.secondsToCut = readSeconds(hasNext ? args[++i] : "");
        } else if (args[i] == "--keep-watermark") {
            options.keepWatermark = true;
        } else if (args[i] == "-o") {
            if (!hasNext) throw storylab::Error("-o needs a file name");
            options.output = args[++i];
        } else if (args[i].size() > 1 && args[i][0] == '-') {
            throw storylab::Error("Unknown option: " + args[i]);
        } else if (input.empty()) {
            input = args[i];
        } else {
            throw storylab::Error("Please give one video at a time. If its name has spaces, put it in quotes.");
        }
    }
    if (input.empty()) throw storylab::Error("Which video? For example: storylab clean reel.mp4");

    std::cout << "Cleaning..." << std::endl;
    const storylab::CleanResult result = storylab::cleanReel(input, options);
    if (!result.cleaned) {
        std::cout << "Nothing to clean was found, so no new file was made.\n"
                     "If there is an end card, cut it by hand, for example: --end 3.9\n";
        return 0;
    }
    if (result.secondsCut > 0) {
        std::printf("End card:   cut %.2f seconds\n", result.secondsCut);
    } else {
        std::printf("End card:   none found\n");
    }
    if (!options.keepWatermark) std::printf("Watermark:  %s\n", result.watermarkRemoved ? "removed" : "none found");
    std::printf("Saved:      %s\n", result.output.string().c_str());
    return 0;
}

int info(const std::vector<std::string>& args) {
    if (args.size() != 1) throw storylab::Error("Which video? For example: storylab info reel.mp4");
    const storylab::VideoInfo video = storylab::readVideoInfo(args[0]);
    std::printf("Length:      %.2f seconds\n", video.duration);
    std::printf("Size:        %d x %d\n", video.width, video.height);
    std::printf("Frame rate:  %.2f per second\n", video.frameRate);
    std::printf("Format:      %s\n", video.videoCodec.c_str());
    std::printf("Sound:       %s\n", video.hasSound ? "yes" : "no");
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    std::vector<std::string> args(argv + 1, argv + argc);
    if (args.empty() || args[0] == "--help" || args[0] == "-h") {
        std::cout << kHelp;
        return 0;
    }
    if (args[0] == "--version") {
        std::cout << "StoryLab " << STORYLAB_VERSION << "\n";
        return 0;
    }

    const std::string command = args[0];
    args.erase(args.begin());
    try {
        if (command == "clean") return clean(args);
        if (command == "info") return info(args);
        throw storylab::Error("Unknown command: " + command + ". Run storylab --help to see what it can do.");
    } catch (const std::exception& problem) {
        std::cerr << "Error: " << problem.what() << "\n";
        return 1;
    }
}
