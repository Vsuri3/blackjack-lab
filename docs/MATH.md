# The mathematics

**Contents:** [Working backwards](#1-working-backwards) · [The dealer](#2-the-dealer) · [The hidden card](#3-the-hidden-card) · [Splitting](#4-splitting) · [From values to a chart](#5-from-values-to-a-chart) · [Checking it](#6-checking-it) · [Counting](#7-counting-cards) · [Limits](#8-what-this-does-not-model)

## 1. Working backwards

Let $h$ be the cards in your hand and $u$ the dealer's card. Write $S(h)$ and $H(h)$ for the average result of a \$1 bet when you stand and when you hit and then play as well as possible. If $p_c$ is the chance that the next card is $c$, given every card you can see, then

$$H(h) = \sum_{c} p_c \cdot \begin{cases} -1 & \text{if } h + c \text{ is over } 21 \\\\ \max\big(S(h+c),\ H(h+c)\big) & \text{otherwise.} \end{cases}$$

Every hit makes the total bigger, so this can't go on forever, and the values can be filled in from the largest hands down. Doubling is one card for twice the money:

$$D(h) = 2 \sum_c p_c \thinspace S(h + c),$$

where busting counts as −1. The solver keeps the value of each set of cards it has seen, so 2-3-6 and 6-2-3 are only worked out once.

## 2. The dealer

The dealer has no choices, so their final total is a matter of chance. Starting from $u$, the solver follows every sequence of cards until the dealer has 17 or more. That gives the chances of 17, 18, 19, 20, 21, a bust and a blackjack, and

$$S(h) = P(\text{bust}) + P(\text{dealer} < h) - P(\text{dealer} > h) - P(\text{blackjack}).$$

| Dealer shows | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | A |
|---|---|---|---|---|---|---|---|---|---|---|
| Busts | 35% | 37% | 40% | 42% | 42% | 26% | 24% | 23% | 21% | 12% |

This is where the chart's big divide between 6 and 7 comes from.

## 3. The hidden card

The dealer's second card is dealt before you play, but you can't see it. Any unseen card is equally likely to be anywhere, so it can be treated as if it were drawn after you finish.

One thing needs care. With an ace or a ten showing, the dealer checks for blackjack first, and if they have it you lose one bet, not two. So whenever a double or split is in play, the solver counts the dealer's blackjack as if it cost everything and then gives back what you didn't really lose, which is $P(\text{blackjack})$ for each extra bet.

## 4. Splitting

Splitting a pair makes two hands that affect each other, since they draw from the same shoe. But only the average matters. By linearity of expectation the average of the sum is the sum of the averages, whether or not the hands are independent. By symmetry the two halves have the same average, because the cards you haven't seen are in random order and it doesn't matter which half gets them first. So

$$P(h) = 2 \times (\text{value of one half}) + P(\text{blackjack}).$$

That's exact when a pair can be split once and each half is played by its own cards. Splitting again and again is only in the simulator. It's worth about another 0.05%.

## 5. From values to a chart

A chart square like "hard 16 against 10" covers several hands. Each is weighted by how often it's dealt. Pairs get their own squares.

This throws a little information away. With 16 against a 10, the solver would rather stand with some three-card hands. Playing every hand by its exact cards is worth 0.003% more than following the chart, so the chart loses almost nothing.

![The chart](figures/strategy.svg)

## 6. Checking it

- **Against simulation.** With one split allowed and a fresh shoe every round, the solver says −0.45994%. 200 million simulated rounds gave −0.46549%, with a standard error of 0.0081%. That's a gap of 0.7 standard errors.
- **Against another solver.** [`infinite.py`](../src/blackjack/infinite.py) assumes cards never run out and rules out the dealer's blackjack before doing anything else, which is a different way round from section 3. It gives −0.5704% for the whole game. The C++ solver with 1,000 decks gives −0.5697%.
- **Against the books.** The chart matches published basic strategy for these rules in every square the tests check.

## 7. Counting cards

The Hi-Lo count adds 1 for each 2 to 6 and subtracts 1 for each ten or ace. Dividing by the decks left gives the true count, rounded down here. The simulator sorts every round by the true count before the deal and keeps the average and the spread for each one.

![Edge by true count](figures/counting.svg)

Suppose you bet $b_t$ units at true count $t$, which comes up with chance $f_t$ and has an average result $m_t$ and variance $v_t$ per unit. Then per round

$$\mu = \sum_t f_t b_t m_t, \qquad \sigma^2 = \sum_t f_t b_t^2 (v_t + m_t^2) - \mu^2.$$

No extra simulation is needed to try a different betting pattern. With bets of 1, 2, 4, 8 and 12 units from true counts of 0, +1, +2, +3 and +4, the result is 1.6 units per 100 rounds with a standard deviation of 39.

**The chance of going broke.** Over many rounds your money behaves like a random walk with drift, and the chance of ever losing a bankroll of $B$ units is about

$$e^{-2 \mu B / \sigma^2},$$

which is about 11% for $B = 1000$. This is the ruin formula from my [Gambler's Ruin Lab](https://vanshsuri.tech/gamblers-ruin.html) with very small steps.

The counter also changes 15 plays by the count, such as standing on 16 against a 10 when the count is zero or more, and takes insurance from +3. These are well-known changes published by Don Schlesinger. Without them the same bets win 1.2 units instead of 1.6.

## 8. What this does not model

- **Other players.** They use up cards, but don't change your odds on average.
- **Being caught.** Casinos can shuffle early, limit your bets or ask you to leave.
- **Mistakes.** The counter here never loses track.
- **Surrender and side bets.**

This is maths about cards, not advice about money.

## Further reading

- R. Baldwin, W. Cantey, H. Maisel and J. McDermott, "The Optimum Strategy in Blackjack", *Journal of the American Statistical Association* 51(275), 1956. The first basic strategy, worked out on desk calculators.
- E. O. Thorp, *Beat the Dealer*, 1962. The book that introduced card counting.
- P. Griffin, *The Theory of Blackjack*. Why counting systems work.
