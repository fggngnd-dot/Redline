// Drawing the crews that put a storm right (city/StormCrews.cpp): the tree crew's brush
// chipper behind its truck (chips blowing from the spout into the box), the sawyers'
// chainsaws and their sawdust, brush dragged to the chipper, rounds of trunk on the
// parkway, the pump truck's hoses (hard black suction into the water, blue lay-flat to the
// sewer inlet, filling out when the pump runs), the line truck's winch line on a pole going
// up, the sewer worker's lid hook, and the cones round all of them.

#include "CityView.h"

#include "../Simulation.h"
#include "../weather/StormDamage.h"

#include <redline/MeshBuilder.h>

#include <algorithm>
#include <cmath>

namespace sandbox::city {

using redline::Material;
using redline::Mesh;
using redline::MeshBuilder;
using redline::MeshData;
using redline::MeshInstance;

namespace {

constexpr float kPi = 3.14159265f;

std::unique_ptr<Mesh> upload(const MeshData& d) { return std::make_unique<Mesh>(d); }
glm::mat3 yawMat(float yaw) { return glm::mat3_cast(glm::angleAxis(yaw, glm::vec3(0, 1, 0))); }

// The unit rod (radius 1, up +Y from 0 to 1) laid from a to b with radius r.
glm::mat3 rodBetween(glm::vec3 a, glm::vec3 b, float r)
{
    glm::vec3 y = b - a;
    const float len = glm::length(y);
    const glm::vec3 dir = len > 1e-4f ? y / len : glm::vec3(0, 1, 0);
    glm::vec3 x = glm::cross(dir, std::abs(dir.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0));
    x = glm::normalize(x);
    const glm::vec3 z = glm::cross(x, dir);
    return glm::mat3(x * r, y, z * r);
}

void tubeY(MeshBuilder& mb, glm::vec3 a, glm::vec3 b, float r, const glm::vec3& c, Material m, int seg = 10)
{
    const size_t first = mb.vertexCount();
    mb.cylinder({0.0f, 0.0f, 0.0f}, 1.0f, 1.0f, c, m, seg);
    mb.transformFrom(first, rodBetween(a, b, r), a);
}

void agentPose(const TrafficAgent& a, float blend, glm::vec3& pos, glm::quat& rot)
{
    if (a.car) {
        pos = glm::mix(a.car->previous.position, a.car->current.position, blend);
        rot = glm::slerp(a.car->previous.rotation, a.car->current.rotation, blend);
    } else {
        pos = glm::mix(a.previousPosition, a.position, blend);
        rot = glm::angleAxis(a.yaw, glm::vec3(0, 1, 0));
    }
}

// A hash to a 0..1 number (jitter that stays put frame to frame).
float hash01(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return float(x & 0xffffff) / float(0xffffff);
}

} // namespace

void CityView::buildStormMeshes()
{
    const glm::vec3 yellow{0.93f, 0.70f, 0.07f}, black{0.035f, 0.035f, 0.04f}, steel{0.33f, 0.33f, 0.35f}, red{0.72f, 0.06f, 0.05f};
    {
        // A tow-behind brush chipper (a 12-inch drum machine), hitched at the origin, along -Z: the
        // drawbar, the engine under its hood over the axle, the drum housing, the flared infeed
        // chute and feed table at the back with its red feed-control bar, and the discharge spout
        // swung forward over the truck's tailgate.
        MeshBuilder mb;
        tubeY(mb, {0.0f, 0.46f, 0.0f}, {0.0f, 0.55f, -1.35f}, 0.07f, black, Material::Metal);
        mb.box({-0.08f, 0.4f, -0.12f}, {0.08f, 0.52f, 0.1f}, black, Material::Metal);       // lunette ring
        mb.cylinder({0.3f, 0.12f, -0.9f}, 0.04f, 0.45f, black, Material::Metal, 8);          // jack stand
        mb.box({-0.55f, 0.5f, -4.45f}, {0.55f, 0.66f, -1.25f}, black, Material::Metal);      // frame
        for (float sx : {-1.0f, 1.0f}) {
            const size_t first = mb.vertexCount();
            mb.cylinder({0.0f, -0.12f, 0.0f}, 0.38f, 0.24f, {0.02f, 0.02f, 0.02f}, Material::Plain, 18);
            mb.cylinder({0.0f, -0.125f, 0.0f}, 0.21f, 0.25f, steel * 1.5f, Material::Metal, 12);
            mb.transformFrom(first, glm::mat3_cast(glm::angleAxis(kPi * 0.5f, glm::vec3(0, 0, 1))), {sx * 0.86f, 0.38f, -2.45f});
            mb.box({sx * 0.86f - 0.16f, 0.82f, -2.95f}, {sx * 0.86f + 0.16f, 0.86f, -1.95f}, black, Material::Metal); // fender
        }
        // Engine hood: yellow, louvred sides, the exhaust and air cleaner on top.
        mb.box({-0.62f, 0.66f, -2.95f}, {0.62f, 1.55f, -1.3f}, yellow, Material::Paint);
        for (float sx : {-1.0f, 1.0f})
            for (int k = 0; k < 6; ++k) {
                const float z = -1.45f - float(k) * 0.2f;
                mb.box({sx * 0.625f - 0.01f, 1.05f, z - 0.05f}, {sx * 0.625f + 0.01f, 1.4f, z}, black, Material::Plain);
            }
        mb.cylinder({-0.35f, 1.55f, -1.6f}, 0.05f, 0.35f, black, Material::Metal, 8);
        mb.cylinder({0.3f, 1.55f, -1.7f}, 0.12f, 0.18f, black, Material::Plain, 10);
        // Drum housing and the infeed: the chute flares out to the feed table at the back.
        mb.box({-0.5f, 0.66f, -3.65f}, {0.5f, 1.42f, -2.95f}, yellow * 0.9f, Material::Paint);
        mb.box({-0.72f, 0.62f, -4.95f}, {0.72f, 0.68f, -3.6f}, steel, Material::Metal); // feed table
        for (float sx : {-1.0f, 1.0f})
            mb.box({sx * 0.7f - 0.03f, 0.68f, -4.95f}, {sx * 0.7f + 0.03f, 1.42f, -3.6f}, yellow, Material::Paint); // chute walls
        mb.box({-0.72f, 1.36f, -4.35f}, {0.72f, 1.42f, -3.6f}, yellow, Material::Paint); // the chute's roof
        mb.box({-0.4f, 0.75f, -3.62f}, {0.4f, 1.25f, -3.6f}, {0.01f, 0.01f, 0.01f}, Material::Plain); // the dark throat (feed wheels)
        tubeY(mb, {-0.72f, 1.2f, -4.9f}, {0.72f, 1.2f, -4.9f}, 0.03f, red, Material::Paint); // feed-control bar
        for (float sx : {-1.0f, 1.0f})
            tubeY(mb, {sx * 0.72f, 1.2f, -4.9f}, {sx * 0.72f, 1.2f, -4.35f}, 0.025f, red, Material::Paint);
        mb.box({-0.55f, 0.55f, -4.5f}, {-0.35f, 0.6f, -4.45f}, {0.8f, 0.1f, 0.05f}, Material::Plain); // tail lights
        mb.box({0.35f, 0.55f, -4.5f}, {0.55f, 0.6f, -4.45f}, {0.8f, 0.1f, 0.05f}, Material::Plain);
        // The discharge spout: up off the drum housing, then forward over the truck's tailgate,
        // a deflector hood on the end.
        const glm::vec3 s0{0.0f, 1.4f, -3.25f}, s1{0.0f, 2.75f, -2.55f}, s2{0.0f, 3.3f, -1.2f}, s3{0.0f, 3.25f, 0.45f};
        tubeY(mb, s0, s1, 0.17f, yellow * 0.9f, Material::Paint, 12);
        tubeY(mb, s1, s2, 0.16f, yellow * 0.9f, Material::Paint, 12);
        tubeY(mb, s2, s3, 0.15f, yellow * 0.9f, Material::Paint, 12);
        mb.box({-0.2f, 3.1f, 0.4f}, {0.2f, 3.42f, 0.75f}, yellow * 0.85f, Material::Paint);
        m_chipper = upload(mb.data());
    }
    {
        // A chainsaw held at the hip (person-local: origin at the feet, +Z forward): orange
        // housing, the wrap handle, the bar and chain pointing forward and down.
        MeshBuilder mb;
        const glm::vec3 orange{0.90f, 0.42f, 0.06f}, grey{0.62f, 0.63f, 0.66f};
        mb.box({0.05f, 0.78f, 0.22f}, {0.17f, 0.98f, 0.52f}, orange, Material::Paint);
        mb.box({0.06f, 0.86f, 0.2f}, {0.16f, 0.94f, 0.22f}, black, Material::Plain);
        tubeY(mb, {0.11f, 0.98f, 0.3f}, {0.11f, 1.05f, 0.42f}, 0.018f, black, Material::Plain, 8);
        tubeY(mb, {-0.02f, 0.92f, 0.42f}, {0.24f, 0.92f, 0.42f}, 0.016f, black, Material::Plain, 8); // wrap handle
        const size_t first = mb.vertexCount();
        mb.box({-0.012f, -0.035f, 0.0f}, {0.012f, 0.035f, 0.5f}, grey, Material::Metal);
        mb.transformFrom(first, glm::mat3_cast(glm::angleAxis(0.5f, glm::vec3(1, 0, 0))), {0.11f, 0.84f, 0.5f});
        m_chainsaw = upload(mb.data());
    }
    {
        // An armful of brush (person-local, dragged behind by its butt end): limbs and leaves.
        MeshBuilder mb;
        const glm::vec3 bark{0.30f, 0.24f, 0.18f}, leaf{0.20f, 0.33f, 0.12f}, leaf2{0.26f, 0.38f, 0.15f};
        for (int k = 0; k < 4; ++k) {
            const float a = float(k) * 0.45f - 0.7f;
            tubeY(mb, {0.15f * float(k - 2) * 0.3f, 0.85f, -0.2f}, {std::sin(a) * 0.8f, 0.15f, -2.4f - 0.2f * float(k % 2)}, 0.03f, bark,
                  Material::Plain, 6);
        }
        for (int k = 0; k < 9; ++k) {
            const float a = float(k) * 0.7f;
            const glm::vec3 c{std::sin(a) * 0.6f, 0.25f + 0.15f * float(k % 3), -1.4f - 0.15f * float(k)};
            mb.box(c - glm::vec3(0.35f, 0.18f, 0.3f), c + glm::vec3(0.35f, 0.18f, 0.3f), k % 2 ? leaf : leaf2, Material::Plain);
        }
        m_brush = upload(mb.data());
    }
    {
        // A round of trunk: bark round it, the saw cuts pale at both ends (unit: radius 1, length 1 along X).
        MeshBuilder mb;
        const size_t first = mb.vertexCount();
        mb.cylinder({0.0f, -0.5f, 0.0f}, 1.0f, 1.0f, {0.27f, 0.22f, 0.17f}, Material::Plain, 12);
        mb.cylinder({0.0f, 0.495f, 0.0f}, 0.92f, 0.01f, {0.76f, 0.64f, 0.46f}, Material::Plain, 12);
        mb.cylinder({0.0f, -0.505f, 0.0f}, 0.92f, 0.01f, {0.76f, 0.64f, 0.46f}, Material::Plain, 12);
        mb.transformFrom(first, glm::mat3_cast(glm::angleAxis(kPi * 0.5f, glm::vec3(0, 0, 1))), {0.0f, 0.0f, 0.0f});
        m_round = upload(mb.data());
    }
    {
        MeshBuilder rod, blue, steelRod, chip;
        rod.cylinder({0.0f, 0.0f, 0.0f}, 1.0f, 1.0f, {0.03f, 0.03f, 0.03f}, Material::Plain, 8);
        blue.cylinder({0.0f, 0.0f, 0.0f}, 1.0f, 1.0f, {0.10f, 0.25f, 0.62f}, Material::Plain, 8);
        steelRod.cylinder({0.0f, 0.0f, 0.0f}, 1.0f, 1.0f, steel * 1.4f, Material::Metal, 8);
        chip.box(glm::vec3(-0.5f), glm::vec3(0.5f), {0.72f, 0.60f, 0.40f}, Material::Plain);
        m_hoseBlack = upload(rod.data());
        m_hoseBlue = upload(blue.data());
        m_steelRod = upload(steelRod.data());
        m_chip = upload(chip.data());
    }
}

void CityView::drawStormCrews(const Simulation& sim, float blend, const glm::vec3& viewPos, float time, std::vector<MeshInstance>& out)
{
    const World& w = sim.world();
    const glm::vec2 eye(viewPos.x, viewPos.z);
    const CityServices& cs = sim.city();
    // Rounds left on the parkways.
    for (const LogRound& r : cs.logRounds()) {
        if (glm::length(glm::vec2(r.at.x, r.at.z) - eye) > 160.0f)
            continue;
        out.push_back({m_round.get(), yawMat(r.yaw) * glm::mat3(r.length, 0, 0, 0, r.radius, 0, 0, 0, r.radius),
                       r.at + glm::vec3(0.0f, r.radius, 0.0f)});
    }
    for (const auto& cp : cs.crews()) {
        const Crew& c = *cp;
        if (!c.stormJob && c.kind != CrewKind::Forestry && c.kind != CrewKind::WaterPump && c.kind != CrewKind::Sewer)
            continue;
        const TrafficAgent* a = sim.traffic().findAgent(c.agent);
        glm::vec3 pos(0.0f);
        glm::quat rot(1, 0, 0, 0);
        if (a)
            agentPose(*a, blend, pos, rot);
        const bool truckNear = a && glm::length(glm::vec2(pos.x, pos.z) - eye) < 300.0f;
        // Cones (the line crew's are drawn with the everyday line work).
        if (c.kind != CrewKind::LineCrew)
            for (int i = 0; i < c.conesOut && i < int(c.coneSpots.size()); ++i) {
                const glm::vec2 p = c.coneSpots[size_t(i)];
                if (glm::length(p - eye) < 150.0f)
                    out.push_back({m_cone.get(), yawMat(float(i) * 0.9f), glm::vec3(p.x, std::max(0.0f, w.groundHeight(p)), p.y)});
            }

        if (c.kind == CrewKind::Forestry) {
            if (truckNear) {
                // The chipper on the truck's pintle hitch, following it.
                const glm::vec3 hitch = pos + rot * glm::vec3(0.0f, 0.0f, -a->halfLength);
                out.push_back({m_chipper.get(), glm::mat3_cast(rot), hitch});
                if (c.chipperOn) {
                    // Chips arcing out of the spout's hood into the box: a stream when it's chewing
                    // brush, a dribble when it's idling.
                    const int n = c.infeed > 0.05f ? 14 : 3;
                    for (int k = 0; k < n; ++k) {
                        const float life = 0.55f, age = std::fmod(time + float(k) * life / float(n), life) / life;
                        const glm::vec3 local{(hash01(uint32_t(k) * 7919u) - 0.5f) * 0.5f * age, 3.3f + 0.4f * age - 1.6f * age * age,
                                              0.55f + 2.2f * age};
                        const float s = 0.035f + 0.02f * hash01(uint32_t(k) * 104729u);
                        out.push_back({m_chip.get(), glm::mat3_cast(rot) * glm::mat3(s), hitch + rot * local});
                    }
                    if (c.infeed > 0.05f) // the brush going in
                        out.push_back({m_brush.get(), glm::mat3_cast(rot) * glm::mat3(0.8f, 0, 0, 0, 0.8f, 0, 0, 0, 0.6f * c.infeed),
                                       hitch + rot * glm::vec3(0.0f, 0.1f, -5.0f + 2.2f * (1.0f - c.infeed))});
                }
            }
            // Saws in the sawyers' hands, a spray of sawdust off the cut; brush behind the feeder.
            for (size_t i = 0; i < c.people.size(); ++i) {
                bool running = false;
                const int tool = CityServices::forestryTool(c, i, &running);
                if (!tool)
                    continue;
                const Pedestrian* p = sim.pedestrians().find(c.people[i]);
                if (!p || p->hidden || glm::length(glm::vec2(p->position.x, p->position.z) - eye) > 140.0f)
                    continue;
                if (tool == 1) {
                    const float buzz = running ? 0.004f * std::sin(time * 140.0f + float(i)) : 0.0f;
                    const float swing = running ? 0.18f * std::sin(time * 1.7f + float(i) * 2.0f) : 0.0f;
                    out.push_back({m_chainsaw.get(), yawMat(p->yaw + swing), p->position + glm::vec3(0.0f, buzz, 0.0f)});
                    if (running)
                        for (int k = 0; k < 5; ++k) {
                            const float life = 0.8f, age = std::fmod(time + float(k) * life / 5.0f, life) / life;
                            const glm::vec3 tip = p->position + yawMat(p->yaw + swing) * glm::vec3(0.11f + 0.35f * age, 0.62f - 0.3f * age,
                                                                                                   0.9f + 0.5f * age);
                            out.push_back({m_dust.get(), glm::mat3(0.12f + age * 0.35f), tip,
                                           glm::vec4(0.25f * (1.0f - age), 0.0f, 0.0f, 288.0f)});
                        }
                } else if (tool == 2) {
                    out.push_back({m_brush.get(), yawMat(p->yaw), p->position}); // (trailing behind, butt end in the hands)
                } else if (tool == 3) {
                    // (The rake is the Rake activity's own prop.)
                }
            }
        }

        if (c.kind == CrewKind::WaterPump && truckNear) {
            // Hoses from the pump at the back of the truck: suction (stiff, black) into the water,
            // discharge (blue lay-flat) to the inlet, laid out as far as they've been walked.
            const glm::vec3 pump = pos + rot * glm::vec3(0.0f, 1.6f, -a->halfLength + 0.3f);
            const glm::vec3 drop = pos + rot * glm::vec3(0.0f, 0.15f, -a->halfLength - 0.6f);
            auto lay = [&](glm::vec2 end, float laid, const Mesh* mesh, float r, bool full) {
                if (laid <= 0.0f)
                    return;
                const glm::vec2 from(drop.x, drop.z);
                const glm::vec2 to = glm::mix(from, end, laid);
                const float rr = full ? r : r * (mesh == m_hoseBlue.get() ? 0.45f : 1.0f); // lay-flat fills out under pressure
                out.push_back({mesh, rodBetween(pump, drop, r), pump});
                const int segs = std::max(1, int(glm::length(to - from) / 1.5f));
                glm::vec3 prev = drop;
                for (int k = 1; k <= segs; ++k) {
                    const float t = float(k) / float(segs);
                    const glm::vec2 q = glm::mix(from, to, t);
                    const float wob = 0.25f * std::sin(t * 9.0f + float(c.id));
                    const glm::vec2 side = glm::normalize(glm::vec2(-(to - from).y, (to - from).x) + glm::vec2(1e-4f));
                    const glm::vec2 qq = q + side * wob * (1.0f - t) * t * 4.0f;
                    const glm::vec3 here{qq.x, std::max(w.groundHeight(qq), 0.0f) + rr, qq.y};
                    out.push_back({mesh, rodBetween(prev, here, rr), prev});
                    prev = here;
                }
            };
            lay(c.suctionEnd, c.suctionOut, m_hoseBlack.get(), 0.08f, true);
            lay(c.dischargeEnd, c.dischargeOut, m_hoseBlue.get(), 0.07f, c.pumping);
            if (c.pumping) // exhaust off the stack while it runs
                for (int k = 0; k < 3; ++k) {
                    const float life = 1.6f, age = std::fmod(time + float(k) * life / 3.0f, life) / life;
                    const glm::vec3 stack = pos + rot * glm::vec3(0.4f, 2.95f + age * 1.2f, -a->halfLength + 1.7f);
                    out.push_back({m_dust.get(), glm::mat3(0.2f + age * 0.6f), stack, glm::vec4(0.12f * (1.0f - age), 0.0f, 0.0f, 288.0f)});
                }
        }

        if (c.kind == CrewKind::Sewer && !c.people.empty()) {
            // The lid hook, from the worker's hands to the lid while he's on it.
            const Pedestrian* p = sim.pedestrians().find(c.people.front());
            if (p && !p->hidden && !c.jobs.empty() && (c.jobs[0].stage == 121 || c.jobs[0].stage == 122)) { // (SewHook, SewDrag: StormCrews.cpp)
                glm::vec2 lid = c.lidAt;
                for (const auto& m : sim.stormDamage().messes())
                    if (m.id == c.stormTarget)
                        lid = glm::mix(c.lidAt, c.holeAt, m.lidBack);
                const glm::vec3 hands = p->position + yawMat(p->yaw) * glm::vec3(0.0f, 0.75f, 0.35f);
                const glm::vec3 hook{lid.x, w.groundHeight(lid) + 0.04f, lid.y};
                out.push_back({m_steelRod.get(), rodBetween(hands, hook, 0.016f), hands});
            }
        }

        if (c.kind == CrewKind::LineCrew && c.stormJob && truckNear && c.lift > 0.5f) {
            // A pole going up: the winch line from under the bucket down to its upper third.
            for (const weather::Downed& d : sim.stormDamage().downed()) {
                if (d.kind != weather::DownKind::Pole || glm::length(glm::vec2(d.base.x - c.pole.base.x, d.base.z - c.pole.base.z)) > 0.6f)
                    continue;
                const glm::vec3 axis(d.dir.x * std::sin(d.angle), std::cos(d.angle), d.dir.y * std::sin(d.angle));
                const glm::vec3 hook = d.foot() + axis * (std::max(d.height - d.pivot, 1.0f) * 0.62f);
                const glm::vec3 floor = pos + rot * boomBucketFloor(BoomShape{}, c.boom);
                out.push_back({m_hoseBlack.get(), rodBetween(hook, floor - glm::vec3(0.0f, 0.2f, 0.0f), 0.012f), hook});
            }
        }
    }
}

} // namespace sandbox::city
