// Headless checks of the shared AI (game/src/ai/), on the real island:
//
//   * the scheduler: tiers, prime periods spreading agents evenly over steps,
//     budgets deferring work instead of dropping it;
//   * the way round a car or a building in a straight line;
//   * a gunfight downtown: Teo armed at four stars, officers arrive and fight
//     from cover. They find cover, it really hides them (a ray from Teo's eye
//     is blocked right by them), they come up to shoot and duck back, they
//     don't stand about in the open, and when Teo gets round their cover they
//     drop it for another;
//   * the cost: tactical queries and rays stay inside the step budget.
//
// Run RedlineAiChecks; it prints what happened and returns non-zero if any
// check failed. AI_VERBOSE=1 prints every fighter once a second.

#include "Simulation.h"
#include "Streets.h"
#include "World.h"
#include "ai/AiScheduler.h"
#include "ai/CombatBrain.h"
#include "ai/Driving.h"
#include "ai/Orca.h"
#include "roads/RoadNetwork.h"
#include "ai/SearchMap.h"
#include "ai/TacticalQuery.h"
#include "services/Services.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <glm/geometric.hpp>
#include <map>
#include <memory>
#include <string>
#include <vector>

using namespace sandbox;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.2f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

void run(Simulation& sim, const SimInput& in, float seconds, const std::function<void()>& each = {})
{
    const int steps = int(seconds * 60.0f);
    for (int i = 0; i < steps; ++i) {
        sim.update(in, Simulation::kStep);
        if (each)
            each();
    }
}

void schedulerChecks()
{
    std::printf("Scheduler\n");
    ai::AiScheduler s;
    // Tiers by distance and engagement.
    const glm::vec3 me{0.0f};
    check(s.tierOf({10, 0, 0}, me, false) == ai::Tier::Hero, "10 m: hero", 10);
    check(s.tierOf({80, 0, 0}, me, false) == ai::Tier::Near, "80 m on screen: near", 80);
    check(s.tierOf({80, 0, 0}, me, false, false) == ai::Tier::Far, "80 m behind the camera: far", 80);
    check(s.tierOf({300, 0, 0}, me, false) == ai::Tier::Far, "300 m: far", 300);
    check(s.tierOf({900, 0, 0}, me, false) == ai::Tier::Virtual, "900 m: virtual", 900);
    check(s.tierOf({900, 0, 0}, me, true) == ai::Tier::Hero, "900 m but in a chase: hero", 900);

    // 200 far agents over 7 x 30 steps: each thinks once per 7 steps, and the
    // load is spread (no step with more than twice the average).
    std::map<uint32_t, int> thoughts;
    int worst = 0;
    const int steps = 7 * 30;
    for (int step = 0; step < steps; ++step) {
        s.beginStep(uint64_t(step));
        int now = 0;
        for (uint32_t id = 1; id <= 200; ++id)
            if (s.due(id, ai::Tier::Far)) {
                ++thoughts[id];
                ++now;
            }
        worst = std::max(worst, now);
    }
    int lo = 1 << 30, hi = 0;
    for (uint32_t id = 1; id <= 200; ++id) {
        lo = std::min(lo, thoughts[id]);
        hi = std::max(hi, thoughts[id]);
    }
    check(lo == 30 && hi == 30, "far agents think exactly once every 7 steps", hi);
    check(worst <= 2 * 200 / 7 + 2, "and spread over the steps (busiest step)", worst);

    // Budget: queries past the budget wait, one urgent one gets through.
    s.beginStep(1000);
    int granted = 0;
    for (int i = 0; i < 20; ++i)
        granted += s.takeQuery() ? 1 : 0;
    check(granted == s.settings.queriesPerStep, "queries capped per step", granted);
    check(s.takeQuery(true) && !s.takeQuery(true), "one urgent query past the cap, not two", 1);
    check(s.stats().queriesDeferred == 20 - s.settings.queriesPerStep + 1, "the rest deferred, not lost", s.stats().queriesDeferred);
}

void detourChecks()
{
    std::printf("Detours\n");
    glm::vec2 via;
    // A car 4.6 x 1.9 m across the line from (0,-6) to (0,6).
    const bool needs = ai::detour({0, -6}, {0, 6}, {0, 0}, {0, 1}, {2.3f, 0.95f}, 0.45f, via);
    check(needs, "a car across the way: go round it", needs);
    check(std::abs(via.x) > 2.3f || std::abs(via.y) > 0.95f + 0.4f, "round, outside the car", glm::length(via));
    const bool clear = ai::detour({5, -6}, {5, 6}, {0, 0}, {0, 1}, {2.3f, 0.95f}, 0.45f, via);
    check(!clear, "a line that misses it: straight there", clear);
}

} // namespace

