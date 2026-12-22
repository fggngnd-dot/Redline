// Headless checks for cho-han, oicho-kabu and stud: is every throw and deal fair, does the
// money add up, and do the rivals play from what they can see and nothing else?
//   LoadedDeckHouseChecks [scale] [section]   (scale multiplies the throws and hands)
#include "Chohan.h"
#include "CupDice.h"
#include "OichoKabu.h"
#include "Ship.h"
#include "Stud.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <string>

using namespace deck;

static int failures = 0;
#define CHECK(cond, ...)                              \
    do {                                              \
        const bool ok_ = (cond);                      \
        std::printf("%s ", ok_ ? "  ok  " : " FAIL "); \
        std::printf(__VA_ARGS__);                     \
        std::printf("\n");                            \
        std::fflush(stdout);                          \
        failures += ok_ ? 0 : 1;                      \
    } while (0)

static double seconds() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
template <size_t N> static double chi2(const std::array<int, N>& c, double n)
{
    const double e = n / double(N);
    double x = 0.0;
    for (int v : c)
        x += (v - e) * (v - e) / e;
    return x;
}

// --- Dice under the cup ---

struct Throws {
    std::array<int, 6> face{};
    std::array<int, 36> pair{};
    int n = 0, bad = 0, lost = 0, cho = 0, knocks = 0, shifted = 0, tellRight = 0;
    double time = 0.0;
};
// Each throw is covered, waits (with a train over it, if there's one), and is opened.
static Throws throwMany(int n, float train, bool needles, uint64_t seed)
{
    Throws out;
    Rng rng(seed);
    CupDice cup;
    cup.setNeedles(needles);
    const glm::vec3 g(0.0f, -kG, 0.0f);
    constexpr float dt = 1.0f / 60.0f;
    for (int i = 0; i < n; ++i) {
        cup.shake(rng);
        std::array<int, 2> scratches{};
        auto listen = [&] {
            for (const CupDice::Knock& k : cup.takeKnocks())
                if (k.on == CupDice::Knock::On::Needle)
                    ++scratches[glm::length(k.position - cup.dice()[0].position) < glm::length(k.position - cup.dice()[1].position) ? 0 : 1];
        };
        while (cup.phase() == CupDice::Phase::Shake) {
            cup.step(dt, g);
            listen();
            out.time += dt;
        }
        if (train > 0.0f)
            for (float t = 0.0f; t < trainLasts(); t += dt)
                cup.step(dt, g, trainShake(t, train));
        for (const Placed& d : cup.dice())
            out.lost += glm::length(glm::vec2(d.position.x, d.position.z)) > CupDice::kMouth || d.position.y < 0.0f || d.position.y > CupDice::kHeight;
        out.knocks += int(cup.takeKnocks().size());
        out.shifted += cup.shifts() > 0;
        cup.open();
        while (cup.phase() != CupDice::Phase::Open)
            cup.step(dt, g);
        if (!cup.counts()) {
            ++out.bad;
            continue;
        }
        ++out.n;
        const auto f = cup.faces();
        for (int x : f)
            ++out.face[size_t(x - 1)];
        ++out.pair[size_t((f[0] - 1) * 6 + f[1] - 1)];
        const bool cho = (f[0] + f[1]) % 2 == 0;
        out.cho += cho;
        out.tellRight += ((scratches[0] > 2) == (scratches[1] > 2)) == cho;
    }
    return out;
}

