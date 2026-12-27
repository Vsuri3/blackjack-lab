// Finds the best move for every hand by working out what each one is worth on average.
//
// Nothing is simulated. Every card that can come next is tried, with the exact chance it has
// after removing the cards already on the table. The dealer's hidden card is treated like
// any other unseen card, and a dealer blackjack costs one bet however much was at stake,
// because the dealer checks for it before anybody plays.
#pragma once

#include <algorithm>
#include <thread>
#include <unordered_map>
#include <vector>

#include "rules.hpp"

namespace blackjack {

struct Values {
    double stand = 0, hit = 0, twice = 0, split = -9;
    double best() const { return std::max({stand, hit, twice, split}); }
};

struct Cell {            // one square of the strategy chart
    double weight = 0;   // how often the hand comes up
    Values values;
};

struct Solution {
    Chart chart;
    std::array<std::array<Cell, 11>, 22> hard{}, soft{};
    std::array<std::array<Cell, 11>, 11> pairs{};
    std::array<std::array<double, 7>, 11> dealer{};  // 17, 18, 19, 20, 21, bust, blackjack
    double chart_edge = 0;  // average result when following the chart
    double best_edge = 0;   // average result when also looking at the exact cards in the hand
};

// What the dealer ends up with, remembered by the cards the player has taken. The same cards
// turn up in many different hands, so this saves most of the work.
using Dealers = std::unordered_map<std::uint64_t, std::array<double, 7>>;

class Solver {
public:
    // `chart` null means play every hand as well as possible.
    Solver(const Rules& rules, int up, const Chart* chart, Dealers& dealers)
        : rules_(rules), up_(up), chart_(chart), dealers_(dealers) {
        shoe_ = rules.shoe();
        --shoe_[up];
        left_ = 52 * rules.decks - 1;
    }

    std::array<double, 7> dealer() const {
        std::array<double, 7> out{};
        Counts shoe = shoe_;
        Total t;
        t.add(up_);
        play_dealer(shoe, left_, t, 1, 1, out);
        return out;
    }

    // The value of every move with two cards.
    Values open(int a, int b) {
        take(a); take(b);
        Values v = moves(a, b);
        if (a == b) v.split = split_value(a);
        give(b); give(a);
        return v;
    }

    double blackjack_value() {
        take(1); take(10);
        const double value = rules_.blackjack_tenths / 10.0 * (1 - dealer_blackjack());
        give(10); give(1);
        return value;
    }

private:
    struct Node { double stand, hit; };

    void take(int card) { --shoe_[card]; --left_; key_ += 1ULL << (5 * card); }
    void give(int card) { ++shoe_[card]; ++left_; key_ -= 1ULL << (5 * card); }

    double dealer_blackjack() const {
        if (up_ == 1) return static_cast<double>(shoe_[10]) / left_;
        if (up_ == 10) return static_cast<double>(shoe_[1]) / left_;
        return 0;
    }

    void play_dealer(Counts& shoe, int left, const Total& t, int cards, double chance,
                     std::array<double, 7>& out) const {
        if (t.bust()) { out[5] += chance; return; }
        if (cards > 1 && dealer_stands(t, rules_)) {
            out[cards == 2 && t.best() == 21 ? 6 : t.best() - 17] += chance;
            return;
        }
        for (int card = 1; card <= 10; ++card) {
            if (shoe[card] <= 0) continue;
            Total next = t;
            next.add(card);
            const double p = chance * shoe[card] / left;
            --shoe[card];
            play_dealer(shoe, left - 1, next, cards + 1, p, out);
            ++shoe[card];
        }
    }

    double stand_value(const Total& t) const {
        const auto [found, is_new] = dealers_.try_emplace(key_ + held_);
        if (is_new) found->second = dealer();
        const std::array<double, 7>& d = found->second;
        double value = d[5] - d[6];
        for (int i = 0; i < 5; ++i) value += (t.best() > 17 + i) ? d[i] : (t.best() < 17 + i) ? -d[i] : 0;
        return value;
    }

    // Standing and hitting with the cards taken so far, playing on by the chart or perfectly.
    Node node(const Total& t) {
        const auto found = seen_.find(key_);
        if (found != seen_.end()) return found->second;
        Node n{stand_value(t), 0};
        for (int card = 1; card <= 10; ++card) {
            if (shoe_[card] <= 0) continue;
            Total next = t;
            next.add(card);
            const double p = static_cast<double>(shoe_[card]) / left_;
            if (next.bust()) { n.hit -= p; continue; }
            take(card);
            n.hit += p * play_on(next);
            give(card);
        }
        seen_.emplace(key_, n);
        return n;
    }

    double play_on(const Total& t) {
        if (t.best() == 21) return node(t).stand;
        const Node n = node(t);
        if (!chart_) return std::max(n.stand, n.hit);
        return chart_->move(t, up_, false) == stand ? n.stand : n.hit;
    }

    double double_value(const Total& t) {
        double value = 0;
        for (int card = 1; card <= 10; ++card) {
            if (shoe_[card] <= 0) continue;
            Total next = t;
            next.add(card);
            const double p = static_cast<double>(shoe_[card]) / left_;
            if (next.bust()) { value -= 2 * p; continue; }
            take(card);
            value += 2 * p * node(next).stand;
            give(card);
        }
        return value + dealer_blackjack();  // a dealer blackjack takes one bet, not two
    }

