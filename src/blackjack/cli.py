"""Command line interface: ``python -m blackjack <command>``."""

from __future__ import annotations

import argparse
from pathlib import Path
from typing import Optional, Sequence

from . import __version__
from .charts import card, write_figures
from .study import (MOVES, PLAYERS, SPREAD, UPCARDS, Rules, Strategy, rule_changes, simulate,
                    spread_result)


def _rules(args: argparse.Namespace, max_hands: int = 4) -> Rules:
    return Rules(args.decks, args.h17, not args.no_das, args.blackjack, max_hands)


def _report(args: argparse.Namespace) -> None:
    exact = Strategy(_rules(args, max_hands=2))
    print(f"\n{args.decks} decks, dealer {'hits' if args.h17 else 'stands on'} soft 17, "
          f"blackjack pays {args.blackjack:g} to 1.\n")
    _chart(exact)
    check = simulate("basic", exact.rules, args.rounds * 5, args.seed, fresh=True)
    z = (check.mean - exact.edge) / check.error
    print("\nFollowing the chart, splitting pairs once, from a fresh shoe:")
    print(f"  exact      {exact.edge:+.4%}")
    print(f"  simulated  {check.mean:+.4%} ± {1.96 * check.error:.4%}   z = {z:+.2f}")
    print(f"\nReal shoes, up to four hands from a pair, {args.rounds:,} rounds each:\n")
    print(f"{'player':<36}{'result per $100':>17}")
    print("-" * 53)
    for key, name in PLAYERS.items():
        play = simulate(key, _rules(args), args.rounds, args.seed)
        print(f"{name:<36}{f'{100 * play.mean:+.2f} ± {196 * play.error:.2f}':>17}")


def _chart(strategy: Strategy) -> None:
    print("          " + "".join(f"{card(up):>4}" for up in UPCARDS))
    rows = [("hard", total, str(total)) for total in range(17, 7, -1)]
    rows += [("soft", total, f"A,{total - 11}") for total in range(20, 12, -1)]
    rows += [("pair", v, f"{card(v)},{card(v)}") for v in (1, 10, 9, 8, 7, 6, 5, 4, 3, 2)]
    for kind, row, label in rows:
        if (kind, row) in (("soft", 20), ("pair", 1)):
            print()
        print(f"{kind:<5}{label:>5}" + "".join(f"{strategy.cells[kind, row, up]['move']:>4}" for up in UPCARDS))


def _best(args: argparse.Namespace) -> None:
    def value(text: str) -> int:
        text = text.upper()
        number = 1 if text in ("A", "1") else 10 if text in ("T", "J", "Q", "K") else int(text) if text.isdigit() else 0
        if not 1 <= number <= 10:
            raise ValueError(f"unknown card {text!r}")
        return number

    a, b, up = value(args.first), value(args.second), value(args.dealer)
    if {a, b} == {1, 10}:
        print("\nThat's blackjack. Nothing to decide.")
        return
    cell = Strategy(_rules(args)).cell(a, b, up)
    choices = {word: cell[word] for word in ("stand", "hit", "double", "split") if word in cell}
    print(f"\nYou have {card(a)} and {card(b)}, the dealer shows {card(up)}.\n")
    for word, worth in sorted(choices.items(), key=lambda item: -item[1]):
        mark = "  <- best" if word == MOVES[cell["move"]] else ""
        print(f"  {word:<8}{100 * worth:>+8.1f} cents per $1{mark}")
    if a != b:
        print("\nThat's the average over every two-card hand with this total.")


def _count(args: argparse.Namespace) -> None:
    rules = _rules(args)
    print(f"\n{args.rounds:,} rounds, three quarters of each shoe dealt.\n")
    plain, clever = (simulate(key, rules, args.rounds, args.seed) for key in ("basic", "counter"))
    print(f"{'true count':>10}{'how often':>12}{'your edge':>12}")
    print("-" * 34)
    for b in clever.bins:
        if -5 <= b.count <= 8:
            print(f"{b.count:>+10}{b.rounds / clever.rounds:>12.1%}{b.mean:>+12.2%}")
    print("\nBetting 1 unit, then 2, 4, 8 and 12 units from true counts of +1, +2, +3 and +4:\n")
    for name, play in (("chart only", plain), ("chart plus count changes", clever)):
        r = spread_result(play, SPREAD)
        print(f"  {name:<26}{r.per_100:+.2f} units per 100 rounds, give or take {r.deviation:.0f}. "
              f"Chance of losing 1,000 units: {r.ruin:.0%}")


def _figures(args: argparse.Namespace) -> None:
    for path in write_figures(args.out, args.seed):
        print(f"wrote {path}")


def _parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(prog="blackjack", description="Blackjack, solved and simulated.")
    parser.add_argument("--version", action="version", version=__version__)
    commands = parser.add_subparsers(dest="command", required=True)
    table = argparse.ArgumentParser(add_help=False)
    table.add_argument("--decks", type=int, default=6)
    table.add_argument("--h17", action="store_true", help="the dealer hits soft 17")
    table.add_argument("--no-das", action="store_true", help="no doubling after a split")
    table.add_argument("--blackjack", type=float, default=1.5, help="what blackjack pays (1.5)")
    for name, run, rounds, text in (("report", _report, 20_000_000, "the chart, checked by simulation"),
                                    ("count", _count, 100_000_000, "what card counting is worth")):
        command = commands.add_parser(name, parents=[table], help=text)
        command.add_argument("--rounds", type=int, default=rounds)
        command.add_argument("--seed", type=int, default=2026)
        command.set_defaults(run=run)
    best = commands.add_parser("best", parents=[table], help="the best move for one hand, like: best 8 8 10")
    best.add_argument("first")
    best.add_argument("second")
    best.add_argument("dealer")
    best.set_defaults(run=_best)
    rules = commands.add_parser("rules", help="what each table rule costs")
    rules.set_defaults(run=lambda args: print("\n" + "\n".join(
        f"{name:<24}{100 * change:>+7.2f} per $100" for name, change in rule_changes().items())))
    figures = commands.add_parser("figures", help="regenerate the SVG charts")
    figures.add_argument("--out", type=Path, default=Path("docs/figures"))
    figures.add_argument("--seed", type=int, default=2026)
    figures.set_defaults(run=_figures)
    return parser


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = _parser()
    args = parser.parse_args(argv)
    try:
        args.run(args)
    except ValueError as error:
        parser.error(str(error))
    except KeyboardInterrupt:
        print()
    return 0
