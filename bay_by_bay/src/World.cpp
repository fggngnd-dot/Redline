// What the lot looks like, and the camera looking at it.
#include "Game.h"

#include <redline/Profiler.h>
#include <redline/Font.h>
#include <redline/Log.h>
#include <redline/MeshBuilder.h>

#include <Jolt/Physics/Collision/Shape/BoxShape.h>

#include <algorithm>
#include <cmath>

#include <glm/gtc/matrix_transform.hpp>

namespace bay {

using glm::vec2;
using glm::vec3;
using redline::Material;
using redline::MeshBuilder;

namespace {

constexpr int kSheet = 2048, kCols = 2, kRows = 8, kSheets = 2, kLogo = kCols * kRows * kSheets - 1; // sign boards, four times as wide as high
constexpr float kPi = 3.14159265f;

std::shared_ptr<redline::Mesh> mesh(const MeshBuilder& b)
{
    return std::shared_ptr<redline::Mesh>(new redline::Mesh(b.data()));
}

// A board facing `out`, its picture cell `i` of the sign sheet.
void board(MeshBuilder& b, int layer, int i, const vec3& middle, const vec3& out, vec2 size)
{
    vec2 uv0, uv1;
    SignSheet::cell(i, uv0, uv1);
    const vec3 right = glm::cross(vec3(0, 1, 0), out) * size.x * 0.5f, up(0, size.y * 0.5f, 0);
    const vec3 p[] = {middle - right - up, middle + right - up, middle + right + up, middle - right + up};
    const vec2 uv[] = {{uv0.x, uv1.y}, {uv1.x, uv1.y}, {uv1.x, uv0.y}, {uv0.x, uv0.y}};
    uint32_t v[4];
    for (int k = 0; k < 4; ++k) {
        redline::Vertex x{};
        x.position = p[k];
        x.normal = out;
        x.color = vec3(1.0f);
        x.material = float(Material::Sign);
        x.uv = uv[k];
        x.layer = float(layer + i / (kCols * kRows));
        v[k] = b.vertex(x);
    }
    b.addTriangle(v[0], v[1], v[2]);
    b.addTriangle(v[0], v[2], v[3]);
}

void tree(MeshBuilder& b, std::mt19937& rng, const vec3& at, float size)
{
    std::uniform_real_distribution<float> u(-1, 1);
    b.cylinder(at, 0.16f * size, 2.6f * size, {0.30f, 0.23f, 0.17f}, Material::Plain, 8);
    for (int k = 0; k < 13; ++k) {
        const float g = 0.21f + 0.05f * u(rng);
        b.ellipsoid(at + vec3(u(rng) * 1.2f, 3.5f + u(rng) * 1.0f, u(rng) * 1.2f) * size, vec3(0.95f, 0.8f, 0.95f) * size * (0.85f + 0.2f * u(rng)),
                    {g * 0.62f, g, g * 0.38f}, Material::Foliage, 10, 7);
    }
}

} // namespace

SignSheet SignSheet::add(redline::TextureLibrary& lib)
{
    SignSheet s;
    auto ground = [&](const char* name, float tile, vec3 flatColor) {
        redline::TextureLayerDesc d;
        d.name = name;
        const std::string dir = std::string("textures/") + name + "/" + name;
        d.albedo = redline::assetPath(dir + "_diff.jpg");
        d.normal = redline::assetPath(dir + "_nor_gl.jpg");
        d.arm = redline::assetPath(dir + "_arm.jpg");
        d.tileMetres = tile;
        d.flatColor = flatColor;
        return lib.add(d);
    };
    s.asphalt = ground("asphalt_02", 4.0f, {0.22f, 0.22f, 0.23f});
    s.concrete = ground("brushed_concrete", 2.5f, {0.6f, 0.6f, 0.58f});
    s.grass = ground("leafy_grass", 2.5f, {0.3f, 0.45f, 0.2f});

    redline::Font big, small;
    big.load(redline::assetPath("fonts/archivoblack/ArchivoBlack-Regular.ttf"));
    small.load(redline::assetPath("fonts/barlow/Barlow-SemiBold.ttf"));
    for (int sheet = 0; sheet < kSheets; ++sheet) {
        auto px = std::make_shared<std::vector<uint8_t>>(size_t(kSheet) * kSheet * 4, uint8_t(255));
        const int w = kSheet / kCols, h = kSheet / kRows;
        for (int i = 0; i < kCols * kRows; ++i) {
            const int g = sheet * kCols * kRows + i;
            const bool logo = g == kLogo;
            if (!logo && g >= int(groups().size()))
                continue;
            const vec3 c = logo ? vec3(0.10f, 0.11f, 0.13f) : groups()[size_t(g)].color;
            const int x0 = i % kCols * w, y0 = i / kCols * h;
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x) {
                    const int edge = std::min({x, y, w - 1 - x, h - 1 - y});
                    const bool rim = edge >= 10 && edge < 17;
                    uint8_t* p = &(*px)[(size_t(y0 + y) * kSheet + size_t(x0 + x)) * 4];
                    for (int k = 0; k < 3; ++k)
                        p[k] = uint8_t(255.0f * (rim ? 0.96f : c[k] * (1.0f - 0.12f * float(y) / float(h))));
                }
            const uint8_t white[3] = {250, 250, 246};
            auto line = [&](const redline::Font& f, const std::string& t, float size, float base) {
                const float wide = f.measure(t, size), fit = std::min(1.0f, float(w - 90) / std::max(wide, 1.0f));
                f.draw(*px, kSheet, kSheet, t, float(x0) + (float(w) - wide * fit) * 0.5f, float(y0) + base, size * fit, white);
            };
            line(big, logo ? "BAY BY BAY" : groups()[size_t(g)].name, 150, 146);
            line(small, logo ? "EVERY CAR HAS A PLACE" : groups()[size_t(g)].line, 62, 212);
        }
        redline::TextureLayerDesc d;
        d.name = "bay_signs_" + std::to_string(sheet);
        d.albedoPixels = px;
        d.pixelsWidth = d.pixelsHeight = kSheet;
        d.tileMetres = 1.0f;
        d.flatRoughness = 0.55f;
        d.normalStrength = 0.0f;
        const int layer = lib.add(d);
        if (!sheet)
            s.layer = layer;
    }
    return s;
}

