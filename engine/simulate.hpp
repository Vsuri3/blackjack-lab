// Deals real shoes to one player. Results are kept by true count, so a card counter's bets
// can be worked out afterwards without dealing again.
#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <thread>
#include <vector>

#include "rng.hpp"
#include "solver.hpp"

namespace blackjack {

enum class Player { basic, counter, mimic, timid };

struct Plan {
    std::uint64_t rounds = 10'000'000, seed = 2026;
    unsigned threads = 0;
    double penetration = 0.75;  // how much of the shoe is dealt before a shuffle
    bool fresh = false;         // shuffle after every round, which is what the solver assumes
    Player player = Player::basic;
};

constexpr int low_count = -10, high_count = 10;

struct Bin {
    std::uint64_t rounds = 0;
    std::int64_t tenths = 0;     // profit on $1 bets in tenths, so every payout is a whole number
    std::uint64_t squares = 0;
};

struct Tally {
    std::array<Bin, high_count - low_count + 1> bins{};
    std::uint64_t naturals = 0, busts = 0, doubles = 0, splits = 0;
    void add(const Tally& o) {
        for (std::size_t i = 0; i < bins.size(); ++i) {
            bins[i].rounds += o.bins[i].rounds;
            bins[i].tenths += o.bins[i].tenths;
            bins[i].squares += o.bins[i].squares;
        }
        naturals += o.naturals;
        busts += o.busts;
        doubles += o.doubles;
        splits += o.splits;
    }
};

// Times when the count says to leave the chart. These are the best known of them, published
// by Don Schlesinger. "At least" means the move is right from this true count upwards.
struct Change { int total, up; Move move; int count; bool at_least; };
constexpr Change changes[] = {
    {16, 10, stand, 0, true}, {15, 10, stand, 4, true}, {16, 9, stand, 5, true},
    {12, 3, stand, 2, true}, {12, 2, stand, 3, true}, {10, 10, twice, 4, true},
    {10, 1, twice, 4, true}, {11, 1, twice, 1, true}, {9, 2, twice, 1, true},
    {9, 7, twice, 3, true}, {13, 2, hit, -1, false}, {13, 3, hit, -2, false},
    {12, 4, hit, 0, false}, {12, 5, hit, -2, false}, {12, 6, hit, -1, false},
};
constexpr int insure_from = 3;

class Dealer {
public:
    Dealer(const Rules& rules, const Plan& plan, const Chart& chart, std::uint64_t stream)
        : rules_(rules), plan_(plan), chart_(chart), rng_(plan.seed, stream) {
        const Counts counts = rules.shoe();
        for (int v = 1; v <= 10; ++v) cards_.insert(cards_.end(), counts[v], v);
        size_ = static_cast<std::uint32_t>(cards_.size());
        cut_ = static_cast<std::uint32_t>(size_ * plan.penetration);
    }

    void round(Tally& tally) {
        if (plan_.fresh || at_ >= cut_ || size_ - at_ < 40) at_ = 0, running_ = 0;
        const int count = std::clamp(true_count(), low_count, high_count);
        const int won = play(tally);
        Bin& bin = tally.bins[count - low_count];
        ++bin.rounds;
        bin.tenths += won;
        bin.squares += static_cast<std::uint64_t>(won * won);
    }

private:
    struct Hand { Total total; int cards = 0, stake = 10; bool from_split = false, done = false; };

    int draw() {  // shuffles one card at a time, just before it is needed
        std::swap(cards_[at_], cards_[at_ + below(rng_, size_ - at_)]);
        return cards_[at_++];
    }
    int show(int card) {  // Hi-Lo: small cards +1, tens and aces -1
        running_ += card >= 2 && card <= 6 ? 1 : card == 1 || card == 10 ? -1 : 0;
        return card;
    }
    int true_count() const {
        return static_cast<int>(std::floor(running_ / ((size_ - at_) / 52.0)));
    }

    Move decide(const Hand& hand, int up) const {
        const Total& t = hand.total;
        if (plan_.player == Player::mimic) {
            return dealer_stands(t, rules_) ? stand : hit;
        }
        // Afraid of busting: plays by the chart, but never takes a card that could bust.
        if (plan_.player == Player::timid && !t.soft() && t.hard >= 12) return stand;
        const bool can_double = hand.cards == 2 && (!hand.from_split || rules_.double_after_split);
        const Move usual = chart_.move(t, up, can_double);
        if (plan_.player != Player::counter || t.soft()) return usual;
        for (const Change& c : changes) {
            if (c.total != t.hard || c.up != up || (c.move == twice && !can_double)) continue;
            const int now = true_count();
            if (c.at_least) return now >= c.count ? c.move : usual == c.move ? chart_.move(t, up, false) : usual;
            return now < c.count ? c.move : usual;
        }
        return usual;
    }

