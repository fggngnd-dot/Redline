#include "trees/TreeField.h"

#include "Foliage.h"
#include "GroundMeshes.h"
#include "Random.h"
#include "WorldMeshes.h"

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

redline::MeshData buildTree(TreeKind kind, int variant, int lod)
{
    redline::MeshBuilder mb;
    const glm::vec3 base(0.0f);
    if (kind == TreeKind::Conifer) {
        const uint64_t seed = hashOf(0xC0F1E2ULL, variant);
        if (lod == 0)
            coniferTree(mb, base, kConiferBuildHeight, seed, false);
        else if (lod == 1)
            coniferTree(mb, base, kConiferBuildHeight, seed, true);
        else
            conifer(mb, base, kConiferBuildHeight, seed, true);
    } else {
        const uint64_t seed = hashOf(0xB0AD1EULL, variant);
        broadleafTree(mb, base, seed, 0.9f, lod >= 1, true);
    }
    mb.texture = -1;
    return std::move(mb.data());
}

void TreeLibrary::build()
{
    clear();
    for (int k = 0; k < kTreeKinds; ++k)
        for (int v = 0; v < kVariants; ++v) {
            const size_t i = size_t(k * kVariants + v);
            const auto kind = TreeKind(k);
            for (int l = 0; l < kTreeLods; ++l) {
                if (kind == TreeKind::Broadleaf && l == 2) {
                    m_meshes[i][2] = m_meshes[i][1]; // its light version is already the distant shape
                    continue;
                }
                const redline::MeshData data = buildTree(kind, v, l);
                if (l == kTreeLods - 1 || (kind == TreeKind::Broadleaf && l == 1))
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
        const redline::MeshData& d = library.farShape(s.kind, s.variant);
        verts += d.vertices.size();
        idx += d.indices.size();
    }
    out.vertices.reserve(verts);
    out.indices.reserve(idx);
    for (const TreeSpot& s : spots) {
        const redline::MeshData& d = library.farShape(s.kind, s.variant);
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
    if (!m_library.built())
        m_library.build();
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
                     std::vector<redline::MeshInstance>& instances) const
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
        if (nearest >= kMergedFrom && b.merged) {
            redline::MeshInstance mi{b.merged.get(), glm::mat3(1.0f), glm::vec3(0.0f)};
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
            auto add = [&](int lod, float fade) {
                const redline::Mesh* m = m_library.mesh(s.kind, s.variant, lod);
                if (!m)
                    return;
                redline::MeshInstance mi{m, rot, s.base};
                mi.fade = chunkFade != 0.0f ? chunkFade : fade;
                if (lod < 2)
                    mi.shadowMesh = m_library.mesh(s.kind, s.variant, 2); // far cascades: the distant shape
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
