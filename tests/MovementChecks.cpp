// Headless checks of how cleanly Teo moves on foot (vvslov's 12-26 playtest: "animations need to be way
// more cleaner"), measured on the pose that is drawn (Player::bones()), through the whole game step:
//
//   * a planted foot stays put: how fast an ankle on the ground still slides (foot skate);
//   * no pops: the largest jump of any joint in one step, past where the body carried it;
//   * the hips move smoothly: the largest change in the pelvis's speed in one step;
//
// for starting off, walking, stopping, jogging, a 90 degree turn, sprinting and a turn back on the spot.
// Prints a table, and fails past limits set from the first measurements (see each check).
//
// Run RedlineMovementChecks; non-zero exit if any check failed.

#include "Player.h"
#include "Simulation.h"
#include "World.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <glm/geometric.hpp>
#include <string>
#include <vector>

using namespace sandbox;
namespace phys = redline::physics;

namespace {

int g_failures = 0;
const float kPlanted = std::getenv("PLANTED") ? std::strtof(std::getenv("PLANTED"), nullptr) : 0.012f; // m over its standing height: an ankle this low is on the ground

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.3f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

struct Phase {
    const char* name;
    float seconds;
    glm::vec2 move;
    float yaw;     // camera yaw, radians
    bool walk = false, sprint = false;
};

struct Measure {
    std::vector<float> skate; // m/s of each planted ankle, each step
    float pop = 0.0f;         // m: worst joint jump in a step past the body's own travel
    const char* popBone = "";
    float hipJerk = 0.0f;     // m/s: worst change of the pelvis's velocity in one step
    float jerkAt = 0.0f;      // s into the phase
    float along = 0.0f;       // planted feet's slide along his travel (+: forward with him), summed
    int alongN = 0;
    glm::vec3 jerkFeet{0.0f};
    int jerkState = 0;
    float p95() const
    {
        if (skate.empty())
            return 0.0f;
        std::vector<float> s = skate;
        std::nth_element(s.begin(), s.begin() + std::ptrdiff_t(s.size() * 95 / 100), s.end());
        return s[s.size() * 95 / 100];
    }
    float mean() const
    {
        float m = 0.0f;
        for (float v : skate)
            m += v;
        return skate.empty() ? 0.0f : m / float(skate.size());
    }
};

const char* boneName(int b)
{
    static const char* names[] = {"pelvis", "spine", "chest", "head", "upper arm L", "forearm L", "upper arm R",
                                  "forearm R", "thigh L", "shin L", "foot L", "thigh R", "shin R", "foot R"};
    return b >= 0 && b < int(sizeof names / sizeof names[0]) ? names[b] : "?";
}

} // namespace