void SignSheet::cell(int i, vec2& uv0, vec2& uv1)
{
    i %= kCols * kRows;
    const vec2 size(1.0f / kCols, 1.0f / kRows);
    uv0 = vec2(float(i % kCols), float(i / kCols)) * size + 0.001f;
    uv1 = uv0 + size - 0.002f;
}

void Game::buildWorld()
{
    auto block = [&](const vec3& middle, const vec3& half) { m_world->addStatic(new JPH::BoxShape(redline::physics::toJolt(half), 0.01f), middle); };
    const vec2 h = m_lot.half;
    block({0, -1, 0}, {h.x + 60, 1, h.y + 60});
    for (float s : {-1.0f, 1.0f}) {
        block({s * (h.x + 0.5f), 3, 0}, {0.5f, 4, h.y + 1});
        block({0, 3, s * (h.y + 0.5f)}, {h.x + 1, 4, 0.5f});
    }
    std::mt19937 rng(11);
    std::uniform_real_distribution<float> u(-1, 1);
    const vec3 line(0.86f, 0.86f, 0.82f), steel(0.34f, 0.36f, 0.38f), kerb(0.74f, 0.79f, 0.88f);

    // The ground, in squares so that far ones can be skipped.
    for (float x = -h.x; x < h.x; x += 50)
        for (float z = -h.y; z < h.y; z += 50) {
            MeshBuilder g;
            g.texture = m_sheet.asphalt;
            g.quadXZ(x, z, std::min(x + 50, h.x), std::min(z + 50, h.y), 0, vec3(0.78f), Material::Asphalt);
            m_static.push_back(mesh(g));
        }
    {
        MeshBuilder g;
        constexpr float far = 900;
        g.texture = m_sheet.grass;
        const vec3 green(0.40f, 0.52f, 0.36f);
        g.quadXZ(-far, -far, far, -h.y, -0.03f, green, Material::Plain);
        g.quadXZ(-far, h.y, far, far, -0.03f, green, Material::Plain);
        g.quadXZ(-far, -h.y, -h.x, h.y, -0.03f, green, Material::Plain);
        g.quadXZ(h.x, -h.y, far, h.y, -0.03f, green, Material::Plain);
        g.texture = m_sheet.asphalt; // the road past the gate
        g.quadXZ(-far, -h.y - 18, far, -h.y - 7, 0, vec3(0.7f), Material::Asphalt);
        g.texture = -1;
        for (float x = -400; x < 400; x += 9)
            g.quadXZ(x, -h.y - 12.6f, x + 4, -h.y - 12.4f, 0.02f, line, Material::Plain);
        m_static.push_back(mesh(g));
    }
    // The fence: a low wall, posts and rails.
    {
        MeshBuilder f;
        f.texture = m_sheet.concrete;
        const float t = 0.3f;
        f.box({-h.x - t, 0, -h.y - t}, {h.x + t, 0.9f, -h.y}, kerb, Material::Concrete);
        f.box({-h.x - t, 0, h.y}, {h.x + t, 0.9f, h.y + t}, kerb, Material::Concrete);
        f.box({-h.x - t, 0, -h.y}, {-h.x, 0.9f, h.y}, kerb, Material::Concrete);
        f.box({h.x, 0, -h.y}, {h.x + t, 0.9f, h.y}, kerb, Material::Concrete);
        f.texture = -1;
        for (float y : {1.35f, 1.8f, 2.25f}) {
            f.box({-h.x - 0.2f, y, -h.y - 0.2f}, {h.x + 0.2f, y + 0.07f, -h.y - 0.13f}, steel, Material::Plain, false);
            f.box({-h.x - 0.2f, y, h.y + 0.13f}, {h.x + 0.2f, y + 0.07f, h.y + 0.2f}, steel, Material::Plain, false);
            f.box({-h.x - 0.2f, y, -h.y}, {-h.x - 0.13f, y + 0.07f, h.y}, steel, Material::Plain, false);
            f.box({h.x + 0.13f, y, -h.y}, {h.x + 0.2f, y + 0.07f, h.y}, steel, Material::Plain, false);
        }
        auto post = [&](float x, float z) { f.box({x - 0.06f, 0.9f, z - 0.06f}, {x + 0.06f, 2.4f, z + 0.06f}, steel, Material::Plain); };
        for (float x = -h.x; x <= h.x; x += 4)
            post(x, -h.y - 0.16f), post(x, h.y + 0.16f);
        for (float z = -h.y; z <= h.y; z += 4)
            post(-h.x - 0.16f, z), post(h.x + 0.16f, z);
        // The name over the gate you came in by.
        for (float s : {-1.0f, 1.0f})
            f.box({s * 5.6f - 0.15f, 0, -h.y - 0.5f}, {s * 5.6f + 0.15f, 7.2f, -h.y - 0.2f}, steel, Material::Plain);
        board(f, m_sheet.layer, kLogo, {0, 5.6f, -h.y - 0.1f}, {0, 0, 1}, {12, 3});
        m_static.push_back(mesh(f));
    }
    // Trees and a skyline round it.
    {
        MeshBuilder t;
        for (float x = -h.x - 20; x < h.x + 20; x += 11)
            for (float s : {-1.0f, 1.0f})
                tree(t, rng, {x + u(rng) * 3, 0, s * (h.y + (s < 0 ? 26 : 9) + u(rng) * 2.5f)}, 1.5f + 0.35f * u(rng));
        for (float z = -h.y; z < h.y; z += 11)
            for (float s : {-1.0f, 1.0f})
                tree(t, rng, {s * (h.x + 9 + u(rng) * 2.5f), 0, z + u(rng) * 3}, 1.5f + 0.35f * u(rng));
        m_static.push_back(mesh(t));
        MeshBuilder c;
        for (int i = 0; i < 64; ++i) {
            const float a = float(i) / 64 * 2 * kPi, wide = 13 + 7 * std::abs(u(rng)), tall = 14 + 46 * u(rng) * u(rng) + (i % 7 == 0 ? 40.0f : 0.0f);
            const vec2 p = vec2(std::sin(a) * (h.x + 130), std::cos(a) * (h.y + 130)) * (1.0f + 0.25f * std::abs(u(rng)));
            const float g = 0.55f + 0.14f * u(rng);
            c.box({p.x - wide, 0, p.y - wide * 0.8f}, {p.x + wide, std::max(10.0f, tall), p.y + wide * 0.8f}, {g, g * 0.95f, g * 0.88f}, i % 4 ? Material::Facade : Material::Glass);
        }
        m_static.push_back(mesh(c));
    }
    // Each section: the lines, the kerbed strip with its bushes and lamps, the signs.
    for (const Section& s : m_lot.sections) {
        MeshBuilder b;
        for (int i : s.bays) {
            const Box& y = m_lot.bays[size_t(i)].box;
            const float foot = y.at.y - y.along().y * y.half.y, head = y.at.y + y.along().y * y.half.y;
            for (float e : {-1.0f, 1.0f})
                b.quadXZ(y.at.x + e * y.half.x - 0.06f, std::min(foot, head), y.at.x + e * y.half.x + 0.06f, std::max(foot, head), 0.018f, line, Material::Plain);
            if (s.narrow) // (a bike's front wheel goes right up to the kerb)
                continue;
            const float stop = head - y.along().y * 0.75f;
            b.texture = m_sheet.concrete;
            b.box({y.at.x - 0.85f, 0, stop - 0.08f}, {y.at.x + 0.85f, 0.09f, stop + 0.08f}, kerb, Material::Concrete);
            b.texture = -1;
        }
        const vec2 m = s.median.at, mh = s.median.half;
        b.texture = m_sheet.concrete;
        b.box({m.x - mh.x, 0, m.y - mh.y}, {m.x + mh.x, 0.16f, m.y + mh.y}, kerb, Material::Concrete);
        b.texture = m_sheet.grass;
        b.quadXZ(m.x - mh.x + 0.3f, m.y - mh.y + 0.42f, m.x + mh.x - 0.3f, m.y + mh.y - 0.42f, 0.175f, vec3(0.38f, 0.50f, 0.32f), Material::Plain);
        b.texture = -1;
        // (The hedge: any bumper stops at the line. Jump over, or walk round. Where the big ones stand, a tank doesn't climb it either.)
        const float hedge = std::string(groups()[size_t(s.group)].name) == "MILITARY" || std::string(groups()[size_t(s.group)].name) == "WIDE LOADS" ? 1.6f : 0.55f;
        block({m.x, hedge, m.y}, {mh.x, hedge, mh.y});
        for (float x = m.x - mh.x + 1.2f; x < m.x + mh.x - 1; x += 0.85f + 0.3f * u(rng)) {
            const float g = 0.19f + 0.04f * u(rng), r = 0.5f + 0.12f * u(rng);
            b.ellipsoid({x, 0.35f, m.y + 0.2f * u(rng)}, {r * 1.3f, r, r}, {g * 0.6f, g, g * 0.36f}, Material::Foliage, 10, 7);
        }
        const int lamps = std::max(1, int(mh.x * 2 / 26));
        for (int k = 0; k < lamps; ++k) {
            const float x = m.x - mh.x + (float(k) + 0.25f) * mh.x * 2 / float(lamps);
            b.cylinder({x, 0.16f, m.y}, 0.09f, 8.4f, steel, Material::Plain, 10);
            b.box({x - 0.07f, 8.45f, m.y - 2.2f}, {x + 0.07f, 8.55f, m.y + 2.2f}, steel, Material::Plain, false);
            for (float e : {-1.0f, 1.0f}) {
                b.box({x - 0.18f, 8.38f, m.y + e * 2.0f - 0.45f}, {x + 0.18f, 8.5f, m.y + e * 2.0f + 0.45f}, steel, Material::Plain, false);
                b.box({x - 0.14f, 8.35f, m.y + e * 2.0f - 0.4f}, {x + 0.14f, 8.38f, m.y + e * 2.0f + 0.4f}, {1, 0.95f, 0.82f}, Material::Lamp, false);
                m_lamps.push_back({x, 8.2f, m.y + e * 2.0f});
            }
            block({x, 4, m.y}, {0.1f, 4, 0.1f});
        }
        // High over the middle, readable from both aisles; and one on each end.
        const float w = std::min(9.0f, mh.x * 1.7f), y = 5.9f;
        for (float e : {-1.0f, 1.0f}) {
            b.box({m.x + e * w * 0.42f - 0.08f, 0.16f, m.y - 0.08f}, {m.x + e * w * 0.42f + 0.08f, y, m.y + 0.08f}, steel, Material::Plain);
            board(b, m_sheet.layer, s.group, {m.x, y, m.y + e * 0.12f}, {0, 0, e}, {w, w * 0.25f});
            const float x = m.x + e * (mh.x - 0.5f);
            b.box({x - 0.07f, 0.16f, m.y - 0.07f}, {x + 0.07f, 3.6f, m.y + 0.07f}, steel, Material::Plain);
            board(b, m_sheet.layer, s.group, {x + e * 0.1f, 3.3f, m.y}, {e, 0, 0}, {4.4f, 1.1f});
            board(b, m_sheet.layer, s.group, {x - e * 0.1f, 3.3f, m.y}, {-e, 0, 0}, {4.4f, 1.1f});
        }
        b.box({m.x - w * 0.5f, y - w * 0.125f, m.y - 0.1f}, {m.x + w * 0.5f, y + w * 0.125f, m.y + 0.1f}, steel, Material::Plain, false);
        m_static.push_back(mesh(b));
    }
    // One square metre of tinted ground and one light bar per state; stretched to each bay.
    const vec3 tint[5] = {vec3(0.3f), {1.0f, 0.80f, 0.15f}, {0.25f, 0.85f, 0.35f}, {1.0f, 0.22f, 0.16f}, {0.55f, 0.78f, 1.0f}};
    for (int i = 0; i < 5; ++i) {
        MeshBuilder p;
        p.texture = m_sheet.asphalt;
        p.quadXZ(-0.5f, -0.5f, 0.5f, 0.5f, 0, tint[i] * (i == 4 ? 1.0f : 1.35f), Material::Plain);
        m_padMesh[i] = mesh(p);
        MeshBuilder b;
        b.box({-0.5f, 0, -0.04f}, {0.5f, 0.07f, 0.04f}, tint[i] * (i ? 1.0f : 0.35f), i ? Material::Emissive : Material::Plain, false);
        m_barMesh[i] = mesh(b);
    }
}

