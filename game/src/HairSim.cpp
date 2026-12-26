#include "HairSim.h"
#include "Random.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <redline/physics/Humanoid.h>

namespace sandbox {

namespace {

constexpr int kHead = redline::physics::Head;
constexpr int kBones = redline::physics::BoneCount;

glm::vec3 transformPoint(const glm::mat4& m, const glm::vec3& p) { return glm::vec3(m * glm::vec4(p, 1.0f)); }

} // namespace

int firstHairBone(const redline::SkinnedMeshData& skin)
{
    return skin.detailRig && skin.firstDetailBone >= 0 ? skin.firstDetailBone + redline::anim::DetailCount : kBones;
}

void restHair(const redline::SkinnedMeshData& skin, std::vector<glm::mat4>& boneMatrices, const redline::anim::DetailPose* hands)
{
    namespace A = redline::anim;
    const size_t n = std::max(skin.inverseBind.size(), size_t(kBones));
    boneMatrices.resize(n);
    const int hair = firstHairBone(skin);
    if (hair > kBones && size_t(hair) <= n) {
        std::array<redline::physics::BoneTransform, kBones> core;
        for (int b = 0; b < kBones; ++b) {
            const glm::mat4& m = boneMatrices[size_t(b)];
            core[size_t(b)] = {glm::vec3(m[3]), glm::normalize(glm::quat_cast(glm::mat3(m)))};
        }
        static const A::DetailPose rest;
        std::array<redline::physics::BoneTransform, A::DetailCount> detail;
        A::detailTransforms(core, hands ? *hands : rest, *skin.detailRig, detail);
        for (int d = 0; d < A::DetailCount; ++d)
            boneMatrices[size_t(skin.firstDetailBone + d)] =
                glm::translate(glm::mat4(1.0f), detail[size_t(d)].position) * glm::mat4_cast(detail[size_t(d)].rotation);
    }
    for (size_t b = size_t(std::max(hair, kBones)); b < n; ++b)
        boneMatrices[b] = boneMatrices[size_t(kHead)];
}

void updateHair(HairState& s, const HairRig& rig, const redline::SkinnedMeshData& skin, std::vector<glm::mat4>& boneMatrices,
                const glm::vec3& anchor, float dt, const HairWeather& weather, uint64_t seed, const redline::anim::DetailPose* hands)
{
    restHair(skin, boneMatrices, hands);
    const int first = firstHairBone(skin);
    if (!rig.valid() || int(skin.inverseBind.size()) < first + rig.guides)
        return;
    dt = std::clamp(dt, 0.0f, 0.1f);

    // Model space (bind pose) -> world, through the head bone.
    const glm::mat4 headX = boneMatrices[size_t(kHead)] * skin.inverseBind[size_t(kHead)];
    auto world = [&](const glm::vec3& m) { return anchor + transformPoint(headX, m); };
    const glm::vec3 headC = world(rig.headCentre);
    // Model units -> metres (the head bone's scale).
    const float unit = glm::length(glm::vec3(headX[0]));
    const float headR = rig.headRadius * unit;

    // A jump (teleport, respawn, first sight): start at rest.
    if (!s.started || glm::length(headC - s.headPos) > 3.0f) {
        for (int g = 0; g < rig.guides; ++g)
            s.tip[size_t(g)] = s.previous[size_t(g)] = world(rig.tip[size_t(g)]);
        s.headPos = headC;
        s.headVel = glm::vec3(0.0f);
        s.started = true;
    }

    // The hair travels with the head: only what speeds the head up or slows it down, and the air it moves through, sets
    // it swinging. (Held back by its whole speed over the ground, a steady walk alone combed short hair up on end.)
    const glm::vec3 carried = headC - s.headPos, before = s.headVel;
    for (int g = 0; g < rig.guides; ++g) {
        s.tip[size_t(g)] += carried;
        s.previous[size_t(g)] += carried;
    }

    // How hard the head is being thrown about: running, fighting, falling.
    if (dt > 1e-4f) {
        const glm::vec3 vel = (headC - s.headPos) / dt;
        const float accel = glm::length(vel - s.headVel) / dt;
        s.headVel = glm::mix(s.headVel, vel, 0.5f);
        s.headPos = headC;
        const float windSpeed = glm::length(weather.wind);
        s.mess += dt * (std::max(accel - 18.0f, 0.0f) * 0.004f + std::max(windSpeed - 8.0f, 0.0f) * 0.004f);
        s.mess -= dt / 240.0f * (1.0f + s.wet); // settles back (rain flattens it)
        s.mess = std::clamp(s.mess, 0.0f, 1.0f);
    }
    // Wet hair follows the rain at once, and dries over a few minutes.
    s.wet = weather.wetness > s.wet ? std::min(weather.wetness, s.wet + dt * 0.5f) : std::max(weather.wetness, s.wet - dt / 300.0f);

    glm::vec3 thrown = dt > 1e-4f ? (before - s.headVel) / dt : glm::vec3(0.0f);
    if (const float much = glm::length(thrown); much > 60.0f)
        thrown *= 60.0f / much;

    // Long hair swings slowly and far; short hair is stiff and quick.
    const float longness = std::clamp((rig.length - 0.04f) / 0.3f, 0.0f, 1.0f);
    const float freq = glm::mix(glm::mix(9.0f, 4.4f, rig.loose), 1.7f, longness) * (1.0f - 0.25f * s.wet); // (loose locks: soft enough to swing after a turn of the head)
    const float omega = 6.2831853f * freq;
    const float damping = glm::mix(glm::mix(glm::mix(0.6f, 0.26f, rig.loose), 0.16f, longness), 0.55f, s.wet); // long and dry: bouncy; wet: heavy
    const float drag = glm::mix(5.0f, 1.6f, s.wet) * glm::mix(0.5f, 1.0f, longness); // how much the air pushes it
    const int steps = std::max(1, int(std::ceil(dt / (1.0f / 120.0f))));
    const float h = dt / float(steps);
    s.time += dt;

    // A combed head keeps its shape in an ordinary breeze: only a real wind gets under it and lifts it.
    const float blow = glm::length(weather.wind), under = glm::smoothstep(5.0f, 12.0f, blow);
    const float hold = glm::mix(1.0f, 0.30f + 0.70f * under, rig.loose * (1.0f - longness));

    for (int g = 0; g < rig.guides; ++g) {
        const size_t gi = size_t(g);
        const glm::vec3 pivot = world(rig.pivot[gi]);
        glm::vec3 rest = world(rig.tip[gi]);
        // How near the middle of the head it may come: hair cut close lies nearer than the average skull, so no nearer than it lies at rest.
        const float nearest = glm::mix(headR * 1.05f, std::min(headR * 1.05f, glm::length(rest - headC) * 0.98f), rig.loose);
        // ...and how far off it: hair lies on the head and slides over it as it swings; short hair barely lifts off
        // (vvslov's 12-26 playtest: jogging stood a 3 cm cut's ends up 15 mm, "like a washboard"). Long hair, or a
        // real wind getting under it, lifts more.
        const float len = std::max(glm::length(rest - pivot), 1e-3f);
        const float farthest = glm::length(rest - headC) + len * glm::mix(0.10f, 0.60f, longness) * (1.0f + 1.5f * under);
        // A mess: each guide pushed its own way (outward and up a little).
        Random r(hashOf(seed, 0xa1, g));
        const glm::vec3 out = glm::normalize(rest - headC + glm::vec3(0.0f, 1e-4f, 0.0f));
        const glm::vec3 kink = glm::normalize(out + glm::vec3(r.range(-0.8f, 0.8f), r.range(-0.2f, 0.9f), r.range(-0.8f, 0.8f)));
        rest += kink * (len * 0.35f * s.mess * (0.3f + 0.7f * longness));
        // Wet hair hangs straighter and closer.
        rest += glm::vec3(0.0f, -len * 0.25f * s.wet, 0.0f) - out * (len * 0.08f * s.wet);
        rest = pivot + glm::normalize(rest - pivot) * len;

        // Wind is never even: each part of loose hair meets its own gusts, a slow swell with quick flutters on it.
        const float ph = r.range(0.0f, 6.28f);
        const float swell = 0.5f + 0.5f * std::sin(s.time * 2.3f + 0.6f * float(g)) * std::sin(s.time * 0.9f + 1.0f);
        const float flutter = 0.6f * std::sin(s.time * 13.0f + ph) + 0.4f * std::sin(s.time * 21.0f + 2.0f * ph);
        const glm::vec3 side(-weather.wind.z, 0.0f, weather.wind.x);
        const glm::vec3 wind = glm::mix(weather.wind, weather.wind * (0.35f + 1.1f * swell + 0.30f * flutter) + side * (0.45f * flutter)
            + glm::vec3(0.0f, blow * under * (0.50f + 0.95f * swell + 0.35f * flutter), 0.0f), rig.loose) * hold; // (air caught under a lock lifts it)
        glm::vec3 x = s.tip[gi], xo = s.previous[gi];
        for (int k = 0; k < steps; ++k) {
            const glm::vec3 v = (x - xo) / h;
            glm::vec3 a = omega * omega * (rest - x) - 2.0f * damping * omega * v;
            a += thrown + (wind + weather.airMoving - s.headVel - v) * drag; // the air: wind, and the drag of moving through it (not of riding in a car)
            a.y -= 9.81f * 0.35f * s.wet;   // water weighs it down
            const glm::vec3 nx = x + v * h + a * (h * h);
            xo = x;
            x = nx;
            // A strand doesn't stretch: back onto the sphere around the pivot,
            // and no further than about 80 degrees from where it hangs.
            glm::vec3 d = x - pivot;
            float dl = glm::length(d);
            d = dl > 1e-5f ? d / dl : (rest - pivot) / len;
            const glm::vec3 restDir = (rest - pivot) / len;
            const float c = glm::dot(d, restDir);
            const float least = glm::mix(0.17f, 0.86f, rig.loose * (1.0f - longness)); // (loose short hair: about 30)
            if (c < least) {
                const glm::vec3 perp = glm::normalize(d - restDir * c + restDir * 1e-4f);
                d = restDir * least + perp * std::sqrt(1.0f - least * least);
            }
            x = pivot + d * len;
            // ...and not through the skull.
            const glm::vec3 fromC = x - headC;
            const float lc = glm::length(fromC);
            if (lc < nearest && lc > 1e-5f)
                x = headC + fromC / lc * nearest;
            else if (lc > farthest)
                x = headC + fromC / lc * farthest;
        }
        s.tip[gi] = x;
        s.previous[gi] = xo;

        // The guide bone: the head's, turned about the pivot from where the
        // strands hang at rest (with the head) to where the tip is now.
        const glm::vec3 from = glm::normalize(world(rig.tip[gi]) - pivot), to = glm::normalize(x - pivot);
        const glm::quat turn = glm::quat(from, to); // the shortest turn taking one to the other
        const glm::vec3 p = pivot - anchor;
        boneMatrices[size_t(first + g)] =
            glm::translate(glm::mat4(1.0f), p) * glm::mat4_cast(turn) * glm::translate(glm::mat4(1.0f), -p) * boneMatrices[size_t(kHead)];
    }
}

} // namespace sandbox
