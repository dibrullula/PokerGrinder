// handParser.hpp
#pragma once
#include "scoreBoardGenerator.hpp"
#include <cctype>
#include <string>
#include <vector>

// ─── Text <-> Card ────────────────────────────────────────────────────
// Boundary code: user types "AsKd", everything downstream wants Card /
// HandTable indices. Lives here, not in scoreBoardGenerator.hpp, since
// nothing in the core tables needs to know text ever existed.

// Parses one card, e.g. "As" -> Ace of Spades. Case-insensitive.
// Throws InvalidHandError on anything malformed.
inline Card parseCard(const std::string &s) {
  if (s.size() != 2)
    throw InvalidHandError("card '" + s + "' must be exactly 2 characters");

  static const char *RANKS = "23456789TJQKA"; // index+1 == Rank value
  static const char *SUITS = "shdc";          // matches cardToString

  const char rc = char(std::toupper(unsigned char(s[0])));
  const char sc = char(std::tolower(unsigned char(s[1])));

  const char *rp = std::strchr(RANKS, rc);
  if (!rp)
    throw InvalidHandError("card '" + s + "': unknown rank '" + s[0] + "'");
  const char *sp = std::strchr(SUITS, sc);
  if (!sp)
    throw InvalidHandError("card '" + s + "': unknown suit '" + s[1] + "'");

  const int rankVal = int(rp - RANKS) + 1; // Rank::Two==1 .. Rank::Ace==13
  const int suitVal = int(sp - SUITS);
  return Card(Rank(rankVal), Suit(suitVal));
}

// Splits a run of 2-char cards, e.g. "AsKd3h" -> {As, Kd, 3h}.
// Throws if the string length isn't a multiple of 2 or any pair is bad.
inline std::vector<Card> parseCards(const std::string &s) {
  if (s.size() % 2 != 0)
    throw InvalidHandError("card list '" + s +
                            "' has an odd length; expected pairs like AsKd");
  std::vector<Card> out;
  out.reserve(s.size() / 2);
  for (size_t i = 0; i < s.size(); i += 2)
    out.push_back(parseCard(s.substr(i, 2)));
  return out;
}

// A 2-card hand as a HandTable index, e.g. "AsKd" -> canonical index.
// Throws InvalidHandError if the string isn't exactly one pair, or the
// two cards are identical.
inline size_t parseHand(const std::string &s) {
  const auto cards = parseCards(s);
  if (cards.size() != 2)
    throw InvalidHandError("hand '" + s + "' must be exactly 2 cards, got " +
                            std::to_string(cards.size()));
  if (cards[0] == cards[1])
    throw InvalidHandError("hand '" + s + "' repeats the same card twice");
  return HandTable::index(cards[0], cards[1]);
}

// A board of 3-5 cards, e.g. "As Kd 3h" or "AsKd3h" (spaces optional,
// stripped before parsing). Throws if the resulting card count is out
// of range or any two cards collide.
inline std::vector<Card> parseBoard(std::string s) {
  s.erase(std::remove(s.begin(), s.end(), ' '), s.end());
  auto cards = parseCards(s);
  if (cards.size() < 3 || cards.size() > 5)
    throw InvalidHandError("board '" + s + "' must have 3-5 cards, got " +
                            std::to_string(cards.size()));
  u64 seen = 0;
  for (Card c : cards) {
    const u64 bit = u64(1) << c.getCode();
    if (seen & bit)
      throw InvalidHandError("board '" + s + "' has a duplicate card");
    seen |= bit;
  }
  return cards;
}