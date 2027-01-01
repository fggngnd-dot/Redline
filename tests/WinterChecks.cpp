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
//     each; traffic drivers slow down and leave more room;
//   * winter S3, tracks: tyre ribbons every ~0.9 m (tread, packed, slush),
//     boot prints left and right, paw and hoof prints, filled in by new snow
//     (faster in wind), slush closing up, thawed away; the atlas paints every
//     kind, and the drawing shows how filled in each one is.
//
// Run RedlineWinterChecks; non-zero exit if any check failed.

#include "CarModels.h"
#include "vehicles/Handling.h"
#include "weather/RoadGrip.h"
#include "weather/SnowTracks.h"
#include "weather/Seasons.h"
#include "weather/WeatherSystem.h"
#include "weather/SunPath.h"
#include "weather/Holidays.h"

#include <redline/physics/PhysicsWorld.h>
#include <redline/physics/Vehicle.h>

#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <glm/gtc/quaternion.hpp>
#include <fstream>
#include <memory>
#include <sstream>

#include "weather/Fireworks.h"
#include "weather/CarSnow.h"
#include "Animation.h"
#include "weather/FlagCloth.h"
#include "PorchFlags.h"
#include <cmath>
#include <cstdio>
#include <glm/glm.hpp>
#include <sstream>
#include <string>
#include "weather/SnowCover.h"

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

