// Checks for the bar pool table (game/src/activities/PoolPhysics.h, EightBall.h):
// the physics against what real balls do on real cloth, and eight-ball's rules.
//   * A stun shot stops the cue ball dead on a full hit; draw comes back, follow goes on.
//   * Sliding turns into rolling after ~2/7 of the speed is gone (the textbook 5/7 result).
//   * A rolled ball on a 7 ft bar box goes the length and back about once at ~2.5 m/s.
//   * A cut at 30 degrees sends the object ball near the ghost-ball line, thrown a little.
//   * Cushions: angle in ~ angle out without english; running english widens it.
//   * Pockets: straight in drops, a ball hitting the jaw hard rattles out.
//   * A break spreads the rack; the rules pick groups, call fouls, give ball in hand.
//   * Two computer players finish games, the hustler beats the drunk.

#include "activities/Darts.h"
#include "activities/EightBall.h"
#include "activities/PoolPhysics.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>
#include <string>

using namespace sandbox::activities;

namespace {
int g_failures = 0;
void check(bool ok, const std::string& what, double value = 0.0)
{
    std::printf("  [%s] %s (%.3f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

void clearTable(PoolTable& t)
{
    for (auto& b : t.balls()) {
        b = PoolBall{};
        b.onTable = false;
    }
}
void put(PoolTable& t, int i, glm::vec2 p)
{
    t.balls()[size_t(i)] = PoolBall{};
    t.balls()[size_t(i)].pos = p;
}
void run(PoolTable& t, float s = 20.0f)
{
    for (float x = 0.0f; x < s; x += 0.01f)
        if (!t.step(0.01f))
            break;
}
float angleOf(glm::vec2 d) { return std::atan2(-d.x, d.y); }
} // namespace

int main()
{
    std::printf("Pool physics\n");
    const PoolSpec spec;
    const float R = spec.radius;
    {
        // Sliding to rolling: a stun-struck ball rolls on at 5/7 of its speed.
        PoolTable t;
        clearTable(t);
        put(t, 0, {0.0f, -0.8f});
        t.strike({0.0f, 2.0f, 0.0f, 0.0f});
        float rolled = -1.0f;
        for (int i = 0; i < 2000; ++i) {
            t.step(0.001f);
            const PoolBall& b = t.balls()[0];
            const glm::vec2 slip = b.vel + glm::vec2(-R * b.spin.y, R * b.spin.x);
            if (glm::length(slip) < 1e-3f) {
                rolled = glm::length(b.vel);
                break;
            }
        }
        check(std::abs(rolled - 2.0f * 5.0f / 7.0f) < 0.05f, "a sliding ball rolls on at 5/7 of its speed (m/s)", rolled);
    }
    {
        // Stun, draw, follow on a full hit, object ball 0.6 m ahead.
        float stops[3] = {0, 0, 0};
        const float heights[3] = {-0.3f, -0.9f, 0.9f};
        for (int k = 0; k < 3; ++k) {
            PoolTable t;
            clearTable(t);
            put(t, 0, {0.0f, 0.0f});
            put(t, 1, {0.0f, 0.3f});
            t.strike({0.0f, 2.0f, 0.0f, heights[k]});
            // Where the cue ball is 0.8 s after the hit (before the object ball comes back off the rail).
            for (int i = 0; i < 3000 && t.eventCount() == 0; ++i)
                t.step(0.001f);
            for (int i = 0; i < 800; ++i)
                t.step(0.001f);
            stops[k] = t.balls()[0].pos.y - (0.3f - 2.0f * R);
        }
        check(std::abs(stops[0]) < 0.12f, "stun: the cue ball stops near where it hit (m)", stops[0]);
        check(stops[1] < -0.15f, "draw: it comes back (m)", stops[1]);
        check(stops[2] > 0.15f, "follow: it goes on through (m)", stops[2]);
    }
    {
        // Rolling resistance: a firm lag (2.5 m/s) on a bar box goes about the length and back.
        PoolTable t;
        clearTable(t);
        put(t, 0, {0.0f, -0.85f});
        t.strike({0.0f, 1.6f, 0.0f, 0.4f});
        run(t);
        int rails = 0;
        for (int i = 0; i < t.eventCount(); ++i)
            rails += t.events()[i].kind == PoolEvent::Kind::Cushion;
        const float y = t.balls()[0].pos.y;
        check(rails == 1 && y < 0.6f, "a lag at 1.6 m/s goes up, off the head rail, back down the table (y)", y);
    }
    {
        // A 30 degree cut: the object ball leaves near the line of centres (a little thrown).
        PoolTable t;
        clearTable(t);
        const glm::vec2 ob{0.0f, 0.2f};
        const float cut = 30.0f * 3.14159265f / 180.0f;
        const glm::vec2 lineOfCentres{std::sin(cut), std::cos(cut)};
        const glm::vec2 ghost = ob - lineOfCentres * (2.0f * R);
        put(t, 0, {ghost.x, ghost.y - 0.5f});
        put(t, 1, ob);
        t.strike({angleOf(ghost - t.balls()[0].pos), 2.0f, 0.0f, 0.0f});
        for (int i = 0; i < 600 && t.eventCount() == 0; ++i)
            t.step(0.001f);
        t.step(0.002f);
        const glm::vec2 v = glm::normalize(t.balls()[1].vel);
        const float off = std::acos(std::clamp(glm::dot(v, lineOfCentres), -1.0f, 1.0f)) * 180.0f / 3.14159265f;
        check(off > 0.3f && off < 4.0f, "a 30 degree cut goes off a degree or two from the line of centres (throw, deg)", off);
        const glm::vec2 cv = glm::normalize(t.balls()[0].vel);
        const float split = std::acos(std::clamp(glm::dot(cv, v), -1.0f, 1.0f)) * 180.0f / 3.14159265f;
        check(split > 75.0f && split < 100.0f, "the stunned cue ball goes off at ~90 degrees to it (deg)", split);
    }
    {
        // Into a cushion at 45 degrees: out near 45 (a bit narrower from the lost speed), wider with running english.
        float outs[2] = {0, 0};
        for (int k = 0; k < 2; ++k) {
            PoolTable t;
            clearTable(t);
            put(t, 0, {0.0f, 0.0f});
            const glm::vec2 d = glm::normalize(glm::vec2(0.4f, 0.4f));
            t.strike({angleOf(d), 2.0f, k == 0 ? 0.0f : -0.8f, 0.0f});
            for (int i = 0; i < 3000; ++i) {
                t.step(0.001f);
                bool hit = false;
                for (int e = 0; e < t.eventCount(); ++e)
                    hit = hit || t.events()[e].kind == PoolEvent::Kind::Cushion;
                if (hit && t.balls()[0].vel.x < 0.0f) {
                    t.step(0.05f);
                    break;
                }
            }
            const glm::vec2 v = t.balls()[0].vel;
            outs[k] = std::atan2(v.y, -v.x) * 180.0f / 3.14159265f; // from the cushion's line
        }
        check(outs[0] > 30.0f && outs[0] < 55.0f, "45 in, about 45 out (deg off the rail)", outs[0]);
        check(std::abs(outs[1] - outs[0]) > 3.0f, "english changes the angle off the rail (deg)", outs[1] - outs[0]);
    }
    {
        // Straight into a corner pocket; and a ball down the rail into the jaw too hard.
        PoolTable t;
        clearTable(t);
        put(t, 1, {0.2f, 0.6f});
        const glm::vec2 pocket = t.pocketAt(5);
        t.balls()[1].vel = glm::normalize(pocket - t.balls()[1].pos) * 1.5f;
        run(t);
        check(!t.balls()[1].onTable && t.balls()[1].pocket == 5, "straight at the corner: down", t.balls()[1].pocket);
        PoolTable u;
        clearTable(u);
        put(u, 1, {u.spec().width * 0.5f - 0.2f, 0.0f});
        const glm::vec2 jaw{u.spec().width * 0.5f - spec.cornerMouth / std::sqrt(2.0f), u.spec().length * 0.5f};
        u.balls()[1].vel = glm::normalize(jaw + glm::vec2(0.0f, -R * 0.7f) - u.balls()[1].pos) * 3.0f;
        run(u);
        check(u.balls()[1].onTable, "hit into the jaw: it rattles out", u.balls()[1].onTable);
    }
    std::printf("Eight-ball\n");
    {
        EightBall g;
        g.start(7, 0);
        int on = 0;
        for (const PoolBall& b : g.table().balls())
            on += b.onTable;
        check(on == 16 && g.table().balls()[8].onTable, "the rack: 15 balls and the cue ball", on);
        const glm::vec2 eight = g.table().balls()[8].pos, foot = g.table().footSpot();
        check(std::abs(eight.x) < 1e-4f && eight.y < foot.y, "the 8 in the middle of the rack", eight.y - foot.y);
        PoolShot brk = g.plan(1.0f, 3);
        g.shoot(brk);
        g.settle();
        float spread = 0.0f;
        for (int b = 1; b < 16; ++b)
            if (g.table().balls()[size_t(b)].onTable)
                spread = std::max(spread, glm::length(g.table().balls()[size_t(b)].pos - foot));
        const PoolOutcome o = g.finishShot();
        check(spread > 0.4f, "the break spreads the rack (m)", spread);
        check(o.legalBreak, "a hard break is legal: " + o.call, double(o.pocketed.size()));
    }
    {
        // Rules by hand: a scratch is a foul, ball in hand to the other player.
        EightBall g;
        g.start(9, 0);
        g.shoot(g.plan(1.0f, 1));
        g.settle();
        g.finishShot();
        const int shooter = g.turn();
        PoolTable& t = g.table();
        // Shoot the cue ball straight at a corner pocket, clear of everything.
        for (int b = 1; b < 16; ++b)
            t.balls()[size_t(b)].pos = glm::vec2(-0.4f + 0.05f * float(b), -0.7f);
        t.balls()[0] = PoolBall{};
        t.balls()[0].pos = {0.3f, 0.7f};
        g.shoot({angleOf(t.pocketAt(5) - t.balls()[0].pos), 1.5f, 0.0f, 0.0f});
        g.settle();
        const PoolOutcome o = g.finishShot();
        check(o.scratch && o.foul && g.ballInHand() && g.turn() == 1 - shooter, "a scratch: foul, ball in hand to the other player");
    }
    std::printf("Computer players\n");
    {
        int hustler = 0, games = 0, shots = 0;
        bool stuck = false;
        for (int game = 0; game < 6; ++game) {
            EightBall g;
            g.start(100u + uint32_t(game), game % 2);
            for (int n = 0; n < 160 && !g.over(); ++n) {
                const float skill = g.turn() == 0 ? 0.95f : 0.2f;
                g.shoot(g.plan(skill, uint32_t(game * 1000 + n)));
                g.settle();
                g.finishShot();
                ++shots;
            }
            if (!g.over()) {
                stuck = true;
                continue;
            }
            ++games;
            hustler += g.winner() == 0;
        }
        check(!stuck, "every game finishes", games);
        check(hustler >= 4, "the hustler (skill 0.95) beats the drunk (0.2) most games", hustler);
        std::printf("      %d shots over %d games\n", shots, games);
    }
    std::printf("Darts\n");
    {
        check(scoreAt(aimPoint(20, 3)).name() == "T20", "the treble 20's middle scores T20", scoreAt(aimPoint(20, 3)).score());
        check(scoreAt(aimPoint(16, 2)).name() == "D16", "the double 16's middle scores D16", scoreAt(aimPoint(16, 2)).score());
        check(scoreAt({0.0f, 0.0f}).name() == "Bull" && scoreAt({0.01f, 0.0f}).name() == "25", "the bull and the outer bull");
        check(scoreAt({0.0f, 0.2f}).number == 0, "off the wire: a miss");
        // 20 at the top, 6 at 3 o'clock, 3 at the bottom, 11 at 9 o'clock.
        const bool round = scoreAt({0.0f, 0.06f}).number == 20 && scoreAt({0.06f, 0.0f}).number == 6 &&
                           scoreAt({0.0f, -0.06f}).number == 3 && scoreAt({-0.06f, 0.0f}).number == 11;
        check(round, "the numbers go round as on a real board");
        DartsGame g;
        g.start(0);
        g.throwDart({20, 3});
        g.throwDart({20, 3});
        g.throwDart({20, 3}); // 180 -> 121
        check(g.remaining(0) == 121 && g.turn() == 1, "a 180 leaves 121 and it's the other player's throw", g.remaining(0));
        g.throwDart({19, 1});
        g.throwDart({19, 1});
        g.throwDart({19, 1});
        g.throwDart({20, 3});
        g.throwDart({20, 3}); // 1 left: bust, back to 121
        check(g.remaining(0) == 121 && g.turn() == 1, "leaving 1 is a bust: the visit doesn't count", g.remaining(0));
        DartsGame f;
        f.start(0);
        for (int k = 0; k < 4; ++k) { // 301 - 4x60 = 61, then player 1 throws 3 misses each time
            f.throwDart({20, 3});
            f.throwDart({0, 0});
            f.throwDart({0, 0});
            f.throwDart({0, 0});
            f.throwDart({0, 0});
            f.throwDart({0, 0});
        }
        f.throwDart({20, 2}); // 61 - 40 = 21: not out yet
        f.throwDart({1, 1});  // 20
        const std::string last = f.throwDart({10, 2});
        check(f.over() && f.winner() == 0, "checking out on a double wins: " + last);
        // Computer players: a county player (9 mm) beats a pub thrower (25 mm) over a few legs.
        int good = 0, visitsGood = 0;
        for (int leg = 0; leg < 10; ++leg) {
            DartsGame d;
            d.start(leg % 2);
            uint32_t seed = 1000u + uint32_t(leg) * 77u;
            int visits = 0;
            while (!d.over() && visits < 400) {
                DartHit target;
                const glm::vec2 aim = DartsGame::plan(d.remaining(d.turn()), d.dartInVisit(), target);
                const float scatter = d.turn() == 0 ? 0.009f : 0.025f;
                const int who = d.turn();
                d.throwDart(scoreAt(DartsGame::scatterThrow(aim, scatter, seed++)));
                if (who == 0 && d.turn() != 0)
                    ++visits;
            }
            good += d.winner() == 0;
            visitsGood += visits;
        }
        check(good >= 7, "the county player wins most legs of 301", good);
        check(visitsGood / 10 <= 9, "and takes about 5-9 visits a leg", visitsGood / 10.0);
    }
    if (g_failures) {
        std::printf("\n%d pool check(s) failed\n", g_failures);
        return 1;
    }
    std::printf("\nAll pool checks passed\n");
    return 0;
}
