#pragma once
#include "scoreBoardGenerator.hpp"
#include <random>

// ─── Equity ─────────────────────────────────────────────────────────────
// Everything here answers one question: with the board as it stands and
// every remaining hand equally likely, how often does my hand come out on
// top against N-1 opponents?
//
// The catch that runs through the whole file: opponents draw from the same
// deck, so their hands are NOT independent — two of them can never hold
// the same card. Pretending otherwise (the usual equity^(N-1) shortcut)
// gives a number that is wrong in a direction that depends on the board.
// naiveMultiway() is kept precisely so the gap can be measured.

struct Equity {
  double win = 0;   // fraction of outcomes won outright
  double lose = 0;  // fraction lost
  double tie = 0;   // fraction split with at least one opponent
  double value = 0; // pot share, counting a k-way chop as 1/k
  size_t runouts = 0;
};

// ─── Heads-up: exact, and free ──────────────────────────────────────────
// EquityBoard already holds the corrected counts, so this is a walk over
// the runouts and nothing more.
inline Equity headsUp(const EquityBoard &eb, size_t myHand) {
  const EquityBoard::Tally t = eb.tallyAll(myHand);
  Equity e;
  const double n = double(t.total());
  if (n == 0)
    return e;
  e.win = t.win / n;
  e.lose = t.lose / n;
  e.tie = t.tie / n;
  e.value = (t.win + 0.5 * t.tie) / n;
  for (size_t r = 0; r < eb.runCount(); ++r)
    if (eb.alive(r, myHand))
      e.runouts++;
  return e;
}

// ─── The independent approximation ──────────────────────────────────────
// P(beat N-1 opponents) = P(beat one)^(N-1). Ignores that the opponents
// compete for the same cards. Cheap, and the baseline the exact numbers
// get compared against.
inline double naiveMultiway(const EquityBoard &eb, size_t myHand,
                            int players) {
  assert(players >= 2);
  const Equity hu = headsUp(eb, myHand);
  double p = 1.0;
  for (int i = 1; i < players; ++i)
    p *= hu.value;
  return p;
}

// ─── Three-way: exact, in closed form ───────────────────────────────────
// For a fixed runout, split the 990 hands I can face into W (I beat it),
// T (we chop) and L (it beats me). Two opponents are an unordered pair of
// DISJOINT hands drawn from that field, so the counting reduces to:
//
//   ordered disjoint pairs inside a set X
//       = |X|(|X|-1)  -  SUM over cards c of  n_c(n_c - 1)
//
// where n_c counts the hands of X holding card c. Two distinct hands can
// share at most one card, so no pair is subtracted twice and the identity
// is exact rather than an inclusion-exclusion approximation. That single
// sum over 45 cards is the "how many overlaps happen" number: it is the
// entire correction the naive formula throws away.
inline Equity threeWay(const ScoreBoard &sb, const EquityBoard &eb,
                       size_t myHand) {
  Equity e;
  // Field size and its overlap constant: every one of the 45 live cards
  // sits in exactly 44 field hands.
  constexpr double F = 990.0;
  const double denom = (F * (F - 1) - 45.0 * 44.0 * 43.0) / 2.0; // 446985

  std::array<uint16_t, CARD_COUNT> wc{}, tc{};
  double accWin = 0, accHalf = 0, accThird = 0;

  for (size_t r = 0; r < sb.runCount(); ++r) {
    const u64 S = sb.score(r, myHand);
    if (S == ScoreBoard::INVALID_SCORE)
      continue; // runout eats one of my cards
    e.runouts++;

    wc.fill(0);
    tc.fill(0);
    size_t W = 0, T = 0;
    for (size_t h = 0; h < HandTable::COUNT; ++h) {
      const u64 s = sb.scoreVs(r, h, myHand);
      if (s == ScoreBoard::INVALID_SCORE)
        continue;
      if (s > S)
        continue; // this hand beats me: contributes to no winning pair
      const auto c = HandTable::cards(h);
      const int c0 = denseIndex(c[0]), c1 = denseIndex(c[1]);
      if (s < S) {
        ++W;
        ++wc[c0];
        ++wc[c1];
      } else {
        ++T;
        ++tc[c0];
        ++tc[c1];
      }
    }

    double shareW = 0, shareT = 0, shareWT = 0;
    for (int c = 0; c < CARD_COUNT; ++c) {
      shareW += double(wc[c]) * (double(wc[c]) - 1.0);
      shareT += double(tc[c]) * (double(tc[c]) - 1.0);
      shareWT += double(wc[c]) * double(tc[c]);
    }
    const double WW = (double(W) * (double(W) - 1.0) - shareW) / 2.0;
    const double TT = (double(T) * (double(T) - 1.0) - shareT) / 2.0;
    const double WT = double(W) * double(T) - shareWT;

    accWin += WW / denom;                 // both opponents beaten
    accHalf += WT / denom;                // chop with one, beat the other
    accThird += TT / denom;               // three-way chop
  }
  if (e.runouts == 0)
    return e;
  const double n = double(e.runouts);
  e.win = accWin / n;
  e.tie = (accHalf + accThird) / n;
  e.lose = 1.0 - e.win - e.tie;
  e.value = (accWin + accHalf / 2.0 + accThird / 3.0) / n;
  return e;
}

