#include "destruction/GlassView.h"

#include "Random.h"

#include <redline/MeshBuilder.h>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox::destruction {

using redline::Material;
using redline::MeshBuilder;

namespace {

const glm::vec3 kHole{0.03f, 0.028f, 0.027f};     // the dark room behind (smoke-stained, lights out)
const glm::vec3 kShardGlass{0.58f, 0.66f, 0.68f}; // edge-on window glass, faintly green
const glm::vec3 kPlywood{0.62f, 0.49f, 0.32f};
const glm::vec3 kPlywoodSeam{0.38f, 0.29f, 0.18f};

float unitOf(uint64_t h) { return float(h & 0xFFFF) / 65535.0f; }

uint32_t step(uint32_t& s)
{
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
}
float unit(uint32_t& s) { return float(step(s) & 0xFFFF) / 65535.0f; }

} // namespace

GlassView::GlassView()
{
    m_shardData.vertices.resize(kMaxShards * 6);
    for (redline::Vertex& v : m_shardData.vertices) {
        v = redline::Vertex{};
        v.layer = -1.0f;
        v.material = float(Material::Glass);
        v.color = kShardGlass;
    }
    for (uint32_t i = 0; i < kMaxShards * 6; ++i)
        m_shardData.indices.push_back(i);
    m_shardData.bounds.include(glm::vec3(-1.0f));
    m_shardData.bounds.include(glm::vec3(1.0f));
    m_shardMesh = std::make_unique<redline::Mesh>(m_shardData, redline::MeshUsage::Dynamic);
}

GlassView::~GlassView() = default;

void GlassView::clear()
{
    m_built.clear();
    m_shards.clear();
}

void GlassView::paneMesh(MeshBuilder& mb, const WindowPane& p, PaneState state, uint64_t seed, const glm::vec3& origin)
{
    const glm::vec3 n = p.normal;
    glm::vec3 c[4];
    for (int k = 0; k < 4; ++k)
        c[k] = p.corner[k] - origin;
    if (state == PaneState::Boarded) {
        // A sheet of plywood screwed over the opening, a little proud of it.
        const glm::vec3 o = n * 0.02f;
        mb.quad(c[0] + o, c[1] + o, c[2] + o, c[3] + o, kPlywood * (0.9f + 0.2f * unitOf(hashOf(seed, 1))), Material::Plain);
        // Where two sheets meet, if it's a tall opening.
        const glm::vec3 up = c[3] - c[0];
        if (glm::length(up) > 1.5f) {
            const glm::vec3 m0 = c[0] + up * 0.5f + n * 0.021f, m1 = c[1] + up * 0.5f + n * 0.021f;
            const glm::vec3 t = glm::normalize(up) * 0.012f;
            mb.quad(m0 - t, m1 - t, m1 + t, m0 + t, kPlywoodSeam, Material::Plain);
        }
        return;
    }
    // The hole: the dark room behind, just in front of where the glass was.
    const glm::vec3 o = n * 0.004f;
    mb.quad(c[0] + o, c[1] + o, c[2] + o, c[3] + o, kHole, Material::Plain);
    // What's left in the frame: jagged teeth along each edge, pointing in.
    const glm::vec3 g = n * 0.008f;
    const glm::vec3 centre = (c[0] + c[1] + c[2] + c[3]) * 0.25f;
    const float w = glm::length(c[1] - c[0]), h = glm::length(c[3] - c[0]);
    const float reach = std::min(w, h);
    for (int e = 0; e < 4; ++e) {
        const glm::vec3 a = c[e], b = c[(e + 1) % 4];
        const int teeth = 2 + int(hashOf(seed, 10 + e) % 3);
        float t0 = 0.0f;
        for (int k = 0; k < teeth; ++k) {
            const uint64_t hk = hashOf(seed, 20 + e * 8 + k);
            const float t1 = k + 1 == teeth ? 1.0f : std::min(1.0f, t0 + (0.6f + 0.8f * unitOf(hk)) / float(teeth));
            if (unitOf(hk >> 16) < 0.45f) { // a gap: that bit came out clean (most of a blown pane goes)
                t0 = t1;
                continue;
            }
            const glm::vec3 p0 = glm::mix(a, b, t0), p1 = glm::mix(a, b, t1);
            const glm::vec3 mid = (p0 + p1) * 0.5f;
            const glm::vec3 in = glm::normalize(centre - mid);
            const float depth = reach * (0.05f + 0.17f * unitOf(hk >> 32));
            const glm::vec3 tip = glm::mix(p0, p1, 0.2f + 0.6f * unitOf(hk >> 24)) + in * depth;
            // Seen face-on from outside a stub of glass is dark with the room behind it, only its edge catches light.
            mb.triangle(p0 + g, p1 + g, tip + g, kShardGlass * (0.35f + 0.15f * unitOf(hk >> 40)), Material::Glass);
            t0 = t1;
        }
    }
}

