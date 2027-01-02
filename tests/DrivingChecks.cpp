// Headless driving tests: every car model on a big flat test track, no
// window needed. Measures what a car magazine would (0-100 km/h, top speed,
// braking distance, cornering grip) and checks the numbers are believable,
// that the cars sit on their wheels, handbrake turns slide the back out,
// and that crashes are reported (for dents and sounds).
//
// Run RedlineDrivingChecks; it prints a table and returns non-zero if any
// check failed.

#include "../game/src/CarModels.h"
#include "../game/src/OneOffCars.h"
#include "../game/src/vehicles/Handling.h"
#include "../game/src/vehicles/Wipers.h"

#include <redline/physics/Coupling.h>
#include <redline/physics/PhysicsWorld.h>
#include <redline/physics/Vehicle.h>

#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>

using namespace redline::physics;

namespace {

int g_failures = 0;
constexpr float kStep = 1.0f / 60.0f;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.2f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

struct Track {
    PhysicsWorld world;
    Track()
    {
        JPH::RefConst<JPH::Shape> floor = new JPH::BoxShape(JPH::Vec3(3000, 1, 3000));
        world.addStatic(floor.GetPtr(), {0, -1, 0});
        // A concrete wall to crash into, far down the +X side.
        JPH::RefConst<JPH::Shape> wall = new JPH::BoxShape(JPH::Vec3(1, 2, 20));
        world.addStatic(wall.GetPtr(), {400, 2, 0});
        // A 15 cm kerb running along Z far down the -X side (its face at x = -199).
        JPH::RefConst<JPH::Shape> kerb = new JPH::BoxShape(JPH::Vec3(1, 0.075f, 80));
        world.addStatic(kerb.GetPtr(), {-200, 0.075f, 0});
    }
};

// A semi on the test track: the tractor, a trailer on its fifth wheel (and a tanker's slosh).
struct Rig {
    std::unique_ptr<Track> track = std::make_unique<Track>();
    std::unique_ptr<Vehicle> tractor, trailer;
    std::unique_ptr<FifthWheel> hitch;
    std::unique_ptr<TankSlosh> slosh;
    glm::vec3 kingpinTractor{0.0f}, kingpinTrailer{0.0f}; // each body's own frame
    Rig(const sandbox::CarModelData& tm, const sandbox::CarModelData& rm, bool withSlosh = true, const VehicleSettings* trailerSettings = nullptr)
    {
        const glm::vec3 at{0.0f, 0.05f, 0.0f};
        tractor = std::make_unique<Vehicle>(track->world, tm.physics, at, glm::quat(1, 0, 0, 0));
        trailer = std::make_unique<Vehicle>(track->world, trailerSettings ? *trailerSettings : rm.physics,
                                            at + glm::vec3(0.0f, tm.coupling.y - rm.coupling.y, tm.coupling.z - rm.coupling.z), glm::quat(1, 0, 0, 0));
        kingpinTractor = tm.coupling;
        kingpinTrailer = rm.coupling;
        hitch = std::make_unique<FifthWheel>(track->world, *tractor, *trailer, at + tm.coupling);
        if (withSlosh && rm.tankFill > 0.0f)
            slosh = std::make_unique<TankSlosh>(rm.tankLoad, rm.tankFill, rm.tankWidth, rm.tankCentre);
    }
    ~Rig() { hitch.reset(); }
    void step(const DriverInput& in)
    {
        tractor->drive(in, kStep);
        if (hitch)
            trailer->tow(*tractor, kStep);
        else
            trailer->park();
        if (slosh)
            slosh->update(track->world, trailer->body(), kStep);
        track->world.step(kStep);
        tractor->afterPhysics();
        trailer->afterPhysics();
        if (std::getenv("REDLINE_TRACE"))
            for (const Impact& h : track->world.takeImpacts())
                std::printf("    impact a=%s b=%s speed %.1f at %.1f %.1f %.1f\n", h.a == tractor->body() ? "tractor" : h.a == trailer->body() ? "trailer" : "other",
                            h.b == tractor->body() ? "tractor" : h.b == trailer->body() ? "trailer" : "other", double(h.speed), double(h.point.x), double(h.point.y), double(h.point.z));
    }
    void park(int steps)
    {
        for (int i = 0; i < steps; ++i) {
            tractor->park();
            trailer->tow(*tractor, kStep);
            track->world.step(kStep);
            tractor->afterPhysics();
            trailer->afterPhysics();
        }
    }
    float kmh() const { return tractor->state().forwardSpeed * 3.6f; }
    // How far apart the two halves of the coupling are (0 while it holds).
    float hitchGap() const
    {
        const glm::vec3 a = tractor->state().position + tractor->state().rotation * kingpinTractor;
        const glm::vec3 b = trailer->state().position + trailer->state().rotation * kingpinTrailer;
        return glm::length(a - b);
    }
};

struct Run {
    std::unique_ptr<Track> track = std::make_unique<Track>();
    std::unique_ptr<Vehicle> car;
    Run(const VehicleSettings& s, const glm::vec3& at = {0, 0.05f, 0}, float yaw = 0.0f)
    {
        car = std::make_unique<Vehicle>(track->world, s, at, glm::angleAxis(yaw, glm::vec3(0, 1, 0)));
    }
    void step(const DriverInput& in)
    {
        car->drive(in, kStep);
        track->world.step(kStep);
        car->afterPhysics();
    }
    void park(int steps)
    {
        for (int i = 0; i < steps; ++i) {
            car->park();
            track->world.step(kStep);
            car->afterPhysics();
        }
    }
    float kmh() const { return car->state().forwardSpeed * 3.6f; }
};

} // namespace

