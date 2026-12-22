// Playing policies, and their exact expected profit by walking every outcome.
#pragma once
#include <functional>

#include "game.hpp"

namespace qg {

template <class Num>
struct View {
    typename Game<Num>::Weights belief;  // correct Bayesian weights; a policy may ignore them
    int left;                            // rounds still to play, this one included
    bool first;
    Quote last_quote;
    Outcome last_outcome;
};

template <class Num>
using Policy = std::function<Quote(const Game<Num>&, const View<Num>&)>;

template <class Num>
Num policy_value(const Game<Num>& g, const Policy<Num>& p, const View<Num>& s) {
    const Quote q = p(g, s);
    Num later = Num(1);
    for (int i = 1; i < s.left; ++i) later = later * g.denom();
    Num out = g.round_profit(s.belief, q) * later;
    if (s.left == 1) return out;
    for (Outcome o : {Outcome::Buy, Outcome::Sell, Outcome::Pass}) {
        const auto w = g.update(s.belief, q, o);
        if (g.total(w) == Num(0)) continue;
        out += policy_value<Num>(g, p, {w, s.left - 1, false, q, o});
    }
    return out;
}

template <class Num>
Policy<Num> optimal() {
    return [](const Game<Num>& g, const View<Num>& s) {
        return g.quotes()[Game<Num>::best_index(g.quote_values(s.belief, s.left), g.quotes())];
    };
}

// Learns from every trade, but picks each quote as if the game ended this round.
template <class Num>
Policy<Num> myopic() {
    return [](const Game<Num>& g, const View<Num>& s) {
        return g.quotes()[Game<Num>::best_index(g.quote_values(s.belief, 1), g.quotes())];
    };
}

// Opens with `open` and moves both sides by `step` toward whoever just traded.
// step = 0 never learns.
template <class Num>
Policy<Num> shift(Quote open, int step) {
    return [=](const Game<Num>& g, const View<Num>& s) {
        if (s.first) return open;
        int d = s.last_outcome == Outcome::Buy ? step : s.last_outcome == Outcome::Sell ? -step : 0;
        d = std::clamp(d, -s.last_quote.bid, g.size() - 1 - s.last_quote.ask);
        return Quote{s.last_quote.bid + d, s.last_quote.ask + d};
    };
}

}  // namespace qg
