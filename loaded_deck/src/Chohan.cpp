#include "Chohan.h"

#include <algorithm>
#include <utility>

namespace deck {

namespace {
const Chohan::Call kPlace{"どっちも、どっちも", "Docchi mo, docchi mo", "Either side, either side"};
const Chohan::Call kNeedCho{"丁方ないか、ないか", "Chokata nai ka, nai ka", "Any more for even? Any more?"};
const Chohan::Call kNeedHan{"半方ないか、ないか", "Hankata nai ka, nai ka", "Any more for odd? Any more?"};
const Chohan::Call kMatched{"コマが揃いました。勝負！", "Koma ga soroimashita. Shobu!", "The markers are matched. Play!"};
const Chohan::Call kVoid{"流れ", "Nagare", "No throw"};
} // namespace

Chohan::Chohan(uint64_t seed, int playerPurse) : m_rng(seed), m_call(kPlace) { join("You", playerPurse, 0.0f); }

size_t Chohan::join(const std::string& name, int purse, float bold, float cho)
{
    Guest g;
    g.name = name;
    g.purse = purse;
    g.bold = bold;
    g.cho = cho;
    m_guests.push_back(g);
    m_spoken.push_back(0);
    return m_guests.size() - 1;
}

int Chohan::down(Side s) const
{
    int sum = 0;
    for (const Guest& g : m_guests)
        sum += g.bet[size_t(s)];
    return sum;
}

bool Chohan::put(size_t guest, Side side, int amount)
{
    if (m_phase != Phase::Betting || guest >= m_guests.size())
        return false;
    Guest& g = m_guests[guest];
    // One side or the other: nobody bets against themselves.
    if (amount <= 0 || amount % kMarker || amount > g.purse || g.bet[size_t(side) ^ 1])
        return false;
    g.purse -= amount;
    g.bet[size_t(side)] += amount;
    m_call = !shortBy() ? kPlace : shortSide() == Side::Cho ? kNeedCho : kNeedHan;
    return true;
}

bool Chohan::takeBack(size_t guest)
{
    if (m_phase != Phase::Betting || guest >= m_guests.size())
        return false;
    Guest& g = m_guests[guest];
    g.purse += std::exchange(g.bet[0], 0) + std::exchange(g.bet[1], 0);
    return true;
}

bool Chohan::guestBets()
{
    if (m_phase != Phase::Betting)
        return false;
    m_spoken.resize(m_guests.size(), 0);
    auto wants = [&](const Guest& g) { // a night's caution: some of the purse, never all of it by accident
        return int(float(g.purse) * g.bold * m_rng.range(0.15f, 0.6f)) / kMarker * kMarker;
    };
    // First everyone who hasn't spoken has their fancy.
    std::vector<size_t> open;
    for (size_t i = 1; i < m_guests.size(); ++i)
        if (!m_spoken[i])
            open.push_back(i);
    while (!open.empty()) {
        const size_t at = m_rng.below(uint32_t(open.size())), i = open[at];
        open.erase(open.begin() + ptrdiff_t(at));
        m_spoken[i] = 1;
        Guest& g = m_guests[i];
        const bool fancy = !shortBy() || (!open.empty() && m_rng.unit() < 0.4f); // the last to speak is talked into the short side
        const Side side = !fancy ? shortSide() : m_rng.unit() < g.cho ? Side::Cho : Side::Han;
        if (const int amount = fancy ? wants(g) : std::min(wants(g), shortBy()); amount && put(i, side, amount))
            return true;
    }
    // Then the nakabon leans on the room for the short side.
    const int missing = shortBy();
    if (!missing)
        return false;
    const Side side = shortSide();
    size_t best = 0;
    int most = 0;
    for (size_t i = 1; i < m_guests.size(); ++i) {
        const Guest& g = m_guests[i];
        if (g.bet[size_t(side) ^ 1])
            continue;
        const int room = std::min(missing, int(float(g.purse) * std::min(1.0f, g.bold * 3.0f)) / kMarker * kMarker);
        if (m_spoken[i] < 5 && room > most) {
            most = room;
            best = i;
        }
    }
    if (!most)
        return false;
    ++m_spoken[best];
    return put(best, side, most);
}

void Chohan::close()
{
    if (m_phase != Phase::Betting)
        return;
    m_houseBet = shortBy();
    m_houseSide = shortSide();
    m_phase = Phase::Matched;
    m_call = kMatched;
}

void Chohan::settle(int a, int b)
{
    if (m_phase != Phase::Matched)
        return;
    const size_t win = size_t(winner(a, b));
    const int rate = cut(a, b);
    for (Guest& g : m_guests) {
        const int stake = g.bet[win], taken = stake * rate / 100;
        g.won = stake - taken - g.bet[win ^ 1];
        g.purse += stake * 2 - taken;
        m_cutTaken += taken;
    }
    m_stood += size_t(m_houseSide) == win ? m_houseBet : -m_houseBet;
    m_history.push_back({a, b});
    m_call = nameOf(a, b);
    clear();
}

void Chohan::voidThrow()
{
    for (Guest& g : m_guests) {
        g.purse += g.bet[0] + g.bet[1];
        g.won = 0;
    }
    m_call = kVoid;
    clear();
}

void Chohan::clear()
{
    for (Guest& g : m_guests)
        g.bet = {};
    m_spoken.assign(m_guests.size(), 0);
    m_houseBet = 0;
    m_phase = Phase::Betting;
}

double Chohan::houseEdge()
{
    double back = 0.0; // for a unit on cho
    for (int a = 1; a <= 6; ++a)
        for (int b = 1; b <= 6; ++b)
            if (winner(a, b) == Side::Cho)
                back += (2.0 - cut(a, b) / 100.0) / 36.0;
    return 1.0 - back;
}

Chohan::Call Chohan::nameOf(int a, int b)
{
    if (a > b)
        std::swap(a, b);
    // The den's own names for the twenty-one throws: nine han, twelve cho.
    struct Name { const char *japanese, *reading; };
    static constexpr Name names[6][6] = {
        {{"ピンゾロ", "Pin-zoro"}, {"イチニ", "Ichi-ni"}, {"サンミチ", "San-michi"}, {"ヨイチ", "Yo-ichi"}, {"グイチ", "Gu-ichi"}, {"イチロク", "Ichi-roku"}},
        {{}, {"ニゾロ", "Ni-zoro"}, {"サニ", "Sa-ni"}, {"シニ", "Shi-ni"}, {"グニ", "Gu-ni"}, {"ニロク", "Ni-roku"}},
        {{}, {}, {"サンゾロ", "San-zoro"}, {"シソウ", "Shi-so"}, {"グサン", "Gu-san"}, {"サブロク", "Sabu-roku"}},
        {{}, {}, {}, {"シゾロ", "Shi-zoro"}, {"グシ", "Gu-shi"}, {"シロク", "Shi-roku"}},
        {{}, {}, {}, {}, {"ゴゾロ", "Go-zoro"}, {"ゴロク", "Go-roku"}},
        {{}, {}, {}, {}, {}, {"ロクゾロ", "Roku-zoro"}},
    };
    const Name& n = names[std::clamp(a, 1, 6) - 1][std::clamp(b, 1, 6) - 1];
    const bool cho = winner(a, b) == Side::Cho;
    return {std::string(n.japanese) + (cho ? "の丁" : "の半"), std::string(n.reading) + (cho ? " no cho" : " no han"),
            std::to_string(a) + " and " + std::to_string(b) + (cho ? ", even" : ", odd")};
}

} // namespace deck
