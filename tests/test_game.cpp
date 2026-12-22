#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>

#include "../include/policy.hpp"
#include "../include/prompts.hpp"

using namespace qg;
using I = int64_t;
using Wide = __int128;

static int checks = 0;
#define CHECK(c) \
    do { \
        ++checks; \
        if (!(c)) { \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); \
            std::exit(1); \
        } \
    } while (0)

// The definition of the game, written without any of the solver's shortcuts: probabilities
// from the rules, no shared states, no closed-form last round, floating point throughout.
static double brute(const Rules& r, std::vector<double> belief, int rounds, std::vector<double>* top = nullptr) {
    const int n = int(r.count.size());
    double all = 0;
    for (auto c : r.count) all += double(c);
    std::vector<double> roll;
    for (auto c : r.count) roll.push_back(double(c) / all);
    if (belief.empty()) belief = roll;
    const double inf = double(r.informed) / r.den;
    double best = -1e300;
    for (int b = 0; b < n; ++b)
        for (int a = b + 1; a < n; ++a) {
            double ev = 0;
            std::vector<double> after[3];
            for (auto& x : after) x.assign(n, 0.0);
            for (int v = 0; v < n; ++v) {
                double p[3] = {0, 0, 0};
                p[v > a ? 0 : v < b ? 1 : 2] += inf;
                for (int u = 0; u < n; ++u) p[u > a ? 0 : u < b ? 1 : 2] += (1 - inf) * roll[u];
                ev += belief[v] * (p[0] * (a - v) + p[1] * (v - b));
                for (int o = 0; o < 3; ++o) after[o][v] = belief[v] * p[o];
            }
            if (rounds > 1)
                for (auto& x : after) {
                    double t = 0;
                    for (double y : x) t += y;
                    if (t > 0) ev += brute(r, x, rounds - 1);
                }
            if (top) top->push_back(ev);
            best = std::max(best, ev);
        }
    return best;
}

template <class Num>
static double scaled(const Game<Num>& g, Num v, Num weight, int rounds) {
    double s = double(v) / double(weight);
    for (int i = 0; i < rounds; ++i) s /= double(g.denom());
    return s;
}

static void against_brute_force() {
    for (Rules r : {Rules{1, 3, 1, detail::dice(1, 6)}, Rules{1, 2, 2, detail::dice(2, 3)}, Rules{0, 1, 2, detail::dice(2, 4)},
                    Rules{1, 1, 1, detail::dice(1, 5)}, Rules{1, 3, 0, {1, 0, 7, 2, 4}}, Rules{}}) {
        const int deepest = r.count.size() > 10 ? 2 : 3;
        const Game<I> g(r);
        for (int t = 1; t <= deepest; ++t) {
            std::vector<double> want;
            brute(r, {}, t, &want);
            const auto got = g.quote_values(g.prior(), t);
            CHECK(want.size() == got.size());
            for (std::size_t i = 0; i < got.size(); ++i)
                CHECK(std::abs(scaled(g, got[i], g.total(g.prior()), t) - want[i]) < 1e-9);
        }
    }
    // Depth 4 exercises two stored levels and out-of-order outcomes.
    const Rules tiny{1, 3, 1, detail::dice(1, 4)};
    const Game<I> g(tiny);
    CHECK(std::abs(scaled(g, g.value(g.prior(), 4), g.total(g.prior()), 4) - brute(tiny, {}, 4)) < 1e-9);
}

static void rules_hold() {
    const Game<I> g({});
    CHECK(g.size() == 16 && g.low() == 3 && g.total(g.prior()) == 216 && g.quotes().size() == 120);
    for (const Quote q : g.quotes())
        for (int v = 0; v < g.size(); ++v) {
            const I b = g.chance(q, Outcome::Buy, v), s = g.chance(q, Outcome::Sell, v), p = g.chance(q, Outcome::Pass, v);
            CHECK(b >= 0 && s >= 0 && p >= 0 && b + s + p == g.denom());
        }
}

