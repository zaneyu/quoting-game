// The "make me a market" game, solved exactly.
//
// A value V (the sum of three dice) is rolled and hidden. For a fixed number of rounds you
// quote a whole-number bid and ask, bid < ask, and one new trader arrives:
//   - with probability informed/den the trader knows V: buys if V > ask, sells if V < bid;
//   - otherwise the trader values the thing at U, an independent roll of the same dice, and
//     buys if U > ask, sells if U < bid.
// Anyone else passes. Every trade is for one unit and settles at V at the end, so a sale at
// the ask earns ask - V and a purchase at the bid earns V - bid.
//
// The state is the belief over V. It is kept as integer weights that are never normalised:
// every outcome multiplies the weights by integers, and the value function is linear in
// scale, so with Num = int64_t the whole solution is exact, with no rounding at all.
#pragma once
#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace qg {

struct Rules {
    int dice = 3;
    int sides = 6;
    int informed = 1;  // informed / den of the traders know V
    int den = 3;
};

enum class Outcome { Buy, Sell, Pass };  // what the trader did

struct Quote {
    int bid;
    int ask;
    bool operator==(const Quote&) const = default;
};

template <class Num>
class Game {
public:
    static constexpr int kMax = 32;
    using Weights = std::array<Num, kMax>;

    explicit Game(Rules r) : rules_(r) {
        if (r.dice < 1 || r.sides < 2 || r.den < 1 || r.informed < 0 || r.informed > r.den)
            throw std::invalid_argument("bad rules");
        n_ = r.dice * (r.sides - 1) + 1;
        if (n_ > kMax) throw std::invalid_argument("too many values");
        std::vector<int64_t> count{1};
        for (int d = 0; d < r.dice; ++d) {
            std::vector<int64_t> next(count.size() + r.sides - 1, 0);
            for (std::size_t i = 0; i < count.size(); ++i)
                for (int s = 0; s < r.sides; ++s) next[i + s] += count[i];
            count = next;
        }
        int64_t total = 0;
        for (int i = 0; i < n_; ++i) {
            prior_[i] = Num(count[i]);
            total += count[i];
        }
        denom_ = Num(total * r.den);
        // Chance of each action, times denom_, given V = index v.
        for (int q = 0; q < n_; ++q) {
            int64_t above = 0, below = 0;
            for (int u = 0; u < n_; ++u) {
                if (u > q) above += count[u];
                if (u < q) below += count[u];
            }
            knows_ = Num(r.informed * total);
            above_[q] = Num((r.den - r.informed) * above);
            below_[q] = Num((r.den - r.informed) * below);
            for (int v = 0; v < n_; ++v) {
                buy_[q][v] = Num((v > q ? r.informed * total : 0) + (r.den - r.informed) * above);
                sell_[q][v] = Num((v < q ? r.informed * total : 0) + (r.den - r.informed) * below);
            }
        }
        for (int b = 0; b < n_; ++b)
            for (int a = b + 1; a < n_; ++a) quotes_.push_back({b, a});
        outcomes_ = 2 * n_ + int(quotes_.size());
    }

    int size() const { return n_; }
    int low() const { return rules_.dice; }             // value of index 0
    Num denom() const { return denom_; }
    const Weights& prior() const { return prior_; }
    const std::vector<Quote>& quotes() const { return quotes_; }  // indices, not prices

    // Probability (times denom) of the action given V = v.
    Num chance(Quote q, Outcome o, int v) const {
        switch (o) {
            case Outcome::Buy: return buy_[q.ask][v];
            case Outcome::Sell: return sell_[q.bid][v];
            default: return denom_ - buy_[q.ask][v] - sell_[q.bid][v];
        }
    }

    Weights update(const Weights& w, Quote q, Outcome o) const {
        Weights out{};
        for (int v = 0; v < n_; ++v) out[v] = w[v] * chance(q, o, v);
        return out;
    }

    Num total(const Weights& w) const {
        Num t{};
        for (int v = 0; v < n_; ++v) t += w[v];
        return t;
    }

    // Expected profit of this round alone, times total(w) * denom.
    Num round_profit(const Weights& w, Quote q) const {
        Num t{};
        for (int v = 0; v < n_; ++v)
            t += w[v] * (buy_[q.ask][v] * Num(q.ask - v) + sell_[q.bid][v] * Num(v - q.bid));
        return t;
    }

    // Best single-round profit. The ask and bid sides separate, up to bid < ask. A trader's
    // chance of acting is a constant plus a step at the quote, so running sums do each side
    // in constant time per price.
    Num best_round(const Weights& w) const {
        Num mass{}, moment{};
        for (int v = 0; v < n_; ++v) {
            mass += w[v];
            moment += w[v] * Num(v);
        }
        Num below{}, below_moment{};  // over v < q
        Num best_bid{}, best{};
        for (int q = 0; q < n_; ++q) {
            const Num above = mass - below - w[q];
            const Num above_moment = moment - below_moment - w[q] * Num(q);
            const Num ask = knows_ * (above * Num(q) - above_moment) + above_[q] * (mass * Num(q) - moment);
            const Num bid = knows_ * (below_moment - below * Num(q)) + below_[q] * (moment - mass * Num(q));
            // best_bid covers every bid below this ask.
            if (q == 1 || (q > 1 && best_bid + ask > best)) best = best_bid + ask;
            if (q == 0 || bid > best_bid) best_bid = bid;
            below += w[q];
            below_moment += w[q] * Num(q);
        }
        return best;
    }

