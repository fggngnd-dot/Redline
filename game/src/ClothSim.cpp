#include "ClothSim.h"
#include "redline/Parallel.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <redline/anim/Skeleton.h>
#include <redline/physics/Humanoid.h>
#include <unordered_map>

namespace sandbox {

namespace {

// A long coat's skirt over the lap. Its front hangs from the waist (the torso's guides), so when
// the thighs come up to sit (a bench, a chair, a car seat) they would push straight out through it.
// So a front guide that hangs well below its pivot turns with the thigh on its side, by most of the
// hip's bend, all of it once sat: the front drapes over the thigh, the two halves parting
// where the legs do. Identity for everything else (a jacket's hem, the back, a stride).
glm::quat lapTurn(const ClothRig& rig, const redline::SkinnedMeshData& skin, const std::vector<glm::mat4>& boneMatrices, int g)
{
    using namespace redline::physics;
    const size_t gi = size_t(g);
    const glm::quat none(1, 0, 0, 0);
    const size_t pelvis = size_t(Pelvis), thighL = size_t(ThighL), thighR = size_t(ThighR);
    if (rig.parent[gi] != int(Spine) || rig.tip[gi].z <= 0.0f || boneMatrices.size() <= std::max(thighL, thighR) ||
        skin.inverseBind.size() <= std::max(thighL, thighR))
        return none;
    const float unit = glm::length(glm::vec3(skin.inverseBind[pelvis][0])); // metres per model unit
    if ((rig.pivot[gi].y - rig.tip[gi].y) * unit < 0.15f)
        return none; // not the front of a skirt that reaches past the hips
    // The thigh on the tip's side (by where the thighs are in the bind pose).
    const float xL = glm::inverse(skin.inverseBind[thighL])[3].x;
    const size_t thigh = (rig.tip[gi].x > 0.0f) == (xL > 0.0f) ? thighL : thighR;
    auto turnOf = [&](size_t b) { // (the skin's matrices carry its scale: millimetres to metres, the person's size)
        glm::mat3 m(boneMatrices[b] * skin.inverseBind[b]);
        for (int c = 0; c < 3; ++c)
            m[c] = glm::normalize(m[c]);
        return glm::normalize(glm::quat_cast(m));
    };
    const glm::quat rel = glm::normalize(turnOf(thigh) * glm::inverse(turnOf(pelvis))); // the thigh's own turn, in the world
    const float angle = 2.0f * std::acos(std::clamp(std::abs(rel.w), 0.0f, 1.0f));
    // Mostly with the thigh at any step (so a stride doesn't push the knee through it), wholly once sat.
    const float s = glm::smoothstep(glm::radians(2.0f), glm::radians(12.0f), angle) *
                    glm::mix(0.65f, 1.0f, glm::smoothstep(glm::radians(30.0f), glm::radians(75.0f), angle));
    return s > 0.0f ? glm::slerp(none, rel.w < 0.0f ? -rel : rel, s) : none;
}

// Steps every guide; turn[g] = how far guide g swung from where it hangs,
// pivotW[g] = its pivot relative to `anchor`.
void stepGuides(ClothState& s, const ClothRig& rig, const redline::SkinnedMeshData& skin,
                const std::vector<glm::mat4>& boneMatrices, const glm::vec3& anchor, float dt, const ClothWeather& weather,
                std::array<glm::quat, kClothGuides>& turn, std::array<glm::vec3, kClothGuides>& pivotW)
{
    dt = std::clamp(dt, 0.0f, 0.1f);
    auto toWorld = [&](int bone, const glm::vec3& m) {
        const glm::mat4 x = boneMatrices[size_t(bone)] * skin.inverseBind[size_t(bone)];
        return anchor + glm::vec3(x * glm::vec4(m, 1.0f));
    };
    // A jump (teleport, first sight): start at rest.
    bool reset = !s.started;
    for (int g = 0; g < rig.guides && !reset; ++g)
        if (glm::length(s.tip[size_t(g)] - toWorld(rig.parent[size_t(g)], rig.tip[size_t(g)])) > 2.0f)
            reset = true;
    if (reset) {
        for (int g = 0; g < rig.guides; ++g)
            s.tip[size_t(g)] = s.previous[size_t(g)] = toWorld(rig.parent[size_t(g)], rig.tip[size_t(g)]);
        s.started = true;
    }
    // Wet cloth soaks quickly and dries over minutes.
    s.wet = weather.wetness > s.wet ? std::min(weather.wetness, s.wet + dt * 0.3f) : std::max(weather.wetness, s.wet - dt / 400.0f);

    const int steps = std::max(1, int(std::ceil(dt / (1.0f / 120.0f))));
    const float h = dt / float(steps);
    for (int g = 0; g < rig.guides; ++g) {
        const size_t gi = size_t(g);
        const int bone = rig.parent[gi];
        const glm::vec3 pivot = toWorld(bone, rig.pivot[gi]);
        const glm::vec3 rest = pivot + lapTurn(rig, skin, boneMatrices, g) * (toWorld(bone, rig.tip[gi]) - pivot);
        const float len = std::max(glm::length(rest - pivot), 1e-3f);
        const glm::vec3 restDir = (rest - pivot) / len;
        // Which way is "out of the body" at the tip: away from the bone's line.
        const glm::vec3 boneAt = anchor + glm::vec3(boneMatrices[size_t(bone)][3]);
        glm::vec3 out = rest - boneAt;
        out -= restDir * glm::dot(out, restDir);
        out = glm::length(out) > 1e-4f ? glm::normalize(out) : glm::vec3(0.0f);

        const float stiff = rig.stiffness[gi];
        const float freq = glm::mix(1.6f, 3.2f, stiff) * (1.0f - 0.2f * s.wet);
        const float omega = 6.2831853f * freq;
        const float damping = glm::mix(0.22f, 0.4f, stiff) + 0.2f * s.wet;
        const float drag = glm::mix(3.0f, 1.2f, stiff) * (1.0f - 0.6f * s.wet); // light cloth catches the wind
        const float sag = 9.81f * glm::mix(0.35f, 0.15f, stiff) * (1.0f + 0.8f * s.wet);
        glm::vec3 x = s.tip[gi], xo = s.previous[gi];
        for (int k = 0; k < steps; ++k) {
            const glm::vec3 v = (x - xo) / h;
            glm::vec3 a = omega * omega * (rest - x) - 2.0f * damping * omega * v;
            a += (weather.wind - v) * drag; // the wind, and the air it moves through
            a.y -= sag;                     // cloth hangs: a lean lets it fall away from the body
            const glm::vec3 nx = x + v * h + a * (h * h);
            xo = x;
            x = nx;
            // No stretching, at most ~55 degrees from where it hangs, never into the body.
            glm::vec3 d = x - pivot;
            const float dl = glm::length(d);
            d = dl > 1e-5f ? d / dl : restDir;
            const float c = glm::dot(d, restDir);
            if (c < 0.57f) {
                const glm::vec3 perp = glm::normalize(d - restDir * c + restDir * 1e-4f);
                d = restDir * 0.57f + perp * std::sqrt(1.0f - 0.57f * 0.57f);
            }
            x = pivot + d * len;
            const float into = glm::dot(x - rest, out);
            if (into < -0.01f)
                x -= out * (into + 0.01f);
        }
        s.tip[gi] = x;
        s.previous[gi] = xo;
        const glm::vec3 to = glm::normalize(x - pivot);
        turn[gi] = glm::quat(restDir, to);
        pivotW[gi] = pivot - anchor; // skinned vertices are relative to the anchor
    }
}

} // namespace

bool updateCloth(ClothState& s, const ClothRig& rig, const redline::SkinnedMeshData& skin,
                 const std::vector<glm::mat4>& boneMatrices, const glm::vec3& anchor, float dt, const ClothWeather& weather,
                 std::vector<redline::Vertex>& skinned)
{
    if (!rig.valid())
        return false;
    std::array<glm::quat, kClothGuides> turn;
    std::array<glm::vec3, kClothGuides> pivotW;
    stepGuides(s, rig, skin, boneMatrices, anchor, dt, weather, turn, pivotW);
    // Bend the loose vertices.
    // Each loose vertex on its own (no two share one): in pieces on the worker pool.
    redline::parallelFor(rig.vertices.size(), 2048, [&](size_t first, size_t last, size_t) {
        for (size_t i = first; i < last; ++i) {
            const ClothRig::Loose& l = rig.vertices[i];
            if (l.vertex >= skinned.size())
                continue;
            redline::Vertex& v = skinned[l.vertex];
            const glm::quat q = glm::slerp(glm::quat(1, 0, 0, 0), turn[l.guide], std::clamp(l.amount, 0.0f, 1.0f));
            const glm::vec3 p = pivotW[l.guide];
            v.position = p + q * (v.position - p);
            v.normal = q * v.normal;
        }
    });
    return true;
}

void findFolds(const std::vector<redline::Vertex>& bindPose, uint32_t first, uint32_t count, ClothRig& rig)
{
    constexpr float kCell = 0.010f, kApart = 0.036f; // of the texture, which spans a little over a metre: 12 mm patches, 40 mm apart
    auto key = [](int x, int y) { return (int64_t(x) << 32) ^ int64_t(uint32_t(y)); };
    std::unordered_map<int64_t, uint32_t> cells; // the first vertex in each patch
    auto cellOf = [&](const glm::vec2& uv) { return glm::ivec2(glm::floor(uv / kCell)); };
    for (uint32_t i = first; i < first + count; ++i) {
        const glm::ivec2 c = cellOf(bindPose[i].uv);
        cells.emplace(key(c.x, c.y), i);
    }
    std::unordered_map<uint32_t, uint32_t> patchOf; // by the patch's first vertex
    for (const auto& [k, a] : cells) {
        for (const float along : {kApart, -kApart}) {
            const glm::ivec2 c = cellOf(bindPose[a].uv + glm::vec2(0.0f, along));
            const auto it = cells.find(key(c.x, c.y));
            if (it == cells.end())
                continue;
            const float d = glm::length(bindPose[it->second].position - bindPose[a].position);
            const float across = glm::length(bindPose[it->second].uv - bindPose[a].uv);
            if (d < 1e-5f || across < 0.5f * kApart || glm::dot(bindPose[it->second].normal, bindPose[a].normal) < 0.3f)
                continue; // round a fold or over an edge: not the same piece of cloth
            patchOf[a] = uint32_t(rig.patches.size());
            rig.patches.push_back({a, it->second, d});
            break;
        }
    }
    for (uint32_t i = first; i < first + count; ++i) {
        const glm::ivec2 c = cellOf(bindPose[i].uv);
        if (const auto p = patchOf.find(cells[key(c.x, c.y)]); p != patchOf.end())
            rig.creased.emplace_back(i, p->second);
    }
}

void findHem(const redline::SkinnedMeshData& skin, const std::vector<std::pair<uint32_t, uint32_t>>& jacket,
             const std::vector<std::pair<uint32_t, uint32_t>>& zip, const std::vector<std::pair<uint32_t, uint32_t>>& inner, ClothRig& rig)
{
    using namespace redline::physics;
    const std::vector<redline::Vertex>& at = skin.bindPose.vertices;
    const float unit = glm::length(glm::vec3(skin.inverseBind[Head][0])); // metres per unit of the bind pose
    std::vector<uint32_t> under;
    for (const auto& [first, count] : inner)
        for (uint32_t i = first; i < first + count; ++i)
            if (at[i].position.y * unit > 0.78f)
                under.push_back(i);
    if (under.empty())
        return;
    const auto nearest = [&](const glm::vec3& p, const std::vector<uint32_t>& among, float& d2) {
        uint32_t best = among.front();
        d2 = 1e18f;
        for (const uint32_t u : among) {
            const glm::vec3 d = at[u].position - p;
            if (const float l = glm::dot(d, d); l < d2) {
                d2 = l;
                best = u;
            }
        }
        return best;
    };
    std::vector<uint32_t> moved;
    for (const auto& [first, count] : jacket)
        for (uint32_t i = first; i < first + count; ++i) {
            const int core = redline::anim::coreBoneOf(skin.weights[i].bone[0]);
            const bool front = at[i].position.z > 0.0f && at[i].position.y * unit < 1.40f; // over the shirt: only the open fronts, which swing
            if ((at[i].position.y * unit > 1.08f && !front) || core == UpperArmL || core == UpperArmR || core == ForeArmL || core == ForeArmR)
                continue;
            for (const float lower : {0.0f, 0.035f}) { // what lies under it, and what a leg swinging back brings up to it
                const glm::vec3 p = at[i].position - glm::vec3(0.0f, lower / unit, 0.0f);
                if (lower > 0.0f && at[i].position.y * unit > 1.08f)
                    continue;
                float d2;
                const uint32_t best = nearest(p, under, d2);
                if (d2 * unit * unit > 0.06f * 0.06f)
                    continue;
                const float out = glm::dot(at[i].position - at[best].position, at[best].normal) * unit;
                rig.hem.push_back({i, best, lower > 0.0f ? out - 0.010f : std::min(out, 0.011f)});
                if (moved.empty() || moved.back() != i)
                    moved.push_back(i);
            }
        }
    if (moved.empty())
        return;
    for (const auto& [first, count] : zip)
        for (uint32_t i = first; i < first + count; ++i) {
            float d2;
            const uint32_t edge = nearest(at[i].position, moved, d2);
            if (d2 * unit * unit < 0.02f * 0.02f)
                rig.sewn.emplace_back(i, edge);
        }
}

void findLegHems(const redline::SkinnedMeshData& skin, const std::vector<std::pair<uint32_t, uint32_t>>& trousers,
                 const std::vector<std::pair<uint32_t, uint32_t>>& shoes, ClothRig& rig)
{
    using namespace redline::physics;
    const std::vector<redline::Vertex>& at = skin.bindPose.vertices;
    const float unit = glm::length(glm::vec3(skin.inverseBind[Head][0])); // metres per unit of the bind pose
    for (const auto& [first, count] : trousers)
        for (uint32_t i = first; i < first + count; ++i) {
            if (at[i].position.y * unit > 0.20f)
                continue;
            for (const float lower : {0.0f, 0.0125f, 0.025f, 0.0375f, 0.05f}) { // the heel under it, and the part of it that comes up here as the foot points down
                const glm::vec3 p = at[i].position - glm::vec3(0.0f, lower / unit, 0.0f);
                uint32_t best = 0;
                float d2 = 1e18f;
                for (const auto& [start, n] : shoes)
                    for (uint32_t u = start; u < start + n; ++u) {
                        const glm::vec3 d = at[u].position - p;
                        if (const float l = glm::dot(d, d); l < d2 && std::abs(at[u].normal.y) < 0.6f && at[u].normal.z < -0.25f) { // only the back: the tongue and the laces tip away from the cloth
                            d2 = l;
                            best = u;
                        }
                    }
                if (d2 * unit * unit > 0.04f * 0.04f)
                    continue;
                const float out = glm::dot(at[i].position - at[best].position, at[best].normal) * unit;
                if (out > -0.004f) // (cloth on the far side of a thin edge has nothing to do with it)
                    rig.hem.push_back({i, best, std::min(out, 0.004f), 0.03f});
            }
        }
}

void keepHem(const ClothRig& rig, std::vector<redline::Vertex>& skinned)
{
    if (rig.hem.empty())
        return;
    const size_t n = skinned.size(); // (the light body, BodyLod.h, has only the first of them)
    static thread_local std::vector<glm::vec3> was;
    was.resize(rig.sewn.size());
    for (size_t k = 0; k < was.size(); ++k)
        was[k] = rig.sewn[k].second < n ? skinned[rig.sewn[k].second].position : glm::vec3(0.0f);
    for (const ClothRig::Hem& h : rig.hem) {
        if (h.vertex >= n || h.under >= n)
            continue;
        const redline::Vertex& u = skinned[h.under];
        const glm::vec3 off = skinned[h.vertex].position - u.position;
        const float along = glm::dot(off, u.normal), sunk = h.out - along;
        if (sunk <= 0.0f)
            continue;
        const float near = h.reach > 0.0f ? 1.0f - glm::smoothstep(0.4f * h.reach, h.reach, glm::length(off - u.normal * along)) : 1.0f;
        skinned[h.vertex].position += u.normal * (std::min(sunk, h.reach > 0.0f ? h.reach : 0.08f) * near);
    }
    for (size_t k = 0; k < was.size(); ++k)
        if (rig.sewn[k].first < n && rig.sewn[k].second < n)
            skinned[rig.sewn[k].first].position += skinned[rig.sewn[k].second].position - was[k];
}

void updateFolds(const ClothRig& rig, std::vector<redline::Vertex>& skinned)
{
    if (rig.creased.empty())
        return;
    static thread_local std::vector<float> material;
    material.resize(rig.patches.size());
    for (size_t i = 0; i < rig.patches.size(); ++i) {
        const ClothRig::Patch& p = rig.patches[i];
        if (p.a >= skinned.size() || p.b >= skinned.size()) { // not in the light body (BodyLod.h)
            material[i] = 0.0f;
            continue;
        }
        const float squeezed = 1.0f - glm::length(skinned[p.a].position - skinned[p.b].position) / p.rest;
        material[i] = redline::withSkinDetail(float(redline::Material::Plain), std::clamp(squeezed / 0.18f, -1.0f, 1.0f), 0.0f);
    }
    for (const auto& [v, patch] : rig.creased)
        if (v < skinned.size())
            skinned[v].material = material[patch];
}

bool bakeClothBones(const ClothRig& rig, redline::SkinnedMeshData& skin, ClothBones& out)
{
    out = {};
    if (!rig.valid())
        return false;
    const size_t first = skin.inverseBind.size();
    std::vector<ClothBones::Bone> bones;
    auto boneFor = [&](int guide, int base) -> int {
        for (const ClothBones::Bone& b : bones)
            if (b.guide == guide && b.base == base)
                return b.index;
        const size_t index = first + bones.size();
        if (index > 255)
            return -1;
        bones.push_back({uint16_t(guide), uint16_t(base), uint16_t(index)});
        return int(index);
    };
    std::vector<redline::SkinWeights> weights = skin.weights;
    for (const ClothRig::Loose& l : rig.vertices) {
        if (l.vertex >= weights.size() || l.guide >= rig.guides)
            continue;
        const float amount = std::clamp(l.amount, 0.0f, 1.0f);
        redline::SkinWeights& w = weights[l.vertex];
        // Its two strongest bones, each split between staying and swinging:
        // exact at rest, and the swing blends as the CPU path turns it.
        std::array<int, 4> order{0, 1, 2, 3};
        std::sort(order.begin(), order.end(), [&](int a, int b) { return w.weight[size_t(a)] > w.weight[size_t(b)]; });
        const int b1 = w.bone[size_t(order[0])], b2 = w.bone[size_t(order[1])];
        float w1 = w.weight[size_t(order[0])], w2 = w.weight[size_t(order[1])];
        const float sum = w1 + w2;
        if (sum <= 1e-6f)
            continue;
        w1 /= sum;
        w2 /= sum;
        const int g1 = boneFor(l.guide, b1);
        const int g2 = w2 > 1e-3f ? boneFor(l.guide, b2) : g1;
        if (g1 < 0 || g2 < 0)
            return false;
        redline::SkinWeights n;
        n.bone = {uint8_t(b1), uint8_t(b2), uint8_t(g1), uint8_t(g2)};
        n.weight = {w1 * (1.0f - amount), w2 * (1.0f - amount), w1 * amount, w2 * amount};
        w = n;
    }
    if (bones.empty())
        return false;
    skin.weights = std::move(weights);
    for (const ClothBones::Bone& b : bones)
        skin.inverseBind.push_back(skin.inverseBind[b.base]);
    out.bones = std::move(bones);
    return true;
}

void poseClothBones(ClothState& s, const ClothRig& rig, const ClothBones& cb, const redline::SkinnedMeshData& skin,
                    std::vector<glm::mat4>& boneMatrices, const glm::vec3& anchor, float dt, const ClothWeather& weather,
                    bool simulate)
{
    if (!cb.valid())
        return;
    if (boneMatrices.size() < skin.inverseBind.size())
        boneMatrices.resize(skin.inverseBind.size(), glm::mat4(1.0f));
    if (!simulate || !rig.valid()) {
        // Out of range the cloth rides the body, but a seated long coat still lies over the lap.
        std::array<glm::quat, kClothGuides> lap;
        for (int g = 0; g < rig.guides; ++g)
            lap[size_t(g)] = lapTurn(rig, skin, boneMatrices, g);
        for (const ClothBones::Bone& b : cb.bones) {
            const glm::quat& q = lap[b.guide];
            if (b.guide >= rig.guides || q.w > 0.99999f) {
                boneMatrices[b.index] = boneMatrices[b.base];
                continue;
            }
            const int pb = rig.parent[b.guide];
            const glm::vec3 p = glm::vec3(boneMatrices[size_t(pb)] * skin.inverseBind[size_t(pb)] * glm::vec4(rig.pivot[b.guide], 1.0f));
            boneMatrices[b.index] = glm::translate(glm::mat4(1.0f), p) * glm::mat4_cast(q) * glm::translate(glm::mat4(1.0f), -p) * boneMatrices[b.base];
        }
        s.started = false; // back in range: start from rest, no snap from a stale swing
        return;
    }
    std::array<glm::quat, kClothGuides> turn;
    std::array<glm::vec3, kClothGuides> pivotW;
    stepGuides(s, rig, skin, boneMatrices, anchor, dt, weather, turn, pivotW);
    for (const ClothBones::Bone& b : cb.bones) {
        const glm::vec3 p = pivotW[b.guide];
        boneMatrices[b.index] = glm::translate(glm::mat4(1.0f), p) * glm::mat4_cast(turn[b.guide]) *
                                glm::translate(glm::mat4(1.0f), -p) * boneMatrices[b.base];
    }
}

} // namespace sandbox