    int play(Tally& tally) {
        const bool plays_pairs = plan_.player != Player::mimic;
        std::array<Hand, 8> hands;
        std::array<int, 8> firsts{};
        int n = 1;
        const int a = show(draw()), up = show(draw()), b = show(draw()), hole = draw();
        hands[0].total.add(a);
        hands[0].total.add(b);
        hands[0].cards = 2;
        firsts[0] = a == b ? a : 0;
        Total dealer;
        dealer.add(up);
        dealer.add(hole);

        int extra = 0;
        const bool natural = hands[0].total.best() == 21, dealt = dealer.best() == 21;
        if (up == 1 && plan_.player == Player::counter && true_count() >= insure_from) extra = dealt ? 10 : -5;
        if (natural) ++tally.naturals;
        if (dealt || natural) {
            show(hole);
            return extra + (dealt ? (natural ? 0 : -10) : rules_.blackjack_tenths);
        }

        for (int i = 0; i < n; ++i) {
            // Playing a hand can add new ones after it, by splitting.
            while (true) {
                Hand& hand = hands[i];
                if (hand.cards == 1) {
                    const int card = show(draw());
                    hand.total.add(card);
                    ++hand.cards;
                    if (firsts[i] == 1) break;  // split aces get one card each
                    if (card != firsts[i]) firsts[i] = 0;
                }
                if (hand.total.best() >= 21) break;
                if (plays_pairs && hand.cards == 2 && firsts[i] && n < rules_.max_hands && chart_.pairs[firsts[i]][up]) {
                    const int card = firsts[i];
                    hand = Hand{};
                    hand.total.add(card);
                    hand.cards = 1;
                    hand.from_split = true;
                    hands[n] = hand;
                    firsts[n++] = card;
                    ++tally.splits;
                    continue;
                }
                const Move move = decide(hand, up);
                if (move == stand) break;
                hand.total.add(show(draw()));
                ++hand.cards;
                if (move == twice) { hand.stake = 20; ++tally.doubles; break; }
                if (hand.total.bust()) break;
            }
        }

        show(hole);
        bool alive = false;
        for (int i = 0; i < n; ++i) alive = alive || !hands[i].total.bust();
        if (alive) while (!dealer_stands(dealer, rules_)) dealer.add(show(draw()));
        int won = extra;
        for (int i = 0; i < n; ++i) {
            const Hand& h = hands[i];
            if (h.total.bust()) { won -= h.stake; ++tally.busts; continue; }
            if (dealer.bust() || h.total.best() > dealer.best()) won += h.stake;
            else if (h.total.best() < dealer.best()) won -= h.stake;
        }
        return won;
    }

    const Rules& rules_;
    const Plan& plan_;
    const Chart& chart_;
    Xoshiro256 rng_;
    std::vector<std::uint8_t> cards_;
    std::uint32_t size_ = 0, at_ = 0, cut_ = 0;
    int running_ = 0;
};

inline Tally simulate(const Rules& rules, const Plan& plan, const Chart& chart) {
    constexpr std::uint64_t block = 50'000;
    const std::uint64_t blocks = (plan.rounds + block - 1) / block;
    std::vector<Tally> parts(blocks);
    std::atomic<std::uint64_t> next{0};
    auto work = [&] {
        for (std::uint64_t b; (b = next.fetch_add(1)) < blocks;) {
            Dealer dealer(rules, plan, chart, b);
            const std::uint64_t rounds = std::min(block, plan.rounds - b * block);
            for (std::uint64_t i = 0; i < rounds; ++i) dealer.round(parts[b]);
        }
    };
    const unsigned threads = plan.threads ? plan.threads : std::thread::hardware_concurrency();
    std::vector<std::thread> crew;
    for (unsigned t = 1; t < threads; ++t) crew.emplace_back(work);
    work();
    for (auto& member : crew) member.join();
    Tally total;
    for (const Tally& part : parts) total.add(part);
    return total;
}

}  // namespace blackjack