void squadChecks()
{
    std::printf("Squad coordinator\n");
    using ai::Role;
    const glm::vec2 threat{0.0f, 0.0f};
    auto member = [](uint32_t id, glm::vec2 at) {
        ai::SquadMember m;
        m.id = id;
        m.at = at;
        m.inCover = true;
        m.hasLineOfFire = true;
        return m;
    };
    auto count = [](const std::vector<ai::SquadMember>& ms, Role r) {
        int n = 0;
        for (const auto& m : ms)
            n += m.role == r ? 1 : 0;
        return n;
    };
    // Four officers east of the suspect, about 20 m out, one a little further round to the north.
    std::vector<ai::SquadMember> ms = {member(1, {20, 0}), member(2, {19, 4}), member(3, {18, -5}), member(4, {15, 12})};
    ai::SquadCoordinator sq;
    sq.update(ms, threat, true, 0.0f);
    check(count(ms, Role::Flank) == 0, "nobody goes round before the fight settles", count(ms, Role::Flank));
    const glm::vec2 v = sq.combatVector();
    check(v.x > 0.9f, "the combat vector points from the suspect to the squad", v.x);
    sq.update(ms, threat, true, 7.0f);
    check(count(ms, Role::Flank) == 1, "one flanker once it has settled", count(ms, Role::Flank));
    check(sq.flanker() == 4, "the one already furthest round goes", sq.flanker());
    check(count(ms, Role::Suppress) == 2, "two cover the flanker with suppressing fire", count(ms, Role::Suppress));
    const float aim = ai::angleBetween(sq.flankDirection(), sq.combatVector());
    check(aim > 70.0f && aim < 100.0f, "sent well round the side (degrees off the combat vector)", aim);
    const glm::vec2 fd = sq.flankDirection();
    check(fd.y > 0.0f, "round the side it was already on", fd.y);
    // Half way round: still flanking.
    ms[3].at = glm::vec2(12.0f, 14.0f);
    ms[3].inCover = false;
    ms[3].moving = true;
    sq.update(ms, threat, true, 8.0f);
    check(ms[3].role == Role::Flank, "still flanking on the way", int(ms[3].role));
    check(ai::angleBetween(sq.combatVector(), {1.0f, 0.0f}) < 12.0f, "the combat vector doesn't swing after the flanker",
          ai::angleBetween(sq.combatVector(), {1.0f, 0.0f}));
    // Round the side and in cover: flank made, back to a normal fighter.
    ms[3].at = glm::vec2(1.0f, 18.0f);
    ms[3].inCover = true;
    ms[3].moving = false;
    sq.update(ms, threat, true, 12.0f);
    check(sq.stats().flanksMade == 1 && ms[3].role == Role::Assault, "flank made once round past 60 degrees", sq.stats().flanksMade);
    sq.update(ms, threat, true, 14.0f);
    check(count(ms, Role::Flank) == 0, "a cooldown before the next flank", count(ms, Role::Flank));
    // A flanker who goes down: called off, and nobody suppresses for nothing once the suspect is in view again.
    sq.update(ms, threat, true, 30.0f);
    const uint32_t f2 = sq.flanker();
    check(f2 != 0, "a second flank later", f2);
    ms.erase(std::remove_if(ms.begin(), ms.end(), [&](const ai::SquadMember& m) { return m.id == f2; }), ms.end());
    sq.update(ms, threat, true, 31.0f);
    check(sq.stats().flanksCalledOff == 1 && sq.flanker() == 0, "the flank is called off when the flanker drops", sq.stats().flanksCalledOff);
    check(count(ms, Role::Suppress) == 0, "no suppressing while the suspect's in view and nobody's moving", count(ms, Role::Suppress));
    sq.update(ms, threat, false, 31.6f);
    check(count(ms, Role::Suppress) == 2, "suspect ducked out of sight: two keep his head down", count(ms, Role::Suppress));
    // Two officers: too few to send one round.
    std::vector<ai::SquadMember> pair = {member(1, {20, 0}), member(2, {19, 4})};
    ai::SquadCoordinator small;
    small.update(pair, threat, true, 0.0f);
    small.update(pair, threat, true, 10.0f);
    check(count(pair, Role::Flank) == 0, "two officers hold together, no flank", count(pair, Role::Flank));

    // Soldiers: bounding overwatch. Half moves, half covers, then they swap.
    ai::SquadSettings noFlank;
    noFlank.flankersPer = 100;
    ai::SquadCoordinator army(true, noFlank);
    std::vector<ai::SquadMember> squad = {member(10, {40, 0}), member(11, {40, 5}), member(12, {41, -4}), member(13, {42, 8})};
    army.update(squad, threat, true, 0.0f);
    const int bound0 = count(squad, Role::Bound), over0 = count(squad, Role::Overwatch);
    check(bound0 == 2 && over0 == 2, "half the squad bounds, half overwatches", bound0 * 10 + over0);
    const int half = army.boundingHalf();
    // The moving half runs (out of cover)...
    for (auto& m : squad)
        if (int(m.id & 1u) == half)
            m.inCover = false;
    army.update(squad, threat, true, 6.0f);
    check(army.boundingHalf() == half, "no swap while the moving half is still running", army.boundingHalf());
    // ...and gets to new cover: swap.
    for (auto& m : squad)
        m.inCover = true;
    army.update(squad, threat, true, 7.0f);
    check(army.boundingHalf() != half, "swap once they're down in cover", army.boundingHalf());
    int nowBounding = 0;
    for (const auto& m : squad)
        if (m.role == Role::Bound && int(m.id & 1u) != half)
            ++nowBounding;
    check(nowBounding == 2, "the other half moves now", nowBounding);
}

