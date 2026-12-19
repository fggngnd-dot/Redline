#include "trees/TreeField.h"

#include "Foliage.h"
#include "Random.h"
#include "Weather.h"
#include "WorldMeshes.h"
#include "weather/WeatherSystem.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include <redline/MeshBuilder.h>

namespace sandbox::trees {

LodPick pickLod(float d)
{
    LodPick p;
    if (d < kLod1From - kLodBand) {
        p.lod = 0;
    } else if (d < kLod1From) {
        p.lod = 0;
        p.fade = (d - (kLod1From - kLodBand)) / kLodBand;
    } else if (d < kLod2From - kLodBand) {
        p.lod = 1;
    } else if (d < kLod2From) {
        p.lod = 1;
        p.fade = (d - (kLod2From - kLodBand)) / kLodBand;
    } else {
        p.lod = 2;
    }
    // Nearly finished fades snap (a whisper of the other level isn't worth a draw).
    if (p.fade > 0.0f && p.fade < 0.03f)
        p.fade = 0.0f;
    if (p.fade >= 0.97f) {
        ++p.lod;
        p.fade = 0.0f;
    }
    return p;
}

redline::MeshData buildTree(Species species, int variant, int lod, Season season)
{
    redline::MeshBuilder mb;
    const SpeciesLook look = speciesLook(species, season);
    const uint64_t seed = hashOf(0x7EE5ULL, int(species), variant);
    speciesTree(mb, glm::vec3(0.0f), look, seed, isConifer(species) ? lod : std::min(lod, 1));
    mb.texture = -1;
    return std::move(mb.data());
}

void TreeLibrary::build(Season season)
{
    clear();
    m_season = season;
    for (int k = 0; k < kSpecies; ++k)
        for (int v = 0; v < kVariants; ++v) {
            const size_t i = size_t(k * kVariants + v);
            const auto species = Species(k);
            const bool broad = !isConifer(species);
            for (int l = 0; l < kTreeLods; ++l) {
                if (broad && l == 2) {
                    m_meshes[i][2] = m_meshes[i][1]; // its light version is already the distant shape
                    continue;
                }
                const redline::MeshData data = buildTree(species, v, l, season);
                if (l == kTreeLods - 1 || (broad && l == 1))
                    m_far[i] = data;
                if (!data.indices.empty())
                    m_meshes[i][size_t(l)] = std::make_shared<redline::Mesh>(data);
            }
        }
    m_built = true;
}

size_t TreeLibrary::triangles(int lod) const
{
    size_t n = 0;
    for (const auto& levels : m_meshes)
        if (levels[size_t(lod)])
            n += levels[size_t(lod)]->triangleCount();
    return n;
}

void TreeLibrary::clear()
{
    for (auto& levels : m_meshes)
        for (auto& m : levels)
            m.reset();
    for (auto& d : m_far)
        d = {};
    m_built = false;
}

glm::mat3 spotRotation(const TreeSpot& s)
{
    const float c = std::cos(s.yaw), sn = std::sin(s.yaw);
    return glm::mat3{glm::vec3(c, 0, -sn), glm::vec3(0, 1, 0), glm::vec3(sn, 0, c)} * s.scale;
}

redline::MeshData mergeFarShapes(const TreeLibrary& library, const std::vector<TreeSpot>& spots)
{
    redline::MeshData out;
    size_t verts = 0, idx = 0;
    for (const TreeSpot& s : spots) {
        const redline::MeshData& d = library.farShape(s.species, s.variant);
        verts += d.vertices.size();
        idx += d.indices.size();
    }
    out.vertices.reserve(verts);
    out.indices.reserve(idx);
    for (const TreeSpot& s : spots) {
        const redline::MeshData& d = library.farShape(s.species, s.variant);
        const glm::mat3 rot = spotRotation(s);
        const auto first = uint32_t(out.vertices.size());
        for (const redline::Vertex& v : d.vertices) {
            redline::Vertex w = v;
            w.position = rot * v.position + s.base;
            const glm::vec3 n = rot * v.normal;
            const float len = glm::length(n);
            w.normal = len > 1e-6f ? n / len : glm::vec3(0, 1, 0);
            out.vertices.push_back(w);
            out.bounds.include(w.position);
        }
        for (uint32_t i : d.indices)
            out.indices.push_back(first + i);
    }
    return out;
}

glm::vec3 localWindAt(const glm::vec3& p, float time, const glm::vec3* forced)
{
    if (forced)
        return {forced->x, 0.0f, forced->z};
    if (const weather::WeatherSystem* w = activeWeather()) {
        const weather::WeatherHere here = w->at(p);
        return {here.wind.x, here.gustFront, here.wind.z};
    }
    const glm::vec3 wind = windAt(p, time);
    return {wind.x, 0.0f, wind.z};
}

glm::vec2 shakeWind(glm::vec2 dir, float strength, float seconds)
{
    if (seconds < 0.0f || seconds > 4.0f || strength <= 0.0f)
        return glm::vec2(0.0f);
    // A damped spring, about 1.1 swings a second (a young trunk), settling
    // in a few seconds; the first swing goes the way it was pushed.
    const float swing = std::sin(6.2831853f * 1.1f * seconds + 0.6f) * std::exp(-1.4f * seconds);
    return dir * std::min(strength * 2.2f, 34.0f) * swing;
}

void TreeField::bump(const World& world, const std::vector<Bumper>& movers, float time)
{
    for (auto& [k, b] : m_blocks) // finished shakes go
        b.shakes.erase(std::remove_if(b.shakes.begin(), b.shakes.end(), [&](const Shake& s) { return time - s.start > 4.0f || time < s.start; }),
                       b.shakes.end());
    for (const Bumper& m : movers) {
        const glm::vec2 v(m.velocity.x, m.velocity.z);
        const float speed = glm::length(v);
        if (speed < 1.0f)
            continue;
        const int bx = world.blockX(m.position.x), bz = world.blockZ(m.position.z);
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx) {
                const auto it = m_blocks.find(key(bx + dx, bz + dz));
                if (it == m_blocks.end())
                    continue;
                Block& b = it->second;
                for (size_t i = 0; i < b.spots.size(); ++i) {
                    const TreeSpot& s = b.spots[i];
                    const glm::vec2 d(s.base.x - m.position.x, s.base.z - m.position.z);
                    if (glm::length(d) > s.trunkRadius + m.radius + 0.35f || m.position.y > s.base.y + s.height * 0.6f ||
                        m.position.y < s.base.y - 2.0f)
                        continue;
                    // A big tree takes a hard knock to stir; a sapling whips about.
                    const float strength = speed * std::clamp(0.4f / std::max(s.trunkRadius, 0.05f), 0.4f, 2.5f);
                    auto found = std::find_if(b.shakes.begin(), b.shakes.end(), [&](const Shake& sh) { return sh.spot == uint32_t(i); });
                    if (found != b.shakes.end()) {
                        if (time - found->start < 0.6f && found->strength >= strength)
                            continue; // still swinging from the same knock
                        b.shakes.erase(found);
                    }
                    b.shakes.push_back({uint32_t(i), v / speed, strength, time});
                }
            }
    }
}

