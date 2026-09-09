// test_equity_compare.cpp
// Quick sanity check: naive independence approximation vs Monte Carlo,
// across board depth and player count. Build standalone:
//   g++ -std=c++20 -O2 test_equity_compare.cpp -o test_equity_compare
#include "scoreBoardGenerator.hpp"
#include "stats.hpp"
#include <cstdio>
#include <cmath>

// Heads-up win-share for myHand, aggregated over every runout of sb.
// This is the "beat one opponent" building block naive^(N-1) is based on.
static double headsUpValue(const ScoreBoard &sb, size_t myHand) {
  double win = 0, tie = 0, total = 0;
  for (size_t r = 0; r < sb.runCount(); ++r) {
    const u64 mine = sb.score(r, myHand);
    if (mine == ScoreBoard::INVALID_SCORE)
      continue;
    for (size_t h = 0; h < HandTable::COUNT; ++h) {
      const u64 s = sb.scoreVs(r, h, myHand);
      if (s == ScoreBoard::INVALID_SCORE)
        continue;
      if (mine > s) win += 1;
      else if (mine == s) tie += 1;
      total += 1;
    }
  }
  return total > 0 ? (win + 0.5 * tie) / total : 0.0;
}

static Equity naiveEquity(double huValue, int players) {
  const double p = std::pow(huValue, players - 1);
  return Equity{p, 0.0, 1.0 - p}; // naive formula has no real tie model
}

static void printRow(const char *label, const Equity &e) {
  std::printf("  %-6s win=%.4f tie=%.4f lose=%.4f\n", label, e.win, e.tie, e.lose);
}

static void compareLevel(const char *streetName, const ScoreBoard &sb,
                          size_t myHand, int players, size_t samples) {
  const double hu = headsUpValue(sb, myHand);
  const Equity naive = naiveEquity(hu, players);
  const Equity mc = monteCarlo(sb, myHand, players, samples);

  std::printf("%s (players=%d):\n", streetName, players);
  printRow("naive", naive);
  printRow("mc", mc);
  std::printf("  delta  win=%+.4f tie=%+.4f lose=%+.4f\n\n",
              mc.win - naive.win, mc.tie - naive.tie, mc.lose - naive.lose);
}

int main() {
  // 3 boards to probe where the naive approximation is expected to break:
  // dry (naive should track closely), paired (concentrated outs),
  // monotone (concentrated flush outs).
  struct BoardCase {
    const char *name;
    std::array<Card, 3> flop;
  };
  const std::array<BoardCase, 3> cases = {{
      {"dry",      {Card(Rank::Two, Suit::S), Card(Rank::Seven, Suit::H), Card(Rank::King, Suit::C)}},
      {"paired",   {Card(Rank::Eight, Suit::S), Card(Rank::Eight, Suit::H), Card(Rank::King, Suit::C)}},
      {"monotone", {Card(Rank::Two, Suit::S), Card(Rank::Seven, Suit::S), Card(Rank::King, Suit::S)}},
  }};

  const size_t myHand = HandTable::index(Card(Rank::Ace, Suit::D),
                                          Card(Rank::Ace, Suit::C));
  const int players = 4;
  const size_t samples = 200000;

  for (const auto &c : cases) {
    std::printf("=== %s board ===\n", c.name);
    StratScoreBoard strat(c.flop);
    compareLevel("flop", strat.flop(), myHand, players, samples);
    compareLevel("turn", strat.turn(), myHand, players, samples);
    compareLevel("river", strat.river(), myHand, players, samples);
  }
  return 0;
}