// ─── General N: sampling ────────────────────────────────────────────────
// Beyond three players the disjointness bookkeeping stops having a tidy
// closed form, so draw instead: pick a runout my hand survives, deal N-1
// opponents from what is left, score them.
inline Equity monteCarlo(const ScoreBoard &sb, size_t myHand, int players,
                         size_t samples, uint64_t seed = 12345) {
  assert(players >= 2);
  Equity e;
  const u64 myMask = HandTable::mask(myHand);

  std::vector<size_t> liveRuns;
  for (size_t r = 0; r < sb.runCount(); ++r)
    if (sb.score(r, myHand) != ScoreBoard::INVALID_SCORE)
      liveRuns.push_back(r);
  if (liveRuns.empty())
    return e;
  e.runouts = liveRuns.size();

  std::mt19937_64 rng(seed);
  std::uniform_int_distribution<size_t> pickRun(0, liveRuns.size() - 1);

  double value = 0;
  size_t wins = 0, ties = 0, losses = 0;
  std::vector<int> pool;
  pool.reserve(45);

  for (size_t it = 0; it < samples; ++it) {
    const size_t r = liveRuns[pickRun(rng)];
    const u64 dead = sb.fullBoardMask(r) | myMask;
    pool.clear();
    for (int d = 0; d < CARD_COUNT; ++d)
      if (!(dead & (u64(1) << fromDense(d).getCode())))
        pool.push_back(d);
    // partial Fisher-Yates for the 2*(players-1) cards we need
    const int need = 2 * (players - 1);
    for (int i = 0; i < need; ++i) {
      std::uniform_int_distribution<int> pick(i, int(pool.size()) - 1);
      std::swap(pool[i], pool[pick(rng)]);
    }
    const u64 myScore = sb.score(r, myHand);
    int beatenBy = 0, chops = 0;
    for (int p = 0; p < players - 1; ++p) {
      const size_t opp = HandTable::indexFromDense(pool[2 * p], pool[2 * p + 1]);
      const u64 s = sb.score(r, opp);
      if (s > myScore) { beatenBy++; break; }
      if (s == myScore) chops++;
    }
    if (beatenBy) { losses++; continue; }
    if (chops) { ties++; value += 1.0 / (chops + 1); }
    else { wins++; value += 1.0; }
  }
  const double n = double(samples);
  e.win = wins / n;
  e.tie = ties / n;
  e.lose = losses / n;
  e.value = value / n;
  return e;
}

// ─── Range weights ──────────────────────────────────────────────────────
// A weight per canonical hand index: 0 means "not in the opponent's
// range", anything positive is a relative frequency. Indexing is the same
// HandTable scheme used everywhere else, so a weight array is valid for
// every board.
using RangeWeights = std::array<double, HandTable::COUNT>;

inline RangeWeights uniformRange() {
  RangeWeights w;
  w.fill(1.0);
  return w;
}

// The 169 strategic hand classes (AKs, AKo, 22...), laid out as the 13x13
// grid every range chart is drawn on: pairs on the diagonal, suited where
// row > col, offsuit where row < col.
namespace HandClass {
constexpr size_t COUNT = 169;

inline size_t of(size_t handIdx) {
  const auto c = HandTable::cards(handIdx);
  const int r0 = static_cast<int>(c[0].rank()) - 1;
  const int r1 = static_cast<int>(c[1].rank()) - 1;
  const int hi = r0 > r1 ? r0 : r1, lo = r0 > r1 ? r1 : r0;
  return (c[0].suit() == c[1].suit()) ? size_t(hi * 13 + lo)
                                      : size_t(lo * 13 + hi);
}

inline std::string name(size_t classIdx) {
  static const char *R = "23456789TJQKA";
  const int a = int(classIdx / 13), b = int(classIdx % 13);
  const int hi = a > b ? a : b, lo = a > b ? b : a;
  std::string s;
  s += R[hi];
  s += R[lo];
  if (a != b)
    s += (a > b) ? 's' : 'o';
  return s;
}
} // namespace HandClass

// Spread a 169-entry chart over the 1326 concrete hands. Every hand of a
// class gets the class's weight, so a chart written by hand behaves like
// the range it draws.
inline RangeWeights expandClasses(const std::array<double, HandClass::COUNT> &byClass) {
  RangeWeights w;
  for (size_t h = 0; h < HandTable::COUNT; ++h)
    w[h] = byClass[HandClass::of(h)];
  return w;
}

// ─── FlopTree ───────────────────────────────────────────────────────────
// The flop's 1081 live runouts, re-nested the way the hand is actually
// played: turn card first, then the rivers that follow it. Each unordered
// runout {a,b} shows up twice, once as turn a / river b and once the other
// way round, which is what makes 47 turns x 46 rivers out of 1081 pairs.
//
// The two spread numbers are the point of the shape. sdTurns says how much
// the turn card matters; meanSdRivers says how much the river matters once
// the turn is known. A hand facing a flush draw carries its variance in
// the turn; a board where the river fills gutshots carries it in the
// river. Same average equity, different betting problem — and both are
// invisible in a flat histogram of the 1081 runouts.