int main()
{
    WorldSettings settings;
    auto world = std::make_shared<const World>(settings);
    Simulation::deterministic = true;
    Simulation sim(world);
    sim.fightEnabled = false;
    for (int i = 0; i < 120; ++i)
        sim.update({}, Simulation::kStep);
    // A quiet stretch of pavement (the renders' street corner), facing along it.
    sim.player().teleport(glm::vec3(-64.0f, 0.2f, -50.0f), 0.0f);
    for (int i = 0; i < 120; ++i)
        sim.update({}, Simulation::kStep);

    const float q = 1.5707963f;
    const Phase phases[] = {
        {"standing", 1.0f, {0, 0}, 0.0f},
        {"starting to walk", 1.2f, {0, 1}, 0.0f, true},
        {"walking", 2.0f, {0, 1}, 0.0f, true},
        {"stopping from a walk", 1.5f, {0, 0}, 0.0f},
        {"starting to jog", 1.2f, {0, 1}, 0.0f},
        {"jogging", 1.5f, {0, 1}, 0.0f},
        {"turning 90 degrees jogging", 1.5f, {0, 1}, -q},
        {"sprinting", 2.0f, {0, 1}, -q, false, true},
        {"stopping from a sprint", 2.0f, {0, 0}, -q},
        {"turning round on the spot", 1.5f, {0, 1}, q, true},
        {"standing again", 1.0f, {0, 0}, q},
    };
    std::vector<Measure> results(sizeof phases / sizeof phases[0]);

    // The floor under each ankle: its lowest height, near enough (the pavement is flat here).
    auto bones = [&]() { return sim.player().bones(); };
    std::array<phys::BoneTransform, phys::BoneCount> last = bones();
    glm::vec3 lastFeet = sim.player().feet(), lastHipVel(0.0f);
    float floorL = 9.0f, floorR = 9.0f;
    bool first = true;
    const float dt = Simulation::kStep;
    for (size_t p = 0; p < results.size(); ++p) {
        const Phase& ph = phases[p];
        Measure& m = results[p];
        SimInput in;
        in.move = ph.move;
        in.cameraYaw = ph.yaw;
        in.walk = ph.walk;
        in.sprint = ph.sprint;
        for (float t = 0.0f; t < ph.seconds; t += dt) {
            sim.update(in, dt);
            const auto now = bones();
            const glm::vec3 feet = sim.player().feet();
            const glm::vec3 carried = feet - lastFeet;
            // The ankle's height over the ground under him (his feet() is on it), lowest seen standing.
            const float hl = now[phys::FootL].position.y - feet.y, hr = now[phys::FootR].position.y - feet.y;
            if (p == 0) {
                floorL = std::min(floorL, hl);
                floorR = std::min(floorR, hr);
            }
            if (!first) {
                for (int b = 0; b < phys::BoneCount; ++b) {
                    const float jump = glm::length((now[size_t(b)].position - last[size_t(b)].position) - carried);
                    if (jump > m.pop) {
                        m.pop = jump;
                        m.popBone = boneName(b);
                    }
                }
                const glm::vec3 hipVel = (now[phys::Pelvis].position - last[phys::Pelvis].position) / dt;
                if (glm::length(hipVel - lastHipVel) > m.hipJerk) {
                    m.hipJerk = glm::length(hipVel - lastHipVel);
                    m.jerkAt = t;
                    m.jerkFeet = feet;
                    m.jerkState = int(sim.player().state());
                }
                lastHipVel = hipVel;
                for (int foot : {int(phys::FootL), int(phys::FootR)}) {
                    const float floor = foot == phys::FootL ? floorL : floorR;
                    if (now[size_t(foot)].position.y - feet.y < floor + kPlanted && last[size_t(foot)].position.y - lastFeet.y < floor + kPlanted) {
                        const glm::vec3 d = now[size_t(foot)].position - last[size_t(foot)].position;
                        m.skate.push_back(glm::length(glm::vec2(d.x, d.z)) / dt);
                        const glm::vec2 travel(carried.x, carried.z);
                        if (glm::length(travel) > 1e-4f)
                            m.along += glm::dot(glm::vec2(d.x, d.z), glm::normalize(travel)) / dt, ++m.alongN;
                    }
                }
            }
            first = false;
            last = now;
            lastFeet = feet;
        }
    }

    std::printf("%-28s %10s %10s %14s %10s\n", "", "skate mean", "skate p95", "worst pop", "hip jerk");
    for (size_t p = 0; p < results.size(); ++p) {
        const Measure& m = results[p];
        std::printf("%-28s %8.2f   %8.2f   %6.3f %-11s %7.2f  along %+.2f (at %.2f s, %.1f %.2f %.1f, state %d)\n", phases[p].name, m.mean(), m.p95(), m.pop,
                    m.popBone, m.hipJerk, m.alongN ? m.along / float(m.alongN) : 0.0f, m.jerkAt, m.jerkFeet.x, m.jerkFeet.y, m.jerkFeet.z, m.jerkState);
    }
    std::printf("  (skate: m/s an ankle within 3 cm of the ground still slides; pop: m a joint jumped in one step past\n"
                "   the body's own travel; hip jerk: m/s the pelvis's speed changed in one step)\n");

    // Limits from the first measurements (12-26), with the foot locks (REDLINE_NO_FOOT_LOCK=1: without):
    // steady walking 0.31 -> 0.05 m/s, jogging 0.52 -> 0.05, a 90 degree turn 0.85 -> 0.10, sprinting 2.62 -> 0.24.
    float steady = 0.0f, starts = 0.0f, worstPop = 0.0f, worstJerk = 0.0f;
    for (size_t p = 0; p < results.size(); ++p) {
        const std::string n = phases[p].name;
        const bool isStart = n.find("starting") != std::string::npos || n.find("round on the spot") != std::string::npos;
        (isStart ? starts : steady) = std::max(isStart ? starts : steady, results[p].mean());
        worstPop = std::max(worstPop, results[p].pop);
        worstJerk = std::max(worstJerk, results[p].hipJerk);
    }
    check(steady < 0.35f, "planted feet stay put walking, jogging, turning, sprinting, stopping (worst mean slide, m/s)", steady);
    // (1.3 until the feet stepped instead of skating: setting off into a jog was 0.94, now about 0.05)
    check(starts < 0.3f, "setting off and turning round on the spot: little slide (worst mean, m/s)", starts);
    check(worstPop < 0.2f, "no pops: worst joint jump in one step (m)", worstPop);
    check(worstJerk < 8.0f, "smooth hips: worst change in the pelvis's speed in one step (m/s)", worstJerk);
    if (g_failures)
        std::printf("%d movement check(s) FAILED\n", g_failures);
    else
        std::printf("All movement checks passed\n");
    return g_failures ? 1 : 0;
}