    // Value of every quote with `rounds` still to play and the best play afterwards.
    // Entry i matches quotes()[i] and is scaled by total(w) * denom^rounds.
    //
    // The order of outcomes does not matter to the belief, so the states k rounds ahead are
    // the multisets of k outcomes. They are ranked in colexicographic order and solved from
    // the last level back. The final round has a closed form and is never stored.
    std::vector<Num> quote_values(const Weights& w, int rounds) const {
        assert(rounds >= 1);
        std::vector<std::vector<Num>> level(rounds);
        for (int k = rounds - 2; k >= 1; --k) {
            level[k].resize(multisets(k));
            std::array<int, 8> ids{};
            fill(w, rounds, k, 0, ids, level);
        }
        std::array<int, 8> none{};
        Values v;
        at(w, rounds, 0, none, level, v);
        return {v.begin(), v.begin() + std::ptrdiff_t(quotes_.size())};
    }

    Num value(const Weights& w, int rounds) const {
        const auto v = quote_values(w, rounds);
        return *std::max_element(v.begin(), v.end());
    }

    // Best quote. Equal values are common by symmetry; the narrowest spread wins, then the
    // lower bid, so the answer is always the same one.
    static std::size_t best_index(const std::vector<Num>& v, const std::vector<Quote>& q) {
        std::size_t best = 0;
        for (std::size_t i = 1; i < v.size(); ++i) {
            const int wi = q[i].ask - q[i].bid, wb = q[best].ask - q[best].bid;
            if (v[i] > v[best] || (v[i] == v[best] && wi < wb)) best = i;
        }
        return best;
    }

private:
    using Values = std::array<Num, kMax*(kMax - 1) / 2>;  // one per quote

    std::size_t multisets(int k) const {  // C(outcomes + k - 1, k)
        std::size_t c = 1;
        for (int i = 1; i <= k; ++i) c = c * std::size_t(outcomes_ + i - 1) / std::size_t(i);
        return c;
    }

    // ids[0..k) must be sorted ascending.
    static std::size_t rank(const std::array<int, 8>& ids, int k) {
        std::size_t r = 0;
        for (int i = 0; i < k; ++i) {
            std::size_t c = 1;  // C(ids[i] + i, i + 1)
            for (int j = 1; j <= i + 1; ++j) c = c * std::size_t(ids[i] + i - (i + 1) + j) / std::size_t(j);
            r += c;
        }
        return r;
    }

    Weights apply(const Weights& w, int id) const {
        Weights out{};
        if (id < n_) {
            for (int v = 0; v < n_; ++v) out[v] = w[v] * buy_[id][v];
        } else if (id < 2 * n_) {
            for (int v = 0; v < n_; ++v) out[v] = w[v] * sell_[id - n_][v];
        } else {
            const Quote q = quotes_[id - 2 * n_];
            for (int v = 0; v < n_; ++v) out[v] = w[v] * (denom_ - buy_[q.ask][v] - sell_[q.bid][v]);
        }
        return out;
    }

    void fill(const Weights& w, int rounds, int target, int depth, std::array<int, 8>& ids,
              std::vector<std::vector<Num>>& level) const {
        if (depth == target) {
            Values v;
            at(w, rounds, depth, ids, level, v);
            level[target][rank(ids, target)] = *std::max_element(v.begin(), v.begin() + std::ptrdiff_t(quotes_.size()));
            return;
        }
        for (int id = depth ? ids[depth - 1] : 0; id < outcomes_; ++id) {
            ids[depth] = id;
            fill(apply(w, id), rounds, target, depth + 1, ids, level);
        }
    }

    // Value of every quote at the state reached after the `depth` outcomes in ids.
    void at(const Weights& w, int rounds, int depth, const std::array<int, 8>& ids,
            const std::vector<std::vector<Num>>& level, Values& out) const {
        const int left = rounds - depth;
        Num later = Num(1);  // denom^(left - 1): brings this round to the scale of the last
        for (int i = 1; i < left; ++i) later = later * denom_;
        auto next = [&](int id) -> Num {
            if (left == 1) return Num{};
            const Weights u = apply(w, id);
            if (left == 2) return best_round(u);
            std::array<int, 8> s = ids;
            int i = depth;
            while (i > 0 && s[i - 1] > id) {
                s[i] = s[i - 1];
                --i;
            }
            s[i] = id;
            return level[depth + 1][rank(s, depth + 1)];
        };
        std::array<Num, kMax> ask{}, bid{};
        for (int q = 0; q < n_; ++q) {
            Num a{}, b{};
            for (int v = 0; v < n_; ++v) {
                a += w[v] * buy_[q][v] * Num(q - v);
                b += w[v] * sell_[q][v] * Num(v - q);
            }
            ask[q] = a * later + next(q);
            bid[q] = b * later + next(n_ + q);
        }
        for (std::size_t i = 0; i < quotes_.size(); ++i)
            out[i] = ask[quotes_[i].ask] + bid[quotes_[i].bid] + next(2 * n_ + int(i));
    }

    Rules rules_;
    int n_ = 0;
    int outcomes_ = 0;
    Num denom_{};
    Weights prior_{};
    Num knows_{};                // informed part of a chance, and the uninformed part by price
    std::array<Num, kMax> above_{}, below_{};
    std::array<std::array<Num, kMax>, kMax> buy_{}, sell_{};
    std::vector<Quote> quotes_;
};

}  // namespace qg