// --- The camera ------------------------------------------------------------------

void Game::camera(const Controls& c, float dt)
{
    vec3 at, to;
    float fov = 70;
    m_looking = -1;
    if (m_mode == Mode::Walk) {
        m_yaw = std::remainder(m_yaw - c.look.x, 2 * kPi);
        m_pitch = std::clamp(m_pitch + c.look.y, -1.45f, 1.45f);
        const vec3 feet = m_feet->position(), dir{std::sin(m_yaw) * std::cos(m_pitch), std::sin(m_pitch), std::cos(m_yaw) * std::cos(m_pitch)};
        at = feet + vec3(0, 1.66f + 0.022f * std::sin(m_bob * 4.1f), 0);
        // (Steps up a kerb or onto a roof are climbed, not jumped.)
        if (std::abs(at.y - m_eye.y) < 0.6f && glm::distance(vec2(at.x, at.z), vec2(m_eye.x, m_eye.z)) < 1.5f)
            at.y = glm::mix(m_eye.y, at.y, std::min(1.0f, dt * 16));
        to = at + dir;
        const auto hit = m_world->castRay(at, at + dir * 4.5f);
        if (hit.hit)
            if (auto f = m_byBody.find(hit.body.GetIndexAndSequenceNumber()); f != m_byBody.end())
                m_looking = f->second;
        const vec3 v = m_feet->velocity();
        fov = 70 + (glm::length(vec2(v.x, v.z)) > 7 ? 7.0f : 0.0f);
    } else {
        const Car& car = m_cars[size_t(m_driving)];
        const Model& m = model(car);
        const float v = motion().ahead;
        m_orbitIdle = glm::length(c.look) > 0.0005f ? 0.0f : m_orbitIdle + dt;
        m_orbit = std::remainder(m_orbit - c.look.x, 2 * kPi);
        m_orbitPitch = std::clamp(m_orbitPitch - c.look.y, 0.06f, 1.3f);
        m_zoom = std::clamp(m_zoom * (1 - 0.1f * c.zoom), 0.6f, 2.4f);
        if (m_orbitIdle > 1.6f && std::abs(v) > 1.0f) // swings back behind the car by itself (not in front when backing up)
            m_orbit -= m_orbit * std::min(1.0f, dt * 1.8f);
        // The heading the camera follows lags the car a little.
        m_yaw += std::remainder(car.yaw - m_yaw, 2 * kPi) * std::min(1.0f, dt * 7);
        const vec3 middle = car.at + vec3(0, m.half.y * 0.72f, 0);
        if (m_above) {
            const float up = (11 + m.half.z * 2.6f) * m_zoom;
            at = middle + vec3(0, up, 0) - vec3(std::sin(m_yaw), 0, std::cos(m_yaw)) * 0.05f;
            to = middle;
            fov = 60;
        } else {
            const float a = m_yaw + m_orbit, far = (m.half.z * 1.75f + 2.9f) * m_zoom;
            const vec3 back{-std::sin(a) * std::cos(m_orbitPitch), std::sin(m_orbitPitch), -std::cos(a) * std::cos(m_orbitPitch)};
            to = middle + vec3(0, 0.25f, 0);
            at = to + back * far;
            at.y = std::max(at.y, 0.4f);
            fov = 62 + std::min(8.0f, std::abs(v) * 0.4f);
        }
    }
    if (m_lineup > 0) {
        to = {2000, 0, 2000};
        at = to + vec3(0, 0.45f, -1) * (m_lineup * 7.0f);
        fov = m_fov = 20;
    }
    m_fov += (fov - m_fov) * std::min(1.0f, dt * 6);
    m_eye = at;
    m_size = vec2(m_window.framebufferSize());
    m_camera.position = at;
    const vec3 head = m_above && m_mode != Mode::Walk ? vec3(std::sin(m_yaw), 0, std::cos(m_yaw)) : vec3(0, 1, 0);
    m_camera.view = glm::lookAt(at, to, head);
    m_camera.projection = glm::perspective(glm::radians(m_fov), m_size.x / std::max(1.0f, m_size.y), 0.08f, 2500.0f);
}

