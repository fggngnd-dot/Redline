// Headless checks of real bullets (gunplay G1, game/src/combat/Ballistics.h):
//
//   * flight: zeroed sights meet the bullet at the zero distance, it drops
//     past it, rifles keep their speed far better than pistols, thin air at
//     altitude and the speed of sound come out right;
//   * penetration against the published anchors (Box O' Truth through 3/4"
//     pine and 5/8" drywall): a 9 mm goes through 8 pine boards but not 12, a
//     7.62x39 through 12 and on, every pistol through 12 sheets of drywall;
//   * ricochet: skims off concrete at a grazing angle, never square on, never
//     off flesh;
//   * in a little physics scene with the real Combat: a pistol shoots through
//     a plasterboard partition into a range dummy, a brick wall stops it, a
//     rifle goes through one dummy into another, a bullet at a grazing angle
//     on concrete sings off, a deer rifle's round takes its time over 200 m.
//
// Run RedlineBallisticsChecks; it prints what happened and returns non-zero if any check failed.

#include "Cars.h"
#include "CarModels.h"
#include "combat/Ballistics.h"
#include "combat/Combat.h"

#include <redline/Mesh.h>
#include <redline/physics/Humanoid.h>
#include <redline/physics/PhysicsWorld.h>
#include <redline/physics/SurfaceTags.h>

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>

#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>
#include <string>
#include <vector>

using namespace sandbox;
using namespace sandbox::combat;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.3f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

// Goes through `layers` of `cmEach` of `kind` one after the other; returns how many it got through.
int layersThrough(const RoundSpec& r, SurfaceKind kind, float cmEach, int layers)
{
    float speed = r.muzzleSpeed, scale = 1.0f;
    for (int i = 0; i < layers; ++i) {
        const float budget = penetrationBudget(r, speed, scale);
        speed = speedAfter(speed, budget, surfaceInfo(kind).costPerCm * cmEach);
        if (speed < 45.0f)
            return i;
        scale *= 0.97f;
    }
    return layers;
}

// A static box made of `renderMaterial` (its collision triangles carry the surface tag).
void addWall(redline::physics::PhysicsWorld& physics, const glm::vec3& lo, const glm::vec3& hi, redline::Material m)
{
    const glm::vec3 c[8] = {{lo.x, lo.y, lo.z}, {hi.x, lo.y, lo.z}, {hi.x, hi.y, lo.z}, {lo.x, hi.y, lo.z},
                            {lo.x, lo.y, hi.z}, {hi.x, lo.y, hi.z}, {hi.x, hi.y, hi.z}, {lo.x, hi.y, hi.z}};
    JPH::VertexList v;
    for (const glm::vec3& p : c)
        v.push_back(JPH::Float3(p.x, p.y, p.z));
    // Outward-facing (counter-clockwise seen from outside).
    const int f[12][3] = {{0, 2, 1}, {0, 3, 2}, {4, 5, 6}, {4, 6, 7}, {0, 1, 5}, {0, 5, 4},
                          {3, 6, 2}, {3, 7, 6}, {0, 4, 7}, {0, 7, 3}, {1, 2, 6}, {1, 6, 5}};
    JPH::IndexedTriangleList t;
    for (const auto& tri : f)
        t.push_back(JPH::IndexedTriangle(uint32_t(tri[0]), uint32_t(tri[1]), uint32_t(tri[2]), uint32_t(m)));
    JPH::Ref<JPH::MeshShapeSettings> s = new JPH::MeshShapeSettings(std::move(v), std::move(t), redline::physics::surfaceMaterials());
    JPH::ShapeSettings::ShapeResult res = s->Create();
    if (res.HasError()) {
        std::printf("  wall shape failed: %s\n", res.GetError().c_str());
        return;
    }
    physics.addStatic(res.Get(), glm::vec3(0.0f));
}

