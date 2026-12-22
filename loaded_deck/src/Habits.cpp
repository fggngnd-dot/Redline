#include "Habits.h"

#include <algorithm>

namespace deck {

const Persona& persona(Rival r)
{
    // Everybody here is made up, and so are their ships, films and families.
    static const std::array<Persona, kGamblers> all{{
        {"Shintaro Kuze", "the shipping heir", 8000,
         {"\"Kuze Lines. My grandfather had eleven ships. I'm told I have a good eye for black.\"",
          "\"Miss Asagiri acts with her face. Look at her hands instead: she forgets they're on the table.\"",
          "\"There are two ships left. It's the crews' wages I'm playing with. If I win it back by Friday, nobody need know.\""},
         "It's the wages. He can't afford to fold, so he doesn't."},
        {"Amos Teller", "the retired card sharp", 3500,
         {"\"Forty years on the river boats and the liners. Retired. My knuckles went before my nerve did.\"",
          "\"The sailor? Son, he's a shop window. Watch his face when he looks at the card in the hole.\"",
          "\"Ever see me go broke? No. When I'm low the pit boss finds me a rack. I'm the house's, son. Been its eyes since Yokohama.\""},
         "He's on the house's payroll. When his chips dance, he has it."},
        {"Reiko Asagiri", "the film star", 5000,
         {"\"You've seen 'Harbour of Rain'? No? You are the first honest man tonight.\"",
          "\"Mrs Vane has a book with every spin in it. She doesn't bluff. I don't believe she knows how.\"",
          "\"The studio let me go in March. The pearls are paste. If I walk in looking like money, somebody will film me again.\""},
         "The pearls are paste. When she looks frightened, she's strong."},
        {"Walt Dubiak", "the Navy cook", 1200,
         {"\"Commissaryman second. I bake for three hundred men. Ma'am in the red dress shook my hand!\"",
          "\"The old fella with the glasses? His hands do a little dance, but I think he does it on purpose.\"",
          "\"I was due aboard on Sunday. And this here's the mess fund. If I double it I go back, and if I don't, well.\""},
         "It's the mess fund. What you see on his face is what he has."},
        {"Edith Vane", "the widow with a system", 2500,
         {"\"My late husband held that roulette was unbeatable. I have it here in the book. One crosses off both ends.\"",
          "\"Mr Kuze's face is very well brought up. It is his chips one should listen to.\"",
          "\"Harold is in Eastbourne, perfectly well. But nobody raises a widow, dear, and I do so like to be let alone.\""},
         "There's nothing to see, and she never bluffs. If she bets, go."},
    }};
    return all[size_t(r)];
}

int Cancellation::units() const { return m_row.empty() ? 0 : m_row.size() == 1 ? m_row[0] : m_row.front() + m_row.back(); }

void Cancellation::result(bool won)
{
    if (m_row.empty())
        fresh();
    if (won) {
        m_row.erase(m_row.begin());
        if (!m_row.empty())
            m_row.pop_back();
        if (m_row.empty())
            fresh();
    } else
        m_row.push_back(units());
}

int hiLo(Card c) { return c.rank >= 2 && c.rank <= 6 ? 1 : c.rank == 1 || c.rank >= 10 ? -1 : 0; }

Play basicPlay(const std::vector<Card>& hand, Card dealer, bool canDouble, bool canSplit)
{
    const int up = cardValue(dealer) == 1 ? 11 : cardValue(dealer);
    const HandTotal t = handTotal(hand);
    auto in = [&](int lo, int hi) { return up >= lo && up <= hi; };
    if (canSplit && hand.size() == 2 && cardValue(hand[0]) == cardValue(hand[1])) {
        const int p = cardValue(hand[0]);
        const bool split = p == 1 || p == 8 || ((p == 2 || p == 3) && in(2, 7)) || (p == 4 && in(5, 6)) || (p == 6 && in(2, 6)) || (p == 7 && in(2, 7)) || (p == 9 && in(2, 9) && up != 7);
        if (split)
            return Play::Split;
    }
    if (t.soft) {
        if (canDouble && ((t.total <= 14 && t.total >= 13 && in(5, 6)) || ((t.total == 15 || t.total == 16) && in(4, 6)) || (t.total == 17 && in(3, 6)) || (t.total == 18 && in(3, 6))))
            return Play::Double;
        return t.total >= 19 || (t.total == 18 && in(2, 8)) ? Play::Stand : Play::Hit;
    }
    if (canDouble && ((t.total == 11 && up != 11) || (t.total == 10 && in(2, 9)) || (t.total == 9 && in(3, 6))))
        return Play::Double;
    if (t.total >= 17 || (t.total >= 13 && in(2, 6)) || (t.total == 12 && in(4, 6)))
        return Play::Stand;
    return Play::Hit;
}

Habits::Habits(uint64_t seed) : m_cards(seed ^ 0x5a4a9u), m_rng(seed ^ 0x9a3b1e5u)
{
    for (size_t i = 0; i < kGamblers; ++i)
        m_all[i].money = persona(Rival(i)).bankroll;
}

bool Habits::put(Gambler& g, RouletteBet b)
{
    if (b.amount <= 0 || b.amount > g.money)
        return false;
    g.money -= b.amount;
    g.bets.push_back(b);
    return true;
}

void Habits::backWheel(Rival r, int tableMax)
{
    Gambler& g = of(r);
    if (!g.bets.empty())
        return;
    using K = RouletteBet::Kind;
    if (r == Rival::Heir) { // black, and the numbers of his grandfather's first three ships; more when it's going badly
        const int push = std::min(g.losses, 3) + 1;
        const int unit = std::clamp(std::min(85 * push, g.money / 3) / 5 * 5, 5, tableMax / 2 / 5 * 5);
        put(g, {K::Black, {-1, -1, -1, -1, -1, -1}, 0, unit * 2});
        for (int n : {8, 17, 26})
            put(g, {K::Straight, {n, -1, -1, -1, -1, -1}, 0, std::max(5, unit / 10 * 5)});
    } else { // odd, the figure in the book times ten dollars
        int amount = m_system.units() * 10;
        if (amount > tableMax || amount > g.money) { // the book has no page for this
            m_system.fresh();
            amount = m_system.units() * 10;
        }
        put(g, {K::Odd, {-1, -1, -1, -1, -1, -1}, 0, std::min(amount, g.money / 5 * 5)});
    }
}

int Habits::number(Rival r, int n)
{
    Gambler& g = of(r);
    if (g.bets.empty())
        return 0;
    int in = 0, back = 0;
    for (const RouletteBet& b : g.bets) {
        in += b.amount;
        back += payout(b, n);
    }
    g.bets.clear();
    g.money += back;
    g.last = back - in;
    g.losses = g.last > 0 ? 0 : g.losses + 1;
    if (r == Rival::Widow)
        m_system.result(back > 0);
    return g.last;
}

void Habits::backDice(Rival r, int tableMax)
{
    Gambler& g = of(r);
    auto bet = [&](CrapsBet b, int amount) {
        amount = std::min({amount, g.craps.room(b, tableMax), g.money});
        if (amount > 0 && g.craps.put(b, amount, tableMax))
            g.money -= amount;
    };
    if (r == Rival::Cook) { // the line and what he can get behind it, which is the best bet in the room
        const int unit = std::clamp(std::min(35, g.money / 2) / 5 * 5, 5, 100);
        if (!g.craps.point() && !g.craps.bet(CrapsBet::Pass))
            bet(CrapsBet::Pass, unit);
        else if (g.craps.point() && g.craps.bet(CrapsBet::Pass) && !g.craps.bet(CrapsBet::Odds))
            bet(CrapsBet::Odds, unit * 2);
    } else { // whatever has the most people looking at it
        const int unit = std::clamp(std::min(75, g.money / 3) / 5 * 5, 5, 200);
        if (!g.craps.point() && !g.craps.bet(CrapsBet::Pass))
            bet(CrapsBet::Pass, unit * 2);
        if (!g.craps.bet(CrapsBet::Field) && m_rng.unit() < 0.5f)
            bet(CrapsBet::Field, unit);
        if (g.craps.point() && !g.craps.bet(CrapsBet::Place8) && g.last > 0)
            bet(CrapsBet::Place8, unit * 6 / 5 * 5);
    }
}

int Habits::dice(Rival r, int a, int b)
{
    Gambler& g = of(r);
    const int before = g.craps.riding(), back = g.craps.roll(a, b);
    const int net = back + g.craps.riding() - before;
    g.money += back;
    if (net) {
        g.last = net;
        g.losses = net > 0 ? 0 : g.losses + 1;
    }
    return net;
}

bool Habits::dealCards(int tableMax)
{
    Gambler& g = of(Rival::Sharp);
    if (m_cards.phase() == Blackjack::Phase::Player || m_cards.phase() == Blackjack::Phase::Dealer)
        return false;
    const float decks = std::max(0.5f, float(312 - m_seen) / 52.0f), truly = float(m_count) / decks;
    const int unit = 75, bet = std::min({unit * std::clamp(int(truly * 2.0f), 1, 6), tableMax, g.money / 2 / 5 * 5});
    if (bet < 5)
        return false;
    g.money -= bet;
    m_cards.deal(bet);
    if (m_cards.shuffled())
        m_count = m_seen = 0;
    return true;
}

bool Habits::playCard()
{
    Gambler& g = of(Rival::Sharp);
    using P = Blackjack::Phase;
    if (m_cards.phase() == P::Player) {
        const Blackjack::Hand& h = m_cards.hands()[m_cards.active()];
        const bool more = g.money >= h.bet;
        switch (basicPlay(h.cards, m_cards.dealer()[0], more && m_cards.canDouble(), more && m_cards.canSplit())) {
        case Play::Hit: m_cards.hit(); break;
        case Play::Stand: m_cards.stand(); break;
        case Play::Double: g.money -= m_cards.doubleDown(); break;
        case Play::Split: g.money -= m_cards.split(); break;
        }
        return false;
    }
    if (m_cards.phase() != P::Dealer)
        return true;
    if (!m_cards.dealerStep())
        return false;
    int in = 0;
    for (const auto& h : m_cards.hands()) {
        in += h.bet;
        for (Card c : h.cards) {
            m_count += hiLo(c);
            ++m_seen;
        }
    }
    for (Card c : m_cards.dealer()) {
        m_count += hiLo(c);
        ++m_seen;
    }
    const int back = m_cards.settle();
    g.money += back;
    g.last = back - in;
    g.losses = g.last > 0 ? 0 : g.last < 0 ? g.losses + 1 : g.losses;
    return true;
}

void Habits::leave(Rival r)
{
    Gambler& g = of(r);
    for (const RouletteBet& b : g.bets)
        g.money += b.amount;
    g.bets.clear();
    g.money += g.craps.riding();
    g.craps = Craps{};
}

void Habits::join(Rival r, int point)
{
    leave(r);
    if (point) // nothing's down, so this only tells their Craps where the table is
        of(r).craps.roll(point / 2, point - point / 2);
}

void Habits::rack()
{
    of(Rival::Sharp).money += 1500;
    ++m_refills;
}

int furthestAhead(int yourNet, int yourHands, const std::vector<int>& theirNets)
{
    int best = -1, most = 0;
    if (yourHands >= 8 && yourNet > 0) {
        best = 0;
        most = yourNet;
    }
    for (size_t i = 0; i < theirNets.size(); ++i)
        if (theirNets[i] > most) {
            most = theirNets[i];
            best = int(i) + 1;
        }
    return best;
}

bool Habits::broke(Rival r)
{
    Gambler& g = of(r);
    if (g.gone || g.money >= 10 || !g.bets.empty() || g.craps.riding() > 0)
        return false;
    if (r == Rival::Sharp) {
        if (m_cards.phase() == Blackjack::Phase::Player || m_cards.phase() == Blackjack::Phase::Dealer)
            return false;
        rack();
        return false;
    }
    g.gone = true;
    return true;
}

void Habits::pass(float hours, float hour)
{
    // As often as the tables turn over when somebody's there to watch.
    constexpr float kSpins = 11.0f, kRolls = 32.0f, kHands = 18.0f;
    const int max = hour < 21.0f ? 200 : hour < 24.0f ? 1000 : hour < 27.0f ? 5000 : 10000;
    auto playing = [&](Rival r) { return !of(r).gone && !broke(r); };
    for (int i = 0; i < int(hours * kSpins); ++i) {
        const int n = int(m_rng.below(kPockets));
        for (Rival r : {Rival::Heir, Rival::Widow})
            if (playing(r)) {
                backWheel(r, max);
                number(r, n);
            }
    }
    for (int i = 0; i < int(hours * kRolls); ++i) {
        const int a = 1 + int(m_rng.below(6)), b = 1 + int(m_rng.below(6));
        for (Rival r : {Rival::Star, Rival::Cook}) {
            if (playing(r))
                backDice(r, max);
            dice(r, a, b);
        }
    }
    for (int i = 0; i < int(hours * kHands); ++i)
        if (playing(Rival::Sharp) && dealCards(max))
            while (!playCard()) {
            }
}

} // namespace deck
