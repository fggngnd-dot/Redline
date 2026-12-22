// Headless checks: the games are fair when she's level, and lean when she does.
//   LoadedDeckChecks [scale] [section]   (scale multiplies the physical spins and rolls)
//   LoadedDeckChecks bake <file>         (fills a coin pusher and saves it for the game)
#include "Roulette.h"
#include "Ship.h"
#include "TableDice.h"
#include "Tables.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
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
template <size_t N> static double chi2(const std::array<int, N>& c, int n)
{
    const double e = double(n) / double(N);
    double x = 0.0;
    for (int v : c)
        x += (v - e) * (v - e) / e;
    return x;
}

static void ship()
{
    std::puts("Ship");
    for (float sea : {1.0f, 3.0f, 6.0f, 9.0f}) {
        Ship s(4);
        s.jumpSea(sea);
        float peak = 0.0f, last = 0.0f;
        double sq = 0.0;
        int up = 0, n = 0;
        for (int i = 0; i < 60 * 1800; ++i) {
            s.step(1.0f / 60.0f);
            if (i < 60 * 60)
                continue;
            peak = std::max(peak, std::abs(s.roll()));
            sq += double(s.roll()) * s.roll();
            up += last < 0.0f && s.roll() >= 0.0f;
            last = s.roll();
            ++n;
        }
        const double rms = degrees(float(std::sqrt(sq / n))), period = double(n) / 60.0 / std::max(1, up);
        CHECK(degrees(peak) < 25.0f && period > 12.0 && period < 21.0, "sea %.0f m: roll rms %.2f deg, peak %.1f deg, period %.1f s", sea, rms,
              degrees(peak), period);
    }
    Ship s(1);
    s.jumpSea(0.0f);
    s.pump(1.0f);
    for (int i = 0; i < 60 * 240; ++i)
        s.step(1.0f / 60.0f);
    CHECK(std::abs(degrees(s.meanHeel()) - 5.0f) < 0.3f, "a full starboard tank lists her %.2f deg", degrees(s.meanHeel()));
}

struct Spins {
    std::array<int, kPockets> number{};
    std::array<int, 8> octant{};
    int n = 0, stuck = 0;
    double time = 0.0;
};
static Spins spinMany(int n, float roll, uint64_t seed)
{
    Spins out;
    Rng rng(seed);
    const glm::vec3 g = Ship::gravityFor(roll, 0.0f);
    RouletteWheel w;
    for (int i = 0; i < n; ++i) {
        w.launch(rng);
        while (w.phase() != RouletteWheel::Phase::Settled)
            w.step(1.0f / 60.0f, g);
        out.stuck += w.time() > 59.0f;
        ++out.number[size_t(pocketOf(w.result()))];
        ++out.octant[size_t(w.dropAngle() / kTau * 8.0f) % 8];
        out.time += w.time();
        ++out.n;
    }
    return out;
}

