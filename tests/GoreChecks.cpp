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

#include "Player.h"
#include "Simulation.h"
#include "World.h"
#include "damage/Scene.h"
#include "damage/Wounds.h"
#include "ClothSim.h"
#include "HumanBody.h"
#include "HumanDetail.h"
#include "gore/BodyGore.h"
#include "gore/GoreDemo.h"
#include "gore/GoreSettings.h"
#include "motion/ActiveRagdoll.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>
#include <memory>
#include <string>
#include <vector>

using namespace sandbox;
using namespace sandbox::damage;
using namespace redline::physics;
using R = HitOutcome::Reaction;

namespace {

// A person's dice from a number (splitmix64): the shooting scenes give their lines seeds of their own.
uint32_t mixSeed(uint64_t x)
{
    x += 0x9E3779B97F4A7C15ull;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
    return uint32_t(x ^ (x >> 31));
}

// The double tap: lines of six, and the share still up a second later that it must land in.
// The double tap is judged over 80 lines of six (480 people, about a minute). The limits come from 1,200 people on
// this spot (GORE_SAMPLE=200, 12-28): 85.8% still up a second later, a line's count spreading by 0.84 of six, so an
// average over 80 lines spreads by about 1.6 points; the band is that average +-4.5 of those spreads, both on the
// shut-schools build and with REDLINE_NO_SHUT_SCHOOLS=1.
constexpr int kDoubleTapLines = 80;
constexpr double kDoubleTapUpMin = 0.78, kDoubleTapUpMax = 0.93;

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
            std::printf("    at 1.5 s: person %u state %d%s, clutching %d\n", p->id, int(p->state), reeling ? " (reeling)" : "",
                        int(p->wounds.clutchWound() >= 0));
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