    Values moves(int a, int b) {
        Total t;
        t.add(a);
        t.add(b);
        const Node n = node(t);
        return {n.stand, n.hit, double_value(t), -9};
    }

    // Both halves of a split are worth the same on average, so one of them is enough. The
    // other card of the pair is on the table and stays out of the shoe.
    double split_value(int card) {
        double half = 0;
        for (int next = 1; next <= 10; ++next) {
            if (shoe_[next] <= 0) continue;
            const double p = static_cast<double>(shoe_[next]) / left_;
            Total t;
            t.add(card);
            t.add(next);
            Solver side(*this, card, next);
            if (card == 1) { half += p * side.stand_value(t); continue; }  // one card on each ace
            const Node n = side.node(t);
            double value;
            if (chart_) {
                const Move m = chart_->move(t, up_, rules_.double_after_split);
                value = m == stand ? n.stand : m == hit ? n.hit : side.double_value(t);
            } else {
                value = std::max(n.stand, n.hit);
                if (rules_.double_after_split) value = std::max(value, side.double_value(t));
            }
            half += p * value;
        }
        return 2 * half + dealer_blackjack();
    }

    // One half of a split, with `next` dealt to it.
    Solver(const Solver& whole, int card, int next)
        : rules_(whole.rules_), up_(whole.up_), chart_(whole.chart_), dealers_(whole.dealers_),
          shoe_(whole.shoe_), left_(whole.left_) {
        key_ = held_ = 1ULL << (5 * card);  // one card in this hand, one held by the other half
        take(next);
    }

    Rules rules_;
    int up_;
    const Chart* chart_;
    Dealers& dealers_;
    Counts shoe_{};
    int left_ = 0;
    std::uint64_t key_ = 0;   // cards in the hand, five bits for each value
    std::uint64_t held_ = 0;  // cards that are gone but belong to the other half of a split
    std::unordered_map<std::uint64_t, Node> seen_;
};

inline Solution solve(const Rules& rules) {
    Solution out;
    const Counts shoe = rules.shoe();
    const double size = 52.0 * rules.decks;
    std::array<double, 11> best{}, followed{};
    std::array<Dealers, 11> dealers;

    auto chance = [&](int up, int a, int b) {
        const double x = shoe[up], y = shoe[a] - (a == up), z = shoe[b] - (b == up) - (b == a);
        return x * y * z / (size * (size - 1) * (size - 2)) * (a == b ? 1 : 2);
    };
    auto for_each_card = [](auto&& body) {
        std::vector<std::thread> crew;
        for (int up = 1; up <= 10; ++up) crew.emplace_back([&body, up] { body(up); });
        for (auto& member : crew) member.join();
    };

    // First with perfect play, which fills in the chart.
    for_each_card([&](int up) {
        Solver solver(rules, up, nullptr, dealers[up]);
        out.dealer[up] = solver.dealer();
        for (int a = 1; a <= 10; ++a)
            for (int b = a; b <= 10; ++b) {
                const double p = chance(up, a, b);
                if (a == 1 && b == 10) { best[up] += p * solver.blackjack_value(); continue; }
                const Values v = solver.open(a, b);
                best[up] += p * v.best();
                if (a == b) { out.pairs[a][up] = {p, v}; continue; }
                Total t;
                t.add(a);
                t.add(b);
                Cell& cell = (t.soft() ? out.soft : out.hard)[t.best()][up];
                cell.weight += p;
                cell.values.stand += p * v.stand;
                cell.values.hit += p * v.hit;
                cell.values.twice += p * v.twice;
            }
        for (int is_soft = 0; is_soft < 2; ++is_soft)
            for (int total = 2; total <= 21; ++total) {
                Cell& cell = (is_soft ? out.soft : out.hard)[total][up];
                Move &first = out.chart.first[is_soft][total][up], &later = out.chart.later[is_soft][total][up];
                first = later = total >= (is_soft ? 19 : 17) ? stand : hit;
                if (cell.weight == 0) continue;
                Values& v = cell.values;
                v.stand /= cell.weight;
                v.hit /= cell.weight;
                v.twice /= cell.weight;
                later = v.stand >= v.hit ? stand : hit;
                first = v.twice > std::max(v.stand, v.hit) ? twice : later;
            }
        for (int card = 1; card <= 10; ++card) {
            const Values& v = out.pairs[card][up].values;
            out.chart.pairs[card][up] = v.split > std::max({v.stand, v.hit, v.twice});
        }
    });

    // Then again, following the chart.
    for_each_card([&](int up) {
        Solver solver(rules, up, &out.chart, dealers[up]);
        for (int a = 1; a <= 10; ++a)
            for (int b = a; b <= 10; ++b) {
                const double p = chance(up, a, b);
                if (a == 1 && b == 10) { followed[up] += p * solver.blackjack_value(); continue; }
                const Values v = solver.open(a, b);
                Total t;
                t.add(a);
                t.add(b);
                const Move m = a == b && out.chart.pairs[a][up] ? split : out.chart.move(t, up, true);
                followed[up] += p * (m == split ? v.split : m == twice ? v.twice : m == stand ? v.stand : v.hit);
            }
    });
    for (int up = 1; up <= 10; ++up) {
        out.best_edge += best[up];
        out.chart_edge += followed[up];
    }
    return out;
}

}  // namespace blackjack
