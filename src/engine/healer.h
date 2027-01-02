#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <utility>
#include <vector>

#include "engine/fill.h"

namespace storylab {

// Replaces guessed pixels with real ones from other moments of the video.
//
// The watermark stands still while the picture behind it moves, so something
// hidden in one frame can often be seen a few frames earlier or later. For each
// guessed pixel, the healer follows the movement to nearby frames and fetches
// the real pixel if it is uncovered there.
//
// It needs to look ahead, so frames come out a little later than they go in.
class Healer {
public:
    Healer(int width, int height, const Bars& bars = {}) : width_(width), height_(height), bars_(bars) {}

    // Adds the next yuv420p frame and says which of its pixels are guesses.
    void add(std::vector<uint8_t> picture, const std::vector<Mask>& guesses);

    // Adds a clean picture that comes right after the last frame. It is only used
    // as a source, and never given back. Its pixels inside "unusable" are ignored.
    void addSource(std::vector<uint8_t> picture, const Box& unusable);

    // Gives back the next finished frame, or nothing if it must wait for more
    // frames. After the last frame was added, pass true to get the rest.
    bool take(std::vector<uint8_t>& picture, bool noMoreFrames);

private:
    struct Shift {
        float x = 0, y = 0;
        bool good = false;
    };
    struct Frame {
        std::vector<uint8_t> picture;
        std::vector<Box> areas;                 // where the guesses are
        std::vector<std::vector<uint8_t>> guessed;
        std::vector<uint8_t> trust;             // per pixel: 255 = real, 0 = guess
        std::vector<int> shades;                // how many pixels of each shade
        std::vector<std::pair<Box, Shift>> steps;  // how areas moved since the frame before
        bool startsScene = false;               // true: the video cuts here
        bool sourceOnly = false;
    };
    struct Find;
    struct Other;

    double mismatch(const Frame& from, const Frame& to, const Box& area, int dx, int dy, int step, double* change) const;
    Shift follow(const Frame& from, const Frame& to, const Box& area, Shift start, int reach, bool coarseFirst) const;
    double badness(const Frame& from, const Frame& to, const Box& area, const Shift& shift, int step) const;
    Shift stepInto(size_t index, const Box& area);
    double detailIn(const Frame& frame, const Box& area) const;
    void searchTile(const Frame& frame, size_t area, const Box& tile,
                    const std::vector<Other>& others, std::vector<Find>& finds) const;
    void heal(size_t index);

    int width_, height_;
    Bars bars_;
    std::deque<Frame> frames_;
    size_t next_ = 0;  // the first frame in frames_ that is not finished
};

}  // namespace storylab
