#include "ClothSim.h"
#include "redline/Parallel.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <unordered_map>

namespace sandbox {

namespace {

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
        const glm::vec3 rest = toWorld(bone, rig.tip[gi]);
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
        for (const ClothBones::Bone& b : cb.bones)
            boneMatrices[b.index] = boneMatrices[b.base];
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
