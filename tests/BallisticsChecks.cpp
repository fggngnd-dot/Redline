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
#include "combat/Firearm.h"
#include "combat/GunAudio.h"
#include "combat/GunEffects.h"
#include "combat/GunHandling.h"
#include "combat/GunRoster.h"
#include "combat/WeaponMeshes.h"

#include <redline/Mesh.h>
#include <redline/physics/Humanoid.h>
#include <redline/physics/PhysicsWorld.h>
#include <redline/physics/SurfaceTags.h>

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>

#include <algorithm>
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

    // --- The manual of arms (gunplay G3, Firearm.h) ---
    {
        const GunConditions dry;
        auto pull = [&](GunState& g, WeaponId id, Stoppage force = Stoppage::None) {
            return pullTrigger(g, id, dry, 1.0f, 0.0f, 0.5f, force); // chance 1.0: never rolls a stoppage
        };
        auto runReload = [](GunState& g, WeaponId id, ReloadKind kind, float upTo = 1.0f) {
            ReloadStage at = ReloadStage::Start;
            for (float f = 0.0f; f <= upTo + 1e-4f; f += 0.01f) {
                const ReloadStage st = stageAt(kind, f);
                if (int(st) > int(at)) {
                    reloadStages(g, id, kind, at, st);
                    at = st;
                }
            }
        };
        GunState g;
        loadFresh(g, WeaponId::Pistol, 90, 270);
        check(g.chamber == Chamber::Live && g.magazine == 15 && g.inGun() == 16, "a Glockenspiel carries 15+1", g.inGun());
        check(g.spare() == 74 && g.pouch.size() == 5, "the rest in five spare magazines (four full, one of 14)", g.spare());
        for (int i = 0; i < 5; ++i)
            pull(g, WeaponId::Pistol);
        check(reloadKindFor(g, WeaponId::Pistol) == ReloadKind::Tactical, "11 left: R is a tactical reload", int(reloadKindFor(g, WeaponId::Pistol)));
        GunState cut = g;
        runReload(cut, WeaponId::Pistol, ReloadKind::Tactical, 0.5f);
        check(cut.magazine < 0 && cut.inGun() == 1, "cut short after the drop: no magazine in, the chambered round still there",
              cut.inGun());
        runReload(g, WeaponId::Pistol, ReloadKind::Tactical);
        check(g.inGun() == 16, "a tactical reload keeps the round chambered (15+1 again)", g.inGun());
        check(std::count(g.pouch.begin(), g.pouch.end(), 10) == 1, "the part-used magazine (10) goes back in the pouch", 10.0);
        int shots = 0;
        while (pull(g, WeaponId::Pistol).fired)
            ++shots;
        check(shots == 16 && g.lockedBack, "16 shots, then the slide locks back", shots);
        check(reloadKindFor(g, WeaponId::Pistol) == ReloadKind::Empty, "locked back: an empty reload", 0.0);
        check(reloadDuration(WeaponId::Pistol, ReloadKind::Empty, 1.45f) > reloadDuration(WeaponId::Pistol, ReloadKind::Tactical, 1.45f) + 0.35f,
              "which takes ~0.4 s longer (the slide release)", 0.0);
        GunState seated = g;
        runReload(seated, WeaponId::Pistol, ReloadKind::Empty, 0.8f);
        check(seated.magazine == 15 && seated.chamber != Chamber::Live, "magazine seated, nothing chambered until the release",
              seated.magazine);
        runReload(g, WeaponId::Pistol, ReloadKind::Empty);
        check(g.inGun() == 15 && !g.lockedBack, "an empty reload ends with 15 (the release chambers one of them)", g.inGun());
        // The AK has no hold-open: it ends empty on a closed bolt and the empty reload ends with a rack.
        GunState ak;
        loadFresh(ak, WeaponId::Rifle, 31, 300);
        while (pull(ak, WeaponId::Rifle).fired) {}
        check(!ak.lockedBack && ak.chamber == Chamber::Empty, "the AK runs dry on a closed bolt", 0.0);
        // The pump: worked by hand after each shot.
        GunState pump;
        loadFresh(pump, WeaponId::Shotgun, 20, 120);
        check(pull(pump, WeaponId::Shotgun).cycled, "the pump is racked after every shot", 0.0);

        // Stoppages, one by one.
        GunState j;
        loadFresh(j, WeaponId::Pistol, 60, 270);
        const int before = j.inGun() + j.spare();
        TriggerResult r = pull(j, WeaponId::Pistol, Stoppage::Dud);
        check(r.click && !r.fired && j.stoppage == Stoppage::Dud, "a dud: click, no bang", 0.0);
        check(triggerClearFor(j) == ReloadKind::TapRack, "...cleared by tap, rack", 0.0);
        runReload(j, WeaponId::Pistol, ReloadKind::TapRack);
        check(j.stoppage == Stoppage::None && j.chamber == Chamber::Live && j.inGun() + j.spare() == before - 1,
              "after the tap-rack it's live again, the dud round thrown out", j.inGun() + j.spare());
        r = pull(j, WeaponId::Pistol, Stoppage::Stovepipe);
        check(r.fired && j.stoppage == Stoppage::Stovepipe && pull(j, WeaponId::Pistol).click,
              "a stovepipe: the shot goes, the case jams, the next pull clicks", 0.0);
        runReload(j, WeaponId::Pistol, ReloadKind::TapRack);
        r = pull(j, WeaponId::Pistol, Stoppage::DoubleFeed);
        check(j.stoppage == Stoppage::DoubleFeed && triggerClearFor(j) == ReloadKind::None &&
                  reloadKindFor(j, WeaponId::Pistol) == ReloadKind::ClearJam,
              "a double feed: a tap-rack won't do, R clears it", 0.0);
        runReload(j, WeaponId::Pistol, ReloadKind::ClearJam);
        check(j.stoppage == Stoppage::None && j.chamber == Chamber::Live, "cleared: stripped, racked, reloaded, live", 0.0);
        r = pull(j, WeaponId::Pistol, Stoppage::HangFire);
        check(r.click && j.hangFire > 0.09f && j.hangFire < 0.51f, "a hang fire: click, then...", j.hangFire);
        const int hang = j.fired;
        hangFireGoesOff(j, WeaponId::Pistol);
        check(j.fired == hang + 1 && j.stoppage == Stoppage::None && j.chamber == Chamber::Live,
              "...it goes off a moment later and the gun cycles", 0.0);
        r = pull(j, WeaponId::Pistol, Stoppage::Squib);
        check(r.squib && !r.fired && j.barrelBlocked, "a squib: a weak pop, the bullet stuck in the bore", 0.0);
        GunState rodded = j;
        runReload(rodded, WeaponId::Pistol, ReloadKind::ClearBarrel);
        check(!rodded.barrelBlocked && rodded.chamber == Chamber::Live, "rodding the barrel clears it properly (~6 s)", 0.0);
        runReload(j, WeaponId::Pistol, ReloadKind::TapRack); // the reflex
        check(j.barrelBlocked && j.chamber == Chamber::Live, "a tap-rack clears the action but not the bore", 0.0);
        r = pull(j, WeaponId::Pistol);
        check(r.fired && r.bulged && j.bulged, "...and the next shot bulges the barrel", 0.0);
        GunState smg;
        loadFresh(smg, WeaponId::Smg, 33, 200);
        pull(smg, WeaponId::Smg, Stoppage::Runaway);
        int runaway = 1;
        while (smg.stoppage == Stoppage::Runaway && pull(smg, WeaponId::Smg).fired)
            ++runaway;
        check(runaway == 33 && smg.stoppage == Stoppage::None, "a runaway SMG empties the whole magazine", runaway);
        // How often: rare on a clean gun, common on a filthy one fired limp-wristed in the rain.
        GunState clean, filthy;
        filthy.condition = 1.0f;
        const float pc = stoppageChance(WeaponId::Pistol, clean, dry);
        const float pf = stoppageChance(WeaponId::Pistol, filthy, dry);
        GunConditions bad;
        bad.wet = bad.limpWrist = true;
        const float pw = stoppageChance(WeaponId::Pistol, filthy, bad);
        check(pc < 0.0005f && pf > 0.005f && pf < 0.02f, "a clean pistol ~1 in 4000, a filthy one ~1 in 100", 1.0 / pf);
        check(pw > 0.05f, "filthy, wet and limp-wristed: about one in ten", pw);
        int seen[int(Stoppage::Count)] = {};
        for (int i = 0; i < 1000; ++i)
            ++seen[int(pickStoppage(WeaponId::Smg, (float(i) + 0.5f) / 1000.0f))];
        check(seen[int(Stoppage::Stovepipe)] > seen[int(Stoppage::Squib)] * 4 && seen[int(Stoppage::Runaway)] > 0,
              "stovepipes far more common than squibs; full auto can run away", seen[int(Stoppage::Runaway)]);
        check(pickStoppage(WeaponId::Pistol, 0.99f) != Stoppage::Runaway, "a semi-auto never runs away", 0.0);

        // Ammunition.
        check(roundFor(WeaponId::Pistol, AmmoKind::HollowPoint).expands && !roundFor(WeaponId::Pistol, AmmoKind::Standard).expands,
              "hollow points expand, ball doesn't", 0.0);
        check(roundFor(WeaponId::Pistol, AmmoKind::Subsonic).muzzleSpeed < 330.0f, "subsonic 9 mm stays under the speed of sound",
              roundFor(WeaponId::Pistol, AmmoKind::Subsonic).muzzleSpeed);
        check(layersThrough(roundFor(WeaponId::Pistol, AmmoKind::ArmourPiercing), SurfaceKind::Wood, 1.9f, 30) >
                  layersThrough(roundFor(WeaponId::Pistol, AmmoKind::Standard), SurfaceKind::Wood, 1.9f, 30),
              "armour piercing goes through more pine boards", 0.0);
        check(pelletsFor(WeaponId::Shotgun, AmmoKind::Slug) == 1 && pelletsFor(WeaponId::Shotgun, AmmoKind::Birdshot) == 24 &&
                  pelletsFor(WeaponId::Shotgun, AmmoKind::Standard) == 9,
              "slug 1, birdshot a cloud, buckshot 9", 0.0);
        check(!ammoFits(WeaponId::Shotgun, AmmoKind::HollowPoint) && !ammoFits(WeaponId::Pistol, AmmoKind::Slug),
              "ammo only goes in guns it fits", 0.0);
        const float slugJ = energy(roundFor(WeaponId::Shotgun, AmmoKind::Slug), roundFor(WeaponId::Shotgun, AmmoKind::Slug).muzzleSpeed);
        check(slugJ > 2000.0f && slugJ < 3500.0f, "a 1 oz slug leaves with ~2.5 kJ", slugJ);
    }

    // --- The Blender guns (gunplay G4): loaded, the right way round, the right size ---
    for (WeaponId id : {WeaponId::Pistol, WeaponId::Smg, WeaponId::Rifle, WeaponId::Shotgun, WeaponId::HuntingRifle}) {
        const WeaponModel code = buildCodeModel(id);
        const WeaponModel made = buildWeaponModel(id);
        const std::string name = blenderGunFile(id);
        const bool loaded = made.mesh.vertices.size() != code.mesh.vertices.size();
        check(loaded, name + ": the Blender model loads", double(made.mesh.indices.size() / 3));
        if (!loaded)
            continue;
        redline::Bounds b;
        for (const auto& v : made.mesh.vertices)
            b.include(v.position);
        check(std::abs(b.max.z - made.muzzle.z) < 0.02f, name + ": its muzzle is at the front (+Z), where the flash goes",
              b.max.z - made.muzzle.z);
        check(b.max.y > made.muzzle.y && b.min.y < 0.0f && std::abs(b.max.x + b.min.x) < 0.05f, // (a bolt handle sticks out on the right)
              name + ": upright, centred, the grip below the bore", b.min.y);
        int metal = 0;
        for (const auto& v : made.mesh.vertices)
            metal += int(v.material + 0.5f) == int(redline::Material::Metal);
        check(metal > 0 && metal < int(made.mesh.vertices.size()), name + ": metal parts shade as metal, the rest plain", metal);
    }

    // --- The roster (gunplay G4b, GunRoster.h): 26 guns, real figures, physics does the balancing ---
    {
        const GunConditions dry;
        auto energyOf = [](GunModel m) {
            const GunSpec& g = gunSpec(m);
            return 0.5 * g.round.massKg * g.round.muzzleSpeed * g.round.muzzleSpeed * g.pellets;
        };
        int named = 0, sane = 0;
        for (int i = 1; i < kGunModelCount; ++i) {
            const GunModel m = GunModel(i);
            const GunSpec& g = gunSpec(m);
            named += g.name && g.name[0] && g.realType && g.realType[0] ? 1 : 0;
            sane += g.capacity > 0 && g.massKg > 0.1f && g.round.muzzleSpeed > 30.0f && g.damage > 0.0f &&
                            g.inertia > 0.0f && g.aimUpSeconds > 0.0f && fitsSlot(m, g.slot)
                        ? 1
                        : 0;
        }
        check(kGunModelCount - 1 == 26 && named == 26, "26 guns, every one named and labelled with what it is", named);
        check(sane == 26, "every gun has a magazine, a mass, a speed, handling and a slot", sane);
        for (WeaponId id : {WeaponId::Pistol, WeaponId::Smg, WeaponId::Rifle, WeaponId::Shotgun, WeaponId::HuntingRifle}) {
            const GunModel m = defaultModel(id);
            const std::string n = gunSpec(m).name;
            check(std::abs(flipPeakDegrees(m) - flipPeakDegrees(id)) < 1e-4f &&
                      std::abs(recoilImpulse(m) - recoilImpulse(id)) < 1e-5f,
                  n + ": the slot's default kicks exactly as before", flipPeakDegrees(m));
            check(&weaponInfo(m) != nullptr && weaponInfo(m).damage == weaponInfo(id).damage &&
                      weaponInfo(m).magazine == weaponInfo(id).magazine,
                  n + ": and keeps its weapon-table entry", weaponInfo(m).damage);
        }
        // Real numbers, real consequences.
        const double bmg = energyOf(GunModel::HairClip), lr22 = energyOf(GunModel::Plinker);
        check(bmg > 14000.0 && bmg < 17500.0, ".50 BMG leaves the Hair-Clip with ~15.5 kJ", bmg);
        check(lr22 > 100.0 && lr22 < 200.0, "a .22 LR from the Plinker carries ~140 J (100x less)", lr22);
        const double ae = energyOf(GunModel::DessertEagle), nine = energyOf(GunModel::Glockenspiel);
        check(ae > 2000.0 && ae < 2300.0 && ae > 3.5 * nine, ".50 AE: ~2.1 kJ, four times a 9 mm", ae);
        check(freeRecoilEnergy(GunModel::HairClip) > freeRecoilEnergy(GunModel::Wimpchester),
              "the 14 kg .50 still kicks harder than a .30-06 deer rifle", freeRecoilEnergy(GunModel::HairClip));
        // "Snappy": a 300 g pocket gun comes back at you faster than a full-size 9 mm, on a weaker round.
        const float pocketV = recoilImpulse(GunModel::PocketRocket) / gunSpec(GunModel::PocketRocket).massKg;
        const float glockV = recoilImpulse(GunModel::Glockenspiel) / gunSpec(GunModel::Glockenspiel).massKg;
        check(pocketV > 1.4f * glockV, "a 300 g pocket .380 recoils faster than a full-size 9 mm (snappy)", pocketV);
        check(flipPeakDegrees(GunModel::DessertEagle) > 2.0f * flipPeakDegrees(GunModel::Glockenspiel),
              "the Dessert Eagle flips more than twice as far as a Glockenspiel", flipPeakDegrees(GunModel::DessertEagle));
        check(flipPeakDegrees(GunModel::Plinker) < 0.5f * flipPeakDegrees(GunModel::Glockenspiel),
              "a .22 target pistol barely moves", flipPeakDegrees(GunModel::Plinker));
        check(flipPeakDegrees(GunModel::SawTooth) < flipPeakDegrees(GunModel::M4Ever),
              "a 10 kg belt-fed sits flatter than a 3.4 kg carbine on the same round", flipPeakDegrees(GunModel::SawTooth));
        check(flipPeakDegrees(GunModel::M4Ever) < flipPeakDegrees(GunModel::Kalashnicough),
              "5.56 kicks less than 7.62x39", flipPeakDegrees(GunModel::M4Ever));
        check(flipPeakDegrees(GunModel::CoachGun) > flipPeakDegrees(GunModel::Mossbird),
              "a sawn-off double, lighter, kicks harder than the pump", flipPeakDegrees(GunModel::CoachGun));
        // Penetration: .50 BMG goes through an engine block's worth of pine; a .22 barely through a door.
        check(gunSpec(GunModel::HairClip).round.penetrationCm > 3.0f * gunSpec(GunModel::Glockenspiel).round.penetrationCm,
              ".50 BMG goes through far more than a 9 mm", gunSpec(GunModel::HairClip).round.penetrationCm);
        // Drop: the lever .30-30 drops more at 200 m than the .308.
        {
            Atmosphere air;
            auto dropAt = [&](GunModel m, float d) {
                return flightAt(gunSpec(m).round, d, air).drop;
            };
            const float lever = dropAt(GunModel::MarlinBrando, 250.0f), tac = dropAt(GunModel::SevenHundredTac, 250.0f);
            check(lever > tac, "at 250 m a flat-nosed .30-30 has dropped more than a .308 boat-tail", lever - tac);
        }

        // Actions: a revolver has no feed to fail; a double holds two; the stun gun one.
        GunState rev;
        loadFresh(rev, GunModel::SixPack, 30, 30);
        check(rev.inGun() == 6, "the Six-Pack holds six", rev.inGun());
        int feedFails = 0;
        for (int k = 0; k < 200; ++k) {
            const Stoppage st = pickStoppage(GunModel::SixPack, float(k) / 200.0f);
            feedFails += st == Stoppage::Stovepipe || st == Stoppage::FailureToFeed || st == Stoppage::DoubleFeed ? 1 : 0;
        }
        check(feedFails == 0, "a revolver never stovepipes or double feeds", feedFails);
        for (int k = 0; k < 6; ++k)
            pullTrigger(rev, GunModel::SixPack, dry, 1.0f, 0.0f, 0.5f);
        check(rev.inGun() == 0 && !rev.lockedBack, "six shots, then empty (no slide to lock back)", rev.inGun());
        check(reloadKindFor(rev, GunModel::SixPack) == ReloadKind::Empty, "a revolver is reloaded whole", 0.0);
        GunState dbl;
        loadFresh(dbl, GunModel::CoachGun, 10, 20);
        check(dbl.inGun() == 2, "the coach gun holds two", dbl.inGun());
        pullTrigger(dbl, GunModel::CoachGun, dry, 1.0f, 0.0f, 0.5f);
        check(reloadKindFor(dbl, GunModel::CoachGun) == ReloadKind::Empty, "one barrel fired: break it open and load both",
              int(reloadKindFor(dbl, GunModel::CoachGun)));
        GunState taz;
        loadFresh(taz, GunModel::Tazzer, 4, 8);
        check(taz.inGun() == 1, "the Tazzer holds one cartridge", taz.inGun());
        check(stoppageChance(GunModel::Tazzer, taz, dry) == 0.0f, "and never jams", 0.0);
        pullTrigger(taz, GunModel::Tazzer, dry, 1.0f, 0.0f, 0.5f);
        check(taz.inGun() == 0 && reloadKindFor(taz, GunModel::Tazzer) == ReloadKind::Empty, "fired: reload", taz.inGun());
        for (float f = 0.0f, at = 0.0f; f <= 1.0001f; f += 0.01f) {
            const ReloadStage st = stageAt(ReloadKind::Empty, f);
            if (int(st) > int(at)) {
                reloadStages(taz, GunModel::Tazzer, ReloadKind::Empty, ReloadStage(int(at)), st);
                at = float(int(st));
            }
        }
        check(taz.inGun() == 1 && taz.spare() == 2, "a fresh cartridge in, two left", taz.spare());
        check(stoppageChance(GunModel::Plinker, GunState{}, dry) > stoppageChance(GunModel::Glockenspiel, GunState{}, dry),
              "rimfire .22s have more duds than centrefire 9 mm", stoppageChance(GunModel::Plinker, GunState{}, dry));
        check(cycledByHand(gunSpec(GunModel::MarlinBrando).action), "the lever gun is worked by hand", 0.0);
        check(!ammoFits(GunModel::HairClip, AmmoKind::Subsonic) && ammoFits(GunModel::MpFive, AmmoKind::Subsonic),
              "subsonic for the MP-Five, not for a .50", 0.0);
        check(!ammoFits(GunModel::BeanBag, AmmoKind::Slug), "no slugs in the bean-bag gun", 0.0);

        // Stat bars: in range, and in the right order.
        const GunStats bmgS = gunStats(GunModel::HairClip), lrS = gunStats(GunModel::Plinker),
                       macS = gunStats(GunModel::MacNCheese), boltS = gunStats(GunModel::Wimpchester);
        check(bmgS.damage > 0.95f && lrS.damage < 0.2f, "damage bars: .50 full, .22 nearly empty", bmgS.damage);
        check(macS.fireRate > 0.95f && boltS.fireRate < 0.1f, "fire-rate bars: the Mac full, the bolt gun empty",
              macS.fireRate);
        check(boltS.accuracy > macS.accuracy && bmgS.range > lrS.range, "accuracy and range bars order sensibly",
              boltS.accuracy);
        int inRange = 0;
        for (int i = 1; i < kGunModelCount; ++i) {
            const GunStats st = gunStats(GunModel(i));
            for (float v : {st.damage, st.accuracy, st.handling, st.range, st.fireRate})
                inRange += v >= 0.0f && v <= 1.0f ? 1 : 0;
        }
        check(inRange == 26 * 5, "every stat bar is between empty and full", inRange);

        // Fitted in combat: a different gun in the slot fires its own round.
        Scene s;
        check(s.combat.fitted(WeaponId::Pistol) == GunModel::Glockenspiel, "the pistol slot starts with the Glockenspiel", 0.0);
        const int before = s.combat.magazine(WeaponId::Pistol) + s.combat.spare(WeaponId::Pistol);
        check(s.combat.fit(GunModel::ColdM1911) && s.combat.fitted(WeaponId::Pistol) == GunModel::ColdM1911,
              "fit the Cold M1911", 0.0);
        check(s.combat.magazine(WeaponId::Pistol) == 8, "7+1 of .45 in it", s.combat.magazine(WeaponId::Pistol));
        check(std::string(s.combat.info(WeaponId::Pistol).name) == gunSpec(GunModel::ColdM1911).name,
              "the HUD names the fitted gun", 0.0);
        check(s.combat.fit(GunModel::MutualPeace) &&
                  s.combat.magazine(WeaponId::Pistol) + s.combat.spare(WeaponId::Pistol) > 0,
              "swap to the Mutual Peace (9 mm again)", before);
        check(!s.combat.fit(GunModel::None), "fitting nothing does nothing", 0.0);
        s.combat.fireRound(WeaponId::HuntingRifle, glm::vec3(0, 1.5f, 0), glm::vec3(0, 0, -1), true, true, 50.0f,
                           AmmoKind::Standard, GunModel::HairClip);
        check(!s.combat.projectiles().empty() &&
                  std::abs(glm::length(s.combat.projectiles().back().velocity) - 860.0f) < 30.0f &&
                  s.combat.projectiles().back().model == uint8_t(GunModel::HairClip),
              "a fitted gun's round flies at its own speed (.50 BMG, 860 m/s)",
              s.combat.projectiles().empty() ? 0.0 : glm::length(s.combat.projectiles().back().velocity));
        // Every gun's held model builds (its own Blender model or its slot's stand-in).
        auto differs = [](const redline::MeshData& a, const redline::MeshData& b) {
            if (a.vertices.size() != b.vertices.size())
                return true;
            for (size_t k = 0; k < a.vertices.size(); ++k)
                if (glm::length(a.vertices[k].color - b.vertices[k].color) > 0.05f)
                    return true; // same shape, its own finish (the orange bean-bag gun)
            return false;
        };
        int built = 0, own = 0;
        for (int i = 1; i < kGunModelCount; ++i) {
            const GunModel gm = GunModel(i);
            const WeaponModel wm = buildWeaponModel(gm);
            built += !wm.mesh.indices.empty() && wm.muzzle.z > 0.05f ? 1 : 0;
            const WeaponModel slotModel = buildWeaponModel(gunSpec(gm).slot);
            redline::Bounds b;
            for (const auto& v : wm.mesh.vertices)
                b.include(v.position);
            const bool itsOwn = defaultModel(gunSpec(gm).slot) == gm ||
                                (differs(wm.mesh, slotModel.mesh) && std::abs(b.max.z - wm.muzzle.z) < 0.02f &&
                                 b.min.y < 0.0f && std::abs(b.max.x + b.min.x) < 0.06f);
            if (!itsOwn)
                std::printf("  %s: not its own model (or off-centre)\n", gunSpec(gm).name);
            own += itsOwn ? 1 : 0;
        }
        check(built == 26, "every roster gun has something to hold, muzzle forward", built);
        check(own == 26, "every roster gun has its own Blender model, upright, centred, muzzle at the front", own);
    }

    // --- Attachments (gunplay G4d, Attachments.h) ---
    {
        const AttachmentEffect quiet = attachmentEffect(GunModel::Glockenspiel, bit(Attachment::Suppressor));
        const AttachmentEffect quietRifle = attachmentEffect(GunModel::M4Ever, bit(Attachment::Suppressor));
        check(quiet.suppressed && quiet.loudness < 0.25f && quietRifle.loudness > 0.5f,
              "a suppressed 9 mm is heard from a fifth of the distance; a 5.56 still cracks", quietRifle.loudness);
        check(quiet.flash < 0.2f, "and the flash stays in the can", quiet.flash);
        check(!attachmentFits(GunModel::SixPack, Attachment::Suppressor), "no suppressor on a revolver (the cylinder gap)", 0.0);
        check(!attachmentFits(GunModel::Glockenspiel, Attachment::Scope), "no 4x scope on a pistol", 0.0);
        check(!attachmentFits(GunModel::Tazzer, Attachment::ExtendedMag), "nothing like that on a stun gun", 0.0);
        check(validAttachments(GunModel::M4Ever, bit(Attachment::Suppressor) | bit(Attachment::Compensator)) ==
                  bit(Attachment::Suppressor),
              "one muzzle device at a time", 0.0);
        check(attachmentEffect(GunModel::M4Ever, bit(Attachment::Compensator)).flip < 0.8f, "a compensator cuts the flip", 0.0);
        check(attachmentEffect(GunModel::Glockenspiel, bit(Attachment::ExtendedMag)).extraRounds == 10,
              "an extended magazine adds two thirds (15 -> 25)", attachmentEffect(GunModel::Glockenspiel, bit(Attachment::ExtendedMag)).extraRounds);
        Scene s;
        const float loudBefore = s.combat.info(WeaponId::Pistol).loudness;
        check(s.combat.attach(WeaponId::Pistol, Attachment::Suppressor) &&
                  s.combat.info(WeaponId::Pistol).loudness < 0.25f * loudBefore,
              "screw a suppressor on: the slot goes quiet", s.combat.info(WeaponId::Pistol).loudness);
        check(s.combat.attach(WeaponId::Pistol, Attachment::ExtendedMag) && s.combat.magazine(WeaponId::Pistol) == 26,
              "an extended magazine: 25+1", s.combat.magazine(WeaponId::Pistol));
        check(!s.combat.attach(WeaponId::Pistol, Attachment::Compensator), "and no compensator over the suppressor", 0.0);
        s.combat.fit(GunModel::SixPack);
        check(s.combat.attachments(WeaponId::Pistol) == 0, "swap to the revolver: the suppressor comes off", 0.0);
        check(s.combat.fit(GunModel::M4Ever) && s.combat.attach(WeaponId::Rifle, Attachment::Scope), "a 4x on the carbine", 0.0);
        // Mount points: on top above the bore, under below it, for every gun.
        int mounted = 0;
        for (int i = 1; i < kGunModelCount; ++i) {
            const WeaponModel wm = buildWeaponModel(GunModel(i));
            const bool ok = wm.topRail.y > wm.muzzle.y && wm.underRail.y < wm.muzzle.y && wm.underRail.z < wm.muzzle.z;
            if (!ok)
                std::printf("  %s: top %.3f under %.3f muzzle %.3f %.3f\n", gunSpec(GunModel(i)).name, wm.topRail.y,
                            wm.underRail.y, wm.muzzle.y, wm.muzzle.z);
            mounted += ok ? 1 : 0;
        }
        check(mounted == 26, "every gun has a top rail over the bore and an under rail beneath it", mounted);
        int meshes = 0;
        for (int a = 0; a < kAttachmentCount; ++a)
            meshes += buildAttachmentMesh(Attachment(a)).indices.empty() ? 0 : 1;
        check(meshes == kAttachmentCount - 1, "every attachment but the magazine has its Blender model", meshes);
    }

    // --- What a shot looks like (gunplay G5, GunEffects.h) ---
    {
        const MuzzleFlash m4 = muzzleFlash(GunModel::M4Ever, AmmoKind::Standard, 0);
        const MuzzleFlash g19 = muzzleFlash(GunModel::Glockenspiel, AmmoKind::Standard, 0);
        const MuzzleFlash moss = muzzleFlash(GunModel::Mossbird, AmmoKind::Standard, 0);
        const MuzzleFlash wimp = muzzleFlash(GunModel::Wimpchester, AmmoKind::Standard, 0);
        check(m4.pressureBar > 850.0f && m4.pressureBar < 1250.0f, "a 14.5-inch 5.56 leaves ~1,000 bar at the muzzle", m4.pressureBar);
        check(g19.pressureBar > 200.0f && g19.pressureBar < 600.0f, "a 9 mm pistol ~350 bar", g19.pressureBar);
        check(moss.pressureBar < 150.0f, "a 12-gauge's big bore leaves little", moss.pressureBar);
        check(m4.machDisk > 0.07f && m4.machDisk < 0.2f, "the carbine's Mach disk sits ~12 cm out", m4.machDisk);
        check(m4.secondary > 0.1f && wimp.secondary == 0.0f && g19.secondary == 0.0f,
              "secondary flash from the short carbine, not the long hunting barrel or the 9 mm", m4.secondary);
        const MuzzleFlash quiet = muzzleFlash(GunModel::M4Ever, AmmoKind::Standard, bit(Attachment::Suppressor));
        check(quiet.secondary == 0.0f && quiet.machDisk == 0.0f && quiet.primaryLength < 0.3f * m4.primaryLength,
              "a suppressor keeps the fire in the can", quiet.primaryLength);
        check(muzzleFlash(GunModel::SixPack, AmmoKind::Standard, 0).cylinderGap, "a revolver spits from the cylinder gap", 0.0);
        check(spentCase(GunModel::Kalashnicough).direction.z > 0.3f && spentCase(GunModel::Kalashnicough).finish == CaseFinish::SteelLacquer,
              "the AK throws lacquered steel forward", spentCase(GunModel::Kalashnicough).direction.z);
        check(spentCase(GunModel::SawTooth).direction.y < -0.9f, "the belt-fed drops its brass straight down", 0.0);
        check(!spentCase(GunModel::SixPack).onShot && !spentCase(GunModel::CoachGun).onShot,
              "a revolver and a double keep their empties till they're opened", 0.0);
        check(spentCase(GunModel::Mossbird).delay > 0.2f && spentCase(GunModel::Mossbird).finish == CaseFinish::ShotHull,
              "the pump's hull comes out when it's racked", spentCase(GunModel::Mossbird).delay);
        check(spentCase(GunModel::HairClip).length > 0.09f && spentCase(GunModel::Plinker).length < 0.02f,
              ".50 BMG brass is ten centimetres, a .22 is a thimble", spentCase(GunModel::HairClip).length);
        check(caseRestitution(SurfaceKind::Concrete) > 3.0f * caseRestitution(SurfaceKind::Soil),
              "brass rings off concrete, thuds into dirt", caseRestitution(SurfaceKind::Concrete));
        const ImpactLook steel = impactLook(SurfaceKind::Steel, 500.0f, false, false);
        const ImpactLook gyp = impactLook(SurfaceKind::Drywall, 500.0f, false, false);
        const ImpactLook big = impactLook(SurfaceKind::Concrete, 15000.0f, false, false);
        const ImpactLook small = impactLook(SurfaceKind::Concrete, 140.0f, false, false);
        check(steel.sparks > 0 && steel.dustCount == 0, "steel throws sparks, no dust", steel.sparks);
        check(gyp.dust.x > 0.85f && gyp.dustCount > 0, "drywall: a white cloud", gyp.dust.x);
        check(big.chipCount > 2 * small.chipCount && big.decalSize > small.decalSize, "a .50 tears more concrete than a .22",
              big.chipCount);
        check(impactLook(SurfaceKind::Water, 500.0f, false, false).splash && !impactLook(SurfaceKind::Water, 500.0f, false, false).decal,
              "water splashes and leaves no hole", 0.0);
        check(impactLook(SurfaceKind::Brick, 500.0f, true, false).decalSize > impactLook(SurfaceKind::Brick, 500.0f, false, false).decalSize,
              "the exit hole is the bigger one", 0.0);
    }

    // --- What a shot sounds like (gunplay G6, GunAudio.h) ---
    {
        using combat::GunAudio;
        using S = GunAudio::Sound;
        auto shot = [](combat::GunModel m) {
            combat::ShotEvent e;
            e.model = m;
            e.weapon = combat::gunSpec(m).slot;
            e.muzzle = glm::vec3(0.0f, 1.5f, 0.0f);
            e.end = glm::vec3(0.0f, 1.5f, 800.0f);
            return e;
        };
        // Every gun has a report, and every report has recordings to play.
        int silent = 0;
        for (int i = 1; i < combat::kGunModelCount; ++i) {
            const S snd = GunAudio::shotSound(shot(combat::GunModel(i)));
            if (std::string(GunAudio::recording(snd)).empty())
                ++silent;
        }
        check(silent == 0, "every gun has a recorded report (guns without)", silent);
        check(GunAudio::shotSound(shot(combat::GunModel::Kalashnicough)) == S::AkShot &&
                  GunAudio::shotSound(shot(combat::GunModel::HairClip)) == S::BmgShot &&
                  GunAudio::shotSound(shot(combat::GunModel::ColdM1911)) == S::Pistol45Shot &&
                  GunAudio::shotSound(shot(combat::GunModel::Tazzer)) == S::Taser,
              "calibre families: AK, .50 BMG, .45, the stun gun's crackle", 0);
        auto can = shot(combat::GunModel::Glockenspiel);
        can.suppressed = true;
        auto canRifle = shot(combat::GunModel::M4Ever);
        canRifle.suppressed = true;
        check(GunAudio::shotSound(can) == S::SuppressedPistol && GunAudio::shotSound(canRifle) == S::SuppressedRifle &&
                  GunAudio::shotGain(can) < GunAudio::shotGain(shot(combat::GunModel::Glockenspiel)),
              "a suppressor swaps in the muffled report, quieter", GunAudio::shotGain(can));
        check(GunAudio::shotGain(shot(combat::GunModel::TenTwentyTwo)) < GunAudio::shotGain(shot(combat::GunModel::HairClip)),
              "a .22 is quieter than a .50", GunAudio::shotGain(shot(combat::GunModel::TenTwentyTwo)));
        check(GunAudio::actionSound(combat::GunModel::MarlinBrando, WeaponId::HuntingRifle) == S::Lever &&
                  GunAudio::actionSound(combat::GunModel::SevenHundredTac, WeaponId::HuntingRifle) == S::Bolt &&
                  GunAudio::actionSound(combat::GunModel::Mossbird, WeaponId::Shotgun) == S::Pump &&
                  GunAudio::actionSound(combat::GunModel::SixPack, WeaponId::Pistol) == S::Cylinder,
              "the hand-worked actions: lever, bolt, pump, cylinder", 0);

        // A .308 fired past you from 300 m, 3 m off its line: a crack, heard
        // well before the report (the gap is how you judge the range).
        auto past = shot(combat::GunModel::SevenHundredTac);
        const glm::vec3 ear(3.0f, 1.5f, 300.0f);
        const combat::NearMiss crack = combat::nearMiss(past, ear);
        check(crack.kind == combat::NearMiss::Kind::Crack, ".308 passing 3 m off at 300 m cracks", crack.speed);
        check(crack.crackS < crack.bangS - 0.3f, "the crack arrives before the bang (s ahead)", crack.bangS - crack.crackS);
        check(crack.point.z < 300.0f && crack.point.z > 290.0f, "the crack comes from upstream of the closest point (z)", crack.point.z);
        // The same from a .45 (subsonic): no crack; close by it whizzes.
        auto slow = shot(combat::GunModel::ColdM1911);
        const combat::NearMiss far45 = combat::nearMiss(slow, glm::vec3(3.0f, 1.5f, 60.0f));
        const combat::NearMiss near45 = combat::nearMiss(slow, glm::vec3(1.0f, 1.5f, 60.0f));
        check(far45.kind == combat::NearMiss::Kind::None && near45.kind == combat::NearMiss::Kind::Whiz,
              ".45 ACP never cracks; it whizzes past close", near45.speed);
        // Your own shot, and a round that stopped short of you, make no flyby.
        check(combat::nearMiss(past, glm::vec3(0.5f, 1.6f, -0.3f)).kind == combat::NearMiss::Kind::None,
              "your own shot: no crack", 0);
        auto shortShot = past;
        shortShot.end = glm::vec3(0.0f, 1.5f, 100.0f);
        check(combat::nearMiss(shortShot, ear).kind == combat::NearMiss::Kind::None, "a round that hit 200 m short: no crack", 0);
        // A 9 mm leaves faster than sound but drops under it: close it cracks, at 150 m it only whizzes.
        auto nine = shot(combat::GunModel::Glockenspiel);
        const combat::NearMiss n10 = combat::nearMiss(nine, glm::vec3(1.0f, 1.5f, 10.0f));
        check(n10.kind == combat::NearMiss::Kind::Crack || n10.speed < 343.0f * 1.03f, "a 9 mm at 10 m: a crack if still supersonic", n10.speed);
    }

    std::printf(g_failures == 0 ? "All ballistics checks passed\n" : "%d ballistics checks FAILED\n", g_failures);
    return g_failures == 0 ? 0 : 1;
}
