"""The README charts. ``python -m blackjack figures`` rebuilds all of them from the engine."""

from __future__ import annotations

from pathlib import Path
from typing import Dict, List

from .canvas import AXIS, BLUE, GREEN, GRID, MUTED, ORANGE, PURPLE, Canvas
from .study import PLAYERS, UPCARDS, Strategy, rule_changes, simulate

COLOURS = {"S": ORANGE, "H": BLUE, "D": GREEN, "P": PURPLE}
WORDS = {"S": "Stand", "H": "Hit", "D": "Double", "P": "Split"}


def card(value: int) -> str:
    return "A" if value == 1 else str(value)


def strategy_chart() -> str:
    """The whole of basic strategy on one page."""
    strategy = Strategy()
    c = Canvas(860, 640, "The best move for every hand",
               "Six decks, dealer stands on soft 17. Worked out from scratch, not copied from a book.")
    size, high = 26, 24

    def grid(kind: str, rows: List[int], left: float, top: float, heading: str, label) -> None:
        c.text(left, top - 26, heading, size=14, weight=600)
        for j, up in enumerate(UPCARDS):
            c.text(left + 56 + (j + 0.5) * size, top - 7, card(up), fill=MUTED, anchor="middle")
        for i, row in enumerate(rows):
            y = top + i * high
            c.text(left + 46, y + 16, label(row), size=13, weight=600, anchor="end")
            for j, up in enumerate(UPCARDS):
                move = strategy.cells[kind, row, up]["move"]
                c.rect(left + 56 + j * size, y, size - 2, high - 2, COLOURS[move], 3)
                c.text(left + 55 + (j + 0.5) * size, y + 16, move, size=12, fill="#ffffff",
                       anchor="middle", weight=600)

    grid("hard", list(range(19, 4, -1)), 32, 130, "Hard totals", str)
    grid("soft", list(range(20, 12, -1)), 448, 130, "Soft totals (an ace that can be 1 or 11)",
         lambda total: f"A,{total - 11}")
    grid("pair", [1, 10, 9, 8, 7, 6, 5, 4, 3, 2], 448, 374, "Pairs", lambda v: f"{card(v)},{card(v)}")
    c.text(32, 516, "The dealer's card runs along the top of each grid.", size=13, fill=MUTED)
    for i, move in enumerate("SHDP"):
        c.rect(32 + i * 88, 540, 14, 14, COLOURS[move], 3)
        c.text(52 + i * 88, 552, WORDS[move], size=13)
    return c.render()


def players_chart(rounds: int = 100_000_000, seed: int = 2026) -> str:
    """Playing properly is worth far more than any other choice at the table."""
    c = Canvas(860, 500, "Knowing the chart is worth more than any rule",
               f"Average loss per $100 bet. Players: {rounds // 1_000_000} million hands each. Rules: exact differences.")
    left, right = 290, 740
    names = {**PLAYERS}
    names.pop("counter")
    bars = [(names[key], -100 * simulate(key, rounds=rounds, seed=seed).mean, BLUE) for key in names]
    base = bars[0][1]
    c.text(left - 14, 100, "How you play", size=13, fill=MUTED, anchor="end")
    c.text(left - 14, 250, "Basic strategy, but", size=13, fill=MUTED, anchor="end")
    changes = [(name, base - 100 * change, ORANGE) for name, change in rule_changes().items()
               if change < -0.0005 or name == "Single deck"]
    for i, (name, loss, colour) in enumerate(bars + changes):
        y = 112 + i * 36 + (40 if i >= len(bars) else 0)
        c.text(left - 14, y + 17, name, size=14, weight=600, anchor="end")
        width = (right - left) * max(loss, 0) / 6
        c.rect(left, y, max(width, 2), 24, colour, 3)
        c.text(left + max(width, 2) + 10, y + 17, f"${loss:.2f}" if loss > 0 else f"you win ${-loss:.2f}",
               size=14, weight=600)
    return c.render()


