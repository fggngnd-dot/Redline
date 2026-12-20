#include "Tattoos.h"

#include <redline/Textures.h>
#include <redline/anim/Skeleton.h>
#include <redline/physics/Humanoid.h>

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_inverse.hpp>

#include <algorithm>
#include <cmath>

namespace sandbox {

using redline::physics::Bone;

namespace {

constexpr int kBandDesign = 6; // "Barbed wire band"
constexpr float kAtlas = 2048.0f, kCellW = 512.0f, kCellH = 640.0f;
constexpr float kBandY0 = 1408.0f, kBandH = 448.0f, kBandPeriod = 1024.0f;
constexpr float kPi = 3.14159265f;

// The bind pose is in the base mesh's units (decimetres for MakeHuman bodies);
// the inverse binds scale it to metres. Everything here works in metres.
float unitsToMetres(const redline::SkinnedMeshData& skin)
{
    if (skin.inverseBind.empty())
        return 1.0f;
    const float s = glm::length(glm::vec3(skin.inverseBind[0][0]));
    return s > 1e-6f ? s : 1.0f;
}

glm::vec3 jointOf(const redline::SkinnedMeshData& skin, int bone)
{
    if (bone < 0 || bone >= int(skin.inverseBind.size()))
        return glm::vec3(0.0f);
    return glm::vec3(glm::inverse(skin.inverseBind[size_t(bone)])[3]) * unitsToMetres(skin);
}

float weightOn(const redline::SkinWeights& w, int bone)
{
    float s = 0.0f;
    for (int k = 0; k < 4; ++k)
        if (w.bone[size_t(k)] == bone)
            s += w.weight[size_t(k)];
    return s;
}

bool isSkin(const redline::Vertex& v) { return int(v.material + 0.5f) == int(redline::Material::Skin); }

// The body's own directions at rest (metres, model space): up, its right and
// forward (where the eyes look).
struct Frame {
    glm::vec3 up{0, 1, 0}, right{1, 0, 0}, forward{0, 0, 1};
    glm::vec3 eyeL{0.0f}, eyeR{0.0f};
    bool eyes = false;
};

Frame bodyFrame(const redline::SkinnedMeshData& skin)
{
    Frame f;
    const glm::vec3 pelvis = jointOf(skin, Bone::Pelvis), head = jointOf(skin, Bone::Head);
    const glm::vec3 armL = jointOf(skin, Bone::UpperArmL), armR = jointOf(skin, Bone::UpperArmR);
    if (glm::length(head - pelvis) > 1e-4f)
        f.up = glm::normalize(head - pelvis);
    glm::vec3 r = armR - armL;
    r -= f.up * glm::dot(r, f.up);
    if (glm::length(r) > 1e-4f)
        f.right = glm::normalize(r);
    f.forward = glm::cross(f.up, f.right); // facing -z with +x on the right: forward = up x right
    // The eyes say which way is really forward.
    glm::vec3 sumL(0.0f), sumR(0.0f);
    int nL = 0, nR = 0;
    const float m = unitsToMetres(skin);
    for (const redline::Vertex& v : skin.bindPose.vertices) {
        if (int(v.material + 0.5f) != int(redline::Material::Eye))
            continue;
        if (glm::dot(v.position * m - head, f.right) < 0.0f)
            sumL += v.position * m, ++nL;
        else
            sumR += v.position * m, ++nR;
    }
    if (nL > 0 && nR > 0) {
        f.eyes = true;
        f.eyeL = sumL / float(nL);
        f.eyeR = sumR / float(nR);
        if (glm::dot((f.eyeL + f.eyeR) * 0.5f - head, f.forward) < 0.0f)
            f.forward = -f.forward;
    }
    return f;
}

glm::vec3 perpTo(glm::vec3 v, glm::vec3 axis)
{
    v -= axis * glm::dot(v, axis);
    const float l = glm::length(v);
    return l > 1e-5f ? v / l : glm::vec3(0.0f);
}

// How a spot is laid out on the body.
struct Placement {
    glm::vec3 origin{0.0f}, direction{0.0f}; // a ray from inside the body out through the spot
    glm::vec3 upHint{0.0f, 1.0f, 0.0f};      // the design's up
    float width = 0.08f, height = 0.1f;      // metres
    bool limb = false;                        // unrolled round the limb axis (a..b)
    glm::vec3 a{0.0f}, b{0.0f};
    std::vector<int> bones;                   // limb: only vertices moved mostly by these
};

Placement placeFor(const redline::SkinnedMeshData& skin, const Frame& f, body::BodySpot spot)
{
    using S = body::BodySpot;
    Placement p;
    const int detail = skin.firstDetailBone;
    const glm::vec3 head = jointOf(skin, Bone::Head), chest = jointOf(skin, Bone::Chest);
    const glm::vec3 armL = jointOf(skin, Bone::UpperArmL), armR = jointOf(skin, Bone::UpperArmR);
    const glm::vec3 shoulders = (armL + armR) * 0.5f;
    const float shoulderY = glm::dot(shoulders, f.up);
    // Mid-chest under the shoulders, at the chest joint's depth.
    const glm::vec3 core = chest + f.up * (shoulderY - glm::dot(chest, f.up));
    p.upHint = f.up;
    switch (spot) {
    case S::Face: {
        // High on the left cheekbone, under the eye (the classic small one).
        const glm::vec3 eye = f.eyes ? f.eyeL : head + f.up * 0.1f - f.right * 0.03f + f.forward * 0.08f;
        const glm::vec3 inside = (f.eyes ? (f.eyeL + f.eyeR) * 0.5f : eye) - f.forward * 0.06f;
        const glm::vec3 target = eye - f.up * 0.026f - f.right * 0.006f;
        p.origin = inside;
        p.direction = glm::normalize(target - inside);
        p.width = 0.02f, p.height = 0.025f;
        break;
    }
    case S::Neck: {
        const glm::vec3 neck = detail >= 0 ? jointOf(skin, detail + redline::anim::Neck) : head;
        const glm::vec3 c = (neck + head) * 0.5f;
        p.origin = c;
        p.direction = glm::normalize(f.right * 1.0f - f.forward * 0.15f);
        p.width = 0.052f, p.height = 0.065f;
        break;
    }
    case S::Chest:
        // Over the left pec.
        p.origin = core - f.up * 0.1f - f.right * 0.085f - f.forward * 0.05f;
        p.direction = glm::normalize(f.forward + -f.right * 0.12f);
        p.width = 0.135f, p.height = 0.17f;
        break;
    case S::Back:
        p.origin = core - f.up * 0.13f + f.forward * 0.03f;
        p.direction = -f.forward;
        p.width = 0.19f, p.height = 0.24f;
        break;
    case S::LeftArm:
    case S::RightArm: {
        const bool right = spot == S::RightArm;
        p.limb = true;
        p.a = right ? armR : armL;
        p.b = jointOf(skin, right ? Bone::ForeArmR : Bone::ForeArmL);
        p.bones = {right ? int(Bone::UpperArmR) : int(Bone::UpperArmL)};
        const glm::vec3 axis = glm::normalize(p.b - p.a);
        p.origin = glm::mix(p.a, p.b, 0.5f);
        glm::vec3 out = perpTo((right ? f.right : -f.right) + f.forward * 0.25f, axis);
        if (glm::length(out) < 0.5f)
            out = perpTo(f.forward, axis);
        p.direction = out;
        p.width = 0.095f, p.height = 0.12f;
        break;
    }
    case S::LeftLeg:
    case S::RightLeg: {
        const bool right = spot == S::RightLeg;
        p.limb = true;
        p.a = jointOf(skin, right ? Bone::ShinR : Bone::ShinL);
        p.b = jointOf(skin, right ? Bone::FootR : Bone::FootL);
        p.bones = {right ? int(Bone::ShinR) : int(Bone::ShinL)};
        const glm::vec3 axis = glm::normalize(p.b - p.a);
        p.origin = glm::mix(p.a, p.b, 0.36f);
        p.direction = perpTo((right ? f.right : -f.right) - f.forward * 0.3f, axis);
        p.width = 0.085f, p.height = 0.106f;
        break;
    }
    case S::LeftHand:
    case S::RightHand: {
        const bool right = spot == S::RightHand;
        if (detail < 0)
            break;
        const int hand = detail + (right ? redline::anim::HandR : redline::anim::HandL);
        const glm::vec3 h = jointOf(skin, hand);
        const glm::vec3 mid = jointOf(skin, detail + (right ? redline::anim::MiddleR1 : redline::anim::MiddleL1));
        const glm::vec3 thumb = jointOf(skin, detail + (right ? redline::anim::ThumbR1 : redline::anim::ThumbL1));
        const glm::vec3 axis = glm::normalize(mid - h);
        glm::vec3 back = glm::cross(axis, thumb - h);
        if (!right)
            back = -back;
        back = perpTo(back, axis);
        p.origin = glm::mix(h, mid, 0.5f);
        p.direction = back;
        p.upHint = -axis; // reads with the fingers pointing down
        p.width = 0.045f, p.height = 0.056f;
        break;
    }
    default:
        break;
    }
    return p;
}

struct Local {
    bool ok = false;
    float lu = 0.0f, lv = 0.0f;
    float angle = 0.0f; // limbs: radians round the axis from the centre line
};

} // namespace

int tattooLayer(redline::TextureLibrary& lib)
{
    redline::TextureLayerDesc d;
    d.name = "character_tattoos";
    d.albedo = redline::assetPath("characters/tattoos/tattoos_albedo.jpg");
    d.normal = redline::assetPath("characters/tattoos/tattoos_normal.jpg");
    d.arm = redline::assetPath("characters/tattoos/tattoos_arm.jpg");
    d.tileMetres = 1.0f;
    d.normalStrength = 0.0f;
    d.roughness = 1.0f;
    d.flatColor = glm::vec3(0.1f);
    d.flatRoughness = 0.45f;
    return lib.add(d);
}

glm::vec2 tattooAtlasUV(int design, float lu, float lv)
{
    // Image rows run down from the top; texture v runs the same way.
    if (design == kBandDesign) {
        const float y = kBandY0 + (1.0f - lv) * kBandH;
        return {lu * (kBandPeriod / kAtlas), y / kAtlas};
    }
    const int cell = design > kBandDesign ? design - 1 : design;
    const int col = std::clamp(cell, 0, 7) % 4, row = std::clamp(cell, 0, 7) / 4;
    const float x = float(col) * kCellW + lu * kCellW;
    const float y = float(row) * kCellH + (1.0f - lv) * kCellH;
    return {x / kAtlas, y / kAtlas};
}

TattooMesh buildTattoos(const redline::SkinnedMeshData& skin, const std::vector<body::Tattoo>& tattoos, int layer)
{
    TattooMesh out;
    out.worn = tattoos;
    const auto& verts = skin.bindPose.vertices;
    const auto& idx = skin.bindPose.indices;
    if (tattoos.empty() || verts.empty() || layer < 0 || skin.inverseBind.size() < size_t(redline::physics::BoneCount))
        return out;
    const Frame frame = bodyFrame(skin);
    const int designs = int(body::tattooDesigns().size());
    const float unit = unitsToMetres(skin);
    std::vector<glm::vec3> at(verts.size());
    for (size_t i = 0; i < verts.size(); ++i)
        at[i] = verts[i].position * unit;
    for (const body::Tattoo& tat : tattoos) {
        const Placement pl = placeFor(skin, frame, tat.spot);
        if (glm::length(pl.direction) < 0.5f)
            continue;
        const int design = std::clamp(tat.design, 0, designs - 1);
        // The spot's centre: the outermost skin along the ray (the surface, not the inside of the mouth).
        int centre = -1;
        float best = -1e9f;
        for (size_t i = 0; i < verts.size(); ++i) {
            if (!isSkin(verts[i]))
                continue;
            const glm::vec3 d = at[i] - pl.origin;
            const float t = glm::dot(d, pl.direction);
            if (t <= 0.0f || t > 0.4f)
                continue;
            if (glm::length(d - pl.direction * t) > 0.012f)
                continue;
            if (!pl.bones.empty()) {
                float w = 0.0f;
                for (int b : pl.bones)
                    w += weightOn(skin.weights[i], b);
                if (w < 0.3f)
                    continue;
            }
            if (t > best)
                best = t, centre = int(i);
        }
        if (centre < 0)
            continue;
        const glm::vec3 c = at[size_t(centre)];
        // The skin's facing round the centre.
        glm::vec3 n(0.0f);
        for (size_t i = 0; i < verts.size(); ++i)
            if (isSkin(verts[i]) && glm::dot(at[i] - c, at[i] - c) < 0.02f * 0.02f)
                n += verts[i].normal;
        n = glm::length(n) > 1e-5f ? glm::normalize(n) : pl.direction;

        // Where each skin vertex falls on the design.
        const bool band = design == kBandDesign;
        std::vector<Local> loc(verts.size());
        glm::vec3 axis(0.0f), tx(0.0f), ty(0.0f), radial(0.0f);
        float sc = 0.0f, radius = 0.05f;
        int repeats = 1;
        float bandH = std::min(pl.height * 0.38f, 0.04f);
        if (pl.limb) {
            axis = glm::normalize(pl.b - pl.a);
            sc = glm::dot(c - pl.a, axis);
            radial = perpTo(c - pl.a, axis);
            radius = std::max(0.02f, glm::length((c - pl.a) - axis * sc));
            tx = glm::cross(-axis, radial); // the design's right as you look at it
            // The band goes right round: a whole number of wire periods.
            const float period = bandH * (kBandPeriod / kBandH);
            repeats = std::max(1, int(std::lround(2.0f * kPi * radius / period)));
        } else {
            ty = perpTo(pl.upHint, n);
            if (glm::length(ty) < 0.5f)
                ty = perpTo(frame.forward, n);
            tx = glm::cross(ty, n);
        }
        const float w = band && !pl.limb ? pl.width * 1.6f : pl.width;
        const float h = band ? bandH : pl.height;
        for (size_t i = 0; i < verts.size(); ++i) {
            const redline::Vertex& v = verts[i];
            if (!isSkin(v))
                continue;
            const glm::vec3 d = at[i] - c;
            if (glm::dot(d, d) > (pl.limb && band ? 0.25f : std::max(w, h) * std::max(w, h)) * 1.0f)
                continue;
            Local& L = loc[i];
            if (pl.limb) {
                float wsum = 0.0f;
                for (int b : pl.bones)
                    wsum += weightOn(skin.weights[i], b);
                if (wsum < 0.25f)
                    continue;
                const float s = glm::dot(at[i] - pl.a, axis);
                const glm::vec3 q = (at[i] - pl.a) - axis * s;
                const float ang = std::atan2(glm::dot(q, tx), glm::dot(q, radial));
                L.angle = ang;
                L.lv = 0.5f + (sc - s) / h; // up = toward the joint above
                L.lu = band ? 0.0f : 0.5f + ang * radius / w;
                if (!band && std::abs(ang) > 2.2f)
                    continue;
            } else {
                if (glm::dot(v.normal, n) < 0.15f)
                    continue;
                L.lu = 0.5f + glm::dot(d, tx) / w;
                L.lv = 0.5f + glm::dot(d, ty) / h;
            }
            // A little past the design at most: the atlas keeps a blank margin round every cell.
            L.ok = L.lv > -0.04f && L.lv < 1.04f && (band || (L.lu > -0.04f && L.lu < 1.04f));
        }
        const size_t before = out.mesh.vertices.size();
        for (size_t t = 0; t + 2 < idx.size(); t += 3) {
            const uint32_t tri[3] = {idx[t], idx[t + 1], idx[t + 2]};
            if (!loc[tri[0]].ok || !loc[tri[1]].ok || !loc[tri[2]].ok)
                continue;
            // Wholly outside the design: nothing to draw.
            bool any = false;
            for (uint32_t k : tri)
                any = any || (loc[k].lv > 0.0f && loc[k].lv < 1.0f && (band || (loc[k].lu > 0.0f && loc[k].lu < 1.0f)));
            if (!any)
                continue;
            float ang[3] = {loc[tri[0]].angle, loc[tri[1]].angle, loc[tri[2]].angle};
            if (band && pl.limb) {
                // Round the back of the limb the angle wraps: keep the triangle in one piece.
                const float lo = std::min({ang[0], ang[1], ang[2]}), hi = std::max({ang[0], ang[1], ang[2]});
                if (hi - lo > kPi)
                    for (float& a : ang)
                        if (a < 0.0f)
                            a += 2.0f * kPi;
            }
            for (int k = 0; k < 3; ++k) {
                const Local& L = loc[tri[k]];
                float lu = L.lu;
                if (band)
                    lu = pl.limb ? ang[k] / (2.0f * kPi) * float(repeats) + 0.25f : L.lu * (w / (h * kBandPeriod / kBandH));
                redline::Vertex v = verts[tri[k]];
                v.material = float(redline::Material::Decal);
                v.color = glm::vec3(1.0f);
                v.uv = tattooAtlasUV(design, lu, L.lv);
                v.layer = float(layer);
                out.mesh.vertices.push_back(v);
                out.mesh.indices.push_back(uint32_t(out.mesh.vertices.size() - 1));
                out.source.push_back(tri[k]);
            }
        }
        if (out.mesh.vertices.size() > before)
            ++out.tattoos;
    }
    for (const redline::Vertex& v : out.mesh.vertices)
        out.mesh.bounds.include(v.position);
    return out;
}

redline::Bounds poseTattoos(TattooMesh& t, const std::vector<redline::Vertex>& skinned)
{
    redline::Bounds b;
    for (size_t i = 0; i < t.mesh.vertices.size(); ++i) {
        const uint32_t s = t.source[i];
        if (s >= skinned.size())
            continue;
        const redline::Vertex& src = skinned[s];
        redline::Vertex& v = t.mesh.vertices[i];
        v.normal = src.normal;
        v.position = src.position + src.normal * 0.0006f; // a hair above the skin
        // The ink is as wet as the skin it's in (always marked as a character's, so it's lit as skin).
        const float wet = redline::ownWetness(src.material);
        v.material = redline::withOwnWetness(float(redline::Material::Decal), std::max(wet, 0.0f));
        b.include(v.position);
    }
    return b;
}

} // namespace sandbox
