// The working machines (an excavator, a dozer, a loader...: CarModelData::levers), the way the player works them:
// every lever moves what it says, and the tool stops at the ground and at a wall instead of going into them
// (CarSystem::stepWork, CarModelData::toolTips).
//
// Run RedlineMachineChecks; it returns non-zero if any check failed. REDLINE_CAR=text tries only the machines whose
// name contains it.

#include "../game/src/CarModels.h"
#include "../game/src/Cars.h"
#include "../game/src/OneOffCars.h"

#include <redline/physics/PhysicsWorld.h>
#include <redline/physics/Vehicle.h>

#include <Jolt/Physics/Collision/Shape/BoxShape.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <memory>
#include <string>
#include <vector>

using namespace redline::physics;
using namespace sandbox;

namespace {

int g_failures = 0;
constexpr float kStep = 1.0f / 60.0f;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.3f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

const std::vector<CarModelData>& models()
{
    static const std::vector<CarModelData> all = [] {
        std::vector<CarModelData> m;
        for (const CarDesign& d : carCatalogue())
            m.push_back(buildCarModel(d));
        return m;
    }();
    return all;
}

// A flat yard, with a wall `wall` metres ahead of the machine's middle when it's more than 0.
struct Yard {
    PhysicsWorld world;
    std::unique_ptr<CarSystem> cars;
    explicit Yard(float wall = 0.0f)
    {
        JPH::RefConst<JPH::Shape> floor = new JPH::BoxShape(JPH::Vec3(300, 1, 300));
        world.addStatic(floor.GetPtr(), {0, -1, 0});
        if (wall > 0.0f) {
            JPH::RefConst<JPH::Shape> w = new JPH::BoxShape(JPH::Vec3(20, 10, 0.5f));
            world.addStatic(w.GetPtr(), {0, 10, wall + 0.5f});
        }
        cars = std::make_unique<CarSystem>(world, models());
    }
    ~Yard() { cars->clear(); }
    void step(Car* driven, const std::array<float, 6>& levers)
    {
        driven->levers = levers;
        DriverInput in;
        in.brake = 0.0f;
        cars->beforePhysics(driven, in, kStep);
        world.step(kStep);
        cars->afterPhysics(kStep);
    }
};

// Where the machine's tool corners are now (world).
std::vector<glm::vec3> tips(const CarModelData& md, const Car& c)
{
    OneOffPose pose;
    for (size_t k = 0; k < pose.work.size(); ++k)
        pose.work[k] = c.work[k];
    std::vector<glm::mat3> turn;
    std::vector<glm::vec3> shift;
    posePieces(md, pose, turn, shift);
    std::vector<glm::vec3> out;
    for (const auto& [piece, at] : md.toolTips)
        out.push_back(c.current.position + c.current.rotation * (turn[size_t(piece)] * at + shift[size_t(piece)]));
    return out;
}

float lowest(const std::vector<glm::vec3>& p)
{
    float y = 1e9f;
    for (const glm::vec3& q : p)
        y = std::min(y, q.y);
    return y;
}

float foremost(const std::vector<glm::vec3>& p)
{
    float z = -1e9f;
    for (const glm::vec3& q : p)
        z = std::max(z, q.z);
    return z;
}

int workOf(const CarModelData& md, const char* name)
{
    for (size_t k = 0; k < md.workNames.size(); ++k)
        if (md.workNames[k] == name)
            return int(k);
    return -1;
}

} // namespace