static void cup(int n)
{
    std::puts("Dice under the cup");
    const double t0 = seconds();
    const Throws still = throwMany(n, 0.0f, false, 31);
    std::printf("       %d throws in %.1f s, the cup is down and still after %.1f s\n", n, seconds() - t0, still.time / n);
    CHECK(still.lost == 0, "no die gets out from under it (%d)", still.lost);
    CHECK(still.bad < n / 50, "cocked when it's lifted %.2f%%", 100.0 * still.bad / n);
    CHECK(still.shifted == 0, "nothing moves under it by itself (%d)", still.shifted);
    CHECK(chi2(still.face, still.n * 2.0) < 20.5, "faces even, chi2 %.1f (20.5 is one in a thousand)", chi2(still.face, still.n * 2.0));
    CHECK(chi2(still.pair, still.n) < 66.6, "all 36 throws even, chi2 %.1f (66.6)", chi2(still.pair, still.n));
    const double z = (still.cho - still.n * 0.5) / std::sqrt(still.n * 0.25);
    CHECK(std::abs(z) < 3.3, "cho %.2f%% of the time (%.1f sd from half)", 100.0 * still.cho / still.n, z);
    int last = -1;
    const int trains = n / 20;
    for (float s : {0.6f, 0.9f, 1.0f}) {
        const Throws t = throwMany(trains, s, false, 32);
        std::printf("       a train at %.2f turns a die over in %.1f%% of throws, %.0f knocks\n", s, 100.0 * t.shifted / trains, double(t.knocks) / trains);
        CHECK(t.lost == 0 && chi2(t.face, t.n * 2.0) < 20.5, "  faces still even, chi2 %.1f, none lost", chi2(t.face, t.n * 2.0));
        CHECK(t.shifted >= last, "  a harder shake turns no fewer");
        last = t.shifted;
    }
    CHECK(last > trains / 20, "a hard enough train does turn them");
    const Throws needles = throwMany(n / 4, 0.0f, true, 33), spoiled = throwMany(trains, 1.0f, true, 33);
    CHECK(needles.tellRight > needles.n * 0.9, "needled dice give it away to a good ear %.1f%% of the time", 100.0 * needles.tellRight / needles.n);
    CHECK(spoiled.tellRight * double(needles.n) < needles.tellRight * double(spoiled.n), "  but only %.1f%% with a train after", 100.0 * spoiled.tellRight / spoiled.n);
    CHECK(chi2(needles.face, needles.n * 2.0) < 20.5, "  and they fall fair, chi2 %.1f", chi2(needles.face, needles.n * 2.0));
}

// --- Cho-han ---

static void chohan(int n)
{
    std::puts("Cho-han");
    std::set<std::string> names;
    std::array<int, 2> named{}, count{};
    std::array<double, 2> back{};
    for (int a = 1; a <= 6; ++a)
        for (int b = 1; b <= 6; ++b) {
            const size_t w = size_t(Chohan::winner(a, b));
            named[w] += names.insert(Chohan::nameOf(a, b).japanese).second;
            ++count[w];
            back[w] += (200 - Chohan::cut(a, b)) / 100.0 / 36.0;
        }
    CHECK(count[0] == 18 && count[1] == 18 && named[0] == 12 && named[1] == 9, "18 throws each way, 12 named cho and 9 han");
    CHECK(std::abs(back[0] - back[1]) < 1e-9 && std::abs(1.0 - back[0] - Chohan::houseEdge()) < 1e-9 && std::abs(Chohan::houseEdge() - 1.0 / 30.0) < 1e-9,
          "the cut costs %.3f%% of what you bet, whichever side", 100.0 * Chohan::houseEdge());

    Rng rng(41);
    Chohan table(40, 1000000);
    const char* who[] = {"A", "B", "C", "D", "E", "F", "G"};
    for (const char* w : who)
        table.join(w, 200000, 0.3f, 0.5f);
    auto purses = [&] {
        long long sum = 0;
        for (const Chohan::Guest& g : table.guests())
            sum += g.purse + g.bet[0] + g.bet[1];
        return sum;
    };
    long long in = 0, won = 0, brought = purses();
    int unmatched = 0;
    bool adds = true, negative = false;
    for (int i = 0; i < n; ++i) {
        // Losers bring fresh money, and big winners take some home: nobody could match them.
        for (size_t k = 1; k < table.guests().size(); ++k) {
            Chohan::Guest& g = table.guests()[k];
            const int change = g.purse < 20000 ? 200000 : g.purse > 500000 ? -300000 : 0;
            g.purse += change;
            brought += change;
        }
        if (table.guests()[0].purse < 20000) {
            table.guests()[0].purse += 1000000;
            brought += 1000000;
        }
        const int bet = 100 * int(1 + rng.below(50));
        if (table.put(0, rng.below(2) ? Chohan::Side::Cho : Chohan::Side::Han, bet))
            in += bet;
        while (table.guestBets()) {
        }
        unmatched += table.shortBy() > 0;
        table.close();
        if (i % 97 == 0)
            table.voidThrow();
        else
            table.settle(1 + int(rng.below(6)), 1 + int(rng.below(6)));
        won += i % 97 ? table.guests()[0].won : 0;
        if (i % 97 == 0)
            in -= bet;
        adds = adds && purses() + table.houseTook() + table.houseStood() == brought;
        for (const Chohan::Guest& g : table.guests())
            negative = negative || g.purse < 0;
    }
    CHECK(adds && !negative, "every yen is accounted for over %d throws", n);
    CHECK(unmatched < n / 20, "the room matches itself %.1f%% of the time", 100.0 - 100.0 * unmatched / n);
    CHECK(std::abs(-100.0 * double(won) / double(in) - 3.333) < 400.0 / std::sqrt(double(n)), "played out, it costs %.2f%% (3.33)", -100.0 * double(won) / double(in));
    Chohan t(1, 500);
    CHECK(!t.put(0, Chohan::Side::Cho, 150) && !t.put(0, Chohan::Side::Cho, 600) && t.put(0, Chohan::Side::Cho, 500) &&
              !t.put(0, Chohan::Side::Han, 100) && t.takeBack(0) && t.guests()[0].purse == 500,
          "whole markers, your own money, one side at a time");
}