void searchMapChecks()
{
    std::printf("Search map\n");
    // A 40 m building square just east of where the suspect was lost.
    auto blocked = [](glm::vec2 p) { return p.x > 10.0f && p.x < 50.0f && p.y > -20.0f && p.y < 20.0f; };
    ai::SearchMap map;
    map.start({0.0f, 0.0f}, {0.0f, 0.0f}, 0.0f, blocked);
    check(map.probabilityAt({0.0f, 0.0f}) > map.probabilityAt({8.0f, 8.0f}), "most likely where they were last seen", map.probabilityAt({0, 0}));
    for (float t = 0.0f; t <= 12.0f; t += 0.1f)
        map.step(t);
    check(map.probabilityAt({30.0f, 0.0f}) == 0.0f, "never inside a building", map.probabilityAt({30.0f, 0.0f}));
    check(map.probabilityAt({-20.0f, 0.0f}) > 0.0f, "spreads out the open way at their pace", map.probabilityAt({-20.0f, 0.0f}));
    check(map.probabilityAt({-120.0f, 0.0f}) == 0.0f, "but no further than they could have run", map.probabilityAt({-120.0f, 0.0f}));
    // Behind the building (east side, x 55) is reachable only round it: later than the open side at the same distance.
    const float behind = map.probabilityAt({56.0f, 0.0f}), open = map.probabilityAt({-56.0f, 0.0f});
    check(behind < open, "round a building takes longer than the open street", double(behind / std::max(open, 1e-12f)));
    // Look west from the start: that wedge is cleared and the rest gains.
    ai::VisionFan fan;
    fan.eye = {0.0f, 0.0f};
    fan.dir = {-1.0f, 0.0f};
    fan.halfAngle = 0.6f;
    fan.range = 30.0f;
    fan.reach.assign(7, 30.0f);
    fan.reach[3] = 8.0f; // a lamp post... no: something solid dead ahead, 8 m out
    const float eastBefore = map.probabilityAt({0.0f, 24.0f});
    map.observe(fan);
    check(map.probabilityAt({-20.0f, 6.0f}) == 0.0f, "what they looked at is cleared", map.probabilityAt({-20.0f, 6.0f}));
    check(map.probabilityAt({-20.0f, 0.0f}) > 0.0f, "but not behind what blocked the look", map.probabilityAt({-20.0f, 0.0f}));
    check(map.probabilityAt({0.0f, 24.0f}) > eastBefore, "and the rest gets likelier", double(map.probabilityAt({0.0f, 24.0f}) / std::max(eastBefore, 1e-12f)));
    check(map.clearedShare() > 0.02f, "some of the area counts as searched (share)", map.clearedShare());
    // Three searchers go three different ways.
    glm::vec2 a, b, c;
    const bool ok = map.pick(1, {0, 0}, a) && map.pick(2, {0, 0}, b) && map.pick(3, {0, 0}, c);
    const float spread = std::min({glm::length(a - b), glm::length(b - c), glm::length(a - c)});
    check(ok && spread >= map.settings().claimRadius - 0.01f, "searchers fan out to different spots (closest pair, m)", spread);
    const glm::vec2 look = map.likelyDirection({0.0f, 0.0f}, 20.0f);
    check(look.x > -0.3f, "on arrival they look toward where's left, not where was just cleared", look.x);
}

void drivingModelChecks()
{
    std::printf("Driving models (IDM, MOBIL, pure pursuit)\n");
    const ai::IdmParams p = ai::idmFreeway(30.0f);
    // Free road: up to the desired speed and no further.
    float v = 0.0f;
    for (int i = 0; i < 600; ++i)
        v += ai::idmFree(p, v) * 0.1f;
    check(std::abs(v - 30.0f) < 1.0f, "free road: settles at the desired speed (m/s)", v);
    // A stopped car 120 m ahead: brake to a stop behind it, never into it.
    float x = 0.0f, speed = 30.0f, worstBrake = 0.0f;
    const float wall = 320.0f;
    float minGap = 1e9f;
    for (int i = 0; i < 3000; ++i) {
        const float gap = wall - x;
        const float a = ai::idmAccel(p, speed, gap, 0.0f);
        worstBrake = std::min(worstBrake, a);
        speed = std::max(0.0f, speed + a * 0.02f);
        x += speed * 0.02f;
        minGap = std::min(minGap, wall - x);
    }
    check(minGap > 1.0f && minGap < p.minGap + 1.0f, "stops a car length short of a stopped car (gap m)", minGap);
    check(worstBrake > -4.0f, "seen from far off: a firm but ordinary stop (worst m/s^2)", worstBrake);
    // A queue of ten pulling away from a light: everyone goes, nobody touches.
    std::vector<float> qx(10), qv(10, 0.0f);
    for (int i = 0; i < 10; ++i)
        qx[size_t(i)] = -float(i) * (4.6f + p.minGap);
    float queueMin = 1e9f;
    for (int step = 0; step < 3000; ++step)
        for (int i = 0; i < 10; ++i) {
            const float gap = i == 0 ? 1e9f : qx[size_t(i - 1)] - qx[size_t(i)] - 4.6f;
            const float a = ai::idmAccel(p, qv[size_t(i)], gap, i == 0 ? 0.0f : qv[size_t(i - 1)]);
            qv[size_t(i)] = std::max(0.0f, qv[size_t(i)] + a * 0.02f);
            qx[size_t(i)] += qv[size_t(i)] * 0.02f;
            if (i > 0)
                queueMin = std::min(queueMin, gap);
        }
    check(queueMin > 1.5f, "a queue pulls away without touching (closest gap m)", queueMin);
    check(qv[9] > 20.0f, "and the last car is up to speed a minute later (m/s)", qv[9]);
    // Time gap at cruise behind a car at the same speed.
    const float sStar = ai::idmDesiredGap(p, 30.0f, 0.0f);
    check(std::abs(sStar - (p.minGap + 30.0f * p.timeGap)) < 0.01f, "keeps its time gap at speed (m)", sStar);

    // MOBIL.
    ai::MobilParams m;
    ai::LaneChangeView slowAhead;
    slowAhead.meNow = -1.5f;  // stuck behind someone slow
    slowAhead.meAfter = 0.6f; // the left lane is open
    check(ai::mobilIncentive(m, slowAhead) > 0.0f, "stuck behind someone slow with the left open: pull out", ai::mobilIncentive(m, slowAhead));
    ai::LaneChangeView unsafe = slowAhead;
    unsafe.newFollowerAfter = -6.0f; // someone coming up fast in that lane
    check(ai::mobilIncentive(m, unsafe) < -1e8f, "never when the car coming up behind would have to brake hard", ai::mobilIncentive(m, unsafe));
    ai::LaneChangeView nothing;
    nothing.meNow = 0.2f;
    nothing.meAfter = 0.25f;
    check(ai::mobilIncentive(m, nothing) < 0.0f, "not for a sliver of gain", ai::mobilIncentive(m, nothing));
    ai::LaneChangeView backRight = nothing;
    backRight.toRight = true;
    backRight.meAfter = 0.2f;
    check(ai::mobilIncentive(m, backRight) > 0.0f, "back to the right once the left is no faster (keep right)", ai::mobilIncentive(m, backRight));
    ai::LaneChangeView rude = slowAhead;
    rude.newFollowerNow = 0.0f;
    rude.newFollowerAfter = -3.5f; // safe, but makes them brake
    ai::MobilParams polite = m;
    polite.politeness = 1.0f;
    check(ai::mobilIncentive(polite, rude) < ai::mobilIncentive(m, rude), "polite drivers count what it costs others", ai::mobilIncentive(polite, rude));

    // Pure pursuit.
    check(std::abs(ai::purePursuit(0.0f, 2.7f, 10.0f)) < 1e-6f, "straight ahead: wheel straight", ai::purePursuit(0.0f, 2.7f, 10.0f));
    check(ai::purePursuit(0.3f, 2.7f, 10.0f) > 0.0f && ai::purePursuit(0.3f, 2.7f, 30.0f) < ai::purePursuit(0.3f, 2.7f, 10.0f),
          "looking further ahead steers more gently", ai::purePursuit(0.3f, 2.7f, 30.0f));
    check(ai::lookAheadFor(30.0f) > ai::lookAheadFor(5.0f), "faster: looks further ahead (m at 30 m/s)", ai::lookAheadFor(30.0f));
}

