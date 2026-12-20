#include "redline/Profiler.h"
#include "CombatView.h"

#include "../CharacterMeshes.h"
#include "../HairSim.h"
#include "../HumanBody.h"
#include "../Simulation.h"

#include <redline/Log.h>
#include <redline/MeshBuilder.h>
#include <redline/Skinning.h>
#include <redline/Textures.h>
#include <redline/Window.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox::combat {

using namespace redline::physics;
using redline::Material;
using redline::MeshInstance;
using redline::Rgba;
using redline::TextAlign;

namespace {

constexpr float kPi = 3.14159265f;
constexpr size_t kMaxParticles = 2400; // boat spray (water M6) takes up to ~1000 near the camera
constexpr size_t kMaxDecals = 260;
constexpr size_t kMaxCarHoles = 40;
constexpr size_t kMaxCasings = 48;

glm::quat yawRotation(float yaw) { return glm::angleAxis(yaw, glm::vec3(0, 1, 0)); }

// A rotation whose +Z is `forward` and +Y is as close to `up` as it can be.
glm::mat3 basis(const glm::vec3& forward, const glm::vec3& up)
{
    const glm::vec3 z = glm::normalize(forward);
    glm::vec3 x = glm::cross(up, z);
    if (glm::length(x) < 1e-4f)
        x = glm::cross(glm::vec3(0, 0, 1), z);
    x = glm::normalize(x);
    return glm::mat3(x, glm::cross(z, x), z);
}

// Outfits for the range dummies (sRGB).
CharacterLook dummyLook(int i)
{
    CharacterLook l;
    switch (i % 4) {
    case 0: // grey hoodie, black joggers
        l.skin = {0.55f, 0.38f, 0.28f}; l.hair = {0.05f, 0.04f, 0.035f};
        l.shirt = {0.45f, 0.46f, 0.48f}; l.jacket = {0.36f, 0.37f, 0.39f}; l.pants = {0.08f, 0.08f, 0.09f};
        l.shoes = {0.1f, 0.1f, 0.1f};
        break;
    case 1: // red tracksuit
        l.skin = {0.86f, 0.68f, 0.56f}; l.hair = {0.45f, 0.3f, 0.16f};
        l.shirt = {0.9f, 0.9f, 0.88f}; l.jacket = {0.55f, 0.07f, 0.07f}; l.pants = {0.5f, 0.06f, 0.06f};
        break;
    case 2: // navy work jacket, khakis
        l.skin = {0.34f, 0.22f, 0.15f}; l.hair = {0.03f, 0.03f, 0.03f};
        l.shirt = {0.75f, 0.72f, 0.65f}; l.jacket = {0.1f, 0.13f, 0.22f}; l.pants = {0.55f, 0.48f, 0.34f};
        l.shoes = {0.25f, 0.16f, 0.09f};
        break;
    default: // olive bomber, dark denim
        l.skin = {0.72f, 0.52f, 0.38f}; l.hair = {0.12f, 0.08f, 0.05f};
        l.shirt = {0.12f, 0.12f, 0.13f}; l.jacket = {0.24f, 0.27f, 0.16f}; l.pants = {0.1f, 0.12f, 0.2f};
        break;
    }
    return l;
}

} // namespace

CombatView::CombatView(const HumanoidRig& rig, redline::audio::AudioDevice& audio) : m_rig(rig), m_audio(audio)
{
    size_t triangles = 0;
    for (int i = 0; i < kWeaponCount; ++i) {
        m_models[size_t(i)] = buildWeaponModel(WeaponId(i));
        if (!m_models[size_t(i)].mesh.empty()) {
            m_weaponMeshes[size_t(i)] = std::make_unique<redline::Mesh>(m_models[size_t(i)].mesh);
            triangles += m_models[size_t(i)].mesh.indices.size() / 3;
        }
    }
    for (int a = 0; a < kAttachmentCount; ++a) {
        const redline::MeshData mesh = buildAttachmentMesh(Attachment(a));
        if (!mesh.indices.empty())
            m_attachmentMeshes[size_t(a)] = std::make_unique<redline::Mesh>(mesh);
    }
    m_flashSmall = std::make_unique<redline::Mesh>(buildMuzzleFlashMesh(false));
    m_flashBig = std::make_unique<redline::Mesh>(buildMuzzleFlashMesh(true));
    m_arrowMesh = std::make_unique<redline::Mesh>(buildArrowMesh());
    m_rocketMesh = std::make_unique<redline::Mesh>(buildRocketMesh());
    for (int k = 0; k < int(CaseKind::Count); ++k)
        m_casingMeshes[size_t(k)] = std::make_unique<redline::Mesh>(buildCasingMesh(CaseKind(k)));

    // Range dummies wear the realistic body, in their own clothes.
    m_dummySkinned = true;
    for (int i = 0; i < 4; ++i) {
        std::string error;
        if (!loadHumanBody(rig, dummyLook(i), m_dummySkins[size_t(i)], &error)) {
            m_dummySkinned = false;
            redline::log::warn("Range dummies use simple shapes: " + error);
            break;
        }
    }
    m_boneScratch.resize(BoneCount);

    // Particles: one dynamic batch of camera-facing quads.
    m_particleData.vertices.resize(kMaxParticles * 4);
    for (redline::Vertex& v : m_particleData.vertices) {
        v = redline::Vertex{};
        v.layer = -1.0f;
    }
    for (uint32_t i = 0; i < kMaxParticles; ++i) {
        const uint32_t b = i * 4;
        m_particleData.indices.insert(m_particleData.indices.end(), {b, b + 1, b + 2, b, b + 2, b + 3});
    }
    m_particleData.bounds.include(glm::vec3(-1.0f));
    m_particleData.bounds.include(glm::vec3(1.0f));
    m_particleMesh = std::make_unique<redline::Mesh>(m_particleData, redline::MeshUsage::Dynamic);

    char msg[160];
    std::snprintf(msg, sizeof msg, "Weapons: %d models, %zuk triangles in all", kWeaponCount - 1, triangles / 1000);
    redline::log::info(msg);
}

CombatView::~CombatView() = default;

void CombatView::loadHud(redline::Renderer& renderer)
{
    m_hudReady = m_hud.loadFont(redline::assetPath("fonts/bebasneue/BebasNeue-Regular.ttf"));
    if (!m_hudReady)
        redline::log::warn("HUD font missing (re-run CMake configure to download it): the HUD shows shapes only");
    renderer.setOverlayImage(m_hud.imageWidth(), m_hud.imageHeight(), m_hud.image());
}

glm::vec3 CombatView::randomDir()
{
    const float z = random() * 2.0f - 1.0f, a = random() * 2.0f * kPi;
    const float r = std::sqrt(std::max(0.0f, 1.0f - z * z));
    return {r * std::cos(a), z, r * std::sin(a)};
}

// ---------------------------------------------------------------------------
// Input

CombatInput CombatView::readInput(const redline::Window& window, const Combat& combat, bool onFoot, bool driving,
                                  const glm::vec3& cameraPos, const glm::vec3& cameraDir)
{
    using redline::Key;
    using redline::MouseButton;
    CombatInput in;
    in.cameraPos = cameraPos;
    in.cameraDir = cameraDir;
    const bool captured = window.isCursorCaptured();
    const bool clickToCapture = captured && !m_wasCaptured; // that click only grabbed the mouse
    m_wasCaptured = captured;
    if (!onFoot && !driving) {
        m_wheelOpen = false;
        return in;
    }
    // The weapon wheel: hold Tab, move the mouse toward a weapon, let go.
    if (window.isKeyDown(Key::Tab)) {
        if (!m_wheelOpen) {
            m_wheelOpen = true;
            m_wheelCursor = glm::vec2(0.0f);
            m_wheelHover = -1;
        }
        m_wheelCursor += window.mouseDelta();
        const float len = glm::length(m_wheelCursor);
        if (len > 120.0f)
            m_wheelCursor *= 120.0f / len;
        if (len > 22.0f) {
            // Segment 0 at the top, going clockwise.
            float a = std::atan2(m_wheelCursor.y, m_wheelCursor.x) + kPi * 0.5f;
            a = std::fmod(a + 2.0f * kPi + kPi / float(kWeaponCount), 2.0f * kPi);
            const int seg = std::clamp(int(a / (2.0f * kPi / float(kWeaponCount))), 0, kWeaponCount - 1);
            m_wheelHover = combat.owned(WeaponId(seg)) ? seg : m_wheelHover;
        }
        if (window.wasMousePressed(MouseButton::Left) && m_wheelHover >= 0)
            in.select = m_wheelHover;
        return in;
    }
    if (m_wheelOpen) {
        m_wheelOpen = false;
        if (m_wheelHover >= 0)
            in.select = m_wheelHover;
    }
    in.aim = captured && window.isMouseDown(MouseButton::Right);
    in.fire = captured && !clickToCapture && window.isMouseDown(MouseButton::Left);
    in.firePressed = captured && !clickToCapture && window.wasMousePressed(MouseButton::Left);
    in.reload = window.wasKeyPressed(Key::R) && usesAmmo(combat.current());
    // Shift while aiming holds the breath (on foot it's sprint); Caps Lock while aiming is focus.
    in.holdBreath = in.aim && window.isKeyDown(Key::LeftShift);
    in.focusPressed = in.aim && window.wasKeyPressed(Key::CapsLock);
    // 1-9: fists to the bow; the explosives come off the wheel or Q/E.
    const Key numbers[] = {Key::Num1, Key::Num2, Key::Num3, Key::Num4, Key::Num5, Key::Num6, Key::Num7, Key::Num8, Key::Num9};
    for (int i = 0; i < std::min(kWeaponCount, 9); ++i)
        if (window.wasKeyPressed(numbers[i]))
            in.select = i;
    // G with charges placed: the detonator (on foot or from the car).
    in.detonate = detonateKeyTaken(combat) && window.wasKeyPressed(Key::G);
    if (onFoot) {
        if (window.wasKeyPressed(Key::Q)) in.cycle = -1;
        if (window.wasKeyPressed(Key::E)) in.cycle = 1;
        in.spawnDummies = window.wasKeyPressed(Key::T);
    }
    in.refillAmmo = window.wasKeyPressed(Key::Y);
    return in;
}