void TreeField::setSeason(Season season)
{
    if (season == m_season)
        return;
    m_season = season;
    for (auto& [k, b] : m_blocks) { // their colours change: merge them again
        b.merged.reset();
        b.mergedBuilt = false;
    }
}

float TreeField::range(const redline::WorldStreamer& streamer) const
{
    const auto& r = streamer.settings().lodRanges;
    const float mid = r.size() > size_t(LayerMid) ? r[size_t(LayerMid)] : 450.0f;
    // A chunk is picked by its nearest point, so its far blocks reach a chunk's width further.
    return mid + streamer.settings().chunkSize * 1.5f;
}

namespace {

float blockDistance(glm::vec2 lo, glm::vec2 hi, glm::vec2 p)
{
    const glm::vec2 q = glm::clamp(p, lo, hi);
    return glm::length(p - q);
}

} // namespace

void TreeField::update(const World& world, const redline::WorldStreamer& streamer, const glm::vec3& view, int budget)
{
    if (!m_library.built() || m_library.season() != m_season)
        m_library.build(m_season);
    const glm::vec2 v(view.x, view.z);
    const float reach = range(streamer);
    const float pitch = world.pitch();
    const int bx0 = world.blockX(v.x - reach), bx1 = world.blockX(v.x + reach);
    const int bz0 = world.blockZ(v.y - reach), bz1 = world.blockZ(v.y + reach);
    const int last = world.blocksPerSide() - 1;

    // Blocks still to work out, nearest first.
    std::vector<std::pair<float, std::pair<int, int>>> missing;
    for (int bz = std::max(bz0, 0); bz <= std::min(bz1, last); ++bz)
        for (int bx = std::max(bx0, 0); bx <= std::min(bx1, last); ++bx) {
            const glm::vec2 lo = world.blockMin(bx, bz);
            const float d = blockDistance(lo, lo + glm::vec2(pitch), v);
            if (d > reach || m_blocks.count(key(bx, bz)))
                continue;
            missing.push_back({d, {bx, bz}});
        }
    std::sort(missing.begin(), missing.end());
    int work = 0;
    for (const auto& m : missing) {
        if (work >= budget)
            break;
        const BlockPlan plan = world.planBlock(m.second.first, m.second.second);
        Block b;
        b.lo = {plan.x0, plan.z0};
        b.hi = {plan.x1, plan.z1};
        wildTreeSpots(world, plan, b.spots);
        m_blocks.emplace(key(m.second.first, m.second.second), std::move(b));
        ++work;
    }
    // Merged meshes for blocks that are far enough off to need them.
    for (auto& [k, b] : m_blocks) {
        if (work >= budget)
            break;
        if (b.mergedBuilt || b.spots.empty())
            continue;
        if (blockDistance(b.lo, b.hi, v) < kMergedFrom - 25.0f)
            continue;
        const redline::MeshData data = mergeFarShapes(m_library, b.spots);
        if (!data.indices.empty())
            b.merged = std::make_unique<redline::Mesh>(data);
        b.mergedBuilt = true;
        ++work;
    }
    // Forget blocks well behind us.
    for (auto it = m_blocks.begin(); it != m_blocks.end();) {
        if (blockDistance(it->second.lo, it->second.hi, v) > reach + 250.0f)
            it = m_blocks.erase(it);
        else
            ++it;
    }
}