struct RiverNode {
  uint8_t card;     // river card code
  double equity;    // vs the weighted range on the finished board
  uint8_t category; // hero's HandCategory once the river lands
};

struct TurnNode {
  uint8_t card;
  double equity;    // mean over this turn's 46 rivers
  double sd;        // spread across them
  uint8_t category; // hero's category with 6 cards out
  std::vector<RiverNode> rivers;
};

struct FlopTree {
  double equity = 0;        // mean over the 47 turns
  double sdTurns = 0;       // spread across turn cards
  double meanSdRivers = 0;  // average within-turn spread
  uint8_t category = 0;     // hero's category on the flop itself
  std::vector<TurnNode> turns;
};

// Reads finished-board scores straight out of the ScoreBoard rather than
// re-running evaluateHand: the 5-card results are already tabulated, and
// only the 6-card turn categories have to be evaluated fresh.
inline FlopTree buildFlopTree(const ScoreBoard &sb, size_t myHand,
                              const RangeWeights &weights) {
  assert(sb.boardSize() == 3);
  FlopTree tree;
  const u64 myMask = HandTable::mask(myHand);
  tree.category = uint8_t(getCell(evaluateHand(sb.boardMask(), myMask), 5));

  std::array<int, CARD_COUNT> slot;
  slot.fill(-1);
  tree.turns.reserve(47);

  for (size_t r = 0; r < sb.runCount(); ++r) {
    const u64 mine = sb.score(r, myHand);
    if (mine == ScoreBoard::INVALID_SCORE)
      continue; // this runout uses one of my own cards

    double wWin = 0, wTie = 0, wTot = 0;
    for (size_t h = 0; h < HandTable::COUNT; ++h) {
      const double w = weights[h];
      if (w == 0.0)
        continue;
      const u64 s = sb.scoreVs(r, h, myHand);
      if (s == ScoreBoard::INVALID_SCORE)
        continue; // collides with the board, the runout, or my hand
      wTot += w;
      if (mine > s)
        wWin += w;
      else if (mine == s)
        wTie += w;
    }
    const double eq = (wTot > 0.0) ? (wWin + 0.5 * wTie) / wTot : 0.0;
    const uint8_t cat = uint8_t(getCell(mine, 5));

    const u64 rm = sb.runMask(r);
    const int lo = std::countr_zero(rm);
    const int hi = 63 - std::countl_zero(rm);
    const int ordered[2][2] = {{lo, hi}, {hi, lo}};
    for (const auto &p : ordered) {
      const int turnCode = p[0], riverCode = p[1];
      const int d = denseFromCode(turnCode);
      if (slot[d] < 0) {
        slot[d] = int(tree.turns.size());
        TurnNode tn;
        tn.card = uint8_t(turnCode);
        tn.category = uint8_t(getCell(
            evaluateHand(sb.boardMask() | (u64(1) << turnCode), myMask), 5));
        tn.rivers.reserve(46);
        tree.turns.push_back(std::move(tn));
      }
      tree.turns[size_t(slot[d])].rivers.push_back(
          RiverNode{uint8_t(riverCode), eq, cat});
    }
  }

  for (TurnNode &tn : tree.turns) {
    assert(tn.rivers.size() == 46);
    double m = 0;
    for (const RiverNode &rn : tn.rivers)
      m += rn.equity;
    m /= double(tn.rivers.size());
    double v = 0;
    for (const RiverNode &rn : tn.rivers)
      v += (rn.equity - m) * (rn.equity - m);
    tn.equity = m;
    tn.sd = std::sqrt(v / double(tn.rivers.size()));
    std::sort(tn.rivers.begin(), tn.rivers.end(),
              [](const RiverNode &a, const RiverNode &b) { return a.card < b.card; });
  }
  std::sort(tree.turns.begin(), tree.turns.end(),
            [](const TurnNode &a, const TurnNode &b) { return a.card < b.card; });

  if (tree.turns.empty())
    return tree;
  double m = 0, ms = 0;
  for (const TurnNode &tn : tree.turns) {
    m += tn.equity;
    ms += tn.sd;
  }
  const double n = double(tree.turns.size());
  m /= n;
  ms /= n;
  double v = 0;
  for (const TurnNode &tn : tree.turns)
    v += (tn.equity - m) * (tn.equity - m);
  tree.equity = m;         // every turn holds the same 46 rivers, so this
  tree.meanSdRivers = ms;  // equals the pooled mean over all runouts
  tree.sdTurns = std::sqrt(v / n);
  return tree;
}

// Turn cards sorted best-first: the readable form of "which cards help me".
inline std::vector<TurnNode> turnsByEquity(const FlopTree &tree) {
  std::vector<TurnNode> out = tree.turns;
  std::sort(out.begin(), out.end(),
            [](const TurnNode &a, const TurnNode &b) { return a.equity > b.equity; });
  return out;
}
