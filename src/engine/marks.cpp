#include "engine/marks.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "engine/process.h"

namespace storylab {

namespace {

constexpr size_t kPictures = 80;  // how many moments to compare for each mark
constexpr int kMargin = 16;       // how much of the surroundings to look at too

// Something that was put on top of a video stands still while the video moves.
// So its edges are in the same place in every frame, and the video's are not.
//
// Returns nothing if that does not work, because the video stands still too, or
// because the answer does not look like a logo or letters.
std::vector<uint8_t> findShape(const std::vector<std::vector<uint8_t>>& pictures, const Box& outer, const Box& inner,
                               double unit) {
    if (pictures.size() < 12) return {};
    std::vector<uint8_t> edges(size_t(outer.width) * outer.height);
    std::vector<int> across(pictures.size()), down(pictures.size());
    const auto middle = [](std::vector<int>& values) {
        std::nth_element(values.begin(), values.begin() + long(values.size() / 2), values.end());
        return values[values.size() / 2];
    };
    const int innerX = inner.x - outer.x, innerY = inner.y - outer.y;
    int outside = 0, outsideEdges = 0;
    for (int y = 1; y + 1 < outer.height; ++y) {
        for (int x = 1; x + 1 < outer.width; ++x) {
            const size_t i = size_t(y) * outer.width + x;
            for (size_t n = 0; n < pictures.size(); ++n) {
                const std::vector<uint8_t>& p = pictures[n];
                across[n] = int(p[i + 1]) - int(p[i - 1]);
                down[n] = int(p[i + size_t(outer.width)]) - int(p[i - size_t(outer.width)]);
            }
            edges[i] = std::abs(middle(across)) + std::abs(middle(down)) > 6;
            const bool inMark = x >= innerX && y >= innerY && x < innerX + inner.width && y < innerY + inner.height;
            if (!inMark) {
                ++outside;
                outsideEdges += edges[i];
            }
        }
    }
    // If much of the surroundings never moves either, the video stands still.
    if (outside > 0 && outsideEdges > 0.3 * outside) return {};

    grow(edges, outer.width, outer.height, std::max(2, int(std::lround(4 * unit))));

    // Visits everything of the same kind that is connected to where it starts.
    std::vector<uint8_t> visited(edges.size());
    std::vector<int> queue;
    const auto visitFrom = [&](int start, uint8_t kind) {
        queue.clear();
        const auto reach = [&](int x, int y) {
            if (x < 0 || y < 0 || x >= outer.width || y >= outer.height) return;
            const size_t i = size_t(y) * outer.width + x;
            if (visited[i] || edges[i] != kind) return;
            visited[i] = 1;
            queue.push_back(int(i));
        };
        reach(start % outer.width, start / outer.width);
        for (size_t n = 0; n < queue.size(); ++n) {
            const int x = queue[n] % outer.width, y = queue[n] / outer.width;
            reach(x - 1, y);
            reach(x + 1, y);
            reach(x, y - 1);
            reach(x, y + 1);
        }
    };

    // Videos can have titles that stand still as well. One that sticks out of
    // the box someone drew is not what they meant, so it is left alone.
    for (size_t i = 0; i < edges.size(); ++i) {
        if (visited[i] || edges[i] != 1) continue;
        visitFrom(int(i), 1);
        const size_t within = size_t(std::count_if(queue.begin(), queue.end(), [&](int n) {
            const int x = n % outer.width - innerX, y = n / outer.width - innerY;
            return x >= 0 && y >= 0 && x < inner.width && y < inner.height;
        }));
        if (within * 10 < queue.size() * 9) {
            for (const int n : queue) edges[size_t(n)] = 0;
        }
    }

    // Anything that cannot be reached from the outside is inside a letter or logo.
    std::fill(visited.begin(), visited.end(), uint8_t(0));
    std::vector<uint8_t> open(edges.size());
    const auto openFrom = [&](int x, int y) {
        visitFrom(y * outer.width + x, 0);
        for (const int n : queue) open[size_t(n)] = 1;
    };
    for (int x = 0; x < outer.width; ++x) {
        openFrom(x, 0);
        openFrom(x, outer.height - 1);
    }
    for (int y = 0; y < outer.height; ++y) {
        openFrom(0, y);
        openFrom(outer.width - 1, y);
    }

    std::vector<uint8_t> shape(size_t(inner.width) * inner.height);
    size_t size = 0;
    for (int y = 0; y < inner.height; ++y) {
        for (int x = 0; x < inner.width; ++x) {
            const uint8_t taken = !open[size_t(innerY + y) * outer.width + innerX + x];
            shape[size_t(y) * inner.width + x] = taken;
            size += taken;
        }
    }
    if (size < shape.size() / 100 || size > shape.size() * 8 / 10) return {};
    return shape;
}

// Fills marked pixels of one plane.
void fillPlane(uint8_t* plane, int width, int height, const Box& box, const std::vector<uint8_t>& marks, int room) {
    const Box wide = clip({box.x - room, box.y - room, box.width + 2 * room, box.height + 2 * room}, width, height);
    Patch area = makePatch(wide.width, wide.height);
    std::vector<uint8_t> wideMarks(area.pixels.size());
    for (int y = 0; y < wide.height; ++y) {
        for (int x = 0; x < wide.width; ++x) {
            const int bx = wide.x + x - box.x, by = wide.y + y - box.y;
            area.at(x, y) = plane[size_t(wide.y + y) * width + wide.x + x] / 255.0f;
            if (bx >= 0 && by >= 0 && bx < box.width && by < box.height) {
                wideMarks[size_t(y) * wide.width + x] = marks[size_t(by) * box.width + bx];
            }
        }
    }
    fillIn(area, wideMarks, 130);
    smoothMarked(area, wideMarks, 3);
    for (int y = 0; y < wide.height; ++y) {
        for (int x = 0; x < wide.width; ++x) {
            if (!wideMarks[size_t(y) * wide.width + x]) continue;
            plane[size_t(wide.y + y) * width + wide.x + x] =
                uint8_t(std::clamp(std::lround(area.at(x, y) * 255), 0L, 255L));
        }
    }
}

// Averages each pixel with its neighbours, three times over, which looks like a
// soft blur. Running totals keep it quick however far it reaches.
void blurPlane(uint8_t* plane, int width, int height, const Box& box, int reach) {
    const Box wide = clip({box.x - 2 * reach, box.y - 2 * reach, box.width + 4 * reach, box.height + 4 * reach}, width, height);
    std::vector<float> area(size_t(wide.width) * wide.height), next(area.size());
    for (int y = 0; y < wide.height; ++y) {
        for (int x = 0; x < wide.width; ++x) area[size_t(y) * wide.width + x] = plane[size_t(wide.y + y) * width + wide.x + x];
    }
    std::vector<double> sums(size_t(std::max(wide.width, wide.height)) + 1);
    const auto along = [&](int length, int lines, size_t stepAlong, size_t stepLine) {
        for (int line = 0; line < lines; ++line) {
            const size_t start = size_t(line) * stepLine;
            for (int i = 0; i < length; ++i) sums[size_t(i) + 1] = sums[size_t(i)] + area[start + size_t(i) * stepAlong];
            for (int i = 0; i < length; ++i) {
                const int a = std::max(0, i - reach), b = std::min(length, i + reach + 1);
                next[start + size_t(i) * stepAlong] = float((sums[size_t(b)] - sums[size_t(a)]) / (b - a));
            }
        }
        area.swap(next);
    };
    for (int round = 0; round < 3; ++round) {
        along(wide.width, wide.height, 1, size_t(wide.width));
        along(wide.height, wide.width, size_t(wide.width), 1);
    }
    // Blend in over the last few pixels, so the rectangle has no hard edge.
    const float soft = float(std::max(2, std::min({reach / 2, box.width / 8, box.height / 8})));
    for (int y = 0; y < box.height; ++y) {
        for (int x = 0; x < box.width; ++x) {
            // At the edge of the picture itself there is nothing to blend with.
            const int left = box.x == 0 ? 1 << 20 : x, right = box.x + box.width == width ? 1 << 20 : box.width - 1 - x;
            const int up = box.y == 0 ? 1 << 20 : y, down = box.y + box.height == height ? 1 << 20 : box.height - 1 - y;
            const float strength = std::min(1.0f, (std::min({left, right, up, down}) + 1) / soft);
            uint8_t& pixel = plane[size_t(box.y + y) * width + box.x + x];
            const float value = area[size_t(box.y + y - wide.y) * wide.width + box.x + x - wide.x];
            pixel = uint8_t(std::clamp(std::lround(pixel + strength * (value - pixel)), 0L, 255L));
        }
    }
}

// Calls action(plane, width, height, smaller) for brightness and both colours.
template <typename Action>
void eachPlane(uint8_t* picture, int width, int height, const Action& action) {
    const size_t full = size_t(width) * height;
    action(picture, width, height, 1);
    action(picture + full, width / 2, height / 2, 2);
    action(picture + full + full / 4, width / 2, height / 2, 2);
}

Box halved(const Box& box) {
    const int x = box.x / 2, y = box.y / 2;
    return {x, y, (box.x + box.width + 1) / 2 - x, (box.y + box.height + 1) / 2 - y};
}

}  // namespace

std::vector<MarkedArea> readMarks(const std::vector<Mark>& marks, const FrameSource& source, bool findShapes,
                                  size_t& frames, const Progress& progress) {
    std::vector<MarkedArea> areas;
    std::vector<Box> around;
    const double unit = std::min(source.width, source.height) / 1080.0;
    for (const Mark& mark : marks) {
        MarkedArea area;
        const double right = std::min(1.0, mark.x + mark.width), bottom = std::min(1.0, mark.y + mark.height);
        const double left = std::max(0.0, mark.x), top = std::max(0.0, mark.y);
        area.box.x = int(std::lround(left * source.width));
        area.box.y = int(std::lround(top * source.height));
        area.box.width = int(std::lround(right * source.width)) - area.box.x;
        area.box.height = int(std::lround(bottom * source.height)) - area.box.y;
        if (!(right > left && bottom > top) || area.box.width < 2 || area.box.height < 2) {
            throw Error("This mark is outside the picture, or too small.");
        }
        if (double(area.box.width) * area.box.height > 0.5 * source.width * source.height) {
            throw Error("This mark covers more than half of the picture. Please draw it closer around what should go.");
        }
        const double first = std::max(0.0, std::round(mark.from * source.frameRate));
        if (!(mark.to > mark.from) || first >= double(source.frames)) {
            throw Error("This mark is not used at any moment of the video. Please check its times.");
        }
        area.firstFrame = size_t(first);
        area.endFrame = size_t(std::min(double(source.frames), std::max(first + 1, std::round(mark.to * source.frameRate))));
        area.pixels.assign(size_t(area.box.width) * area.box.height, 1);
        around.push_back(clip({area.box.x - kMargin, area.box.y - kMargin, area.box.width + 2 * kMargin,
                               area.box.height + 2 * kMargin}, source.width, source.height));
        areas.push_back(std::move(area));
    }

    std::vector<std::vector<std::vector<uint8_t>>> pictures(areas.size());
    std::vector<uint8_t> gray(size_t(source.width) * source.height);
    Stream video(source.readCommand("gray"), Stream::Direction::FromProgram);
    for (frames = 0; video.read(gray.data(), gray.size()) == gray.size(); ++frames) {
        report(progress, double(frames) / double(source.frames));
        for (size_t a = 0; a < areas.size() && findShapes; ++a) {
            const size_t length = areas[a].endFrame - areas[a].firstFrame, step = std::max<size_t>(1, length / kPictures);
            if (frames < areas[a].firstFrame || frames >= areas[a].endFrame || (frames - areas[a].firstFrame) % step) continue;
            const Box& box = around[a];
            std::vector<uint8_t> part(size_t(box.width) * box.height);
            for (int y = 0; y < box.height; ++y) {
                std::copy_n(gray.begin() + long(box.y + y) * source.width + box.x, box.width, part.begin() + long(y) * box.width);
            }
            pictures[a].push_back(std::move(part));
        }
    }
    if (video.finish() != 0 || frames == 0) throw Error("Could not read the pictures in this video: " + source.file.string());

    for (size_t a = 0; a < areas.size() && findShapes; ++a) {
        std::vector<uint8_t> shape = findShape(pictures[a], around[a], areas[a].box, unit);
        if (shape.empty()) continue;
        areas[a].pixels = std::move(shape);
        areas[a].shapeFound = true;
    }
    return areas;
}

std::vector<Box> markedAreas(const std::vector<MarkedArea>& areas, size_t frame) {
    std::vector<Box> boxes;
    for (const MarkedArea& area : areas) {
        if (frame >= area.firstFrame && frame < area.endFrame) boxes.push_back(area.box);
    }
    return boxes;
}

std::vector<Mask> fillMarks(const std::vector<MarkedArea>& areas, size_t frame, uint8_t* picture, int width, int height) {
    std::vector<Mask> guesses;
    for (const MarkedArea& area : areas) {
        if (frame < area.firstFrame || frame >= area.endFrame) continue;
        const Box small = halved(area.box);
        std::vector<uint8_t> smallMarks(size_t(small.width) * small.height);
        for (int y = 0; y < area.box.height; ++y) {
            for (int x = 0; x < area.box.width; ++x) {
                if (!area.pixels[size_t(y) * area.box.width + x]) continue;
                smallMarks[size_t((area.box.y + y) / 2 - small.y) * small.width + (area.box.x + x) / 2 - small.x] = 1;
            }
        }
        // Colour spreads a little further than brightness.
        grow(smallMarks, small.width, small.height, 1);
        eachPlane(picture, width, height, [&](uint8_t* plane, int w, int h, int smaller) {
            fillPlane(plane, w, h, smaller == 1 ? area.box : small, smaller == 1 ? area.pixels : smallMarks, 24 / smaller);
        });

        // The healer expects boxes that start on an even pixel.
        Mask guess;
        guess.box = {area.box.x & ~1, area.box.y & ~1, 0, 0};
        guess.box.width = std::min(width - guess.box.x, (area.box.x + area.box.width - guess.box.x + 1) & ~1);
        guess.box.height = std::min(height - guess.box.y, (area.box.y + area.box.height - guess.box.y + 1) & ~1);
        guess.pixels.assign(size_t(guess.box.width) * guess.box.height, 0);
        for (int y = 0; y < area.box.height; ++y) {
            std::copy_n(area.pixels.begin() + long(y) * area.box.width, area.box.width,
                        guess.pixels.begin() + long(area.box.y + y - guess.box.y) * guess.box.width + area.box.x - guess.box.x);
        }
        guesses.push_back(std::move(guess));
    }
    return guesses;
}

void blurAreas(const std::vector<Box>& areas, uint8_t* picture, int width, int height) {
    for (const Box& area : areas) {
        if (area.width <= 0 || area.height <= 0) continue;
        const int reach = std::clamp(std::min(area.width, area.height) / 3, 6, std::max(6, width / 24));
        eachPlane(picture, width, height, [&](uint8_t* plane, int w, int h, int smaller) {
            blurPlane(plane, w, h, smaller == 1 ? area : halved(area), reach / smaller);
        });
    }
}

Box biggestFreePart(const std::vector<Box>& areas, int width, int height) {
    // Its sides can only be the sides of the picture or of a rectangle.
    std::vector<int> lefts = {0}, rights = {width}, tops = {0}, bottoms = {height};
    for (const Box& area : areas) {
        lefts.push_back(area.x + area.width);
        rights.push_back(area.x);
        tops.push_back(area.y + area.height);
        bottoms.push_back(area.y);
    }
    const auto sortOut = [](std::vector<int>& values) {
        std::sort(values.begin(), values.end());
        values.erase(std::unique(values.begin(), values.end()), values.end());
    };
    for (std::vector<int>* values : {&lefts, &rights, &tops, &bottoms}) sortOut(*values);

    Box best;
    for (const int left : lefts) {
        for (const int right : rights) {
            for (const int top : tops) {
                for (const int bottom : bottoms) {
                    // Video files need even sizes.
                    Box part = {(left + 1) & ~1, (top + 1) & ~1, 0, 0};
                    part.width = (right - part.x) & ~1;
                    part.height = (bottom - part.y) & ~1;
                    if (right <= part.x || bottom <= part.y || long(part.width) * part.height <= long(best.width) * best.height) continue;
                    const bool free = std::none_of(areas.begin(), areas.end(), [&](const Box& area) {
                        return area.x < part.x + part.width && area.x + area.width > part.x &&
                               area.y < part.y + part.height && area.y + area.height > part.y;
                    });
                    if (free) best = part;
                }
            }
        }
    }
    return best;
}

}  // namespace storylab
