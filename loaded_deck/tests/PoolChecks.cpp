// Headless: the pool table that rolls with the ship. LoadedDeckPoolChecks [games]
#include "../src/Night.h"
#include "../src/Ship.h"
#include "../src/ship/PoolMatch.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>

using namespace deck;

namespace {
int g_bad = 0;
void check(bool ok, const char* what)
{
    std::printf("%s %s\n", ok ? "  ok " : "FAIL ", what);
    g_bad += !ok;
}
SeaPool bare() // the cue ball alone in the middle
{
    SeaPool t;
    for (SeaBall& b : t.balls())
        b.on = false;
    t.balls()[0] = SeaBall{};
    return t;
}
glm::vec3 lean(float deg, float pitch = 0.0f) { return Ship::gravityFor(radians(deg), radians(pitch)); }

void physics()
{
    // Level: a rolling ball loses mu g.
    SeaPool t = bare();
    t.balls()[0].pos = {0.0f, 0.9f};
    t.balls()[0].vel = {0.0f, -0.6f};
    t.balls()[0].spin = {-0.6f / SeaPool::kR, 0, 0};
    for (int i = 0; i < 100; ++i)
        t.step(0.01f, lean(0));
    check(std::abs(glm::length(t.balls()[0].vel) - (0.6f - SeaPool::kRoll * kG)) < 0.002f, "a rolling ball on the level loses speed at mu g");
    // On a slope: 5/7 g sin, less the nap.
    t = bare();
    t.balls()[0].pos = {-0.4f, 0.3f};
    for (int i = 0; i < 50; ++i)
        t.step(0.01f, lean(5));
    const float want = 0.5f * (5.0f / 7.0f * kG * std::sin(radians(5)) - SeaPool::kRoll * kG * std::cos(radians(5)));
    std::printf("      after half a second at 5 degrees: %.3f m/s, theory %.3f\n", double(t.balls()[0].vel.x), double(want));
    check(std::abs(t.balls()[0].vel.x - want) < 0.004f, "a ball let go on a 5 degree slope gathers speed at 5/7 g sin, less the nap");
    const float hold = degrees(SeaPool::restingLean());
    std::printf("      a ball lies still up to %.2f degrees\n", double(hold));
    t = bare();
    for (int i = 0; i < 300; ++i)
        t.step(0.01f, lean(hold - 0.03f));
    check(glm::length(t.balls()[0].pos) < 1e-4f, "just under that it stays put");
    for (int i = 0; i < 300; ++i)
        t.step(0.01f, lean(hold + 0.05f));
    check(t.balls()[0].pos.x > 0.01f, "just over it, it rolls downhill");
    // Draw comes back, follow goes on.
    for (float h : {-0.8f, 0.8f}) {
        t = bare();
        t.balls()[0].pos = {0.0f, 0.5f};
        t.balls()[1] = SeaBall{};
        t.balls()[1].pos = {0.0f, 0.1f};
        t.strike({{0, -1}, 2.2f, 0.0f, h});
        for (int i = 0; i < 90; ++i)
            t.step(0.01f, lean(0));
        std::printf("      %s: the cue ball meets the other at %.2f and is at %.2f\n", h < 0 ? "draw" : "follow", 0.1 + 2 * double(SeaPool::kR), double(t.balls()[0].pos.y));
        check(h < 0 ? t.balls()[0].pos.y > 0.20f : t.balls()[0].pos.y < 0.05f, h < 0 ? "draw brings the cue ball back" : "follow takes it on");
    }
    // Balls piled against the low rail come to rest, and none sinks into another.
    t.rack(3);
    for (int i = 0; i < 1500; ++i)
        t.step(0.01f, lean(3));
    float fast = 0.0f, deep = 0.0f;
    for (int i = 0; i < 16; ++i)
        for (int j = i + 1; j < 16; ++j)
            if (t.balls()[size_t(i)].on && t.balls()[size_t(j)].on)
                deep = std::max(deep, 2 * SeaPool::kR - glm::distance(t.balls()[size_t(i)].pos, t.balls()[size_t(j)].pos));
    for (const SeaBall& b : t.balls())
        if (b.on)
            fast = std::max(fast, glm::length(b.vel));
    std::printf("      a steady 3 degrees: %d still up, fastest %.4f m/s, deepest overlap %.3f mm\n", t.left(), double(fast), double(deep * 1000));
    check(fast < 0.02f && deep < 0.0008f, "a pile against the low rail lies still");
    // Nothing leaves the table but through a pocket, however hard it's hit.
    Rng rng(5);
    bool in = true;
    for (int k = 0; k < 300; ++k) {
        t.rack(uint32_t(k));
        const float a = rng.range(0, kTau);
        t.strike({{std::cos(a), std::sin(a)}, 9.0f, rng.range(-1, 1), rng.range(-1, 1)});
        for (int i = 0; i < 100; ++i)
            t.step(0.02f, lean(rng.range(-10, 10), rng.range(-3, 3)));
        for (const SeaBall& b : t.balls())
            in = in && std::isfinite(b.pos.x + b.vel.x + b.spin.y) && (!b.on || (std::abs(b.pos.x) < 0.55f && std::abs(b.pos.y) < 1.05f));
    }
    check(in, "300 hard breaks in a gale: every ball is on the cloth or down a pocket");
}

// The night as it is: what the lean does to a table nobody touches.
void night()
{
    std::printf("\nhour   lean (mean, worst)   of 15 left alone for two minutes, the sea takes\n");
    float early = 0.0f, late = 0.0f;
    for (float hour : {18.0f, 20.0f, 22.0f, 24.0f, 26.0f, 27.0f}) {
        float mean = 0.0f, worst = 0.0f, gone = 0.0f;
        for (int k = 0; k < 6; ++k) {
            Ship ship(uint64_t(k + 1));
            ship.setSea(weatherAt(hour, 0.0f).sea);
            ship.jumpSea(weatherAt(hour, 0.0f).sea);
            for (int i = 0; i < 6000; ++i)
                ship.step(0.02f);
            SeaPool t;
            t.quiet = true;
            t.rack(uint32_t(k));
            Rng rng(uint64_t(k) + 9);
            for (int i = 1; i < 16; ++i) // spread about
                do
                    t.balls()[size_t(i)].pos = {rng.range(-0.44f, 0.44f), rng.range(-0.94f, 0.94f)};
                while (!t.clear(t.balls()[size_t(i)].pos, i));
            for (int i = 0; i < 6000; ++i) {
                ship.step(0.02f);
                t.step(0.02f, ship.gravity());
                mean += std::abs(ship.roll()) / 36000.0f;
                worst = std::max(worst, std::abs(ship.roll()));
            }
            gone += float(15 - t.left()) / 6.0f;
        }
        std::printf("%4.0f   %4.1f %5.1f deg         %.1f\n", double(hour), double(degrees(mean)), double(degrees(worst)), double(gone));
        (hour < 19 ? early : late) = gone;
    }
    check(early < 0.5f, "at six she's a true table");
    check(late > 3.0f, "at three the sea plays too");
}

void matches(int games)
{
    std::printf("\nHim against himself, %d games an hour (his aim out by 0.4 degrees)\n", games);
    for (float hour : {18.0f, 22.0f, 27.0f}) {
        int wins[3]{}, broke = 0, sea = 0, strokes = 0, sunk = 0, bad = 0;
        double seconds = 0.0, thought = 0.0, longest = 0.0;
        for (int k = 0; k < games; ++k) {
            Ship ship(uint64_t(k + 1));
            ship.jumpSea(weatherAt(hour, 0.0f).sea);
            for (int i = 0; i < 3000; ++i)
                ship.step(0.02f);
            Rng rng(uint64_t(k) * 7 + 3);
            PoolMatch m;
            m.start(uint32_t(k), k % 2);
            double t = 0.0;
            for (; m.on() && t < 3600.0; t += 1.0 / 60) {
                ship.step(1.0f / 60);
                if (m.phase() == PoolMatch::Phase::Aim && m.clock() > 2.5f) {
                    if (m.racked()) {
                        m.place({rng.range(-0.2f, 0.2f), 0.6f});
                        m.shoot({glm::normalize(SeaPool::footSpot() - m.table().balls()[0].pos), 7.0f});
                        ++strokes;
                    } else {
                        const auto a = std::chrono::steady_clock::now();
                        const SeaPlan p = planShot(m.table(), ship.gravity(), m.inHand(), rng.next());
                        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count();
                        thought += ms;
                        longest = std::max(longest, ms);
                        if (m.inHand() && !m.place(p.cueAt))
                            m.place({rng.range(-0.4f, 0.4f), rng.range(0.55f, 0.9f)});
                        SeaShot s = p.shot;
                        const float w = (rng.unit() + rng.unit() + rng.unit() - 1.5f) * radians(0.8f);
                        s.dir = {s.dir.x * std::cos(w) - s.dir.y * std::sin(w), s.dir.x * std::sin(w) + s.dir.y * std::cos(w)};
                        if (!m.inHand()) {
                            m.shoot(s);
                            ++strokes;
                        }
                    }
                }
                m.step(1.0f / 60, ship.gravity());
            }
            bad += m.score(0) + m.score(1) + m.score(2) + m.table().left() != 15 || m.on();
            const int w = m.winner();
            ++wins[w < 0 ? 2 : w];
            broke += w == k % 2;
            sea += m.score(2);
            sunk += m.score(0) + m.score(1);
            seconds += t;
        }
        std::printf("%4.0f h: %d / %d, %d drawn, the breaker won %d; %.1f balls a game to the players, %.1f to the sea; %.0f strokes, %.1f minutes; he thinks %.0f ms, %.0f at worst\n", double(hour), wins[0],
                    wins[1], wins[2], broke, double(sunk) / games, double(sea) / games, double(strokes) / games, seconds / games / 60.0, thought / std::max(1, strokes), longest);
        check(bad == 0, "every game ends, and all fifteen balls are accounted for");
        check(seconds / games < 60 * 8, "in under eight minutes");
    }
}
} // namespace

int main(int argc, char** argv)
{
    physics();
    night();
    matches(argc > 1 ? std::atoi(argv[1]) : 20);
    // What it costs a frame: sixteen balls loose for a sixtieth of a second.
    SeaPool t;
    t.quiet = true;
    const auto a = std::chrono::steady_clock::now();
    for (int i = 0; i < 2000; ++i) {
        if (i % 100 == 0) {
            t.rack(uint32_t(i));
            t.strike({{0.02f, -1}, 7.0f});
        }
        t.step(1.0f / 60, lean(4));
    }
    std::printf("\nthe table costs %.3f ms a frame\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count() / 2000);
    if (g_bad)
        std::printf("\n%d checks FAILED\n", g_bad);
    else
        std::printf("\nall checks passed\n");
    return g_bad ? 1 : 0;
}
