// The solver behind the playable page. The page writes the trades so far into history(),
// calls solve(), and reads the value of every quote it could make now.
#include "../include/prompts.hpp"

namespace {
int trades[8][3];                      // bid, ask (as prices), outcome: 0 buy, 1 sell, 2 pass
double out[32 * 31 / 2 + 32];          // value of each quote in points, then the belief

template <class Num>
void run(const qg::Rules& rules, int n, int left) {
    const qg::Game<Num> game(rules);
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
    for (int v = 0; v < game.size(); ++v) out[game.quotes().size() + v] = double(w[v]) / mass;
}
}  // namespace

extern "C" {
int* history() { return &trades[0][0]; }

// Prompt number `which` in prompts(), n trades so far, `left` rounds still to play. Quotes are
// ordered by bid, then ask. Integers where they fit in 64 bits, doubles for the other prompts.
double* solve(int which, int n, int left) {
    static const auto all = qg::prompts();
    const qg::Rules& r = all[which].rules;
    int64_t total = 0;
    for (auto c : r.count) total += c;
    if (total <= 216) run<int64_t>(r, n, left);
    else run<double>(r, n, left);
    return out;
}
}
