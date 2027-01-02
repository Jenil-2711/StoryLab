// Tests for the engine and the command. The clips are drawn by ffmpeg while
// the tests run, so no real reels are needed. Run with: ctest --test-dir build
#include <algorithm>
#include <cmath>
#include <cstdint>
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
#include "engine/export.h"
#include "engine/frames.h"
#include "engine/marks.h"
#include "engine/process.h"
#include "engine/score.h"
#include "engine/video_info.h"
#include "engine/watermark.h"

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

struct TestClip {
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
void makeClip(const fs::path& file, const TestClip& clip) {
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
    TestClip wide, dark, silent;
    wide.size = "480x270";
    dark.dark = true;
    silent.sound = false;
    const std::vector<std::pair<std::string, TestClip>> clips = {
        {"tall", TestClip()}, {"wide", wide}, {"dark", dark}, {"silent", silent}};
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
    TestClip plain, frozen;
    plain.endCard = false;
    frozen.endCard = false;
    frozen.frozenEnding = true;
    const std::vector<std::pair<std::string, TestClip>> clips = {{"plain", plain}, {"frozen", frozen}};
    for (const auto& [name, clip] : clips) {
        const fs::path file = folder / (name + ".mp4");
        makeClip(file, clip);
        check(!cleanReel(file, {}).cleaned, name + ": left alone");
        check(!fs::exists(folder / (name + "_clean.mp4")), name + ": no new file");
    }
}

void testFramesStoredOutOfOrder(const fs::path& folder) {
    TestClip clip;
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

// Draws a pretend watermark, a logo with a made-up handle under it, as a
// see-through picture. Sizes are for a video 540 pixels wide.
void drawWatermark(const fs::path& file) {
    const int width = 120, height = 64;
    std::string pixels(size_t(width) * height * 4, '\0');
    const auto paint = [&](int x, int y) {
        for (int c = 0; c < 4; ++c) pixels[(size_t(y) * width + x) * 4 + c] = char(c == 3 ? 235 : 255);
    };
    for (int y = 0; y < 32; ++y) {
        for (int x = 0; x < 32; ++x) {
            const double dx = std::abs(x - 15.5), dy = std::abs(y - 15.5);
            const double cornerX = std::max(dx - 7, 0.0), cornerY = std::max(dy - 7, 0.0);
            const double corner = std::sqrt(cornerX * cornerX + cornerY * cornerY);
            const double ring = std::sqrt(dx * dx + dy * dy);
            const bool dot = std::abs(x - 24.5) <= 2 && std::abs(y - 7.5) <= 2;
            if ((corner <= 9 && corner >= 6) || (ring <= 8.5 && ring >= 5.5) || dot) paint(x, y);
        }
    }
    // Letters: an upright line each, with bars at different heights, so that
    // no two are alike.
    for (int letter = 0; letter < 9; ++letter) {
        const int left = 1 + letter * 12;
        for (int y = 53; y < 64; ++y) {
            for (int x = 0; x < 8; ++x) {
                if (x < 3 || (y - 53 + letter * letter) % (5 + letter % 4) < 2) paint(left + x, y);
            }
        }
    }
    std::ofstream out(file, std::ios::binary);
    out << "P7\nWIDTH " << width << "\nHEIGHT " << height << "\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n" << pixels;
}

// The average difference between two clips, in one area, from 0 to 255.
double difference(const fs::path& a, const fs::path& b, const std::string& area) {
    const auto read = [&](const fs::path& file) {
        return run({"ffmpeg", "-v", "error", "-i", ffmpegPath(file), "-vf", "crop=" + area, "-pix_fmt", "gray", "-f",
                    "rawvideo", "-"}).output;
    };
    const std::string one = read(a), two = read(b);
    if (one.empty() || one.size() != two.size()) return 255;
    double total = 0;
    for (size_t i = 0; i < one.size(); ++i) total += std::abs(int(uint8_t(one[i])) - int(uint8_t(two[i])));
    return total / one.size();
}

// Draws the same clip with and without a watermark. Like Instagram's, its logo
// comes first, then the handle, and it swaps sides later on.
void makeMarkedClips(const fs::path& folder, const std::string& picture, const std::string& quality,
                     const std::string& swapAt = "2.99") {
    const fs::path mark = folder / "mark.pam";
    drawWatermark(mark);
    const std::vector<std::string> save = {"-frames:v", "150", "-c:v", "libx264", "-crf", quality, "-preset", "veryfast",
                                           "-pix_fmt", "yuv420p"};
    std::vector<std::string> first = {"ffmpeg", "-v", "error", "-y", "-f", "lavfi", "-i", picture};
    std::vector<std::string> second = first;
    second.insert(second.end(),
                  {"-loop", "1", "-framerate", "30", "-i", ffmpegPath(mark), "-filter_complex",
                   "[1]split[a][b];[b]split[logo][text];"
                   "[logo]crop=32:32:0:0[logo];[text]crop=120:12:0:52[text];"
                   "[0][logo]overlay=470:230:enable='between(t,0.13," + swapAt + ")'[v];"
                   "[text]fade=in:st=0.83:d=0.17:alpha=1[text];"
                   "[v][text]overlay=x=393:y='282+13*clip(1-(t-0.867)/0.167,0,1)':enable='between(t,0.83," + swapAt + ")'[v];"
                   "[v][a]overlay=65:635:enable='gte(t," + swapAt + ")'"});
    first.insert(first.end(), save.begin(), save.end());
    second.insert(second.end(), save.begin(), save.end());
    first.push_back(ffmpegPath(folder / "plain.mp4"));
    second.push_back(ffmpegPath(folder / "marked.mp4"));
    if (run(first).exitCode != 0 || run(second).exitCode != 0) throw std::runtime_error("ffmpeg could not draw the clips");
}

void testRemovesWatermark(const fs::path& folder) {
    makeMarkedClips(folder, "mandelbrot=s=540x960:r=30:start_scale=2:end_scale=0.4:end_pts=150", "12");
    const fs::path plain = folder / "plain.mp4", marked = folder / "marked.mp4";
    const VideoInfo info = readVideoInfo(marked);
    const auto found = findWatermark(FrameSource::open(marked, info, info.frameTimes.size()));
    check(found.has_value(), "watermark found");
    if (found) {
        check(found->switches.size() == 1 && std::abs(int(found->switches[0]) - 90) <= 1, "side switch found");
        check(!found->hasSongName, "no song name imagined");
    }
    check(!findWatermark(FrameSource::open(plain, info, info.frameTimes.size())), "no watermark imagined");

    const CleanResult result = cleanReel(marked, {});
    check(result.cleaned && result.watermarkRemoved && result.secondsCut == 0, "watermark removed, nothing cut");
    check(frameCount(result.output) == 150, "every frame kept");
    for (const std::string area : {"130:90:385:220", "130:80:55:625"}) {
        const double before = difference(plain, marked, area), after = difference(plain, result.output, area);
        check(after < before / 3, "watermark area looks right again: " + std::to_string(before) + " to " + std::to_string(after));
    }
    check(difference(plain, result.output, "540:180:0:0") < 3, "the rest of the picture is unchanged");

    CleanOptions keep;
    keep.keepWatermark = true;
    check(!cleanReel(marked, keep).cleaned, "--keep-watermark leaves it alone");
}

// When the picture moves behind the watermark, what is hidden now can be seen a
// moment earlier or later, so it should come back almost exactly. The picture
// here is a single detailed one that scrolls past.
void testBringsBackHiddenPicture(const fs::path& folder) {
    makeMarkedClips(folder, "mandelbrot=s=540x1500:r=30:start_scale=0.8:end_scale=0.8:maxiter=300,trim=end_frame=1,"
                    "noise=c0s=70:c0_seed=7,gblur=sigma=1.5,lutyuv=y=val*0.6,loop=-1:1,setpts=N/30/TB,crop=540:960:0:n*3", "12");
    const CleanResult result = cleanReel(folder / "marked.mp4", {});
    check(result.watermarkRemoved, "watermark removed from a moving picture");
    for (const std::string area : {"130:90:385:220", "130:80:55:625"}) {
        const double before = difference(folder / "plain.mp4", folder / "marked.mp4", area);
        const double after = difference(folder / "plain.mp4", result.output, area);
        check(after < before / 6, "hidden picture brought back: " + std::to_string(before) + " to " + std::to_string(after));
    }
}

// On black, even a very faint leftover shows once the screen is bright enough.
void checkNothingLeftOnBlack(const fs::path& folder, const std::string& swapAt) {
    makeMarkedClips(folder, "color=black:s=540x960:r=30:d=5", "28", swapAt);
    const CleanResult result = cleanReel(folder / "marked.mp4", {});
    check(result.watermarkRemoved, "watermark removed from black");
    const std::string pixels = run({"ffmpeg", "-v", "error", "-i", ffmpegPath(result.output), "-pix_fmt", "gray", "-f",
                                    "rawvideo", "-"}).output;
    check(pixels.size() == size_t(540) * 960 * 150, "every frame can be read");
    size_t visible = 0;
    for (char pixel : pixels) visible += uint8_t(pixel) > 3;
    check(visible < 150, "nothing left on black: " + std::to_string(visible) + " pixels in 150 frames");
}

void testLeavesNoGhost(const fs::path& folder) { checkNothingLeftOnBlack(folder, "2.99"); }

// The watermark may swap sides just before the reel ends.
void testLateSwap(const fs::path& folder) { checkNothingLeftOnBlack(folder, "4.69"); }

// The handle lies across the straight line between a black bar and the picture.
void testKeepsBarsStraight(const fs::path& folder) {
    makeMarkedClips(folder, "gradients=s=540x960:r=30:d=5:c0=0x3050a0:c1=0xf0e0b0:x0=0:y0=300:x1=540:y1=900:speed=0.02:seed=5,"
                            "drawbox=x=0:y=0:w=iw:h=288:c=black:t=fill", "12");
    const fs::path plain = folder / "plain.mp4", marked = folder / "marked.mp4";
    const VideoInfo info = readVideoInfo(marked);
    const auto found = findWatermark(FrameSource::open(marked, info, info.frameTimes.size()));
    check(found && std::abs(found->bars.top - 288) <= 1 && found->bars.bottom == 960, "the bar is found");
    const CleanResult result = cleanReel(marked, {});
    for (const char* const area : {"124:5:391:283", "124:6:391:288"}) {
        const double before = difference(plain, marked, area), after = difference(plain, result.output, area);
        check(before > 8 && after < 1.5, std::string("nothing crosses the line at ") + area + ": " + std::to_string(before) + " to " + std::to_string(after));
    }
}

void testNeverOverwrites(const fs::path& folder) {
    const fs::path file = folder / "my brother's reel \"1\".mp4";  // awkward names must work too
    makeClip(file, TestClip());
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

void testProgressAndCancel(const fs::path& folder) {
    makeMarkedClips(folder, "color=black:s=540x960:r=30:d=5", "28");
    double last = -1;
    bool forwards = true;
    CleanOptions options;
    options.progress = [&](double done) {
        forwards = forwards && done >= last && done <= 1;
        last = done;
        return true;
    };
    check(cleanReel(folder / "marked.mp4", options).cleaned, "cleaned while reporting progress");
    check(forwards && last > 0.99, "progress goes from start to end");

    const auto files = [&] { return std::distance(fs::directory_iterator(folder), fs::directory_iterator()); };
    const auto before = files();
    for (const double stopAt : {0.05, 0.6}) {
        options.progress = [&](double done) { return done < stopAt; };
        bool stopped = false;
        try {
            cleanReel(folder / "marked.mp4", options);
        } catch (const Cancelled&) {
            stopped = true;
        }
        check(stopped && files() == before, "stopping leaves no files behind");
    }
}

// A picture that moves around, with or without a white sign that stands still.
void makeSignClip(const fs::path& file, bool sign) {
    std::string filter = "trim=end_frame=1,loop=89:1,setpts=N/30/TB,crop=360:640:x='60+50*sin(2*t)':y='80+60*cos(3*t)'";
    if (sign) {
        filter += ",drawbox=x=230:y=100:w=60:h=40:t=6:color=white:enable='lt(t,1.5)',drawbox=x=250:y=114:w=20:h=12:t=fill:color=white:enable='lt(t,1.5)'";
    }
    const auto made = run({"ffmpeg", "-v", "error", "-y", "-f", "lavfi", "-i", "mandelbrot=s=520x800:r=30", "-f", "lavfi", "-i",
                           "sine=duration=3", "-vf", filter, "-c:v", "libx264", "-crf", "12", "-bf", "0", "-pix_fmt", "yuv420p",
                           "-c:a", "aac", "-shortest", ffmpegPath(file)});
    if (made.exitCode != 0) throw std::runtime_error("ffmpeg could not draw the clip " + file.string());
}

// The average difference between two videos in one part of the picture, between two moments.
double difference(const fs::path& one, const fs::path& two, const std::string& part, const std::string& from, const std::string& length) {
    const auto read = [&](const fs::path& file) {
        return run({"ffmpeg", "-v", "error", "-i", ffmpegPath(file), "-ss", from, "-t", length, "-vf", "crop=" + part,
                    "-pix_fmt", "gray", "-f", "rawvideo", "-"}).output;
    };
    const std::string a = read(one), b = read(two);
    if (a.empty() || a.size() != b.size()) return 1e9;
    double total = 0;
    for (size_t i = 0; i < a.size(); ++i) total += std::abs(int(uint8_t(a[i])) - int(uint8_t(b[i])));
    return total / double(a.size());
}

void testMarkedByHand(const fs::path& folder) {
    makeSignClip(folder / "true.mp4", false);
    makeSignClip(folder / "sign.mp4", true);
    const std::string sign = "60:40:230:100", elsewhere = "360:300:0:300";
    CleanOptions options;
    options.marks = {{0.58, 0.12, 0.3, 0.14, 0, 1.5}};  // drawn loosely around it
    const auto clean = [&](const std::string& name) {
        options.output = folder / name;
        check(cleanReel(folder / "sign.mp4", options).watermarkRemoved, name + ": cleaned");
        return folder / name;
    };

    const double before = difference(folder / "true.mp4", folder / "sign.mp4", sign, "0.2", "1.2");
    const double after = difference(folder / "true.mp4", clean("rebuilt.mp4"), sign, "0.2", "1.2");
    check(before > 20 && after < 0.2 * before, "the picture is back: " + std::to_string(before) + " to " + std::to_string(after));
    check(difference(folder / "sign.mp4", folder / "rebuilt.mp4", elsewhere, "0", "3") < 2, "the rest is left alone");
    check(difference(folder / "sign.mp4", folder / "rebuilt.mp4", sign, "1.6", "1.2") < 2, "nothing changes after the mark ends");

    options.method = Method::Blur;
    const fs::path blurred = clean("blurred.mp4");
    check(difference(folder / "sign.mp4", blurred, sign, "0.2", "1.2") > 10, "blur changes the mark");
    check(difference(folder / "sign.mp4", blurred, elsewhere, "0", "3") < 2, "blur leaves the rest alone");

    options.method = Method::Crop;
    const VideoInfo cropped = readVideoInfo(clean("cropped.mp4"));
    check(cropped.width == 360 && cropped.height > 400 && cropped.height < 490, "crop keeps the biggest part without the mark");
    check(cropped.hasSound && frameCount(folder / "cropped.mp4") == 90, "crop keeps the sound and every frame");

    options.output.reset();
    options.marks = {{0.2, 0.2, 0.6, 0.6}};
    checkFails([&] { cleanReel(folder / "sign.mp4", options); }, "cropping away the middle");
    options.method = Method::Rebuild;
    for (const Mark& wrong : {Mark{1.2, 0, 0.1, 0.1}, Mark{0, 0, 0, 0.1}, Mark{0, 0, 1, 1}, Mark{0, 0, 0.1, 0.1, 50, 60}}) {
        options.marks = {wrong};
        checkFails([&] { cleanReel(folder / "sign.mp4", options); }, "a mark that makes no sense");
    }
}

void testBiggestFreePart() {
    const Box all = biggestFreePart({}, 100, 200);
    check(all.width == 100 && all.height == 200, "no marks: everything is kept");
    const Box below = biggestFreePart({{60, 10, 40, 30}}, 100, 200);
    check(below.x == 0 && below.y == 40 && below.width == 100 && below.height == 160, "a mark at the top");
    const Box between = biggestFreePart({{60, 10, 40, 30}, {0, 170, 50, 20}}, 100, 200);
    check(between.y == 40 && between.height == 130 && between.width == 100, "between two marks");
}

void testScore(const fs::path& folder) {
    makeSignClip(folder / "one.mp4", false);
    makeSignClip(folder / "two.mp4", true);
    const Score same = scoreReel(folder / "one.mp4", folder / "one.mp4");
    check(same.pictureChange == 0 && same.soundSame && same.frames == 90, "a video is the same as itself");
    check(!same.hasWatermark, "no watermark is made up");
    const Score other = scoreReel(folder / "one.mp4", folder / "two.mp4");
    check(other.pictureChange > 0, "a change in the picture is noticed");
    check(run({"ffmpeg", "-v", "error", "-y", "-i", (folder / "one.mp4").string(), "-c:v", "copy", "-c:a", "aac", "-b:a", "32k",
               (folder / "sound.mp4").string()}).exitCode == 0, "made another sound");
    check(!scoreReel(folder / "one.mp4", folder / "sound.mp4").soundSame, "a change in the sound is noticed");
    check(peakMemory() > 1, "memory is measured");
}

void testManyAtOnce(const fs::path& folder, const std::string& storylab) {
    const fs::path reels = folder / "my reels";
    fs::create_directory(reels);
    makeClip(reels / "a.mp4", TestClip());
    fs::copy_file(reels / "a.mp4", reels / "c.MP4");
    std::ofstream(reels / "b.mp4") << "this is not a video";
    std::ofstream(reels / "notes.txt") << "nor is this";
    TestClip plain;
    plain.endCard = false;
    makeClip(reels / "d.mp4", plain);

    const ProcessResult first = run({storylab, "clean", reels.string()});
    check(first.exitCode == 1, "one failure is reported");
    check(first.output.find("2 cleaned, 1 skipped, 1 failed") != std::string::npos, "the summary counts them: " + first.output);
    check(fs::exists(reels / "a_clean.mp4") && fs::exists(reels / "c_clean.MP4"), "a failure does not stop the rest");
    const ProcessResult again = run({storylab, "clean", reels.string()});
    check(again.output.find("already there: 2") != std::string::npos && !fs::exists(reels / "a_clean_2.mp4") &&
              !fs::exists(reels / "a_clean_clean.mp4"), "a second time cleans nothing twice");
}

// A video of one colour, with or without a tone.
void makeColour(const fs::path& file, const std::string& colour, const std::string& size, int rate, bool sound) {
    std::vector<std::string> command = {"ffmpeg", "-v", "error", "-y", "-f", "lavfi", "-i",
                                        "color=" + colour + ":s=" + size + ":r=" + std::to_string(rate) + ":d=3"};
    if (sound) command.insert(command.end(), {"-f", "lavfi", "-i", "sine=frequency=440:sample_rate=44100:duration=3"});
    command.insert(command.end(), {"-vf", "scale=out_color_matrix=bt709:out_range=tv,format=yuv420p", "-colorspace", "bt709", "-c:v", "libx264", "-c:a", "aac", ffmpegPath(file)});
    if (run(command).exitCode != 0) throw std::runtime_error("ffmpeg could not draw " + file.string());
}

void testExport(const fs::path& folder) {
    makeColour(folder / "red.mp4", "red", "1080x1920", 30, true);
    makeColour(folder / "blue wide.mp4", "blue", "640x360", 25, false);
    makeColour(folder / "it's green.mp4", "green", "720x720", 60, true);
    const std::vector<Clip> clips = {{folder / "red.mp4", 0.5, 1.5, Fit::ShowAll},
                                     {folder / "blue wide.mp4", 1, 2.5, Fit::Fill},
                                     {folder / "it's green.mp4", 0, 0.7, Fit::ShowAll},
                                     {folder / "red.mp4", 2.5, 3, Fit::ShowAll}};
    const fs::path joined = folder / "joined.mp4";
    double last = 0;
    bool forwards = true;
    exportVideo({clips}, joined, [&](double done) {
        forwards = forwards && done >= last;
        last = done;
        return true;
    });
    check(forwards && last == 1, "progress goes from start to end");

    const VideoInfo info = readVideoInfo(joined);
    check(info.width == kExportWidth && info.height == kExportHeight, "the video is upright");
    check(info.frameTimes.size() == 30 + 45 + 21 + 15, "every clip has the right number of frames: " + std::to_string(info.frameTimes.size()));
    check(info.hasSound && std::abs(info.duration - 3.7) < 0.05, "picture and sound have the right length");
    std::vector<double> times = info.frameTimes;
    std::sort(times.begin(), times.end());  // frames can be stored out of order
    bool even = true;
    for (size_t i = 1; i < times.size(); ++i) even = even && std::abs(times[i] - times[i - 1] - 1.0 / kExportRate) < 0.001;
    check(even, "no gaps between the clips");

    // The colour of the middle of every frame shows exactly where each cut is.
    const std::string pixels = run({"ffmpeg", "-v", "error", "-i", ffmpegPath(joined), "-vf", "scale=1:1:flags=area", "-pix_fmt",
                                    "rgb24", "-f", "rawvideo", "-"}).output;
    std::string colours;
    for (size_t i = 0; i + 2 < pixels.size(); i += 3) {
        const uint8_t r = uint8_t(pixels[i]), g = uint8_t(pixels[i + 1]), b = uint8_t(pixels[i + 2]);
        colours += r > g && r > b ? 'r' : b > g ? 'b' : 'g';
    }
    check(colours == std::string(30, 'r') + std::string(45, 'b') + std::string(21, 'g') + std::string(15, 'r'),
          "every cut is at exactly the right frame: " + colours);

    checkFails([&] { exportVideo({clips}, joined); }, "exporting over an existing file");
    checkFails([&] { exportVideo({}, folder / "none.mp4"); }, "exporting nothing");
    checkFails([&] { exportVideo({{{folder / "gone.mp4", 0, 1, Fit::Fill}}}, folder / "none.mp4"); }, "a clip that is gone");
    const auto files = [&] { return std::distance(fs::directory_iterator(folder), fs::directory_iterator()); };
    const auto before = files();
    bool stopped = false;
    try {
        exportVideo({clips}, folder / "stopped.mp4", [](double done) { return done < 0.3; });
    } catch (const Cancelled&) {
        stopped = true;
    }
    check(stopped && files() == before, "stopping leaves nothing behind");
}

// How loud a video is in each tenth of a second, from 0 to 1.
std::vector<double> loudnessOf(const fs::path& file) {
    const std::string sound = run({"ffmpeg", "-v", "error", "-i", ffmpegPath(file), "-map", "0:a:0", "-ac", "1", "-ar", "8000", "-f", "s16le", "-"}).output;
    std::vector<double> loud;
    for (size_t start = 0; start + 1600 <= sound.size(); start += 1600) {
        double highest = 0;
        for (size_t i = start; i < start + 1600; i += 2) {
            highest = std::max(highest, std::abs(double(int16_t(uint8_t(sound[i]) | uint8_t(sound[i + 1]) << 8))) / 32768);
        }
        loud.push_back(highest);
    }
    return loud;
}

void testTextAndMusic(const fs::path& folder) {
    makeColour(folder / "red.mp4", "red", "1080x1920", 30, true);
    makeColour(folder / "blue.mp4", "blue", "1080x1920", 30, false);
    const auto draw = [&](const std::string& input, const std::string& file) {
        check(run({"ffmpeg", "-v", "error", "-y", "-f", "lavfi", "-i", input, "-frames:v", "1", (folder / file).string()}).exitCode == 0, "drew " + file);
    };
    draw("color=white:s=200x100,format=rgba", "sign.png");
    check(run({"ffmpeg", "-v", "error", "-y", "-f", "lavfi", "-i", "aevalsrc='0.5*sin(1000*2*PI*t)|0.5*sin(1000*2*PI*t)':s=44100:d=10", (folder / "song.wav").string()}).exitCode == 0, "made a song");

    Composition video;
    video.clips = {{folder / "red.mp4", 0, 2}, {folder / "blue.mp4", 0, 2}};
    video.clips[0].volume = 0;
    // The sign lies across the cut. The music starts after one second.
    video.overlays = {{folder / "sign.png", 100, 300, 1, 2, 0.5, 0.5}};
    video.music = {{folder / "song.wav", 3, 10, 1, 0.5, 1, 1}};
    exportVideo(video, folder / "done.mp4");
    check(readVideoInfo(folder / "done.mp4").frameTimes.size() == 120, "text and music do not change the length");

    const std::string pixels = run({"ffmpeg", "-v", "error", "-i", (folder / "done.mp4").string(), "-vf", "crop=100:50:150:325,scale=1:1:flags=area",
                                    "-pix_fmt", "rgb24", "-f", "rawvideo", "-"}).output;
    const auto green = [&](int frame) { return int(uint8_t(pixels[size_t(frame) * 3 + 1])); };  // only the sign has any
    check(green(29) < 20 && green(91) < 20, "the sign is not there before and after");
    check(green(50) > 240 && green(59) > 240 && green(60) > 240 && green(70) > 240, "and stays across the cut");
    check(std::abs(green(37) - 128) < 40 && std::abs(green(82) - 128) < 40, "it fades in and out: " + std::to_string(green(37)) + ", " + std::to_string(green(82)));
    const std::string beside = run({"ffmpeg", "-v", "error", "-i", (folder / "done.mp4").string(), "-vf", "select=eq(n\\,50),crop=80:80:0:300,scale=1:1", "-frames:v", "1",
                                    "-pix_fmt", "rgb24", "-f", "rawvideo", "-"}).output;
    check(beside.size() == 3 && uint8_t(beside[1]) < 20, "beside the sign nothing changes");

    const std::vector<double> loud = loudnessOf(folder / "done.mp4");
    check(loud.size() >= 39 && loud[3] < 0.01 && loud[8] < 0.01, "a muted clip is silent");
    check(loud[14] > 0.08 && loud[14] < 0.16, "the music fades in: " + std::to_string(loud[14]));
    check(std::abs(loud[25] - 0.25) < 0.03, "the music has its volume: " + std::to_string(loud[25]));
    check(loud[38] < 0.06, "the music fades out where the video ends: " + std::to_string(loud[38]));
}

void testClearErrors(const fs::path& folder) {
    checkFails([&] { readVideoInfo(folder / "missing.mp4"); }, "a missing file");
    checkFails([&] { readVideoInfo(folder); }, "a folder");
    std::ofstream(folder / "notes.mp4") << "this is not a video";
    checkFails([&] { readVideoInfo(folder / "notes.mp4"); }, "a file that is not a video");
    checkFails([] { run({"storylab-no-such-program"}); }, "a program that is not installed");

    TestClip plain;
    plain.endCard = false;
    makeClip(folder / "short.mp4", plain);
    CleanOptions tooMuch;
    tooMuch.secondsToCut = 60;
    checkFails([&] { cleanReel(folder / "short.mp4", tooMuch); }, "cutting more than the whole video");
}

void testCommand(const fs::path& folder, const std::string& storylab) {
    const std::string file = (folder / "command.mp4").string();
    makeClip(file, TestClip());
    check(run({storylab, "--version"}).output.rfind("StoryLab ", 0) == 0, "--version prints the version");
    check(run({storylab, "info", file}).output.find("270 x 480") != std::string::npos, "info shows the size");
    check(run({storylab, "clean", file}).exitCode == 0, "clean works");
    check(fs::exists(folder / "command_clean.mp4"), "clean saves a new file");
    const std::vector<std::vector<std::string>> mistakes = {
        {storylab, "clean"},          {storylab, "clean", file, "--end", "abc"}, {storylab, "clean", file, "--end", "-1"},
        {storylab, "clean", file, "--end"}, {storylab, "clean", file, "--what"},  {storylab, "dance"},
        {storylab, "clean", file, "--mark", "1,2,3"}, {storylab, "clean", file, "--mark", "90,1,20,5"},
        {storylab, "clean", file, "--method", "smudge"}, {storylab, "clean", file, file, "-o", "x.mp4"}};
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
        {"removes-watermark", testRemovesWatermark},
        {"brings-back-hidden-picture", testBringsBackHiddenPicture},
        {"leaves-no-ghost", testLeavesNoGhost},
        {"late-swap", testLateSwap},
        {"keeps-bars-straight", testKeepsBarsStraight},
        {"never-overwrites", testNeverOverwrites},
        {"progress-and-cancel", testProgressAndCancel},
        {"marked-by-hand", testMarkedByHand},
        {"biggest-free-part", [](const fs::path&) { testBiggestFreePart(); }},
        {"score", testScore},
        {"many-at-once", [&](const fs::path& folder) { testManyAtOnce(folder, storylab); }},
        {"export", testExport},
        {"text-and-music", testTextAndMusic},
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
