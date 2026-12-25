#include "HeavyLoadView.h"

#include <redline/MeshBuilder.h>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox {

using redline::Material;
using redline::Mesh;
using redline::MeshBuilder;
using redline::MeshData;
using redline::Vertex;

namespace {

float hash1(float x) { return std::fmod(std::abs(std::sin(x * 12.9898f) * 43758.5453f), 1.0f); }

// A heap of crushed stone, unit foot radius and unit height (scaled to its size): a cone with a rounded crest,
// ragged where it meets the road, speckled grey and brown stone.
MeshData buildHeap()
{
    MeshBuilder mb;
    const int seg = 28, rings = 10;
    std::vector<uint32_t> idx;
    const glm::vec3 grey{0.33f, 0.32f, 0.3f}, brown{0.31f, 0.26f, 0.21f}, dark{0.2f, 0.19f, 0.18f};
    for (int j = 0; j <= rings; ++j) {
        const float rn = float(j) / float(rings);
        for (int i = 0; i < seg; ++i) {
            const float a = float(i) * 6.2831853f / float(seg);
            const float wob = 1.0f + (hash1(float(i) * 3.1f + float(j)) - 0.5f) * 0.12f * rn;
            const float r = rn * wob * (j == rings ? 1.0f + 0.08f * (hash1(float(i) * 7.7f) - 0.5f) : 1.0f);
            // Rounded at the crest (where the last stone stopped), straight down the flanks at its angle of repose.
            float h = 1.0f - rn;
            if (rn < 0.25f)
                h = 0.78f - rn * rn * 0.48f;
            h = std::clamp(h, 0.0f, 0.97f) + (j > 0 && j < rings ? (hash1(float(i * 31 + j)) - 0.5f) * 0.05f : 0.0f);
            if (j == rings)
                h = 0.0f;
            Vertex v{};
            v.position = {std::cos(a) * r, h, std::sin(a) * r};
            const glm::vec3 n = glm::normalize(glm::vec3(std::cos(a) * 0.754f, 1.0f, std::sin(a) * 0.754f));
            v.normal = j == 0 ? glm::vec3(0, 1, 0) : n;
            const float k = hash1(float(i * 17 + j * 5));
            v.color = k < 0.35f ? grey : k < 0.7f ? brown : glm::mix(grey, dark, 0.6f);
            v.material = float(Material::Plain);
            v.uv = glm::vec2(0.0f);
            idx.push_back(mb.vertex(v));
        }
    }
    for (int j = 0; j < rings; ++j)
        for (int i = 0; i < seg; ++i) {
            const uint32_t a = idx[size_t(j * seg + i)], b = idx[size_t(j * seg + (i + 1) % seg)];
            const uint32_t c = idx[size_t((j + 1) * seg + i)], d = idx[size_t((j + 1) * seg + (i + 1) % seg)];
            mb.addTriangle(a, b, c);
            mb.addTriangle(b, d, c);
        }
    // Loose stones rolled out round its foot.
    for (int k = 0; k < 26; ++k) {
        const float a = hash1(float(k) * 1.37f) * 6.2831853f, r = 0.95f + hash1(float(k) * 2.9f) * 0.25f;
        const float s = 0.015f + hash1(float(k) * 4.1f) * 0.02f;
        mb.ellipsoid({std::cos(a) * r, s * 0.5f, std::sin(a) * r}, {s * 1.3f, s, s}, k % 3 ? grey : brown, Material::Plain, 6, 4);
    }
    return mb.data();
}

// One stone in the stream (unit size, scaled): a lumpy pebble.
MeshData buildStone()
{
    MeshBuilder mb;
    mb.ellipsoid({0, 0, 0}, {1.0f, 0.75f, 0.85f}, {0.34f, 0.31f, 0.28f}, Material::Plain, 7, 5);
    return mb.data();
}

// A puff of stone dust (drawn see-through, soft-edged: draw flags 256 + 32).
MeshData buildDust()
{
    MeshBuilder mb;
    mb.ellipsoid({0, 0, 0}, {0.5f, 0.5f, 0.5f}, {0.66f, 0.62f, 0.55f}, Material::Plain, 12, 8);
    return mb.data();
}

// Wet concrete: glossy grey (blood's wet sheen, uv.x 0 = wet), a pool of unit radius and height with a rounded rim,
// and a blob for the stream running down the chute and off its lip.
MeshData buildPool()
{
    MeshBuilder mb;
    const int seg = 26;
    const glm::vec3 grey{0.34f, 0.34f, 0.33f};
    std::vector<uint32_t> idx;
    Vertex top{};
    top.position = {0.0f, 1.0f, 0.0f};
    top.normal = {0, 1, 0};
    top.color = grey;
    top.material = float(Material::Blood);
    const uint32_t centre = mb.vertex(top);
    for (int ring = 0; ring < 3; ++ring) {
        const float r = ring == 0 ? 0.8f : ring == 1 ? 0.95f : 1.0f, h = ring == 0 ? 1.0f : ring == 1 ? 0.6f : 0.0f;
        for (int i = 0; i < seg; ++i) {
            const float a = float(i) * 6.2831853f / float(seg);
            const float wob = 1.0f + (hash1(float(i) * 2.3f) - 0.5f) * 0.14f;
            Vertex v = top;
            v.position = {std::cos(a) * r * wob, h, std::sin(a) * r * wob};
            v.normal = ring == 0 ? glm::vec3(0, 1, 0) : glm::normalize(glm::vec3(std::cos(a), 0.6f, std::sin(a)));
            idx.push_back(mb.vertex(v));
        }
    }
    for (int i = 0; i < seg; ++i)
        mb.addTriangle(centre, idx[size_t((i + 1) % seg)], idx[size_t(i)]);
    for (int ring = 0; ring < 2; ++ring)
        for (int i = 0; i < seg; ++i) {
            const uint32_t a = idx[size_t(ring * seg + i)], b = idx[size_t(ring * seg + (i + 1) % seg)];
            const uint32_t c = idx[size_t((ring + 1) * seg + i)], d = idx[size_t((ring + 1) * seg + (i + 1) % seg)];
            mb.addTriangle(a, b, c);
            mb.addTriangle(b, d, c);
        }
    return mb.data();
}

MeshData buildSlurry()
{
    MeshBuilder mb;
    mb.ellipsoid({0, 0, 0}, {1.0f, 1.0f, 1.0f}, {0.34f, 0.34f, 0.33f}, Material::Blood, 10, 6);
    return mb.data();
}

glm::mat3 along(const glm::vec3& dir, float width, float thick, float halfLength)
{
    const glm::vec3 f = glm::length(dir) > 1e-4f ? glm::normalize(dir) : glm::vec3(0, -1, 0);
    const glm::vec3 refUp = std::abs(f.y) > 0.9f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0);
    const glm::vec3 side = glm::normalize(glm::cross(refUp, f));
    const glm::vec3 up = glm::cross(f, side);
    return glm::mat3(side * width, up * thick, f * halfLength);
}

} // namespace

