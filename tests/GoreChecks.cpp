// Headless checks of the wound model and gore (no window):
//
//   * where a bullet lands decides what it does: a head shot kills at once,
//     a graze barely slows someone, a torn femoral artery bleeds out in a
//     minute or two, a gut shot takes minutes;
//   * a shotgun at point-blank range takes a leg off and a deer rifle caves a
//     head in, but only with the gore setting on full;
//   * paramedics' treatment stops the bleeding;
//   * on the real island: staged shootings put people down, some die, the
//     wounded crawl and bleed, survivors stagger off clutching wounds, the
//     scene reads as gruesome, an ambulance comes.
//
// Run RedlineGoreChecks; it prints what happened and returns non-zero if any check failed.

#include "Simulation.h"
#include "World.h"
#include "damage/Scene.h"
#include "damage/Wounds.h"
#include "gore/GoreDemo.h"
#include "gore/GoreSettings.h"
#include "motion/ActiveRagdoll.h"

#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>
#include <memory>
#include <string>

using namespace sandbox;
using namespace sandbox::damage;
using namespace redline::physics;
using R = HitOutcome::Reaction;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.1f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

HitInput shot(int bone, glm::vec3 local, float energy, Cause cause = Cause::Bullet, uint32_t seed = 1)
{
    HitInput h;
    h.bone = bone;
    h.local = local;
    h.direction = {0.0f, 0.0f, -1.0f};
    h.energy = energy;
    h.cause = cause;
    h.seed = seed;
    return h;
}

// Seconds until they die (or `limit`).
float bleedOut(BodyDamage& b, float limit)
{
    float t = 0.0f;
    while (!b.dead && t < limit) {
        b.step(0.1f);
        t += 0.1f;
    }
    return t;
}

} // namespace