static void known_cases() {
    // Nobody informed: nothing to learn, so T rounds are worth exactly T single rounds.
    const Game<I> noise({0, 1});
    I d = 1;
    for (int t = 1; t <= 5; ++t, d *= noise.denom())
        CHECK(noise.value(noise.prior(), t) == I(t) * noise.value(noise.prior(), 1) * d);
    // Everybody informed: every trade loses, so the best you can do is never trade.
    const Game<I> sharks({1, 1});
    for (int t = 1; t <= 4; ++t) CHECK(sharks.value(sharks.prior(), t) == 0);
}

static void symmetry_and_order() {
    const Game<I> g({});
    const int n = g.size();
    const auto v = g.quote_values(g.prior(), 4);
    for (std::size_t i = 0; i < v.size(); ++i)
        for (std::size_t j = 0; j < v.size(); ++j)
            if (g.quotes()[j] == Quote{n - 1 - g.quotes()[i].ask, n - 1 - g.quotes()[i].bid}) CHECK(v[i] == v[j]);
    const Quote a{3, 9}, b{5, 12};
    CHECK(g.update(g.update(g.prior(), a, Outcome::Buy), b, Outcome::Pass) ==
          g.update(g.update(g.prior(), b, Outcome::Pass), a, Outcome::Buy));
}

static void policies() {
    const Game<I> g({});
    for (int t = 1; t <= 4; ++t) {
        const View<I> s{g.prior(), t, true, {}, {}};
        const I best = g.value(g.prior(), t);
        // Re-solving after every trade must earn exactly what the first solve promised.
        CHECK(policy_value<I>(g, optimal<I>(), s) == best);
        const I lucky = myopic_value(g, g.prior(), t, false), unlucky = myopic_value(g, g.prior(), t, true);
        CHECK(unlucky <= lucky && lucky <= best);
        // Always taking the narrowest of the tied quotes is one of the ways to break ties.
        const Policy<I> narrow = [](const Game<I>& h, const View<I>& x) {
            return h.quotes()[Game<I>::best_index(h.quote_values(x.belief, 1), h.quotes())];
        };
        const I one = policy_value<I>(g, narrow, s);
        CHECK(unlucky <= one && one <= lucky);
        for (const Quote q : g.quotes())
            for (int step : {0, 1, 2}) CHECK(policy_value<I>(g, shift<I>(q, step), s) <= best);
    }
}

static void no_overflow_at_five() {
    // 216 * 648^5 * 15 * 5 bounds every intermediate value and fits in 63 bits.
    CHECK(Wide(216) * 648 * 648 * 648 * 648 * 648 * 75 < Wide(INT64_MAX));
    const Game<I> g({});
    const Game<Wide> w({});
    const auto a = g.quote_values(g.prior(), 5);
    const auto b = w.quote_values(w.prior(), 5);
    for (std::size_t i = 0; i < a.size(); ++i) CHECK(Wide(a[i]) == b[i]);
}

// Each prompt's chances, counted straight from the question, and its solution against the rules.
static void prompts_hold() {
    std::vector<std::vector<int64_t>> want(6);
    auto tally = [](std::vector<int64_t>& c, int i) {
        if (int(c.size()) <= i) c.resize(i + 1, 0);
        ++c[i];
    };
    for (int a = 1; a <= 6; ++a)
        for (int b = 1; b <= 6; ++b) {
            tally(want[3], 5 + a + b - 7);
            for (int c = 1; c <= 6; ++c) tally(want[0], a + b + c - 3), tally(want[5], a + b + c - 3);
        }
    for (int a = 1; a <= 13; ++a)  // rank pairs: 6 ways to be dealt a pair, 16 otherwise
        for (int b = a; b <= 13; ++b)
            for (int k = 0; k < (a == b ? 6 : 16); ++k) tally(want[1], a + b - 2);
    for (unsigned f = 0; f < 1024; ++f) tally(want[2], __builtin_popcount(f));
    for (int a = 1; a <= 20; ++a)
        for (int b = 1; b <= 20; ++b)
            for (int c = 1; c <= 20; ++c) tally(want[4], std::max({a, b, c}) - 1);
    const auto all = prompts();
    CHECK(all.size() == want.size());
    for (std::size_t i = 0; i < all.size(); ++i) {
        const Rules& r = all[i].rules;
        CHECK(r.count == want[i]);
        const Game<Wide> exact(r);
        const Game<double> fast(r);  // what the browser uses where 64-bit integers would overflow
        for (int t = 1; t <= 3; ++t) {
            const auto a = exact.quote_values(exact.prior(), t);
            const auto b = fast.quote_values(fast.prior(), t);
            for (std::size_t q = 0; q < a.size(); ++q)
                CHECK(std::abs(scaled(exact, a[q], exact.total(exact.prior()), t) - scaled(fast, b[q], fast.total(fast.prior()), t)) < 1e-10);
        }
        std::vector<double> top;
        brute(r, {}, 1, &top);
        const auto v = exact.quote_values(exact.prior(), 1);
        for (std::size_t q = 0; q < v.size(); ++q)
            CHECK(std::abs(scaled(exact, v[q], exact.total(exact.prior()), 1) - top[q]) < 1e-9);
    }
}

