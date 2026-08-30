
#pragma once
#include "Card.hpp"
#include "masking.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cassert>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

using u64 = uint64_t;

constexpr u64 NO_COMBO = ~u64(0); // no successor combination exists
constexpr int CARD_COUNT = 52;

// ─── Dense card indices ─────────────────────────────────────────────────
// Card::getCode() is suit*16 + rank (rank 1..13), so codes are sparse:
// 1-13, 17-29, 33-45, 49-61. Fine as bit positions in a u64, useless as
// array indices. Dense form is suit*13 + (rank-1), i.e. 0..51.
// Both orderings are monotonic in (suit, rank), so a < b survives the
// conversion — HandTable::index relies on that.
constexpr int denseFromCode(int code) noexcept {
  return (code >> 4) * 13 + ((code & 0xF) - 1);
}
constexpr int denseIndex(Card c) noexcept { return denseFromCode(c.getCode()); }
constexpr Card fromDense(int d) noexcept {
  return Card(Rank(d % 13 + 1), Suit(d / 13));
}

inline u64 fullDeckMask() {
  u64 m = 0;
  for (int d = 0; d < CARD_COUNT; ++d)
    m |= u64(1) << fromDense(d).getCode();
  return m;
}

// Complement of the given cards: the deck with them removed.
template <size_t N> inline u64 buildDeck(const std::array<Card, N> cards) {
  u64 packed = 0;
  for (auto &x : cards)
    packed |= (u64(1) << x.getCode());
  assert(std::popcount(packed) == static_cast<int>(N)); // no duplicates
  return fullDeckMask() & ~packed;
}

// ─── Combination enumeration ────────────────────────────────────────────

constexpr int binomial(int num, int den) {
  assert(den >= 0 && num >= den);
  int ret = 1;
  for (int i = 0; i < den; i++)
    ret = ret * (num - den + i + 1) / (i + 1);
  return ret;
}

inline int nextCard(u64 deck, int currCard) {
  u64 test = (~u64(0) << (currCard + 1)) & deck;
  if (test == 0)
    return -1; // outOfBounds
  return std::countr_zero(test);
}

// Lowest `count` set bits of `mask`: the lexicographically-first
// count-combination drawable from it.
inline u64 lowestBits(u64 mask, int count) {
  u64 result = 0;
  for (int i = 0; i < count; i++) {
    u64 bit = u64(1) << std::countr_zero(mask);
    result |= bit;
    mask ^= bit;
  }
  return result;
}

// Next combination of `cardCount` cards drawn from `deck`, in colex order.
// Returns NO_COMBO once the last one has been produced.
inline u64 moveUp(const u64 deck, const u64 currentCards, const int cardCount) {
  if (cardCount == 0)
    return NO_COMBO;
  u64 test = currentCards;
  u64 deckWindow = deck;
  int leadCard = 63 - std::countl_zero(currentCards);
  int counter = 0;
  while (nextCard(deckWindow, leadCard) == -1 && counter < cardCount) {
    counter++;
    test ^= (u64(1) << leadCard);
    leadCard = 63 - std::countl_zero(test);
    deckWindow &= ~(u64(1) << (63 - std::countl_zero(deckWindow)));
  }
  if (counter == cardCount)
    return NO_COMBO;
  int pivotCard = nextCard(deck, leadCard);
  test ^= (u64(1) << (leadCard));
  for (int i = 0; i < counter + 1; i++) {
    test |= (u64(1) << (pivotCard));
    pivotCard = nextCard(deck, pivotCard);
  }
  assert(std::popcount(test) == cardCount); // still the right size
  return test;
}

