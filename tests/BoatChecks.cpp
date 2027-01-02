// Boats (water milestone 2): the Big Shoulders 25 floats at the draft its
// weight needs, stands back up when heeled, gets onto the plane and runs at
// a real centre console's speed, trims bow-up a few degrees on the plane,
// turns the way the wheel says and banks into the turn, backs up slowly,
// rides a gale sea without going over, slams off waves, drifts in the wind
// when left alone, holds to its dock lines and its anchor, and plays out
// the same every run.
//
// Run RedlineBoatChecks; non-zero exit if any check failed.

#include "CarModels.h"
#include "Cars.h"
#include "Simulation.h"
#include "World.h"
#include "weather/LakeIce.h"
#include "weather/WeatherSystem.h"
#include "water/BoatAudio.h"
#include "water/BoatDeck.h"
#include "water/BoatHull.h"
#include "water/BoatMeshes.h"
#include "water/BoatPackView.h"
#include "water/BoatPacks.h"
#include "water/Boats.h"
#include "water/Swimmer.h"
#include "water/WaterSystem.h"
#include "water/Waves.h"

#include <redline/Audio.h>
#include <redline/Mesh.h>
#include <redline/SoundBank.h>
#include <redline/physics/CharacterController.h>
#include <redline/physics/PhysicsWorld.h>

#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>

#include <glm/glm.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <map>
#include <sstream>
#include <sstream>
#include <memory>
#include <string>
#include <thread>
#include <vector>

using namespace sandbox::water;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.3f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

constexpr float kDt = 1.0f / 60.0f;

// Open water everywhere: a big lake with no shore in reach.
WaterGeography openLake()
{
    WaterGeography g;
    g.shoreDistance = [](glm::vec2) { return -50000.0f; };
    g.inRiver = [](glm::vec2) { return false; };
    g.halfSize = 100000.0f;
    g.stillLevel = -1.0f;
    return g;
}

struct Pond {
    redline::physics::PhysicsWorld physics;
    WaterSystem water{7, openLake()};
    BoatSystem boats{physics};
    glm::vec2 wind{0.0f};

    explicit Pond(float seaWind = 0.0f)
    {
        water.forceWind(seaWind, {1.0f, 0.0f});
        water.settle({seaWind, 0.0f}, seaWind > 15.0f ? 0.5f : 0.0f, {0.0f, 0.0f, 0.0f});
        boats.seabed = [this](glm::vec2) { return bed; };
    }
    float bed = -6.0f; // the pond's flat bottom, 5 m down
    void run(float seconds, Boat* focus = nullptr)
    {
        const int steps = int(seconds / kDt + 0.5f);
        for (int i = 0; i < steps; ++i) {
            const glm::vec3 f = focus ? focus->current.position : glm::vec3(0.0f);
            water.step(kDt, wind, 0.0f, f);
            boats.beforePhysics(water, wind, kDt);
            physics.step(kDt);
            boats.afterPhysics(kDt);
        }
    }
};

float headingOf(const Boat& b)
{
    const glm::vec3 f = b.current.rotation * glm::vec3(0, 0, 1);
    return std::atan2(f.x, f.z);
}

// A point on the hull's port side (world) at height y above the keel, a share t of the way to the bow,
// and the way a round fired at it from abeam travels.
glm::vec3 portSide(const Boat& b, float t, float y, glm::vec3& dir)
{
    const HullModel& hull = boatHull(b.model);
    const HullModel::Station st = hull.station(t);
    const float yy = std::min(y, st.sheerY - 0.02f);
    const float cx = (float(std::max(hull.shape.hulls, 1) - 1) * 0.5f) * hull.shape.hullSpacing;
    const glm::vec3 local(cx + HullModel::halfWidthAt(st, yy) + 0.005f, yy, st.z);
    dir = b.current.rotation * glm::vec3(-1.0f, 0.0f, 0.0f);
    return b.current.position + b.current.rotation * local;
}

// A point on top of the gunwale line over the cockpit, and a round fired down into it (from a bridge, a chopper).
glm::vec3 fromAbove(const Boat& b, float t, float x, glm::vec3& dir)
{
    const HullModel& hull = boatHull(b.model);
    const HullModel::Station st = hull.station(t);
    dir = b.current.rotation * glm::normalize(glm::vec3(0.1f, -1.0f, 0.15f));
    return b.current.position + b.current.rotation * glm::vec3(x, st.sheerY + 0.01f, st.z);
}

// Run until it sinks (or `limit` seconds); returns the time it went under (-1 if it didn't).
float runUntilSunk(Pond& p, Boat* b, float limit)
{
    for (float t = 0.0f; t < limit; t += 1.0f) {
        p.run(1.0f, b);
        if (b->sunk)
            return t + 1.0f;
    }
    return -1.0f;
}

void damageChecks()
{
    std::printf("Holes and sinking\n");
    const int kBS = int(BoatModel::BigShoulders25);
    {
        // Two pistol rounds through the side just under the waterline: a trickle the pumps keep up with.
        Pond p;
        Boat* b = p.boats.spawn(kBS, {0.0f, -1.0f, 0.0f}, 0.0f);
        p.run(10.0f, b);
        const float keel = b->current.position.y;
        int holes = 0;
        for (float t : {0.35f, 0.55f}) {
            glm::vec3 dir;
            const glm::vec3 at = portSide(*b, t, (-1.0f - keel) - 0.12f, dir);
            holes += p.boats.shoot(*b, at, dir, BoatRound::Handgun, p.water);
        }
        check(holes >= 2, "two pistol rounds through the side under the waterline: holes in and out", holes);
        float peak = 0.0f;
        for (int i = 0; i < 120; ++i) {
            p.run(1.0f, b);
            peak = std::max(peak, b->flood);
        }
        check(peak > 0.0f, "water comes in through them, m^3 at most", peak);
        check(b->flood < 0.05f, "and the bilge pumps keep up with it, m^3 after 2 min", b->flood);
        check(!b->engineDrowned, "the engine still runs", b->engineDrowned ? 1.0 : 0.0);
    }
    {
        // A hole above the waterline on a calm lake lets nothing in.
        Pond p;
        Boat* b = p.boats.spawn(kBS, {0.0f, -1.0f, 0.0f}, 0.0f);
        p.run(10.0f, b);
        glm::vec3 dir;
        const glm::vec3 at = portSide(*b, 0.5f, 1.2f, dir);
        const int holes = p.boats.shoot(*b, at, dir, BoatRound::Rifle, p.water);
        p.run(60.0f, b);
        check(holes >= 1 && b->flood <= 0.0f, "a hole high in the topsides lets no water in on a calm lake, m^3", b->flood);
    }
    {
        // A rifle magazine emptied down into the cockpit: each round goes out through the bottom, and the
        // fibreglass blows out a ragged crater where it leaves. It sinks, but over minutes, not seconds.
        Pond p;
        Boat* b = p.boats.spawn(kBS, {0.0f, -1.0f, 0.0f}, 0.0f);
        p.run(10.0f, b);
        const float restY = b->current.position.y;
        int exits = 0;
        for (int i = 0; i < 20; ++i) {
            glm::vec3 dir;
            const glm::vec3 at = fromAbove(*b, 0.25f + 0.025f * float(i), (i % 2 ? 0.35f : -0.35f), dir);
            exits += p.boats.shoot(*b, at, dir, BoatRound::Rifle, p.water);
        }
        float bottomHoles = 0;
        for (const BoatHole& h : b->holes)
            if (h.at.y < 0.4f)
                ++bottomHoles;
        check(bottomHoles >= 15, "20 rounds down into the cockpit: holes out through the bottom", bottomHoles);
        p.run(60.0f, b);
        const float settled = restY - b->current.position.y;
        check(b->flood > 0.2f && !b->sunk, "a minute on: water aboard (m^3) but still afloat", b->flood);
        check(settled > 0.03f, "and sitting lower in the water, m", settled);
        const float sank = runUntilSunk(p, b, 900.0f);
        std::printf("    sank %.0f s after the minute (water aboard %.1f m^3 of %.1f)\n", sank, b->flood, b->capacity);
        check(sank > 0.0f && sank < 840.0f, "it goes down within 15 minutes, s", sank);
        check(b->engineDrowned, "with the engine drowned", b->engineDrowned ? 1.0 : 0.0);
        const float y0 = b->current.position.y;
        for (int i = 0; i < 10 && std::getenv("DAMAGE_DEBUG"); ++i) {
            p.run(0.5f, b);
            std::printf("      y %.2f vy %.2f flood %.2f cap %.2f level %.2f up %.2f last.buoy %.0f displaced %.2f\n", b->current.position.y,
                        b->velocity.y, b->flood, b->capacity, b->floodLevel, (b->current.rotation * glm::vec3(0, 1, 0)).y,
                        b->last.buoyancy.y, b->last.displaced);
        }
        p.run(5.0f, b);
        check(b->current.position.y < y0 - 0.3f, "and keeps going down (m in 5 s)", y0 - b->current.position.y);
    }
    {
        // A blast right alongside (a car bomb's worth) tears the side open: down in a minute or two.
        Pond p;
        Boat* b = p.boats.spawn(kBS, {0.0f, -1.0f, 0.0f}, 0.0f);
        p.run(10.0f, b);
        glm::vec3 dir;
        const glm::vec3 side = portSide(*b, 0.4f, 0.3f, dir);
        p.boats.blast(side - dir * 1.5f, 9.0f, 16.0f);
        float area = 0.0f;
        for (const BoatHole& h : b->holes)
            area += h.area;
        check(area > 0.05f, "a blast 1.5 m off the side tears a hole, m^2", area);
        const float sank = runUntilSunk(p, b, 300.0f);
        check(sank > 5.0f && sank < 180.0f, "and it goes down within three minutes, s", sank);
    }
    {
        // Small boats carry foam (under 20 ft, by law): shot full of holes, a Muskrat swamps and wallows awash
        // but does not sink. So does a jet ski (foam-filled).
        for (BoatModel m : {BoatModel::Muskrat14, BoatModel::WaveWeasel, BoatModel::PaddleDuck}) {
            Pond p;
            const int model = int(m);
            Boat* b = p.boats.spawn(model, {0.0f, -1.0f, 0.0f}, 0.0f);
            p.run(10.0f, b);
            for (int i = 0; i < 12; ++i) {
                glm::vec3 dir;
                const glm::vec3 at = fromAbove(*b, 0.3f + 0.04f * float(i), 0.0f, dir);
                p.boats.shoot(*b, at, dir, BoatRound::Shotgun, p.water);
                p.boats.shoot(*b, at, dir, BoatRound::Handgun, p.water);
            }
            p.boats.blast(b->current.position + glm::vec3(0.0f, -0.5f, 2.5f), 9.0f, 8.0f);
            p.run(300.0f, b);
            std::printf("    %zu holes, %.2f of %.2f m^3 aboard, keel y %.2f\n", b->holes.size(), b->flood, b->capacity, b->current.position.y);
            const std::string name = boatCatalogue()[size_t(model)].name;
            check(p.boats.floodShare(*b) > 0.5f, name + ": swamped (share of what it can hold)", p.boats.floodShare(*b));
            check(!b->sunk && b->current.position.y > -2.5f, name + ": but its flotation keeps it up (keel y)", b->current.position.y);
        }
    }
    {
        // A police RIB holed in the bottom floats on its collar; let the collar down and it goes.
        const int rib = int(BoatModel::MarineUnitRib);
        Pond p;
        Boat* b = p.boats.spawn(rib, {0.0f, -1.0f, 0.0f}, 0.0f);
        p.run(10.0f, b);
        for (int i = 0; i < 30; ++i) { // (the Sentry's bilge pump keeps up with ten rifle holes in her 8.4 m hull)
            glm::vec3 dir;
            const glm::vec3 at = fromAbove(*b, 0.3f + 0.013f * float(i), 0.2f, dir);
            p.boats.shoot(*b, at, dir, BoatRound::Rifle, p.water);
        }
        std::printf("    RIB: %zu holes\n", b->holes.size());
        p.run(400.0f, b);
        std::printf("    RIB after 400 s: %.2f of %.2f m^3 aboard, keel y %.2f, heel %.1f\n", b->flood, b->capacity, b->current.position.y,
                    p.boats.heel(*b));
        check(p.boats.floodShare(*b) > 0.5f && !b->sunk, "a RIB holed in the bottom fills but floats on its collar", p.boats.floodShare(*b));
        int chambers = 0;
        for (float t : {0.2f, 0.45f, 0.7f, 0.92f}) {
            for (float side : {1.0f, -1.0f}) {
                const HullModel::Station st = boatHull(rib).station(t);
                const glm::vec3 local(side * (st.sheer + 0.01f), st.sheerY - 0.2f, st.z);
                const glm::vec3 at = b->current.position + b->current.rotation * local;
                chambers += p.boats.shoot(*b, at, b->current.rotation * glm::vec3(-side, 0.0f, 0.0f), BoatRound::Smg, p.water);
            }
        }
        check(b->collarLeft < 0.05f, "a burst along both tubes lets the collar down (share left)", b->collarLeft);
        const float sank = runUntilSunk(p, b, 400.0f);
        check(sank > 0.0f, "and then it goes down, s", sank);
    }
    {
        // A steel tug: pistol rounds spark off the plate.
        Pond p;
        Boat* b = p.boats.spawn(int(BoatModel::OreDog), {0.0f, -1.0f, 0.0f}, 0.0f);
        p.run(5.0f, b);
        glm::vec3 dir;
        const glm::vec3 at = portSide(*b, 0.5f, 1.5f, dir);
        const int holes = p.boats.shoot(*b, at, dir, BoatRound::Rifle, p.water);
        check(holes == 0, "rifle rounds don't hole a steel tug", holes);
    }
}

