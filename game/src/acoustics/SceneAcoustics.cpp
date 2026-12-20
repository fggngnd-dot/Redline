#include "SceneAcoustics.h"

#include "Island.h"
#include "World.h"
#include "places/PlaceSystem.h"

#include <redline/physics/PhysicsWorld.h>

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>

#include <glm/geometric.hpp>

#include <functional>
#include <string>
#include <vector>

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <iterator>
#include <vector>

namespace sandbox {

using redline::audio::Blocking;
using redline::audio::Placement;

namespace {
SceneAcoustics* g_current = nullptr;
constexpr float kRayRange = 150.0f;  // m: past this the static world may not be loaded
constexpr int kRayBudget = 120;      // rays per frame
constexpr float kRecast = 0.12f;     // s between a lasting sound's ray checks
constexpr float kGlide = 0.15f;      // s for blocking to settle
constexpr int kMaxBendTries = 16;    // A6 pathing: bend points tried per sound (up to 2 rays each)

// How tall a city block's buildings stand (m above the ground), from how dense the city is there.
float roofHeight(float density, bool landmark)
{
    if (landmark)
        return 60.0f;
    return 6.0f + 110.0f * std::pow(std::clamp(density, 0.0f, 1.0f), 1.6f);
}
} // namespace

SceneAcoustics::SceneAcoustics()
{
    m_listener.updateAir();
    for (float& d : m_probeDist)
        d = 1e9f;
    for (glm::vec3& n : m_probeNormal)
        n = glm::vec3(0.0f);
}

glm::vec3 SceneAcoustics::probeDirection(int i)
{
    // 16 level (a little up, so the street doesn't count as a wall), 8 at 35 degrees, 6 at 65, 2 near straight up.
    float el, az;
    if (i < 16) {
        el = 0.06f;
        az = float(i) / 16.0f * 6.2831853f;
    } else if (i < 24) {
        el = 0.61f;
        az = (float(i - 16) + 0.5f) / 8.0f * 6.2831853f;
    } else if (i < 30) {
        el = 1.13f;
        az = float(i - 24) / 6.0f * 6.2831853f;
    } else {
        el = 1.50f;
        az = float(i - 30) * 3.14159265f;
    }
    return glm::vec3(std::cos(el) * std::sin(az), std::sin(el), std::cos(el) * std::cos(az));
}

SceneAcoustics::~SceneAcoustics()
{
    if (g_current == this)
        g_current = nullptr;
}

SceneAcoustics* SceneAcoustics::current() { return g_current; }
void SceneAcoustics::makeCurrent() { g_current = this; }

void SceneAcoustics::update(const glm::vec3& position, const glm::vec3& forward, const glm::vec3& up, float temperatureC,
                            float humidity, const redline::physics::PhysicsWorld* physics, const World* world, float dt)
{
    m_physics = physics;
    m_world = world;
    m_dt = std::clamp(dt, 0.0f, 0.25f);
    ++m_frame;
    m_raysFrame = 0;
    m_listener.position = position;
    const glm::vec3 f = glm::length(forward) > 1e-4f ? glm::normalize(forward) : glm::vec3(0.0f, 0.0f, -1.0f);
    glm::vec3 r = glm::cross(f, up);
    r = glm::length(r) > 1e-4f ? glm::normalize(r) : glm::vec3(1.0f, 0.0f, 0.0f);
    m_listener.forward = f;
    m_listener.right = r;
    m_listener.up = glm::normalize(glm::cross(r, f));
    // How fast the ears move (smoothed: a camera snap isn't a sonic boom).
    if (m_havePos && dt > 1e-4f) {
        glm::vec3 v = (position - m_lastPos) / dt;
        if (glm::length(v) > 120.0f)
            v = glm::vec3(0.0f); // a teleport
        m_listener.velocity += (v - m_listener.velocity) * std::min(1.0f, dt / 0.12f);
    }
    m_lastPos = position;
    m_havePos = true;
    // The air: only recompute the absorption curve when it changes enough to hear.
    if (std::abs(temperatureC - m_listener.air.temperatureC) > 0.5f || std::abs(humidity - m_listener.air.humidity) > 2.0f) {
        m_listener.air.temperatureC = temperatureC;
        m_listener.air.humidity = humidity;
        m_listener.updateAir();
    }
    updateProbe();
    updateEnvironment();
    // Forget lasting sounds nobody has asked about for a couple of seconds.
    if (m_frame % 60 == 0)
        for (auto it = m_lasting.begin(); it != m_lasting.end();)
            it = (m_frame - it->second.frame > 120) ? m_lasting.erase(it) : std::next(it);
}

void SceneAcoustics::updateProbe()
{
    m_probe.indoors = false;
    if (m_world)
        for (const PlaceSite& s : m_world->placeSites())
            if (s.valid() && m_listener.position.x > s.x0 && m_listener.position.x < s.x1 && m_listener.position.z > s.z0 &&
                m_listener.position.z < s.z1 && m_listener.position.y < 12.0f)
                m_probe.indoors = true;
    if (!m_physics)
        return;
    constexpr float kRange = 80.0f;
    for (int k = 0; k < 8; ++k) {
        const int i = m_probeNext;
        m_probeNext = (m_probeNext + 1) % kProbeRays;
        const glm::vec3 to = m_listener.position + probeDirection(i) * kRange;
        ++m_raysFrame;
        ++m_raysTotal;
        const auto hit = m_physics->castRay(m_listener.position, to, true);
        m_probeDist[i] = hit.hit ? std::max(0.3f, hit.fraction * kRange) : 1e9f;
        m_probeNormal[i] = hit.hit ? hit.normal : glm::vec3(0.0f);
        if (m_probeNext == 0)
            m_probeReady = true;
    }
}

void SceneAcoustics::updateEnvironment()
{
    using redline::audio::Space;
    m_env = redline::audio::EnvironmentParams{};
    Probe& pr = m_probe;
    const bool indoors = pr.indoors;
    // Each ray's hit, sorted into walls and ceilings by which way the surface faces.
    float d[kProbeRays];
    bool roof[kProbeRays];
    for (int i = 0; i < kProbeRays; ++i) {
        const bool hit = m_probeDist[i] < 1e8f;
        roof[i] = hit && m_probeNormal[i].y < -0.5f;
        const bool wall = hit && std::abs(m_probeNormal[i].y) <= 0.5f;
        d[i] = wall ? m_probeDist[i] : 1e9f; // walls only
    }
    // Level rays: walls.
    int hits = 0;
    float sum = 0.0f;
    for (int i = 0; i < 16; ++i)
        if (d[i] < 60.0f) {
            ++hits;
            sum += d[i];
        }
    pr.enclosure = float(hits) / 16.0f;
    pr.meanWall = hits ? sum / float(hits) : 1e9f;
    pr.narrow = 1e9f;
    pr.length = 0.0f;
    for (int i = 0; i < 8; ++i) {
        const float w = (d[i] < 60.0f && d[i + 8] < 60.0f) ? d[i] + d[i + 8] : 1e9f;
        pr.narrow = std::min(pr.narrow, w);
        pr.length = std::max(pr.length, w);
    }
    // Overhead: sky, a roof, or the walls of a deep canyon (half open).
    float open = 0.0f;
    int high = 0;
    pr.ceiling = 1e9f;
    for (int i = 0; i < kProbeRays; ++i) {
        const glm::vec3 dir = probeDirection(i);
        if (roof[i])
            pr.ceiling = std::min(pr.ceiling, m_probeDist[i] * dir.y);
        if (i < 16)
            continue;
        ++high;
        if (roof[i] && m_probeDist[i] < 40.0f)
            continue;
        open += d[i] < 40.0f ? 0.6f : 1.0f;
    }
    pr.sky = open / float(std::max(high, 1));
    if (!m_physics) { // nothing to measure with: guess from the map
        pr.sky = indoors ? 0.0f : 1.0f;
        pr.enclosure = indoors ? 1.0f : 0.0f;
    }

    auto smooth = [](float a, float b, float x) {
        const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    };
    auto& w = m_env.weight;
    float wet = 0.0f;
    const float roofed = indoors ? 1.0f : smooth(0.55f, 0.1f, pr.sky);
    if (m_insideCar) {
        w[size_t(Space::Car)] = 1.0f;
        wet = 0.35f;
    } else if (indoors) {
        // Small rooms, big halls, tall narrow stairwells.
        const float size = pr.meanWall < 1e8f ? pr.meanWall : 6.0f;
        const float tall = pr.ceiling < 1e8f ? pr.ceiling : 3.0f;
        const float big = smooth(6.0f, 16.0f, size);
        const float stair = smooth(6.0f, 12.0f, tall) * smooth(10.0f, 5.0f, pr.narrow < 1e8f ? pr.narrow : 20.0f);
        w[size_t(Space::Room)] = (1.0f - big) * (1.0f - stair);
        w[size_t(Space::Hall)] = big * (1.0f - stair);
        w[size_t(Space::Stairwell)] = stair;
        wet = 0.35f + 0.25f * big;
    } else {
        const float urban = m_world ? smooth(0.12f, 0.45f, m_world->density(glm::vec2(m_listener.position.x, m_listener.position.z))) : 0.5f;
        // Under a roof: a tunnel (long and narrow), an underpass (short), a parking garage (low and wide).
        const float narrowRoof = smooth(28.0f, 12.0f, pr.narrow);
        const float longRoof = pr.length > 1e8f ? 1.0f : smooth(30.0f, 80.0f, pr.length);
        const float low = pr.ceiling < 1e8f ? smooth(6.0f, 3.2f, pr.ceiling) : 0.0f;
        const float wide = pr.meanWall < 1e8f ? smooth(10.0f, 25.0f, pr.meanWall) : 1.0f;
        w[size_t(Space::Tunnel)] = roofed * narrowRoof * longRoof * (1.0f - low * wide);
        w[size_t(Space::Underpass)] = roofed * (1.0f - narrowRoof * longRoof) * (1.0f - low * wide);
        w[size_t(Space::Garage)] = roofed * low * wide;
        // Open to the sky: an alley between close walls, a street between blocks, the woods.
        const float sky = 1.0f - roofed;
        const float alley = smooth(16.0f, 9.0f, pr.narrow);
        const float walled = smooth(0.15f, 0.6f, pr.enclosure);
        w[size_t(Space::Alley)] = sky * alley * walled;
        w[size_t(Space::Street)] = sky * (1.0f - alley) * std::max(walled, urban * 0.6f);
        w[size_t(Space::Woods)] = sky * (1.0f - urban) * (1.0f - walled);
        wet = roofed * 0.8f + sky * (0.12f + 0.38f * walled * (0.5f + 0.5f * alley) + 0.12f * urban) * (1.0f - 0.3f * (1.0f - urban) * (1.0f - walled));
    }
    m_env.wet = wet;

    // Early reflections: each wall answers from its own way, after the round trip.
    const float c = redline::audio::speedOfSound(m_listener.air.temperatureC);
    struct Echo {
        float delay, gain, pan;
    };
    std::vector<Echo> echoes;
    echoes.reserve(48);
    auto panOf = [&](const glm::vec3& dir) { return std::clamp(glm::dot(dir, m_listener.right), -1.0f, 1.0f); };
    for (int i = 0; i < kProbeRays; ++i) {
        const float dist = m_probeDist[i];
        if (dist > 50.0f || m_probeNormal[i].y > 0.5f)
            continue; // nothing there, or the ground (the dry sound already has its own bounce)
        const glm::vec3 dir = probeDirection(i);
        // Brick and concrete give back ~70% of the sound; the farther the wall, the weaker
        // its echo; a wall met at a slant sends it on elsewhere (only a square-on wall answers).
        const float square = std::abs(glm::dot(dir, m_probeNormal[i]));
        const float facing = square * square * square;
        const float g = 0.7f * std::min(1.0f, 2.5f / (2.0f * dist)) * facing * (i < 16 ? 1.0f : 0.6f);
        echoes.push_back({2.0f * dist / c, g, panOf(dir)});
    }
    // Two facing walls: the sound bounces between them (an alley's flutter).
    for (int i = 0; i < 8; ++i)
        if (d[i] < 25.0f && d[i + 8] < 25.0f) {
            const float span = d[i] + d[i + 8];
            const float g1 = 0.7f * 0.7f * std::min(1.0f, 2.5f / (2.0f * span));
            echoes.push_back({2.0f * span / c, g1, 0.0f});
            echoes.push_back({(2.0f * span + 2.0f * std::min(d[i], d[i + 8])) / c, g1 * 0.6f,
                              d[i] < d[i + 8] ? panOf(probeDirection(i)) : panOf(probeDirection(i + 8))});
            echoes.push_back({4.0f * span / c, g1 * 0.45f, 0.0f});
        }
    // Echoes within a millisecond of each other are one wall seen by two rays: keep the stronger.
    std::sort(echoes.begin(), echoes.end(), [](const Echo& a, const Echo& b) { return a.delay < b.delay; });
    std::vector<Echo> merged;
    for (const Echo& e : echoes)
        if (!merged.empty() && e.delay - merged.back().delay < 0.001f) {
            if (e.gain > merged.back().gain)
                merged.back() = e;
        } else {
            merged.push_back(e);
        }
    echoes.swap(merged);
    std::sort(echoes.begin(), echoes.end(), [](const Echo& a, const Echo& b) { return a.gain > b.gain; });
    m_env.reflectionCount = std::min<int>(int(echoes.size()), redline::audio::kMaxReflections);
    for (int i = 0; i < m_env.reflectionCount; ++i)
        m_env.reflections[size_t(i)] = {echoes[size_t(i)].delay, echoes[size_t(i)].gain, echoes[size_t(i)].pan};
    m_env.early = m_insideCar ? 0.0f : 0.9f * std::max(pr.enclosure, 1.0f - pr.sky);
}

bool SceneAcoustics::rayBlocked(const glm::vec3& from, const glm::vec3& to)
{
    ++m_raysFrame;
    ++m_raysTotal;
    const auto hit = m_physics->castRay(from, to, true);
    if (!hit.hit)
        return false;
    // A hit right at the source is what it stands on or in, not in the way.
    return glm::length(hit.point - to) > 0.8f;
}

Blocking SceneAcoustics::rayBlocking(const glm::vec3& at)
{
    Blocking b;
    const glm::vec3 from = m_listener.position;
    const glm::vec3 to = at + glm::vec3(0.0f, 0.5f, 0.0f);
    const glm::vec3 d = to - from;
    const float len = glm::length(d);
    if (len < 1.0f)
        return b;
    // The centre ray: where it hits says where the obstacle is along the line.
    ++m_raysFrame;
    ++m_raysTotal;
    const auto centre = m_physics->castRay(from, to, true);
    if (!centre.hit || glm::length(centre.point - to) <= 0.8f) {
        // Clear for the rays, but a shut door has no collision unless it is
        // locked: a line through a shut doorway is muffled by the door.
        for (const SoundPortal& portal : m_portals) {
            const glm::vec3 q = portal.centre - from;
            const float t = std::clamp(glm::dot(q, d) / (len * len), 0.0f, 1.0f);
            if (glm::length(from + d * t - portal.centre) < portal.radius && portal.open < 0.95f)
                b.occlusion = std::max(b.occlusion, 0.7f * (1.0f - portal.open));
        }
        return b;
    }
    // Audio A6 portals: through a nearby doorway first (a wall has no way
    // round, but the shop's door does). Doors are tried nearest the line first.
    {
        struct Near {
            const SoundPortal* portal;
            float path;
        };
        std::array<Near, 6> near{};
        size_t n = 0;
        for (const SoundPortal& portal : m_portals) {
            const float path = glm::length(portal.centre - from) + glm::length(to - portal.centre);
            if (path > len * 2.0f + 20.0f)
                continue;
            if (n < near.size())
                near[n++] = {&portal, path};
            else {
                auto worst = std::max_element(near.begin(), near.end(), [](const Near& a, const Near& c) { return a.path < c.path; });
                if (path < worst->path)
                    *worst = {&portal, path};
            }
        }
        std::sort(near.begin(), near.begin() + long(n), [](const Near& a, const Near& c) { return a.path < c.path; });
        for (size_t i = 0; i < n && i < 3 && m_raysFrame + 2 <= kRayBudget; ++i) {
            const SoundPortal& portal = *near[i].portal;
            if (rayBlocked(from, portal.centre) || rayBlocked(portal.centre, to))
                continue;
            b.bends = true;
            b.via = portal.centre;
            b.doorway = true;
            b.obstruction = 0.8f;
            b.occlusion = 0.7f * (1.0f - portal.open); // a shut door: muffled, but louder than the wall
            return b;
        }
    }
    // Audio A6 pathing: look for the shortest way round. At the obstacle and
    // halfway along the line, each side and over the top: the widest bend
    // (24 m out, or 16 m up) first; if even that is blocked that way is shut,
    // otherwise narrow it down to the tightest clear one. The shortest clear
    // two-leg path is where the sound comes from. None: through the wall.
    glm::vec3 side = glm::cross(d / len, glm::vec3(0.0f, 1.0f, 0.0f));
    side = glm::length(side) > 1e-3f ? glm::normalize(side) : glm::vec3(1.0f, 0.0f, 0.0f);
    const float tHit = std::clamp(glm::length(centre.point - from) / len, 0.15f, 0.85f);
    int tests = 0;
    auto clearVia = [&](const glm::vec3& p) {
        ++tests;
        return !rayBlocked(from, p) && !rayBlocked(p, to);
    };
    bool found = false;
    glm::vec3 best(0.0f);
    float bestPath = 1e9f;
    const float widths[] = {24.0f, 10.0f, 5.0f, 2.0f}; // 16 between 24 and 10
    for (float t : {tHit, 0.5f}) {
        if (t != tHit && std::abs(t - tHit) < 0.12f)
            continue; // the same place twice
        const glm::vec3 base = from + d * t;
        const glm::vec3 dirs[3] = {side, -side, glm::vec3(0.0f, 1.0f, 0.0f)};
        for (int k = 0; k < 3; ++k) {
            const float scale = k == 2 ? 16.0f / 24.0f : 1.0f; // over the top: 16, 6.7, 3.3, 1.3 m
            if (tests >= kMaxBendTries || m_raysFrame + 2 > kRayBudget)
                break;
            glm::vec3 clear(0.0f);
            if (!clearVia(base + dirs[k] * (widths[0] * scale))) {
                continue; // shut that way
            }
            clear = base + dirs[k] * (widths[0] * scale);
            // 24 is clear: is 10? then 5, then 2; if 10 isn't, try 16.
            if (tests < kMaxBendTries && clearVia(base + dirs[k] * (widths[1] * scale))) {
                clear = base + dirs[k] * (widths[1] * scale);
                for (int w = 2; w < 4 && tests < kMaxBendTries; ++w) {
                    if (!clearVia(base + dirs[k] * (widths[w] * scale)))
                        break;
                    clear = base + dirs[k] * (widths[w] * scale);
                }
            } else if (tests < kMaxBendTries && clearVia(base + dirs[k] * (16.0f * scale))) {
                clear = base + dirs[k] * (16.0f * scale);
            }
            const float path = glm::length(clear - from) + glm::length(to - clear);
            if (path < bestPath) {
                bestPath = path;
                best = clear;
                found = true;
            }
        }
    }
    if (found && bestPath < len * 3.0f + 30.0f) {
        // How sharply it bends: the high end fades the more it turns (a few
        // degrees past a post: about -4 dB, dull above ~4 kHz; 90 round a
        // building's corner: the full -5 dB and ~2.5 kHz).
        const glm::vec3 a = glm::normalize(best - from), c = glm::normalize(to - best);
        const float turn = std::acos(std::clamp(glm::dot(a, c), -1.0f, 1.0f)); // radians
        b.bends = true;
        b.via = best;
        b.obstruction = std::clamp(0.8f + turn / 4.0f, 0.8f, 1.0f);
        return b;
    }
    b.occlusion = 1.0f; // walled off: through the wall
    return b;
}

Blocking SceneAcoustics::farBlocking(const glm::vec3& at) const
{
    Blocking b;
    if (!m_world)
        return b;
    const glm::vec3 from = m_listener.position;
    const glm::vec3 d = at - from;
    const float len = glm::length(glm::vec2(d.x, d.z));
    if (len < 20.0f)
        return b;
    // Hills in the way.
    const Island& island = m_world->island();
    float hill = 0.0f;
    for (int i = 1; i < 16; ++i) {
        const float t = float(i) / 16.0f;
        const glm::vec3 p = from + d * t;
        const float ground = island.heightAt(glm::vec2(p.x, p.z));
        hill = std::max(hill, (ground - p.y - 0.5f) / 10.0f); // the ground rising above the line
    }
    b.occlusion = std::clamp(hill, 0.0f, 1.0f);
    // Buildings in the way: each city block the line passes below the roofs of.
    const int steps = std::min(200, int(len / 12.0f));
    int lastBx = INT32_MIN, lastBz = INT32_MIN, blocks = 0;
    for (int i = 1; i < steps; ++i) {
        const float t = float(i) / float(steps);
        if (t * len < 10.0f || (1.0f - t) * len < 10.0f)
            continue; // the ends: the block you or the source stand in
        const glm::vec3 p = from + d * t;
        const glm::vec2 q(p.x, p.z);
        const int bx = m_world->blockX(q.x), bz = m_world->blockZ(q.y);
        if (bx == lastBx && bz == lastBz)
            continue;
        const BlockKind kind = m_world->blockKind(bx, bz);
        if (kind != BlockKind::Urban && kind != BlockKind::Landmark)
            continue;
        const glm::vec2 lo = m_world->blockMin(bx, bz);
        const float size = m_world->settings().blockSize;
        if (q.x < lo.x + 3.0f || q.y < lo.y + 3.0f || q.x > lo.x + size - 3.0f || q.y > lo.y + size - 3.0f)
            continue; // in the street between the blocks
        const float roof = m_world->groundHeight(q) + roofHeight(m_world->density(q), kind == BlockKind::Landmark);
        if (p.y < roof) {
            ++blocks;
            lastBx = bx;
            lastBz = bz;
        }
    }
    if (blocks >= 2)
        b.occlusion = std::max(b.occlusion, 1.0f);
    else if (blocks == 1)
        b.occlusion = std::max(b.occlusion, 0.75f); // one building: some comes over and round it
    return b;
}

Blocking SceneAcoustics::blockingTo(const glm::vec3& at)
{
    const float dist = glm::length(at - m_listener.position);
    if (m_physics && dist < kRayRange && m_raysFrame + 9 <= kRayBudget)
        return rayBlocking(at);
    return farBlocking(at);
}

Placement SceneAcoustics::place(const glm::vec3& at, const glm::vec3& velocity)
{
    return redline::audio::place(m_listener, at, velocity, blockingTo(at));
}

Placement SceneAcoustics::placeLasting(uint64_t key, const glm::vec3& at, const glm::vec3& velocity)
{
    Lasting& l = m_lasting[key];
    const bool fresh = l.frame == 0;
    l.frame = m_frame;
    l.age += m_dt;
    const float dist = glm::length(at - m_listener.position);
    const bool rays = m_physics && dist < kRayRange;
    if (l.age >= kRecast && (!rays || m_raysFrame + 9 <= kRayBudget)) {
        l.target = rays ? rayBlocking(at) : farBlocking(at);
        l.age = 0.0f;
    }
    if (fresh)
        l.now = l.target;
    const float k = std::min(1.0f, m_dt / kGlide);
    l.now.occlusion += (l.target.occlusion - l.now.occlusion) * k;
    l.now.obstruction += (l.target.obstruction - l.now.obstruction) * k;
    // The bend point glides too (kept as an offset from the source, so a car
    // that drives on carries it along), and how much it counts fades in and
    // out: a corner you walk past swings smoothly back to the straight line.
    if (l.target.bends) {
        const glm::vec3 offset = l.target.via - at;
        if (l.bendWeight < 0.01f)
            l.via = offset;
        l.via += (offset - l.via) * k;
    } else {
        l.via -= l.via * k;
    }
    l.bendWeight += ((l.target.bends ? 1.0f : 0.0f) - l.bendWeight) * k;
    l.now.bends = l.bendWeight > 0.01f;
    l.now.doorway = l.target.doorway;
    l.now.via = at + l.via * l.bendWeight;
    return redline::audio::place(m_listener, at, velocity, l.now);
}

redline::audio::OneShotVoice::Params placedOneShot(const glm::vec3& at, const glm::vec3& listener, const glm::vec3& right,
                                                   float gain, float pitch, float cutoffHz, const glm::vec3& velocity)
{
    if (SceneAcoustics* a = SceneAcoustics::current())
        return redline::audio::OneShotVoice::placed(a->place(at, velocity), gain, pitch);
    redline::audio::OneShotVoice::Params p;
    const glm::vec3 d = at - listener;
    const float dist = glm::length(d);
    p.gain = gain;
    p.pitch = pitch;
    p.cutoffHz = cutoffHz;
    p.pan = dist > 0.5f ? glm::dot(d / dist, right) * 0.75f : 0.0f;
    p.delay = dist / 343.0f;
    return p;
}

void placeLoop(redline::audio::LoopVoice& voice, uint64_t key, const glm::vec3& at, const glm::vec3& listener,
               const glm::vec3& right, float gain, float pitch, float cutoffHz, float fallbackCutoffHz,
               const glm::vec3& velocity)
{
    if (SceneAcoustics* a = SceneAcoustics::current()) {
        voice.place(a->placeLasting(key, at, velocity), gain, pitch, cutoffHz);
        return;
    }
    const glm::vec3 d = at - listener;
    const float dist = glm::length(d);
    voice.gain = gain;
    voice.pitch = pitch;
    voice.cutoffHz = std::min(cutoffHz, fallbackCutoffHz);
    voice.pan = dist > 0.5f ? glm::dot(d / dist, right) * 0.7f : 0.0f;
}

} // namespace sandbox