// ─── Canonical hand table ───────────────────────────────────────────────
// Runout-independent index in [0,1326) for every unordered 2-card hand.
// The same index means the same two physical cards in every scoreboard,
// for every board — so the index *is* the hand's identity, and no score
// needs to carry its cards alongside.
namespace HandTable {
constexpr size_t COUNT = 1326; // C(52,2)

constexpr size_t indexFromDense(int a, int b) noexcept {
  if (a > b) {
    int t = a;
    a = b;
    b = t;
  }
  return size_t(a) * CARD_COUNT - size_t(a) * size_t(a + 1) / 2 +
         size_t(b - a - 1);
}

// Built once on first use; thread-safe static initialization.
inline const std::array<u64, COUNT> &masks() {
  static const std::array<u64, COUNT> table = [] {
    std::array<u64, COUNT> t{};
    for (int a = 0; a < CARD_COUNT; ++a)
      for (int b = a + 1; b < CARD_COUNT; ++b)
        t[indexFromDense(a, b)] = (u64(1) << fromDense(a).getCode()) |
                                  (u64(1) << fromDense(b).getCode());
    return t;
  }();
  return table;
}

// For each dense card index, the 51 hand indices containing that card.
// Runout-independent, so the set of hands colliding with a given hand is
// known without any search.
inline const std::array<std::array<uint16_t, CARD_COUNT - 1>, CARD_COUNT> &
byCard() {
  static const auto table = [] {
    std::array<std::array<uint16_t, CARD_COUNT - 1>, CARD_COUNT> t{};
    std::array<size_t, CARD_COUNT> fill{};
    for (int a = 0; a < CARD_COUNT; ++a)
      for (int b = a + 1; b < CARD_COUNT; ++b) {
        const uint16_t idx = uint16_t(indexFromDense(a, b));
        t[a][fill[a]++] = idx;
        t[b][fill[b]++] = idx;
      }
    return t;
  }();
  return table;
}

inline u64 mask(size_t handIdx) {
  assert(handIdx < COUNT);
  return masks()[handIdx];
}

inline size_t index(u64 handMask) {
  assert(std::popcount(handMask) == 2);
  const int lo = std::countr_zero(handMask);
  const int hi = 63 - std::countl_zero(handMask);
  return indexFromDense(denseFromCode(lo), denseFromCode(hi));
}

inline size_t index(Card a, Card b) {
  assert(a != b);
  return indexFromDense(denseIndex(a), denseIndex(b));
}

inline std::array<Card, 2> cards(size_t handIdx) {
  const u64 m = mask(handIdx);
  return {Card(uint8_t(std::countr_zero(m))),
          Card(uint8_t(63 - std::countl_zero(m)))};
}
} // namespace HandTable

// Thrown only at the I/O boundary, never inside the counting loops.
class InvalidHandError : public std::runtime_error {
public:
  using std::runtime_error::runtime_error;
};

inline std::string cardToString(Card c) {
  static const char *RANKS = "23456789TJQKA";
  static const char *SUITS = "shdc";
  std::string out;
  out += RANKS[static_cast<int>(c.rank()) - 1];
  out += SUITS[static_cast<int>(c.suit())];
  return out;
}
inline std::string cardToString(uint8_t code) {
  return cardToString(Card(code));
}

inline std::string handToString(size_t handIdx) {
  std::string out;
  for (Card x : HandTable::cards(handIdx))
    out += cardToString(x);
  return out;
}

// ─── ScoreBoard ─────────────────────────────────────────────────────────
// Built once per board — per board, not per street: the table depends on
// the actual cards, and there are 22100 distinct flops.
//
// Hero-agnostic: for every runout completing the board, the score of
// *every* hand, all on one common scale. No player is privileged; "mine"
// only exists at query time, as whichever hand index you ask about.
//
// Layout: scores_[runIdx * HandTable::COUNT + handIdx] — runout-major, so
// a whole runout's row is contiguous. Cells whose hand collides with
// board|runout hold INVALID_SCORE rather than being compacted away:
// keeping the grid dense and the hand index runout-independent is worth
// the ~18% waste.
//
// Size: flop 1176 runs x 1326 hands = 12.5 MB and ~1.27M evaluateHand
// calls to fill; turn 0.5 MB; river 10 KB.
class ScoreBoard {
public:
  // 0 is safe as "no score": packscore always writes rank >= 1 into cells
  // 0..4, so no real hand can encode to 0. Deliberately not ~0: scores are
  // compared as unsigned, and an all-ones sentinel would make every dead
  // cell the unbeatable hand — and would sort to the top of a row, right
  // where the best hands live. 0 sinks harmlessly to the bottom.
  static constexpr u64 INVALID_SCORE = 0;

