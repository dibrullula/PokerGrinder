// test_parser.cpp
// Interactive smoke test for handParser.hpp. Type card/hand/board strings,
// see how they parse. Build:
//   g++ -std=c++20 -O2 test_parser.cpp -o test_parser
#include "handParser.hpp"
#include <iostream>

int main() {
  std::cout << "Parser test. Try things like: As, AsKd, As Kd 3h, askd3h\n"
            << "Type 'quit' to exit.\n\n";

  std::string line;
  while (true) {
    std::cout << "> " << std::flush;
    if (!std::getline(std::cin, line))
      break; // EOF (Ctrl+D)
    if (line == "quit")
      break;
    if (line.empty())
      continue;

    try {
      const auto cards = parseCards(line);

      std::cout << "  parsed " << cards.size() << " card(s): ";
      for (Card c : cards)
        std::cout << cardToString(c) << ' ';
      std::cout << '\n';

      if (cards.size() == 2) {
        const size_t h = parseHand(line);
        std::cout << "  as a hand -> HandTable index " << h
                  << " (" << handToString(h) << ")\n";
      } else if (cards.size() >= 3 && cards.size() <= 5) {
        const auto board = parseBoard(line);
        std::cout << "  as a board -> " << board.size() << " cards, valid\n";
      }
    } catch (const InvalidHandError &e) {
      std::cout << "  error: " << e.what() << '\n';
    }
    std::cout << '\n';
  }
  return 0;
}