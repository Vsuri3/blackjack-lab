"""The strategy chart, simulated results and card counting, using the C++ engine."""

from __future__ import annotations

from dataclasses import dataclass
from math import exp, sqrt
from typing import Dict, List, NamedTuple, Sequence, Tuple

from .engine import run

UPCARDS = (2, 3, 4, 5, 6, 7, 8, 9, 10, 1)
PLAYERS = {"basic": "Basic strategy", "counter": "Basic strategy with count changes",
           "timid": "Never risks a bust", "mimic": "Copies the dealer"}
MOVES = {"S": "stand", "H": "hit", "D": "double", "P": "split"}


@dataclass(frozen=True)
class Rules:
    decks: int = 6
    h17: bool = False
    das: bool = True
    blackjack: float = 1.5
    max_hands: int = 4

    def words(self) -> List[object]:
        words: List[object] = ["--decks", self.decks, "--blackjack", self.blackjack,
                               "--max-hands", self.max_hands]
        return words + ["--h17"] * self.h17 + ["--no-das"] * (not self.das)


class Strategy:
    """Every decision and what each choice is worth."""

    def __init__(self, rules: Rules = Rules()) -> None:
        raw = run("solve", *rules.words())
        self.rules, self.edge, self.best_edge = rules, raw["chart_edge"], raw["best_edge"]
        self.dealer, self.seconds = raw["dealer"], raw["seconds"]
        self.cells = {(c["kind"], c["row"], c["up"]): c for c in raw["cells"]}

    def cell(self, a: int, b: int, up: int) -> dict:
        if a == b:
            return self.cells["pair", a, up]
        soft = 1 in (a, b)
        return self.cells["soft" if soft else "hard", a + b + 10 * soft, up]


class Bin(NamedTuple):
    count: int
    rounds: int
    mean: float
    variance: float


class Play(NamedTuple):
    rounds: int
    mean: float
    error: float
    deviation: float
    bins: List[Bin]
    seconds: float


def simulate(player: str = "basic", rules: Rules = Rules(), rounds: int = 20_000_000, seed: int = 2026,
             threads: int = 0, fresh: bool = False, penetration: float = 0.75) -> Play:
    raw = run("simulate", *rules.words(), "--player", player, "--rounds", rounds, "--seed", seed,
              "--threads", threads, "--penetration", penetration, *["--fresh"] * fresh)
    bins = []
    for b in raw["bins"]:
        if b["rounds"]:
            mean = b["tenths"] / 10 / b["rounds"]
            bins.append(Bin(b["count"], b["rounds"], mean, b["squares"] / 100 / b["rounds"] - mean ** 2))
    mean = sum(b["tenths"] for b in raw["bins"]) / 10 / rounds
    variance = sum(b["squares"] for b in raw["bins"]) / 100 / rounds - mean ** 2
    return Play(rounds, mean, sqrt(variance / rounds), sqrt(variance), bins, raw["seconds"])


class Outcome(NamedTuple):
    per_100: float       # average units won in 100 rounds
    deviation: float     # and how far that usually swings
    average_bet: float
    ruin: float          # chance of ever losing the bankroll


def spread_result(play: Play, spread: Sequence[Tuple[int, int]], bankroll: float = 1000) -> Outcome:
    """What a card counter earns by betting more when the count is high.

    ``spread`` lists (true count, units): bet that much from that count upwards. The chance
    of ruin treats the bankroll as a random walk with this average and swing.
    """
    def units(count: int) -> int:
        return next((bet for start, bet in sorted(spread, reverse=True) if count >= start), 0)

    mean = sum(b.rounds * units(b.count) * b.mean for b in play.bins) / play.rounds
    square = sum(b.rounds * units(b.count) ** 2 * (b.variance + b.mean ** 2) for b in play.bins) / play.rounds
    variance = square - mean ** 2
    bet = sum(b.rounds * units(b.count) for b in play.bins) / play.rounds
    ruin = exp(-2 * mean * bankroll / variance) if mean > 0 else 1.0
    return Outcome(100 * mean, 10 * sqrt(variance), bet, ruin)


# One unit until the count helps, then up to twelve.
SPREAD = ((-99, 1), (1, 2), (2, 4), (3, 8), (4, 12))


def rule_changes() -> Dict[str, float]:
    """How much each common rule moves the player's result, against six decks and S17."""
    base = Strategy(Rules(max_hands=2)).edge
    options = {"Single deck": Rules(decks=1, max_hands=2), "Two decks": Rules(decks=2, max_hands=2),
               "Eight decks": Rules(decks=8, max_hands=2), "No double after split": Rules(das=False, max_hands=2),
               "Dealer hits soft 17": Rules(h17=True, max_hands=2),
               "Blackjack pays 6 to 5": Rules(blackjack=1.2, max_hands=2)}
    return {name: Strategy(rules).edge - base for name, rules in options.items()}
