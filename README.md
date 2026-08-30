# PokerGrinder

A C++20 Texas Hold'em equity engine. Given a board and a hole-card pair, it
answers how often that hand wins — exactly, by enumeration, not by sampling.

The design goal throughout is that the expensive work happens **once per
board**, and every subsequent query is an array read. A flop scoreboard takes
~1.3M hand evaluations to build and then answers any equity question about
that flop in microseconds.

---

## Status

| Component | State |
|---|---|
| Card representation, deck bitboards | done |
| Hand evaluator (7-card, bitmask) | done, differentially tested |
| Combination enumeration (colex successor) | done |
| `ScoreBoard` — every hand's score on every runout | done |
| `EquityBoard` — precomputed win/tie counts | done |
| Heads-up equity | exact |
| 3-way equity | exact, closed form |
| N-way equity (N > 3) | Monte Carlo |
| Range weights (1326 combos / 169 classes) | done |
| `FlopTree` — turn/river structure | done |
| Betting / game engine | **not started** |
| Agents, CFR | **not started** |

---

## Files

```
Card.hpp                  card encoding, hand categories, both evaluators
masking.hpp               6-bit cell packing, packscore
scoreBoardGenerator.hpp   enumeration, HandTable, ScoreBoard, EquityBoard
equity.hpp                equity queries, range weights, FlopTree
dump_equity.cpp           exploration tool: writes equity.csv / summary.csv
dump_equity_plot.py       matplotlib plots of the dumps
```

---

## Core representations

### Cards — packed `uint8_t`

A card is one byte: `suit * 16 + rank`, with `Rank::Two == 1` through
`Rank::Ace == 13`. The 16-stride is deliberate — rank is the low nibble
(`code & 0xF`), suit the high one (`code >> 4`), so both extract with a mask
instead of a division.

The cost is holes: codes 14, 15 within each suit are unused, so the 52 cards
occupy bits 1–13, 17–29, 33–45, 49–61 of a 64-bit word rather than 0–51.

### Decks and hands — `u64` bitboards

A set of cards is a `u64` with one bit per card, at the card's own code.
Set operations are single instructions:

```cpp
u64 deck = fullDeckMask() & ~used;      // remove cards
for (u64 d = deck; d; d &= d - 1) {     // iterate present cards only
    int code = std::countr_zero(d);
}
```

The holes never matter here: bits 14/15 are never set in any mask derived
from `fullDeckMask()`, so `countr_zero` can never land on one.

### Dense indices — when a bitboard needs to be an array subscript

```cpp
denseFromCode(code)   // sparse 1..61  ->  dense 0..51
fromDense(d)          // and back
```

Both orderings are monotonic in (suit, rank), so `a < b` survives the
conversion — which is what lets `HandTable::indexFromDense` assume sorted
input.

### Scores — packed `u64`, comparable with `<`

`packscore` writes six 6-bit cells: the hand category in cell 5, then the
five ranks best-to-worst in cells 4 down to 0. Comparing two hands is one
unsigned comparison. `getCell(score, 5)` recovers the category.

`0` is reserved as `INVALID_SCORE`: every real hand writes rank ≥ 1 into
cell 0, so no legitimate score can be zero. It is deliberately *not* `~0` —
scores are compared as unsigned, and an all-ones sentinel would read as the
unbeatable hand and sort to the top of every ladder.

### Hand identity — `HandTable`

Every unordered two-card hand has a fixed index in `[0, 1326)`, the same in
every scoreboard on every board:

```cpp
size_t h = HandTable::index(cardA, cardB);
u64    m = HandTable::mask(h);
```

Because the index is board-independent, a scoreboard cell does not have to
carry its cards alongside — the column position *is* the hand.

`HandTable::byCard()` additionally lists, for each card, the 51 hands
containing it. That is what makes card-removal corrections a lookup instead
of a search.

---

## Data structures

### `ScoreBoard`

Built from a 3-, 4- or 5-card board. For every runout completing the board
it stores the score of **every** one of the 1326 hands, on one common scale.

Hero-agnostic by design: no hand is privileged. "My hand" exists only at
query time, as whichever index you ask about. Cells whose hand collides with
`board | runout` hold `INVALID_SCORE` rather than being compacted away —
keeping the grid dense costs ~18% waste and buys a runout-independent index.

Layout is runout-major (`scores_[run * 1326 + hand]`), so a runout's row is
contiguous.

| Board | Runouts | Memory | Evaluations to build |
|---|---|---|---|
| Flop | 1176 = C(49,2) | 12.5 MB | ~1.27M |
| Turn | 48 | 509 KB | ~52K |
| River | 1 | 10.6 KB | ~1.1K |

Preflop is rejected up front: C(52,5) × 1326 × 8 B ≈ 27 GB. It has to be
sampled, not tabulated.

### `EquityBoard`

Derived from a `ScoreBoard`. For each (runout, hand) cell it stores how many
hands that hand beats and ties — already corrected for the ~91 hands sharing
a card with it. Querying becomes two array reads with no loop.

The correction is the whole point. Counting "hands below me" on a sorted
ladder is easy, but the ladder includes hands holding one of my own cards.
Subtracting them costs 91 scattered lookups; paid per query it dominates
everything, paid once per cell at build time it disappears. Measured on a
flop: **0.021 ms per hand instead of 0.534 ms**, for the same ~8.4 MiB.