  explicit ScoreBoard(std::span<const Card> board);

  size_t boardSize() const noexcept { return boardSize_; }
  size_t runCount() const noexcept { return runMasks_.size(); }
  u64 boardMask() const noexcept { return boardMask_; }

  u64 runMask(size_t runIdx) const noexcept {
    assert(runIdx < runMasks_.size());
    return runMasks_[runIdx];
  }
  u64 fullBoardMask(size_t runIdx) const noexcept {
    return boardMask_ | runMask(runIdx);
  }

  // The plain accessor. Returns INVALID_SCORE when the hand collides with
  // board|runout, so a scan reads:
  //   const u64 s = sb.score(r, h);
  //   if (s == ScoreBoard::INVALID_SCORE) continue;
  u64 score(size_t runIdx, size_t handIdx) const noexcept {
    assert(runIdx < runMasks_.size() && handIdx < HandTable::COUNT);
    return scores_[runIdx * HandTable::COUNT + handIdx];
  }
  bool valid(size_t runIdx, size_t handIdx) const noexcept {
    return score(runIdx, handIdx) != INVALID_SCORE;
  }

  // Same, but also rejects hands sharing a card with `myHand`. The board
  // has no idea which hand is mine, so that collision has to come in as a
  // parameter — it is not baked into the table.
  u64 scoreVs(size_t runIdx, size_t handIdx, size_t myHand) const noexcept {
    const u64 s = score(runIdx, handIdx);
    if (s == INVALID_SCORE)
      return INVALID_SCORE;
    if (HandTable::mask(handIdx) & HandTable::mask(myHand))
      return INVALID_SCORE;
    return s;
  }

  // Boundary helpers: they throw, so keep them out of the loops. Where a
  // hand enters the system — parsed input, a dealt hand — validation is
  // per-entry, not per-access.
  u64 scoreChecked(size_t runIdx, size_t handIdx) const;
  u64 scoreHero(size_t runIdx, size_t handIdx, size_t myHand) const;

private:
  size_t boardSize_;
  u64 boardMask_;
  std::vector<u64> runMasks_;
  std::vector<u64> scores_;
};

inline ScoreBoard::ScoreBoard(std::span<const Card> board)
    : boardSize_(board.size()), boardMask_(0) {
  // Preflop (M=0) would need C(52,5) x 1326 x 8B ~ 27 GB: it has to be
  // sampled, not tabulated. Rejected up front rather than left to die on
  // allocation.
  assert(board.size() >= 3 && board.size() <= 5);

  for (Card c : board)
    boardMask_ |= u64(1) << c.getCode();
  assert(std::popcount(boardMask_) == static_cast<int>(board.size()));

  const int turns = 5 - static_cast<int>(board.size());
  const u64 deck = fullDeckMask() & ~boardMask_;

  // River: exactly one runout, the empty one. moveUp returns NO_COMBO for
  // cardCount == 0, so the loop below cannot express this case.
  if (turns == 0) {
    runMasks_.push_back(0);
  } else {
    u64 run = lowestBits(deck, turns);
    do {
      runMasks_.push_back(run);
      run = moveUp(deck, run, turns);
    } while (run != NO_COMBO);
  }
  assert(runMasks_.size() ==
         size_t(binomial(CARD_COUNT - static_cast<int>(board.size()), turns)));

  scores_.assign(runMasks_.size() * HandTable::COUNT, INVALID_SCORE);
  const auto &hands = HandTable::masks();
  for (size_t r = 0; r < runMasks_.size(); ++r) {
    const u64 full = boardMask_ | runMasks_[r];
    u64 *row = scores_.data() + r * HandTable::COUNT;
    for (size_t h = 0; h < HandTable::COUNT; ++h) {
      if (hands[h] & full)
        continue; // collision: stays INVALID_SCORE
      row[h] = evaluateHand(full, hands[h]);
    }
  }
}

