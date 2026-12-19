// Headless checks of Kaskaw's winter (winter S1: weather/WeatherSystem's
// temperature and snow, weather/Seasons):
//
//   * the climate: Shy Town's normals (January about -4 C, July about 24 C),
//     colder at night, up the Ironbacks, milder by the lake in winter;
//   * rain or snow: a January front snows, a July one rains;
//   * snow builds up at a believable density, settles, and melts in a thaw;
//   * the roads: the city salts and plows (slush, ridges at the kerbs),
//     the country is left packed; a freeze after a thaw makes black ice;
//   * lake-effect snow downwind of the lake, a blizzard's gale;
//   * the season clock (real date, fast seasons, fixed month), date parsing,
//     typical snow on a new game, the snow line;
//   * the same seed gives the same snow, and saves bring it back;
//   * winter S2, driving: grip and drag on wet, snowy, slushy and icy roads
//     and in deep snow off the road, black ice in patches, hydroplaning; a
//     real car on a test pad brakes, corners and coasts the way it should on
//     each; traffic drivers slow down and leave more room.
//
// Run RedlineWinterChecks; non-zero exit if any check failed.

#include "CarModels.h"
#include "weather/RoadGrip.h"
#include "weather/Seasons.h"
#include "weather/WeatherSystem.h"

#include <redline/physics/PhysicsWorld.h>
#include <redline/physics/Vehicle.h>

#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <glm/gtc/quaternion.hpp>
#include <memory>

#include <cmath>
#include <cstdio>
#include <glm/glm.hpp>
#include <sstream>
#include <string>

using namespace sandbox::weather;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.4f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

// Shy Town downtown (on the lake's west shore), a farm town inland, the Ironbacks.
const glm::vec3 kShyTown{900.0f, 0.0f, -500.0f};
const glm::vec3 kCountry{-2200.0f, 0.0f, 3500.0f};
const glm::vec3 kIronbacks{-5200.0f, 700.0f, 0.0f};

// Runs the weather `weatherHours` of weather time forward in steps of 4 game
// seconds (32 weather seconds), the hour of day following along from `hour`.
void runHours(WeatherSystem& w, float weatherHours, float& hour)
{
    const float step = 4.0f;
    const float perStep = step * w.timeScale / 3600.0f;
    for (float t = 0.0f; t < weatherHours; t += perStep) {
        hour = std::fmod(hour + perStep, 24.0f);
        w.step(step, hour, glm::vec3(0.0f));
    }
}

// A geography with a city round Shy Town and country elsewhere (the default's
// shapes otherwise), heights up the Ironbacks.
Geography geo()
{
    Geography g;
    g.urban = [](glm::vec2 p) { return glm::length(p - glm::vec2(900.0f, -500.0f)) < 2500.0f ? 1.0f : 0.0f; };
    g.groundHeight = [](glm::vec2 p) { return p.x < -4500.0f ? 700.0f : 10.0f; };
    return g;
}

// ---- Winter S2: driving -------------------------------------------------------

constexpr float kStep = 1.0f / 60.0f;

// A flat test pad with one car on it, every wheel on the same surface.
struct Pad {
    redline::physics::PhysicsWorld world;
    std::unique_ptr<redline::physics::Vehicle> car;
    explicit Pad(const redline::physics::VehicleSettings& s)
    {
        JPH::RefConst<JPH::Shape> floor = new JPH::BoxShape(JPH::Vec3(3000, 1, 3000));
        world.addStatic(floor.GetPtr(), {0, -1, 0});
        car = std::make_unique<redline::physics::Vehicle>(world, s, glm::vec3(0, 0.05f, 0), glm::quat(1, 0, 0, 0));
        for (int i = 0; i < 60; ++i)
            step({}, true);
    }
    void surface(const redline::physics::WheelSurface& left, const redline::physics::WheelSurface& right)
    {
        // Wheels: front left, front right, rear left, rear right.
        car->setWheelSurface(0, left);
        car->setWheelSurface(2, left);
        car->setWheelSurface(1, right);
        car->setWheelSurface(3, right);
    }
    void step(const redline::physics::DriverInput& in, bool park = false)
    {
        if (park)
            car->park();
        else
            car->drive(in, kStep);
        world.step(kStep);
        car->afterPhysics();
    }
    // Up to speed (km/h) on dry road, straight down +Z, then the surface goes on.
    void runUp(float kmh)
    {
        redline::physics::DriverInput in;
        in.throttle = 1.0f;
        for (int i = 0; i < 60 * 30 && car->state().forwardSpeed * 3.6f < kmh; ++i)
            step(in);
    }
};