// ---------------------------------------------------------------------------
// Effects

void CombatView::burst(const glm::vec3& p, const glm::vec3& n, const glm::vec3& dir, int count, float speed,
                       const glm::vec3& color, float size, float life, bool glow, float stretch, float gravity, float spreadUp)
{
    for (int i = 0; i < count && m_particles.size() < kMaxParticles; ++i) {
        Particle q;
        q.position = p + n * 0.01f;
        // Mostly out of the surface, mirrored about it, scattered.
        const glm::vec3 out = glm::normalize(n * (1.0f + spreadUp) + randomDir() * 0.9f + (dir - 2.0f * glm::dot(dir, n) * n) * 0.4f);
        q.velocity = out * speed * (0.35f + 0.9f * random());
        q.color = color * (0.8f + 0.4f * random());
        q.size = size * (0.6f + 0.8f * random());
        q.maxLife = life * (0.5f + random());
        q.glow = glow;
        q.stretch = stretch;
        q.gravity = gravity;
        q.drag = glow ? 0.5f : 2.5f;
        m_particles.push_back(q);
    }
}

void CombatView::puff(const glm::vec3& p, const glm::vec3& n, int count, const glm::vec3& color, float size, float life)
{
    for (int i = 0; i < count && m_particles.size() < kMaxParticles; ++i) {
        Particle q;
        q.position = p + n * 0.03f + randomDir() * 0.03f;
        q.velocity = (n * (0.4f + 0.9f * random()) + randomDir() * 0.35f) * 1.2f;
        q.color = color * (0.85f + 0.3f * random());
        q.size = size * (0.6f + 0.6f * random());
        q.grow = size * 2.2f;
        q.maxLife = life * (0.6f + 0.8f * random());
        q.gravity = -0.25f; // drifts up a touch
        q.drag = 3.5f;
        m_particles.push_back(q);
    }
}

void CombatView::tyreSpray(const glm::vec3& contact, const glm::vec3& carVelocity, float water, float dt)
{
    const float speed = glm::length(carVelocity);
    if (water <= 0.01f || speed < 3.0f || dt <= 0.0f)
        return;
    // ~1.3 puffs per (m/s) per second at full water: a car at 70 km/h on a
    // flooded road leaves a short grey plume behind each wheel.
    float n = speed * water * 1.3f * dt;
    const glm::vec3 back = -carVelocity / speed;
    while (n > 0.0f && m_particles.size() + 400 < kMaxParticles) {
        if (n < 1.0f && random() > n)
            break;
        n -= 1.0f;
        Particle q;
        q.position = contact + back * 0.35f + glm::vec3(0.0f, 0.1f, 0.0f) + randomDir() * 0.12f;
        q.velocity = carVelocity * 0.35f + glm::vec3(0.0f, 1.0f + 1.6f * random(), 0.0f) + back * (0.5f + 0.06f * speed) + randomDir() * 0.7f;
        q.color = glm::vec3(0.62f, 0.66f, 0.66f) * (0.85f + 0.3f * random());
        q.size = 0.12f + 0.1f * random();
        q.grow = 0.9f + 0.03f * speed;
        q.maxLife = 0.6f + 0.7f * random();
        q.gravity = 2.5f; // fine droplets: fall slowly, hang as mist
        q.drag = 2.2f;
        m_particles.push_back(q);
    }
}

void CombatView::wheelThrow(const glm::vec3& contact, const glm::vec3& carVelocity, const glm::vec3& wheelForward,
                            float slush, float snow, float spin, float dt)
{
    const float speed = glm::length(carVelocity);
    const float slip = std::abs(spin);
    if ((slush <= 0.02f && snow <= 0.02f) || (speed < 2.0f && slip < 2.0f) || dt <= 0.0f)
        return;
    // Where the tread throws it: the tyre's surface speed comes off the back of
    // the contact patch, plus the car's own motion. Driving along, the tread
    // moves back at the road's speed relative to the car: stuff sticks and
    // lifts off the top of the patch at a fraction of that.
    glm::vec3 fwd = wheelForward;
    fwd.y = 0.0f;
    fwd = glm::length(fwd) > 0.1f ? glm::normalize(fwd) : glm::vec3(0, 0, 1);
    const float along = glm::dot(carVelocity, fwd);
    const glm::vec3 back = along >= 0.0f ? -fwd : fwd;
    // Spinning (positive slip = tread faster than the road) flings it hard back.
    const float fling = 0.18f * std::abs(along) + 0.8f * slip;
    // Slush: heavy wet clumps and brown spatter in a short ballistic arc.
    float n = slush * (std::abs(along) * 3.0f + slip * 6.0f) * dt;
    while (n > 0.0f && m_particles.size() + 450 < kMaxParticles) {
        if (n < 1.0f && random() > n)
            break;
        n -= 1.0f;
        Particle q;
        q.position = contact + back * 0.3f + glm::vec3(0.0f, 0.08f, 0.0f) + randomDir() * 0.08f;
        q.velocity = carVelocity * 0.55f + back * fling * (0.6f + 0.6f * random()) +
                     glm::vec3(0.0f, 1.2f + 2.2f * random() + 0.25f * slip, 0.0f) + randomDir() * 0.6f;
        const float grime = random();
        q.color = glm::mix(glm::vec3(0.70f, 0.70f, 0.68f), glm::vec3(0.52f, 0.48f, 0.42f), grime) * (0.9f + 0.2f * random());
        q.size = 0.012f + 0.028f * random() * random(); // mostly spatter, the odd clump
        q.grow = 0.0f;
        q.maxLife = 0.5f + 0.5f * random();
        q.gravity = 9.81f; // water and ice: it falls like it weighs something
        q.drag = 0.6f;
        q.bounce = false;
        q.floor = contact.y + 0.02f;
        m_particles.push_back(q);
    }
    // Loose snow: a fine powder off the tread that hangs in the air behind,
    // more from a spinning wheel; fresh cold snow is light and drifts.
    n = snow * (std::abs(along) * 2.5f + slip * 10.0f) * dt;
    while (n > 0.0f && m_particles.size() + 450 < kMaxParticles) {
        if (n < 1.0f && random() > n)
            break;
        n -= 1.0f;
        Particle q;
        q.position = contact + back * 0.35f + glm::vec3(0.0f, 0.12f, 0.0f) + randomDir() * 0.12f;
        q.velocity = carVelocity * 0.4f + back * fling * (0.4f + 0.5f * random()) +
                     glm::vec3(0.0f, 0.6f + 1.4f * random(), 0.0f) + randomDir() * 0.8f;
        q.color = glm::vec3(0.93f, 0.95f, 0.98f) * (0.9f + 0.1f * random());
        // (Drawn as small solid specks until the renderer has soft sprites.)
        q.size = 0.01f + 0.022f * random();
        q.grow = 0.01f;
        q.maxLife = 0.6f + 0.8f * random();
        q.gravity = 1.6f; // powder: falls slowly, mostly blown along
        q.drag = 2.6f;
        m_particles.push_back(q);
    }
}

void CombatView::bowSpray(const glm::vec3& root, const glm::vec3& outward, const glm::vec3& boatVelocity, float strength,
                          float dt)
{
    const glm::vec2 flat(boatVelocity.x, boatVelocity.z);
    const float speed = glm::length(flat);
    if (strength <= 0.01f || speed < 3.0f || dt <= 0.0f)
        return;
    // The spray sheet of a planing hull leaves the waterline at about the boat's own speed
    // relative to the hull, thrown out ~40 degrees and up ~20; seen from the water it is the
    // boat's speed plus that, so it trails off behind. Rate ~ how much water the bow parts.
    const glm::vec3 ahead = glm::vec3(flat.x, 0.0f, flat.y) / speed;
    float n = strength * speed * 40.0f * dt;
    while (n > 0.0f && m_particles.size() + 350 < kMaxParticles) {
        if (n < 1.0f && random() > n)
            break;
        n -= 1.0f;
        const float throwSpeed = speed * (0.12f + 0.22f * random());
        const float up = 0.6f + 0.6f * random();
        Particle q;
        q.position = root + randomDir() * 0.1f - ahead * (0.8f * random());
        q.velocity = boatVelocity * (0.55f + 0.3f * random()) + outward * throwSpeed
                   + glm::vec3(0.0f, up * throwSpeed, 0.0f) + randomDir() * 0.5f;
        q.color = glm::vec3(0.86f, 0.89f, 0.91f) * (0.9f + 0.12f * random());
        // Clumps of drops, drawn as the streak each makes as it flies; the fine spray billows out.
        q.size = 0.022f + 0.03f * random();
        q.grow = 0.08f;
        q.stretch = 0.02f;
        q.maxLife = 0.45f + 0.45f * random();
        q.gravity = 9.81f; // flung water: real drops fall
        q.drag = 2.5f;    // and fine ones are soon slowed by the air
        q.floor = root.y - 0.4f;
        m_particles.push_back(q);
    }
}

