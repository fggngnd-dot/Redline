#include "looks/JewelryRig.h"

#include <redline/anim/Skeleton.h>
#include <redline/physics/Humanoid.h>

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_inverse.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/mat3x3.hpp>
#include <glm/mat4x4.hpp>

#include <algorithm>
#include <array>
#include <unordered_map>
#include <cmath>

namespace sandbox {

using redline::physics::Bone;
using body::JewelMetal;
using body::JewelPiece;

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kStep = 1.0f / 120.0f; // physics substep (seconds)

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

int materialOf(const redline::Vertex& v) { return int(v.material + 0.5f); }
bool isSkin(const redline::Vertex& v) { return materialOf(v) == int(redline::Material::Skin); }
// What a chain can rest on: skin and clothes (not hair, eyes or painted-on marks).
bool isSurface(const redline::Vertex& v)
{
    using M = redline::Material;
    const int m = materialOf(v);
    return m != int(M::Strands) && m != int(M::Hair) && m != int(M::Eye) && m != int(M::Decal) && m != int(M::Blood);
}

glm::vec3 perpTo(glm::vec3 v, glm::vec3 axis)
{
    v -= axis * glm::dot(v, axis);
    const float l = glm::length(v);
    return l > 1e-6f ? v / l : glm::vec3(0.0f);
}

glm::vec3 safeNormal(glm::vec3 v, glm::vec3 fallback)
{
    const float l = glm::length(v);
    return l > 1e-6f ? v / l : fallback;
}

// Any unit vector at right angles to n.
glm::vec3 anyPerp(glm::vec3 n)
{
    const glm::vec3 a = std::fabs(n.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
    return glm::normalize(glm::cross(n, a));
}

struct Frame {
    glm::vec3 up{0, 1, 0}, right{1, 0, 0}, forward{0, 0, 1};
    glm::vec3 eyeL{0.0f}, eyeR{0.0f}, eyeMid{0.0f};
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
    f.forward = glm::cross(f.up, f.right);
    glm::vec3 sumL(0.0f), sumR(0.0f);
    int nL = 0, nR = 0;
    const float m = unitsToMetres(skin);
    for (const redline::Vertex& v : skin.bindPose.vertices) {
        if (materialOf(v) != int(redline::Material::Eye))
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
    } else {
        f.eyeL = head + f.up * 0.1f - f.right * 0.032f + f.forward * 0.085f;
        f.eyeR = head + f.up * 0.1f + f.right * 0.032f + f.forward * 0.085f;
    }
    f.eyeMid = (f.eyeL + f.eyeR) * 0.5f;
    return f;
}

// The model space a bone puts its bind-pose vertices in this frame (bind units in, metres out).
glm::mat4 paletteOf(const redline::SkinnedMeshData& skin, const std::vector<glm::mat4>& boneMatrices, int bone)
{
    if (bone < 0 || bone >= int(boneMatrices.size()) || bone >= int(skin.inverseBind.size()))
        return glm::mat4(1.0f);
    return boneMatrices[size_t(bone)] * skin.inverseBind[size_t(bone)];
}
glm::vec3 placePoint(const glm::mat4& pal, glm::vec3 bindMetres, float unit)
{
    return glm::vec3(pal * glm::vec4(bindMetres / unit, 1.0f));
}
glm::vec3 placeDir(const glm::mat4& pal, glm::vec3 bindDir)
{
    return safeNormal(glm::mat3(pal) * bindDir, bindDir);
}

// --- Looks ----------------------------------------------------------------------------------

glm::vec3 metalTint(JewelMetal m)
{
    switch (m) {
    case JewelMetal::Gold: return {1.0f, 0.79f, 0.40f};
    case JewelMetal::Silver: return {0.93f, 0.93f, 0.94f};
    default: return {0.15f, 0.15f, 0.16f};
    }
}
float metalRough(JewelMetal m)
{
    switch (m) {
    case JewelMetal::Gold: return 0.17f;
    case JewelMetal::Silver: return 0.2f;
    default: return 0.42f;
    }
}

struct Paint {
    glm::vec3 colour{1.0f};
    redline::Material material = redline::Material::Metal;
    float u = 0.2f;
};
Paint metalPaint(JewelMetal m) { return {metalTint(m), redline::Material::Metal, metalRough(m)}; }

void pushVertex(redline::MeshData& mesh, glm::vec3 p, glm::vec3 n, const Paint& paint)
{
    redline::Vertex v;
    v.position = p;
    v.normal = n;
    v.color = paint.colour;
    v.material = float(paint.material);
    v.uv = glm::vec2(paint.u, 0.0f);
    v.layer = -1.0f;
    mesh.vertices.push_back(v);
}

// A grid of rows x cols vertices already pushed from `base`, wrapping round in cols (and in rows if `wrapRows`).
void gridIndices(redline::MeshData& mesh, uint32_t base, int rows, int cols, bool wrapRows)
{
    const int rowEnd = wrapRows ? rows : rows - 1;
    for (int i = 0; i < rowEnd; ++i)
        for (int j = 0; j < cols; ++j) {
            const uint32_t a = base + uint32_t(i * cols + j);
            const uint32_t b = base + uint32_t(i * cols + (j + 1) % cols);
            const uint32_t c = base + uint32_t(((i + 1) % rows) * cols + j);
            const uint32_t d = base + uint32_t(((i + 1) % rows) * cols + (j + 1) % cols);
            mesh.indices.insert(mesh.indices.end(), {a, c, b, b, c, d});
        }
}

// A ring of wire: centre c, lying in the plane at right angles to `normal`,
// `along` its long way (stretched to `halfLong` x `halfWide`), wire `wire`
// thick (flattened to `flat` of that across the plane: ground-flat Cuban links).
void addRing(redline::MeshData& mesh, glm::vec3 c, glm::vec3 normal, glm::vec3 along, float halfLong, float halfWide, float wire,
             float flat, int segs, int sides, const Paint& paint)
{
    normal = safeNormal(normal, glm::vec3(0, 1, 0));
    along = perpTo(along, normal);
    if (glm::length(along) < 0.5f)
        along = anyPerp(normal);
    const glm::vec3 side = glm::cross(normal, along);
    const uint32_t base = uint32_t(mesh.vertices.size());
    for (int i = 0; i < segs; ++i) {
        const float u = 2.0f * kPi * float(i) / float(segs);
        const glm::vec3 path = c + along * (halfLong * std::cos(u)) + side * (halfWide * std::sin(u));
        // Outward in the plane: the ellipse's normal.
        const glm::vec3 out = safeNormal(along * (std::cos(u) / halfLong) + side * (std::sin(u) / halfWide), along);
        for (int j = 0; j < sides; ++j) {
            const float v = 2.0f * kPi * float(j) / float(sides);
            const glm::vec3 p = path + out * (wire * std::cos(v)) + normal * (wire * flat * std::sin(v));
            const glm::vec3 n = safeNormal(out * std::cos(v) + normal * (std::sin(v) / std::max(flat, 0.2f)), out);
            pushVertex(mesh, p, n, paint);
        }
    }
    gridIndices(mesh, base, segs, sides, true);
}

void addBall(redline::MeshData& mesh, glm::vec3 c, float r, const Paint& paint, int segs = 8, int rings = 5)
{
    const uint32_t base = uint32_t(mesh.vertices.size());
    for (int i = 0; i <= rings; ++i) {
        const float t = kPi * float(i) / float(rings);
        for (int j = 0; j < segs; ++j) {
            const float u = 2.0f * kPi * float(j) / float(segs);
            const glm::vec3 n(std::sin(t) * std::cos(u), std::cos(t), std::sin(t) * std::sin(u));
            pushVertex(mesh, c + n * r, n, paint);
        }
    }
    gridIndices(mesh, base, rings + 1, segs, false);
}

// A short round bar from a to b (open ends: always capped by what it joins), or a disc-topped cylinder.
void addCylinder(redline::MeshData& mesh, glm::vec3 a, glm::vec3 b, float r, int segs, bool caps, const Paint& paint)
{
    const glm::vec3 axis = safeNormal(b - a, glm::vec3(0, 1, 0));
    const glm::vec3 s = anyPerp(axis), t = glm::cross(axis, s);
    uint32_t base = uint32_t(mesh.vertices.size());
    for (int e = 0; e < 2; ++e)
        for (int j = 0; j < segs; ++j) {
            const float u = 2.0f * kPi * float(j) / float(segs);
            const glm::vec3 n = s * std::cos(u) + t * std::sin(u);
            pushVertex(mesh, (e ? b : a) + n * r, n, paint);
        }
    gridIndices(mesh, base, 2, segs, false);
    if (!caps)
        return;
    for (int e = 0; e < 2; ++e) {
        const glm::vec3 n = e ? axis : -axis;
        base = uint32_t(mesh.vertices.size());
        pushVertex(mesh, e ? b : a, n, paint);
        for (int j = 0; j < segs; ++j) {
            const float u = 2.0f * kPi * float(j) / float(segs);
            pushVertex(mesh, (e ? b : a) + (s * std::cos(u) + t * std::sin(u)) * r, n, paint);
        }
        for (int j = 0; j < segs; ++j) {
            const uint32_t p = base + 1 + uint32_t(j), q = base + 1 + uint32_t((j + 1) % segs);
            if (e)
                mesh.indices.insert(mesh.indices.end(), {base, p, q});
            else
                mesh.indices.insert(mesh.indices.end(), {base, q, p});
        }
    }
}

// A thin plate (dog tag): centre c, `down` its long way, `out` its face.
void addTag(redline::MeshData& mesh, glm::vec3 c, glm::vec3 down, glm::vec3 out, float halfLong, float halfWide, float halfThick,
            const Paint& paint)
{
    out = perpTo(out, down);
    if (glm::length(out) < 0.5f)
        out = anyPerp(down);
    const glm::vec3 side = glm::cross(down, out);
    // Rounded ends: an outline of 16 points (a stadium), then front, back and rim.
    std::array<glm::vec3, 16> ring{};
    std::array<glm::vec3, 16> rimN{};
    const float r = halfWide * 0.55f;
    for (int i = 0; i < 16; ++i) {
        const float u = 2.0f * kPi * (float(i) + 0.5f) / 16.0f;
        const glm::vec3 d = down * std::cos(u) + side * std::sin(u);
        const glm::vec3 corner = down * ((halfLong - r) * (std::cos(u) > 0 ? 1.0f : -1.0f)) +
                                 side * ((halfWide - r) * (std::sin(u) > 0 ? 1.0f : -1.0f));
        ring[size_t(i)] = c + corner + d * r;
        rimN[size_t(i)] = d;
    }
    for (int face = 0; face < 2; ++face) {
        const glm::vec3 n = face ? out : -out;
        const uint32_t base = uint32_t(mesh.vertices.size());
        pushVertex(mesh, c + n * halfThick, n, paint);
        for (int i = 0; i < 16; ++i)
            pushVertex(mesh, ring[size_t(i)] + n * halfThick, n, paint);
        for (int i = 0; i < 16; ++i) {
            const uint32_t p = base + 1 + uint32_t(i), q = base + 1 + uint32_t((i + 1) % 16);
            if (face)
                mesh.indices.insert(mesh.indices.end(), {base, q, p});
            else
                mesh.indices.insert(mesh.indices.end(), {base, p, q});
        }
    }
    const uint32_t base = uint32_t(mesh.vertices.size());
    for (int e = 0; e < 2; ++e)
        for (int i = 0; i < 16; ++i)
            pushVertex(mesh, ring[size_t(i)] + out * (e ? halfThick : -halfThick), rimN[size_t(i)], paint);
    gridIndices(mesh, base, 2, 16, false);
}

// A smooth curve through the chain's particles (Catmull-Rom), `sub` points per link.
std::vector<glm::vec3> smoothLoop(const std::vector<glm::vec3>& p, int sub)
{
    std::vector<glm::vec3> out;
    const int n = int(p.size());
    out.reserve(size_t(n * sub));
    for (int i = 0; i < n; ++i) {
        const glm::vec3 p0 = p[size_t((i + n - 1) % n)], p1 = p[size_t(i)], p2 = p[size_t((i + 1) % n)],
                        p3 = p[size_t((i + 2) % n)];
        for (int k = 0; k < sub; ++k) {
            const float t = float(k) / float(sub), t2 = t * t, t3 = t2 * t;
            out.push_back(0.5f * ((2.0f * p1) + (-p0 + p2) * t + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2 +
                                  (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t3));
        }
    }
    return out;
}

// --- Fitting --------------------------------------------------------------------------------

struct Landmarks {
    Frame f;
    bool ok = false;
    std::array<int, 2> lobe{-1, -1};      // left, right
    std::array<glm::vec3, 2> earCentre{};
    int helixR = -1;
    int noseTip = -1, nostrilL = -1, septum = -1, lipL = -1, browL = -1;
};

int nearestVertex(const std::vector<glm::vec3>& at, const std::vector<int>& among, glm::vec3 target)
{
    int best = -1;
    float bestD = 1e30f;
    for (int i : among) {
        const float d = glm::dot(at[size_t(i)] - target, at[size_t(i)] - target);
        if (d < bestD)
            bestD = d, best = i;
    }
    return best;
}

Landmarks findLandmarks(const redline::SkinnedMeshData& skin, const std::vector<glm::vec3>& at)
{
    Landmarks L;
    L.f = bodyFrame(skin);
    const Frame& f = L.f;
    const auto& verts = skin.bindPose.vertices;
    std::vector<int> head;
    for (size_t i = 0; i < verts.size(); ++i)
        if (isSkin(verts[i]) && i < skin.weights.size() && weightOn(skin.weights[i], Bone::Head) > 0.6f)
            head.push_back(int(i));
    if (head.empty())
        return L;
    auto lat = [&](int i) { return glm::dot(at[size_t(i)] - f.eyeMid, f.right); };
    auto fwd = [&](int i) { return glm::dot(at[size_t(i)] - f.eyeMid, f.forward); };
    auto up = [&](int i) { return glm::dot(at[size_t(i)] - f.eyeMid, f.up); };
    // Ears: the outermost skin on each side, behind the eyes, round eye to jaw height.
    for (int s = 0; s < 2; ++s) {
        const float sign = s ? 1.0f : -1.0f;
        float maxLat = 0.0f;
        for (int i : head)
            if (up(i) > -0.09f && up(i) < 0.035f && fwd(i) < -0.03f && fwd(i) > -0.15f)
                maxLat = std::max(maxLat, sign * lat(i));
        if (maxLat < 0.04f)
            continue;
        std::vector<int> ear;
        glm::vec3 sum(0.0f);
        for (int i : head)
            if (up(i) > -0.09f && up(i) < 0.035f && fwd(i) < -0.03f && fwd(i) > -0.15f && sign * lat(i) > maxLat - 0.02f)
                ear.push_back(i), sum += at[size_t(i)];
        if (ear.empty())
            continue;
        L.earCentre[size_t(s)] = sum / float(ear.size());
        int bottom = ear.front();
        for (int i : ear)
            if (up(i) < up(bottom))
                bottom = i;
        // The hole: a few millimetres up from the bottom of the lobe, on its outer face.
        std::vector<int> lobeArea;
        for (int i : ear)
            if (up(i) < up(bottom) + 0.014f)
                lobeArea.push_back(i);
        const glm::vec3 target = at[size_t(bottom)] + f.up * 0.007f + f.right * (sign * 0.002f);
        L.lobe[size_t(s)] = nearestVertex(at, lobeArea, target);
        if (s == 1) {
            // Up the back of the rim: the helix.
            int best = -1;
            float score = -1e30f;
            for (int i : ear)
                if (sign * lat(i) > maxLat - 0.012f) {
                    const float k = up(i) * 0.8f - fwd(i) * 0.6f;
                    if (k > score)
                        score = k, best = i;
                }
            if (best >= 0) {
                std::vector<int> rim;
                for (int i : ear)
                    if (sign * lat(i) > maxLat - 0.012f)
                        rim.push_back(i);
                L.helixR = nearestVertex(at, rim, at[size_t(best)] - f.up * 0.008f);
            }
        }
    }
    // The nose: the furthest-forward skin on the middle line between the eyes and the mouth.
    float tipFwd = -1e30f;
    for (int i : head)
        if (std::fabs(lat(i)) < 0.008f && up(i) < -0.015f && up(i) > -0.075f && fwd(i) > tipFwd)
            tipFwd = fwd(i), L.noseTip = i;
    if (L.noseTip >= 0) {
        const glm::vec3 tip = at[size_t(L.noseTip)];
        const float tipUp = up(L.noseTip);
        std::vector<int> leftSide, middle, lower;
        for (int i : head) {
            if (lat(i) < -0.005f && lat(i) > -0.03f && up(i) < tipUp + 0.01f && up(i) > tipUp - 0.03f)
                leftSide.push_back(i);
            if (std::fabs(lat(i)) < 0.0045f && up(i) < tipUp - 0.004f && up(i) > tipUp - 0.03f)
                middle.push_back(i);
        }
        // Left nostril wing, out on its side.
        L.nostrilL = nearestVertex(at, leftSide, tip - f.up * 0.012f - f.right * 0.014f - f.forward * 0.011f);
        // The septum: under the tip, between the nostrils.
        L.septum = nearestVertex(at, middle, tip - f.up * 0.014f - f.forward * 0.007f);
        // The lower lip, left of the middle: the furthest-forward skin there.
        const float mouthUp = tipUp * 1.75f;
        float best = -1e30f;
        for (int i : head)
            if (lat(i) < -0.007f && lat(i) > -0.017f && up(i) < mouthUp - 0.004f && up(i) > mouthUp - 0.025f && fwd(i) > best)
                best = fwd(i), L.lipL = i;
    }
    // The left eyebrow's outer end.
    {
        std::vector<int> brow;
        for (int i : head)
            if (lat(i) < -0.02f && up(i) > 0.005f && up(i) < 0.05f && fwd(i) > -0.03f)
                brow.push_back(i);
        const glm::vec3 target = f.eyeL + f.up * 0.022f - f.right * 0.014f + f.forward * 0.01f;
        // On the surface: the nearest, then the furthest out near it.
        const int n = nearestVertex(at, brow, target);
        if (n >= 0) {
            float best = -1e30f;
            for (int i : brow)
                if (glm::length(at[size_t(i)] - at[size_t(n)]) < 0.008f) {
                    const float k = glm::dot(at[size_t(i)] - f.eyeL, f.forward - f.right * 0.4f);
                    if (k > best)
                        best = k, L.browL = i;
                }
        }
    }
    L.ok = true;
    return L;
}

// A limb's cross-section: centre, radius and its "top" (back of the hand / outside).
struct Band {
    glm::vec3 centre{0.0f}, axis{0, 1, 0}, top{0, 0, 1};
    float radius = 0.0f;
    bool ok = false;
};

Band bandAround(const redline::SkinnedMeshData& skin, const std::vector<glm::vec3>& at, glm::vec3 a, glm::vec3 b, float t,
                const std::vector<int>& bones, glm::vec3 top)
{
    Band band;
    band.axis = safeNormal(b - a, glm::vec3(0, -1, 0));
    band.centre = glm::mix(a, b, t);
    band.top = perpTo(top, band.axis);
    float sum = 0.0f;
    int n = 0;
    glm::vec3 c(0.0f);
    std::vector<int> pick;
    for (size_t i = 0; i < at.size(); ++i) {
        if (!isSkin(skin.bindPose.vertices[i]) || i >= skin.weights.size())
            continue;
        float w = 0.0f;
        for (int bn : bones)
            w += weightOn(skin.weights[i], bn);
        if (w < 0.45f)
            continue;
        const glm::vec3 d = at[i] - band.centre;
        if (std::fabs(glm::dot(d, band.axis)) > 0.006f)
            continue;
        const glm::vec3 radial = d - band.axis * glm::dot(d, band.axis);
        if (glm::length(radial) > 0.07f)
            continue;
        c += at[i] - band.axis * glm::dot(d, band.axis);
        pick.push_back(int(i));
    }
    if (pick.size() < 4)
        return band;
    band.centre = c / float(pick.size());
    for (int i : pick) {
        const glm::vec3 d = at[size_t(i)] - band.centre;
        sum += glm::length(d - band.axis * glm::dot(d, band.axis));
        ++n;
    }
    band.radius = sum / float(n);
    band.ok = band.radius > 0.003f && glm::length(band.top) > 0.5f;
    return band;
}

// What each particle can touch: the surface (skin, clothes) nearest where it is now.
void refreshNear(JewelChain& ch, const std::vector<uint32_t>& surface, const std::vector<glm::vec3>& at, float reach, size_t cap)
{
    ch.near.assign(ch.at.size(), {});
    std::vector<std::pair<float, uint32_t>> cand;
    for (size_t i = 0; i < ch.at.size(); ++i) {
        cand.clear();
        for (uint32_t s : surface) {
            const float d = glm::length(at[s] - ch.at[i]);
            if (d < reach)
                cand.push_back({d, s});
        }
        if (cand.size() > cap) {
            std::nth_element(cand.begin(), cand.begin() + std::ptrdiff_t(cap), cand.end());
            cand.resize(cap);
        }
        for (const auto& c : cand)
            ch.near[i].push_back(c.second);
    }
}

std::vector<uint32_t> chainSurface(const redline::SkinnedMeshData& skin, const std::vector<glm::vec3>& at, glm::vec3 centre,
                                   const Frame& f)
{
    std::vector<uint32_t> box;
    for (size_t i = 0; i < at.size(); ++i)
        if (isSurface(skin.bindPose.vertices[i]) && glm::dot(at[i] - centre, f.up) > -0.4f &&
            glm::dot(at[i] - centre, f.up) < 0.22f && std::fabs(glm::dot(at[i] - centre, f.right)) < 0.28f)
            box.push_back(uint32_t(i));
    // Only the outermost layer. Look out along each vertex's normal: skin with a shirt over it,
    // and a garment's inside face (it looks in at the skin), have something else out there within
    // a few centimetres (a loose T-shirt hangs that far off him). A chain can't touch those.
    constexpr float kCell = 0.015f;
    auto cellOf = [&](glm::vec3 p) { return glm::ivec3(glm::floor(p / kCell)); };
    auto key = [&](glm::ivec3 c) { return (int64_t(c.x) * 73856093) ^ (int64_t(c.y) * 19349663) ^ (int64_t(c.z) * 83492791); };
    std::unordered_map<int64_t, std::vector<uint32_t>> grid;
    for (uint32_t i : box)
        grid[key(cellOf(at[i]))].push_back(i);
    std::vector<uint32_t> surface;
    std::vector<int64_t> seen;
    for (uint32_t i : box) {
        const glm::vec3 n = safeNormal(skin.bindPose.vertices[i].normal, f.up);
        const int mi = materialOf(skin.bindPose.vertices[i]);
        bool covered = false;
        seen.clear();
        // A double-sided garment (the tee is two faces a millimetre apart): its inside face is
        // the twin that looks in towards his middle. The chain only ever touches the outside one.
        glm::vec3 radial = at[i] - centre;
        radial -= f.up * glm::dot(radial, f.up);
        if (glm::dot(n, radial) < 0.0f) {
            const glm::ivec3 c = cellOf(at[i]);
            for (int dx = -1; dx <= 1 && !covered; ++dx)
                for (int dy = -1; dy <= 1 && !covered; ++dy)
                    for (int dz = -1; dz <= 1 && !covered; ++dz) {
                        const auto it = grid.find(key(c + glm::ivec3(dx, dy, dz)));
                        if (it == grid.end())
                            continue;
                        for (uint32_t j : it->second)
                            if (j != i && glm::length(at[j] - at[i]) < 0.004f &&
                                glm::dot(skin.bindPose.vertices[j].normal, n) < -0.3f) {
                                covered = true;
                                break;
                            }
                    }
        }
        for (float t = 0.004f; t <= 0.08f && !covered; t += 0.01f) {
            const glm::ivec3 c = cellOf(at[i] + n * t);
            for (int dx = -1; dx <= 1 && !covered; ++dx)
                for (int dy = -1; dy <= 1 && !covered; ++dy)
                    for (int dz = -1; dz <= 1 && !covered; ++dz) {
                        const int64_t k = key(c + glm::ivec3(dx, dy, dz));
                        if (std::find(seen.begin(), seen.end(), k) != seen.end())
                            continue;
                        seen.push_back(k);
                        const auto it = grid.find(k);
                        if (it == grid.end())
                            continue;
                        for (uint32_t j : it->second) {
                            const glm::vec3 d = at[j] - at[i];
                            const float along = glm::dot(d, n);
                            if (along <= 0.0005f || along > 0.08f || glm::dot(d, d) - along * along > 0.012f * 0.012f)
                                continue;
                            const redline::Vertex& vj = skin.bindPose.vertices[j];
                            if (materialOf(vj) != mi || glm::dot(vj.normal, n) < -0.3f) {
                                covered = true;
                                break;
                            }
                        }
                    }
        }
        if (!covered)
            surface.push_back(i);
    }
    return surface;
}

// Lays a chain round the neck, then lets it fall and settle on the bind-pose body.
void fitChain(JewelChain& ch, const redline::SkinnedMeshData& skin, const std::vector<glm::vec3>& at, const Frame& f)
{
    const int detail = skin.firstDetailBone;
    const glm::vec3 head = jointOf(skin, Bone::Head), chest = jointOf(skin, Bone::Chest);
    const glm::vec3 neck = detail >= 0 ? jointOf(skin, detail + redline::anim::Neck) : glm::mix(chest, head, 0.6f);
    const glm::vec3 armL = jointOf(skin, Bone::UpperArmL), armR = jointOf(skin, Bone::UpperArmR);
    const float shoulderUp = glm::dot((armL + armR) * 0.5f, f.up);
    // Put on over the head, it starts a little up the neck and slides down to where the neck meets the shoulders.
    const float ringUp = std::max(glm::dot(glm::mix(neck, head, 0.3f), f.up), shoulderUp + 0.05f);
    const glm::vec3 centre = neck + f.up * (ringUp - glm::dot(neck, f.up));
    ch.centreBind = centre;
    // The neck's outline at that height, in 24 directions (0 = straight back).
    constexpr int kBins = 24;
    std::array<float, kBins> outline{};
    for (size_t i = 0; i < at.size(); ++i) {
        if (!isSurface(skin.bindPose.vertices[i]))
            continue;
        const glm::vec3 d = at[i] - centre;
        if (std::fabs(glm::dot(d, f.up)) > 0.015f)
            continue;
        const float x = glm::dot(d, f.right), z = -glm::dot(d, f.forward);
        const float r = std::sqrt(x * x + z * z);
        if (r > 0.085f)
            continue;
        const int bin = int(std::floor((std::atan2(x, z) / (2.0f * kPi) + 1.0f) * kBins + 0.5f)) % kBins;
        outline[size_t(bin)] = std::max(outline[size_t(bin)], r);
    }
    float mean = 0.0f;
    int have = 0;
    for (float r : outline)
        if (r > 0.0f)
            mean += r, ++have;
    mean = have ? mean / float(have) : 0.06f;
    for (float& r : outline)
        if (r <= 0.0f)
            r = mean;

    // 24" Cuban, 26" rope, 27" ball chain (dog tags' own length): long enough to lie on the chest.
    const float length = ch.piece == JewelPiece::CubanChain ? 0.61f : ch.piece == JewelPiece::RopeChain ? 0.66f : 0.69f;
    const int n = std::max(24, int(std::lround(length / 0.012f)));
    ch.link = length / float(n);
    auto ringPoint = [&](float theta, float drop) {
        const int bin = int(std::floor((theta / (2.0f * kPi) + 1.0f) * kBins + 0.5f)) % kBins;
        const float r = outline[size_t(bin)] + ch.radius + 0.004f;
        const glm::vec3 dir = -f.forward * std::cos(theta) + f.right * std::sin(theta);
        // Hangs down the front, and out over the collarbones and chest.
        return centre + dir * r - f.up * drop + f.forward * (drop * 0.75f);
    };
    auto loopLength = [&](float drop) {
        float s = 0.0f;
        glm::vec3 prev = ringPoint(0.0f, 0.0f);
        for (int i = 1; i <= 96; ++i) {
            const float th = 2.0f * kPi * float(i) / 96.0f;
            const float w = 0.5f - 0.5f * std::cos(th);
            const glm::vec3 p = ringPoint(th, drop * w * w);
            s += glm::length(p - prev);
            prev = p;
        }
        return s;
    };
    float lo = 0.0f, hi = 0.4f;
    for (int k = 0; k < 30; ++k) {
        const float mid = 0.5f * (lo + hi);
        (loopLength(mid) < length ? lo : hi) = mid;
    }
    const float drop = 0.5f * (lo + hi);
    ch.rest.resize(size_t(n));
    ch.hold.assign(size_t(n), 0.0f);
    // Even spacing along the curve.
    std::vector<glm::vec3> fine;
    for (int i = 0; i <= 960; ++i) {
        const float th = 2.0f * kPi * float(i) / 960.0f;
        const float w = 0.5f - 0.5f * std::cos(th);
        fine.push_back(ringPoint(th, drop * w * w));
    }
    std::vector<float> acc(fine.size(), 0.0f);
    for (size_t i = 1; i < fine.size(); ++i)
        acc[i] = acc[i - 1] + glm::length(fine[i] - fine[i - 1]);
    for (int i = 0; i < n; ++i) {
        const float want = acc.back() * float(i) / float(n);
        const size_t k = size_t(std::lower_bound(acc.begin(), acc.end(), want) - acc.begin());
        ch.rest[size_t(i)] = fine[std::min(k, fine.size() - 1)];
        // The back of the chain grips the nape (friction holds it there).
        const float th = 2.0f * kPi * float(i) / float(n);
        ch.hold[size_t(i)] = std::cos(th) > 0.55f ? 0.035f : 0.0f;
    }
    if (ch.piece == JewelPiece::TagChain)
        ch.tagFrom = n / 2;
}

// --- Physics --------------------------------------------------------------------------------

struct SurfacePoint {
    glm::vec3 at, normal;
};

// Pushes p out of the body's surface: the nearest surface vertex in reach (skin, or the
// garment over it) and its normal say which side is out (a rough signed distance).
bool collide(glm::vec3& p, float radius, const std::vector<uint32_t>& near, const std::vector<SurfacePoint>& surf, glm::vec3* normalOut,
             const std::vector<uint32_t>* nearNow = nullptr)
{
    float best = 0.03f * 0.03f;
    int k = -1;
    for (int list = 0; list < 2; ++list) {
        const std::vector<uint32_t>* l = list ? nearNow : &near;
        if (!l)
            continue;
        for (uint32_t i : *l) {
            if (i >= surf.size())
                continue;
            const glm::vec3 d = p - surf[i].at;
            const float d2 = glm::dot(d, d);
            if (d2 < best)
                best = d2, k = int(i);
        }
    }
    if (k < 0)
        return false;
    const float depth = glm::dot(p - surf[size_t(k)].at, surf[size_t(k)].normal);
    if (depth >= radius || depth < -0.05f) // deep inside (a shirt the cloth sim moved out past it): still out
        return false;
    p += surf[size_t(k)].normal * (radius - depth);
    if (normalOut)
        *normalOut = surf[size_t(k)].normal;
    return true;
}

void stepChain(JewelChain& ch, const glm::mat4& pal, float unit, const std::vector<SurfacePoint>& surf, float h,
               const JewelryWeather& w, float friction = 0.3f)
{
    const int n = int(ch.at.size());
    // Heavier chains feel the wind less.
    const float drag = ch.piece == JewelPiece::CubanChain ? 0.6f : ch.piece == JewelPiece::RopeChain ? 1.0f : 1.6f;
    for (int i = 0; i < n; ++i) {
        glm::vec3& p = ch.at[size_t(i)];
        const glm::vec3 v = (p - ch.previous[size_t(i)]) * 0.995f;
        ch.previous[size_t(i)] = p;
        p += v + (w.gravity + (w.wind - ch.bodyVel[size_t(i)] - v / h) * drag) * (h * h);
        // No faster than 2.4 m/s past him in a substep (it would pass through his neck).
        const glm::vec3 step = p - ch.previous[size_t(i)];
        if (glm::dot(step, step) > 0.02f * 0.02f)
            p = ch.previous[size_t(i)] + glm::normalize(step) * 0.02f;
        const glm::vec3 home = placePoint(pal, ch.rest[size_t(i)], unit);
        if (ch.hold[size_t(i)] + ch.calm > 0.0f) {
            // Gentle when it's nearly in place (it still hangs and sways), firmer when it's been thrown out of it.
            // (Hanging down away from his chest as he bends over is where it belongs: leave that be.)
            const float off = glm::length(p - home);
            const bool hanging = glm::dot(p - home, safeNormal(w.gravity, glm::vec3(0, -1, 0))) > 0.6f * off;
            p = glm::mix(p, home, ch.hold[size_t(i)] + ch.calm * (off > 0.03f && !hanging ? 0.02f : 0.002f));
        }
        // It's a loop round his neck: however it's thrown, it can't get far from where it rests.
        const float far = glm::length(p - home);
        if (far > 0.16f)
            p += (home - p) * ((far - 0.16f) / far * 0.3f);
    }
    if (ch.tagFrom >= 0) {
        const glm::vec3 v = (ch.tagAt - ch.tagPrev) * 0.99f;
        ch.tagPrev = ch.tagAt;
        ch.tagAt += v + (w.gravity + (w.wind - ch.tagBodyVel - v / h) * 0.8f) * (h * h);
    }
    auto links = [&](int i) {
        glm::vec3& a = ch.at[size_t(i)];
        glm::vec3& b = ch.at[size_t((i + 1) % n)];
        const glm::vec3 d = b - a;
        const float l = glm::length(d);
        // Links don't stretch; they can bunch up (a chain is slack under compression).
        if (l > ch.link && l > 1e-7f) {
            const glm::vec3 fix = d * (0.5f * (l - ch.link) / l);
            a += fix;
            b -= fix;
        }
    };
    for (int it = 0; it < 32; ++it) {
        // Sweep both ways round the loop: the length holds within a hair.
        if (it & 1)
            for (int i = n - 1; i >= 0; --i)
                links(i);
        else
            for (int i = 0; i < n; ++i)
                links(i);
        if (ch.tagFrom >= 0) {
            const glm::vec3 pin = ch.at[size_t(ch.tagFrom)];
            ch.tagAt = pin + safeNormal(ch.tagAt - pin, glm::vec3(0, -1, 0)) * 0.03f;
        }
        if (it % 8 != 2)
            continue;
        for (int i = 0; i < n; ++i) {
            glm::vec3& p = ch.at[size_t(i)];
            const glm::vec3 before = p;
            if (collide(p, ch.radius + 0.0008f, ch.near[size_t(i)], surf, nullptr,
                        i < int(ch.nearNow.size()) ? &ch.nearNow[size_t(i)] : nullptr)) {
                // Friction: the chain doesn't slide freely over skin and cotton.
                glm::vec3 vel = before - ch.previous[size_t(i)];
                const glm::vec3 push = safeNormal(p - before, glm::vec3(0.0f));
                vel -= push * glm::dot(vel, push);
                ch.previous[size_t(i)] += vel * friction;
            }
        }
        if (ch.tagFrom >= 0) {
            // The tags are plates 5 cm long: their middle and their bottom edge both rest on him.
            const std::vector<uint32_t>* now = ch.tagFrom < int(ch.nearNow.size()) ? &ch.nearNow[size_t(ch.tagFrom)] : nullptr;
            glm::vec3 n(0.0f);
            const bool mid = collide(ch.tagAt, 0.0022f, ch.near[size_t(ch.tagFrom)], surf, &n, now);
            const glm::vec3 pin = ch.at[size_t(ch.tagFrom)];
            glm::vec3 bottom = pin + (ch.tagAt - pin) * 1.75f;
            const glm::vec3 was = bottom;
            glm::vec3 nb(0.0f);
            const bool low = collide(bottom, 0.0022f, ch.near[size_t(ch.tagFrom)], surf, &nb, now);
            if (low)
                ch.tagAt += (bottom - was) * (1.0f / 1.75f);
            const glm::vec3 touch = mid ? n : low ? nb : glm::vec3(0.0f);
            ch.tagNormal = glm::length(touch) > 0.5f ? safeNormal(glm::mix(ch.tagNormal, touch, 0.3f), touch) : ch.tagNormal * 0.98f;
        }
    }
}

void stepHoop(JewelHoop& hp, glm::vec3 pivot, glm::vec3 hole, glm::vec3 hang, glm::vec3 surfaceN, float h, const JewelryWeather& w)
{
    const glm::vec3 v = (hp.centre - hp.previous) * 0.985f;
    hp.previous = hp.centre;
    hp.centre += v + (w.gravity * hp.gravity + (w.wind - hp.bodyVel) * 0.6f - v / h * 0.6f) * (h * h);
    // Stiff rings (nose, lip) hold their shape against the face.
    const glm::vec3 restCentre = pivot + hang * hp.major;
    hp.centre = glm::mix(hp.centre, restCentre, (1.0f - hp.gravity) * 0.25f);
    // It turns on the wire through the hole: stay in the plane across the hole, at the ring's radius.
    glm::vec3 d = hp.centre - pivot;
    d -= hole * (glm::dot(d, hole) * 0.6f); // a loose hole lets it tilt a little sideways
    hp.centre = pivot + safeNormal(d, hang) * hp.major;
    // Lobe hoops: not into the neck or jaw.
    if (hp.piece == JewelPiece::LobeHoopL || hp.piece == JewelPiece::LobeHoopR) {
        const float out = glm::dot(hp.centre - pivot, surfaceN);
        if (out < -hp.major * 0.35f)
            hp.centre += surfaceN * (-hp.major * 0.35f - out);
        hp.centre = pivot + safeNormal(hp.centre - pivot, hang) * hp.major;
    }
}

// Carries a simulated point along with the body under it (delta = this frame's move),
// keeping its own swing, and gives it the body's change of speed as inertia: when he
// stops dead, what hangs off him carries on. h = the substep, dt = the frame.
void carry(glm::vec3& at, glm::vec3& previous, glm::vec3& bodyVel, const glm::mat4& delta, float dt, float h, float inertia)
{
    const glm::vec3 moved = glm::vec3(delta * glm::vec4(at, 1.0f)) - at;
    const glm::vec3 vel = dt > 1e-5f ? moved / dt : bodyVel;
    at += moved;
    // The swing turns with him; the change in his speed stays behind (inertia).
    const glm::vec3 own = glm::mat3(delta) * (at - moved - previous);
    // A landing or a crash stops him in a frame; his legs and the cloth soak up most of it.
    glm::vec3 jolt = vel - bodyVel;
    const float j = glm::length(jolt);
    if (j > 4.0f)
        jolt *= 4.0f / j;
    previous = at - own + jolt * (h * inertia);
    bodyVel = vel;
}

} // namespace

bool sameJewels(const std::vector<body::Jewel>& a, const std::vector<body::Jewel>& b)
{
    if (a.size() != b.size())
        return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (a[i].piece != b[i].piece || a[i].metal != b[i].metal)
            return false;
    return true;
}

JewelryRig buildJewelry(const redline::SkinnedMeshData& skin, const std::vector<body::Jewel>& jewels)
{
    JewelryRig rig;
    rig.worn = jewels;
    rig.skinVertices = skin.bindPose.vertices.size();
    rig.unit = unitsToMetres(skin);
    if (jewels.empty() || skin.bindPose.vertices.empty() || skin.weights.size() != skin.bindPose.vertices.size())
        return rig;
    std::vector<glm::vec3> at(skin.bindPose.vertices.size());
    for (size_t i = 0; i < at.size(); ++i)
        at[i] = skin.bindPose.vertices[i].position * rig.unit;
    const Landmarks L = findLandmarks(skin, at);
    const Frame& f = L.f;
    const int detail = skin.firstDetailBone;

    auto addHoop = [&](const body::Jewel& j, int vertex, glm::vec3 hole, glm::vec3 hang, float major, float wire, float gravity,
                       float sink) {
        if (vertex < 0)
            return;
        JewelHoop hp;
        hp.piece = j.piece;
        hp.metal = j.metal;
        hp.vertex = uint32_t(vertex);
        hp.bone = Bone::Head;
        hp.holeBind = safeNormal(hole, f.right);
        hp.hangBind = safeNormal(perpTo(hang, hp.holeBind), -f.up);
        hp.surfaceBind = safeNormal(skin.bindPose.vertices[size_t(vertex)].normal, hp.holeBind);
        hp.major = major;
        hp.wire = wire;
        hp.gravity = gravity;
        hp.sink = sink;
        rig.hoops.push_back(hp);
        ++rig.placed;
    };
    auto addStud = [&](const body::Jewel& j, int vertex) {
        if (vertex < 0)
            return;
        JewelRigid r;
        r.piece = j.piece;
        r.metal = j.metal;
        r.vertex = vertex;
        r.bone = Bone::Head;
        r.upBind = f.up;
        rig.rigids.push_back(r);
        ++rig.placed;
    };
    auto addBand = [&](const body::Jewel& j, const Band& b, int bone, float extra) {
        if (!b.ok)
            return;
        JewelRigid r;
        r.piece = j.piece;
        r.metal = j.metal;
        r.bone = bone;
        r.atBind = b.centre;
        r.axisBind = b.axis;
        r.upBind = b.top;
        r.radius = b.radius + extra;
        rig.rigids.push_back(r);
        ++rig.placed;
    };
    // The back of a hand (the way a watch face and a signet's top look).
    auto handBack = [&](bool right) {
        if (detail < 0)
            return right ? f.right : -f.right;
        using namespace redline::anim;
        const glm::vec3 hand = jointOf(skin, detail + (right ? HandR : HandL));
        const glm::vec3 mid = jointOf(skin, detail + (right ? MiddleR1 : MiddleL1));
        const glm::vec3 thumb = jointOf(skin, detail + (right ? ThumbR1 : ThumbL1));
        glm::vec3 back = glm::cross(safeNormal(mid - hand, -f.up), thumb - hand);
        if (!right)
            back = -back;
        return safeNormal(back, f.forward);
    };

    for (const body::Jewel& j : jewels) {
        switch (j.piece) {
        case JewelPiece::LobeStudL: addStud(j, L.lobe[0]); break;
        case JewelPiece::LobeStudR: addStud(j, L.lobe[1]); break;
        case JewelPiece::LobeHoopL:
            addHoop(j, L.lobe[0], f.right, -f.up, 0.0085f, 0.0011f, 1.0f, 0.0015f);
            break;
        case JewelPiece::LobeHoopR:
            addHoop(j, L.lobe[1], f.right, -f.up, 0.0085f, 0.0011f, 1.0f, 0.0015f);
            break;
        case JewelPiece::HelixHoopR:
            if (L.helixR >= 0)
                addHoop(j, L.helixR, f.right, L.earCentre[1] - at[size_t(L.helixR)] - f.up * 0.004f, 0.0045f, 0.0008f, 0.35f,
                        0.001f);
            break;
        case JewelPiece::BrowBar: addStud(j, L.browL); break;
        case JewelPiece::NoseStud: addStud(j, L.nostrilL); break;
        case JewelPiece::NoseRing:
            if (L.nostrilL >= 0)
                addHoop(j, L.nostrilL, skin.bindPose.vertices[size_t(L.nostrilL)].normal,
                        -f.up - f.forward * 0.35f + f.right * 0.35f, 0.0042f, 0.0007f, 0.25f, 0.0012f);
            break;
        case JewelPiece::Septum:
            addHoop(j, L.septum, f.right, -f.up + f.forward * 0.35f, 0.0052f, 0.0009f, 0.55f, 0.003f);
            break;
        case JewelPiece::LipRing:
            if (L.lipL >= 0)
                addHoop(j, L.lipL, skin.bindPose.vertices[size_t(L.lipL)].normal, f.up - f.forward * 0.7f, 0.005f, 0.0008f, 0.15f,
                        0.0035f);
            break;
        case JewelPiece::CubanChain:
        case JewelPiece::RopeChain:
        case JewelPiece::TagChain: {
            JewelChain ch;
            ch.piece = j.piece;
            ch.metal = j.metal;
            ch.radius = j.piece == JewelPiece::CubanChain ? 0.0038f : j.piece == JewelPiece::RopeChain ? 0.0024f : 0.0013f;
            ch.bone = Bone::Chest;
            fitChain(ch, skin, at, f);
            if (ch.rest.empty())
                break;
            // Let it fall and settle on him as he stands at rest (bind pose).
            std::vector<SurfacePoint> surf(at.size());
            for (size_t i = 0; i < at.size(); ++i)
                surf[i] = {at[i], safeNormal(skin.bindPose.vertices[i].normal, f.up)};
            ch.at = ch.rest;
            ch.previous = ch.rest;
            ch.bodyVel.assign(ch.at.size(), glm::vec3(0.0f));
            if (ch.tagFrom >= 0)
                ch.tagAt = ch.tagPrev = ch.rest[size_t(ch.tagFrom)] - f.up * 0.03f + f.forward * 0.004f;
            JewelryWeather still;
            still.gravity = -f.up * 9.81f;
            const glm::mat4 identity = glm::scale(glm::mat4(1.0f), glm::vec3(rig.unit)); // bind units -> metres, as placePoint wants
            std::vector<float> keepHold = ch.hold;
            std::fill(ch.hold.begin(), ch.hold.end(), 0.0f);
            const std::vector<uint32_t> surface = chainSurface(skin, at, ch.centreBind, f);
            for (int s = 0; s < 900; ++s) {
                if (s % 30 == 0)
                    refreshNear(ch, surface, at, 0.05f, 400);
                // Settling: no friction (he straightens it with his hands), so it finds its lowest place.
                stepChain(ch, identity, rig.unit, surf, kStep, still, 0.0f);
                for (size_t i = 0; i < ch.at.size(); ++i) // heavily damped: settle, don't swing
                    ch.previous[i] = glm::mix(ch.previous[i], ch.at[i], 0.08f);
                ch.tagPrev = glm::mix(ch.tagPrev, ch.tagAt, 0.2f);
            }
            // In play: what it can touch from where it rests (and round about, as it swings).
            refreshNear(ch, surface, at, 0.09f, 360);
            ch.surface = surface;
            ch.surfaceBind.reserve(surface.size());
            for (uint32_t v : surface)
                ch.surfaceBind.push_back(at[v]);
            ch.nearNow.assign(ch.at.size(), {});
            ch.hold = keepHold;
            ch.rest = ch.at;
            rig.chains.push_back(std::move(ch));
            ++rig.placed;
            break;
        }
        case JewelPiece::Watch:
        case JewelPiece::ChainBracelet: {
            const bool right = j.piece == JewelPiece::ChainBracelet;
            const int fore = right ? Bone::ForeArmR : Bone::ForeArmL;
            const glm::vec3 a = jointOf(skin, fore);
            const glm::vec3 b = detail >= 0 ? jointOf(skin, detail + (right ? redline::anim::HandR : redline::anim::HandL))
                                            : a + (a - jointOf(skin, right ? Bone::UpperArmR : Bone::UpperArmL)) * 0.9f;
            std::vector<int> bones{fore};
            if (detail >= 0)
                bones.push_back(detail + (right ? redline::anim::HandR : redline::anim::HandL));
            const Band band = bandAround(skin, at, a, b, right ? 0.88f : 0.9f, bones, handBack(right));
            addBand(j, band, fore, right ? 0.0085f : 0.0022f);
            break;
        }
        case JewelPiece::PinkyRing:
        case JewelPiece::SignetRing: {
            if (detail < 0)
                break;
            using namespace redline::anim;
            const bool right = j.piece == JewelPiece::PinkyRing;
            const int b1 = detail + (right ? PinkyR1 : RingL1), b2 = detail + (right ? PinkyR2 : RingL2);
            const Band band = bandAround(skin, at, jointOf(skin, b1), jointOf(skin, b2), 0.42f, {b1}, handBack(right));
            addBand(j, band, b1, 0.0008f);
            break;
        }
        default: break;
        }
    }
    return rig;
}

redline::Bounds poseJewelry(JewelryRig& rig, const redline::SkinnedMeshData& skin, const std::vector<glm::mat4>& boneMatrices,
                            const std::vector<redline::Vertex>& skinned, const glm::vec3& anchor, float dt,
                            const JewelryWeather& weather)
{
    rig.mesh.vertices.clear();
    rig.mesh.indices.clear();
    redline::Bounds bounds;
    if (rig.empty() || skinned.size() != rig.skinVertices)
        return bounds;
    const float unit = rig.unit;
    std::vector<SurfacePoint> surf(skinned.size());
    for (size_t i = 0; i < skinned.size(); ++i)
        surf[i] = {skinned[i].position + anchor, skinned[i].normal};

    const glm::mat4 headPal = paletteOf(skin, boneMatrices, Bone::Head);
    const glm::mat4 headW = glm::translate(glm::mat4(1.0f), anchor) * headPal;
    // Big jumps (a respawn, a cut): start again where he is.
    if (rig.started && !rig.chains.empty()) {
        const JewelChain& ch = rig.chains[0];
        const glm::mat4 bodyW = glm::translate(glm::mat4(1.0f), anchor) * paletteOf(skin, boneMatrices, ch.bone);
        if (glm::length(glm::vec3(bodyW[3]) - glm::vec3(ch.lastBody[3])) > 1.5f)
            rig.started = false;
    }
    if (rig.started && !rig.hoops.empty() && glm::length(glm::vec3(headW[3]) - glm::vec3(rig.hoops[0].lastHead[3])) > 1.5f)
        rig.started = false;
    if (!rig.started) {
        for (JewelChain& ch : rig.chains) {
            const glm::mat4 bodyW = glm::translate(glm::mat4(1.0f), anchor) * paletteOf(skin, boneMatrices, ch.bone);
            ch.at.resize(ch.rest.size());
            for (size_t i = 0; i < ch.rest.size(); ++i)
                ch.at[i] = placePoint(bodyW, ch.rest[i], unit);
            ch.previous = ch.at;
            ch.bodyVel.assign(ch.at.size(), glm::vec3(0.0f));
            ch.tagBodyVel = glm::vec3(0.0f);
            ch.lastBody = bodyW;
            if (ch.tagFrom >= 0)
                ch.tagAt = ch.tagPrev = ch.at[size_t(ch.tagFrom)] + glm::vec3(0.0f, -0.03f, 0.0f);
        }
        for (JewelHoop& hp : rig.hoops) {
            const glm::vec3 pivot = skinned[hp.vertex].position + anchor;
            hp.centre = hp.previous = pivot + placeDir(headPal, hp.hangBind) * hp.major;
            hp.lastHead = headW;
            hp.bodyVel = glm::vec3(0.0f);
        }
        for (JewelRigid& r : rig.rigids) {
            r.slide = r.slidePrev = r.bodyVel = glm::vec3(0.0f);
            r.lastCentre = placePoint(glm::translate(glm::mat4(1.0f), anchor) * paletteOf(skin, boneMatrices, r.bone), r.atBind, unit);
            r.started = true;
        }
        rig.started = true;
    }

    // Physics in fixed steps.
    const float span = std::clamp(dt, 0.0f, 0.1f);
    const int steps = std::clamp(int(std::ceil(span / kStep - 1e-3f)), span > 0.0f ? 1 : 0, 12);
    const float h = steps > 0 ? span / float(steps) : 0.0f;
    if (steps > 0) {
        // Ride along with the body; feel its starts, stops and turns.
        for (JewelChain& ch : rig.chains) {
            const glm::mat4 bodyW = glm::translate(glm::mat4(1.0f), anchor) * paletteOf(skin, boneMatrices, ch.bone);
            const glm::mat4 delta = bodyW * glm::inverse(ch.lastBody);
            ch.bodyVel.resize(ch.at.size(), glm::vec3(0.0f));
            for (size_t i = 0; i < ch.at.size(); ++i)
                carry(ch.at[i], ch.previous[i], ch.bodyVel[i], delta, span, h, 1.0f);
            if (ch.tagFrom >= 0)
                carry(ch.tagAt, ch.tagPrev, ch.tagBodyVel, delta, span, h, 1.0f);
            ch.lastBody = bodyW;
            // Standing still for a moment, a chain thrown out of place slides back (he'd shrug it straight).
            const float speed = ch.bodyVel.empty() ? 0.0f : glm::length(ch.bodyVel[0]);
            ch.calm = speed < 0.6f ? std::min(1.0f, ch.calm + span) : 0.0f;
            // What the swinging chain can touch from where it is now: a few particles a frame.
            if (!ch.surface.empty() && ch.nearNow.size() == ch.at.size()) {
                const glm::mat4 toBind = glm::inverse(bodyW);
                for (int k = 0; k < 3; ++k) {
                    const size_t i = ch.refresh++ % ch.at.size();
                    const glm::vec3 pb = glm::vec3(toBind * glm::vec4(ch.at[i], 1.0f)) * unit;
                    std::vector<std::pair<float, uint32_t>> cand;
                    for (size_t s2 = 0; s2 < ch.surface.size(); ++s2) {
                        const glm::vec3 d = ch.surfaceBind[s2] - pb;
                        const float d2 = glm::dot(d, d);
                        if (d2 < 0.05f * 0.05f)
                            cand.push_back({d2, ch.surface[s2]});
                    }
                    if (cand.size() > 120) {
                        std::nth_element(cand.begin(), cand.begin() + 120, cand.end());
                        cand.resize(120);
                    }
                    ch.nearNow[i].clear();
                    for (const auto& c : cand)
                        ch.nearNow[i].push_back(c.second);
                }
            }
        }
        for (JewelHoop& hp : rig.hoops) {
            carry(hp.centre, hp.previous, hp.bodyVel, headW * glm::inverse(hp.lastHead), span, h, 1.0f);
            hp.lastHead = headW;
        }
        for (JewelRigid& r : rig.rigids) {
            if (r.piece != JewelPiece::ChainBracelet)
                continue;
            const glm::vec3 c = placePoint(glm::translate(glm::mat4(1.0f), anchor) * paletteOf(skin, boneMatrices, r.bone), r.atBind, unit);
            const glm::vec3 vel = (c - r.lastCentre) / span;
            r.slidePrev += (vel - r.bodyVel) * h; // inertia: the wrist moves off, the bracelet lags
            r.bodyVel = vel;
            r.lastCentre = c;
        }
    }
    for (int s = 0; s < steps; ++s) {
        for (JewelChain& ch : rig.chains)
            stepChain(ch, glm::translate(glm::mat4(1.0f), anchor) * paletteOf(skin, boneMatrices, ch.bone), unit, surf, h, weather);
        for (JewelHoop& hp : rig.hoops) {
            const glm::vec3 surfaceN = placeDir(headPal, hp.surfaceBind);
            const glm::vec3 pivot = skinned[hp.vertex].position + anchor - surfaceN * hp.sink;
            stepHoop(hp, pivot, placeDir(headPal, hp.holeBind), placeDir(headPal, hp.hangBind), surfaceN, h, weather);
        }
        for (JewelRigid& r : rig.rigids) {
            if (r.piece != JewelPiece::ChainBracelet)
                continue;
            // The bracelet's centre wanders round the wrist under gravity and the arm's swing.
            const glm::mat4 pal = paletteOf(skin, boneMatrices, r.bone);
            const glm::vec3 axis = placeDir(pal, r.axisBind);
            const glm::vec3 v = (r.slide - r.slidePrev) * 0.97f;
            r.slidePrev = r.slide;
            r.slide += v + weather.gravity * 0.6f * (h * h);
            r.slide -= axis * glm::dot(r.slide, axis);
            const float room = 0.0085f - 0.0012f;
            if (glm::length(r.slide) > room) {
                r.slide = glm::normalize(r.slide) * room;
                r.slidePrev = glm::mix(r.slidePrev, r.slide, 0.4f); // rubbing on the wrist
            }
        }
    }

    // --- The meshes, relative to the anchor ---
    redline::MeshData& m = rig.mesh;
    for (const JewelChain& ch : rig.chains) {
        const Paint paint = metalPaint(ch.metal);
        const glm::vec3 centre = placePoint(paletteOf(skin, boneMatrices, ch.bone), ch.centreBind, unit);
        std::vector<glm::vec3> p(ch.at.size());
        for (size_t i = 0; i < p.size(); ++i)
            p[i] = ch.at[i] - anchor;
        const std::vector<glm::vec3> curve = smoothLoop(p, ch.piece == JewelPiece::TagChain ? 4 : 2);
        const int nc = int(curve.size());
        auto outAt = [&](glm::vec3 q, glm::vec3 tangent) {
            glm::vec3 o = perpTo(q - centre, tangent);
            return glm::length(o) > 0.5f ? o : anyPerp(tangent);
        };
        if (ch.piece == JewelPiece::CubanChain) {
            // Flat interlocked links, each turned a little the other way to the last.
            for (int i = 0; i < nc; ++i) {
                const glm::vec3 a = curve[size_t(i)], b = curve[size_t((i + 1) % nc)];
                const glm::vec3 t = safeNormal(b - a, glm::vec3(0, -1, 0));
                const glm::vec3 out = outAt(a, t);
                const float tilt = (i & 1) ? 0.42f : -0.42f;
                const glm::vec3 side = glm::cross(out, t);
                const glm::vec3 normal = safeNormal(out * std::cos(tilt) + side * std::sin(tilt), out);
                addRing(m, (a + b) * 0.5f, normal, t, 0.0062f, 0.0034f, 0.00155f, 0.62f, 10, 5, paint);
            }
        } else if (ch.piece == JewelPiece::RopeChain) {
            // Two strands twisted round each other (a rope chain's spiral of tiny links).
            const int sides = 5;
            for (int strand = 0; strand < 2; ++strand) {
                const uint32_t base = uint32_t(m.vertices.size());
                float along = 0.0f;
                for (int i = 0; i < nc; ++i) {
                    const glm::vec3 a = curve[size_t(i)], b = curve[size_t((i + 1) % nc)];
                    const glm::vec3 t = safeNormal(b - curve[size_t((i + nc - 1) % nc)], glm::vec3(0, -1, 0));
                    const glm::vec3 out = outAt(a, t), side = glm::cross(t, out);
                    const float twist = along / 0.0055f * 2.0f * kPi + float(strand) * kPi;
                    const glm::vec3 radial = out * std::cos(twist) + side * std::sin(twist);
                    const glm::vec3 c = a + radial * 0.0011f;
                    for (int k = 0; k < sides; ++k) {
                        const float u = 2.0f * kPi * float(k) / float(sides);
                        const glm::vec3 n = radial * std::cos(u) + glm::cross(t, radial) * std::sin(u);
                        pushVertex(m, c + n * 0.00125f, n, paint);
                    }
                    along += glm::length(b - a);
                }
                gridIndices(m, base, nc, sides, true);
            }
        } else {
            // A ball chain: little beads on a fine wire, and the tags hanging off the front.
            float carry = 0.0f;
            int beads = 0;
            const int wantBeads = int(std::lround(ch.link * float(ch.at.size()) / 0.0034f));
            for (int i = 0; i < nc && beads < wantBeads; ++i) {
                const glm::vec3 a = curve[size_t(i)], b = curve[size_t((i + 1) % nc)];
                const float l = glm::length(b - a);
                while (carry <= l && beads < wantBeads) {
                    addBall(m, glm::mix(a, b, l > 1e-6f ? carry / l : 0.0f), 0.00125f, paint, 6, 4);
                    ++beads;
                    carry += 0.0034f;
                }
                carry -= l;
            }
            while (beads < wantBeads) // keep the vertex count fixed (the mesh is updated in place)
                addBall(m, curve[0], 0.00125f, paint, 6, 4), ++beads;
            if (ch.tagFrom >= 0) {
                const glm::vec3 pin = ch.at[size_t(ch.tagFrom)] - anchor, tip = ch.tagAt - anchor;
                const glm::vec3 down = safeNormal(tip - pin, glm::vec3(0, -1, 0));
                const glm::vec3 out =
                    glm::length(ch.tagNormal) > 0.3f && glm::length(perpTo(ch.tagNormal, down)) > 0.5f ? perpTo(ch.tagNormal, down) : outAt(pin, down);
                const glm::vec3 side = glm::cross(down, out);
                addRing(m, pin + down * 0.003f, side, down, 0.0032f, 0.0026f, 0.0006f, 1.0f, 8, 4, paint);
                addTag(m, pin + down * 0.03f + out * 0.0016f, down, out, 0.025f, 0.0142f, 0.0006f, paint);
                addTag(m, pin + down * 0.027f + side * 0.0035f + out * 0.0003f, safeNormal(down + side * 0.08f, down), out, 0.025f,
                       0.0142f, 0.0006f, paint);
            }
        }
    }
    for (const JewelHoop& hp : rig.hoops) {
        const Paint paint = metalPaint(hp.metal);
        const glm::vec3 hole = placeDir(headPal, hp.holeBind);
        const glm::vec3 c = hp.centre - anchor;
        const glm::vec3 pivot = skinned[hp.vertex].position - placeDir(headPal, hp.surfaceBind) * hp.sink;
        const glm::vec3 dir = safeNormal(c - pivot, -hole);
        const glm::vec3 normal = safeNormal(glm::cross(hole, dir), anyPerp(hole));
        if (hp.piece == JewelPiece::Septum) {
            // A horseshoe-shaped clicker: a ring with two beads at the ends.
            addRing(m, c, normal, hole, hp.major, hp.major, hp.wire, 1.0f, 16, 5, paint);
            addBall(m, c + hole * (hp.major * 0.75f) - dir * (hp.major * 0.66f), hp.wire * 1.7f, paint, 6, 4);
            addBall(m, c - hole * (hp.major * 0.75f) - dir * (hp.major * 0.66f), hp.wire * 1.7f, paint, 6, 4);
        } else if (hp.piece == JewelPiece::LobeHoopL || hp.piece == JewelPiece::LobeHoopR) {
            addRing(m, c, normal, dir, hp.major, hp.major, hp.wire, 1.0f, 20, 6, paint);
        } else {
            // A captive bead ring: the bead closes it at the side away from the hole.
            addRing(m, c, normal, dir, hp.major, hp.major, hp.wire, 1.0f, 14, 5, paint);
            addBall(m, c + dir * hp.major, hp.wire * 1.9f, paint, 6, 4);
        }
    }
    for (const JewelRigid& r : rig.rigids) {
        const Paint paint = metalPaint(r.metal);
        if (r.vertex >= 0) {
            const redline::Vertex& v = skinned[size_t(r.vertex)];
            const glm::vec3 n = v.normal;
            const glm::vec3 upW = perpTo(placeDir(headPal, r.upBind), n);
            if (r.piece == JewelPiece::BrowBar) {
                // A curved barbell through the brow: a bead each end, the bar under the skin.
                addBall(m, v.position + n * 0.0013f + upW * 0.0046f, 0.0017f, paint);
                addBall(m, v.position + n * 0.0013f - upW * 0.0046f, 0.0017f, paint);
            } else {
                // A stud: a domed head on the skin.
                const float r0 = r.piece == JewelPiece::NoseStud ? 0.0014f : 0.0021f;
                addBall(m, v.position + n * (r0 * 0.55f), r0, paint);
            }
            continue;
        }
        const glm::mat4 pal = paletteOf(skin, boneMatrices, r.bone);
        glm::vec3 c = placePoint(pal, r.atBind, unit);
        const glm::vec3 axis = placeDir(pal, r.axisBind);
        const glm::vec3 top = perpTo(placeDir(pal, r.upBind), axis);
        const glm::vec3 side = glm::cross(axis, top);
        switch (r.piece) {
        case JewelPiece::Watch: {
            // The band (a metal bracelet), the case on the back of the wrist, its face, bezel, hands and crown.
            addRing(m, c, axis, top, r.radius + 0.0016f, r.radius + 0.0016f, 0.0016f, 4.5f, 28, 6, paint);
            const glm::vec3 caseAt = c + top * (r.radius + 0.0022f);
            addCylinder(m, caseAt, caseAt + top * 0.0085f, 0.0185f, 28, true, paint);
            addRing(m, caseAt + top * 0.0085f, top, axis, 0.0172f, 0.0172f, 0.0016f, 1.0f, 28, 5, paint);
            const Paint dial{r.metal == JewelMetal::Black ? glm::vec3(0.06f) : glm::vec3(0.045f, 0.06f, 0.11f),
                             redline::Material::Plain, 0.0f};
            addCylinder(m, caseAt + top * 0.0082f, caseAt + top * 0.0088f, 0.0158f, 24, true, dial);
            const Paint lume{glm::vec3(0.86f, 0.86f, 0.82f), redline::Material::Plain, 0.0f};
            addCylinder(m, caseAt + top * 0.0089f, caseAt + top * 0.0089f + axis * 0.0105f, 0.0007f, 4, false, lume);
            addCylinder(m, caseAt + top * 0.0090f, caseAt + top * 0.0090f + side * 0.0078f, 0.0008f, 4, false, lume);
            addCylinder(m, caseAt + top * 0.0045f + side * 0.018f, caseAt + top * 0.0045f + side * 0.0215f, 0.0022f, 10, true, paint);
            break;
        }
        case JewelPiece::ChainBracelet: {
            // Curb links round the wrist, hanging loose where gravity pulls the ring.
            c += r.slide;
            constexpr int kLinks = 30;
            for (int k = 0; k < kLinks; ++k) {
                const float u = 2.0f * kPi * float(k) / float(kLinks);
                const glm::vec3 radial = top * std::cos(u) + side * std::sin(u);
                const glm::vec3 tangent = -top * std::sin(u) + side * std::cos(u);
                const float tilt = (k & 1) ? 0.45f : -0.45f;
                const glm::vec3 normal = radial * std::cos(tilt) + axis * std::sin(tilt);
                addRing(m, c + radial * r.radius, normal, tangent, 0.0034f, 0.0022f, 0.0009f, 0.7f, 8, 4, paint);
            }
            break;
        }
        case JewelPiece::SignetRing: {
            addRing(m, c, axis, top, r.radius + 0.0012f, r.radius + 0.0012f, 0.0013f, 1.5f, 22, 6, paint);
            const glm::vec3 faceAt = c + top * (r.radius + 0.0016f);
            addCylinder(m, faceAt, faceAt + top * 0.0024f, 0.0058f, 18, true, paint);
            break;
        }
        default: // pinky ring: a heavy band with a bead set on top
            addRing(m, c, axis, top, r.radius + 0.0016f, r.radius + 0.0016f, 0.0018f, 1.3f, 22, 6, paint);
            addBall(m, c + top * (r.radius + 0.0036f), 0.0024f, metalPaint(JewelMetal::Silver));
            break;
        }
    }
    for (const redline::Vertex& v : m.vertices)
        bounds.include(v.position);
    m.bounds = bounds;
    return bounds;
}

bool jewelAt(const JewelryRig& rig, JewelPiece piece, glm::vec3& out)
{
    for (const JewelChain& ch : rig.chains)
        if (ch.piece == piece && !ch.at.empty()) {
            out = ch.at[0];
            for (const glm::vec3& p : ch.at)
                if (p.y < out.y)
                    out = p;
            return true;
        }
    for (const JewelHoop& hp : rig.hoops)
        if (hp.piece == piece) {
            out = hp.centre;
            return true;
        }
    for (const JewelRigid& r : rig.rigids)
        if (r.piece == piece) {
            out = r.atBind; // bind (checks fit it)
            return true;
        }
    return false;
}

} // namespace sandbox
