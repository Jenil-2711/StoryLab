#include "engine/healer.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <thread>
#include <utility>

#include "engine/parallel.h"

namespace storylab {

namespace {

constexpr int kLook = 16;  // how many frames to look back and ahead

Box within(Box box, int width, int height) {
    const int right = std::clamp(box.x + box.width, 0, width), bottom = std::clamp(box.y + box.height, 0, height);
    box.x = std::clamp(box.x, 0, width);
    box.y = std::clamp(box.y, 0, height);
    return {box.x, box.y, right - box.x, bottom - box.y};
}

struct Place {
    int dx, dy, order;
};

// The places to try around a point, from the middle outwards. The answer is
// usually near, and a good one early on rules out the rest sooner.
const std::vector<Place>& placesAround(int range, int stride) {
    thread_local std::map<std::pair<int, int>, std::vector<Place>> known;
    std::vector<Place>& places = known[{range, stride}];
    if (!places.empty()) return places;
    for (int dy = -range; dy <= range; dy += stride) {
        for (int dx = -range; dx <= range; dx += stride) places.push_back({dx, dy, int(places.size())});
    }
    std::stable_sort(places.begin(), places.end(), [](const Place& one, const Place& two) {
        return std::abs(one.dx) + std::abs(one.dy) < std::abs(two.dx) + std::abs(two.dy);
    });
    return places;
}

}  // namespace

// Another frame, and how the area moved to get there.
struct Healer::Other {
    const Frame* frame = nullptr;
    Shift shift;
    int distance = 0;  // in frames: before (-) or after (+)
};

// A real pixel found in another frame, for one guessed pixel.
struct Healer::Find {
    size_t pixel = 0;
    float value = 0, u = 0, v = 0;
    float weight = 0;
    float evidence = 0;  // like weight, but fetched pixels count nearly in full
    float trust = 0;
    float tolerance = 0;  // finds this close to each other agree
};

void Healer::add(std::vector<uint8_t> picture, const std::vector<Mask>& guesses) {
    Frame frame;
    frame.picture = std::move(picture);
    frame.trust.assign(size_t(width_) * height_, 255);
    for (const Mask& mask : guesses) {
        frame.areas.push_back(mask.box);
        frame.guessed.push_back(mask.pixels);
        for (int y = 0; y < mask.box.height; ++y) {
            for (int x = 0; x < mask.box.width; ++x) {
                if (mask.pixels[size_t(y) * mask.box.width + x]) {
                    frame.trust[size_t(mask.box.y + y) * width_ + mask.box.x + x] = 0;
                }
            }
        }
    }

    // Bars stand still while the picture beside them moves, so they must not help
    // to find the movement, and nothing may be fetched from them.
    if (bars_.any(height_)) {
        const size_t top = size_t(std::clamp(bars_.top, 0, height_)) * width_, bottom = size_t(std::clamp(bars_.bottom, 0, height_)) * width_;
        std::fill(frame.trust.begin(), frame.trust.begin() + long(top), uint8_t(0));
        std::fill(frame.trust.begin() + long(bottom), frame.trust.end(), uint8_t(0));
    }

    // Movement barely changes how many pixels there are of each shade, but a
    // cut to another scene does. Black bars are left out, as they always match.
    frame.shades.assign(32, 0);
    const size_t full = size_t(width_) * height_;
    for (size_t i = 0; i < full; i += 13) ++frame.shades[frame.picture[i] / 8];
    if (!frames_.empty()) {
        const std::vector<int>& earlier = frames_.back().shades;
        int different = 0, before = 0, now = 0;
        for (size_t shade = 3; shade < frame.shades.size(); ++shade) {
            different += std::abs(frame.shades[shade] - earlier[shade]);
            before += earlier[shade];
            now += frame.shades[shade];
        }
        frame.startsScene = different > 0.7 * std::max({before, now, 1});
    }
    frames_.push_back(std::move(frame));
}

void Healer::addSource(std::vector<uint8_t> picture, const Box& unusable) {
    add(std::move(picture), {});
    Frame& frame = frames_.back();
    frame.sourceOnly = true;
    frame.startsScene = false;
    const Box box = within(unusable, width_, height_);
    for (int y = box.y; y < box.y + box.height; ++y) {
        std::fill_n(frame.trust.begin() + long(y) * width_ + box.x, box.width, uint8_t(0));
    }
}

bool Healer::take(std::vector<uint8_t>& picture, bool noMoreFrames) {
    if (next_ >= frames_.size() || frames_[next_].sourceOnly) return false;
    if (!noMoreFrames && frames_.size() - next_ <= size_t(kLook)) return false;
    heal(next_);
    picture = frames_[next_].picture;
    ++next_;
    while (next_ > size_t(kLook)) {
        frames_.pop_front();
        --next_;
    }
    return true;
}

// The average difference between an area and the same area of another frame,
// moved by (dx, dy). Only real pixels count. "change" receives how much
// brighter the first one is on average.
double Healer::mismatch(const Frame& from, const Frame& to, const Box& area, int dx, int dy, int step,
                        double* change) const {
    double total = 0, bias = 0;
    int counted = 0;
    for (int y = area.y; y < area.y + area.height; y += step) {
        const int ty = y + dy;
        if (ty < 0 || ty >= height_) continue;
        for (int x = area.x + (y / step % 2) * (step / 2); x < area.x + area.width; x += step) {
            const int tx = x + dx;
            if (tx < 0 || tx >= width_) continue;
            const size_t f = size_t(y) * width_ + x, t = size_t(ty) * width_ + tx;
            if (from.trust[f] < 150 || to.trust[t] < 150) continue;
            const int d = int(from.picture[f]) - int(to.picture[t]);
            total += std::abs(d);
            bias += d;
            ++counted;
        }
    }
    const int expected = (area.width / step) * (area.height / step);
    if (counted < 24 || counted * 5 < expected) return 1e9;
    if (change) *change = bias / counted;
    return total / counted;
}

// Finds where an area has moved to in another frame, to a fraction of a pixel.
Healer::Shift Healer::follow(const Frame& from, const Frame& to, const Box& area, Shift start, int reach,
                             bool coarseFirst) const {
    int bestX = int(std::lround(start.x)), bestY = int(std::lround(start.y));
    const int step = std::max(2, std::min(area.width, area.height) / 24);

    // The same real pixels are compared at every place we try, so list them once.
    struct Sample {
        int x, y, place, value;
    };
    thread_local std::vector<Sample> samples;
    samples.clear();
    for (int y = area.y; y < area.y + area.height; y += step) {
        for (int x = area.x + (y / step % 2) * (step / 2); x < area.x + area.width; x += step) {
            const size_t i = size_t(y) * width_ + x;
            if (from.trust[i] >= 150) samples.push_back({x, y, int(i), from.picture[i]});
        }
    }
    // Mix them, so that the first few already come from all over the area.
    thread_local std::vector<Sample> mixed;
    mixed.clear();
    for (size_t first = 0; first < 16; ++first) {
        for (size_t i = (first * 7) % 16; i < samples.size(); i += 16) mixed.push_back(samples[i]);
    }
    samples.swap(mixed);
    const int needed = std::max(24, ((area.width / step) * (area.height / step) + 4) / 5);

    // The same as mismatch(), but it gives up as soon as the answer must be
    // worse than "limit". Most places are far worse, so this saves a lot.
    const auto compare = [&](int dx, int dy, double limit) {
        const int64_t enough = limit < 1e8 ? int64_t(limit * double(samples.size())) + 1 : INT64_MAX;
        const bool allInside = area.x + dx >= 0 && area.y + dy >= 0 && area.x + area.width + dx <= width_ &&
                               area.y + area.height + dy <= height_;
        const int move = dy * width_ + dx;
        const uint8_t *const trust = to.trust.data(), *const picture = to.picture.data();
        const Sample* sample = samples.data();
        const Sample* const end = sample + samples.size();
        int64_t total = 0;
        int counted = 0;
        while (sample != end) {
            int part = 0, real = 0;
            for (const Sample* const stop = sample + std::min<long>(end - sample, 24); sample != stop; ++sample) {
                if (!allInside) {
                    const int tx = sample->x + dx, ty = sample->y + dy;
                    if (tx < 0 || ty < 0 || tx >= width_ || ty >= height_) continue;
                }
                const int known = -int(trust[sample->place + move] >= 150);  // all ones or all zeros
                part += known & std::abs(sample->value - int(picture[sample->place + move]));
                real -= known;
            }
            total += part;
            counted += real;
            if (total > enough) return 1e9;
        }
        return counted < needed ? 1e9 : double(total) / counted;
    };

    double best = 1e9;
    const auto search = [&](int centreX, int centreY, int range, int stride) {
        const std::vector<Place>& places = placesAround(range, stride);
        best = 1e9;
        int bestOrder = 0;
        for (const Place& place : places) {
            // A tiny cost for distance keeps plain areas from wandering.
            const double cost = 0.01 * (std::abs(place.dx) + std::abs(place.dy));
            if (cost > best) break;
            const double score = compare(centreX + place.dx, centreY + place.dy, best < 1e8 ? best - cost : 1e9) + cost;
            if (score < best || (score == best && place.order < bestOrder)) {
                best = score;
                bestOrder = place.order;
                bestX = centreX + place.dx;
                bestY = centreY + place.dy;
            }
        }
    };
    if (coarseFirst) {
        search(bestX, bestY, reach, 2);
        if (best < 1e8) search(bestX, bestY, 2, 1);
    } else {
        search(bestX, bestY, reach, 1);
    }
    Shift shift = {float(bestX), float(bestY), best < 1e8};
    if (!shift.good) return shift;

    // The lowest point of a curve through three neighbours gives the fraction.
    const double here = compare(bestX, bestY, 1e9);
    const auto fraction = [&](int ax, int ay) {
        const double before = compare(bestX - ax, bestY - ay, 1e9);
        const double after = compare(bestX + ax, bestY + ay, 1e9);
        const double bend = before + after - 2 * here;
        if (before > 1e8 || after > 1e8 || bend < 0.4) return 0.0f;
        const float part = float(std::clamp((before - after) / (2 * bend), -0.5, 0.5));
        return std::abs(part) < 0.15f ? 0.0f : part;  // whole steps stay sharp
    };
    shift.x += fraction(1, 0);
    shift.y += fraction(0, 1);
    return shift;
}

double Healer::badness(const Frame& from, const Frame& to, const Box& area, const Shift& shift, int step) const {
    if (!shift.good) return 1e9;
    return mismatch(from, to, area, int(std::lround(shift.x)), int(std::lround(shift.y)), step, nullptr);
}

// How an area moved from the frame before "index" to that frame. It is worked
// out once and kept, because many frames need it.
Healer::Shift Healer::stepInto(size_t index, const Box& area) {
    Frame& to = frames_[index];
    for (const auto& [box, shift] : to.steps) {
        if (box.x == area.x && box.y == area.y && box.width == area.width && box.height == area.height) return shift;
    }
    const Frame& from = frames_[index - 1];
    Shift step = follow(from, to, area, {0, 0, true}, std::max(8, int(40 * width_ / 1080.0)), true);
    if (!step.good) step = {0, 0, true};
    to.steps.emplace_back(area, step);
    return step;
}

// How much detail an area has: the average distance from its average brightness.
// It decides how close a match must be.
double Healer::detailIn(const Frame& frame, const Box& area) const {
    double mean = 0, detail = 0;
    int counted = 0;
    const auto each = [&](const auto& action) {
        for (int y = area.y; y < area.y + area.height; y += 2) {
            for (int x = area.x + y / 2 % 2; x < area.x + area.width; x += 2) {
                const size_t i = size_t(y) * width_ + x;
                if (frame.trust[i] >= 150) action(frame.picture[i]);
            }
        }
    };
    each([&](uint8_t value) { mean += value; ++counted; });
    if (counted == 0) return 0;
    mean /= counted;
    each([&](uint8_t value) { detail += std::abs(value - mean); });
    return detail / counted;
}

// Looks in all the other frames for the guessed pixels of one small tile.
void Healer::searchTile(const Frame& frame, size_t index, const Box& tile,
                        const std::vector<Other>& others, std::vector<Find>& finds) const {
    const Box& area = frame.areas[index];
    const std::vector<uint8_t>& guessed = frame.guessed[index];
    const int room = std::max(10, int(24 * width_ / 1080.0));
    const size_t full = size_t(width_) * height_;
    const Box around = within({tile.x - room, tile.y - room, tile.width + 2 * room, tile.height + 2 * room}, width_, height_);

    const double detail = detailIn(frame, around);
    const int near = std::max(4, int(8 * width_ / 1080.0)), wide = around.width + 1;
    std::vector<int> errors(size_t(wide) * (around.height + 1)), counts(errors.size());
    Shift drift;  // how differently this tile moves from the whole area
    int drifted = 0;

    for (const Other& other : others) {
        const Frame* const to = other.frame;
        const int steps = std::abs(other.distance);
        if (steps == 1) drift = Shift();
        // Expect the difference to keep growing as it did so far.
        const float growth = steps > 1 && drifted > 0 ? float(steps) / float(drifted) : 0;
        const Shift start = {other.shift.x + drift.x * growth, other.shift.y + drift.y * growth, true};
        const Shift shift = follow(frame, *to, around, start, 3, false);
        if (!shift.good) continue;
        const int wholeX = int(std::lround(shift.x)), wholeY = int(std::lround(shift.y));
        double change = 0;
        const double left = mismatch(frame, *to, around, wholeX, wholeY, 2, &change);
        // Two unrelated pictures differ by about 1.4 times the detail in them.
        if (left > 2.5 + 0.6 * detail) continue;
        drift = {shift.x - other.shift.x, shift.y - other.shift.y, true};
        drifted = steps;

        // Running totals of the difference, to check the match around each pixel.
        for (int y = 0; y < around.height; ++y) {
            for (int x = 0; x < around.width; ++x) {
                const size_t t = size_t(y + 1) * wide + x + 1;
                const int fx = around.x + x, fy = around.y + y, sx = fx + wholeX, sy = fy + wholeY;
                int error = 0, count = 0;
                if (sx >= 0 && sy >= 0 && sx < width_ && sy < height_) {
                    const size_t f = size_t(fy) * width_ + fx, o = size_t(sy) * width_ + sx;
                    if (frame.trust[f] >= 150 && to->trust[o] >= 150) {
                        error = std::abs(int(frame.picture[f]) - int(to->picture[o]) - int(change));
                        error = std::min(60, error);
                        count = 1;
                    }
                }
                errors[t] = errors[t - 1] + errors[t - wide] - errors[t - wide - 1] + error;
                counts[t] = counts[t - 1] + counts[t - wide] - counts[t - wide - 1] + count;
            }
        }
        const auto sum = [&](const std::vector<int>& totals, int x, int y, int near) {
            const int x0 = std::max(0, x - near), x1 = std::min(around.width, x + near + 1);
            const int y0 = std::max(0, y - near), y1 = std::min(around.height, y + near + 1);
            return totals[size_t(y1) * wide + x1] - totals[size_t(y0) * wide + x1] - totals[size_t(y1) * wide + x0] +
                   totals[size_t(y0) * wide + x0];
        };

        for (int y = tile.y; y < tile.y + tile.height; ++y) {
            for (int x = tile.x; x < tile.x + tile.width; ++x) {
                const size_t i = size_t(y - area.y) * area.width + x - area.x;
                if (!guessed[i]) continue;
                // Compare what is right beside this pixel. In dense lettering
                // little of it is real picture, so look further out if needed.
                int reach = near, count = 0;
                for (; reach <= 4 * near; reach *= 2) {
                    count = sum(counts, x - around.x, y - around.y, reach);
                    if (count >= 25) break;
                }
                if (count < 25) continue;
                const double error = double(sum(errors, x - around.x, y - around.y, reach)) / count;
                // Fast movement blurs everything, so compare with how well the
                // whole tile matches. Much worse just here means that something
                // else moved in front.
                const double allowed = std::max(2.5 + std::min(0.2 * detail, 5.0), 1.25 * left);
                if (error > 1.5 * allowed) continue;
                const double loose = error / allowed;
                const float closeness = float(1 / (1 + loose * loose * loose * loose));
                const float sx = x + shift.x, sy = y + shift.y;
                const int x0 = int(std::floor(sx)), y0 = int(std::floor(sy));
                const float fx = sx - x0, fy = sy - y0;
                if (x0 < 0 || y0 < 0 || x0 + 1 >= width_ || y0 + 1 >= height_) continue;
                float value = 0;
                int trust = 255;
                for (int corner = 0; corner < 4; ++corner) {
                    const float part = (corner % 2 ? fx : 1 - fx) * (corner / 2 ? fy : 1 - fy);
                    if (part <= 0) continue;
                    const size_t c = size_t(y0 + corner / 2) * width_ + x0 + corner % 2;
                    trust = std::min(trust, int(to->trust[c]));
                    value += part * to->picture[c];
                }
                if (trust < 70) continue;
                const size_t c = full + size_t(std::lround(sy) / 2) * (width_ / 2) + size_t(std::lround(sx) / 2);
                // Text of the same brightness can still have the wrong colour.
                const size_t mine = full + size_t(y / 2) * (width_ / 2) + size_t(x / 2);
                const int colour = std::abs(int(to->picture[c]) - int(frame.picture[mine])) +
                                   std::abs(int(to->picture[c + full / 4]) - int(frame.picture[mine + full / 4]));
                if (colour > 60) continue;
                const float sure = trust / 255.0f;
                // Pixels that were fetched themselves count for much less than
                // originals, or one mistake would spread from frame to frame.
                const float weight = closeness * sure * sure * sure * sure * (to->sourceOnly ? 3 : 1);
                finds.push_back({i, value + float(change), float(to->picture[c]), float(to->picture[c + full / 4]),
                                 weight, closeness * sure * (to->sourceOnly ? 3 : 1), sure * std::min(1.0f, 1.5f * closeness), float(10 + 0.4 * detail)});
            }
        }
    }
}

void Healer::heal(size_t index) {
    Frame& frame = frames_[index];
    const double unit = width_ / 1080.0;
    const int tile = std::max(12, int(26 * unit)), room = std::max(10, int(24 * unit));
    const size_t full = size_t(width_) * height_;

    for (size_t a = 0; a < frame.areas.size(); ++a) {
        const Box area = frame.areas[a];
        const std::vector<uint8_t>& guessed = frame.guessed[a];
        if (std::find(guessed.begin(), guessed.end(), 1) == guessed.end()) continue;
        const Box wide = within({area.x - room, area.y - room, area.width + 2 * room, area.height + 2 * room}, width_, height_);

        const double detail = detailIn(frame, wide);

        // Follow the whole area to the frames before and after, one step at a
        // time, until the scene changes.
        std::vector<Other> found[2];
        const auto followAll = [&](int direction, std::vector<Other>& list) {
            Shift path = {0, 0, true};
            int missed = 0;
            for (int d = 1; d <= kLook; ++d) {
                const long other = long(index) + direction * d;
                if (other < 0 || other >= long(frames_.size())) break;
                // Never look past a cut.
                const size_t later = size_t(direction < 0 ? other + 1 : other);
                if (frames_[later].startsScene) break;
                const Frame& to = frames_[size_t(other)];
                const Shift step = stepInto(later, wide);
                const Shift guess = {path.x + direction * step.x, path.y + direction * step.y, true};
                const Shift now = follow(frame, to, wide, guess, std::max(4, int(8 * unit)), true);
                if (badness(frame, to, wide, now, 3) > 4 + 0.9 * detail) {
                    // One blurred frame should not end the search.
                    if (++missed > 2) break;
                    path = guess;
                    continue;
                }
                path = now;
                list.push_back({&to, now, direction * d});
            }
        };
        {
            std::thread back([&] { followAll(-1, found[0]); });
            followAll(1, found[1]);
            back.join();
        }
        std::vector<Other> others = found[0];
        others.insert(others.end(), found[1].begin(), found[1].end());
        if (others.empty()) continue;

        // Search the tiles, sharing them between the processor's cores.
        std::vector<Box> tiles;
        for (int ty = area.y; ty < area.y + area.height; ty += tile) {
            for (int tx = area.x; tx < area.x + area.width; tx += tile) {
                const Box small = {tx, ty, std::min(tile, area.x + area.width - tx), std::min(tile, area.y + area.height - ty)};
                bool needed = false;
                for (int y = small.y; y < small.y + small.height && !needed; ++y) {
                    const auto row = guessed.begin() + long(y - area.y) * area.width + small.x - area.x;
                    needed = std::find(row, row + small.width, 1) != row + small.width;
                }
                if (needed) tiles.push_back(small);
            }
        }
        std::vector<std::vector<Find>> finds(tiles.size());
        inParallel(tiles.size(), [&](size_t t) { searchTile(frame, a, tiles[t], others, finds[t]); });

        // For each pixel take the middle of what was found, so that a few wrong
        // finds do no harm, and average the ones that agree with it.
        std::vector<float> weights(guessed.size()), sumU(guessed.size()), sumV(guessed.size());
        for (std::vector<Find>& list : finds) {
            std::sort(list.begin(), list.end(), [](const Find& one, const Find& two) {
                return one.pixel != two.pixel ? one.pixel < two.pixel : one.value < two.value;
            });
            for (size_t from = 0, to = 0; from < list.size(); from = to) {
                float total = 0;
                for (to = from; to < list.size() && list[to].pixel == list[from].pixel; ++to) total += list[to].weight;
                size_t middle = from;
                for (float sum = list[from].weight; sum * 2 < total && middle + 1 < to; sum += list[middle].weight) ++middle;
                float value = 0, weight = 0, trust = 0, evidence = 0;
                const size_t i = list[from].pixel;
                for (size_t n = from; n < to; ++n) {
                    if (std::abs(list[n].value - list[middle].value) > list[middle].tolerance) continue;
                    value += list[n].weight * list[n].value;
                    sumU[i] += list[n].weight * list[n].u;
                    sumV[i] += list[n].weight * list[n].v;
                    weight += list[n].weight;
                    evidence += list[n].evidence;
                    trust = std::max(trust, list[n].trust);
                }
                if (weight <= 0) continue;
                // If the finds disagree with each other, they cannot all be right.
                const float agreed = std::clamp((weight / total - 0.4f) / 0.3f, 0.0f, 1.0f);
                // One frame alone could be wrong, so about two good ones are needed.
                const float sure = agreed * std::clamp((evidence - 0.25f) / 0.9f, 0.0f, 1.0f);
                if (sure <= 0) {
                    sumU[i] = sumV[i] = 0;
                    continue;
                }
                sumU[i] *= sure / weight;
                sumV[i] *= sure / weight;
                weights[i] = sure;
                const size_t place = size_t(area.y + int(i) / area.width) * width_ + area.x + int(i) % area.width;
                uint8_t& pixel = frame.picture[place];
                pixel = uint8_t(std::clamp(std::lround(pixel + sure * (value / weight - pixel)), 0L, 255L));
                // Found pixels can be passed on to other frames, but are trusted
                // a little less each time.
                frame.trust[place] = std::max(frame.trust[place], uint8_t(0.88f * 255 * trust * sure));
            }
        }

        // Colour is stored once for every 2 x 2 pixels.
        for (int y = 0; y + 1 < area.height; y += 2) {
            for (int x = 0; x + 1 < area.width; x += 2) {
                float weight = 0, u = 0, v = 0;
                for (const size_t i : {size_t(y) * area.width + x, size_t(y) * area.width + x + 1,
                                       size_t(y + 1) * area.width + x, size_t(y + 1) * area.width + x + 1}) {
                    weight += weights[i];
                    u += sumU[i];
                    v += sumV[i];
                }
                if (weight <= 0) continue;
                const float sure = std::clamp(weight / 2, 0.0f, 1.0f);
                const size_t c = full + size_t((area.y + y) / 2) * (width_ / 2) + (area.x + x) / 2;
                uint8_t &cu = frame.picture[c], &cv = frame.picture[c + full / 4];
                cu = uint8_t(std::lround(cu + sure * (u / weight - cu)));
                cv = uint8_t(std::lround(cv + sure * (v / weight - cv)));
            }
        }
    }
}

}  // namespace storylab
