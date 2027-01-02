#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

// Filling in parts of a picture from what is around them.

namespace storylab {

struct Box {
    int x = 0, y = 0, width = 0, height = 0;
};

// Which pixels inside a box are marked: 1 for yes, 0 for no.
struct Mask {
    Box box;
    std::vector<uint8_t> pixels;
};

// Black bars above and below a picture. They never move: the picture is in the
// rows from "top" up to "bottom".
struct Bars {
    int top = 0, bottom = 1 << 30;
    bool any(int height) const { return top > 0 || bottom < height; }
};

// A small picture of one plane.
struct Patch {
    int width = 0, height = 0;
    std::vector<float> pixels;
    float& at(int x, int y) { return pixels[size_t(y) * width + x]; }
    float at(int x, int y) const { return pixels[size_t(y) * width + x]; }
};

Patch makePatch(int width, int height);

// The part of a box that is inside the picture.
Box clip(Box box, int width, int height);

// Makes every marked area bigger by "reach" pixels in all directions.
void grow(std::vector<uint8_t>& marks, int width, int height, int reach);

// Works out marked pixels from the picture around them. "strictness" says how
// much it counts when the two sides of a gap look different.
void fillIn(Patch& picture, const std::vector<uint8_t>& marks, float strictness = 40);

// Evens out the marked pixels, so that guesses beside each other agree. Pixels
// that are not marked stay as they are and hold the edges in place.
void smoothMarked(Patch& picture, const std::vector<uint8_t>& marks, int rounds);

}  // namespace storylab