// --- Oicho-kabu ---

// One field against the dealer, worked out exactly. The other fields only take unknown
// cards from the pack, which changes nothing on average.
struct Exact {
    double value[11] = {}; // by the field's face-up card
    double both = 0.0;     // backing a card at random
    double best = 0.0;     // backing the best of the four showing
    bool draws[11][11] = {};
};
static Exact workOut(const OichoKabu::Rules& rules)
{
    using Hand = OichoKabu::Hand;
    Exact out;
    std::array<int, 11> left;
    left.fill(4);
    int cards = 40;
    double p = 1.0;
    auto each = [&](auto&& f) {
        const double before = p;
        for (int c = 1; c <= 10; ++c)
            if (left[size_t(c)]) {
                p = before * left[size_t(c)] / cards;
                --left[size_t(c)];
                --cards;
                f(Kabufuda{uint8_t(c), 0});
                ++left[size_t(c)];
                ++cards;
            }
        p = before;
    };
    auto against = [&](const Hand& field) {
        double sum = 0.0;
        p = 1.0;
        each([&](Kabufuda a) {
            each([&](Kabufuda b) {
                Hand d{{a, b}, true};
                if (d.yaku(true) != OichoKabu::Yaku::Kuppin && d.total() <= rules.dealerDrawsTo) {
                    d.cards.push_back({});
                    each([&](Kabufuda c) {
                        d.cards[2] = c;
                        sum += p * OichoKabu::outcome(field, d, rules);
                    });
                } else
                    sum += p * OichoKabu::outcome(field, d, rules);
            });
        });
        return sum;
    };
    auto take = [&](int c, int by) {
        left[size_t(c)] -= by;
        cards -= by;
    };
    for (int f = 1; f <= 10; ++f) {
        take(f, 1);
        for (int u = 1; u <= 10; ++u) {
            const double pu = double(left[size_t(u)]) / cards;
            take(u, 1);
            const Hand two{{{uint8_t(f), 0}, {uint8_t(u), 0}}, false};
            const OichoKabu::Choice c = OichoKabu::choiceFor(two);
            const double stand = c == OichoKabu::Choice::MustDraw ? -99.0 : against(two);
            double draw = c == OichoKabu::Choice::MustStand ? -99.0 : 0.0;
            if (draw == 0.0)
                for (int t = 1; t <= 10; ++t)
                    if (left[size_t(t)]) {
                        const double pt = double(left[size_t(t)]) / cards;
                        take(t, 1);
                        Hand three = two;
                        three.cards.push_back({uint8_t(t), 0});
                        draw += pt * against(three);
                        take(t, -1);
                    }
            out.draws[f][u] = draw > stand;
            out.value[f] += pu * std::max(stand, draw);
            take(u, -1);
        }
        take(f, -1);
        out.both += out.value[f] / 10.0;
    }
    // Four cards showing: back the best of them. (Close: it leaves out what the other three tell you.)
    std::array<int, 10> order;
    for (int i = 0; i < 10; ++i)
        order[size_t(i)] = i + 1;
    std::sort(order.begin(), order.end(), [&](int a, int b) { return out.value[a] > out.value[b]; });
    auto noneOf = [](int gone) { // four cards drawn from what's left once `gone` are ruled out
        double q = 1.0;
        for (int i = 0; i < 4; ++i)
            q *= std::max(0.0, double(40 - gone - i)) / (40 - i);
        return q;
    };
    for (int i = 0; i < 10; ++i)
        out.best += (noneOf(i * 4) - noneOf(i * 4 + 4)) * out.value[order[size_t(i)]];
    return out;
}