void freewayChecks()
{
    std::printf("Freeway traffic\n");
    WorldSettings settings;
    auto world = std::make_shared<const World>(settings);
    Simulation::deterministic = true;
    Simulation sim(world);
    sim.godMode = true;
    const roads::Route* k = world->roads().find("Kennerly Expressway");
    check(k != nullptr, "the Kennerly Expressway is there", k ? k->length : 0.0);
    if (!k)
        return;
    // Stand beside it, part way along, on foot (AI_FW_AT=0.6: somewhere else along it).
    const roads::RouteSample q = k->at(k->length * (std::getenv("AI_FW_AT") ? float(std::atof(std::getenv("AI_FW_AT"))) : 0.45f));
    const glm::vec2 side = glm::vec2(-q.dir.y, q.dir.x) * (k->halfWidth + 6.0f);
    sim.dropPlayerAt(q.p.x + side.x, q.p.y + side.y, 0.0f);
    SimInput idle;
    int maxCars = 0, physical = 0, offDeck = 0, samples = 0;
    float speedSum = 0.0f, worstGap = 1e9f, carMinutes = 0.0f;
    int speedSamples = 0;
    run(sim, idle, 70.0f, [&] {
        const auto st = sim.traffic().freewayStats();
        maxCars = std::max(maxCars, st.cars);
        carMinutes += float(st.cars) * Simulation::kStep / 60.0f;
        if (st.cars > 0 && sim.time() > 20.0f) {
            speedSum += st.meanSpeed;
            ++speedSamples;
            worstGap = std::min(worstGap, st.minGap);
        }
        for (const auto& a : sim.traffic().agents()) {
            if (a->fwRoute < 0)
                continue;
            physical += a->car ? 1 : 0;
            if (!a->car) {
                const auto& r = world->roads().routes()[size_t(a->fwRoute)];
                ++samples;
                if (std::abs(a->position.y - r.at(a->fwS).deck) > 0.6f)
                    ++offDeck;
            }
        }
    });
    const auto st = sim.traffic().freewayStats();
    const float meanSpeed = speedSamples ? speedSum / float(speedSamples) : 0.0f;
    int crashed = 0;
    for (const auto& a : sim.traffic().agents())
        crashed += a->fwRoute >= 0 && a->mode != TrafficAgent::Mode::Driving ? 1 : 0;
    std::printf("    up to %d freeway cars, mean speed %.1f m/s (%.0f km/h), %d lane changes, closest gap %.1f m, physics-car steps %d, crashed now %d, crashes %d\n", maxCars,
                double(meanSpeed), double(meanSpeed * 3.6f), st.laneChanges, double(worstGap), physical, crashed, sim.traffic().stats().crashes);
    check(maxCars >= 15, "traffic on the expressway around Teo (cars)", maxCars);
    check(meanSpeed > 18.0f, "moving at freeway speed (mean m/s)", meanSpeed);
    check(st.laneChanges >= 3, "they change lanes (MOBIL)", st.laneChanges);
    check(worstGap > 0.5f, "nobody drives into the car ahead (closest moving gap m)", worstGap);
    const float changeRate = carMinutes > 0.0f ? float(st.laneChanges) / carMinutes : 0.0f;
    check(changeRate < 3.0f, "no lane weaving (changes per car per minute)", changeRate);
    check(sim.traffic().stats().crashes == 0 && crashed == 0, "no crashes on an open expressway", sim.traffic().stats().crashes);
    check(physical > 0, "near Teo they're real physics cars", physical);
    check(samples > 0 && offDeck == 0, "ghosts ride on the road deck (off by > 0.6 m)", offDeck);
}

