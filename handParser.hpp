
#pragma once
#include "scoreBoardGenerator.hpp"
#include <algorithm>
#include <cctype>
#include <cstring>
#include <string>
#include <vector>

// ─── Text <-> Card ────────────────────────────────────────────────────
// Boundary code: user types "As Kd" or "askd" or "AsKd", everything
// downstream wants Card / HandTable indices. Case- and whitespace-
// insensitive at every entry point. 

inline std::string stripSpaces(std::string s) {
  s.erase(std::remove_if(s.begin(), s.end(),
                          [](unsigned char c) { return std::isspace(c); }),
           s.end());
  return s;
}

// Parses one card, e.g. "As" or "as" -> Ace of Spades.
inline Card parseCard(const std::string &s) {
  if (s.size() != 2)
    throw InvalidHandError("card '" + s + "' must be exactly 2 characters");

  static const char *RANKS = "23456789TJQKA"; // index+1 == Rank value
  static const char *SUITS = "shdc";          // matches cardToString

  const char rc = char(std::toupper(char(s[0])));
  const char sc = char(std::tolower(char(s[1])));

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

// Splits a run of 2-char cards, e.g. "As Kd 3h" / "askd3h" -> {As,Kd,3h}.
// Whitespace is stripped first, so any mix of spacing/case is accepted.
inline std::vector<Card> parseCards(const std::string &raw) {
  const std::string s = stripSpaces(raw);
  if (s.size() % 2 != 0)
    throw InvalidHandError("card list '" + raw +
                            "' has an odd length; expected pairs like AsKd");
  std::vector<Card> out;
  out.reserve(s.size() / 2);
  for (size_t i = 0; i < s.size(); i += 2)
    out.push_back(parseCard(s.substr(i, 2)));
  return out;
}

// A 2-card hand, e.g. "As Kd" -> {As, Kd}.
inline std::vector<Card> parseHand(const std::string &s) {
  const auto cards = parseCards(s);
  if (cards.size() != 2)
    throw InvalidHandError("hand '" + s + "' must be exactly 2 cards, got " +
                            std::to_string(cards.size()));
  if (cards[0] == cards[1])
    throw InvalidHandError("hand '" + s + "' repeats the same card twice");
  return cards;
}

// A board of 3-5 cards, e.g. "As Kd 3h" / "askd3h" (any spacing/case).
inline std::vector<Card> parseBoard(const std::string &raw) {
  auto cards = parseCards(raw); // already strips spaces internally
  if (cards.size() < 3 || cards.size() > 5)
    throw InvalidHandError("board '" + raw + "' must have 3-5 cards, got " +
                            std::to_string(cards.size()));
  u64 seen = 0;
  for (Card c : cards) {
    const u64 bit = u64(1) << c.getCode();
    if (seen & bit)
      throw InvalidHandError("board '" + raw + "' has a duplicate card");
    seen |= bit;
  }
  return cards;
}