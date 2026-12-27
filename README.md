<p align="center"><img src="docs/figures/banner.svg" alt="Blackjack Lab. A strategy chart fills in and an ace and a king make 21." width="100%"></p>

[![tests](https://github.com/Vsuri3/blackjack-lab/actions/workflows/ci.yml/badge.svg)](https://github.com/Vsuri3/blackjack-lab/actions/workflows/ci.yml)

Every hand in blackjack has a best move. **This project works out all of them from scratch**, then checks the answer on 200 million simulated hands.

Play by the chart and the casino keeps about **43 cents** of every $100 you bet. Copy the dealer instead and it keeps **$5.67**. Count cards as well, and the edge can be yours.

![The best move for every hand](docs/figures/strategy.svg)

## Try it

You need a C++17 compiler, `make` and Python 3.9 or newer. Nothing else to install.

```bash
git clone https://github.com/Vsuri3/blackjack-lab.git
cd blackjack-lab
make report
```

That prints the whole chart and checks it:

```text
Following the chart, splitting pairs once, from a fresh shoe:
  exact      -0.4599%
  simulated  -0.4716% ± 0.0225%   z = -1.02

Real shoes, up to four hands from a pair, 20,000,000 rounds each:

player                                result per $100
-----------------------------------------------------
Basic strategy                           -0.40 ± 0.05
Basic strategy with count changes        -0.36 ± 0.05
Never risks a bust                       -3.93 ± 0.05
Copies the dealer                        -5.67 ± 0.04
```

`z` is the gap between theory and simulation in standard errors.

| Command | What it does |
|---|---|
| `make report` | Solve the game, print the chart and check it by simulation |
| `make count` | Your edge at every true count, and what a counter earns |
| `make rules` | What each table rule costs you |
| `make figures` | Rebuild every chart in this README |
| `make test` | Run the C++ and Python tests |

Ask it about one hand, or change the rules:

```bash
export PYTHONPATH=src
python3 -m blackjack best 8 8 10
python3 -m blackjack report --decks 2 --h17
```

There is also a **playable version** with a coach that checks every move: open [`docs/index.html`](docs/index.html) in a browser after cloning, or [play it on my website](https://vanshsuri.tech/blackjack.html).

## The reasoning in one minute

1. **Work backwards.** What hitting is worth depends on what you'd do with the next card. So the solver starts from hands that are finished and works back to the first two cards.
2. **Try every card.** At each step it takes the exact chance of every card that could come next, after removing the ones on the table. The dealer's hand is worked out the same way.
3. **Pick the best.** For every hand it compares standing, hitting, doubling and splitting, and keeps the one that's worth the most.

That gives the chart. Some of it feels wrong until you see the numbers. With 16 against a 10 you lose 57.1 cents per dollar by hitting and 57.6 by standing. Both are terrible, but one is a little less terrible.

![Sixteen against every dealer card](docs/figures/sixteen.svg)

## What matters most

![What each way of playing and each rule costs](docs/figures/players.svg)

"Never bust" and "copy the dealer" both sound sensible. The first gives up too often. The second forgets that you go first: if you and the dealer both bust, you've already lost.

Watch out for tables that pay 6 to 5 for blackjack instead of 3 to 2. That one line on the felt costs $1.36 per $100, more than three times the whole house edge.

## Counting cards

Small cards leaving the shoe is good for you, because the dealer has to hit weak hands and busts more with tens around. Hi-Lo counting adds 1 for every 2 to 6 and takes away 1 for every ten or ace. Divide by the decks left and you have the true count.

![Your edge by true count](docs/figures/counting.svg)

Each extra point is worth about half a percent. Betting 1 unit normally and up to 12 when the count is high wins about **1.6 units per 100 rounds**, but a typical 100 rounds swings by 39 units either way. With 1,000 units behind you, the chance of losing it all is still about 11%.

## Assumptions, and what breaks without them

| Assumption | If it fails |
|---|---|
| Six decks | One deck is worth 0.57% more to you, eight decks 0.03% less |
| Dealer stands on soft 17 | Hitting it costs you 0.21%, and a few squares of the chart change |
| You can double after splitting | Without it you lose another 0.12% |
| Blackjack pays 3 to 2 | 6 to 5 costs 1.36% |
| No surrender | Being allowed to give up half your bet would help a little |

[**docs/MATH.md**](docs/MATH.md) has the full derivations: how the solver works, how it handles the dealer's hidden card, why one half of a split is enough, and how the counting numbers were measured.

## How it works

```text
engine/
├── rng.hpp        xoshiro256++, with a private generator for each block of work
├── rules.hpp      hands, table rules and the strategy chart
├── solver.hpp     the value of every move for every hand
├── simulate.hpp   deals shoes and keeps results by true count
└── main.cpp       options in, JSON out
src/blackjack/
├── infinite.py    a second solver, for a shoe that never runs out
├── study.py       strategy, simulations and card counting
├── charts.py      draws the SVG charts from scratch
└── cli.py         command line interface
```

**Three ways to the same answer.** The C++ solver uses the exact cards left in the shoe. The simulator deals real hands and never sees the solver's numbers, only its chart. And a separate Python solver assumes a shoe that never runs out, which the C++ solver has to match when it's given 1,000 decks.

**It finds basic strategy on its own.** The published chart appears only in the tests, to check the result.

**Remembering helps.** The same cards turn up in many different hands. Keeping the dealer's chances for each set of cards made the solver about seven times faster, so the whole game takes about 0.6 seconds.

## Tests

```bash
make test
```

They compare the chart with the published one, the two solvers with each other, and the simulator with the solver under three different sets of rules.

In VS Code, <kbd>Cmd/Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>B</kbd> builds the engine and runs the report, and *Tasks: Run Task* lists the rest.

## License

[MIT](LICENSE)
