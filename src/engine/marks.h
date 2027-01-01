#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

#include "engine/fill.h"
#include "engine/frames.h"

namespace storylab {

// A rectangle that someone drew around something to remove. Positions go from
// 0 to 1, where 0 is the left or top of the picture and 1 the right or bottom.
struct Mark {
    double x = 0, y = 0, width = 0, height = 0;
    double from = 0;  // seconds
    double to = std::numeric_limits<double>::infinity();
};

// A mark, worked out for one video.
struct MarkedArea {
    Box box;
    size_t firstFrame = 0, endFrame = 0;
    // The pixels to replace. Usually only the lines of a logo or letters, found
    // because they stand still while the video moves. If that is not clear,
    // everything inside the box.
    std::vector<uint8_t> pixels;
    bool shapeFound = false;
};

// Throws Error if a mark is outside the picture or the video. "frames" receives how many frames there are.
std::vector<MarkedArea> readMarks(const std::vector<Mark>& marks, const FrameSource& source, bool findShapes,
                                  size_t& frames, const Progress& progress = nullptr);

// The rectangles that are in use in one frame.
std::vector<Box> markedAreas(const std::vector<MarkedArea>& areas, size_t frame);

// Fills the marked pixels of one yuv420p frame from what is around them. Returns
// which pixels were guessed.
std::vector<Mask> fillMarks(const std::vector<MarkedArea>& areas, size_t frame, uint8_t* picture, int width, int height);

// Blurs rectangles of one yuv420p frame so much that nothing can be read.
void blurAreas(const std::vector<Box>& areas, uint8_t* picture, int width, int height);

// The biggest part of the picture with none of these rectangles in it.
Box biggestFreePart(const std::vector<Box>& areas, int width, int height);

}  // namespace storylab
