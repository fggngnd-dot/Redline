#include "SceneAcoustics.h"

#include "Island.h"
#include "World.h"

#include <redline/physics/PhysicsWorld.h>

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>

#include <glm/geometric.hpp>

#include <functional>
#include <string>
#include <vector>

#include <algorithm>
#include <climits>
#include <cmath>
#include <iterator>

namespace sandbox {

using redline::audio::Blocking;
using redline::audio::Placement;

namespace {
SceneAcoustics* g_current = nullptr;
constexpr float kRayRange = 150.0f;  // m: past this the static world may not be loaded
constexpr int kRayBudget = 120;      // rays per frame
constexpr float kRecast = 0.12f;     // s between a lasting sound's ray checks
constexpr float kGlide = 0.15f;      // s for blocking to settle

// How tall a city block's buildings stand (m above the ground), from how dense the city is there.
float roofHeight(float density, bool landmark)
{
    if (landmark)
        return 60.0f;
    return 6.0f + 110.0f * std::pow(std::clamp(density, 0.0f, 1.0f), 1.6f);
}
} // namespace

SceneAcoustics::SceneAcoustics() { m_listener.updateAir(); }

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
    // Forget lasting sounds nobody has asked about for a couple of seconds.
    if (m_frame % 60 == 0)
        for (auto it = m_lasting.begin(); it != m_lasting.end();)
            it = (m_frame - it->second.frame > 120) ? m_lasting.erase(it) : std::next(it);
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
    const bool centre = rayBlocked(from, to);
    if (!centre)
        return b; // clear line: nothing in the way
    // Around the sides (the way sound bends round a corner or over a wall).
    glm::vec3 side = glm::cross(d / len, glm::vec3(0.0f, 1.0f, 0.0f));
    side = glm::length(side) > 1e-3f ? glm::normalize(side) * 1.6f : glm::vec3(1.6f, 0.0f, 0.0f);
    const glm::vec3 mid = from + d * 0.5f;
    int blocked = 0;
    blocked += rayBlocked(from, mid + side) || rayBlocked(mid + side, to) ? 1 : 0;
    blocked += rayBlocked(from, mid - side) || rayBlocked(mid - side, to) ? 1 : 0;
    const glm::vec3 over = mid + glm::vec3(0.0f, 3.0f, 0.0f);
    const bool overBlocked = rayBlocked(from, over) || rayBlocked(over, to);
    if (blocked == 2 && overBlocked)
        b.occlusion = 1.0f; // walled off: through the wall
    else {
        b.obstruction = 1.0f; // round the corner, or over a low wall
        b.occlusion = 0.15f * float(blocked);
    }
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
    if (m_physics && dist < kRayRange && m_raysFrame + 7 <= kRayBudget)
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
    if (l.age >= kRecast && (!rays || m_raysFrame + 7 <= kRayBudget)) {
        l.target = rays ? rayBlocking(at) : farBlocking(at);
        l.age = 0.0f;
    }
    if (fresh)
        l.now = l.target;
    const float k = std::min(1.0f, m_dt / kGlide);
    l.now.occlusion += (l.target.occlusion - l.now.occlusion) * k;
    l.now.obstruction += (l.target.obstruction - l.now.obstruction) * k;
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
    setHeadphones(false);
    if (before)
        before->makeCurrent();
    return writeWav(path, all, int(rate));
}

} // namespace sandbox
