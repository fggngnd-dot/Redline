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
    constexpr int nx = 13, nz = 25;
    std::vector<uint32_t> idx(size_t(nx * nz));
    auto height = [&](float u, float v) {
        // u -0.5..0.5 across, v 0..1 along. Not a tube: a heap of thrown,
        // broken snow, its crest wandering, chunks and clods standing out of it.
        const float crest = 0.12f * (valueNoise(v * 3.0f, 1.5f, seed + 21u) - 0.5f);
        const float a = std::abs(u - crest) * 2.0f / (1.0f + std::abs(crest));
        const float across = std::max(0.0f, 1.0f - std::pow(std::min(a, 1.0f), 1.4f));
        const float ends = std::min(1.0f, std::min(v, 1.0f - v) * 5.0f + 0.25f);
        const float lumps = 0.66f + 0.38f * valueNoise(v * 7.0f, u * 3.0f, seed) + 0.2f * valueNoise(v * 19.0f, u * 8.0f, seed + 5u);
        const float clods = 0.16f * std::pow(valueNoise(v * 31.0f, u * 13.0f, seed + 31u), 3.0f) * 3.0f;
        return std::pow(across, 0.6f) * ends * lumps + clods * across;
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
            // White up top; the foot grey with road grime and salt-brown splash
            // (the road side dirtier than the kerb side), the odd dark clod.
            const float foot = std::clamp(1.0f - h * 2.6f, 0.0f, 1.0f);
            const float grime = foot * (0.55f + 0.45f * valueNoise(v * 12.0f, u * 4.0f, seed + 9u)) * (u < 0.0f ? 1.0f : 0.7f);
            glm::vec3 c = glm::mix(glm::vec3(0.86f, 0.87f, 0.9f), glm::vec3(0.42f, 0.39f, 0.35f), grime);
            if (hashF(i, j, seed + 13u) < 0.06f)
                c *= 0.72f;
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

    // ---- The ban signs (S4b): white plates on their own posts ----
    const glm::vec3 white{0.95f, 0.95f, 0.93f}, red{0.78f, 0.06f, 0.05f}, black{0.05f, 0.05f, 0.05f}, post{0.35f, 0.36f, 0.38f};
    {
        // WINTER OVERNIGHT PARKING BAN / NO PARKING 3 AM - 7 AM / DEC 1 - APR 1 / TOW ZONE
        MeshBuilder mb;
        mb.box({-0.03f, 0.0f, -0.03f}, {0.03f, 2.6f, 0.03f}, post, Material::Metal);
        mb.box({-0.23f, 1.85f, 0.03f}, {0.23f, 2.55f, 0.036f}, white, Material::Plain);
        mb.box({-0.23f, 2.38f, 0.036f}, {0.23f, 2.55f, 0.039f}, red, Material::Plain); // the red head band
        for (float y : {2.42f, 2.48f}) // its white lettering
            mb.box({-0.19f, y, 0.039f}, {0.19f, y + 0.03f, 0.041f}, white, Material::Plain);
        mb.box({-0.2f, 2.25f, 0.036f}, {0.2f, 2.31f, 0.039f}, red, Material::Plain);   // NO PARKING
        mb.box({-0.17f, 2.14f, 0.036f}, {0.17f, 2.19f, 0.039f}, black, Material::Plain); // 3 AM - 7 AM
        mb.box({-0.15f, 2.05f, 0.036f}, {0.15f, 2.09f, 0.039f}, black, Material::Plain); // DEC 1 - APR 1
        mb.box({-0.2f, 1.89f, 0.036f}, {0.2f, 1.98f, 0.039f}, red, Material::Plain);   // TOW ZONE strip
        mb.box({-0.21f, 1.85f, 0.03f}, {0.21f, 1.86f, 0.04f}, red, Material::Plain);
        m_banSign = std::make_unique<Mesh>(mb.data());
    }
    {
        // SNOW ROUTE / NO PARKING IF 2 IN. OF SNOW: a red-bordered plate, a snowflake.
        MeshBuilder mb;
        mb.box({-0.03f, 0.0f, -0.03f}, {0.03f, 2.5f, 0.03f}, post, Material::Metal);
        mb.box({-0.24f, 1.9f, 0.03f}, {0.24f, 2.45f, 0.036f}, red, Material::Plain);
        mb.box({-0.21f, 1.93f, 0.036f}, {0.21f, 2.42f, 0.038f}, white, Material::Plain);
        mb.box({-0.18f, 2.33f, 0.038f}, {0.18f, 2.39f, 0.04f}, red, Material::Plain);   // SNOW ROUTE
        const glm::vec3 flake{0.1f, 0.35f, 0.75f};
        for (int k = 0; k < 3; ++k) { // the snowflake: three crossed bars
            const size_t first = mb.vertexCount();
            mb.box({-0.06f, -0.008f, 0.0f}, {0.06f, 0.008f, 0.003f}, flake, Material::Plain);
            mb.transformFrom(first, glm::mat3_cast(glm::angleAxis(float(k) * kPi / 3.0f, glm::vec3(0, 0, 1))), {0.0f, 2.21f, 0.038f});
        }
        for (float y : {2.06f, 1.99f})
            mb.box({-0.17f, y, 0.038f}, {0.17f, y + 0.035f, 0.04f}, black, Material::Plain); // NO PARKING IF 2 IN. OF SNOW
        m_routeSign = std::make_unique<Mesh>(mb.data());
    }
    // ---- Dibs (S4b): what holds a dug-out spot ----
    {
        // 1: a kitchen chair, wooden, its paint chipped.
        MeshBuilder mb;
        const glm::vec3 wood{0.42f, 0.27f, 0.15f};
        for (float x : {-0.19f, 0.19f})
            for (float z : {-0.19f, 0.19f})
                mb.box({x - 0.02f, 0.0f, z - 0.02f}, {x + 0.02f, 0.45f, z + 0.02f}, wood, Material::Plain);
        mb.box({-0.22f, 0.45f, -0.22f}, {0.22f, 0.49f, 0.22f}, wood * 1.1f, Material::Plain);
        for (float x : {-0.19f, 0.19f})
            mb.box({x - 0.02f, 0.49f, -0.21f}, {x + 0.02f, 0.95f, -0.17f}, wood, Material::Plain);
        for (float y : {0.62f, 0.78f, 0.9f})
            mb.box({-0.19f, y, -0.21f}, {0.19f, y + 0.05f, -0.18f}, wood, Material::Plain);
        m_dibs[0] = std::make_unique<Mesh>(mb.data());
    }
    {
        // 2: a folding lawn chair, aluminium tubes and green-and-white webbing.
        MeshBuilder mb;
        const glm::vec3 alu{0.7f, 0.71f, 0.73f}, green{0.1f, 0.45f, 0.2f};
        for (float x : {-0.25f, 0.25f}) {
            mb.box({x - 0.012f, 0.0f, -0.25f}, {x + 0.012f, 0.02f, 0.25f}, alu, Material::Metal);
            mb.box({x - 0.012f, 0.0f, 0.22f}, {x + 0.012f, 0.4f, 0.25f}, alu, Material::Metal);
            mb.box({x - 0.012f, 0.38f, -0.25f}, {x + 0.012f, 0.4f, 0.25f}, alu, Material::Metal);
            mb.box({x - 0.012f, 0.4f, -0.27f}, {x + 0.012f, 0.85f, -0.24f}, alu, Material::Metal);
        }
        for (int i = 0; i < 5; ++i) {
            const float z = -0.2f + float(i) * 0.1f;
            mb.box({-0.25f, 0.385f, z}, {0.25f, 0.395f, z + 0.06f}, i % 2 ? white : green, Material::Plain);
        }
        for (int i = 0; i < 4; ++i) {
            const float y = 0.45f + float(i) * 0.1f;
            mb.box({-0.25f, y, -0.26f}, {0.25f, y + 0.06f, -0.255f}, i % 2 ? white : green, Material::Plain);
        }
        m_dibs[1] = std::make_unique<Mesh>(mb.data());
    }
    // 3: a traffic cone (CityView's own, m_cone).
    {
        // 4: a laundry basket, blue plastic.
        MeshBuilder mb;
        const glm::vec3 blue{0.12f, 0.3f, 0.7f};
        mb.box({-0.3f, 0.0f, -0.22f}, {0.3f, 0.02f, 0.22f}, blue, Material::Plain);
        mb.box({-0.3f, 0.0f, -0.22f}, {0.3f, 0.3f, -0.2f}, blue, Material::Plain, false);
        mb.box({-0.3f, 0.0f, 0.2f}, {0.3f, 0.3f, 0.22f}, blue, Material::Plain, false);
        mb.box({-0.3f, 0.0f, -0.22f}, {-0.28f, 0.3f, 0.22f}, blue, Material::Plain, false);
        mb.box({0.28f, 0.0f, -0.22f}, {0.3f, 0.3f, 0.22f}, blue, Material::Plain, false);
        m_dibs[3] = std::make_unique<Mesh>(mb.data());
    }
    {
        // 5: a sawhorse, scuffed yellow.
        MeshBuilder mb;
        const glm::vec3 yellow{0.85f, 0.65f, 0.08f};
        mb.box({-0.5f, 0.7f, -0.05f}, {0.5f, 0.78f, 0.05f}, yellow, Material::Plain);
        for (float x : {-0.42f, 0.42f})
            for (float z : {-1.0f, 1.0f}) {
                const size_t first = mb.vertexCount();
                mb.box({-0.025f, 0.0f, -0.025f}, {0.025f, 0.75f, 0.025f}, yellow * 0.9f, Material::Plain);
                mb.transformFrom(first, glm::mat3_cast(glm::angleAxis(z * 0.3f, glm::vec3(1, 0, 0))), {x, 0.0f, z * 0.2f});
            }
        m_dibs[4] = std::make_unique<Mesh>(mb.data());
    }
    {
        // 6: an orange hardware-store bucket with a push broom stood in it.
        MeshBuilder mb;
        mb.cylinder({0.0f, 0.0f, 0.0f}, 0.15f, 0.36f, {0.95f, 0.42f, 0.05f}, Material::Plain, 14);
        mb.box({-0.012f, 0.1f, -0.012f}, {0.012f, 1.35f, 0.012f}, {0.55f, 0.4f, 0.25f}, Material::Plain);
        mb.box({-0.25f, 1.35f, -0.04f}, {0.25f, 1.42f, 0.04f}, {0.15f, 0.15f, 0.15f}, Material::Plain);
        m_dibs[5] = std::make_unique<Mesh>(mb.data());
    }
    {
        // 7: two milk crates, one on the other.
        MeshBuilder mb;
        const glm::vec3 crate{0.7f, 0.08f, 0.06f};
        for (int k = 0; k < 2; ++k) {
            const float y = float(k) * 0.28f;
            mb.box({-0.17f, y, -0.17f}, {0.17f, y + 0.02f, 0.17f}, crate, Material::Plain);
            for (int sx = -1; sx <= 1; sx += 2) {
                mb.box({float(sx) * 0.17f - 0.01f, y, -0.17f}, {float(sx) * 0.17f + 0.01f, y + 0.27f, 0.17f}, crate, Material::Plain, false);
                mb.box({-0.17f, y, float(sx) * 0.17f - 0.01f}, {0.17f, y + 0.27f, float(sx) * 0.17f + 0.01f}, crate, Material::Plain, false);
            }
        }
        m_dibs[6] = std::make_unique<Mesh>(mb.data());
    }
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
        if (!d.reworked) // (its model has its own: CityView::crewGear)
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

    // ---- Ban signs, on their streets all winter (today's city: snow routes came in the 1960s) ----
    if (w.settings().year == 0) {
        const bool winter = overnightBanSeason(sim.weather().dayOfYear());
        const float signRange = 140.0f;
        for (int bz = w.blockZ(eye.y - signRange); bz <= w.blockZ(eye.y + signRange); ++bz)
            for (int bx = w.blockX(eye.x - signRange); bx <= w.blockX(eye.x + signRange); ++bx) {
                if (w.blockKind(bx, bz) != BlockKind::Urban)
                    continue;
                for (int side = 0; side < 4; ++side) {
                    const Face f{bx, bz, side};
                    const FaceGeometry g = faceGeometry(w, f);
                    if (!g.street || glm::length((g.from + g.to) * 0.5f - eye) > signRange + g.length() * 0.5f)
                        continue;
                    const bool ban = overnightBanStreet(w, f), route = snowRoute(w, f);
                    if (!route)
                        continue;
                    const float yaw = std::atan2(g.out.x, g.out.y);
                    // Snow route signs stay up all year; the overnight ban's go up in the winter.
                    for (float a = 15.0f; a < g.length() - 10.0f; a += 55.0f) {
                        const glm::vec2 p = g.kerb(a, 0.4f);
                        if (glm::length(p - eye) > signRange)
                            continue;
                        const float y = w.groundHeight(p) < -50.0f ? 0.0f : w.settings().kerbHeight;
                        out.push_back({m_routeSign.get(), yawOnly(yaw + kPi * 0.5f), glm::vec3(p.x, y, p.y)});
                        if (ban && winter) {
                            const glm::vec2 q = g.kerb(a + 24.0f, 0.4f);
                            out.push_back({m_banSign.get(), yawOnly(yaw + kPi * 0.5f), glm::vec3(q.x, y, q.y)});
                        }
                    }
                }
            }
    }

    // ---- Dibs on the side streets ----
    if (cs.dibsOut()) {
        const float dibsRange = 90.0f;
        for (int bz = w.blockZ(eye.y - dibsRange); bz <= w.blockZ(eye.y + dibsRange); ++bz)
            for (int bx = w.blockX(eye.x - dibsRange); bx <= w.blockX(eye.x + dibsRange); ++bx) {
                if (w.blockKind(bx, bz) != BlockKind::Urban)
                    continue;
                const uint64_t key = blockKey(bx, bz);
                auto it = m_slotCache.find(key);
                if (it == m_slotCache.end()) {
                    if (m_slotCache.size() > 400)
                        m_slotCache.clear();
                    std::vector<ParkedSlot> slots;
                    parkedCarsForBlock(w, bx, bz, slots);
                    it = m_slotCache.emplace(key, std::move(slots)).first;
                }
                for (const ParkedSlot& s : it->second) {
                    if (glm::length(glm::vec2(s.position.x, s.position.z) - eye) > dibsRange)
                        continue;
                    const int item = dibsItem(s.id, cs.day());
                    if (item == 0 || snowRoute(w, {s.faceBx, s.faceBz, s.faceSide}))
                        continue;
                    // The spot's own car still in it (parked before the chairs came out): no chair.
                    // Someone else's car in it: the chair's been dragged out of the road and left on
                    // its back on the sidewalk, never in the lane (they read as black slabs out there).
                    bool owner = false, knocked = false;
                    for (const auto& car : sim.cars().cars()) {
                        if (glm::length(glm::vec2(car->current.position.x - s.position.x, car->current.position.z - s.position.z)) >= 2.2f)
                            continue;
                        if (car->slot == s.id && !car->driven)
                            owner = true;
                        else
                            knocked = true;
                    }
                    if (owner)
                        continue;
                    const Mesh* mesh = item == 3 ? m_cone.get() : m_dibs[size_t(item - 1)].get();
                    const float jitter = (hashF(int(s.id & 0xffff), 1, 5u) - 0.5f) * 0.6f;
                    glm::mat3 r = yawOnly(s.yaw + jitter);
                    glm::vec3 at = s.position + glm::vec3(0.0f, 0.02f, 0.0f);
                    if (knocked) {
                        const FaceGeometry g = faceGeometry(w, {s.faceBx, s.faceBz, s.faceSide});
                        const float along = glm::dot(glm::vec2(s.position.x, s.position.z) - g.from, g.drive);
                        const glm::vec2 kerb = g.kerb(along + 2.0f * (jitter + 0.3f), 0.55f);
                        const float y = w.groundHeight(kerb) < -50.0f ? 0.0f : w.settings().kerbHeight;
                        r = yawOnly(std::atan2(g.drive.x, g.drive.y) + jitter) * glm::mat3_cast(glm::angleAxis(-0.5f * kPi, glm::vec3(1, 0, 0)));
                        at = glm::vec3(kerb.x, y + 0.21f, kerb.y);
                    }
                    out.push_back({mesh, r, at});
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