    // vvslov's playtest: people shot with a handgun "died instantly, or at
    // least crumpled instantly". Real people mostly don't: one round to the
    // body rocks them, they clutch it and run; the bad ones drop a few
    // seconds later; two or three quick hits put most of them down.
    std::printf("Shot with a handgun:\n");
    // Every line stands on the same dry street (the one the movement checks walk), the last line taken away first.
    // It used to be wherever Teo had got to, 70 to 200 m further on each time: by the double tap that was the lake's
    // shallows at Navel Pier (Teo 1.6 m under the waterline), where people wading stay up far more often. And
    // `luck` is the line's own dice: who gets which wound and how they take it is drawn from each person's seed,
    // which came from their id, so anything that spawned one more or one fewer person anywhere in town before this
    // (a crossing guard, a school bus) dealt a different hand here (PR 381: 11 of 12 up after a double tap against
    // main's 8, on the same spot, every run).
    std::vector<uint32_t> lined;
    auto lineUp = [&](int count, uint64_t luck) {
        for (uint32_t id : lined)
            sim.pedestrians().remove(id);
        lined.clear();
        sim.dropPlayerAt(-64.0f, -50.0f, 3.14159265f);
        for (int i = 0; i < 60; ++i)
            sim.update(idle, Simulation::kStep);
        std::vector<uint32_t> ids;
        PedestrianSystem& peds = sim.pedestrians();
        const glm::vec3 feet = sim.player().feet();
        const float yaw = sim.player().yaw();
        const glm::vec3 fwd{std::sin(yaw), 0.0f, std::cos(yaw)};
        const glm::vec3 across{std::cos(yaw), 0.0f, -std::sin(yaw)};
        for (int i = 0; i < count; ++i) {
            glm::vec3 at = feet + fwd * 6.0f + across * ((float(i) - float(count - 1) * 0.5f) * 2.2f);
            at.y = peds.groundHeight(sim.world(), {at.x, at.z});
            const uint32_t id = peds.spawnStaff(at, yaw + 3.14159265f, 2 + i * 3);
            if (Pedestrian* p = peds.find(id)) {
                p->stationed = false;
                p->keep = true;
                p->seed = mixSeed(luck * 1000003ull + uint64_t(i));
            }
            ids.push_back(id);
        }
        for (int i = 0; i < 30; ++i)
            sim.update(idle, Simulation::kStep);
        lined = ids;
        return ids;
    };
    auto fireAt = [&](uint32_t id, int bone, glm::vec3 local, float energy, float push) {
        PedestrianSystem& peds = sim.pedestrians();
        Pedestrian* p = peds.find(id);
        if (!p)
            return;
        const BoneTransform& t = p->bones[size_t(bone)];
        const glm::vec3 at = t.position + t.rotation * local;
        const glm::vec3 shooter = sim.player().feet() + glm::vec3(0.0f, 1.45f, 0.0f);
        const glm::vec3 dir = glm::normalize(at - shooter);
        peds.wound(*p, bone, Cause::Bullet, energy, dir * push, at);
    };
    auto isUp = [&](uint32_t id) {
        const Pedestrian* p = sim.pedestrians().find(id);
        if (!p || p->wounds.dead)
            return false;
        const bool reeling = p->state == Pedestrian::State::Ragdoll && p->active &&
                             p->active->mode() == motion::ActiveRagdoll::Mode::Balancing;
        return p->state != Pedestrian::State::Down && (p->state != Pedestrian::State::Ragdoll || reeling) &&
               p->state != Pedestrian::State::GettingUp;
    };
    auto stepFor = [&](float seconds) {
        for (int i = 0; i < int(seconds * 60.0f); ++i)
            sim.update(idle, Simulation::kStep);
    };
    {
        // One 9 mm round each, centre mass (chest and belly, a spread of points), 3 groups of 6.
        int shot = 0, upAfterHalf = 0, upAfterTwo = 0, deadAtOnce = 0, fadingDown = 0, fading = 0;
        const glm::vec3 points[] = {{0.0f, 0.1f, 0.12f}, {0.05f, 0.12f, 0.12f}, {-0.08f, 0.08f, 0.12f},
                                    {0.03f, 0.05f, 0.13f}, {-0.04f, 0.14f, 0.11f}, {0.09f, 0.03f, 0.12f}};
        for (int g = 0; g < 3; ++g) {
            const std::vector<uint32_t> ids = lineUp(6, 0x51070ull + uint64_t(g));
            std::vector<bool> willFade(ids.size(), false);
            for (size_t i = 0; i < ids.size(); ++i) {
                fireAt(ids[i], (i + size_t(g)) % 3 == 2 ? Spine : Chest, points[(i + size_t(g) * 2) % 6], 1.0f, 22.0f);
                if (const Pedestrian* p = sim.pedestrians().find(ids[i])) {
                    ++shot;
                    deadAtOnce += p->wounds.dead ? 1 : 0;
                    willFade[i] = p->wounds.legsGiveIn > 0.0f;
                }
            }
            stepFor(0.5f);
            for (uint32_t id : ids)
                upAfterHalf += isUp(id) ? 1 : 0;
            stepFor(1.5f);
            for (uint32_t id : ids)
                upAfterTwo += isUp(id) ? 1 : 0;
            stepFor(14.0f);
            for (size_t i = 0; i < ids.size(); ++i)
                if (willFade[i]) {
                    ++fading;
                    fadingDown += isUp(ids[i]) ? 0 : 1;
                }
        }
        std::printf("    %d shot once: %d dead at once, %d on their feet after 0.5 s, %d after 2 s; %d of %d with a "
                    "fatal-in-time wound went down within 16 s\n",
                    shot, deadAtOnce, upAfterHalf, upAfterTwo, fadingDown, fading);
        check(shot >= 15, "people lined up and shot once in the body", shot);
        check(deadAtOnce == 0, "nobody shot once in the body died on the spot", deadAtOnce);
        check(upAfterHalf * 10 >= shot * 6, "most stayed on their feet (reeling) half a second later", upAfterHalf);
        check(upAfterTwo * 2 >= shot, "at least half were still up two seconds later", upAfterTwo);
        check(fading >= 1 && fadingDown == fading, "the ones hit in the heart or lungs went down a few seconds later", fadingDown);
    }
    {
        // A double tap (two rounds 0.3 s apart): plenty go down, but not everyone at once. Judged over many lines of
        // six with dice of their own (see lineUp), on one spot, so that a change elsewhere in town can't deal a
        // luckier or unluckier hand: one line of twelve swung between 6 and 11 still standing on luck alone.
        const glm::vec3 first[] = {{0.0f, 0.1f, 0.12f}, {0.05f, 0.12f, 0.12f}, {-0.08f, 0.08f, 0.12f},
                                   {0.03f, 0.05f, 0.13f}, {-0.04f, 0.14f, 0.11f}, {0.09f, 0.03f, 0.12f}};
        auto doubleTap = [&](int groups, uint64_t luck0, bool print) {
            int up = 0, total = 0;
            for (int g = 0; g < groups; ++g) {
                const std::vector<uint32_t> ids = lineUp(6, luck0 + uint64_t(g));
                for (int k = 0; k < 2; ++k) {
                    for (size_t i = 0; i < ids.size(); ++i)
                        fireAt(ids[i], k == 0 ? Chest : Spine, first[(i + size_t(g) * 3 + size_t(k)) % 6], 1.0f, 22.0f);
                    stepFor(0.3f);
                }
                stepFor(0.7f);
                int upHere = 0;
                for (uint32_t id : ids)
                    upHere += isUp(id) ? 1 : 0;
                if (print || std::getenv("GORE_LINES"))
                    std::printf("    line %d: %d of 6 up (Teo at %.1f %.1f %.1f)\n", g, upHere, double(sim.player().feet().x), double(sim.player().feet().y),
                                double(sim.player().feet().z));
                up += upHere;
                total += int(ids.size());
            }
            return std::pair<int, int>(up, total);
        };
        if (const char* n = std::getenv("GORE_SAMPLE")) { // (how the share standing spreads over many lines)
            const auto [up, total] = doubleTap(std::atoi(n), 0x5A3B1Eull, true);
            std::printf("    sample: %d of %d up (%.1f%%)\n", up, total, 100.0 * up / std::max(total, 1));
        }
        const auto [up, total] = doubleTap(kDoubleTapLines, 0xD0B1E7A9ull, false);
        const double share = double(up) / double(std::max(total, 1));
        std::printf("    double tap: %d of %d still on their feet a second later (%.0f%%)\n", up, total, 100.0 * share);
        check(share >= kDoubleTapUpMin && share <= kDoubleTapUpMax, "a double tap drops some and leaves others reeling (share up)", share);
    }
    {
        // Three rounds in a second: most go down.
        const std::vector<uint32_t> ids = lineUp(6, 0x3A0F5ull);
        for (int k = 0; k < 3; ++k) {
            for (size_t i = 0; i < ids.size(); ++i)
                fireAt(ids[i], Chest, {0.04f * float(int(i) - 2), 0.06f + 0.03f * float(k), 0.12f}, 1.0f, 22.0f);
            stepFor(0.35f);
        }
        stepFor(1.5f);
        int down = 0;
        for (uint32_t id : ids)
            down += isUp(id) ? 0 : 1;
        check(down >= 4, "three quick rounds put most of them down", down);
    }

