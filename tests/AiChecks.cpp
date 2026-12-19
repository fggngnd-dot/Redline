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
#include "World.h"
#include "ai/AiScheduler.h"
#include "ai/CombatBrain.h"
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

int main()
{
    schedulerChecks();
    detourChecks();
    squadChecks();
    searchMapChecks();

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
    int worstRays = 0, worstQueries = 0;
    float worstExposed = 0.0f;
    std::map<uint32_t, int> peeksSeen;
    int step = 0;
    run(sim, idle, 45.0f, [&] {
        ++step;
        const auto& st = brain->scheduler().lastStats();
        worstRays = std::max(worstRays, st.rays);
        worstQueries = std::max(worstQueries, st.queries);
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
        if (brain->fighters().size() >= 3) {
            check(ss.flanksStarted >= 1, "with three or more, someone goes round the side", ss.flanksStarted);
            check(stats.flanks >= 1, "the flanker finds cover off to the side", stats.flanks);
            check(ss.flanksMade >= 1 || ss.bestFlankAngle > 40.0f, "and gets round (flanks made, or best angle)", ss.flanksMade ? 100.0 : ss.bestFlankAngle);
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
        run(sim, idle, 2.0f);
        const ai::Fighter* f = brain->find(target);
        const bool moved = !f || !f->hasCover || glm::length(f->cover.at - coverAt) > 0.5f;
        check(brain->stats().flanked > flankedBefore && moved, "flanked: the officer drops that cover for another", brain->stats().flanked - flankedBefore);
    }

    // Lose them: Teo is suddenly 250 m away out of sight. The search map takes over.
    std::printf("Search after losing Teo\n");
    {
        const glm::vec3 lostAt = sim.services().wanted().lastKnown();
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
            for (const auto& e : sv.searchEyes()) {
                sweeps += e.sweeping ? 1 : 0;
                cones += e.fan.reach.size() >= 2 ? 1 : 0;
                if (const Pedestrian* p = sim.pedestrians().find(e.id))
                    where[e.id] = glm::vec2(p->position.x, p->position.z);
            }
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
