#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "engine/frames.h"

namespace storylab {

struct Box {
    int x = 0, y = 0, width = 0, height = 0;
};

// Which pixels inside a box are marked: 1 for yes, 0 for no.
struct Mask {
    Box box;
    std::vector<uint8_t> pixels;
};

// One part of the watermark, such as the logo or the handle. For each pixel it
// says how solid the white is and how much the soft shadow darkens the picture,
// both from 0 (not at all) to 1 (completely).
struct Layer {
    Box box;
    std::vector<float> white;
    std::vector<float> shadow;
    bool empty() const { return white.empty(); }
};

// One place where the watermark appears.
struct WatermarkSpot {
    Layer logo;
    Layer handle;
    Layer song;       // only if the song name stands still
    Box songArea;     // where a scrolling song name can be
};

struct Watermark {
    double frameRate = 30;
    std::vector<WatermarkSpot> spots;
    std::vector<uint8_t> spotAtFrame;  // which spot is in use at each frame
    std::vector<size_t> switches;      // frames where it changes sides
    bool hasSongName = false;          // only ever shown before the first switch
};

// Looks for Instagram's logo and handle. Returns nothing if they are not there.
std::optional<Watermark> findWatermark(const FrameSource& source, const Progress& progress = nullptr);

// Takes the watermark off one yuv420p frame. Call it for every frame in order,
// with the same "before", which it uses to remember an earlier picture. Returns
// which pixels had to be guessed.
std::vector<Mask> removeWatermark(const Watermark& watermark, size_t frame, uint8_t* picture, int width, int height,
                                  std::vector<uint8_t>& before);

}  // namespace storylab
