// The solver behind the playable page. The page writes the trades so far into history(),
// calls solve(), and reads the value of every quote it could make now.
#include "../include/game.hpp"

namespace {
const qg::Game<int64_t> game({});
int trades[8][3];     // bid, ask (as prices), outcome: 0 buy, 1 sell, 2 pass
double out[120 + 16];  // value of each quote in points, then the belief over 3..18
}  // namespace

extern "C" {
int* history() { return &trades[0][0]; }

// n trades so far, `left` rounds still to play. Quotes are ordered by bid, then ask.
double* solve(int n, int left) {
    auto w = game.prior();
    for (int i = 0; i < n; ++i)
        w = game.update(w, {trades[i][0] - game.low(), trades[i][1] - game.low()}, qg::Outcome(trades[i][2]));
    const double mass = double(game.total(w));
    double scale = mass;
    for (int i = 0; i < left; ++i) scale *= double(game.denom());
    if (left > 0) {
        const auto v = game.quote_values(w, left);
        for (std::size_t i = 0; i < v.size(); ++i) out[i] = double(v[i]) / scale;
    }
    for (int v = 0; v < game.size(); ++v) out[120 + v] = double(w[v]) / mass;
    return out;
}
}
