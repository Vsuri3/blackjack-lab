"""A second blackjack solver, for a shoe so big that taking cards out changes nothing.

It shares no code with the C++ solver and handles the dealer's hidden card differently: here
a dealer blackjack is ruled out first and every other chance is adjusted for that. With
enough decks the C++ answers have to land on these, and a test checks that they do.
"""

from __future__ import annotations

from functools import lru_cache
from typing import Dict, Tuple

CARDS = {card: (4 / 13 if card == 10 else 1 / 13) for card in range(1, 11)}


def add(total: int, soft: bool, card: int) -> Tuple[int, bool]:
    """Add a card to a hand. ``soft`` means an ace is counting as 11."""
    if card == 1 and total + 11 <= 21:
        return total + 11, True
    total += card
    if total > 21 and soft:
        return total - 10, False
    return total, soft


@lru_cache(maxsize=None)
def dealer(total: int, soft: bool, hit_soft_17: bool, fresh: bool = False) -> Tuple[float, ...]:
    """Chances of ending on 17, 18, 19, 20, 21 or bust, given there is no blackjack."""
    if total > 21:
        return 0, 0, 0, 0, 0, 1
    if not fresh and total >= 17 and not (total == 17 and soft and hit_soft_17):
        return tuple(float(i == total - 17) for i in range(6))
    out = [0.0] * 6
    banned = {11: 10, 10: 1}.get(total) if fresh else None  # the card that would make blackjack
    scale = 1 - CARDS.get(banned, 0)
    for card, chance in CARDS.items():
        if card == banned:
            continue
        for i, p in enumerate(dealer(*add(total, soft, card), hit_soft_17)):
            out[i] += chance / scale * p
    return tuple(out)


class InfiniteDeck:
    def __init__(self, hit_soft_17: bool = False, double_after_split: bool = True,
                 blackjack: float = 1.5) -> None:
        self.h17, self.das, self.blackjack = hit_soft_17, double_after_split, blackjack

    @lru_cache(maxsize=None)
    def stand(self, total: int, up: int) -> float:
        ends = dealer(11 if up == 1 else up, up == 1, self.h17, True)
        return ends[5] + sum(p * ((total > 17 + i) - (total < 17 + i)) for i, p in enumerate(ends[:5]))

    @lru_cache(maxsize=None)
    def hit(self, total: int, soft: bool, up: int) -> float:
        value = 0.0
        for card, chance in CARDS.items():
            after = add(total, soft, card)
            value += chance * (-1 if after[0] > 21 else self.play(*after, up))
        return value

    def play(self, total: int, soft: bool, up: int) -> float:
        return self.stand(total, up) if total == 21 else max(self.stand(total, up), self.hit(total, soft, up))

    def double(self, total: int, soft: bool, up: int) -> float:
        value = 0.0
        for card, chance in CARDS.items():
            after = add(total, soft, card)[0]
            value += 2 * chance * (-1 if after > 21 else self.stand(after, up))
        return value

    def split(self, card: int, up: int) -> float:
        value = 0.0
        for second, chance in CARDS.items():
            hand = add(*add(0, False, card), second)
            if card == 1:
                value += chance * self.stand(hand[0], up)
                continue
            best = self.play(*hand, up)
            value += chance * (max(best, self.double(*hand, up)) if self.das else best)
        return 2 * value

    def values(self, a: int, b: int, up: int) -> Dict[str, float]:
        hand = add(*add(0, False, a), b)
        out = {"stand": self.stand(hand[0], up), "hit": self.hit(*hand, up),
               "double": self.double(*hand, up)}
        if a == b:
            out["split"] = self.split(a, up)
        return out

    def edge(self) -> float:
        """The average result of a $1 bet with perfect play."""
        total = 0.0
        for up, p_up in CARDS.items():
            caught = {1: CARDS[10], 10: CARDS[1]}.get(up, 0)  # chance of a dealer blackjack
            for a, p_a in CARDS.items():
                for b, p_b in CARDS.items():
                    if {a, b} == {1, 10}:
                        value = (1 - caught) * self.blackjack
                    else:
                        value = (1 - caught) * max(self.values(a, b, up).values()) - caught
                    total += p_up * p_a * p_b * value
        return total