void CombatView::hydrantGeyser(const glm::vec3& stub, float dt)
{
    if (dt <= 0.0f)
        return;
    // v = sqrt(2 g h): a 9 m column leaves at ~13 m/s. The core stays a tight
    // jet of streaking drops; the edge tears off into spray that falls back
    // round the stub.
    float n = 420.0f * dt;
    while (n > 0.0f && m_particles.size() + 400 < kMaxParticles) {
        if (n < 1.0f && random() > n)
            break;
        n -= 1.0f;
        const float r = random();
        const bool core = r < 0.5f, mist = false; // (fine mist would need soft sprites; the drops read better alone)
        const float up = core ? 12.0f + 1.5f * random() : mist ? 10.0f + 3.0f * random() : 6.0f + 6.0f * random();
        Particle q;
        q.position = stub + glm::vec3(0.0f, 0.5f, 0.0f) + randomDir() * 0.05f;
        const glm::vec3 side = randomDir();
        q.velocity = glm::vec3(0.0f, up, 0.0f) + glm::vec3(side.x, 0.0f, side.z) * (core ? 0.35f : 1.2f + 1.6f * random());
        q.color = glm::vec3(0.82f, 0.86f, 0.89f) * (0.9f + 0.12f * random());
        q.size = mist ? 0.05f + 0.05f * random() : core ? 0.018f + 0.014f * random() : 0.012f + 0.014f * random();
        q.grow = mist ? 0.35f : 0.02f;
        q.stretch = mist ? 0.0f : 0.045f; // drawn as the streak each drop makes
        q.maxLife = mist ? 1.2f + 0.8f * random() : 1.8f + 0.8f * random();
        q.gravity = mist ? 2.0f : 9.81f;
        q.drag = core ? 0.2f : mist ? 2.2f : 0.9f;
        q.floor = stub.y + 0.02f;
        m_particles.push_back(q);
    }
}

void CombatView::waterSplash(const glm::vec3& at, const glm::vec3& velocity, float strength)
{
    const int n = int(std::clamp(strength, 0.1f, 4.0f) * 90.0f);
    for (int i = 0; i < n && m_particles.size() + 200 < kMaxParticles; ++i) {
        const float a = random() * 6.2831853f;
        const float out = (0.8f + 2.2f * random()) * std::sqrt(strength);
        Particle q;
        q.position = at + glm::vec3(std::cos(a), 0.0f, std::sin(a)) * (0.2f + 0.4f * random() * std::sqrt(strength));
        q.velocity = velocity * 0.3f + glm::vec3(std::cos(a) * out, (2.0f + 3.5f * random()) * std::sqrt(strength),
                                                 std::sin(a) * out);
        q.color = glm::vec3(0.86f, 0.9f, 0.92f) * (0.9f + 0.15f * random());
        q.size = 0.025f + 0.035f * random();
        q.grow = 0.06f;
        q.stretch = 0.02f;
        q.maxLife = 0.6f + 0.8f * random();
        q.gravity = 9.81f;
        q.drag = 0.9f;
        q.floor = at.y - 0.3f;
        m_particles.push_back(q);
    }
}

void CombatView::tyreEvent(const redline::physics::TyreEvent& e)
{
    using redline::physics::TyreEventKind;
    const glm::vec3 up{0.0f, 1.0f, 0.0f};
    const float speed = glm::length(e.velocity);
    const glm::vec3 back = speed > 0.5f ? -e.velocity / speed : glm::vec3(0.0f);
    const glm::vec3 rubber{0.03f, 0.03f, 0.032f}, dust{0.42f, 0.41f, 0.39f};
    switch (e.kind) {
    case TyreEventKind::Burst: {
        // The tyre lets go: a grey cloud of rubber dust and talc, and shreds of carcass.
        const glm::vec3 low = e.position - glm::vec3(0.0f, 0.2f, 0.0f);
        puff(low, up, 10, dust, 0.16f, 1.4f);
        const size_t first = m_particles.size();
        burst(low, up, back, 14, 4.0f + 0.15f * speed, rubber, 0.045f, 2.2f, false, 0.0f, 9.81f, 0.2f);
        for (size_t i = first; i < m_particles.size(); ++i) {
            m_particles[i].velocity += e.velocity * 0.6f;
            m_particles[i].bounce = true;
            m_particles[i].floor = e.position.y - 0.5f;
        }
        break;
    }
    case TyreEventKind::Shed: {
        // A strip of tread flails off: a few big black shreds thrown up and back.
        const size_t first = m_particles.size();
        burst(e.position, up, back, 4, 3.0f + 0.1f * speed, rubber, 0.09f, 3.0f, false, 0.0f, 9.81f, 0.6f);
        for (size_t i = first; i < m_particles.size(); ++i) {
            m_particles[i].velocity += e.velocity * 0.5f;
            m_particles[i].bounce = true;
            m_particles[i].floor = e.position.y - 0.5f;
        }
        puff(e.position - glm::vec3(0.0f, 0.25f, 0.0f), up, 3, glm::vec3(0.3f, 0.3f, 0.3f), 0.12f, 1.0f); // hot rubber smoke
        break;
    }
    case TyreEventKind::RimDown:
        burst(e.position - glm::vec3(0.0f, 0.25f, 0.0f), up, back, 18, 5.0f, glm::vec3(3.0f, 1.6f, 0.5f), 0.012f, 0.35f, true,
              0.06f, 9.81f, 0.1f);
        break;
    case TyreEventKind::KerbTrip:
        puff(e.position, up, 8, dust, 0.18f, 1.2f);
        break;
    }
}

void CombatView::rimSparks(const glm::vec3& contact, const glm::vec3& carVelocity, bool digging, float dt)
{
    const float speed = glm::length(carVelocity);
    if (speed < 3.0f || dt <= 0.0f)
        return;
    // Steel and alloy on asphalt: a fan of short orange streaks, more and
    // brighter the faster it goes, a shower when the rim's edge is digging in.
    float n = speed * (digging ? 9.0f : 4.5f) * dt;
    const glm::vec3 back = -carVelocity / speed;
    while (n > 0.0f && m_particles.size() + 200 < kMaxParticles) {
        if (n < 1.0f && random() > n)
            break;
        n -= 1.0f;
        Particle q;
        q.position = contact + glm::vec3(0.0f, 0.02f, 0.0f) + randomDir() * 0.04f;
        q.velocity = carVelocity * 0.55f + back * (1.5f + 2.5f * random()) + glm::vec3(0.0f, 0.6f + 1.6f * random(), 0.0f) +
                     randomDir() * 1.2f;
        q.color = glm::vec3(3.2f, 1.7f, 0.55f) * (0.7f + 0.6f * random());
        q.size = 0.008f + 0.008f * random();
        q.maxLife = 0.12f + 0.25f * random();
        q.glow = true;
        q.stretch = 0.05f;
        q.gravity = 9.81f;
        q.drag = 0.6f;
        q.bounce = true;
        q.floor = contact.y;
        m_particles.push_back(q);
    }
}

void CombatView::addDecal(const glm::vec3& p, const glm::vec3& n, float size, const glm::vec3& hole, const glm::vec3& ring)
{
    if (m_decals.size() >= kMaxDecals)
        m_decals.pop_front();
    m_decals.push_back({p, glm::normalize(n), size, random() * 2.0f * kPi, hole, ring});
    m_decalsDirty = true;
}

