// The questions the playable page asks. Each is a number with a known chance of every value.
// Traders who do not know it go on an independent draw from the same chances.
#pragma once
#include <array>
#include <string>

#include "game.hpp"

namespace qg {

struct Prompt {
    const char* id;
    int rounds;
    Rules rules;
};

namespace detail {
inline std::vector<int64_t> dice(int n, int sides) {  // ways to roll each sum, lowest first
    std::vector<int64_t> c{1};
    for (int d = 0; d < n; ++d) {
        std::vector<int64_t> next(c.size() + sides - 1, 0);
        for (std::size_t i = 0; i < c.size(); ++i)
            for (int s = 0; s < sides; ++s) next[i + s] += c[i];
        c = next;
    }
    return c;
}
inline std::vector<int64_t> two_cards() {  // ace 1 up to king 13, pairs from one 52-card deck
    std::vector<int64_t> c(25, 0);
    for (int a = 0; a < 52; ++a)
        for (int b = a + 1; b < 52; ++b) ++c[a / 4 + b / 4];
    return c;
}
inline std::vector<int64_t> highest_of_three(int sides) {
    std::vector<int64_t> c;
    for (int64_t k = 1; k <= sides; ++k) c.push_back(k * k * k - (k - 1) * (k - 1) * (k - 1));
    return c;
}
}  // namespace detail

inline std::vector<Prompt> prompts() {
    return {
        {"dice", 5, {1, 3, 3, detail::dice(3, 6)}},             // sum of three dice
        {"cards", 4, {1, 3, 2, detail::two_cards()}},           // sum of two cards
        {"coins", 5, {1, 3, 0, detail::dice(10, 2)}},           // heads in ten flips
        {"shown", 5, {1, 3, 7, detail::dice(2, 6)}},            // three dice, one shown to be a 5
        {"highest", 4, {1, 3, 1, detail::highest_of_three(20)}},  // highest of three 20-sided dice
        {"sharp", 5, {2, 3, 3, detail::dice(3, 6)}},            // three dice, two traders in three know
    };
}

}  // namespace qg
