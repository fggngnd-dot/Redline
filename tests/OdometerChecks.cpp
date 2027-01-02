// Every car has its model year and an odometer that counts its miles (vvslov 01-02: "every car has its model year
// and a working odometer that tracks its miles and is saved... a real modelled gauge, not a code-built text box").
//
// Checks, without a graphics device:
//   - every car in the catalogue has a model year (the name shows it: "2019 Hoshida Serene");
//   - the figures a drum odometer and a display show, drums rolling over at 100,000 and carrying as real ones do,
//     and the segments a display lights;
//   - the miles a car starts with: a few for a new one (CarSystem::markNew), by age for the rest, more for a work
//     truck, few for a one-off;
//   - driven down a flat yard, the odometer counts the distance the car went;
//   - the Blender kit (assets/models/dash/dash_kit.gltf) reads and has every piece the game draws;
//   - on each car whose full pack is here: the odometer sits on the speedometer's face (the pack's own geometry
//     right behind it, within a few mm), under the needle's pivot, facing the driver, and fits inside the dial.
#include "../game/src/CarModels.h"
#include "../game/src/Cars.h"
#include "../game/src/OneOffCars.h"
#include "../game/src/gear/GearProps.h"
#include "../game/src/vehicles/Odometer.h"

#include <redline/Textures.h>
#include <redline/physics/PhysicsWorld.h>
#include <redline/physics/Vehicle.h>

#include <Jolt/Physics/Collision/Shape/BoxShape.h>

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <memory>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <unordered_map>
#include <vector>

using namespace sandbox;
using namespace sandbox::vehicles;

static int g_fail = 0;
static void expect(bool ok, const char* what)
{
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        ++g_fail;
}

static std::string shown(const OdometerFigures& f, int n)
{
    std::string s;
    for (int i = 0; i < n; ++i)
        s += char('0' + f.figure[size_t(i)]);
    return s;
}

// Distance along dir from o to the first triangle hit (Moller-Trumbore), or -1.
static float rayMesh(const redline::MeshData& m, glm::vec3 o, glm::vec3 dir, float far)
{
    float best = -1.0f;
    for (size_t t = 0; t + 2 < m.indices.size(); t += 3) {
        const glm::vec3 a = m.vertices[m.indices[t]].position + m.origin;
        const glm::vec3 b = m.vertices[m.indices[t + 1]].position + m.origin;
        const glm::vec3 c = m.vertices[m.indices[t + 2]].position + m.origin;
        const glm::vec3 e1 = b - a, e2 = c - a, p = glm::cross(dir, e2);
        const float det = glm::dot(e1, p);
        if (std::fabs(det) < 1e-12f)
            continue;
        const glm::vec3 s = o - a;
        const float u = glm::dot(s, p) / det;
        if (u < 0.0f || u > 1.0f)
            continue;
        const glm::vec3 q = glm::cross(s, e1);
        const float v = glm::dot(dir, q) / det;
        if (v < 0.0f || u + v > 1.0f)
            continue;
        const float d = glm::dot(e2, q) / det;
        if (d > 0.0f && d < far && (best < 0.0f || d < best))
            best = d;
    }
    return best;
}