    // vvslov's playtest: "every shot kept staggering me and making me fall
    // until i died". Teo under steady police fire (four officers' worth: a hit
    // every 0.4 s, a third of them in the legs or head) must keep his feet
    // most of the time and never be pinned on the ground.
    std::printf("Teo under police fire:\n");
    {
        // (Where this has always run: it was 300 m back from wherever the shooting lines had got to.)
        sim.dropPlayerAt(1402.5f, -249.1f, sim.player().yaw());
        for (int i = 0; i < 90; ++i)
            sim.update(idle, Simulation::kStep);
        Player& teo = sim.player();
        float onFeet = 0.0f, longestDown = 0.0f, downRun = 0.0f, t = 0.0f, nextShot = 0.0f;
        int shots = 0, staggers = 0;
        while (t < 12.0f) {
            if (t >= nextShot) {
                nextShot += 0.4f;
                motion::Hit h;
                h.kind = motion::Hit::Kind::Bullet;
                const int zone = (shots * 7) % 10 < 1 ? 0 : (shots * 7) % 10 < 7 ? 1 : 3; // head, body, legs
                h.bone = zone == 0 ? Head : zone == 1 ? Chest : ThighL;
                const float yaw = teo.yaw();
                h.impulse = glm::vec3(-std::sin(yaw), 0.0f, -std::cos(yaw)) * 15.0f;
                h.severity = 0.15f;
                staggers += teo.shot(h, zone != 1) ? 1 : 0;
                ++shots;
            }
            sim.update(idle, Simulation::kStep);
            t += Simulation::kStep;
            const bool up = teo.state() == Player::State::OnFoot ||
                            (teo.state() == Player::State::Ragdoll &&
                             teo.activeRagdoll().mode() == motion::ActiveRagdoll::Mode::Balancing);
            onFeet += up ? Simulation::kStep : 0.0f;
            downRun = up ? 0.0f : downRun + Simulation::kStep;
            longestDown = std::max(longestDown, downRun);
        }
        std::printf("    %d hits, %d staggers, on his feet %.0f%% of the time, longest on the ground %.1f s\n", shots, staggers,
                    double(onFeet / t * 100.0f), double(longestDown));
        check(staggers <= 6, "most hits only made him flinch", staggers);
        check(onFeet / t > 0.75f, "he stayed on his feet (able to shoot back or run) most of the time", onFeet / t * 100.0f);
        check(longestDown < 4.0f, "and was never pinned down by the hits", longestDown);
    }