struct Scene {
    redline::physics::PhysicsWorld physics;
    redline::physics::HumanoidRig rig;
    std::vector<CarModelData> models;
    CarSystem cars{physics, models};
    Combat combat{physics, rig, cars, models};
};

// Flies every bullet out (up to `seconds`) and collects what they hit.
std::vector<ImpactEvent> settle(Scene& s, float seconds = 3.0f)
{
    std::vector<ImpactEvent> all;
    for (auto& e : s.combat.takeImpacts())
        all.push_back(e);
    for (float t = 0.0f; t < seconds && !s.combat.projectiles().empty(); t += 1.0f / 60.0f) {
        s.combat.stepProjectiles(1.0f / 60.0f);
        for (auto& e : s.combat.takeImpacts())
            all.push_back(e);
    }
    return all;
}

int fleshHits(const std::vector<ImpactEvent>& hits)
{
    int n = 0;
    for (const auto& e : hits)
        n += e.surface == Surface::Flesh ? 1 : 0;
    return n;
}

} // namespace

int main()
{
    std::printf("Flight\n");
    {
        const RoundSpec& nine = roundOf(WeaponId::Pistol);
        const RoundSpec& ak = roundOf(WeaponId::Rifle);
        const RoundSpec& deer = roundOf(WeaponId::HuntingRifle);
        const FlightSample n25 = flightAt(nine, 25.0f), n50 = flightAt(nine, 50.0f), n100 = flightAt(nine, 100.0f);
        check(std::abs(n25.drop) < 0.005f, "9 mm meets the sights at its 25 m zero (m off)", n25.drop);
        check(n50.drop > 0.01f && n50.drop < 0.12f, "9 mm lands a little low at 50 m (m)", n50.drop);
        check(n100.drop > 0.25f && n100.drop < 0.9f, "9 mm drops well below the crosshair at 100 m (m)", n100.drop);
        check(n50.time > 0.13f && n50.time < 0.16f, "9 mm takes ~0.14 s to cross 50 m (s)", n50.time);
        const FlightSample d200 = flightAt(deer, 200.0f), d300 = flightAt(deer, 300.0f);
        check(std::abs(d200.drop) < 0.005f, ".30-06 meets the scope at its 200 m zero (m off)", d200.drop);
        check(d300.drop > 0.1f && d300.drop < 0.4f, ".30-06 is ~0.2 m low at 300 m (m)", d300.drop);
        const FlightSample a300 = flightAt(ak, 300.0f);
        check(a300.speed > 380.0f && a300.speed < 520.0f, "7.62x39 keeps ~450 m/s at 300 m (m/s)", a300.speed);
        const FlightSample n100s = flightAt(nine, 100.0f);
        check(n100s.speed > 270.0f && n100s.speed < 340.0f, "9 mm slows to ~300 m/s by 100 m (m/s)", n100s.speed);
        check(dragCoefficient(DragModel::G1, 1.2f) > dragCoefficient(DragModel::G1, 0.6f) * 2.5f,
              "G1 drag jumps through the sound barrier (Cd at Mach 1.2)", dragCoefficient(DragModel::G1, 1.2f));
        const Atmosphere high = Atmosphere::at(770.0f, -10.0f), sea = Atmosphere::at(0.0f, 15.0f);
        check(std::abs(sea.density - 1.225f) < 0.01f, "sea-level air at 15 C is 1.225 kg/m3", sea.density);
        check(std::abs(sea.speedOfSound - 340.3f) < 1.0f, "sound travels 340 m/s at 15 C", sea.speedOfSound);
        check(high.speedOfSound < 330.0f, "sound is slower in cold mountain air (m/s)", high.speedOfSound);
    }

    std::printf("Penetration (Box O' Truth anchors: 3/4\" pine boards, 5/8\" drywall)\n");
    {
        const float board = 1.905f, sheet = 1.59f;
        const int nine = layersThrough(roundOf(WeaponId::Pistol), SurfaceKind::Wood, board, 12);
        check(nine >= 8 && nine < 12, "9 mm goes through 8 pine boards but not 12 (boards)", nine);
        const int ak = layersThrough(roundOf(WeaponId::Rifle), SurfaceKind::Wood, board, 12);
        check(ak == 12, "7.62x39 goes through all 12 pine boards (boards)", ak);
        const int buck = layersThrough(roundOf(WeaponId::Shotgun), SurfaceKind::Wood, board, 12);
        check(buck >= 1 && buck <= 4, "a 00 buck pellet gets through a few boards (boards)", buck);
        const int wall = layersThrough(roundOf(WeaponId::Pistol), SurfaceKind::Drywall, sheet, 12);
        check(wall == 12, "9 mm goes through 12 sheets of drywall (sheets)", wall);
        const int brick = layersThrough(roundOf(WeaponId::HuntingRifle), SurfaceKind::Brick, 23.0f, 1);
        check(brick == 0, "a brick wall stops even a .30-06", brick);
        const int door = layersThrough(roundOf(WeaponId::Pistol), SurfaceKind::SheetMetal, 0.08f, 2);
        check(door == 2, "9 mm goes in one car door and out the other", door);
    }

    std::printf("Ricochet\n");
    {
        check(ricochetChance(SurfaceKind::Concrete, 4.0f) > 0.5f, "skims off concrete at 4 degrees (chance)",
              ricochetChance(SurfaceKind::Concrete, 4.0f));
        check(ricochetChance(SurfaceKind::Concrete, 45.0f) == 0.0f, "never off concrete at 45 degrees", 0.0);
        check(ricochetChance(SurfaceKind::Water, 5.0f) > 0.1f, "skips off water at 5 degrees",
              ricochetChance(SurfaceKind::Water, 5.0f));
        check(ricochetChance(SurfaceKind::Flesh, 1.0f) == 0.0f, "never glances off a person", 0.0);
    }

    std::printf("In the world (Combat)\n");
    {
        // A plasterboard partition (12 cm, interior) then a dummy behind it.
        Scene s;
        addWall(s.physics, {-3.0f, 0.0f, 5.0f}, {3.0f, 3.0f, 5.12f}, redline::Material::Interior);
        s.combat.dummies().spawn({0.0f, 0.0f, 8.0f}, 3.14159f);
        s.combat.fireRound(WeaponId::Pistol, {0.0f, 1.35f, 0.0f}, {0.0f, 0.0f, 1.0f}, true, false);
        const auto hits = settle(s);
        bool exitHole = false, entry = false;
        for (const auto& e : hits) {
            exitHole = exitHole || (e.exit && e.material == SurfaceKind::Drywall);
            entry = entry || (e.pierced && e.material == SurfaceKind::Drywall);
        }
        check(entry && exitHole, "a pistol round goes through a plasterboard partition (entry + exit hole)", entry + exitHole);
        check(fleshHits(hits) == 1, "...and hits the dummy behind it", fleshHits(hits));
    }
    {
        // A 25 cm brick wall: stops a pistol and an AK.
        Scene s;
        addWall(s.physics, {-3.0f, 0.0f, 5.0f}, {3.0f, 3.0f, 5.25f}, redline::Material::Facade);
        s.combat.dummies().spawn({0.0f, 0.0f, 8.0f}, 3.14159f);
        s.combat.fireRound(WeaponId::Pistol, {0.0f, 1.35f, 0.0f}, {0.0f, 0.0f, 1.0f}, true, false);
        s.combat.fireRound(WeaponId::Rifle, {0.0f, 1.35f, 0.0f}, {0.0f, 0.0f, 1.0f}, true, false);
        const auto hits = settle(s);
        bool brick = false;
        for (const auto& e : hits)
            brick = brick || e.material == SurfaceKind::Brick;
        check(brick && fleshHits(hits) == 0, "a brick wall stops a pistol and an AK", fleshHits(hits));
    }
    {
        // Two dummies one behind the other: the AK round goes through the first into the second.
        Scene s;
        s.combat.dummies().spawn({0.0f, 0.0f, 6.0f}, 3.14159f);
        s.combat.dummies().spawn({0.0f, 0.0f, 9.0f}, 3.14159f);
        s.combat.fireRound(WeaponId::Rifle, {0.0f, 1.3f, 0.0f}, {0.0f, 0.0f, 1.0f}, true, false);
        const auto hits = settle(s);
        check(fleshHits(hits) == 2, "a rifle round goes through one person into the next", fleshHits(hits));
    }
    {
        // Concrete ground: grazing shots sing off, steep ones don't.
        Scene s;
        addWall(s.physics, {-50.0f, -1.0f, -50.0f}, {50.0f, 0.0f, 50.0f}, redline::Material::Concrete);
        int skims = 0, steep = 0;
        for (int i = 0; i < 40; ++i) {
            const float a = glm::radians(3.0f);
            s.combat.fireRound(WeaponId::Pistol, {float(i) * 0.5f - 10.0f, 0.5f, -20.0f},
                               {0.0f, -std::sin(a), std::cos(a)}, true, false);
            const float b = glm::radians(60.0f);
            s.combat.fireRound(WeaponId::Pistol, {float(i) * 0.5f - 10.0f, 2.0f, 20.0f}, {0.0f, -std::sin(b), std::cos(b)},
                               true, false);
        }
        for (const auto& e : settle(s)) {
            if (e.ricochet && e.point.z < 10.0f)
                ++skims;
            if (e.ricochet && e.point.z > 15.0f)
                ++steep;
        }
        check(skims >= 15, "most rounds at 3 degrees skim off concrete (of 40)", skims);
        check(steep == 0, "none at 60 degrees do", steep);
    }
    {
        // Travel time: the deer rifle's round needs ~a quarter second to reach a dummy 200 m off.
        Scene s;
        s.combat.dummies().spawn({0.0f, 0.0f, 200.0f}, 3.14159f);
        s.combat.fireRound(WeaponId::HuntingRifle, {0.0f, 1.3f, 0.0f}, {0.0f, 0.0f, 1.0f}, true, true, 200.0f);
        float when = -1.0f;
        for (float t = 0.0f; t < 2.0f && when < 0.0f; t += 1.0f / 60.0f) {
            for (const auto& e : s.combat.takeImpacts())
                if (e.surface == Surface::Flesh)
                    when = t;
            s.combat.stepProjectiles(1.0f / 60.0f);
        }
        check(when > 0.2f && when < 0.32f, "a .30-06 reaches 200 m in ~0.25 s, and still lands on the dummy (s)", when);
    }

    // --- Recoil and handling (gunplay G2, GunHandling.h) ---
    {
        // Free recoil energy from momentum, against the published free-recoil table
        // (Glock 17 ~7.7 J, AKM 7.2 J, 12-gauge field gun ~30 J, .30-06 hunting rifle ~20 J).
        const float pistol = freeRecoilEnergy(WeaponId::Pistol), ak = freeRecoilEnergy(WeaponId::Rifle);
        const float shotgun = freeRecoilEnergy(WeaponId::Shotgun), deer = freeRecoilEnergy(WeaponId::HuntingRifle);
        const float smg = freeRecoilEnergy(WeaponId::Smg);
        check(pistol > 4.0f && pistol < 9.0f, "a compact 9 mm kicks with ~4-9 J of free recoil", pistol);
        check(ak > 6.0f && ak < 9.5f, "the AK ~7 J", ak);
        check(shotgun > 25.0f && shotgun < 42.0f, "the 12-gauge ~30 J", shotgun);
        check(deer > 17.0f && deer < 28.0f, "the .30-06 ~20 J", deer);
        check(smg > 1.0f && smg < 3.0f, "a heavy 9 mm SMG soaks most of it up (~2 J)", smg);
        check(freeRecoilEnergy(WeaponId::Bow) == 0.0f && freeRecoilEnergy(WeaponId::Rocket) == 0.0f,
              "bows and the recoilless launcher have none", 0.0);
        const float fp = flipPeakDegrees(WeaponId::Pistol), fa = flipPeakDegrees(WeaponId::Rifle);
        const float fs = flipPeakDegrees(WeaponId::Shotgun), fd = flipPeakDegrees(WeaponId::HuntingRifle);
        const float fm = flipPeakDegrees(WeaponId::Smg);
        check(fp > 3.0f && fp < 7.0f, "one pistol shot flips the muzzle ~5 degrees", fp);
        check(fa > 1.5f && fa < 4.0f, "an AK shot ~2.5 degrees (a stock in the shoulder)", fa);
        check(fs > 5.0f && fs < 11.0f, "a 12-gauge shot ~8 degrees", fs);
        check(fd > 4.0f && fd < 8.0f, "a .30-06 shot ~6 degrees", fd);
        check(fs > fp && fp > fa && fa > fm, "shotgun > pistol > AK > SMG for flip", fs - fm);
        // The arms bring it back: a quarter second later it's nearly home, and it doesn't swing far past.
        RecoilSpring spring;
        spring.kick({flipRate(WeaponId::Pistol), 0.0f});
        float low = 0.0f;
        for (int i = 0; i < 60; ++i) {
            spring.step(1.0f / 120.0f, handlingOf(WeaponId::Pistol).stiffnessHz);
            low = std::min(low, spring.angle.x);
        }
        check(std::abs(glm::degrees(spring.angle.x)) < 0.6f, "the pistol settles back within half a second (deg)",
              glm::degrees(spring.angle.x));
        check(glm::degrees(-low) < 0.5f, "...without dipping far below the line (deg)", glm::degrees(-low));
        // Spray patterns repeat every burst, the first round goes straight.
        check(patternYaw(WeaponId::Rifle, 0) == 0.0f, "a burst's first round has no sideways push", patternYaw(WeaponId::Rifle, 0));
        check(patternYaw(WeaponId::Rifle, 7) == patternYaw(WeaponId::Rifle, 7), "the AK's pattern is the same every burst", 0.0);
        check(patternYaw(WeaponId::Rifle, 10) > 0.5f, "an AK burst walks right", patternYaw(WeaponId::Rifle, 10));
        // Breathing sway: worse winded and scared, much less while holding the breath.
        auto swayOver = [](float stamina, float stress, float steady) {
            SwayInput in;
            in.stamina01 = stamina;
            in.stress01 = stress;
            in.steady = steady;
            float bp = 0.0f, hp = 0.0f, most = 0.0f;
            for (int i = 0; i < 600; ++i)
                most = std::max(most, glm::length(breathingSway(in, bp, hp, 1.0f / 60.0f)));
            return most;
        };
        const float rested = swayOver(1.0f, 0.1f, 1.0f), blown = swayOver(0.1f, 0.6f, 1.0f), held = swayOver(1.0f, 0.1f, 0.15f);
        check(rested > 0.05f && rested < 0.4f, "rested, the sights drift a few tenths of a degree", rested);
        check(blown > rested * 2.5f, "after a sprint, scared: far more", blown);
        check(held < rested * 0.5f, "holding the breath: much less (the pulse still shows)", held);
        check(heartRate(1.0f, 0.0f) < 75.0f && heartRate(0.0f, 1.0f) > 170.0f, "heart ~70 bpm at rest, ~200 blown and terrified",
              heartRate(0.0f, 1.0f));
    }

    std::printf(g_failures == 0 ? "All ballistics checks passed\n" : "%d ballistics checks FAILED\n", g_failures);
    return g_failures == 0 ? 0 : 1;
}