int main()
{
    const char* only = std::getenv("REDLINE_CAR");
    const auto& cat = carCatalogue();
    const auto& md = models();
    static const char* kLever[6] = {"arm_lift", "arm_swing", "arm_reach", "arm_tilt", "arm_swing2", "arm_reach2"};
    int machines = 0;
    for (size_t m = 0; m < cat.size(); ++m) {
        if (cat[m].hidden || cat[m].slug == "reserved" || !md[m].levers)
            continue;
        const std::string name = cat[m].make + " " + cat[m].model;
        if (only && name.find(only) == std::string::npos)
            continue;
        ++machines;
        std::printf("\n%s\n", name.c_str());
        check(!md[m].toolTips.empty(), "its tool has corners to stop at the ground with", double(md[m].toolTips.size()));

        // Every lever it has moves its control, both ways (from its rest, as far as the file lets it).
        for (int l = 0; l < 6; ++l) {
            const int w = workOf(md[m], kLever[l]);
            if (md[m].leverNames[size_t(l)].empty() != (w < 0))
                check(false, std::string("lever ") + kLever[l] + " has a name exactly when it works something", double(l));
            if (w < 0)
                continue;
            Yard yard;
            Car* c = yard.cars->spawn(int(m), 1, {0.0f, 0.05f, 0.0f}, 0.0f);
            std::array<float, 6> lv{};
            for (int i = 0; i < 30; ++i)
                yard.step(c, lv);
            lv[size_t(l)] = 1.0f;
            for (int i = 0; i < 60; ++i)
                yard.step(c, lv);
            const float up = c->work[size_t(w)];
            lv[size_t(l)] = -1.0f;
            for (int i = 0; i < 60 * (l == 1 && md[m].swingWraps ? 2 : 5); ++i) // (the swing goes round and round: back a little)
                yard.step(c, lv);
            // (One way may be the ground at once: a bucket resting on it, a ripper's tooth.)
            check(up - c->work[size_t(w)] > 0.45f, md[m].leverNames[size_t(l)] + ": its lever works it, one way then the other (of 1 to 2)",
                  up - c->work[size_t(w)]);
        }

        // Everything down and out as far as it goes, for six seconds: the tool ends on the ground, not in it.
        {
            Yard yard;
            Car* c = yard.cars->spawn(int(m), 1, {0.0f, 0.05f, 0.0f}, 0.0f);
            std::array<float, 6> lv{};
            for (int i = 0; i < 30; ++i)
                yard.step(c, lv);
            const float atRest = lowest(tips(md[m], *c));
            float deepest = 1e9f;
            for (const std::array<float, 6>& want : {std::array<float, 6>{1, 0, 0, 0, 0, 0}, std::array<float, 6>{-1, 0, 1, -1, 1, -1},
                                                     std::array<float, 6>{-1, 0, -1, 1, -1, 1}, std::array<float, 6>{-1, 0, 1, 1, 1, 1}})
                for (int i = 0; i < 60 * 6; ++i) {
                    yard.step(c, want);
                    deepest = std::min(deepest, lowest(tips(md[m], *c)));
                }
            check(deepest > -0.06f, "worked all the way down, the tool stops at the ground (lowest corner, m)", deepest);
            if (atRest < 0.3f) // (a bucket, a blade, forks: they rest on it; a crane's hook and a tipper's bed never do)
                check(deepest < 0.25f, "and does get back down to it (m)", deepest);
        }

        // Driven up to a wall, then the tool worked out and down towards it: it stops at the wall.
        {
            const float body = md[m].halfExtents.z;
            Yard yard(body + 0.6f);
            Car* c = yard.cars->spawn(int(m), 1, {0.0f, 0.05f, 0.0f}, 0.0f);
            const float wall = c->current.position.z + body + 0.6f;
            std::array<float, 6> lv{};
            for (int i = 0; i < 30; ++i)
                yard.step(c, lv);
            float most = -1e9f;
            for (const std::array<float, 6>& want : {std::array<float, 6>{1, 0, 1, 0, 0, 1}, std::array<float, 6>{0, 0, 1, 1, 1, 1},
                                                     std::array<float, 6>{-1, 0, 1, 1, 1, 1}})
                for (int i = 0; i < 60 * 6; ++i) {
                    yard.step(c, want);
                    most = std::max(most, foremost(tips(md[m], *c)));
                }
            check(most < wall + 0.06f, "worked out at a wall, the tool stops at it (past its face, m)", most - wall);
        }
    }
    check(machines > 0, "there are working machines to check", double(machines));
    std::printf("\n%s: %d failure(s)\n", g_failures ? "FAILED" : "PASSED", g_failures);
    return g_failures ? 1 : 0;
}