int main()
{
    std::printf("Where a bullet lands:\n");
    {
        BodyDamage b;
        const HitOutcome o = applyHit(b, shot(Head, {0.0f, 0.15f, 0.1f}, 1.0f));
        check(o.killed && o.reaction == R::InstantDeath && b.fatal == Organ::Brain, "a pistol round to the head kills at once", 1);
    }
    {
        int dead = 0;
        for (uint32_t s = 1; s <= 40; ++s) {
            BodyDamage b;
            applyHit(b, shot(Chest, {0.03f, 0.09f, 0.11f}, 1.0f, Cause::Bullet, s));
            dead += b.dead ? 1 : 0;
        }
        check(dead == 0, "a pistol round through the heart drops them, but they don't die on the spot", dead);
        int rifle = 0;
        for (uint32_t s = 1; s <= 40; ++s) {
            BodyDamage b;
            applyHit(b, shot(Chest, {0.03f, 0.09f, 0.11f}, 2.4f, Cause::Bullet, s));
            rifle += b.dead ? 1 : 0;
        }
        check(rifle >= 20, "a rifle round through the heart usually does", rifle);
        BodyDamage b;
        applyHit(b, shot(Chest, {0.03f, 0.09f, 0.11f}, 1.0f, Cause::Bullet, 3));
        const float t = bleedOut(b, 600.0f);
        check(b.dead && t > 15.0f && t < 60.0f, "a heart wound leaves them under a minute", t);
    }
    {
        int down = 0, grazes = 0;
        for (uint32_t s = 1; s <= 40; ++s) {
            BodyDamage b;
            const HitOutcome o = applyHit(b, shot(UpperArmL, {0.046f, -0.1f, 0.0f}, 1.0f, Cause::Bullet, s));
            down += o.reaction >= R::Collapse ? 1 : 0;
            grazes += o.kind == WoundKind::Graze ? 1 : 0;
        }
        check(down <= 6, "a shot to the outside of an arm rarely puts anyone down", down);
        check(grazes > 5, "shots at a limb's edge often only graze", grazes);
    }
    {
        BodyDamage b;
        HitInput h = shot(ThighR, {0.05f, -0.15f, 0.05f}, 1.0f);
        h.forceOrgan = Organ::Femoral;
        applyHit(b, h);
        const float t = bleedOut(b, 600.0f);
        check(b.dead && t > 60.0f && t < 150.0f, "a torn femoral artery bleeds out in a minute or two: time for paramedics", t);
    }
    {
        BodyDamage b;
        HitInput h = shot(Spine, {0.04f, 0.08f, 0.11f}, 1.0f);
        h.forceOrgan = Organ::Gut;
        applyHit(b, h);
        const float t = bleedOut(b, 1200.0f);
        check(t > 120.0f, "a gut shot takes minutes, not seconds", t);
        BodyDamage c;
        applyHit(c, h);
        for (int i = 0; i < 40; ++i) {
            c.step(0.25f);
            c.treat(0.25f);
        }
        check(c.bleedRate() < 0.5f && !c.dead, "paramedics' treatment stops the bleeding", c.bleedRate());
    }
    {
        BodyDamage b;
        const HitOutcome o = applyHit(b, shot(ShinL, {0.0f, -0.2f, 0.05f}, 2.4f, Cause::Bullet, 3));
        check(b.wounds.size() == 1 && (o.exit || b.wounds[0].kind == WoundKind::Through || b.wounds[0].kind == WoundKind::OpenFracture ||
                                       b.wounds[0].kind == WoundKind::Fracture),
              "a rifle round goes through a leg", 1);
        check(b.limping(), "and leaves them limping (or worse)", b.legWorks(true));
    }

    std::printf("Severed limbs and crushed heads:\n");
    {
        BodyDamage b;
        HitOutcome last;
        for (int k = 0; k < 6; ++k)
            last = applyHit(b, shot(ShinL, {0.0f, -0.1f - 0.03f * float(k), 0.05f}, 0.45f, Cause::Pellet, 10u + uint32_t(k)));
        check(b.isSevered(ShinL) || b.isSevered(FootL), "six pellets of buckshot at point blank take the leg off", b.severed);
        check(!b.canStand(), "and they can't stand", 0);
        BodyDamage c;
        for (int k = 0; k < 2; ++k)
            applyHit(c, shot(ShinL, {0.0f, -0.2f, 0.05f}, 0.45f, Cause::Pellet, 20u + uint32_t(k)));
        check(c.severed == 0, "two stray pellets don't", c.severed);
        BodyDamage d;
        HitInput h = shot(ShinL, {0.0f, -0.2f, 0.05f}, 0.45f, Cause::Pellet);
        h.allowGore = false;
        for (int k = 0; k < 8; ++k)
            applyHit(d, h);
        check(d.severed == 0, "nothing comes off with gore turned down", d.severed);
    }
    {
        BodyDamage b;
        const HitOutcome o = applyHit(b, shot(Head, {0.0f, 0.14f, 0.1f}, 3.2f));
        check(o.crushedHead && b.headCrushed && b.dead, "a deer rifle to the head caves it in", 1);
        BodyDamage c;
        applyHit(c, shot(Head, {0.0f, 0.14f, 0.1f}, 1.0f));
        check(!c.headCrushed, "a pistol round doesn't", 0);
    }
    {
        BodyDamage b;
        const HitOutcome o = applyBlast(b, 0.95f, {0.0f, 0.0f, 1.0f}, true, 5);
        check(b.dead && b.severed != 0 && o.severedBone >= 0, "standing on top of a blast: dead, limbs torn off", b.severed);
        BodyDamage c;
        applyBlast(c, 0.15f, {0.0f, 0.0f, 1.0f}, true, 5);
        check(!c.dead && c.severed == 0, "at the edge of it: hurt, in one piece", 0);
    }
    {
        BodyDamage b;
        applyImpact(b, 6.0f, ShinL, {0, -0.2f, 0.05f}, Cause::Vehicle, true, 3);
        check(!b.dead, "a car at 6 m/s bruises", 0);
        int dead = 0;
        for (uint32_t s = 1; s <= 20; ++s) {
            BodyDamage c;
            applyImpact(c, 30.0f, ShinL, {0, -0.2f, 0.05f}, Cause::Vehicle, true, s);
            dead += c.dead ? 1 : 0;
        }
        check(dead >= 14, "a car at 30 m/s (108 km/h) nearly always kills", dead);
    }

    std::printf("On the island:\n");
    WorldSettings settings;
    auto world = std::make_shared<const World>(settings);
    Simulation::deterministic = true; // same game every run
    Simulation sim(world);
    SimInput idle;
    for (int i = 0; i < 60 * 6; ++i)
        sim.update(idle, Simulation::kStep);

    gore::GoreDemo shooting(1, 0);
    long frame = 0;
    int bloodEvents = 0, severs = 0, crushes = 0;
    auto run = [&](gore::GoreDemo& demo, float seconds) {
        const int steps = int(seconds * 60.0f);
        for (int i = 0; i < steps; ++i, ++frame) {
            sim.update(idle, Simulation::kStep);
            demo.step(sim, frame - (frame > 0 ? 0 : 0));
            for (const BloodEvent& e : sim.takeBloodEvents()) {
                ++bloodEvents;
                severs += e.kind == BloodEvent::Kind::Sever ? 1 : 0;
                crushes += e.kind == BloodEvent::Kind::Crush ? 1 : 0;
            }
            for (std::string& m : sim.takeMessages())
                std::printf("    %6.1f s  %s\n", double(sim.time()), m.c_str());
            for (const auto& m : sim.takeRadio())
                std::printf("    %6.1f s  [radio] %s: %s\n", double(sim.time()), m.who.c_str(), m.text.c_str());
        }
    };
    frame = 0;
    run(shooting, 1.0f);
    check(shooting.fired(), "the street shooting was staged", double(shooting.people().size()));
    int dead = 0, down = 0;
    auto count = [&]() {
        dead = down = 0;
        for (uint32_t id : shooting.people())
            if (const Pedestrian* p = sim.pedestrians().find(id)) {
                dead += p->wounds.dead ? 1 : 0;
                down += (p->state == Pedestrian::State::Down || p->state == Pedestrian::State::Ragdoll) ? 1 : 0;
            }
    };
    count();
    check(dead >= 2, "the head shots killed at once", dead);
    check(severs >= 1, "the shotgun took a leg off", severs);
    check(crushes >= 1, "the deer rifle caved a head in", crushes);
    check(bloodEvents >= 8, "blood flew", bloodEvents);
    const Pedestrian* femoral = sim.pedestrians().find(shooting.people()[4]);
    const glm::vec3 femoralFrom = femoral ? femoral->position : glm::vec3(0.0f);
    run(shooting, 12.0f);
    count();
    check(down == 5, "everyone shot is on the ground", down);
    femoral = sim.pedestrians().find(shooting.people()[4]);
    const float crawled = femoral ? glm::length(femoral->position - femoralFrom) : 0.0f;
    check(femoral && (femoral->crawlTime > 0.5f || !femoral->wounds.conscious()), "the man with the femoral wound tried to crawl off",
          femoral ? femoral->crawlTime : 0.0);
    std::printf("    (crawled %.1f m)\n", double(crawled));
    const SceneSeverity sev = sim.sceneSeverity(shooting.centre(), 20.0f);
    std::printf("    scene: %s: %s\n", sev.levelName(), sev.summary().c_str());
    check(sev.level == SceneLevel::Gruesome, "the scene reads as gruesome", int(sev.level));
    check(sev.dismembered >= 1 && sev.dead >= 2, "with the dead and the amputation counted", sev.dead);
    run(shooting, 150.0f);
    femoral = sim.pedestrians().find(shooting.people()[4]);
    check(femoral && (femoral->wounds.dead || femoral->wounds.bleedRate() < 5.0f),
          "the femoral wound bled out (or paramedics got there first)", femoral ? femoral->wounds.bloodLost() : 0.0);
    {
        // The ones who weren't killed outright had a real chance: paramedics
        // reached them alive, stopped the bleeding and took them away.
        int saved = 0;
        for (uint32_t id : shooting.people())
            if (const Pedestrian* p = sim.pedestrians().find(id)) {
                bool treated = false;
                for (const auto& w : p->wounds.wounds)
                    treated |= w.treated;
                saved += !p->wounds.dead && treated ? 1 : 0;
                std::printf("    person %u: %s%s%s, %.1f l lost\n", id, p->wounds.dead ? "dead" : "alive", treated ? ", treated" : "",
                            p->hidden ? ", in the ambulance" : "", double(p->wounds.bloodLost()) / 1000.0);
            }
        check(saved >= 1, "paramedics saved someone who'd been shot", saved);
    }

    std::printf("The walking wounded:\n");
    sim.dropPlayerAt(sim.player().feet().x + 60.0f, sim.player().feet().z + 60.0f, sim.player().yaw());
    for (int i = 0; i < 60; ++i)
        sim.update(idle, Simulation::kStep);
    gore::GoreDemo wounded(2, frame + 1);
    run(wounded, 1.5f);
    int standing = 0, clutching = 0;
    for (size_t i = 0; i < wounded.people().size(); ++i)
        if (const Pedestrian* p = sim.pedestrians().find(wounded.people()[i])) {
            // Staggering (an active ragdoll still fighting for balance) counts as on their feet.
            const bool reeling = p->state == Pedestrian::State::Ragdoll && p->active &&
                                 p->active->mode() == motion::ActiveRagdoll::Mode::Balancing;
            const bool up = p->state != Pedestrian::State::Down && (p->state != Pedestrian::State::Ragdoll || reeling);
            standing += up ? 1 : 0;
            clutching += (up && p->wounds.clutchWound() >= 0) ? 1 : 0;
        }
    check(standing >= 3, "three of them stayed on their feet", standing);
    check(clutching >= 3, "holding their wounds", clutching);
    run(wounded, 4.0f);
    int fled = 0;
    for (uint32_t id : wounded.people())
        if (const Pedestrian* p = sim.pedestrians().find(id))
            fled += p->state == Pedestrian::State::Fleeing ? 1 : 0;
    for (uint32_t id : wounded.people())
        if (const Pedestrian* p = sim.pedestrians().find(id))
            std::printf("    person %u: state %d, injury %.2f, %s\n", id, int(p->state), double(p->injury),
                        p->wounds.canStand() ? "can stand" : "can't stand");
    check(fled >= 2, "and ran (limping) from it", fled);

    std::printf("%s\n", g_failures ? "SOME CHECKS FAILED" : "All checks passed");
    return g_failures ? 1 : 0;
}