inline u64 ScoreBoard::scoreChecked(size_t runIdx, size_t handIdx) const {
  if (runIdx >= runCount())
    throw std::out_of_range("ScoreBoard: runIdx " + std::to_string(runIdx) +
                            " >= runCount " + std::to_string(runCount()));
  if (handIdx >= HandTable::COUNT)
    throw std::out_of_range("ScoreBoard: handIdx " + std::to_string(handIdx) +
                            " >= " + std::to_string(HandTable::COUNT));
  const u64 s = score(runIdx, handIdx);
  if (s == INVALID_SCORE)
    throw InvalidHandError("hand " + handToString(handIdx) +
                           " shares a card with the board+runout at runIdx " +
                           std::to_string(runIdx));
  return s;
}

inline u64 ScoreBoard::scoreHero(size_t runIdx, size_t handIdx,
                                 size_t myHand) const {
  if (myHand >= HandTable::COUNT)
    throw std::out_of_range("ScoreBoard: myHand " + std::to_string(myHand) +
                            " >= " + std::to_string(HandTable::COUNT));
  if (score(runIdx, myHand) == INVALID_SCORE)
    throw InvalidHandError("hero hand " + handToString(myHand) +
                           " shares a card with the board+runout at runIdx " +
                           std::to_string(runIdx));
  if (handIdx == myHand)
    throw InvalidHandError("hand " + handToString(handIdx) +
                           " is the hero's own hand");
  const u64 s = scoreChecked(runIdx, handIdx);
  if (HandTable::mask(handIdx) & HandTable::mask(myHand))
    throw InvalidHandError("hand " + handToString(handIdx) +
                           " shares a card with hero's " +
                           handToString(myHand));
  return s;
}

// ─── EquityBoard ────────────────────────────────────────────────────────
// The exact answer, precomputed. For every (runout, hand) cell it stores
// how many hands that hand BEATS and TIES — already corrected for the ~91
// hands sharing a card with it. Querying is two array reads: no loop, no
// binary search, no pointer back to the ScoreBoard.
//
// The correction is the whole point. Counting "hands below me" over the
// runout's ladder is easy, but the ladder holds every hand legal on the
// board, including the 91 that hold one of my own cards. Subtracting them
// costs 91 scattered lookups; done per query that dominates everything,
// done once per cell at build it disappears. Measured on a flop: 0.021 ms
// per hand instead of 0.534 ms, for the same 8.4 MB.
//
// Also keeps the inverse map rank -> hand, which pure scores cannot give
// back once sorted: needed to draw an opponent by hand strength ("give me
// something in the top 30% here") rather than by identity.
class EquityBoard {
public:
  // A completed board uses 5 cards, so every runout leaves C(47,2) live
  // hands; remove hero's two and C(45,2) remain to actually play against.
  static constexpr size_t ROW = 1081;
  static constexpr size_t FIELD = 990;
  // 1080 is the largest real count, so 0xFFFF can never be one.
  static constexpr uint16_t DEAD = 0xFFFF;

  explicit EquityBoard(const ScoreBoard &sb);

  size_t runCount() const noexcept { return runCount_; }

  struct Tally {
    size_t win = 0, lose = 0, tie = 0;
    size_t total() const noexcept { return win + lose + tie; }
    double equity() const noexcept {
      const size_t n = total();
      return n ? (win + 0.5 * tie) / double(n) : 0.0;
    }
  };

  // False when this runout consumes one of my own cards.
  bool alive(size_t runIdx, size_t myHand) const noexcept {
    assert(runIdx < runCount_ && myHand < HandTable::COUNT);
    return win_[runIdx * HandTable::COUNT + myHand] != DEAD;
  }