void CombatView::addHoleGeometry(redline::MeshBuilder& mb, const Decal& d, const glm::vec3& anchor) const
{
    // A dark hole with a chipped, scorched ring around it, a hair off the surface.
    const glm::vec3 n = d.normal;
    const glm::vec3 helper = std::abs(n.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
    const glm::vec3 a = glm::normalize(glm::cross(helper, n));
    const glm::vec3 b = glm::cross(n, a);
    const glm::vec3 c = d.position - anchor + n * 0.004f;
    redline::Vertex v{};
    v.normal = n;
    v.layer = -1.0f;
    v.material = float(Material::Plain);
    v.position = c;
    v.color = d.hole * 0.75f;
    const uint32_t centre = mb.vertex(v);
    const int k = 8;
    uint32_t inner[k], outer[k];
    for (int i = 0; i < k; ++i) {
        const float ang = d.spin + 2.0f * kPi * float(i) / float(k);
        // Irregular edges from a cheap hash of the angle and position.
        const float h = std::fmod(std::abs(std::sin(float(i) * 12.9898f + d.spin * 78.233f) * 43758.5453f), 1.0f);
        const glm::vec3 dir = a * std::cos(ang) + b * std::sin(ang);
        v.position = c + dir * (0.0055f * d.size * (0.85f + 0.3f * h));
        v.color = d.hole * 1.5f;
        inner[i] = mb.vertex(v);
        v.position = c + dir * (0.019f * d.size * (0.7f + 0.6f * h));
        v.color = d.ring * (0.9f + 0.25f * h);
        outer[i] = mb.vertex(v);
    }
    for (int i = 0; i < k; ++i) {
        const int j = (i + 1) % k;
        mb.addTriangle(centre, inner[i], inner[j]);
        mb.addTriangle(inner[i], outer[i], outer[j]);
        mb.addTriangle(inner[i], outer[j], inner[j]);
    }
}

void CombatView::rebuildDecals()
{
    // One dynamic mesh with room for every hole (kMaxDecals): a new hole
    // rewrites its vertices instead of making a new mesh (and GPU buffers)
    // every frame of a firefight. Each hole has the same number of vertices
    // and triangles, so the unused slots are just collapsed to a point.
    m_decalsDirty = false;
    if (m_decals.empty()) {
        m_decalMesh.reset();
        return;
    }
    m_decalAnchor = m_decals.back().position;
    redline::MeshBuilder mb;
    for (const Decal& d : m_decals)
        addHoleGeometry(mb, d, m_decalAnchor);
    const size_t perHole = mb.vertexCount() / m_decals.size();
    if (!m_decalMesh) {
        redline::MeshBuilder all;
        for (size_t i = 0; i < kMaxDecals; ++i)
            addHoleGeometry(all, m_decals.front(), m_decalAnchor);
        m_decalMesh = std::make_unique<redline::Mesh>(all.data(), redline::MeshUsage::Dynamic);
    }
    std::vector<redline::Vertex> verts = mb.data().vertices;
    redline::Bounds bounds;
    for (const redline::Vertex& v : verts)
        bounds.include(v.position);
    redline::Vertex unused{};
    unused.position = verts.front().position; // inside the bounds, zero area
    verts.resize(perHole * kMaxDecals, unused);
    m_decalMesh->updateVertices(verts, bounds);
}

void CombatView::onShot(const ShotEvent& s, const Simulation& sim)
{
    if (s.actionOnly || s.squib)
        return; // no flash, no tracer: the action worked, or the bullet never left the barrel
    if (s.weapon == WeaponId::Rocket && !s.swing && !s.dry) {
        // The launch: a flash at the muzzle, and the back-blast, a cone of
        // flame and grey smoke out of the venturi for metres behind.
        const glm::vec3 back = glm::length(s.end - s.muzzle) > 0.1f ? glm::normalize(s.end - s.muzzle) : glm::vec3(0, 0, -1);
        const glm::vec3 venturi = s.muzzle + back * 1.0f;
        burst(s.muzzle, -back, -back, 10, 9.0f, {1.0f, 0.72f, 0.35f}, 0.05f, 0.12f, true, 0.0f, 0.0f, 0.0f);
        burst(venturi, back, back, 26, 22.0f, {1.0f, 0.62f, 0.25f}, 0.09f, 0.16f, true, 0.0f, 0.0f, 0.2f);
        for (int i = 0; i < 18 && m_particles.size() < kMaxParticles; ++i) {
            Particle q;
            q.position = venturi + back * (0.3f + 3.5f * random()) + randomDir() * 0.25f;
            q.velocity = back * (2.0f + 6.0f * random()) + randomDir() * 1.2f;
            q.color = glm::vec3(0.62f + 0.12f * random());
            q.size = 0.25f + 0.25f * random();
            q.grow = 0.9f;
            q.maxLife = 2.5f + 2.0f * random();
            q.gravity = -0.2f;
            q.drag = 1.6f;
            m_particles.push_back(q);
        }
        m_flash = 0.06f;
        m_flashBigNow = true;
        m_flashFromCar = false;
        return;
    }
    if (s.swing || s.dry || isProjectile(s.weapon))
        return; // (an arrow is drawn flying; no flash, no tracer, no case)
    const WeaponInfo& w = sim.combat().info(s.weapon);
    const GunModel gm = s.model != GunModel::None ? s.model : defaultModel(s.weapon);
    const MuzzleFlash mf = muzzleFlash(gm, s.ammo, s.attachments);
    // Muzzle flash in its parts (GunEffects.h), a frame or two. A suppressor swallows it.
    m_flash = s.flash < 0.3f || mf.primaryLength < 0.01f ? 0.0f : std::max(mf.duration, 0.03f);
    m_flashBigNow = false;
    m_flashScale = std::max(s.flash, 0.3f) * std::clamp(mf.primaryLength / 0.2f, 0.25f, 1.8f);
    m_flashRoll = random() * 2.0f * kPi;
    m_flashFromCar = s.fromCar;
    m_flashCarPos = s.muzzle;
    m_flashCarDir = glm::normalize(s.end - s.muzzle);
    const glm::vec3 fwd = m_flashCarDir;
    const glm::vec3 right = glm::normalize(glm::cross(fwd, glm::vec3(0, 1, 0)) + glm::vec3(1e-5f, 0.0f, 0.0f));
    const glm::vec3 up = glm::cross(right, fwd);
    auto glowAt = [&](const glm::vec3& at, const glm::vec3& v, const glm::vec3& col, float size, float life) {
        if (m_particles.size() >= kMaxParticles)
            return;
        Particle q;
        q.position = at;
        q.velocity = v;
        q.color = col;
        q.size = size;
        q.maxLife = life;
        q.glow = true;
        q.gravity = 0.0f;
        m_particles.push_back(q);
    };
    if (m_flash > 0.0f) {
        // The Mach disk: a bright little knot out in front.
        if (mf.machDisk > 0.0f)
            glowAt(s.muzzle + fwd * mf.machDisk, fwd * 2.0f, {1.6f, 1.35f, 0.9f}, mf.machRadius * 1.6f, mf.duration);
        // Secondary flash: an orange ball beyond it.
        if (mf.secondary > 0.0f)
            for (int i = 0; i < 4; ++i)
                glowAt(s.muzzle + fwd * (mf.machDisk + mf.secondary * (0.6f + 0.6f * random())) + randomDir() * mf.secondary * 0.35f,
                       fwd * 4.0f, glm::vec3(1.5f, 0.75f, 0.25f) * (0.7f + 0.4f * random()), mf.secondary * (0.6f + 0.4f * random()),
                       mf.duration * 1.3f);
        // Brakes and compensators: jets out of the ports.
        if (glm::length(mf.sideJet) > 1e-3f) {
            const glm::vec3 jet = right * (-mf.sideJet.x) + up * mf.sideJet.y + fwd * mf.sideJet.z;
            const float len = glm::length(jet);
            for (int sign : {1, -1}) {
                // A brake fires both ways; a compensator (straight up) once.
                const glm::vec3 j = std::abs(mf.sideJet.y) > 0.5f * len ? jet : jet * float(sign);
                glowAt(s.muzzle + j * 0.5f, j / std::max(len, 1e-3f) * 3.0f, {1.5f, 1.0f, 0.5f}, len * 0.35f, mf.duration);
                if (std::abs(mf.sideJet.y) > 0.5f * len)
                    break;
            }
        }
    }
    // A revolver spits from the gap between the cylinder and the barrel, both sides.
    if (mf.cylinderGap) {
        const glm::vec3 gap = s.muzzle - fwd * 0.11f;
        for (int sign : {1, -1})
            glowAt(gap + right * (0.02f * float(sign)), right * (2.5f * float(sign)), {1.4f, 0.9f, 0.45f}, 0.02f, 0.03f);
        puff(gap, right, 2, {0.6f, 0.6f, 0.6f}, 0.02f, 0.5f);
    }
    puff(s.muzzle + fwd * 0.05f, fwd, 1 + int(3.0f * mf.smoke), glm::vec3(0.55f, 0.55f, 0.56f), 0.02f + 0.04f * mf.smoke,
         0.5f + 0.8f * mf.smoke);
    // A tracer streak racing out to where it landed.
    const glm::vec3 d = s.end - s.muzzle;
    const float dist = glm::length(d);
    if (dist > 1.5f && m_particles.size() < kMaxParticles) {
        Particle t;
        const float speed = 520.0f;
        t.position = s.muzzle + d / dist * 0.8f;
        t.velocity = d / dist * speed;
        t.color = {1.0f, 0.78f, 0.42f};
        t.size = s.weapon == WeaponId::Shotgun ? 0.006f : 0.009f;
        t.maxLife = (dist - 0.8f) / speed;
        t.glow = true;
        t.stretch = 3.2f / speed;
        t.gravity = 0.0f;
        m_particles.push_back(t);
    }
    // The spent case: where this action throws it, how hard, when (GunEffects.h).
    if (!s.fromCar && isFirearm(s.weapon)) {
        if (s.weapon == WeaponId::Shotgun && !m_casings.empty() && m_time - m_casings.back().life < 0.05f)
            return; // one shell per shot, not per pellet
        const SpentCase sc = spentCase(gm);
        if (!sc.onShot)
            return;
        const glm::vec3 port = s.muzzle - fwd * (w.muzzle * 0.75f) + glm::vec3(0, 0.01f, 0);
        spawnCases(sim, sc, port, fwd, right, up, sc.count);
    }
}

CaseKind CombatView::caseKindOf(const SpentCase& sc) const
{
    switch (sc.finish) {
    case CaseFinish::ShotHull: return CaseKind::Shell;
    case CaseFinish::SteelLacquer: return CaseKind::SteelRifle;
    case CaseFinish::Nickel: return sc.length > 0.03f ? CaseKind::Nickel : CaseKind::Nickel;
    case CaseFinish::Confetti: return CaseKind::Confetti;
    default: return sc.length > 0.03f ? CaseKind::Rifle : CaseKind::Pistol;
    }
}

void CombatView::spawnCases(const Simulation& sim, const SpentCase& sc, const glm::vec3& port, const glm::vec3& fwd,
                            const glm::vec3& right, const glm::vec3& up, int count)
{
    const glm::vec3 dir = right * (-sc.direction.x) + up * sc.direction.y + fwd * sc.direction.z;
    const CaseKind kind = caseKindOf(sc);
    const RayHit g = const_cast<Simulation&>(sim).physics().castRay(port + glm::vec3(0, 0.2f, 0), port - glm::vec3(0, 4, 0));
    const SurfaceKind ground = g.hit ? surfaceOfMaterial(g.surface) : SurfaceKind::Asphalt;
    for (int i = 0; i < count; ++i) {
        Casing c;
        c.position = port + randomDir() * 0.005f;
        c.velocity = dir * (sc.speed * (0.85f + 0.3f * random())) + randomDir() * (0.25f * sc.speed);
        c.spin = randomDir() * (sc.finish == CaseFinish::Confetti ? 6.0f : 25.0f);
        c.kind = kind;
        c.scale = sc.length / caseMeshLength(kind);
        c.life = m_time;
        c.wakeAt = m_time + sc.delay;
        c.floor = g.hit ? g.point.y + 0.006f : port.y - 1.3f;
        c.restitution = caseRestitution(ground);
        c.sinks = ground == SurfaceKind::Water;
        c.drag = sc.finish == CaseFinish::Confetti ? 6.0f : 0.0f;
        if (m_casings.size() >= kMaxCasings)
            m_casings.pop_front();
        m_casings.push_back(c);
    }
}

void CombatView::onImpact(const ImpactEvent& e)
{
    const glm::vec3 n = glm::length(e.normal) > 0.1f ? e.normal : -e.direction;
    switch (e.surface) {
    case Surface::World:
    case Surface::Prop:
        if (!e.melee) {
            // What this material does when a bullet arrives with this much energy (GunEffects.h).
            const float energyJ = e.energy > 0.0f ? e.energy : 500.0f;
            const ImpactLook look = impactLook(e.material, energyJ, e.exit, e.ricochet);
            const glm::vec3 out = e.exit ? e.direction : n; // spall leaves the far side along the bullet
            if (look.decal)
                addDecal(e.point, n, look.decalSize, look.hole, look.ring);
            if (look.sparks > 0)
                burst(e.point, out, e.direction, look.sparks, 6.0f + 2.0f * random(), {1.6f, 0.95f, 0.4f}, 0.006f, 0.2f, true,
                      0.012f, 9.81f);
            if (look.dustCount > 0)
                puff(e.point, out, look.dustCount, look.dust, look.dustSize, e.material == SurfaceKind::Drywall ? 1.4f : 0.8f);
            if (look.chipCount > 0)
                burst(e.point, out, e.direction, look.chipCount, look.shards ? 3.0f : 2.6f, look.chips,
                      look.shards ? 0.007f : 0.008f, look.leaves ? 1.6f : 0.7f, false, 0.0f, look.leaves ? 2.0f : 9.81f,
                      look.leaves ? 0.3f : 1.0f);
            if (look.splash) // a white column of water thrown straight up
                burst(e.point, glm::vec3(0, 1, 0), glm::vec3(0, 1, 0), look.dustCount * 3, 4.5f, look.dust, 0.012f, 0.9f,
                      false, 0.0f, 9.81f, 2.5f);
        }
        break;
    case Surface::CarBody: {
        burst(e.point, n, e.direction, 8, 7.0f, {1.0f, 0.7f, 0.3f}, 0.006f, 0.22f, true, 0.014f, 9.81f);
        if (!e.melee && e.carId) {
            CarDecals& cd = m_carDecals[e.carId];
            if (cd.holes.size() >= kMaxCarHoles)
                cd.holes.erase(cd.holes.begin());
            cd.holes.push_back({e.carPoint, glm::normalize(e.carNormal), 0.8f, random() * 2.0f * kPi});
            cd.dirty = true;
        }
        break;
    }
    case Surface::CarGlass:
        // Safety glass bursts into little cubes.
        burst(e.point, n, e.direction, 26, 3.5f, {0.72f, 0.8f, 0.84f}, 0.008f, 1.4f, false, 0.0f, 9.81f, 0.2f);
        burst(e.point, -n, e.direction, 18, 2.5f, {0.7f, 0.78f, 0.82f}, 0.007f, 1.2f, false, 0.0f, 9.81f, 0.0f);
        break;
    case Surface::Tyre:
        puff(e.point, n, 8, {0.4f, 0.4f, 0.4f}, 0.05f, 1.0f);
        burst(e.point, n, e.direction, 10, 4.0f, {0.05f, 0.05f, 0.05f}, 0.012f, 0.8f, false, 0.0f, 9.81f, 0.6f);
        break;
    case Surface::Flesh:
        // A short dark-red mist (kept small: this isn't a gore game).
        puff(e.point, -e.direction, e.melee ? 1 : 4, {0.32f, 0.03f, 0.03f}, 0.025f, 0.3f);
        if (!e.melee)
            burst(e.point, e.direction, e.direction, 4, 2.0f, {0.28f, 0.02f, 0.02f}, 0.007f, 0.35f, false, 0.0f, 9.81f, -0.5f);
        m_hitMarker = 0.0f;
        break;
    }
}

glm::vec2 CombatView::update(Simulation& sim, float dt, const glm::vec3& viewPos, const glm::vec3& viewRight)
{
    m_time += dt;
    m_hintTime += dt;
    Combat& combat = sim.combat();
    const std::vector<ShotEvent> shots = combat.takeShots();
    const std::vector<ImpactEvent> impacts = combat.takeImpacts();
    for (const ShotEvent& s : shots)
        onShot(s, sim);
    for (const ImpactEvent& e : impacts)
        onImpact(e);
    m_audio.update(shots, impacts, combat, viewPos, viewRight, dt);
    // A revolver or a double keeps its empties until it's opened: out they all fall.
    {
        const WeaponId cur = combat.current();
        const GunModel gm = isCartridgeGun(cur) ? combat.fitted(cur) : GunModel::None;
        const bool keeps = gm != GunModel::None && !spentCase(gm).onShot;
        const int inGun = keeps ? combat.magazine(cur) : 0;
        if (keeps && cur == m_dumpWeapon && combat.reloadStage() >= ReloadStage::Drop && m_lastStageForDump < ReloadStage::Drop &&
            combat.reloadKind() == ReloadKind::Empty) {
            const int spent = std::max(0, gunSpec(gm).capacity - m_lastInGun);
            glm::vec3 pos;
            glm::mat3 rot;
            if (spent > 0 && weaponTransform(sim, 1.0f, pos, rot))
                spawnCases(sim, spentCase(gm), pos + rot[2] * 0.04f + rot[1] * 0.06f, rot[2], -rot[0], rot[1], spent);
        }
        m_dumpWeapon = cur;
        m_lastStageForDump = combat.reloadStage();
        if (combat.reloadStage() == ReloadStage::Start || combat.reloadProgress() < 0.0f)
            m_lastInGun = inGun;
    }
    ordnanceEffects(combat, dt);

    // Particles.
    m_flash = std::max(0.0f, m_flash - dt);
    for (size_t i = 0; i < m_particles.size();) {
        Particle& p = m_particles[i];
        p.life += dt;
        if (p.life >= p.maxLife) {
            p = m_particles.back();
            m_particles.pop_back();
            continue;
        }
        p.velocity.y -= p.gravity * dt;
        p.velocity *= std::exp(-p.drag * dt);
        p.position += p.velocity * dt;
        if (p.bounce && p.position.y < p.floor) { // skitters along the road
            p.position.y = p.floor;
            p.velocity.y = std::abs(p.velocity.y) * 0.35f;
            p.velocity.x *= 0.7f;
            p.velocity.z *= 0.7f;
        } else if (!p.bounce && p.position.y < p.floor && p.velocity.y < 0.0f) {
            p.life = std::max(p.life, p.maxLife - 0.05f); // a drop falling back into the water: gone
        }
        p.size += p.grow * dt;
        ++i;
    }
    // Spent cases: fall, bounce, settle.
    for (Casing& c : m_casings) {
        if (c.resting || m_time < c.wakeAt)
            continue; // (a pump or a bolt: not thrown till the hand works it)
        c.velocity.y -= 9.81f * dt;
        c.velocity *= std::exp(-c.drag * dt);
        c.position += c.velocity * dt;
        c.rotation = glm::normalize(glm::quat(0.0f, c.spin * (0.5f * dt)) * c.rotation + c.rotation);
        if (c.position.y < c.floor) {
            if (c.sinks) { // into the water: gone
                c.position.y = c.floor - 1.0f;
                c.resting = true;
                continue;
            }
            c.position.y = c.floor;
            // Brass rings off concrete and skitters; it thuds into dirt and stops.
            c.velocity.y = -c.velocity.y * c.restitution;
            c.velocity.x *= 0.35f + c.restitution;
            c.velocity.z *= 0.35f + c.restitution;
            c.spin *= 0.5f;
            c.bounced = true;
            if (std::abs(c.velocity.y) < 0.3f) {
                c.resting = true;
                // Lie on its side.
                const glm::vec3 axis = c.rotation * glm::vec3(0, 1, 0);
                const glm::vec3 flat = glm::normalize(glm::vec3(axis.x, 0.0f, axis.z) + glm::vec3(0.001f, 0.0f, 0.0f));
                const float roll = c.spin.x; // any old angle around its own length
                c.rotation = glm::angleAxis(roll, flat) *
                             glm::angleAxis(kPi * 0.5f, glm::normalize(glm::cross(glm::vec3(0, 1, 0), flat)));
            }
        }
    }
    m_hitMarker += dt;
    // The kick climbs while the trigger is held; once it lets go, the aim
    // settles back most of the way (the rest is the player's job).
    glm::vec2 kick = combat.takeRecoil();
    if (kick.x != 0.0f || kick.y != 0.0f) {
        m_recoilDebt += kick.x * 0.7f;
        m_sinceKick = 0.0f;
    } else {
        m_sinceKick += dt;
        if (m_sinceKick > 0.12f) {
            const float back = m_recoilDebt * (1.0f - std::exp(-7.0f * dt));
            m_recoilDebt -= back;
            kick.x -= back;
        }
    }
    return kick;
}

void CombatView::ordnanceEffects(const Combat& combat, float dt)
{
    const std::vector<Ordnance>& all = combat.ordnance();
    m_trailCarry.resize(all.size(), 0.0f);
    for (size_t i = 0; i < all.size(); ++i) {
        const Ordnance& o = all[i];
        if (o.kind != WeaponId::Rocket)
            continue;
        const glm::vec3 step = o.position - o.previous;
        const float len = glm::length(step);
        if (len < 1e-3f)
            continue;
        const glm::vec3 dir = step / len;
        // The sustainer's flame, and a puff of grey smoke every couple of
        // metres along the path (the trail hangs for a few seconds).
        const bool burning = o.motor > 0.0f && o.motor < 0.5f;
        if (burning)
            burst(o.position - dir * 0.5f, -dir, -dir, 2, 6.0f, {1.0f, 0.7f, 0.3f}, 0.05f, 0.06f, true, 0.0f, 0.0f, 0.0f);
        m_trailCarry[i] += len;
        const float every = burning ? 1.6f : 3.0f;
        while (m_trailCarry[i] >= every && m_particles.size() + 50 < kMaxParticles) {
            m_trailCarry[i] -= every;
            Particle q;
            q.position = o.position - dir * (0.5f + m_trailCarry[i]) + randomDir() * 0.06f;
            q.velocity = randomDir() * 0.5f - dir * 1.5f;
            q.color = glm::vec3(burning ? 0.78f : 0.7f) * (0.9f + 0.15f * random());
            q.size = 0.12f;
            q.grow = 0.35f;
            q.maxLife = 2.6f + 1.2f * random();
            q.gravity = -0.12f;
            q.drag = 1.2f;
            m_particles.push_back(q);
        }
    }
    (void)dt;
}

// ---------------------------------------------------------------------------
// Drawing

const WeaponModel& CombatView::heldModel(const Combat& combat, WeaponId id)
{
    const GunModel m = isCartridgeGun(id) ? combat.fitted(id) : GunModel::None;
    if (m == GunModel::None || m == defaultModel(id))
        return m_models[size_t(id)];
    if (!m_rosterMeshes[size_t(m)]) {
        m_rosterModels[size_t(m)] = buildWeaponModel(m);
        m_rosterMeshes[size_t(m)] = std::make_unique<redline::Mesh>(m_rosterModels[size_t(m)].mesh);
    }
    return m_rosterModels[size_t(m)];
}

redline::Mesh* CombatView::heldMesh(const Combat& combat, WeaponId id)
{
    const GunModel m = isCartridgeGun(id) ? combat.fitted(id) : GunModel::None;
    if (m == GunModel::None || m == defaultModel(id))
        return m_weaponMeshes[size_t(id)].get();
    heldModel(combat, id);
    return m_rosterMeshes[size_t(m)].get();
}

bool CombatView::weaponTransform(const Simulation& sim, float blend, glm::vec3& pos, glm::mat3& rot)
{
    const Combat& combat = sim.combat();
    const WeaponId id = combat.current();
    if (!heldMesh(combat, id))
        return false;
    const Player& player = sim.player();
    const auto& bones = sim.playerBones();
    if (const Car* car = sim.playerCar()) {
        if (!combat.raised() || !combat.info(id).usableInCar)
            return false;
        const glm::quat r = car->current.rotation;
        const glm::vec3 chest = bones[Chest].at(blend).position;
        const glm::vec3 local = glm::inverse(r) * (chest - car->current.position);
        const float side = local.x >= 0.0f ? 1.0f : -1.0f;
        const glm::vec3 fwd = glm::length(m_flashCarDir) > 0.1f && m_flashFromCar ? m_flashCarDir : r * glm::vec3(side, 0, 0.6f);
        rot = basis(fwd, glm::vec3(0, 1, 0));
        pos = chest + r * glm::vec3(side * 0.5f, 0.0f, 0.22f);
        return true;
    }
    const BoneTransform fore = bones[weaponInfo(id).hold == HoldStyle::Bow ? ForeArmL : ForeArmR].at(blend);
    pos = fore.position + fore.rotation * glm::vec3(0.0f, -kPalmAlongForearm * m_rig.scale(), 0.0f);
    const WeaponHold& hold = combat.hold();
    if (player.state() == Player::State::OnFoot && hold.posed) {
        const glm::quat facing = yawRotation(player.yaw());
        rot = basis(facing * hold.forwardModel, facing * hold.upModel);
        m_gunRelative = glm::normalize(glm::inverse(fore.rotation) * glm::quat_cast(rot));
    } else {
        if (m_gunRelative == glm::quat(1, 0, 0, 0))
            m_gunRelative = glm::quat_cast(glm::mat3(glm::vec3(1, 0, 0), glm::vec3(0, 0, 1), glm::vec3(0, -1, 0)));
        rot = glm::mat3_cast(fore.rotation * m_gunRelative);
    }
    return true;
}

void CombatView::draw(const Simulation& sim, float blend, const glm::vec3& viewPos, const glm::vec3& viewForward,
                      std::vector<MeshInstance>& out)
{
    const Combat& combat = sim.combat();
    // The weapon in hand, and its flash.
    glm::vec3 gunPos;
    glm::mat3 gunRot;
    if (weaponTransform(sim, blend, gunPos, gunRot)) {
        const WeaponId id = combat.current();
        out.push_back({heldMesh(combat, id), gunRot, gunPos});
        // Attachments on their mounts; a muzzle device moves the flash out to its end.
        const WeaponModel& held = heldModel(combat, id);
        float muzzleOut = 0.0f;
        const uint16_t mask = isCartridgeGun(id) ? combat.attachments(id) : 0;
        for (int a = 0; a < kAttachmentCount; ++a) {
            if (!(mask & bit(Attachment(a))) || !m_attachmentMeshes[size_t(a)])
                continue;
            glm::vec3 at{0.0f};
            switch (attachmentInfo(Attachment(a)).mount) {
            case Mount::Muzzle: at = held.muzzle; muzzleOut = muzzleExtension(Attachment(a)); break;
            case Mount::TopRail: at = held.topRail; break;
            case Mount::UnderRail: at = held.underRail; break;
            case Mount::SideRail: at = held.sideRail; break;
            default: continue;
            }
            out.push_back({m_attachmentMeshes[size_t(a)].get(), gunRot, gunPos + gunRot * at});
        }
        if (weaponInfo(id).hold == HoldStyle::Bow)
            drawBow(sim, blend, gunPos, gunRot, out);
        else if (m_flash > 0.0f && isFirearm(id)) {
            const glm::vec3 muzzle = gunPos + gunRot * (held.muzzle + glm::vec3(0.0f, 0.0f, muzzleOut));
            const glm::mat3 roll = glm::mat3_cast(glm::angleAxis(m_flashRoll, glm::vec3(0, 0, 1)));
            out.push_back({(m_flashBigNow ? m_flashBig : m_flashSmall).get(), gunRot * roll * m_flashScale, muzzle});
        }
    } else if (m_flash > 0.0f && m_flashFromCar) {
        out.push_back({m_flashSmall.get(), basis(m_flashCarDir, glm::vec3(0, 1, 0)), m_flashCarPos});
    }

    // A rocket loaded in the launcher.
    if (combat.current() == WeaponId::Rocket && combat.magazine(WeaponId::Rocket) > 0 && !combat.reloading() &&
        weaponTransform(sim, blend, gunPos, gunRot))
        out.push_back({m_rocketMesh.get(), gunRot, gunPos + gunRot * m_models[size_t(WeaponId::Rocket)].muzzle});
    // Grenades in the air and on the ground, charges stuck to walls and
    // cars, rockets in flight.
    for (const Ordnance& o : combat.ordnance()) {
        if (glm::length(o.position - viewPos) > 400.0f)
            continue;
        const glm::vec3 p = (o.stuck || o.resting) ? o.position : glm::mix(o.previous, o.position, blend);
        if (o.kind == WeaponId::Rocket) {
            const glm::vec3 v = glm::length(o.velocity) > 0.1f ? o.velocity : glm::vec3(0, 0, 1);
            out.push_back({m_rocketMesh.get(), basis(glm::normalize(v), glm::vec3(0, 1, 0)), p});
            continue;
        }
        const redline::Mesh* mesh = m_weaponMeshes[size_t(o.kind)].get();
        if (!mesh)
            continue;
        glm::mat3 rot;
        if (o.stuck || o.resting) {
            // Flat on what it's stuck to (a charge's broad face against the wall).
            const glm::vec3 n = glm::length(o.stuckNormal) > 0.1f ? glm::normalize(o.stuckNormal) : glm::vec3(0, 1, 0);
            const glm::vec3 helper = std::abs(n.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
            const glm::vec3 fwd = glm::normalize(glm::cross(helper, n));
            rot = basis(fwd, n);
        } else {
            rot = glm::mat3_cast(glm::angleAxis(o.spin, o.spinAxis));
        }
        const float lift = o.kind == WeaponId::Sticky ? 0.0f : 0.03f;
        out.push_back({mesh, rot, p + rot * glm::vec3(0.0f, lift, 0.0f)});
    }

    // Arrows in flight, and stuck in the ground, trees and walls.
    for (const Arrow& a : combat.arrows()) {
        if (a.inFlesh || glm::length(a.position - viewPos) > 120.0f)
            continue;
        const glm::vec3 p = a.flying ? glm::mix(a.previous, a.position, blend) : a.position;
        const glm::vec3 v = glm::length(a.velocity) > 0.1f ? a.velocity : a.position - a.previous;
        if (glm::length(v) < 1e-4f)
            continue;
        out.push_back({m_arrowMesh.get(), basis(glm::normalize(v), glm::vec3(0, 1, 0)), p});
    }

    // Range dummies.
    for (auto& kv : m_dummyBodies)
        kv.second.seen = false;
    for (const auto& dp : combat.dummies().dummies()) {
        const TargetDummies::Dummy& d = *dp;
        const glm::vec3 anchor = glm::mix(d.previous[Pelvis].position, d.bones[Pelvis].position, blend);
        if (glm::length(anchor - viewPos) > 160.0f)
            continue;
        if (m_dummySkinned && bonePalette) {
            // GPU skinning (like the crowd): the look's shared mesh, bent by this dummy's bones.
            const size_t look = size_t(d.look % 4);
            const redline::SkinnedMeshData& skin = m_dummySkins[look];
            if (!m_dummyGpu[look])
                m_dummyGpu[look] = std::make_unique<redline::Mesh>(redline::skinnedMeshData(skin));
            m_boneScratch.resize(BoneCount);
            for (int b = 0; b < BoneCount; ++b) {
                const glm::vec3 p = glm::mix(d.previous[size_t(b)].position, d.bones[size_t(b)].position, blend);
                const glm::quat q = glm::slerp(d.previous[size_t(b)].rotation, d.bones[size_t(b)].rotation, blend);
                m_boneScratch[size_t(b)] = glm::translate(glm::mat4(1.0f), p - anchor) * glm::mat4_cast(q);
            }
            restHair(skin, m_boneScratch); // any hair guide bones follow the head
            redline::MeshInstance inst{m_dummyGpu[look].get(), glm::mat3(1.0f), anchor};
            inst.bones = redline::appendBonePalette(skin, m_boneScratch, *bonePalette);
            inst.bounds = redline::poseBounds(m_boneScratch, anchor, 0.45f);
            out.push_back(inst);
        } else if (m_dummySkinned) {
            DummyBody& body = m_dummyBodies[d.id];
            body.seen = true;
            const redline::SkinnedMeshData& skin = m_dummySkins[size_t(d.look % 4)];
            m_boneScratch.resize(BoneCount);
            for (int b = 0; b < BoneCount; ++b) {
                const glm::vec3 p = glm::mix(d.previous[size_t(b)].position, d.bones[size_t(b)].position, blend);
                const glm::quat q = glm::slerp(d.previous[size_t(b)].rotation, d.bones[size_t(b)].rotation, blend);
                m_boneScratch[size_t(b)] = glm::translate(glm::mat4(1.0f), p - anchor) * glm::mat4_cast(q);
            }
            restHair(skin, m_boneScratch); // the hands, fingers and any hair guides
            redline::Bounds bounds;
            redline::skinVertices(skin, m_boneScratch, m_skinScratch, bounds);
            if (!body.mesh)
                body.mesh = std::make_unique<redline::Mesh>(skin.bindPose, redline::MeshUsage::Dynamic);
            body.mesh->updateVertices(m_skinScratch, bounds);
            out.push_back({body.mesh.get(), glm::mat3(1.0f), anchor});
        }
    }
    for (auto it = m_dummyBodies.begin(); it != m_dummyBodies.end();)
        it = it->second.seen ? std::next(it) : m_dummyBodies.erase(it);

    // Bullet holes in the street and walls.
    if (m_decalsDirty) {
        redline::profile::Scope decalScope("combat: decals");
        rebuildDecals();
    }
    if (m_decalMesh)
        out.push_back({m_decalMesh.get(), glm::mat3(1.0f), m_decalAnchor});
    // ...and in cars, moving with them.
    for (auto& kv : m_carDecals)
        kv.second.seen = false;
    for (const auto& c : sim.cars().cars()) {
        auto it = m_carDecals.find(c->id);
        if (it == m_carDecals.end())
            continue;
        CarDecals& cd = it->second;
        cd.seen = true;
        if (cd.dirty) {
            redline::MeshBuilder mb;
            for (const Decal& d : cd.holes)
                addHoleGeometry(mb, d, glm::vec3(0.0f));
            cd.mesh = std::make_unique<redline::Mesh>(mb.data());
            cd.dirty = false;
        }
        const glm::vec3 pos = glm::mix(c->previous.position, c->current.position, blend);
        const glm::quat rot = glm::slerp(c->previous.rotation, c->current.rotation, blend);
        if (cd.mesh && glm::length(pos - viewPos) < 120.0f)
            out.push_back({cd.mesh.get(), glm::mat3_cast(rot), pos});
    }
    for (auto it = m_carDecals.begin(); it != m_carDecals.end();)
        it = it->second.seen ? std::next(it) : m_carDecals.erase(it);

    // Spent cases.
    for (const Casing& c : m_casings)
        if (glm::length(c.position - viewPos) < 40.0f)
            if (m_time >= c.wakeAt)
                out.push_back({m_casingMeshes[size_t(c.kind)].get(), glm::mat3_cast(c.rotation) * c.scale, c.position});

    // Particles, facing the camera.
    if (!m_particles.empty()) {
        redline::profile::Scope particleScope("combat: particles");
        const glm::vec3 fwd = glm::normalize(viewForward);
        const glm::vec3 right = glm::normalize(glm::cross(fwd, glm::vec3(0, 1, 0)));
        const glm::vec3 up = glm::cross(right, fwd);
        std::vector<redline::Vertex>& verts = m_particleData.vertices;
        redline::Bounds bounds;
        size_t q = 0;
        for (const Particle& p : m_particles) {
            if (q >= kMaxParticles)
                break;
            const glm::vec3 c = p.position - viewPos;
            glm::vec3 a, b;
            const float speed = glm::length(p.velocity);
            if (p.stretch > 0.0f && speed > 0.5f) {
                // A streak along its path.
                const glm::vec3 axis = p.velocity / speed;
                // Wound to face the camera (a x b toward it), or back-face culling hides every streak.
                glm::vec3 side = glm::cross(glm::normalize(c + fwd * 0.001f), axis);
                side = glm::length(side) > 1e-4f ? glm::normalize(side) : right;
                a = side * p.size;
                b = axis * (std::max(speed * p.stretch, p.size) * 0.5f);
            } else {
                a = right * p.size;
                b = up * p.size;
            }
            const float fade = 1.0f - p.life / p.maxLife;
            const glm::vec3 col = p.glow ? p.color * (0.4f + 0.6f * fade) : p.color;
            const Material mat = p.glow ? Material::Emissive : Material::Plain;
            const glm::vec3 corners[4] = {c - a - b, c + a - b, c + a + b, c - a + b};
            for (int k = 0; k < 4; ++k) {
                redline::Vertex& v = verts[q * 4 + size_t(k)];
                v.position = corners[k];
                v.normal = -fwd;
                v.color = col;
                v.material = float(mat);
                v.uv = glm::vec2(0.0f);
                v.layer = -1.0f;
                bounds.include(corners[k]);
            }
            ++q;
        }
        for (size_t i = q; i < kMaxParticles; ++i)
            for (int k = 0; k < 4; ++k)
                verts[i * 4 + size_t(k)].position = glm::vec3(0.0f);
        if (q > 0) {
            m_particleMesh->updateVertices(verts, bounds);
            out.push_back({m_particleMesh.get(), glm::mat3(1.0f), viewPos});
        }
    }
}

void CombatView::drawBow(const Simulation& sim, float blend, const glm::vec3& gunPos, const glm::mat3& gunRot,
                         std::vector<MeshInstance>& out)
{
    const Combat& combat = sim.combat();
    const WeaponModel& model = m_models[size_t(WeaponId::Bow)];
    const glm::vec3 top = gunPos + gunRot * model.stringTop;
    const glm::vec3 bottom = gunPos + gunRot * model.stringBottom;
    glm::vec3 nock = gunPos + gunRot * model.stringRest;
    // Drawn: the string goes back to the right hand at the jaw.
    const bool drawn = combat.raised() && !combat.reloading() && sim.player().state() == Player::State::OnFoot;
    if (drawn) {
        const BoneTransform fore = sim.playerBones()[ForeArmR].at(blend);
        nock = fore.position + fore.rotation * glm::vec3(0.0f, -kPalmAlongForearm * m_rig.scale(), 0.0f);
    }
    // The string: two thin rods meeting at the nock point.
    redline::MeshBuilder mb;
    const glm::vec3 kString{0.12f, 0.1f, 0.08f};
    auto strand = [&](const glm::vec3& a, const glm::vec3& b) {
        const glm::vec3 d = b - a;
        const float len = glm::length(d);
        if (len < 1e-3f)
            return;
        const size_t from = mb.vertexCount();
        mb.cylinder({0, 0, 0}, 0.0016f, len, kString, Material::Plain, 6, false, false);
        const glm::vec3 dir = d / len;
        glm::vec3 axis = glm::cross(glm::vec3(0, 1, 0), dir);
        const float s = glm::length(axis);
        const glm::quat q = s < 1e-5f ? glm::quat(1, 0, 0, 0)
                                      : glm::angleAxis(std::atan2(s, glm::dot(glm::vec3(0, 1, 0), dir)), axis / s);
        mb.transformFrom(from, glm::mat3_cast(q), a - gunPos);
    };
    strand(top, nock);
    strand(nock, bottom);
    redline::Bounds bounds;
    for (const redline::Vertex& v : mb.data().vertices)
        bounds.include(v.position);
    if (!m_stringMesh)
        m_stringMesh = std::make_unique<redline::Mesh>(mb.data(), redline::MeshUsage::Dynamic);
    else
        m_stringMesh->updateVertices(mb.data().vertices, bounds);
    out.push_back({m_stringMesh.get(), glm::mat3(1.0f), gunPos});
    // A nocked arrow, resting on the rest with its nock on the string.
    if (combat.magazine(WeaponId::Bow) > 0 && !combat.reloading()) {
        const glm::vec3 rest = gunPos + gunRot * model.muzzle;
        const glm::vec3 dir = glm::normalize(rest - nock);
        out.push_back({m_arrowMesh.get(), basis(dir, gunRot[1]), nock + dir * kArrowLength});
    }
}

// ---------------------------------------------------------------------------
// HUD

void CombatView::drawHud(redline::Renderer& renderer, glm::ivec2 size, const Simulation& sim, bool flying, float fovY)
{
    m_hud.begin(renderer.overlay);
    if (flying || size.y <= 0)
        return;
    const Combat& combat = sim.combat();
    const float s = float(size.y) / 1080.0f;
    const glm::vec2 centre(float(size.x) * 0.5f, float(size.y) * 0.5f);
    const WeaponId id = combat.current();
    const WeaponInfo& w = combat.info(id);
    const bool driving = sim.playerCar() != nullptr;
    const bool onFoot = !driving && sim.player().state() == Player::State::OnFoot;
    const Rgba accent{0.86f, 0.13f, 0.16f, 1.0f}; // Redline red

    // --- Crosshair ---
    const bool scoped = combat.scopeFov() > 0.0f && combat.aiming() && onFoot; // the scope has its own reticle
    const bool showCross = usesAmmo(id) && (combat.raised() || combat.aiming()) && (onFoot || (driving && w.usableInCar)) &&
                           !m_wheelOpen && !scoped;
    // The crosshair sits where the muzzle points: recoil the arms haven't
    // brought back yet moves it, so it's always where the next bullet goes.
    glm::vec2 reticle = centre;
    {
        const glm::vec2 off = combat.reticleOffset();
        const float pxPerTan = float(size.y) * 0.5f / std::tan(glm::radians(fovY * 0.5f));
        reticle += glm::vec2(std::tan(glm::radians(off.y)), -std::tan(glm::radians(off.x))) * pxPerTan;
    }
    if (showCross) {
        const glm::vec2 centre = reticle;
        const float spreadPx = std::tan(glm::radians(combat.spreadDegrees())) / std::tan(glm::radians(fovY * 0.5f)) *
                               (float(size.y) * 0.5f);
        const float gap = std::max(spreadPx, 5.0f * s) + 3.0f * s;
        const float len = 9.0f * s, thick = std::max(1.5f, 2.0f * s);
        const Rgba col = combat.aimOnPerson() ? Rgba{1.0f, 0.3f, 0.25f, 0.95f} : Rgba::white(0.92f);
        const glm::vec2 dirs[4] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        for (const glm::vec2& d : dirs)
            m_hud.line(centre + d * gap, centre + d * (gap + len), thick + 2.0f, Rgba::black(0.45f));
        for (const glm::vec2& d : dirs)
            m_hud.line(centre + d * gap, centre + d * (gap + len), thick, col);
        m_hud.disc(centre, 2.6f * s, Rgba::black(0.45f));
        m_hud.disc(centre, 1.6f * s, col);
        // Holding the breath: a thin bar under the crosshair runs down; red once it's a gasp.
        if (combat.holdingBreath() || combat.gasping()) {
            const float bw = 46.0f * s, bh = 3.0f * s;
            const glm::vec2 p(centre.x - bw * 0.5f, centre.y + gap + len + 10.0f * s);
            m_hud.rect(p, {bw, bh}, Rgba::black(0.45f));
            if (combat.gasping())
                m_hud.rect(p, {bw, bh}, accent.withAlpha(0.8f));
            else
                m_hud.rect(p, {bw * combat.breath01(), bh}, Rgba::white(0.85f));
        }
    } else if (onFoot && (combat.aiming() || combat.raised()) && !m_wheelOpen && !scoped) {
        m_hud.disc(centre, 3.0f * s, Rgba::black(0.4f));
        m_hud.disc(centre, 2.0f * s, Rgba::white(0.85f));
    }
    // --- Hit marker ---
    if (combat.sinceHit() < 0.3f) {
        const float a = 1.0f - combat.sinceHit() / 0.3f;
        const Rgba col = combat.lastHitKilled() ? accent.withAlpha(a) : Rgba::white(a);
        for (int i = 0; i < 4; ++i) {
            const float ang = kPi * 0.25f + float(i) * kPi * 0.5f;
            const glm::vec2 d(std::cos(ang), std::sin(ang));
            m_hud.line(centre + d * (9.0f * s), centre + d * (19.0f * s), 2.4f * s, col);
        }
    }

    // --- Weapon and ammo, bottom right ---
    if (!m_wheelOpen && (onFoot || driving)) {
        const float right = float(size.x) - 46.0f * s;
        const float base = float(size.y) - 52.0f * s;
        if (usesAmmo(id)) {
            char mag[16], spare[16];
            const GunState& gs = combat.gun(id);
            if (isCartridgeGun(id) && gs.chamber == Chamber::Live)
                std::snprintf(mag, sizeof mag, "%d+1", std::max(gs.magazine, 0)); // the round in the chamber
            else
                std::snprintf(mag, sizeof mag, "%d", combat.magazine(id));
            std::snprintf(spare, sizeof spare, "/ %d", combat.spare(id));
            const float wSpare = m_hud.shadowedText(spare, {right, base}, 34.0f * s, Rgba::white(0.75f), TextAlign::Right);
            const Rgba magCol = combat.magazine(id) == 0 ? accent : Rgba::white();
            m_hud.shadowedText(mag, {right - wSpare - 10.0f * s, base}, 58.0f * s, magCol, TextAlign::Right);
        }
        m_hud.shadowedText(w.name, {right, base - (usesAmmo(id) ? 62.0f : 8.0f) * s}, 30.0f * s, Rgba::white(0.9f),
                           TextAlign::Right);
        if (combat.reloading()) {
            const float bw = 200.0f * s, bh = 5.0f * s;
            const glm::vec2 p(right - bw, base + 14.0f * s);
            m_hud.rect(p, {bw, bh}, Rgba::black(0.5f));
            m_hud.rect(p, {bw * std::clamp(combat.reloadProgress(), 0.0f, 1.0f), bh}, Rgba::white(0.9f));
            const char* what = "RELOADING";
            switch (combat.reloadKind()) {
            case ReloadKind::TapRack: what = "TAP, RACK"; break;
            case ReloadKind::ClearJam: what = "CLEARING THE DOUBLE FEED"; break;
            case ReloadKind::ClearBarrel: what = "RODDING THE BARREL"; break;
            case ReloadKind::Tactical: what = "RELOADING (TACTICAL)"; break;
            default: break;
            }
            m_hud.shadowedText(what, {right - bw, base + 40.0f * s}, 20.0f * s, Rgba::white(0.8f));
        } else if (isCartridgeGun(id) && combat.gun(id).stoppage != Stoppage::None) {
            // A stoppage: what it is and how to clear it, in red.
            const GunState& gs = combat.gun(id);
            const float pulse = 0.7f + 0.3f * std::sin(m_time * 8.0f);
            m_hud.shadowedText(stoppageName(gs.stoppage), {right, base + 30.0f * s}, 24.0f * s, accent.withAlpha(pulse),
                               TextAlign::Right);
            m_hud.shadowedText(clearHint(gs.stoppage), {right, base + 54.0f * s}, 18.0f * s, Rgba::white(0.8f), TextAlign::Right);
        }
        // Charges out there waiting: say so, and what sets them off.
        if (const int placed = combat.stickiesPlaced(); placed > 0) {
            char line[64];
            std::snprintf(line, sizeof line, "%d charge%s placed  [G] detonate", placed, placed == 1 ? "" : "s");
            const float pulse = 0.65f + 0.35f * std::sin(m_time * 6.0f);
            m_hud.shadowedText(line, {right, base - (usesAmmo(id) ? 100.0f : 46.0f) * s}, 22.0f * s, accent.withAlpha(pulse),
                               TextAlign::Right);
        }
    }

    // --- Weapon wheel ---
    if (m_wheelOpen) {
        const float r0 = 105.0f * s, r1 = 290.0f * s;
        m_hud.disc(centre, r1 + 18.0f * s, Rgba::black(0.35f));
        const float segAngle = 2.0f * kPi / float(kWeaponCount);
        for (int i = 0; i < kWeaponCount; ++i) {
            const float mid = -kPi * 0.5f + float(i) * segAngle;
            const float a0 = mid - segAngle * 0.5f + 0.012f, a1 = mid + segAngle * 0.5f - 0.012f;
            const bool owned = combat.owned(WeaponId(i));
            const bool hover = i == m_wheelHover;
            const bool inHand = WeaponId(i) == id;
            Rgba fill = Rgba::black(owned ? 0.55f : 0.3f);
            if (hover)
                fill = accent.withAlpha(0.85f);
            m_hud.arc(centre, r0, r1, a0, a1, fill);
            if (inHand && !hover)
                m_hud.arc(centre, r1 - 6.0f * s, r1, a0, a1, accent);
            const glm::vec2 label = centre + glm::vec2(std::cos(mid), std::sin(mid)) * ((r0 + r1) * 0.5f);
            const WeaponInfo& wi = combat.info(WeaponId(i));
            m_hud.text(std::to_string(i + 1), label + glm::vec2(0.0f, -34.0f * s), 18.0f * s, Rgba::white(0.5f), TextAlign::Center);
            // Two-word names split over two lines, so they fit the slice.
            std::string name = wi.name, second;
            const size_t sp = name.find(' ');
            if (sp != std::string::npos && m_hud.textWidth(name, 26.0f * s) > (r1 - r0) * 0.9f) {
                second = name.substr(sp + 1);
                name = name.substr(0, sp);
            }
            const Rgba textCol = owned ? Rgba::white() : Rgba::white(0.35f);
            m_hud.text(name, label + glm::vec2(0.0f, second.empty() ? 4.0f * s : -4.0f * s), 26.0f * s, textCol, TextAlign::Center);
            if (!second.empty())
                m_hud.text(second, label + glm::vec2(0.0f, 20.0f * s), 22.0f * s, textCol, TextAlign::Center);
            if (owned && usesAmmo(WeaponId(i))) {
                char ammo[32];
                std::snprintf(ammo, sizeof ammo, "%d / %d", combat.magazine(WeaponId(i)), combat.spare(WeaponId(i)));
                m_hud.text(ammo, label + glm::vec2(0.0f, (second.empty() ? 30.0f : 44.0f) * s), 18.0f * s, Rgba::white(0.7f),
                           TextAlign::Center);
            }
        }
        // The middle: what you're pointing at.
        m_hud.disc(centre, r0 - 6.0f * s, Rgba::black(0.6f));
        const WeaponInfo& shown = combat.info(m_wheelHover >= 0 ? WeaponId(m_wheelHover) : id);
        std::string name = shown.name, second;
        const size_t sp = name.find(' ');
        if (sp != std::string::npos && m_hud.textWidth(name, 30.0f * s) > r0 * 1.7f) {
            second = name.substr(sp + 1);
            name = name.substr(0, sp);
        }
        m_hud.text(name, centre + glm::vec2(0.0f, second.empty() ? 8.0f * s : -6.0f * s), 30.0f * s, Rgba::white(), TextAlign::Center);
        if (!second.empty())
            m_hud.text(second, centre + glm::vec2(0.0f, 22.0f * s), 26.0f * s, Rgba::white(), TextAlign::Center);
        m_hud.shadowedText(shown.blurb, centre + glm::vec2(0.0f, r1 + 56.0f * s), 24.0f * s, Rgba::white(0.85f), TextAlign::Center);
    }

    // --- Controls, for the first moments ---
    if (m_hintTime < 20.0f && onFoot && !m_wheelOpen) {
        const float a = std::min(1.0f, (20.0f - m_hintTime) / 3.0f) * 0.8f;
        m_hud.shadowedText("RMB AIM    LMB FIRE    R RELOAD    TAB WEAPON WHEEL    1-7 / Q E SWITCH    T RANGE DUMMIES    Y AMMO",
                           {40.0f * s, float(size.y) - 40.0f * s}, 20.0f * s, Rgba::white(a));
    }
}

} // namespace sandbox::combat
