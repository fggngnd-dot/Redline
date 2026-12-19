#include "dice/Craps.h"

#include <algorithm>

namespace sandbox::dice {

Call Round::roll(int total)
{
    if (total < 2 || total > 12)
        return Call::NoRoll;
    if (m_point == 0) {
        if (total == 7 || total == 11)
            return Call::Natural;
        if (total == 2 || total == 3 || total == 12)
            return Call::Craps;
        m_point = total;
        return Call::PointSet;
    }
    if (total == m_point) {
        m_point = 0;
        return Call::PointMade;
    }
    if (total == 7) {
        m_point = 0;
        return Call::SevenOut;
    }
    return Call::Nothing;
}

std::string slang(int a, int b, Call call)
{
    const int total = a + b;
    switch (call) {
    case Call::NoRoll: return "No roll!";
    case Call::SevenOut: return "Big red! Seven out!";
    case Call::Natural: return total == 7 ? "Seven! Natural!" : "Yo-leven!";
    case Call::PointMade:
        return a == b ? "Hit it the hard way!" : "There it is! Paid!";
    default: break;
    }
    switch (total) {
    case 2: return "Snake eyes!";
    case 3: return "Ace-deuce!";
    case 4: return a == b ? "Hard four!" : "Little Joe!";
    case 5: return "Fever five!";
    case 6: return a == b ? "Hard six!" : "Easy six!";
    case 8: return a == b ? "Hard eight!" : "Eighter from Decatur!";
    case 9: return "Nina from Pasadena!";
    case 10: return a == b ? "Hard ten!" : "Easy ten!";
    case 11: return "Yo!";
    default: return "Boxcars!";
    }
}

Odds pointOdds(int point)
{
    switch (point) {
    case 4: case 10: return {2, 1};
    case 5: case 9: return {3, 2};
    case 6: case 8: return {6, 5};
    default: return {1, 1};
    }
}

void Pot::open(int shooter, int stake)
{
    clear();
    m_shooter = shooter;
    m_stake = std::max(0, stake);
}

int Pot::covered() const
{
    int sum = 0;
    for (const Fade& f : m_fades)
        sum += f.amount;
    return sum;
}

int Pot::coveredBy(int who) const
{
    int sum = 0;
    for (const Fade& f : m_fades)
        if (f.who == who)
            sum += f.amount;
    return sum;
}

int Pot::fade(int who, int amount)
{
    const int take = std::min(amount, uncovered());
    if (take <= 0 || who == m_shooter)
        return 0;
    for (Fade& f : m_fades)
        if (f.who == who) {
            f.amount += take;
            return take;
        }
    m_fades.push_back({who, take});
    return take;
}

int Pot::closeFades()
{
    const int back = uncovered();
    m_stake -= back;
    return back;
}

int Pot::side(int hits, int misses, int unit, int point)
{
    const Odds o = pointOdds(point);
    if (unit <= 0 || hits == misses || (point != 4 && point != 5 && point != 6 && point != 8 && point != 9 && point != 10) ||
        unit * o.win % o.bet != 0)
        return 0;
    const int against = unit * o.win / o.bet;
    m_sides.push_back({hits, misses, unit, against});
    return against;
}

int Pot::total() const
{
    int sum = m_stake + covered();
    for (const Side& s : m_sides)
        sum += s.unit + s.against;
    return sum;
}

int Pot::riding(int who) const
{
    int sum = coveredBy(who) + (who == m_shooter ? m_stake : 0);
    for (const Side& s : m_sides)
        sum += (s.hits == who ? s.unit : 0) + (s.misses == who ? s.against : 0);
    return sum;
}

std::vector<Pot::Pay> Pot::settle(Call call)
{
    std::vector<Pay> out;
    if (!decided(call))
        return out;
    const int back = closeFades(); // (normally done before the roll)
    if (shooterWins(call)) {
        if (m_stake + covered() + back > 0)
            out.push_back({m_shooter, m_stake + covered() + back});
    } else {
        if (back > 0)
            out.push_back({m_shooter, back});
        for (const Fade& f : m_fades)
            out.push_back({f.who, f.amount * 2});
    }
    for (const Side& s : m_sides)
        out.push_back({shooterWins(call) ? s.hits : s.misses, s.unit + s.against});
    clear();
    return out;
}

std::vector<Pot::Pay> Pot::refund()
{
    std::vector<Pay> out;
    if (m_stake > 0)
        out.push_back({m_shooter, m_stake});
    for (const Fade& f : m_fades)
        out.push_back({f.who, f.amount});
    for (const Side& s : m_sides) {
        out.push_back({s.hits, s.unit});
        out.push_back({s.misses, s.against});
    }
    clear();
    return out;
}

void Pot::clear()
{
    m_shooter = -1;
    m_stake = 0;
    m_fades.clear();
    m_sides.clear();
}

} // namespace sandbox::dice