int main()
{
    // The catalogue the game drives: with the time car and the period cars it brings (main.cpp adds them at start).
    sandbox::addTimeCarToCatalogue();
    // REDLINE_CAR=text: only the models whose name contains it.
    const char* only = std::getenv("REDLINE_CAR");
    // The cars as the game has them: built-in values, their tyres, then the handling file.
    std::vector<sandbox::CarModelData> models;
    for (const sandbox::CarDesign& d : sandbox::carCatalogue())
        models.push_back(sandbox::buildCarModel(d));
    sandbox::fitBuiltInTyres(models);
    // (The driving values only: each car's meshes stay with `models`. Whole copies of 165 cars' packs, three of them
    // in the handling checks below, ran a 15 GB machine out of memory.)
    const auto drivingOnly = [](const std::vector<sandbox::CarModelData>& from) {
        std::vector<sandbox::CarModelData> to;
        to.reserve(from.size());
        for (const sandbox::CarModelData& m : from) {
            to.push_back(m);
            sandbox::CarModelData& c = to.back();
            for (redline::MeshData* mesh : {&c.body, &c.bodyFar, &c.bodyMid, &c.glass, &c.wheel, &c.wheelFar, &c.caliper, &c.wheelRear,
                                            &c.wheelRearFar, &c.caliperRear, &c.wheelRim, &c.wheelRimFar, &c.tyreFlat, &c.tyreFlatFar})
                *mesh = redline::MeshData{};
        }
        return to;
    };
    const std::vector<sandbox::CarModelData> builtIn = drivingOnly(models);
    std::string handlingText;
    if (const std::string path = sandbox::handlingPath(); !path.empty()) {
        std::ifstream f(path, std::ios::binary);
        std::stringstream ss;
        ss << f.rdbuf();
        handlingText = ss.str();
        std::string report;
        const bool read = sandbox::applyHandling(handlingText, models, &report);
        std::printf("Handling file %s%s\n%s", path.c_str(), read ? "" : " (unreadable)", report.c_str());
        check(read && report.empty(), "the handling file reads with no problems", double(report.size()));
    }
    // Blender-built bodies (tools/cars/build_car.py): every everyday car has one, the same size as
    // its design (the crash structure and the seats come from the design), with its lighter copies.
    if (!only) {
        int modelled = 0, everyday = 0;
        for (size_t mi = 0; mi < models.size(); ++mi) {
            const sandbox::CarDesign& d = sandbox::carCatalogue()[mi];
            if (d.livery != sandbox::Livery::None || d.oneOff || d.heavyPack || d.slug == "reserved") // (a handed-over truck or van: the Trucks section; a number kept free)
                continue;
            ++everyday;
            const sandbox::CarModelData& m = models[mi];
            if (!m.modelled)
                continue;
            ++modelled;
            redline::Bounds b;
            for (const redline::Vertex& v : m.body.vertices)
                b.include(v.position);
            const std::string name = d.make + " " + d.model;
            std::printf("  %-24s body %6zu tris, mid %6zu, far %5zu; %.2f x %.2f x %.2f m\n", name.c_str(), m.body.indices.size() / 3,
                        m.bodyMid.indices.size() / 3, m.bodyFar.indices.size() / 3, double(b.max.x - b.min.x), double(b.max.y),
                        double(b.max.z - b.min.z));
            // Off-road builds wear a winch bumper, a steel rear bumper and a roof light bar past the stock body.
            const float kitLength = d.mudTyres ? 0.5f : 0.0f, kitHeight = d.mudTyres ? 0.3f : 0.0f;
            check(std::abs((b.max.z - b.min.z) - d.length - kitLength * 0.5f) < 0.08f + kitLength * 0.5f, (name + ": the modelled body is the design's length (m)").c_str(),
                  double(b.max.z - b.min.z));
            // (A handed-over car's width is measured over its widest point, mirrors or not: a lifted truck's flares, a
            // hypercar's mirrors on stalks inside its body line. So its body reaches that width, to the centimetre.)
            // (A quad's widest point is often its tyres, a couple of centimetres past the fenders: the body may stop short.)
            // (Nor does an open-wheel racer's: its tyres stand out in the air past the tub and the wings' end plates.)
            const float shy = d.powersport || d.openCockpit ? 0.05f : d.mudTyres || d.piecePack ? 0.01f : 0.0f;
            // (Over its wider side: a motorhome's awning rail and step stand out on the door side only, the Cresthaven's
            // 6 cm past its left mirror.)
            const float halfWide = std::max(b.max.x, -b.min.x);
            check(halfWide < d.width * 0.5f + 0.3f && halfWide > d.width * 0.5f - shy, (name + ": as wide, mirrors out (m)").c_str(),
                  double(halfWide));
            // (A car of the past carries its aerial: a whip on the fender, a service car's radio whip up to a metre over
            // the roof.)
            const float aerial = d.duty != sandbox::Livery::None ? 1.0f : d.madeFrom > 0 ? 0.3f : 0.0f;
            check(b.max.y < d.roofHeight + 0.1f + kitHeight + aerial && b.max.y > d.roofHeight - 0.05f, (name + ": as tall (m)").c_str(), double(b.max.y));
            check((!m.glass.empty() || d.openCockpit) && m.bodyFar.indices.size() / 3 < 12000 && m.bodyMid.indices.size() < m.body.indices.size(),
                  (name + ": glass, a lighter mid body and a far body under 12k triangles").c_str(), double(m.bodyFar.indices.size() / 3));
            bool seated = true;
            for (const glm::vec3& seat : m.seats)
                seated = seated && seat.x > b.min.x && seat.x < b.max.x && seat.y < b.max.y && seat.z > b.min.z && seat.z < b.max.z;
            check(seated, (name + ": every seat inside the body").c_str(), double(m.seats.size()));
        }
        check(modelled == everyday, "every everyday car has its Blender-built body (assets/cars)", modelled);
        // The Collection's one-offs (tools/cars/oneoffs): a light pack that's always loaded, and the full car.
        int oneOffs = 0;
        for (size_t mi = 0; mi < models.size(); ++mi) {
            const sandbox::CarDesign& d = sandbox::carCatalogue()[mi];
            if (!d.oneOff)
                continue;
            const sandbox::CarModelData& m = models[mi];
            const std::string name = d.make + " " + d.model;
            check(m.modelled && m.oneOff && !m.wheelRear.empty() && !m.caliperRear.empty(), (name + ": its light pack loads").c_str(), 1);
            if (!m.oneOff)
                continue;
            ++oneOffs;
            size_t full = 0, pieces = 0, hinged = 0, gpuBytes = 0;
            redline::Bounds b;
            bool doors = false, wheels = false;
            for (const auto& [piece, mesh] : sandbox::readOneOffPack(m.nearPack)) {
                const bool wheel = piece.rfind("wheel_", 0) == 0 || piece.rfind("brake_", 0) == 0;
                full += mesh.indices.size() / 3 * (wheel ? 2 : 1);
                gpuBytes += (mesh.vertices.size() * 40 + mesh.indices.size() * 4) * (wheel ? 2 : 1);
                ++pieces;
                wheels |= piece == "wheel_rear";
                doors |= piece.rfind("door_", 0) == 0;
                if (!wheel)
                    for (const redline::Vertex& v : mesh.vertices)
                        b.include(v.position);
            }
            hinged = m.hinges.size();
            std::printf("  %-44s %4zuk tris in %zu pieces, light body %zuk, far %zu; %.2f m long\n", name.c_str(), full / 1000, pieces,
                        m.body.indices.size() / 3000, m.bodyFar.indices.size() / 3, double(b.max.z - b.min.z));
            // Up close only (the near pack loads within a few metres or with someone in it). A cabin at the detail
            // raise's level (vvslov 12-25: sculpted seats, stitched trim, sill plates, a real dash) takes the near car
            // to ~1.7M triangles; the near pack must still fit 80 MB on the GPU (40 bytes a vertex, 12 a triangle).
            check(full > 450000 && full < 1900000 && wheels && doors && hinged >= 2, (name + ": the full car, doors and wheels apart").c_str(), double(full));
            check(gpuBytes < 80u * 1000u * 1000u, (name + ": the near car fits 80 MB on the GPU (MB)").c_str(), double(gpuBytes) / 1e6);
            check(m.body.indices.size() / 3 < 66000 && m.bodyFar.indices.size() / 3 < 13000, (name + ": a light body and a far one").c_str(),
                  double(m.body.indices.size() / 3));
            // At least the design's length; a plow, a pair of propellers or a wheelie bar may stick out past it.
            check(b.max.z - b.min.z > d.length - 0.12f && b.max.z - b.min.z < d.length + 1.9f && b.max.x > d.width * 0.5f - 0.06f,
                  (name + ": the design's size (m)").c_str(), double(b.max.z - b.min.z));
            check(b.min.y > 0.02f, (name + ": nothing drags on the road (m)").c_str(), double(b.min.y));
            bool seated = true;
            for (const glm::vec3& seat : m.seats)
                seated = seated && seat.x > b.min.x && seat.x < b.max.x && seat.y < b.max.y && seat.z > b.min.z && seat.z < b.max.z;
            check(seated, (name + ": every seat inside the body").c_str(), double(m.seats.size()));
        }
        check(oneOffs == 48, "all 48 one-off cars have their own models", oneOffs);
        sandbox::CarModelData none;
        check(!sandbox::loadCarPack("no-such-car", none) && !none.modelled, "a model with no pack keeps the lofted body", 0);
    }
    {
        // The inside mark on a pack made before convert.py set it (markCarInside): a seat and a dark dash inside the
        // body get uv.y -1, the tyre's arch and the sill keep their road dirt, and a pack marked already is left alone.
        const auto vert = [](glm::vec3 p, glm::vec3 n, float material) {
            redline::Vertex v{};
            v.position = p;
            v.normal = n;
            v.material = material;
            return v;
        };
        redline::MeshData body;
        for (int k = 0; k <= 44; ++k) // the outline: 1.8 m wide, 4.4 m long
            for (float x : {-0.9f, 0.9f}) {
                const float z = -2.2f + 0.1f * float(k);
                body.vertices.push_back(vert({x, 0.5f, z}, {x > 0.0f ? 1.0f : -1.0f, 0.0f, 0.0f}, 11.0f));
            }
        const size_t first = body.vertices.size();
        body.vertices.push_back(vert({0.35f, 0.45f, 0.0f}, {0, 1, 0}, 0.0f));   // a seat cushion
        body.vertices.push_back(vert({0.0f, 0.85f, 0.9f}, {0, 0, -1}, 0.0f));   // the dash
        body.vertices.push_back(vert({0.75f, 0.45f, 1.3f}, {1, 0, 0}, 0.0f));   // the front arch's liner
        body.vertices.push_back(vert({0.30f, 0.15f, 0.0f}, {0, -1, 0}, 0.0f));  // under the floor
        std::vector<std::pair<std::string, redline::MeshData>> meshes{{"body", body}};
        sandbox::CarInsideRule rule;
        rule.on = true;
        rule.frontAxleZ = 1.3f;
        rule.rearAxleZ = -1.3f;
        rule.frontRadius = rule.rearRadius = 0.33f;
        rule.frontHalfTrack = rule.rearHalfTrack = 0.78f;
        const size_t n = sandbox::markCarInside(meshes, rule);
        const auto& v = meshes[0].second.vertices;
        const auto inside = [&](size_t k) { return std::abs(v[k].uv.y + 1.0f) < 1e-3f; };
        check(inside(first) && inside(first + 1) && !inside(first + 2) && !inside(first + 3), "an unmarked pack gets the inside mark on load: seat and dash, not arch or floor", double(n));
        const size_t again = sandbox::markCarInside(meshes, rule);
        check(again == 0, "a pack that carries the inside mark is left as it is", double(again));
    }
    std::printf("%-26s %8s %8s %8s %9s %8s %8s\n", "car", "0-100 s", "top km/h", "100-0 m", "corner g", "drift deg", "ride cm");
    for (size_t mi = 0; mi < models.size(); ++mi) {
        const sandbox::CarDesign& d = sandbox::carCatalogue()[mi];
        const sandbox::CarModelData& model = models[mi];
        // (A snowmobile is judged here on bare ground, where it's held to its bare-ground speed: below, on snow.)
        VehicleSettings bare = model.physics;
        if (bare.snowRunner)
            bare.governedSpeed = bare.bareSpeed;
        const VehicleSettings& s = bare;
        const std::string name = d.make + " " + d.model;
        if (d.slug == "reserved" || (only && name.find(only) == std::string::npos))
            continue; // (a placeholder holds a number for a model not in yet: NewSetCars.h addSmallVehicles)
        if (sandbox::trailerLivery(d.livery) || s.trailer)
            continue; // no engine: trailers are driven behind a tractor below (Semis; the airport's power cart behind its tug)
        // Ambulances, fire engines and the city's trucks: slower, and they don't corner like cars.
        // (A box truck, a mover, a parcel van or a refuse loader is a truck whatever its paint: vvslov's heavy trucks
        // and vans are heavyPack. A Collection one-off over 3.5 t, the motorhome or the step van, is judged as one too.)
        // (An RV or camper van is judged as a van too: a 3-tonne high-top on a V8 takes ~15 s to 100 and tops out
        // near 145, as the real ones.)
        // (vvslov's pickups, off-roaders and race trucks are heavyPack too, but drive like the cars they are: judged as
        // an off-roader is, by its day. The army trucks, the rigs and the show truck are trucks.)
        const sandbox::VehicleClass cls = d.vehicleClass;
        const bool lightTruck = d.heavyPack && d.physics.mass < 6000.0f &&
                                (cls == sandbox::VehicleClass::Pickup || cls == sandbox::VehicleClass::OffRoad ||
                                 cls == sandbox::VehicleClass::Classic || cls == sandbox::VehicleClass::Special);
        const bool truck = sandbox::heavyLivery(d.livery) || (d.heavyPack && !lightTruck) || (d.oneOff && s.mass > 3500.0f) ||
                           d.vehicleClass == sandbox::VehicleClass::Camper;
        // A Collection minicar (the bubble car, the first small hatch, the kei truck): under 900 kg on a small
        // engine. Real ones: a 1957 bubble car tops out near 90 km/h, a kei truck takes 20-25 s to 100.
        const bool minicar = d.oneOff && s.mass < 900.0f && s.engineTorque < 110.0f;
        // A truck governed below 100 km/h (an army truck, an old cab-over): judged to 80, and to its governor.
        const float governedKmh = s.governedSpeed * 3.6f;
        // (A road train's 100 km/h is one too: it never quite gets to 100. So is an old truck with no governor,
        // whose gears stop it at 65-90 km/h, as they did.)
        const bool oldTruck = truck && d.heavyPack && d.year > 0 && d.year < 1975 && governedKmh <= 0.0f;
        const bool slowTruck = truck && d.heavyPack && ((governedKmh > 0.0f && governedKmh <= 100.5f) || oldTruck);
        // A race truck, a jet show truck or an electric tractor running empty: as quick off the line as the real ones
        // (a racing truck is held to 160 km/h; an empty electric tractor does 0-100 in about 7 s).
        // (Told by its torque for its weight: a race or jet truck has over 0.7 Nm a kilo, a highway tractor 0.2-0.45.)
        const bool quickTruck = truck && d.heavyPack &&
                                (cls == sandbox::VehicleClass::Special || d.sound == sandbox::EngineSound::Electric ||
                                 s.engineTorque > 0.7f * s.mass);
        // An old car (its real top speed and brakes: a 1926 tourer did 110 km/h, on two-inch drums).
        // (A period racer among the supercars, the 1970 flat-12 endurance car, is as quick as its real one: it's
        // judged as a supercar, not by its day.)
        // (The time travel town's period cars give their day as the years they were sold in.)
        const int dayOf = d.year > 0 ? d.year : d.madeFrom;
        const bool vintage = dayOf > 0 && dayOf < 1975 && !(d.exotic && dayOf > 1960);
        // A working 4x4 or small pickup of before 2000 on a small engine (the Croft 90 follows a 111 hp Defender
        // 90 Tdi: 0-100 in about 16 s and 135 km/h flat out; the Tanuki Hopper a 67 hp BRAT): judged by its day too.
        // An airport ground machine held to an airside speed (a baggage tug's 30 km/h, a belt loader's 24, a
        // container loader's 16, an apron bus's 60): judged at its own speed, never on a road's. So is an old bus held to
        // its own (the 1954 Duchess double-decker's 55 km/h).
        const bool airside = (d.vehicleClass == sandbox::VehicleClass::Airport || (d.vehicleClass == sandbox::VehicleClass::Transit && vintage)) &&
                             s.governedSpeed > 0.0f && s.governedSpeed * 3.6f < 70.0f ||
                             // (and a wheeled working machine, a loader, a grader, a crane, at the speed it's built for)
                             d.wheelsHidden && !s.tracked && s.governedSpeed > 0.0f && s.governedSpeed * 3.6f < 90.0f;
        // A land-speed streamliner (the Salt Spear, about 750 km/h on the salt, 6 degrees of lock): no handbrake turns.
        const bool landSpeed = d.vehicleClass == sandbox::VehicleClass::Special && s.maxSteerDegrees > 0.0f && s.maxSteerDegrees < 10.0f;
        // A crawler (an excavator, a dozer: VehicleSettings::tracked): on its tracks at a walking pace (a 33 t
        // excavator 5.5 km/h, a dozer 10), steered by its tracks and turned on the spot: judged at its own speed.
        const bool crawler = s.tracked;
        const bool slowUtility = dayOf > 0 && dayOf < 2000 && s.engineTorque < 300.0f &&
                                 (d.vehicleClass == sandbox::VehicleClass::OffRoad || d.vehicleClass == sandbox::VehicleClass::Pickup);

        // Sits on its wheels: body at its design height, wheels inside the arches.
        float ride = 0.0f;
        {
            Run r(s);
            r.park(150);
            ride = r.car->state().position.y;
            const auto& w = r.car->wheels()[0];
            const glm::vec3 local = glm::inverse(r.car->state().rotation) * (w.position - r.car->state().position);
            check(std::abs(ride) < 0.06f, name + ": parked at ride height", ride);
            check(std::abs(local.y - d.wheelRadius) < 0.06f, name + ": wheel sits in its arch", local.y - d.wheelRadius);
            check(r.car->state().wheelsOnGround == 4, name + ": all four wheels down", r.car->state().wheelsOnGround);
        }
        // Full throttle: 0-100 and top speed.
        float zeroTo100 = -1.0f, zeroTo80 = -1.0f, zeroTo60 = -1.0f, zeroTo30 = -1.0f, zeroTo10 = -1.0f, top = 0.0f;
        // A truck at its gross weight (a loaded dump truck or mixer, 25-30 t): real ones take 30-40 s to 80 km/h
        // (FHWA: about 1 m/s2 from rest, falling to nothing near 120 km/h) and roll over in a hard turn.
        const bool laden = truck && s.mass > 20000.0f;
        {
            Run r(s);
            r.park(60);
            DriverInput in;
            in.throttle = 1.0f;
            if (s.launchRpm > 0.0f) {
                // A car with launch control launches the way the magazines time it: both pedals down for a
                // moment with the revs held, then off the brake (the clock starts there).
                in.brake = 1.0f;
                for (int i = 0; i < 90; ++i)
                    r.step(in);
                check(r.kmh() < 1.0f, name + ": launch control holds the car still on the brakes", r.kmh());
                check(r.car->state().rpm > 0.8f * s.launchRpm, name + ": launch control holds the revs up", r.car->state().rpm);
                in.brake = 0.0f;
            }
            for (int i = 0; i < 60 * 45; ++i) {
                r.step(in);
                if (zeroTo100 < 0.0f && r.kmh() >= 100.0f)
                    zeroTo100 = float(i) * kStep;
                if (zeroTo80 < 0.0f && r.kmh() >= 80.0f)
                    zeroTo80 = float(i) * kStep;
                if (zeroTo10 < 0.0f && r.kmh() >= 10.0f)
                    zeroTo10 = float(i) * kStep;
                if (zeroTo30 < 0.0f && r.kmh() >= 30.0f)
                    zeroTo30 = float(i) * kStep;
                if (zeroTo60 < 0.0f && r.kmh() >= 60.0f)
                    zeroTo60 = float(i) * kStep;
                if (std::getenv("REDLINE_TRACE") && i % 60 == 0)
                    std::printf("    t=%ds %.1f km/h gear %d rpm %.0f wheels %d y %.2f slip %.2f %.2f %.2f %.2f\n", i / 60, double(r.kmh()), r.car->state().gear,
                                double(r.car->state().rpm), r.car->state().wheelsOnGround, double(r.car->state().position.y),
                                double(r.car->wheels()[0].longitudinalSlip), double(r.car->wheels()[1].longitudinalSlip),
                                double(r.car->wheels()[2].longitudinalSlip), double(r.car->wheels()[3].longitudinalSlip));
                top = std::max(top, r.kmh());
            }
            if (s.governedSpeed > 0.0f)
                check(top < s.governedSpeed * 3.6f + 2.0f, name + ": holds its road-speed governor (km/h)", top);
            if (crawler) {
                check(top > s.governedSpeed * 3.6f * 0.85f, name + ": gets up to its tracks' speed (km/h)", top);
            } else if (airside) {
                check(top > s.governedSpeed * 3.6f * 0.85f, name + ": gets up to its airside speed (km/h)", top);
            } else if (d.powersport) {
                // Quads, the trike and the side-by-side, against their real classes: a sport quad does 0-80 in ~4-6 s
                // and tops out at 110-125 km/h, a utility quad ~95, a touring trike ~180, a sport side-by-side ~130.
                check(zeroTo80 > 2.5f && zeroTo80 < 12.0f, name + ": 0-80 km/h in its class's time (a quad, trike or side-by-side)", zeroTo80);
                check(top > 85.0f && top < 210.0f, name + ": believable top speed for its class", top);
            } else if (s.skidSteer) {
                // A tank or tracked carrier (skid steered on its tracks): a 1940s tank takes 10-20 s to 30 km/h, a
                // turbine tank about 7; each gets up to its own top speed, held there by its governor or its gears.
                if (governedKmh < 30.0f) // (the 480-tonne fortress, held to 12 km/h: briskly up to its own speed)
                    check(zeroTo10 > 1.0f && zeroTo10 < 30.0f, name + ": 0-10 km/h in a fortress's time", zeroTo10);
                else
                    check(zeroTo30 > 2.5f && zeroTo30 < 25.0f, name + ": 0-30 km/h in a tracked vehicle's time", zeroTo30);
                check(top > governedKmh - 8.0f && top < governedKmh + 3.0f, name + ": gets up to its top speed (tracked)", top);
            } else if (laden) {
                check(zeroTo80 > 15.0f && zeroTo80 < 45.0f, name + ": 0-80 km/h in a laden truck's time", zeroTo80);
                check(top > 85.0f && top < 140.0f, name + ": a laden truck gets up to road speed", top);
            } else if (slowTruck && governedKmh > 0.0f && governedKmh < 85.0f) {
                // A yard spotter held to 40 km/h: up to its governor, briskly.
                check(top > governedKmh - 10.0f && top < governedKmh + 2.0f, name + ": gets up to its governor (a yard truck)", top);
            } else if (oldTruck) {
                check(zeroTo60 > 6.0f && zeroTo60 < 45.0f, name + ": 0-60 km/h in a believable time (an old truck)", zeroTo60);
                check(top > 60.0f && top < 110.0f, name + ": an old truck's top speed, its gears' (an old truck)", top);
            } else if (slowTruck) {
                check(zeroTo80 > 8.0f && zeroTo80 < 45.0f, name + ": 0-80 km/h in a believable time (a slow truck)", zeroTo80);
                check(top > governedKmh - 10.0f, name + ": gets up to its governor (a slow truck)", top);
            } else if (truck && vintage) {
                // A coach or truck of the 1930s-50s (the 1937 Silverliner: about 95 km/h flat out on its petrol six).
                check(zeroTo80 > 12.0f && zeroTo80 < 60.0f, name + ": 0-80 km/h in a believable time (an old coach or truck)", zeroTo80);
                check(top > 80.0f && top < 140.0f, name + ": believable top speed (an old coach or truck)", top);
            } else if (quickTruck) {
                check(zeroTo100 > 3.0f && zeroTo100 < 45.0f, name + ": 0-100 km/h in a believable time (a race, show or electric truck)", zeroTo100);
                check(top > 100.0f && top < 300.0f, name + ": believable top speed (a race, show or electric truck)", top);
            } else if (truck) {
                check(zeroTo100 > 8.0f && zeroTo100 < 45.0f, name + ": 0-100 km/h in a believable time (a truck)", zeroTo100);
                check(top > 100.0f && top < 200.0f, name + ": believable top speed (a truck or van)", top);
            } else if (minicar) {
                check(zeroTo100 < 0.0f || (zeroTo100 > 8.0f && zeroTo100 < 45.0f), name + ": 0-100 km/h in a minicar's time (if it gets there)", zeroTo100);
                check(top > 85.0f && top < 180.0f, name + ": believable top speed for a minicar", top);
            } else if (vintage && d.cylinders > 0 && d.cylinders <= 2) {
                // A two-cylinder city car of the 1950s-60s (the Pulce follows the Fiat 500 D: 18 hp, 95 km/h flat out)
                // never reaches 100: held to its own class, 0-80 within 50 s and a top of 75-130.
                check(zeroTo80 > 8.0f && zeroTo80 < 50.0f, name + ": 0-80 km/h in a believable time (a two-cylinder city car)", zeroTo80);
                check(top > 75.0f && top < 130.0f, name + ": believable top speed (a two-cylinder city car)", top);
            } else if (vintage || lightTruck || (d.oneOff && d.style == sandbox::BodyStyle::SUV) || slowUtility) {
                check(zeroTo100 > (lightTruck ? 3.0f : 4.5f) && zeroTo100 < 48.0f, name + ": 0-100 km/h in a believable time for its day", zeroTo100);
                check(top > 100.0f && top < 290.0f, name + ": believable top speed for its day", top);
            } else {
                check(zeroTo100 > 2.5f && zeroTo100 < 14.0f, name + ": 0-100 km/h in a believable time", zeroTo100);
                // Hypercars are real: a V12 supercar tops out around 350 km/h, the fastest near 440.
                // (The 1988 electric prototype is held to about 130, like the real ones.)
                // (A land-speed streamliner, geared for the salt flats, goes on to 800.)
                check(top > (d.oneOff && d.sound == sandbox::EngineSound::Electric ? 120.0f : 150.0f) && top < (landSpeed ? 800.0f : 440.0f),
                      name + ": believable top speed", top);
            }
        }
        // Brakes from 100 km/h.
        float stopping = 0.0f;
        {
            Run r(s);
            r.park(30);
            DriverInput in;
            in.throttle = 1.0f;
            for (int i = 0; i < 60 * 120 && r.kmh() < 100.0f && r.car->state().position.z < 2000.0f; ++i) {
                r.step(in);
                if (std::getenv("REDLINE_TRACE") && i % 60 == 0)
                    std::printf("    brake run t=%ds %.1f km/h y %.2f z %.1f wheels %d\n", i / 60, double(r.kmh()), double(r.car->state().position.y),
                                double(r.car->state().position.z), r.car->state().wheelsOnGround);
            }
            const glm::vec3 from = r.car->state().position;
            const float fromKmh = r.kmh();
            in = {};
            in.brake = 1.0f;
            for (int i = 0; i < 60 * 10 && r.kmh() > 0.5f; ++i)
                r.step(in);
            stopping = glm::length(r.car->state().position - from);
            // A lifted pickup on mud-terrain tyres needs a few metres more (real ones test ~48-52 m).
            // A laden truck: FMVSS 121 allows a loaded single-unit truck 310 ft from 60 mph (about 100 m from 100 km/h).
            if (d.powersport && fromKmh < 99.0f) // (one that can't reach 100: from its top, scaled up as v squared)
                stopping *= (100.0f / std::max(fromKmh, 50.0f)) * (100.0f / std::max(fromKmh, 50.0f));
            else if (airside) // (from its airside top, scaled up the same way)
                stopping *= (100.0f / std::max(fromKmh, 10.0f)) * (100.0f / std::max(fromKmh, 10.0f));
            else if (fromKmh < 97.0f && !crawler && !s.snowRunner) // (a slow truck: from its top speed, scaled the same way)
                stopping *= (100.0f / std::max(fromKmh, 1.0f)) * (100.0f / std::max(fromKmh, 1.0f));
            if (crawler) { // (off the levers its tracks stop it within a metre or two from its top: hydrostatic drive;
                // a quicker one, a snow groomer at 23 km/h, about as hard as a machine's brakes, 0.7 g)
                const float v = fromKmh / 3.6f;
                check(fromKmh > 0.85f * s.governedSpeed * 3.6f && stopping < std::max(2.0f, v * v / (2.0f * 0.7f * 9.81f)),
                      name + ": stops on its tracks off the levers (m)", stopping);
            }
            else if (s.snowRunner) {
                // (A snowmobile on bare road: its skis skate and only its track brakes well, from its 35 km/h within
                // about four lengths. On snow, below.)
                const float scale = (100.0f / std::max(fromKmh, 10.0f)) * (100.0f / std::max(fromKmh, 10.0f));
                check(stopping / scale < 16.0f, name + ": on bare road it stops from its top within 16 m", stopping / scale);
            } else if (airside && s.governedSpeed * 3.6f < 16.0f) {
                // (A machine slower than a jog, a steam traction engine, a roller: scaled up from its top forty-fold or
                // more, the brakes' first fraction of a second decides it. As a crawler: within a couple of metres.)
                const float scale = (100.0f / std::max(fromKmh, 10.0f)) * (100.0f / std::max(fromKmh, 10.0f));
                check(stopping / scale < 2.5f, name + ": stops within a couple of metres from its top (m)", stopping / scale);
            } else
            check(stopping > 25.0f && stopping < (laden ? 100.0f : truck || vintage ? 75.0f : lightTruck ? 60.0f : d.mudTyres ? 54.0f : 48.0f), name + ": stops from 100 km/h in a real distance", stopping);
        }
        // Steady cornering at ~60 km/h: grip, and it doesn't roll over.
        float cornerG = 0.0f;
        if (crawler) {
            // A crawler turns on its tracks: on the spot (one track forward, one back) a half turn in well under
            // half a minute, the way the lever is pushed (D: to the right), flat on its tracks; and steered on the move.
            Run r(s);
            r.park(60);
            DriverInput in;
            in.steer = 1.0f;
            float yaw = 0.0f, drift = 0.0f;
            glm::vec3 fwd0 = r.car->state().rotation * glm::vec3(0, 0, 1);
            // (where its tracks' middle stands: it turns about that, not the overall length's middle)
            auto middle = [&]() { return r.car->state().position + r.car->state().rotation * glm::vec3(0.0f, 0.0f, s.axleCenter); };
            const glm::vec3 from = middle();
            int least = 4;
            for (int i = 0; i < 60 * 10; ++i) {
                r.step(in);
                const glm::vec3 f = r.car->state().rotation * glm::vec3(0, 0, 1);
                yaw += std::atan2(glm::cross(fwd0, f).y, glm::dot(fwd0, f));
                fwd0 = f;
                least = std::min(least, r.car->state().wheelsOnGround);
            }
            drift = glm::length(middle() - from);
            std::printf("    %s on the spot: turned %.0f deg in 10 s, moved %.2f m\n", name.c_str(), double(glm::degrees(yaw)), double(drift));
            check(glm::degrees(yaw) < -90.0f, name + ": turns on the spot on its tracks, to the right on D (degrees in 10 s)", glm::degrees(yaw));
            check(drift < 1.5f && least >= 3, name + ": turning on the spot stays where it is, on its tracks (m)", drift);
            in = {};
            in.throttle = 1.0f;
            for (int i = 0; i < 60 * 6; ++i)
                r.step(in);
            in.steer = -1.0f;
            yaw = 0.0f;
            for (int i = 0; i < 60 * 6; ++i) {
                r.step(in);
                const glm::vec3 f = r.car->state().rotation * glm::vec3(0, 0, 1);
                yaw += std::atan2(glm::cross(fwd0, f).y, glm::dot(fwd0, f));
                fwd0 = f;
            }
            std::printf("    %s steered on the move: %.0f deg in 6 s at %.1f km/h\n", name.c_str(), double(glm::degrees(yaw)), double(r.kmh()));
            check(glm::degrees(yaw) > 30.0f && r.kmh() > 1.0f, name + ": steers on the move, to the left on A (degrees in 6 s)", glm::degrees(yaw));
        } else {
            Run r(s);
            r.park(30);
            DriverInput in;
            in.throttle = 1.0f;
            // (A quad or trike corners slower and steers less: at 60 km/h on 70% lock any real ATV rolls.)
            // (An airside machine at the speed it's held to, on the lock for a steady 0.3 g, and holds at least
            // 0.12 of it (a belt loader on part throttle sheds speed in the turn): a tug's 1.1 m track
            // and 25 degrees of lock at its 30 km/h ask 2 g of it, which would roll a real one too.)
            // (A bubble car on a narrow back axle, the Pip 200's 0.52 m: a steady half-g turn at 50 km/h, as a quad's,
            // since its own rollover limit is about 0.6 g: tighter, a real one tips onto its door.)
            const bool narrowBack = s.rearTrack < 0.7f && !d.powersport;
            const float cornerKmh = airside ? 0.9f * s.governedSpeed * 3.6f : d.powersport ? 40.0f : narrowBack ? 50.0f : 60.0f;
            for (int i = 0; i < 60 * 60 && r.kmh() < cornerKmh; ++i)
                r.step(in);
            in.throttle = 0.35f;
            in.steer = 0.7f;
            if (airside) {
                const float v = cornerKmh / 3.6f;
                in.steer = glm::degrees(std::atan(s.wheelbase / (v * v / (0.3f * 9.81f)))) / std::max(s.maxSteerDegrees, 5.0f);
            }
            if (d.powersport || narrowBack) {
                // A steady half-g turn, as a rider takes a bend (a quad's own limit is ~0.8 g, where it starts to roll
                // without the rider hanging off the inside): the lock for a radius of v^2 / 0.5 g.
                const float v = cornerKmh / 3.6f;
                in.steer = glm::degrees(std::atan(s.wheelbase / (v * v / (0.5f * 9.81f)))) / std::max(s.maxSteerDegrees, 5.0f);
            }
            int minWheels = 4;
            for (int i = 0; i < 60 * 4; ++i) {
                r.step(in);
                if (i > 60) {
                    const glm::vec3 v = r.car->state().velocity;
                    const glm::vec3 fwd = r.car->state().rotation * glm::vec3(0, 0, 1);
                    (void)fwd;
                    minWheels = std::min(minWheels, r.car->state().wheelsOnGround);
                }
            }
            // Lateral acceleration from the turning circle: v² / r, measured over the last second.
            const glm::vec3 v0 = r.car->state().velocity;
            const glm::vec3 p0 = r.car->state().position;
            for (int i = 0; i < 60; ++i)
                r.step(in);
            const glm::vec3 v1 = r.car->state().velocity;
            const float turned = std::acos(std::clamp(glm::dot(glm::normalize(v0), glm::normalize(v1)), -1.0f, 1.0f));
            const float speed = glm::length(v1);
            cornerG = speed * turned / 9.81f; // a = v * dθ/dt, over 1 s
            (void)p0;
            if (std::getenv("REDLINE_TRACE")) {
                const glm::vec3 up = r.car->state().rotation * glm::vec3(0, 1, 0);
                std::printf("    corner %s: %.2f g body roll %.2f deg susp %.3f %.3f %.3f %.3f\n", name.c_str(), double(cornerG),
                            double(glm::degrees(std::acos(std::clamp(up.y, -1.0f, 1.0f)))), double(r.car->wheels()[0].suspension),
                            double(r.car->wheels()[1].suspension), double(r.car->wheels()[2].suspension), double(r.car->wheels()[3].suspension));
            }
            if (!laden) // (a laden truck's load is high: it lifts its inside wheels in this turn, as a real one would)
                check(minWheels >= 3, name + ": corners without lifting off", minWheels);
            // A road tyre tops out around 1.3 g; downforce presses it harder with speed, so a winged car may
            // corner harder by its aero load's share of its weight at this speed.
            const float aero = s.mass > 0.0f ? 0.5f * 1.225f * s.downforceArea * speed * speed / (s.mass * 9.81f) : 0.0f;
            // (At a walking pace even full lock can't make 0.12 g: then half of what its lock and wheelbase could give.)
            const float lockG = speed * speed * std::sin(glm::radians(s.maxSteerDegrees)) / std::max(s.wheelbase, 1.0f) / 9.81f;
            // (A tracked vehicle on part lock turns a wide circle: its skid steering asks for a turn rate, not a
            // wheel angle, and eases off it with speed. The 20 m fortress at its 12 km/h pulls a hundredth of a g.)
            check(cornerG > (airside ? std::min(0.12f, 0.5f * lockG) : s.skidSteer ? (governedKmh > 0.0f && governedKmh < 30.0f ? 0.005f : 0.06f) : truck || vintage || lightTruck ? 0.25f : 0.35f) && cornerG < 1.3f * (1.0f + aero),
                  name + (airside ? ": turns at its airside speed (g)" : ": cornering grip (g)"), cornerG);
        }
        // Handbrake turn at 60 km/h: the back steps out.
        float drift = 0.0f;
        {
            Run r(s);
            r.park(30);
            DriverInput in;
            in.throttle = 1.0f;
            // (A quad: from 40 km/h on 60% lock, as one is slid round on a car park. A trike with one front wheel
            // trips over its narrow front at that: a sliding locked axle pushes ~0.9 g at the rear tyres, past the
            // ~0.6 g its stability triangle holds. Real ones are slid at a walking pace or not at all: 20 km/h.)
            const bool deltaTrike = models[mi].singleFront;
            // (An airside machine: from 15 km/h, the most a ramp driver swings one round a stand.)
            for (int i = 0; i < 60 * 60 && r.kmh() < (deltaTrike || airside ? (airside ? 15.0f : 20.0f) : d.powersport ? 40.0f : 60.0f); ++i)
                r.step(in);
            const glm::quat start = r.car->state().rotation;
            in = {};
            in.steer = d.powersport ? 0.6f : 1.0f;
            in.handbrake = true;
            for (int i = 0; i < 70; ++i)
                r.step(in);
            const glm::vec3 a = start * glm::vec3(0, 0, 1), b = r.car->state().rotation * glm::vec3(0, 0, 1);
            drift = glm::degrees(std::acos(std::clamp(glm::dot(a, b), -1.0f, 1.0f)));
            if (!truck && !(vintage && d.oneOff) && !deltaTrike && !airside && !landSpeed)
                check(drift > 45.0f, name + ": handbrake turn swings the car round", drift);
            if (!laden)
                check(r.car->state().wheelsOnGround >= 3, name + ": stays on its wheels in a handbrake turn",
                      r.car->state().wheelsOnGround);
        }
        // A tracked vehicle turns on the spot: full lock from a standstill, one track forward and one back, swings it
        // round (a real tank pivots through 360 degrees in 10-20 s).
        if (s.skidSteer) {
            Run r(s);
            r.park(60);
            DriverInput in;
            in.steer = 1.0f;
            in.throttle = 1.0f;
            const glm::quat start = r.car->state().rotation;
            for (int i = 0; i < 4 * 60; ++i)
                r.step(in);
            const glm::vec3 a = start * glm::vec3(0, 0, 1), b = r.car->state().rotation * glm::vec3(0, 0, 1);
            const float pivot = glm::degrees(std::acos(std::clamp(glm::dot(a, b), -1.0f, 1.0f)));
            // (at half its pivot rate or more, once the turn's under way: a fortress's is a quarter of a tank's)
            check(pivot > 0.5f * 4.0f * s.pivotDegreesPerSecond, name + ": pivots on the spot on full lock (deg in 4 s)", pivot);
            // (A clutch-and-brake carrier pivots on its held track, so its middle swings round at a walking pace.)
            check(r.kmh() < 10.0f, name + ": a pivot turn stays about on the spot (km/h)", r.kmh());
        }
        // Keyboard driving: the keys are all-or-nothing, so a player corners with full throttle and
        // full lock. Peak sideslip (degrees between where the car points and where it goes). Stability
        // control has to keep these small; REDLINE_SLIDE=1 prints the whole table.
        float slideGrowth = 0.0f; // how much the slide grew in its last half second
        auto slideAt = [&](float grip, float kmh, float throttle, float seconds, int pattern) {
                float betaSecondLast = 0.0f;
                Run r(s);
                r.park(30);
                WheelSurface surf;
                surf.grip = grip;
                surf.snow = grip < 0.5f ? 1.0f : 0.0f; // (packed snow is snow, for a snowmobile's skis and track)
                for (int w = 0; w < 4; ++w)
                    r.car->setWheelSurface(w, surf);
                DriverInput in;
                in.throttle = 1.0f;
                for (int i = 0; i < 60 * 60 && r.kmh() < kmh; ++i)
                    r.step(in);
                in.throttle = throttle;
                in.steer = 1.0f;
                float beta = 0.0f;
                for (int i = 0; i < int(seconds * 60.0f); ++i) {
                    if (pattern == 1) // lane change: left, right, straight
                        in.steer = i < 48 ? 1.0f : i < 96 ? -1.0f : 0.0f;
                    if (pattern == 2) { // brake hard into a bend
                        in.throttle = 0.0f;
                        in.brake = 1.0f;
                        if (r.kmh() < 5.0f)
                            break;
                    }
                    // (Steered by its back wheels, a combine or a forklift crabs: its middle runs at an angle to its nose
                    // in any turn. Its front axle, which doesn't steer, is the one that should go where it points.)
                    const glm::vec3 frontAt = glm::vec3(0, 0, s.axleCenter + 0.5f * s.wheelbase);
                    const glm::vec3 axleWas = r.car->state().position + r.car->state().rotation * frontAt;
                    r.step(in);
                    const glm::vec3 axleNow = r.car->state().position + r.car->state().rotation * frontAt;
                    const glm::vec3 v = s.rearSteer ? (axleNow - axleWas) / kStep : r.car->state().velocity,
                                    f = r.car->state().rotation * glm::vec3(0, 0, 1);
                    const glm::vec2 fv{v.x, v.z}, ff{f.x, f.z};
                    if (glm::length(fv) > 8.5f) // (slower, a tight turn's angle is geometry, not a slide)
                        beta = std::max(beta, glm::degrees(std::acos(std::clamp(glm::dot(glm::normalize(fv), glm::normalize(ff)), -1.0f, 1.0f))));
                    if (i == int(seconds * 60.0f) - 31)
                        betaSecondLast = beta;
                }
                slideGrowth = beta - betaSecondLast;
                return beta;
            };
        {
            const float snowFloored = slideAt(0.3f, 40.0f, 1.0f, 3.0f, 0), snowGrowth = slideGrowth, wetLane = slideAt(0.72f, 110.0f, 0.3f, 4.0f, 1),
                        snowLane = slideAt(0.3f, 70.0f, 0.3f, 4.0f, 1);
            // (Steered by its back wheels at full lock, a combine ploughs on snow: both axles slide wide, its front at a
            // steady angle to its nose that stops growing. A spin keeps growing.)
            if (s.rearSteer)
                check(snowFloored < 25.0f && snowGrowth < 1.5f, name + ": floored round a bend on packed snow, ploughs but doesn't spin (deg)", snowFloored);
            else
                check(snowFloored < 15.0f, name + ": floored round a bend on packed snow, no spin (deg)", snowFloored);
            check(wetLane < 12.0f, name + ": lane change at 110 on a wet road stays in line (deg)", wetLane);
            check(snowLane < 14.0f, name + ": lane change at 70 on packed snow stays in line (deg)", snowLane);
            // A quad, the trike and the side-by-side tip long before dry tyres let go: a keyboard flick at highway
            // speed (or its top speed, if it can't reach it) must neither roll them nor swap their ends.
            if (s.snowRunner) {
                // A snowmobile: on packed snow it's quick and steers on its skis; on bare road it's held to a crawl and
                // its skis skate. Flat out on each, then the same lock at 30 km/h on each.
                float snowStop = 0.0f, fromTop = 0.0f;
                auto ride = [&](float grip, float snow, float& top, float& g) {
                    Run r(model.physics);
                    r.park(30);
                    WheelSurface surf;
                    surf.grip = grip;
                    surf.snow = snow;
                    for (int w = 0; w < 4; ++w)
                        r.car->setWheelSurface(w, surf);
                    DriverInput in;
                    in.throttle = 1.0f;
                    for (int i = 0; i < 60 * 25; ++i)
                        r.step(in);
                    top = r.kmh();
                    in = {};
                    in.brake = 1.0f;
                    const glm::vec3 from = r.car->state().position;
                    for (int i = 0; i < 60 * 10 && r.kmh() > 30.0f; ++i)
                        r.step(in);
                    if (snow > 0.5f) {
                        snowStop = glm::length(r.car->state().position - from);
                        fromTop = top;
                    }
                    in = {};
                    in.throttle = 0.3f;
                    for (int i = 0; i < 60 * 3 && r.kmh() > 30.0f; ++i)
                        r.step(in);
                    in.throttle = 0.25f;
                    in.steer = 0.8f;
                    for (int i = 0; i < 60 * 2; ++i)
                        r.step(in);
                    const glm::vec3 v0 = r.car->state().velocity;
                    for (int i = 0; i < 60; ++i)
                        r.step(in);
                    const glm::vec3 v1 = r.car->state().velocity;
                    g = glm::length(v1) * std::acos(std::clamp(glm::dot(glm::normalize(v0), glm::normalize(v1)), -1.0f, 1.0f)) / 9.81f;
                };
                float snowTop = 0.0f, snowG = 0.0f, bareTop = 0.0f, bareG = 0.0f;
                ride(0.3f, 1.0f, snowTop, snowG);
                ride(1.0f, 0.0f, bareTop, bareG);
                std::printf("    %s: snow top %.0f km/h, turn %.2f g; bare road top %.0f km/h, turn %.2f g\n", name.c_str(),
                            double(snowTop), double(snowG), double(bareTop), double(bareG));
                check(snowTop > 90.0f, name + ": on packed snow it gets going (km/h in 25 s)", snowTop);
                check(bareTop < 40.0f && bareTop < 0.4f * snowTop, name + ": on bare road it's held to a crawl (km/h)", bareTop);
                check(bareG < 0.75f * snowG, name + ": on bare road its skis skate: it turns less on the same lock (g)", bareG);
                // (Braked from its top on packed snow down to 30 km/h: its track's paddles bite, at least 0.3 g.)
                const float vTop = fromTop / 3.6f, v30 = 30.0f / 3.6f;
                check(snowStop < (vTop * vTop - v30 * v30) / (2.0f * 0.3f * 9.81f), name + ": brakes on packed snow (m from its top to 30)", snowStop);
            }
            if (d.powersport) {
                const float dryLane = slideAt(1.0f, 110.0f, 0.3f, 4.0f, 1);
                check(dryLane < 12.0f, name + ": lane change at 110 on a dry road stays in line, on its wheels (deg)", dryLane);
            }
        }
        if (std::getenv("REDLINE_SLIDE")) {
            auto slide = [&](float grip, float kmh, float throttle, float seconds, int pattern = 0) { return slideAt(grip, kmh, throttle, seconds, pattern); };
            std::printf("    slide %-26s dry: 50 floored %4.0f  90 lift %4.0f | snow: 40 floored %4.0f  60 lift %4.0f\n", name.c_str(),
                        double(slide(1.0f, 50.0f, 1.0f, 3.0f)), double(slide(1.0f, 90.0f, 0.0f, 2.0f)),
                        double(slide(0.3f, 40.0f, 1.0f, 3.0f)), double(slide(0.3f, 60.0f, 0.0f, 2.0f)));
            std::printf("    slide2 %-26s dry: lane change 110 %4.0f brake+turn 80 %4.0f | wet: lane change 110 %4.0f | snow: lane change 70 %4.0f brake+turn 50 %4.0f\n", name.c_str(),
                        double(slide(1.0f, 110.0f, 0.3f, 4.0f, 1)), double(slide(1.0f, 80.0f, 0.0f, 3.0f, 2)), double(slide(0.72f, 110.0f, 0.3f, 4.0f, 1)),
                        double(slide(0.3f, 70.0f, 0.3f, 4.0f, 1)), double(slide(0.3f, 50.0f, 0.0f, 3.0f, 2)));
        }
        std::printf("%-26s %8.1f %8.0f %8.1f %9.2f %8.0f %8.1f\n", name.c_str(), double(zeroTo100), double(top),
                    double(stopping), double(cornerG), double(drift), double(ride * 100.0f));
    }

    // Crash into a wall at 60 km/h: the hit is reported, hard enough for dents and a crash sound.
    {
        const sandbox::CarModelData model = sandbox::buildCarModel(sandbox::carCatalogue()[0]);
        Run r(model.physics, {300, 0.05f, 0}, 1.5707963f);
        r.park(30);
        r.track->world.takeImpacts();
        DriverInput in;
        in.throttle = 1.0f;
        float before = 0.0f, worst = 0.0f;
        int hits = 0;
        for (int i = 0; i < 60 * 15 && r.car->state().position.x < 398.0f; ++i) {
            before = r.kmh();
            r.step(in);
            for (const Impact& hit : r.track->world.takeImpacts()) {
                ++hits;
                worst = std::max(worst, hit.speed);
            }
            if (hits > 0 && i > 0)
                break;
        }
        std::printf("Crash: hit the wall at %.0f km/h, %d impact(s), closing speed %.1f m/s\n", double(before), hits,
                    double(worst));
        check(hits > 0 && worst > 8.0f, "crash into a wall is reported", worst);
    }


    // --- Tyres (V1): a bullet lets the air out, a flat run fast shreds, the car ends up on its rim ---
    std::printf("\nTyres and rollovers\n");
    const sandbox::CarModelData sedan = sandbox::buildCarModel(sandbox::carCatalogue()[0]);
    auto rollOf = [](const Vehicle& v) {
        const glm::vec3 up = v.state().rotation * glm::vec3(0, 1, 0);
        return glm::degrees(std::acos(std::clamp(up.y, -1.0f, 1.0f)));
    };
    auto cruise = [](Run& r, float kmh) {
        DriverInput in;
        in.throttle = 1.0f;
        for (int i = 0; i < 60 * 60 && r.kmh() < kmh; ++i)
            r.step(in);
    };
    // Holds a speed with the throttle, steering straight.
    auto hold = [](Run& r, float kmh, float steer = 0.0f) {
        DriverInput in;
        in.steer = steer;
        in.throttle = r.kmh() < kmh ? 1.0f : 0.15f;
        r.step(in);
    };
    {
        Run r(sedan.physics);
        r.park(30);
        cruise(r, 50.0f);
        const glm::vec3 fwd0 = r.car->state().rotation * glm::vec3(0, 0, 1);
        r.car->shootTyre(0); // front left, at 50 km/h: a hole, not a burst
        const bool leaking = r.car->tyre(0).condition == TyreCondition::Leaking;
        float flatAt = -1.0f;
        for (int i = 0; i < 60 * 3; ++i) {
            hold(r, 50.0f);
            if (flatAt < 0.0f && r.car->tyre(0).condition == TyreCondition::Flat)
                flatAt = float(i) / 60.0f;
        }
        const glm::vec3 fwd1 = r.car->state().rotation * glm::vec3(0, 0, 1);
        const glm::vec3 fwd0r = glm::vec3(fwd0.z, 0.0f, -fwd0.x); // fwd0 turned 90 degrees toward the car's left
        const float pull = glm::degrees(std::asin(std::clamp(glm::dot(fwd1, fwd0r), -1.0f, 1.0f)));
        check(leaking, "a bullet at 50 km/h holes the tyre (it leaks, no burst)", leaking ? 1 : 0);
        check(flatAt > 0.8f && flatAt < 3.0f, "the holed tyre is flat within a few seconds (s)", flatAt);
        check(r.car->wheels()[0].radius < sedan.physics.wheelRadius - 0.04f, "the flat corner sits lower (wheel radius m)",
              r.car->wheels()[0].radius);
        check(pull > 1.0f, "steering straight, the car pulls toward the flat front-left (degrees off course)", pull);

        // Keep it at motorway speed on the flat: it heats, shreds, then it's on the rim.
        int sheds = 0, rimDown = 0;
        float rimAt = -1.0f;
        bool sparked = false;
        r.car->takeTyreEvents();
        for (int i = 0; i < 60 * 40 && rimAt < 0.0f; ++i) {
            hold(r, 100.0f);
            for (const TyreEvent& e : r.car->takeTyreEvents()) {
                sheds += e.kind == TyreEventKind::Shed ? 1 : 0;
                rimDown += e.kind == TyreEventKind::RimDown ? 1 : 0;
            }
            if (r.car->tyre(0).condition == TyreCondition::Rim)
                rimAt = float(i) / 60.0f;
        }
        for (int i = 0; i < 30; ++i) {
            hold(r, 100.0f);
            sparked = sparked || r.car->tyre(0).sparking;
        }
        check(rimAt > 3.0f && rimAt < 30.0f, "driven fast on the flat it shreds down to the rim (s)", rimAt);
        check(sheds >= 3 && rimDown == 1, "strips of tread fly off as it shreds", sheds);
        check(sparked, "the bare rim throws sparks", sparked ? 1 : 0);
        check(r.car->wheels()[0].radius < sedan.physics.rimRadius + 0.01f, "on the rim the corner sits on the metal (m)",
              r.car->wheels()[0].radius);
    }
    {
        // Fast, a bullet bursts the tyre: a bang and a tug toward that corner.
        Run r(sedan.physics);
        r.park(30);
        cruise(r, 110.0f);
        r.car->takeTyreEvents();
        const float yaw0 = glm::eulerAngles(r.car->state().rotation).y;
        r.car->shootTyre(3); // rear right
        bool burst = false;
        for (const TyreEvent& e : r.car->takeTyreEvents())
            burst = burst || e.kind == TyreEventKind::Burst;
        float worstYaw = 0.0f;
        for (int i = 0; i < 60; ++i) {
            hold(r, 110.0f);
            worstYaw = std::max(worstYaw, std::abs(glm::degrees(glm::eulerAngles(r.car->state().rotation).y - yaw0)));
        }
        check(burst && r.car->tyre(3).condition == TyreCondition::Flat, "a bullet at 110 km/h bursts the tyre at once", burst ? 1 : 0);
        check(worstYaw > 0.5f && rollOf(*r.car) < 30.0f, "the burst kicks the car off line but it stays on its wheels (yaw degrees)",
              worstYaw);
    }
    {
        // Spike quills: flat, without a bang. Bulletproof run-flats shrug off bullets.
        Run r(sedan.physics);
        r.park(10);
        r.car->deflate(1);
        bool bang = false;
        for (const TyreEvent& e : r.car->takeTyreEvents())
            bang = bang || e.kind == TyreEventKind::Burst;
        check(r.car->flat(1) && !bang, "spike strips let a tyre down without a bang", r.car->flat(1) ? 1 : 0);
        r.car->setBulletproofTyres(true);
        r.car->shootTyre(0);
        check(!r.car->flat(0) && r.car->tyre(0).condition == TyreCondition::Inflated, "bulletproof tyres ignore bullets", 1);
    }
    // Tripped rollovers: sliding sideways into a kerb. Slow, it bumps; fast, over it goes.
    auto slideIntoKerb = [&](float kmh) {
        Run r(sedan.physics, {-195.5f, 0.05f, 0.0f}, 0.0f); // facing +Z, its left side toward the kerb at x = -199
        r.park(40);
        r.track->world.bodies().SetLinearVelocity(r.car->body(), JPH::Vec3(-kmh / 3.6f, 0.0f, 0.0f));
        float worst = 0.0f;
        int trips = 0;
        for (int i = 0; i < 60 * 4; ++i) {
            r.step(DriverInput{});
            worst = std::max(worst, rollOf(*r.car));
            for (const TyreEvent& e : r.car->takeTyreEvents())
                trips += e.kind == TyreEventKind::KerbTrip ? 1 : 0;
        }
        return std::make_pair(worst, trips);
    };
    {
        const auto slow = slideIntoKerb(12.0f);
        const auto fast = slideIntoKerb(55.0f);
        check(slow.first < 35.0f, "sliding sideways into a kerb at 12 km/h it stays upright (worst roll, degrees)", slow.first);
        check(fast.second > 0 && fast.first > 90.0f, "sliding sideways into a kerb at 55 km/h trips it into a roll (worst roll, degrees)",
              fast.first);
    }
    // Head on into a kerb at speed (vvslov's playtest, 12-24: a Valdoro Kestrel Terra at 180 km/h met
    // the 18 cm kerb where a street ends and flew 8 m up into Sentinel Tower). The floor's edge and
    // the tyres on the kerb's corner made a ski jump of it. Now it's a hard jolt: the car mounts the
    // kerb on its springs and loses some speed, and fast enough the tyre pinches or bursts.
    {
        struct Kerbed {
            PhysicsWorld world;
            Kerbed(float height)
            {
                JPH::RefConst<JPH::Shape> floor = new JPH::BoxShape(JPH::Vec3(400, 1, 400));
                world.addStatic(floor.GetPtr(), {0, -1, 0});
                JPH::RefConst<JPH::Shape> kerb = new JPH::BoxShape(JPH::Vec3(40, height * 0.5f, 60)); // a sidewalk, its face at z = 100
                world.addStatic(kerb.GetPtr(), {0, height * 0.5f, 160});
            }
        };
        struct Hit {
            float hop = 0.0f, rise = 0.0f, tilt = 0.0f, after = 0.0f;
            bool struck = false;
        };
        auto intoKerb = [&](const VehicleSettings& s, float kmh, float height, float angleDeg) {
            Kerbed k(height);
            const float yaw = glm::radians(angleDeg);
            const glm::vec3 fwd(std::sin(yaw), 0.0f, std::cos(yaw));
            Vehicle car(k.world, s, glm::vec3(0.0f, 0.05f, 100.0f) - fwd * 40.0f, glm::angleAxis(yaw, glm::vec3(0, 1, 0)));
            for (int i = 0; i < 40; ++i) {
                car.park();
                k.world.step(kStep);
                car.afterPhysics();
            }
            k.world.bodies().SetLinearVelocity(car.body(), toJolt(fwd * (kmh / 3.6f)));
            car.rollWheelsAt(kmh / 3.6f);
            car.gearFor(kmh / 3.6f);
            Hit h;
            for (int i = 0; i < 60 * 3; ++i) {
                car.drive(DriverInput{}, kStep);
                k.world.step(kStep);
                car.afterPhysics();
                const VehicleState& st = car.state();
                for (const TyreEvent& e : car.takeTyreEvents())
                    h.struck = h.struck || e.kind == TyreEventKind::KerbTrip;
                if (st.position.z > 100.0f) {
                    h.hop = std::max(h.hop, st.position.y - height);
                    h.rise = std::max(h.rise, st.velocity.y);
                    h.tilt = std::max(h.tilt, rollOf(car));
                }
            }
            h.after = glm::length(car.state().velocity) * 3.6f;
            return h;
        };
        const char* const cars[] = {"Hoshida Serene", "Albrecht 920 Kestrel", "Varenna Fulmine", "Garland G-1500", "Garland Haulmate Ambulance",
                                    "Valdoro Kestrel Terra"};
        float worstHop = 0.0f, worstRise = 0.0f, worstTilt = 0.0f, slowest = 1e9f;
        int struck = 0, tried = 0;
        for (const char* name : cars) {
            const int mi = sandbox::findCarModel(name);
            if (mi < 0)
                continue;
            const sandbox::CarModelData m = sandbox::buildCarModel(sandbox::carCatalogue()[size_t(mi)]);
            for (float angle : {0.0f, 30.0f}) {
                const Hit h = intoKerb(m.physics, 180.0f, 0.18f, angle);
                std::printf("    %s at 180 km/h, %.0f degrees off square: hop %.2f m, up %.1f m/s, tilt %.0f, %.0f km/h after\n", name,
                            double(angle), double(h.hop), double(h.rise), double(h.tilt), double(h.after));
                worstHop = std::max(worstHop, h.hop);
                worstRise = std::max(worstRise, h.rise);
                worstTilt = std::max(worstTilt, h.tilt);
                slowest = std::min(slowest, h.after);
                struck += h.struck ? 1 : 0;
                ++tried;
            }
        }
        check(tried >= 10, "kerb strike: cars tried (an everyday car, low sports cars, a pickup, a van, a new-line car)", tried);
        check(worstHop < 0.5f, "an 18 cm kerb hit head on at 180 km/h is a jolt or a small hop, not a launch (worst hop over it, m)", worstHop);
        check(worstRise < 3.0f, "... the kerb throws no car up faster than 3 m/s (worst, m/s)", worstRise);
        check(worstTilt < 30.0f, "... every car stays on its wheels (worst tilt, degrees)", worstTilt);
        check(slowest > 90.0f && slowest < 175.0f, "... and loses speed to the hit without stopping dead (slowest after, km/h)", slowest);
        check(struck == tried, "... and every tyre that hit the corner felt it (kerb strikes)", struck);
        const int serene = sandbox::findCarModel("Hoshida Serene");
        if (serene >= 0) {
            const sandbox::CarModelData m = sandbox::buildCarModel(sandbox::carCatalogue()[size_t(serene)]);
            const Hit slow = intoKerb(m.physics, 15.0f, 0.18f, 0.0f);
            check(slow.hop < 0.1f && slow.tilt < 12.0f, "mounting the same kerb at 15 km/h is just a bump up onto it (hop, m)", slow.hop);
        }
    }
    // Losing the driver or the engine at speed: thrown out through the windscreen (or jumping), the car
    // rolls on with nobody at the wheel; stalled or switched off, it coasts in gear with no power. Either
    // way it slows down the way a real one does and keeps going straight. (A car left with nobody at the
    // wheel used to pull its handbrake at once: at 170 km/h the back wheels locked and it spun round.)
    {
        auto loseIt = [&](const VehicleSettings& s, bool driverGone, float& turned, float& after) {
            Track t;
            Vehicle car(t.world, s, {100.0f, 0.05f, -600.0f}, glm::quat(1, 0, 0, 0));
            for (int i = 0; i < 40; ++i) {
                car.park();
                t.world.step(kStep);
                car.afterPhysics();
            }
            t.world.bodies().SetLinearVelocity(car.body(), toJolt(glm::vec3(0.0f, 0.0f, 170.0f / 3.6f)));
            car.rollWheelsAt(170.0f / 3.6f);
            car.gearFor(170.0f / 3.6f);
            DriverInput gas;
            gas.throttle = 0.4f;
            for (int i = 0; i < 60; ++i) {
                car.drive(gas, kStep);
                t.world.step(kStep);
                car.afterPhysics();
            }
            turned = 0.0f;
            for (int i = 0; i < 60 * 4; ++i) {
                if (driverGone)
                    car.park();
                else
                    car.drive(DriverInput{}, kStep); // the game drives a dead engine with no throttle
                t.world.step(kStep);
                car.afterPhysics();
                const glm::vec3 fwd = car.state().rotation * glm::vec3(0, 0, 1);
                turned = std::max(turned, std::abs(glm::degrees(std::atan2(fwd.x, fwd.z))));
            }
            after = glm::length(car.state().velocity) * 3.6f;
        };
        const char* const cars[] = {"Hoshida Serene", "Albrecht 920 Kestrel", "Varenna Fulmine", "Garland G-1500", "Valdoro Kestrel Terra"};
        float worstTurn = 0.0f, slowest = 1e9f, fastest = 0.0f;
        int tried = 0;
        for (const char* name : cars) {
            const int mi = sandbox::findCarModel(name);
            if (mi < 0)
                continue;
            const sandbox::CarModelData m = sandbox::buildCarModel(sandbox::carCatalogue()[size_t(mi)]);
            for (bool gone : {true, false}) {
                float turned = 0.0f, after = 0.0f;
                loseIt(m.physics, gone, turned, after);
                std::printf("    %s at 170 km/h, %s: turned %.1f degrees, %.0f km/h 4 s later\n", name,
                            gone ? "nobody at the wheel" : "engine dead", double(turned), double(after));
                worstTurn = std::max(worstTurn, turned);
                slowest = std::min(slowest, after);
                fastest = std::max(fastest, after);
                ++tried;
            }
        }
        check(tried >= 8, "losing the driver or the engine at 170 km/h: cars tried", tried);
        check(worstTurn < 3.0f, "... the car keeps going straight, no spin (worst heading change, degrees)", worstTurn);
        check(fastest < 168.0f, "... it slows down with no power (fastest 4 s later, km/h)", fastest);
        check(slowest > 100.0f, "... the way a rolling car does, with no wheels locked (slowest 4 s later, km/h)", slowest);
    }
    {
        // Untripped: a hard turn on flat road at speed slides; it doesn't roll.
        Run r(sedan.physics);
        r.park(30);
        cruise(r, 100.0f);
        float worst = 0.0f;
        for (int i = 0; i < 60 * 3; ++i) {
            hold(r, 100.0f, -1.0f);
            worst = std::max(worst, rollOf(*r.car));
        }
        check(worst < 20.0f, "a car flung into a hard turn on flat road slides rather than rolls (worst roll, degrees)", worst);
        // The same turn on a bare front rim: the rim's edge digs in and leans the car over far more.
        Run rim(sedan.physics);
        rim.park(30);
        cruise(rim, 100.0f);
        rim.car->puncture(1); // front right: the outside wheel of a left turn
        for (int i = 0; i < 60 * 40 && rim.car->tyre(1).condition != TyreCondition::Rim; ++i)
            hold(rim, 100.0f);
        float rimWorst = 0.0f;
        int digging = 0;
        cruise(rim, 90.0f);
        for (int i = 0; i < 60 * 3; ++i) {
            hold(rim, 100.0f, -1.0f);
            rimWorst = std::max(rimWorst, rollOf(*rim.car));
            digging += rim.car->tyre(1).digging ? 1 : 0;
        }
        std::printf("  hard turn at 100 km/h: worst roll %.1f deg on good tyres, %.1f deg on a bare rim (%d steps digging)\n",
                    double(worst), double(rimWorst), digging);
        check(digging > 0 && rimWorst > worst + 3.0f, "on a bare rim the hard turn digs the rim in and leans the car over further",
              rimWorst);
    }

    // The handling file: writing the built-in values and reading them back changes nothing.
    {
        std::vector<sandbox::CarModelData> copy = builtIn;
        std::string report;
        const bool read = sandbox::applyHandling(sandbox::writeHandling(builtIn), copy, &report);
        int differences = 0;
        for (size_t i = 0; i < copy.size(); ++i) {
            const VehicleSettings &a = copy[i].physics, &b = builtIn[i].physics;
            differences += std::abs(a.engineTorque - b.engineTorque) > 1e-3f || std::abs(a.mass - b.mass) > 1e-2f ||
                           a.gearRatios != b.gearRatios || std::abs(a.finalDrive - b.finalDrive) > 1e-4f ||
                           std::abs(a.frontSpringHz - b.frontSpringHz) > 1e-4f || a.drive != b.drive ||
                           a.lateralGrip != b.lateralGrip || a.longitudinalGrip != b.longitudinalGrip ||
                           copy[i].tyre != builtIn[i].tyre;
        }
        check(read && report.empty() && differences == 0, "handling file round trip keeps every car the same", differences);
        // Mistakes are reported, not fatal; good lines still apply.
        std::vector<sandbox::CarModelData> bad = builtIn;
        const std::string first = "[car " + sandbox::carCatalogue()[0].make + " " + sandbox::carCatalogue()[0].model + "]";
        sandbox::applyHandling(first + "\nengine_torque = 999\nwheels = 6\nmass = heavy\ntyre = slicks\n[car Nope]\n", bad, &report);
        int lines = 0;
        for (char c : report)
            lines += c == '\n';
        check(lines == 4 && bad[0].physics.engineTorque == 999.0f, "handling file mistakes are reported (4) and good lines kept",
              lines);
    }

    // Retuning a live car: with a third of the torque it pulls far less (full torque spins the front tyres).
    {
        auto pull = [&](float torqueScale) {
            sandbox::CarModelData m = builtIn[0];
            Run r(m.physics);
            r.park(60);
            VehicleSettings s = m.physics;
            s.engineTorque *= torqueScale;
            r.car->retune(s);
            DriverInput in;
            in.throttle = 1.0f;
            for (int i = 0; i < 120; ++i)
                r.step(in);
            return r.kmh();
        };
        const float normal = pull(1.0f), weaker = pull(0.33f);
        std::printf("Retune: %.1f km/h after 2 s as built, %.1f km/h with a third of the torque\n", double(normal), double(weaker));
        check(normal > weaker * 1.25f, "retune: less engine torque on a live car accelerates more slowly", normal - weaker);
    }


    // --- Semis (V2): a tractor and its trailer on the fifth wheel ---
    std::printf("\nThe airport's tug and power cart\n");
    {
        // The baggage tug pulls the power cart by its drawbar; the cart's front axle turns on its turntable after the
        // drawbar, so on full lock it follows the tug round without dragging its tyres sideways.
        int tug = -1, cart = -1;
        for (size_t mi = 0; mi < models.size(); ++mi) {
            if (sandbox::carCatalogue()[mi].slug == "kessel-towline-25")
                tug = int(mi);
            if (sandbox::carCatalogue()[mi].slug == "kessel-groundswell-90")
                cart = int(mi);
        }
        if (tug >= 0 && cart >= 0 && models[size_t(cart)].modelled && models[size_t(tug)].modelled) {
            const sandbox::CarModelData& tm = models[size_t(tug)];
            const sandbox::CarModelData& cm = models[size_t(cart)];
            check(tm.drawbar && cm.drawbar && cm.physics.trailer && cm.physics.dolly && cm.seats.size() <= 2,
                  "the tug pulls at its pin, the cart rides on its drawbar with its own turning front axle", 1);
            Rig r(tm, cm, false);
            r.park(60);
            auto hold = [&](float kmh, float steer) {
                DriverInput in;
                in.steer = steer;
                in.throttle = r.kmh() < kmh ? 1.0f : (r.kmh() < kmh + 2.0f ? 0.2f : 0.0f);
                in.brake = r.kmh() > kmh + 4.0f ? 0.3f : 0.0f;
                r.step(in);
            };
            float gap = 0.0f;
            for (int i = 0; i < 60 * 10; ++i) {
                hold(12.0f, 0.0f);
                gap = std::max(gap, r.hitchGap());
            }
            const float straightArt = std::abs(glm::degrees(r.hitch->articulation()));
            check(r.kmh() > 9.0f, "the tug gets the cart rolling (km/h)", r.kmh());
            check(straightArt < 3.0f && std::abs(r.trailer->steerAngleSmoothed()) < 0.1f, "straight on, the cart runs in line (degrees)", straightArt);
            float art = 0.0f, steer = 0.0f, roll = 0.0f, lag = 0.0f;
            for (int i = 0; i < 60 * 14; ++i) {
                hold(8.0f, 1.0f);
                gap = std::max(gap, r.hitchGap());
                art = std::max(art, std::abs(glm::degrees(r.hitch->articulation())));
                steer = std::max(steer, std::abs(r.trailer->steerAngleSmoothed()));
                const glm::vec3 up = r.trailer->state().rotation * glm::vec3(0, 1, 0);
                roll = std::max(roll, glm::degrees(std::acos(std::clamp(up.y, -1.0f, 1.0f))));
                if (i > 60 * 6)
                    lag = std::max(lag, std::abs(glm::length(r.trailer->state().velocity) - glm::length(r.tractor->state().velocity)) * 3.6f);
                if (std::getenv("REDLINE_TRACE") && i % 30 == 0)
                    std::printf("    cart t=%d %.1f km/h art %.1f steer %.2f roll %.1f gap %.3f\n", i, double(r.kmh()),
                                double(glm::degrees(r.hitch->articulation())), double(r.trailer->steerAngleSmoothed()), double(roll), double(r.hitchGap()));
            }
            // (The cart is one body with its drawbar: the angle at the pin is the drawbar's and the turntable's together,
            // about 75 degrees behind a tug on full lock, its front wheels on their own 45.)
            check(art > 10.0f && art < 85.0f, "on full lock the cart swings in behind the tug (degrees at the pin)", art);
            check(steer > 0.2f, "its front axle turns after the drawbar (share of its lock)", steer);
            check(roll < 5.0f, "and it stays upright (degrees)", roll);
            check(gap < 0.08f, "the drawbar holds at the pin (worst gap, m; its eye rides 5 cm under the pin)", gap);
            check(r.kmh() > 5.0f && lag < 6.0f, "and it rolls round with the tug, not dragged (worst speed gap, km/h)", lag);
        } else {
            check(false, "the tug and the power cart are in the catalogue and modelled", 0);
        }
    }

    std::printf("\nSemis\n");
    {
        // As the game has them (their own tyres fitted, the handling file applied).
        const sandbox::CarModelData& tm = models[size_t(sandbox::carModelWithLivery(sandbox::Livery::SemiTractor))];
        const sandbox::CarModelData& van = models[size_t(sandbox::carModelWithLivery(sandbox::Livery::DryVan))];
        const sandbox::CarModelData& tank = models[size_t(sandbox::carModelWithLivery(sandbox::Livery::Tanker))];
        const sandbox::CarModelData& flat = models[size_t(sandbox::carModelWithLivery(sandbox::Livery::Flatbed))];
        auto rollOfV = [](const Vehicle& v) {
            const glm::vec3 up = v.state().rotation * glm::vec3(0, 1, 0);
            return glm::degrees(std::acos(std::clamp(up.y, -1.0f, 1.0f)));
        };
        auto holdRig = [](Rig& r, float kmh, float steer = 0.0f) {
            DriverInput in;
            in.steer = steer;
            in.throttle = r.kmh() < kmh ? 1.0f : (r.kmh() < kmh + 2.0f ? 0.2f : 0.0f);
            r.step(in);
        };
        // Up to speed in a straight line. Returns the fastest either half moved up or down (m/s).
        auto cruiseRig = [&](Rig& r, float kmh) {
            bool told = false;
            float hop = 0.0f;
            // The last half second, step by step: printed if the rig ever leans over on the run-up.
            std::array<std::string, 30> recent;
            for (int i = 0; i < 60 * 150 && r.kmh() < kmh; ++i) {
                holdRig(r, kmh + 3.0f);
                hop = std::max({hop, std::abs(r.tractor->state().velocity.y), std::abs(r.trailer->state().velocity.y)});
                {
                    char line[320];
                    const auto& tw = r.tractor->wheels();
                    const auto& rw = r.trailer->wheels();
                    std::snprintf(line, sizeof line,
                                  "      i=%d %.1f km/h g%d rpm %.0f y %.2f/%.2f vy %.2f/%.2f pitch %.1f susp %.2f %.2f %.2f %.2f / %.2f %.2f %.2f %.2f "
                                  "gap %.3f art %.1f pre %.3f",
                                  i, double(r.kmh()), r.tractor->state().gear, double(r.tractor->state().rpm),
                                  double(r.tractor->state().position.y), double(r.trailer->state().position.y),
                                  double(r.tractor->state().velocity.y), double(r.trailer->state().velocity.y),
                                  double(glm::degrees(std::asin(std::clamp((r.tractor->state().rotation * glm::vec3(0, 0, 1)).y, -1.0f, 1.0f)))),
                                  double(tw[0].suspension), double(tw[1].suspension), double(tw[2].suspension), double(tw[3].suspension),
                                  double(rw[0].suspension), double(rw[1].suspension), double(rw[2].suspension), double(rw[3].suspension),
                                  double(r.hitchGap()), double(glm::degrees(r.hitch->articulation())), double(r.tractor->airRidePreload()));
                    recent[size_t(i) % recent.size()] = line;
                    for (const Impact& h : r.track->world.takeImpacts()) {
                        std::snprintf(line, sizeof line, " | hit %s/%s %.1f m/s at %.1f %.1f %.1f",
                                      h.a == r.tractor->body() ? "tractor" : h.a == r.trailer->body() ? "trailer" : "other",
                                      h.b == r.tractor->body() ? "tractor" : h.b == r.trailer->body() ? "trailer" : "other",
                                      double(h.speed), double(h.point.x), double(h.point.y), double(h.point.z));
                        recent[size_t(i) % recent.size()] += line;
                    }
                }
                if (std::getenv("REDLINE_RUNUP") && i < std::atoi(std::getenv("REDLINE_RUNUP")))
                    std::printf("%s\n", recent[size_t(i) % recent.size()].c_str());
                if (!told && (rollOfV(*r.trailer) > 15.0f || rollOfV(*r.tractor) > 15.0f)) {
                    told = true; // (a rig must never lean over on a straight run-up: say how it happened)
                    for (size_t k = 1; k <= recent.size(); ++k)
                        if (!recent[(size_t(i) + k) % recent.size()].empty())
                            std::printf("%s\n", recent[(size_t(i) + k) % recent.size()].c_str());
                    std::printf("    !! leaning on the run-up at step %d: %.1f km/h gear %d, roll %.1f/%.1f, wheels %d+%d, "
                                "y %.2f/%.2f, vy %.2f/%.2f, articulation %.1f, gear down %d\n",
                                i, double(r.kmh()), r.tractor->state().gear, double(rollOfV(*r.tractor)), double(rollOfV(*r.trailer)),
                                r.tractor->state().wheelsOnGround, r.trailer->state().wheelsOnGround,
                                double(r.tractor->state().position.y), double(r.trailer->state().position.y),
                                double(r.tractor->state().velocity.y), double(r.trailer->state().velocity.y),
                                double(glm::degrees(r.hitch->articulation())), int(r.trailer->landingGearDown()));
                }
                if (std::getenv("REDLINE_TRACE") && i % 5 == 0)
                    std::printf("    cruise i=%d %.1f km/h gear %d art %.1f roll %.1f/%.1f wheels %d+%d y %.2f/%.2f susp %.2f %.2f %.2f %.2f / %.2f %.2f %.2f %.2f pre %.3f low %.2f/%.2f\n", i, double(r.kmh()), r.tractor->state().gear,
                                double(glm::degrees(r.hitch->articulation())), double(rollOfV(*r.tractor)), double(rollOfV(*r.trailer)),
                                r.tractor->state().wheelsOnGround, r.trailer->state().wheelsOnGround, double(r.tractor->state().position.y), double(r.trailer->state().position.y),
                                double(r.tractor->wheels()[0].suspension), double(r.tractor->wheels()[1].suspension), double(r.tractor->wheels()[2].suspension), double(r.tractor->wheels()[3].suspension),
                                double(r.trailer->wheels()[0].suspension), double(r.trailer->wheels()[1].suspension), double(r.trailer->wheels()[2].suspension), double(r.trailer->wheels()[3].suspension), double(r.tractor->airRidePreload()),
                                double(r.track->world.bodies().GetTransformedShape(r.tractor->body()).GetWorldSpaceBounds().mMin.GetY()),
                                double(r.track->world.bodies().GetTransformedShape(r.trailer->body()).GetWorldSpaceBounds().mMin.GetY()));
            }
            return hop;
        };
        // Coupled and parked: sits level on its wheels, the coupling holds.
        {
            Rig r(tm, van);
            r.park(240);
            const float noseY = (r.trailer->state().position + r.trailer->state().rotation * r.kingpinTrailer).y;
            check(r.trailer->state().wheelsOnGround == 4 && r.tractor->state().wheelsOnGround == 4,
                  "a coupled rig stands on all its wheels", r.trailer->state().wheelsOnGround + r.tractor->state().wheelsOnGround);
            check(std::abs(noseY - tm.coupling.y) < 0.12f, "the trailer's nose rides at fifth-wheel height (m off)", noseY - tm.coupling.y);
            check(r.hitchGap() < 0.03f, "the kingpin stays locked in the fifth wheel (gap m)", r.hitchGap());
            // Loaded to 80,000 lb: slow off the line, but it gets to highway speed.
            float to80 = -1.0f;
            float worstArt = 0.0f;
            DriverInput in;
            in.throttle = 1.0f;
            for (int i = 0; i < 60 * 120 && to80 < 0.0f; ++i) {
                r.step(in);
                if (std::getenv("REDLINE_TRACE") && i < 300 && i % 10 == 0)
                    std::printf("    rig t=%d %.1f km/h gear %d rpm %.0f wheels %d+%d art %.1f roll %.1f/%.1f y %.2f/%.2f gap %.3f\n", i, double(r.kmh()), r.tractor->state().gear,
                                double(r.tractor->state().rpm), r.tractor->state().wheelsOnGround, r.trailer->state().wheelsOnGround,
                                double(glm::degrees(r.hitch->articulation())), double(rollOfV(*r.tractor)), double(rollOfV(*r.trailer)),
                                double(r.tractor->state().position.y), double(r.trailer->state().position.y), double(r.hitchGap()));
                worstArt = std::max(worstArt, std::abs(glm::degrees(r.hitch->articulation())));
                if (r.kmh() >= 80.0f)
                    to80 = float(i) * kStep;
            }
            std::printf("Loaded rig: %.0f kg, 0-80 km/h %.1f s\n", double(tm.physics.mass + van.physics.mass), double(to80));
            check(to80 > 25.0f && to80 < 110.0f, "a loaded rig takes its time to reach 80 km/h (s)", to80);
            check(worstArt < 2.0f, "driving straight, the trailer tracks straight behind (degrees)", worstArt);
            check(r.hitchGap() < 0.05f, "at speed the coupling still holds (gap m)", r.hitchGap());
            // Brakes from 80 km/h, air brakes on every axle: straight, and a long way.
            const glm::vec3 from = r.tractor->state().position;
            in = {};
            in.brake = 1.0f;
            worstArt = 0.0f;
            for (int i = 0; i < 60 * 15 && r.kmh() > 0.5f; ++i) {
                r.step(in);
                worstArt = std::max(worstArt, std::abs(glm::degrees(r.hitch->articulation())));
            }
            const float stop = glm::length(r.tractor->state().position - from);
            check(stop > 40.0f && stop < 110.0f, "a loaded rig stops from 80 km/h in a truck's distance (m)", stop);
            check(worstArt < 5.0f, "straight-line braking with anti-lock brakes doesn't jackknife (degrees)", worstArt);
        }
        // Every tractor of vvslov's semis set on the van, and every trailer of it behind the fleet tractor: coupled, it
        // stands on its wheels with the trailer's nose at the plate, and pulls away to 60 km/h on the coupling, the
        // trailer tracking straight behind.
        for (size_t mi = 0; mi < models.size(); ++mi) {
            const sandbox::CarDesign& d = sandbox::carCatalogue()[mi];
            const std::string name = d.make + " " + d.model;
            const bool tractor = models[mi].tractor && d.heavyPack && d.year != 0 && &models[mi] != &tm;
            const bool trailer = sandbox::trailerLivery(d.livery) && d.heavyPack && &models[mi] != &van && &models[mi] != &tank &&
                                 &models[mi] != &flat;
            if ((!tractor && !trailer) || d.slug == "reserved" || (only && name.find(only) == std::string::npos))
                continue;
            if (tractor && models[mi].coupling.y <= 0.0f)
                continue; // (no fifth wheel: the jet truck)
            Rig r(tractor ? models[mi] : tm, tractor ? van : models[mi]);
            r.park(240);
            const sandbox::CarModelData& front = tractor ? models[mi] : tm;
            const float noseY = (r.trailer->state().position + r.trailer->state().rotation * r.kingpinTrailer).y;
            if (std::getenv("REDLINE_TRACE"))
                std::printf("    %s: tractor y %.3f (alone it parks at its design height), plate %.3f, nose %.3f, travel %.3f\n", name.c_str(),
                            double(r.tractor->state().position.y), double((r.tractor->state().position + r.tractor->state().rotation * r.kingpinTractor).y),
                            double(noseY), double(r.tractor->settings().suspensionTravel));
            check(r.trailer->state().wheelsOnGround == 4 && r.tractor->state().wheelsOnGround == 4,
                  name + ": coupled, the rig stands on all its wheels", r.trailer->state().wheelsOnGround + r.tractor->state().wheelsOnGround);
            check(std::abs(noseY - front.coupling.y) < 0.12f, name + ": the trailer's nose rides at fifth-wheel height (m off)", noseY - front.coupling.y);
            // (A yard spotter held to 40 km/h: to 35.)
            const float governed = r.tractor->settings().governedSpeed * 3.6f;
            const float aim = governed > 0.0f && governed < 65.0f ? governed - 5.0f : 60.0f;
            float to60 = -1.0f, worstArt = 0.0f, roll = 0.0f;
            DriverInput in;
            in.throttle = 1.0f;
            for (int i = 0; i < 60 * 120 && to60 < 0.0f; ++i) {
                r.step(in);
                worstArt = std::max(worstArt, std::abs(glm::degrees(r.hitch->articulation())));
                roll = std::max({roll, rollOfV(*r.tractor), rollOfV(*r.trailer)});
                if (r.kmh() >= aim)
                    to60 = float(i) * kStep;
            }
            std::printf("%s rig: %.0f kg, 0-%.0f km/h %.1f s\n", name.c_str(), double(r.tractor->settings().mass + r.trailer->settings().mass),
                        double(aim), double(to60));
            check(to60 > 5.0f && to60 < 110.0f, name + ": the rig pulls away to 60 km/h, or its governor (s)", to60);
            check(worstArt < 2.0f && roll < 5.0f, name + ": the trailer tracks straight behind, nothing leans (degrees)", std::max(worstArt, roll));
            check(r.hitchGap() < 0.05f, name + ": the coupling holds at speed (gap m)", r.hitchGap());
        }
        // Left standing a while (the air bags level out and the bodies go to sleep), then away: the
        // rig rolls off smoothly. (The bags used to keep pumping while the tractor slept and kick it
        // off the road when it woke, and the anti-roll bars rocked the bodies side to side every
        // step: a tanker bounced itself into a rollover pulling away.)
        {
            Rig r(tm, tank);
            r.park(60 * 5);
            const float hop = cruiseRig(r, 30.0f);
            check(hop < 0.3f, "a parked rig pulls away without a hop or a bounce (worst m/s up or down)", hop);
            check(rollOfV(*r.tractor) < 3.0f && rollOfV(*r.trailer) < 3.0f, "and drives off level (degrees)",
                  std::max(rollOfV(*r.tractor), rollOfV(*r.trailer)));
        }
        // A city turn at walking pace: the trailer swings out behind, nothing tips.
        {
            Rig r(tm, van);
            r.park(60);
            cruiseRig(r, 15.0f);
            float art = 0.0f, roll = 0.0f;
            for (int i = 0; i < 60 * 8; ++i) {
                holdRig(r, 15.0f, 1.0f);
                art = std::max(art, std::abs(glm::degrees(r.hitch->articulation())));
                roll = std::max(roll, rollOfV(*r.trailer));
                if (std::getenv("REDLINE_TRACE") && i % 20 == 0)
                    std::printf("    tight t=%d %.1f km/h art %.1f roll %.1f/%.1f wheels %d+%d relroll %.1f\n", i, double(r.kmh()),
                                double(glm::degrees(r.hitch->articulation())), double(rollOfV(*r.tractor)), double(rollOfV(*r.trailer)),
                                r.tractor->state().wheelsOnGround, r.trailer->state().wheelsOnGround, double(glm::degrees(r.hitch->relativeRoll())));
            }
            check(art > 15.0f, "turning tight at 15 km/h, the trailer swings at the fifth wheel (degrees)", art);
            check(roll < 8.0f, "and nothing leans over at that speed (degrees)", roll);
        }
        // Steady circle, speed creeping up: where does each rig tip? (UMTRI: loaded vans 0.3-0.45 g, a car well over 1 g.)
        auto tipPoint = [&](const sandbox::CarModelData& trailerModel, const VehicleSettings* settings, float& tippedRoll,
                            float& tractorRoll, bool slosh = true) {
            Rig r(tm, trailerModel, slosh, settings);
            r.park(60);
            if (rollOfV(*r.trailer) > 15.0f || rollOfV(*r.tractor) > 15.0f)
                std::printf("    !! leaning after parking: roll %.1f/%.1f\n", double(rollOfV(*r.tractor)), double(rollOfV(*r.trailer)));
            cruiseRig(r, 30.0f);
            std::printf("    (rig after the run-up: %.1f km/h, gear %d, roll %.1f/%.1f deg, wheels %d+%d)\n", double(r.kmh()),
                        r.tractor->state().gear, double(rollOfV(*r.tractor)), double(rollOfV(*r.trailer)),
                        r.tractor->state().wheelsOnGround, r.trailer->state().wheelsOnGround);
            float target = 30.0f, liftG = -1.0f, maxG = 0.0f;
            glm::vec3 lastV = r.trailer->state().velocity;
            tippedRoll = 0.0f;
            tractorRoll = 0.0f;
            for (int i = 0; i < 60 * 120; ++i) {
                if (i % 60 == 0)
                    target += 1.5f;
                // Steer in over two seconds: a step at the wheel throws the load across in one jolt,
                // and the test is after the steady turn's tipping point, not the turn-in's.
                holdRig(r, target, -0.45f * std::min(1.0f, float(i) / 120.0f));
                const glm::vec3 v = r.trailer->state().velocity;
                const glm::vec3 flatV{v.x, 0.0f, v.z}, flatL{lastV.x, 0.0f, lastV.z};
                float g = 0.0f;
                if (glm::length(flatV) > 3.0f && glm::length(flatL) > 3.0f) {
                    const float turned = std::acos(std::clamp(glm::dot(glm::normalize(flatV), glm::normalize(flatL)), -1.0f, 1.0f));
                    g = glm::length(flatV) * turned / kStep / 9.81f;
                }
                lastV = v;
                if (i > 120 && rollOfV(*r.trailer) < 20.0f)
                    maxG = std::max(maxG, g);
                int lifted = 0;
                for (int w = 0; w < 4; ++w)
                    lifted += r.trailer->wheels()[size_t(w)].onGround ? 0 : 1;
                if (liftG < 0.0f && lifted >= 2 && i > 120) {
                    liftG = maxG;
                    if (std::getenv("REDLINE_TRACE"))
                        std::printf("    lift at i=%d %.1f km/h g %.2f roll %.1f\n", i, double(r.kmh()), double(g), double(rollOfV(*r.trailer)));
                }
                tippedRoll = std::max(tippedRoll, rollOfV(*r.trailer));
                tractorRoll = std::max(tractorRoll, rollOfV(*r.tractor));
                if (tippedRoll > 100.0f && i % 60 == 59)
                    break;
            }
            std::printf("    (at the end: %.1f km/h, lifted at %.2f g, max %.2f g)\n", double(r.kmh()), double(liftG), double(maxG));
            return liftG > 0.0f ? liftG : maxG;
        };
        float vanRoll = 0.0f, vanTractorRoll = 0.0f;
        const float vanG = tipPoint(van, nullptr, vanRoll, vanTractorRoll);
        std::printf("Loaded dry van: wheels lift at %.2f g, rolls to %.0f deg (tractor %.0f deg)\n", double(vanG), double(vanRoll),
                    double(vanTractorRoll));
        check(vanG > 0.22f && vanG < 0.55f, "a loaded van's wheels lift in a steady turn at a third of a g (UMTRI 0.3-0.45)", vanG);
        check(vanRoll > 80.0f, "taken faster, the loaded trailer rolls over under its own weight (degrees)", vanRoll);
        check(vanTractorRoll > 45.0f, "and drags the tractor over with it through the fifth wheel (degrees)", vanTractorRoll);
        VehicleSettings empty = van.physics;
        empty.mass = 6800.0f;
        empty.centerOfMassHeight = 1.45f;
        float emptyRoll = 0.0f, emptyTractorRoll = 0.0f;
        const float emptyG = tipPoint(van, &empty, emptyRoll, emptyTractorRoll);
        std::printf("Empty dry van: %.2f g, rolls to %.0f deg\n", double(emptyG), double(emptyRoll));
        check(emptyG > vanG + 0.08f, "an empty van holds on to a much higher g before anything lifts", emptyG);
        float tankRoll = 0.0f, tankTractorRoll = 0.0f;
        const float tankG = tipPoint(tank, nullptr, tankRoll, tankTractorRoll);
        std::printf("Part-full tanker: %.2f g, rolls to %.0f deg\n", double(tankG), double(tankRoll));
        check(tankG > 0.2f && tankG < 0.6f && tankRoll > 80.0f, "a part-full tanker rolls too", tankG);
        // The same load frozen solid: the slosh surging to the outside of the turn lowers the
        // tipping point (Ranganathan et al.: 10-20 % for a part-full tank).
        float solidTankRoll = 0.0f, solidTankTractorRoll = 0.0f;
        const float solidTankG = tipPoint(tank, nullptr, solidTankRoll, solidTankTractorRoll, false);
        std::printf("Same tanker, load frozen solid: %.2f g\n", double(solidTankG));
        check(tankG < solidTankG - 0.02f, "the sloshing load tips the tanker at a lower g than a solid one", solidTankG - tankG);

        // A lane change at highway speed: the tanker's load surges across the tank and back.
        {
            Rig r(tm, tank);
            r.park(60);
            cruiseRig(r, 70.0f);
            float offset = 0.0f;
            for (int i = 0; i < 60 * 6; ++i) {
                const float steer = i < 50 ? -0.15f : i < 110 ? 0.15f : 0.0f; // under 4 degrees at the wheels: a brisk lane change
                holdRig(r, 70.0f, steer);
                offset = std::max(offset, std::abs(r.slosh->offset()));
            }
            std::printf("Tanker lane change at 70 km/h: slosh %.2f m, %.0f kg at %.2f Hz\n", double(offset), double(r.slosh->sloshingMass()),
                        double(r.slosh->frequency()));
            check(r.slosh->frequency() > 0.4f && r.slosh->frequency() < 0.8f, "the tank's load sloshes at about half a hertz (Hz)",
                  r.slosh->frequency());
            check(offset > 0.1f, "a lane change throws the load across the tank (m)", offset);
        }

        // Jackknife: the tractor's drive wheels lock on a curve (here: the spring brakes yanked) and
        // the trailer shoves the tractor round. Anti-lock foot braking in the same curve doesn't.
        auto curveBrake = [&](bool lockDrive) {
            Rig r(tm, flat);
            r.park(60);
            cruiseRig(r, 60.0f);
            for (int i = 0; i < 60 * 3; ++i)
                holdRig(r, 60.0f, -0.06f); // a 90 m curve: a third of a g
            float art = 0.0f;
            DriverInput in;
            in.steer = -0.06f;
            in.brake = lockDrive ? 0.0f : 1.0f;
            in.handbrake = lockDrive;
            for (int i = 0; i < 60 * 5 && r.kmh() > 3.0f; ++i) {
                r.step(in);
                art = std::max(art, std::abs(glm::degrees(r.hitch->articulation())));
            }
            return art;
        };
        const float jack = curveBrake(true), abs = curveBrake(false);
        std::printf("Braking in a curve at 60 km/h: drive wheels locked %.0f deg, anti-lock %.0f deg at the fifth wheel\n", double(jack),
                    double(abs));
        check(jack > 40.0f, "locked drive wheels in a curve jackknife the rig (degrees)", jack);
        check(abs < 25.0f, "anti-lock braking in the same curve keeps it in line (degrees)", abs);

        // Dropping the trailer: it stands on its landing gear, the tractor drives off from under it.
        {
            Rig r(tm, flat);
            r.park(120);
            r.trailer->lowerLandingGear(true);
            r.hitch.reset();
            for (int i = 0; i < 60 * 3; ++i)
                r.step({});
            const float nose = (r.trailer->state().position + r.trailer->state().rotation * r.kingpinTrailer).y;
            DriverInput in;
            in.throttle = 0.6f;
            for (int i = 0; i < 60 * 4; ++i)
                r.step(in);
            const float apart = glm::length(r.tractor->state().position - r.trailer->state().position);
            check(nose > 0.9f && rollOfV(*r.trailer) < 5.0f, "a dropped trailer stands on its landing gear (kingpin height m)", nose);
            check(apart > 14.0f, "and the tractor drives out from under it (m apart)", apart);
        }
    }

    // Speed humps, a parking-lot bump and a driveway kerb, for the handed-over cars (whose bodies sit as low as
    // the real ones: a supercar's nose is ~10 cm off the road). Each run holds a steady speed over one obstacle
    // and checks the wheels stay down, the body doesn't touch and the springs don't slam their stops.
    // REDLINE_BUMP_DUMP=dir writes each run's body pose per step (dir/<slug>-<obstacle>.txt) for
    // tools/cars/newset/underbody.py, which checks the full visual underbody against the obstacle.
    {
        struct Obstacle { const char* key; const char* what; float kmh; std::vector<glm::vec2> profile; };
        auto hump = [](float height, float length) {
            std::vector<glm::vec2> pr; // (z, y) along the road, a cosine bump
            for (int k = 0; k <= 16; ++k) {
                const float t = float(k) / 16.0f;
                pr.push_back({t * length, 0.5f * height * (1.0f - std::cos(t * 6.2831853f))});
            }
            return pr;
        };
        const std::vector<Obstacle> obstacles = {
            {"hump", "a 7.5 cm, 3.7 m city speed hump at 30 km/h", 30.0f, hump(0.075f, 3.7f)},
            // Parking-lot bumps are built to be crossed at walking pace or a little over (5-10 mph by design);
            // a stiff, low car at the top of that hops its wheels off the back, as the real ones do.
            {"bump", "a 9 cm, 45 cm parking-lot bump at 8 km/h", 8.0f, hump(0.09f, 0.45f)},
            // A driveway's kerb cut: up 15 cm over 1 m, across the 3 m pavement, back down.
            {"kerb", "a 15 cm driveway kerb cut at 8 km/h", 8.0f, {{0.0f, 0.0f}, {1.0f, 0.15f}, {4.0f, 0.15f}, {5.0f, 0.0f}}},
        };
        const char* dump = std::getenv("REDLINE_BUMP_DUMP");
        for (size_t mi = 0; mi < models.size(); ++mi) {
            const sandbox::CarDesign& d = sandbox::carCatalogue()[mi];
            const std::string name = d.make + " " + d.model;
            // (A trailer has no engine of its own: the Semis section tows them, the tug its power cart.)
            if (!d.piecePack || sandbox::trailerLivery(d.livery) || d.physics.trailer || (only && name.find(only) == std::string::npos))
                continue;
            const VehicleSettings& s = models[mi].physics;
            for (const Obstacle& ob : obstacles) {
                Run r(s);
                constexpr float start = 30.0f; // where the obstacle begins, along +Z
                JPH::Array<JPH::Vec3> pts;
                for (const glm::vec2& q : ob.profile)
                    for (float x : {-5.0f, 5.0f})
                        pts.push_back(JPH::Vec3(x, q.y, q.x));
                pts.push_back(JPH::Vec3(-5.0f, -0.05f, ob.profile.front().x));
                pts.push_back(JPH::Vec3(5.0f, -0.05f, ob.profile.back().x));
                JPH::ConvexHullShapeSettings hs(pts, 0.0f);
                const JPH::ShapeRefC shape = hs.Create().Get();
                r.track->world.addStatic(shape.GetPtr(), {0.0f, 0.0f, start});
                r.park(60);
                (void)r.track->world.takeImpacts();
                std::FILE* f = nullptr;
                if (dump)
                    f = std::fopen((std::string(dump) + "/" + d.slug + "-" + ob.key + ".txt").c_str(), "w");
                if (f)
                    std::fprintf(f, "obstacle %.3f", double(start));
                if (f)
                    for (const glm::vec2& q : ob.profile)
                        std::fprintf(f, " %.4f %.4f", double(q.x), double(q.y));
                if (f)
                    std::fprintf(f, "\n");
                int liftSteps = 0, touches = 0; // steps with fewer than three wheels down
                float worstStop = 1.0f; // least suspension left (0 = on the bump stop)
                int stopSteps = 0;      // steps with a wheel on its bump stop
                float worstPitch = 0.0f;
                const float end = start + ob.profile.back().x + s.wheelbase + 3.0f;
                // (A crawler goes over it at its own walking pace, flat out on its tracks.)
                const float want = s.tracked || d.wheelsHidden ? std::min(ob.kmh, s.governedSpeed * 3.6f) : ob.kmh;
                for (int i = 0; i < 60 * (s.tracked || d.wheelsHidden ? 90 : 30) && r.car->state().position.z < end; ++i) {
                    DriverInput in;
                    const float v = r.kmh();
                    if (s.tracked || d.wheelsHidden)
                        in.throttle = 1.0f;
                    else if (v < want - 1.0f)
                        in.throttle = std::clamp((want - v) / 10.0f, 0.15f, 0.6f);
                    else if (v > want + 2.0f)
                        in.brake = 0.2f;
                    r.step(in);
                    const VehicleState& st = r.car->state();
                    const float z = st.position.z;
                    if (z > start - s.wheelbase - 2.0f) {
                        liftSteps += st.wheelsOnGround < 3 ? 1 : 0;
                        if (std::getenv("REDLINE_TRACE") && (st.wheelsOnGround < 4 || i % 10 == 0))
                            std::printf("    %s z %.2f y %.3f wheels %d susp %.2f %.2f %.2f %.2f vy %.2f\n", ob.key, double(z), double(st.position.y), st.wheelsOnGround,
                                        double(r.car->wheels()[0].suspension), double(r.car->wheels()[1].suspension), double(r.car->wheels()[2].suspension),
                                        double(r.car->wheels()[3].suspension), double(st.velocity.y));
                        bool onStop = false;
                        for (const auto& w : r.car->wheels()) {
                            worstStop = std::min(worstStop, w.suspension);
                            onStop = onStop || w.suspension < 0.01f;
                        }
                        stopSteps += onStop ? 1 : 0;
                        const glm::vec3 fwd = st.rotation * glm::vec3(0, 0, 1);
                        worstPitch = std::max(worstPitch, std::abs(glm::degrees(std::asin(std::clamp(fwd.y, -1.0f, 1.0f)))));
                    }
                    for (const Impact& h : r.track->world.takeImpacts())
                        touches += (h.a == r.car->body() || h.b == r.car->body()) ? 1 : 0;
                    if (f)
                        std::fprintf(f, "%.4f %.5f %.5f %.5f %.6f %.6f %.6f %.6f\n", double(i * kStep), double(st.position.x), double(st.position.y),
                                     double(st.position.z), double(st.rotation.w), double(st.rotation.x), double(st.rotation.y), double(st.rotation.z));
                }
                if (f)
                    std::fclose(f);
                const std::string at = name + " over " + ob.what;
                check(r.car->state().position.z >= end, at + ": gets over it (m past)", r.car->state().position.z - end);
                // A wheel may skip off a sharp bump for a moment (a real one does: a stiff, low supercar's pair of
                // wheels leaves the back of a parking bump for about a tenth of a second), not hop along. A car whose
                // own skirts let its wheels hang less than 4.5 cm below rest (the Umbra's: the tyre's lower arc
                // would sweep into them) skips for longer, a quarter of a second at most.
                const auto sagAt = [](float hz) { return 9.81f / ((6.2831853f * hz) * (6.2831853f * hz)); };
                const float hang = std::min(sagAt(s.frontSpringHz), sagAt(s.rearSpringHz)) + s.extraDroop;
                // How long that is follows from the drop: after the hanging wheel runs out of travel the car falls the
                // rest of the bump's height, once per axle. The allowance is half again on those two falls (no less than
                // the quarter second), so a real hop or a bounce along still fails. (Windows' build lands its runs a
                // few steps later than Linux's: the Falke K12 took 12 steps here, 16 there.)
                float top = 0.0f;
                for (const glm::vec2& q : ob.profile)
                    top = std::max(top, q.y);
                const float fall = std::sqrt(2.0f * std::max(0.0f, top - hang) / 9.81f);
                const int skip = hang < 0.045f ? std::max(15, int(std::ceil(1.5f * 2.0f * fall / kStep))) : 6;
                char most[16];
                std::snprintf(most, sizeof most, "%.2f", double(skip * kStep));
                // (A machine on tracks or on unsprung tyres, a dozer, a loader, pitches over it whole: its ends lift.)
                if (!s.tracked && !d.wheelsHidden)
                    check(liftSteps <= skip, at + ": wheels stay down (steps with two or more up, " + most + " s at most)", liftSteps);
                check(touches == 0, at + ": the body never touches", touches);
                // A city speed hump is built to be driven at 30 without hitting anything. A sharp parking bump
                // or a driveway kerb may touch a low car's bump stops for a moment (real ones do).
                if (std::string(ob.key) == "hump")
                    check(worstStop > 0.01f, at + ": the springs keep some travel (least left, share)", worstStop);
                // (A tank's track, laid over a sharp parking bump, bridges it across its road wheels: its four physics
                // wheels stand for the first and last stations and feel it whole, so they ride up to their stops.)
                else if (!s.tracked && !s.skidSteer && !d.wheelsHidden) // (a crawler, a loader: no springs to speak of, it rides over on its frame)
                    check(stopSteps <= 4, at + ": on the bump stops for a moment at most (steps)", stopSteps);
                std::printf("    %s: worst pitch %.1f deg\n", at.c_str(), double(worstPitch));
            }
        }
    }

    // Wipers (vehicles/Wipers.h): parked in the dry, 65 strokes a minute in heavy rain, one now and then in a
    // drizzle, and switched off halfway they finish the stroke and park without jumping.
    {
        sandbox::Wipers w;
        float most = 0.0f;
        for (int i = 0; i < 600; ++i)
            most = std::max(most, w.step(true, 0.0f, 1.0f / 60.0f));
        check(most == 0.0f, "wipers stay parked in the dry", most);
        auto strokesIn = [&](float rain, int frames) {
            int strokes = 0;
            float was = 0.0f;
            bool up = false;
            for (int i = 0; i < frames; ++i) {
                const float at = w.step(true, rain, 1.0f / 60.0f);
                if (up && at < was)
                    ++strokes;
                up = at > was;
                was = at;
            }
            return strokes;
        };
        const int heavy = strokesIn(12.0f, 3600);
        check(heavy >= 63 && heavy <= 67, "65 strokes a minute in heavy rain", heavy);
        const int drizzle = strokesIn(0.8f, 3600);
        check(drizzle >= 13 && drizzle <= 17, "one stroke every 4 s in a drizzle", drizzle);
        float was = 0.0f;
        for (int i = 0; i < 600 && was < 0.4f; ++i) // into the middle of a stroke
            was = w.step(true, 12.0f, 1.0f / 60.0f);
        const float midway = was;
        float jump = 0.0f;
        for (int i = 0; i < 120; ++i) {
            const float at = w.step(false, 12.0f, 1.0f / 60.0f);
            jump = std::max(jump, std::abs(at - was));
            was = at;
        }
        check(midway >= 0.4f && was == 0.0f && jump < 0.1f, "switched off halfway, they finish the stroke and park", jump);
    }

    std::printf("\n%s: %d check(s) failed\n", g_failures ? "FAILED" : "PASSED", g_failures);
    return g_failures ? 1 : 0;
}