It also keeps the inverse map rank → hand, which sorted scores cannot give
back — needed to draw an opponent *by strength* ("something in the top 30%
here") rather than by identity.

---

## Equity queries

```cpp
std::array<Card,3> flop = {Card(Rank::Jack, Suit::H),
                           Card(Rank::Ten,  Suit::H),
                           Card(Rank::Nine, Suit::S)};
ScoreBoard  sb(flop);
EquityBoard eb(sb);

size_t hero = HandTable::index(Card(Rank::Seven, Suit::H),
                               Card(Rank::Six,   Suit::H));

Equity e = headsUp(eb, hero);        // exact
Equity t = threeWay(sb, eb, hero);   // exact
Equity m = monteCarlo(sb, hero, 6, 200000);
double naive = naiveMultiway(eb, hero, 6);
```

`Equity` reports `win`, `lose`, `tie` and `value` (pot share, counting a
k-way chop as 1/k).

### Why multiway is not `equity^(N-1)`

Opponents draw from the same deck, so their hands are not independent: two
of them can never hold the same card. The usual shortcut ignores this and is
wrong in a direction that depends on the board. `naiveMultiway` is kept
precisely so the gap can be measured.

`threeWay` computes the exact answer in closed form. Splitting the 990 hands
hero can face into W (beaten), T (chopped) and L (beating), the count of
ordered disjoint pairs inside a set X is

```
|X|(|X|-1)  -  SUM over cards c of  n_c(n_c - 1)
```

where `n_c` counts the hands of X holding card c. Two distinct hands share
at most one card, so no pair is subtracted twice and the identity is exact.
That single sum over 45 cards *is* the overlap correction the naive formula
discards.

Beyond three players the bookkeeping loses its closed form, so `monteCarlo`
samples: pick a runout hero survives, deal N−1 opponents from what remains,
score them.

---

## Ranges

Opponent ranges are weights, not sets:

```cpp
using RangeWeights = std::array<double, 1326>;   // 0 = not in range
RangeWeights w = uniformRange();
```

Indexed by the same `HandTable` scheme as everything else, so one weight
array is valid on every board.

For hand-written charts there are the 169 strategic classes (AKs, AKo, 22…),
laid out as the 13×13 grid range charts are drawn on — pairs on the
diagonal, suited above, offsuit below:

```cpp
std::array<double, HandClass::COUNT> chart{};
chart[/* ... */] = 1.0;
RangeWeights w = expandClasses(chart);
```

Expansion assigns the class weight to every member combo, so combo counts
(6 per pair, 4 suited, 12 offsuit) come out right automatically.

Setting every weight to 1.0 must reproduce the unweighted numbers exactly —
that is the regression test for anything range-aware.

---

## `FlopTree`

The flop's 1081 live runouts, re-nested the way the hand is actually played:
turn card first, then the rivers that follow it. Each unordered runout {a,b}
appears twice — once as turn a / river b, once the other way — which is what
turns 1081 pairs into 47 turns × 46 rivers.

```cpp
FlopTree tree = buildFlopTree(sb, hero, uniformRange());
for (const TurnNode &tn : turnsByEquity(tree))
    std::cout << cardToString(tn.card) << "  eq=" << tn.equity
              << "  sd=" << tn.sd << '\n';
```

Two separate volatility numbers fall out, and they mean different things:

- **`sdTurns`** — how much the turn card matters.
- **`meanSdRivers`** — how much the river matters *once the turn is known*.

A hand facing a flush draw carries its variance in the turn; a board where
the river fills gutshots carries it in the river. Same average equity,
different betting problem — and both are invisible in a flat histogram of
the 1081 runouts.

---

## Exploration tooling

`dump_equity.cpp` sweeps a hardcoded grid of flop textures × hole cards and
writes two CSVs:

- `equity.csv` — one row per runout, for histograms.
- `summary.csv` — per (board, hand): mean, sd, P(q<0.5), P(q>0.67),
  P(q>0.83), mean(q^k) for k = 2,3,6, the ratios r_k = mean(q^k)/mean(q)^k,
  and the hand's category on the flop.

`r_k > 1` always (Jensen), and *how much* greater measures how concentrated
the equity is in a few good runouts — a hand whose equity comes from rarely
hit monsters has high `r_k`; a steadily mediocre hand has `r_k` near 1.

> **Note:** `dump_equity.cpp` predates `ScoreBoard`/`EquityBoard` and still
> runs its own flat enumeration with a local `FULL_DECK` and `lowestN`. It
> works, but it duplicates logic that now lives in the headers and should be
> ported.

---

## Build

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

```cmake
cmake_minimum_required(VERSION 3.20)
project(PokerGrinder CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
add_executable(dump_equity dump_equity.cpp)
```

Or directly:

```bash
g++ -std=c++20 -O3 -march=native -o dump_equity dump_equity.cpp
```

`-march=native` matters: it is what turns `std::popcount` and
`std::countr_zero` into single instructions rather than software fallbacks.

Build `Debug` to keep the asserts live — several of them check that an
enumeration produced exactly the count the combinatorics predicted, which is
the class of bug that otherwise surfaces as a plausible-but-wrong equity
number much later.

---

## Design notes worth keeping in mind

**Two evaluators exist.** `evaluateHand(array<Card,5>, array<Card,2>)` is the
original, readable one; `evaluateHand(u64 board, u64 hole)` is the bitmask
version used everywhere in the hot path. They have been differentially
tested against each other. Keep the slow one — it is the oracle for any
future change to the fast one.

**Card removal is everywhere.** Any count over "hands I can face" has to
exclude hands sharing a card with the board, the runout, *and* hero. Getting
this wrong produces numbers that look reasonable. `EquityBoard` does the
correction once; `ScoreBoard::scoreVs` does it per query when hero is known.

**Sample runouts, never opponents.** Sampling opponent hands makes each
per-runout equity a noisy estimate, and that noise convolves with the true
distribution, smearing exactly the shape you are trying to see. Sampling
runouts just gives fewer unbiased draws.