int main()
{
    addTimeCarToCatalogue();
    const std::vector<CarDesign>& cat = carCatalogue();

    // Model years.
    int noYear = 0;
    for (const CarDesign& d : cat)
        if (d.slug != "reserved" && !d.hidden && d.year <= 0) {
            std::printf("  no model year: %s\n", d.slug.c_str());
            ++noYear;
        }
    expect(noYear == 0, "every car has a model year");
    for (const CarDesign& d : cat)
        if (d.slug == "toyoyo-calmly") {
            std::printf("  toyoyo-calmly is called \"%s\"\n", carTitle(d).c_str());
            expect(carTitle(d).rfind(std::to_string(d.year) + " ", 0) == 0, "a car's name starts with its model year");
        }

    // Figures.
    expect(odometerKindFor(1987) == OdometerKind::Drums && odometerKindFor(2003) == OdometerKind::Drums &&
               odometerKindFor(2004) == OdometerKind::Display && odometerKindFor(0) == OdometerKind::Display,
        "drums before 2004, a display from then on");
    {
        const OdometerFigures f = odometerFigures(12345.6, OdometerKind::Drums);
        expect(shown(f, 6) == "123456" && f.roll[4] == 0.0f, "drums show 12345.6 as 1 2 3 4 5 . 6");
    }
    {
        const OdometerFigures f = odometerFigures(19999.95, OdometerKind::Drums);
        const bool carry = f.roll[5] > 0.4f && f.roll[1] > 0.4f && f.roll[0] > 0.4f && shown(f, 6) == "199999";
        expect(carry, "at 19999.95 every drum from the tenths up rolls on together");
        const OdometerFigures g = odometerFigures(19998.95, OdometerKind::Drums);
        expect(g.roll[4] > 0.4f && g.roll[3] == 0.0f, "at 19998.95 only the tenths and the last whole mile roll");
    }
    expect(shown(odometerFigures(100000.2, OdometerKind::Drums), 6) == "000002", "drums roll over at 100,000");
    expect(shown(odometerFigures(48213.9, OdometerKind::Display), 6) == "048213", "the display shows whole miles");
    expect(shown(odometerFigures(2.5e6, OdometerKind::Display), 6) == "999999", "the display stops at 999,999");
    expect(sevenSegments(8) == 0x7F && sevenSegments(1) == 0x06 && sevenSegments(0) == 0x3F && sevenSegments(7) == 0x07,
        "seven-segment figures light the right bars");

    // Starting miles.
    {
        double newMost = 0.0, oldLeast = 1e18, oneOffMost = 0.0, truck = 0.0, car = 0.0;
        bool sane = true;
        for (const CarDesign& d : cat) {
            if (d.slug == "reserved" || d.hidden)
                continue;
            for (int k = 0; k <= 10; ++k) {
                const float pick = float(k) / 10.0f;
                const double m = carStartMiles(d, false, pick, 1);
                if (!(m > 0.0 && m < 900000.0 && std::isfinite(m))) {
                    if (sane || k == 10)
                        std::printf("  %s (%d) starts with %.0f miles\n", d.slug.c_str(), d.year, m);
                    sane = false;
                }
                if (d.year >= kOdometerToday - 4)
                    newMost = std::max(newMost, m);
                if (d.year > 0 && d.year <= 2000 && !d.oneOff)
                    oldLeast = std::min(oldLeast, m);
                if (d.oneOff)
                    oneOffMost = std::max(oneOffMost, m);
                if (d.slug == "toyoyo-calmly" && k == 5) {
                    car = m;
                    truck = carStartMiles(d, true, pick, 1);
                }
            }
        }
        std::printf("  start miles: cars from the last four years at most %.0f, old cars at least %.0f, one-offs at most %.0f; a middling "
                    "Serene %.0f, the same as a work truck %.0f\n",
            newMost, oldLeast, oneOffMost, car, truck);
        expect(sane, "every car starts with some miles, and not a silly number");
        expect(oldLeast > newMost, "an old car has done more miles than a car from the last four years");
        expect(truck > 2.0 * car, "a work truck does more miles a year than a car");
        Car fresh;
        bool testDrive = true;
        for (int k = 0; k < 40; ++k) {
            fresh.id = uint32_t(k * 7919 + 3);
            CarSystem::markNew(fresh);
            testDrive = testDrive && fresh.miles >= 5.0 && fresh.miles <= 25.0;
        }
        expect(testDrive, "a new car has 5 to 25 test-drive miles");
    }

    // Driving: the odometer counts what the wheels roll.
    {
        std::vector<CarModelData> models;
        int serene = 0;
        for (size_t i = 0; i < cat.size(); ++i) {
            models.push_back(cat[i].slug == "toyoyo-calmly" ? buildCarModel(cat[i]) : CarModelData{});
            if (cat[i].slug == "toyoyo-calmly")
                serene = int(i);
        }
        redline::physics::PhysicsWorld world;
        JPH::RefConst<JPH::Shape> floor = new JPH::BoxShape(JPH::Vec3(3000, 1, 3000));
        world.addStatic(floor.GetPtr(), {0, -1, 0});
        CarSystem cars(world, models);
        Car* car = cars.spawn(serene, 1, {0.0f, 0.05f, 0.0f}, 0.0f);
        if (car) {
            car->controls.setRunning(true);
            redline::physics::DriverInput in;
            const float kStep = 1.0f / 60.0f;
            auto step = [&] {
                cars.beforePhysics(car, in, kStep);
                world.step(kStep);
                cars.afterPhysics(kStep);
            };
            for (int i = 0; i < 60; ++i)
                step(); // (settle on its springs)
            const double before = car->miles;
            const glm::vec3 from = car->current.position;
            in.throttle = 0.8f;
            for (int i = 0; i < 60 * 20; ++i)
                step();
            in = {};
            in.brake = 1.0f;
            in.noPower = true;
            for (int i = 0; i < 60 * 6; ++i)
                step();
            const double went = double(glm::length(car->current.position - from));
            const double counted = (car->miles - before) * 1609.344;
            std::printf("  driven %.1f m (started on %.1f miles), the odometer counted %.1f m\n", went, before, counted);
            expect(went > 150.0 && std::abs(counted - went) < 0.03 * went, "driven 20 s, the odometer counts the distance to 3%");
            cars.clear();
        } else
            expect(false, "a Serene spawns in the yard");
    }

    // The kit.
    std::unordered_map<std::string, redline::MeshData> kit;
    std::string error;
    const bool read = gear::GearProps::loadKit(redline::assetPath("models/dash/dash_kit.gltf"), kit, &error);
    if (!read)
        std::printf("  %s\n", error.c_str());
    expect(read, "the dash kit reads");
    bool all = true;
    for (const char* n : {"odo_drum", "odo_drum_tenths", "odo_drums_bezel", "odo_drums_lip", "odo_drums_back", "odo_seg_h",
             "odo_seg_v", "odo_ghost_h", "odo_ghost_v", "odo_lcd_panel", "odo_lcd_label"})
        if (!kit.count(n)) {
            std::printf("  kit has no %s\n", n);
            all = false;
        }
    expect(all, "the kit has every piece the game draws");
    float kitHalfW = 0.0f;
    for (const char* n : {"odo_drums_bezel", "odo_lcd_panel"})
        if (kit.count(n))
            for (const redline::Vertex& v : kit[n].vertices)
                kitHalfW = std::max(kitHalfW, std::fabs(v.position.x + kit[n].origin.x));

    // On the dials of the cars whose full packs are here.
    int placed = 0;
    for (size_t i = 0; i < cat.size(); ++i) {
        const CarDesign& d = cat[i];
        if (d.slug == "reserved" || d.hidden)
            continue;
        CarModelData md = buildCarModel(d);
        const OdometerPlace p = odometerPlace(md);
        if (!p.found || md.nearPack.empty())
            continue;
        const auto full = readOneOffPack(md.nearPack);
        if (full.empty())
            continue;
        std::string needle;
        for (const PiecePart& q : md.parts)
            if (q.driver == PieceDriver::Needle && q.which == 0)
                needle = q.name;
        // How far in front of the pivot the needle's back passes.
        float needleBack = 1e9f;
        for (const auto& [name, m] : full)
            for (const PiecePart& q : md.parts)
                if (q.name == name && q.driver == PieceDriver::Needle && q.which == 0)
                    for (const redline::Vertex& v : m.vertices)
                        needleBack = std::min(needleBack, glm::dot(v.position + m.origin - q.pivot, p.out));
        // The dial's face: the first of the pack's surfaces behind the odometer's window (not the needle).
        float face = -1.0f;
        for (const auto& [name, m] : full) {
            if (name == needle || name.find("needle") != std::string::npos)
                continue;
            const float h = rayMesh(m, p.centre + p.out * 0.03f, -p.out, 0.2f);
            if (h > 0.0f && (face < 0.0f || h < face))
                face = h;
        }
        std::printf("  %s: odometer window at %.3f %.3f %.3f in the car, facing %.2f %.2f %.2f\n", d.slug.c_str(),
            double(p.centre.x), double(p.centre.y), double(p.centre.z), double(p.out.x), double(p.out.y), double(p.out.z));
        // (The window's centre is level with the pivot, along the dial's facing.)
        const float faceAhead = face < 0.0f ? -1e9f : 0.03f - face;
        const float radius = 0.045f * p.scale;
        for (OdometerKind kind : {OdometerKind::Drums, OdometerKind::Display}) {
            const float front = odometerFrontAhead(kind);
            // What shows: the drums' figures (1.2 mm behind the bezel, their curve 0.25 mm more), or the display.
            const float readout = odometerReadoutAhead(kind, p.scale);
            const float wide = odometerWidthScale(kind, p.scale);
            char line[320];
            std::snprintf(line, sizeof line,
                "%s (%d), %s: on its speedometer, in front of the face and behind the needle (face %.1f mm, readout %.1f, "
                "front %.1f, needle from %.1f mm in front of the pivot; dial %.0f mm, window %.0f mm wide)",
                d.slug.c_str(), d.year, kind == OdometerKind::Drums ? "drums" : "display", double(faceAhead * 1000.0f),
                double(readout * 1000.0f), double(front * 1000.0f), double(needleBack * 1000.0f), double(radius * 2000.0f),
                double(kitHalfW * wide * 2000.0f));
            expect(face > 0.0f && readout > faceAhead + 0.0003f && front < needleBack - 0.0003f && p.out.z < -0.5f &&
                       kitHalfW * wide < 0.85f * radius,
                line);
        }
        ++placed;
    }
    std::printf("  %d cars with a speedometer and their full pack here\n", placed);

    std::printf("%s\n", g_fail ? "SOME ODOMETER CHECKS FAILED" : "all odometer checks pass");
    return g_fail ? 1 : 0;
}