static void roulette(int n)
{
    std::puts("Roulette wheel");
    const double t0 = seconds();
    const Spins level = spinMany(n, 0.0f, 11);
    std::printf("       %d spins in %.1f s\n", n, seconds() - t0);
    CHECK(level.stuck == 0, "every ball finds a pocket (%d stuck)", level.stuck);
    CHECK(level.time / n > 10 && level.time / n < 28, "a spin takes %.1f s", level.time / n);
    CHECK(chi2(level.number, n) < 69.3, "level: numbers even, chi2 %.1f (69.3 is one in a thousand)", chi2(level.number, n));
    CHECK(chi2(level.octant, n) < 24.3, "level: leaves the rim anywhere, chi2 %.1f (24.3)", chi2(level.octant, n));
    for (float deg : {0.2f, 1.0f, 3.0f, 6.0f, 10.0f}) {
        const Spins s = spinMany(n / 4, radians(deg), 12);
        int best = 0;
        for (size_t i = 0; i < 8; ++i)
            best = std::max(best, s.octant[i] + s.octant[(i + 1) % 8]);
        std::printf("       heel %4.1f deg, drops by eighth from starboard:", deg);
        for (int o : s.octant)
            std::printf(" %4.1f%%", 100.0 * o / s.n);
        std::printf("  (%d stuck, %.1f s)\n", s.stuck, s.time / s.n);
        CHECK(s.stuck == 0 && chi2(s.number, s.n) < 69.3, "  numbers alone still look even, chi2 %.1f", chi2(s.number, s.n));
        if (deg >= 1.0f)
            CHECK(best > s.n * 0.4, "  the best quarter of the rim gets %.0f%% of drops", 100.0 * best / s.n);
    }
    // A player who clocks the wheel with ordinary reflexes and covers nine pockets.
    for (float deg : {0.0f, 3.0f, 6.0f}) {
        Rng rng(77);
        const glm::vec3 g = Ship::gravityFor(radians(deg), 0.0f);
        std::array<int, kPockets> off{};
        int plays = 0;
        for (int i = 0; i < n / 4; ++i) {
            RouletteWheel w;
            w.launch(rng);
            WheelClock clock;
            float lastBall = wrapTau(w.ballAngle()), lastZero = w.rotorAngle();
            int guess = -1;
            while (w.phase() != RouletteWheel::Phase::Settled) {
                w.step(1.0f / 120.0f, g);
                const float ball = wrapTau(w.ballAngle()), zero = w.rotorAngle();
                if (guess < 0 && w.phase() == RouletteWheel::Phase::Rim) {
                    if (ball < 1.5f && lastBall > 4.5f && w.ballSpeed() < 9.0f)
                        clock.tapBall(w.time() + rng.range(-0.035f, 0.035f));
                    if (zero > 4.5f && lastZero < 1.5f)
                        clock.tapZero(w.time() + rng.range(-0.035f, 0.035f));
                    if (clock.ready() && w.ballSpeed() < 7.0f)
                        guess = clock.predict(g);
                }
                lastBall = ball;
                lastZero = zero;
            }
            if (guess < 0)
                continue;
            ++plays;
            ++off[size_t((pocketOf(w.result()) - guess + kPockets) % kPockets)];
        }
        auto nine = [&](int o) {
            int sum = 0;
            for (int j = -4; j <= 4; ++j)
                sum += off[size_t((o + j + kPockets) % kPockets)];
            return sum;
        };
        int at = 0;
        for (int o = 1; o < kPockets; ++o)
            if (nine(o) > nine(at))
                at = o;
        std::printf("       clocked at %.0f deg: %d plays, nine pockets round the call hit %.1f%% (chance 23.7%%, break-even 25.0%%); round call %+d, %.1f%%\n",
                    deg, plays, 100.0 * nine(0) / std::max(1, plays), at > 19 ? at - 38 : at, 100.0 * nine(at) / std::max(1, plays));
    }
}

static void bets()
{
    std::puts("Roulette bets");
    using K = RouletteBet::Kind;
    for (int k = 0; k <= int(K::High); ++k) {
        RouletteBet b{K(k)};
        b.amount = 1;
        const int size[] = {1, 2, 3, 4, 5, 6};
        if (K(k) == K::TopLine)
            b.numbers = {0, 37, 1, 2, 3, -1};
        else if (k <= int(K::SixLine))
            for (int i = 0; i < size[k]; ++i)
                b.numbers[size_t(i)] = 1 + i;
        int back = 0;
        for (int n = 0; n < 38; ++n)
            back += payout(b, n);
        const double edge = 100.0 * (38 - back) / 38;
        CHECK(std::abs(edge - (K(k) == K::TopLine ? 7.895 : 5.263)) < 0.01, "bet %d: house edge %.2f%%", k, edge);
    }
}

