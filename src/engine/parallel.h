#pragma once

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <thread>
#include <vector>

namespace storylab {

// Does action(0) to action(count - 1), sharing them between the processor's
// cores. The actions must not depend on each other.
template <typename Action>
void inParallel(size_t count, const Action& action) {
    std::atomic<size_t> next{0};
    const auto work = [&] {
        for (size_t i; (i = next++) < count;) action(i);
    };
    const size_t cores = std::clamp(std::thread::hardware_concurrency(), 1u, 16u);
    std::vector<std::thread> helpers;
    for (size_t i = 1; i < std::min(cores, count); ++i) helpers.emplace_back(work);
    work();
    for (std::thread& helper : helpers) helper.join();
}

}  // namespace storylab