// ---- Listening demo -------------------------------------------------------------

namespace sandbox {

bool renderAcousticsDemo(const std::string& path, bool phones)
{
    using namespace redline::audio;
    SoundBank& bank = SoundBank::shared();
    AudioDevice device(false);
    const float rate = device.sampleRate();
    redline::physics::PhysicsWorld world;
    // A brick wall 12 m ahead, 40 m wide and 10 m tall: the second gunshot is fired behind it.
    {
        JPH::RefConst<JPH::Shape> floor = new JPH::BoxShape(JPH::Vec3(300, 1, 300));
        world.addStatic(floor.GetPtr(), {0, -1, 0});
        JPH::RefConst<JPH::Shape> wall = new JPH::BoxShape(JPH::Vec3(20, 5, 0.3f));
        world.addStatic(wall.GetPtr(), {0, 5, -12});
        world.step(1.0f / 60.0f);
    }
    SceneAcoustics acoustics;
    SceneAcoustics* before = SceneAcoustics::current();
    acoustics.makeCurrent();
    setHeadphones(phones);
    std::vector<float> all;
    const glm::vec3 ear(0.0f, 1.7f, 0.0f);
    auto run = [&](float seconds, const std::function<void(float)>& each) {
        const int block = int(rate / 100.0f);
        const int blocks = int(seconds * 100.0f);
        std::vector<float> buf(size_t(block) * 2);
        for (int b = 0; b < blocks; ++b) {
            acoustics.update(ear, {0, 0, -1}, {0, 1, 0}, 18.0f, 65.0f, &world, nullptr, 0.01f);
            each(float(b) * 0.01f);
            std::fill(buf.begin(), buf.end(), 0.0f);
            device.mix(buf.data(), block);
            all.insert(all.end(), buf.begin(), buf.end());
        }
    };
    // 1) A police siren drives past left to right at 25 m/s (90 km/h), 8 m in front: Doppler and direction.
    if (ClipPtr siren = bank.get("cars/siren_police")) {
        auto v = std::make_shared<LoopVoice>(siren);
        device.add(v);
        run(8.0f, [&](float t) {
            const glm::vec3 at(-100.0f + 25.0f * t, 1.2f, -8.0f);
            placeLoop(*v, 1, at, ear, {1, 0, 0}, 0.9f / (1.0f + (glm::length(at - ear) / 30.0f) * (glm::length(at - ear) / 30.0f)), 1.0f,
                      20000.0f, 20000.0f, glm::vec3(25.0f, 0.0f, 0.0f));
        });
        device.remove(v.get());
        run(0.6f, [](float) {});
    }
    // 2) Footsteps walking a circle round you: front, right, behind, left.
    {
        const auto steps = bank.takes("steps/concrete_walk");
        int n = 0;
        run(6.0f, [&](float t) {
            if (steps.empty() || int(t / 0.5f) < n)
                return;
            const float a = t / 6.0f * 6.2831853f;
            const glm::vec3 at(std::sin(a) * 3.0f, 0.0f, -std::cos(a) * 3.0f);
            device.add(std::make_shared<OneShotVoice>(steps[size_t(n) % steps.size()],
                                                      placedOneShot(at, ear, {1, 0, 0}, 0.8f, 1.0f, 20000.0f)));
            ++n;
        });
    }
    // 3) The same pistol shot 30 m away: in the open, then behind the wall, then 400 m off down the range.
    if (const auto shots = bank.takes("guns/pistol"); !shots.empty()) {
        const glm::vec3 spots[3] = {{-25.0f, 1.4f, 16.0f}, {0.0f, 1.4f, -30.0f}, {150.0f, 1.4f, 370.0f}};
        for (const glm::vec3& at : spots) {
            bool fired = false;
            run(2.2f, [&](float) {
                if (fired)
                    return;
                fired = true;
                device.add(std::make_shared<OneShotVoice>(shots[0], placedOneShot(at, ear, {1, 0, 0}, 0.9f / (1.0f + glm::length(at - ear) / 10.0f) * 6.0f, 1.0f, 20000.0f)));
            });
        }
    }
    // 4) Spaces (audio A2): the same steps and shot in an open field, an alley, a tunnel and a parking garage.
    device.environment().load(bank);
    struct Room {
        std::vector<std::pair<glm::vec3, glm::vec3>> boxes; // centre, half size
    };
    const Room rooms[4] = {
        {},
        {{{{-2.8f, 10, 0}, {0.3f, 10, 60}}, {{2.8f, 10, 0}, {0.3f, 10, 60}}}},
        {{{{-4.3f, 3, 0}, {0.3f, 3, 150}}, {{4.3f, 3, 0}, {0.3f, 3, 150}}, {{0, 6.3f, 0}, {4.6f, 0.3f, 150}}}},
        {{{{0, 3.0f, 0}, {45, 0.3f, 45}}, {{-45, 1.5f, 0}, {0.3f, 1.5f, 45}}, {{45, 1.5f, 0}, {0.3f, 1.5f, 45}}, {{0, 1.5f, -45}, {45, 1.5f, 0.3f}},
          {{0, 1.5f, 45}, {45, 1.5f, 0.3f}}}},
    };
    const auto steps = bank.takes("steps/concrete_walk");
    const auto shots = bank.takes("guns/pistol");
    for (const Room& room : rooms) {
        redline::physics::PhysicsWorld space;
        JPH::RefConst<JPH::Shape> floor = new JPH::BoxShape(JPH::Vec3(300, 1, 300));
        space.addStatic(floor.GetPtr(), {0, -1, 0});
        std::vector<JPH::RefConst<JPH::Shape>> keep;
        for (const auto& [c, h] : room.boxes) {
            keep.push_back(new JPH::BoxShape(JPH::Vec3(h.x, h.y, h.z)));
            space.addStatic(keep.back().GetPtr(), c);
        }
        space.step(1.0f / 60.0f);
        for (int i = 0; i < 8; ++i)
            acoustics.update(ear, {0, 0, -1}, {0, 1, 0}, 18.0f, 65.0f, &space, nullptr, 0.01f);
        int n = 0;
        bool shot = false;
        const int block = int(rate / 100.0f);
        std::vector<float> buf(size_t(block) * 2);
        for (int b = 0; b < 500; ++b) {
            acoustics.update(ear, {0, 0, -1}, {0, 1, 0}, 18.0f, 65.0f, &space, nullptr, 0.01f);
            device.environment().set(acoustics.environment());
            const float t = float(b) * 0.01f;
            if (!steps.empty() && t > 0.3f && t < 2.0f && int((t - 0.3f) / 0.45f) >= n) {
                const glm::vec3 at(0.3f * float(n % 2 ? 1 : -1), 0.0f, -1.5f - 0.7f * float(n));
                device.add(std::make_shared<OneShotVoice>(steps[size_t(n) % steps.size()], placedOneShot(at, ear, {1, 0, 0}, 0.8f, 1.0f, 20000.0f)));
                ++n;
            }
            if (!shots.empty() && t > 2.4f && !shot) {
                shot = true;
                device.add(std::make_shared<OneShotVoice>(shots[0], placedOneShot({1.0f, 1.4f, -12.0f}, ear, {1, 0, 0}, 0.9f, 1.0f, 20000.0f)));
            }
            std::fill(buf.begin(), buf.end(), 0.0f);
            device.mix(buf.data(), block);
            all.insert(all.end(), buf.begin(), buf.end());
        }
    }
    setHeadphones(false);
    if (before)
        before->makeCurrent();
    return writeWav(path, all, int(rate));
}

} // namespace sandbox