void GlassView::spawn(const WindowPane& p, float ground, uint32_t seed)
{
    const float w = glm::length(p.corner[1] - p.corner[0]), h = glm::length(p.corner[3] - p.corner[0]);
    // (12-31: one to five fingernail flakes per pane, even for a shop window three metres wide, so a blown shop
    // front dropped next to nothing. Plate glass breaks into a few long daggers and a spray of small pieces:
    // about eight pieces a square metre here, one in five a dagger.)
    const int n = std::clamp(int(w * h * 8.0f), 4, 40);
    for (int i = 0; i < n && m_shards.size() < kMaxShards; ++i) {
        Shard s;
        const float u = unit(seed), v = unit(seed);
        s.position = p.corner[0] + (p.corner[1] - p.corner[0]) * u + (p.corner[3] - p.corner[0]) * v + p.normal * 0.05f;
        // Blown out by the suction behind the shock (the negative phase), and down.
        s.velocity = p.normal * (0.8f + 3.0f * unit(seed)) +
                     glm::vec3(unit(seed) - 0.5f, unit(seed) * 0.8f, unit(seed) - 0.5f) * 1.6f;
        s.axis = glm::normalize(glm::vec3(unit(seed) - 0.5f, unit(seed) - 0.5f, unit(seed) - 0.5f) + glm::vec3(1e-3f));
        s.spin = 6.0f + 14.0f * unit(seed);
        s.angle = unit(seed) * 6.28f;
        if (unit(seed) < 0.2f) { // a dagger
            s.size = 0.04f + 0.05f * unit(seed);
            s.length = 2.2f + 2.0f * unit(seed);
        } else {
            s.size = 0.015f + 0.05f * unit(seed) * unit(seed);
            s.length = 1.0f + 0.6f * unit(seed);
        }
        s.floor = ground + 0.01f + 0.004f * unit(seed);
        s.life = 30.0f + 30.0f * unit(seed);
        s.shape = step(seed);
        m_shards.push_back(s);
    }
}

void GlassView::update(float dt)
{
    if (dt <= 0.0f)
        return;
    for (size_t i = 0; i < m_shards.size();) {
        Shard& s = m_shards[i];
        s.age += dt;
        if (s.age > s.life) {
            s = m_shards.back();
            m_shards.pop_back();
            continue;
        }
        if (!s.resting) {
            s.velocity.y -= 9.81f * dt;
            s.velocity *= 1.0f - 0.6f * dt; // a flat flake flutters: lots of drag
            s.position += s.velocity * dt;
            s.angle += s.spin * dt;
            if (s.position.y <= s.floor) {
                s.position.y = s.floor;
                if (std::abs(s.velocity.y) > 2.5f) {
                    // Skips once off the pavement (and that's the tinkle you hear).
                    s.velocity = glm::vec3(s.velocity.x * 0.4f, -s.velocity.y * 0.15f, s.velocity.z * 0.4f);
                    s.spin *= 0.5f;
                } else {
                    s.resting = true;
                    // Lies flat, turned any way about the vertical. (The shard is drawn in its own x-z plane: turned a
                    // quarter round x, as it was, every fallen piece stood on edge like a little grey wall.)
                    s.axis = glm::vec3(0.0f, 1.0f, 0.0f);
                    s.angle = s.angle * 2.399f;
                }
            }
        }
        ++i;
    }
}