redline::physics::WheelSurface surfaceOf(const GroundWater& g, Ground kind = Ground::Road, float speed = 0.0f,
                                         glm::vec2 at = {0.0f, 0.0f})
{
    RoadGripInput in;
    in.ground = g;
    in.kind = kind;
    in.speed = speed;
    in.position = at;
    return roadGrip(in).surface;
}

// Stopping distance (m) from `kmh`, foot hard on the brake (anti-lock), on this surface.
float stoppingDistance(const redline::physics::VehicleSettings& s, const redline::physics::WheelSurface& w, float kmh)
{
    Pad pad(s);
    pad.runUp(kmh);
    pad.surface(w, w);
    const glm::vec3 from = pad.car->state().position;
    redline::physics::DriverInput in;
    in.brake = 1.0f;
    for (int i = 0; i < 60 * 40 && pad.car->state().forwardSpeed > 0.3f; ++i)
        pad.step(in);
    return glm::length(pad.car->state().position - from);
}

void drivingChecks()
{
    std::printf("Winter S2: grip on the road\n");
    GroundWater dry;
    dry.air = 5.0f;
    check(std::abs(surfaceOf(dry).grip - 1.0f) < 1e-4f && surfaceOf(dry).rolling == 0.0f, "dry road: full grip, no drag",
          surfaceOf(dry).grip);
    GroundWater wet = dry;
    wet.wet = 1.0f;
    wet.film = 0.5f;
    const float wetGrip = surfaceOf(wet).grip;
    check(wetGrip > 0.65f && wetGrip < 0.8f, "wet road: about 70% of dry", wetGrip);
    GroundWater flood = wet;
    flood.film = 6.0f;
    const float planing = surfaceOf(flood, Ground::Road, 30.0f).grip;
    check(planing < 0.3f, "standing water at 110 km/h: the tyres lift off (hydroplaning)", planing);
    check(surfaceOf(flood, Ground::Road, 10.0f).grip > 0.65f, "... but not at town speeds", surfaceOf(flood, Ground::Road, 10.0f).grip);
    GroundWater packed = dry;
    packed.air = -5.0f;
    packed.roadSnow = 4.0f;
    const float snowGrip = surfaceOf(packed).grip;
    check(snowGrip > 0.22f && snowGrip < 0.38f, "packed snow: about a quarter to a third of dry", snowGrip);
    GroundWater colder = packed;
    colder.air = -18.0f;
    check(surfaceOf(colder).grip > snowGrip, "packed snow grips better in hard cold", surfaceOf(colder).grip);
    GroundWater slush = dry;
    slush.air = 0.5f;
    slush.slush = 3.0f;
    slush.wet = 1.0f;
    const auto slushSurface = surfaceOf(slush);
    check(slushSurface.grip > 0.38f && slushSurface.grip < 0.55f, "slush: about half", slushSurface.grip);
    check(slushSurface.rolling > 0.015f, "slush drags at the tyres", slushSurface.rolling);
    check(surfaceOf(slush, Ground::Road, 25.0f).grip < 0.3f, "slush at 90 km/h: slush planing", surfaceOf(slush, Ground::Road, 25.0f).grip);
    check(iceFriction(0.0f) < 0.09f && iceFriction(-20.0f) > 0.18f, "ice: slickest at the melting point (0.07), ~0.2 at -20 C",
          iceFriction(0.0f));
    {
        // Black ice comes in patches covering about the share of the road the weather says.
        int on = 0, n = 0, flips = 0;
        bool last = false;
        for (float x = 0.0f; x < 2000.0f; x += 0.5f, ++n) {
            const bool ice = blackIcePatch({x, 137.0f}, 0.3f);
            on += ice ? 1 : 0;
            flips += (n > 0 && ice != last) ? 1 : 0;
            last = ice;
        }
        const float share = float(on) / float(n);
        check(share > 0.18f && share < 0.42f, "black ice covers about the glazed share of the road", share);
        const float patch = float(on) * 0.5f / std::max(float(flips) * 0.5f, 1.0f);
        check(patch > 3.0f && patch < 15.0f, "in patches metres across (m, average patch)", patch);
        check(blackIcePatch({50.0f, 9.0f}, 0.3f) == blackIcePatch({50.0f, 9.0f}, 0.3f), "a patch stays where it is", 1.0);
        check(!blackIcePatch({50.0f, 9.0f}, 0.0f) && blackIcePatch({50.0f, 9.0f}, 1.0f), "none bare, all glazed", 1.0);
        GroundWater glazed = dry;
        glazed.air = -1.0f;
        glazed.ice = 1.0f;
        check(surfaceOf(glazed).grip < 0.1f, "on a black ice patch: almost nothing", surfaceOf(glazed).grip);
    }
    GroundWater field = dry;
    field.air = -6.0f;
    field.snowDepth = 0.30f;
    field.fresh = 1.0f;
    const auto deep = surfaceOf(field, Ground::OffRoad);
    check(deep.grip > 0.28f && deep.grip < 0.42f, "deep loose snow off the road: some grip", deep.grip);
    check(deep.rolling > 0.1f, "... and a lot of drag (the tyres sink and push it)", deep.rolling);
    field.snowDepth = 0.0f;
    check(std::abs(surfaceOf(field, Ground::OffRoad).grip - 1.0f) < 1e-4f, "bare dry field: as before", surfaceOf(field, Ground::OffRoad).grip);

    std::printf("Winter S2: a real car on a test pad\n");
    const redline::physics::VehicleSettings sedan = sandbox::buildCarModel(sandbox::carCatalogue()[0]).physics;
    redline::physics::WheelSurface dryW, iceW;
    iceW.grip = iceFriction(-1.0f);
    const float dDry = stoppingDistance(sedan, dryW, 50.0f);
    const float dWet = stoppingDistance(sedan, surfaceOf(wet), 50.0f);
    const float dSnow = stoppingDistance(sedan, surfaceOf(packed), 50.0f);
    const float dIce = stoppingDistance(sedan, iceW, 50.0f);
    std::printf("    50-0 km/h: dry %.1f m, wet %.1f m, packed snow %.1f m, black ice %.1f m\n", dDry, dWet, dSnow, dIce);
    check(dDry > 9.0f && dDry < 18.0f, "dry: stops from 50 km/h in ~11-14 m", dDry);
    check(dWet > dDry * 1.2f && dWet < dDry * 1.7f, "wet: ~1.4x as far", dWet / dDry);
    check(dSnow > dDry * 2.4f && dSnow < dDry * 4.5f, "packed snow: ~3x as far (NHTSA/ADAC tests)", dSnow / dDry);
    check(dIce > dDry * 6.0f && dIce < dDry * 16.0f, "black ice: ~10x as far", dIce / dDry);
    {
        // Left wheels on ice, right ones dry, hard braking: the car pulls toward the grip.
        Pad pad(sedan);
        pad.runUp(60.0f);
        pad.surface(iceW, dryW);
        redline::physics::DriverInput in;
        in.brake = 1.0f;
        const glm::vec3 f0 = pad.car->state().rotation * glm::vec3(0, 0, 1);
        for (int i = 0; i < 60; ++i)
            pad.step(in);
        const glm::vec3 f1 = pad.car->state().rotation * glm::vec3(0, 0, 1);
        const float yaw = std::atan2(glm::cross(f0, f1).y, glm::dot(f0, f1)) * 57.2958f;
        check(std::abs(yaw) > 1.5f, "split grip (left on ice) under braking: the car slews round (deg)", yaw);
    }
    {
        // Coasting in neutral from 40 km/h: deep snow stops the car far sooner than a dry road.
        auto coast = [&](const redline::physics::WheelSurface& w) {
            Pad pad(sedan);
            pad.runUp(40.0f);
            pad.surface(w, w);
            const glm::vec3 from = pad.car->state().position;
            for (int i = 0; i < 60 * 30 && pad.car->state().forwardSpeed > 0.5f; ++i)
                pad.step({});
            return glm::length(pad.car->state().position - from);
        };
        field.snowDepth = 0.3f;
        const float cDry = coast(dryW), cDeep = coast(surfaceOf(field, Ground::OffRoad));
        check(cDeep < cDry * 0.6f, "coasting into 30 cm of snow stops the car far sooner", cDeep / std::max(cDry, 0.01f));
    }
    {
        // Cornering on a skidpad: lateral grip scales with the road (a steady circle at full lock).
        auto cornerG = [&](const redline::physics::WheelSurface& w) {
            Pad pad(sedan);
            pad.surface(w, w);
            redline::physics::DriverInput in;
            in.steer = 1.0f;
            in.throttle = 0.35f;
            float best = 0.0f;
            for (int i = 0; i < 60 * 25; ++i) {
                pad.step(in);
                const auto& st = pad.car->state();
                if (i > 60 * 10) {
                    const float v = glm::length(st.velocity);
                    best = std::max(best, v);
                }
            }
            return best;
        };
        const float vDry = cornerG(dryW), vSnow = cornerG(surfaceOf(packed));
        check(vSnow < vDry * 0.85f, "round a tight circle on full throttle-ish: slower on snow (speed ratio)", vSnow / std::max(vDry, 0.01f));
    }

    std::printf("Winter S2: drivers\n");
    const WinterCaution dryC = winterCaution(1.0f), wetC = winterCaution(expectedGrip(wet)),
                        snowC = winterCaution(expectedGrip(packed));
    check(dryC.speed == 1.0f && dryC.braking == 1.0f, "dry: drivers as usual", dryC.speed);
    check(wetC.speed > 0.8f && wetC.speed < 1.0f, "wet: a little slower", wetC.speed);
    check(snowC.speed > 0.5f && snowC.speed < 0.7f, "snow: ~60% of the limit", snowC.speed);
    check(snowC.braking < 0.45f && snowC.gap > 1.8f, "snow: brake gently and leave room", snowC.gap);
    GroundWater icy = dry;
    icy.air = -2.0f;
    icy.ice = 0.5f;
    check(expectedGrip(icy) < 0.8f && expectedGrip(icy) > iceFriction(-2.0f), "icy patches: drivers allow for some of it",
          expectedGrip(icy));
}

} // namespace

