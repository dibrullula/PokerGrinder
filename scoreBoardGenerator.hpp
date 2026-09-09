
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
#include <optional>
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

  explicit ScoreBoard(std::span<const Card> board, int runCards);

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

inline ScoreBoard::ScoreBoard(std::span<const Card> board, int runCards)
    : boardSize_(board.size()), boardMask_(0) {
  // Preflop (M=0) would need C(52,5) x 1326 x 8B ~ 27 GB: it has to be
  // sampled, not tabulated. Rejected up front rather than left to die on
  // allocation.
  assert(board.size() >= 3 && board.size() <= 5);
  assert(runCards >= board.size() && runCards <= 5);

  for (Card c : board)
    boardMask_ |= u64(1) << c.getCode();
  assert(std::popcount(boardMask_) == static_cast<int>(board.size()));

  const int turns = runCards - static_cast<int>(board.size());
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


// Two ScoreBoards at coordinated depths, built from the same flop:
// one truncated at the turn (board+1, no river dealt), one complete
// (board+2, full runout). Same deck, same board — just two different
// stopping points, held side by side rather than merged into one shape.

class StratScoreBoard {
public:
  explicit StratScoreBoard(std::span<const Card> board) {
    const size_t n = board.size();
    if (n < 3 || n > 5)
      throw std::invalid_argument("StratScoreBoard: board must be size 3..5");
    if (n <= 3) flop_.emplace(board, 3);
    if (n <= 4) turn_.emplace(board, 4);
    river_.emplace(board, 5);
  }
  bool hasFlop() const noexcept { return flop_.has_value(); }
  bool hasTurn() const noexcept { return turn_.has_value(); }

  const ScoreBoard &flop() const noexcept {
    assert(flop_.has_value());  // fires here, not as silent garbage later
    return *flop_;
  }
  const ScoreBoard &turn() const noexcept {
    assert(turn_.has_value());
    return *turn_;
  }
  const ScoreBoard &river() const noexcept { return *river_; } // always present

private:
  std::optional<ScoreBoard> flop_, turn_, river_;
};