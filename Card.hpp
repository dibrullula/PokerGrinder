#pragma once
#include "masking.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cassert>
#include <cstdint>
using u64 = uint64_t;
enum class Rank {
  Two = 1,
  Three = 2,
  Four = 3,
  Five = 4,
  Six = 5,
  Seven = 6,
  Eight = 7,
  Nine = 8,
  Ten = 9,
  Jack = 10,
  Queen = 11,
  King = 12,
  Ace = 13
};
constexpr Rank &operator++(Rank &r) noexcept {
  if (r == Rank::Ace) {
    r = Rank::Two;
    return r;
  }
  r = Rank(static_cast<int>(r) + 1);
  return r;
}
enum class Suit { S = 0, H = 1, D = 2, C = 3 };
class Card {
  uint8_t cardCode;

public:
  static constexpr bool isValid(uint8_t code) noexcept {
    return (code & 0xF) <= static_cast<uint8_t>(Rank::Ace) &&
           (code & 0xF) >= static_cast<uint8_t>(Rank::Two) &&
           (code >> 4) <= static_cast<uint8_t>(Suit::C) &&
           (code >> 4) >= static_cast<uint8_t>(Suit::S);
  }
  constexpr Card() : cardCode(0xFF) {}
  constexpr Card(Rank r, Suit s) noexcept
      : cardCode(static_cast<uint8_t>(s) * 16 + static_cast<uint8_t>(r)) {
    assert(isValid(cardCode));
  }
  constexpr Card(uint8_t code) noexcept : cardCode(code) {
    assert(isValid(code));
  }
  constexpr Rank rank() const noexcept { return Rank(cardCode & 0xF); }

  constexpr Suit suit() const noexcept { return Suit(cardCode >> 4); }
  constexpr uint8_t getCode() const noexcept { return cardCode; }
  constexpr bool operator<(const Card &other) const noexcept {
    return cardCode < other.cardCode;
  }
  constexpr bool operator>(const Card &other) const noexcept {
    return cardCode > other.cardCode;
  }
  constexpr bool operator==(const Card &other) const noexcept {
    return cardCode == other.cardCode;
  }
  constexpr bool operator!=(const Card &other) const noexcept {
    return cardCode != other.cardCode;
  }
  constexpr Card &operator++() noexcept {
    if (rank() == Rank::Ace) {
      cardCode &= 0b110000;
      cardCode += Card(Rank::Two, Suit::H).getCode() -
                  Card(Rank::Two, Suit::S).getCode() + (int)Rank::Two;
      return *this;
    }
    cardCode++;
    return *this;
  }

  static constexpr std::array<Card, 52> build_deck() {
    std::array<Card, 52> deck{};
    Card it(Rank::Two, Suit::S);
    Card endCard(Rank::Ace, Suit::C);
    int i = 0;
    while (true) {
      deck[i++] = it;
      if (it == endCard) break;
      ++it;
    }
    return deck;
  }
};
const int SUIT_STEP =
    Card(Rank::Two, Suit::H).getCode() - Card(Rank::Two, Suit::S).getCode();
enum class HandCategory {
  HighCard = 0,
  Pair = 1,
  TwoPair = 2,
  Trips = 3,
  Straight = 4,
  Flush = 5,
  FullHouse = 6,
  Quads = 7,
  StraightFlush = 8
};