static void dice(int n)
{
    std::puts("Dice");
    const double t0 = seconds();
    Rng rng(5);
    TableDice d;
    std::array<int, 6> faces{};
    int bad = 0, good = 0, sevens = 0;
    double rest = 0.0;
    const glm::vec3 g = Ship::gravityFor(0.0f, 0.0f);
    for (int i = 0; i < n; ++i) {
        d.roll(rng, rng.range(0.4f, 0.8f), rng.range(-0.3f, 0.3f), g);
        while (d.step(1.0f / 60.0f, g)) {
        }
        if (!d.counts()) {
            ++bad;
            continue;
        }
        ++good;
        for (int f : d.faces())
            ++faces[size_t(f - 1)];
        sevens += d.total() == 7;
        rest += d.dice()[0].position.x;
    }
    std::printf("       %d rolls in %.1f s, resting at x %.2f on average\n", n, seconds() - t0, rest / std::max(1, good));
    CHECK(bad < n / 12, "cocked or lost %.1f%%", 100.0 * bad / n);
    CHECK(chi2(faces, good * 2) < 20.5, "faces even, chi2 %.1f (20.5 is one in a thousand)", chi2(faces, good * 2));
    CHECK(std::abs(double(sevens) / std::max(1, good) - 1.0 / 6.0) < 0.04, "sevens %.1f%% (16.7)", 100.0 * sevens / std::max(1, good));
}

static void craps(int n)
{
    std::puts("Craps rules");
    Rng rng(9);
    auto edge = [&](CrapsBet b) {
        double in = 0.0, back = 0.0;
        Craps c;
        for (int i = 0; i < n; ++i) {
            if (!c.bet(b) && c.put(b, 60, 1000))
                in += 60;
            back += c.roll(1 + int(rng.below(6)), 1 + int(rng.below(6)));
        }
        return 100.0 * (in - back - c.riding()) / in;
    };
    const double pass = edge(CrapsBet::Pass), dont = edge(CrapsBet::DontPass), field = edge(CrapsBet::Field);
    CHECK(std::abs(pass - 1.41) < 0.35, "pass line %.2f%% (1.41)", pass);
    CHECK(std::abs(dont - 1.36) < 0.35, "don't pass %.2f%% (1.36)", dont);
    CHECK(std::abs(field - 2.78) < 0.35, "field %.2f%% (2.78)", field);
}

static void blackjack(int n)
{
    std::puts("Blackjack");
    Blackjack t(3);
    double in = 0.0, back = 0.0;
    for (int i = 0; i < n; ++i) {
        t.deal(10);
        in += 10; // the edge is quoted on the first bet
        double extra = 0.0;
        while (t.phase() == Blackjack::Phase::Player) { // basic strategy for four or more decks, S17
            const auto& h = t.hands()[t.active()];
            const HandTotal v = handTotal(h.cards);
            const int up = t.dealer()[0].rank == 1 ? 11 : cardValue(t.dealer()[0]);
            const int c = cardValue(h.cards[0]);
            if (t.canSplit() && (c == 1 || c == 8 || (c == 9 && up <= 9 && up != 7) || (c == 7 && up <= 7) || (c == 6 && up <= 6) ||
                                 (c <= 3 && up <= 7) || (c == 4 && (up == 5 || up == 6)))) {
                extra += t.split();
                continue;
            }
            const bool softDouble = v.soft && v.total <= 18 && up <= 6 && up >= (v.total <= 14 ? 5 : v.total <= 16 ? 4 : 3);
            const bool hardDouble = !v.soft && ((v.total == 11 && up <= 10) || (v.total == 10 && up <= 9) || (v.total == 9 && up >= 3 && up <= 6));
            if (t.canDouble() && (softDouble || hardDouble)) {
                extra += t.doubleDown();
                continue;
            }
            const bool hit = v.soft ? v.total <= 17 || (v.total == 18 && up >= 9)
                                    : v.total <= 11 || (v.total == 12 && (up < 4 || up > 6)) || (v.total <= 16 && up >= 7);
            hit ? t.hit() : t.stand();
        }
        while (!t.dealerStep()) {
        }
        back += t.settle() - extra;
    }
    const double edge = 100.0 * (in - back) / in;
    CHECK(edge > 0.0 && edge < 0.9, "house edge against basic strategy %.2f%% (about 0.4)", edge);
}