int main()
{
    std::printf("Climate\n");
    {
        check(std::abs(WeatherSystem::normalTemperature(15.0f) + 3.8f) < 0.3f, "mid-January normal mean ~ -3.8 C (Chicago 31.6/18.8 F)",
              WeatherSystem::normalTemperature(15.0f));
        check(std::abs(WeatherSystem::normalTemperature(196.0f) - 23.6f) < 0.3f, "mid-July normal mean ~ 23.6 C", WeatherSystem::normalTemperature(196.0f));
        check(WeatherSystem::normalTemperature(100.0f) > WeatherSystem::normalTemperature(60.0f), "spring warms up", WeatherSystem::normalTemperature(100.0f));
        check(std::abs(WeatherSystem::normalTemperature(364.5f) - WeatherSystem::normalTemperature(0.5f)) < 0.3f, "the year wraps smoothly",
              WeatherSystem::normalTemperature(364.5f) - WeatherSystem::normalTemperature(0.5f));

        WeatherSystem w(7, geo());
        w.setMonth(1);
        w.setRegime(Regime::Fair, true);
        w.frozen = true;
        w.step(1.0f, 6.0f, glm::vec3(0.0f));
        const float dawn = w.temperatureAt(kCountry);
        w.step(1.0f, 15.0f, glm::vec3(0.0f));
        const float afternoon = w.temperatureAt(kCountry);
        check(afternoon - dawn > 4.0f, "a clear January afternoon is several degrees warmer than dawn", afternoon - dawn);
        check(afternoon < 4.0f && dawn > -16.0f, "a normal January day stays near freezing", afternoon);
        check(w.temperatureAt(kIronbacks) < w.temperatureAt(kCountry) - 3.5f, "the Ironbacks (700 m) are ~4.5 C colder",
              w.temperatureAt(kCountry) - w.temperatureAt(kIronbacks));
        const glm::vec3 lakeside{1000.0f, 0.0f, 1500.0f}, inland{-2500.0f, 0.0f, 1500.0f};
        WeatherSystem plain(7); // no city: only the lake's effect
        plain.setMonth(1);
        plain.setRegime(Regime::Fair, true);
        plain.frozen = true;
        plain.step(1.0f, 6.0f, glm::vec3(0.0f));
        check(plain.temperatureAt(lakeside) > plain.temperatureAt(inland) + 0.5f, "the lake keeps its shore milder in winter",
              plain.temperatureAt(lakeside) - plain.temperatureAt(inland));
        check(w.temperatureAt(kShyTown) > w.temperatureAt(kCountry), "the city's heat island", w.temperatureAt(kShyTown) - w.temperatureAt(kCountry));
        w.pushAnomaly(-10.0f);
        check(w.temperatureAt(kCountry) < afternoon - 9.0f, "a cold snap pushes it down", w.temperatureAt(kCountry));
    }

    std::printf("Rain or snow\n");
    {
        WeatherSystem jan(11, geo()), jul(11, geo());
        jan.setMonth(1);
        jul.setMonth(7);
        jan.pushAnomaly(-3.0f);
        float h1 = 12.0f, h2 = 12.0f;
        jan.setRegime(Regime::Rainy, true);
        jul.setRegime(Regime::Rainy, true);
        float snowSum = 0.0f, janRain = 0.0f, julRain = 0.0f, julSnow = 0.0f;
        for (int i = 0; i < 30; ++i) {
            runHours(jan, 0.2f, h1);
            runHours(jul, 0.2f, h2);
            for (float x = -6000.0f; x <= 6000.0f; x += 1500.0f) {
                const WeatherHere a = jan.at({x, 10.0f, -500.0f});
                const WeatherHere b = jul.at({x, 10.0f, -500.0f});
                snowSum += a.snowRate;
                janRain += a.rainRate;
                julRain += b.rainRate;
                julSnow += b.snowRate;
            }
        }
        check(snowSum > 1.0f, "a January front snows", snowSum);
        check(janRain < 0.1f * snowSum, "... with little or no rain", janRain);
        check(julSnow == 0.0f && julRain > snowSum, "a July front rains, and drops far more water", julRain);
    }

    std::printf("Snow builds up, settles, melts\n");
    {
        WeatherSystem w(23, geo());
        w.setMonth(1);
        w.pushAnomaly(-4.0f);
        w.setRegime(Regime::Rainy, true);
        float hour = 18.0f;
        runHours(w, 8.0f, hour);
        const GroundWater& g = w.groundAt(kCountry);
        const float depth = g.snowDepth, swe = g.snowWater;
        check(depth > 0.02f, "a night's snowstorm leaves snow on the ground (m)", depth);
        const float ratio = depth * 1000.0f / std::max(swe, 1e-3f);
        check(ratio > 4.0f && ratio < 30.0f, "snow to water ratio 4:1 .. 30:1", ratio);
        check(g.fresh > 0.5f, "it's fresh", g.fresh);
        const SnowHere s = w.snowAt(kCountry);
        check(s.cover > 0.2f, "it whitens the ground", s.cover);
        check(w.snowAt(kIronbacks).depth > 0.005f, "the Ironbacks got snow too", w.snowAt(kIronbacks).depth);
        // The city: salted and plowed.
        const GroundWater& c = w.groundAt(kShyTown);
        check(c.salt > 0.5f, "the city salted its streets", c.salt);
        check(c.roadSnow < 6.0f, "city streets plowed (under ~2 inches of snow water left)", c.roadSnow);
        check(c.berm > 0.5f || c.slush > 0.2f, "ridges at the kerbs or slush in the street", c.berm + c.slush);
        const GroundWater& k = w.groundAt(kCountry);
        check(k.salt < c.salt, "country roads get less salt", k.salt);
        // Settling: the same water, less depth.
        w.setRegime(Regime::Fair, true);
        const float before = w.groundAt(kCountry).snowDepth;
        w.pushAnomaly(-6.0f);
        runHours(w, 36.0f, hour);
        const GroundWater later = w.groundAt(kCountry);
        check(later.snowDepth < before, "it settles over a day and a half", later.snowDepth);
        check(later.fresh < 0.5f, "... and goes old and grey", later.fresh);
        // A thaw melts it.
        w.pushAnomaly(+20.0f);
        runHours(w, 72.0f, hour);
        check(w.groundAt(kCountry).snowDepth < 0.5f * later.snowDepth + 0.001f, "a thaw melts it away", w.groundAt(kCountry).snowDepth);
        check(w.groundAt(kCountry).wet > 0.0f || w.groundAt(kCountry).snowDepth == 0.0f, "melt water wets the ground", w.groundAt(kCountry).wet);
    }

    std::printf("Black ice\n");
    {
        WeatherSystem w(31, geo());
        w.setMonth(2);
        w.setRegime(Regime::Fair, true);
        w.frozen = false;
        // A wet country road (melt, no salt) and a hard freeze.
        GroundWater& g = const_cast<GroundWater&>(w.groundAt(kCountry));
        g.slush = 1.5f;
        g.wet = 1.0f;
        g.salt = 0.0f;
        w.pushAnomaly(-12.0f);
        float hour = 22.0f;
        runHours(w, 4.0f, hour);
        check(w.groundAt(kCountry).ice > 0.3f, "slush on an unsalted road freezes to black ice", w.groundAt(kCountry).ice);
        check(w.snowAt(kCountry).ice > 0.3f, "snowAt reports it", w.snowAt(kCountry).ice);
        GroundWater& c = const_cast<GroundWater&>(w.groundAt(kShyTown));
        c.ice = 0.8f;
        runHours(w, 3.0f, hour);
        check(w.groundAt(kShyTown).salt > 0.3f, "the city salts icy streets", w.groundAt(kShyTown).salt);
    }

    std::printf("Lake effect and blizzards\n");
    {
        WeatherSystem w(5, geo());
        w.setMonth(12);
        w.pushAnomaly(-8.0f);
        w.setRegime(Regime::LakeEffect, true);
        float hour = 9.0f;
        float landSnow = 0.0f, lakeRain = 0.0f;
        int bands = 0;
        for (int i = 0; i < 40; ++i) {
            runHours(w, 0.25f, hour);
            for (const Cell& c : w.cells())
                if (c.kind == CellKind::LakeBand) {
                    ++bands;
                    const glm::vec2 inland = c.pos + c.axis * (0.25f * c.length);
                    const WeatherHere h = w.at({inland.x, 10.0f, inland.y});
                    landSnow += h.snowRate;
                    lakeRain += h.rainRate;
                }
        }
        check(bands > 0, "lake bands form", double(bands));
        check(landSnow > 0.5f && lakeRain < 0.2f * landSnow, "they snow on the land downwind, cold enough not to rain", landSnow);

        WeatherSystem b(9, geo());
        b.setMonth(1);
        b.setRegime(Regime::Blizzard, true);
        b.pushAnomaly(-6.0f);
        runHours(b, 1.0f, hour);
        const WeatherHere h = b.at(kCountry);
        check(glm::length(glm::vec2(h.wind.x, h.wind.z)) > 8.0f, "a blizzard's gale (m/s)", glm::length(glm::vec2(h.wind.x, h.wind.z)));
        check(h.snowRate > 0.3f, "and heavy snow", h.snowRate);
        Regime r;
        check(regimeFromName("blizzard", r) && r == Regime::Blizzard, "--weather blizzard", 0.0);
        check(regimeFromName("snow", r) && r == Regime::Rainy, "--weather snow is a front (snows when cold)", 0.0);
    }

    std::printf("Season clock\n");
    {
        float d = -1.0f;
        check(parseDate("01-20", d) && std::abs(d - 19.5f) < 0.01f, "--date 01-20", d);
        check(parseDate("2026-12-25", d) && std::abs(d - 358.5f) < 0.01f, "--date 2026-12-25", d);
        check(!parseDate("snow", d), "rejects nonsense", 0.0);
        check(typicalSnowDepth(25.0f) > 0.08f, "a new game in late January starts with ~10 cm", typicalSnowDepth(25.0f));
        check(typicalSnowDepth(196.0f) == 0.0f && typicalSnowDepth(300.0f) == 0.0f, "none in July or October", 0.0);
        check(typicalSnowDepth(345.0f) > 0.0f, "some by mid December", typicalSnowDepth(345.0f));
        SeasonClock fixed;
        fixed.mode = SeasonMode::Fixed;
        fixed.fixedMonth = 2;
        check(std::abs(fixed.dayOfYear(500.0) - 45.0f) < 0.5f, "fixed month: mid February whatever the clock", fixed.dayOfYear(500.0));
        SeasonClock fast;
        fast.mode = SeasonMode::Fast;
        fast.startDay = 10.0f;
        fast.fastGameDaysPerSeason = 7.0f;
        check(std::abs(fast.dayOfYear(7.0 * 24.0) - (10.0f + 91.25f)) < 0.5f, "fast: a season in 7 game days", fast.dayOfYear(7.0 * 24.0));
        check(std::abs(fast.dayOfYear(28.0 * 24.0) - 10.0f) < 0.5f, "fast: a year in 28 game days", fast.dayOfYear(28.0 * 24.0));
        SeasonClock real;
        const float today = real.dayOfYear(0.0);
        check(today >= 0.0f && today < 365.0f, "real date: today's day of the year", today);
        check(std::string(seasonName(20.0f)) == "Winter" && std::string(seasonName(200.0f)) == "Summer", "season names", 0.0);
        check(dateName(19.5f) == "20 January", "date names", 0.0);
        WeatherSystem w(3);
        w.setMonth(7);
        check(w.snowLine() >= 579.0f, "July: only the summit caps (~580 m)", w.snowLine());
        w.setMonth(1);
        check(w.snowLine() < 0.0f, "January: white down to the shore", w.snowLine());
        w.setDayOfYear(40.0f);
        check(w.month() == 2, "day 40 is in February", w.month());
    }

    std::printf("Determinism and saves\n");
    {
        WeatherSystem a(77, geo()), b(77, geo());
        for (WeatherSystem* w : {&a, &b}) {
            w->setMonth(1);
            w->pushAnomaly(-5.0f);
            w->setRegime(Regime::Rainy, true);
        }
        float ha = 6.0f, hb = 6.0f;
        runHours(a, 3.0f, ha);
        runHours(b, 3.0f, hb);
        check(a.groundAt(kCountry).snowWater == b.groundAt(kCountry).snowWater && a.anomaly() == b.anomaly(),
              "the same seed, the same snow", a.groundAt(kCountry).snowWater);
        std::stringstream f;
        a.save(f);
        WeatherSystem c(1, geo());
        std::string line;
        while (std::getline(f, line))
            c.loadLine(line);
        check(std::abs(c.groundAt(kCountry).snowDepth - a.groundAt(kCountry).snowDepth) < 1e-4f, "snow depth saved", c.groundAt(kCountry).snowDepth);
        check(std::abs(c.groundAt(kShyTown).slush - a.groundAt(kShyTown).slush) < 1e-4f &&
                  std::abs(c.groundAt(kShyTown).berm - a.groundAt(kShyTown).berm) < 1e-3f,
              "road slush and ridges saved", c.groundAt(kShyTown).berm);
        check(std::abs(c.dayOfYear() - a.dayOfYear()) < 0.01f, "the date saved", c.dayOfYear());
        WeatherSystem d(1, geo());
        d.loadLine("weather 0 0 0 0 3600 100 1 12345 1"); // an older save: no date
        check(d.month() == 1 && std::abs(d.dayOfYear() - 15.0f) < 0.5f, "older saves land mid-month", d.dayOfYear());
        WeatherSystem e(1, geo());
        e.setMonth(1);
        e.settleSnow(0.15f);
        check(std::abs(e.groundAt(kCountry).snowDepth - 0.15f) < 0.02f, "settleSnow(0.15) puts 15 cm down", e.groundAt(kCountry).snowDepth);
        check(e.groundAt(kIronbacks).snowDepth > 0.15f, "more up the mountains", e.groundAt(kIronbacks).snowDepth);
        e.settleSnow(0.0f);
        check(e.groundAt(kCountry).snowDepth == 0.0f, "settleSnow(0) clears it", 0.0);
        WeatherSystem s(1, geo());
        s.setMonth(7);
        s.settleSnow(0.15f);
        check(s.groundAt(kCountry).snowDepth == 0.0f, "no snow put down in July", s.groundAt(kCountry).snowDepth);
    }

    drivingChecks();

    if (g_failures == 0)
        std::printf("All winter checks passed\n");
    else
        std::printf("%d winter check(s) FAILED\n", g_failures);
    return g_failures == 0 ? 0 : 1;
}