inline uint64_t packscore(HandCategory HandMarker, std::array<Rank, 5> ranks) {
  int newRanks[5];
  int newHandMarker = static_cast<int>(HandMarker);
  for (int i = 0; i < 5; i++) {
    newRanks[i] = static_cast<int>(ranks[i]);
  }
  return packscore(newHandMarker, newRanks);
}
inline uint64_t packscore(HandCategory HandMarker, uint16_t rankMask) {
  return packscore(static_cast<int>(HandMarker), rankMask);
}
inline int findStraightTopBit(uint16_t mask) noexcept {
  constexpr uint16_t FIVE_BITS = 0x1F;
  constexpr int HIGHEST_TOP_BIT = int(Rank::Ace) + 1;
  constexpr int LOWEST_TOP_BIT = 4;

  for (int top = HIGHEST_TOP_BIT; top >= LOWEST_TOP_BIT; --top) {
    if (((mask >> (top - 4)) & FIVE_BITS) == FIVE_BITS)
      return top;
  }
  return -1;
}
inline Rank &StraightDec(Rank &r) {
  if (r == Rank::Two) {
    r = Rank::Ace;
    return r;
  }
  r = Rank(static_cast<int>(r) - 1);
  return r;
}
inline std::array<Rank, 5> buildStraight(Rank topRank) {
  std::array<Rank, 5> bestHand;
  Rank r = topRank;
  StraightDec(r);
  for (int i = 0; i < 5; i++) {
    bestHand[i] = r;
    StraightDec(r);
  }
  return bestHand;
}
inline u64 evaluateHand(const std::array<Card, 5> board,
                        const std::array<Card, 2> hole) {
  // initializing variables
  const int totalRanks = 14;
  int countRank[14] = {0};
  int countSuit[4] = {0};
  std::array<Card, 7> totalCards = {board[0], board[1], board[2], board[3],
                                    board[4], hole[0],  hole[1]};
  bool flush = false;
  Suit flushSuit = Suit(0);
  int maxRankFreq = 0;
  for (auto &x : totalCards) {
    countRank[static_cast<int>(x.rank())]++;
    if (countRank[static_cast<int>(x.rank())] > maxRankFreq) {
      maxRankFreq = countRank[static_cast<int>(x.rank())];
    }
    countSuit[static_cast<int>(x.suit())]++;
    if (countSuit[static_cast<int>(x.suit())] >= 5) {
      flush = true;
      flushSuit = x.suit();
    }
  }
  // initialize rankFreq (for quads, trips, and pairs)
  std::pair<Rank, int> rankFreq[7];
  for (int i = 0; i < 7; i++) {
    rankFreq[i].second = 0;
  }
  int j = 0;
  for (int i = 0; i < totalRanks; i++) {
    if (countRank[i] > 0) {
      rankFreq[j] = std::make_pair(Rank(i), countRank[i]);
      j++;
    }
  }
  std::sort(rankFreq, rankFreq + j,
            [&](std::pair<Rank, int> a, std::pair<Rank, int> b) {
              if (a.second != b.second)
                return a.second > b.second;
              return a.first > b.first;
            });

  HandCategory handMarker;
  std::array<Rank, 5> bestHand;
  // order: of checking: straight flush, flush, straight, quads, full house,
  // trips, two pair, pair, high card; flush and straight eliminate the
  // posssibility of quads and full.
  if (flush == true) {
    // check for a straight
    uint16_t rankMask = 0;
    for (auto &x : totalCards) {
      if (x.suit() == flushSuit)
        rankMask |= (1u << (static_cast<int>(x.rank()) + 1));
      if (x.suit() == flushSuit && x.rank() == Rank::Ace)
        rankMask |= 2u; // bit 1 = Ace-low (adjacent to Two at bit 2)
    }
    int topBit = findStraightTopBit(rankMask);
    if (topBit != -1) {
      handMarker = HandCategory::StraightFlush;
      bestHand = buildStraight(Rank(topBit));
      return packscore(handMarker, bestHand);
    }
    // buildFlush
    handMarker = HandCategory::Flush;
    std::sort(totalCards.begin(), totalCards.end(),
              [](const Card &a, const Card &b) { return a.rank() > b.rank(); });
    int i = 0, j = 0;
    while (j < 5) {
      if (totalCards[i].suit() == flushSuit) {
        bestHand[j] = totalCards[i].rank();
        j++;
      }
      i++;
    }
    return packscore(handMarker, bestHand);
  }
  // straight
  uint16_t rankMask = 0;
  for (auto &x : totalCards) {
    rankMask |= (1u << (static_cast<int>(x.rank()) + 1));
    if (x.rank() == Rank::Ace)
      rankMask |= 2u; // bit 1 = Ace-low (adjacent to Two at bit 2)
  }
  int topBit = findStraightTopBit(rankMask);
  if (topBit != -1) {
    handMarker = HandCategory::Straight;
    bestHand = buildStraight(Rank(topBit));
    return packscore(handMarker, bestHand);
  }
  // quads
  if (maxRankFreq >= 3) {
    if (rankFreq[0].second == 4) {
      handMarker = HandCategory::Quads;
      Rank pokerRank = rankFreq[0].first;
      std::array<Rank, 5> bestHand = {pokerRank, pokerRank, pokerRank,
                                      pokerRank, Rank::Two};
      Rank companionCard;
      if (rankFreq[1].second < 3)
        companionCard = std::max(rankFreq[1].first, rankFreq[2].first);
      else
        companionCard = rankFreq[1].first;
      bestHand[4] = companionCard;
      return packscore(handMarker, bestHand);
    }
    // full house
    if (rankFreq[0].second == 3 && rankFreq[1].second >= 2) {
      handMarker = HandCategory::FullHouse;
      Rank leadingTrip = rankFreq[0].first;
      Rank suppPair = rankFreq[1].first;
      std::array<Rank, 5> bestHand = {leadingTrip, leadingTrip, leadingTrip,
                                      suppPair, suppPair};
      return packscore(handMarker, bestHand);
    }
    // trips
    if (rankFreq[0].second == 3) {
      handMarker = HandCategory::Trips;
      Rank leadingTrip = rankFreq[0].first;
      std::array<Rank, 5> bestHand = {leadingTrip, leadingTrip, leadingTrip,
                                      rankFreq[1].first, rankFreq[2].first};
      return packscore(handMarker, bestHand);
    }
  }
  // two pair
  if (rankFreq[0].second == 2 && rankFreq[1].second == 2) {
    handMarker = HandCategory::TwoPair;
    Rank leadingPair = rankFreq[0].first;
    Rank suppPair = rankFreq[1].first;
    bestHand = {leadingPair, leadingPair, suppPair, suppPair,
                rankFreq[2].first};
    return packscore(handMarker, bestHand);
  }
  // pair
  if (rankFreq[0].second == 2) {
    handMarker = HandCategory::Pair;
    Rank leadingPair = rankFreq[0].first;
    bestHand = {leadingPair, leadingPair, rankFreq[1].first, rankFreq[2].first,
                rankFreq[3].first};
    return packscore(handMarker, bestHand);
  }
  // high card
  handMarker = HandCategory::HighCard;
  bestHand = {rankFreq[0].first, rankFreq[1].first, rankFreq[2].first,
              rankFreq[3].first, rankFreq[4].first};
  return packscore(handMarker, bestHand);
}
// bitmasking version. Board and hole are bitmasks of cards.
inline uint16_t getBestRank(u64 cards) {
  int topBit = 63 - std::countl_zero(cards);
  return topBit % SUIT_STEP;
}
inline uint16_t getBestRankPop(u64 &cards) {
  uint16_t bestRank = getBestRank(cards);
  cards ^= (u64(1) << (63 - std::countl_zero(cards)));
  return bestRank;
}
inline u64 evaluateHand(u64 board, u64 hole) {
  int cardCount = std::popcount(board) + std::popcount(hole);
  assert(cardCount >= 5 && cardCount <= 7);
  u64 totalCards = board | hole;
  u64 collapsCombos = 0;
  const int totalRanks = 13;
  uint16_t collapsetoRank = 0;
  const u64 rankWindow = (u64(1) << 0) | (u64(1) << SUIT_STEP) |
                         (u64(1) << (2 * SUIT_STEP)) |
                         (u64(1) << (3 * SUIT_STEP));
  for (int ri = static_cast<int>(Rank::Two); ri <= static_cast<int>(Rank::Ace);
       ++ri) {
    switch (std::popcount(totalCards & (rankWindow << ri))) {
    case 1:
      collapsCombos |= (u64(1) << ri);
      collapsetoRank |= (1 << ri);
      break;
    case 2:
      collapsCombos |= (u64(1) << (ri + SUIT_STEP));
      collapsetoRank |= (1 << ri);
      break;
    case 3:
      collapsCombos |= (u64(1) << (ri + 2 * SUIT_STEP));
      collapsetoRank |= (1 << ri);
      break;
    case 4:
      collapsCombos |= (u64(1) << (ri + 3 * SUIT_STEP));
      collapsetoRank |= (1 << ri);
      break;
    };
  }
  const u64 flushWindow = (u64(1) << SUIT_STEP) - 1;
  u64 isFlush = 0;
  Suit flushSuit = Suit::S;
  for (int i = 0; i < 4; i++) {
    if (std::popcount(totalCards & (flushWindow << (SUIT_STEP * i))) >= 5) {
      isFlush = totalCards & (flushWindow << SUIT_STEP * i);
      flushSuit = Suit(i);
      break;
    }
  }
  // hand detection
  // straight flush
  std::array<Rank, 5> bestHand;
  if (isFlush != 0) {
    uint16_t flushRankMask = isFlush >> SUIT_STEP * (int)flushSuit;
    // findStraightTopBit/buildStraight expect bit (rank+1), with Ace-low at
    // bit 1; flushRankMask uses bit (rank) directly, so shift into a
    // scratch mask rather than mutating flushRankMask (which packscore
    // below still needs in its original, direct convention).
    uint16_t straightMask = uint16_t(flushRankMask << 1);
    if (flushRankMask & (1 << (int)Rank::Ace)) {
      straightMask |= (1 << 1);
    }
    int topBit = findStraightTopBit(straightMask);
    if (topBit != -1) {
      HandCategory handMarker = HandCategory::StraightFlush;
      bestHand = buildStraight(Rank(topBit));
      return packscore(handMarker, bestHand);
    }
    HandCategory handMarker = HandCategory::Flush;
    int totSuit = std::popcount(flushRankMask);
    while (totSuit > 5) {
      int lowestBit = std::countr_zero(flushRankMask);
      flushRankMask ^= (1 << lowestBit);
      totSuit--;
    }
    return packscore(handMarker, flushRankMask);
  }
  // straight detection: straight means no full/no quads.
  // collapsetoRank stays in direct-rank form (bit == rank value) since
  // getBestRank(collapsetoRank) below (for quads' companion card) also
  // expects that convention, so shift into a scratch mask here too.
  {
    uint16_t straightMask = uint16_t(collapsetoRank << 1);
    if (collapsetoRank & (1 << (int)Rank::Ace)) {
      straightMask |= (1 << 1);
    }
    int topBit = findStraightTopBit(straightMask);
    if (topBit != -1) {
      HandCategory handMarker = HandCategory::Straight;
      bestHand = buildStraight(Rank(topBit));
      return packscore(handMarker, bestHand);
    }
  }
  int comboDet = 4 - std::countl_zero(collapsCombos) / SUIT_STEP;
  if (comboDet == 4) {
    HandCategory handMarker = HandCategory::Quads;
    int pokerRank = getBestRankPop(collapsCombos);
    // collapsetoRank has a bit set for every rank present regardless of
    // count, including the quad's own rank — exclude it before picking
    // the best kicker.
    u64 kickerMask = collapsetoRank & ~uint16_t(1 << pokerRank);
    int companionCard = getBestRank(kickerMask);
    bestHand = {Rank(pokerRank), Rank(pokerRank), Rank(pokerRank),
                Rank(pokerRank), Rank(companionCard)};
    return packscore(handMarker, bestHand);
  }
  if (comboDet == 3) {
    // fullHouse, trips
    int leadingTrip = getBestRankPop(collapsCombos);
    comboDet = 4 - std::countl_zero(collapsCombos) / SUIT_STEP;
    if (comboDet >= 2) {
      HandCategory handMarker = HandCategory::FullHouse;
      int suppPair = getBestRankPop(collapsCombos);
      // edge case: two trips and a pair
      if (63 - std::countl_zero(collapsCombos) > SUIT_STEP) {
        int suppPair2 = getBestRank(collapsCombos);
        suppPair = std::max(suppPair, suppPair2);
      }
      bestHand = {Rank(leadingTrip), Rank(leadingTrip), Rank(leadingTrip),
                  Rank(suppPair), Rank(suppPair)};
      return packscore(handMarker, bestHand);
    }
    HandCategory handMarker = HandCategory::Trips;

    int companionCard1 = getBestRankPop(collapsCombos);
    int companionCard2 = getBestRankPop(collapsCombos);
    bestHand = {Rank(leadingTrip), Rank(leadingTrip), Rank(leadingTrip),
                Rank(companionCard1), Rank(companionCard2)};
    return packscore(handMarker, bestHand);
  }
  if (comboDet == 2) {
    int leadPair = getBestRankPop(collapsCombos);
    comboDet = 4 - std::countl_zero(collapsCombos) / SUIT_STEP;
    if (comboDet >= 2) {
      HandCategory handMarker = HandCategory::TwoPair;
      int suppPair = getBestRankPop(collapsCombos);
      int companionCard = getBestRank(collapsCombos);
      bestHand = {Rank(leadPair), Rank(leadPair), Rank(suppPair),
                  Rank(suppPair), Rank(companionCard)};
      return packscore(handMarker, bestHand);
    }
    HandCategory handMarker = HandCategory::Pair;
    int companionCard1 = getBestRankPop(collapsCombos);
    int companionCard2 = getBestRankPop(collapsCombos);
    int companionCard3 = getBestRank(collapsCombos);
    bestHand = {Rank(leadPair), Rank(leadPair), Rank(companionCard1),
                Rank(companionCard2), Rank(companionCard3)};
    return packscore(handMarker, bestHand);
  }
  HandCategory handMarker = HandCategory::HighCard;
  uint16_t bestRankMask = 0;
  for (int i = 0; i < 5; i++) {
    int bestCard = getBestRankPop(collapsCombos);
    bestRankMask |= (1 << bestCard);
  }
  return packscore(handMarker, bestRankMask);
}