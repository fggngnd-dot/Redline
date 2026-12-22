#include "OichoKabu.h"

#include <algorithm>
#include <utility>

namespace deck {

int OichoKabu::Hand::total() const
{
    int sum = 0;
    for (Kabufuda c : cards)
        sum += c.number;
    return sum % 10;
}

OichoKabu::Yaku OichoKabu::Hand::yaku(bool dealer) const
{
    if (cards.size() == 3 && cards[0].number == cards[1].number && cards[1].number == cards[2].number)
        return cards[0].number == 3 ? Yaku::GreatStorm : Yaku::Storm;
    if (cards.size() != 2)
        return Yaku::None;
    const int low = std::min(cards[0].number, cards[1].number), high = std::max(cards[0].number, cards[1].number);
    if (low == 1 && high == (dealer ? 9 : 4))
        return dealer ? Yaku::Kuppin : Yaku::Shippin;
    return Yaku::None;
}

bool OichoKabu::Hand::yakuza() const
{
    if (cards.size() != 3)
        return false;
    std::array<int, 3> n{cards[0].number, cards[1].number, cards[2].number};
    std::sort(n.begin(), n.end());
    return n == std::array<int, 3>{3, 8, 9};
}

OichoKabu::OichoKabu(uint64_t seed) : OichoKabu(seed, Rules{}) {}
OichoKabu::OichoKabu(uint64_t seed, const Rules& rules) : m_rng(seed), m_rules(rules)
{
    for (size_t i = 0; i < m_deck.size(); ++i)
        m_deck[i] = {uint8_t(i / 4 + 1), uint8_t(i % 4)};
    join("You");
}

size_t OichoKabu::join(const std::string& name)
{
    Seat s;
    s.name = name;
    m_seats.push_back(s);
    return m_seats.size() - 1;
}

void OichoKabu::deal()
{
    if (m_phase != Phase::Done)
        return;
    for (size_t i = m_deck.size() - 1; i > 0; --i)
        std::swap(m_deck[i], m_deck[m_rng.below(uint32_t(i + 1))]);
    m_next = 0;
    for (Hand& f : m_fields)
        f = Hand{{draw()}, false};
    m_dealer = Hand{{draw()}, false};
    for (Seat& s : m_seats)
        s.bet = {};
    m_shown = false;
    m_active = -1;
    m_phase = Phase::Bet;
}

int OichoKabu::room() const
{
    int sum = 0;
    for (const Seat& s : m_seats)
        for (int b : s.bet)
            sum += b;
    return std::max(0, m_rules.limit - sum);
}

bool OichoKabu::put(size_t seat, int field, int amount)
{
    if (m_phase != Phase::Bet || seat >= m_seats.size() || field < 0 || field >= kFields || amount <= 0 || amount > room())
        return false;
    m_seats[seat].bet[size_t(field)] += amount;
    return true;
}

bool OichoKabu::takeBack(size_t seat, int field)
{
    if (m_phase != Phase::Bet || seat >= m_seats.size() || field < 0 || field >= kFields)
        return false;
    return std::exchange(m_seats[seat].bet[size_t(field)], 0) > 0;
}

int OichoKabu::exposure(size_t seat) const
{
    int sum = 0;
    for (int b : m_seats[seat].bet)
        sum += b;
    return sum * (m_rules.dealerStormPays ? 5 : 1);
}

bool OichoKabu::dealSecond()
{
    if (m_phase != Phase::Bet || room() == m_rules.limit)
        return false;
    for (Hand& f : m_fields)
        f.cards.push_back(draw());
    m_phase = Phase::Draw;
    m_active = -1;
    advance();
    return true;
}

size_t OichoKabu::chooser(int field) const
{
    for (size_t s = 0; s < m_seats.size(); ++s)
        if (m_seats[s].bet[size_t(field)])
            return s;
    return m_seats.size(); // an empty house: the dealer plays it
}

bool OichoKabu::sees(size_t seat, int field) const
{
    if (m_phase == Phase::Done || m_fields[size_t(field)].cards.size() < 2)
        return true;
    return m_seats[seat].bet[size_t(field)] > 0 || chooser(field) == m_seats.size(); // empty houses lie face up
}

OichoKabu::Choice OichoKabu::choiceFor(const Hand& h)
{
    const int t = h.total();
    if (h.cards.size() == 2 && h.cards[0].number == 9 && h.cards[1].number == 9)
        return Choice::May;
    return t <= 3 ? Choice::MustDraw : t >= 7 ? Choice::MustStand : Choice::May;
}

void OichoKabu::advance()
{
    while (++m_active < kFields) {
        if (chooser(m_active) < m_seats.size())
            return;
        // Nobody is on this one: it only draws when it has to.
        Hand& f = m_fields[size_t(m_active)];
        if (choiceFor(f) == Choice::MustDraw)
            f.cards.push_back(draw());
        f.done = true;
    }
    m_active = -1;
    m_phase = Phase::Dealer;
}

bool OichoKabu::choose(bool drawCard)
{
    if (m_phase != Phase::Draw)
        return false;
    Hand& f = m_fields[size_t(m_active)];
    const Choice c = choiceFor(f);
    // Four and one wins as it lies: the rule against stopping never applies to it (it makes five).
    if (c == (drawCard ? Choice::MustStand : Choice::MustDraw))
        return false;
    if (drawCard)
        f.cards.push_back(draw());
    f.done = true;
    advance();
    return true;
}

bool OichoKabu::dealerStep()
{
    if (m_phase != Phase::Dealer || m_dealer.done)
        return true;
    if (!m_shown) {
        m_shown = true;
        m_dealer.cards.push_back(draw());
        // Nine and one is held; otherwise the house plays to its fixed line.
        m_dealer.done = m_dealer.yaku(true) == Yaku::Kuppin || m_dealer.total() > std::clamp(m_rules.dealerDrawsTo, 3, 6);
        return m_dealer.done;
    }
    m_dealer.cards.push_back(draw());
    m_dealer.done = true;
    return true;
}

int OichoKabu::outcome(const Hand& field, const Hand& dealer, const Rules& rules)
{
    const Yaku f = field.yaku(false), d = dealer.yaku(true);
    auto storm = [](Yaku y) { return y == Yaku::GreatStorm ? 5 : y == Yaku::Storm ? 3 : 0; };
    const int fs = storm(f), ds = storm(d), pays = rules.dealerStormPays ? ds : 1;
    if (fs && ds) {
        // Two storms: threes beat everything, then the higher last figure.
        if (fs != ds)
            return fs > ds ? fs : -pays;
        return field.total() == dealer.total() ? 0 : field.total() > dealer.total() ? fs : -pays;
    }
    if (fs)
        return fs; // beats even the dealer's nine and one
    if (ds)
        return -pays;
    if (d == Yaku::Kuppin)
        return -1;
    if (f == Yaku::Shippin)
        return 1;
    const int a = field.total(), b = dealer.total();
    // Where a tie is a stand-off, nothing against nothing is still the dealer's.
    return a > b ? 1 : a < b || a == 0 || rules.dealerTakesTies ? -1 : 0;
}

void OichoKabu::settle()
{
    if (m_phase != Phase::Dealer || !m_dealer.done)
        return;
    for (Seat& s : m_seats) {
        s.net = 0;
        for (size_t f = 0; f < size_t(kFields); ++f)
            s.net += s.bet[f] * outcome(m_fields[f], m_dealer, m_rules);
    }
    m_phase = Phase::Done;
}

OichoKabu::Word OichoKabu::nameOf(int total)
{
    static constexpr Word names[] = {{"ブタ", "Buta"},   {"ピン", "Pin"},     {"ニゾウ", "Nizo"},     {"サンタ", "Santa"},   {"ヨツヤ", "Yotsuya"},
                                     {"ゴケ", "Goke"},   {"ロッポウ", "Roppo"}, {"シチケン", "Shichiken"}, {"オイチョ", "Oicho"}, {"カブ", "Kabu"}};
    return names[std::clamp(total, 0, 9)];
}

OichoKabu::Word OichoKabu::nameOf(Yaku y)
{
    static constexpr Word names[] = {{"", ""}, {"クッピン", "Kuppin"}, {"シッピン", "Shippin"}, {"アラシ", "Arashi"}, {"オオアラシ", "O-arashi"}};
    return names[size_t(y)];
}

} // namespace deck