void TreeField::draw(const World& world, const redline::WorldStreamer& streamer, const glm::vec3& view,
                     std::vector<redline::MeshInstance>& instances, float time, const glm::vec3* forcedWind) const
{
    m_stats = {};
    m_stats.blocks = m_blocks.size();
    if (!m_library.built())
        return;
    const glm::vec2 v(view.x, view.z);
    const int per = world.settings().blocksPerChunk;
    for (const auto& [k, b] : m_blocks) {
        m_stats.trees += b.spots.size();
        if (b.spots.empty())
            continue;
        const int bx = int(int32_t(uint32_t(k >> 32))), bz = int(int32_t(uint32_t(k & 0xffffffffu)));
        const redline::ChunkCoord chunk{bx / per, bz / per};
        const float share = streamer.shareAtOrFiner(chunk, view, LayerMid);
        if (share <= 0.0f)
            continue; // the far chunk's own distant trees stand here
        const float chunkFade = share < 1.0f ? -(1.0f - share) : 0.0f;
        const float nearest = blockDistance(b.lo, b.hi, v);
        // The wind where this block stands (one sample a block; the shaders
        // roll gust waves through it). Flags: 1024 own wind, 2048 a tree bending about its foot.
        const glm::vec2 c = (b.lo + b.hi) * 0.5f;
        const glm::vec3 wind = localWindAt({c.x, b.spots.front().base.y + 8.0f, c.y}, time, forcedWind);
        m_stats.shaking += b.shakes.size();
        if (nearest >= kMergedFrom && b.merged) {
            redline::MeshInstance mi{b.merged.get(), glm::mat3(1.0f), glm::vec3(0.0f), glm::vec4(wind.x, wind.z, wind.y, 1024.0f)};
            mi.fade = chunkFade;
            instances.push_back(mi);
            ++m_stats.mergedBlocks;
            continue;
        }
        for (const TreeSpot& s : b.spots) {
            const float d = glm::length(glm::vec2(s.base.x, s.base.z) - v);
            LodPick pick = pickLod(d);
            if (chunkFade != 0.0f)
                pick.fade = 0.0f; // handing over to the far chunks: that fade wins
            const glm::mat3 rot = spotRotation(s);
            glm::vec2 w(wind.x, wind.z);
            for (const Shake& sh : b.shakes)
                if (&b.spots[sh.spot] == &s)
                    w += shakeWind(sh.dir, sh.strength, time - sh.start);
            const glm::vec4 params(w.x, w.y, wind.y, 1024.0f + 2048.0f);
            auto add = [&](int lod, float fade) {
                const redline::Mesh* m = m_library.mesh(s.species, s.variant, lod);
                if (!m)
                    return;
                redline::MeshInstance mi{m, rot, s.base, params};
                mi.fade = chunkFade != 0.0f ? chunkFade : fade;
                if (lod < 2)
                    mi.shadowMesh = m_library.mesh(s.species, s.variant, 2); // far cascades: the distant shape
                instances.push_back(mi);
                ++m_stats.copies[lod];
            };
            if (pick.fade > 0.0f && pick.lod + 1 < kTreeLods) {
                add(pick.lod, -pick.fade);
                add(pick.lod + 1, pick.fade);
            } else {
                add(pick.lod, 0.0f);
            }
        }
    }
}

} // namespace sandbox::trees
