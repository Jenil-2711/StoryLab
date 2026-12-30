#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "engine/frames.h"

namespace storylab {

struct Box {
    int x = 0, y = 0, width = 0, height = 0;
};

// Which pixels inside a box belong to the watermark: 1 for yes, 0 for no.
struct Mask {
    Box box;
    std::vector<uint8_t> pixels;
};

// One place where the watermark appears.
struct WatermarkSpot {
    Mask shape;         // the logo and the handle
    Box songName;       // the line under the handle

    // At the very start the watermark moves into place, one part at a time.
    Mask logoArriving;  // the logo growing to its full size
    Mask logo;          // only the logo
    Mask textArriving;  // the logo, with the handle sliding up under it
};

struct Watermark {
    std::vector<WatermarkSpot> spots;
    std::vector<uint8_t> spotAtFrame;  // which spot is in use at each frame
    std::vector<size_t> switches;      // frames where it changes sides
    double frameRate = 30;
    bool hasSongName = false;          // only ever shown before the first switch
};

// Looks for Instagram's logo and handle. Returns nothing if they are not there.
std::optional<Watermark> findWatermark(const FrameSource& source);

// Fills in the watermark of one yuv420p frame from the picture around it.
void removeWatermark(const Watermark& watermark, size_t frame, uint8_t* picture, int width, int height);

}  // namespace storylab
