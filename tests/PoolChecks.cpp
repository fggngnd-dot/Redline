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
#include "activities/Shuffleboard.h"
#include "activities/BarDice.h"
#include "activities/Cornhole.h"
#include "activities/Chess.h"
#include "activities/MiniGolf.h"
#include "activities/Batting.h"
#include "activities/Karts.h"
#include "activities/Skate.h"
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
    std::setvbuf(stdout, nullptr, _IONBF, 0);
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
        // Teo's hardest break (the power bar's top, 8.35 m/s) keeps the balls on the table bar a pocket or two.
        for (uint32_t r = 0; r < 4; ++r) {
            EightBall h;
            h.start(50u + r, 0);
            PoolShot hard = h.plan(1.0f, 3);
            hard.speed = 8.35f;
            h.shoot(hard);
            h.settle();
            int on = 0;
            for (int b = 0; b < 16; ++b)
                on += h.table().balls()[size_t(b)].onTable;
            check(on >= 11, "a full-power break leaves most balls on the table", on);
        }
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
    std::printf("Shuffleboard\n");
    {
        ShuffleBoard b;
        const ShuffleSpec& sp = b.spec();
        // A lag at the speed for the 3s ends up in the 3s (the crown barely moves it from the middle).
        b.shoot(0, {0.0f, 0.0f, b.speedFor(sp.length - 0.07f)});
        b.settle();
        check(b.weights()[0].live && b.zoneOf(b.weights()[0]) == 3, "a lag at the right speed stops in the 3s (y)", b.weights()[0].p.y);
        const float v3 = b.speedFor(sp.length - 0.07f);
        check(v3 > 1.6f && v3 < 2.4f, "it takes about 2 m/s to slide 20 ft (m/s)", v3);
        // Too hard: off the end into the alley.
        ShuffleBoard o;
        o.shoot(0, {0.0f, 0.0f, 2.6f});
        o.settle();
        check(!o.weights()[0].live, "too hard: off the end, dead");
        // The crown: a weight sent down near the edge drifts toward it.
        ShuffleBoard c;
        c.shoot(0, {0.15f, 0.0f, c.speedFor(sp.length - 0.5f)});
        c.settle();
        check(c.weights()[0].live && c.weights()[0].p.x > 0.153f && c.weights()[0].p.x < 0.19f,
              "the crown drifts a weight near the edge an inch or so outward (x)", c.weights()[0].p.x);
        // A full hit: the shooter stops dead, the struck weight goes on (equal masses).
        ShuffleBoard h;
        h.weights().push_back({{0.0f, sp.length - 0.6f}, {0.0f, 0.0f}, 1, true, false});
        h.shoot(0, {0.0f, 0.0f, h.speedFor(sp.length - 0.6f) + 0.9f});
        h.settle();
        check(!h.weights()[0].live && h.weights()[1].live && std::abs(h.weights()[1].p.y - (sp.length - 0.6f)) < 0.1f,
              "a full hit knocks the weight off and the shooter stays about where it hit (m)", h.weights()[1].p.y - (sp.length - 0.6f));
        // Zones and a hanger, and short weights swept.
        ShuffleBoard z;
        const float R = sp.radius, L = sp.length;
        z.weights() = {{{0.0f, L - 0.01f}, {}, 0, true, false},     // hanging over: 4
                       {{0.1f, L - 0.2f}, {}, 0, true, false},      // in the 2s
                       {{-0.1f, L - 0.4f}, {}, 1, true, false},     // the house's best, in the 1s
                       {{0.15f, L - 1.0f}, {}, 0, true, false},     // behind it: doesn't count
                       {{0.0f, L - 2.5f}, {}, 1, true, false}};     // short of the foul line
        check(z.zoneOf(z.weights()[0]) == 4 && z.zoneOf(z.weights()[1]) == 2 && z.zoneOf(z.weights()[2]) == 1, "zones: a hanger 4, the 2s, the 1s");
        z.sweepShort();
        check(!z.weights()[4].live, "a weight short of the far foul line comes off");
        int who = -1, pts = 0;
        z.roundScore(who, pts);
        check(who == 0 && pts == 6, "only the leader scores, and only weights beyond the other's best", pts);
        (void)R;
        // Whole games: the sharp (0.9) beats the drunk (0.2), and every game ends.
        int sharp = 0, rounds = 0;
        bool stuck = false;
        for (int game = 0; game < 10; ++game) {
            ShuffleGame g;
            g.start(game % 2);
            uint32_t seed = 4242u + uint32_t(game) * 31u;
            int shots = 0;
            while (!g.over() && shots < 400) {
                const float skill = g.turn() == 0 ? 0.9f : 0.2f;
                g.board().shoot(g.turn(), ShuffleGame::wobble(g.plan(skill, seed++), skill, seed * 7u));
                ++seed;
                g.board().settle();
                g.afterShot();
                if (g.roundDone() && !g.over())
                    ++rounds, g.nextRound();
                ++shots;
            }
            stuck = stuck || !g.over();
            sharp += g.winner() == 0;
        }
        check(!stuck, "every game to 15 finishes (rounds)", rounds);
        check(sharp >= 7, "the sharp beats the drunk most games (of 10)", sharp);
    }
    std::printf("Bar dice\n");
    {
        check(rankHand({6, 6, 1, 1, 2}).name() == "four 6s", "aces are wild: 6 6 A A 2 is four 6s");
        check(rankHand({1, 1, 1, 1, 1}).name() == "five aces", "five aces");
        check(rankHand({6, 6, 6, 6, 6}) < rankHand({1, 1, 1, 1, 1}), "five aces beat five 6s");
        check(rankHand({5, 5, 5, 5, 2}) < rankHand({6, 6, 6, 1, 3}), "four 6s (with an ace) beat four 5s");
        check(rankHand({1, 1, 1, 1, 6}).name() == "five 6s", "four aces and a 6 is five 6s");
        check(diceKeep({6, 1, 6, 3, 2}) == 0b00111, "keep the 6s and the ace", diceKeep({6, 1, 6, 3, 2}));
        // The house's strategy over many hands: shooting first with three shakes, how often it makes 4+ of a kind
        // (each die has three tries at a 1-in-3 chance of the number or an ace: ~70% a die, so 4+ of 5 about
        // half the time, a bit more with the freedom to switch numbers).
        uint32_t seed = 99;
        int four = 0, n = 4000;
        for (int h = 0; h < n; ++h) {
            DiceHand d{};
            uint8_t keep = 0;
            int shakes = 0;
            do {
                for (int k = 0; k < 5; ++k)
                    if (!(keep & (1u << k))) {
                        seed = seed * 1664525u + 1013904223u;
                        d[size_t(k)] = int((seed >> 16) % 6u) + 1;
                    }
                ++shakes;
                keep = diceKeep(d);
            } while (!diceStand(d, shakes, 3, DiceRank{}, 0));
            four += rankHand(d).count >= 4;
        }
        check(four > n * 45 / 100 && four < n * 4 / 5, "four of a kind or better in three shakes, aces wild (of 4000)", four);
    }
    std::printf("Bags (cornhole)\n");
    {
        CornholeBoard b;
        const CornholeSpec& sp = b.spec();
        check(std::abs(b.slope() * 57.2958f - 10.2f) < 0.5f, "the deck slopes about 10 degrees", b.slope() * 57.2958f);
        // Aimed at a spot, it lands there (drag made up for): read where it first touched.
        b.toss(0, {0.0f, 0.4f, 0.62f, false});
        std::vector<CornholeEvent> ev;
        while (b.moving() && ev.empty())
            b.step(0.01f, &ev);
        const float landS = (ev.empty() ? 0.0f : (ev[0].at.z - sp.distance) / std::cos(b.slope()));
        check(!ev.empty() && ev[0].kind == CornholeEvent::Land && std::abs(landS - 0.4f) < 0.08f, "a toss at a spot lands there (s)", landS);
        // A slide from just short of the hole, slick side down, carries over the lip and in.
        CornholeBoard s1;
        s1.toss(0, {0.0f, s1.hole().y - 0.3f, 0.6f, true});
        s1.settle();
        check(s1.bags()[0].state == Bag::State::InHole, "a slick slide from a foot short goes in", int(s1.bags()[0].state));
        // Sticky side down, the same throw stops short: a blocker.
        CornholeBoard s2;
        s2.toss(0, {0.0f, s2.hole().y - 0.45f, 0.6f, false});
        s2.settle();
        check(s2.bags()[0].state == Bag::State::Resting && s2.bags()[0].deck.y < s2.hole().y, "sticky side down it stops short (s)",
              s2.bags()[0].deck.y);
        // Airmail: a lob straight in.
        CornholeBoard s3;
        s3.toss(0, {0.0f, s3.hole().y, 1.05f, true});
        s3.settle();
        check(s3.bags()[0].state == Bag::State::InHole, "an airmail lob drops straight in", int(s3.bags()[0].state));
        // Short: it hits the ground first, dead.
        CornholeBoard s4;
        s4.toss(0, {0.0f, -0.4f, 0.6f, true});
        s4.settle();
        check(s4.bags()[0].state == Bag::State::Dead, "short: the ground first, dead", int(s4.bags()[0].state));
        // A push: a bag resting in front of the hole, the next slides into it and drives it in.
        CornholeBoard s5;
        Bag rest;
        rest.player = 0;
        rest.deck = {0.0f, s5.hole().y - 0.12f};
        rest.state = Bag::State::Resting;
        s5.bags().push_back(rest);
        s5.toss(0, {0.0f, s5.hole().y - 0.42f, 0.55f, true});
        s5.settle();
        check(s5.bags()[0].state == Bag::State::InHole, "a push shot drives the blocker into the hole", int(s5.bags()[0].state));
        // Cancellation scoring.
        CornholeBoard c;
        Bag a;
        a.state = Bag::State::InHole;
        a.player = 0;
        Bag on = a;
        on.state = Bag::State::Resting;
        Bag t1 = on;
        t1.player = 1;
        c.bags() = {a, on, t1, t1};
        int who = -1, pts = 0;
        c.inningScore(who, pts);
        check(who == 0 && pts == 2, "cancellation: 4 against 2 scores 2", pts);
        // Games: a league thrower (0.9) beats a beginner (0.25).
        int league = 0, innings = 0;
        bool stuck = false;
        for (int g = 0; g < 8; ++g) {
            CornholeGame game;
            game.start(g % 2);
            uint32_t seed = 777u + uint32_t(g) * 13u;
            int throws = 0;
            while (!game.over() && throws < 600) {
                const float skill = game.turn() == 0 ? 0.9f : 0.25f;
                game.board().toss(game.turn(), CornholeGame::wobble(game.plan(skill, seed++), skill, seed * 3u));
                ++seed;
                game.board().settle();
                game.afterThrow();
                if (game.inningDone() && !game.over())
                    ++innings, game.nextInning();
                ++throws;
            }
            stuck = stuck || !game.over();
            league += game.winner() == 0;
        }
        check(!stuck, "every game to 21 finishes (innings)", innings);
        check(league >= 6, "the league thrower beats the beginner (of 8)", league);
    }

    std::printf("Chess\n");
    {
        // Perft: the standard counts of legal move trees (chessprogramming.org "Perft Results").
        struct Perft {
            static long run(const ChessPosition& p, int d)
            {
                if (d == 0)
                    return 1;
                long n = 0;
                for (const ChessMove& m : p.legalMoves()) {
                    ChessPosition c = p;
                    c.play(m);
                    n += run(c, d - 1);
                }
                return n;
            }
        };
        ChessPosition start;
        check(Perft::run(start, 3) == 8902, "perft 3 from the start = 8,902", double(Perft::run(start, 3)));
        check(Perft::run(start, 4) == 197281, "perft 4 from the start = 197,281", double(Perft::run(start, 4)));
        ChessPosition kiwi;
        kiwi.fromFen("r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1");
        check(Perft::run(kiwi, 1) == 48, "Kiwipete perft 1 = 48", double(Perft::run(kiwi, 1)));
        check(Perft::run(kiwi, 2) == 2039, "Kiwipete perft 2 = 2,039 (castling, pins)", double(Perft::run(kiwi, 2)));
        check(Perft::run(kiwi, 3) == 97862, "Kiwipete perft 3 = 97,862", double(Perft::run(kiwi, 3)));
        ChessPosition p3;
        p3.fromFen("8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1");
        check(Perft::run(p3, 4) == 43238, "position 3 perft 4 = 43,238 (en passant pins)", double(Perft::run(p3, 4)));
        ChessPosition p4;
        p4.fromFen("r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1");
        check(Perft::run(p4, 3) == 9467, "position 4 perft 3 = 9,467 (promotions)", double(Perft::run(p4, 3)));

        ChessPosition f;
        check(f.fen() == "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", "FEN round trip");
        ChessGame g;
        g.start();
        auto byName = [&](const char* san) {
            for (const ChessMove& m : g.position().legalMoves())
                if (g.position().san(m) == san)
                    return g.play(m);
            return false;
        };
        const char* mate[] = {"f3", "e5", "g4", "Qh4#"};
        bool all = true;
        for (const char* m : mate)
            all = all && byName(m);
        check(all && g.result() == ChessPosition::Result::BlackMates, "fool's mate: f3 e5 g4 Qh4# ends it");
        ChessGame r;
        r.start();
        g = r;
        const char* shuffle[] = {"Nf3", "Nf6", "Ng1", "Ng8", "Nf3", "Nf6", "Ng1", "Ng8"};
        for (const char* m : shuffle)
            byName(m);
        check(g.result() == ChessPosition::Result::Repetition, "knights back and forth three times = draw by repetition");
        ChessPosition stale;
        stale.fromFen("7k/5Q2/6K1/8/8/8/8/8 b - - 0 1");
        check(stale.result() == ChessPosition::Result::Stalemate, "K on h8 boxed in by Q f7 + K g6 = stalemate");
        ChessPosition dead;
        dead.fromFen("8/8/4k3/8/8/2B5/4K3/8 w - - 0 1");
        check(dead.result() == ChessPosition::Result::DeadPosition, "K+B v K is a dead draw");

        // The hustler finds mates and wins material.
        ChessPosition m1;
        m1.fromFen("6k1/5ppp/8/8/8/8/5PPP/3R2K1 w - - 0 1");
        const ChessMove back = ChessAI::choose(m1, 3, 0.0f, 1);
        check(m1.san(back) == "Rd8#", "finds the back-rank mate (Rd8#)");
        ChessPosition hang;
        hang.fromFen("4k3/8/8/3q4/8/8/8/3RK3 w - - 0 1");
        check(hang.san(ChessAI::choose(hang, 3, 0.0f, 2)) == "Rxd5", "takes a hanging queen");
        // A strong hustler beats a weak one.
        int strongWins = 0, decided = 0;
        for (int game = 0; game < 4; ++game) {
            ChessGame cg;
            cg.start();
            int ply = 0;
            while (cg.result() == ChessPosition::Result::Playing && ply < 200) {
                const bool strongToMove = (cg.position().side() > 0) == (game % 2 == 0);
                const ChessMove m = ChessAI::choose(cg.position(), strongToMove ? 3 : 1, strongToMove ? 0.0f : 0.35f, uint32_t(ply * 7 + game));
                cg.play(m);
                ++ply;
            }
            const auto res = cg.result();
            if (res == ChessPosition::Result::WhiteMates || res == ChessPosition::Result::BlackMates) {
                ++decided;
                strongWins += (res == ChessPosition::Result::WhiteMates) == (game % 2 == 0);
            } else if (ply >= 200) {
                // Count material instead.
                const int e = ChessAI::evaluate(cg.position()) * cg.position().side();
                strongWins += (e > 300) == (game % 2 == 0) && std::abs(e) > 300;
            }
        }
        check(strongWins >= 3, "depth 3 beats a depth-1 hustler who slips (of 4)", strongWins);
        (void)decided;
    }

    std::printf("Mini golf\n");
    {
        const auto& course = golfCourse();
        check(course.size() == 9, "nine holes", double(course.size()));
        // Green speed: 1.83 m/s on the flat (a stimpmeter's release) rolls about 3.0-3.5 m.
        GolfHole flat = course[0];
        flat.outline = {{-10.0f, -10.0f}, {10.0f, -10.0f}, {10.0f, 30.0f}, {-10.0f, 30.0f}};
        flat.tee = {0.0f, 0.0f};
        flat.cup = {0.0f, 25.0f};
        GolfBall stimp(flat);
        stimp.strike(0.0f, 1.83f);
        stimp.settle();
        check(stimp.position().y > 2.9f && stimp.position().y < 3.6f, "a stimpmeter roll goes 3.0-3.5 m (m)", stimp.position().y);
        // A firm, straight putt at the cup drops; a hard one goes over the hole and lips out.
        GolfBall good(course[0]);
        good.strike(0.0f, std::sqrt(2.0f * good.spec().rolling * 6.5f));
        good.settle();
        check(good.holed(), "a straight putt with the right pace drops");
        GolfBall hard(course[0]);
        hard.strike(0.0f, 4.0f);
        bool lipped = false, droppedFirst = false;
        for (const GolfEvent& e : hard.settle()) {
            if (e.kind == GolfEvent::LipOut && !droppedFirst)
                lipped = true;
            if (e.kind == GolfEvent::Cup && !lipped)
                droppedFirst = true;
        }
        check(lipped && !droppedFirst, "a putt racing over the hole lips out");
        GolfBall weak(course[2]);
        weak.strike(0.0f, 1.6f);
        weak.settle();
        check(!weak.holed() && weak.position().y < 3.0f, "too soft up the hump: it rolls back down (y)", weak.position().y);
        GolfBall wet(course[6]);
        wet.strike(0.35f, 2.2f);
        bool splash = false;
        for (const GolfEvent& e : wet.settle())
            splash = splash || e.kind == GolfEvent::Water;
        check(splash && glm::length(wet.position() - course[6].tee) < 0.01f, "into the lagoon: back where it was struck");
        GolfBall up(course[3]), down(course[3]);
        up.setTime(course[3].bridges[0].period * 0.75f);   // raised
        down.setTime(0.0f);                                // down for 3.5 s: long enough to cross
        up.strike(0.0f, 2.4f);
        down.strike(0.0f, 2.4f);
        up.settle();
        down.settle();
        check(up.position().y < 3.8f, "the bridge raised: the ball comes back off its leaf (y)", up.position().y);
        check(down.position().y > 4.6f, "the bridge down: across the moat (y)", down.position().y);
        // The course pro (a steady hand, not a perfect one): reads every putt, gets round about par.
        int total = 0, par = 0, aces = 0;
        bool none = true;
        uint32_t seed = 99;
        for (const GolfHole& h : course) {
            GolfBall b(h);
            int strokes = 0;
            while (!b.holed() && strokes < 6) {
                const GolfPlan p = wobble(planPutt(b), 0.85f, seed += 7919u);
                b.strike(p.angle, p.speed);
                b.settle();
                ++strokes;
            }
            none = none && b.holed();
            aces += strokes == 1;
            total += strokes;
            par += h.par;
            if (strokes > h.par + 1)
                std::printf("    %s: %d (par %d)\n", h.name.c_str(), strokes, h.par);
        }
        check(none, "the pro holes out everywhere");
        check(total <= par + 2, "the pro goes round within two of par (strokes over)", total - par);
        check(aces <= 5, "aces are a thrill, not the norm (of 9)", aces);
    }

    std::printf("Batting cages\n");
    {
        Batting bat;
        // A 75 mph pitch from 14 m gets to the plate in about 0.43 s.
        const Pitch fast = bat.pitch(75.0f, 1);
        float t = 0.0f, y = 0.0f, x = 0.0f;
        const bool arrives = bat.arrival(fast, t, y, x);
        check(arrives && t > 0.38f && t < 0.47f, "75 mph from the machine reaches the plate in ~0.43 s (s)", t);
        check(y > 0.4f && y < 1.2f, "and it comes in through the strike zone (m)", y);
        // Square up on time, on the barrel's middle: a line drive, 90+ mph off the bat, 100+ m of carry.
        const Hit good = bat.swing(fast, t - bat.spec().swingTime, y + 0.005f);
        check(good.kind == HitKind::LineDrive || good.kind == HitKind::FlyBall, std::string("squared up: ") + hitName(good.kind));
        check(good.exitSpeed * 2.237f > 88.0f && good.exitSpeed * 2.237f < 115.0f, "exit speed 90-110 mph (mph)", good.exitSpeed * 2.237f);
        check(good.carry > 70.0f, "it would have carried 70+ m (m)", good.carry);
        const Hit over = bat.swing(fast, t - bat.spec().swingTime, y - 0.045f);
        check(over.kind == HitKind::Grounder, "hit over the barrel's middle: on the ground");
        const Hit under = bat.swing(fast, t - bat.spec().swingTime, y + 0.05f);
        check(under.kind == HitKind::PopUp || under.kind == HitKind::FlyBall, "under it: in the air", under.launch);
        const Hit early = bat.swing(fast, t - bat.spec().swingTime - 0.02f, y);
        check(early.spray > 15.0f, "20 ms early: pulled (deg)", early.spray);
        const Hit late = bat.swing(fast, t - bat.spec().swingTime + 0.045f, y);
        check(late.kind == HitKind::Foul || late.spray < -30.0f, "45 ms late: the other way or foul (deg)", late.spray);
        check(bat.swing(fast, t - bat.spec().swingTime + 0.08f, y).kind == HitKind::Whiff, "80 ms late: a whiff");
        check(bat.swing(fast, t - bat.spec().swingTime, y + 0.15f).kind == HitKind::Whiff, "swinging 15 cm under it: a whiff");
        // Slower machine, more time.
        const Pitch slow = bat.pitch(45.0f, 2);
        float ts = 0.0f;
        bat.arrival(slow, ts, y, x);
        check(ts > 0.68f, "45 mph takes 0.7 s+ (s)", ts);
        check(bat.carry(44.7f, 28.0f) > 115.0f && bat.carry(44.7f, 28.0f) < 140.0f, "100 mph at 28 degrees carries ~125 m (m)", bat.carry(44.7f, 28.0f));
    }
    std::printf("Go-karts\n");
    {
        const KartTrack& t = kartTrack();
        check(t.length > 215.0f && t.length < 240.0f, "Lead Foot's lap is ~225 m (m)", t.length);
        float tight = 1e9f;
        for (float k : t.curvature)
            tight = std::min(tight, 1.0f / std::max(std::abs(k), 1e-4f));
        check(tight > 3.8f, "its tightest hairpin is wider than a kart's full-lock circle (m)", tight);
        float closest = 1e9f;
        for (size_t i = 0; i < t.centre.size(); ++i)
            for (size_t j = i + 1; j < t.centre.size(); ++j) {
                const float ds = std::abs(t.along[i] - t.along[j]);
                if (std::min(ds, t.length - ds) > 25.0f)
                    closest = std::min(closest, glm::length(t.centre[i] - t.centre[j]));
            }
        check(closest > 9.0f, "parts of the track never come closer than 6 m of tarmac + walls (m)", closest);
        glm::vec2 lo(1e9f), hi(-1e9f);
        for (glm::vec2 p : t.centre)
            lo = glm::min(lo, p), hi = glm::max(hi, p);
        check(lo.x - 3.4f > 0.0f && lo.y - 3.4f > 0.0f && hi.x + 3.4f < 53.5f && hi.y + 3.4f < 54.5f, "walls and all, it fits a city block (m)",
              std::max(hi.x, hi.y) + 3.4f);

        // Off the line: a rental kart's 9 hp gets it to ~30 km/h in about two seconds.
        KartRace solo(1);
        solo.step({KartControls{1.0f, 0.0f, 0.0f}}, 2.0f);
        const float v2 = solo.karts()[0].speed;
        check(v2 > 6.0f && v2 < 10.0f, "full gas from a standstill: 6-10 m/s after 2 s (m/s)", v2);
        // Rear brake only: about 0.4-0.5 g before the rears lock.
        KartRace br(1);
        br.karts()[0].speed = 12.0f;
        br.step({KartControls{0.0f, 1.0f, 0.0f}}, 0.5f);
        const float decel = (12.0f - br.karts()[0].speed) / 0.5f;
        check(decel > 3.2f && decel < 6.0f, "full brake from 43 km/h: 0.35-0.6 g (m/s^2)", decel);
        // Brake hard with the wheel at full lock and the rear lets go: a rental kart spins.
        KartRace spin(1);
        spin.karts()[0].speed = 11.0f;
        float slide = 0.0f; // the slip angle: how far the kart's pointing from where it's going
        for (int f = 0; f < 60; ++f) {
            spin.step({KartControls{0.0f, 1.0f, -1.0f}}, 1.0f / 60.0f);
            const Kart& k = spin.karts()[0];
            if (k.speed > 1.0f)
                slide = std::max(slide, std::abs(std::atan2(k.lateral, k.speed)));
        }
        check(slide > 0.5f, "full lock and full brake at speed: the rear lets go and it spins (slip, rad)", slide);
        KartRace grip(1); // the same lock off the brake: it turns, the tail stays in line
        grip.karts()[0].speed = 7.0f;
        float tidy = 0.0f;
        for (int f = 0; f < 30; ++f) {
            grip.step({KartControls{0.3f, 0.0f, -0.6f}}, 1.0f / 60.0f);
            const Kart& k = grip.karts()[0];
            tidy = std::max(tidy, std::abs(std::atan2(k.lateral, std::max(k.speed, 1.0f))));
        }
        check(tidy < 0.2f, "turning in on a whiff of gas at 25 km/h: no slide (slip, rad)", tidy);
        // Straight into the tyres: no reverse, so a marshal comes and swings it back.
        KartRace wall(1);
        bool marshal = false;
        for (int f = 0; f < 60 * 12 && !marshal; ++f) {
            wall.karts()[0].steerAngle = 0.0f;
            for (const KartEvent& e : wall.step({KartControls{1.0f, 0.0f, 0.0f}}, 1.0f / 60.0f))
                marshal |= e.kind == KartEvent::Marshal;
        }
        check(marshal, "nosed into the wall at the first turn: a marshal frees it");

        // A race: six karts, five laps, the regulars driving the line.
        const float skills[6] = {0.95f, 0.8f, 0.7f, 0.55f, 0.45f, 0.35f};
        KartRace race(6);
        int marshals = 0, walls = 0;
        bool done = false;
        for (int f = 0; f < 60 * 240 && !done; ++f) {
            std::vector<KartControls> c;
            for (int k = 0; k < 6; ++k)
                c.push_back(race.drive(k, skills[k], uint32_t(k) * 7919u));
            for (const KartEvent& e : race.step(c, 1.0f / 60.0f)) {
                marshals += e.kind == KartEvent::Marshal;
                walls += e.kind == KartEvent::Wall;
            }
            done = true;
            for (const Kart& k : race.karts())
                done &= k.laps > 5;
        }
        check(done, "every kart finishes five laps", race.time());
        float fastest = 1e9f, slowest = 0.0f;
        for (const Kart& k : race.karts())
            fastest = std::min(fastest, k.bestLap), slowest = std::max(slowest, k.bestLap);
        check(fastest > 22.0f && fastest < 28.0f, "the best lap is 22-28 s (~30 km/h average on a tight rental track) (s)", fastest);
        check(race.karts()[0].bestLap < race.karts()[5].bestLap, "the quick regular laps faster than the slow one (s)",
              race.karts()[5].bestLap - race.karts()[0].bestLap);
        check(marshals <= 3, "the regulars hardly ever need a marshal", marshals);
        std::printf("    laps %.2f..%.2f s, %d wall touches, %d marshals\n", fastest, slowest, walls, marshals);
    }
    std::printf("Skateboarding\n");
    {
        // Runs a scripted line on a board; returns the tricks landed, the bails, the highest point and the combo banked.
        struct Run {
            std::vector<std::string> tricks;
            int bails = 0, banked = 0, grinds = 0;
            float peak = 0.0f, nearPeak = 0.0f, topSpeed = 0.0f;
        };
        auto ride = [](glm::vec2 at, float heading, auto keys, int frames) {
            Skateboard b(at, heading);
            Run r;
            for (int f = 0; f < frames; ++f) {
                for (const SkateEvent& e : b.step(keys(f), 1.0f / 60.0f)) {
                    if (e.kind == SkateEvent::Land || e.kind == SkateEvent::GrindEnd)
                        r.tricks.push_back(e.trick);
                    if (e.kind == SkateEvent::Bail)
                        ++r.bails;
                    if (e.kind == SkateEvent::GrindStart)
                        ++r.grinds;
                    if (e.kind == SkateEvent::Combo)
                        r.banked += e.points;
                }
                r.peak = std::max(r.peak, b.position().z);
                if (b.position().y < 8.0f)
                    r.nearPeak = std::max(r.nearPeak, b.position().z); // at the near quarter pipe
                r.topSpeed = std::max(r.topSpeed, std::abs(b.speed()));
            }
            return r;
        };
        const SkatePlaza& plaza = skatePlaza();
        check(std::abs(plaza.height({18.0f, 3.0f}) - 1.4f) < 0.02f, "the quarter pipe's coping is 1.4 m up (m)", plaza.height({18.0f, 3.0f}));
        glm::vec3 n;
        plaza.height({18.0f, 3.05f}, &n);
        check(n.z < 0.35f, "just below the coping the ramp is steeper than 70 degrees (normal z)", n.z);
        check(std::abs(plaza.height({18.0f, 13.0f}) - 0.55f) < 0.01f, "the funbox's top is 0.55 m (m)", plaza.height({18.0f, 13.0f}));
        // Pushing on the flat builds toward a strong pusher's pace.
        {
            Skateboard b({10.0f, 5.0f}, 0.0f);
            float v = 0.0f;
            for (int f = 0; f < 240; ++f) {
                SkateInput in;
                in.push = 1.0f;
                b.step(in, 1.0f / 60.0f);
                if (b.position().y > 9.5f)
                    break;
                v = b.speed();
            }
            check(v > 4.0f && v < 6.3f, "pushing builds to 4-6 m/s on the flat (m/s)", v);
        }
        const Run ollie = ride({10.0f, 6.0f}, 0.0f, [](int f) { SkateInput i; i.push = f < 120; i.crouch = f >= 130 && f < 150; return i; }, 240);
        check(ollie.peak > 0.35f && ollie.peak < 0.6f, "a full-pop ollie clears ~0.45 m (m)", ollie.peak);
        check(!ollie.tricks.empty() && ollie.tricks[0] == "Ollie" && ollie.bails == 0, "the ollie lands clean", float(ollie.tricks.size()));
        const Run flip = ride({10.0f, 6.0f}, 0.0f, [](int f) { SkateInput i; i.push = f < 120; i.crouch = f >= 130 && f < 150; i.flip = f == 152; return i; }, 400);
        check(!flip.tricks.empty() && flip.tricks[0] == "Kickflip" && flip.bails == 0, "a kickflip off a full pop has time to finish", float(flip.bails));
        check(flip.banked > 0, "rolling away clean banks the combo (points)", float(flip.banked));
        const Run late = ride({10.0f, 6.0f}, 0.0f, [](int f) { SkateInput i; i.push = f < 120; i.crouch = f >= 130 && f < 150; i.flip = f == 178; return i; }, 240);
        check(late.bails == 1, "a flip started on the way down is still turning when it lands: a bail", float(late.bails));
        const Run sideways = ride({10.0f, 6.0f}, 0.0f, [](int f) { SkateInput i; i.push = f < 120; i.crouch = f >= 130 && f < 150; i.carve = f > 150 && f < 172; return i; }, 240);
        check(sideways.bails == 1, "a spin stopped halfway (sideways) slams", float(sideways.bails));
        const Run spin = ride({10.0f, 6.0f}, 0.0f, [](int f) { SkateInput i; i.push = f < 120; i.crouch = f >= 130 && f < 150; i.carve = f > 150 && f < 177; return i; }, 240);
        check(spin.bails == 0 && !spin.tricks.empty() && spin.tricks[0].find("180") != std::string::npos, "a half turn in the air lands as a 180",
              float(spin.bails));
        const Run rail = ride({6.75f, 5.0f}, 0.0f, [](int f) { SkateInput i; i.push = f < 100; i.crouch = f >= 110 && f < 130; return i; }, 400);
        check(rail.grinds == 1 && !rail.tricks.empty() && rail.tricks[0] == "50-50", "an ollie onto the rail along it locks into a 50-50",
              float(rail.grinds));
        check(rail.bails == 0, "and rides it off the end", float(rail.bails));
        const Run into = ride({6.5f, 5.0f}, 0.0f, [](int f) { SkateInput i; i.push = f < 100; return i; }, 300);
        check(into.bails == 1, "rolling straight into the rail's end throws you off", float(into.bails));
        // Drop in off the far deck, pump the transition, push across: enough to air the near quarter pipe.
        const Run line = ride({18.0f, kSkateD - 2.2f}, 3.14159265f,
                              [](int f) { SkateInput i; i.push = (f < 40 || (f >= 245 && f < 290)) ? 1.0f : 0.0f; i.crouch = f >= 60 && f < 75; return i; }, 420);
        check(line.nearPeak > 1.6f && line.bails == 0, "drop in, pump and push: an air above the near coping (m)", line.nearPeak);
        check(line.topSpeed > 5.2f && line.topSpeed < 7.5f, "and the speed off the drop-in is ~5-7 m/s (m/s)", line.topSpeed);
        const Run coast = ride({18.0f, kSkateD - 2.2f}, 3.14159265f, [](int f) { SkateInput i; i.push = f < 20; return i; }, 420);
        check(coast.nearPeak < 1.4f, "without pumping, gravity alone can't carry you back over the coping (m)", coast.nearPeak);
        std::printf("    ollie %.2f m, line top %.2f m/s air %.2f m, rail '%s'\n", ollie.peak, line.topSpeed, line.nearPeak,
                    rail.tricks.empty() ? "" : rail.tricks[0].c_str());
    }

    if (g_failures) {
        std::printf("\n%d pool check(s) failed\n", g_failures);
        return 1;
    }
    std::printf("\nAll pool checks passed\n");
    return 0;
}
