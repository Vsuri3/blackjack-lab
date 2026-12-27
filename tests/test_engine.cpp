// Checks the parts of the engine that Python cannot see. No test framework needed.
#include <cstdio>

#include "simulate.hpp"

using namespace blackjack;

static int failures = 0;

#define CHECK(condition)                                                    \
    do {                                                                    \
        if (!(condition)) {                                                 \
            std::printf("FAILED line %d: %s\n", __LINE__, #condition);      \
            ++failures;                                                     \
        }                                                                   \
    } while (false)

static Total total(std::initializer_list<int> cards) {
    Total t;
    for (int card : cards) t.add(card);
    return t;
}

static void aces_count_as_one_or_eleven() {
    CHECK(total({1, 6}).best() == 17 && total({1, 6}).soft());
    CHECK(total({1, 6, 10}).best() == 17 && !total({1, 6, 10}).soft());
    CHECK(total({1, 1}).best() == 12);
    CHECK(total({1, 10}).best() == 21);
    CHECK(total({10, 6, 6}).bust());
}

static void dealer_rules() {
    Rules stands, hits;
    hits.hit_soft_17 = true;
    CHECK(dealer_stands(total({1, 6}), stands));
    CHECK(!dealer_stands(total({1, 6}), hits));
    CHECK(dealer_stands(total({10, 7}), hits));
    CHECK(!dealer_stands(total({10, 6}), stands));
}

static void known_values() {
    const Solution s = solve(Rules{});
    for (int up = 1; up <= 10; ++up) {
        double sum = 0;
        for (double p : s.dealer[up]) sum += p;
        CHECK(std::abs(sum - 1) < 1e-9);
        CHECK(s.chart.move(total({10, 7}), up, true) == stand);
        CHECK(s.chart.move(total({5, 3}), up, true) == hit);
        CHECK(s.chart.pairs[8][up] && s.chart.pairs[1][up]);  // always split aces and eights
        CHECK(!s.chart.pairs[10][up] && !s.chart.pairs[5][up]);  // never tens or fives
    }
    CHECK(s.chart.move(total({6, 5}), 6, true) == twice);
    CHECK(s.chart.move(total({6, 5}), 6, false) == hit);
    CHECK(s.chart.move(total({1, 7}), 9, true) == hit);
    CHECK(s.chart_edge <= s.best_edge);
    CHECK(s.best_edge - s.chart_edge < 1e-4);
}

static void threads_do_not_change_anything() {
    const Rules rules;
    const Solution s = solve(rules);
    Plan one, many;
    one.rounds = many.rounds = 300'000;
    one.player = many.player = Player::counter;
    one.threads = 1;
    many.threads = 7;
    const Tally a = simulate(rules, one, s.chart), b = simulate(rules, many, s.chart);
    std::uint64_t rounds = 0;
    for (std::size_t i = 0; i < a.bins.size(); ++i) {
        CHECK(a.bins[i].tenths == b.bins[i].tenths);
        rounds += a.bins[i].rounds;
    }
    CHECK(rounds == 300'000);
    // A natural turns up about once in 21 hands.
    CHECK(std::abs(a.naturals / 300'000.0 - 0.0475) < 0.002);
}

int main() {
    aces_count_as_one_or_eleven();
    dealer_rules();
    known_values();
    threads_do_not_change_anything();
    std::printf(failures ? "engine: %d checks failed\n" : "engine: all checks passed\n", failures);
    return failures != 0;
}
