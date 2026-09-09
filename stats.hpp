#pragma once
#include "scoreBoardGenerator.hpp"
#include<cmath>
#include<vector>
#include<random>
using u64 = uint64_t;
struct Equity {
  double win = -1, tie = -1, lose = -1; 
};
const Equity operator+(const Equity &a, const Equity &b) {
  Equity c;
  c.win = a.win + b.win;
  c.tie = a.tie + b.tie;
  c.lose = a.lose + b.lose;
  return c;
}
const Equity operator/(const Equity &a, const double &b) {
  Equity c;
  c.win = a.win / b;
  c.tie = a.tie / b;
  c.lose = a.lose / b;
  return c;
}
struct stratEquity{
  Equity flopEq;
  Equity turnEq;
  Equity riverEq;
};
inline Equity runEquity(const ScoreBoard &sb, const std::array<double, HandTable::COUNT> &range, size_t handIdx, size_t runIdx, int N_Players){
  double winP = 0; double tieP = 0; double loseP = 0, totalP = 0; 
  const int lengthsb = HandTable::COUNT; 
  u64 scoreVs; 
  const u64 myScore = sb.score(runIdx, handIdx);
  for(size_t handVs = 0; handVs < lengthsb; handVs++){
    scoreVs = sb.scoreVs(runIdx, handVs, handIdx);
    if(scoreVs == ScoreBoard::INVALID_SCORE) continue;
    if(myScore > scoreVs) winP += range[handVs];
    else if(myScore == scoreVs) tieP += range[handVs];
    else loseP += range[handVs];
    totalP += range[handVs];
  }
  Equity eq;
  eq.win = pow(winP / totalP, N_Players - 1);
  eq.tie = pow(tieP / totalP, N_Players - 1);
  eq.lose = 1 - eq.win - eq.tie;
  return eq;
}
inline stratEquity stratifiedEquity(const StratScoreBoard &sb, u64 myHand, u64 deck, int NPlayers, std::array<double, HandTable::COUNT> &range){
  stratEquity e = {0};
  if(sb.hasFlop()){
      e.flopEq = runEquity(sb.flop(), range, HandTable::index(myHand), 0, NPlayers);
    }
  if(sb.hasTurn()){
    size_t sbLength = sb.turn().runCount();
    double totalEq = 0; 
    for(size_t runIdx = 0; runIdx < sbLength; runIdx++){
      if(sb.turn().score(runIdx, HandTable::index(myHand)) == ScoreBoard::INVALID_SCORE) continue;
      e.turnEq = e.turnEq + runEquity(sb.turn(), range, HandTable::index(myHand), runIdx, NPlayers);
      totalEq += 1; 
    }
    e.turnEq = e.turnEq / totalEq;
  }
  //always have river, so no need to check if it exists
  size_t sbLength = sb.river().runCount();
  double totalEq = 0; 
  for(size_t runIdx = 0; runIdx < sbLength; runIdx++){
    if(sb.river().score(runIdx, HandTable::index(myHand)) == ScoreBoard::INVALID_SCORE) continue;
    e.riverEq = e.riverEq + runEquity(sb.river(), range, HandTable::index(myHand), runIdx, NPlayers);
    totalEq += 1; 
  }
  e.riverEq = e.riverEq / totalEq;
  
  return e; 
}
inline Equity naiveEquity(const StratScoreBoard &sb, size_t myHand, int players, std::array<double, HandTable::COUNT> &range){
  return stratifiedEquity(sb, myHand, 0, players, range).riverEq;
}

// Multiway equity by sampling: deal N-1 opponents uniformly from what's
// left of the deck after board+runout+hero, on a uniformly-picked live
// runout. Opponents are dealt from one shared shrinking pool per sample,
// so their overlap is reflected directly — unlike naive^(N-1).
inline Equity monteCarlo(const ScoreBoard &sb, size_t myHand, int players,
                          size_t samples, uint64_t seed = 12345) {
  assert(players >= 2);
  const u64 myMask = HandTable::mask(myHand);

  std::vector<size_t> liveRuns;
  for (size_t r = 0; r < sb.runCount(); ++r)
    if (sb.score(r, myHand) != ScoreBoard::INVALID_SCORE)
      liveRuns.push_back(r);
  if (liveRuns.empty())
    return Equity{0, 0, 0}; // hero's hand collides with every runout here

  std::mt19937_64 rng(seed);
  std::uniform_int_distribution<size_t> pickRun(0, liveRuns.size() - 1);

  size_t wins = 0, ties = 0, losses = 0;
  std::vector<int> pool;
  pool.reserve(CARD_COUNT);

  for (size_t it = 0; it < samples; ++it) {
    const size_t r = liveRuns[pickRun(rng)];
    const u64 dead = sb.fullBoardMask(r) | myMask;
    pool.clear();
    for (int d = 0; d < CARD_COUNT; ++d)
      if (!(dead & (u64(1) << fromDense(d).getCode())))
        pool.push_back(d);

    const int need = 2 * (players - 1);
    assert(int(pool.size()) >= need);
    for (int i = 0; i < need; ++i) { // partial Fisher-Yates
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
    if (beatenBy) losses++;
    else if (chops) ties++;
    else wins++;
  }
  const double n = double(samples);
  return Equity{wins / n, ties / n, losses / n};
}

// Runs monteCarlo once per street depth StratScoreBoard actually holds:
// flop (if built from a 3-card board), turn (if 3 or 4), river (always).
// Each level is an independent simulation at that depth, not nested —
// the flop number isn't built from averaging turn numbers, it's its own
// full multiway sample over all flop-complete runouts. Different seeds
// per level so the three RNG streams don't correlate.
inline stratEquity stratifiedMonteCarlo(const StratScoreBoard &strat,
                                          size_t myHand, int players,
                                          size_t samplesPerLevel,
                                          uint64_t seed = 12345) {
  stratEquity se;
  if (strat.hasFlop())
    se.flopEq = monteCarlo(strat.flop(), myHand, players, samplesPerLevel, seed);
  if (strat.hasTurn())
    se.turnEq = monteCarlo(strat.turn(), myHand, players, samplesPerLevel, seed + 1);
  se.riverEq = monteCarlo(strat.river(), myHand, players, samplesPerLevel, seed + 2);
  return se;
}
