// Prints every number and table the README quotes, and writes results/study.json.
//   study [output.json]
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "../include/policy.hpp"
#include "../include/prompts.hpp"

using namespace qg;
using I = int64_t;

template <class Num>
static double scaled(const Game<Num>& g, Num v, Num weight, int rounds) {
    double s = double(v) / double(weight);
    for (int i = 0; i < rounds; ++i) s /= double(g.denom());
    return s;
}

// best_index for doubles, where equal quotes can differ in the last digits.
static std::size_t narrowest(std::vector<double> v, const std::vector<Quote>& q) {
    const double top = *std::max_element(v.begin(), v.end());
    for (double& x : v) x = x > top - 1e-9 * std::abs(top) ? 1 : 0;
    return Game<double>::best_index(v, q);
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
        double low;  // the same policy with the least helpful choice between equal quotes
    };
    std::vector<Line> lines;
    auto add = [&](const char* id, const char* name, const Policy<I>& p) {
        const double x = scaled(g, policy_value<I>(g, p, start), w0, T);
        lines.push_back({id, name, p(g, start), x, x});
    };
    add("optimal", "optimal", optimal<I>());
    lines.push_back({"myopic", "learns, but quotes each round as if it were the last",
                     g.quotes()[Game<I>::best_index(g.quote_values(g.prior(), 1), g.quotes())],
                     scaled(g, myopic_value(g, g.prior(), T, false), w0, T),
                     scaled(g, myopic_value(g, g.prior(), T, true), w0, T)});
    for (auto [id, name, step] : {std::tuple{"step2", "moves both sides 2 toward each trade", 2},
                                  std::tuple{"step1", "moves both sides 1 toward each trade", 1},
                                  std::tuple{"fixed", "never moves", 0}}) {
        std::vector<I> v;
        for (const Quote q : g.quotes()) v.push_back(policy_value<I>(g, shift<I>(q, step), start));
        add(id, name, shift<I>(g.quotes()[Game<I>::best_index(v, g.quotes())], step));
    }
    std::printf("\n%d rounds: exact value of each policy\n", T);
    json(" \"policies\": [");
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const Line& l = lines[i];
        std::printf("%-54s opens %7s  %.4f  %5.1f%%", l.name, price(g, l.open).c_str(), l.value,
                    100 * l.value / lines[0].value);
        if (l.low < l.value) std::printf("  (down to %.4f, %.1f%%, on ties)", l.low, 100 * l.low / lines[0].value);
        std::printf("\n");
        json("%s{\"id\": \"%s\", \"bid\": %d, \"ask\": %d, \"value\": %.6f, \"low\": %.6f}", i ? ", " : "",
             l.id, l.open.bid + g.low(), l.open.ask + g.low(), l.value, l.low);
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
    std::printf("\ninformed share, 3 rounds: opening quote, value, myopic learner (luckiest and unluckiest ties)\n");
    json(" \"informed\": [");
    for (int k = 0; k <= 12; ++k) {
        const Game<I> h({k, 12});
        const auto v = h.quote_values(h.prior(), 3);
        const auto i = Game<I>::best_index(v, h.quotes());
        const double x = scaled(h, v[i], h.total(h.prior()), 3);
        const double hi = scaled(h, myopic_value(h, h.prior(), 3, false), h.total(h.prior()), 3);
        const double lo = scaled(h, myopic_value(h, h.prior(), 3, true), h.total(h.prior()), 3);
        std::printf("%5.2f  %2d / %2d  %.4f  %.4f  %.4f\n", k / 12.0, h.quotes()[i].bid + 3, h.quotes()[i].ask + 3, x, hi, lo);
        json("%s{\"share\": %.4f, \"bid\": %d, \"ask\": %d, \"value\": %.6f, \"myopic\": %.6f, \"myopicLow\": %.6f}", k ? ", " : "",
             k / 12.0, h.quotes()[i].bid + 3, h.quotes()[i].ask + 3, x, hi, lo);
    }
    json("],\n");

    // The questions the page asks. Doubles: two of them outgrow 64-bit integers.
    std::printf("\nprompt    rounds  best opening   value  one step          two steps         never move\n");
    json(" \"prompts\": [");
    bool first = true;
    for (const Prompt& p : prompts()) {
        const Game<double> h(p.rules);
        const View<double> s{h.prior(), p.rounds, true, {}, {}};
        const double w = h.total(h.prior());
        auto at = [&](Quote q) { return std::pair{q.bid + h.low(), q.ask + h.low()}; };
        const auto v = h.quote_values(h.prior(), p.rounds);
        const auto i = narrowest(v, h.quotes());
        const double x = scaled(h, v[i], w, p.rounds);
        std::printf("%-8s  %6d  %2d / %2d      %7.4f", p.id, p.rounds, at(h.quotes()[i]).first, at(h.quotes()[i]).second, x);
        json("%s\n  {\"id\": \"%s\", \"rounds\": %d, \"informed\": [%d, %d], \"low\": %d, \"count\": [", first ? "" : ",", p.id,
             p.rounds, p.rules.informed, p.rules.den, p.rules.low);
        for (std::size_t k = 0; k < p.rules.count.size(); ++k) json("%s%lld", k ? ", " : "", (long long)p.rules.count[k]);
        json("],\n   \"bid\": %d, \"ask\": %d, \"value\": %.6f", at(h.quotes()[i]).first, at(h.quotes()[i]).second, x);
        for (auto [id, step] : {std::pair{"step1", 1}, std::pair{"step2", 2}, std::pair{"fixed", 0}}) {
            std::vector<double> u;
            for (const Quote q : h.quotes()) u.push_back(policy_value<double>(h, shift<double>(q, step), s));
            const auto j = narrowest(u, h.quotes());
            const double y = scaled(h, u[j], w, p.rounds);
            std::printf("  %2d/%2d %.4f %3.0f%%", at(h.quotes()[j]).first, at(h.quotes()[j]).second, y, 100 * y / x);
            json(", \"%s\": {\"bid\": %d, \"ask\": %d, \"value\": %.6f}", id, at(h.quotes()[j]).first, at(h.quotes()[j]).second, y);
        }
        std::printf("\n");
        json(",\n   \"opening\": [");
        for (std::size_t k = 0; k < v.size(); ++k) json("%s%.6f", k ? ", " : "", scaled(h, v[k], w, p.rounds));
        json("]}");
        first = false;
    }
    json("\n ]\n}\n");
    if (out) std::fclose(out);
}