void Game::drawRidden(const Model& m, bool night)
{
    const auto& b = *m_bike;
    const glm::quat back = glm::inverse(b.current.rotation);
    sandbox::bikes::BikePackPose p;
    p.steer = b.wheels[0].steer;
    p.wheelsKnown = true;
    for (size_t w = 0; w < 2; ++w) {
        p.axle[w] = back * (b.wheels[w].centre - b.current.position);
        p.wheel[w] = back * b.wheels[w].rotation;
    }
    p.frontBrake = b.controls.brake;
    p.rearBrake = std::max(b.controls.brake * 0.5f, b.controls.rearBrake);
    p.clutch = 1.0f - b.clutch;
    p.throttle = b.throttle;
    p.gearLever = b.shifting > 0 ? 1.0f : 0.0f;
    (void)night; // (its lamps run with its engine, day and night)
    m_fleet.drawBike(m_instances, m, b.current.position, b.current.rotation, p, 1 | 4096 | (m_lightsOn & 2), m_eye);
}

// --- A picture of it all -----------------------------------------------------------

void Game::draw(float dt)
{
    const double drift = m_time;
    m_env = redline::Environment::preset(redline::Environment::TimeOfDay(m_clock));
    m_env.time = float(m_time);
    m_env.cloudCover = 0.32f;
    m_env.cloudDrift = vec2(float(drift) * 4.0f, float(drift) * 1.5f);
    const bool night = m_env.nightLights > 0.3f;
    if (night) { // (bright enough to find a dark car in)
        m_env.ambientIntensity *= 2.0f;
        m_env.exposure *= 1.35f;
        m_env.lampHaloStrength = 0.15f;
    }
    m_renderer.localLights.clear();
    if (night)
        for (const vec3& p : m_lamps) {
            redline::LocalLight l;
            l.position = p;
            l.radius = 32;
            l.color = vec3(1.0f, 0.82f, 0.58f) * 190.0f;
            l.cosOuter = 0.12f;
            l.cosInner = 0.75f;
            l.halo = 0.07f;
            m_renderer.localLights.push_back(l);
        }

    m_meshes.clear();
    for (const auto& m : m_static)
        m_meshes.push_back(m.get());
    m_instances.clear();
    const int mine = m_mode == Mode::Drive ? m_cars[size_t(m_driving)].section : -1;
    auto stretched = [&](const redline::Mesh* m, const vec3& at, float x, float z) {
        redline::MeshInstance i;
        i.mesh = m;
        i.rotation = glm::mat3(x, 0, 0, 0, 1, 0, 0, 0, z);
        i.position = at;
        m_instances.push_back(i);
    };
    for (size_t i = 0; i < m_lot.bays.size(); ++i) {
        const Bay& b = m_lot.bays[i];
        int look = b.car >= 0 ? 2 : b.section == mine ? 4 : 0;
        if (int(i) == m_fitBay && m_mode == Mode::Drive && m_fit != Fit::None)
            look = m_fit == Fit::Wrong ? 3 : 1;
        const vec2 head = b.box.at + b.box.along() * (b.box.half.y + 0.06f);
        stretched(m_barMesh[look].get(), {head.x, 0.16f, head.y}, b.box.half.x * 2 - 0.5f, 1);
        if (look)
            stretched(m_padMesh[look].get(), {b.box.at.x, 0.012f, b.box.at.y}, b.box.half.x * 2 - 0.12f, b.box.half.y * 2);
    }
    const size_t firstCar = m_instances.size();
    std::vector<std::pair<float, int>> near;
    for (int i = 0; i < int(m_cars.size()); ++i) {
        const Car& c = m_cars[size_t(i)];
        const Model& m = model(c);
        const bool driven = i == m_driving;
        const bool glow = m_glowLeft > 0 && c.section == m_glowSection && c.bay < 0 && !driven && glm::distance(c.at, m_eye) > 3;
        if (glow) // a bright green frame on the ground round it
            for (float e : {-1.0f, 1.0f}) {
                const glm::mat3 turn = glm::mat3_cast(glm::angleAxis(c.yaw, vec3(0, 1, 0)));
                const float x = m.half.x + 0.35f, z = m.half.z + 0.35f;
                redline::MeshInstance edge;
                edge.mesh = m_barMesh[2].get();
                edge.rotation = turn * glm::mat3(2 * x, 0, 0, 0, 3, 0, 0, 0, 3);
                edge.position = c.at + turn * vec3(0, 0, e * z);
                m_instances.push_back(edge);
                edge.rotation = turn * glm::mat3(0, 0, -2 * z, 0, 3, 0, 3, 0, 0);
                edge.position = c.at + turn * vec3(e * x, 0, 0);
                m_instances.push_back(edge);
            }
        if (driven && (m_vehicle || m_bike)) {
            const Motion s = motion();
            if (m_bike)
                drawRidden(m, night);
            else
                m_fleet.draw(m_instances, m, s.at, s.turn, m_lightsOn | (night ? 1 : 0), m_eye, &m_vehicle->wheels(), true);
            if (night)
                for (float e : {-0.7f, 0.7f}) {
                    if (m_bike && e < 0)
                        continue;
                    redline::LocalLight l;
                    l.position = s.at + s.turn * vec3(m_bike ? 0.0f : e * m.half.x, m_bike ? 0.9f : 0.7f, m.half.z + 0.1f);
                    l.direction = s.turn * glm::normalize(vec3(0, -0.10f, 1));
                    l.radius = 38;
                    l.color = vec3(1, 0.95f, 0.85f) * 40.0f;
                    l.cosOuter = 0.85f;
                    l.cosInner = 0.96f;
                    l.halo = 0.2f;
                    m_renderer.localLights.push_back(l);
                }
        } else
            m_fleet.draw(m_instances, m, c.at, glm::angleAxis(c.yaw, vec3(0, 1, 0)), 0, m_eye);
        near.push_back({glm::distance(c.at, m_eye), i});
    }
    const size_t shades = std::min<size_t>(24, near.size());
    std::partial_sort(near.begin(), near.begin() + ptrdiff_t(shades), near.end());
    m_renderer.groundOccluders.clear();
    for (size_t k = 0; k < shades; ++k) {
        const Car& c = m_cars[size_t(near[k].second)];
        const Model& m = model(c);
        m_renderer.groundOccluders.push_back({{c.at.x, 0, c.at.z}, c.yaw, {m.half.x, m.half.z}, c.at.y > 0.5f ? 0.2f : 0.8f});
    }
    if (m_hide & 1)
        m_instances.erase(m_instances.begin() + ptrdiff_t(firstCar), m_instances.end());
    if (m_hide & 2)
        m_instances.erase(m_instances.begin(), m_instances.begin() + ptrdiff_t(firstCar));
    if (m_hide & 4)
        m_meshes.clear();
    if (m_hide & 8)
        m_renderer.groundOccluders.clear();
    hud();
    redline::profile::Scope timed("renderer");
    m_renderer.render(m_meshes, m_instances, m_camera, m_env, m_window.framebufferSize());
    m_fleet.update(dt);
}

} // namespace bay
