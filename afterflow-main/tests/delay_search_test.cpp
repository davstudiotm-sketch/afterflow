#include "../src/core/delay_search.hpp"

#include <cassert>
#include <vector>

int main() {
    using afterflow::makeDelayLadder;

    assert(makeDelayLadder(-10).empty());
    assert(makeDelayLadder(0).empty());
    assert((makeDelayLadder(1) == std::vector<int>{1}));
    assert((makeDelayLadder(4) == std::vector<int>{1, 2, 3, 4}));

    auto const full = makeDelayLadder(380);
    assert(full.size() == 380);
    for (int tick = 1; tick <= 380; ++tick) {
        assert(full[static_cast<std::size_t>(tick - 1)] == tick);
    }

    auto const clamped = makeDelayLadder(999);
    assert(clamped.size() == 380);
    assert(clamped.back() == 380);
}
