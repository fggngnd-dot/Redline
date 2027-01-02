// Soft-body crash tests: every car model into a concrete wall, a lamp post,
// another car and onto its roof, with numbers a crash-test lab would look at:
// how far the front folds, whether the cabin holds, what happens to the
// engine, the wheels, the doors and the hood, and how much it all costs.
//
// Run RedlineCrashChecks; it prints a table and returns non-zero if any
// check failed. REDLINE_CAR=text runs only the models whose name contains it.

#include "../game/src/CarModels.h"
#include "../game/src/CarPacks.h"
#include "../game/src/Cars.h"
#include "../game/src/vehicles/softbody/CrashSystem.h"
#include "../game/src/vehicles/softbody/DamageView.h"
#include "../game/src/vehicles/DoorCuts.h"
#include "../game/src/fx/ExplosionFx.h"
#include <tuple>
#include <set>
#include <map>
#include <thread>

#include <redline/Mesh.h>

#include <redline/physics/PhysicsWorld.h>
#include <redline/physics/Vehicle.h>

#include <Jolt/Physics/Collision/Shape/BoxShape.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <memory>
#include <string>

using namespace redline::physics;
using namespace sandbox;
using namespace sandbox::softbody;

namespace {

int g_failures = 0;
constexpr float kStep = 1.0f / 60.0f;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.3f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

std::vector<CarModelData>& editableModels()
{
    static std::vector<CarModelData> all = [] {
        std::vector<CarModelData> m;
        for (const CarDesign& d : carCatalogue())
            m.push_back(buildCarModel(d));
        return m;
    }();
    return all;
}
const std::vector<CarModelData>& models() { return editableModels(); }

// Holds the pedals for `seconds` (throttle, and optionally the brake too: a burnout keeps the revs up standing still).
void holdPedals(struct Site& site, Car* car, float throttle, float brake, float seconds);

constexpr float kWallHalfLength = 24.0f; // the test wall runs z = -24..24

// A flat test site with a concrete wall (its face at x = 0, facing -X) and a lamp post.
struct Site {
    PhysicsWorld world;
    std::unique_ptr<CarSystem> cars;
    explicit Site(const std::vector<CarModelData>& with = models())
    {
        JPH::RefConst<JPH::Shape> floor = new JPH::BoxShape(JPH::Vec3(500, 1, 500));
        world.addStatic(floor.GetPtr(), {0, -1, 0});
        JPH::RefConst<JPH::Shape> wall = new JPH::BoxShape(JPH::Vec3(1, 2, kWallHalfLength));
        world.addStatic(wall.GetPtr(), {1, 2, 0});
        JPH::RefConst<JPH::Shape> post = new JPH::BoxShape(JPH::Vec3(0.09f, 4, 0.09f));
        world.addStatic(post.GetPtr(), {-100, 4, 0});
        cars = std::make_unique<CarSystem>(world, with);
    }
    void step(Car* driven)
    {
        cars->beforePhysics(driven, DriverInput{}, kStep);
        world.step(kStep);
        cars->afterPhysics(kStep);
    }
    void steps(Car* driven, int n)
    {
        for (int i = 0; i < n; ++i)
            step(driven);
    }
    void launch(Car* car, const glm::vec3& velocity)
    {
        world.bodies().SetLinearVelocity(car->vehicle->body(), toJolt(velocity));
        car->vehicle->rollWheelsAt(glm::dot(velocity, car->current.rotation * glm::vec3(0.0f, 0.0f, 1.0f)));
    }
    ~Site()
    {
        cars->clear();
    }
};

void holdPedals(Site& site, Car* car, float throttle, float brake, float seconds)
{
    DriverInput in;
    in.throttle = throttle;
    in.brake = brake;
    car->controls.setRunning(true); // a driver at the wheel, engine running (an engine that's off gives no power)
    for (int i = 0; i < int(seconds * 60.0f); ++i) {
        site.cars->beforePhysics(car, in, kStep);
        site.world.step(kStep);
        site.cars->afterPhysics(kStep);
    }
}

// Mean movement of a ring's nodes along z (the nose is the last ring).
float noseCrush(const CarCrash& c)
{
    const CarStructure& st = c.structure();
    const auto& v = c.view();
    float z = 0.0f;
    int n = 0;
    for (size_t i = 0; i < st.lattice.nodes.size(); ++i) {
        const Node& node = st.lattice.nodes[i];
        if (node.part >= 0 || node.rest.z < st.zNose - 0.2f)
            continue;
        z += node.rest.z - v.pos[i].z;
        ++n;
    }
    return n ? z / float(n) : 0.0f;
}

// How far the cabin floor moved out of its shape.
float cabinDistortion(const CarCrash& c)
{
    const CarStructure& st = c.structure();
    float worst = 0.0f;
    uint16_t at = 0;
    for (uint16_t i : st.core) {
        const float d = glm::length(c.view().pos[i] - st.lattice.nodes[i].rest);
        if (d > worst)
            worst = d, at = i;
    }
    if (std::getenv("REDLINE_CORE_DEBUG")) {
        const glm::vec3 r = st.lattice.nodes[at].rest, p = c.view().pos[at];
        std::printf("    (worst core node %u: rest %.2f %.2f %.2f, now %.2f %.2f %.2f; nose z %.2f, %zu core nodes)\n", unsigned(at),
                    double(r.x), double(r.y), double(r.z), double(p.x), double(p.y), double(p.z), double(st.zNose), st.core.size());
    }
    return worst;
}

uint64_t hashOf(const CarCrash& c)
{
    uint64_t h = 1469598103934665603ull;
    for (const glm::vec3& p : c.view().pos)
        for (int k = 0; k < 3; ++k) {
            uint32_t bits;
            std::memcpy(&bits, &p[k], 4);
            h = (h ^ bits) * 1099511628211ull;
        }
    return h;
}

int partsIn(const CarCrash& c, PartState s)
{
    int n = 0;
    for (PartState p : c.view().parts)
        n += p == s ? 1 : 0;
    return n;
}

// Meshes without a graphics card: each one remembers how many triangles it was made with.
class CountingGpu final : public redline::GpuMesh {
public:
    CountingGpu(size_t t, bool fx) : triangles(t), effect(fx)
    {
        s_live += t;
        s_peak = std::max(s_peak, s_live);
    }
    ~CountingGpu() override { s_live -= triangles; }
    static inline size_t s_live = 0, s_peak = 0; // triangles held on the "graphics card" now, and at most
    void updateVertices(const redline::Vertex*, size_t) override {}
    size_t triangles;
    bool effect; // made before any car crashed: the damage view's engine block, steam, smoke and puddle
};
class CountingUploader final : public redline::MeshUploader {
public:
    std::unique_ptr<redline::GpuMesh> upload(const redline::MeshData& d, redline::MeshUsage) override
    {
        return std::make_unique<CountingGpu>(d.indices.size() / 3, effects);
    }
    bool effects = true;
};

// Meshes that keep their vertices (to compare two bends of the same car).
class KeepingGpu final : public redline::GpuMesh {
public:
    explicit KeepingGpu(const redline::MeshData& d) : vertices(d.vertices) {}
    void updateVertices(const redline::Vertex* v, size_t n) override { vertices.assign(v, v + n); }
    std::vector<redline::Vertex> vertices;
};
class KeepingUploader final : public redline::MeshUploader {
public:
    std::unique_ptr<redline::GpuMesh> upload(const redline::MeshData& d, redline::MeshUsage) override { return std::make_unique<KeepingGpu>(d); }
};

// Into the wall, nose first, at `kmh`. Returns the car (still in the site).
Car* wallCrash(Site& site, int model, float kmh)
{
    // Facing +X (yaw 90 degrees), nose ~2 m from the wall.
    const float half = carCatalogue()[size_t(model)].length * 0.5f;
    Car* car = site.cars->spawn(model, 1, {-2.0f - half, 0.05f, 0.0f}, 1.5707963f);
    site.steps(car, 20);
    site.launch(car, {kmh / 3.6f, 0.0f, 0.0f});
    site.steps(car, 50);
    return car;
}

} // namespace

// Draws a crashed car's body, waiting for its pieces if they're still being cut in the background (the game
// draws it as it was meanwhile; a check wants the damaged body).
bool drawCut(DamageView& view, const Car& car, const glm::vec4& paint, const glm::vec3& eye, float time,
             std::vector<redline::MeshInstance>& out)
{
    for (int tries = 0; tries < 400; ++tries) {
        const size_t had = out.size();
        if (view.drawBody(car, car.current.position, car.current.rotation, paint, true, eye, time, out))
            return true;
        out.resize(had);
        view.endFrame();
        view.finishCuts();
        std::this_thread::sleep_for(std::chrono::milliseconds(5)); // (or the start-up thread is at it)
    }
    return false;
}

void setDebug(bool on)
{
#ifdef _WIN32
    _putenv_s("REDLINE_CRASH_DEBUG", on ? "1" : "");
#else
    if (on)
        setenv("REDLINE_CRASH_DEBUG", "1", 1);
    else
        unsetenv("REDLINE_CRASH_DEBUG");
#endif
}

// Crash momentum: what tears off carries the car's speed.
static void momentumChecks()
{
    const auto& cat = carCatalogue();
    // Momentum (vvslov 01-02: "parts fly forward"): 130 km/h into the back of a parked car, what tears off goes on
    // down the road with most of the speed the car had, not dropping dead where the car stopped.
    {
        Site site;
        Car* parked = site.cars->spawn(0, 2, {-240.0f, 0.05f, 200.0f}, 1.5707963f);
        Car* car = site.cars->spawn(0, 1, {-262.0f, 0.05f, 200.0f}, 1.5707963f);
        site.steps(car, 20);
        const float kmh = 130.0f;
        site.launch(car, {kmh / 3.6f, 0, 0});
        std::vector<uint32_t> seen;
        float fastest = -1e9f, slowest = 1e9f;
        int thrown = 0;
        for (int i = 0; i < 90; ++i) {
            site.step(car);
            site.cars->finishCrashes();
            for (const softbody::Debris& d : site.cars->crashes().debris()) {
                if (d.carId != car->id || std::find(seen.begin(), seen.end(), d.id) != seen.end())
                    continue;
                seen.push_back(d.id);
                const float along = toGlm(site.world.bodies().GetLinearVelocity(d.body)).x;
                fastest = std::max(fastest, along);
                slowest = std::min(slowest, along);
                ++thrown;
            }
        }
        (void)parked;
        std::printf("  130 km/h into a parked car: %d pieces off, thrown on at %.1f-%.1f m/s (car was doing %.1f)\n", thrown,
                    double(thrown ? slowest : 0.0f), double(thrown ? fastest : 0.0f), double(kmh / 3.6f));
        check(thrown > 0, "130 km/h into a parked car: pieces tear off", thrown);
        check(thrown == 0 || fastest > 0.45f * kmh / 3.6f, "... and fly on down the road with the car's speed (m/s)", fastest);
    }
    // And into a wall at 110 km/h: nothing torn off goes on into the wall; it glances up and off instead.
    {
        Site site;
        const float half = cat[0].length * 0.5f;
        Car* car = site.cars->spawn(0, 1, {-14.0f - half, 0.05f, 0.0f}, 1.5707963f);
        site.steps(car, 20);
        site.launch(car, {110.0f / 3.6f, 0, 0});
        std::vector<uint32_t> seen;
        float into = -1e9f, up = -1e9f;
        for (int i = 0; i < 90; ++i) {
            site.step(car);
            site.cars->finishCrashes();
            for (const softbody::Debris& d : site.cars->crashes().debris()) {
                if (d.carId != car->id || std::find(seen.begin(), seen.end(), d.id) != seen.end())
                    continue;
                seen.push_back(d.id);
                const glm::vec3 v = toGlm(site.world.bodies().GetLinearVelocity(d.body));
                into = std::max(into, v.x);
                up = std::max(up, v.y);
            }
        }
        std::printf("  110 km/h into the wall: %zu pieces off, fastest toward the wall %.1f m/s, up %.1f m/s\n", seen.size(),
                    double(seen.empty() ? 0.0f : into), double(seen.empty() ? 0.0f : up));
        check(seen.empty() || into < 12.0f, "110 km/h into a wall: nothing torn off flies on into the wall (m/s)", into);
    }
}