namespace sandbox {

bool renderPathingDemo(const std::string& path, bool phones)
{
    using namespace redline::audio;
    SoundBank& bank = SoundBank::shared();
    AudioDevice device(false);
    device.environment().load(bank);
    const float rate = device.sampleRate();
    SceneAcoustics acoustics;
    SceneAcoustics* before = SceneAcoustics::current();
    acoustics.makeCurrent();
    setHeadphones(phones);
    std::vector<float> all;
    const int block = int(rate / 100.0f);
    std::vector<float> buf(size_t(block) * 2);
    auto keepShape = [](std::vector<JPH::RefConst<JPH::Shape>>& keep, redline::physics::PhysicsWorld& w, const glm::vec3& c,
                        const glm::vec3& h) {
        keep.push_back(new JPH::BoxShape(JPH::Vec3(h.x, h.y, h.z)));
        w.addStatic(keep.back().GetPtr(), c);
    };
    auto run = [&](redline::physics::PhysicsWorld& w, float seconds, const std::function<glm::vec3(float)>& ear,
                   const std::function<void(float, const glm::vec3&)>& each) {
        for (int b = 0; b < int(seconds * 100.0f); ++b) {
            const float t = float(b) * 0.01f;
            const glm::vec3 e = ear(t);
            acoustics.update(e, {0, 0, -1}, {0, 1, 0}, 18.0f, 65.0f, &w, nullptr, 0.01f);
            device.environment().set(acoustics.environment());
            each(t, e);
            std::fill(buf.begin(), buf.end(), 0.0f);
            device.mix(buf.data(), block);
            all.insert(all.end(), buf.begin(), buf.end());
        }
    };
    auto rolloff = [](const glm::vec3& a, const glm::vec3& b) { return 1.0f / (1.0f + glm::length(a - b) / 8.0f); };
    // 1) A car idling behind a building on the corner. You walk past the corner:
    //    first it comes round the corner (from the corner, dull), then it's in sight.
    if (ClipPtr idle = bank.get("engines/inline4_idle")) {
        redline::physics::PhysicsWorld w;
        std::vector<JPH::RefConst<JPH::Shape>> keep;
        keepShape(keep, w, {0, -1, 0}, {300, 1, 300});
        keepShape(keep, w, {16, 10, -16}, {14, 10, 14});
        w.step(1.0f / 60.0f);
        auto v = std::make_shared<LoopVoice>(idle);
        device.add(v);
        const glm::vec3 car(20.0f, 0.6f, -40.0f);
        run(w, 11.0f, [](float t) { return glm::vec3(-0.12f * t * 9.0f, 1.7f, -0.35f * t * 9.0f); },
            [&](float, const glm::vec3& e) { placeLoop(*v, 11, car, e, {1, 0, 0}, 4.0f * rolloff(car, e), 1.0f, 20000.0f, 20000.0f); });
        device.remove(v.get());
        run(w, 0.5f, [](float) { return glm::vec3(0, 1.7f, 0); }, [](float, const glm::vec3&) {});
    }
    // 2) Inside a small shop, an ambulance siren out in the street: the door
    //    stands open (heard through the doorway, behind you), swings shut
    //    (muffled), and opens again.
    if (ClipPtr siren = bank.get("cars/siren_ambulance")) {
        redline::physics::PhysicsWorld w;
        std::vector<JPH::RefConst<JPH::Shape>> keep;
        keepShape(keep, w, {0, -1, 0}, {300, 1, 300});
        keepShape(keep, w, {0, 2, -5}, {5.3f, 2, 0.15f});
        keepShape(keep, w, {5, 2, 0}, {0.15f, 2, 5.3f});
        keepShape(keep, w, {-5, 2, 0}, {0.15f, 2, 5.3f});
        keepShape(keep, w, {0, 4.15f, 0}, {5.3f, 0.15f, 5.3f});
        keepShape(keep, w, {-2.8f, 2, 5}, {2.2f, 2, 0.15f});
        keepShape(keep, w, {2.8f, 2, 5}, {2.2f, 2, 0.15f});
        keepShape(keep, w, {0, 3.1f, 5}, {0.6f, 0.9f, 0.15f});
        w.step(1.0f / 60.0f);
        auto v = std::make_shared<LoopVoice>(siren);
        device.add(v);
        const glm::vec3 street(15.0f, 1.2f, 25.0f);
        run(w, 10.0f, [](float) { return glm::vec3(0, 1.7f, -1.0f); },
            [&](float t, const glm::vec3& e) {
                const float open = t < 3.0f ? 1.0f : t < 3.6f ? 1.0f - (t - 3.0f) / 0.6f : t < 7.0f ? 0.0f : std::min(1.0f, (t - 7.0f) / 0.6f);
                acoustics.setPortals({SoundPortal{{0.0f, 1.1f, 5.0f}, open, 0.6f}});
                placeLoop(*v, 12, street, e, {1, 0, 0}, 3.0f * rolloff(street, e), 1.0f, 20000.0f, 20000.0f);
            });
        acoustics.setPortals({});
        device.remove(v.get());
        run(w, 0.5f, [](float) { return glm::vec3(0, 1.7f, 0); }, [](float, const glm::vec3&) {});
    }
    // 3) A helicopter circling you, then hovering straight overhead and
    //    dropping down in front (on headphones: the measured head's above and behind).
    if (ClipPtr heli = bank.get("cars/helicopter")) {
        redline::physics::PhysicsWorld w;
        std::vector<JPH::RefConst<JPH::Shape>> keep;
        keepShape(keep, w, {0, -1, 0}, {300, 1, 300});
        w.step(1.0f / 60.0f);
        auto v = std::make_shared<LoopVoice>(heli);
        device.add(v);
        run(w, 12.0f, [](float) { return glm::vec3(0, 1.7f, 0); },
            [&](float t, const glm::vec3& e) {
                glm::vec3 at;
                if (t < 7.0f) {
                    const float a = t / 7.0f * 6.2831853f;
                    at = {std::sin(a) * 25.0f, 15.0f, -std::cos(a) * 25.0f};
                } else if (t < 9.5f) {
                    const float k = (t - 7.0f) / 2.5f;
                    at = {0.0f, 15.0f + 5.0f * k, -25.0f * (1.0f - k)};
                } else {
                    const float k = (t - 9.5f) / 2.5f;
                    at = {0.0f, 20.0f - 17.0f * k, -18.0f * k};
                }
                placeLoop(*v, 13, at, e, {1, 0, 0}, 3.0f * rolloff(at, e), 1.0f, 20000.0f, 20000.0f);
            });
        device.remove(v.get());
        run(w, 0.5f, [](float) { return glm::vec3(0, 1.7f, 0); }, [](float, const glm::vec3&) {});
    }
    setHeadphones(false);
    if (before)
        before->makeCurrent();
    return writeWav(path, all, int(rate));
}

std::vector<SoundPortal> placePortals(const PlaceSystem& places, const glm::vec3& near, float range)
{
    std::vector<SoundPortal> out;
    for (const PlaceState& place : places.places()) {
        const auto& specs = place.design.doors;
        for (size_t i = 0; i < specs.size() && i < place.doors.size(); ++i) {
            const DoorSpec& spec = specs[i];
            SoundPortal p;
            p.centre = spec.style == DoorSpec::Style::Overhead ? spec.hinge - glm::vec3(0.0f, spec.height * 0.5f, 0.0f)
                                                               : spec.hinge + spec.along * (spec.width * 0.5f) +
                                                                     glm::vec3(0.0f, spec.height * 0.5f, 0.0f);
            if (glm::length(p.centre - near) > range)
                continue;
            p.open = place.doors[i].open;
            if (spec.style == DoorSpec::Style::Vault)
                p.open *= 0.5f; // half a metre of steel even when it's open a crack
            p.radius = std::max(0.5f, spec.width * 0.5f);
            out.push_back(p);
        }
    }
    return out;
}

} // namespace sandbox
