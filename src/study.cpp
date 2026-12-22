// Prints every number and table the README quotes, and writes results/study.json.
//   study [output.json]
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "../include/policy.hpp"

using namespace qg;
using I = int64_t;

template <class Num>
static double scaled(const Game<Num>& g, Num v, Num weight, int rounds) {
    double s = double(v) / double(weight);
    for (int i = 0; i < rounds; ++i) s /= double(g.denom());
    return s;
}

#define json(...) (out ? std::fprintf(out, __VA_ARGS__) : 0)

static std::string price(const Game<I>& g, Quote q) {
    return std::to_string(q.bid + g.low()) + " / " + std::to_string(q.ask + g.low());
}

int main(int argc, char** argv) {
    constexpr int T = 5;
    const Game<I> g({});
    const I w0 = g.total(g.prior());
    std::FILE* out = argc > 1 ? std::fopen(argv[1], "w") : nullptr;
    if (argc > 1 && !out) return std::perror(argv[1]), 1;

    std::printf("rounds  best opening  exact value (points per game)\n");
    json("{\n \"rounds\": [");
    for (int t = 1; t <= T; ++t) {
        const auto v = g.quote_values(g.prior(), t);
        const auto i = Game<I>::best_index(v, g.quotes());
        const double x = scaled(g, v[i], w0, t);
        std::printf("%6d  %12s  %.4f\n", t, price(g, g.quotes()[i]).c_str(), x);
        json("%s{\"rounds\": %d, \"bid\": %d, \"ask\": %d, \"value\": %.6f}", t > 1 ? ", " : "", t,
             g.quotes()[i].bid + g.low(), g.quotes()[i].ask + g.low(), x);
    }
    json("],\n");

    // Every policy is scored exactly, over all outcomes. The simple rules get their best opening.
    const View<I> start{g.prior(), T, true, {}, {}};
    struct Line {
        const char* id;
        const char* name;
        Quote open;
        double value;
    };
    std::vector<Line> lines;
    auto add = [&](const char* id, const char* name, const Policy<I>& p) {
        lines.push_back({id, name, p(g, start), scaled(g, policy_value<I>(g, p, start), w0, T)});
    };
    add("optimal", "optimal", optimal<I>());
    add("myopic", "learns, but quotes each round as if it were the last", myopic<I>());
    for (auto [id, name, step] : {std::tuple{"step2", "moves both sides 2 toward each trade", 2},
                                  std::tuple{"step1", "moves both sides 1 toward each trade", 1},
                                  std::tuple{"fixed", "never moves", 0}}) {
        Quote best{};
        I top = 0;
        bool have = false;
        for (const Quote q : g.quotes()) {
            const I v = policy_value<I>(g, shift<I>(q, step), start);
            if (!have || v > top) best = q, top = v, have = true;
        }
        add(id, name, shift<I>(best, step));
    }
    std::printf("\n%d rounds: exact value of each policy\n", T);
    json(" \"policies\": [");
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const Line& l = lines[i];
        std::printf("%-54s opens %7s  %.4f  %5.1f%%\n", l.name, price(g, l.open).c_str(), l.value,
                    100 * l.value / lines[0].value);
        json("%s{\"id\": \"%s\", \"bid\": %d, \"ask\": %d, \"value\": %.6f}", i ? ", " : "", l.id,
             l.open.bid + g.low(), l.open.ask + g.low(), l.value);
    }
    json("],\n");

    // What the opening quotes cost: the exact loss of opening at each symmetric spread.
    const auto v5 = g.quote_values(g.prior(), T);
    const double best = scaled(g, *std::max_element(v5.begin(), v5.end()), w0, T);
    std::printf("\nopening quote centred on 10.5, best play afterwards\n");
    json(" \"openings\": [");
    for (int b = 7, k = 0; b >= 0; --b, ++k) {
        const Quote q{b, g.size() - 1 - b};
        const auto i = std::find(g.quotes().begin(), g.quotes().end(), q) - g.quotes().begin();
        const double x = scaled(g, v5[i], w0, T);
        std::printf("%9s  %.4f  loses %.4f\n", price(g, q).c_str(), x, best - x);
        json("%s{\"bid\": %d, \"ask\": %d, \"value\": %.6f}", k ? ", " : "", q.bid + g.low(), q.ask + g.low(), x);
    }
    json("],\n");

    // Share of informed traders, three rounds.
    std::printf("\ninformed share, 3 rounds: opening quote, value, share of it a myopic learner gets\n");
    json(" \"informed\": [");
    for (int k = 0; k <= 12; ++k) {
        const Game<I> h({3, 6, k, 12});
        const auto v = h.quote_values(h.prior(), 3);
        const auto i = Game<I>::best_index(v, h.quotes());
        const View<I> s{h.prior(), 3, true, {}, {}};
        const double x = scaled(h, v[i], h.total(h.prior()), 3);
        const double m = scaled(h, policy_value<I>(h, myopic<I>(), s), h.total(h.prior()), 3);
        std::printf("%5.2f  %2d / %2d  %.4f  %.4f\n", k / 12.0, h.quotes()[i].bid + 3, h.quotes()[i].ask + 3, x, m);
        json("%s{\"share\": %.4f, \"bid\": %d, \"ask\": %d, \"value\": %.6f, \"myopic\": %.6f}", k ? ", " : "", k / 12.0,
             h.quotes()[i].bid + 3, h.quotes()[i].ask + 3, x, m);
    }
    json("]\n}\n");
    if (out) std::fclose(out);
}
