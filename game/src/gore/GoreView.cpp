#include "gore/GoreView.h"
#include "gore/GoreSettings.h"

#include "Simulation.h"

#include <redline/MeshBuilder.h>

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox::gore {

using namespace redline::physics;
using redline::Material;
using redline::MeshInstance;
using redline::Vertex;

namespace {

constexpr float kPi = 3.14159265f;
constexpr size_t kMaxDrops = 1400;
constexpr size_t kMaxSplats = 900;
constexpr size_t kMaxPools = 40;
const glm::vec3 kFresh{0.3f, 0.008f, 0.012f};
const glm::vec3 kDried{0.15f, 0.025f, 0.02f};
const glm::vec3 kMist{0.5f, 0.04f, 0.05f};
const glm::vec3 kBone{0.86f, 0.82f, 0.72f};
const glm::vec3 kFlesh{0.58f, 0.06f, 0.07f};

glm::mat3 basis(const glm::vec3& forward)
{
    // +Z along `forward`.
    const glm::vec3 f = glm::normalize(forward);
    const glm::vec3 helper = std::abs(f.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
    const glm::vec3 x = glm::normalize(glm::cross(helper, f));
    const glm::vec3 y = glm::cross(f, x);
    return glm::mat3(x, y, f);
}

float hash01(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return float(x & 0xFFFFFFu) / 16777215.0f;
}

BoneTransform blended(const Pedestrian& p, int b, float t)
{
    const BoneTransform& a = p.previousBones[size_t(b)];
    const BoneTransform& c = p.bones[size_t(b)];
    return {glm::mix(a.position, c.position, t), glm::slerp(a.rotation, c.rotation, t)};
}

Vertex vert(const glm::vec3& pos, const glm::vec3& n, const glm::vec3& color, Material m)
{
    Vertex v{};
    v.position = pos;
    v.normal = n;
    v.color = color;
    v.material = float(m);
    v.uv = glm::vec2(0.0f);
    v.layer = -1.0f;
    return v;
}

// The cut end of a limb: skin lip, red flesh, the bone in the middle. Radius 1, facing +Z.
std::unique_ptr<redline::Mesh> buildStump(bool body)
{
    redline::MeshBuilder mb;
    const int k = 18;
    auto ring = [&](float r, float z, const glm::vec3& col, Material m, uint32_t salt) {
        std::vector<uint32_t> ids;
        for (int i = 0; i < k; ++i) {
            const float a = 2.0f * kPi * float(i) / float(k);
            const float jag = 1.0f + (hash01(uint32_t(i) * 31u + salt) - 0.5f) * (r > 0.9f ? 0.22f : 0.1f);
            const glm::vec3 p{std::cos(a) * r * jag, std::sin(a) * r * jag, z};
            const glm::vec3 n = glm::normalize(glm::vec3(p.x * 0.4f, p.y * 0.4f, 1.0f));
            ids.push_back(mb.vertex(vert(p, n, col * (0.85f + 0.3f * hash01(uint32_t(i) + salt * 7u)), m)));
        }
        return ids;
    };
    const uint32_t salt = body ? 3u : 11u;
    const auto lip = ring(1.08f, -0.05f, glm::vec3(0.3f, 0.03f, 0.03f), Material::Blood, salt);
    const auto flesh = ring(0.92f, 0.12f, kFlesh, Material::Blood, salt + 1u);
    const auto inner = ring(0.42f, 0.2f, kFlesh * 1.15f, Material::Blood, salt + 2u);
    const auto boneOut = ring(0.3f, 0.24f, kBone, Material::Plain, salt + 3u);
    const auto boneTop = ring(0.26f, 0.34f, kBone * 0.95f, Material::Plain, salt + 4u);
    const uint32_t marrow = mb.vertex(vert({0.0f, 0.0f, 0.36f}, {0, 0, 1}, glm::vec3(0.45f, 0.08f, 0.07f), Material::Blood));
    auto band = [&](const std::vector<uint32_t>& a, const std::vector<uint32_t>& b) {
        for (int i = 0; i < k; ++i) {
            const int j = (i + 1) % k;
            mb.addTriangle(a[size_t(i)], a[size_t(j)], b[size_t(j)]);
            mb.addTriangle(a[size_t(i)], b[size_t(j)], b[size_t(i)]);
        }
    };
    band(lip, flesh);
    band(flesh, inner);
    band(inner, boneOut);
    band(boneOut, boneTop);
    for (int i = 0; i < k; ++i)
        mb.addTriangle(boneTop[size_t(i)], boneTop[size_t((i + 1) % k)], marrow);
    return std::make_unique<redline::Mesh>(mb.data());
}

// Broken bone through the skin: a jagged white shaft, length 1 along +Z, radius 1.
std::unique_ptr<redline::Mesh> buildShard()
{
    redline::MeshBuilder mb;
    const int k = 7;
    std::vector<uint32_t> base, mid, tip;
    for (int i = 0; i < k; ++i) {
        const float a = 2.0f * kPi * float(i) / float(k);
        const glm::vec3 d{std::cos(a), std::sin(a), 0.0f};
        base.push_back(mb.vertex(vert(d * 1.0f + glm::vec3(0, 0, -0.2f), d, kBone * 0.9f, Material::Plain)));
        mid.push_back(mb.vertex(vert(d * 0.9f + glm::vec3(0, 0, 0.6f), d, kBone, Material::Plain)));
        const float jag = 0.75f + 0.5f * hash01(uint32_t(i) * 13u);
        tip.push_back(mb.vertex(vert(d * 0.55f + glm::vec3(0, 0, jag), glm::normalize(d + glm::vec3(0, 0, 0.6f)),
                                     glm::mix(kBone, glm::vec3(0.55f, 0.1f, 0.08f), 0.25f), Material::Plain)));
    }
    for (int i = 0; i < k; ++i) {
        const int j = (i + 1) % k;
        mb.addTriangle(base[size_t(i)], base[size_t(j)], mid[size_t(j)]);
        mb.addTriangle(base[size_t(i)], mid[size_t(j)], mid[size_t(i)]);
        mb.addTriangle(mid[size_t(i)], mid[size_t(j)], tip[size_t(j)]);
        mb.addTriangle(mid[size_t(i)], tip[size_t(j)], tip[size_t(i)]);
    }
    // A torn, bloody ring of skin where it comes out.
    std::vector<uint32_t> in, outRing;
    for (int i = 0; i < 10; ++i) {
        const float a = 2.0f * kPi * float(i) / 10.0f;
        const glm::vec3 d{std::cos(a), std::sin(a), 0.0f};
        in.push_back(mb.vertex(vert(d * 1.05f + glm::vec3(0, 0, 0.0f), {0, 0, 1}, kFlesh, Material::Blood)));
        outRing.push_back(mb.vertex(vert(d * (2.2f + 0.6f * hash01(uint32_t(i) * 5u)) + glm::vec3(0, 0, -0.25f),
                                         {0, 0, 1}, glm::vec3(0.34f, 0.02f, 0.025f), Material::Blood)));
    }
    for (int i = 0; i < 10; ++i) {
        const int j = (i + 1) % 10;
        mb.addTriangle(outRing[size_t(i)], outRing[size_t(j)], in[size_t(j)]);
        mb.addTriangle(outRing[size_t(i)], in[size_t(j)], in[size_t(i)]);
    }
    return std::make_unique<redline::Mesh>(mb.data());
}

// What's left of a skull: fragments of bone and a mess of blood, about head-sized, centred on the origin.
std::unique_ptr<redline::Mesh> buildSkullBits()
{
    redline::MeshBuilder mb;
    for (int i = 0; i < 9; ++i) {
        const float a = float(i) * 2.399f;
        const float r = 0.04f + 0.05f * hash01(uint32_t(i) * 17u);
        const glm::vec3 c{std::cos(a) * r, 0.02f + 0.035f * hash01(uint32_t(i) * 3u + 1u), std::sin(a) * r};
        const bool bone = i % 3 != 2;
        mb.ellipsoid(c, glm::vec3(0.018f + 0.012f * hash01(uint32_t(i)), 0.006f, 0.014f + 0.01f * hash01(uint32_t(i) + 9u)),
                     bone ? kBone : glm::vec3(0.62f, 0.38f, 0.36f), bone ? Material::Plain : Material::Blood, 6, 4);
    }
    mb.ellipsoid({0.0f, 0.01f, 0.0f}, {0.09f, 0.03f, 0.1f}, glm::vec3(0.33f, 0.015f, 0.02f), Material::Blood, 10, 6);
    return std::make_unique<redline::Mesh>(mb.data());
}

// A sheet over a body: a long low mound, unit size (scaled per body), +Z along the body.
std::unique_ptr<redline::Mesh> buildSheet()
{
    redline::MeshBuilder mb;
    mb.ellipsoid({0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f}, glm::vec3(0.8f, 0.84f, 0.88f), Material::Plain, 18, 10);
    return std::make_unique<redline::Mesh>(mb.data());
}

} // namespace

GoreView::GoreView()
{
    m_stump = buildStump(true);
    m_limbEnd = buildStump(false);
    m_shard = buildShard();
    m_skullBits = buildSkullBits();
    m_sheet = buildSheet();
    m_dropData.vertices.resize(kMaxDrops * 4);
    for (Vertex& v : m_dropData.vertices) {
        v = vert(glm::vec3(0.0f), {0, 1, 0}, kFresh, Material::Plain);
    }
    for (uint32_t i = 0; i < kMaxDrops; ++i) {
        const uint32_t b = i * 4;
        m_dropData.indices.insert(m_dropData.indices.end(), {b, b + 1, b + 2, b, b + 2, b + 3});
    }
    m_dropData.bounds.include(glm::vec3(-1.0f));
    m_dropData.bounds.include(glm::vec3(1.0f));
    m_dropMesh = std::make_unique<redline::Mesh>(m_dropData, redline::MeshUsage::Dynamic);
}

GoreView::~GoreView() = default;

void GoreView::clear()
{
    m_drops.clear();
    m_splats.clear();
    m_pools.clear();
    m_dripTimer.clear();
    m_spurtPhase.clear();
    m_splatMesh.reset();
    m_splatsDirty = false;
}

float GoreView::bloodOnGround() const
{
    float ml = 0.0f;
    for (const auto& p : m_pools)
        ml += p->volume;
    return ml / 1000.0f;
}

glm::vec3 GoreView::randomDir()
{
    glm::vec3 d;
    do {
        d = glm::vec3(random(), random(), random()) * 2.0f - 1.0f;
    } while (glm::dot(d, d) > 1.0f || glm::dot(d, d) < 1e-4f);
    return glm::normalize(d);
}

float GoreView::floorUnder(Simulation& sim, const glm::vec3& p)
{
    const RayHit h = sim.physics().castRay(p + glm::vec3(0.0f, 0.25f, 0.0f), p - glm::vec3(0.0f, 6.0f, 0.0f), true);
    return h.hit ? h.point.y : p.y - 2.0f;
}

void GoreView::spray(Simulation& sim, const glm::vec3& at, const glm::vec3& dir, int count, float speed, float spread,
                     float sizeMin, float sizeMax, uint8_t kind, const glm::vec3& color)
{
    const float floor = floorUnder(sim, at);
    const glm::vec3 d = glm::length(dir) > 1e-4f ? glm::normalize(dir) : glm::vec3(0, 1, 0);
    if (kind == 1) {
        // A mist is a cloud of very fine droplets (opaque quads, so: many and tiny, not a few big ones).
        count *= 3;
        sizeMin *= 0.12f;
        sizeMax *= 0.12f;
    }
    for (int i = 0; i < count && m_drops.size() < kMaxDrops; ++i) {
        Drop q;
        q.position = at + randomDir() * 0.015f;
        const glm::vec3 v = glm::normalize(d + randomDir() * spread);
        q.velocity = v * speed * (0.45f + 0.75f * random());
        q.size = sizeMin + (sizeMax - sizeMin) * random();
        q.kind = kind;
        q.floor = floor;
        q.color = color * (0.8f + 0.35f * random());
        if (kind == 1) {
            q.maxLife = 0.18f + 0.3f * random();
            q.drag = 6.0f;
        } else {
            q.maxLife = 3.0f;
            q.drag = kind == 2 ? 0.2f : 0.5f;
        }
        m_drops.push_back(q);
    }
}

void GoreView::wallSplat(Simulation& sim, const glm::vec3& from, const glm::vec3& dir, float reach, float size, int satellites)
{
    const glm::vec3 d = glm::normalize(dir);
    const RayHit h = sim.physics().castRay(from + d * 0.25f, from + d * reach, false);
    if (!h.hit)
        return;
    // Bigger nearer: the spray spreads and thins with distance.
    const float dist = glm::length(h.point - from);
    const float s = size * (0.7f + 0.6f * std::min(1.0f, dist / reach)) ;
    const float grazing = 1.0f / std::max(0.35f, std::abs(glm::dot(d, h.normal)));
    addSplat(h.point, h.normal, d, s, std::min(1.8f, grazing), kFresh);
    const glm::mat3 b = basis(h.normal);
    for (int i = 0; i < satellites; ++i) {
        const float a = random() * 2.0f * kPi;
        const float r = s * (0.8f + 2.2f * random()) * (1.0f + dist * 0.4f);
        const glm::vec3 off = b * glm::vec3(std::cos(a) * r, std::sin(a) * r, 0.0f);
        addSplat(h.point + off, h.normal, d, s * (0.12f + 0.25f * random()), 1.0f + random() * grazing, kFresh);
    }
}

void GoreView::addSplat(const glm::vec3& p, const glm::vec3& n, const glm::vec3& along, float size, float stretch,
                        const glm::vec3& color)
{
    if (m_splats.size() >= kMaxSplats)
        m_splats.pop_front();
    Splat s;
    s.position = p;
    s.normal = glm::length(n) > 1e-4f ? glm::normalize(n) : glm::vec3(0, 1, 0);
    s.along = along;
    s.size = size;
    s.stretch = stretch;
    s.born = m_time;
    s.seed = uint32_t(random() * 1e9f);
    s.color = color;
    m_splats.push_back(s);
    m_splatsDirty = true;
}

void GoreView::onEvent(Simulation& sim, const damage::BloodEvent& e)
{
    using K = damage::BloodEvent::Kind;
    const float a = e.amount;
    switch (e.kind) {
    case K::Entry:
        spray(sim, e.point, e.direction, 4 + int(10.0f * a), 1.2f, 0.7f, 0.012f, 0.03f, 1, kMist);
        spray(sim, e.point, e.direction, 3 + int(8.0f * a), 2.2f, 0.55f, 0.0018f, 0.0045f, 0, kFresh);
        wallSplat(sim, e.point, e.direction, 1.2f, 0.035f * a, 2);
        break;
    case K::Exit:
        spray(sim, e.point, e.direction, 8 + int(18.0f * a), 3.2f, 0.45f, 0.015f, 0.04f, 1, kMist);
        spray(sim, e.point, e.direction, 14 + int(34.0f * a), 5.5f, 0.35f, 0.0018f, 0.0065f, 0, kFresh);
        wallSplat(sim, e.point, e.direction, 4.0f, 0.08f + 0.2f * a, 6 + int(8.0f * a));
        break;
    case K::Cut:
        spray(sim, e.point, e.direction, 8 + int(10.0f * a), 2.6f, 0.6f, 0.002f, 0.005f, 0, kFresh);
        break;
    case K::Blunt:
        spray(sim, e.point, e.direction, 5 + int(8.0f * a), 2.0f, 0.7f, 0.002f, 0.005f, 0, kFresh);
        spray(sim, e.point, e.direction, 3, 0.8f, 0.8f, 0.012f, 0.025f, 1, kMist);
        break;
    case K::Sever:
        spray(sim, e.point, e.direction, 70, 4.5f, 0.8f, 0.002f, 0.008f, 0, kFresh);
        spray(sim, e.point, e.direction, 7, 3.5f, 0.7f, 0.008f, 0.02f, 2, kFlesh * 0.8f);
        spray(sim, e.point, e.direction, 22, 2.2f, 0.9f, 0.02f, 0.05f, 1, kMist);
        for (int i = 0; i < 3; ++i)
            wallSplat(sim, e.point, e.direction + randomDir() * 0.6f, 3.0f, 0.07f, 8);
        break;
    case K::Crush:
        spray(sim, e.point, e.direction, 80, 4.0f, 0.9f, 0.002f, 0.008f, 0, kFresh);
        spray(sim, e.point, e.direction, 10, 3.0f, 0.9f, 0.006f, 0.016f, 2, glm::vec3(0.62f, 0.4f, 0.38f));
        spray(sim, e.point, e.direction, 6, 3.0f, 0.9f, 0.006f, 0.014f, 2, kBone);
        spray(sim, e.point, e.direction, 28, 2.0f, 1.0f, 0.02f, 0.05f, 1, kMist);
        for (int i = 0; i < 4; ++i)
            wallSplat(sim, e.point, e.direction + randomDir() * 0.8f, 3.0f, 0.08f, 9);
        break;
    case K::Blast:
        spray(sim, e.point, e.direction, 30 + int(40.0f * a), 6.0f, 1.0f, 0.002f, 0.007f, 0, kFresh);
        spray(sim, e.point, e.direction, 12, 3.0f, 1.0f, 0.02f, 0.05f, 1, kMist);
        break;
    }
}

namespace {
// A pool's drawn radius for `volume` ml: a 1.6 mm film, at most 1.7 m across.
float poolRadius(float volume)
{
    return std::min(1.7f, std::sqrt(volume * 1e-6f / 0.0016f / kPi) * (goreLevel() == GoreLevel::Reduced ? 0.75f : 1.0f));
}
} // namespace

void GoreView::feedPool(Simulation& sim, uint32_t key, const glm::vec3& at, float ml)
{
    if (ml <= 0.0f)
        return;
    Pool* pool = nullptr;
    for (auto& p : m_pools)
        if (p->key == key && glm::length(glm::vec2(p->centre.x - at.x, p->centre.z - at.z)) < 0.7f) {
            pool = p.get();
            break;
        }
    if (!pool) {
        if (m_pools.size() >= kMaxPools)
            m_pools.erase(m_pools.begin());
        auto np = std::make_unique<Pool>();
        np->key = key;
        np->centre = {at.x, floorUnder(sim, at), at.z};
        np->born = m_time;
        np->seed = uint32_t(random() * 1e9f);
        m_pools.push_back(std::move(np));
        pool = m_pools.back().get();
    }
    pool->volume += ml;
    pool->lastFed = m_time;
    // Same radius as buildPool, capped the same way: uncapped, a pool past the
    // cap looked bigger than its mesh on every feed and was rebuilt (a new mesh,
    // ~100 ray casts) every frame while its body bled (41-44 new meshes a frame
    // after a big fight in vvslov's playtest).
    if (poolRadius(pool->volume) > pool->drawn * 1.04f + 0.008f)
        buildPool(sim, *pool);
}

void GoreView::buildPool(Simulation& sim, Pool& pool)
{
    const float r = poolRadius(pool.volume);
    pool.drawn = r;
    const int k = 32;
    const float rings[] = {0.33f, 0.66f, 1.0f};
    const uint32_t s = pool.seed;
    const float p1 = hash01(s) * 6.28f, p2 = hash01(s + 1u) * 6.28f, p3 = hash01(s + 2u) * 6.28f;
    const float stretch = 1.0f + 0.35f * hash01(s + 3u);
    const float tilt = hash01(s + 4u) * 6.28f;
    auto heightAt = [&](const glm::vec3& p, glm::vec3& n) {
        const RayHit h = sim.physics().castRay(p + glm::vec3(0.0f, 0.35f, 0.0f), p - glm::vec3(0.0f, 0.4f, 0.0f), true);
        n = h.hit ? h.normal : glm::vec3(0, 1, 0);
        return h.hit ? h.point.y : pool.centre.y;
    };
    redline::MeshBuilder mb;
    glm::vec3 n;
    const float cy = heightAt(pool.centre, n);
    const uint32_t centre = mb.vertex(vert({0.0f, cy - pool.centre.y + 0.006f, 0.0f}, n, kFresh * 0.78f, Material::Blood));
    std::vector<uint32_t> prev(size_t(k), centre);
    for (float f : rings) {
        std::vector<uint32_t> cur;
        for (int i = 0; i < k; ++i) {
            const float a = 2.0f * kPi * float(i) / float(k);
            float lobe = 1.0f + 0.17f * std::sin(3.0f * a + p1) + 0.1f * std::sin(5.0f * a + p2) + 0.07f * std::sin(9.0f * a + p3);
            if (f >= 1.0f)
                lobe *= 0.94f + 0.12f * hash01(s + uint32_t(i) * 7u);
            glm::vec2 d{std::cos(a), std::sin(a)};
            d.x *= stretch;
            const float ct = std::cos(tilt), st = std::sin(tilt);
            d = {d.x * ct - d.y * st, d.x * st + d.y * ct};
            glm::vec3 p = pool.centre + glm::vec3(d.x, 0.0f, d.y) * (r * f * lobe);
            float y = heightAt(p, n);
            if (y < cy - 0.25f || y > cy + 0.12f)
                y = cy; // (a drop-off or a wall: it stops at the edge)
            const glm::vec3 col = glm::mix(kFresh * 0.78f, kFresh * 0.95f, f);
            cur.push_back(mb.vertex(vert({p.x - pool.centre.x, y - pool.centre.y + 0.006f + 0.002f * (1.0f - f), p.z - pool.centre.z},
                                         n, col, Material::Blood)));
        }
        for (int i = 0; i < k; ++i) {
            const int j = (i + 1) % k;
            if (prev[0] == centre) {
                mb.addTriangle(centre, cur[size_t(j)], cur[size_t(i)]);
            } else {
                mb.addTriangle(prev[size_t(i)], cur[size_t(j)], cur[size_t(i)]);
                mb.addTriangle(prev[size_t(i)], prev[size_t(j)], cur[size_t(j)]);
            }
        }
        prev = cur;
    }
    pool.mesh = std::make_unique<redline::Mesh>(mb.data());
}

void GoreView::rebuildSplats()
{
    m_splatsDirty = false;
    m_sinceSplatBuild = 0.0f;
    if (m_splats.empty()) {
        m_splatMesh.reset();
        return;
    }
    m_splatAnchor = m_splats.back().position;
    redline::MeshBuilder mb;
    for (const Splat& s : m_splats) {
        const glm::vec3 n = s.normal;
        const glm::mat3 b = basis(n);
        glm::vec3 ax = s.along - n * glm::dot(s.along, n);
        ax = glm::length(ax) > 1e-3f ? glm::normalize(ax) : b[0];
        const glm::vec3 ay = glm::cross(n, ax);
        const float age = m_time - s.born;
        const float dry = std::clamp(age / 240.0f, 0.0f, 1.0f);
        const glm::vec3 col = glm::mix(s.color, kDried * (s.color / kFresh), dry);
        const Material mat = Material::Blood;
        auto blob = [&](const glm::vec3& c, float rx, float ry, uint32_t seed, int k) {
            Vertex cv = vert(c - m_splatAnchor + n * 0.004f, n, col * 0.9f, mat);
            cv.uv.x = dry;
            const uint32_t centre = mb.vertex(cv);
            std::vector<uint32_t> rim;
            for (int i = 0; i < k; ++i) {
                const float a = 2.0f * kPi * float(i) / float(k);
                const float j = 0.7f + 0.6f * hash01(seed + uint32_t(i) * 101u);
                const glm::vec3 p = c + ax * (std::cos(a) * rx * j) + ay * (std::sin(a) * ry * j);
                Vertex rv = vert(p - m_splatAnchor + n * 0.004f, n, col, mat);
                rv.uv.x = dry;
                rim.push_back(mb.vertex(rv));
            }
            for (int i = 0; i < k; ++i)
                mb.addTriangle(centre, rim[size_t(i)], rim[size_t((i + 1) % k)]);
        };
        blob(s.position, s.size * s.stretch, s.size, s.seed, 11);
        // Satellite droplets thrown on ahead of it.
        const int sats = 1 + int(s.seed % 4u);
        for (int i = 0; i < sats; ++i) {
            const float t = 1.1f + 1.4f * hash01(s.seed + uint32_t(i) * 13u);
            const float side = (hash01(s.seed + uint32_t(i) * 29u) - 0.5f) * s.size * 1.6f;
            const glm::vec3 c = s.position + ax * (s.size * s.stretch * t) + ay * side;
            const float rr = s.size * (0.12f + 0.18f * hash01(s.seed + uint32_t(i) * 41u));
            blob(c, rr * (1.0f + 0.5f * (s.stretch - 1.0f)), rr, s.seed + uint32_t(i) * 977u, 6);
        }
    }
    m_splatMesh = std::make_unique<redline::Mesh>(mb.data());
}

void GoreView::update(Simulation& sim, float dt, const glm::vec3& viewPos)
{
    const std::vector<damage::BloodEvent> events = sim.takeBloodEvents();
    if (!bloodShown()) {
        if (!m_splats.empty() || !m_pools.empty() || !m_drops.empty())
            clear();
        return;
    }
    if (dt <= 0.0f)
        return;
    m_time += dt;
    for (const damage::BloodEvent& e : events)
        if (glm::length(e.point - viewPos) < 150.0f)
            onEvent(sim, e);

    // People: drips, spurts, pools.
    for (const auto& pp : sim.pedestrians().people()) {
        const Pedestrian& p = *pp;
        if (!p.wounds.hurt() || p.hidden || p.state == Pedestrian::State::Carried)
            continue;
        if (glm::length(p.bones[Pelvis].position - viewPos) > 120.0f)
            continue;
        const damage::BodyDamage& b = p.wounds;
        const float rate = b.bleedRate();
        if (rate <= 0.02f)
            continue;
        // The worst wound, and the bleeding point on the body.
        glm::vec3 at{0.0f}, worstAt{0.0f}, worstN{0, 1, 0};
        float weight = 0.0f, worst = 0.0f;
        const damage::Wound* artery = nullptr;
        for (const damage::Wound& w : b.wounds) {
            if (w.bleed <= 0.0f || b.detached(w.bone))
                continue;
            const BoneTransform& t = p.bones[size_t(w.bone)];
            const glm::vec3 wp = t.position + t.rotation * w.local;
            at += wp * w.bleed;
            weight += w.bleed;
            if (w.bleed > worst) {
                worst = w.bleed;
                worstAt = wp;
                worstN = t.rotation * w.localNormal;
            }
            const bool isArtery = w.organ == damage::Organ::Femoral || w.organ == damage::Organ::Brachial ||
                                  w.organ == damage::Organ::Neck || w.kind == damage::WoundKind::Severed;
            if (isArtery && w.bleed > 18.0f && (!artery || w.bleed > artery->bleed))
                artery = &w;
        }
        if (weight <= 0.0f)
            continue;
        at /= weight;
        const bool lying = p.state == Pedestrian::State::Down || (p.state == Pedestrian::State::Ragdoll && p.stateTime > 0.8f);
        // An artery pumps in spurts while the heart beats.
        if (artery && !b.dead) {
            const BoneTransform& t = p.bones[size_t(artery->bone)];
            const glm::vec3 wp = t.position + t.rotation * artery->local;
            glm::vec3 wn = t.rotation * artery->localNormal;
            float& phase = m_spurtPhase[p.id];
            const float bpm = 95.0f + 60.0f * std::min(1.0f, b.bloodLost() / 1500.0f);
            phase += dt * bpm / 60.0f;
            const float beat = phase - std::floor(phase);
            if (beat < 0.3f) {
                const float strength = std::sqrt(artery->bleed / 60.0f) * (1.0f - beat / 0.3f) * std::clamp(b.blood / b.bloodVolume, 0.3f, 1.0f);
                spray(sim, wp, wn + glm::vec3(0.0f, 0.15f, 0.0f), 2, 1.2f + 1.8f * strength, 0.12f, 0.0025f, 0.005f, 0, kFresh);
            }
        }
        if (lying) {
            glm::vec3 drain = at;
            if (artery && !b.dead && glm::length(at - worstAt) < 2.0f)
                drain = glm::mix(at, worstAt, 0.5f);
            feedPool(sim, p.id, drain, rate * dt * 0.85f);
        } else {
            // Walking (or running) wounded: drips, and a trail.
            float& timer = m_dripTimer[p.id];
            timer -= dt * std::clamp(rate * 0.18f, 0.6f, 9.0f);
            while (timer <= 0.0f) {
                timer += 1.0f;
                const glm::vec3 from = worstAt + worstN * 0.02f + randomDir() * 0.02f;
                spray(sim, from, glm::vec3(p.velocity.x, -0.4f, p.velocity.y), 1, 0.6f + glm::length(p.velocity) * 0.5f, 0.3f,
                      0.0025f, 0.005f, 0, kFresh);
            }
        }
    }

    // Animals: drips while they run wounded, a pool where they fall.
    for (const auto& ap : sim.wildlife().animals()) {
        const wildlife::Animal& a = *ap;
        if (a.hits <= 0 || glm::length(a.position - viewPos) > 120.0f)
            continue;
        const glm::vec3 chest = a.bones[wildlife::Chest].position;
        const uint32_t key = 0x80000000u | a.id;
        if (a.state == wildlife::AnimalState::Dead) {
            if (a.deadTime < 70.0f)
                feedPool(sim, key, chest, 16.0f * std::exp(-a.deadTime / 30.0f) * dt);
        } else if (a.bleed > 0.0f) {
            float& timer = m_dripTimer[key];
            timer -= dt * std::clamp(a.bleed * 2.0f, 0.8f, 8.0f);
            while (timer <= 0.0f) {
                timer += 1.0f;
                spray(sim, chest - glm::vec3(0.0f, 0.1f, 0.0f), glm::vec3(0.0f, -1.0f, 0.0f), 1, 0.5f, 0.4f, 0.003f, 0.006f, 0, kFresh);
            }
        }
    }

    // Drops in flight: land as splats.
    for (size_t i = 0; i < m_drops.size();) {
        Drop& d = m_drops[i];
        d.life += dt;
        const float g = d.kind == 1 ? 1.2f : 9.81f;
        d.velocity.y -= g * dt;
        d.velocity *= std::exp(-d.drag * dt);
        d.position += d.velocity * dt;
        bool gone = d.life >= d.maxLife;
        if (d.kind != 1 && d.position.y <= d.floor && d.velocity.y < 0.0f) {
            const glm::vec3 h{d.velocity.x, 0.0f, d.velocity.z};
            const float hs = glm::length(h);
            const float size = d.size * (2.6f + std::min(6.0f, glm::length(d.velocity)) * 0.55f);
            addSplat({d.position.x, d.floor, d.position.z}, {0, 1, 0}, hs > 0.05f ? h / hs : glm::vec3(1, 0, 0),
                     d.kind == 2 ? size * 1.2f : size, 1.0f + std::min(2.2f, hs * 0.35f),
                     d.kind == 2 ? glm::mix(kFresh, d.color, 0.5f) : kFresh);
            gone = true;
        }
        if (gone) {
            d = m_drops.back();
            m_drops.pop_back();
            continue;
        }
        ++i;
    }

    // Splats: rebuilt a few times a second while new ones land; again now and then as they dry.
    m_sinceSplatBuild += dt;
    if ((m_splatsDirty && m_sinceSplatBuild > 0.2f) || m_sinceSplatBuild > 30.0f)
        rebuildSplats();
    if (m_dripTimer.size() > 400)
        m_dripTimer.clear();
    if (m_spurtPhase.size() > 400)
        m_spurtPhase.clear();
}

void GoreView::drawBodyParts(const Simulation& sim, float blend, const glm::vec3& viewPos, std::vector<MeshInstance>& out)
{
    const PedestrianSystem& peds = sim.pedestrians();
    for (const auto& pp : peds.people()) {
        const Pedestrian& p = *pp;
        if (!p.wounds.hurt() || p.hidden)
            continue;
        if (glm::length(p.bones[Pelvis].position - viewPos) > 50.0f)
            continue;
        const damage::BodyDamage& b = p.wounds;
        const HumanoidRig& rig = peds.rigOf(p);
        if (dismemberment()) {
            for (int bone = 1; bone < BoneCount; ++bone) {
                if (!b.isSevered(bone))
                    continue;
                const int parent = damage::parentBone(bone);
                const HumanoidBoneInfo& info = humanoidBone(bone);
                const float r = info.radius * rig.scale() * 1.45f;
                if (parent >= 0 && !b.detached(parent)) {
                    const BoneTransform pt = blended(p, parent, blend);
                    const glm::vec3 joint = pt.position + pt.rotation * rig.restOffset(bone);
                    const glm::vec3 n = pt.rotation * info.boneDirection;
                    out.push_back({m_stump.get(), basis(n) * glm::mat3(glm::scale(glm::mat4(1.0f), glm::vec3(r))), joint});
                }
                const BoneTransform ct = blended(p, bone, blend);
                const glm::vec3 n = -(ct.rotation * info.boneDirection);
                out.push_back({m_limbEnd.get(), basis(n) * glm::mat3(glm::scale(glm::mat4(1.0f), glm::vec3(r * 0.95f))),
                               ct.position});
            }
            for (const damage::Wound& w : b.wounds) {
                if (w.kind != damage::WoundKind::OpenFracture)
                    continue;
                const BoneTransform t = blended(p, w.bone, blend);
                const HumanoidBoneInfo& info = humanoidBone(w.bone);
                // The broken end pokes out through the skin, angled along the limb.
                glm::vec3 radial = w.local - info.boneDirection * glm::dot(w.local, info.boneDirection);
                radial = glm::length(radial) > 1e-4f ? glm::normalize(radial) : glm::vec3(0, 0, 1);
                const glm::vec3 skin = info.boneDirection * glm::dot(w.local, info.boneDirection) + radial * info.radius * rig.scale() * 0.9f;
                const glm::vec3 dir = t.rotation * glm::normalize(radial + info.boneDirection * 0.55f);
                const float r = 0.011f * rig.scale();
                const glm::mat3 m = basis(dir) * glm::mat3(glm::scale(glm::mat4(1.0f), glm::vec3(r, r, 0.045f * rig.scale())));
                out.push_back({m_shard.get(), m, t.position + t.rotation * skin});
            }
            if (b.headCrushed && !b.detached(Head)) {
                const BoneTransform t = blended(p, Head, blend);
                out.push_back({m_skullBits.get(), glm::mat3_cast(t.rotation), t.position + t.rotation * glm::vec3(0.0f, 0.1f, 0.03f)});
            }
        }
        if (b.covered && (p.state == Pedestrian::State::Down)) {
            const glm::vec3 head = p.bones[Head].position, feet = (p.bones[FootL].position + p.bones[FootR].position) * 0.5f;
            glm::vec3 axis = head - feet;
            axis.y = 0.0f;
            const float len = std::max(1.2f, glm::length(axis) + 0.35f);
            axis = glm::length(axis) > 1e-3f ? glm::normalize(axis) : glm::vec3(0, 0, 1);
            const glm::vec3 x = glm::normalize(glm::cross(glm::vec3(0, 1, 0), axis));
            const glm::mat3 m(x * 0.36f, glm::vec3(0.0f, 0.17f, 0.0f), axis * (len * 0.5f));
            const float ground = std::min({p.bones[Pelvis].position.y, p.bones[Chest].position.y, head.y}) - 0.12f;
            const glm::vec3 mid = (head + feet) * 0.5f;
            out.push_back({m_sheet.get(), m, glm::vec3(mid.x, ground + 0.06f, mid.z)});
        }
    }
}

void GoreView::draw(const Simulation& sim, float blend, const glm::vec3& viewPos, const glm::vec3& viewForward,
                    std::vector<MeshInstance>& out)
{
    if (!bloodShown())
        return;
    for (const auto& p : m_pools)
        if (p->mesh && glm::length(p->centre - viewPos) < 160.0f)
            out.push_back({p->mesh.get(), glm::mat3(1.0f), p->centre});
    if (m_splatMesh)
        out.push_back({m_splatMesh.get(), glm::mat3(1.0f), m_splatAnchor});
    drawBodyParts(sim, blend, viewPos, out);

    // Drops and mist, facing the camera (drops drawn as short streaks along their flight).
    if (!m_drops.empty()) {
        const glm::vec3 fwd = glm::normalize(viewForward);
        const glm::vec3 right = glm::normalize(glm::cross(fwd, glm::vec3(0, 1, 0)));
        const glm::vec3 up = glm::cross(right, fwd);
        redline::Bounds bounds;
        size_t q = 0;
        for (const Drop& d : m_drops) {
            if (q >= kMaxDrops)
                break;
            const glm::vec3 c = d.position - viewPos;
            glm::vec3 a, b;
            const float speed = glm::length(d.velocity);
            float size = d.size;
            if (d.kind == 1)
                size *= 1.0f - 0.6f * d.life / d.maxLife; // mist droplets dry up and vanish
            if (d.kind != 1 && speed > 0.6f) {
                const glm::vec3 axis = d.velocity / speed;
                glm::vec3 side = glm::cross(axis, glm::normalize(c + fwd * 0.001f));
                side = glm::length(side) > 1e-4f ? glm::normalize(side) : right;
                a = side * size;
                b = axis * std::max(size, speed * 0.012f);
            } else {
                a = right * size;
                b = up * size;
            }
            glm::vec3 col = d.color;
            if (d.kind == 1)
                col = glm::mix(col, glm::vec3(0.55f, 0.35f, 0.34f), d.life / d.maxLife * 0.5f);
            const glm::vec3 corners[4] = {c - a - b, c + a - b, c + a + b, c - a + b};
            for (int k = 0; k < 4; ++k) {
                Vertex& v = m_dropData.vertices[q * 4 + size_t(k)];
                v.position = corners[k];
                v.normal = -fwd;
                v.color = col;
                v.material = float(Material::Plain);
                bounds.include(corners[k]);
            }
            ++q;
        }
        for (size_t i = q; i < kMaxDrops; ++i)
            for (int k = 0; k < 4; ++k)
                m_dropData.vertices[i * 4 + size_t(k)].position = glm::vec3(0.0f);
        if (q > 0) {
            m_dropMesh->updateVertices(m_dropData.vertices, bounds);
            out.push_back({m_dropMesh.get(), glm::mat3(1.0f), viewPos});
        }
    }
}

} // namespace sandbox::gore