void swimChecks()
{
    std::printf("Swimming\n");
    {
        // Treading water in a flat calm: head out, chest just under.
        FlatWater calm;
        calm.level = -1.0f;
        Swimmer s;
        s.chest = {0.0f, -1.0f, 0.0f};
        for (int i = 0; i < 600; ++i)
            s.step(calm, {}, -20.0f, kDt);
        check(s.depth > 0.05f && s.depth < 0.4f, "floats with the chest just under, head out (m under)", s.depth);
        check(!s.under && s.breath >= Swimmer::kBreath, "breathing", s.breath);
        // Front crawl, then flat out.
        SwimInput go;
        go.wish = {0.0f, 0.0f, 1.0f};
        for (int i = 0; i < 600; ++i)
            s.step(calm, go, -20.0f, kDt);
        const float crawl = glm::length(glm::vec2(s.velocity.x, s.velocity.z));
        check(crawl > 0.8f && crawl < 1.3f, "a steady crawl, m/s (real ~1)", crawl);
        check(s.pace > 0.8f, "lying flat to swim", s.pace);
        go.sprint = true;
        for (int i = 0; i < 300; ++i)
            s.step(calm, go, -20.0f, kDt);
        const float sprint = glm::length(glm::vec2(s.velocity.x, s.velocity.z));
        check(sprint > 1.35f && sprint < 2.0f, "flat out, m/s (real 1.5-2)", sprint);
        check(s.stamina < 0.9f, "and it tires you", s.stamina);
        // Against a current.
        FlatWater river = calm;
        river.current = {0.0f, 0.0f, -0.6f};
        Swimmer r;
        r.chest = {0.0f, -1.2f, 0.0f};
        SwimInput up;
        up.wish = {0.0f, 0.0f, 1.0f};
        for (int i = 0; i < 1200; ++i)
            r.step(river, up, -20.0f, kDt);
        check(r.velocity.z > 0.2f && r.velocity.z < 0.7f, "against a 0.6 m/s current it makes slow headway, m/s", r.velocity.z);
    }
    {
        // Diving: down, the breath running out; let go and back up for air.
        FlatWater calm;
        calm.level = -1.0f;
        Swimmer s;
        s.chest = {0.0f, -1.2f, 0.0f};
        SwimInput dive;
        dive.dive = true;
        dive.wish = {0.0f, 0.0f, 1.0f};
        for (int i = 0; i < 600; ++i)
            s.step(calm, dive, -20.0f, kDt);
        check(s.under && s.depth > 2.0f, "dives under, m down after 10 s", s.depth);
        check(s.breath < Swimmer::kBreath - 8.0f, "holding its breath, s left", s.breath);
        float upIn = -1.0f;
        for (int i = 0; i < 1200 && upIn < 0.0f; ++i) {
            s.step(calm, {}, -20.0f, kDt);
            if (!s.under)
                upIn = float(i) * kDt;
        }
        check(upIn > 0.0f && upIn < 12.0f, "lets go and comes up for air, s", upIn);
        for (int i = 0; i < 600; ++i)
            s.step(calm, {}, -20.0f, kDt);
        check(s.breath >= Swimmer::kBreath - 0.01f, "and gets its breath back", s.breath);
        // Kept under past its breath: drowning.
        Swimmer d;
        d.chest = {0.0f, -1.2f, 0.0f};
        bool drowned = false;
        for (int i = 0; i < int((Swimmer::kBreath + 5.0f) / kDt); ++i) {
            d.step(calm, dive, -6.0f, kDt);
            drowned = drowned || d.drowning;
        }
        check(drowned, "kept under past its breath, it drowns", drowned ? 1.0 : 0.0);
        check(d.chest.y >= -6.0f + 0.2f, "and never goes through the lake bed (chest y)", d.chest.y);
    }
    {
        // A wind sea lifts and drops a swimmer and sets them drifting.
        Pond p(16.0f);
        p.wind = {16.0f, 0.0f};
        Swimmer s;
        s.chest = {0.0f, -1.2f, 0.0f};
        float lo = 1e9f, hi = -1e9f;
        for (int i = 0; i < 60 * 30; ++i) {
            p.water.step(kDt, p.wind, 0.0f, s.chest);
            SeaSampler sea(p.water);
            s.step(sea, {}, -50.0f, kDt);
            if (i > 300) {
                lo = std::min(lo, s.chest.y);
                hi = std::max(hi, s.chest.y);
            }
        }
        check(hi - lo > 0.5f, "a 16 m/s wind sea lifts and drops a swimmer, m", hi - lo);
        const float drift = glm::length(glm::vec2(s.chest.x, s.chest.z));
        check(drift > 0.3f, "and moves them about, m in 30 s", drift);
    }
    {
        // A cruiser going by 15 m off rocks a swimmer treading water.
        Pond p;
        const int gc = int(BoatModel::GoldCoast42);
        Boat* b = p.boats.spawn(gc, {-15.0f, -1.0f, -120.0f}, 0.0f);
        p.boats.take(*b);
        b->controls.throttle = 0.35f;
        Swimmer s;
        s.chest = {0.0f, -1.2f, 0.0f};
        float lo = 1e9f, hi = -1e9f, sLo = 1e9f, sHi = -1e9f, worstUnder = 0.0f;
        for (int i = 0; i < 60 * 70; ++i) {
            // Hold the heading (see the wake checks: with the helm centred it wanders).
            const float err = headingOf(*b);
            b->controls.steer = std::clamp(3.0f * err, -1.0f, 1.0f);
            p.run(kDt, b);
            SeaSampler sea(p.water);
            s.step(sea, {}, -50.0f, kDt);
            if (i > 600) {
                lo = std::min(lo, s.chest.y);
                hi = std::max(hi, s.chest.y);
                const float h = sea.height({s.chest.x, s.chest.z});
                sLo = std::min(sLo, h);
                sHi = std::max(sHi, h);
                worstUnder = std::max(worstUnder, s.depth);
            }
            if (std::getenv("SWIM_DEBUG") && i % 60 == 0 && i > 1900 && i < 2900)
            {
                const glm::vec3 fl = sea.velocity({s.chest.x, s.chest.z});
                std::printf("      t %.0f swimmer y %.2f surf %.2f flow %.2f %.2f %.2f boat %.1f %.1f v %.1f\n", i * kDt, s.chest.y,
                            sea.height({s.chest.x, s.chest.z}), fl.x, fl.y, fl.z, b->current.position.x, b->current.position.z,
                            glm::length(b->velocity));
            }
        }
        if (std::getenv("SWIM_DEBUG"))
            std::printf("    swimmer y %.2f..%.2f, at %.1f %.1f; boat at %.1f %.1f\n", lo, hi, s.chest.x, s.chest.z, b->current.position.x,
                        b->current.position.z);
        std::printf("    the wake: %.2f m crest to trough where the swimmer is\n", sHi - sLo);
        check(sHi - sLo > 0.3f && sHi - sLo < 1.3f, "a 42 ft cruiser at hull speed 15 m off: a wake a believable size, m (~0.5-1)", sHi - sLo);
        check(hi - lo > 0.3f, "it lifts and drops a swimmer treading water, m", hi - lo);
        check(worstUnder < 1.0f, "who rides it rather than being dragged under (chest's worst depth, m)", worstUnder);
    }
}

void wakeChecks()
{
    const int kBS = int(BoatModel::BigShoulders25);
    std::printf("Wakes\n");
    {
        // The wake beside the track: the biggest wave a line 30 m off it sees, above the sea's own.
        auto wakeBeside = [](Pond& p, Boat& b, float off, float* foamAtStern) {
            const glm::vec3 fwd = b.current.rotation * glm::vec3(0, 0, 1);
            const glm::vec3 side = glm::normalize(glm::cross(fwd, glm::vec3(0, 1, 0)));
            float peak = 0.0f;
            for (float back = 0.0f; back < 150.0f; back += 0.5f) {
                const glm::vec3 at = b.current.position - fwd * back + side * off;
                peak = std::max(peak, std::abs(p.water.heightAt({at.x, at.z}) - p.water.heightAt({at.x, at.z}, nullptr, 0.0f, false)));
            }
            if (foamAtStern) {
                std::vector<WakeRing> rings;
                const glm::vec3 s = b.current.position - fwd * 8.0f;
                p.water.wakes().ringsNear({s.x, s.z}, 0.0f, 0, p.water.clock(), rings);
                wakeHeight(rings.data(), rings.size(), {s.x, s.z}, nullptr, nullptr, foamAtStern);
            }
            return peak;
        };
        float hump = 0.0f, plane = 0.0f, close = 0.0f, ahead = 0.0f, foam = 0.0f, humpSpeed = 0.0f, planeSpeed = 0.0f;
        {
            Pond p;
            Boat* b = p.boats.spawn(kBS, {0.0f, -1.0f, 0.0f}, 0.0f);
            b->driven = true;
            b->controls.throttle = 0.3f;
            p.run(40.0f, b);
            humpSpeed = p.boats.speed(*b);
            hump = wakeBeside(p, *b, 30.0f, nullptr);
            const glm::vec3 fwd = b->current.rotation * glm::vec3(0, 0, 1);
            const glm::vec3 front = b->current.position + fwd * 25.0f;
            ahead = std::abs(p.water.heightAt({front.x, front.z}) - p.water.heightAt({front.x, front.z}, nullptr, 0.0f, false));
        }
        {
            Pond p;
            Boat* b = p.boats.spawn(kBS, {0.0f, -1.0f, 0.0f}, 0.0f);
            b->driven = true;
            b->controls.throttle = 1.0f;
            p.run(30.0f, b);
            planeSpeed = p.boats.speed(*b);
            plane = wakeBeside(p, *b, 30.0f, &foam);
            close = std::max(wakeBeside(p, *b, 3.0f, nullptr), wakeBeside(p, *b, 8.0f, nullptr));
        }
        {
            Pond p;
            Boat* b = p.boats.spawn(int(BoatModel::Lightning39), {0.0f, -1.0f, 0.0f}, 0.0f);
            b->driven = true;
            b->controls.throttle = 1.0f;
            p.run(30.0f, b);
            close = std::max({close, wakeBeside(p, *b, 3.0f, nullptr), wakeBeside(p, *b, 8.0f, nullptr)});
            if (std::getenv("WAKE_DEBUG")) {
                glm::vec4 packed[WakeField::kRendered * 3];
                const int n = p.water.wakes().pack({b->current.position.x, b->current.position.z}, p.water.clock(), packed);
                std::printf("    %d rings packed\n", n);
                for (int i = 0; i < n; i += 4)
                    std::printf("    ring %d: k %.3f tau %.1f amp %.3f amp2 %.3f k2 %.3f foamw %.3f\n", i, double(packed[3 * i].z),
                                double(packed[3 * i].w), double(packed[3 * i + 1].x), double(packed[3 * i + 1].y), double(packed[3 * i + 1].z),
                                double(packed[3 * i + 2].z));
                const glm::vec3 fwd = b->current.rotation * glm::vec3(0, 0, 1);
                const glm::vec3 side = glm::normalize(glm::cross(fwd, glm::vec3(0, 1, 0)));
                for (float back : {5.0f, 15.0f, 40.0f, 80.0f})
                    for (float off : {0.0f, 6.0f, 15.0f}) {
                        const glm::vec3 at = b->current.position - fwd * back + side * off;
                        std::vector<WakeRing> rings;
                        p.water.wakes().ringsNear({at.x, at.z}, 0.0f, 0, p.water.clock(), rings);
                        glm::vec2 sl;
                        float fo;
                        const float h = wakeHeight(rings.data(), rings.size(), {at.x, at.z}, &sl, nullptr, &fo);
                        std::printf("    back %.0f off %.0f: h %.2f slope %.2f foam %.2f\n", double(back), double(off), double(h),
                                    double(glm::length(sl)), double(fo));
                    }
            }
        }
        std::printf("  (Gannet 21 at %.1f and %.1f m/s)\n", double(humpSpeed), double(planeSpeed));
        check(hump > 0.08f && hump < 0.6f, "near hull speed: wake 30 m off the track, m (real 25 ft boat ~0.2-0.5)", hump);
        check(plane < hump, "on the plane it leaves a smaller wake than ploughing at hull speed, m", plane);
        check(close < 0.6f, "flat out, the wake right behind stays a believable size (worst within 8 m), m", close);
        check(ahead < 0.02f, "the wake stays behind the boat (25 m ahead), m", ahead);
        check(foam > 0.3f, "white churned water right behind it at speed (foam 0..1)", foam);

        // A boat tied up beside the track rides the wake when it reaches it.
        Pond p;
        Boat* moored = p.boats.spawnMoored(kBS, {25.0f, -1.45f, 60.0f}, 0.0f);
        Boat* runner = p.boats.spawn(int(BoatModel::GoldCoast42), {0.0f, -1.2f, -60.0f}, 0.0f);
        runner->driven = true;
        p.run(20.0f, moored);
        float calmLo = 1e9f, calmHi = -1e9f;
        for (int i = 0; i < 120; ++i) {
            p.run(kDt, moored);
            calmLo = std::min(calmLo, moored->current.position.y);
            calmHi = std::max(calmHi, moored->current.position.y);
        }
        runner->controls.throttle = 0.35f;
        float lo = 1e9f, hi = -1e9f, roll = 0.0f;
        for (int i = 0; i < 60 * 40; ++i) {
            runner->controls.steer = std::clamp(3.0f * headingOf(*runner), -1.0f, 1.0f); // holds its course up the lake
            p.run(kDt, moored);
            lo = std::min(lo, moored->current.position.y);
            hi = std::max(hi, moored->current.position.y);
            roll = std::max(roll, std::abs(p.boats.heel(*moored)));
        }
        std::printf("  (Gold Coast 42 passing at %.1f m/s)\n", double(p.boats.speed(*runner)));
        check(calmHi - calmLo < 0.03f, "before: lies still at its lines on calm water, heave m", calmHi - calmLo);
        check(hi - lo > 0.1f, "a passing cruiser's wake heaves the moored boat, m", hi - lo);
        check(roll > 1.0f, "and rolls it, degrees", roll);
    }

}