static void slots(int n)
{
    std::puts("Slots");
    Rng rng(8);
    for (int r = 0; r < 3; ++r) {
        int sum = 0;
        for (int i = 0; i < Slot::kStops; ++i)
            sum += Slot::weight(r, i);
        CHECK(sum == Slot::kVirtual, "reel %d has %d virtual stops", r + 1, sum);
    }
    int hits = 0;
    for (int i = 0; i < n; ++i)
        hits += Slot::pays(Slot::spin(rng)) > 0;
    CHECK(std::abs(Slot::expectedReturn() - 0.94545) < 0.001, "returns %.3f%% (94.545)", 100.0 * Slot::expectedReturn());
    CHECK(std::abs(double(hits) / n - Slot::hitRate()) < 0.003, "pays on %.2f%% of pulls (%.2f expected)", 100.0 * hits / n, 100.0 * Slot::hitRate());
}

static void pusher()
{
    std::puts("Coin pusher");
    const double made = seconds();
    { CoinPusher p(21); }
    std::printf("       filling it takes %.1f s\n", seconds() - made);
    for (float deg : {0.0f, -6.0f, 3.0f, 6.0f, 10.0f}) {
        CoinPusher p(21);
        const int start = int(p.coins().size());
        const glm::vec3 lean = Ship::gravityFor(radians(deg), 0.0f);
        const glm::vec3 g{0.0f, lean.y, lean.x}; // the machine faces starboard
        int won = 0, lost = 0, in = 0;
        const double t0 = seconds();
        std::printf("       leaning %+3.0f deg, won/house each minute:", deg);
        for (int minute = 0; minute < 5; ++minute) {
            int w = 0, l = 0;
            for (int i = 0; i < 3600; ++i) {
                if (i % 90 == 0)
                    in += p.drop(float((i / 90) % 7 - 3) / 4.0f);
                p.step(1.0f / 60.0f, g);
                w += p.takeWon();
                l += p.takeLost();
            }
            std::printf(" %d/%d", w, l);
            won += w;
            lost += l;
        }
        std::printf("\n       %d coins, %d put in, %d won, %d to the house, %.2f ms a frame\n", start, in, won, lost, (seconds() - t0) * 1000.0 / 18000);
        CHECK(start + in - won - lost == int(p.coins().size()), "  no coin made or lost");
        if (deg == 0.0f)
            CHECK(won > in / 2 && won < in, "  level, it pays back %.0f%%", 100.0 * won / in);
        if (deg == 6.0f)
            CHECK(won > in, "  leaning out, it pays back %.0f%%", 100.0 * won / in);
    }
}

int main(int argc, char** argv)
{
    if (argc > 2 && std::string(argv[1]) == "bake") {
        const bool ok = CoinPusher(21).save(argv[2]);
        const size_t n = CoinPusher(21, std::string(argv[2])).coins().size();
        std::printf("%s: %zu coins\n", ok ? "saved" : "could not save", n);
        return ok && n > 100 ? 0 : 1;
    }
    const int scale = argc > 1 ? std::max(1, std::atoi(argv[1])) : 1;
    const std::string only = argc > 2 ? argv[2] : "";
    auto want = [&](const char* s) { return only.empty() || only == s; };
    if (want("ship")) ship();
    if (want("bets")) bets();
    if (want("craps")) craps(2000000);
    if (want("blackjack")) blackjack(2000000);
    if (want("slots")) slots(1000000);
    if (want("roulette")) roulette(4000 * scale);
    if (want("dice")) dice(1500 * scale);
    if (want("pusher")) pusher();
    std::printf("%s\n", failures ? "SOME CHECKS FAILED" : "all checks passed");
    return failures ? 1 : 0;
}