void GlassView::draw(const GlassSystem& glass, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out)
{
    for (auto& kv : m_built)
        kv.second.used = false;
    for (const auto& kv : glass.lots()) {
        const LotGlass& g = *kv.second;
        auto it = m_built.find(kv.first);
        if (g.broken == 0 && it == m_built.end())
            continue;
        const float dist = glm::length(g.centre - viewPos);
        Built& b = m_built[kv.first];
        b.used = true;
        if (b.version != g.version) {
            // Panes that just broke: their glass comes down (if anyone's near enough to see it).
            if (dist < 220.0f && b.seen.size() == g.state.size())
                for (size_t i = 0; i < g.state.size(); ++i)
                    if ((g.state[i] == PaneState::Broken || g.state[i] == PaneState::Gone) && b.seen[i] == PaneState::Intact)
                        spawn(g.panes[i], g.ground, uint32_t(hashOf(g.seed, i, ++m_seed)) | 1u);
            if (b.seen.empty() && dist < 220.0f) // first look at a lot broken this very step
                for (size_t i = 0; i < g.state.size(); ++i)
                    if ((g.state[i] == PaneState::Broken || g.state[i] == PaneState::Gone) && g.brokenFor < 0.5f)
                        spawn(g.panes[i], g.ground, uint32_t(hashOf(g.seed, i, ++m_seed)) | 1u);
            b.seen = g.state;
            b.version = g.version;
            b.mesh.reset();
            if (g.broken > 0) {
                MeshBuilder mb;
                b.origin = g.centre;
                for (size_t i = 0; i < g.panes.size(); ++i)
                    if (g.state[i] == PaneState::Broken || g.state[i] == PaneState::Boarded) // (Gone: the bay's open, the facade draws it)
                        paneMesh(mb, g.panes[i], g.state[i], hashOf(g.seed, 0x91A5, i), b.origin);
                if (!mb.data().indices.empty())
                    b.mesh = std::make_unique<redline::Mesh>(mb.data());
            }
        }
        if (b.mesh && dist < kDrawDistance)
            out.push_back({b.mesh.get(), glm::mat3(1.0f), b.origin});
    }
    for (auto it = m_built.begin(); it != m_built.end();)
        it = it->second.used ? std::next(it) : m_built.erase(it);

    // Falling and fallen glass.
    if (m_shards.empty())
        return;
    redline::Bounds bounds;
    std::vector<redline::Vertex>& v = m_shardData.vertices;
    size_t q = 0;
    for (const Shard& s : m_shards) {
        if (glm::length(s.position - viewPos) > 160.0f)
            continue;
        const glm::mat3 r = glm::mat3_cast(glm::angleAxis(s.angle, s.axis));
        uint32_t h = s.shape | 1u;
        const glm::vec3 a = r * glm::vec3(-s.size, 0.0f, -s.size * (0.3f + unit(h)));
        const glm::vec3 b = r * glm::vec3(s.size * (0.4f + unit(h)), 0.0f, -s.size * 0.4f);
        const glm::vec3 c = r * glm::vec3(s.size * (unit(h) - 0.5f), 0.0f, s.size * (0.8f + unit(h)) * s.length);
        glm::vec3 nrm = r * glm::vec3(0.0f, 1.0f, 0.0f);
        // Lying on the ground both faces face up: drawn with the underside's normal, a fallen dagger mirrored the
        // dark pavement and read as a grey slab instead of glass catching the sky.
        const bool up = s.resting;
        if (up && nrm.y < 0.0f)
            nrm = -nrm;
        // Shards never lie truly flat (they rest on grit and on each other): tip each one's normal a little its own
        // way, so only some catch the sky and the rest show the pavement through them, instead of a carpet of
        // identical pale-blue cut-outs. Their tint varies the same way.
        glm::vec3 tint = kShardGlass;
        if (up) {
            uint32_t t = (s.shape * 2654435761u) | 1u;
            const float tip = 0.25f + 0.55f * unit(t), turn = unit(t) * 6.2832f;
            nrm = glm::normalize(glm::vec3(std::cos(turn) * tip, 1.0f, std::sin(turn) * tip));
            tint *= 0.3f + 0.35f * unit(t);
        }
        const glm::vec3 p = s.position - viewPos;
        const glm::vec3 tri[6] = {p + a, p + b, p + c, p + a, p + c, p + b}; // both faces
        for (int k = 0; k < 6; ++k) {
            redline::Vertex& x = v[q * 6 + size_t(k)];
            x.position = tri[k];
            x.normal = (k < 3 || up) ? nrm : -nrm;
            x.color = tint;
            bounds.include(tri[k]);
        }
        ++q;
    }
    for (size_t i = q * 6; i < v.size(); ++i)
        v[i].position = glm::vec3(0.0f);
    if (q == 0)
        return;
    m_shardMesh->updateVertices(v, bounds);
    out.push_back({m_shardMesh.get(), glm::mat3(1.0f), viewPos});
}

} // namespace sandbox::destruction