    std::printf("A limb comes off a dressed body cleanly (moving clothes included):\n");
    {
        // Teo in jeans, a tee and a bomber, with the moving-clothes bones baked
        // in as the crowd has them. Cut off the left shin and the right forearm,
        // move those pieces a metre and a half away and skin it: no triangle
        // that is kept may stretch (the 12-23 tower playtest showed sleeves and
        // jeans drawn as long tubes from the body to the flying limb).
        redline::TextureLibrary lib;
        registerHumanTextures(lib); // (the garments' fabric layers: without them nothing is worn)
        redline::SkinnedMeshData body;
        ClothRig clothRig;
        ClothBones clothBones;
        std::string error;
        bool loaded = false, baked = false;
        // The first of Shy Town's people whose clothes move (most do).
        for (size_t i = 0; i < pedLooks().size() && !baked; ++i) {
            body = {};
            const redline::physics::HumanoidRig rig(1.60f + 0.07f * float(pedLooks()[i].rig), 72.0f);
            loaded = loadHumanBody(rig, pedLooks()[i].look, body, &error, nullptr, nullptr, &clothRig);
            baked = loaded && bakeClothBones(clothRig, body, clothBones);
        }
        if (!loaded)
            std::printf("    %s\n", error.c_str());
        check(loaded && baked, "dressed body loads with moving-clothes bones", double(clothBones.bones.size()));
        if (loaded && baked) {
            Pedestrian p;
            p.wounds.severed = uint16_t((1u << ShinL) | (1u << ForeArmR));
            const redline::Bounds& bb = body.bindPose.bounds;
            const float tall = bb.max.y - bb.min.y;
            const glm::vec3 away(tall * 0.85f, tall * 0.2f, 0.0f); // ~1.5 m in a 1.8 m body's units
            auto pose = [&](const redline::SkinnedMeshData& skin) {
                std::vector<glm::mat4> m(skin.inverseBind.size());
                for (size_t b = 0; b < m.size(); ++b) {
                    m[b] = glm::inverse(skin.inverseBind[b]);
                    if (b < size_t(redline::anim::kSkeletonBones)) {
                        const int c = redline::anim::coreBoneOf(int(b));
                        if (damage::isBelow(c, ShinL) || damage::isBelow(c, ForeArmR))
                            m[b] = glm::translate(glm::mat4(1.0f), away) * m[b];
                    }
                }
                for (const ClothBones::Bone& cb : clothBones.bones)
                    m[cb.index] = m[cb.base]; // the clothes at rest ride their body bones
                return m;
            };
            auto worstStretch = [&](const redline::SkinnedMeshData& skin, int& moved) {
                std::vector<redline::Vertex> v;
                redline::Bounds bounds;
                redline::skinVertices(skin, pose(skin), v, bounds);
                float worst = 0.0f;
                const auto& idx = skin.bindPose.indices;
                const auto& rest = skin.bindPose.vertices;
                for (size_t t = 0; t + 2 < idx.size(); t += 3)
                    for (int e = 0; e < 3; ++e) {
                        const uint32_t a = idx[t + size_t(e)], b = idx[t + size_t((e + 1) % 3)];
                        const float grow = glm::length(v[a].position - v[b].position) - glm::length(rest[a].position - rest[b].position);
                        worst = std::max(worst, grow);
                    }
                moved = 0;
                for (size_t i = 0; i < v.size(); ++i)
                    moved += glm::length(v[i].position - rest[i].position) > glm::length(away) * 0.5f ? 1 : 0;
                return worst / tall * 1.8f; // metres on a 1.8 m person
            };
            redline::SkinnedMeshData cut;
            gore::BodyGore::cutBody(p, body, &clothBones, cut);
            int moved = 0;
            const float stretch = worstStretch(cut, moved);
            check(stretch < 0.03f, "no kept triangle stretches more than 3 cm (metres)", stretch);
            check(moved > 200, "the shin and forearm (with their sleeve and jeans) did come away (vertices)", moved);
            check(cut.bindPose.indices.size() < body.bindPose.indices.size(), "triangles across the cuts were removed",
                  double(body.bindPose.indices.size() - cut.bindPose.indices.size()) / 3.0);
            // One limb, then a second: the same cut skin is re-cut in place, so
            // the crowd must see the key change and make its mesh again (on the
            // tower floor it kept the first cut's triangles: long stretched tubes).
            gore::BodyGore bg;
            Pedestrian q;
            q.wounds.severed = uint16_t(1u << ShinL);
            const redline::SkinnedMeshData* first = &bg.skinFor(q, body, true, &clothBones);
            const size_t firstTris = first->bindPose.indices.size();
            const uint32_t firstKey = gore::BodyGore::cutKey(q);
            const std::vector<uint32_t> firstIndices = first->bindPose.indices;
            q.wounds.severed = p.wounds.severed;
            const redline::SkinnedMeshData* second = &bg.skinFor(q, body, true, &clothBones);
            check(second == first && second->bindPose.indices.size() < firstTris && gore::BodyGore::cutKey(q) != firstKey,
                  "a second limb re-cuts the skin with fewer triangles and a new cut key (triangles)",
                  double(firstTris - second->bindPose.indices.size()) / 3.0);
            int movedTwice = 0;
            check(worstStretch(*second, movedTwice) < 0.03f && movedTwice == moved, "and that re-cut skin is as clean as one cut at once",
                  movedTwice);
            redline::SkinnedMeshData stale = *second;
            stale.bindPose.indices = firstIndices; // what the crowd drew before: the first cut's triangles
            int movedStale = 0;
            const float staleStretch = worstStretch(stale, movedStale);
            std::printf("    (drawn with the first cut's triangles, as before the fix: worst stretch %.2f m)\n", double(staleStretch));
            check(staleStretch > 0.5f, "which is what stretched the arm on the tower floor", staleStretch);
        }
    }

    std::printf("%s\n", g_failures ? "SOME CHECKS FAILED" : "All checks passed");
    return g_failures ? 1 : 0;
}