HeavyLoadView::HeavyLoadView()
    : m_heap(std::make_unique<Mesh>(buildHeap())), m_stone(std::make_unique<Mesh>(buildStone())),
      m_dust(std::make_unique<Mesh>(buildDust())), m_pool(std::make_unique<Mesh>(buildPool())),
      m_slurry(std::make_unique<Mesh>(buildSlurry()))
{
}

HeavyLoadView::~HeavyLoadView() = default;

void HeavyLoadView::draw(const CarSystem& cars, const glm::vec3& view, float time, std::vector<redline::MeshInstance>& out) const
{
    constexpr float kDraw = 220.0f, kStream = 120.0f;
    for (const LoadHeap& h : cars.heaps()) {
        if (glm::length(h.at - view) > kDraw)
            continue;
        const float r = h.radius(), height = h.height();
        // (Fifteen minutes on, it's been shovelled back up: the last minute it shrinks away.)
        const float left = std::clamp((LoadHeap::kStays - h.age) / 60.0f, 0.0f, 1.0f);
        if (h.kind == 1)
            out.push_back({m_heap.get(), glm::mat3(glm::vec3(r, 0, 0), glm::vec3(0, height * left, 0), glm::vec3(0, 0, r)),
                           h.at + glm::vec3(0.0f, 0.005f, 0.0f)});
        else
            out.push_back({m_pool.get(), glm::mat3(glm::vec3(r * left, 0, 0), glm::vec3(0, height, 0), glm::vec3(0, 0, r * left)),
                           h.at + glm::vec3(0.0f, 0.004f, 0.0f), glm::vec4(0.0f)});
    }
    const glm::vec3 g(0.0f, -9.81f, 0.0f);
    for (const auto& cp : cars.cars()) {
        const Car& c = *cp;
        if (c.pourRate <= 0.0f || glm::length(c.pourAt - view) > kStream)
            continue;
        const CarDesign& d = carCatalogue()[size_t(c.model)];
        // Where it lands: the nearest heap's surface under the lip (or the road).
        float ground = c.current.position.y, heapTop = ground;
        for (const LoadHeap& h : cars.heaps())
            if (h.kind == d.pourKind) {
                const float dx = glm::length(glm::vec2(h.at.x - c.pourAt.x, h.at.z - c.pourAt.z)), r = h.radius();
                if (dx < r)
                    heapTop = std::max(heapTop, h.at.y + h.height() * (1.0f - dx / r));
            }
        const glm::vec3 v = c.pourVelocity;
        const float drop = std::max(0.05f, c.pourAt.y - heapTop);
        const float fall = (v.y + std::sqrt(v.y * v.y + 2.0f * 9.81f * drop)) / 9.81f; // seconds to land
        const glm::vec3 side = c.current.rotation * glm::vec3(1.0f, 0.0f, 0.0f);
        if (d.pourKind == 1) {
            // Stone: a loose curtain the width of the gate, thicker the faster it's running.
            const int n = int(std::clamp(c.pourRate * 110.0f, 12.0f, 70.0f));
            for (int i = 0; i < n; ++i) {
                const float u = std::fmod(time * (1.0f / std::max(fall, 0.2f)) + float(i) * 0.6180339f, 1.0f);
                const float t = u * fall;
                const float across = (hash1(float(i) * 1.7f) - 0.5f) * 1.9f;
                const float s = 0.05f + hash1(float(i) * 3.3f) * 0.11f;
                const glm::vec3 at = c.pourAt + side * across + v * t + 0.5f * g * t * t +
                                     glm::vec3(0.0f, 0.04f, 0.0f) * hash1(float(i) * 9.1f);
                const float spin = time * 6.0f + float(i);
                const glm::mat3 rot = glm::mat3_cast(glm::angleAxis(spin, glm::normalize(glm::vec3(hash1(float(i)), 0.5f, hash1(float(i) + 2.0f)))));
                out.push_back({m_stone.get(), rot * glm::mat3(s), at});
            }
            // The dust it throws up where it hits, drifting off and thinning.
            const glm::vec3 land = c.pourAt + v * fall + 0.5f * g * fall * fall;
            for (int i = 0; i < 9; ++i) {
                const float life = 3.0f, age = std::fmod(time + float(i) * life / 9.0f, life) / life;
                const glm::vec3 at = land + side * ((hash1(float(i) * 5.1f) - 0.5f) * 2.4f) +
                                     glm::vec3(0.4f * age, 0.3f + age * 1.8f, 0.3f * age);
                const float size = 0.5f + age * 2.0f;
                out.push_back({m_dust.get(), glm::mat3(size), at, glm::vec4(0.2f * (1.0f - age) * std::min(1.0f, c.pourRate * 3.0f), 0.0f, 0.0f, 288.0f)});
            }
        } else {
            // Concrete: a grey tongue down each length of chute, then a rope of it off the lip.
            const float flow = std::min(1.0f, c.pourRate * 40.0f);
            for (int s = 0; s < 2; ++s) {
                const glm::vec3 a = c.pourPath[size_t(s)], b = c.pourPath[size_t(s + 1)];
                const glm::vec3 run = b - a;
                const float len = glm::length(run);
                if (len < 0.05f)
                    continue;
                // (A ripple runs down it.)
                for (int k = 0; k < 3; ++k) {
                    const float f = (float(k) + 0.5f) / 3.0f + 0.05f * std::sin(time * 5.0f + float(k * 2 + s));
                    out.push_back({m_slurry.get(), along(run, 0.17f * flow, 0.05f, len / 6.0f + 0.06f),
                                   a + run * f + glm::vec3(0.0f, 0.03f, 0.0f), glm::vec4(0.0f)});
                }
            }
            // (Overlapping, each as long as the stretch of fall it covers, so it reads as one rope that thins as it
            // speeds up.)
            const int n = 22;
            for (int i = 0; i < n; ++i) {
                const float t = (float(i) + std::fmod(time * 3.0f, 1.0f)) / float(n) * fall;
                const glm::vec3 at = c.pourAt + v * t + 0.5f * g * t * t;
                const glm::vec3 vel = v + g * t;
                const float speed = glm::length(vel), stretch = speed * fall / float(n);
                const float thin = 1.0f / std::sqrt(1.0f + speed * 0.4f);
                out.push_back({m_slurry.get(), along(vel, 0.11f * flow * thin, 0.09f * flow * thin, std::max(0.08f, stretch * 0.75f)), at, glm::vec4(0.0f)});
            }
        }
    }
}

} // namespace sandbox
