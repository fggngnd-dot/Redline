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

int main()
{
    schedulerChecks();
    detourChecks();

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

    // Flank one: walk round to the open side of someone's cover.
    uint32_t target = 0;
    glm::vec2 coverAt{0.0f}, shield{0.0f};
    for (const auto& [id, f] : brain->fighters())
        if (f.hasCover && (f.phase == ai::FightPhase::Hide || f.phase == ai::FightPhase::Peek)) {
            target = id;
            coverAt = f.cover.at;
            shield = f.cover.shield;
            break;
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

    if (g_failures)
        std::printf("%d check(s) failed\n", g_failures);
    else
        std::printf("All AI checks passed\n");
    return g_failures ? 1 : 0;
}
