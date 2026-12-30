// Tests for the engine and the command. The clips are drawn by ffmpeg while
// the tests run, so no real reels are needed. Run with: ctest --test-dir build
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

#include <unistd.h>

#include "engine/clean.h"
#include "engine/end_card.h"
#include "engine/process.h"
#include "engine/video_info.h"

namespace fs = std::filesystem;
using namespace storylab;

namespace {

int failures = 0;

void check(bool passed, const std::string& what) {
    if (passed) return;
    ++failures;
    std::cout << "    FAILED: " << what << "\n";
}

void checkFails(const std::function<void()>& action, const std::string& what) {
    try {
        action();
    } catch (const Error&) {
        return;
    }
    check(false, what + " should give an error");
}

struct Clip {
    std::string size = "270x480";
    bool endCard = true;
    bool frozenEnding = false;  // ends on a still picture, but with no logo
    bool dark = false;
    bool sound = true;
    bool framesInOrder = true;
};

constexpr int kReelFrames = 150;  // 5 seconds
constexpr int kCardFrames = 117;  // 3.9 seconds, as measured on real reels

// Draws a moving test picture and, if asked, an ending like Instagram's: the
// last frame frozen and darkened, with a logo going white, pink, white.
void makeClip(const fs::path& file, const Clip& clip) {
    const std::string logo = "drawbox=x=iw/2-0.07*iw:y=ih/2-0.13*iw:w=0.14*iw:h=0.14*iw:t=8:color=";
    std::string filter = clip.dark ? "drawbox=c=black:t=fill," : "";
    filter += "drawbox=x=0.86*iw:y=0.2*ih:w=0.07*iw:h=0.07*iw:t=2:color=white:enable='lt(t,4.99)'";
    if (clip.endCard || clip.frozenEnding) filter += ",tpad=stop_mode=clone:stop=" + std::to_string(kCardFrames);
    if (clip.endCard) {
        filter += ",drawbox=c=black@0.74:t=fill:enable='gte(t,4.99)'";
        filter += "," + logo + "white:enable='gte(t,4.99)'";
        filter += "," + logo + "0xE1306C:enable='between(t,5.6,7.6)'";
    }

    std::vector<std::string> command = {"ffmpeg", "-v", "error", "-y", "-f", "lavfi", "-i",
                                        "testsrc2=s=" + clip.size + ":r=30:d=5"};
    const auto add = [&command](std::vector<std::string> more) {
        command.insert(command.end(), more.begin(), more.end());
    };
    if (clip.sound) add({"-f", "lavfi", "-i", "sine=frequency=440:duration=8.9"});
    add({"-vf", filter, "-c:v", "libx264", "-preset", "veryfast", "-pix_fmt", "yuv420p"});
    if (clip.framesInOrder) add({"-bf", "0"});
    if (clip.sound) add({"-c:a", "aac", "-shortest"});
    add({ffmpegPath(file)});
    if (run(command).exitCode != 0) throw std::runtime_error("ffmpeg could not draw the clip " + file.string());
}

std::string contents(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

size_t frameCount(const fs::path& file) { return readVideoInfo(file).frameTimes.size(); }

void testFindsEndCard(const fs::path& folder) {
    Clip wide, dark, silent;
    wide.size = "480x270";
    dark.dark = true;
    silent.sound = false;
    const std::vector<std::pair<std::string, Clip>> clips = {
        {"tall", Clip()}, {"wide", wide}, {"dark", dark}, {"silent", silent}};
    for (const auto& [name, clip] : clips) {
        const fs::path file = folder / (name + ".mp4");
        makeClip(file, clip);
        const auto card = findEndCard(file, readVideoInfo(file));
        check(card.has_value(), name + ": end card found");
        if (card) check(card->frames == kCardFrames, name + ": found " + std::to_string(card->frames) + " frames");

        const CleanResult result = cleanReel(file, {});
        check(result.cleaned && !result.reencoded, name + ": cleaned without saving the video again");
        check(frameCount(result.output) == kReelFrames, name + ": every real frame kept, none of the card");
        const VideoInfo cleaned = readVideoInfo(result.output);
        check(cleaned.hasSound == clip.sound, name + ": sound kept as it was");
        check(std::abs(cleaned.duration - 5.0) < 0.05, name + ": sound and picture both end at the cut");
        check(!findEndCard(result.output, cleaned), name + ": no end card left");
    }
}

void testLeavesOtherReelsAlone(const fs::path& folder) {
    Clip plain, frozen;
    plain.endCard = false;
    frozen.endCard = false;
    frozen.frozenEnding = true;
    const std::vector<std::pair<std::string, Clip>> clips = {{"plain", plain}, {"frozen", frozen}};
    for (const auto& [name, clip] : clips) {
        const fs::path file = folder / (name + ".mp4");
        makeClip(file, clip);
        check(!cleanReel(file, {}).cleaned, name + ": left alone");
        check(!fs::exists(folder / (name + "_clean.mp4")), name + ": no new file");
    }
}

void testFramesStoredOutOfOrder(const fs::path& folder) {
    Clip clip;
    clip.framesInOrder = false;
    const fs::path file = folder / "reordered.mp4";
    makeClip(file, clip);
    // Try cuts on neighbouring frames, so that some fall between stored groups.
    bool someSavedAgain = false;
    for (int extra = 0; extra < 4; ++extra) {
        CleanOptions options;
        options.secondsToCut = (kCardFrames + extra) / 30.0;
        options.output = folder / ("reordered_" + std::to_string(extra) + ".mp4");
        someSavedAgain = cleanReel(file, options).reencoded || someSavedAgain;
        check(frameCount(*options.output) == size_t(kReelFrames - extra), "exact cut, " + std::to_string(extra));
    }
    check(someSavedAgain, "at least one of these cuts needs the video saved again");
}

void testNeverOverwrites(const fs::path& folder) {
    const fs::path file = folder / "my brother's reel \"1\".mp4";  // awkward names must work too
    makeClip(file, Clip());
    const std::string before = contents(file);

    const fs::path first = cleanReel(file, {}).output;
    const std::string firstBefore = contents(first);
    const fs::path second = cleanReel(file, {}).output;
    check(first != second, "a second run picks a new name");
    check(contents(first) == firstBefore, "the first result is untouched");
    check(contents(file) == before, "the original is untouched");

    CleanOptions ontoOriginal;
    ontoOriginal.output = file;
    checkFails([&] { cleanReel(file, ontoOriginal); }, "saving over the original");
    check(contents(file) == before, "the original is still untouched");
    for (const auto& entry : fs::directory_iterator(folder)) {
        check(entry.path().filename().string()[0] != '.', "no unfinished file left behind");
    }
}

void testClearErrors(const fs::path& folder) {
    checkFails([&] { readVideoInfo(folder / "missing.mp4"); }, "a missing file");
    checkFails([&] { readVideoInfo(folder); }, "a folder");
    std::ofstream(folder / "notes.mp4") << "this is not a video";
    checkFails([&] { readVideoInfo(folder / "notes.mp4"); }, "a file that is not a video");
    checkFails([] { run({"storylab-no-such-program"}); }, "a program that is not installed");

    Clip plain;
    plain.endCard = false;
    makeClip(folder / "short.mp4", plain);
    CleanOptions tooMuch;
    tooMuch.secondsToCut = 60;
    checkFails([&] { cleanReel(folder / "short.mp4", tooMuch); }, "cutting more than the whole video");
}

void testCommand(const fs::path& folder, const std::string& storylab) {
    const std::string file = (folder / "command.mp4").string();
    makeClip(file, Clip());
    check(run({storylab, "--version"}).output.rfind("StoryLab ", 0) == 0, "--version prints the version");
    check(run({storylab, "info", file}).output.find("270 x 480") != std::string::npos, "info shows the size");
    check(run({storylab, "clean", file}).exitCode == 0, "clean works");
    check(fs::exists(folder / "command_clean.mp4"), "clean saves a new file");
    const std::vector<std::vector<std::string>> mistakes = {
        {storylab, "clean"},          {storylab, "clean", file, "--end", "abc"}, {storylab, "clean", file, "--end", "-1"},
        {storylab, "clean", file, "--end"}, {storylab, "clean", file, "--what"},  {storylab, "dance"}};
    for (const auto& mistake : mistakes) check(run(mistake).exitCode == 1, "a mistake gives an error: " + mistake.back());
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2 || argc > 3) {
        std::cerr << "Usage: storylab_tests <path to storylab> [test name]\n";
        return 2;
    }
    const std::string only = argc == 3 ? argv[2] : "";
    const std::string storylab = argv[1];
    const std::vector<std::pair<std::string, std::function<void(const fs::path&)>>> tests = {
        {"finds-end-card", testFindsEndCard},
        {"leaves-other-reels-alone", testLeavesOtherReelsAlone},
        {"frames-out-of-order", testFramesStoredOutOfOrder},
        {"never-overwrites", testNeverOverwrites},
        {"clear-errors", testClearErrors},
        {"command", [&](const fs::path& folder) { testCommand(folder, storylab); }},
    };

    std::string pattern = (fs::temp_directory_path() / "storylab-tests-XXXXXX").string();
    if (!mkdtemp(pattern.data())) {
        std::cerr << "Could not make a temporary folder\n";
        return 2;
    }
    const fs::path root = pattern;
    int number = 0;
    for (const auto& [name, test] : tests) {
        if (!only.empty() && only != name) continue;
        std::cout << name << "\n";
        const fs::path folder = root / std::to_string(++number);
        fs::create_directory(folder);
        try {
            test(folder);
        } catch (const std::exception& problem) {
            check(false, problem.what());
        }
    }
    fs::remove_all(root);
    if (number == 0) {
        std::cerr << "There is no test called " << only << "\n";
        return 2;
    }
    std::cout << (failures == 0 ? "All tests passed\n" : std::to_string(failures) + " checks failed\n");
    return failures == 0 ? 0 : 1;
}