static void simulation() {
    const Game<I> g({});
    constexpr int T = 3, N = 400000;
    std::mt19937_64 rng(20261222);
    std::uniform_int_distribution<int> die(1, 6), third(1, 3);
    auto roll = [&] { return die(rng) + die(rng) + die(rng) - 3; };
    // Best quote after each history of outcomes, solved once.
    std::vector<Quote> table(40, Quote{-1, -1});
    double sum = 0, sq = 0;
    for (int k = 0; k < N; ++k) {
        const int v = roll();
        auto w = g.prior();
        int node = 0;
        double pnl = 0;
        for (int t = 0; t < T; ++t) {
            if (table[node].bid < 0) table[node] = g.quotes()[Game<I>::best_index(g.quote_values(w, T - t), g.quotes())];
            const Quote q = table[node];
            const int x = third(rng) == 1 ? v : roll();
            const Outcome o = x > q.ask ? Outcome::Buy : x < q.bid ? Outcome::Sell : Outcome::Pass;
            pnl += o == Outcome::Buy ? q.ask - v : o == Outcome::Sell ? v - q.bid : 0;
            if (t + 1 < T) w = g.update(w, q, o);
            node = 3 * node + 1 + int(o);
        }
        sum += pnl;
        sq += pnl * pnl;
    }
    const double mean = sum / N, se = std::sqrt((sq / N - mean * mean) / N);
    const double want = scaled(g, g.value(g.prior(), T), g.total(g.prior()), T);
    std::printf("simulated %.4f +- %.4f, solved %.4f\n", mean, se, want);
    CHECK(std::abs(mean - want) < 4 * se);
}

static void last_round_shortcut() {
    const Game<I> g({});
    std::mt19937_64 rng(7);
    std::uniform_int_distribution<I> weight(0, 1000);
    for (int k = 0; k < 2000; ++k) {
        Game<I>::Weights w{};
        for (int v = 0; v < g.size(); ++v) w[v] = weight(rng) * (weight(rng) < 700);
        I best = g.round_profit(w, g.quotes()[0]);
        for (const Quote q : g.quotes()) best = std::max(best, g.round_profit(w, q));
        CHECK(g.best_round(w) == best);
    }
}

// With no argument every group runs. With a name only that group does, so CI can run the slow
// ones side by side.
int main(int argc, char** argv) {
    const std::string only = argc > 1 ? argv[1] : "";
    bool ran = false;
    auto group = [&](const char* name, auto... tests) {
        if (only.empty() || only == name) (tests(), ...), ran = true;
    };
    group("rules", rules_hold, last_round_shortcut, known_cases, symmetry_and_order);
    group("brute", against_brute_force);
    group("policies", policies);
    group("overflow", no_overflow_at_five);
    group("prompts", prompts_hold);
    group("simulation", simulation);
    if (!ran) return std::printf("no test group called %s\n", only.c_str()), 1;
    std::printf("ok, %d checks\n", checks);
}
