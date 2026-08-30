// dump_equity.cpp — throwaway exploration tool
#include "Card.hpp"
#include "masking.hpp"
#include "scoreBoardGenerator.hpp"
#include <bit>

#include <cmath>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

static const char *RANK_CH = "23456789TJQKA";
static const char *SUIT_CH = "shdc";
constexpr u64 RANKS_MASK = 0x3FFE; // bits 1..13, since Rank::Two == 1
constexpr u64 FULL_DECK =
    RANKS_MASK | (RANKS_MASK << 16) | (RANKS_MASK << 32) | (RANKS_MASK << 48);

// the n lowest set bits of `deck`
inline u64 lowestN(u64 deck, int n) {
  assert(n >= 0 && std::popcount(deck) >= n);
  u64 out = 0;
  while (n-- > 0) {
    out |= deck & (~deck + 1);
    deck &= deck - 1;
  }
  return out;
}
// "Jh" -> Card
Card parseCard(const std::string &s) {
  int r = -1, u = -1;
  for (int i = 0; i < 13; ++i)
    if (RANK_CH[i] == s[0])
      r = i;
  for (int i = 0; i < 4; ++i)
    if (SUIT_CH[i] == s[1])
      u = i;
  assert(r >= 0 && u >= 0 && "bad card string");
  return Card(Rank(r + 1), Suit(u)); // Rank::Two == 1
}

std::string cardStr(int code) {
  int r = (code & 0xF) - 1; // back to 0-based
  int u = code >> 4;
  return std::string(1, RANK_CH[r]) + SUIT_CH[u];
}

std::string maskStr(u64 m) {
  std::string out;
  for (u64 d = m; d; d &= d - 1) {
    if (!out.empty())
      out += " ";
    out += cardStr(std::countr_zero(d));
  }
  return out;
}

u64 parseMask(const std::vector<std::string> &cards) {
  u64 m = 0;
  for (const auto &c : cards)
    m |= u64(1) << parseCard(c).getCode();
  return m;
}

// equity per runout for one (board, hole) pair
// summary statistics for one (board, hole) pair
struct HandStats {
  double mean = 0;
  double sd = 0;
  double pBelow50 = 0;  // P(q < 0.5)  — how often a runout leaves me behind
  double pAbove67 = 0;  // strong enough for a 3-way pot
  double pAbove83 = 0;  // strong enough for a 6-way pot
  double eqN[7] = {0};  // eqN[k] = mean(q^k), index 1..6
  double rN[7] = {0};   // rN[k] = eqN[k] / mean^k   (1.0 = independence)
  int categoryNow = -1; // HandCategory on the current board
  size_t n = 0;
};

// equity per runout, plus summary stats
HandStats analyse(u64 boardMask, u64 holeMask, int turns,
                  std::vector<double> &qOut) {
  const u64 deck = FULL_DECK & ~(boardMask | holeMask);
  qOut.clear();

  u64 runout = (turns == 0) ? 0 : lowestN(deck, turns);
  while (true) {
    const u64 fullBoard = boardMask | runout;
    const u64 mine = evaluateHand(fullBoard, holeMask);
    const u64 oppDeck = deck & ~runout;

    size_t win = 0, tie = 0, n = 0;
    for (u64 a = oppDeck; a; a &= a - 1) {
      const u64 bitA = a & (~a + 1);
      for (u64 b = a & (a - 1); b; b &= b - 1) {
        const u64 opp = bitA | (b & (~b + 1));
        const u64 theirs = evaluateHand(fullBoard, opp);
        win += (mine > theirs);
        tie += (mine == theirs);
        n++;
      }
    }
    qOut.push_back((win + 0.5 * tie) / n);

    if (turns == 0)
      break;
    runout = moveUp(deck, runout, turns);
    if (runout == NO_COMBO)
      break;
  }

  HandStats s;
  s.n = qOut.size();
  for (double v : qOut) {
    s.mean += v;
    s.pBelow50 += (v < 0.5);
    s.pAbove67 += (v > 0.67);
    s.pAbove83 += (v > 0.83);
    double p = 1.0;
    for (int k = 1; k <= 6; ++k) {
      p *= v;
      s.eqN[k] += p;
    }
  }
  s.mean /= s.n;
  s.pBelow50 /= s.n;
  s.pAbove67 /= s.n;
  s.pAbove83 /= s.n;
  for (int k = 1; k <= 6; ++k)
    s.eqN[k] /= s.n;

  for (double v : qOut)
    s.sd += (v - s.mean) * (v - s.mean);
  s.sd = std::sqrt(s.sd / s.n);

  // rN: how much the true multiway equity exceeds the independence assumption
  double m = 1.0;
  for (int k = 1; k <= 6; ++k) {
    m *= s.mean;
    s.rN[k] = (m > 1e-12) ? s.eqN[k] / m : 0.0;
  }

  // category on the CURRENT board, before any runout
  s.categoryNow = int(getCell(evaluateHand(boardMask, holeMask), 5));
  return s;
}

int main() {
  const std::vector<std::vector<std::string>> BOARDS = {
      {"Ks", "7h", "2d"}, {"Ac", "8d", "3h"}, {"Jh", "Th", "9s"},
      {"8d", "7d", "6c"}, {"Ks", "Kd", "4h"}, {"7c", "7s", "2d"},
      {"Ah", "Jh", "5h"}, {"As", "Kd", "Qh"}, {"5s", "4d", "3h"},
      {"Qs", "Js", "2h"},
  };
  const std::vector<std::vector<std::string>> HOLES = {
      {"As", "Ad"}, {"Ah", "Kh"}, {"7h", "6h"},
      {"Td", "9c"}, {"Ad", "5d"}, {"2c", "2h"},
  };

  std::ofstream fq("equity.csv");
  fq << "board,hole,runout,q\n";

  std::ofstream fs("summary.csv");
  fs << "board,hole,n,mean,sd,pBelow50,pAbove67,pAbove83,"
        "eq2,eq3,eq6,r2,r3,r6,categoryNow\n";

  std::vector<double> q;
  for (const auto &b : BOARDS) {
    const u64 boardMask = parseMask(b);
    const std::string bs = maskStr(boardMask);

    for (const auto &h : HOLES) {
      const u64 holeMask = parseMask(h);
      if (boardMask & holeMask)
        continue;

      const HandStats s = analyse(boardMask, holeMask, 5 - int(b.size()), q);
      const std::string hs = maskStr(holeMask);

      for (size_t r = 0; r < q.size(); ++r)
        fq << bs << "," << hs << "," << r << "," << q[r] << "\n";

      fs << bs << "," << hs << "," << s.n << "," << s.mean << "," << s.sd << ","
         << s.pBelow50 << "," << s.pAbove67 << "," << s.pAbove83 << ","
         << s.eqN[2] << "," << s.eqN[3] << "," << s.eqN[6] << "," << s.rN[2]
         << "," << s.rN[3] << "," << s.rN[6] << "," << s.categoryNow << "\n";

      std::cout << hs << " on " << bs << "  mean=" << s.mean << "  sd=" << s.sd
                << "  r6=" << s.rN[6] << "  cat=" << s.categoryNow << "\n";
    }
  }
  std::cout << "wrote equity.csv and summary.csv\n";
  return 0;
}