// Prints in the snow land only where the shaders draw snow: a shovelled pavement is mostly bare.
void pavementPrintChecks()
{
    using namespace sandbox::weather;
    int shown = 0, total = 0;
    for (int x = 0; x < 200; ++x)
        for (int z = 0; z < 200; ++z, ++total)
            shown += pavementSnowShown({float(x) * 0.37f, float(z) * 0.41f}, 0.05f) > 0.5f;
    const double share = double(shown) / double(total);
    check(share > 0.1 && share < 0.9, "5 cm on a pavement: prints only where it shows white (share)", share);
    check(pavementSnowShown({3.0f, 4.0f}, 0.0f) < 0.01f, "no snow: none shown", pavementSnowShown({3.0f, 4.0f}, 0.0f));
    // The shaders' own noise, the same values (GLShaders.inl hash12 at a known point).
    const float h = shaderHash12({1.0f, 2.0f});
    check(h >= 0.0f && h < 1.0f, "the shaders' hash, 0..1", h);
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
    {
        // A loaded work truck pulls away from a standstill: the plow at its real weight (empty
        // body, salt box full, the blade: ~9.6 t) on a dry street and on packed snow, and the
        // troop truck. (It used to sit spinning its wheels in first.)
        // (As the game has them: the built-in models with the shipped handling file on top.)
        std::vector<sandbox::CarModelData> models;
        for (const sandbox::CarDesign& d : sandbox::carCatalogue())
            models.push_back(sandbox::buildCarModel(d));
        sandbox::fitBuiltInTyres(models);
        {
            std::ifstream f(sandbox::handlingPath());
            std::stringstream text;
            text << f.rdbuf();
            sandbox::applyHandling(text.str(), models);
        }
        for (size_t m = 0; m < models.size(); ++m) {
            if (sandbox::carCatalogue()[m].livery != sandbox::Livery::SnowPlow)
                continue;
            redline::physics::VehicleSettings s = models[m].physics;
            s.mass = 9600.0f;
            for (int snow = 0; snow < 2; ++snow) {
                Pad pad(s);
                const redline::physics::WheelSurface w = snow ? surfaceOf(packed) : redline::physics::WheelSurface{};
                pad.surface(w, w);
                redline::physics::DriverInput in;
                in.throttle = 1.0f;
                float at5 = 0.0f;
                for (int i = 0; i < 60 * 10; ++i) {
                    pad.step(in);
                    if (i == 60 * 5)
                        at5 = pad.car->state().forwardSpeed * 3.6f;
                }
                const float at10 = pad.car->state().forwardSpeed * 3.6f;
                std::printf("    9.6 t plow from rest, %s: %.1f km/h at 5 s, %.1f at 10 s (gear %d, %.0f rpm)\n",
                            snow ? "packed snow" : "dry", at5, at10, pad.car->state().gear, pad.car->state().rpm);
                check(at10 > (snow ? 12.0f : 25.0f), snow ? "... pulls away on packed snow (km/h at 10 s)" : "a 9.6 t plow pulls away on a dry street (km/h at 10 s)", at10);
            }
        }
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
            glm::vec3 lastFwd = pad.car->state().rotation * glm::vec3(0, 0, 1);
            for (int i = 0; i < 60 * 25; ++i) {
                pad.step(in);
                const auto& st = pad.car->state();
                const glm::vec3 fwd = st.rotation * glm::vec3(0, 0, 1);
                const float yawRate = std::atan2(glm::cross(lastFwd, fwd).y, glm::dot(lastFwd, fwd)) * 60.0f;
                lastFwd = fwd;
                if (i > 60 * 10) {
                    // Lateral acceleration v * yaw rate: a slide that runs wide on snow can be
                    // quicker round a bigger circle, but it never pulls as many g.
                    const float v = glm::length(st.velocity);
                    best = std::max(best, v * std::abs(yawRate) / 9.81f);
                }
            }
            return best;
        };
        const float vDry = cornerG(dryW), vSnow = cornerG(surfaceOf(packed));
        std::printf("    skidpad: dry %.2f g, packed snow %.2f g\n", vDry, vSnow);
        check(vSnow < vDry * 0.85f, "round a tight circle on full throttle-ish: far less grip on snow (lateral g ratio)", vSnow / std::max(vDry, 0.01f));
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

void plowMarkChecks()
{
    std::printf("Winter S4: plowed lanes and salt\n");
    TrackGround loose;
    loose.snow = true;
    loose.depth = 0.15f;
    loose.fresh = 1.0f;
    SnowTracks t;
    // Prints and a rut down the lane, then a plow blade over them.
    for (int i = 0; i < 20; ++i)
        t.foot({0.4f, 0.0f, float(i) * 0.7f}, {0, 1, 0}, 0.0f, (i & 1) ? TrackKind::BootRight : TrackKind::BootLeft, 1.0f, loose, 0.0f);
    for (int i = 0; i <= 150; ++i)
        t.tyre(3, glm::vec3(-0.8f, 0.0f, float(i) * 0.1f), {0, 1, 0}, {0, 0, 1}, 0.22f, loose, 0.0f);
    for (int i = 0; i < 6; ++i) // prints off to the side, beyond the blade
        t.foot({4.0f, 0.0f, float(i) * 0.7f}, {0, 1, 0}, 0.0f, TrackKind::BootLeft, 1.0f, loose, 0.0f);
    const size_t before = t.count();
    for (int i = 0; i <= 200; ++i)
        t.strip(9, glm::vec3(0.0f, 0.0f, -2.0f + float(i) * 0.1f), {0, 1, 0}, {0, 0, 1}, 3.1f, TrackKind::Plowed, loose, 1.0f);
    int plowed = 0, prints = 0, side = 0;
    for (const TrackMark& m : t.marks()) {
        plowed += m.kind == TrackKind::Plowed;
        prints += m.kind != TrackKind::Plowed && std::abs(m.position.x) < 1.5f;
        side += m.kind == TrackKind::BootLeft && m.position.x > 3.0f;
    }
    check(plowed >= 11 && plowed <= 13, "a blade over 20 m lays ~12 scraped cards", plowed);
    check(prints == 0, "every print and rut under the blade scraped away", prints);
    check(side == 6, "prints beside the lane left alone", side);
    check(t.count() < before + size_t(plowed), "(fewer marks than before plus the lane)", double(t.count()));
    // Snow on a plowed lane: about 2 mm of water whitens it again.
    SnowTracks fill;
    for (int i = 0; i <= 40; ++i)
        fill.strip(1, glm::vec3(0.0f, 0.0f, float(i) * 0.1f), {0, 1, 0}, {0, 0, 1}, 3.1f, TrackKind::Plowed, loose, 0.0f);
    fill.step(3600.0f, 1.0f, 0.0f); // 1 mm/h for an hour
    const float half = fill.marks().empty() ? 0.0f : fill.marks().front().fill;
    check(half > 0.35f && half < 0.6f, "an hour of 1 mm/h snow half buries the lane", half);
    // Salt melts in over ~25 minutes even with nothing falling.
    SnowTracks salt;
    for (int i = 0; i <= 40; ++i)
        salt.strip(2, glm::vec3(0.0f, 0.0f, float(i) * 0.1f), {0, 1, 0}, {0, 0, 1}, 5.2f, TrackKind::Salt, loose, 0.0f);
    const size_t grains = salt.count();
    for (int i = 0; i < 30; ++i)
        salt.step(60.0f, 0.0f, 0.0f);
    check(grains >= 2 && salt.count() == 0, "salt grains dissolve into the brine in under half an hour", double(grains));
}

void trackChecks()
{
    std::printf("Winter S3: tracks in the snow\n");
    TrackGround loose;
    loose.snow = true;
    loose.depth = 0.15f;
    loose.fresh = 1.0f;
    SnowTracks t;
    // A wheel rolling 20 m down +Z.
    for (int i = 0; i <= 200; ++i)
        t.tyre(7, glm::vec3(0.0f, 0.0f, float(i) * 0.1f), {0, 1, 0}, {0, 0, 1}, 0.22f, loose, float(i) * 0.01f);
    check(t.count() >= 20 && t.count() <= 24, "a wheel rolling 20 m lays ~22 tread cards", double(t.count()));
    bool tread = true, joined = true;
    for (size_t i = 0; i < t.marks().size(); ++i) {
        const TrackMark& m = t.marks()[i];
        tread = tread && m.kind == TrackKind::Tread && std::abs(m.yaw) < 0.01f;
        if (i > 0)
            joined = joined && std::abs((m.position.z - t.marks()[i - 1].position.z) - 0.9f) < 0.15f && m.size.y > 0.9f;
    }
    check(tread, "tread cards along the path", 1.0);
    check(joined, "end to end with no gaps", 1.0);
    check(t.marks().front().size.x > 0.22f * 1.3f, "wider than the tyre: the ridges of snow pushed aside", t.marks().front().size.x);
    // Sliding sideways: a smear, wider.
    SnowTracks slide;
    for (int i = 0; i <= 40; ++i)
        slide.tyre(1, glm::vec3(float(i) * 0.1f, 0.0f, 0.0f), {0, 1, 0}, {0, 0, 1}, 0.22f, loose, 0.0f);
    check(!slide.marks().empty() && slide.marks().back().kind == TrackKind::Scuff && slide.marks().back().size.x > 0.5f,
          "a wheel sliding sideways leaves a wide smear", slide.marks().empty() ? 0.0 : slide.marks().back().size.x);
    // A jump: no card bridging the gap.
    SnowTracks jump;
    jump.tyre(2, {0, 0, 0}, {0, 1, 0}, {0, 0, 1}, 0.22f, loose, 0.0f);
    jump.tyre(2, {0, 0, 8}, {0, 1, 0}, {0, 0, 1}, 0.22f, loose, 0.0f);
    check(jump.count() == 0, "no track across a jump", double(jump.count()));
    // Kinds by surface.
    TrackGround slush;
    slush.slush = true;
    TrackGround packed;
    packed.snow = packed.packed = true;
    SnowTracks k;
    for (int i = 0; i <= 20; ++i) {
        k.tyre(10, glm::vec3(0, 0, float(i) * 0.1f), {0, 1, 0}, {0, 0, 1}, 0.2f, slush, 0.0f);
        k.tyre(11, glm::vec3(5, 0, float(i) * 0.1f), {0, 1, 0}, {0, 0, 1}, 0.2f, packed, 0.0f);
    }
    bool slushSeen = false, packedSeen = false;
    for (const TrackMark& m : k.marks()) {
        slushSeen = slushSeen || (m.kind == TrackKind::Slush && m.maker == 10);
        packedSeen = packedSeen || (m.kind == TrackKind::Packed && m.maker == 11);
    }
    check(slushSeen && packedSeen, "slush prints dark lines, packed snow a pressed band", 1.0);
    TrackGround none;
    SnowTracks bare;
    for (int i = 0; i <= 40; ++i)
        bare.tyre(3, glm::vec3(0, 0, float(i) * 0.1f), {0, 1, 0}, {0, 0, 1}, 0.2f, none, 0.0f);
    bare.foot({0, 0, 0}, {0, 1, 0}, 0.0f, TrackKind::BootLeft, 1.0f, none, 0.0f);
    check(bare.count() == 0, "nothing on bare ground", double(bare.count()));

    // Feet.
    SnowTracks f;
    f.foot({0, 0, 0}, {0, 1, 0}, 0.0f, TrackKind::BootLeft, 1.0f, loose, 0.0f, 5);
    f.foot({0, 0, 0.7f}, {0, 1, 0}, 0.0f, TrackKind::BootRight, 1.0f, loose, 0.5f, 5);
    f.foot({2, 0, 0}, {0, 1, 0}, 0.0f, TrackKind::Hoof, 1.0f, loose, 0.0f, 9);
    check(f.count() == 3 && f.marks()[0].size.y > 0.3f && f.marks()[0].size.y < 0.37f, "a boot print is ~34 cm long", f.marks()[0].size.y);
    check(f.marks()[2].size.x < 0.12f, "a deer's hoof ~10 cm", f.marks()[2].size.x);

    // Filling in: 2 mm/h of snow (a steady snowfall) fills a shallow print in about an hour or two.
    SnowTracks fillT;
    TrackGround shallow = loose;
    shallow.depth = 0.02f;
    fillT.foot({0, 0, 0}, {0, 1, 0}, 0.0f, TrackKind::BootLeft, 1.0f, shallow, 0.0f);
    fillT.foot({1, 0, 0}, {0, 1, 0}, 0.0f, TrackKind::BootLeft, 1.0f, loose, 0.0f);
    for (int i = 0; i < 60; ++i)
        fillT.step(60.0f, 2.0f, 2.0f); // an hour
    check(fillT.count() == 1, "an hour of snow fills a shallow print; a deep one is still there", double(fillT.count()));
    const float deepFill = fillT.count() ? fillT.marks()[0].fill : 0.0f;
    check(deepFill > 0.05f && deepFill < 0.9f, "... part filled", deepFill);
    SnowTracks windy, calm;
    windy.foot({0, 0, 0}, {0, 1, 0}, 0.0f, TrackKind::BootLeft, 1.0f, loose, 0.0f);
    calm.foot({0, 0, 0}, {0, 1, 0}, 0.0f, TrackKind::BootLeft, 1.0f, loose, 0.0f);
    for (int i = 0; i < 10; ++i) {
        windy.step(60.0f, 2.0f, 15.0f);
        calm.step(60.0f, 2.0f, 1.0f);
    }
    check(windy.marks()[0].fill > calm.marks()[0].fill * 2.0f, "the wind drifts snow into them far faster", windy.marks()[0].fill);
    SnowTracks noSnow;
    noSnow.foot({0, 0, 0}, {0, 1, 0}, 0.0f, TrackKind::BootLeft, 1.0f, loose, 0.0f);
    for (int i = 0; i < 60; ++i)
        noSnow.step(60.0f, 0.0f, 1.0f);
    check(noSnow.count() == 1 && noSnow.marks()[0].fill < 0.01f, "no new snow, no wind: a print stays sharp", 1.0);
    SnowTracks ooze;
    ooze.foot({0, 0, 0}, {0, 1, 0}, 0.0f, TrackKind::BootLeft, 1.0f, slush, 0.0f);
    for (int i = 0; i < 4; ++i)
        ooze.step(60.0f, 0.0f, 0.0f);
    check(ooze.count() == 0, "slush closes over a print in a few minutes", double(ooze.count()));
    // A thaw: prune drops them.
    f.prune([](const TrackMark& m) { return m.position.x > 1.0f; });
    check(f.count() == 2, "prune drops the ones the thaw took", double(f.count()));
    // Full: the oldest go.
    SnowTracks full;
    for (size_t i = 0; i < SnowTracks::kMaxMarks + 50; ++i)
        full.foot({float(i), 0, 0}, {0, 1, 0}, 0.0f, TrackKind::Paw, 1.0f, loose, float(i));
    check(full.count() <= SnowTracks::kMaxMarks && full.marks().front().made > 100.0f, "when full the oldest make room", full.marks().front().made);

    // Drawing: quads round the camera, newest first, fill in the whole part of u.
    {
        SnowTracks d;
        d.foot({0, 0, 0}, {0, 1, 0}, 0.0f, TrackKind::BootLeft, 1.0f, loose, 0.0f);
        d.foot({500, 0, 0}, {0, 1, 0}, 0.0f, TrackKind::BootLeft, 1.0f, loose, 0.0f);
        for (int i = 0; i < 20; ++i)
            d.step(60.0f, 2.0f, 2.0f);
        std::vector<redline::Vertex> verts;
        redline::Bounds b;
        const size_t q = buildTrackQuads(d, {0, 2, 0}, 115.0f, 3, verts, 100, b);
        check(q == 1 && verts.size() == 400, "only marks in range are drawn", double(q));
        const float filled = std::floor(verts[0].uv.x) / 16.0f;
        check(std::abs(filled - d.marks()[0].fill) < 0.07f, "the drawing carries how filled in it is", filled);
        const glm::vec3 n = glm::cross(verts[1].position - verts[0].position, verts[3].position - verts[0].position);
        check(n.y > 0.0f, "cards face up", n.y);
        check(verts[0].position.y < -1.9f, "laid on the ground (relative to the camera)", verts[0].position.y);
    }
    // The atlas: every kind painted with something showing.
    {
        const redline::TextureLayerDesc a = snowTrackAtlas();
        bool all = a.armPixels && a.albedoPixels && a.normalPixels;
        double worst = 1.0;
        for (int k = 0; k < int(TrackKind::Count) && all; ++k) {
            const int x0 = (k % 4) * 256, y0 = (k / 4) * 256;
            size_t shown = 0;
            for (int y = 0; y < 256; ++y)
                for (int x = 0; x < 256; ++x)
                    shown += (*a.armPixels)[(size_t(y0 + y) * 1024 + size_t(x0 + x)) * 4] > 128 ? 1 : 0;
            worst = std::min(worst, double(shown) / 65536.0);
            all = all && shown > 400;
        }
        check(all, "the atlas paints every kind of track (least coverage shown)", worst);
    }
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
        check(h.cloudBase < 450.0f && h.stratus > 0.7f, "it snows from a low, flat deck (m: tower tops go into it)", h.cloudBase);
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

    pavementPrintChecks();
    drivingChecks();
    trackChecks();
    plowMarkChecks();

    std::printf("Seasons on the ground (S7)\n");
    {
        WeatherSystem w(7, geo());
        w.setDayOfYear(20.0f);
        const float jan = w.grassGreen();
        w.setDayOfYear(196.0f);
        const float jul = w.grassGreen();
        w.setDayOfYear(85.0f);
        const float lateMar = w.grassGreen();
        w.setDayOfYear(130.0f);
        const float may = w.grassGreen();
        w.setDayOfYear(345.0f);
        const float dec = w.grassGreen();
        check(jan < 0.05f && dec < 0.1f, "the grass is dormant straw in January and mid-December", jan + dec);
        check(jul > 0.95f, "and lush in July", jul);
        check(lateMar < 0.2f && may > 0.8f, "it greens up between late March and May", may - lateMar);

        auto night = [](float t, float cloud, float wind, float hours, GroundWater g = {}) {
            WeatherHere h;
            h.temperature = t;
            h.cloudCover = cloud;
            h.wind = glm::vec3(wind, 0.0f, 0.0f);
            for (int i = 0; i < int(hours * 6.0f); ++i)
                WeatherSystem::stepFrost(g, h, 600.0f, 0.0f);
            return g;
        };
        const GroundWater clearCalm = night(-3.0f, 0.05f, 1.0f, 8.0f);
        check(clearCalm.frost > 0.8f, "a clear, still night at -3 C leaves a white frost by dawn", clearCalm.frost);
        check(night(-3.0f, 0.95f, 1.0f, 8.0f).frost < 0.3f, "under thick cloud, little or none", night(-3.0f, 0.95f, 1.0f, 8.0f).frost);
        check(night(-3.0f, 0.05f, 9.0f, 8.0f).frost < 0.3f, "nor in a stiff wind", night(-3.0f, 0.05f, 9.0f, 8.0f).frost);
        check(night(2.0f, 0.05f, 1.0f, 8.0f).frost > 0.3f, "a clear calm +2 C night can still frost the grass (it radiates below the air)",
              night(2.0f, 0.05f, 1.0f, 8.0f).frost);
        GroundWater morning = clearCalm;
        WeatherHere sunny;
        sunny.temperature = -1.0f;
        sunny.cloudCover = 0.1f;
        for (int i = 0; i < 12; ++i)
            WeatherSystem::stepFrost(morning, sunny, 600.0f, 0.6f);
        check(morning.frost < 0.15f, "two hours of morning sun takes it off", morning.frost);
        GroundWater wet;
        wet.puddles = 0.8f;
        const GroundWater frozen = night(-6.0f, 0.9f, 4.0f, 6.0f, wet);
        check(frozen.puddleIce > 0.9f, "puddles freeze over in a few hours at -6 C", frozen.puddleIce);
        GroundWater thaw = frozen;
        WeatherHere mild;
        mild.temperature = 5.0f;
        for (int i = 0; i < 12; ++i)
            WeatherSystem::stepFrost(thaw, mild, 600.0f, 0.3f);
        check(thaw.puddleIce < 0.1f, "and thaw in a couple of hours at +5 C", thaw.puddleIce);
    }

    std::printf("Spring thaw (S9)\n");
    {
        const float feb = WeatherSystem::freezeThawCyclesOn(45.0f, 0.0f), mar = WeatherSystem::freezeThawCyclesOn(74.0f, 0.0f);
        const float apr = WeatherSystem::freezeThawCyclesOn(105.0f, 0.0f), jul = WeatherSystem::freezeThawCyclesOn(196.0f, 0.0f);
        check(feb > 8.0f && mar > 8.0f, "Shy Town's late winter is full of freeze-thaw days (weighted count)", feb);
        check(apr < mar && jul < 0.5f, "fewer in April, none in July", apr);
        const float sMar = WeatherSystem::potholeSeasonOn(80.0f, 0.0f), sJan = WeatherSystem::potholeSeasonOn(15.0f, 0.0f);
        const float sJul = WeatherSystem::potholeSeasonOn(196.0f, 0.0f), sMay = WeatherSystem::potholeSeasonOn(140.0f, 0.0f);
        check(sMar > 0.7f, "pothole season peaks in March", sMar);
        check(sJan < sMar && sMay < 0.25f && sJul < 0.02f, "a little in a cold January, over by late May, none in summer", sJan + sMay + sJul);
        check(WeatherSystem::potholeSeasonOn(15.0f, 8.0f) > sJan + 0.1f, "a January thaw brings them out early",
              WeatherSystem::potholeSeasonOn(15.0f, 8.0f));
        // Frost in the soil.
        auto days = [](GroundWater g, float t, float n, float sun, float waterPerDay, float snow = 0.0f) {
            for (int i = 0; i < int(n * 4.0f); ++i) {
                g.snowDepth = snow;
                WeatherSystem::stepSoil(g, t, 0.0f, 21600.0f, sun, waterPerDay / 4.0f);
            }
            return g;
        };
        const GroundWater bare = days({}, -8.0f, 30.0f, 0.0f, 0.0f);
        const GroundWater snowy = days({}, -8.0f, 30.0f, 0.0f, 0.0f, 0.3f);
        check(bare.soilFrost > 0.5f, "a month at -8 C drives frost deep into bare ground", bare.soilFrost);
        check(snowy.soilFrost < 0.3f * bare.soilFrost, "a foot of snow keeps the ground far from it", snowy.soilFrost);
        const GroundWater mudSeason = days(bare, 4.0f, 5.0f, 0.4f, 3.0f);
        GroundWater thawed;
        const GroundWater thawedRain = days(thawed, 4.0f, 5.0f, 0.4f, 3.0f);
        check(mudSeason.mud > 0.5f, "a mild wet week over frozen ground: mud season", mudSeason.mud);
        check(thawedRain.mud < 0.5f * mudSeason.mud, "the same rain on thawed ground soaks away", thawedRain.mud);
        const GroundWater dry = days(mudSeason, 12.0f, 45.0f, 0.8f, 0.0f);
        check(dry.soilFrost < 0.01f && dry.mud < 0.15f, "once the frost is out it dries in days", dry.mud);
        // A new game: what the season would have left.
        WeatherSystem w(11, geo());
        w.setDayOfYear(50.0f);
        w.settleSoil();
        const GroundWater febG = w.groundAt(kCountry);
        w.setDayOfYear(80.0f);
        w.settleSoil();
        const GroundWater marG = w.groundAt(kCountry);
        w.setDayOfYear(196.0f);
        w.settleSoil();
        const GroundWater julG = w.groundAt(kCountry);
        check(febG.soilFrost > 0.2f, "February's ground is frozen", febG.soilFrost);
        check(marG.mud > 0.25f, "late March is mud season in the country", marG.mud);
        check(julG.soilFrost == 0.0f && julG.mud < 0.05f, "July's ground is thawed and firm", julG.mud);
        // Meltwater fills the drains and the low ground like rain.
        WeatherSystem m(23, geo());
        m.setMonth(1);
        m.settleSnow(0.25f);
        m.setRegime(Regime::Fair, true);
        const float before = m.groundAt(kCountry).storage;
        m.pushAnomaly(+16.0f);
        float hour = 9.0f, stored = 0.0f, pooled = 0.0f;
        for (int i = 0; i < 30; ++i) {
            runHours(m, 1.0f, hour);
            stored = std::max(stored, m.groundAt(kCountry).storage);
            pooled = std::max(pooled, m.groundAt(kShyTown).puddles);
        }
        check(stored > before + 5.0f, "a fast thaw's meltwater fills the ground (mm)", stored);
        check(pooled > 0.3f, "and pools in the city's low spots", pooled);
    }

    std::printf("Summer air (S10)\n");
    {
        check(std::abs(WeatherSystem::normalDewPoint(196.0f) - 17.2f) < 0.6f, "July's normal dew point is ~17 C (muggy)",
              WeatherSystem::normalDewPoint(196.0f));
        check(WeatherSystem::normalDewPoint(15.0f) < -7.0f, "January's air is bone dry", WeatherSystem::normalDewPoint(15.0f));
        check(WeatherSystem::lakeSurfaceTemperature(74.0f) < 3.0f && WeatherSystem::lakeSurfaceTemperature(227.0f) > 20.0f,
              "the lake is near freezing in March and warmest in August", WeatherSystem::lakeSurfaceTemperature(227.0f));
        const float rh = WeatherSystem::relativeHumidity(30.0f, 20.0f);
        check(std::abs(rh - 0.55f) < 0.03f, "30 C with a 20 C dew point is ~55% humidity (Magnus)", rh);
        check(WeatherSystem::relativeHumidity(10.0f, 10.0f) > 0.99f, "air at its dew point is saturated", 1.0f);
        // NWS heat index table: 32 C (90 F) at 70% feels like ~41 C (106 F); 38 C at 50% ~ 47 C.
        const float hi1 = WeatherSystem::heatIndex(32.2f, 0.70f), hi2 = WeatherSystem::heatIndex(37.8f, 0.50f);
        check(std::abs(hi1 - 41.1f) < 1.2f, "90 F at 70% feels like ~106 F", hi1);
        check(std::abs(hi2 - 46.7f) < 1.5f, "100 F at 50% feels like ~116 F", hi2);
        check(WeatherSystem::heatIndex(20.0f, 0.9f) == 20.0f, "no heat index in mild air", 20.0f);
        // The air here, through the seasons.
        auto meanAt = [](int month, float push, glm::vec3 p, float& fogMax) {
            WeatherSystem w(31, geo());
            w.setMonth(month);
            w.setRegime(Regime::Fair, true);
            if (push != 0.0f)
                w.pushAnomaly(push);
            float hour = 10.0f, dew = 0.0f;
            fogMax = 0.0f;
            for (int i = 0; i < 48; ++i) {
                runHours(w, 1.0f, hour);
                const WeatherHere h = w.at(p);
                dew += h.dewPoint / 48.0f;
                fogMax = std::max(fogMax, h.fog);
            }
            return dew;
        };
        float f0 = 0.0f, f1 = 0.0f, f2 = 0.0f;
        const float jan = meanAt(1, 0.0f, kCountry, f0), jul = meanAt(7, 0.0f, kCountry, f1);
        check(jul > jan + 18.0f, "July's air holds far more water than January's (dew point C)", jul - jan);
        const float hot = meanAt(7, 6.0f, kCountry, f2);
        check(hot > jul + 2.0f, "a hot spell is a humid one", hot - jul);
        // Lake fog: a warm, humid May spell over the cold lake. Mean afternoon
        // fog (the dawn mist gone), same weather with and without the spell.
        auto fogMean = [](int month, float push, glm::vec3 p) {
            float sum = 0.0f;
            int n = 0;
            for (int seed = 0; seed < 6; ++seed) {
                WeatherSystem w(40 + seed, geo());
                w.setMonth(month);
                w.setRegime(Regime::Fair, true);
                if (push != 0.0f)
                    w.pushAnomaly(push);
                float hour = 6.0f;
                for (int i = 0; i < 30; ++i) {
                    runHours(w, 1.0f, hour);
                    if (hour > 13.0f && hour < 18.0f) {
                        sum += w.at(p).fog;
                        ++n;
                    }
                }
            }
            return sum / float(std::max(n, 1));
        };
        const glm::vec3 lakeP = kShyTown + glm::vec3(1500.0f, 0.0f, 0.0f);
        const float mayWarm = fogMean(5, 7.0f, lakeP), mayCool = fogMean(5, -4.0f, lakeP);
        const float ashore = fogMean(5, 7.0f, kShyTown);
        const float inland = fogMean(5, 7.0f, kCountry), augWarm = fogMean(8, 7.0f, lakeP);
        std::printf("    lake fog: may warm %.2f cool %.2f ashore %.2f inland %.2f august %.2f\n", mayWarm, mayCool, ashore,
                    inland, augWarm);
        check(ashore > 0.1f, "the afternoon lake breeze carries it into the lakefront", ashore);
        check(mayWarm > 0.2f && mayWarm > mayCool + 0.15f, "warm May air off the cold lake rolls a fog bank ashore", mayWarm);
        check(inland < 0.5f * mayWarm, "it stays by the lake", inland);
        check(augWarm < 0.5f * mayWarm, "not over August's warm lake", augWarm);
    }

    std::printf("The sun over Shy Town (S11)\n");
    {
        // Chicago (NOAA): Dec 21 sunrise 7:15, sunset 4:22 PM; Jun 21 5:15 and 8:29 PM (daylight time).
        const float decSet = sunsetHour(354.0f), decRise = sunriseHour(354.0f);
        const float junSet = sunsetHour(171.0f), junRise = sunriseHour(171.0f);
        std::printf("    Dec 21 %.2f-%.2f, Jun 21 %.2f-%.2f\n", decRise, decSet, junRise, junSet);
        check(std::abs(decSet - 16.37f) < 0.1f && std::abs(decRise - 7.25f) < 0.1f, "December: dark by 4:22 PM", decSet);
        check(std::abs(junSet - 20.48f) < 0.1f && std::abs(junRise - 5.25f) < 0.1f, "June: light until 8:29 PM", junSet);
        check(std::abs(sunsetHour(300.0f) - sunsetHour(310.0f)) > 0.8f, "the clocks go back in early November", sunsetHour(310.0f));
        const glm::vec3 noonJun = sunDirectionAt(171.0f, 13.0f), noonDec = sunDirectionAt(354.0f, 12.0f);
        const float altJun = std::asin(noonJun.y) * 57.2958f, altDec = std::asin(noonDec.y) * 57.2958f;
        check(std::abs(altJun - 71.5f) < 1.5f && std::abs(altDec - 24.7f) < 1.5f, "midday sun 71 degrees up in June, 25 in December", altDec);
        check(noonDec.z > 0.8f, "the winter sun stands in the south (+Z)", noonDec.z);
        check(sunDirectionAt(171.0f, 7.0f).x > 0.5f && sunDirectionAt(171.0f, 19.0f).x < -0.5f, "rising over the lake (east), setting inland",
              sunDirectionAt(171.0f, 7.0f).x);
        float lit = 0.0f;
        moonDirectionAt(356.0f, 0.0f, &lit);
        check(lit > 0.9f, "a full moon around Christmas 2026", lit);
    }

    std::printf("Fallen leaves (autumn S11)\n");
    {
        check(WeatherSystem::canopyShareOn(200.0f, 0.0f) > 0.99f, "full leaf in July", WeatherSystem::canopyShareOn(200.0f, 0.0f));
        const float oct27 = WeatherSystem::canopyShareOn(300.0f, 0.0f);
        check(oct27 > 0.25f && oct27 < 0.8f, "half the leaves down in late October", oct27);
        check(WeatherSystem::canopyShareOn(330.0f, 0.0f) < 0.03f, "bare by late November", WeatherSystem::canopyShareOn(330.0f, 0.0f));
        check(WeatherSystem::canopyShareOn(300.0f, 4.0f) > oct27 + 0.05f, "a warm autumn holds them longer", WeatherSystem::canopyShareOn(300.0f, 4.0f));
        const float may = WeatherSystem::canopyShareOn(125.0f, 0.0f);
        check(may > 0.2f && may < 0.8f && WeatherSystem::canopyShareOn(100.0f, 0.0f) < 0.01f, "leaf-out in early May", may);
        Geography g3 = geo();
        g3.urban = [](glm::vec2 p) { return p.x > 3000.0f ? 0.0f : (p.x > 0.0f ? 0.6f : 1.0f); };
        const glm::vec3 woods{6000.0f, 0.0f, 0.0f}, suburb{1500.0f, 0.0f, 0.0f}, downtown{-1500.0f, 0.0f, 0.0f};
        auto settled = [&](float day) {
            WeatherSystem w(9, g3);
            w.setDayOfYear(day);
            w.settleLeaves();
            return w;
        };
        const WeatherSystem nov = settled(310.0f);
        const GroundWater a = nov.groundAt(woods), b = nov.groundAt(suburb), c = nov.groundAt(downtown);
        std::printf("    Nov 6: woods %.2f (fresh %.2f), suburb %.2f, downtown %.2f\n", a.leaves, a.leafFresh, b.leaves, c.leaves);
        check(a.leaves > 0.7f, "early November: the woods floor covered", a.leaves);
        check(b.leaves > 0.2f && b.leaves < a.leaves, "the leafy streets carpeted but raked", b.leaves);
        check(c.leaves < 0.6f * b.leaves, "downtown just a scatter", c.leaves);
        check(a.leafFresh > 0.25f, "still gold and red", a.leafFresh);
        const WeatherSystem dec = settled(350.0f);
        check(dec.groundAt(woods).leafFresh < 0.15f, "brown by mid December", dec.groundAt(woods).leafFresh);
        check(dec.groundAt(suburb).leaves < 0.5f * b.leaves, "the city's leaf collection clears the streets", dec.groundAt(suburb).leaves);
        const WeatherSystem jul = settled(200.0f);
        check(jul.groundAt(woods).leaves < 0.7f * a.leaves && jul.groundAt(woods).leaves > 0.05f, "last year's litter rotting under the summer woods",
              jul.groundAt(woods).leaves);
        check(jul.groundAt(suburb).leaves < 0.02f, "no leaves on summer lawns", jul.groundAt(suburb).leaves);
        check(settled(260.0f).groundAt(suburb).leaves < 0.05f, "mid September: barely any down yet", settled(260.0f).groundAt(suburb).leaves);
        // A dry gale sweeps pavements; rain keeps them matted down.
        GroundWater calm, gale, wetGale;
        calm.leaves = gale.leaves = wetGale.leaves = 0.6f;
        wetGale.wet = 1.0f;
        WeatherSystem::stepLeaves(calm, 10.0f, 0.6f, 6.0f * 3600.0f, 0.0f, 2.0f, 0.0f);
        WeatherSystem::stepLeaves(gale, 10.0f, 0.6f, 6.0f * 3600.0f, 0.0f, 18.0f, 0.0f);
        WeatherSystem::stepLeaves(wetGale, 10.0f, 0.6f, 6.0f * 3600.0f, 0.0f, 18.0f, 0.0f);
        check(gale.leaves < calm.leaves - 0.03f && wetGale.leaves > gale.leaves, "a dry gale blows the streets clear, wet leaves stay", gale.leaves);
        // Saved with the game.
        std::stringstream s;
        nov.save(s);
        WeatherSystem back(9, g3);
        std::string line;
        while (std::getline(s, line))
            back.loadLine(line);
        check(std::abs(back.groundAt(woods).leaves - a.leaves) < 1e-3f && std::abs(back.leavesOnTrees() - nov.leavesOnTrees()) < 1e-3f,
              "leaves saved", back.groundAt(woods).leaves);
    }

    std::printf("The holiday calendar (S12)\n");
    {
        using namespace sandbox::weather;
        const Date e26 = easter(2026), e27 = easter(2027);
        check(e26.month == 4 && e26.day == 5 && e27.month == 3 && e27.day == 28, "Easter: 5 April 2026, 28 March 2027", e27.day);
        const Date t26 = thanksgiving(2026);
        check(t26.month == 11 && t26.day == 26, "Thanksgiving 2026: 26 November", t26.day);
        check(memorialDay(2027).day == 31 && laborDay(2027).day == 6, "Memorial Day 31 May, Labor Day 6 September 2027", laborDay(2027).day);
        check(weekdayOf({2026, 12, 25}) == 4, "Christmas 2026 is a Friday", weekdayOf({2026, 12, 25}));
        const Date sp = stPatricksParade(2027);
        check(sp.day == 13 && weekdayOf(sp) == 5, "the river goes green Saturday 13 March 2027", sp.day);
        check(greenRiver(2027, float(dayOfYearOf(sp)) + 0.6f) > 0.9f && greenRiver(2027, float(dayOfYearOf(sp)) + 3.0f) < 0.01f,
              "green that afternoon, gone in a couple of days", greenRiver(2027, float(dayOfYearOf(sp)) + 0.6f));
        check(yearForDay(360.0f) == 2026 && yearForDay(10.0f) == 2027, "the game starts in December 2026", yearForDay(10.0f));
        const int dec20 = dayOfYearOf({2026, 12, 20}), jul10 = dayOfYearOf({2027, 7, 10}), oct20 = dayOfYearOf({2027, 10, 20});
        check(decorationsUp(Holiday::Christmas, 2026, dec20, 0.5f) > 0.5f, "Christmas lights up on 20 December", 1.0f);
        check(decorationsUp(Holiday::Christmas, 2027, jul10, 1.0f) < 0.5f, "none in July", 0.0f);
        check(decorationsUp(Holiday::Christmas, 2027, dayOfYearOf({2027, 11, 5}), 1.0f) > 0.5f &&
                  decorationsUp(Holiday::Christmas, 2027, dayOfYearOf({2027, 11, 5}), 0.2f) < 0.5f,
              "the keenest up in early November, most after Thanksgiving", 1.0f);
        check(decorationsUp(Holiday::Christmas, 2027, dayOfYearOf({2027, 1, 20}), 0.1f) < 0.5f &&
                  decorationsUp(Holiday::Christmas, 2027, dayOfYearOf({2027, 1, 20}), 1.0f) > 0.5f,
              "mostly down by mid January, a slow few still up", 1.0f);
        check(decorationsUp(Holiday::Halloween, 2027, oct20, 0.5f) > 0.5f && decorationsUp(Holiday::Halloween, 2027, dec20, 0.5f) < 0.5f,
              "pumpkins out in October", 1.0f);
        const float sunset = sunsetHour(354.0f);
        check(!lightsOn(14.0f, sunset, 0.5f) && lightsOn(17.5f, sunset, 0.5f) && !lightsOn(2.0f, sunset, 0.5f) && lightsOn(2.0f, sunset, 0.95f),
              "lights on at dusk, off at bedtime, a few all night", sunset);
        check(holidayOn(Holiday::Hanukkah, 2026, dayOfYearOf({2026, 12, 8})) && !holidayOn(Holiday::Hanukkah, 2026, dayOfYearOf({2026, 12, 20})),
              "Hanukkah: eight nights from 4 December 2026", 1.0f);
    }

    std::printf("Fireworks (S12)\n");
    {
        using namespace sandbox::weather;
        const float jul4 = float(dayOfYearOf({2027, 7, 4}));
        float progress = 0.0f, minutes = 0.0f;
        check(Fireworks::showOn(jul4, 21.6f, 2027, &progress, &minutes) && minutes > 15.0f, "a show over the lake on the Fourth at 21:36", minutes);
        check(!Fireworks::showOn(jul4, 20.9f, 2027) && !Fireworks::showOn(jul4, 22.2f, 2027), "not before half past nine, over before ten", progress);
        check(Fireworks::showOn(float(dayOfYearOf({2027, 7, 7})), 21.55f, 2027) && !Fireworks::showOn(float(dayOfYearOf({2027, 7, 8})), 21.55f, 2027),
              "summer Wednesday nights, not Thursdays", 1.0f);
        check(Fireworks::showOn(float(dayOfYearOf({2027, 7, 10})), 22.3f, 2027) && !Fireworks::showOn(float(dayOfYearOf({2027, 10, 9})), 22.3f, 2027),
              "Saturdays at 22:15 in summer, none in October", 1.0f);
        check(Fireworks::showOn(0.0f, 0.05f, 2027), "midnight on New Year's", 1.0f);
        const float peak = Fireworks::neighbourhoodBusy(jul4, 22.0f, 2027);
        check(peak > 0.9f && Fireworks::neighbourhoodBusy(jul4, 19.0f, 2027) < 0.01f && Fireworks::neighbourhoodBusy(jul4 + 1.0f, 0.2f, 2027) > 0.3f,
              "the neighbourhoods go off after dark on the Fourth, into the small hours", peak);
        check(Fireworks::neighbourhoodBusy(float(dayOfYearOf({2027, 2, 10})), 22.0f, 2027) == 0.0f, "nothing in February", 0.0f);
        check(Fireworks::neighbourhoodBusy(364.0f, 23.95f, 2026) > 0.5f && Fireworks::neighbourhoodBusy(0.0f, 0.1f, 2027) > 0.5f,
              "everyone at midnight on New Year's Eve", Fireworks::neighbourhoodBusy(0.0f, 0.1f, 2027));

        // A show's physics: shells burst high, the stars spread tens of metres and fall slowly.
        Fireworks fw;
        fw.showSite = {0.0f, 0.0f, 0.0f};
        fw.startShow(90.0f);
        float topBurst = 0.0f, lowBurst = 1e9f, widest = 0.0f;
        int bursts = 0, maxStars = 0;
        uint32_t lastSerial = 0;
        bool serialsRise = true;
        for (int i = 0; i < 30 * 95; ++i) {
            const size_t before = fw.stars().size();
            fw.step(1.0f / 30.0f, 100.0f, 12.0f, 2027, {0.0f, 2.0f, 400.0f});
            maxStars = std::max(maxStars, int(fw.stars().size()));
            if (fw.burstsSoFar() > bursts) {
                bursts = fw.burstsSoFar();
                if (fw.stars().size() > before) {
                    const float h = fw.stars().back().position.y;
                    topBurst = std::max(topBurst, h);
                    lowBurst = std::min(lowBurst, h);
                }
            }
            for (const auto& st : fw.stars())
                if (st.age > 1.0f)
                    widest = std::max(widest, glm::length(glm::vec2(st.position.x, st.position.z)));
            for (size_t k = 1; k < fw.bangs().size(); ++k)
                if (fw.bangs()[k].serial != fw.bangs()[k - 1].serial + 1)
                    serialsRise = false;
            if (!fw.bangs().empty() && fw.bangs().back().serial != fw.bangSerial())
                serialsRise = false;
            lastSerial = fw.bangSerial();
        }
        check(bursts > 60 && bursts < 400, "about a shell a second, faster at the finale", float(bursts));
        check(lowBurst > 70.0f && topBurst < 330.0f && topBurst > 180.0f, "bursts from ~100 m (3-inch) to ~280 m (8-inch)", topBurst);
        check(widest > 25.0f && widest < 160.0f, "stars spread tens of metres against the drag", widest);
        check(maxStars <= int(Fireworks::kMaxStars) && maxStars > 300, "the star budget holds", float(maxStars));
        check(serialsRise && lastSerial > uint32_t(bursts), "every bang heard once: lifts and bursts", float(lastSerial));
        check(!fw.showRunning(), "the show ends", 1.0f);
        for (int i = 0; i < 30 * 70; ++i)
            fw.step(1.0f / 30.0f, 100.0f, 12.0f, 2027, {0.0f, 2.0f, 400.0f});
        check(fw.stars().empty() && fw.smoke().empty(), "the sky clears: stars burn out, the smoke drifts off", float(fw.smoke().size()));

        // The neighbourhoods on the night of the Fourth: cakes, candles, rockets and strings.
        Fireworks home;
        int asked = 0;
        home.neighbourhood = [&](glm::vec2 near, uint32_t, glm::vec3& out) {
            ++asked;
            out = {near.x + 50.0f, 0.0f, near.y};
            return true;
        };
        int lowStars = 0;
        float highest = 0.0f;
        for (int i = 0; i < 30 * 120; ++i) {
            home.step(1.0f / 30.0f, jul4, 22.0f, 2027, {0.0f, 0.0f, 0.0f});
            for (const auto& st : home.stars()) {
                highest = std::max(highest, st.position.y);
                ++lowStars;
            }
        }
        check(asked > 60 && asked < 400, "a firework every second or so within earshot", float(asked));
        check(lowStars > 0 && highest < 90.0f && highest > 15.0f, "back-yard fireworks go 20-60 m up", highest);
        check(home.showRunning() == false, "no lakefront show at 22:00 the night of the Fourth (it's done by 21:50)", 1.0f);
    }

    std::printf("Flags out on the houses (S12)\n");
    {
        using namespace sandbox::weather;
        const int y = 2027;
        const float base = sandbox::flagShare(y, dayOfYearOf({y, 2, 10})), july = sandbox::flagShare(y, dayOfYearOf({y, 7, 4})),
                    memorial = sandbox::flagShare(y, dayOfYearOf(memorialDay(y))), sept = sandbox::flagShare(y, dayOfYearOf({y, 9, 20}));
        check(base > 0.03f && base < 0.1f && july > 0.25f && memorial > base * 2.0f && sept < 0.1f,
              "a few flags all year, many for Memorial Day and the Fourth, back down after Labor Day", july);

        // The cloth: a 3x5 ft flag on a pole at 45 degrees.
        auto run = [](glm::vec3 wind, float wet, float seconds, FlagCloth& f) {
            const glm::vec3 down = glm::normalize(glm::vec3(-1.0f, -1.0f, 0.0f)); // the pole leans out along +x
            f.hang({2.0f, 4.0f, 0.0f}, down, {1.0f, 0.0f, 0.0f}, 0.3f);
            float worst = 0.0f;
            for (float t = 0.0f; t < seconds; t += 1.0f / 60.0f) {
                f.step(1.0f / 60.0f, wind, wet);
                if (t > 1.0f) // (after the first snap open from hanging still)
                    worst = std::max(worst, f.worstStretch());
            }
            return worst;
        };
        FlagCloth calm, breeze, gale, soaked;
        const float s0 = run({0.0f, 0.0f, 0.0f}, 0.0f, 8.0f, calm);
        check(calm.flyEnd().y < calm.hoistTop().y - 1.2f, "on a calm day it hangs limp down the pole", calm.flyEnd().y - calm.hoistTop().y);
        const float s1 = run({0.0f, 0.0f, 6.0f}, 0.0f, 8.0f, breeze);
        const glm::vec3 b = breeze.flyEnd() - breeze.hoistTop();
        check(b.z > 0.6f, "a 6 m/s breeze carries it out downwind", b.z);
        const float s2 = run({0.0f, 0.0f, 16.0f}, 0.0f, 8.0f, gale);
        const glm::vec3 g = gale.flyEnd() - gale.hoistTop();
        check(g.z > 1.15f && g.y > -0.9f, "a gale streams it nearly straight out", g.z);
        run({0.0f, 0.0f, 6.0f}, 1.0f, 8.0f, soaked);
        check((soaked.flyEnd() - soaked.hoistTop()).y < b.y - 0.05f, "a soaked flag hangs heavier in the same breeze", (soaked.flyEnd() - soaked.hoistTop()).y);
        check(std::max(s0, std::max(s1, s2)) < 0.08f, "the cloth doesn't stretch (under 8%)", std::max(s0, std::max(s1, s2)));
        // It flaps: the free end moves about in a steady wind.
        float lo = 1e9f, hi = -1e9f;
        for (int i = 0; i < 120; ++i) {
            breeze.step(1.0f / 60.0f, {0.0f, 0.0f, 6.0f}, 0.0f);
            const float side = breeze.flyEnd().x;
            lo = std::min(lo, side);
            hi = std::max(hi, side);
        }
        check(hi - lo > 0.05f && hi - lo < 1.2f, "it ripples and flaps in a steady breeze", hi - lo);
    }

    std::printf("Winter look: snow on cars, people bundled up\n");
    {
        const sandbox::CarModelData car = sandbox::buildCarModel(sandbox::carCatalogue()[0]);
        const redline::MeshData thin = buildCarSnowCap(car.bodyFar, 0.05f, 1u);
        const redline::MeshData deep = buildCarSnowCap(car.bodyFar, 0.3f, 1u);
        check(!thin.indices.empty() && !deep.indices.empty(), "a car's snow cap is built from its own shape (triangles)", double(deep.indices.size() / 3));
        float bodyTop = -1e9f, capTop = -1e9f;
        for (const redline::Vertex& v : car.bodyFar.vertices) bodyTop = std::max(bodyTop, v.position.y);
        for (const redline::Vertex& v : deep.vertices) capTop = std::max(capTop, v.position.y);
        check(capTop - bodyTop > 0.18f && capTop - bodyTop < 0.5f, "30 cm of snow stands ~30 cm on the roof (m)", capTop - bodyTop);
        const float wide = (car.bodyFar.bounds.max.x - car.bodyFar.bounds.min.x);
        check(deep.bounds.max.x - deep.bounds.min.x < wide + 0.05f, "... and stays on the car (no wider than it)", deep.bounds.max.x - deep.bounds.min.x);
        float parked = -1.0f, driven = 0.25f;
        stepCarSnow(parked, true, 0.0f, 0.0f, 0.2f, -5.0f, 0.0f);
        check(std::abs(parked - 0.19f) < 0.02f, "a car parked through the storm wakes with the ground's snow on it (m)", parked);
        for (int i = 0; i < 3600; ++i) stepCarSnow(parked, true, 0.0f, 1.0f, 0.4f, -5.0f, 1.0f);
        check(parked > 0.2f && parked < 0.22f, "an hour of 1 mm/h snow adds ~1.2 cm (m)", parked);
        for (int i = 0; i < 60; ++i) stepCarSnow(driven, false, 14.0f, 0.0f, 0.4f, -5.0f, 1.0f);
        check(driven < 0.1f, "a minute at 50 km/h blows most of it off (m)", driven);
        float thaw = 0.3f;
        stepCarSnow(thaw, true, 0.0f, 0.0f, 0.02f, 3.0f, 1.0f);
        check(thaw < 0.05f, "a thaw that clears the ground clears the car", thaw);
        check(CarSnowMeshes::bankHeight(0.0f) == 0.0f && CarSnowMeshes::bankHeight(60.0f) > 0.4f,
              "the plows bank snow against parked cars (m)", CarSnowMeshes::bankHeight(60.0f));

        redline::physics::HumanoidPose walk, cold;
        walk.local[redline::physics::ForeArmL] = glm::angleAxis(-0.2f, glm::vec3(1, 0, 0));
        cold = walk;
        sandbox::bundleUp(cold, 1.0f, 1.0f, true);
        const glm::vec3 nose = cold.local[redline::physics::Head] * glm::vec3(0, 0, 1);
        check(nose.y < -0.1f, "hunched against the wind: chin tucked (head pitch)", nose.y);
        check(nose.x > 0.05f, "... turned away from a wind on the right", nose.x);
        check(glm::angle(cold.local[redline::physics::ForeArmL]) > 0.4f, "... hands in the pockets (elbow bend, rad)", glm::angle(cold.local[redline::physics::ForeArmL]));
    }

    if (g_failures == 0)
        std::printf("All winter checks passed\n");
    else
        std::printf("%d winter check(s) FAILED\n", g_failures);
    return g_failures == 0 ? 0 : 1;
}
