import unittest
from xml.etree import ElementTree

from blackjack.charts import counting_chart, players_chart, sixteen_chart, strategy_chart
from blackjack.engine import run
from blackjack.infinite import InfiniteDeck, dealer
from blackjack.study import SPREAD, UPCARDS, Rules, Strategy, rule_changes, simulate, spread_result

# Basic strategy for six decks, dealer standing on soft 17 and doubling after splits, as
# printed in many books. Columns are dealer 2 to 10, then ace.
PUBLISHED = {
    ("hard", 16): "SSSSSHHHHH", ("hard", 13): "SSSSSHHHHH", ("hard", 12): "HHSSSHHHHH",
    ("hard", 11): "DDDDDDDDDH", ("hard", 10): "DDDDDDDDHH", ("hard", 9): "HDDDDHHHHH",
    ("soft", 19): "SSSSSSSSSS", ("soft", 18): "SDDDDSSHHH", ("soft", 17): "HDDDDHHHHH",
    ("soft", 15): "HHDDDHHHHH", ("soft", 13): "HHHDDHHHHH",
    ("pair", 1): "PPPPPPPPPP", ("pair", 9): "PPPPPSPPSS", ("pair", 8): "PPPPPPPPPP",
    ("pair", 7): "PPPPPPHHHH", ("pair", 6): "PPPPPHHHHH", ("pair", 4): "HHHPPHHHHH",
    ("pair", 3): "PPPPPPHHHH", ("pair", 2): "PPPPPPHHHH",
}


class Solved(unittest.TestCase):
    def test_finds_the_published_strategy(self):
        strategy = Strategy()
        for (kind, row), moves in PUBLISHED.items():
            with self.subTest(kind=kind, row=row):
                self.assertEqual("".join(strategy.cells[kind, row, up]["move"] for up in UPCARDS), moves)

    def test_huge_shoes_match_the_infinite_deck_solver(self):
        """Two solvers with nothing in common but the rules of blackjack."""
        for rules in ({}, {"h17": True}, {"das": False}):
            with self.subTest(rules=rules):
                huge = Strategy(Rules(decks=1000, max_hands=2, **rules))
                infinite = InfiniteDeck(rules.get("h17", False), rules.get("das", True))
                self.assertAlmostEqual(huge.best_edge, infinite.edge(), places=4)
                for up in UPCARDS:
                    caught = {1: 4 / 13, 10: 1 / 13}.get(up, 0)
                    for a, b in ((8, 8), (1, 1), (9, 7), (6, 5), (1, 7)):
                        cell = huge.cell(a, b, up)
                        for move, value in infinite.values(a, b, up).items():
                            self.assertAlmostEqual(cell[move], (1 - caught) * value - caught, places=2)

    def test_dealer_chances_add_up(self):
        for up in range(2, 12):
            self.assertAlmostEqual(sum(dealer(up, up == 11, False, True)), 1)

    def test_rule_changes(self):
        changes = rule_changes()
        self.assertAlmostEqual(changes["Blackjack pays 6 to 5"], -0.0136, places=3)
        self.assertAlmostEqual(changes["Dealer hits soft 17"], -0.0021, places=3)
        self.assertGreater(changes["Single deck"], 0)
        self.assertLess(changes["No double after split"], 0)


class Simulation(unittest.TestCase):
    def test_simulation_agrees_with_the_solver(self):
        """Within 4 standard errors. The seed is fixed, so it is never flaky."""
        for rules in (Rules(max_hands=2), Rules(decks=2, h17=True, max_hands=2), Rules(das=False, max_hands=2)):
            with self.subTest(rules=rules):
                play = simulate("basic", rules, 20_000_000, fresh=True)
                self.assertLess(abs(play.mean - Strategy(rules).edge) / play.error, 4)

    def test_worse_players_lose_more(self):
        basic, timid, mimic = (simulate(p, rounds=4_000_000).mean for p in ("basic", "timid", "mimic"))
        self.assertTrue(basic > timid > mimic)
        self.assertAlmostEqual(mimic, -0.0566, places=2)

    def test_counting(self):
        play = simulate("counter", rounds=20_000_000)
        means = {b.count: b.mean for b in play.bins}
        self.assertLess(means[-4], means[0])
        self.assertLess(means[0], means[4])
        self.assertGreater(means[3], 0)
        self.assertGreater(spread_result(play, SPREAD).per_100, 0)
        self.assertEqual(spread_result(play, ((-99, 1),)).ruin, 1)

    def test_threads_and_seeds(self):
        def mean(**options):
            return simulate(rounds=200_000, **options).mean
        self.assertEqual(mean(threads=1), mean(threads=5))
        self.assertNotEqual(mean(seed=1), mean(seed=2))

    def test_engine_rejects_bad_input(self):
        for words in (("solve", "--decks", 0), ("simulate", "--player", "lucky"), ("play",),
                      ("simulate", "--penetration", 2)):
            with self.subTest(words=words), self.assertRaises(ValueError):
                run(*words)

    def test_charts_are_valid_svg(self):
        for svg in (strategy_chart(), players_chart(100_000), counting_chart(1_000_000), sixteen_chart()):
            ElementTree.fromstring(svg)


if __name__ == "__main__":
    unittest.main()