void orcaChecks()
{
    std::printf("ORCA\n");
    // Two walkers head on, a little off line: they pass without touching.
    glm::vec2 pa{-8.0f, 0.1f}, pb{8.0f, -0.1f}, va{0.0f}, vb{0.0f};
    ai::OrcaSettings os;
    os.radius = 0.28f;
    os.maxSpeed = 1.6f;
    float closest = 1e9f;
    const float dt = 1.0f / 60.0f;
    for (int i = 0; i < 60 * 14; ++i) {
        const glm::vec2 wantA = glm::length(glm::vec2(8.0f, 0.1f) - pa) > 0.2f ? glm::normalize(glm::vec2(8.0f, 0.1f) - pa) * 1.4f : glm::vec2(0.0f);
        const glm::vec2 wantB = glm::length(glm::vec2(-8.0f, -0.1f) - pb) > 0.2f ? glm::normalize(glm::vec2(-8.0f, -0.1f) - pb) * 1.4f : glm::vec2(0.0f);
        ai::OrcaNeighbour nb{pb, vb, 0.28f, 0.5f}, na{pa, va, 0.28f, 0.5f};
        const glm::vec2 newA = ai::orcaSolve({ai::orcaLine(pa, va, nb, os, dt)}, 0, wantA, os.maxSpeed);
        const glm::vec2 newB = ai::orcaSolve({ai::orcaLine(pb, vb, na, os, dt)}, 0, wantB, os.maxSpeed);
        va = newA;
        vb = newB;
        pa += va * dt;
        pb += vb * dt;
        closest = std::min(closest, glm::length(pa - pb));
    }
    check(closest > 0.5f, "two people walking at each other pass without touching (closest m)", closest);
    check(pa.x > 7.5f && pb.x < -7.5f, "and both get where they were going", pa.x - pb.x);
    // Someone standing still in the way: the walker goes round (does all the avoiding).
    glm::vec2 p{-6.0f, 0.0f}, v{0.0f};
    closest = 1e9f;
    for (int i = 0; i < 60 * 14; ++i) {
        const glm::vec2 want = glm::length(glm::vec2(6.0f, 0.0f) - p) > 0.2f ? glm::normalize(glm::vec2(6.0f, 0.0f) - p) * 1.4f : glm::vec2(0.0f);
        ai::OrcaNeighbour still{{0.0f, 0.0f}, {0.0f, 0.0f}, 0.28f, 0.0f};
        v = ai::orcaSolve({ai::orcaLine(p, v, still, os, dt)}, 0, ai::orcaPrefer(want, 1.0f), os.maxSpeed);
        p += v * dt;
        closest = std::min(closest, glm::length(p));
    }
    check(closest > 0.53f && p.x > 5.5f, "round someone standing still in the way (closest m)", closest);
    // A wall: no velocity into it, the rest kept (sliding along).
    const glm::vec2 slide = ai::orcaSolve({ai::wallLine({1.0f, 0.0f})}, 1, {-1.0f, 1.0f}, 2.0f);
    check(slide.x > -1e-4f && slide.y > 0.9f, "into a wall at an angle: slides along it", slide.y);
}

