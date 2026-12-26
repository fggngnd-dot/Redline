#include "weather/LakeIceView.h"

#include "weather/IceMesh.h"

#include <redline/MeshBuilder.h>

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>

namespace sandbox::weather {

namespace {

using redline::Material;
using redline::MeshBuilder;

// A dark hole augered through the ice, a ring of slush round it.
void hole(MeshBuilder& mb, glm::vec3 at)
{
    mb.cylinder(at + glm::vec3(0.0f, -0.005f, 0.0f), 0.11f, 0.012f, {0.02f, 0.03f, 0.035f}, Material::Plain, 14, false, true);
    for (int k = 0; k < 7; ++k) {
        const float a = float(k) * 0.9f;
        mb.ellipsoid(at + glm::vec3(std::cos(a) * 0.2f, 0.0f, std::sin(a) * 0.2f), {0.07f, 0.035f, 0.06f}, {0.82f, 0.84f, 0.86f},
                     Material::Plain, 6, 4);
    }
}

// A pop-up hub shelter on its plastic sled: a rounded fabric shell over a hole.
redline::MeshData flipOver(glm::vec3 fabric)
{
    MeshBuilder mb;
    mb.box({-0.78f, 0.0f, -1.05f}, {0.78f, 0.3f, 1.05f}, {0.05f, 0.05f, 0.06f}, Material::Plain, true); // the sled tub
    std::vector<redline::LoftRing> rings;
    for (const float z : {-1.0f, -0.93f, -0.5f, 0.5f, 0.93f, 1.0f}) {
        const float end = std::abs(z) > 0.95f ? 0.86f : std::abs(z) > 0.9f ? 0.97f : 1.0f;
        rings.push_back({{0.0f, 0.3f, z}, 0.8f * end, 1.45f * end, fabric});
    }
    mb.loft(rings, {1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, 16, Material::Plain);
    // Window flaps and the zipped door, a strap round the sled.
    const glm::vec3 dark = fabric * 0.35f;
    mb.box({0.6f, 1.05f, -0.35f}, {0.72f, 1.3f, 0.35f}, {0.03f, 0.03f, 0.035f}, Material::Plain);
    mb.box({-0.72f, 1.05f, -0.35f}, {-0.6f, 1.3f, 0.35f}, {0.03f, 0.03f, 0.035f}, Material::Plain);
    mb.box({-0.4f, 0.32f, 0.96f}, {0.4f, 1.5f, 1.02f}, dark, Material::Plain);
    mb.box({-0.8f, 0.12f, -0.3f}, {0.8f, 0.18f, -0.24f}, {0.1f, 0.1f, 0.1f}, Material::Plain);
    mb.box({-0.05f, 0.25f, 1.05f}, {0.05f, 0.29f, 1.6f}, {0.08f, 0.08f, 0.08f}, Material::Plain); // tow rope
    return mb.data();
}

// A plywood fishing shack on 2x6 skids: door, a window, a stove pipe.
redline::MeshData shack(glm::vec3 paint)
{
    MeshBuilder mb;
    const glm::vec3 wood(0.33f, 0.24f, 0.15f);
    mb.box({-0.95f, 0.0f, -1.4f}, {-0.8f, 0.16f, 1.4f}, wood, Material::Plain);
    mb.box({0.8f, 0.0f, -1.4f}, {0.95f, 0.16f, 1.4f}, wood, Material::Plain);
    mb.box({-1.0f, 0.16f, -1.25f}, {1.0f, 1.95f, 1.25f}, paint, Material::Plain, false);
    // Roof: a shallow pitch of tar paper, eaves over the walls.
    const glm::vec3 tar(0.08f, 0.08f, 0.085f);
    mb.quad({-1.12f, 1.92f, 1.36f}, {1.12f, 1.92f, 1.36f}, {1.12f, 2.12f, -1.36f}, {-1.12f, 2.12f, -1.36f}, tar, Material::Plain);
    mb.quad({-1.12f, 1.92f, 1.36f}, {-1.12f, 2.12f, -1.36f}, {-1.12f, 1.9f, -1.36f}, {-1.12f, 1.9f, 1.36f}, tar, Material::Plain);
    mb.quad({1.12f, 1.92f, 1.36f}, {1.12f, 1.9f, 1.36f}, {1.12f, 1.9f, -1.36f}, {1.12f, 2.12f, -1.36f}, tar, Material::Plain);
    mb.box({-1.0f, 1.95f, -1.25f}, {1.0f, 2.1f, 1.25f}, paint * 0.8f, Material::Plain, true); // gable fill
    // Trim, door, handle, a small window each side, a hasp.
    mb.box({-0.4f, 0.2f, 1.25f}, {0.4f, 1.8f, 1.29f}, paint * 0.7f, Material::Plain);
    mb.box({0.25f, 0.95f, 1.29f}, {0.32f, 1.0f, 1.33f}, {0.55f, 0.55f, 0.55f}, Material::Metal);
    for (const float sx : {-1.0f, 1.0f}) {
        const float x0 = sx > 0.0f ? 1.0f : -1.03f;
        mb.box({x0, 1.15f, -0.35f}, {x0 + 0.03f, 1.55f, 0.35f}, {0.03f, 0.04f, 0.05f}, Material::CarGlass);
        mb.box({x0 - 0.01f, 1.1f, -0.4f}, {x0 + 0.04f, 1.15f, 0.4f}, {0.85f, 0.83f, 0.78f}, Material::Plain);
    }
    for (const float z : {-1.27f, 1.25f})
        for (const float x : {-1.0f, 0.96f})
            mb.box({x, 0.16f, z}, {x + 0.04f, 1.95f, z + 0.04f}, {0.85f, 0.83f, 0.78f}, Material::Plain);
    // The stove pipe: up through the roof with a rain cap, soot round its top.
    mb.cylinder({0.55f, 1.95f, -0.8f}, 0.075f, 0.85f, {0.45f, 0.45f, 0.46f}, Material::Metal, 10);
    mb.cylinder({0.55f, 2.8f, -0.8f}, 0.14f, 0.03f, {0.3f, 0.3f, 0.31f}, Material::Metal, 10);
    mb.cylinder({0.55f, 2.74f, -0.8f}, 0.08f, 0.06f, {0.05f, 0.05f, 0.05f}, Material::Plain, 10, false);
    // A five-gallon bucket and an auger leaning by the door.
    mb.cylinder({-0.7f, 0.0f, 1.6f}, 0.15f, 0.38f, {0.9f, 0.9f, 0.88f}, Material::Plain, 12);
    mb.box({0.55f, 0.0f, 1.32f}, {0.6f, 1.3f, 1.37f}, {0.15f, 0.15f, 0.16f}, Material::Metal);
    mb.cylinder({0.575f, 0.0f, 1.345f}, 0.08f, 0.5f, {0.25f, 0.25f, 0.27f}, Material::Metal, 8);
    return mb.data();
}

// A tip-up: two crossed sticks over the hole, an upright with a spring flag.
redline::MeshData tipUp(bool flagUp)
{
    MeshBuilder mb;
    hole(mb, glm::vec3(0.0f));
    const glm::vec3 wood(0.55f, 0.42f, 0.25f);
    mb.box({-0.45f, 0.0f, -0.02f}, {0.45f, 0.035f, 0.02f}, wood, Material::Plain);
    mb.box({-0.02f, 0.035f, -0.45f}, {0.02f, 0.07f, 0.45f}, wood, Material::Plain);
    mb.box({-0.015f, 0.0f, -0.015f}, {0.015f, 0.42f, 0.015f}, wood, Material::Plain);
    const glm::vec3 orange(0.95f, 0.35f, 0.04f);
    if (flagUp) {
        mb.box({-0.004f, 0.07f, -0.004f}, {0.004f, 0.62f, 0.004f}, {0.4f, 0.4f, 0.42f}, Material::Metal);
        mb.box({0.004f, 0.48f, -0.003f}, {0.18f, 0.6f, 0.003f}, orange, Material::Plain);
    } else {
        mb.box({-0.004f, 0.07f, 0.0f}, {0.004f, 0.08f, 0.5f}, {0.4f, 0.4f, 0.42f}, Material::Metal);
        mb.box({0.004f, 0.075f, 0.36f}, {0.18f, 0.085f, 0.48f}, orange, Material::Plain);
    }
    return mb.data();
}

// Bucket seat, rods, a scoop and a sled by a hole.
redline::MeshData bucketSeat(glm::vec3 colour)
{
    MeshBuilder mb;
    hole(mb, glm::vec3(0.0f));
    mb.cylinder({0.55f, 0.0f, -0.2f}, 0.16f, 0.4f, colour, Material::Plain, 14);
    mb.cylinder({0.55f, 0.4f, -0.2f}, 0.17f, 0.04f, {0.15f, 0.15f, 0.16f}, Material::Plain, 14);
    mb.box({-0.02f, 0.05f, -0.6f}, {0.02f, 0.09f, 0.15f}, {0.1f, 0.1f, 0.11f}, Material::Plain); // a short jig rod across a rest
    mb.box({-0.05f, 0.0f, -0.62f}, {0.05f, 0.08f, -0.58f}, {0.2f, 0.2f, 0.22f}, Material::Plain);
    mb.box({0.9f, 0.0f, 0.3f}, {1.5f, 0.2f, 1.25f}, {0.05f, 0.05f, 0.06f}, Material::Plain, true); // a sled with a tackle box
    mb.box({1.0f, 0.2f, 0.45f}, {1.38f, 0.42f, 0.75f}, {0.12f, 0.35f, 0.2f}, Material::Plain);
    mb.box({-0.35f, 0.0f, 0.3f}, {-0.31f, 0.02f, 0.85f}, {0.2f, 0.2f, 0.2f}, Material::Metal); // the slush scoop
    mb.cylinder({-0.33f, 0.0f, 0.95f}, 0.07f, 0.03f, {0.2f, 0.2f, 0.2f}, Material::Metal, 10);
    return mb.data();
}

// DANGER - THIN ICE - KEEP OFF: a white board on a post, a red band across the top,
// the stick figure going through the ice beneath.
redline::MeshData sign()
{
    MeshBuilder mb;
    mb.box({-0.04f, 0.0f, -0.04f}, {0.04f, 2.2f, 0.04f}, {0.45f, 0.45f, 0.47f}, Material::Metal);
    mb.box({-0.32f, 1.5f, 0.04f}, {0.32f, 2.15f, 0.06f}, {0.92f, 0.92f, 0.9f}, Material::Plain, false);
    mb.box({-0.32f, 1.98f, 0.06f}, {0.32f, 2.15f, 0.065f}, {0.78f, 0.06f, 0.05f}, Material::Plain);
    const glm::vec3 ink(0.05f, 0.05f, 0.06f), blue(0.1f, 0.3f, 0.65f);
    mb.box({-0.25f, 1.6f, 0.06f}, {0.25f, 1.64f, 0.065f}, blue, Material::Plain);   // the water line
    mb.box({-0.03f, 1.62f, 0.06f}, {0.03f, 1.8f, 0.065f}, ink, Material::Plain);   // the figure, waist deep
    mb.box({-0.045f, 1.8f, 0.06f}, {0.045f, 1.88f, 0.065f}, ink, Material::Plain); // its head
    mb.box({-0.16f, 1.74f, 0.06f}, {0.16f, 1.77f, 0.065f}, ink, Material::Plain);  // arms flung out
    mb.box({-0.22f, 1.9f, 0.06f}, {0.22f, 1.94f, 0.065f}, ink, Material::Plain);   // a line of text
    return mb.data();
}

} // namespace

void LakeIceView::buildThings()
{
    using redline::Mesh;
    using redline::MeshUsage;
    const glm::vec3 fabric[3] = {{0.62f, 0.07f, 0.05f}, {0.08f, 0.2f, 0.5f}, {0.1f, 0.1f, 0.11f}};
    const glm::vec3 paint[3] = {{0.2f, 0.33f, 0.22f}, {0.55f, 0.47f, 0.33f}, {0.18f, 0.3f, 0.5f}};
    const glm::vec3 bucket[3] = {{0.92f, 0.92f, 0.9f}, {0.9f, 0.4f, 0.08f}, {0.7f, 0.12f, 0.1f}};
    for (int v = 0; v < 3; ++v) {
        m_things[int(IceThing::FlipOver)][v] = std::make_unique<Mesh>(flipOver(fabric[v]), MeshUsage::Static);
        m_things[int(IceThing::Shack)][v] = std::make_unique<Mesh>(shack(paint[v]), MeshUsage::Static);
        m_things[int(IceThing::Bucket)][v] = std::make_unique<Mesh>(bucketSeat(bucket[v]), MeshUsage::Static);
    }
    m_things[int(IceThing::TipUp)][0] = std::make_unique<Mesh>(tipUp(true), MeshUsage::Static);
    m_flagDown = std::make_unique<Mesh>(tipUp(false), MeshUsage::Static);
    m_things[int(IceThing::Sign)][0] = std::make_unique<Mesh>(sign(), MeshUsage::Static);
}

void LakeIceView::drawCamps(const std::vector<IceCamp>& camps, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out)
{
    if (camps.empty())
        return;
    if (!m_flagDown)
        buildThings();
    for (const IceCamp& c : camps) {
        if (glm::distance(glm::vec2(c.pos.x, c.pos.z), glm::vec2(viewPos.x, viewPos.z)) > 1200.0f)
            continue;
        const redline::Mesh* mesh = nullptr;
        if (c.kind == IceThing::TipUp)
            mesh = c.flag ? m_things[int(IceThing::TipUp)][0].get() : m_flagDown.get();
        else if (c.kind == IceThing::Sign)
            mesh = m_things[int(IceThing::Sign)][0].get();
        else
            mesh = m_things[int(c.kind)][c.seed % 3].get();
        if (!mesh)
            continue;
        const float s = std::sin(c.yaw), co = std::cos(c.yaw);
        const glm::mat3 rot(glm::vec3(co, 0.0f, -s), glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(s, 0.0f, co));
        out.push_back({mesh, rot, c.pos});
    }
}

float iceStepFor(float distance)
{
    if (distance < 40.0f)
        return 1.0f; // the holes broken through it want a fine edge
    if (distance < 140.0f)
        return 2.0f;
    if (distance < 480.0f)
        return 4.0f;
    if (distance < 1200.0f)
        return 8.0f;
    return 16.0f;
}

void LakeIceView::draw(const LakeIce& ice, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out)
{
    ++m_frame;
    m_retired.clear();
    const glm::vec2 eye(viewPos.x, viewPos.z);
    const int cx = int(std::floor(eye.x / kChunk)), cz = int(std::floor(eye.y / kChunk));
    const int reach = int(std::ceil(kRange / kChunk));
    // What to (re)build this frame: the nearest stale squares, a few at a time.
    struct Want { float dist; int x, z; float step; };
    std::vector<Want> stale;
    for (int dz = -reach; dz <= reach; ++dz)
        for (int dx = -reach; dx <= reach; ++dx) {
            const int x = cx + dx, z = cz + dz;
            const glm::vec2 lo(float(x) * kChunk, float(z) * kChunk);
            const glm::vec2 nearest = glm::clamp(eye, lo, lo + glm::vec2(kChunk));
            const float dist = glm::length(nearest - eye);
            if (dist > kRange)
                continue;
            const uint64_t key = (uint64_t(uint32_t(x + 0x8000)) << 32) | uint64_t(uint32_t(z + 0x8000));
            if (!ice.anyIn(lo, lo + glm::vec2(kChunk))) {
                m_chunks.erase(key);
                continue;
            }
            const float step = iceStepFor(dist);
            auto it = m_chunks.find(key);
            const uint32_t stamp = ice.stampIn(lo, lo + glm::vec2(kChunk));
            if (it == m_chunks.end() || it->second.step != step || it->second.version < stamp)
                stale.push_back({dist, x, z, step});
            if (it != m_chunks.end()) {
                it->second.frame = m_frame;
                if (it->second.mesh)
                    out.push_back({it->second.mesh.get(), glm::mat3(1.0f), it->second.origin});
            }
        }
    std::sort(stale.begin(), stale.end(), [](const Want& a, const Want& b) { return a.dist < b.dist; });
    // A budget of samples a frame (a 1 m square near the camera is ~16k of them,
    // a far 16 m one 81); the first frame (a screenshot, a new game) builds all in sight.
    long budget = m_frame <= 2 ? 100000000L : 14000L;
    bool first = true;
    for (const Want& w : stale) {
        const long cost = long(kChunk / w.step + 1.0f) * long(kChunk / w.step + 1.0f);
        if (!first && cost > budget)
            break;
        first = false;
        budget -= cost;
        const uint64_t key = (uint64_t(uint32_t(w.x + 0x8000)) << 32) | uint64_t(uint32_t(w.z + 0x8000));
        Chunk& c = m_chunks[key];
        const bool fresh = !c.mesh && c.version == 0;
        IceChunkMesh m;
        buildIceChunk(ice, glm::vec2(float(w.x), float(w.z)) * kChunk, kChunk, w.step, w.step <= 4.0f, false, m);
        c.step = w.step;
        c.version = ice.version(); // (newer than any stamp so far)
        c.frame = m_frame;
        if (m.signature == c.signature && c.mesh)
            continue; // looks the same as before
        c.signature = m.signature;
        // Drawn as an instance at the square's corner: the mesh itself sits round 0
        // (its bounds too), or the corner would be added twice.
        c.origin = m.data.origin;
        m.data.origin = glm::vec3(0.0f);
        if (m.data.bounds.valid()) {
            m.data.bounds.min -= c.origin;
            m.data.bounds.max -= c.origin;
        }
        if (c.mesh)
            m_retired.push_back(std::move(c.mesh));
        c.mesh = m.empty() ? nullptr : std::make_unique<redline::Mesh>(m.data, redline::MeshUsage::Static);
        if (fresh && c.mesh)
            out.push_back({c.mesh.get(), glm::mat3(1.0f), c.origin});
    }
    // Squares the camera has left behind.
    for (auto it = m_chunks.begin(); it != m_chunks.end();)
        it = (m_frame - it->second.frame > 120) ? m_chunks.erase(it) : std::next(it);
}

void LakeIceView::drawFloes(const LakeIce& ice, const glm::vec3& viewPos, float time, std::vector<redline::MeshInstance>& out)
{
    const glm::vec2 eye(viewPos.x, viewPos.z);
    ice.riverIceNear(eye, 420.0f, m_runNear);
    if (m_runNear.empty())
        return;
    if (!m_floes[0]) {
        for (int k = 0; k < 4; ++k) {
            redline::MeshData d;
            appendFloe(d, glm::vec2(0.0f), 0.0f, 1.0f, 0.25f, float(k) * 1.3f, 0.0f, 0.0f, 0.6f, uint32_t(0xF10A + k * 977));
            m_floes[k] = std::make_unique<redline::Mesh>(d, redline::MeshUsage::Static);
        }
    }
    const float still = ice.stillLevel();
    const float cell = LakeIce::kCell;
    for (const LakeIce::RiverIce& r : m_runNear) {
        if (r.speed <= 0.0f)
            continue; // jammed: the heap is in the squares
        // As many floes as the ice there makes (a sheet ~25 cm thick broken into
        // pans 2-8 m across), each riding the current down the cell and on.
        const int n = std::min(int(r.floes / 0.25f * 9.0f) + 1, 14);
        const glm::vec2 side(-r.down.y, r.down.x);
        const uint32_t cellSeed = uint32_t(int(std::floor(r.centre.x)) * 73856093) ^ uint32_t(int(std::floor(r.centre.y)) * 19349663);
        for (int k = 0; k < n; ++k) {
            const uint32_t h = cellSeed * 2654435761u + uint32_t(k) * 40503u;
            const float u0 = float(h & 0xffffu) / 65535.0f, u1 = float((h >> 16) & 0xffffu) / 65535.0f;
            const uint32_t h2 = h * 0x9E3779B1u + 0x7F4A7C15u;
            const float u2 = float(h2 & 0xffffu) / 65535.0f, u3 = float((h2 >> 16) & 0xffffu) / 65535.0f;
            // Floes in the middle of the channel run faster than those by the banks.
            const float lateral = (u1 - 0.5f) * cell * 0.9f;
            const float speed = r.speed * (1.0f - 0.5f * (2.0f * std::abs(u1 - 0.5f)) * (2.0f * std::abs(u1 - 0.5f)));
            const float along = std::fmod(u0 * cell + time * speed, cell) - cell * 0.5f;
            const glm::vec2 at = r.centre + r.down * along + side * lateral;
            if (glm::length(at - eye) > 420.0f)
                continue;
            const float radius = 1.0f + 3.0f * u2 * u2;
            // A slow turn as they go, a little rock in the current.
            const float spin = (u3 - 0.5f) * 0.25f * time * speed / std::max(radius, 1.0f) + u3 * 6.28f;
            const float bob = 0.015f * std::sin(time * (1.1f + u2) + u0 * 6.28f);
            const glm::mat3 yaw = glm::mat3(glm::vec3(std::cos(spin), 0.0f, -std::sin(spin)), glm::vec3(0.0f, 1.0f, 0.0f),
                                            glm::vec3(std::sin(spin), 0.0f, std::cos(spin)));
            const glm::mat3 scale(glm::vec3(radius, 0.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f, 0.0f, radius));
            out.push_back({m_floes[k & 3].get(), yaw * scale, glm::vec3(at.x, still + 0.03f + bob, at.y)});
        }
    }
}

} // namespace sandbox::weather