  // Exact counts against every hand `myHand` can legally face here.
  // All-zero on a dead cell.
  Tally tally(size_t runIdx, size_t myHand) const noexcept {
    Tally t;
    const size_t i = runIdx * HandTable::COUNT + myHand;
    assert(runIdx < runCount_ && myHand < HandTable::COUNT);
    const uint16_t w = win_[i];
    if (w == DEAD)
      return t;
    t.win = w;
    t.tie = tie_[i];
    t.lose = FIELD - t.win - t.tie;
    return t;
  }

  // Summed over every runout this hand survives — the full exact equity.
  Tally tallyAll(size_t myHand) const noexcept {
    Tally acc;
    for (size_t r = 0; r < runCount_; ++r) {
      const Tally t = tally(r, myHand);
      acc.win += t.win;
      acc.lose += t.lose;
      acc.tie += t.tie;
    }
    return acc;
  }

  // Rank 0 = weakest hand on this runout, ROW-1 = strongest.
  size_t handAtRank(size_t runIdx, size_t k) const noexcept {
    assert(runIdx < runCount_ && k < ROW);
    return byRank_[runIdx * ROW + k];
  }

  size_t bytes() const noexcept {
    return (win_.size() + tie_.size() + byRank_.size()) * sizeof(uint16_t);
  }

private:
  size_t runCount_;
  std::vector<uint16_t> win_, tie_, byRank_;
};

inline EquityBoard::EquityBoard(const ScoreBoard &sb)
    : runCount_(sb.runCount()), win_(sb.runCount() * HandTable::COUNT, DEAD),
      tie_(sb.runCount() * HandTable::COUNT, 0),
      byRank_(sb.runCount() * ROW, 0) {
  std::vector<std::pair<u64, uint16_t>> row;
  row.reserve(ROW);
  const auto &lists = HandTable::byCard();

  for (size_t r = 0; r < runCount_; ++r) {
    row.clear();
    for (size_t h = 0; h < HandTable::COUNT; ++h) {
      const u64 s = sb.score(r, h);
      if (s != ScoreBoard::INVALID_SCORE)
        row.emplace_back(s, uint16_t(h));
    }
    assert(row.size() == ROW); // every runout leaves exactly C(47,2)
    std::sort(row.begin(), row.end(),
              [](const auto &a, const auto &b) { return a.first < b.first; });

    uint16_t *r2h = byRank_.data() + r * ROW;
    for (size_t k = 0; k < ROW; ++k)
      r2h[k] = row[k].second;

    // Dense rank over the full ladder: every hand in a tied run gets the
    // same "strictly below" count and the size of its own run.
    const size_t base = r * HandTable::COUNT;
    size_t k = 0;
    while (k < ROW) {
      size_t j = k;
      while (j < ROW && row[j].first == row[k].first)
        ++j;
      for (size_t m = k; m < j; ++m) {
        win_[base + row[m].second] = uint16_t(k);
        tie_[base + row[m].second] = uint16_t(j - k);
      }
      k = j;
    }

    // Now take out, for each hand, the hands holding one of its own cards.
    // At most 101 candidates (51 per card, less the own hand counted
    // twice); ~10 of those already failed the board collision and never
    // entered the ladder. The hand itself leaves its own tie run here.
    for (size_t m = 0; m < ROW; ++m) {
      const size_t h = row[m].second;
      const u64 my = row[m].first;
      const auto myCards = HandTable::cards(h);
      uint16_t w = win_[base + h], t = tie_[base + h];
      for (int i = 0; i < 2; ++i)
        for (uint16_t g : lists[denseIndex(myCards[i])]) {
          if (i == 1 && size_t(g) == h)
            continue; // already removed through the other card
          const u64 s = sb.score(r, g);
          if (s == ScoreBoard::INVALID_SCORE)
            continue; // never entered the ladder
          if (s < my)
            --w;
          else if (s == my)
            --t;
        }
      win_[base + h] = w;
      tie_[base + h] = t;
      assert(size_t(w) + size_t(t) <= FIELD);
    }
  }
}
