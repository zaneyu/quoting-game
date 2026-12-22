# quoting-game

**"Make me a market": the trading interview game, solved exactly.**

Three dice are rolled and hidden. For five rounds you quote a whole-number bid and ask on their sum.
One new trader arrives each round. A third of them know the answer; the rest are guessing. After five
rounds every trade settles at the true sum.

What is the best way to quote, and how much do the usual rules of thumb cost?

| how you quote (5 rounds) | opening bid / ask | expected points | share of the best |
|---|---:|---:|---:|
| optimal | 8 / 13 | 2.1799 | 100% |
| work out the odds after each trade, but ignore future rounds | 8 / 13 | 2.1422 to 2.1784 | 98.3% to 99.9% |
| move both prices 1 toward each trade | 8 / 13 | 2.0974 | 96.2% |
| move both prices 2 toward each trade | 7 / 13 | 2.0493 | 94.0% |
| never move | 8 / 13 | 1.6204 | 74.3% |

Each rule of thumb gets its own best opening quote; where several are equally good the narrowest is shown.
The second row is a range because a player who ignores the future often has several equally good quotes,
and which one they pick changes what they learn. Moves stop at 3 and 18, keeping the spread the same. Every
number in this table is exact: the solver uses integers throughout, and nothing is simulated or rounded until
it is printed.

The same solver prices five more prompts. One trader in three knows the answer except where stated. The last
three columns are each rule's share of the best possible profit, from its own best opening quote.

| make me a market on | traders | best opening | expected points | move 1 | move 2 | never move |
|---|---:|---:|---:|---:|---:|---:|
| sum of three dice | 5 | 8 / 13 | 2.1799 | 96% | 94% | 74% |
| total of two cards from one deck, ace 1 to king 13 | 4 | 9 / 19 | 3.6065 | 96% | 99% | 85% |
| heads in ten coin flips | 5 | 4 / 6 | 0.7628 | 95% | 80% | 67% |
| sum of three dice, one shown to be a 5 | 5 | 10 / 14 | 1.7379 | 96% | 90% | 75% |
| highest of three 20-sided dice | 4 | 11 / 18 | 2.6822 | 97% | 91% | 84% |
| sum of three dice, two traders in three know it | 5 | 7 / 14 | 0.9547 | 73% | 88% | 24% |

**You can play all six at [zheyuan-yu.pages.dev/quoting-game](https://zheyuan-yu.pages.dev/quoting-game).**

## What it shows

- **Reacting to trades is worth a third more profit.** A quote that never moves earns 1.62; the best
  play earns 2.18. A buyer is more likely to know the sum is high, so a trade is news.
- **A rule you can do in your head gets most of that.** Moving both prices one step toward whoever
  just traded earns 96%.
- **Quoting to learn hardly pays here.** You could quote at a worse price now to learn more for later.
  With a third of traders informed, a player who never does that loses between 0.0015 and 0.038 points a
  game, under 2%, depending on how they choose between equally good quotes.
- **It pays when most traders are informed.** In a three-round game with 10 of 12 traders informed,
  the player who ignores the future earns 0.028 and the best play earns 0.110.
- **Too tight costs more than too wide.** Against the best opening, 8 / 13, being two steps tighter on
  each side (10 / 11) gives up 0.73 of 2.18 points. Two steps wider (6 / 15) gives up 0.17.
- **Moving one step stops working when most traders know.** With two traders in three informed, one step
  toward each trade earns 73% of the best and two steps earn 88%. A trade from a
  better-informed crowd should move you further.

## Rules

These are for the first prompt. The others change what V is, how many traders come and how many know it
([`include/prompts.hpp`](include/prompts.hpp)); an uninformed trader always goes on a fresh draw of the same kind.

- V is the sum of three six-sided dice, 3 to 18. It is never shown until the end.
- Each round you quote integers 3 ≤ bid < ask ≤ 18. One trader arrives, for one unit.
- With probability 1/3 the trader knows V: buys if V > ask, sells if V < bid.
- Otherwise the trader has a private value U, a separate roll of three dice: buys if U > ask, sells if
  U < bid.
- Anyone else passes. You see the action, not the type of trader.
- Selling at the ask earns ask − V. Buying at the bid earns V − bid.

Each trader comes once, so trading on what they believe is their best choice. There is no limit on your
position and no penalty for risk: the score is expected profit.

## How it is solved

What you know is a belief over the 16 values of V. Two facts make the full game tree small enough to
solve completely:

1. **Order does not matter.** The belief after "buy at 13, then a pass at 8 / 13" is the same as in the
   other order. A state is a multiset of outcomes, and there are 150 possible outcomes a round (a buy
   at one of the asks, a sell at one of the bids, or a pass at one of 120 quotes). Three rounds deep
   that is 573,800 states instead of 3.4 million sequences.
2. **Everything is an integer.** Each action's probability is a whole number over 648, and the value of
   a belief scales with it. If beliefs are never normalised, the whole recursion runs in 64-bit integers.
   The largest possible total, 216 × 648⁵ × 75, still fits. The cards,
   coins and 20-sided dice have larger totals, so the prompts table is solved in double precision, and so are
   those three in the browser.

The last round has a closed form using running sums, so it is never stored. The code is one header,
[`include/game.hpp`](include/game.hpp). It also compiles to a 26 KB WebAssembly file that solves
the rest of a game in the browser after each trade.

## Tests

- Every quote's value in smaller games matches a separate brute-force version written straight from the
  rules, with no shared states and no shortcuts.
- Replaying the optimal policy through every outcome earns exactly the value the solver promised.
- With nobody informed, five rounds are worth five single rounds. With everybody informed, the best
  possible profit is 0.
- Mirroring the game (V → 21 − V) leaves every value unchanged.
- No rule of thumb, from any opening quote, beats the solver in games of up to four rounds.
- 64-bit and 128-bit integers agree at full depth, so nothing overflows.
- Each prompt's chances match a direct count of every roll, deal or flip. Its values match the brute-force
  version for one round, and doubles match 128-bit integers for up to three.
- 400,000 simulated games agree with the solved value.
- The browser build gives the same numbers as the native one, for every prompt.

## Run

```bash
make -j4 test  # about 25 s; `make -j6 test` runs every group at once
make study     # rewrites results/study.json and prints the tables
make wasm && node --test tests/wasm.test.mjs   # needs Emscripten; run `make study` first
```

C++20, no dependencies.

## Limits

- It is a game, not a model of a real market. Traders come once, trade one unit, and the share who know
  the answer is given. In a real market you would have to estimate it.
- The score ignores risk. A player who dislikes swings would quote differently.
- The informed-share table uses three rounds, not five.

## Background

A market maker facing traders who know more is the setting of Glosten and Milgrom (1985). Quoting to
learn is studied in Leach and Madhavan, "Price Experimentation and Security Market Structure" (1993),
and a market maker that learns from trades in Das, "A Learning Market-Maker in the Glosten–Milgrom
Model" (2005). This project solves one small, playable case completely.