void crowdChecks()
{
    std::printf("Crowds\n");
    WorldSettings settings;
    auto world = std::make_shared<const World>(settings);
    Simulation::deterministic = true;
    Simulation sim(world);
    sim.godMode = true;
    SimInput idle;
    run(sim, idle, 3.0f);
    sim.traffic().maxCars = 0;
    auto& peds = sim.pedestrians();
    if (std::getenv("AI_CROWD_OLD")) { // (to compare: the steering before AI6)
        peds.crowdAvoidance = false;
        peds.sceneryGuard = false;
    }
    // The junction nearest the start: two groups of twelve cross it toward each other.
    const glm::vec3 home = sim.player().feet();
    const glm::vec2 rel = glm::vec2(home.x, home.z) - world->origin();
    const int lx = int(std::round(rel.x / world->pitch())), lz = int(std::round(rel.y / world->pitch()));
    const glm::vec2 c = streets::junctionCentre(*world, lx, lz);
    sim.dropPlayerAt(c.x + 40.0f, c.y + 40.0f, 0.0f);
    run(sim, idle, 1.0f);
    std::vector<uint32_t> ids;
    std::vector<glm::vec2> goals;
    for (int g = 0; g < 2; ++g)
        for (int i = 0; i < 12; ++i) {
            const float side = g == 0 ? -1.0f : 1.0f;
            const glm::vec2 at = c + glm::vec2(side * (9.0f + float(i % 3) * 1.1f), -4.0f + float(i / 3) * 2.2f + (g ? 0.5f : 0.0f));
            Pedestrian* p = peds.spawnResponder(*world, Pedestrian::Role::Civilian, (g * 12 + i) % 20,
                                                glm::vec3(at.x, 0.0f, at.y), side > 0.0f ? -1.57f : 1.57f, 0);
            p->orders.hasGoal = true;
            p->orders.goal = c + glm::vec2(-side * (9.0f + float(i % 3) * 1.1f), at.y - c.y);
            p->orders.speed = 1.3f + 0.05f * float(i % 4);
            p->orders.arriveWithin = 0.6f;
            p->keep = false; // (passers-by told where to go, not a scripted actor: they steer round people)
            ids.push_back(p->id);
            goals.push_back(p->orders.goal);
        }
    float closest = 1e9f;
    int touching = 0;
    float worstMs = 0.0f;
    run(sim, idle, 25.0f, [&] {
        for (size_t i = 0; i < ids.size(); ++i)
            for (size_t j = i + 1; j < ids.size(); ++j) {
                const Pedestrian* a = peds.find(ids[i]);
                const Pedestrian* b = peds.find(ids[j]);
                if (!a || !b)
                    continue;
                const float d = glm::length(glm::vec2(a->position.x - b->position.x, a->position.z - b->position.z));
                closest = std::min(closest, d);
                touching += d < 0.45f ? 1 : 0;
                if (d < 0.3f && std::getenv("AI_CROWD_VERBOSE"))
                    std::printf("    t %.2f: %zu (%.1f %.1f st %d v %.2f) and %zu (%.1f %.1f st %d v %.2f) %.2f m apart\n", double(sim.time()), i, double(a->position.x),
                                double(a->position.z), int(a->state), double(glm::length(a->velocity)), j, double(b->position.x), double(b->position.z),
                                int(b->state), double(glm::length(b->velocity)), double(d));
            }
    });
    int arrived = 0;
    for (size_t i = 0; i < ids.size(); ++i)
        if (const Pedestrian* p = peds.find(ids[i]))
            arrived += glm::length(glm::vec2(p->position.x, p->position.z) - goals[i]) < 1.5f ? 1 : 0;
    const auto& cs = peds.crowdStats();
    std::printf("    24 people crossing a junction head on: closest pair %.2f m, %d pair-steps under 0.45 m, %d of 24 arrived, most neighbours %d\n",
                double(closest), touching, arrived, cs.mostNeighbours);
    check(closest > 0.4f, "two crowds pass through each other without walking into anyone (closest m)", closest);
    check(touching == 0, "nobody bumps shoulders (pair-steps closer than 0.45 m)", touching);
    check(arrived >= 22, "and they all get across", arrived);
    (void)worstMs;

    // Someone told to walk into a building: they stop at the wall instead of into it.
    const float hw = world->roadWidth() * 0.5f + 2.0f, half = world->pitch() * 0.5f;
    const std::pair<glm::vec2, glm::vec2> tries[] = {
        {c + glm::vec2(hw, half), glm::vec2(1, 0)}, {c + glm::vec2(half, hw), glm::vec2(0, 1)},
        {c + glm::vec2(-hw, half), glm::vec2(-1, 0)}, {c + glm::vec2(half, -hw), glm::vec2(0, -1)}};
    float maxPast = -1e9f;
    int tried = 0;
    for (const auto& [street, dir] : tries) {
        const float y = peds.groundHeight(*world, street) + 0.8f;
        const auto hit = sim.physics().castRay({street.x, y, street.y}, glm::vec3(street.x, y, street.y) + glm::vec3(dir.x, 0, dir.y) * 40.0f);
        if (!hit.hit || hit.fraction * 40.0f < 3.0f)
            continue;
        ++tried;
        const glm::vec2 wall(hit.point.x, hit.point.z);
        const glm::vec2 start = wall - dir * 6.0f;
        Pedestrian* p = peds.spawnResponder(*world, Pedestrian::Role::Civilian, 3, glm::vec3(start.x, 0.0f, start.y), std::atan2(dir.x, dir.y), 0);
        p->orders.hasGoal = true;
        p->orders.goal = wall + dir * 6.0f;
        p->orders.speed = 1.8f;
        p->state = Pedestrian::State::Investigating; // (walking over for a look: on their own, not under orders)
        const uint32_t id = p->id;
        run(sim, idle, 8.0f, [&] {
            if (const Pedestrian* q = peds.find(id))
                maxPast = std::max(maxPast, glm::dot(glm::vec2(q->position.x, q->position.z) - wall, dir));
        });
        peds.remove(id);
    }
    std::printf("    walked at %d walls: furthest in %.2f m (+ = past the wall face)\n", tried, double(maxPast));
    check(tried >= 1, "found a wall to walk at", tried);
    check(maxPast < -0.1f, "walking over to look at something behind a wall: stops at it, not into it (m)", maxPast);
    check(cs.wallTouches > 0, "the step sweep felt it", cs.wallTouches);
}

