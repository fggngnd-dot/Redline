#include "gore/BodyGore.h"
#include "HairSim.h"
#include "gore/GoreSettings.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

namespace sandbox::gore {

using namespace redline::physics;
using damage::Wound;
using damage::WoundKind;

namespace {

float smooth(float e0, float e1, float x)
{
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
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

bool isHair(float material)
{
    const auto m = redline::Material(uint32_t(material + 0.5f));
    return m == redline::Material::Hair || m == redline::Material::Strands || m == redline::Material::Leaves;
}

// How much a physics bone (with its hands, fingers, neck... but not hair guides) moves a skinned vertex.
float weightOn(const redline::SkinWeights& w, int bone)
{
    float s = 0.0f;
    for (int k = 0; k < 4; ++k)
        if (w.bone[size_t(k)] < redline::anim::kSkeletonBones && redline::anim::coreBoneOf(w.bone[size_t(k)]) == bone)
            s += w.weight[size_t(k)];
    return s;
}

} // namespace

uint64_t BodyGore::stamp(const Pedestrian& p) const
{
    if (!p.wounds.hurt() || !bloodShown())
        return 0;
    const bool bleeding = p.wounds.bleedRate() > 0.05f;
    const bool lying = p.state == Pedestrian::State::Down || p.state == Pedestrian::State::Ragdoll;
    const uint32_t clock = bleeding ? uint32_t(p.wounds.clock * 2.0f) : uint32_t(p.wounds.clock / 30.0f) + 0x40000000u;
    return (uint64_t(p.wounds.version) << 33) | (uint64_t(lying) << 32) | clock;
}

void BodyGore::build(const Pedestrian& p, const redline::SkinnedMeshData& skin, Soak& soak)
{
    const size_t n = skin.bindPose.vertices.size();
    soak.blood.assign(n, 0.0f);
    soak.hole.assign(n, 0.0f);
    soak.bruise.assign(n, 0.0f);
    float newest = 1e9f;
    for (const Wound& w : p.wounds.wounds)
        if (w.bleed > 0.05f)
            newest = 0.0f;
        else
            newest = std::min(newest, p.wounds.clock - w.time);
    soak.fresh = newest < 150.0f;
    if (!m_rig)
        return;
    // The body standing at rest, in metres: wounds are placed on it by their bone's frame.
    m_restBones.resize(BoneCount);
    for (int b = 0; b < BoneCount; ++b)
        m_restBones[size_t(b)] = glm::translate(glm::mat4(1.0f), m_rig->restJoint(b));
    restHair(skin, m_restBones); // the hair's guide bones (if any) with the head
    redline::Bounds bounds;
    redline::skinVertices(skin, m_restBones, m_rest, bounds);

    struct Spot {
        glm::vec3 c, n;
        float stain, hole, bruise, burn;
        bool wraps;
        int bone;
    };
    std::vector<Spot> spots;
    for (const Wound& w : p.wounds.wounds) {
        Spot s{};
        s.c = m_rig->restJoint(w.bone) + w.local;
        s.n = glm::length(w.localNormal) > 1e-4f ? glm::normalize(w.localNormal) : glm::vec3(0, 0, 1);
        s.bone = w.bone;
        const float shed = w.shed + (w.kind == WoundKind::Severed ? 300.0f : 0.0f);
        s.stain = 0.016f + 0.17f * std::min(1.2f, std::sqrt(std::max(0.0f, shed) / 600.0f));
        s.wraps = shed > 150.0f || w.kind == WoundKind::Crushed;
        switch (w.kind) {
        case WoundKind::Bruise:
        case WoundKind::Fracture:
            s.stain = 0.0f;
            s.bruise = std::max(0.04f, w.size);
            break;
        case WoundKind::Burn:
            s.stain = 0.0f;
            s.burn = w.size;
            break;
        case WoundKind::Crushed:
            s.stain = 0.24f;
            s.hole = 0.09f;
            break;
        case WoundKind::Severed:
            s.stain = std::max(s.stain, 0.12f);
            s.hole = w.size * 1.2f;
            break;
        case WoundKind::Cut:
            s.hole = std::max(0.018f, w.size * 0.6f);
            break;
        default:
            s.hole = std::max(0.014f, w.size * 1.6f);
            break;
        }
        spots.push_back(s);
        if (w.kind == WoundKind::Through) {
            // The exit: bigger and more ragged.
            Spot e = s;
            e.c = m_rig->restJoint(w.bone) + w.exitLocal;
            e.n = glm::length(w.exitNormal) > 1e-4f ? glm::normalize(w.exitNormal) : -s.n;
            e.hole = std::max(0.022f, w.size * 3.0f);
            e.stain = s.stain * 1.15f;
            spots.push_back(e);
        }
    }
    for (size_t i = 0; i < n && i < m_rest.size(); ++i) {
        const glm::vec3 v = m_rest[i].position;
        const glm::vec3 vn = m_rest[i].normal;
        float blood = 0.0f, hole = 0.0f, bruise = 0.0f;
        for (const Spot& s : spots) {
            glm::vec3 d = v - s.c;
            const float plain = glm::length(d);
            if (plain > 0.45f)
                continue;
            const float facing = smooth(-0.35f, 0.35f, glm::dot(vn, s.n));
            if (s.stain > 0.0f) {
                if (d.y < 0.0f)
                    d.y *= 0.38f; // it runs down
                const float wobble = 0.85f + 0.3f * hash01(uint32_t(i) * 7u + uint32_t(s.bone));
                const float r = s.stain * wobble;
                const float k = smooth(r, r * 0.45f, glm::length(d)) * (s.wraps ? std::max(facing, 0.7f) : facing);
                blood = std::max(blood, k);
            }
            if (s.hole > 0.0f)
                hole = std::max(hole, smooth(s.hole, s.hole * 0.45f, plain) * facing);
            if (s.bruise > 0.0f)
                bruise = std::max(bruise, smooth(s.bruise * 1.4f, s.bruise * 0.4f, plain) * 0.8f);
            if (s.burn > 0.0f)
                bruise = std::max(bruise, -smooth(s.burn * 1.3f, s.burn * 0.5f, plain) * facing); // negative: a burn
        }
        soak.blood[i] = blood;
        soak.hole[i] = hole;
        soak.bruise[i] = bruise;
    }
}

uint32_t BodyGore::cutKey(const Pedestrian& p)
{
    if (!dismemberment())
        return 0;
    return uint32_t(p.wounds.severed) | (p.wounds.headCrushed ? 0x8000u : 0u);
}

const redline::SkinnedMeshData& BodyGore::skinFor(const Pedestrian& p, const redline::SkinnedMeshData& base, bool detailed,
                                                  const ClothBones* cloth)
{
    Entry& e = m_people[p.id];
    e.seen = true;
    e.unseen = 0;
    const uint32_t key = cutKey(p);
    if (key == 0)
        return base;
    Cut& cut = e.cut[detailed ? 1 : 0];
    if (cut.key != key) {
        cut.key = key;
        cutBody(p, base, cloth, cut.skin);
    }
    return cut.skin;
}

std::vector<uint8_t> BodyGore::coreBones(const redline::SkinnedMeshData& skin, const ClothBones* cloth)
{
    const size_t count = std::max<size_t>(256, skin.inverseBind.size());
    std::vector<uint8_t> core(count, uint8_t(Head));
    for (size_t b = 0; b < size_t(redline::anim::kSkeletonBones) && b < count; ++b)
        core[b] = uint8_t(redline::anim::coreBoneOf(int(b)));
    // Moving-clothes bones sit past the hair guides; each is a copy of a body
    // bone turned about its guide, so it travels with that body bone. Left as
    // "head", a jacket cuff or jeans hem stayed joined to the body while the
    // limb flew off and stretched into a long tube between the two.
    if (cloth)
        for (const ClothBones::Bone& b : cloth->bones)
            if (b.index < count)
                core[b.index] = uint8_t(b.base < redline::anim::kSkeletonBones ? redline::anim::coreBoneOf(b.base) : int(Head));
    return core;
}

void BodyGore::cutBody(const Pedestrian& p, const redline::SkinnedMeshData& base, const ClothBones* cloth,
                       redline::SkinnedMeshData& out)
{
    out = base;
    const size_t n = out.bindPose.vertices.size();
    const std::vector<uint8_t> core = coreBones(out, cloth);
    auto below = [&](int skinBone, int ancestor) {
        for (int b = core[size_t(skinBone)]; b >= 0; b = damage::parentBone(b))
            if (b == ancestor)
                return true;
        return false;
    };
    if (cloth && p.wounds.severed) {
        // Once a limb is off the clothes stop swinging: each cloth bone turns
        // about a guide riding on one bone while copying another, and with the
        // two on different sides of the cut a sleeve would swing about a pivot
        // a metre away. So every loose vertex rides its body bones again.
        std::vector<int> baseOf(256, -1);
        for (const ClothBones::Bone& b : cloth->bones)
            if (b.index < 256)
                baseOf[b.index] = b.base;
        for (redline::SkinWeights& w : out.weights)
            for (uint8_t& bone : w.bone)
                if (baseOf[bone] >= 0)
                    bone = uint8_t(baseOf[bone]);
    }
    std::vector<uint32_t> side(n, 0); // bit per severed bone: the vertex went with the piece
    for (int b = 1; b < BoneCount; ++b) {
        if (!p.wounds.isSevered(b))
            continue;
        for (size_t i = 0; i < n; ++i) {
            redline::SkinWeights& w = out.weights[i];
            float on = 0.0f;
            for (int k = 0; k < 4; ++k)
                if (w.weight[size_t(k)] > 0.0f && below(w.bone[size_t(k)], b))
                    on += w.weight[size_t(k)];
            const bool piece = on >= 0.5f;
            if (piece)
                side[i] |= 1u << b;
            // Each vertex follows only its own side of the cut.
            float sum = 0.0f;
            for (int k = 0; k < 4; ++k) {
                if (below(w.bone[size_t(k)], b) != piece)
                    w.weight[size_t(k)] = 0.0f;
                sum += w.weight[size_t(k)];
            }
            if (sum <= 1e-5f) {
                w.bone = {uint8_t(piece ? b : damage::parentBone(b)), 0, 0, 0};
                w.weight = {1.0f, 0.0f, 0.0f, 0.0f};
            } else {
                for (float& x : w.weight)
                    x /= sum;
            }
        }
    }
    if (p.wounds.severed) {
        // Triangles that spanned the cut go (the stump caps cover the ends).
        std::vector<uint32_t> kept;
        kept.reserve(out.bindPose.indices.size());
        const auto& idx = out.bindPose.indices;
        for (size_t t = 0; t + 2 < idx.size(); t += 3)
            if (side[idx[t]] == side[idx[t + 1]] && side[idx[t]] == side[idx[t + 2]])
                kept.insert(kept.end(), {idx[t], idx[t + 1], idx[t + 2]});
        out.bindPose.indices.swap(kept);
    }
    if (p.wounds.headCrushed && !p.wounds.detached(Head)) {
        // The skull caved in: flattened, spread and broken up, all blood.
        const glm::mat4 toBone = out.inverseBind[Head];
        const glm::mat4 fromBone = glm::inverse(toBone);
        const glm::vec3 centre{0.0f, 0.12f, 0.03f};
        for (size_t i = 0; i < n; ++i) {
            const float wh = weightOn(out.weights[i], Head);
            if (wh < 0.2f)
                continue;
            redline::Vertex& v = out.bindPose.vertices[i];
            const glm::vec3 q = glm::vec3(toBone * glm::vec4(v.position, 1.0f));
            glm::vec3 r = q - centre;
            if (r.y > -0.06f) {
                const float top = smooth(-0.06f, 0.08f, r.y);
                r.y = -0.06f + (r.y + 0.06f) * (1.0f - 0.62f * top);
                r.x *= 1.0f + 0.2f * top;
                r.z *= 1.0f + 0.14f * top;
                const uint32_t h = uint32_t(i) * 2654435761u;
                r += glm::vec3(hash01(h) - 0.5f, hash01(h + 1u) - 0.5f, hash01(h + 2u) - 0.5f) * (0.026f * top);
                const float pulp = hash01(h + 3u);
                const glm::vec3 col = pulp > 0.82f ? glm::vec3(0.62f, 0.42f, 0.40f)
                                    : pulp > 0.7f  ? glm::vec3(0.78f, 0.74f, 0.66f)
                                                   : glm::vec3(0.36f, 0.02f, 0.025f);
                v.color = glm::mix(v.color, col, std::min(1.0f, top * 1.4f) * wh);
                if (top * wh > 0.4f && !isHair(v.material)) {
                    v.material = float(redline::Material::Blood);
                    v.uv = glm::vec2(0.0f);
                }
            }
            const glm::vec3 moved = centre + r - glm::vec3(0.0f, 0.03f, 0.0f) * wh;
            v.position = glm::vec3(fromBone * glm::vec4(glm::mix(q, moved, wh), 1.0f));
        }
    }
}

void BodyGore::paint(const Pedestrian& p, const HumanoidRig& rig, const redline::SkinnedMeshData& skin, bool detailed,
                     const glm::vec3& anchor, float ground, std::vector<redline::Vertex>& vertices)
{
    m_rig = &rig;
    if (!p.wounds.hurt() || !bloodShown())
        return;
    Entry& e = m_people[p.id];
    e.seen = true;
    e.unseen = 0;
    Soak& soak = e.soak[detailed ? 1 : 0];
    const uint64_t st = stamp(p);
    if (soak.stamp != st || soak.blood.size() != skin.bindPose.vertices.size()) {
        build(p, skin, soak);
        soak.stamp = st;
    }
    const bool lying = p.state == Pedestrian::State::Down || p.state == Pedestrian::State::Ragdoll;
    const float pooled = lying ? std::clamp((p.wounds.bloodLost() - 250.0f) / 1400.0f, 0.0f, 1.0f) : 0.0f;
    const float amount = goreLevel() == GoreLevel::Reduced ? 0.7f : 1.0f;
    const glm::vec3 fresh{0.33f, 0.01f, 0.014f}, dried{0.17f, 0.026f, 0.022f};
    const glm::vec3 bloodCol = soak.fresh ? fresh : dried;
    const size_t n = std::min(vertices.size(), soak.blood.size());
    for (size_t i = 0; i < n; ++i) {
        redline::Vertex& v = vertices[i];
        float b = soak.blood[i] * amount;
        if (pooled > 0.0f) {
            // Lying in it: the underside soaks up the pool.
            const float y = v.position.y + anchor.y - ground;
            b = std::max(b, smooth(0.1f, 0.025f, y) * pooled * 0.95f);
        }
        const float h = soak.hole[i];
        const float br = soak.bruise[i];
        if (b <= 0.002f && h <= 0.002f && std::abs(br) <= 0.002f)
            continue;
        glm::vec3 c = v.color;
        if (br > 0.0f)
            c = glm::mix(c, glm::vec3(0.32f, 0.14f, 0.22f) * c * 1.6f, br * 0.6f);
        else if (br < 0.0f)
            c = glm::mix(c, glm::vec3(0.07f, 0.045f, 0.035f), -br * 0.85f);
        c = glm::mix(c, bloodCol, b * 0.94f);
        c = glm::mix(c, glm::vec3(0.07f, 0.0f, 0.004f), h);
        v.color = c;
        if (!isHair(v.material) && (b > 0.6f || h > 0.5f)) {
            v.material = float(redline::Material::Blood); // soaked through: glossy while wet
            v.uv.x = soak.fresh ? 0.0f : 0.85f;
        }
    }
}

void BodyGore::endFrame()
{
    for (auto it = m_people.begin(); it != m_people.end();) {
        Entry& e = it->second;
        if (!e.seen && ++e.unseen > 600) {
            it = m_people.erase(it);
            continue;
        }
        e.seen = false;
        ++it;
    }
}

} // namespace sandbox::gore
