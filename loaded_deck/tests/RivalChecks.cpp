// Headless checks for the five rivals: does their money add up, does the sharp play his cards
// by the book, does the widow's system do what it says, and do they last the night?
//   LoadedDeckRivalChecks [scale]
#include "Habits.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

using namespace deck;

static int failures = 0;
#define CHECK(cond, ...)                              \
    do {                                              \
        const bool ok_ = (cond);                      \
        std::printf("%s ", ok_ ? "  ok  " : " FAIL "); \
        std::printf(__VA_ARGS__);                     \
        std::printf("\n");                            \
        failures += ok_ ? 0 : 1;                      \
    } while (0)

int main(int argc, char** argv)
{
    const int scale = argc > 1 ? std::max(1, std::atoi(argv[1])) : 1;

    { // The Labouchère: a finished row pays exactly its sum, whatever order it came in.
        Rng rng(5);
        bool right = true;
        int rows = 0;
        for (int i = 0; i < 2000; ++i) {
            Cancellation c;
            int up = 0;
            for (int k = 0; k < 400; ++k) {
                const int u = c.units();
                const bool won = rng.below(38) < 18, last = c.row().size() <= 2 && won;
                up += won ? u : -u;
                c.result(won);
                if (last) {
                    ++rows;
                    right &= up == 10;
                    break;
                }
            }
        }
        CHECK(right && rows > 1000, "a finished row of 1 2 3 4 always pays 10 (%d rows)", rows);
    }
    { // Basic strategy, against charts everybody agrees on
        auto c = [](int r) { return Card{uint8_t(r), 0}; };
        struct { int a, b, up; Play want; } t[] = {{8, 8, 10, Play::Split}, {10, 10, 6, Play::Stand}, {5, 5, 9, Play::Double}, {1, 7, 9, Play::Hit}, {1, 7, 2, Play::Stand}, {1, 6, 4, Play::Double}, {10, 6, 10, Play::Hit}, {10, 2, 4, Play::Stand}, {10, 2, 3, Play::Hit}, {9, 9, 7, Play::Stand}, {6, 5, 10, Play::Double}, {1, 1, 1, Play::Split}};
        int wrong = 0;
        for (const auto& x : t)
            wrong += basicPlay({c(x.a), c(x.b)}, c(x.up), true, true) != x.want;
        CHECK(!wrong, "basic strategy agrees with the chart on %d hands (%d wrong)", int(std::size(t)), wrong);
    }
    { // The same cards at one stake: what the house takes from a man who plays by the book
        Blackjack g(11);
        const int n = 400000 * scale;
        double in = 0, back = 0;
        for (int i = 0; i < n; ++i) {
            g.deal(10);
            double stake = 10;
            while (g.phase() == Blackjack::Phase::Player)
                switch (basicPlay(g.hands()[g.active()].cards, g.dealer()[0], g.canDouble(), g.canSplit())) {
                case Play::Hit: g.hit(); break;
                case Play::Stand: g.stand(); break;
                case Play::Double: stake += g.doubleDown(); break;
                case Play::Split: stake += g.split(); break;
                }
            while (!g.dealerStep()) {
            }
            back += g.settle();
            in += stake;
        }
        const double edge = (in - back) / (10.0 * n);
        CHECK(edge > -0.003 && edge < 0.012, "the house keeps %.2f%% of a stake from basic play", edge * 100);
    }
    { // Every dollar is accounted for, and nobody bets what they haven't got
        bool even = true, solvent = true;
        for (int s = 0; s < 40; ++s) {
            Habits h(100 + uint64_t(s));
            Rng rng(uint64_t(s) * 7 + 1);
            for (int i = 0; i < 400; ++i) {
                const int n = int(rng.below(38)), a = 1 + int(rng.below(6)), b = 1 + int(rng.below(6));
                for (Rival r : {Rival::Heir, Rival::Widow}) {
                    const int before = h.of(r).money;
                    h.backWheel(r, 1000);
                    solvent &= h.of(r).money >= 0;
                    even &= before + h.number(r, n) == h.of(r).money;
                }
                for (Rival r : {Rival::Star, Rival::Cook}) {
                    const int before = h.of(r).money + h.of(r).craps.riding();
                    h.backDice(r, 1000);
                    solvent &= h.of(r).money >= 0;
                    even &= before + h.dice(r, a, b) == h.of(r).money + h.of(r).craps.riding();
                }
                const int before = h.of(Rival::Sharp).money;
                if (h.dealCards(1000)) {
                    while (!h.playCard())
                        solvent &= h.of(Rival::Sharp).money >= 0;
                    even &= before + h.of(Rival::Sharp).last == h.of(Rival::Sharp).money;
                }
            }
        }
        CHECK(even, "what they win and lose is what their money changes by");
        CHECK(solvent, "nobody stakes money they haven't got");
    }
    { // The chronometer
        CHECK(furthestAhead(900, 12, {-200, 500, -1000, 0, 880}) == 0, "furthest ahead after a night's play, the chronometer is yours");
        CHECK(furthestAhead(900, 7, {-200, 500, -1000, 0, 880}) == 5, "but not if you've played fewer than eight hands");
        CHECK(furthestAhead(400, 12, {-200, 500, -1000, 0, 300}) == 2, "somebody further ahead gets it");
        CHECK(furthestAhead(-50, 12, {-200, 0, -1000, 0, -1}) == -1, "with nobody ahead he keeps it");
    }
    { // Whole nights
        const int nights = 400 * scale;
        double money[kGamblers]{};
        int gone[kGamblers]{}, refilled = 0;
        for (int n = 0; n < nights; ++n) {
            Habits h(9000 + uint64_t(n));
            for (float hour = 18.0f; hour < 28.0f; hour += 0.25f)
                h.pass(0.25f, hour);
            for (size_t i = 0; i < kGamblers; ++i) {
                money[i] += h.of(Rival(i)).money;
                gone[i] += h.of(Rival(i)).gone;
            }
            refilled += h.refills() > 0;
        }
        for (size_t i = 0; i < kGamblers; ++i)
            std::printf("       %-16s starts with $%d, ends on $%.0f, broke %.0f%% of nights\n", persona(Rival(i)).name, persona(Rival(i)).bankroll, money[i] / nights, 100.0 * gone[i] / nights);
        CHECK(!gone[size_t(Rival::Sharp)] && refilled > 0, "the sharp never goes broke, and gets a rack on %.0f%% of nights", 100.0 * refilled / nights);
        for (Rival r : {Rival::Heir, Rival::Star, Rival::Cook, Rival::Widow}) {
            const double g = double(gone[size_t(r)]) / nights;
            CHECK(g > 0.01 && g < 0.5, "%s can go broke, and usually doesn't (%.0f%%)", persona(r).name, g * 100);
        }
    }
    std::printf(failures ? "%d FAILED\n" : "All good\n", failures);
    return failures ? 1 : 0;
}