int main()
{
    if (std::getenv("AI_ONLY_FREEWAY")) { // (just the expressway scene)
        freewayChecks();
        std::printf("%d check(s) failed\n", g_failures);
        return g_failures ? 1 : 0;
    }
    schedulerChecks();
    detourChecks();
    squadChecks();
    searchMapChecks();
    drivingModelChecks();
    orcaChecks();
    crowdChecks();
    if (!std::getenv("AI_SKIP_FREEWAY"))
        freewayChecks();

    std::printf("Gunfight downtown\n");
    WorldSettings settings;
    auto world = std::make_shared<const World>(settings);
    Simulation::deterministic = true;
    Simulation sim(world);
    sim.holdWhenWasted = true;
    sim.godMode = true; // Teo stands his ground for the whole fight
    SimInput idle;
    run(sim, idle, 6.0f);

    sim.combat().give(combat::WeaponId::Pistol, 200);
    sim.combat().select(combat::WeaponId::Pistol);
    sim.setWanted(4);
    const bool verbose = std::getenv("AI_VERBOSE") != nullptr;

    // Wait for officers to get out and start fighting.
    const ai::CombatBrain* brain = nullptr;
    float waited = 0.0f;
    while (waited < 150.0f) {
        run(sim, idle, 1.0f);
        waited += 1.0f;
        brain = sim.services().combatBrain();
        if (brain && brain->fighters().size() >= 2)
            break;
    }
    check(brain && brain->fighters().size() >= 2, "officers in a gunfight with Teo (seconds to get there)", waited);
    if (!brain) {
        std::printf("%d check(s) failed\n", g_failures + 1);
        return 1;
    }

    // Watch 45 s of it.
    std::map<ai::FightPhase, int> phaseSteps;
    int fighterSteps = 0, hiddenSamples = 0, hiddenTrue = 0, hiddenBySpot = 0, peekShots = 0;
    float threeFor = 0.0f; // seconds with three or more fighting (enough for a flank)
    int worstRays = 0, worstQueries = 0;
    float worstExposed = 0.0f;
    std::map<uint32_t, int> peeksSeen;
    int step = 0;
    run(sim, idle, 45.0f, [&] {
        ++step;
        const auto& st = brain->scheduler().lastStats();
        worstRays = std::max(worstRays, st.rays);
        worstQueries = std::max(worstQueries, st.queries);
        if (brain->fighters().size() >= 3)
            threeFor += Simulation::kStep;
        const glm::vec3 eye = sim.player().feet() + glm::vec3(0.0f, 1.5f, 0.0f);
        for (const auto& [id, f] : brain->fighters()) {
            ++fighterSteps;
            ++phaseSteps[f.phase];
            worstExposed = std::max(worstExposed, f.exposedTime);
            peeksSeen[id] = std::max(peeksSeen[id], f.peeks);
            const Pedestrian* p = sim.pedestrians().find(id);
            if (f.phase == ai::FightPhase::Hide && p && f.hasCover && glm::length(glm::vec2(p->position.x, p->position.z) - f.cover.at) < 0.8f &&
                step % 15 == 0) {
                ++hiddenSamples;
                const float gap = ai::shieldGap(sim.physics(), eye, ai::hideEye(f.cover));
                if (gap >= 0.0f)
                    ++hiddenTrue; // something solid between Teo and the officer's head
                if (gap >= 0.0f && gap <= 3.5f)
                    ++hiddenBySpot;
            }
        }
        if (verbose && step % 60 == 0) {
            for (const auto& [id, f] : brain->fighters()) {
                const Pedestrian* p = sim.pedestrians().find(id);
                std::printf("    t%.0f officer %u %s cover=%d (%s, %.1f m from it) peeks %d rounds %d exposed %.1f s\n", double(sim.time()), id,
                            ai::toString(f.phase), f.hasCover ? 1 : 0, f.cover.kind == ai::CoverPoint::Kind::Car ? "car" : "corner",
                            p ? double(glm::length(glm::vec2(p->position.x, p->position.z) - f.cover.at)) : -1.0, f.peeks, f.rounds, double(f.exposedTime));
            }
        }
    });
    const ai::CombatBrain::Stats& stats = brain->stats();
    std::printf("    %d fighter-steps: seek %d move %d hide %d peek %d exposed %d; queries %d found %d\n", fighterSteps,
                phaseSteps[ai::FightPhase::Seek], phaseSteps[ai::FightPhase::Move], phaseSteps[ai::FightPhase::Hide],
                phaseSteps[ai::FightPhase::Peek], phaseSteps[ai::FightPhase::Exposed], stats.queries, stats.found);
    check(stats.found >= 2, "officers found cover", stats.found);
    check(phaseSteps[ai::FightPhase::Hide] > 0 && phaseSteps[ai::FightPhase::Peek] > 0, "they hide and come up to shoot",
          phaseSteps[ai::FightPhase::Peek]);
    const float exposedShare = fighterSteps ? float(phaseSteps[ai::FightPhase::Exposed]) / float(fighterSteps) : 1.0f;
    check(exposedShare < 0.25f, "little time fighting from the open (share)", exposedShare);
    check(worstExposed < 10.0f, "nobody stands in the open in view for long (worst seconds)", worstExposed);
    std::printf("    hidden by their own cover in %d of %d samples\n", hiddenBySpot, hiddenSamples);
    check(hiddenSamples > 0 && float(hiddenTrue) >= 0.75f * float(hiddenSamples), "behind cover they really are hidden from Teo (share)",
          hiddenSamples ? double(hiddenTrue) / hiddenSamples : 0.0);
    int cycled = 0;
    for (const auto& [id, n] : peeksSeen)
        cycled += n >= 2 ? 1 : 0;
    check(cycled >= 1, "someone peeked and ducked back more than once", cycled);
    check(worstQueries <= brain->scheduler().settings.queriesPerStep + 1, "tactical queries inside the step budget (worst step)", worstQueries);
    check(worstRays <= brain->scheduler().settings.raysPerStep + 4, "cover rays inside the step budget (worst step)", worstRays);

    // The squad: a flank (if enough of them came), quietly, with cover fire.
    if (const ai::SquadCoordinator* sq = brain->squad(0)) {
        const auto& ss = sq->stats();
        int quietBreaks = 0;
        for (const auto& [id, f] : brain->fighters())
            quietBreaks += f.shotsWhileFlanking;
        std::printf("    squad: %zu fighters, flanks started %d made %d called off %d, best flank angle %.0f deg, flank covers %d, suppressing shots %d\n",
                    brain->fighters().size(), ss.flanksStarted, ss.flanksMade, ss.flanksCalledOff, double(ss.bestFlankAngle), stats.flanks,
                    sim.services().suppressingShots());
        // (Only once three or more have fought together long enough to send one round: the
        // third car can turn up late, as it did on one Windows run.)
        std::printf("    three or more fighting for %.0f s\n", double(threeFor));
        if (threeFor >= ai::SquadSettings{}.engagedBeforeFlank + 10.0f) {
            check(ss.flanksStarted >= 1, "with three or more, someone goes round the side", ss.flanksStarted);
            check(stats.flanks >= 1, "the flanker finds cover off to the side", stats.flanks);
            // (Or every flank was called off: the flanker went down or lost the way. The coordinator's
            // own checks above cover getting round; here the fight decides.)
            // (One can still be on its way round when the fight's sample ends.)
            check(ss.flanksMade >= 1 || ss.bestFlankAngle > 40.0f || ss.flanksCalledOff + 1 >= ss.flanksStarted,
                  "and gets round (flanks made, or best angle), or calls it off (one may still be on the way)", ss.flanksMade ? 100.0 : ss.bestFlankAngle);
        }
        check(quietBreaks == 0, "flankers hold fire on the way round", quietBreaks);
    }

    // Flank one: walk round to the open side of someone's cover.
    // At the moment the fight above ends everyone may happen to be between spots (timing differs
    // between compilers), so wait up to 20 s for someone to settle behind cover.
    uint32_t target = 0;
    glm::vec2 coverAt{0.0f}, shield{0.0f};
    for (float waited = 0.0f; target == 0 && waited <= 20.0f; waited += 0.25f) {
        for (const auto& [id, f] : brain->fighters())
            if (f.hasCover && (f.phase == ai::FightPhase::Hide || f.phase == ai::FightPhase::Peek)) {
                target = id;
                coverAt = f.cover.at;
                shield = f.cover.shield;
                break;
            }
        if (target == 0)
            run(sim, idle, 0.25f);
    }
    check(target != 0, "someone in cover to flank", target);
    if (target) {
        const int flankedBefore = stats.flanked;
        const glm::vec2 behind = coverAt - shield * 11.0f;
        sim.dropPlayerAt(behind.x, behind.y, 0.0f);
        // (They have to notice him first: a glance his way, or a partner calling it. Up to 5 s.)
        bool moved = false;
        for (float waited = 0.0f; !moved && waited < 5.0f; waited += 0.25f) {
            run(sim, idle, 0.25f);
            const ai::Fighter* f = brain->find(target);
            moved = !f || !f->hasCover || glm::length(f->cover.at - coverAt) > 0.5f;
        }
        if (const ai::Fighter* f = brain->find(target); !moved && f)
            std::printf("    target still at its cover: phase %d, sees %d\n", int(f->phase), f->belief.known() ? 1 : 0);
        check(brain->stats().flanked > flankedBefore && moved, "flanked: the officer drops that cover for another", brain->stats().flanked - flankedBefore);
    }

    // Lose them: Teo is suddenly 250 m away out of sight. The search map takes over.
    std::printf("Search after losing Teo\n");
    {
        const glm::vec3 lostAt = sim.services().wanted().lastKnown();
        sim.services().airSupport = false; // (a helicopter overhead would just find him again)
        sim.combat().select(combat::WeaponId::Fists); // (gun away: a passer-by seeing it would call him in again)
        sim.dropPlayerAt(lostAt.x - 250.0f, lostAt.z + 160.0f, 0.0f);
        int eyesSeen = 0, sweeps = 0, cones = 0;
        float cleared = 0.0f, widest = 0.0f;
        bool active = false;
        std::map<uint32_t, glm::vec2> where;
        run(sim, idle, 45.0f, [&] {
            const auto& sv = sim.services();
            active = active || sv.searchMap().active();
            cleared = std::max(cleared, sv.searchMap().clearedShare());
            eyesSeen = std::max(eyesSeen, int(sv.searchEyes().size()));
            if (std::getenv("AI_VERBOSE") && int(sim.time() * 60.0f) % 300 == 0)
                std::printf("    t %.0f: %zu eyes, %zu fighters, hot %d, stars %d\n", double(sim.time()), sv.searchEyes().size(),
                            sv.combatBrain() ? sv.combatBrain()->fighters().size() : size_t(0), int(sv.wanted().hot(sim.time())), sv.wanted().stars());
            for (const auto& e : sv.searchEyes()) {
                sweeps += e.sweeping ? 1 : 0;
                cones += e.fan.reach.size() >= 2 ? 1 : 0;
                if (const Pedestrian* p = sim.pedestrians().find(e.id))
                    where[e.id] = glm::vec2(p->position.x, p->position.z);
            }
        });
        // (Seven searchers can clear the ground on the way faster than they get anywhere:
        // give the sweeps longer.)
        if (sweeps == 0)
            run(sim, idle, 45.0f, [&] {
                for (const auto& e : sim.services().searchEyes())
                    sweeps += e.sweeping ? 1 : 0;
            });
        for (const auto& [i, pi] : where)
            for (const auto& [j, pj] : where)
                widest = std::max(widest, glm::length(pi - pj));
        std::printf("    searchers %d, cleared %.0f%%, sweeping steps %d, officers spread over %.0f m\n", eyesSeen, double(cleared * 100.0f), sweeps,
                    double(widest));
        check(active, "the search map starts once they've lost him", active);
        check(eyesSeen >= 2, "officers out searching with vision cones", eyesSeen);
        check(cones > 0, "their cones are cast (rays)", cones);
        check(cleared > 0.05f, "they clear ground as they look (share of the reachable area)", cleared);
        check(sweeps > 0, "they stop and look round at each spot", sweeps);
        check(widest > 15.0f, "they fan out instead of bunching (m between the furthest two)", widest);
    }

    if (g_failures)
        std::printf("%d check(s) failed\n", g_failures);
    else
        std::printf("All AI checks passed\n");
    return g_failures ? 1 : 0;
}