static void oicho(int n)
{
    std::puts("Oicho-kabu");
    auto hand = [](std::initializer_list<int> cards) {
        OichoKabu::Hand h;
        for (int c : cards)
            h.cards.push_back({uint8_t(c), 0});
        return h;
    };
    const OichoKabu::Rules rules;
    auto out = [&](std::initializer_list<int> f, std::initializer_list<int> d) { return OichoKabu::outcome(hand(f), hand(d), rules); };
    CHECK(hand({8, 9, 3}).yakuza() && hand({3, 8, 9}).total() == 0 && out({8, 3, 9}, {10, 1}) == -1, "eight, nine, three is worth nothing");
    CHECK(out({4, 1}, {4, 5}) == 1 && out({1, 4}, {9, 1}) == -1 && out({4, 5}, {1, 9}) == -1 && out({9, 1}, {10, 1}) == -1, "four-one is the player's, nine-one the dealer's, and his comes first");
    CHECK(out({2, 2, 2}, {9, 1}) == 3 && out({3, 3, 3}, {2, 2, 2}) == 5 && out({2, 2, 2}, {3, 3, 3}) == -5 && out({4, 5}, {5, 5, 5}) == -3, "storms pay three, three threes five, either way");
    OichoKabu::Rules soft;
    soft.dealerTakesTies = false;
    auto softly = [&](std::initializer_list<int> f, std::initializer_list<int> d) { return OichoKabu::outcome(hand(f), hand(d), soft); };
    CHECK(out({4, 5}, {2, 7}) == -1 && softly({4, 5}, {2, 7}) == 0 && softly({4, 6, 10}, {10, 10}) == -1 && out({10, 10, 10}, {5, 3}) == 3,
          "the dealer takes ties; in a softer game, only nothing against nothing");

    for (int to = 3; to <= 6; ++to)
        for (bool ties : {true, false}) {
            OichoKabu::Rules r;
            r.dealerDrawsTo = to;
            r.dealerTakesTies = ties;
            const Exact e = workOut(r);
            std::printf("       dealer draws to %d, ties %s: %.2f%% to the house on any card, %.2f%% on the best of four\n", to,
                        ties ? "his" : "stand off", -100.0 * e.both, -100.0 * e.best);
        }
    const Exact e = workOut(rules);
    std::printf("       player's edge by card:");
    for (int f = 1; f <= 10; ++f)
        std::printf(" %d:%+.1f%%", f, 100.0 * e.value[f]);
    std::puts("");
    CHECK(e.best < -0.005 && e.best > -0.06, "even best play on the best card gives the house %.2f%%", -100.0 * e.best);
    int differs = 0;
    for (int f = 1; f <= 10; ++f)
        for (int u = 1; u <= 10; ++u)
            if (const auto h = hand({f, u}); OichoKabu::choiceFor(h) == OichoKabu::Choice::May && OichoKabu::advises(h) != e.draws[f][u]) {
                ++differs;
                std::printf("       best play on %d-%d is to %s\n", f, u, e.draws[f][u] ? "draw" : "stand");
            }

    // The same game through the table itself, backing one field with best play.
    OichoKabu table(51);
    for (const char* w : {"A", "B"})
        table.join(w);
    Rng rng(52);
    double sum = 0.0, sq = 0.0;
    std::array<int, 10> firstCard{};
    bool legal = true, adds = true;
    int yakuza = 0;
    for (int i = 0; i < n; ++i) {
        table.deal();
        for (const auto& f : table.fields())
            ++firstCard[size_t(f.cards[0].number - 1)];
        const int field = int(rng.below(4));
        table.put(0, field, 100);
        const int other = int(rng.below(4));
        table.put(1, other, 50);
        legal = legal && !table.put(2, 0, 2000) && table.room() == 850;
        table.dealSecond();
        while (table.phase() == OichoKabu::Phase::Draw) {
            const auto& h = table.fields()[size_t(table.active())];
            const auto c = table.choice();
            const bool wrong = c == OichoKabu::Choice::MustDraw ? table.choose(false) : c == OichoKabu::Choice::MustStand && table.choose(true);
            legal = legal && !wrong;
            table.choose(e.draws[h.cards[0].number][h.cards[1].number]);
        }
        while (!table.dealerStep()) {
        }
        table.settle();
        std::set<int> seen;
        size_t dealt = 0;
        auto all = [&](const OichoKabu::Hand& h) {
            for (Kabufuda c : h.cards)
                seen.insert(c.number * 4 + c.copy);
            dealt += h.cards.size();
        };
        for (const auto& f : table.fields()) {
            all(f);
            yakuza += f.yakuza();
        }
        all(table.dealer());
        adds = adds && seen.size() == dealt;
        const double net = table.seats()[0].net / 100.0;
        sum += net;
        sq += net * net;
    }
    const double mean = sum / n, sd = std::sqrt((sq / n - mean * mean) / n);
    CHECK(chi2(firstCard, n * 4.0) < 27.9, "cards even, chi2 %.1f (27.9)", chi2(firstCard, n * 4.0));
    CHECK(legal && adds, "the draw rules hold and no card is dealt twice; %.2f%% of fields came out yakuza", 100.0 * yakuza / (n * 4.0));
    CHECK(std::abs(mean - e.both) < 3.5 * sd, "over %d hands the house makes %.2f%% (%.2f%% worked out exactly)", n, -100.0 * mean, -100.0 * e.both);
    std::printf("       the simple advice differs from best play on %d hands\n", differs);
}

