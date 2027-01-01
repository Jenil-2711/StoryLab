#include <atomic>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#include <unistd.h>

#include "engine/clean.h"
#include "engine/process.h"
#include "engine/score.h"
#include "engine/video_info.h"

namespace fs = std::filesystem;

namespace {

const char* const kHelp =
    "StoryLab cleans saved reels.\n"
    "\n"
    "  storylab clean <videos>   Cut the end card, remove the watermark and save a\n"
    "                            clean copy. Give as many videos or folders as you like\n"
    "  storylab score <videos>   Clean each video for a moment and measure how well it went\n"
    "  storylab info <video>     Show the details of a video\n"
    "  storylab --version        Show the version\n"
    "\n"
    "Options for clean and score:\n"
    "  --end <seconds>           Cut this many seconds from the end instead of\n"
    "                            finding the end card automatically\n"
    "  --keep-end-card           Do not cut the end\n"
    "  --keep-watermark          Only cut the end card. This is faster and keeps the\n"
    "                            picture exactly as it was\n"
    "  --method <name>           What to do with the watermark:\n"
    "                              rebuild   bring back the picture behind it (usual)\n"
    "                              blur      make it unreadable\n"
    "                              crop      cut off the sides of the video it is on\n"
    "  --mark <x,y,w,h>          Say where the watermark is, instead of finding it: how far\n"
    "                            from the left and the top, how wide and how tall, all in\n"
    "                            percent of the picture. Add @from-to for some seconds\n"
    "                            only, such as --mark 80,25,18,8@0-9.4. Can be repeated\n"
    "\n"
    "Option for clean:\n"
    "  -o <file>                 Choose the name of the new file, for one video\n"
    "\n"
    "Your original videos are never changed.\n";

std::atomic<bool> stopped{false};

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

storylab::Mark readMark(const std::string& text) {
    storylab::Mark mark;
    int used = 0;
    const int length = int(text.size());
    if (std::sscanf(text.c_str(), "%lf,%lf,%lf,%lf%n", &mark.x, &mark.y, &mark.width, &mark.height, &used) == 4) {
        const int place = used;
        bool good = place == length;
        if (!good && std::sscanf(text.c_str() + place, "@%lf-%lf%n", &mark.from, &mark.to, &used) == 2) good = place + used == length;
        for (double* value : {&mark.x, &mark.y, &mark.width, &mark.height}) *value /= 100;
        if (good && mark.x >= 0 && mark.y >= 0 && mark.width > 0 && mark.height > 0 && mark.x + mark.width <= 1.0001 &&
            mark.y + mark.height <= 1.0001) {
            return mark;
        }
    }
    throw storylab::Error("--mark needs four numbers in percent of the picture, such as --mark 80,25,18,8");
}

storylab::Method readMethod(const std::string& text) {
    if (text == "rebuild") return storylab::Method::Rebuild;
    if (text == "blur") return storylab::Method::Blur;
    if (text == "crop") return storylab::Method::Crop;
    throw storylab::Error("--method can be rebuild, blur or crop");
}

struct Job {
    std::vector<fs::path> videos;
    std::vector<std::string> alreadyClean;  // found in a folder, next to their clean copy
    storylab::CleanOptions options;
};

Job readJob(const std::vector<std::string>& args, const std::string& command) {
    Job job;
    bool gaveAny = false;
    for (size_t i = 0; i < args.size(); ++i) {
        const auto value = [&] { return i + 1 < args.size() ? args[++i] : std::string(); };
        if (args[i] == "--end") {
            job.options.secondsToCut = readSeconds(value());
        } else if (args[i] == "--keep-end-card") {
            job.options.keepEndCard = true;
        } else if (args[i] == "--keep-watermark") {
            job.options.keepWatermark = true;
        } else if (args[i] == "--method") {
            job.options.method = readMethod(value());
        } else if (args[i] == "--mark") {
            job.options.marks.push_back(readMark(value()));
        } else if (args[i] == "-o" && command == "clean") {
            const std::string name = value();
            if (name.empty()) throw storylab::Error("-o needs a file name");
            job.options.output = name;
        } else if (args[i].size() > 1 && args[i][0] == '-') {
            throw storylab::Error("Unknown option: " + args[i]);
        } else {
            gaveAny = true;
            std::error_code ignored;
            if (fs::is_directory(args[i], ignored)) {
                for (const fs::path& video : storylab::videosIn(args[i])) {
                    const fs::path copy = video.parent_path() / (video.stem().string() + "_clean" + video.extension().string());
                    if (command == "clean" && fs::exists(copy, ignored)) {
                        job.alreadyClean.push_back(video.filename().string());
                    } else {
                        job.videos.push_back(video);
                    }
                }
            } else {
                job.videos.push_back(args[i]);
            }
        }
    }
    if (!gaveAny) throw storylab::Error("Which video? For example: storylab " + command + " reel.mp4");
    if (job.videos.empty() && !job.alreadyClean.empty()) return job;
    if (job.videos.empty()) throw storylab::Error("There are no videos to clean in that folder.");
    if (job.options.output && job.videos.size() > 1) throw storylab::Error("-o works with one video at a time");
    if (job.options.keepWatermark && !job.options.marks.empty()) {
        throw storylab::Error("--mark and --keep-watermark do not go together");
    }
    if (job.options.keepEndCard && job.options.secondsToCut) {
        throw storylab::Error("--end and --keep-end-card do not go together");
    }
    return job;
}

// Shows how far it is, on one line that keeps changing. Only for a person
// watching: a file or another program gets plain lines.
storylab::Progress showProgress(size_t number, size_t count, const std::string& name) {
    return [number, count, name, shown = -1](double done) mutable {
        const int percent = int(100 * done);
        if (isatty(STDOUT_FILENO) && percent != shown) {
            shown = percent;
            const int all = int(100 * (double(number) + done) / double(count));
            if (count > 1) std::printf("\r\033[K%zu of %zu (%d%% of all): %s... %d%%", number + 1, count, all, name.c_str(), percent);
            else std::printf("\r\033[KCleaning... %d%%", percent);
            std::fflush(stdout);
        }
        return !stopped;
    };
}

void clearLine() {
    if (isatty(STDOUT_FILENO)) std::printf("\r\033[K");
}

int clean(const std::vector<std::string>& args) {
    Job job = readJob(args, "clean");
    const size_t count = job.videos.size();
    size_t cleaned = 0;
    std::vector<std::string> skipped, failed;
    if (!job.alreadyClean.empty()) {
        std::printf("Left alone, because a clean copy is already there: %zu\n", job.alreadyClean.size());
        if (count == 0) return 0;
    }
    if (!isatty(STDOUT_FILENO)) std::cout << "Cleaning..." << std::endl;
    for (size_t i = 0; i < count && !stopped; ++i) {
        const std::string name = job.videos[i].filename().string();
        job.options.progress = showProgress(i, count, name);
        try {
            const storylab::CleanResult result = storylab::cleanReel(job.videos[i], job.options);
            clearLine();
            if (!result.cleaned) {
                skipped.push_back(name);
                if (count > 1) std::printf("%s: nothing to clean was found\n", name.c_str());
                continue;
            }
            ++cleaned;
            if (count > 1) {
                std::printf("%s: saved as %s\n", name.c_str(), result.output.filename().string().c_str());
                continue;
            }
            if (result.secondsCut > 0) {
                std::printf("End card:   cut %.2f seconds\n", result.secondsCut);
            } else {
                std::printf("End card:   %s\n", job.options.keepEndCard ? "kept" : "none found");
            }
            if (!job.options.keepWatermark) {
                const char* const done[] = {"removed", "blurred", "cropped away"};
                std::printf("Watermark:  %s\n", result.watermarkRemoved ? done[int(job.options.method)] : "none found");
            }
            std::printf("Time:       %.1f seconds\n", result.seconds);
            std::printf("Saved:      %s\n", result.output.string().c_str());
        } catch (const storylab::Error& problem) {
            clearLine();
            if (stopped) break;
            if (count == 1) throw;
            failed.push_back(name + ": " + problem.what());
            std::printf("%s: could not be cleaned\n", name.c_str());
        }
        std::fflush(stdout);
    }
    if (count == 1 && !skipped.empty()) {
        std::cout << "Nothing to clean was found, so no new file was made.\n"
                     "If there is an end card, cut it by hand, for example: --end 3.9\n"
                     "If there is a watermark, say where it is with --mark\n";
    }
    if (count > 1) {
        std::printf("\n%zu cleaned, %zu skipped, %zu failed", cleaned, skipped.size(), failed.size());
        const size_t left = count - cleaned - skipped.size() - failed.size();
        if (left > 0) std::printf(", %zu not started or stopped", left);
        std::printf("\n");
        for (const std::string& problem : failed) std::printf("  Failed: %s\n", problem.c_str());
    }
    if (stopped) std::printf("Stopped. Nothing unfinished was left behind.\n");
    return failed.empty() && !stopped ? 0 : 1;
}

int score(const std::vector<std::string>& args) {
    Job job = readJob(args, "score");
    const fs::path folder = fs::temp_directory_path() / ("storylab-score-" + std::to_string(getpid()));
    fs::create_directories(folder);
    int problems = 0;
    std::printf("Watermark:  how clearly it still shows, from 0 to 100, and how clearly it did before\n"
                "Flicker:    in the cleaned part, where 1.0 is the same as around it\n"
                "Picture:    average change everywhere else, out of 255\n\n"
                "%-26s %13s %8s %8s %8s %8s %8s\n", "Reel", "Watermark", "Flicker", "Picture", "Sound", "Time", "Memory");
    for (size_t i = 0; i < job.videos.size() && !stopped; ++i) {
        std::string name = job.videos[i].filename().string();
        job.options.output = folder / ("clean" + job.videos[i].extension().string());
        job.options.progress = showProgress(i, job.videos.size(), name);
        if (name.size() > 26) name = name.substr(0, 23) + "...";
        try {
            const storylab::CleanResult result = storylab::cleanReel(job.videos[i], job.options);
            if (!result.cleaned) {
                clearLine();
                std::printf("%-26s nothing to clean was found\n", name.c_str());
                continue;
            }
            const double memory = storylab::peakMemory();
            const storylab::Score got = storylab::scoreReel(job.videos[i], *job.options.output, [](double) { return !stopped; });
            clearLine();
            char watermark[32] = "none", flicker[16] = "-";
            if (got.hasWatermark) {
                std::snprintf(watermark, sizeof watermark, "%.0f (was %.0f)", got.leftAfter, got.leftBefore);
                std::snprintf(flicker, sizeof flicker, "%.2f", got.flicker);
            }
            std::printf("%-26s %13s %8s %8.2f %8s %6.1f s %5.0f MB\n", name.c_str(), watermark, flicker, got.pictureChange,
                        got.soundSame ? "same" : "CHANGED", result.seconds, memory);
        } catch (const storylab::Error& problem) {
            clearLine();
            if (stopped) break;
            ++problems;
            std::printf("%-26s failed: %s\n", name.c_str(), problem.what());
        }
        std::fflush(stdout);
        std::error_code ignored;
        fs::remove(*job.options.output, ignored);
    }
    std::error_code ignored;
    fs::remove_all(folder, ignored);
    return problems > 0 || stopped ? 1 : 0;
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

    // Control-C stops neatly, so that no unfinished file stays behind.
    std::signal(SIGINT, [](int) { stopped = true; });

    const std::string command = args[0];
    args.erase(args.begin());
    try {
        if (command == "clean") return clean(args);
        if (command == "score") return score(args);
        if (command == "info") return info(args);
        throw storylab::Error("Unknown command: " + command + ". Run storylab --help to see what it can do.");
    } catch (const std::exception& problem) {
        std::cerr << "Error: " << problem.what() << "\n";
        return 1;
    }
}
