#pragma once

#include <algorithm>
#include <cstddef>
#include <vector>

namespace afterflow {

inline constexpr int MAX_DELAY_TICKS = 380;

inline std::vector<int> makeDelayLadder(int maxDelayTicks) {
    int const limit = std::clamp(maxDelayTicks, 0, MAX_DELAY_TICKS);
    std::vector<int> ladder;
    ladder.reserve(static_cast<std::size_t>(limit));
    for (int tick = 1; tick <= limit; ++tick) {
        ladder.push_back(tick);
    }
    return ladder;
}

}