// --- Stud ---

static void hands()
{
    std::puts("Poker hands");
    std::array<int, 9> count{};
    std::array<Card, 52> pack;
    for (size_t i = 0; i < 52; ++i)
        pack[i] = {uint8_t(i % 13 + 1), uint8_t(i / 13)};
    std::set<uint32_t> distinct;
    for (size_t a = 0; a < 52; ++a)
        for (size_t b = a + 1; b < 52; ++b)
            for (size_t c = b + 1; c < 52; ++c)
                for (size_t d = c + 1; d < 52; ++d)
                    for (size_t e = d + 1; e < 52; ++e) {
                        const uint32_t v = pokerValue({pack[a], pack[b], pack[c], pack[d], pack[e]});
                        ++count[size_t(pokerClass(v))];
                        distinct.insert(v);
                    }
    CHECK((count == std::array<int, 9>{1302540, 1098240, 123552, 54912, 10200, 5108, 3744, 624, 40}), "all 2,598,960 hands fall in the right classes");
    CHECK(distinct.size() == 7462, "%zu different strengths (7462)", distinct.size());
    auto h = [](std::array<int, 5> r, bool flush = false) {
        std::array<Card, 5> c;
        for (size_t i = 0; i < 5; ++i)
            c[i] = {uint8_t(r[i]), uint8_t(flush ? 0 : i % 4)};
        return pokerValue(c);
    };
    CHECK(h({1, 2, 3, 4, 5}) < h({2, 3, 4, 5, 6}) && h({10, 11, 12, 13, 1}) > h({9, 10, 11, 12, 13}) && h({1, 1, 2, 3, 4}) > h({13, 13, 12, 11, 10}) &&
              h({13, 13, 5, 5, 2}) > h({12, 12, 11, 11, 1}),
          "aces play high, and low in a five-high straight");
    CHECK(pokerName(h({10, 11, 12, 13, 1}, true)) == "a royal flush" && pokerName(h({6, 6, 6, 1, 1})) == "sixes full of aces" &&
              pokerName(h({6, 6, 1, 1, 9})) == "aces and sixes",
          "and are called by their right names");
    using V = std::vector<Card>;
    CHECK(boardValue(V{{3, 1}, {3, 2}, {3, 3}}) > boardValue(V{{7, 0}, {7, 1}, {8, 2}}) && boardValue(V{{7, 0}, {7, 1}, {8, 2}}) > boardValue(V{{1, 0}, {13, 0}, {12, 0}}) &&
              boardValue(V{{1, 0}}) > boardValue(V{{1, 1}}) && boardValue(V{{1, 1}}) > boardValue(V{{1, 2}}) && boardValue(V{{1, 2}}) > boardValue(V{{1, 3}}),
          "the best board bets first, spades over hearts over diamonds over clubs");
}