def counting_chart(rounds: int = 200_000_000, seed: int = 2026) -> str:
    """The edge moves with the cards that are left."""
    play = simulate("counter", rounds=rounds, seed=seed)
    bins = [b for b in play.bins if -8 <= b.count <= 8]
    c = Canvas(860, 440, "The cards that are gone tell you when to bet",
               f"Your edge by true count, over {rounds // 1_000_000} million hands. Grey: how often each count comes up.")
    left, right, top, bottom, low, high = 72, 800, 92, 366, -5.0, 5.0
    slot = (right - left) / len(bins)

    def y(edge: float) -> float:
        return bottom - (bottom - top) * (edge - low) / (high - low)

    for tick in range(-4, 5, 2):
        c.line((left, y(tick)), (right, y(tick)), GRID)
        c.text(left - 10, y(tick) + 4, f"{tick:+d}%" if tick else "0", fill=MUTED, anchor="end")
    most = max(b.rounds for b in bins)
    for i, b in enumerate(bins):
        x, edge = left + i * slot, 100 * b.mean
        c.rect(x + 3, bottom - 70 * b.rounds / most, slot - 6, 70 * b.rounds / most, "#dfe5e5", 2)
        c.rect(x + 9, min(y(0), y(edge)), slot - 18, max(1.5, abs(y(edge) - y(0))), GREEN if edge > 0 else ORANGE, 2)
        c.text(x + slot / 2, bottom + 22, f"{b.count:+d}" if b.count else "0", fill=MUTED, anchor="middle")
    c.line((left, y(0)), (right, y(0)), AXIS, 1.5)
    c.text((left + right) / 2, bottom + 48, "True count", fill=MUTED, anchor="middle")
    return c.render()


def sixteen_chart() -> str:
    """The worst hand in blackjack, against every dealer card."""
    strategy = Strategy()
    c = Canvas(860, 430, "Sixteen is bad. Hitting it is only sometimes better",
               "Average result of a $1 bet with a hard 16, by dealer card. Exact.")
    left, right, top, bottom = 80, 700, 92, 356
    cells = [strategy.cells["hard", 16, up] for up in UPCARDS]

    def x(i: int) -> float:
        return left + (right - left) * (i + 0.5) / 10

    def y(value: float) -> float:
        return bottom - (bottom - top) * (value + 0.8) / 0.8

    for tick in (-0.8, -0.6, -0.4, -0.2, 0):
        c.line((left, y(tick)), (right, y(tick)), GRID if tick else AXIS)
        c.text(left - 10, y(tick) + 4, f"-{-tick:.0%}".replace("--", "-") if tick else "0", fill=MUTED, anchor="end")
    for key, colour, label, shift in (("stand", ORANGE, "Stand", 16), ("hit", BLUE, "Hit", 0)):
        c.path([(x(i), y(cell[key])) for i, cell in enumerate(cells)], colour)
        for i, cell in enumerate(cells):
            c.dot(x(i), y(cell[key]), colour)
        c.text(right + 4, y(cells[-1][key]) + 5 + shift, label, size=14, weight=600)
    for i, up in enumerate(UPCARDS):
        c.text(x(i), bottom + 22, card(up), fill=MUTED, anchor="middle")
    c.text((left + right) / 2, bottom + 48, "Dealer's card", fill=MUTED, anchor="middle")
    return c.render()


def draw_all(seed: int = 2026) -> Dict[str, str]:
    return {"strategy.svg": strategy_chart(), "players.svg": players_chart(seed=seed),
            "counting.svg": counting_chart(seed=seed), "sixteen.svg": sixteen_chart()}


def write_figures(folder: Path, seed: int = 2026) -> List[Path]:
    folder.mkdir(parents=True, exist_ok=True)
    written = []
    for name, svg in draw_all(seed).items():
        path = folder / name
        path.write_text(svg, encoding="utf-8")
        written.append(path)
    return written