int main()
{
    const char* only = std::getenv("REDLINE_CAR");
    // Damage only where it's hit (vvslov 12-26: rear-ended, the car's front showed dents and paint chips).
    std::printf("Rear-ended at 40 and 70 km/h: the damage stays at the back\n");
    for (float kmh : {40.0f, 70.0f}) {
        Site site;
        const auto& cats = carCatalogue();
        const float halfA = cats[0].length * 0.5f, halfB = cats[1].length * 0.5f;
        Car* a = site.cars->spawn(0, 1, {-60.0f, 0.05f, 0.0f}, 1.5707963f); // facing +X
        Car* b = site.cars->spawn(1, 2, {-60.0f - halfA - halfB - 1.5f, 0.05f, 0.0f}, 1.5707963f);
        site.steps(nullptr, 20);
        site.launch(b, {kmh / 3.6f, 0.0f, 0.0f});
        site.steps(nullptr, 90);
        site.cars->finishCrashes();
        if (!a->crash) {
            check(false, "the car hit from behind gets a soft body", 0);
            continue;
        }
        const CarCrash& c = *a->crash;
        const CarStructure& st = c.structure();
        float frontMove = 0.0f, frontCrumple = 0.0f, rearMove = 0.0f;
        for (size_t i = 0; i < st.lattice.nodes.size(); ++i) {
            const Node& n = st.lattice.nodes[i];
            if (n.gone)
                continue;
            const float moved = glm::length(c.view().pos[i] - n.rest);
            if (n.rest.z > st.zNose * 0.25f) {
                frontMove = std::max(frontMove, moved);
                frontCrumple = std::max(frontCrumple, c.view().crumple[i]);
            } else if (n.rest.z < st.zTail * 0.6f) {
                rearMove = std::max(rearMove, moved);
            }
        }
        int frontOpen = 0;
        for (size_t p = 0; p < st.parts.size(); ++p)
            if ((st.parts[p].kind == PartKind::Hood || st.parts[p].kind == PartKind::BumperFront) && c.view().parts[p] != PartState::Shut)
                ++frontOpen;
        const std::string at = std::to_string(int(kmh)) + " km/h";
        std::printf("    %s: rear moved %.0f cm, front moved %.1f cm, front crumple %.2f\n", at.c_str(), double(rearMove * 100.0f),
                    double(frontMove * 100.0f), double(frontCrumple));
        check(rearMove > 0.02f, at + ": the back is pushed in (m)", rearMove);
        check(frontMove < 0.03f, at + ": the front half keeps its shape (m moved at most)", frontMove);
        check(frontCrumple < 0.02f, at + ": no folds at the front, so no chipped paint or smashed headlamps there", frontCrumple);
        check(frontOpen == 0, at + ": the hood and the front bumper stay on their latches", frontOpen);
    }

    // A corner knock changes the body only round the corner it hit, in shape and in shading (vvslov's 12-26 PC
    // run: a front corner hit drew the whole side wavy, like liquid chrome, back to the rear quarter).
    // The game's own car and a handed-over saloon (a light body of long triangles over the lattice).
    std::vector<int> cornerCars = {0};
    for (size_t m = 0; m < carCatalogue().size(); ++m)
        if (carCatalogue()[m].slug == "bmv-5-serious" || carCatalogue()[m].slug == "calloway-regatta" || (std::getenv("REDLINE_CORNER_SLUG") && carCatalogue()[m].slug == std::getenv("REDLINE_CORNER_SLUG")))
            cornerCars.push_back(int(m));
    for (int cm : cornerCars) {
        std::printf("\nA front corner hit at 40 km/h: the body changes only near the corner (%s %s)\n", carCatalogue()[size_t(cm)].make.c_str(),
                    carCatalogue()[size_t(cm)].model.c_str());
        KeepingUploader uploader;
        redline::setMeshUploader(&uploader);
        std::vector<CarModelData> game = models();
        game[size_t(cm)] = buildCarModel(carCatalogue()[size_t(cm)], true);
        {
            Site site(game);
            const float half = carCatalogue()[size_t(cm)].length * 0.5f;
            Car* car = site.cars->spawn(cm, 1, {-2.5f - half, 0.05f, kWallHalfLength + 0.55f}, 1.5707963f);
            site.steps(car, 20);
            site.launch(car, {40.0f / 3.6f, 0, 0});
            site.steps(car, 60);
            site.cars->finishCrashes();
            DamageView view(game, site.cars->crashes());
            std::vector<redline::MeshInstance> out;
            const glm::vec4 paint(0.5f, 0.5f, 0.5f, 0.0f);
            drawCut(view, *car, paint, car->current.position + glm::vec3(0, 2, 6), 1.0f, out);
            view.endFrame();
            // (Its near body is cut again fine in the background at the first hit: bent again from that.)
            view.finishCuts();
            out.clear();
            drawCut(view, *car, paint, car->current.position + glm::vec3(0, 2, 6), 2.0f, out);
            view.endFrame();
            std::vector<redline::Vertex> built, bent;
            std::vector<uint32_t> tris;
            const bool have = car->crash && view.shellBuiltAndBent(*car, built, bent, tris);
            check(have, "the corner-hit car's body is bent", have ? 1 : 0);
            if (have) {
                // Where it hit: the body point that moved most.
                size_t hit = 0;
                float most = 0.0f;
                for (size_t i = 0; i < built.size(); ++i) {
                    const float m = glm::length(bent[i].position - built[i].position);
                    if (m > most) {
                        most = m;
                        hit = i;
                    }
                }
                const glm::vec3 at = built[hit].position;
                const float rings[] = {0.5f, 1.0f, 1.5f, 2.0f, 2.5f, 3.0f, 1e9f};
                float moved[7] = {}, turned[7] = {};
                int marked[7] = {}, count[7] = {};
                for (size_t i = 0; i < built.size(); ++i) {
                    const float d = glm::length(built[i].position - at);
                    int r = 0;
                    while (d > rings[r])
                        ++r;
                    ++count[r];
                    moved[r] = std::max(moved[r], glm::length(bent[i].position - built[i].position));
                    const float c = glm::clamp(glm::dot(glm::normalize(bent[i].normal), glm::normalize(built[i].normal)), -1.0f, 1.0f);
                    turned[r] = std::max(turned[r], glm::degrees(std::acos(c)));
                    marked[r] += bent[i].uv.y != built[i].uv.y || bent[i].material != built[i].material ? 1 : 0;
                }
                // And between the corners: a long triangle reaching from the dent to the far end shades its whole
                // length with the dent's turned normals (what the eye sees as the side going wavy). Points across
                // each triangle, their normals blended as the shaders do.
                float farShade = 0.0f, longest = 0.0f;
                for (size_t t = 0; t + 2 < tris.size(); t += 3) {
                    const redline::Vertex* a[3] = {&built[tris[t]], &built[tris[t + 1]], &built[tris[t + 2]]};
                    const redline::Vertex* b[3] = {&bent[tris[t]], &bent[tris[t + 1]], &bent[tris[t + 2]]};
                    for (int k = 0; k < 3; ++k)
                        longest = std::max(longest, glm::length(a[k]->position - a[(k + 1) % 3]->position));
                    for (int u = 0; u <= 4; ++u)
                        for (int w = 0; u + w <= 4; ++w) {
                            const float wu = float(u) / 4.0f, ww = float(w) / 4.0f, wv = 1.0f - wu - ww;
                            const glm::vec3 p = a[0]->position * wv + a[1]->position * wu + a[2]->position * ww;
                            if (glm::length(p - at) < 2.5f)
                                continue;
                            const glm::vec3 n0 = a[0]->normal * wv + a[1]->normal * wu + a[2]->normal * ww;
                            const glm::vec3 n1 = b[0]->normal * wv + b[1]->normal * wu + b[2]->normal * ww;
                            if (glm::dot(n0, n0) < 1e-8f || glm::dot(n1, n1) < 1e-8f)
                                continue;
                            const float c = glm::clamp(glm::dot(glm::normalize(n0), glm::normalize(n1)), -1.0f, 1.0f);
                            farShade = std::max(farShade, glm::degrees(std::acos(c)));
                        }
                }
                std::printf("    longest edge %.2f m; across the triangles, past 2.5 m the shading turns up to %.1f deg\n", double(longest),
                            double(farShade));
                std::printf("    hit at (%.2f %.2f %.2f), pushed in %.0f cm\n", double(at.x), double(at.y), double(at.z), double(most * 100));
                for (int r = 0; r < 7; ++r)
                    std::printf("    within %4.1f m: %6d vertices, moved up to %5.1f cm, normals turned up to %5.1f deg, %5d repainted\n",
                                double(r < 6 ? rings[r] : 99.0f), count[r], double(moved[r] * 100), double(turned[r]), marked[r]);
                float farMove = 0.0f, farTurn = 0.0f;
                int farMarked = 0;
                // (2.5 m: a hard corner hit, half a metre deep, bends the rail it's on about 3 cm two metres back:
                // the real metal giving. Past that the car is as built.)
                for (int r = 5; r < 7; ++r) { // beyond 2.5 m from the corner
                    farMove = std::max(farMove, moved[r]);
                    farTurn = std::max(farTurn, turned[r]);
                    farMarked += marked[r];
                }
                check(most > 0.03f, "the corner is pushed in (m)", most);
                check(farMove < 0.012f, "beyond 2.5 m of the corner the body keeps its shape (m moved at most)", farMove);
                check(std::max(farTurn, farShade) < 2.0f, "and its shine: normals turned at most, at the corners or across the triangles (deg)",
                      std::max(farTurn, farShade));
                check(farMarked == 0, "and its paint: no scrapes or smashed lamps there (vertices)", farMarked);
            }
        }
        redline::setMeshUploader(nullptr);
    }

    // A second knock re-bends only the metal it touched (vvslov's 12-26 drive log: 132-189 ms "car damage: bend"
    // stalls in pile-ups, every crash redoing the whole body), and comes out the same as bending it all again.
    std::printf("\nA knock on a crashed car re-bends only where it hit\n");
    {
        KeepingUploader uploader;
        redline::setMeshUploader(&uploader);
        std::vector<CarModelData> game = models();
        game[0] = buildCarModel(carCatalogue()[0], true);
        {
            Site site(game);
            Car* car = wallCrash(site, 0, 40.0f);
            site.cars->finishCrashes();
            DamageView view(game, site.cars->crashes());
            std::vector<redline::MeshInstance> out;
            const glm::vec4 paint(0.5f, 0.5f, 0.5f, 0.0f);
            const glm::vec3 eye = car->current.position + glm::vec3(0, 2, 6);
            drawCut(view, *car, paint, eye, 0.5f, out);
            view.endFrame();
            view.finishCuts(); // (the near body cut again fine at the first hit: bent again from that)
            out.clear();
            drawCut(view, *car, paint, eye, 1.0f, out);
            view.endFrame();
            const float fullMs = view.lastBendMs();
            // Backed into at 20 km/h from behind.
            const glm::vec3 back = car->current.position - car->current.rotation * glm::vec3(0, 0, carCatalogue()[0].length * 0.5f + carCatalogue()[1].length * 0.5f + 1.2f);
            Car* other = site.cars->spawn(1, 3, back + glm::vec3(0, 0.05f, 0), 1.5707963f);
            site.steps(nullptr, 10);
            site.launch(other, car->current.rotation * glm::vec3(0, 0, 20.0f / 3.6f));
            site.steps(nullptr, 60);
            site.cars->finishCrashes();
            out.clear();
            drawCut(view, *car, paint, eye, 2.0f, out);
            view.endFrame();
            const float partMs = view.lastBendMs();
            const size_t partRedone = view.lastBendRedone(), partAll = view.lastBendVertices();
            const auto* bentPart = out.empty() || !out[0].mesh ? nullptr : dynamic_cast<const KeepingGpu*>(out[0].mesh->gpu());
            // The same car bent from scratch.
            DamageView fresh(game, site.cars->crashes());
            std::vector<redline::MeshInstance> out2;
            drawCut(fresh, *car, paint, eye, 1.5f, out2);
            fresh.endFrame();
            fresh.finishCuts();
            out2.clear();
            drawCut(fresh, *car, paint, eye, 2.0f, out2);
            fresh.endFrame();
            const auto* bentAll = out2.empty() || !out2[0].mesh ? nullptr : dynamic_cast<const KeepingGpu*>(out2[0].mesh->gpu());
            float worst = bentPart && bentAll && bentPart->vertices.size() == bentAll->vertices.size() ? 0.0f : 1e9f;
            if (worst == 0.0f)
                for (size_t i = 0; i < bentAll->vertices.size(); ++i)
                    worst = std::max(worst, glm::length(bentPart->vertices[i].position - bentAll->vertices[i].position));
            std::printf("    first bend %.1f ms, the knock's %.1f ms (%zu of %zu vertices worked out again), from scratch %.1f ms\n",
                        double(fullMs), double(partMs), partRedone, partAll, double(fresh.lastBendMs()));
            check(worst < 1e-4f, "the knock's re-bend matches bending the whole car again (m off at most)", worst);
            // (Counted, not timed: on a shared CI machine half a millisecond either way is noise.)
            check(partAll > 0 && partRedone * 10 < partAll * 8, "and works out under 80% of the vertices again (share)",
                  partAll ? double(partRedone) / double(partAll) : 1.0);
        }
        redline::setMeshUploader(nullptr);
    }

    std::printf("%-26s %9s %9s %8s %8s %6s %6s %9s %8s\n", "car (56 km/h wall)", "crush cm", "cabin cm", "engine", "wheels",
                "loose", "off", "job ms", "substeps");
    const auto& cat = carCatalogue();
    for (size_t m = 0; m < cat.size(); ++m) {
        const std::string name = cat[m].make + " " + cat[m].model;
        if (cat[m].slug == "reserved" || (only && name.find(only) == std::string::npos))
            continue; // (a placeholder holds a number for a model not in yet: NewSetCars.h addSmallVehicles)
        Site site;
        Car* car = wallCrash(site, int(m), 56.0f);
        site.cars->finishCrashes();
        if (!car->crash) {
            check(false, name + ": the crash made a soft body", 0);
            continue;
        }
        const CarCrash& c = *car->crash;
        const float crush = noseCrush(c), cabin = cabinDistortion(c);
        if (std::getenv("REDLINE_CRASH_DEBUG"))
            for (size_t i = 0; i < c.structure().lattice.nodes.size(); ++i) {
                const Node& n = c.structure().lattice.nodes[i];
                const glm::vec3 p = c.view().pos[i];
                std::printf("node %3zu part %2d rest (%5.2f %5.2f %5.2f) now (%5.2f %5.2f %5.2f)\n", i, int(n.part), n.rest.x,
                            n.rest.y, n.rest.z, p.x, p.y, p.z);
            }
        int wheelsOn = 0;
        for (int w = 0; w < 4; ++w)
            wheelsOn += car->vehicle->wheelDetached(w) ? 0 : 1;
        std::printf("%-26s %9.1f %9.1f %8.2f %8d %6d %6d %9.2f %8d\n", name.c_str(), double(crush * 100.0f),
                    double(cabin * 100.0f), double(c.engineHealth), wheelsOn, partsIn(c, PartState::Loose),
                    partsIn(c, PartState::Gone), double(c.lastJobMs), c.lastSubsteps);
        // (A box truck, a mover or a loader is a truck whatever its paint: vvslov's heavy trucks are heavyPack.)
        const bool heavy = heavyLivery(cat[m].livery) || cat[m].heavyPack;
        if (cat[m].powersport) {
            // A quad, the trike or the side-by-side: a bumper, a rack and a tube frame up front, no cabin round the rider
            // (who is thrown off: Simulation's crash ejection). The frame bends back a hand's width or more.
            check(crush > 0.08f && crush < 0.7f, name + ": 56 km/h into a wall bends the front 8-70 cm", crush);
            check(cabin < 0.3f, name + ": the frame under the seat mostly holds", cabin);
        } else if (heavy) {
            check(crush > 0.06f && crush < 1.6f, name + ": 56 km/h into a wall folds the front (heavy truck)", crush);
            check(cabin < 0.3f, name + ": the cab mostly holds", cabin);
        } else {
            // GTA-style, not a lab crash test: a deep dent where it hit, the car still reads as itself.
            check(crush > 0.18f && crush < 0.7f, name + ": 56 km/h into a wall dents the front 18-70 cm", crush);
            check(cabin < 0.12f, name + ": the cabin holds its shape", cabin);
        }
        std::printf("    %-22s cabin intrusion %.0f cm, radiator leak %.2f, gearbox %.2f, shafts %s%s, steering %.2f\n", "",
                    double(c.cabinIntrusion * 100.0f), double(c.coolantLeak), double(c.gearbox), c.axleBroken[0] ? "F" : "-",
                    c.axleBroken[1] ? "R" : "-", double(c.steering));
        // (A cab-over truck, or a sweeper with its engine behind the cab, can fold its bumper and the front of the
        // cab back 20 cm and leave the engine untouched under it. A medium truck's long nose, 1.1 m from bumper to
        // block on the G-550 Bluewater, takes up to 25 cm on its bumper, grille and radiator: then the radiator has to
        // be the thing that's hurt.)
        // A machine whose cab rides on a moving part (an excavator's turning house, a wheel loader's front frame:
        // CarDesign::seatOn) carries its engine at the back, behind the cab and over the counterweight, so a wall
        // in front folds the boom, blade and cab and leaves the engine alone, as on the real ones.
        const bool engineAtBack = heavy && !cat[m].seatOn.empty();
        const bool stiffFront = engineAtBack || (heavy && (crush < 0.2f || (crush < 0.25f && c.coolantLeak > 0.05f)));
        check(c.engineHealth < 0.95f || stiffFront, name + ": the engine is hurt (or a stiff truck front barely folded)", c.engineHealth);
        check(car->damage > 0.2f, name + ": the car counts as damaged", car->damage);
    }

    std::printf("\nOther crashes (Hoshida-class sedan unless said):\n");
    // A nudge: barely a mark.
    {
        Site site;
        Car* car = wallCrash(site, 0, 14.0f);
        site.cars->finishCrashes();
        const float crush = car->crash ? noseCrush(*car->crash) : 0.0f;
        check(crush < 0.08f, "14 km/h into a wall: a few cm at most", crush);
        check(!car->crash || partsIn(*car->crash, PartState::Gone) == 0, "14 km/h: nothing falls off", 0);
    }
    // Determinism: the same crash twice gives the same lattice, bit for bit.
    {
        uint64_t h[2];
        for (int k = 0; k < 2; ++k) {
            Site site;
            Car* car = wallCrash(site, 0, 56.0f);
            site.cars->finishCrashes();
            h[k] = car->crash ? hashOf(*car->crash) : 0;
        }
        check(h[0] == h[1] && h[0] != 0, "the same crash twice: identical result", double(h[0] == h[1]));
    }
    // Motorway speed: the engine dies, it catches fire, the hood pops.
    {
        Site site;
        Car* car = wallCrash(site, 0, 110.0f);
        site.cars->finishCrashes();
        const CarCrash& c = *car->crash;
        const auto ignitions = site.cars->crashes().takeIgnitions();
        std::printf("  110 km/h: crush %.0f cm, cabin %.0f cm, engine %.2f, loose %d, off %d, fire %d\n",
                    double(noseCrush(c) * 100), double(cabinDistortion(c) * 100), double(c.engineHealth),
                    partsIn(c, PartState::Loose), partsIn(c, PartState::Gone), int(ignitions.size()));
        check(c.engineHealth < 0.2f, "110 km/h: the engine is wrecked", c.engineHealth);
        check(car->vehicle->enginePower() < 0.45f, "110 km/h: it has lost most of its power", car->vehicle->enginePower());
        check(!ignitions.empty(), "110 km/h: a wrecked engine catches fire", double(ignitions.size()));
        check(partsIn(c, PartState::Loose) + partsIn(c, PartState::Gone) >= 1, "110 km/h: a panel pops or comes off",
              partsIn(c, PartState::Loose) + partsIn(c, PartState::Gone));
        std::printf("  110 km/h drivetrain: gearbox %.2f (top gear %d), shafts %s%s, steering %.2f, cabin intrusion %.0f cm\n",
                    double(c.gearbox), car->vehicle->drivetrainDamage().topGear, c.axleBroken[0] ? "F" : "-",
                    c.axleBroken[1] ? "R" : "-", double(c.steering), double(c.cabinIntrusion * 100.0f));
        check(c.gearbox < 0.85f || c.axleBroken[0] || c.steering < 0.9f, "110 km/h: the hit reaches the drivetrain or steering",
              c.gearbox);
    }
    // Side into a lamp post at 32 km/h (the classic side-pole test): it wraps round the post.
    {
        Site site;
        // Facing +Z, its left side (+X) toward the post at x = -100.
        Car* car = site.cars->spawn(0, 1, {-100.0f - 1.6f, 0.05f, 0.0f}, 0.0f);
        site.steps(car, 20);
        site.launch(car, {32.0f / 3.6f, 0.0f, 0.0f});
        site.steps(car, 50);
        site.cars->finishCrashes();
        float intrusion = 0.0f, far = 0.0f;
        if (car->crash) {
            const CarCrash& c = *car->crash;
            const CarStructure& st = c.structure();
            for (size_t i = 0; i < st.lattice.nodes.size(); ++i) {
                const Node& n = st.lattice.nodes[i];
                if (n.part >= 0 || n.rest.x < 0.3f)
                    continue;
                const float in = n.rest.x - c.view().pos[i].x;
                if (std::abs(n.rest.z) < 0.6f)
                    intrusion = std::max(intrusion, in);
                else if (std::abs(n.rest.z) > 1.6f)
                    far = std::max(far, in);
            }
        }
        if (car->crash)
            for (size_t p = 0; p < car->crash->view().parts.size(); ++p)
                std::printf("    %s: %d\n", partName(car->crash->structure().parts[p].kind), int(car->crash->view().parts[p]));
        std::printf("  side pole: intrusion %.0f cm at the post, %.0f cm at the ends\n", double(intrusion * 100), double(far * 100));
        check(intrusion > 0.1f && intrusion < 0.6f, "side pole at 32 km/h: 10-60 cm into the side (a deep dent, the car still whole)", intrusion);
        check(far < intrusion * 0.7f, "side pole: deepest at the post (it wraps)", far);
    }
    // Car into car, head on, 50 km/h each.
    {
        Site site;
        Car* a = site.cars->spawn(0, 1, {-40.0f, 0.05f, 20.0f}, 1.5707963f);
        Car* b = site.cars->spawn(3, 2, {-40.0f + 6.5f, 0.05f, 20.0f}, -1.5707963f);
        site.steps(a, 20);
        site.launch(a, {50.0f / 3.6f, 0, 0});
        site.launch(b, {-50.0f / 3.6f, 0, 0});
        site.steps(a, 50);
        site.cars->finishCrashes();
        const float ca = a->crash ? noseCrush(*a->crash) : 0.0f, cb = b->crash ? noseCrush(*b->crash) : 0.0f;
        std::printf("  head-on at 50 + 50 km/h: %s %.0f cm, %s %.0f cm\n", cat[0].model.c_str(), double(ca * 100),
                    cat[3].model.c_str(), double(cb * 100));
        check(ca > 0.25f && cb > 0.15f, "head-on: both fronts fold", std::min(ca, cb));
    }
    // Upside down from 1.6 m: the roof caves in.
    {
        Site site;
        Car* car = site.cars->spawn(0, 1, {-200.0f, 1.6f + cat[0].roofHeight, 0.0f}, 0.0f);
        car->vehicle->teleport({-200.0f, 1.6f + cat[0].roofHeight, 0.0f}, glm::angleAxis(3.14159265f, glm::vec3(0, 0, 1)));
        site.steps(car, 90);
        site.cars->finishCrashes();
        float roof = 0.0f;
        if (car->crash) {
            const CarCrash& c = *car->crash;
            const CarStructure& st = c.structure();
            for (size_t i = 0; i < st.lattice.nodes.size(); ++i) {
                const Node& n = st.lattice.nodes[i];
                if (n.part < 0 && n.rest.y > cat[0].roofHeight - 0.15f)
                    roof = std::max(roof, n.rest.y - c.view().pos[i].y);
            }
        }
        std::printf("  dropped on its roof from 1.6 m: roof down %.0f cm\n", double(roof * 100));
        check(roof > 0.04f && roof < 0.5f, "roof landing: the roof is crushed, not flattened", roof);
    }
    momentumChecks();
    // Clipping a front wheel at 70 km/h: the wheel is knocked out of line or torn off, and the car pulls.
    {
        Site site;
        const float half = cat[0].length * 0.5f;
        // Offset so only the left front corner meets the wall's end (the wall spans z = -24..24: kWallHalfLength;
        // at 20 m, from when it was shorter, this had become a full frontal hit that leaves the wheels in line).
        Car* car = site.cars->spawn(0, 1, {-2.5f - half, 0.05f, kWallHalfLength + 0.55f}, 1.5707963f);
        site.steps(car, 20);
        // (Where each hit landed, its reach and the wheels' distance from it, in the log: CI's car packs differ.)
        const bool debugWas = std::getenv("REDLINE_CRASH_DEBUG") != nullptr;
        setDebug(true);
        site.launch(car, {70.0f / 3.6f, 0, 0});
        site.steps(car, 60);
        site.cars->finishCrashes();
        setDebug(debugWas);
        float worstToe = 0.0f, worstMove = 0.0f;
        int off = 0;
        if (car->crash) // (always: see above)
            for (int w = 0; w < 4; ++w) {
                const WheelDef& wd = car->crash->structure().wheels[size_t(w)];
                const auto& n = car->crash->structure().lattice.nodes;
                std::printf("    wheel %d hub rest (%.2f %.2f %.2f) now (%.2f %.2f %.2f) knuckle now (%.2f %.2f %.2f)\n", w,
                            n[wd.hub].rest.x, n[wd.hub].rest.y, n[wd.hub].rest.z, car->crash->view().pos[wd.hub].x,
                            car->crash->view().pos[wd.hub].y, car->crash->view().pos[wd.hub].z,
                            car->crash->view().pos[wd.knuckle].x, car->crash->view().pos[wd.knuckle].y,
                            car->crash->view().pos[wd.knuckle].z);
            }
        if (car->crash)
            for (int w = 0; w < 4; ++w) {
                const WheelDamage& wd = car->crash->view().wheels[size_t(w)];
                off += wd.off ? 1 : 0;
                worstToe = std::max(worstToe, glm::degrees(glm::angle(wd.tilt)));
                worstMove = std::max(worstMove, glm::length(wd.offset));
            }
        std::printf("  front corner at 70 km/h: %d wheel(s) off, worst tilt %.1f deg, worst shift %.0f cm\n", off,
                    double(worstToe), double(worstMove * 100));
        check(off > 0 || worstToe > 2.0f || worstMove > 0.04f, "corner hit: a wheel knocked out of line or off",
              double(off) + worstToe);
        // Drive it straight on: a bent wheel pulls the car.
        // The same drive on an undamaged car, for comparison.
        // A front-driver with its front corner bent this far snaps that half-shaft: no drive, so both cars
        // are rolled along at 40 km/h and kept on a light throttle.
        if (car->crash)
            std::printf("  drive shafts after the corner hit: front %s, rear %s\n", car->crash->axleBroken[0] ? "snapped" : "ok",
                        car->crash->axleBroken[1] ? "snapped" : "ok");
        check(!car->crash || worstToe < 12.0f || car->crash->axleBroken[0],
              "corner hit: a wheel bent past 12 degrees snaps its half-shaft", worstToe);
        float baseline = 0.0f;
        {
            Car* fresh = site.cars->spawn(0, 1, {-200.0f, 0.05f, 250.0f}, 1.5707963f);
            site.step(fresh);
            site.launch(fresh, {40.0f / 3.6f, 0, 0});
            DriverInput in;
            in.throttle = 0.5f;
            fresh->controls.setRunning(true); // driven with the engine running (an engine that's off gives no power)
            const float z0 = fresh->current.position.z;
            for (int i = 0; i < 240; ++i) {
                site.cars->beforePhysics(fresh, in, kStep);
                site.world.step(kStep);
                site.cars->afterPhysics(kStep);
            }
            baseline = std::abs(fresh->current.position.z - z0);
            std::printf("  an undamaged car driven straight for 4 s: %.2f m off line\n", double(baseline));
        }
        if (off == 0 && worstToe > 1.0f) {
            car->vehicle->teleport({-200.0f, 0.05f, 150.0f}, glm::angleAxis(1.5707963f, glm::vec3(0, 1, 0)));
            DriverInput in;
            in.throttle = 0.5f;
            car->controls.setRunning(true); // the driver restarts it after the crash
            site.step(car);
            site.launch(car, {40.0f / 3.6f, 0, 0});
            const float z0 = car->current.position.z;
            for (int i = 0; i < 240; ++i) {
                site.cars->beforePhysics(car, in, kStep);
                site.world.step(kStep);
                site.cars->afterPhysics(kStep);
                if (std::getenv("REDLINE_CRASH_DEBUG") && i % 30 == 0)
                    std::printf("    t %.1f pos (%.1f %.1f %.1f) v (%.1f %.1f %.1f) wheels on ground %d\n", i / 60.0,
                                car->current.position.x, car->current.position.y, car->current.position.z,
                                car->vehicle->state().velocity.x, car->vehicle->state().velocity.y,
                                car->vehicle->state().velocity.z, car->vehicle->state().wheelsOnGround);
            }
            const float drift = std::abs(car->current.position.z - z0);
            std::printf("  driven straight for 4 s afterwards: %.1f m off line\n", double(drift));
            check(drift > baseline + 0.1f, "a bent wheel makes it pull to one side", drift);
        }
    }
    // Cabin stiffness (the handling file's cabin_strength): a weaker safety cell lets the footwell in.
    {
        float intrusion[2] = {0.0f, 0.0f};
        const float strengths[2] = {1.0f, 0.3f};
        for (int k = 0; k < 2; ++k) {
            editableModels()[0].cabinStrength = strengths[k];
            Site site;
            Car* car = wallCrash(site, 0, 90.0f);
            site.cars->finishCrashes();
            intrusion[k] = car->crash ? car->crash->cabinIntrusion : 0.0f;
        }
        editableModels()[0].cabinStrength = 1.0f;
        std::printf("  90 km/h wall: cabin intrusion %.0f cm as built, %.0f cm with cabin_strength 0.3\n",
                    double(intrusion[0] * 100.0f), double(intrusion[1] * 100.0f));
        check(intrusion[0] < 0.15f, "90 km/h: the safety cell holds (under 15 cm intrusion)", intrusion[0]);
        check(intrusion[1] > intrusion[0] + 0.02f, "a weaker cabin_strength lets more of the cabin in", intrusion[1]);
    }
    // A split radiator: coolant runs out, the engine overheats and loses power, then seizes.
    {
        Site site;
        Car* car = wallCrash(site, 0, 56.0f);
        site.cars->finishCrashes();
        car->vehicle->teleport({-200.0f, 0.05f, -200.0f}, glm::angleAxis(1.5707963f, glm::vec3(0, 1, 0)));
        const CarCrash& c = *car->crash;
        const float power0 = car->vehicle->enginePower();
        float hotAt = -1.0f, seizedAt = -1.0f, hotPower = 1.0f;
        DriverInput in;
        in.throttle = 0.7f;
        in.steer = 1.0f; // round and round on the test pad
        car->controls.setRunning(true); // the driver restarts it after the crash
        for (int i = 0; i < 60 * 300 && seizedAt < 0.0f; ++i) {
            site.cars->beforePhysics(car, in, kStep);
            site.world.step(kStep);
            site.cars->afterPhysics(kStep);
            const float t = float(i) / 60.0f;
            if (hotAt < 0.0f && c.heat > 1.0f)
                hotAt = t;
            if (hotAt >= 0.0f && t < hotAt + 10.0f)
                hotPower = car->vehicle->enginePower();
            if (c.seized)
                seizedAt = t;
        }
        std::printf("  radiator split at 56 km/h (leak %.2f), then driven: coolant %.2f, overheating after %.0f s, power %.2f -> %.2f, "
                    "seized after %.0f s\n",
                    double(c.coolantLeak), double(c.coolant), double(hotAt), double(power0), double(hotPower), double(seizedAt));
        check(c.coolantLeak > 0.0f, "56 km/h: the radiator splits", c.coolantLeak);
        check(hotAt > 20.0f && hotAt < 200.0f, "without coolant it overheats after a while of driving", hotAt);
        check(hotPower < power0 * 0.95f, "an overheating engine loses power", hotPower);
        check(seizedAt > hotAt && car->vehicle->enginePower() == 0.0f, "kept going, it seizes and dies", seizedAt);
    }
    // The drivetrain itself: broken shafts, stripped gears, and the damage surviving a handling reload.
    {
        Site site;
        auto drive = [&](Car* car, float seconds) {
            holdPedals(site, car, 1.0f, 0.0f, seconds);
            return car->vehicle->state().forwardSpeed;
        };
        Car* fresh = site.cars->spawn(0, 1, {-200.0f, 0.05f, -300.0f}, 1.5707963f);
        // 20 s: long enough that the fresh car is well past what second gear can reach.
        const float freshSpeed = drive(fresh, 20.0f);
        Car* shaft = site.cars->spawn(0, 1, {-200.0f, 0.05f, -250.0f}, 1.5707963f);
        DrivetrainDamage d;
        d.axleBroken[0] = true; // a front-driver's half-shafts
        shaft->vehicle->setDrivetrainDamage(d);
        const float shaftSpeed = drive(shaft, 3.0f);
        std::printf("  full throttle: fresh %.0f km/h after 20 s; front shafts snapped %.1f km/h after 3 s at %.0f rpm\n",
                    double(freshSpeed * 3.6f), double(shaftSpeed * 3.6f), double(shaft->vehicle->state().rpm));
        check(std::abs(shaftSpeed) < 1.0f && shaft->vehicle->driveLost(), "snapped drive shafts: the engine revs, the car doesn't go",
              shaftSpeed);
        Car* awd = site.cars->spawn(3, 1, {-200.0f, 0.05f, -200.0f}, 1.5707963f);
        DrivetrainDamage half;
        half.axleBroken[1] = true;
        awd->vehicle->setDrivetrainDamage(half);
        const float awdSpeed = drive(awd, 4.0f);
        check(awdSpeed > 5.0f && !awd->vehicle->driveLost(), "all-wheel drive with the rear shaft gone still drives on the front",
              awdSpeed);
        Car* box = site.cars->spawn(0, 1, {-200.0f, 0.05f, -150.0f}, 1.5707963f);
        DrivetrainDamage gears;
        gears.topGear = 2;
        box->vehicle->setDrivetrainDamage(gears);
        box->vehicle->retune(models()[0].physics); // a handling reload mid-drive keeps the damage
        const float boxSpeed = drive(box, 20.0f);
        std::printf("  gearbox stuck in the low two: %.0f km/h after 20 s, gear %d, %.0f rpm\n", double(boxSpeed * 3.6f),
                    box->vehicle->state().gear, double(box->vehicle->state().rpm));
        check(box->vehicle->state().gear <= 2 && boxSpeed < freshSpeed * 0.9f,
              "stripped gears: it tops out in 2nd, slower (kept through a handling reload)", boxSpeed);
    }
    // A loose hood at 100 km/h: the wind flips it up.
    {
        Site site;
        Car* car = wallCrash(site, 0, 70.0f);
        site.cars->finishCrashes();
        CarCrash& c = *car->crash;
        int hood = -1;
        for (size_t p = 0; p < c.structure().parts.size(); ++p)
            if (c.structure().parts[p].kind == PartKind::Hood)
                hood = int(p);
        std::printf("  70 km/h: hood %s\n", c.view().parts[size_t(hood)] == PartState::Shut ? "still shut" :
                                             c.view().parts[size_t(hood)] == PartState::Loose ? "popped" : "off");
        if (c.view().parts[size_t(hood)] == PartState::Loose) {
            // (Within the crash system's swing range of its focus, the site's middle: loose panels swing only
            // near the player. Out at -300, -200 the wind never reached it, and the check only passed when the
            // crash itself had thrown the hood past 25 degrees.) Heading +Z, clear of the wall and the post.
            car->vehicle->teleport({-40.0f, 0.3f, -30.0f}, glm::angleAxis(0.0f, glm::vec3(0, 1, 0)));
            site.steps(car, 2);
            for (int i = 0; i < 90; ++i) {
                site.launch(car, car->current.rotation * glm::vec3(0, 0, 100.0f / 3.6f));
                site.step(car);
            }
            site.cars->finishCrashes();
            const glm::mat3 r = c.view().partRot[size_t(hood)];
            const float angle = glm::degrees(std::acos(std::clamp(r[1][1], -1.0f, 1.0f)));
            const bool gone = c.view().parts[size_t(hood)] == PartState::Gone;
            std::printf("  ...then 1.5 s at 100 km/h: hood %s, open %.0f deg\n", gone ? "blown off" : "on", double(angle));
            check(gone || angle > 25.0f, "a popped hood flies up at speed", gone ? 90.0 : angle);
        }
    }
    // The car's own fuel tank and engine going up.
    {
        Site site;
        Car* car = site.cars->spawn(0, 1, {-250.0f, 0.05f, 80.0f}, 0.0f);
        site.steps(car, 20);
        site.cars->crashes().blast(*car, car->current.position, 9.0f, 16.0f, true);
        site.steps(car, 30);
        site.cars->finishCrashes();
        const int gone = car->crash ? partsIn(*car->crash, PartState::Gone) : 0;
        std::printf("  exploded: %d panels blown off, %zu pieces on the ground\n", gone, site.cars->crashes().debris().size());
        check(gone >= 3, "an exploding car blows its panels off", gone);
    }
    // A street of cars going up: every piece that comes off stays lying there while anyone can see it
    // (vvslov's 12-24 playtest: only 48 pieces were kept in the whole world, so blowing up a pile of
    // cars made the oldest vanish in plain view). Out of sight, the oldest past the budget go.
    {
        Site site;
        std::vector<Car*> row;
        for (int i = 0; i < 14; ++i)
            row.push_back(site.cars->spawn(i % 3, uint32_t(i), {-260.0f + float(i % 7) * 6.0f, 0.05f, 140.0f + float(i / 7) * 9.0f}, 0.0f));
        site.steps(row.front(), 20);
        for (Car* c : row)
            site.cars->crashes().blast(*c, c->current.position, 9.0f, 16.0f, true);
        site.steps(row.front(), 90);
        site.cars->finishCrashes();
        size_t blownOff = 0;
        for (Car* c : row)
            blownOff += c->crash ? size_t(partsIn(*c->crash, PartState::Gone)) : 0;
        const size_t lying = site.cars->crashes().debris().size();
        std::printf("  %zu cars blown up: %zu panels off, %zu pieces lying about (panels and wheels)\n", row.size(), blownOff, lying);
        check(blownOff > 48, "a street of exploding cars throws more than the old 48-piece budget", double(blownOff));
        check(lying >= blownOff, "... and every panel that came off is still there, in view", double(lying));
        float lowest = 1e9f;
        for (const softbody::Debris& d : site.cars->crashes().debris())
            lowest = std::min(lowest, d.current.position.y);
        check(lowest > -1.0f, "... lying on the ground, not through it (lowest, m)", lowest);
        // The camera turns its back on the street, far away: the budget holds again.
        site.cars->crashes().setView({-230.0f, 2.0f, 400.0f}, {0.0f, 0.0f, 1.0f});
        site.step(row.front());
        const size_t after = site.cars->crashes().debris().size();
        check(after <= size_t(softbody::CrashSystem::kMaxDebris), "out of sight, the oldest past the budget are tidied away", double(after));
        site.cars->crashes().setView({-230.0f, 2.0f, 120.0f}, {0.0f, 0.0f, 1.0f});
        check(site.cars->crashes().inSight({-230.0f, 0.5f, 160.0f}) && !site.cars->crashes().inSight({-230.0f, 0.5f, 60.0f}),
              "a piece ahead of the camera counts as seen, one well behind it doesn't", 1.0);
    }
    // The small stuff: a hard hit sprays glass, lamp lens and trim over the road, along the way the car
    // was going but never on through the wall; an exploding car showers it all round. It lies where it lands.
    {
        Site site;
        Car* car = wallCrash(site, 0, 70.0f);
        site.steps(car, 300);
        const auto& sh = site.cars->crashes().shards();
        size_t lenses = 0, glass = 0, resting = 0, through = 0, onRoad = 0;
        for (const softbody::Shard& s : sh) {
            lenses += s.kind == softbody::ShardKind::HeadLens || s.kind == softbody::ShardKind::Amber ? 1 : 0;
            glass += s.kind == softbody::ShardKind::Glass ? 1 : 0;
            resting += s.resting ? 1 : 0;
            through += s.position.x > 0.5f ? 1 : 0; // past the wall's face
            onRoad += s.resting && std::abs(s.position.y) < 0.05f ? 1 : 0;
        }
        std::printf("  70 km/h into the wall: %zu bits (%zu headlamp lens, %zu glass), %zu lying still, %zu through the wall\n", sh.size(), lenses,
                    glass, resting, through);
        check(sh.size() >= 40 && lenses >= 5, "a hard hit nose first sprays lamp lens and bits over the road", double(sh.size()));
        check(through == 0, "... none of it flies on through the wall", double(through));
        check(resting == sh.size() && onRoad == sh.size(), "... and five seconds later it all lies still on the road (bits on it)", double(onRoad));
        Site site2;
        Car* boom = site2.cars->spawn(0, 1, {-250.0f, 0.05f, 80.0f}, 0.0f);
        site2.steps(boom, 20);
        site2.cars->crashes().blast(*boom, boom->current.position, 9.0f, 16.0f, true);
        site2.steps(boom, 60);
        float far = 0.0f;
        for (const softbody::Shard& s : site2.cars->crashes().shards())
            far = std::max(far, glm::length(glm::vec2(s.position.x - boom->current.position.x, s.position.z - boom->current.position.z)));
        std::printf("  an exploding car: %zu bits, the furthest %.1f m off\n", site2.cars->crashes().shards().size(), double(far));
        check(site2.cars->crashes().shards().size() >= 250 && far > 6.0f && far < 60.0f, "an exploding car showers glass and bits all round (bits)",
              double(site2.cars->crashes().shards().size()));
    }
    // The blast's own burning pieces (fx, looks only): they land on the ground under a blast however high
    // it is, and stay lying there once its smoke has cleared. (A car flung up by the blast before it went up
    // 20 m in the air: the ground was looked for only 8 m down, and its pieces hung in the sky.)
    {
        CountingUploader uploader; // (the fx makes its meshes at start: no renderer here)
        redline::setMeshUploader(&uploader);
        sandbox::fx::ExplosionFx fx;
        fx.add({0.0f, 20.0f, 0.0f}, 8.0f, 12.0f, 0.0f, 0.0f);
        float highest = -1e9f;
        for (const auto& b : fx.blasts())
            for (const auto& d : b.debris)
                highest = std::max(highest, sandbox::fx::ExplosionFx::debrisAt(b, d, 8.0f).y);
        check(highest < 0.5f, "a blast 20 m up: its pieces come down to the ground (highest after 8 s, m)", highest);
        fx.step(sandbox::fx::ExplosionFx::kLife + 1.0f);
        check(fx.active() == 0 && fx.lying() >= 7, "... and lie there once its smoke has gone (pieces)", double(fx.lying()));
        sandbox::fx::ExplosionFx sky;
        sky.add({0.0f, 40.0f, 0.0f}, 8.0f, 12.0f, 40.0f - 300.0f, 0.0f); // nothing under it
        sky.step(sandbox::fx::ExplosionFx::kLife + 1.0f);
        check(sky.lying() == 0, "with no ground under it they fall out of sight, none left hanging", double(sky.lying()));
        // A car going up throws its own torn panels, glass and trim (the car damage), not stand-in pieces: they
        // lay round every wreck as plain dark boxes (vvslov's 12-26 dev room blasts).
        sandbox::fx::ExplosionFx car;
        car.add({0.0f, 1.0f, 0.0f}, 9.0f, 16.0f, 0.0f, 0.0f, true);
        size_t thrown = 0;
        for (const auto& b : car.blasts())
            thrown += b.debris.size();
        car.step(sandbox::fx::ExplosionFx::kLife + 1.0f);
        check(thrown == 0 && car.lying() == 0, "a car going up throws no stand-in pieces of its own (pieces)", double(thrown + car.lying()));
    }
    redline::setMeshUploader(nullptr);
    // Bullets into the tank: it leaks.
    {
        Site site;
        Car* car = site.cars->spawn(0, 1, {-150.0f, 0.05f, -80.0f}, 0.0f);
        site.steps(car, 20);
        const CarStructure& st = site.cars->crashes().structure(0);
        site.cars->bulletHit(*car, st.lattice.nodes[st.tank].rest + glm::vec3(0.2f, 0.0f, 0.0f));
        site.steps(car, 120);
        check(car->crash && car->crash->leaking() && !car->crash->puddles.empty(), "a shot tank leaks fuel onto the road",
              car->crash ? double(car->crash->puddles.size()) : 0.0);
    }
    // A pile-up (vvslov's playtest: 12 cars dropped in a heap, over and over):
    // no node folds past the cap (no spikes), the heap stops re-crushing once it
    // settles, and leaking fuel lands on the road, not in the air.
    {
        Site site;
        std::vector<Car*> heap;
        const int steps0 = redline::physics::PhysicsWorld::stepsTaken();
        const double secs0 = redline::physics::PhysicsWorld::stepSeconds();
        for (int i = 0; i < 12; ++i) {
            Car* c = site.cars->spawn(i % int(cat.size()), uint32_t(i * 13 + 1),
                                      {-200.0f + std::sin(float(i)) * 1.5f, 3.0f + float(i) * 1.6f, std::cos(float(i)) * 2.0f},
                                      float(i) * 0.5f);
            heap.push_back(c);
            site.steps(nullptr, 15);
        }
        site.steps(nullptr, 300);
        const int solvedAt = site.cars->crashes().crashesSolved();
        site.steps(nullptr, 300);
        const int lateSolves = site.cars->crashes().crashesSolved() - solvedAt;
        float worst = 0.0f;
        int crashed = 0;
        for (Car* c : heap) {
            if (!c->crash)
                continue;
            ++crashed;
            const CarStructure& st = c->crash->structure();
            const DamageSnapshot& v = c->crash->view();
            for (size_t n = 0; n < v.pos.size() && n < st.lattice.nodes.size(); ++n) {
                const int part = st.lattice.nodes[n].part;
                if (part >= 0 && size_t(part) < v.parts.size() && v.parts[size_t(part)] != PartState::Shut)
                    continue; // swinging or gone
                bool wheelNode = false;
                for (const WheelDef& w : st.wheels)
                    wheelNode |= n == w.hub || n == w.knuckle;
                if (wheelNode)
                    continue; // a torn-off wheel's hub goes with it
                worst = std::max(worst, glm::length(v.pos[n] - st.lattice.nodes[n].rest));
            }
        }
        std::printf("  pile-up: physics step %.3f ms on average over %d steps\n",
                    (redline::physics::PhysicsWorld::stepSeconds() - secs0) * 1000.0 /
                        std::max(1, redline::physics::PhysicsWorld::stepsTaken() - steps0),
                    redline::physics::PhysicsWorld::stepsTaken() - steps0);
        std::printf("  pile-up: %d of 12 cars crashed, %d crash solves in the last 5 s, deepest fold %.2f m\n", crashed,
                    lateSolves, double(worst));
        check(crashed >= 6, "pile-up: the heap crumples", crashed);
        check(worst <= CarCrash::kMaxPanelFold + 0.05f, "pile-up: no part folds past the cap (no spikes)", worst);
        check(lateSolves <= 12, "pile-up: once it settles the heap stops re-crushing itself", lateSolves);
        // A shot tank on the heap: any puddle is on the floor (y = 0), never in the air.
        for (Car* c : heap) {
            const CarStructure& st = site.cars->crashes().structure(c->model);
            site.cars->bulletHit(*c, st.lattice.nodes[st.tank].rest + glm::vec3(0.2f, 0.0f, 0.0f));
        }
        site.steps(nullptr, 240);
        float highest = -1.0f;
        int puddles = 0;
        for (Car* c : heap)
            if (c->crash)
                for (const glm::vec3& p : c->crash->puddles) {
                    highest = std::max(highest, p.y);
                    ++puddles;
                }
        std::printf("  pile-up: %d fuel puddles, highest at y %.2f m\n", puddles, double(highest));
        check(puddles > 0 && highest < 0.1f, "pile-up: leaking fuel lies on the road, not in mid-air", highest);
    }
    // Cost: twenty cars crashing in the same step, and a step with loose panels swinging.
    {
        Site site;
        std::vector<Car*> cars;
        // Side by side, each in a lane as wide as itself plus a hand's width (the handed-over trucks are their
        // real 2.5 m and more across, mirrors and all): all well inside the wall (z -24..24).
        float laneZ = -23.0f;
        for (int i = 0; i < 20; ++i) {
            const CarDesign& d = cat[size_t(i % int(cat.size()))];
            const float z = laneZ + d.width * 0.5f + 0.1f;
            laneZ += d.width + 0.2f;
            Car* c = site.cars->spawn(i % int(cat.size()), uint32_t(i), {-12.0f - d.length, 0.05f, z}, 1.5707963f);
            c->aiDriving = true; // coasting, no handbrake
            cars.push_back(c);
        }
        site.steps(nullptr, 20);
        for (Car* c : cars)
            site.launch(c, {60.0f / 3.6f, 0, 0});
        float worstStep = 0.0f, sum = 0.0f;
        int crashedSteps = 0;
        double mainMs = 0.0;
        for (int i = 0; i < 90; ++i) {
            const auto t0 = std::chrono::steady_clock::now();
            site.step(nullptr);
            mainMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            const float w = site.cars->crashes().lastStepWorkMs();
            worstStep = std::max(worstStep, w);
            if (w > 0.0f) {
                sum += w;
                ++crashedSteps;
            }
        }
        std::printf("  20 cars into the wall at 60 km/h: %d crashes solved, worst step %.1f ms of worker time, %.1f ms total;\n"
                    "  whole step (physics + crash jobs, %d worker threads) averaged %.2f ms\n",
                    site.cars->crashes().crashesSolved(), double(worstStep), double(sum),
                    WorkerPool::shared().threads(), mainMs / 90.0);
        for (Car* c : cars)
            if (!c->crash)
                std::printf("  no crash: %s %s at x %.1f, %.1f km/h\n", cat[size_t(c->model)].make.c_str(),
                            cat[size_t(c->model)].model.c_str(), double(c->current.position.x),
                            double(c->vehicle->state().forwardSpeed * 3.6f));
        check(site.cars->crashes().crashesSolved() >= 20, "every car's crash was solved", site.cars->crashes().crashesSolved());
    }

    // Every model, crashed, keeps its own body: the damaged shell and panels the game draws are cut from that
    // model's own light copy, every triangle of it, and nothing else. (vvslov 12-23: crashed new cars turned
    // into another car's body.) The models are the game's own: supercars and heavy trucks read their light copy
    // only when one appears (CarPacks.h), after the damage view has started cutting pieces at start-up.
    // A blast among parked cars (vvslov's 12-26 dev room: 470-1310 ms frames as a blast went off among them): what
    // each frame costs on the car damage side, physics and drawing both.
    {
        std::printf("\nA blast among eight parked cars:\n");
        KeepingUploader uploader;
        redline::setMeshUploader(&uploader);
        std::vector<CarModelData> game = models();
        for (size_t m = 0; m < 8 && m < game.size(); ++m)
            game[m] = buildCarModel(carCatalogue()[m], true);
        Site site(game);
        DamageView view(game, site.cars->crashes());
        std::vector<Car*> ring;
        const glm::vec3 middle{-150.0f, 0.3f, -150.0f};
        for (int i = 0; i < 8; ++i) {
            const float a = float(i) * 0.785398f;
            ring.push_back(site.cars->spawn(i, uint32_t(i), middle + glm::vec3(std::cos(a), 0.0f, std::sin(a)) * 5.0f, a));
        }
        site.steps(ring.front(), 30);
        const glm::vec3 eye = middle + glm::vec3(0.0f, 4.0f, 14.0f);
        auto drawAll = [&] {
            std::vector<redline::MeshInstance> out;
            for (Car* c : ring)
                view.drawBody(*c, c->current.position, c->current.rotation, glm::vec4(0.6f, 0.6f, 0.6f, 0.0f), true, eye, 1.0f, out);
            view.drawDebris(1.0f, eye, site.cars->cars(), {}, out);
            view.endFrame();
        };
        drawAll();
        // The middle one goes up, the rest are caught in it.
        site.cars->crashes().blast(*ring[0], ring[0]->current.position + glm::vec3(0.0f, 0.4f, 0.0f), 9.0f, 16.0f, true);
        for (size_t i = 1; i < ring.size(); ++i)
            site.cars->crashes().blast(*ring[i], ring[0]->current.position + glm::vec3(0.0f, 0.4f, 0.0f), 9.0f, 14.0f, false);
        float worstStep = 0.0f, worstDraw = 0.0f, firstStep = 0.0f;
        std::vector<float> draws; // every frame's, for the next-worst (a shared CI runner stalls one frame now and then)
        for (int f = 0; f < 60; ++f) {
            auto t0 = std::chrono::steady_clock::now();
            site.step(nullptr);
            const float stepMs = float(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
            t0 = std::chrono::steady_clock::now();
            drawAll();
            const float drawMs = float(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
            if (f == 0)
                firstStep = stepMs;
            if (f < 6 || stepMs > 30.0f || drawMs > 30.0f)
                std::printf("    frame %d: step %.1f ms, car damage drawn %.1f ms\n", f, double(stepMs), double(drawMs));
            worstStep = std::max(worstStep, stepMs);
            worstDraw = std::max(worstDraw, drawMs);
            draws.push_back(drawMs);
        }
        site.cars->finishCrashes();
        // Then the frames once the background cuts are in (a third of a second later in the game): the first bends,
        // spread over frames by the bend budget.
        view.finishCuts();
        int shown = 0;
        for (int f = 0; f < 30; ++f) {
            site.step(nullptr);
            const auto t0 = std::chrono::steady_clock::now();
            std::vector<redline::MeshInstance> out;
            int drawn = 0;
            for (Car* c : ring)
                drawn += view.drawBody(*c, c->current.position, c->current.rotation, glm::vec4(0.6f, 0.6f, 0.6f, 0.0f), true, eye, 1.0f + float(f) * 0.05f,
                                       out) ? 1 : 0;
            view.drawDebris(1.0f, eye, site.cars->cars(), {}, out);
            view.endFrame();
            const float drawMs = float(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
            if (f < 4 || drawMs > 30.0f)
                std::printf("    after the cuts, frame %d: %d of 8 drawn damaged, %.1f ms\n", f, drawn, double(drawMs));
            worstDraw = std::max(worstDraw, drawMs);
            draws.push_back(drawMs);
            shown = drawn;
        }
        check(shown == 8, "once cut, every one is drawn damaged", shown);
        int hurt = 0;
        for (Car* c : ring)
            hurt += c->crash ? 1 : 0;
        std::printf("    %d cars damaged; worst step %.1f ms (the first %.1f), worst draw %.1f ms\n", hurt, double(worstStep), double(firstStep),
                    double(worstDraw));
        check(hurt == 8, "every car in the ring is damaged", hurt);
        // One frame over is let by (on Linux CI a different single frame went 95-211 ms in three runs, the rest
        // ~24 ms, with or without the change being tested), so long as it isn't a real freeze.
        std::sort(draws.begin(), draws.end());
        const float nextWorst = draws.size() >= 2 ? draws[draws.size() - 2] : worstDraw;
        check(nextWorst < 60.0f, "no more than one frame spends over 60 ms drawing the damage (ms, the next-worst)", nextWorst);
        check(worstDraw < 300.0f, "and none freezes (ms, the worst)", worstDraw);
        redline::setMeshUploader(nullptr);
    }

    // A handed-over car throws its own doors, hood and trunk lid, window openings and all (DoorCuts.h), not a
    // box-shaped slab cut from its body: the piece a thrown panel is shaped from is exactly its real panel's
    // triangles (the same area: the near body's long triangles are split, never added to or dropped).
    std::printf("\nA handed-over car's thrown panels are its own:\n");
    {
        CountingUploader uploader;
        redline::setMeshUploader(&uploader);
        std::vector<CarModelData> game;
        for (const CarDesign& d : cat)
            game.push_back(buildCarModel(d, true));
        carpacks::attach(&game);
        Site site(game);
        DamageView view(game, site.cars->crashes());
        int cars = 0, panels = 0, own = 0;
        std::string wrong;
        for (size_t m = 0; m < cat.size() && cars < 3; ++m) {
            if (cat[m].hidden || cat[m].slug == "reserved")
                continue;
            if (!doorCutWanted(game[m]))
                continue;
            carpacks::loadNow(int(m));
            if (game[m].body.indices.empty())
                continue;
            std::shared_ptr<const DoorCut> cut;
            for (int i = 0; i < 6000 && !((cut = doorCut(int(m))) && cut->packVersion == game[m].packVersion); ++i) {
                requestDoorCut(int(m), game[m]); // (asked again until taken: one match runs at a time)
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
            if (!cut || cut->packVersion != game[m].packVersion || cut->panel[0].size() * 3 != game[m].body.indices.size())
                continue;
            Car* car = wallCrash(site, int(m), 30.0f);
            site.cars->finishCrashes();
            const glm::vec3 at = car->current.position;
            std::vector<redline::MeshInstance> out;
            for (int tries = 0; tries < 400; ++tries) {
                out.clear();
                const bool drawn = view.drawBody(*car, at, car->current.rotation, glm::vec4(0.5f, 0.5f, 0.5f, 0.0f), true,
                                                 at + glm::vec3(0, 2, 6), 1.0f + float(tries) * 0.01f, out);
                view.endFrame();
                view.finishCuts();
                if (drawn && tries > 2)
                    break;
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
            const CarStructure& st = site.cars->crashes().structure(int(m));
            const redline::MeshData& body = game[m].body;
            const std::string name = cat[m].make + " " + cat[m].model;
            for (size_t p = 0; p < st.parts.size(); ++p) {
                const int kind = int(st.parts[p].kind);
                if (kind < 0 || kind > 5 || cut->part[size_t(kind)] < 0)
                    continue;
                double want = 0.0;
                for (size_t t = 0; t < cut->panel[0].size(); ++t)
                    if (cut->panel[0][t] == kind) {
                        const glm::vec3 a = body.vertices[body.indices[t * 3]].position, b = body.vertices[body.indices[t * 3 + 1]].position,
                                        c = body.vertices[body.indices[t * 3 + 2]].position;
                        want += 0.5 * double(glm::length(glm::cross(b - a, c - a)));
                    }
                const double got = view.pieceArea(int(m), int(p));
                ++panels;
                if (want > 0.0 && std::abs(got - want) <= 0.02 * want)
                    ++own;
                else
                    wrong += "\n    " + name + " panel " + std::to_string(kind) + ": piece " + std::to_string(got) + " m2, its real panel " +
                             std::to_string(want) + " m2";
            }
            std::printf("  %s: %d panels matched so far\n", name.c_str(), own);
            ++cars;
            site.cars->clear();
        }
        check(cars >= 1, "handed-over cars with real panels to throw", cars);
        check(panels > 0 && own == panels, "each thrown door, hood and trunk is cut exactly from its real panel" + wrong, double(own));
        redline::setMeshUploader(nullptr);
    }

    std::printf("\nCrashed bodies:\n");
    {
        CountingUploader uploader;
        redline::setMeshUploader(&uploader);
        std::vector<CarModelData> game;
        for (const CarDesign& d : cat)
            game.push_back(buildCarModel(d, true));
        carpacks::attach(&game);
        // Each read-on-demand model is let go once its crash is drawn: all ~270 at once take more memory than a
        // CI runner (or a 16 GB PC) has.
        auto letGoNow = [&game](int m) {
            if (m < 0)
                return;
            carpacks::letGoSoon(m);
            carpacks::update(std::vector<bool>(game.size(), false), 0.01f);
        };
        int lastRead = -1;
        {
            Site site(game);
            DamageView view(game, site.cars->crashes());
            uploader.effects = false;
            int kept = 0, tried = 0;
            std::string wrong;
            for (size_t m = 0; m < cat.size(); ++m) {
                const std::string name = cat[m].make + " " + cat[m].model;
                if (only && name.find(only) == std::string::npos)
                    continue;
                if (cat[m].slug == "reserved")
                    continue; // a number held for a set still to land: nothing to crash
                Car* car = wallCrash(site, int(m), 56.0f);
                site.cars->finishCrashes();
                if (!car->crash) {
                    site.cars->clear();
                    continue;
                }
                ++tried;
                std::vector<redline::MeshInstance> out;
                const glm::vec3 at = car->current.position;
                // (A handed-over car's pieces are cut in the background at its first hit: wait for them here.)
                for (int tries = 0; tries < 400 && !view.drawBody(*car, at, car->current.rotation, glm::vec4(0.5f, 0.5f, 0.5f, 0.0f), true,
                                                                   at + glm::vec3(0, 2, 6), 1.0f, out);
                     ++tries) {
                    view.endFrame();
                    view.finishCuts();
                    std::this_thread::sleep_for(std::chrono::milliseconds(5)); // (or the start-up thread is at it)
                    out.clear();
                }
                out.clear();
                view.endFrame();
                view.finishCuts(); // (the near body cut again fine at the first hit: drawn bent from that)
                view.drawBody(*car, at, car->current.rotation, glm::vec4(0.5f, 0.5f, 0.5f, 0.0f), true, at + glm::vec3(0, 2, 6), 2.0f, out);
                view.endFrame();
                size_t drawn = 0;
                for (const redline::MeshInstance& in : out)
                    if (in.mesh && in.params.w != 32.0f) // (the glass: its own copy)
                        if (const auto* g = dynamic_cast<const CountingGpu*>(in.mesh->gpu()); g && !g->effect)
                            drawn += g->triangles;
                // (A loose panel that has come off is no longer drawn on the car.)
                size_t gone = 0;
                const CarCrash& c = *car->crash;
                const size_t own = cutTriangleCount(game[m].body); // (its long triangles split: DamageView)
                for (size_t p = 0; p < c.view().parts.size(); ++p)
                    if (c.view().parts[p] == PartState::Gone)
                        gone = 1;
                const bool ok = own > 0 && (gone ? drawn <= own && drawn > own / 2 : drawn == own);
                kept += ok ? 1 : 0;
                if (!ok)
                    wrong += "\n    " + name + ": drew " + std::to_string(drawn) + " of its own " + std::to_string(own) + " triangles";
                site.cars->clear();
                letGoNow(int(m));
            }
            check(kept == tried, "every crashed model keeps its own body (" + std::to_string(tried) + " crashed)" + wrong, kept);
        }
        // Each separate bit of a car's mesh (trim, a hinge, a handle, a mirror, a badge) goes with one piece:
        // nothing hangs half off a panel that came off. (vvslov 12-24: "things stay attached to the cars
        // irregularly like a trim piece going over a door or a hinge".)
        {
            Site site(game);
            size_t checked = 0, splitBits = 0, made = 0, moved = 0, cutTris = 0;
            double cutMs = 0.0;
            std::string worst;
            for (size_t m = 0; m < cat.size(); ++m) {
                letGoNow(lastRead);
                carpacks::loadNow(int(m)); // (read on demand, as the crash loop above did; let go at the next model)
                lastRead = int(m);
                const CarStructure& st = site.cars->crashes().structure(int(m));
                const redline::MeshData& body = game[m].body;
                if (st.parts.empty() || body.indices.empty())
                    continue;
                ++checked;
                PieceStats stats;
                const auto t0 = std::chrono::steady_clock::now();
                const std::vector<int> piece = pieceOfTriangles(st, game[m].shape, body, false, &stats);
                cutMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
                cutTris += piece.size();
                made += stats.bitsMadeWhole;
                moved += stats.trianglesMoved;
                // The bits, found again here: corners shared by position (to the half millimetre).
                std::map<std::tuple<int, int, int>, int> corner;
                std::vector<int> up;
                auto find = [&](int i) { while (up[size_t(i)] != i) i = up[size_t(i)] = up[size_t(up[size_t(i)])]; return i; };
                std::vector<int> at(body.vertices.size());
                for (size_t v = 0; v < body.vertices.size(); ++v) {
                    const glm::vec3 q = glm::round(body.vertices[v].position * 2000.0f);
                    auto [it, fresh] = corner.try_emplace({int(q.x), int(q.y), int(q.z)}, int(up.size()));
                    if (fresh)
                        up.push_back(int(up.size()));
                    at[v] = it->second;
                }
                for (size_t i = 0; i + 2 < body.indices.size(); i += 3)
                    for (int k = 1; k < 3; ++k) {
                        const int a = find(at[body.indices[i]]), b = find(at[body.indices[i + size_t(k)]]);
                        up[size_t(std::max(a, b))] = std::min(a, b);
                    }
                std::map<int, std::pair<glm::vec3, glm::vec3>> box;
                std::map<int, std::set<int>> pieces;
                for (size_t t = 0; t < piece.size(); ++t) {
                    const int r = find(at[body.indices[t * 3]]);
                    auto& b = box.try_emplace(r, glm::vec3(1e9f), glm::vec3(-1e9f)).first->second;
                    for (int k = 0; k < 3; ++k) {
                        const glm::vec3 p = body.vertices[body.indices[t * 3 + size_t(k)]].position;
                        b.first = glm::min(b.first, p);
                        b.second = glm::max(b.second, p);
                    }
                    pieces[r].insert(piece[t]);
                }
                size_t here = 0;
                for (const auto& [r, set] : pieces)
                    if (set.size() > 1 && glm::length(box[r].second - box[r].first) < 0.6f)
                        ++here;
                splitBits += here;
                if (here)
                    worst += "\n    " + cat[m].make + " " + cat[m].model + ": " + std::to_string(here) + " small bits split";
            }
            std::printf("    %zu bits of trim, hinges and fittings now go whole with one piece (%zu triangles moved); cutting %zu triangles took %.0f ms\n",
                        made, moved, cutTris, cutMs);
            check(checked > 0 && splitBits == 0,
                  "no small bit of a car (trim, hinge, handle, mirror) is split between a panel and the body (" + std::to_string(checked) + " models)" + worst,
                  double(splitBits));
        }
        carpacks::detach(&game);
        redline::setMeshUploader(nullptr);
    }

    // A pile of the new heavy trucks blown up at once. (vvslov 12-24: blowing up about eight of the new
    // supercars closed the game.) Ten of them side by side go up together, every panel and piece flies,
    // and the damage view cuts and draws every wreck; then the same again, to see nothing piles up.
    std::printf("\nA pile of heavy trucks blown up at once:\n");
    {
        CountingUploader uploader;
        redline::setMeshUploader(&uploader);
        std::vector<CarModelData> game;
        for (const CarDesign& d : cat)
            game.push_back(buildCarModel(d, true));
        carpacks::attach(&game);
        std::vector<int> heavy;
        for (size_t m = 0; m < cat.size() && heavy.size() < 10; ++m)
            if (cat[m].heavyPack && !cat[m].hidden && cat[m].length < 14.0f) {
                carpacks::loadNow(int(m)); // (read on demand: nothing of it is in until one is about to appear)
                if (!game[m].body.indices.empty())
                    heavy.push_back(int(m));
            }
        check(heavy.size() >= 8, "eight or more heavy trucks to blow up", double(heavy.size()));
        {
            Site site(game);
            DamageView view(game, site.cars->crashes());
            uploader.effects = false;
            size_t afterFirst = 0;
            float worstMs = 0.0f;
            bool drewAll = true;
            for (int round = 0; round < 2; ++round) {
                std::vector<Car*> pile;
                for (size_t i = 0; i < heavy.size(); ++i)
                    pile.push_back(site.cars->spawn(heavy[i], uint32_t(i), {-200.0f + float(i % 5) * 4.5f, 0.3f, 120.0f + float(i / 5) * 16.0f}, 0.0f));
                site.steps(pile.front(), 30);
                const glm::vec3 middle{-191.0f, 1.0f, 128.0f};
                for (Car* c : pile)
                    site.cars->crashes().blast(*c, c->current.position + glm::vec3(0.0f, 0.4f, 0.0f), 9.0f, 16.0f, true);
                for (Car* c : pile)
                    site.cars->crashes().blast(*c, middle, 18.0f, 10.0f, false);
                for (int i = 0; i < 120; ++i) {
                    const auto t0 = std::chrono::steady_clock::now();
                    site.step(pile.front());
                    if (i % 4 == 0) {
                        std::vector<redline::MeshInstance> out;
                        // (A handed-over truck's pieces are cut in the background at its first hit, and the game
                        // draws it as it was meanwhile: the first time, wait for them and draw again.)
                        for (int pass = 0; pass < 2 && (pass == 0 || out.empty()); ++pass) {
                            for (Car* c : pile)
                                view.drawBody(*c, c->current.position, c->current.rotation, glm::vec4(0.5f, 0.5f, 0.5f, 0.0f), true,
                                              middle + glm::vec3(0, 6, 30), 1.0f, out);
                            view.endFrame();
                            if (out.empty())
                                view.finishCuts();
                        }
                        drewAll = drewAll && !out.empty();
                    }
                    worstMs = std::max(worstMs, float(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count()));
                }
                site.cars->finishCrashes();
                int wrecked = 0;
                for (Car* c : pile)
                    wrecked += c->crash && partsIn(*c->crash, PartState::Gone) >= 2 ? 1 : 0;
                std::printf("  round %d: %d of %zu blown apart, %zu pieces on the ground, %.1f M triangles held (peak %.1f M), worst step %.0f ms\n",
                            round + 1, wrecked, pile.size(), site.cars->crashes().debris().size(), double(CountingGpu::s_live) / 1e6,
                            double(CountingGpu::s_peak) / 1e6, double(worstMs));
                if (round == 0) {
                    check(wrecked >= int(pile.size()) - 1, "every truck in the pile blows apart", wrecked);
                    check(drewAll, "every wreck is drawn while it burns", drewAll);
                }
                site.cars->clear();
                view.endFrame();
                if (round == 0)
                    afterFirst = CountingGpu::s_live;
            }
            check(CountingGpu::s_live <= afterFirst + afterFirst / 4, "a second pile holds no more than the first (M triangles)",
                  double(CountingGpu::s_live) / 1e6);
            check(worstMs < 4000.0f, "no step stalls (worst ms)", worstMs);
        }
        carpacks::detach(&game);
        redline::setMeshUploader(nullptr);
    }

    // A mesh pointer kept past its mesh's life is never drawn: the renderer asks meshAlive() first.
    // (vvslov 12-23, twice: torn-off supercar wheels were drawn with the wheel mesh freed when the car's
    // pack was read in or let go; the shadow pass read freed memory, then the GPU hung on it.)
    std::printf("\nMeshes drawn after they were freed:\n");
    {
        CountingUploader uploader;
        redline::setMeshUploader(&uploader);
        const CarModelData model = buildCarModel(cat[0], true);
        auto first = std::make_unique<redline::Mesh>(model.wheel);
        const redline::Mesh* kept = first.get(); // what a list made at start-up holds
        check(redline::meshAlive(kept), "a mesh is alive while it exists", 1.0);
        first = std::make_unique<redline::Mesh>(model.wheel); // the model's meshes made again (a pack read in)
        check(!redline::meshAlive(kept) || kept == first.get(), "the old one counts as gone once it is destroyed", 1.0);
        check(redline::meshAlive(first.get()), "and its replacement is alive", 1.0);
        check(!redline::meshAlive(nullptr), "no mesh is never alive", 1.0);
        first.reset();
        redline::setMeshUploader(nullptr);
    }

    std::printf("\n%s: %d check(s) failed\n", g_failures ? "FAILED" : "PASSED", g_failures);
    return g_failures ? 1 : 0;
}