static void studDeal(int n)
{
    std::puts("Stud: the deal and the money");
    // Everyone calls to the end: each seat should win as often as any other.
    Stud t(61, 1, 2);
    for (int i = 0; i < 6; ++i)
        t.sit("", 1000, {});
    std::array<double, 6> share{};
    for (int i = 0; i < n; ++i) {
        for (Stud::Seat& s : t.seats())
            s.chips = 1000;
        t.deal();
        while (t.phase() != Stud::Phase::Showdown)
            t.phase() == Stud::Phase::Deal ? t.dealStreet() : t.act({Stud::Act::Call, 0});
        t.settle();
        for (size_t s = 0; s < 6; ++s)
            share[s] += t.seats()[s].won / 3.0; // ante and the opening bet, from each
    }
    double worst = 0.0;
    for (double s : share)
        worst = std::max(worst, std::abs(s / n));
    CHECK(worst < 3.8 * std::sqrt(5.0 / n), "no seat does better than another (within %.3f antes a hand)", worst);

    // Wild betting with uneven stacks: nothing gets lost, and the side pots go where they should.
    Rng rng(62);
    int allIns = 0, sidePots = 0, wrong = 0, stuck = 0, refused = 0;
    bool adds = true, turns = true;
    const int m = n / 2;
    for (int i = 0; i < m; ++i) {
        Stud w(uint64_t(i) + 1000, 5, 20);
        const int seats = 2 + int(rng.below(6));
        long long total = 0;
        for (int s = 0; s < seats; ++s) {
            const int chips = 6 + int(rng.below(rng.below(3) ? 300 : 3000));
            w.sit("", chips, {});
            total += chips;
        }
        std::vector<int> before;
        for (const Stud::Seat& s : w.seats())
            before.push_back(s.chips);
        w.deal();
        int moves = 0;
        while (w.phase() != Stud::Phase::Showdown && ++moves < 500) {
            if (w.phase() == Stud::Phase::Deal) {
                w.dealStreet();
                continue;
            }
            const size_t at = size_t(w.toAct());
            const Stud::Seat& s = w.seats()[at];
            turns = turns && s.in && s.chips > 0;
            const int from = w.raiseFrom(at), most = w.raiseMost(at);
            const uint32_t r = rng.below(10);
            Stud::Move mv{Stud::Act::Call, 0};
            if (r < 2 && w.toCall(at) && !w.mustOpen())
                mv.act = Stud::Act::Fold;
            else if (r > 6 && from)
                mv = {Stud::Act::Raise, r == 9 ? most : from + int(rng.below(uint32_t(most - from + 1)))};
            refused += !w.act(mv);
        }
        stuck += moves >= 500;
        // Again by a slower road: chip by chip, each level of the pot goes to its best live hand.
        const auto in = w.seats();
        std::vector<double> owed(in.size(), 0.0);
        int deepest = 0;
        for (const Stud::Seat& s : in)
            deepest = std::max(deepest, s.pot);
        auto value = [](const Stud::Seat& s) { return s.up.size() < 4 ? 1u : pokerValue({s.hole, s.up[0], s.up[1], s.up[2], s.up[3]}); };
        for (int level = 1; level <= deepest; ++level) {
            int money = 0, winners = 0;
            uint32_t top = 0;
            for (const Stud::Seat& s : in) {
                money += s.pot >= level;
                if (s.in && s.pot >= level)
                    top = std::max(top, value(s));
            }
            for (const Stud::Seat& s : in)
                winners += s.in && s.pot >= level && value(s) == top;
            for (size_t s = 0; s < in.size(); ++s)
                if (in[s].in && in[s].pot >= level && value(in[s]) == top)
                    owed[s] += double(money) / winners;
        }
        std::set<int> depths;
        for (const Stud::Seat& s : in) {
            allIns += s.allIn();
            if (s.in)
                depths.insert(s.pot);
        }
        sidePots += depths.size() > 1;
        w.settle();
        long long after = 0;
        for (size_t s = 0; s < in.size(); ++s) {
            const Stud::Seat& x = w.seats()[s];
            after += x.chips;
            wrong += std::abs(x.chips - in[s].chips - owed[s]) > double(seats) || x.chips - before[s] != x.won;
        }
        adds = adds && after == total;
    }
    CHECK(adds && !stuck && turns && !refused, "every chip is accounted for over %d wild hands", m);
    CHECK(!wrong && sidePots > m / 10, "%d all-ins and %d hands with side pots pay the right people (%d wrong)", allIns, sidePots, wrong);
}