void audioChecks()
{
    std::printf("Boat and water sounds\n");
    redline::audio::SoundBank& bank = redline::audio::SoundBank::shared();
    for (const char* s : {"boats/outboard", "boats/outboard_onboard", "boats/idle", "boats/diesel", "boats/jetski",
                          "boats/hull_slap", "boats/bow_rush", "water/swim", "water/underwater", "water/bubbles"}) {
        const redline::audio::ClipPtr c = bank.get(s);
        check(c && c->seconds() > 3.0f, std::string("a real recording: ") + s + " (s)", c ? double(c->seconds()) : 0.0);
    }
    for (const char* s : {"water/splash_big", "water/splash_small", "water/sink_gulp"})
        check(!bank.takes(s).empty(), std::string("takes of ") + s, double(bank.takes(s).size()));
    // Each boat sounds like what drives it.
    check(BoatAudio::engineSound(int(BoatModel::PaddleDuck), false) == BoatEngineSound::None, "a canoe has no engine", 0.0);
    check(BoatAudio::engineSound(int(BoatModel::WaveWeasel), false) == BoatEngineSound::JetSki, "the jet ski sounds like one", 0.0);
    check(BoatAudio::engineSound(int(BoatModel::OreDog), false) == BoatEngineSound::Diesel, "the tug is a diesel", 0.0);
    check(BoatAudio::engineSound(int(BoatModel::BigShoulders25), true) == BoatEngineSound::OutboardAboard,
          "aboard the centre console you hear its outboard from the boat", 0.0);
    const float lo = BoatAudio::enginePitch(BoatEngineSound::Outboard, 1500.0f, 5800.0f);
    const float hi = BoatAudio::enginePitch(BoatEngineSound::Outboard, 5600.0f, 5800.0f);
    check(hi > lo * 1.8f && hi < 1.6f, "the outboard's note climbs with the revs (pitch at full revs)", hi);

    redline::audio::AudioDevice mixer(false);
    BoatAudio audio(mixer);
    Pond p;
    Boat* b = p.boats.spawn(int(BoatModel::BigShoulders25), {0.0f, -1.0f, 0.0f}, 0.0f);
    p.run(5.0f, b);
    BoatAudio::InWater dry;
    const glm::vec3 right(-1.0f, 0.0f, 0.0f);
    audio.update(p.boats, b, dry, b->current.position + glm::vec3(0, 2, -6), right, false);
    check(audio.enginesPlaying() == 1, "aboard at rest: the engine ticks over", audio.enginesPlaying());
    check(audio.bowRushGain() < 0.05f, "and no rush of water past the bow", audio.bowRushGain());
    p.boats.take(*b);
    b->controls.throttle = 1.0f;
    for (int i = 0; i < 20; ++i) {
        p.run(1.0f, b);
        audio.update(p.boats, b, dry, b->current.position + glm::vec3(0, 2, -6), right, false);
    }
    check(audio.bowRushGain() > 0.6f, "flat out the water rushes past the bow", audio.bowRushGain());
    // Heard from far off, a boat fades away; the canoe makes no engine sound at all.
    audio.update(p.boats, nullptr, dry, b->current.position + glm::vec3(400, 0, 0), right, false);
    check(audio.enginesPlaying() == 0, "an engine 400 m off is lost in the distance", audio.enginesPlaying());
    // Into the water with a splash; under the surface, the lake.
    BoatAudio::InWater in;
    in.swimming = true;
    in.feet = b->current.position + glm::vec3(3, 0, 0);
    const int before = audio.splashesPlayed();
    audio.update(p.boats, nullptr, in, in.feet, right, false);
    check(audio.splashesPlayed() == before + 1, "going into the water makes a splash", audio.splashesPlayed() - before);
    in.under = true;
    audio.update(p.boats, nullptr, in, in.feet, right, false);
    check(audio.underwaterGain() > 0.5f, "under the surface you hear the lake", audio.underwaterGain());
    // A boat torn open by a blast alongside: it goes under with a gulp.
    Boat* s = p.boats.spawn(int(BoatModel::BigShoulders25), {40.0f, -1.0f, 0.0f}, 0.0f);
    p.run(5.0f, s);
    {
        glm::vec3 dir;
        const glm::vec3 side = portSide(*s, 0.5f, 0.3f, dir);
        p.boats.blast(side - dir * 1.5f, 9.0f, 16.0f);
    }
    const int gulps = audio.gulpsPlayed();
    for (int i = 0; i < 400 && !s->sunk; ++i) {
        p.run(1.0f, s);
        audio.update(p.boats, nullptr, dry, s->current.position + glm::vec3(0, 3, -8), right, false);
    }
    audio.update(p.boats, nullptr, dry, s->current.position + glm::vec3(0, 3, -8), right, false);
    check(s->sunk && audio.gulpsPlayed() == gulps + 1, "a holed boat goes under with a gulp", audio.gulpsPlayed() - gulps);
}


// vvslov's handed-over boats (BoatPacks.h): each model's pack sits where the physics floats the boat. The hull the
// water sees is sized from the model (length, beam, draft), the deck the player walks on is at the model's floor,
// and the helm seat is the model's. Packs live in private storage: without them the boat is drawn from code.
// Every boat floats on its own weight, sits level, and makes its top speed (from: only the boats from that model on).
void rosterChecks(int from = 0, int to = int(BoatModel::Count))
{
    std::printf("The roster: every boat floats, stands up and makes its speed\n");
    for (int m = from; m < to; ++m) {
        const BoatDesign& r = boatCatalogue()[size_t(m)];
        Pond p;
        p.bed = std::min(p.bed, -1.0f - boatRestWaterline(m) - 4.0f); // (a laden freighter draws 8.5 m: she'd run aground in 5)
        Boat* b = p.boats.spawn(m, {0.0f, -1.0f, 0.0f}, 0.0f);
        // (Big ships, and a submarine's slow bob, settle slowly; a laden freighter takes minutes.)
        p.run(r.mass > 1.0e7f ? 240.0f : r.mass > 20000.0f || r.submarine ? 45.0f : 20.0f, b);
        const float share = b->last.displaced * kWaterDensity / r.mass;
        const float heelRest = std::abs(p.boats.heel(*b)), trimRest = p.boats.trim(*b);
        const float deck = b->current.position.y + boatHull(m).sheerAft - (-1.0f);
        p.boats.take(*b);
        b->controls.throttle = 1.0f;
        // (A ferry takes minutes to come up to speed, a laden freighter a quarter of an hour: a mile to stop, a mile to go.)
        const float runFor = r.mass > 1.0e7f ? 900.0f : r.mass > 1.0e6f ? 300.0f : r.mass > 20000.0f ? 120.0f : 50.0f;
        float worstHeel = 0.0f;
        for (int i = 0; i < int(runFor * 60.0f); ++i) {
            p.run(kDt, b);
            if (i > 600)
                worstHeel = std::max(worstHeel, std::abs(p.boats.heel(*b)));
        }
        const float top = p.boats.speed(*b);
        if (std::getenv("ROSTER_DEBUG"))
            std::printf("      (thrust %.0f N, prop %.2f m deep, engine %.2f, rpm %.0f)\n", b->thrustNow, b->propDepth, b->engine, b->rpm);
        std::printf("    %-30s %7.0f kg  rest trim %5.1f heel %4.1f freeboard %4.2f m | top %5.1f m/s (%3.0f mph, aim %3.0f) trim %4.1f heel %4.1f\n",
                    r.name.c_str(), r.mass, trimRest, heelRest, deck, top, top * 2.237f, r.topSpeed * 2.237f, p.boats.trim(*b), worstHeel);
        check(std::abs(share - 1.0f) < 0.04f, r.name + ": floats on its own weight", share);
        check(heelRest < 3.0f && std::abs(trimRest) < 5.0f, r.name + ": sits upright and level at rest", heelRest + std::abs(trimRest));
        check(deck > 0.15f, r.name + ": gunwale above the water at the transom, m", deck);
        check(top > 0.8f * r.topSpeed && top < 1.25f * r.topSpeed, r.name + ": top speed against its aim (share)", top / r.topSpeed);
        check(worstHeel < 12.0f, r.name + ": runs flat out without falling over, worst heel", worstHeel);
    }
}

std::map<size_t, std::pair<size_t, size_t>> g_boatCardMB; // per model: full, distance versions (MB)

void packChecks()
{
    std::printf("vvslov's boat models\n");
    const bool required = std::getenv("REDLINE_REQUIRE_VEHICLE_PACKS") && std::string(std::getenv("REDLINE_REQUIRE_VEHICLE_PACKS")) == "1";
    for (int m = 0; m < int(BoatModel::Count); ++m) {
        const BoatDesign& d = boatCatalogue()[size_t(m)];
        if (d.pack.empty())
            continue;
        const BoatPackInfo* info = boatPackInfo(d.pack);
        if (!info) {
            std::printf("    %s: pack %s not here (no access to the private storage), drawn from code\n", d.name.c_str(), d.pack.c_str());
            check(!required, d.name + ": its pack is here", 0.0);
            continue;
        }
        const glm::vec3 size = info->hullHi - info->hullLo;
        const float wl = boatRestWaterline(m);
        const char* seatName = info->point("seat_driver") ? "seat_driver" : "seat_pilot"; // (a submarine has a pilot)
        const glm::vec3 seat = info->point(seatName) ? *info->point(seatName) + info->packToHull(d.keel) : glm::vec3(0.0f);
        const bool hasHelm = info->point("helm") != nullptr; // (a yacht steered from a wheel aft may give only the seat)
        const glm::vec3 helmFeet = hasHelm ? *info->point("helm") + info->packToHull(d.keel) : glm::vec3(0.0f, d.deckY, 0.0f);
        std::printf("    %-16s model %.2f x %.2f m, draft %.2f | physics %.2f x %.2f m, floats at %.2f | seat %.2f %.2f %.2f, helm floor %.2f\n",
                    d.name.c_str(), size.z, size.x, info->draft(d.keel), d.hull.length, overallBeam(d.hull), wl, seat.x, seat.y, seat.z,
                    helmFeet.y);
        check(std::abs(size.z - d.hull.length) < 0.1f, d.name + ": hull length against the model's, m", size.z - d.hull.length);
        // (A submarine's water shell is her sphere and pontoons squeezed into one of their volume: narrower than her frame.)
        if (!d.submarine)
            check(std::abs(size.x - overallBeam(d.hull)) < 0.25f, d.name + ": beam against the model's, m", size.x - overallBeam(d.hull));
        // The water line painted on the model is the one the physics floats it at (to within a hand's breadth).
        check(std::abs(wl - info->draft(d.keel)) < 0.12f, d.name + ": floats at the model's waterline, m off", wl - info->draft(d.keel));
        check(glm::length(seat - d.helmSeat) < 0.08f, d.name + ": the helm seat is the model's, m off", glm::length(seat - d.helmSeat));
        check(std::abs(helmFeet.y - d.deckY) < 0.08f, d.name + ": the deck at the helm is the model's floor, m off", helmFeet.y - d.deckY);
        const auto light = readBoatPack(d.pack, false);
        size_t tris[4] = {0, 0, 0, 0}, glass = 0;
        for (const auto& [name, mesh] : light) {
            const int lod = name.back() - '0';
            if (lod >= 1 && lod <= 3)
                tris[lod] += mesh.indices.size() / 3;
            if (name.find("_glass@3") != std::string::npos)
                glass += mesh.indices.size() / 3;
        }
        check(tris[1] > 100000 && tris[2] > 25000 && tris[3] > 5000, d.name + ": three distance versions (LOD3 triangles)", double(tris[3]));
        // Glass stays glass at every distance (vvslov's 12-26 playtest: windows black until close): the farthest
        // version still has its windows apart, drawn see-through, with no solid dark copy in the body.
        size_t darkGlass = 0;
        for (const auto& [name, mesh] : light)
            if (name == "body@3")
                for (const redline::Vertex& v : mesh.vertices)
                    darkGlass += v.material == float(redline::Material::CarGlass) ? 1 : 0;
        check(darkGlass == 0, d.name + ": no glass left in the far body (it's apart, see-through)", double(darkGlass));
        (void)glass;
        // What it costs on the graphics card (40-byte vertices, 32-bit indices): the full model and the three
        // lighter ones. (An 8 GB card: vvslov's.)
        auto cardBytes = [](const std::vector<std::pair<std::string, redline::MeshData>>& meshes) {
            size_t n = 0;
            for (const auto& e : meshes)
                n += e.second.vertices.size() * sizeof(redline::GpuVertex) + e.second.indices.size() * sizeof(uint32_t);
            return n;
        };
        const size_t nearMB = cardBytes(readBoatPack(d.pack, true)) >> 20, lightMB = cardBytes(light) >> 20;
        std::printf("    %-16s on the card: full model %zu MB, distance versions %zu MB\n", d.name.c_str(), nearMB, lightMB);
        g_boatCardMB[size_t(m)] = {nearMB, lightMB};
    }
}

// The boat models' loader (BoatPackView) never frees a mesh it has handed out for this frame's draw list. On
// vvslov's PC (12-26) opening the showroom crashed main every time: a pack read a second time while the first was
// still going onto the card a few meshes a frame put every mesh up again and freed the ones drawn that frame.
// Here: one mesh onto the "card" a frame (a stand-in uploader), a boat drawn close every frame, and after each
// update every mesh drawn must still be alive, until the full model is up.
struct CountingGpu final : redline::GpuMesh {
    void updateVertices(const redline::Vertex*, size_t) override {}
};
struct CountingUploader final : redline::MeshUploader {
    std::unique_ptr<redline::GpuMesh> upload(const redline::MeshData&, redline::MeshUsage) override
    {
        ++made;
        return std::make_unique<CountingGpu>();
    }
    int made = 0;
};

