// Drawing Snow Command (winter S4; city/SnowPlows.cpp): the plow-spreader's
// spinning salt disc and the grains it fans out behind, the snow rolling off
// the end of the blade, and the ridges of plowed snow along the kerbs.

#include "CityView.h"

#include "../Simulation.h"
#include "../Streets.h"
#include "../weather/WeatherSystem.h"

#include <redline/MeshBuilder.h>

#include <algorithm>
#include <cmath>
#include <glm/gtc/quaternion.hpp>

namespace sandbox::city {

using redline::Material;
using redline::Mesh;
using redline::MeshBuilder;
using redline::MeshInstance;
using redline::Vertex;

namespace {

constexpr float kPi = 3.14159265f;
glm::mat3 yawOnly(float yaw) { return glm::mat3_cast(glm::angleAxis(yaw, glm::vec3(0, 1, 0))); }

float hashF(int a, int b, uint32_t s)
{
    uint32_t h = uint32_t(a) * 374761393u + uint32_t(b) * 668265263u + s * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return float((h ^ (h >> 16)) & 0xffffffu) / 16777215.0f;
}

float valueNoise(float x, float y, uint32_t s)
{
    const int xi = int(std::floor(x)), yi = int(std::floor(y));
    const float fx = x - float(xi), fy = y - float(yi);
    const float ux = fx * fx * (3.0f - 2.0f * fx), uy = fy * fy * (3.0f - 2.0f * fy);
    const float a = hashF(xi, yi, s), b = hashF(xi + 1, yi, s), c = hashF(xi, yi + 1, s), d = hashF(xi + 1, yi + 1, s);
    return (a + (b - a) * ux) + ((c + (d - c) * ux) - (a + (b - a) * ux)) * uy;
}

constexpr float kBermLength = 4.4f; // m, one segment (they overlap a little, ends tapered)

// One segment of a plowed ridge, 1 m wide and 1 m high (scaled per kerb),
// kBermLength long, its length along +Z. Lumpy, chunks of crust on top, the
// sides grey with road grime and splashed brown; the ends taper so segments
// laid end to end read as one ridge.
redline::MeshData buildBerm(uint32_t seed)
{
    MeshBuilder mb;
    constexpr int nx = 9, nz = 15;
    std::vector<uint32_t> idx(size_t(nx * nz));
    auto height = [&](float u, float v) {
        // u -0.5..0.5 across, v 0..1 along.
        const float across = std::max(0.0f, 1.0f - std::pow(std::abs(u) * 2.0f, 1.6f));
        const float ends = std::min(1.0f, std::min(v, 1.0f - v) * 5.0f + 0.25f);
        const float lumps = 0.72f + 0.35f * valueNoise(v * 6.0f, u * 3.0f, seed) + 0.14f * valueNoise(v * 17.0f, u * 9.0f, seed + 5u);
        return std::pow(across, 0.75f) * ends * lumps;
    };
    for (int j = 0; j < nz; ++j)
        for (int i = 0; i < nx; ++i) {
            const float u = float(i) / float(nx - 1) - 0.5f;
            const float v = float(j) / float(nz - 1);
            const float h = height(u, v);
            const float e = 0.02f;
            const float dhu = (height(u + e, v) - height(u - e, v)) / (2.0f * e);
            const float dhv = (height(u, std::min(v + e, 1.0f)) - height(u, std::max(v - e, 0.0f))) / (2.0f * e * kBermLength);
            Vertex vx{};
            // Edges dip under the road a touch so the ridge sits in it, not on it.
            vx.position = glm::vec3(u, h - 0.04f, (v - 0.5f) * kBermLength);
            vx.normal = glm::normalize(glm::vec3(-dhu, 1.0f, -dhv));
            // Tops whiter; the flanks dirty: road grime, salt-brown splash, the odd dark chunk.
            const float grime = std::clamp(1.0f - h * 1.6f, 0.0f, 1.0f) * (0.6f + 0.4f * valueNoise(v * 12.0f, u * 4.0f, seed + 9u));
            glm::vec3 c = glm::mix(glm::vec3(0.80f, 0.81f, 0.83f), glm::vec3(0.40f, 0.37f, 0.34f), grime);
            if (hashF(i, j, seed + 13u) < 0.08f)
                c *= 0.75f;
            vx.color = c;
            vx.material = float(Material::Plain);
            vx.layer = -1.0f;
            idx[size_t(j * nx + i)] = mb.vertex(vx);
        }
    for (int j = 0; j + 1 < nz; ++j)
        for (int i = 0; i + 1 < nx; ++i) {
            const uint32_t a = idx[size_t(j * nx + i)], b = idx[size_t(j * nx + i + 1)];
            const uint32_t c = idx[size_t((j + 1) * nx + i)], d = idx[size_t((j + 1) * nx + i + 1)];
            mb.addTriangle(a, c, b);
            mb.addTriangle(b, c, d);
        }
    return mb.data();
}

} // namespace

void CityView::buildWinterMeshes()
{
    {
        // The spreader's spinner: a steel disc with four fins, under the chute.
        MeshBuilder mb;
        const glm::vec3 steel{0.32f, 0.33f, 0.35f}, dark{0.1f, 0.1f, 0.11f};
        mb.cylinder({0.0f, 0.0f, 0.0f}, 0.30f, 0.02f, steel, Material::Metal, 16);
        mb.cylinder({0.0f, 0.02f, 0.0f}, 0.06f, 0.05f, dark, Material::Metal, 10);
        for (int k = 0; k < 4; ++k) {
            const float a = float(k) * kPi * 0.5f;
            const glm::vec3 d(std::cos(a), 0.0f, std::sin(a));
            const glm::vec3 p0 = d * 0.06f, p1 = d * 0.29f;
            mb.quad(p0 + glm::vec3(0, 0.02f, 0), p1 + glm::vec3(0, 0.02f, 0), p1 + glm::vec3(0, 0.07f, 0), p0 + glm::vec3(0, 0.07f, 0), steel,
                    Material::Metal);
            mb.quad(p1 + glm::vec3(0, 0.02f, 0), p0 + glm::vec3(0, 0.02f, 0), p0 + glm::vec3(0, 0.07f, 0), p1 + glm::vec3(0, 0.07f, 0), steel,
                    Material::Metal);
        }
        m_spinner = std::make_unique<Mesh>(mb.data());
    }
    {
        MeshBuilder mb;
        mb.ellipsoid({0.0f, 0.0f, 0.0f}, {0.5f, 0.5f, 0.5f}, {0.93f, 0.94f, 0.97f}, Material::Plain, 12, 8);
        m_snowPuff = std::make_unique<Mesh>(mb.data());
    }
    {
        // A grain of rock salt (some are brown with beet brine: the instance colour can't change, so two meshes).
        MeshBuilder mb;
        mb.box({-0.5f, -0.5f, -0.5f}, {0.5f, 0.5f, 0.5f}, {0.86f, 0.85f, 0.83f}, Material::Plain, false);
        m_saltGrain = std::make_unique<Mesh>(mb.data());
        MeshBuilder mb2;
        mb2.box({-0.5f, -0.5f, -0.5f}, {0.5f, 0.5f, 0.5f}, {0.45f, 0.32f, 0.22f}, Material::Plain, false);
        m_saltBeet = std::make_unique<Mesh>(mb2.data());
    }
    for (int k = 0; k < 3; ++k)
        m_berm[k] = std::make_unique<Mesh>(buildBerm(101u + uint32_t(k) * 17u));
}

void CityView::drawWinter(const Simulation& sim, float blend, const glm::vec3& viewPos, float time, std::vector<MeshInstance>& out)
{
    const World& w = sim.world();
    const CityServices& cs = sim.city();
    const weather::WeatherSystem& wx = sim.weather();
    const glm::vec2 eye{viewPos.x, viewPos.z};

    // ---- The plows ----
    for (const auto& c : cs.crews()) {
        if (c->kind != CrewKind::SnowPlow || !c->agent)
            continue;
        const TrafficAgent* a = sim.traffic().findAgent(c->agent);
        if (!a || a->model < 0)
            continue;
        glm::vec3 pos;
        glm::quat rot;
        if (a->car) {
            pos = glm::mix(a->car->previous.position, a->car->current.position, blend);
            rot = glm::slerp(a->car->previous.rotation, a->car->current.rotation, blend);
        } else {
            pos = glm::mix(a->previousPosition, a->position, blend);
            rot = glm::angleAxis(a->yaw, glm::vec3(0, 1, 0));
        }
        if (glm::length(pos - viewPos) > 180.0f)
            continue;
        const CarDesign& d = carCatalogue()[size_t(a->model)];
        const glm::mat3 r = glm::mat3_cast(rot);
        const float half = d.length * 0.5f;
        // The spinner under the chute at the back (car frame: +Z forward, +X the truck's left).
        const glm::vec3 hub = pos + rot * glm::vec3(0.0f, 0.42f, -half - 0.32f);
        const float spinAngle = time * 14.0f * c->spread;
        out.push_back({m_spinner.get(), r * yawOnly(spinAngle), hub});
        // Salt fanning out behind: grains on arcs, ~70 degrees either side, landing 2-6 m back.
        if (c->spread > 0.05f) {
            for (int i = 0; i < 40; ++i) {
                const float life = 0.45f;
                const float age = std::fmod(time + float(i) * life / 40.0f, life) / life;
                const float ang = (hashF(i, 3, 7u) - 0.5f) * 2.4f;
                const float reach = (2.0f + 4.0f * hashF(i, 5, 7u)) * age;
                const glm::vec3 local(std::sin(ang) * reach, 0.1f + 0.35f * age - 0.55f * age * age, -half - 0.32f - std::cos(ang) * reach);
                const float s = 0.028f + 0.02f * hashF(i, 9, 7u);
                out.push_back({hashF(i, 11, 7u) < 0.3f ? m_saltBeet.get() : m_saltGrain.get(), r * yawOnly(float(i)) * glm::mat3(s),
                               pos + rot * local});
            }
        }
        // Snow rolling off the blade's trailing end (the truck's right, toward the kerb) and a
        // little powder over the top of it at speed.
        if (c->blade > 0.5f && a->speed > 1.0f) {
            const float k = std::min(1.0f, a->speed / 7.0f) * c->blade;
            for (int i = 0; i < 12; ++i) {
                const float life = 1.3f;
                const float age = std::fmod(time + float(i) * life / 12.0f, life) / life;
                const float jitter = hashF(i, int(std::floor((time + float(i) * life / 12.0f) / life)), 31u);
                const glm::vec3 local(-1.55f - age * (1.2f + 1.5f * jitter), 0.35f + age * 0.9f - age * age * 1.0f,
                                      half + 0.75f - age * (1.5f + a->speed * 0.25f));
                const float size = 0.35f + age * (0.9f + 0.6f * jitter);
                out.push_back({m_snowPuff.get(), glm::mat3(size), pos + rot * local,
                               glm::vec4(0.55f * (1.0f - age) * k, 0.0f, 0.0f, 288.0f)});
            }
            for (int i = 0; i < 5; ++i) {
                const float life = 0.9f;
                const float age = std::fmod(time + float(i) * life / 5.0f, life) / life;
                const glm::vec3 local(-0.6f + float(i) * 0.5f, 1.0f + age * 0.8f, half + 0.9f - age * 2.0f);
                out.push_back({m_snowPuff.get(), glm::mat3(0.5f + age * 1.4f), pos + rot * local,
                               glm::vec4(0.22f * (1.0f - age) * k * std::min(1.0f, a->speed / 10.0f), 0.0f, 0.0f, 288.0f)});
            }
        }
    }

    // ---- Ridges of plowed snow along the kerbs ----
    const float range = 110.0f;
    const weather::GroundWater& here = wx.groundAt(viewPos);
    const bool anyTileBerm = here.berm > 1.0f;
    if (!anyTileBerm && cs.facesWinter().empty())
        return;
    const int bx0 = w.blockX(eye.x - range), bx1 = w.blockX(eye.x + range);
    const int bz0 = w.blockZ(eye.y - range), bz1 = w.blockZ(eye.y + range);
    for (int bz = bz0; bz <= bz1; ++bz)
        for (int bx = bx0; bx <= bx1; ++bx) {
            if (w.blockKind(bx, bz) != BlockKind::Urban)
                continue;
            for (int side = 0; side < 4; ++side) {
                const Face f{bx, bz, side};
                const FaceGeometry g = faceGeometry(w, f);
                if (!g.street)
                    continue;
                const glm::vec2 mid = (g.from + g.to) * 0.5f;
                if (glm::length(mid - eye) > range + g.length() * 0.5f)
                    continue;
                const weather::GroundWater& tile = wx.groundAt({mid.x, 0.0f, mid.y});
                float bermMM = tile.berm;
                if (const FaceWinter* fw = cs.faceWinter(f))
                    bermMM += fw->berm;
                // Packed ~500 kg/m3, the face's share of the road's snow, heaped about as high as it is wide.
                const float h = std::min(bermMM / 500.0f * 7.0f, 1.2f) * 0.75f;
                if (h < 0.04f)
                    continue;
                const float width = std::clamp(0.45f + h * 0.9f, 0.45f, 1.25f);
                const float yaw = std::atan2(g.drive.x, g.drive.y);
                const float len = g.length();
                // Corners and crosswalks stay clear (the plows turn there, people shovel them).
                for (float along = 4.5f; along + 2.0f < len - 4.5f; along += kBermLength * 0.85f) {
                    const glm::vec2 c2 = g.kerb(along + kBermLength * 0.5f, -(width * 0.5f - 0.15f));
                    if (glm::length(c2 - eye) > range)
                        continue;
                    const int cell = int(std::floor(along));
                    const float rnd = hashF(cell, bx * 4 + side, uint32_t(bz));
                    // A gap now and then: a hydrant dug out, someone's shovelled a path to a car.
                    if (rnd < 0.07f)
                        continue;
                    const float hh = h * (0.8f + 0.4f * hashF(cell, side, 77u));
                    const glm::vec3 at(c2.x, streets::roadHeight(w, c2), c2.y);
                    const glm::mat3 m = yawOnly(yaw) * glm::mat3(glm::vec3(width, 0, 0), glm::vec3(0, hh, 0), glm::vec3(0, 0, 1.0f));
                    out.push_back({m_berm[int(rnd * 3.0f) % 3].get(), m, at});
                }
            }
        }
}

} // namespace sandbox::city