static void rivals(int n)
{
    std::puts("Stud: the rivals");
    // Change a hole card nobody else has seen: nobody else's mind may change.
    Rng rng(71);
    int looked = 0, changed = 0;
    for (int i = 0; i < 1500; ++i) {
        Stud t(uint64_t(i) + 1, 10, 20);
        for (const Regular& r : captainsRegulars())
            t.sit(r.who, 2000, r.style);
        t.deal();
        for (uint32_t steps = rng.below(12); steps && t.phase() != Stud::Phase::Showdown; --steps)
            t.phase() == Stud::Phase::Deal ? t.dealStreet() : t.act(t.think());
        if (t.phase() != Stud::Phase::Betting)
            continue;
        const size_t at = size_t(t.toAct());
        Rng a(uint64_t(i) + 5), b(uint64_t(i) + 5);
        const auto first = Stud::decide(t.viewFor(at), t.seats()[at].style, a);
        for (size_t s = 0; s < t.seats().size(); ++s)
            if (s != at)
                t.seats()[s].hole = {uint8_t(1 + rng.below(13)), uint8_t(rng.below(4))};
        const auto second = Stud::decide(t.viewFor(at), t.seats()[at].style, b);
        ++looked;
        changed += first.move.act != second.move.act || first.move.to != second.move.to || first.chance != second.chance;
    }
    CHECK(looked > 800 && !changed, "none of them knows a card they can't see (%d decisions, %d changed)", looked, changed);

    // A long night of the five of them, and what their faces were worth to anyone watching.
    const double t0 = seconds();
    Stud t(72, 10, 20);
    for (const Regular& r : captainsRegulars())
        t.sit(r.who, 3000, r.style);
    // The table wipes the player's look, so nobody sits in seat 0's place here: the heir is in it.
    struct Tally { double won = 0, sf = 0, sh = 0, sx = 0, sxx = 0, sff = 0, shh = 0, sfx = 0, shx = 0; int n = 0, folds = 0, raises = 0, bluffs = 0; };
    std::array<Tally, 5> tally{};
    int shows = 0, played = 0, thinks = 0;
    double pots = 0;
    for (int i = 0; i < n; ++i) {
        for (Stud::Seat& s : t.seats())
            s.chips = 3000;
        if (!t.deal())
            break;
        ++played;
        while (t.phase() != Stud::Phase::Showdown) {
            if (t.phase() == Stud::Phase::Deal) {
                t.dealStreet();
                continue;
            }
            const size_t at = size_t(t.toAct());
            const Stud::Move mv = t.think();
            ++thinks;
            Tally& y = tally[at];
            // How good their hand really is, from the hole card up: a pair or better, or not.
            std::vector<Card> h = t.seats()[at].up;
            h.push_back(t.seats()[at].hole);
            int paired = 0;
            for (size_t a = 0; a < h.size(); ++a)
                for (size_t b = 0; b < a; ++b)
                    paired += h[a].rank == h[b].rank;
            const double weak = paired ? 0.0 : 1.0, f = t.look(at).face, k = t.look(at).hands;
            y.n++;
            y.sx += weak; y.sxx += weak * weak;
            y.sf += f; y.sff += f * f; y.sfx += f * weak;
            y.sh += k; y.shh += k * k; y.shx += k * weak;
            y.folds += mv.act == Stud::Act::Fold;
            y.raises += mv.act == Stud::Act::Raise;
            y.bluffs += mv.act == Stud::Act::Raise && weak > 0.0 && h.size() >= 4;
            if (!t.act(mv)) {
                CHECK(false, "a rival made a move the rules refuse");
                return;
            }
        }
        shows += t.contested();
        pots += t.potTotal();
        t.settle();
        for (size_t s = 0; s < 5; ++s)
            tally[s].won += t.seats()[s].won;
    }
    std::printf("       %d hands, %.2f ms a decision, average pot %.0f, %.0f%% go to a showdown\n", played, (seconds() - t0) * 1000.0 / std::max(1, thinks), pots / played, 100.0 * shows / played);
    std::array<double, 5> face{}, hand{};
    double sum = 0.0;
    for (size_t s = 0; s < 5; ++s) {
        const Tally& y = tally[s];
        auto corr = [&](double a, double aa, double ax) {
            const double c = ax / y.n - a / y.n * (y.sx / y.n), va = aa / y.n - a / y.n * (a / y.n), vx = y.sxx / y.n - y.sx / y.n * (y.sx / y.n);
            return c / std::sqrt(std::max(1e-12, va * vx));
        };
        face[s] = corr(y.sf, y.sff, y.sfx);
        hand[s] = corr(y.sh, y.shh, y.shx);
        sum += y.won;
        std::printf("       %-24s %+6.1f a hand, folds %2.0f%%, raises %2.0f%%, big bluffs %d; face tells %+.2f, hands %+.2f\n", captainsRegulars()[s].who, y.won / played,
                    100.0 * y.folds / y.n, 100.0 * y.raises / y.n, y.bluffs, face[s], hand[s]);
    }
    CHECK(sum == 0.0 && played == n, "what one wins another loses");
    CHECK(double(shows) / played > 0.15 && double(shows) / played < 0.85, "hands end both ways");
    // Seat 0's face is the game's to set, so the heir (sitting there) shows nothing.
    CHECK(face[3] > 0.25 && std::abs(face[1]) < 0.06, "the cook's face can be read, the sharp's can't");
    CHECK(face[2] < -0.15 && hand[2] > 0.15 && hand[1] < -0.1, "the star's face and the sharp's hands lie; the star's hands don't");
    CHECK(tally[4].folds * double(tally[0].n) > tally[0].folds * double(tally[4].n), "the widow waits, the heir doesn't");

    // And they read you: the same bet, made with an easy face and a strained one.
    int calm = 0, strained = 0;
    for (int i = 0; i < 3000; ++i)
        for (int k = 0; k < 2; ++k) {
            Stud u(uint64_t(i) + 900, 10, 20);
            u.sit("You", 3000, {});
            u.sit("sharp", 3000, captainsRegulars()[1].style);
            u.deal();
            while (u.phase() != Stud::Phase::Showdown && u.street() < 4)
                u.phase() == Stud::Phase::Deal ? u.dealStreet() : u.act({Stud::Act::Call, 0});
            if (u.phase() == Stud::Phase::Betting && u.toAct() == 1)
                u.act({Stud::Act::Call, 0});
            if (u.phase() != Stud::Phase::Betting || !u.raiseFrom(0) || !u.act({Stud::Act::Raise, u.potTotal()}))
                continue;
            u.showPlayer(k ? Stud::Look{1.0f, 1.0f} : Stud::Look{0.0f, 0.0f});
            (k ? strained : calm) += u.think().act != Stud::Act::Fold;
        }
    CHECK(strained > calm * 1.05, "the sharp calls a nervous bet more than a calm one (%d against %d)", strained, calm);
}

int main(int argc, char** argv)
{
    const int scale = argc > 1 ? std::max(1, std::atoi(argv[1])) : 1;
    const std::string only = argc > 2 ? argv[2] : "";
    auto want = [&](const char* s) { return only.empty() || only == s; };
    if (want("cup")) cup(4000 * scale);
    if (want("chohan")) chohan(200000 * scale);
    if (want("oicho")) oicho(400000 * scale);
    if (want("hands")) hands();
    if (want("stud")) studDeal(60000 * scale);
    if (want("rivals")) rivals(4000 * scale);
    std::printf("%s\n", failures ? "SOME CHECKS FAILED" : "all checks passed");
    return failures ? 1 : 0;
}
