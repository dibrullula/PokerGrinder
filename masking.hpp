#pragma once
#include <cassert>
#include <cstdint>
#include <vector>

using u64 = uint64_t;

constexpr int CARD_BITS = 6;
constexpr int CELLS_MAX = 64 / CARD_BITS; // 10 celle per u64

// --- maschera di n bit ---
inline constexpr u64 mask(int bits) {
  assert(bits >= 0 && bits <= 64);
  if (bits == 64)
    return ~u64(0);
  return (u64(1) << bits) - 1; // bits==0 -> 0, senza casi speciali
}

// --- lettura/scrittura di una cella ---
inline unsigned getCell(u64 v, int pos) {
  assert(pos >= 0 && pos < CELLS_MAX);
  return unsigned((v >> (pos * CARD_BITS)) & mask(CARD_BITS));
}

inline void setCell(u64 &v, int pos, unsigned val) {
  assert(pos >= 0 && pos < CELLS_MAX);
  assert(val <= mask(CARD_BITS));
  const int shift = pos * CARD_BITS;
  v = (v & ~(mask(CARD_BITS) << shift)) | (u64(val) << shift);
}

// --- sposta il contenuto di n celle verso l'alto ---
inline u64 shiftCells(u64 v, int cells) {
  assert(cells >= 0 && cells <= CELLS_MAX);
  return (cells == CELLS_MAX) ? 0 : (v << (cells * CARD_BITS));
}

// --- impacchetta / spacchetta ---
inline u64 packCells(const std::vector<unsigned> &cells) {
  assert(cells.size() <= CELLS_MAX);
  u64 v = 0;
  for (size_t i = 0; i < cells.size(); ++i)
    setCell(v, int(i), cells[i]);
  return v;
}

inline std::vector<int> unpackCells(u64 v, int count) {
  assert(count >= 0 && count <= CELLS_MAX);
  std::vector<int> out(count);
  for (int i = 0; i < count; ++i)
    out[i] = getCell(v, i);
  return out;
}
inline u64 packscore(int handMarker, const int bestCards[5]) {
  u64 v = 0;
  setCell(v, 5, handMarker);
  for (int i = 0; i < 5; i++) {
    setCell(v, 4 - i, bestCards[i]);
  }
  return v;
}
// --- packscore from a 16-bit rank mask (5 distinct ranks) ---
inline u64 packscore(int handMarker, uint16_t rankMask) {
  assert(__builtin_popcount(rankMask) == 5);
  u64 v = 0;
  setCell(v, 5, handMarker);
  for (int i = 0; i < 5; i++) {
    int topBit = 15 - std::countl_zero(
                          static_cast<uint16_t>(rankMask)); // highest set bit
    int packedRank = (topBit == 0) ? 13 : topBit; // Map Ace-low (bit 0) to Ace (13) for correct decoding
    setCell(v, 4 - i, packedRank);
    rankMask ^= uint16_t(1u << topBit); // clear it
  }
  return v;
}
// --- concatena: n2 in basso, n1 spostato sopra di size2 celle ---
inline u64 merge(u64 n1, u64 n2, int size2) {
  return shiftCells(n1, size2) | n2; // '|' invece di '+': piu' chiaro e sicuro
}
