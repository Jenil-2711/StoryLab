#include "engine/fill.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <utility>

namespace storylab {

Patch makePatch(int width, int height) { return {width, height, std::vector<float>(size_t(width) * height)}; }

Box clip(Box box, int width, int height) {
    const int right = std::clamp(box.x + box.width, 0, width), bottom = std::clamp(box.y + box.height, 0, height);
    box.x = std::clamp(box.x, 0, width);
    box.y = std::clamp(box.y, 0, height);
    box.width = right - box.x;
    box.height = bottom - box.y;
    return box;
}

void grow(std::vector<uint8_t>& marks, int width, int height, int reach) {
    std::vector<uint8_t> result(marks.size());
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            if (!marks[size_t(y) * width + x]) continue;
            for (int yy = std::max(0, y - reach); yy <= std::min(height - 1, y + reach); ++yy) {
                for (int xx = std::max(0, x - reach); xx <= std::min(width - 1, x + reach); ++xx) {
                    result[size_t(yy) * width + xx] = 1;
                }
            }
        }
    }
    marks.swap(result);
}

// From each marked pixel we look both ways along eight lines until we meet real
// picture. Where the two ends of a line look alike, the line most likely runs
// along an edge or across a plain area, so it counts for much more. This keeps
// edges sharp where a simple blur would smear them.
void fillIn(Patch& picture, const std::vector<uint8_t>& marks, float strictness) {
    constexpr int kLines = 8;
    const int directions[kLines][2] = {{1, 0}, {0, 1}, {1, 1}, {1, -1}, {2, 1}, {2, -1}, {1, 2}, {1, -2}};
    const int width = picture.width, height = picture.height;
    const auto inside = [&](int x, int y) { return x >= 0 && y >= 0 && x < width && y < height; };
    const auto marked = [&](int x, int y) { return marks[size_t(y) * width + x] != 0; };

    std::vector<int> holes, numbers(marks.size(), -1);
    for (size_t i = 0; i < marks.size(); ++i) {
        if (!marks[i]) continue;
        numbers[i] = int(holes.size());
        holes.push_back(int(i));
    }

    // How many steps it takes to get out, for every pixel and both ways along
    // every line. The next pixel along already knows, so each needs one look.
    // 0 means that the line leaves the picture first.
    std::vector<int> steps(holes.size() * kLines * 2);
    for (int way = 0; way < kLines * 2; ++way) {
        const int sign = way % 2 ? -1 : 1, dx = sign * directions[way / 2][0], dy = sign * directions[way / 2][1];
        const bool backwards = dy > 0 || (dy == 0 && dx > 0);
        for (size_t n = 0; n < holes.size(); ++n) {
            const size_t hole = backwards ? holes.size() - 1 - n : n;
            const int x = holes[hole] % width + dx, y = holes[hole] / width + dy;
            if (!inside(x, y)) continue;
            const int next = numbers[size_t(y) * width + x];
            const int further = next < 0 ? 0 : steps[size_t(next) * kLines * 2 + way];
            steps[hole * kLines * 2 + way] = next < 0 ? 1 : further > 0 ? further + 1 : 0;
        }
    }

    struct End {
        bool found = false;
        float value = 0;
        float distance = 0;
    };
    const auto look = [&](size_t hole, int line, int sign) {
        End end;
        const int count = steps[hole * kLines * 2 + size_t(line * 2 + (sign < 0))];
        if (count == 0) return end;
        const int dx = sign * directions[line][0], dy = sign * directions[line][1];
        const int x = holes[hole] % width + count * dx, y = holes[hole] / width + count * dy;
        end.found = true;
        end.distance = float(count * std::sqrt(double(dx * dx + dy * dy)));
        // Average with the next pixel along, so that noise matters less.
        end.value = picture.at(x, y);
        const int nx = x + dx, ny = y + dy;
        if (inside(nx, ny) && !marked(nx, ny)) end.value = (end.value + picture.at(nx, ny)) / 2;
        return end;
    };

    std::vector<std::pair<size_t, float>> filled;
    for (size_t hole = 0; hole < holes.size(); ++hole) {
        float total = 0, weights = 0;
        for (int line = 0; line < kLines; ++line) {
            const End one = look(hole, line, 1);
            const End two = look(hole, line, -1);
            float value = 0, weight = 0;
            if (one.found && two.found) {
                const float length = one.distance + two.distance;
                value = (one.value * two.distance + two.value * one.distance) / length;
                const float cost = length * (1 + std::abs(one.value - two.value) * strictness);
                weight = 1 / (cost * cost);
            } else if (one.found || two.found) {
                const End& end = one.found ? one : two;
                value = end.value;
                weight = 0.02f / (end.distance * end.distance);
            }
            total += value * weight;
            weights += weight;
        }
        if (weights > 0) filled.emplace_back(size_t(holes[hole]), total / weights);
    }
    for (const auto& [i, value] : filled) picture.pixels[i] = value;
}

void smoothMarked(Patch& picture, const std::vector<uint8_t>& marks, int rounds) {
    std::vector<float> next = picture.pixels;
    for (int round = 0; round < rounds; ++round) {
        for (int y = 1; y + 1 < picture.height; ++y) {
            for (int x = 1; x + 1 < picture.width; ++x) {
                if (!marks[size_t(y) * picture.width + x]) continue;
                float total = 0;
                for (int dy = -1; dy <= 1; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) total += picture.at(x + dx, y + dy) * float((2 - std::abs(dx)) * (2 - std::abs(dy)));
                }
                next[size_t(y) * picture.width + x] = total / 16;
            }
        }
        picture.pixels = next;
    }
}

}  // namespace storylab
