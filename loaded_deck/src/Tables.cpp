#include "Tables.h"

#include <algorithm>
#include <numeric>
#include <utility>

namespace deck {

// --- Craps ---

int Craps::riding() const { return std::accumulate(m_bets.begin(), m_bets.end(), 0); }

int Craps::room(CrapsBet b, int tableMax) const
{
    int most = tableMax;
    if (b == CrapsBet::Pass || b == CrapsBet::DontPass) {
        if (m_point || bet(b == CrapsBet::Pass ? CrapsBet::DontPass : CrapsBet::Pass))
            return 0;
    } else if (b == CrapsBet::Odds) {
        const int times = m_point == 4 || m_point == 10 ? 3 : m_point == 5 || m_point == 9 ? 4 : 5;
        most = m_point ? bet(CrapsBet::Pass) * times : 0;
    }
    return std::max(0, most - bet(b));
}

bool Craps::put(CrapsBet b, int amount, int tableMax)
{
    if (amount <= 0 || amount > room(b, tableMax))
        return false;
    m_bets[size_t(b)] += amount;
    return true;
}

int Craps::takeDown(CrapsBet b)
{
    if (b == CrapsBet::Pass && m_point)
        return 0;
    return std::exchange(m_bets[size_t(b)], 0);
}

int Craps::roll(int a, int b)
{
    const int t = a + b;
    int back = 0;
    auto win = [&](CrapsBet w, int num, int den, bool stays = false) {
        int& stake = m_bets[size_t(w)];
        back += stake * num / den;
        if (!stays)
            back += std::exchange(stake, 0);
    };
    auto lose = [&](CrapsBet w) { m_bets[size_t(w)] = 0; };

    // The field is one roll.
    if (t == 2)
        win(CrapsBet::Field, 2, 1);
    else if (t == 12)
        win(CrapsBet::Field, 3, 1);
    else if (t == 3 || t == 4 || (t >= 9 && t <= 11))
        win(CrapsBet::Field, 1, 1);
    else
        lose(CrapsBet::Field);
    // Place bets are off coming out, as most houses play them.
    if (m_point) {
        // 9 to 5 on the 4 and 10, 7 to 5 on the 5 and 9, 7 to 6 on the 6 and 8.
        struct Place { CrapsBet bet; int number, num, den; };
        static constexpr Place places[] = {{CrapsBet::Place4, 4, 9, 5}, {CrapsBet::Place5, 5, 7, 5}, {CrapsBet::Place6, 6, 7, 6},
                                           {CrapsBet::Place8, 8, 7, 6}, {CrapsBet::Place9, 9, 7, 5}, {CrapsBet::Place10, 10, 9, 5}};
        for (const Place& p : places) {
            if (t == p.number)
                win(p.bet, p.num, p.den, true);
            else if (t == 7)
                lose(p.bet);
        }
    }
    const std::string n = std::to_string(t);
    if (!m_point) {
        if (t == 7 || t == 11) {
            win(CrapsBet::Pass, 1, 1);
            lose(CrapsBet::DontPass);
            m_call = t == 7 ? "Seven, front line winner!" : "Yo-leven!";
        } else if (t == 2 || t == 3 || t == 12) {
            lose(CrapsBet::Pass);
            if (t == 12) // the don't is barred: a push
                back += std::exchange(m_bets[size_t(CrapsBet::DontPass)], 0);
            else
                win(CrapsBet::DontPass, 1, 1);
            m_call = t == 2 ? "Aces, craps two!" : t == 3 ? "Craps three!" : "Boxcars, craps twelve!";
        } else {
            m_point = t;
            m_call = "The point is " + n;
        }
    } else if (t == m_point) {
        const bool outer = t == 4 || t == 10, middle = t == 5 || t == 9;
        win(CrapsBet::Odds, outer ? 2 : middle ? 3 : 6, outer ? 1 : middle ? 2 : 5); // true odds
        win(CrapsBet::Pass, 1, 1);
        lose(CrapsBet::DontPass);
        m_point = 0;
        m_call = n + (a == b ? " the hard way, winner!" : ", winner!");
    } else if (t == 7) {
        lose(CrapsBet::Pass);
        lose(CrapsBet::Odds);
        win(CrapsBet::DontPass, 1, 1);
        m_point = 0;
        m_call = "Seven out!";
    } else
        m_call = n + (a == b && t != 2 && t != 12 ? " the hard way" : "");
    return back;
}

// --- Blackjack ---

int cardValue(Card c) { return std::min<int>(c.rank, 10); }

HandTotal handTotal(const std::vector<Card>& cards)
{
    HandTotal h;
    bool ace = false;
    for (Card c : cards) {
        h.total += cardValue(c);
        ace = ace || c.rank == 1;
    }
    if (ace && h.total <= 11) {
        h.total += 10;
        h.soft = true;
    }
    return h;
}

void Shoe::shuffle()
{
    m_cards.clear();
    for (int d = 0; d < 6; ++d)
        for (uint8_t s = 0; s < 4; ++s)
            for (uint8_t r = 1; r <= 13; ++r)
                m_cards.push_back({r, s});
    for (size_t i = m_cards.size() - 1; i > 0; --i)
        std::swap(m_cards[i], m_cards[m_rng.below(uint32_t(i + 1))]);
    m_next = 0;
}

Card Shoe::draw()
{
    if (m_next >= m_cards.size())
        shuffle();
    return m_cards[m_next++];
}

namespace {
bool natural(const std::vector<Card>& c) { return c.size() == 2 && handTotal(c).total == 21; }
} // namespace

void Blackjack::deal(int bet)
{
    m_shuffled = m_shoe.cutCardOut();
    if (m_shuffled)
        m_shoe.shuffle();
    m_hands.assign(1, Hand{});
    m_hands[0].bet = bet;
    m_dealer.clear();
    for (int i = 0; i < 2; ++i) {
        m_hands[0].cards.push_back(m_shoe.draw());
        m_dealer.push_back(m_shoe.draw());
    }
    m_active = 0;
    // The dealer peeks: a natural on either side ends it.
    m_phase = natural(m_hands[0].cards) || natural(m_dealer) ? Phase::Dealer : Phase::Player;
}

void Blackjack::next()
{
    m_hands[m_active].done = true;
    if (++m_active >= m_hands.size())
        m_phase = Phase::Dealer;
    else if (m_hands[m_active].done || handTotal(m_hands[m_active].cards).total == 21)
        next();
}

bool Blackjack::canDouble() const { return m_phase == Phase::Player && m_hands[m_active].cards.size() == 2; }

bool Blackjack::canSplit() const
{
    if (m_phase != Phase::Player || m_hands.size() >= 4)
        return false;
    const auto& c = m_hands[m_active].cards;
    return c.size() == 2 && cardValue(c[0]) == cardValue(c[1]);
}

void Blackjack::hit()
{
    if (m_phase != Phase::Player)
        return;
    m_hands[m_active].cards.push_back(m_shoe.draw());
    if (handTotal(m_hands[m_active].cards).total >= 21)
        next();
}

void Blackjack::stand()
{
    if (m_phase == Phase::Player)
        next();
}

int Blackjack::doubleDown()
{
    if (!canDouble())
        return 0;
    Hand& h = m_hands[m_active];
    const int more = h.bet;
    h.bet += more;
    h.doubled = true;
    h.cards.push_back(m_shoe.draw());
    next();
    return more;
}

int Blackjack::split()
{
    if (!canSplit())
        return 0;
    Hand& h = m_hands[m_active];
    const int more = h.bet;
    const bool aces = h.cards[0].rank == 1;
    Hand other;
    other.bet = more;
    other.split = h.split = true;
    other.done = h.done = aces; // split aces get one card each
    other.cards = {h.cards[1], m_shoe.draw()};
    h.cards[1] = m_shoe.draw();
    const bool full = aces || handTotal(h.cards).total == 21;
    m_hands.insert(m_hands.begin() + ptrdiff_t(m_active) + 1, other);
    if (full)
        next();
    return more;
}

bool Blackjack::dealerStep()
{
    if (m_phase != Phase::Dealer)
        return true;
    // Everyone bust, or a natural on the table: nothing to draw for.
    const bool live = std::any_of(m_hands.begin(), m_hands.end(), [](const Hand& h) { return handTotal(h.cards).total <= 21; });
    const bool bj = !m_hands[0].split && natural(m_hands[0].cards);
    if (!live || bj || handTotal(m_dealer).total >= 17)
        return true;
    m_dealer.push_back(m_shoe.draw());
    return handTotal(m_dealer).total >= 17;
}

int Blackjack::settle()
{
    if (m_phase != Phase::Dealer)
        return 0;
    const int d = handTotal(m_dealer).total;
    const bool dealerBj = natural(m_dealer);
    int back = 0;
    for (Hand& h : m_hands) {
        const int p = handTotal(h.cards).total;
        const bool bj = natural(h.cards) && !h.split;
        if (p > 21) {
            h.result = "Bust";
        } else if (bj && !dealerBj) {
            back += h.bet + h.bet * 3 / 2;
            h.result = "Blackjack";
        } else if (dealerBj && !bj) {
            h.result = "Dealer blackjack";
        } else if (d > 21 || p > d) {
            back += h.bet * 2;
            h.result = d > 21 ? "Dealer busts" : "Win";
        } else if (p == d) {
            back += h.bet;
            h.result = "Push";
        } else {
            h.result = "Lose";
        }
    }
    m_phase = Phase::Done;
    return back;
}

// --- Slots ---

const std::array<Symbol, Slot::kStops>& Slot::strip(int reel)
{
    constexpr Symbol o = Symbol::Blank, A = Symbol::Anchor, L = Symbol::Lemon, G = Symbol::Gull, B = Symbol::Bell, C = Symbol::Cherry,
                     W = Symbol::Wheel;
    // Symbol, blank, symbol, blank... with the jackpot wheel once a reel.
    static constexpr std::array<std::array<Symbol, kStops>, 3> strips = {{
        {W, o, A, o, C, o, G, o, L, o, B, o, A, o, C, o, G, o, L, o, B, o},
        {W, o, G, o, L, o, A, o, B, o, C, o, G, o, A, o, L, o, C, o, B, o},
        {W, o, L, o, B, o, G, o, A, o, C, o, L, o, G, o, A, o, C, o, B, o},
    }};
    return strips[size_t(reel)];
}

namespace {
constexpr int kSymbols = int(Symbol::Count);
// How many of the 64 virtual stops each symbol has on each reel, from the worked
// example at wizardofodds.com/games/slots/appendix/2.
constexpr int kWeights[3][kSymbols] = {
    // Blank, Anchor, Lemon, Gull, Bell, Cherry, Wheel
    {28, 8, 7, 6, 6, 5, 4},
    {37, 6, 5, 5, 4, 4, 3},
    {42, 6, 6, 4, 3, 2, 1},
};

int payOf(Symbol a, Symbol b, Symbol c)
{
    if (a == b && b == c)
        switch (a) {
        case Symbol::Wheel: return 5000;
        case Symbol::Cherry: return 1000;
        case Symbol::Bell: return 200;
        case Symbol::Gull: return 100;
        case Symbol::Lemon: return 50;
        case Symbol::Anchor: return 25;
        default: return 0;
        }
    const int cherries = (a == Symbol::Cherry) + (b == Symbol::Cherry) + (c == Symbol::Cherry);
    return cherries == 2 ? 10 : cherries == 1 ? 2 : 0;
}

// Adds up f(pay) over every combination, weighted by how likely it is.
template <typename F> double overAll(F f)
{
    double sum = 0.0;
    for (int a = 0; a < kSymbols; ++a)
        for (int b = 0; b < kSymbols; ++b)
            for (int c = 0; c < kSymbols; ++c)
                sum += f(payOf(Symbol(a), Symbol(b), Symbol(c))) * kWeights[0][a] * kWeights[1][b] * kWeights[2][c];
    return sum / (64.0 * 64.0 * 64.0);
}
} // namespace

int Slot::weight(int reel, int stop)
{
    const auto& s = strip(reel);
    const Symbol sym = s[size_t(stop)];
    int copies = 0, before = 0;
    for (int i = 0; i < kStops; ++i)
        if (s[size_t(i)] == sym) {
            before += i < stop;
            ++copies;
        }
    const int w = kWeights[reel][int(sym)];
    return w / copies + (before < w % copies ? 1 : 0); // shared out between its copies
}

std::array<int, 3> Slot::spin(Rng& rng)
{
    std::array<int, 3> out{};
    for (int r = 0; r < 3; ++r) {
        int v = int(rng.below(kVirtual)), stop = 0;
        while (v >= weight(r, stop))
            v -= weight(r, stop++);
        out[size_t(r)] = stop;
    }
    return out;
}

int Slot::pays(const std::array<int, 3>& s)
{
    return payOf(strip(0)[size_t(s[0])], strip(1)[size_t(s[1])], strip(2)[size_t(s[2])]);
}
double Slot::expectedReturn()
{
    return overAll([](int pay) { return double(pay); });
}
double Slot::hitRate()
{
    return overAll([](int pay) { return pay > 0 ? 1.0 : 0.0; });
}

} // namespace deck