void packLoaderChecks()
{
    std::printf("Boat models' loader: no mesh freed while drawn\n");
    CountingUploader uploader;
    redline::setMeshUploader(&uploader);
    for (int m = 0; m < int(BoatModel::Count); ++m) {
        const BoatDesign& d = boatCatalogue()[size_t(m)];
        if (d.pack.empty() || !boatPackInfo(d.pack))
            continue;
        int freedWhileDrawn = 0, frames = 0;
        bool drawn = false;
        {
            BoatPackView view;
            std::vector<redline::MeshInstance> out;
            const auto start = std::chrono::steady_clock::now();
            while (!view.fullModelReady(d.pack) && std::chrono::steady_clock::now() - start < std::chrono::seconds(120)) {
                out.clear();
                drawn = view.drawStill(out, d, glm::vec3(0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 10.0f) || drawn;
                view.update(1.0f / 60.0f, 1.0e-9); // one mesh a frame: the upload spans many frames
                for (const redline::MeshInstance& i : out)
                    freedWhileDrawn += (i.mesh && !redline::meshAlive(i.mesh)) || (i.shadowMesh && !redline::meshAlive(i.shadowMesh));
                ++frames;
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            check(drawn && view.fullModelReady(d.pack), d.name + ": its model comes in a mesh a frame (frames)", frames);
            // Let go of in the frame it was drawn (a long frame: past the time a model stays): what was drawn stays
            // alive through that update, freed only at the next.
            int freedOnLetGo = 0;
            for (int k = 0; k < 3; ++k) {
                out.clear();
                view.drawStill(out, d, glm::vec3(0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 10.0f);
                view.update(k == 1 ? 61.0f : 1.0f / 60.0f, 1.0e-9);
                for (const redline::MeshInstance& i : out)
                    freedOnLetGo += (i.mesh && !redline::meshAlive(i.mesh)) || (i.shadowMesh && !redline::meshAlive(i.shadowMesh));
            }
            check(freedOnLetGo == 0, d.name + ": a model let go of isn't freed in the frame it was drawn", freedOnLetGo);
        }
        check(freedWhileDrawn == 0, d.name + ": no mesh it drew was freed that frame", freedWhileDrawn);
        break; // one model is enough (each takes a few thousand frames)
    }
    redline::setMeshUploader(nullptr);
}

// Boats B1: walking about on deck, the helmsman getting up, the anchor, running aground.
// Walking inside the boats drawn from vvslov's models (BoatWalk.cpp): in every cabin, saloon and deck the model
// has a point for, there is a floor under Teo's feet, and standing there he rides along while she runs.
void walkChecks(int from = 0)
{
    using redline::physics::CharacterController;
    using redline::physics::CharacterSettings;
    std::printf("Walking inside the models\n");
    const char* rooms[] = {"helm", "cabin", "berth", "saloon", "salon", "fore_cabin", "aft_cabin", "aft_deck", "platform", "hauler", "cockpit_L", "mess", "galley", "cabin_L", "engine_room"};
    for (int m = from; m < int(BoatModel::Count); ++m) {
        const BoatDesign& d = boatCatalogue()[size_t(m)];
        const BoatPackInfo* info = d.pack.empty() ? nullptr : boatPackInfo(d.pack);
        if (!info)
            continue;
        for (const char* room : rooms) {
            const glm::vec3* at = info->point(room);
            if (!at)
                continue;
            Pond p;
            p.bed = -30.0f;
            Boat* b = p.boats.spawn(m, {0.0f, -boatRestWaterline(m), 0.0f}, 0.0f);
            p.run(3.0f, b);
            for (int t = 0; t < 600 && b->walk.IsInvalid(); ++t) {
                p.boats.prepareWalks(b->current.position);
                if (b->walk.IsInvalid())
                    std::this_thread::sleep_for(std::chrono::milliseconds(50));
            }
            check(!b->walk.IsInvalid(), d.name + ": its inside is there to walk in", b->walk.IsInvalid() ? 0 : 1);
            if (b->walk.IsInvalid())
                break;
            // The floor under the point (the model's points sit at the feet or on the seat or bunk).
            const glm::vec3 local = *at + info->packToHull(d.keel);
            // (From knee height: a helm point has the wheel and the dash just above it.)
            const glm::vec3 top = b->current.position + b->current.rotation * (local + glm::vec3(0.0f, 0.45f, 0.0f));
            const glm::vec3 down = b->current.rotation * glm::vec3(0.0f, -2.2f, 0.0f);
            const JPH::TransformedShape ts = p.physics.bodies().GetTransformedShape(b->walk);
            JPH::RayCastSettings rs;
            rs.mBackFaceModeTriangles = JPH::EBackFaceMode::CollideWithBackFaces;
            JPH::ClosestHitCollisionCollector<JPH::CastRayCollector> hit;
            ts.CastRay(JPH::RRayCast{redline::physics::toJolt(top), redline::physics::toJolt(down)}, rs, hit);
            const float drop = hit.HadHit() ? hit.mHit.mFraction * 2.2f - 0.45f : 99.0f;
            check(hit.HadHit() && drop < 1.0f, d.name + ", " + room + ": a floor under the feet, m below the point", drop);
            if (!hit.HadHit())
                continue;
            const glm::vec3 feet = top + glm::normalize(down) * (hit.mHit.mFraction * 2.2f) + glm::vec3(0.0f, 0.05f, 0.0f);
            // Room to stand? (A cuddy's cabin and a V-berth have sitting headroom: he sits or lies there.)
            const glm::vec3 up = b->current.rotation * glm::vec3(0.0f, 1.9f, 0.0f);
            JPH::ClosestHitCollisionCollector<JPH::CastRayCollector> roof;
            ts.CastRay(JPH::RRayCast{redline::physics::toJolt(feet + up * 0.05f), redline::physics::toJolt(up)}, rs, roof);
            const float headroom = roof.HadHit() ? (0.05f + roof.mHit.mFraction) * 1.9f : 9.0f;
            if (headroom < 1.85f) {
                std::printf("    %s, %s: %.2f m of headroom, sitting room only\n", d.name.c_str(), room, headroom);
                continue;
            }
            CharacterSettings cs;
            CharacterController walker(p.physics, cs, feet);
            walker.setIgnored({b->body});
            if (!walker.innerBody().IsInvalid()) // (his rigid copy clear of her hull, as in the game)
                p.physics.bodies().SetCollisionGroup(walker.innerBody(), p.boats.riderGroup(*b));
            const glm::vec3 startLocal = glm::inverse(b->current.rotation) * (walker.position() - b->current.position);
            p.boats.take(*b);
            b->controls.throttle = 0.5f;
            b->controls.steer = 0.2f;
            float worst = 0.0f;
            bool fell = false;
            for (int i = 0; i < int(8.0f / kDt); ++i) {
                const glm::vec3 g = walker.groundVelocity();
                glm::vec3 v = walker.onGround() ? g : walker.velocity();
                v.y += -9.81f * kDt;
                walker.update(kDt, v);
                p.water.step(kDt, p.wind, 0.0f, b->current.position);
                p.boats.beforePhysics(p.water, p.wind, kDt);
                p.physics.step(kDt);
                p.boats.afterPhysics(kDt);
                const glm::vec3 l = glm::inverse(b->current.rotation) * (walker.position() - b->current.position);
                worst = std::max(worst, glm::length(glm::vec2(l.x - startLocal.x, l.z - startLocal.z)));
                fell = fell || l.y < startLocal.y - 0.5f;
                if (std::getenv("WALK_DEBUG") && i % 60 == 0)
                    std::printf("      t %.0f heel %.1f trim %.1f speed %.1f slip %.2f %.2f %.2f ground %d\n", float(i) * kDt, p.boats.heel(*b), p.boats.trim(*b),
                                p.boats.speed(*b), l.x - startLocal.x, l.y - startLocal.y, l.z - startLocal.z, walker.onGround() ? 1 : 0);
            }
            check(!fell && worst < 1.0f, d.name + ", " + room + ": standing there he rides along under way (worst slip, m)", fell ? 99.0f : worst);
        }
    }
}

void deckChecks()
{
    using redline::physics::CharacterController;
    using redline::physics::CharacterSettings;
    const int kBS = int(BoatModel::BigShoulders25);
    const BoatDesign& d = boatCatalogue()[size_t(kBS)];
    const HullModel& hull = boatHull(kBS);

    std::printf("Walking aboard\n");
    {
        Pond p; // (Jolt up first)
        int fewest = 1 << 30;
        for (int m = 0; m < int(BoatModel::Count); ++m) {
            const BoatShape bs = buildBoatShape(boatCatalogue()[size_t(m)], boatHull(m));
            fewest = std::min(fewest, bs.pieces);
        }
        check(fewest >= 4, "every boat's deck is built of its pieces (fewest)", fewest);
        Boat* b = p.boats.spawn(kBS, {0.0f, -1.0f, 0.0f}, 0.0f);
        p.run(8.0f, b);
        // Drop a ray down at the helm: it lands on the cockpit sole, not on a lid over the gunwales.
        const glm::vec3 stand = p.boats.standPosition(*b);
        const redline::physics::RayHit hit = p.physics.castRay(stand + glm::vec3(0, 2.0f, 0), stand - glm::vec3(0, 2.0f, 0), false);
        const float sole = b->current.position.y + soleHeight(d, hull, 0.5f + (d.helmSeat.z - 0.55f) / d.hull.length);
        check(hit.hit && std::abs(hit.point.y - sole) < 0.12f, "the deck is the cockpit sole (m off)", hit.hit ? hit.point.y - sole : 99.0f);
        const float gunwale = b->current.position.y + hull.station(0.5f).sheerY;
        check(sole < gunwale - 0.35f, "with the gunwale well above it, m", gunwale - sole);

        // A person stands at the helm; the boat runs off at half throttle and turns; they ride along.
        CharacterSettings cs;
        CharacterController walker(p.physics, cs, stand);
        p.boats.take(*b);
        b->controls.throttle = 0.65f;
        b->controls.steer = 0.25f;
        const glm::vec3 startLocal = glm::inverse(b->current.rotation) * (stand - b->current.position);
        float worst = 0.0f;
        bool fell = false;
        for (int i = 0; i < int(20.0f / kDt); ++i) {
            const glm::vec3 g = walker.groundVelocity();
            glm::vec3 v = walker.onGround() ? glm::vec3(g.x, g.y, g.z) : walker.velocity();
            v.y += -9.81f * kDt;
            p.boats.addLoad(*b, {0.0f, -80.0f * 9.81f, 0.0f}, walker.position());
            walker.update(kDt, v);
            p.water.step(kDt, p.wind, 0.0f, b->current.position);
            p.boats.beforePhysics(p.water, p.wind, kDt);
            p.physics.step(kDt);
            p.boats.afterPhysics(kDt);
            const glm::vec3 local = glm::inverse(b->current.rotation) * (walker.position() - b->current.position);
            worst = std::max(worst, glm::length(glm::vec2(local.x - startLocal.x, local.z - startLocal.z)));
            if (local.y < startLocal.y - 0.5f)
                fell = true;
        }
        check(p.boats.speed(*b) > 6.0f, "the boat is under way, m/s", p.boats.speed(*b));
        check(!fell && worst < 1.5f, "standing at the helm, they ride along (worst slip, m)", worst);

        // Their weight at the gunwale heels her toward them.
        Pond q;
        Boat* h = q.boats.spawn(kBS, {0.0f, -1.0f, 0.0f}, 0.0f);
        q.run(8.0f, h);
        const float before = q.boats.heel(*h);
        for (int i = 0; i < int(6.0f / kDt); ++i) {
            const glm::vec3 rail = h->current.position + h->current.rotation * glm::vec3(-1.05f, d.deckY, 0.0f);
            q.boats.addLoad(*h, {0.0f, -2.0f * 85.0f * 9.81f, 0.0f}, rail); // two people at the starboard rail
            q.run(kDt, h);
        }
        const float lean = q.boats.heel(*h) - before;
        check(lean > 1.5f && lean < 12.0f, "two people at the rail heel her toward them, degrees", lean);
    }

    std::printf("Up from the helm\n");
    {
        Pond p;
        Boat* b = p.boats.spawn(kBS, {0.0f, -1.0f, 0.0f}, 0.0f);
        p.boats.take(*b);
        b->controls.throttle = 0.7f;
        b->controls.steer = 0.15f;
        p.run(15.0f, b);
        p.boats.standUp(*b);
        const float h0 = headingOf(*b);
        p.run(25.0f, b);
        const float v = p.boats.speed(*b);
        check(v > 0.4f && v < 3.0f, "the engine idles on in gear: she glides on, m/s", v);
        const float turned = std::abs(std::remainder(headingOf(*b) - h0, 6.2831853f));
        check(turned > 0.3f, "and slowly turns on the wheel as it was left, rad", turned);
        check(b->anchor.state == BoatAnchor::State::Stowed, "with the anchor still aboard", int(b->anchor.state));
        // Engine off at speed: she drops off the plane and slows hard (a few seconds), then glides.
        Pond c;
        Boat* k = c.boats.spawn(kBS, {0.0f, -1.0f, 0.0f}, 0.0f);
        c.boats.take(*k);
        k->controls.throttle = 0.8f;
        c.run(20.0f, k);
        const float v0 = c.boats.speed(*k);
        k->driven = false;
        float slowed = -1.0f;
        for (int i = 0; i < int(15.0f / kDt) && slowed < 0.0f; ++i) {
            c.run(kDt, k);
            if (c.boats.speed(*k) < 3.0f)
                slowed = float(i) * kDt;
        }
        check(v0 > 12.0f && slowed > 2.0f && slowed < 13.0f, "engine cut on the plane, she's down to 3 m/s in, s", slowed);
    }

    std::printf("The anchor\n");
    {
        Pond p;
        p.wind = {12.0f, 0.0f};
        Boat* b = p.boats.spawn(kBS, {0.0f, -1.0f, 0.0f}, 0.0f);
        p.run(2.0f, b);
        p.boats.dropAnchor(*b);
        float reached = -1.0f;
        for (int i = 0; i < int(10.0f / kDt) && reached < 0.0f; ++i) {
            p.run(kDt, b);
            if (b->anchor.state == BoatAnchor::State::Down)
                reached = float(i) * kDt;
        }
        check(reached > 1.0f && reached < 4.5f, "it sinks to the bottom 5 m down, s", reached);
        p.run(90.0f, b);
        const BoatAnchor& a = b->anchor;
        check(std::abs(a.rode - a.scope) < 1.5f && a.scope > 25.0f && a.scope < 35.0f, "the rode pays out to 5:1 scope, m", a.rode);
        const float off = glm::length(glm::vec2(b->current.position.x - a.at.x, b->current.position.z - a.at.z));
        check(off > 0.6f * a.scope && off < a.scope + 2.0f, "she lies back to her rode, m from the anchor", off);
        check(!a.dragging && a.set > 0.8f, "the anchor sets and holds in 12 m/s of wind (set)", a.set);
        const glm::vec3 f = b->current.rotation * glm::vec3(0, 0, 1);
        check(f.x < -0.7f, "she lies head to wind", f.x);
        check(b->anchor.tension > 30.0f && b->anchor.tension < b->anchor.holding, "the pull on the rode, N", b->anchor.tension);
        // A gale on short scope in soft mud: she drags.
        Pond g;
        g.bed = -16.0f;
        g.wind = {34.0f, 0.0f};
        Boat* s = g.boats.spawn(kBS, {0.0f, -1.0f, 0.0f}, 0.0f);
        g.boats.dropAnchor(*s);
        g.run(20.0f, s);
        const glm::vec3 start = s->anchor.at;
        bool dragged = false;
        for (int i = 0; i < int(60.0f / kDt); ++i) {
            g.run(kDt, s);
            dragged = dragged || s->anchor.dragging;
        }
        const float moved = glm::length(s->anchor.at - start);
        check(dragged && moved > 1.0f, "in a 34 m/s storm over deep mud it drags, m", moved);
        // Weighed: hauled in and stowed, and she's free.
        p.boats.raiseAnchor(*b);
        float up = -1.0f;
        for (int i = 0; i < int(120.0f / kDt) && up < 0.0f; ++i) {
            p.run(kDt, b);
            if (b->anchor.state == BoatAnchor::State::Stowed)
                up = float(i) * kDt;
        }
        check(up > 20.0f && up < 100.0f, "weighing the anchor takes the rode in, s", up);
    }

    std::printf("Running aground\n");
    {
        Pond p;
        // A sand beach rising 1 in 12 out of the water ahead.
        JPH::RefConst<JPH::Shape> slab = new JPH::BoxShape(JPH::Vec3(30.0f, 1.0f, 30.0f));
        const float slope = std::atan(1.0f / 12.0f);
        const glm::quat tilt = glm::angleAxis(-slope, glm::vec3(1, 0, 0));
        // Its top surface crosses the waterline (y -1) at z = 60.
        const glm::vec3 centre = glm::vec3(0.0f, -1.0f, 60.0f) + tilt * glm::vec3(0.0f, -1.0f, 0.0f);
        p.physics.addStatic(slab.GetPtr(), centre, tilt);
        p.bed = -6.0f;
        Boat* b = p.boats.spawn(kBS, {-12.0f, -1.0f, 0.0f}, 0.25f); // coming in at a slant
        p.boats.take(*b);
        b->controls.throttle = 0.5f;
        p.run(12.0f, b);
        const float v0 = p.boats.speed(*b);
        b->controls.throttle = 0.0f;
        p.boats.standUp(*b);
        b->helmLeft = false;
        p.run(10.0f, b);
        const float heel = std::abs(p.boats.heel(*b));
        const float v1 = glm::length(b->velocity);
        check(v0 > 5.0f, "runs at the beach at speed, m/s", v0);
        check(b->current.position.z > 45.0f && b->current.position.z < 75.0f, "and grounds on it, m along", b->current.position.z);
        check(v1 < 0.3f, "she stops on the sand and stays, m/s", v1);
        check(heel < 30.0f, "lying on her bilge, not over (heel degrees)", heel);
        const glm::vec3 at = b->current.position;
        p.run(20.0f, b);
        check(glm::length(at - b->current.position) < 0.5f, "a beached boat stays where it was left, m", glm::length(at - b->current.position));
    }
}

// Boats B1 in the game: up from the helm onto the deck, walking about under way, back to the wheel,
// and climbing aboard from the water.
void gameChecks()
{
    using namespace sandbox;
    std::printf("Aboard in the game\n");
    sandbox::WorldSettings settings;
    auto world = std::make_shared<const sandbox::World>(settings);
    sandbox::Simulation::deterministic = true;
    sandbox::Simulation sim(world);
    sim.holdWhenWasted = true;
    sim.weather().setDayOfYear(190.0f); // July: open water
    sim.weather().setRegime(sandbox::weather::Regime::Fair, true);
    sim.lakeIce().force(0.0f);
    sandbox::SimInput idle;
    auto run = [&](const SimInput& in, float seconds) {
        for (int i = 0; i < int(seconds * 60.0f); ++i) {
            sim.update(in, sandbox::Simulation::kStep);
            sim.takeMessages();
        }
    };
    {
        // What Navel Pier's boats hold on the graphics card, walking its length on both sides: every handed-over
        // model's distance versions, and the full models of the ones within kPreload (from the pack check).
        size_t worst = 0, all = 0;
        glm::vec3 worstAt(0.0f);
        float lo = 1e9f, hi = -1e9f, zs = 0.0f;
        int n = 0;
        for (const auto& b : sim.boats().boats()) {
            lo = std::min(lo, b->current.position.x), hi = std::max(hi, b->current.position.x);
            zs += b->current.position.z, ++n;
        }
        for (float x = lo; n > 0 && x <= hi; x += 5.0f) {
            const glm::vec3 me(x, 0.0f, zs / float(n));
            // (The nearest kMaxFull models within kPreload have their full model in, as BoatPackView does.)
            std::map<size_t, float> nearest;
            size_t mb = 0;
            for (const auto& b : sim.boats().boats()) {
                if (g_boatCardMB.find(size_t(b->model)) == g_boatCardMB.end())
                    continue;
                const float dist = glm::length(b->current.position - me);
                if (dist < sandbox::water::BoatPackView::kPreload && (!nearest.count(size_t(b->model)) || dist < nearest[size_t(b->model)]))
                    nearest[size_t(b->model)] = dist;
            }
            std::vector<std::pair<float, size_t>> order;
            for (const auto& [m, dist] : nearest)
                order.emplace_back(dist, m);
            std::sort(order.begin(), order.end());
            std::map<size_t, bool> nearModels;
            for (size_t i = 0; i < order.size() && int(i) < sandbox::water::BoatPackView::kMaxFull; ++i)
                nearModels[order[i].second] = true;
            std::map<size_t, bool> seen;
            for (const auto& b : sim.boats().boats())
                if (const auto it = g_boatCardMB.find(size_t(b->model)); it != g_boatCardMB.end() && !seen[size_t(b->model)]) {
                    seen[size_t(b->model)] = true;
                    mb += it->second.second + (nearModels[size_t(b->model)] ? it->second.first : 0);
                }
            if (mb > worst)
                worst = mb, worstAt = me;
            all = 0;
            for (const auto& [m, cost] : g_boatCardMB)
                all += cost.first + cost.second;
        }
        if (!g_boatCardMB.empty()) {
            std::printf("    Navel Pier's boats on the card: at most %zu MB (x %.0f), %zu MB if every full model were in\n", worst, worstAt.x, all);
            check(worst < 350, "Navel Pier's boats fit beside the city on an 8 GB card (MB at the worst spot)", double(worst));
        }
    }
    Boat* moored = sim.boatOffPier(int(BoatModel::BigShoulders25));
    check(moored != nullptr, "a boat at Navel Pier", moored ? 1 : 0);
    if (!moored)
        return;
    // Out in open water south of the pier, heading away from it.
    glm::vec3 open = moored->current.position + glm::vec3(0.0f, 0.0f, -90.0f);
    check(world->groundHeight({open.x, open.z}) < -3.0f, "deep water off the pier, m", world->groundHeight({open.x, open.z}));
    Boat* b = sim.boats().spawn(int(BoatModel::BigShoulders25), open, 3.14159f);
    sim.putPlayerInBoat(*b);
    sandbox::SimInput go;
    go.drive.throttle = 0.5f;
    run(go, 14.0f);
    check(sim.boats().speed(*b) > 3.0f, "she's under way out on the lake, m/s", sim.boats().speed(*b));
    sandbox::SimInput f;
    f.enterExit = true;
    run(f, sandbox::Simulation::kStep);
    run(idle, 1.0f);
    check(sim.playerBoat() == nullptr && sim.deckBoat() == b && sim.player().state() == sandbox::Player::State::OnFoot,
          "F at the helm under way: up onto the deck", int(sim.player().state()));
    run(idle, 10.0f);
    const glm::vec3 local = glm::inverse(b->current.rotation) * (sim.player().feet() - b->current.position);
    check(sim.deckBoat() == b && std::abs(local.x) < 1.3f && std::abs(local.z) < 3.8f, "rides along on her deck while she idles on, m off the centreline",
          local.x);
    check(sim.boats().speed(*b) > 0.4f, "the engine idles on and she carries on, m/s", sim.boats().speed(*b));
    sandbox::SimInput walk;
    walk.move = {0.0f, 1.0f};
    {
        // Straight at her port side (camera yaw: 0 looks -Z, pi/2 looks +X).
        const glm::vec3 port = b->current.rotation * glm::vec3(1, 0, 0);
        walk.cameraYaw = std::atan2(port.x, -port.z);
    }
    run(walk, 3.0f);
    const glm::vec3 l2 = glm::inverse(b->current.rotation) * (sim.player().feet() - b->current.position);
    check(sim.deckBoat() == b && std::abs(l2.x) < 1.3f, "walks into the cockpit wall and stays aboard", l2.x);
    // Back to the wheel.
    const glm::vec3 helm = sim.boats().standPosition(*b);
    sim.player();
    run(idle, 0.5f);
    {
        // Walk back to the helm by steering toward it.
        for (int i = 0; i < 400 && sim.deckBoat(); ++i) {
            const glm::vec3 to = sim.boats().standPosition(*b) - sim.player().feet();
            if (glm::length(glm::vec2(to.x, to.z)) < 0.8f)
                break;
            sandbox::SimInput w;
            w.cameraYaw = std::atan2(to.x, -to.z);
            w.move = {0.0f, 0.6f};
            w.walk = true;
            run(w, sandbox::Simulation::kStep);
        }
    }
    (void)helm;
    run(f, sandbox::Simulation::kStep);
    check(sim.playerBoat() == b, "F by the helm takes the wheel again", sim.playerBoat() == b ? 1 : 0);

    // Into the water beside her (stopped), and climb aboard.
    run(idle, 0.0f);
    b->controls = {};
    sandbox::SimInput stop;
    stop.drive.brake = 0.6f;
    run(stop, 6.0f);
    run(idle, 6.0f);
    run(f, sandbox::Simulation::kStep); // up from the helm
    run(idle, 1.0f);
    const glm::vec3 side = b->current.position + b->current.rotation * glm::vec3(2.2f, 0.0f, -0.5f);
    sim.putPlayerInWater(side.x, side.z, 0.0f);
    run(idle, 1.5f);
    check(sim.player().swimming(), "in the water alongside", int(sim.player().state()));
    const float heel0 = sim.boats().heel(*b);
    run(f, sandbox::Simulation::kStep);
    check(sim.player().climbing(), "F alongside: he reaches up for her gunwale", int(sim.player().state()));
    float most = 0.0f;
    for (int i = 0; i < 60; ++i) {
        run(idle, 1.0f / 60.0f);
        most = std::max(most, std::abs(sim.boats().heel(*b) - heel0));
    }
    check(most > 1.0f, "she rolls toward him as he hangs on her side, degrees", most);
    run(idle, 3.0f);
    check(sim.player().state() == sandbox::Player::State::OnFoot && sim.deckBoat() == b, "and in about 3 s he's standing on her deck",
          int(sim.player().state()));
}

} // namespace


// The 12-23 playtest: driving past Navel Pier, 250 m from its seven moored boats, the simulation
// spent 30 ms a step in the boats (all seven woke up and ran their full hull sums at 240 Hz).
// Moored boats the player isn't near have to cost next to nothing, and still bob on the swell.
void costChecks()
{
    std::printf("Moored boats cost\n");
    if (std::getenv("COST_DEBUG") != nullptr)
        for (int m = 0; m < int(BoatModel::Count); ++m)
            std::printf("    %s: %zu hull corners, %.1f x %.1f m\n", boatCatalogue()[size_t(m)].name.c_str(), boatHull(m).vertices.size(),
                        boatCatalogue()[size_t(m)].hull.length, overallBeam(boatCatalogue()[size_t(m)].hull));
    Pond p(6.0f); // a fresh breeze: a real swell running
    const BoatModel lineUp[] = {BoatModel::Muskrat14, BoatModel::WaveWeasel, BoatModel::BigShoulders25, BoatModel::Largemouth20,
                                BoatModel::LazySusan22, BoatModel::MarineUnitRib, BoatModel::GoldCoast42};
    std::vector<Boat*> moored;
    float x = 0.0f;
    for (BoatModel m : lineUp) {
        const BoatDesign& d = boatCatalogue()[size_t(m)];
        x += 0.5f * overallBeam(d.hull) + 2.0f;
        Boat* b = p.boats.spawn(int(m), {x, -0.5f, 0.0f}, 0.0f);
        x += 0.5f * overallBeam(d.hull) + 2.0f;
        moored.push_back(b);
    }
    p.run(4.0f); // settle them on the water (no focus: everything awake)
    if (std::getenv("COST_DEBUG")) {
        const Surface& sf = p.water.surface();
        for (int i = 0; i < sf.count; ++i)
            std::printf("    wave %d: %.1f m long, %.3f m high\n", i, 6.2832f / sf.waves[size_t(i)].k, sf.waves[size_t(i)].amp);
    }
    for (Boat* b : moored)
        p.boats.moor(*b);
    // The cost is counted in wave sums (one pass over every wave), not timed: a busy CI runner
    // can make any step slow, but it can't change how much sea a step reads. The clock is
    // printed alongside for people reading the log.
    struct Cost {
        float sums = 0.0f;  // wave sums a step, on average
        float worst = 0.0f; // the most in any one step (after the first few)
        float ms = 0.0f;    // wall clock a step (printed, never checked)
    };
    auto timed = [&](glm::vec3 focus, float seconds, float& heave) {
        const int steps = std::max(1, int(seconds / kDt + 0.5f));
        Cost c;
        double total = 0.0, sums = 0.0;
        float lo = 1e9f, hi = -1e9f;
        for (int i = 0; i < steps; ++i) {
            p.water.step(kDt, p.wind, 0.0f, focus);
            const std::uint64_t s0 = waveSums();
            const auto t0 = std::chrono::steady_clock::now();
            p.boats.beforePhysics(p.water, p.wind, kDt, focus, true);
            total += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            const float n = float(waveSums() - s0);
            p.physics.step(kDt);
            p.boats.afterPhysics(kDt);
            sums += n;
            if (i > 10 || steps == 1)
                c.worst = std::max(c.worst, n);
            lo = std::min(lo, moored[2]->current.position.y);
            hi = std::max(hi, moored[2]->current.position.y);
        }
        heave = hi - lo;
        c.sums = float(sums / steps);
        c.ms = float(total / steps);
        return c;
    };
    float heave = 0.0f;
    const Cost near = timed({x * 0.5f, 0.0f, 40.0f}, 4.0f, heave);
    std::printf("    40 m off: %.0f wave sums a step (worst %.0f), %.2f ms here; the centre console heaves %.2f m\n", near.sums,
                near.worst, near.ms, heave);
    const Cost far = timed({x * 0.5f, 0.0f, 250.0f}, 6.0f, heave);
    std::printf("    250 m off: %.0f wave sums a step (worst %.0f), %.2f ms here; the centre console heaves %.2f m\n", far.sums,
                far.worst, far.ms, heave);
    // Before the fix the seven read the sea ~86,000 times a step (22-30 ms), both 40 m and
    // 250 m off; the grid under each hull reads it ~13,500 times up close and riding the swell ~140 far off.
    check(near.sums < 30000.0f, "seven moored boats 40 m off, all on their full hull sums: a small grid of the sea each (wave sums a step, was ~86,000)",
          near.sums);
    check(far.sums < 1000.0f, "seven moored boats 250 m from the player: next to no sea read a step (wave sums)", far.sums);
    check(far.worst < 2000.0f, "and never a heavy step (worst, wave sums)", far.worst);
    check(heave > 0.02f, "they still bob on the swell (m of heave)", heave);
    float drift = 0.0f;
    for (Boat* b : moored)
        drift = std::max(drift, glm::length(glm::vec2(0.5f * (b->mooringBow + b->mooringStern).x, 0.5f * (b->mooringBow + b->mooringStern).z) -
                                            glm::vec2(b->current.position.x, b->current.position.z)));
    check(drift < 1.0f, "and stay at their moorings (m off, worst)", drift);
    float tilt = 0.0f;
    for (Boat* b : moored)
        tilt = std::max(tilt, std::acos(std::clamp((b->current.rotation * glm::vec3(0, 1, 0)).y, -1.0f, 1.0f)) * 57.3f);
    check(tilt < 15.0f, "upright (worst tilt, degrees)", tilt);
    // Back near them: the full hull sums take over without a jolt.
    float worstTilt = 0.0f;
    for (int i = 0; i < 180; ++i) {
        timed({x * 0.5f, 0.0f, 40.0f}, kDt, heave);
        for (Boat* b : moored)
            worstTilt = std::max(worstTilt, std::acos(std::clamp((b->current.rotation * glm::vec3(0, 1, 0)).y, -1.0f, 1.0f)) * 57.3f);
    }
    check(worstTilt < 15.0f, "walking back up to them, they take over the full sums without a jolt (worst tilt, degrees)", worstTilt);
}


// The Skirl H6 hovercraft (BoatDesign::hover): engine off she floats on her raft; started, the lift fan fills the
// skirt and she rides a few cm clear; she climbs a beach and runs on over land on the cushion; she slides wide in a
// turn (no keel); left alone she settles back into the water.
void hoverChecks()
{
    std::printf("The hovercraft\n");
    const int m = int(BoatModel::SkirlH6);
    const BoatDesign& d = boatCatalogue()[size_t(m)];
    {
        Pond p;
        Boat* b = p.boats.spawn(m, {0.0f, -1.0f - boatRestWaterline(m), 0.0f}, 0.0f);
        p.run(10.0f, b);
        const float floated = b->current.position.y;
        check(b->last.displaced * kWaterDensity > 0.9f * d.mass, "off: floats on her raft, displaced share", b->last.displaced * kWaterDensity / d.mass);
        p.boats.take(*b);
        p.run(8.0f, b);
        std::printf("    started: cushion %.2f, skirt %.3f m over the water, raft up %.2f m, displaced %.0f kg\n", b->cushion, b->hoverGap,
                    b->current.position.y - floated, b->last.displaced * kWaterDensity);
        check(b->cushion > 0.95f, "the lift fan fills the skirt", b->cushion);
        check(b->hoverGap > 0.02f && b->hoverGap < 0.15f, "rides a few cm clear of the water, m", b->hoverGap);
        check(b->last.displaced * kWaterDensity < 0.1f * d.mass, "and the water hardly carries her, share", b->last.displaced * kWaterDensity / d.mass);
        // Flat out, then hard over: she slides (her heading swings well past her track).
        b->controls.throttle = 1.0f;
        p.run(40.0f, b);
        const float top = p.boats.speed(*b);
        b->controls.steer = 1.0f;
        float worstSlip = 0.0f;
        for (int i = 0; i < 60 * 6; ++i) {
            p.run(kDt, b);
            const glm::vec3 f = b->current.rotation * glm::vec3(0, 0, 1);
            const glm::vec2 v(b->velocity.x, b->velocity.z), fw(f.x, f.z);
            if (glm::length(v) > 3.0f)
                worstSlip = std::max(worstSlip, std::acos(std::clamp(glm::dot(glm::normalize(v), glm::normalize(fw)), -1.0f, 1.0f)) * 57.3f);
        }
        std::printf("    top %.1f m/s (%.0f knots); in a hard turn the heading swings %.0f deg off her track\n", top, top * 1.944f, worstSlip);
        check(worstSlip > 15.0f, "slides wide in a turn (no keel), deg", worstSlip);
        check(std::abs(p.boats.heel(*b)) < 15.0f, "and stays upright doing it, heel", std::abs(p.boats.heel(*b)));
        // Engine stopped: the skirt empties and she settles.
        b->controls = {};
        p.boats.leave(*b);
        p.run(15.0f, b);
        check(b->cushion < 0.05f && b->last.displaced * kWaterDensity > 0.9f * d.mass, "left alone: off the cushion, afloat again", b->cushion);
    }
    {
        // A beach: the bottom rises 1:15 from 2 m down at x = 30, out of the water at x = 60, to flat land 1 m up from x = 75.
        Pond p;
        p.boats.ground = [](glm::vec2 q) { return std::clamp(-3.0f + (q.x - 30.0f) / 15.0f, -6.0f, 0.0f); };
        Boat* b = p.boats.spawn(m, {0.0f, -1.0f - boatRestWaterline(m), 0.0f}, glm::half_pi<float>());
        p.boats.take(*b);
        p.run(6.0f, b);
        b->controls.throttle = 0.6f;
        float worstGap = 1.0f;
        for (int i = 0; i < 60 * 30 && b->current.position.x < 140.0f; ++i) {
            p.run(kDt, b);
            if (b->current.position.x > 40.0f)
                worstGap = std::min(worstGap, b->hoverGap);
        }
        const float ground = p.boats.ground({b->current.position.x, b->current.position.z});
        std::printf("    up the beach: at x %.0f m, %.2f m over the ground (%.2f), lowest skirt %.3f m, %.1f m/s\n", b->current.position.x,
                    b->current.position.y - ground, ground, worstGap, p.boats.speed(*b));
        check(b->current.position.x > 100.0f, "drives up the beach and on over land, x m", b->current.position.x);
        check(b->hoverGap > 0.0f && worstGap > -0.1f, "on the cushion all the way, skirt over the ground m", worstGap);
    }
}


// The Nautilid 3 submarine (BoatDesign::submarine): she floats surfaced on her tanks; Ctrl held floods them and
// takes her down; let go she holds her depth; she runs and turns under water; Space held brings her up and blows the
// tanks; and nobody counts her sunk for being under.
void subChecks()
{
    std::printf("The submarine\n");
    const int m = int(BoatModel::Nautilid3);
    const BoatDesign& d = boatCatalogue()[size_t(m)];
    Pond p;
    p.bed = -60.0f;
    Boat* b = p.boats.spawn(m, {0.0f, -1.0f - boatRestWaterline(m), 0.0f}, 0.0f);
    if (std::getenv("SUB_DEBUG"))
        for (int i = 0; i < 10; ++i) {
            p.run(1.0f, b);
            std::printf("      t %d keel %.2f displaced %.0f vy %.2f\n", i, b->current.position.y, b->last.displaced * kWaterDensity, b->velocity.y);
        }
    p.run(10.0f, b);
    std::printf("    surfaced: keel %.2f m under, the model's %.2f\n", -1.0f - b->current.position.y, boatRestWaterline(m));
    check(b->depth <= 0.0f && std::abs(b->last.displaced * kWaterDensity / d.mass - 1.0f) < 0.04f, "surfaced: floats on her tanks, top out", b->depth);
    p.boats.take(*b);
    b->controls.dive = 1.0f;
    p.run(40.0f, b);
    std::printf("    diving 40 s: tanks %.2f, top %.1f m down, sinking %.2f m/s, displaced %.0f kg (needs %.0f kg of ballast to hang)\n",
                b->mainBallast, b->depth, -b->velocity.y, b->last.displaced * kWaterDensity, b->last.displaced * kWaterDensity - d.mass);
    check(b->mainBallast > 0.99f && b->depth > 4.0f, "Ctrl floods the tanks and takes her down, m", b->depth);
    check(!b->sunk, "and she isn't counted sunk", b->sunk ? 1.0 : 0.0);
    b->controls.dive = 0.0f;
    p.run(8.0f, b);
    const float held = b->depth;
    p.run(15.0f, b);
    std::printf("    let go: %.2f m down, then %.2f m 15 s later\n", held, b->depth);
    check(std::abs(b->depth - held) < 0.8f, "let go, she holds her depth, m drift", std::abs(b->depth - held));
    b->controls.throttle = 1.0f;
    p.run(40.0f, b);
    const float top = p.boats.speed(*b);
    std::printf("    flat out under water: %.2f m/s (%.1f knots), trim %.1f heel %.1f, %.1f m down\n", top, top * 1.944f, p.boats.trim(*b),
                p.boats.heel(*b), b->depth);
    check(top > 0.8f * d.topSpeed && top < 1.25f * d.topSpeed, "makes her speed under water (share)", top / d.topSpeed);
    check(std::abs(p.boats.trim(*b)) < 8.0f && std::abs(p.boats.heel(*b)) < 8.0f, "and stays level", std::abs(p.boats.trim(*b)) + std::abs(p.boats.heel(*b)));
    const float h0 = headingOf(*b);
    b->controls.steer = 1.0f;
    p.run(4.0f, b);
    const float turned = std::atan2(std::sin(headingOf(*b) - h0), std::cos(headingOf(*b) - h0));
    check(turned < -0.3f, "the lateral thruster turns her right, rad", turned);
    b->controls = {};
    b->controls.dive = -1.0f;
    float up = 0.0f;
    for (int i = 0; i < 120 * 60 && !(b->depth <= 0.0f && b->mainBallast <= 0.0f); ++i) {
        p.run(kDt, b);
        up += kDt;
    }
    p.run(10.0f, b);
    std::printf("    Space: surfaced in %.0f s, tanks %.2f, top %.2f m out\n", up, b->mainBallast, -b->depth);
    check(b->depth <= 0.0f && b->mainBallast <= 0.0f, "Space brings her up and blows the tanks", b->depth);
    check(std::abs(b->last.displaced * kWaterDensity / d.mass - 1.0f) < 0.05f, "and she floats on them again", b->last.displaced * kWaterDensity / d.mass);
}


// Boats through the year (water/BoatSeasons.h; vvslov 01-02: the lake freezes, boats are for the warm months):
// out of the water before the ice, back in after it, nobody's boat (Teo's least of all) left in the ice.
void seasonChecks()
{
    using namespace sandbox;
    using namespace sandbox::water;
    std::printf("Boats through the year\n");
    {
        int early = 0, byDeadline = 0, late = 0, n = 2000;
        float lo = 1e9f, hi = -1e9f, launchLo = 1e9f, launchHi = -1e9f;
        for (int i = 0; i < n; ++i) {
            const BoatCalendar c = boatCalendar(uint64_t(i) * 7919u + 3u);
            lo = std::min(lo, c.haul), hi = std::max(hi, c.haul);
            launchLo = std::min(launchLo, c.launch), launchHi = std::max(launchHi, c.launch);
            early += c.haul < kHaulFrom + 10.0f;
            byDeadline += c.haul <= kHaulBy;
            late += c.haul > kLastOut;
        }
        check(lo >= kHaulFrom && hi <= kLastOut, "every boat comes out between 1 October and 15 November (latest, day)", hi);
        check(byDeadline > n * 80 / 100 && byDeadline < n * 92 / 100, "most by the slips' 31 October deadline, a few stragglers (share %)",
              100.0 * byDeadline / n);
        check(early > n / 20, "the first ones in early October (share %)", 100.0 * early / n);
        check(launchLo >= kLaunchFrom && launchHi <= kLaunchBy, "back in between 21 April and 1 June (latest, day)", launchHi);
        const BoatCalendar mid;
        const int trailer = int(BoatModel::BigShoulders25), tug = int(BoatModel::OreDog), yacht = int(BoatModel::Fulgore118);
        check(!inSeason(trailer, mid, 20.0f, 0.0f, 1.0f) && !inSeason(yacht, mid, 20.0f, 0.0f, 1.0f), "nobody's boat is in on 20 January", 0.0);
        check(inSeason(tug, mid, 20.0f, 0.0f, 1.0f) && !inSeason(tug, mid, 20.0f, 0.9f, 0.0f),
              "the tug works the winter where the water's open, not where it's frozen", 0.0);
        check(inSeason(trailer, mid, 190.0f, 0.0f, 20.0f), "in on 9 July", 0.0);
        check(!inSeason(trailer, mid, 190.0f, 0.5f, 20.0f), "never with ice in its slip", 0.0);
        check(!inSeason(trailer, mid, 140.0f, 0.0f, 2.5f) && inSeason(trailer, mid, 140.0f, 0.0f, 9.0f),
              "a cold spring holds the launch back (water under 4 C)", 0.0);
        check(winterKind(int(BoatModel::SkirlH6)) == WinterKind::YearRound && winterKind(int(BoatModel::Fulgore118)) == WinterKind::Away,
              "the hovercraft stays out, the 37 m yacht is laid up away", 0.0);
    }

    sandbox::WorldSettings settings;
    auto world = std::make_shared<const sandbox::World>(settings);
    sandbox::Simulation::deterministic = true;
    sandbox::Simulation sim(world);
    sim.holdWhenWasted = true;
    sim.weather().setRegime(sandbox::weather::Regime::Fair, true);
    sim.lakeIce().force(0.0f);
    const glm::vec3 far(0.0f, 0.0f, -6000.0f); // the player well away from every harbour
    auto inWater = [&]() {
        int n = 0;
        for (const auto& b : sim.berths())
            n += b.boat != nullptr;
        return n;
    };
    auto stored = [&]() {
        int n = 0;
        for (const auto& s : sim.storedBoats())
            n += s.model >= 0;
        return n;
    };
    sim.weather().setDayOfYear(190.0f);
    sim.stepBoatSeasons(far, true);
    const int summer = inWater();
    const int berths = int(sim.berths().size());
    int trailerable = 0, yearRound = 0;
    for (const auto& b : sim.berths()) {
        trailerable += b.yard >= 0;
        yearRound += winterKind(b.model) == WinterKind::YearRound;
    }
    std::printf("    %d berths, %d with a winter yard, %d year-round; %zu yards; trailer model %d\n", berths, trailerable, yearRound,
                sim.boatYards().size(), sim.boatTrailerModel());
    for (const auto& y : sim.boatYards())
        std::printf("      %s: %zu spots at %.0f %.0f\n", y.name.c_str(), y.spots.size(), y.centre.x, y.centre.y);
    check(summer == berths && berths > 20, "every berth's boat is in the water in July", summer);
    // Through the autumn a day at a time, nobody about: the marina empties over the month.
    int atDeadline = -1, prev = summer;
    bool steady = true;
    for (float day = 265.0f; day <= 330.0f; day += 1.0f) {
        sim.weather().setDayOfYear(day);
        for (int k = 0; k < 130; ++k)
            sim.stepBoatSeasons(far); // (2 s of decisions: a whole day decides once)
        const int now = inWater();
        steady = steady && now <= prev;
        prev = now;
        if (int(day) == int(kHaulBy) + 1)
            atDeadline = now;
    }
    const int winter = inWater();
    std::printf("    in the water: %d in July, %d on 1 November, %d by 26 November\n", summer, atDeadline, winter);
    check(steady, "the marina only empties through the autumn (none go back in)", prev);
    check(atDeadline > winter && atDeadline < summer * 3 / 10 + yearRound, "most are out by 1 November, a few stragglers left", atDeadline);
    check(winter == yearRound, "by late November only the year-round boats are in the water", winter);
    check(stored() == (sim.boatTrailerModel() >= 0 ? trailerable : 0), "the trailerable ones are on trailers in the yards", stored());
    // Spring.
    sim.weather().setDayOfYear(175.0f);
    sim.stepBoatSeasons(far, true);
    check(inWater() == summer && stored() == 0, "all back in the water by late June (a jump in the date: at once)", inWater());
    // A jump to January in sight of the marina: at once, all the same (a load, a new game).
    sim.weather().setDayOfYear(15.0f);
    sim.stepBoatSeasons(sim.berths().front().at, true);
    check(inWater() == yearRound, "a new game in January: the harbours are empty but for the working boats", inWater());

    // Teo's boat left in the water in the autumn: the ice comes in and the harbour hauls her out.
    sim.weather().setDayOfYear(190.0f);
    sim.stepBoatSeasons(far, true);
    Boat* mine = nullptr;
    for (const auto& b : sim.berths())
        if (b.boat && winterKind(b.model) == WinterKind::Trailer && (b.yard >= 0 || sim.boatTrailerModel() < 0))
            mine = b.boat;
    check(mine != nullptr, "a trailerable boat to own", mine ? 1 : 0);
    if (!mine)
        return;
    const int myModel = mine->model;
    const glm::vec3 myHome = mine->home;
    mine->owned = true;
    mine->uid = 7;
    sim.stepBoatSeasons(far, true);
    sim.weather().setDayOfYear(335.0f); // early December
    sim.stepBoatSeasons(far, true);
    bool stillIn = false;
    for (const auto& b : sim.boats().boats())
        stillIn = stillIn || (b->owned && b->uid == 7 && !b->carrier);
    check(stillIn, "his boat isn't taken out just for the date (he looks after it)", stillIn);
    sim.lakeIce().force(0.3f);
    sim.stepBoatSeasons(far, true);
    const Simulation::StoredBoat* his = nullptr;
    for (const auto& s : sim.storedBoats())
        if (s.model >= 0 && s.uid == 7)
            his = &s;
    bool told = false;
    for (const std::string& m : sim.takeMessages())
        told = told || m.find("hauled your") != std::string::npos;
    check(his != nullptr && told, "ice round his boat: the harbour hauls her out and tells him", his ? 1 : 0);
    bool frozen = false;
    for (const auto& b : sim.boats().boats())
        frozen = frozen || (b->owned && b->uid == 7 && !b->carrier);
    check(!frozen, "and she isn't left in the ice", frozen);
    // Saved and loaded: still out, still his, and her slip doesn't grow a second one.
    {
        std::ostringstream out;
        sim.saveBoats(out);
        const std::string text = out.str();
        check(text.find(sim.boatTrailerModel() >= 0 ? " yard" : " laidup") != std::string::npos, "saved as hauled out", 0.0);
        sim.clearOwnedBoats();
        std::istringstream in(text);
        for (std::string line; std::getline(in, line);)
            sim.loadBoatLine(line);
        sim.finishBoatLoad();
        int mineNow = 0;
        for (const auto& s : sim.storedBoats())
            mineNow += s.model == myModel && s.uid == 7;
        check(mineNow == 1, "loaded: his boat is back on its trailer, once", mineNow);
        sim.lakeIce().force(0.0f);
        sim.weather().setDayOfYear(175.0f);
        sim.stepBoatSeasons(far, true);
        int his2 = 0, npcs = 0;
        for (const auto& b : sim.boats().boats()) {
            his2 += b->owned && b->uid == 7 && !b->carrier;
            npcs += !b->owned && b->model == myModel && glm::length(b->current.position - myHome) < 3.0f;
        }
        check(his2 == 1 && npcs == 0, "in June the harbour puts her back at her own slip, and nobody else's boat is in it", his2 * 10 + npcs);
    }
}

// The winter yard near the player: trailers out in the world with their boats on the bunks, steady, the boat's weight on
// the trailer; backed into the water, a boat floats off.
void yardChecks()
{
    using namespace sandbox;
    using namespace sandbox::water;
    std::printf("Boats on their trailers in the winter yard\n");
    if (Simulation::boatTrailerOverride == -2) {
        // No Slipway pack on this machine: a flatbed trailer stands in for it (its bunks' place is the Slipway's).
        const auto& list = carCatalogue();
        for (size_t i = 0; i < list.size() && Simulation::boatTrailerOverride < 0; ++i)
            if (carSlug(list[i]) == "tollgate-slipway-24" && !list[i].hidden)
                Simulation::boatTrailerOverride = int(i);
        for (size_t i = 0; i < list.size() && Simulation::boatTrailerOverride < 0; ++i)
            if (list[i].physics.trailer && list[i].livery == Livery::Flatbed && !list[i].hidden)
                Simulation::boatTrailerOverride = int(i);
        if (Simulation::boatTrailerOverride < 0)
            Simulation::boatTrailerOverride = -2;
    }
    sandbox::WorldSettings settings;
    auto world = std::make_shared<const sandbox::World>(settings);
    sandbox::Simulation::deterministic = true;
    sandbox::Simulation sim(world);
    sim.holdWhenWasted = true;
    sim.weather().setRegime(sandbox::weather::Regime::Fair, true);
    std::printf("    trailer: %s (%d)\n", sim.boatTrailerModel() >= 0 ? carCatalogue()[size_t(sim.boatTrailerModel())].model.c_str() : "none",
                sim.boatTrailerModel());
    check(sim.boatTrailerModel() >= 0, "a trailer to put them on", sim.boatTrailerModel());
    if (sim.boatTrailerModel() < 0)
        return;
    int spots = 0;
    for (const auto& y : sim.boatYards()) {
        spots += int(y.spots.size());
        std::printf("      %s: %zu spots at %.0f %.0f\n", y.name.c_str(), y.spots.size(), y.centre.x, y.centre.y);
    }
    check(!sim.boatYards().empty() && spots > 10, "winter yards by the harbours (spots)", spots);
    sim.weather().setDayOfYear(15.0f);
    sim.stepBoatSeasons(glm::vec3(0.0f, 0.0f, -6000.0f), true);
    // Walk up to the first yard.
    const auto& yard = sim.boatYards().front();
    const glm::vec3 me = yard.spots.front().at + glm::vec3(0.0f, 0.0f, -14.0f);
    sim.spawnPlayer(me, 0.0f);
    SimInput idle;
    for (int i = 0; i < 60 * 8; ++i) {
        sim.update(idle, Simulation::kStep);
        sim.takeMessages();
    }
    int out = 0, steady = 0;
    float worstGap = 0.0f;
    for (const auto& st : sim.storedBoats()) {
        if (st.model < 0 || !st.trailer || !st.boat)
            continue;
        ++out;
        const Car* car = sim.cars().byId(st.trailer);
        if (!car)
            continue;
        const glm::vec3 local = glm::inverse(car->current.rotation) * (st.boat->current.position - car->current.position);
        const float gap = glm::length(local - st.boat->carriedAt);
        worstGap = std::max(worstGap, gap);
        const float tilt = glm::degrees(std::acos(std::clamp((car->current.rotation * glm::vec3(0, 1, 0)).y, -1.0f, 1.0f)));
        steady += glm::length(car->vehicle->state().velocity) < 0.05f && tilt < 6.0f && car->current.position.y > st.at.y - 0.5f;
    }
    std::printf("    %d trailers out by the player, %d standing still and level, boats within %.3f m of their bunks\n", out, steady, worstGap);
    check(out > 0, "trailers with their boats stand in the yard near the player", out);
    check(steady == out, "standing still and level on the ground, boats aboard", steady);
    check(worstGap < 0.05f, "each boat sits on its trailer's bunks (m off)", worstGap);
    // Away from the yard: packed away again.
    sim.spawnPlayer(me + glm::vec3(0.0f, 0.0f, -600.0f), 0.0f);
    for (int i = 0; i < 60 * 2; ++i)
        sim.update(idle, Simulation::kStep);
    int still = 0;
    for (const auto& st : sim.storedBoats())
        still += st.model >= 0 && st.trailer;
    check(still == 0, "and packed away once he's gone", still);
    Simulation::boatTrailerOverride = -2;
}

int main(int argc, char** argv)
{
    if (argc > 2 && std::string(argv[1]) == "export") {
        // Boats B1: the game's own numbers for build_boat.py (RedlineBoatChecks export tools/boats/designs [slug]).
        for (size_t m = 0; m < sandbox::water::boatCatalogue().size(); ++m) {
            const std::string slug = sandbox::water::boatSlug(int(m));
            if (argc > 3 && slug != argv[3])
                continue;
            const std::string path = std::string(argv[2]) + "/" + slug + ".json";
            if (FILE* f = std::fopen(path.c_str(), "wb")) {
                const std::string j = sandbox::water::boatDesignJson(int(m));
                std::fwrite(j.data(), 1, j.size(), f);
                std::fclose(f);
                std::printf("wrote %s\n", path.c_str());
            }
        }
        return 0;
    }
    if (argc > 1 && std::string(argv[1]) == "packs") {
        // Only vvslov's boat models and their loader (quick, for a machine with the packs).
        packChecks();
        packLoaderChecks();
        std::printf(g_failures ? "%d check(s) FAILED\n" : "All boat checks passed\n", g_failures);
        return g_failures ? 1 : 0;
    }
    if (argc > 1 && std::string(argv[1]) == "game") {
        gameChecks();
        std::printf(g_failures ? "%d check(s) FAILED\n" : "All boat checks passed\n", g_failures);
        return g_failures ? 1 : 0;
    }
    if (argc > 1 && std::string(argv[1]) == "cost") {
        costChecks();
        std::printf(g_failures ? "%d check(s) FAILED\n" : "All boat checks passed\n", g_failures);
        return g_failures ? 1 : 0;
    }
    if (argc > 2 && std::string(argv[1]) == "roster") {
        // One boat's float, trim and speed (RedlineBoatChecks roster N), or N up to M.
        const int from = std::atoi(argv[2]);
        rosterChecks(from, argc > 3 ? std::atoi(argv[3]) : from + 1);
        std::printf(g_failures ? "%d check(s) FAILED\n" : "All boat checks passed\n", g_failures);
        return g_failures ? 1 : 0;
    }
    if (argc > 1 && std::string(argv[1]) == "pack") {
        // The handed-over models against the physics, and the roster from model N on (RedlineBoatChecks pack [N]).
        packChecks();
        rosterChecks(argc > 2 ? std::atoi(argv[2]) : 0);
        walkChecks(argc > 2 ? std::atoi(argv[2]) : 0);
        std::printf(g_failures ? "%d check(s) FAILED\n" : "All boat checks passed\n", g_failures);
        return g_failures ? 1 : 0;
    }
    if (argc > 1 && std::string(argv[1]) == "sub") {
        subChecks();
        std::printf(g_failures ? "%d check(s) FAILED\n" : "All boat checks passed\n", g_failures);
        return g_failures ? 1 : 0;
    }
    if (argc > 1 && std::string(argv[1]) == "hover") {
        hoverChecks();
        std::printf(g_failures ? "%d check(s) FAILED\n" : "All boat checks passed\n", g_failures);
        return g_failures ? 1 : 0;
    }
    if (argc > 1 && std::string(argv[1]) == "walk") {
        walkChecks(argc > 2 ? std::atoi(argv[2]) : 0);
        std::printf(g_failures ? "%d check(s) FAILED\n" : "All boat checks passed\n", g_failures);
        return g_failures ? 1 : 0;
    }
    if (argc > 1 && std::string(argv[1]) == "deck") {
        deckChecks();
        std::printf(g_failures ? "%d check(s) FAILED\n" : "All boat checks passed\n", g_failures);
        return g_failures ? 1 : 0;
    }
    if (argc > 1 && std::string(argv[1]) == "audio") {
        audioChecks();
        std::printf(g_failures ? "%d check(s) FAILED\n" : "All boat checks passed\n", g_failures);
        return g_failures ? 1 : 0;
    }
    if (argc > 1 && std::string(argv[1]) == "swim") {
        swimChecks();
        std::printf(g_failures ? "%d check(s) FAILED\n" : "All boat checks passed\n", g_failures);
        return g_failures ? 1 : 0;
    }
    if (argc > 1 && std::string(argv[1]) == "damage") {
        damageChecks();
        std::printf(g_failures ? "%d check(s) FAILED\n" : "All boat checks passed\n", g_failures);
        return g_failures ? 1 : 0;
    }
    if (argc > 1 && std::string(argv[1]) == "season") {
        seasonChecks();
        yardChecks();
        std::printf(g_failures ? "%d check(s) FAILED\n" : "All boat checks passed\n", g_failures);
        return g_failures ? 1 : 0;
    }
    if (argc > 1 && std::string(argv[1]) == "wakes") {
        wakeChecks();
        std::printf(g_failures ? "%d check(s) FAILED\n" : "All boat checks passed\n", g_failures);
        return g_failures ? 1 : 0;
    }
    const int kBS = int(BoatModel::BigShoulders25);
    const BoatDesign& d = boatCatalogue()[size_t(kBS)];
    const HullModel& hull = boatHull(kBS);

    // Sunday night playtest: four traffic boats far out on the lake ran the full hull sums every step
    // (the slow motion). Far from the player a boat under way cruises on the cheap model instead.
    std::printf("Far boats cruise cheaply\n");
    {
        Pond p;
        Boat* far = p.boats.spawn(kBS, {1000.0f, -1.0f - boatRestWaterline(kBS), 0.0f}, 0.0f);
        p.boats.take(*far);
        far->controls.throttle = 0.6f;
        far->controls.steer = 0.3f;
        float last = headingOf(*far), turned = 0.0f; // (unwrapped)
        const auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < 60 * 20; ++i) {
            p.water.step(kDt, p.wind, 0.0f, {0.0f, 0.0f, 0.0f});
            p.boats.beforePhysics(p.water, p.wind, kDt, {0.0f, 0.0f, 0.0f}, true);
            p.physics.step(kDt);
            p.boats.afterPhysics(kDt);
            const float h = headingOf(*far);
            turned += std::atan2(std::sin(h - last), std::cos(h - last));
            last = h;
        }
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / (60.0 * 20.0);
        const float speed = glm::length(glm::vec2(far->velocity.x, far->velocity.z));
        const float off = std::abs(far->current.position.y - (-1.0f - boatRestWaterline(kBS)));
        check(far->coarse, "a boat under way 1 km from the player uses the cheap cruise", 1.0);
        check(speed > 0.3f * d.topSpeed && speed < d.topSpeed, "and still makes way at about its throttle, m/s", speed);
        check(off < 0.3f, "riding at its waterline, m off", off);
        check(turned < -0.2f, "and turns the way the helm says (right = heading falls), rad", turned);
        {
            // The same boat with the full hull sums, for comparison.
            Pond q;
            Boat* near = q.boats.spawn(kBS, {0.0f, -1.0f - boatRestWaterline(kBS), 0.0f}, 0.0f);
            q.boats.take(*near);
            near->controls.throttle = 0.6f;
            const auto n0 = std::chrono::steady_clock::now();
            q.run(2.0f, near);
            const double full = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - n0).count() / 120.0;
            std::printf("    %.3f ms a step with the full hull model\n", full);
        }
        for (int m : {int(BoatModel::GoldCoast42), int(BoatModel::OreDog), int(BoatModel::WaterTaxi), int(BoatModel::Brannigan)}) {
            Pond q(12.0f);
            Boat* near = q.boats.spawn(m, {0.0f, -1.0f - boatRestWaterline(m), 0.0f}, 0.0f);
            q.boats.take(*near);
            near->controls.throttle = 0.6f;
            const auto n0 = std::chrono::steady_clock::now();
            q.run(2.0f, near);
            const double full = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - n0).count() / 120.0;
            std::printf("    %.3f ms a step for the %s in a 12 m/s sea, full hull model\n", full, boatSlug(m).c_str());
        }
        std::printf("    %.3f ms a step for the far boat (physics world included)\n", ms);
        check(ms < 1.0, "cheaply, ms a step", ms);
    }

    packChecks();
    walkChecks();
    packLoaderChecks();
    seasonChecks();
    yardChecks();
    std::printf("%s (%s, %s): %zu hull triangles\n", d.name.c_str(), d.maker.c_str(), d.style.c_str(), hull.triangles.size());

    std::printf("The hull\n");
    {
        // Sink it to the gunwale in flat water: the shell's whole volume.
        FlatWater flat;
        flat.level = d.hull.depth; // to the gunwale at the transom
        HullPose pose;
        pose.centreOfMass = {0.0f, 0.6f, 0.0f};
        HydroMemory mem;
        const HydroForces f = hullForces(hull, pose, flat, d.tuning, mem, kDt);
        check(f.displaced > 9.0f && f.displaced < 20.0f, "volume to the gunwale, m^3 (25 ft deep V ~ 12-16)", f.displaced);
        const float sideways = (std::abs(f.buoyancy.x) + std::abs(f.buoyancy.z)) / std::max(f.buoyancy.y, 1.0f);
        check(sideways < 0.01f, "the pressure all round pushes straight up (sideways share)", sideways);
        // Reserve buoyancy: floats with the weight of the boat and 3 t of water in it.
        check(f.displaced * kWaterDensity > d.mass * 2.5f, "reserve buoyancy over 2.5x its weight", f.displaced * kWaterDensity / d.mass);
        check(std::abs(ittcFriction(1.0e8f) - 0.00208f) < 0.0001f, "ITTC 1957 line at Rn 1e8 (0.00208)", ittcFriction(1.0e8f));
    }

    std::printf("Floating at rest\n");
    {
        Pond p;
        Boat* b = p.boats.spawn(kBS, {0.0f, -1.0f, 0.0f}, 0.3f);
        p.run(25.0f, b);
        const float weightShare = b->last.displaced * kWaterDensity / d.mass;
        check(std::abs(weightShare - 1.0f) < 0.03f, "displaces its own weight of water", weightShare);
        const float keelDepth = -1.0f - (b->current.position.y);
        check(keelDepth > 0.3f && keelDepth < 0.65f, "draft at the keel, m (real 25 ft CC ~0.45)", keelDepth);
        check(std::abs(p.boats.trim(*b)) < 3.0f, "sits level fore and aft, degrees", p.boats.trim(*b));
        check(std::abs(p.boats.heel(*b)) < 1.0f, "sits upright, degrees", p.boats.heel(*b));
        check(std::abs(b->velocity.y) < 0.05f, "settled (vertical speed)", b->velocity.y);
        const float deckAbove = b->current.position.y + d.deckY - (-1.0f);
        check(deckAbove > 0.05f, "the cockpit sole is above the water (self-bailing), m", deckAbove);
    }

    std::printf("Rolling back upright\n");
    {
        Pond p;
        Boat* b = p.boats.spawn(kBS, {0.0f, -1.0f, 0.0f}, 0.0f);
        p.run(10.0f, b);
        redline::physics::PhysicsWorld& w = p.physics;
        const glm::quat tilted = glm::angleAxis(glm::radians(20.0f), glm::vec3(0, 0, 1)) * b->current.rotation;
        w.bodies().SetRotation(b->body, redline::physics::toJolt(tilted), JPH::EActivation::Activate);
        p.boats.afterPhysics(kDt);
        // Time the first two upright crossings: half a roll period apart.
        float last = p.boats.heel(*b), t = 0.0f, first = -1.0f, second = -1.0f;
        for (int i = 0; i < 60 * 12; ++i) {
            p.run(kDt, b);
            t += kDt;
            const float h = p.boats.heel(*b);
            if ((h > 0.0f) != (last > 0.0f)) {
                if (first < 0.0f)
                    first = t;
                else if (second < 0.0f)
                    second = t;
            }
            last = h;
        }
        const float period = second > 0.0f ? 2.0f * (second - first) : 0.0f;
        check(period > 1.2f && period < 4.5f, "roll period, s (beamy deep V ~2-3)", period);
        check(std::abs(p.boats.heel(*b)) < 2.0f, "back upright after 12 s, degrees", p.boats.heel(*b));
    }

    float topSpeed = 0.0f;
    std::printf("Full throttle\n");
    {
        Pond p;
        Boat* b = p.boats.spawn(kBS, {0.0f, -1.0f, 0.0f}, 0.0f);
        p.run(5.0f, b);
        p.boats.take(*b);
        b->controls.throttle = 1.0f;
        float planeAt = -1.0f, maxTrim = 0.0f;
        for (int i = 0; i < 60 * 50; ++i) {
            p.run(kDt, b);
            const float s = p.boats.speed(*b);
            if (planeAt < 0.0f && s > 10.0f)
                planeAt = float(i) * kDt;
            maxTrim = std::max(maxTrim, p.boats.trim(*b));
        }
        topSpeed = p.boats.speed(*b);
        std::printf("    top speed %.1f m/s (%.0f mph), trim %.1f deg, lift %.0f N, max trim %.1f, wet %.1f m2\n", topSpeed,
                    topSpeed * 2.237f, p.boats.trim(*b), b->last.dynamicLift, maxTrim, b->last.wetArea);
        check(topSpeed > 17.0f && topSpeed < 24.0f, "top speed, m/s (300 hp 25 ft CC: 40-52 mph)", topSpeed);
        check(planeAt > 2.0f && planeAt < 12.0f, "onto the plane (10 m/s) in, s", planeAt);
        check(p.boats.trim(*b) > 1.0f && p.boats.trim(*b) < 7.0f, "running trim on the plane, degrees bow up", p.boats.trim(*b));
        check(maxTrim < 14.0f, "the bow rises getting over the hump but not straight up, degrees", maxTrim);
        check(b->last.dynamicLift > 0.25f * d.mass * 9.81f, "the water's push carries a good share of the weight on the plane",
              b->last.dynamicLift / (d.mass * 9.81f));
        check(std::abs(p.boats.heel(*b)) < 3.0f, "runs straight and level, heel degrees", p.boats.heel(*b));
        check(std::abs(headingOf(*b)) < 0.1f, "holds its heading with the wheel centred, rad", headingOf(*b));

        // Hard right at speed.
        const float h0 = headingOf(*b);
        const glm::vec3 p0 = b->current.position;
        b->controls.steer = 1.0f;
        float maxHeel = 0.0f;
        p.run(1.5f, b);
        const float turned = headingOf(*b) - h0;
        // The driver's right is -X: heading (atan2(x, z)) goes negative.
        check(turned < -0.2f, "the wheel to the right turns the boat right, rad in 1.5 s", turned);
        for (int i = 0; i < 60 * 6; ++i) {
            p.run(kDt, b);
            maxHeel = std::max(maxHeel, p.boats.heel(*b));
        }
        check(maxHeel > 3.0f && maxHeel < 30.0f, "banks into the turn (heel right), degrees", maxHeel);
        check(p.boats.heel(*b) > 0.0f, "and is still leaning in, not out, once the turn settles, degrees", p.boats.heel(*b));
        // Radius from speed and yaw rate.
        const float yawRate = std::abs(b->angularVelocity.y);
        const float radius = p.boats.speed(*b) / std::max(yawRate, 1e-3f);
        check(radius > 10.0f && radius < 70.0f, "turning circle radius at full lock, m", radius);
        check(p.boats.speed(*b) > 6.0f, "keeps way on through the turn, m/s", p.boats.speed(*b));
        (void)p0;
    }

    std::printf("Astern\n");
    {
        Pond p;
        Boat* b = p.boats.spawn(kBS, {0.0f, -1.0f, 0.0f}, 0.0f);
        p.run(5.0f, b);
        p.boats.take(*b);
        b->controls.throttle = -1.0f;
        p.run(20.0f, b);
        const float along = glm::dot(b->velocity, b->current.rotation * glm::vec3(0, 0, 1));
        check(along < -1.0f && along > -5.0f, "backs up slowly, m/s", along);
    }

    std::printf("A gale on the lake\n");
    {
        Pond p(22.0f);
        p.wind = {22.0f, 0.0f};
        Boat* b = p.boats.spawn(kBS, {0.0f, -1.0f, 0.0f}, 1.2f);
        p.boats.take(*b);
        float worstHeel = 0.0f, hardestSlam = 0.0f, maxGap = 0.0f;
        double wetSum = 0.0;
        int n = 0;
        // Idle 30 s side-on to the sea, then run into it.
        for (int i = 0; i < 60 * 60; ++i) {
            if (i == 60 * 30) {
                b->controls.throttle = 0.7f;
                b->controls.steer = 0.0f;
            }
            p.run(kDt, b);
            worstHeel = std::max(worstHeel, std::abs(p.boats.heel(*b)));
            hardestSlam = std::max(hardestSlam, b->last.slam);
            const float surface = p.water.heightAt({b->current.position.x, b->current.position.z});
            maxGap = std::max(maxGap, std::abs(b->current.position.y + 0.45f - surface));
            wetSum += b->last.wetArea;
            ++n;
        }
        std::printf("    Hs %.2f m, worst heel %.1f, slam %.0f N, gap %.2f\n", p.water.hsNow(), worstHeel, hardestSlam, maxGap);
        check(p.water.hsNow() > 1.0f, "the sea is up (Hs, m)", p.water.hsNow());
        check(worstHeel < 55.0f, "never goes over, worst heel degrees", worstHeel);
        check(worstHeel > 4.0f, "but the sea throws it about, worst heel degrees", worstHeel);
        check(hardestSlam > 0.3f * d.mass * 9.81f, "slams coming off the waves (impact load / weight)", hardestSlam / (d.mass * 9.81f));
        check(maxGap < 2.5f, "rides the waves (never far from the surface), m", maxGap);
        check(wetSum / n > 2.0, "keeps its bottom in the water on average, m^2", wetSum / n);
    }

    std::printf("Left alone in the wind\n");
    {
        Pond p;
        p.wind = {15.0f, 0.0f};
        Boat* drift = p.boats.spawn(kBS, {0.0f, -1.0f, 0.0f}, 0.0f);
        Boat* moored = p.boats.spawnMoored(kBS, {0.0f, -1.0f, 60.0f}, 0.0f);
        Boat* anchored = p.boats.spawn(kBS, {0.0f, -1.0f, 120.0f}, 0.0f);
        p.boats.leave(*anchored);
        p.run(40.0f, drift);
        const float drifted = drift->current.position.x;
        check(drift->velocity.x > 0.3f && drift->velocity.x < 3.0f, "drifts downwind, m/s", drift->velocity.x);
        check(drifted > 5.0f, "and has moved off, m", drifted);
        const float mooredOff = glm::length(glm::vec2(moored->current.position.x, moored->current.position.z - 60.0f));
        check(mooredOff < 1.0f, "held by its dock lines, m off its berth", mooredOff);
        const float anchorOff = glm::length(glm::vec2(anchored->current.position.x, anchored->current.position.z - 120.0f));
        check(anchorOff < anchored->anchor.scope + 4.0f, "rides to its anchor, m off (within its scope)", anchorOff);
        // Swung round head to wind, bow toward -X (where the wind comes from).
        const glm::vec3 f = anchored->current.rotation * glm::vec3(0, 0, 1);
        check(f.x < -0.5f, "weathervanes: bow into the wind", f.x);
    }


    rosterChecks();

    costChecks();
    deckChecks();
    gameChecks();
    wakeChecks();
    hoverChecks();
    subChecks();
    damageChecks();
    swimChecks();
    audioChecks();

    std::printf("Determinism\n");
    {
        glm::vec3 at[2];
        for (int k = 0; k < 2; ++k) {
            Pond p(12.0f);
            p.wind = {12.0f, 0.0f};
            Boat* b = p.boats.spawn(kBS, {0.0f, -1.0f, 0.0f}, 0.5f);
            p.boats.take(*b);
            b->controls.throttle = 1.0f;
            b->controls.steer = 0.3f;
            p.run(12.0f, b);
            at[k] = b->current.position;
        }
        check(glm::length(at[0] - at[1]) < 1e-3f, "same inputs, same wake (m apart)", glm::length(at[0] - at[1]));
    }

    std::printf(g_failures ? "%d check(s) FAILED\n" : "All boat checks passed\n", g_failures);
    return g_failures ? 1 : 0;
}
