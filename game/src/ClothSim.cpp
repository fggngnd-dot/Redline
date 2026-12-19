#include "ClothSim.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox {

bool updateCloth(ClothState& s, const ClothRig& rig, const redline::SkinnedMeshData& skin,
                 const std::vector<glm::mat4>& boneMatrices, const glm::vec3& anchor, float dt, const ClothWeather& weather,
                 std::vector<redline::Vertex>& skinned)
{
    if (!rig.valid())
        return false;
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
    std::array<glm::quat, kClothGuides> turn;
    std::array<glm::vec3, kClothGuides> pivotW;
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
    // Bend the loose vertices.
    for (const ClothRig::Loose& l : rig.vertices) {
        if (l.vertex >= skinned.size())
            continue;
        redline::Vertex& v = skinned[l.vertex];
        const glm::quat q = glm::slerp(glm::quat(1, 0, 0, 0), turn[l.guide], std::clamp(l.amount, 0.0f, 1.0f));
        const glm::vec3 p = pivotW[l.guide];
        v.position = p + q * (v.position - p);
        v.normal = q * v.normal;
    }
    return true;
}

} // namespace sandbox
