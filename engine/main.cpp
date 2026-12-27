// Command line front end. Prints JSON for Python to read.
#include <chrono>
#include <cstdio>
#include <exception>
#include <functional>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>

#include "simulate.hpp"

using namespace blackjack;

namespace {

const char* const usage =
    "usage: blackjack solve [rules]\n"
    "       blackjack simulate [rules] [options]\n\n"
    "rules:   --decks N (6)  --h17  --no-das  --blackjack 1.5  --max-hands N (4)\n"
    "options: --player basic|counter|mimic|timid  --rounds N  --seed N  --threads N\n"
    "         --penetration 0.75  --fresh (new shoe every round)\n";

template <class T>
T whole(const std::string& text) {
    std::size_t used = 0;
    const long long value = std::stoll(text, &used);
    if (used != text.size() || value < 0) throw std::invalid_argument(text);
    return static_cast<T>(value);
}

void print_cell(const char* kind, int row, int up, const Cell& cell, char first, char later, bool& comma) {
    if (cell.weight == 0) return;
    const Values& v = cell.values;
    std::printf("%s{\"kind\":\"%s\",\"row\":%d,\"up\":%d,\"weight\":%.9f,\"stand\":%.6f,\"hit\":%.6f,"
                "\"double\":%.6f,", comma ? "," : "", kind, row, up, cell.weight, v.stand, v.hit, v.twice);
    if (v.split > -9) std::printf("\"split\":%.6f,", v.split);
    std::printf("\"move\":\"%c\",\"later\":\"%c\"}", first, later);
    comma = true;
}

void print_solution(const Solution& s, double seconds) {
    std::printf("{\"chart_edge\":%.9f,\"best_edge\":%.9f,\"cells\":[", s.chart_edge, s.best_edge);
    bool comma = false;
    for (int up = 1; up <= 10; ++up) {
        for (int t = 2; t <= 21; ++t) {
            print_cell("hard", t, up, s.hard[t][up], s.chart.first[0][t][up], s.chart.later[0][t][up], comma);
            print_cell("soft", t, up, s.soft[t][up], s.chart.first[1][t][up], s.chart.later[1][t][up], comma);
        }
        for (int card = 1; card <= 10; ++card) {
            Total t;
            t.add(card);
            t.add(card);
            const char later = s.chart.move(t, up, false);
            const char first = s.chart.pairs[card][up] ? static_cast<char>(split) : s.chart.move(t, up, true);
            print_cell("pair", card, up, s.pairs[card][up], first, later, comma);
        }
    }
    std::printf("],\"dealer\":[");
    for (int up = 1; up <= 10; ++up) {
        std::printf(up > 1 ? ",[" : "[");
        for (int i = 0; i < 7; ++i) std::printf("%s%.9f", i ? "," : "", s.dealer[up][i]);
        std::printf("]");
    }
    std::printf("],\"seconds\":%.6f}\n", seconds);
}

void print_tally(const Tally& t, double seconds) {
    std::printf("{\"bins\":[");
    for (std::size_t i = 0; i < t.bins.size(); ++i)
        std::printf("%s{\"count\":%d,\"rounds\":%llu,\"tenths\":%lld,\"squares\":%llu}", i ? "," : "",
                    static_cast<int>(i) + low_count, static_cast<unsigned long long>(t.bins[i].rounds),
                    static_cast<long long>(t.bins[i].tenths),
                    static_cast<unsigned long long>(t.bins[i].squares));
    std::printf("],\"naturals\":%llu,\"busts\":%llu,\"doubles\":%llu,\"splits\":%llu,\"seconds\":%.6f}\n",
                static_cast<unsigned long long>(t.naturals), static_cast<unsigned long long>(t.busts),
                static_cast<unsigned long long>(t.doubles), static_cast<unsigned long long>(t.splits), seconds);
}

Player parse_player(const std::string& name) {
    if (name == "basic") return Player::basic;
    if (name == "counter") return Player::counter;
    if (name == "mimic") return Player::mimic;
    if (name == "timid") return Player::timid;
    throw std::invalid_argument(name);
}

}  // namespace

int main(int argc, char** argv) try {
    Rules rules;
    Plan plan;
    const std::string command = argc > 1 ? argv[1] : "--help";
    if (command == "--help" || command == "-h") { std::cout << usage; return 0; }
    const std::map<std::string, std::function<void(const std::string&)>> options = {
        {"--decks", [&](const std::string& v) { rules.decks = whole<int>(v); }},
        {"--blackjack", [&](const std::string& v) { rules.blackjack_tenths = static_cast<int>(std::lround(std::stod(v) * 10)); }},
        {"--max-hands", [&](const std::string& v) { rules.max_hands = whole<int>(v); }},
        {"--player", [&](const std::string& v) { plan.player = parse_player(v); }},
        {"--rounds", [&](const std::string& v) { plan.rounds = whole<std::uint64_t>(v); }},
        {"--seed", [&](const std::string& v) { plan.seed = whole<std::uint64_t>(v); }},
        {"--threads", [&](const std::string& v) { plan.threads = whole<unsigned>(v); }},
        {"--penetration", [&](const std::string& v) { plan.penetration = std::stod(v); }},
    };
    for (int i = 2; i < argc; ++i) {
        const std::string word = argv[i];
        if (word == "--h17") { rules.hit_soft_17 = true; continue; }
        if (word == "--no-das") { rules.double_after_split = false; continue; }
        if (word == "--fresh") { plan.fresh = true; continue; }
        const auto option = options.find(word);
        if (option == options.end()) throw std::invalid_argument("unknown option " + word);
        if (++i == argc) throw std::invalid_argument(word + " needs a value");
        try {
            option->second(argv[i]);
        } catch (const std::exception&) {
            throw std::invalid_argument(word + " cannot be '" + argv[i] + "'");
        }
    }
    rules.check();
    if (!(plan.penetration > 0 && plan.penetration <= 0.95))
        throw std::invalid_argument("--penetration must be above 0 and at most 0.95");
    if (plan.rounds < 1) throw std::invalid_argument("--rounds must be at least 1");
    if (command != "solve" && command != "simulate") throw std::invalid_argument("unknown command " + command);
    if (command == "simulate" && rules.decks > 8) throw std::invalid_argument("--decks must be 1 to 8 to simulate");

    const auto clock = [] { return std::chrono::steady_clock::now(); };
    const auto since = [&](auto began) { return std::chrono::duration<double>(clock() - began).count(); };
    auto began = clock();
    const Solution solution = solve(rules);
    if (command == "solve") { print_solution(solution, since(began)); return 0; }
    began = clock();
    const Tally tally = simulate(rules, plan, solution.chart);
    print_tally(tally, since(began));
    return 0;
} catch (const std::exception& error) {
    std::cerr << "blackjack: " << error.what() << "\n";
    return 2;
}
