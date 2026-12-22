#include "Stud.h"

#include <algorithm>
#include <utility>

namespace deck {

namespace {
int high(Card c) { return c.rank == 1 ? 14 : c.rank; }
// The cards are printed 0 spades, 1 hearts, 2 diamonds, 3 clubs: spades are best for a tied board.
int suitRank(Card c) { return 3 - (c.suit & 3); }
const char* const kRanks[] = {"", "", "twos", "threes", "fours", "fives", "sixes", "sevens", "eights", "nines", "tens", "jacks", "queens", "kings", "aces"};
const char* const kOne[] = {"", "", "two", "three", "four", "five", "six", "seven", "eight", "nine", "ten", "jack", "queen", "king", "ace"};

// Ranks sorted by how many there are, then how high: 4-4-K-9-2 packs as 4,4,K,9,2.
struct Groups { std::array<int, 5> rank{}; int first = 0, second = 0; };
Groups group(const Card* cards, size_t n)
{
    std::array<int, 15> count{};
    for (size_t i = 0; i < n; ++i)
        ++count[size_t(high(cards[i]))];
    Groups g;
    size_t at = 0;
    for (int c = 4; c > 0; --c)
        for (int r = 14; r >= 2; --r)
            if (count[size_t(r)] == c) {
                if (!g.first)
                    g.first = c;
                else if (!g.second)
                    g.second = c;
                for (int i = 0; i < c; ++i)
                    g.rank[at++] = r;
            }
    return g;
}
uint32_t pack(int cls, const std::array<int, 5>& r)
{
    uint32_t v = uint32_t(cls);
    for (int x : r)
        v = v << 4 | uint32_t(x);
    return v;
}
int classOf(const Groups& g)
{
    return g.first == 4 ? 7 : g.first == 3 ? (g.second == 2 ? 6 : 3) : g.first == 2 ? (g.second == 2 ? 2 : 1) : 0;
}
} // namespace

uint32_t pokerValue(const std::array<Card, 5>& cards)
{
    Groups g = group(cards.data(), 5);
    int cls = classOf(g);
    if (cls == 0) {
        const bool flush = std::all_of(cards.begin(), cards.end(), [&](Card c) { return c.suit == cards[0].suit; });
        const bool wheel = g.rank == std::array<int, 5>{14, 5, 4, 3, 2};
        const bool straight = wheel || g.rank[0] - g.rank[4] == 4;
        if (wheel)
            g.rank = {5, 4, 3, 2, 1};
        cls = straight && flush ? 8 : flush ? 5 : straight ? 4 : 0;
    }
    return pack(cls, g.rank);
}

int pokerClass(uint32_t value) { return int(value >> 20); }

std::string pokerName(uint32_t value)
{
    const auto r = [&](int i) { return (value >> (16 - 4 * i)) & 15u; };
    const std::string top = kRanks[r(0)], one = kOne[r(0)];
    switch (pokerClass(value)) {
    case 8: return r(0) == 14 ? "a royal flush" : "a straight flush, " + one + " high";
    case 7: return "four " + top;
    case 6: return top + " full of " + kRanks[r(3)];
    case 5: return "a flush, " + one + " high";
    case 4: return "a straight, " + one + " high";
    case 3: return "three " + top;
    case 2: return top + " and " + kRanks[r(2)];
    case 1: return "a pair of " + top;
    default: return one + " high";
    }
}

uint32_t boardValue(const std::vector<Card>& up)
{
    if (up.empty())
        return 0;
    const Groups g = group(up.data(), up.size());
    int suit = 0;
    for (Card c : up)
        if (high(c) == g.rank[0])
            suit = std::max(suit, suitRank(c));
    // Four cards at most, so the last place is free for the suit.
    std::array<int, 5> r = g.rank;
    r[4] = suit;
    return pack(classOf(g), r);
}

// --- The table ---

Stud::Stud(uint64_t seed, int ante, int minBet)
    : m_deckRng(seed), m_minds(seed ^ 0x9E3779B97F4A7C15ULL), m_nerves(seed ^ 0xC2B2AE3D27D4EB4FULL), m_ante(ante), m_minBet(minBet)
{
    for (size_t i = 0; i < m_deck.size(); ++i)
        m_deck[i] = {uint8_t(i % 13 + 1), uint8_t(i / 13)};
}

size_t Stud::sit(const std::string& name, int chips, const Style& style)
{
    Seat s;
    s.name = name;
    s.chips = chips;
    s.style = style;
    m_seats.push_back(s);
    m_looks.push_back({});
    m_shown.push_back(0);
    return m_seats.size() - 1;
}

int Stud::live() const
{
    return int(std::count_if(m_seats.begin(), m_seats.end(), [](const Seat& s) { return s.in; }));
}
bool Stud::contested() const { return live() > 1; }
int Stud::potTotal() const
{
    int sum = 0;
    for (const Seat& s : m_seats)
        sum += s.pot;
    return sum;
}

size_t Stud::next(size_t from) const
{
    for (size_t i = 1; i <= m_seats.size(); ++i)
        if (const size_t s = (from + i) % m_seats.size(); m_seats[s].in)
            return s;
    return from;
}

bool Stud::deal()
{
    // Five cards each from fifty-two: ten seats at the very most.
    if (m_phase != Phase::Idle || m_seats.size() > 10)
        return false;
    if (std::count_if(m_seats.begin(), m_seats.end(), [&](const Seat& s) { return s.chips > m_ante; }) < 2)
        return false;
    for (size_t i = m_deck.size() - 1; i > 0; --i)
        std::swap(m_deck[i], m_deck[m_deckRng.below(uint32_t(i + 1))]);
    m_next = 0;
    m_dead.clear();
    for (size_t i = 0; i < m_seats.size(); ++i) {
        Seat& s = m_seats[i];
        s.in = s.chips > m_ante;
        s.up.clear();
        s.round = s.bets = s.won = 0;
        s.value = 0;
        s.pot = s.in ? m_ante : 0;
        s.chips -= s.pot;
        m_looks[i] = {};
        m_shown[i] = 0;
    }
    m_dealer = int(next(size_t(m_dealer < 0 ? int(m_seats.size()) - 1 : m_dealer)));
    for (int round = 0; round < 2; ++round)
        for (size_t i = 0, s = size_t(m_dealer); i < size_t(live()); ++i) {
            s = next(s);
            if (round == 0)
                m_seats[s].hole = m_deck[m_next++];
            else
                m_seats[s].up.push_back(m_deck[m_next++]);
        }
    m_street = 2;
    startRound();
    m_mustOpen = m_phase == Phase::Betting;
    return true;
}

void Stud::startRound()
{
    m_bet = 0;
    m_lastRaise = m_minBet;
    m_mustOpen = false;
    size_t first = 0;
    uint32_t best = 0;
    int canBet = 0;
    for (size_t i = 0; i < m_seats.size(); ++i) {
        Seat& s = m_seats[i];
        s.round = 0;
        s.acted = !s.in || s.chips == 0;
        s.mayRaise = true;
        canBet += !s.acted;
        if (const uint32_t v = boardValue(s.up); s.in && v > best) {
            best = v;
            first = i;
        }
    }
    if (canBet < 2) { // everyone's in for all they have: just the cards to come
        m_phase = m_street == 5 ? Phase::Showdown : Phase::Deal;
        return;
    }
    while (m_seats[first].acted)
        first = next(first);
    m_turn = int(first);
    m_phase = Phase::Betting;
}

int Stud::toCall(size_t seat) const
{
    const Seat& s = m_seats[seat];
    const int target = m_mustOpen ? m_minBet : m_bet;
    return std::min(std::max(0, target - s.round), s.chips);
}

int Stud::raiseFrom(size_t seat) const
{
    const Seat& s = m_seats[seat];
    const int most = raiseMost(seat);
    if (!s.in || !s.mayRaise || most <= std::max(m_bet, m_mustOpen ? m_minBet : 0))
        return 0;
    // Nobody left with chips to answer it: a raise would only come straight back.
    if (std::none_of(m_seats.begin(), m_seats.end(), [&](const Seat& o) { return &o != &s && o.in && o.chips > 0; }))
        return 0;
    return std::min(most, m_mustOpen ? m_minBet * 2 : m_bet + m_lastRaise);
}

bool Stud::act(const Move& move)
{
    if (m_phase != Phase::Betting)
        return false;
    const size_t at = size_t(m_turn);
    Seat& s = m_seats[at];
    if (move.act == Act::Fold) {
        if (m_mustOpen || !toCall(at)) // nothing to fold to
            return false;
        s.in = false;
        m_dead.insert(m_dead.end(), s.up.begin(), s.up.end());
    } else {
        int pay = toCall(at);
        if (move.act == Act::Raise) {
            const int from = raiseFrom(at);
            if (!from || move.to < from || move.to > raiseMost(at))
                return false;
            pay = move.to - s.round;
        }
        s.chips -= pay;
        s.round += pay;
        s.pot += pay;
        if (s.round > m_bet) {
            const int by = s.round - m_bet;
            const bool full = by >= m_lastRaise || m_mustOpen; // an all-in for less doesn't open it up again
            for (Seat& o : m_seats)
                if (&o != &s && o.in && o.chips > 0) {
                    o.mayRaise = full || (o.mayRaise && !o.acted);
                    o.acted = false;
                }
            if (full)
                m_lastRaise = std::max(by, m_minBet);
            m_bet = s.round;
            s.bets += move.act == Act::Raise;
        }
    }
    s.acted = true;
    m_mustOpen = false;
    after();
    return true;
}

void Stud::after()
{
    if (live() == 1) {
        m_phase = Phase::Showdown;
        return;
    }
    size_t s = size_t(m_turn);
    for (size_t i = 0; i < m_seats.size(); ++i) {
        s = (s + 1) % m_seats.size();
        // Someone left alone with chips, owing nothing, has no one to bet against.
        const bool alone = std::none_of(m_seats.begin(), m_seats.end(), [&](const Seat& o) { return &o != &m_seats[s] && o.in && o.chips > 0; });
        if (m_seats[s].in && !m_seats[s].acted && !(alone && !toCall(s))) {
            m_turn = int(s);
            return;
        }
    }
    m_phase = m_street == 5 ? Phase::Showdown : Phase::Deal;
}

bool Stud::dealStreet()
{
    if (m_phase != Phase::Deal)
        return false;
    for (size_t i = 0, s = size_t(m_dealer), n = size_t(live()); i < n; ++i) {
        s = next(s);
        m_seats[s].up.push_back(m_deck[m_next++]);
    }
    ++m_street;
    startRound();
    return true;
}

void Stud::settle()
{
    if (m_phase != Phase::Showdown)
        return;
    const bool turned = contested();
    for (size_t i = 0; i < m_seats.size(); ++i) {
        Seat& s = m_seats[i];
        s.won = -s.pot;
        if (s.in && turned) {
            s.value = pokerValue({s.hole, s.up[0], s.up[1], s.up[2], s.up[3]});
            m_shown[i] = 1;
        }
    }
    // Side pots: shave the money off in layers, each as deep as the shortest stack left in it.
    for (;;) {
        int layer = 0;
        for (const Seat& s : m_seats)
            if (s.in && s.pot > 0)
                layer = layer ? std::min(layer, s.pot) : s.pot;
        if (!layer)
            break;
        uint32_t best = 0;
        std::vector<size_t> winners;
        for (size_t i = 0, at = size_t(m_dealer); i < m_seats.size(); ++i) {
            at = (at + 1) % m_seats.size(); // from the dealer's left, who gets the odd chips
            const Seat& s = m_seats[at];
            if (!s.in || s.pot <= 0 || (!winners.empty() && s.value < best))
                continue;
            if (s.value > best)
                winners.clear();
            best = s.value;
            winners.push_back(at);
        }
        int money = 0;
        for (Seat& s : m_seats) {
            const int part = std::min(layer, s.pot);
            money += part;
            s.pot -= part;
        }
        for (size_t w = 0; w < winners.size(); ++w) {
            const int share = money / int(winners.size()) + (int(w) < money % int(winners.size()) ? 1 : 0);
            m_seats[winners[w]].chips += share;
            m_seats[winners[w]].won += share;
        }
    }
    m_phase = Phase::Idle;
}

// --- The rivals ---

Stud::View Stud::viewFor(size_t seat) const
{
    const Seat& me = m_seats[seat];
    View v;
    v.seat = seat;
    v.hole = me.hole;
    v.up = me.up;
    v.dead = m_dead;
    v.pot = potTotal();
    v.toCall = toCall(seat);
    v.raiseFrom = raiseFrom(seat);
    v.raiseMost = raiseMost(seat);
    v.minBet = m_minBet;
    v.mustOpen = m_mustOpen;
    v.highBoard = true;
    v.player = m_looks[0];
    for (size_t i = 0; i < m_seats.size(); ++i)
        if (const Seat& o = m_seats[i]; i != seat && o.in) {
            v.others.push_back({o.up, o.bets, i == 0});
            v.highBoard = v.highBoard && boardValue(o.up) < boardValue(me.up);
        }
    return v;
}

Stud::Thought Stud::decide(const View& v, const Style& style, Rng& rng)
{
    // Every card this seat can't see, the others' hole cards among them.
    std::array<bool, 52> seen{};
    auto see = [&](Card c) { seen[size_t(c.suit) * 13 + c.rank - 1u] = true; };
    see(v.hole);
    for (Card c : v.up)
        see(c);
    for (Card c : v.dead)
        see(c);
    for (const View::Other& o : v.others)
        for (Card c : o.up)
            see(c);
    std::vector<Card> left;
    for (size_t i = 0; i < 52; ++i)
        if (!seen[i])
            left.push_back({uint8_t(i % 13 + 1), uint8_t(i / 13)});

    // Play it out from here a couple of hundred times. Someone who has been betting is given the
    // better of two hole cards as often as this player believes them.
    std::vector<float> believe;
    for (const View::Other& o : v.others) {
        float b = std::min(1.0f, 0.45f * float(o.bets));
        if (o.person) // a strained face is a bluffer's; an easy one makes the bet more real
            b *= std::clamp(1.0f + style.read * 2.0f * (0.5f - 0.5f * (v.player.face + v.player.hands)), 0.0f, 2.0f);
        believe.push_back(std::min(b, 1.0f));
    }
    auto asWas = [&](Card hole, const std::vector<Card>& up) {
        std::vector<Card> h = up;
        h.push_back(hole);
        const Groups g = group(h.data(), h.size());
        return pack(classOf(g), g.rank);
    };
    constexpr int kRuns = 160;
    float wins = 0.0f;
    for (int run = 0; run < kRuns; ++run) {
        size_t top = left.size();
        auto take = [&] {
            const size_t i = rng.below(uint32_t(top--));
            std::swap(left[i], left[top]);
            return left[top];
        };
        auto finish = [&](Card hole, const std::vector<Card>& up) {
            std::array<Card, 5> h;
            h[0] = hole;
            for (size_t i = 0; i < 4; ++i)
                h[i + 1] = i < up.size() ? up[i] : take();
            return pokerValue(h);
        };
        const uint32_t mine = finish(v.hole, v.up);
        int level = 1;
        bool beaten = false;
        for (size_t o = 0; o < v.others.size() && !beaten; ++o) {
            Card hole = take();
            if (rng.unit() < believe[o])
                if (const Card other = take(); asWas(other, v.others[o].up) > asWas(hole, v.others[o].up))
                    hole = other;
            const uint32_t theirs = finish(hole, v.others[o].up);
            beaten = theirs > mine;
            level += theirs == mine;
        }
        wins += beaten ? 0.0f : 1.0f / float(level);
    }

    Thought t;
    t.chance = wins / float(kRuns);
    const float fair = 1.0f / float(v.others.size() + 1);
    const float strength = t.chance / fair; // 1 is an average hand here
    const bool bluff = v.highBoard && strength < 1.15f && rng.unit() < style.bluff * (v.others.size() == 1 ? 1.6f : 1.0f);
    auto raise = [&](float ofPot) {
        const int size = int(float(v.pot + v.toCall) * ofPot * rng.range(0.8f, 1.2f));
        const int before = v.raiseMost;
        int to = std::max(v.raiseFrom, v.raiseFrom - v.minBet + std::max(size, v.minBet));
        to = to / v.minBet * v.minBet; // whole chips
        to = std::clamp(to, v.raiseFrom, before);
        // Leaving a few chips behind fools nobody.
        t.move = {Act::Raise, float(to) > 0.8f * float(before) && strength > 1.3f ? before : to};
    };
    const float size = 0.35f + 0.6f * style.bold;
    if (v.toCall == 0 || v.mustOpen) {
        if (v.raiseFrom && (bluff || strength > 1.55f - 0.45f * style.bold))
            raise(size);
        else
            t.move = {Act::Call, 0};
    } else {
        const float price = float(v.toCall) / float(v.pot + v.toCall);
        // The cards still to come cost more, so a tight player wants better than the bare price.
        const float need = price * (1.25f - 0.45f * style.loose) + (0.05f - 0.05f * style.loose);
        if (v.raiseFrom && strength > 2.0f - 0.5f * style.bold && t.chance > need * 1.2f && rng.unit() < 0.35f + 0.6f * style.bold)
            raise(size);
        else if (bluff && v.raiseFrom && float(v.toCall) < 0.4f * float(v.pot))
            raise(size);
        else
            t.move = {t.chance >= need ? Act::Call : Act::Fold, 0};
    }
    const bool betting = t.move.act == Act::Raise;
    t.truth = std::clamp(betting && bluff ? 1.0f : (1.2f - strength) * (v.toCall || betting ? 1.0f : 0.5f), -1.0f, 1.0f);
    return t;
}

Stud::Move Stud::think()
{
    if (m_phase != Phase::Betting)
        return {};
    const size_t at = size_t(m_turn);
    const Style& style = m_seats[at].style;
    const Thought t = decide(viewFor(at), style, m_minds);
    auto show = [&](float leak) {
        const float noise = (m_nerves.unit() + m_nerves.unit() + m_nerves.unit() - 1.5f) * 0.30f;
        return std::clamp(0.5f + 0.5f * t.truth * leak + noise, 0.0f, 1.0f);
    };
    if (at) // the player's face is their own
        m_looks[at] = {show(style.face), show(style.hands)};
    return t.move;
}

const std::array<Regular, 5>& captainsRegulars()
{
    //                                  loose  bold   bluff  read   face   hands
    static const std::array<Regular, 5> regulars{{
        {"the shipping heir",           {0.85f, 0.80f, 0.22f, 0.10f, 0.15f, 0.90f}}, // schooled face, restless chips
        {"the retired card sharp",      {0.30f, 0.55f, 0.12f, 0.95f, 0.00f, -0.50f}}, // hands that lie
        {"the film star",               {0.60f, 0.70f, 0.25f, 0.50f, -0.80f, 0.70f}}, // acts with the face, forgets the hands
        {"the Navy cook",               {0.70f, 0.35f, 0.06f, 0.30f, 0.95f, 0.50f}}, // it's all in the face
        {"the widow with a system",     {0.15f, 0.40f, 0.02f, 0.15f, 0.10f, 0.10f}}, // nothing to see; she just has it
    }};
    return regulars;
}

} // namespace deck
