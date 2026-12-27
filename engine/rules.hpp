// Cards, hands and table rules.
#pragma once

#include <array>
#include <cstdint>
#include <stdexcept>

namespace blackjack {

// Cards are stored by value: 1 for an ace, 10 for tens and pictures.
using Counts = std::array<int, 11>;

struct Rules {
    int decks = 6;
    bool hit_soft_17 = false;    // dealer hits soft 17
    bool double_after_split = true;
    int blackjack_tenths = 15;   // 15 pays 3:2, 12 pays 6:5
    int max_hands = 4;           // 2 means a pair can only be split once

    void check() const {
        if (decks < 1 || decks > 1000) throw std::invalid_argument("--decks must be 1 to 1000");
        if (blackjack_tenths < 10 || blackjack_tenths > 20)
            throw std::invalid_argument("--blackjack must be 1.0 to 2.0");
        if (max_hands < 2 || max_hands > 8) throw std::invalid_argument("--max-hands must be 2 to 8");
    }
    Counts shoe() const {
        Counts counts{};
        for (int v = 1; v <= 9; ++v) counts[v] = 4 * decks;
        counts[10] = 16 * decks;
        return counts;
    }
};

// A hand's total. An ace counts as 11 whenever that does not bust.
struct Total {
    int hard = 0;
    bool ace = false;
    void add(int card) { hard += card; ace = ace || card == 1; }
    bool soft() const { return ace && hard <= 11; }
    int best() const { return soft() ? hard + 10 : hard; }
    bool bust() const { return hard > 21; }
};

inline bool dealer_stands(const Total& t, const Rules& rules) {
    return t.best() > 17 || (t.best() == 17 && !(t.soft() && rules.hit_soft_17));
}

enum Move : char { stand = 'S', hit = 'H', twice = 'D', split = 'P' };

// What to do with every hand, by total and dealer card. Doubling needs a second choice for
// when it is not allowed, because the hand has three cards or more.
struct Chart {
    // [0] hard totals, [1] soft totals
    std::array<std::array<std::array<Move, 11>, 22>, 2> first{}, later{};
    std::array<std::array<bool, 11>, 11> pairs{};

    Move move(const Total& t, int up, bool can_double) const {
        return can_double ? first[t.soft()][t.best()][up] : later[t.soft()][t.best()][up];
    }
};

}  // namespace blackjack
