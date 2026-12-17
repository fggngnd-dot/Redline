#include "AnimalBody.h"

#include <redline/MeshBuilder.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace sandbox::wildlife {

using redline::LoftRing;
using redline::Material;
using redline::MeshBuilder;

namespace {

constexpr float kPi = 3.14159265f;

constexpr int kParent[AnimalBoneCount] = {
    -1, Pelvis, Chest, Neck, Pelvis,
    Chest, FrontUpperL, FrontLowerL,
    Chest, FrontUpperR, FrontLowerR,
    Pelvis, HindUpperL, HindLowerL,
    Pelvis, HindUpperR, HindLowerR,
};

float smooth01(float x)
{
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

float hash01(uint32_t n)
{
    n = (n ^ 61u) ^ (n >> 16);
    n *= 9u;
    n ^= n >> 4;
    n *= 0x27d4eb2du;
    n ^= n >> 15;
    return float(n & 0xffffffu) / 16777216.0f;
}

// Two unit vectors at right angles to `dir` (and each other).
void sidesOf(const glm::vec3& dir, glm::vec3& a, glm::vec3& b)
{
    const glm::vec3 helper = std::abs(dir.x) > 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
    a = glm::normalize(glm::cross(helper, dir));
    if (glm::dot(a, glm::vec3(1, 0, 0)) < 0.0f && std::abs(dir.x) <= 0.9f)
        a = -a;
    b = glm::normalize(glm::cross(dir, a));
}

float segmentDistance(const glm::vec3& p, const glm::vec3& a, const glm::vec3& b)
{
    const glm::vec3 ab = b - a;
    const float len2 = glm::dot(ab, ab);
    const float t = len2 > 1e-9f ? std::clamp(glm::dot(p - a, ab) / len2, 0.0f, 1.0f) : 0.0f;
    return glm::length(p - (a + ab * t));
}

} // namespace

int animalBoneParent(int bone) { return kParent[std::clamp(bone, 0, AnimalBoneCount - 1)]; }
bool isLegBone(int bone) { return bone >= FrontUpperL; }

// ---------------------------------------------------------------------------
// The skeleton

AnimalSkeleton::AnimalSkeleton(const AnimalLook& look) : m_look(look)
{
    const SpeciesInfo& s = info();
    m_size = look.scale * (look.male ? s.maleScale : 1.0f);
    const float k = m_size;
    const float h = s.shoulderHeight * k, L = s.bodyLength * k, w = s.bodyWidth * k, d = s.bodyDepth * k;
    m_height = h;
    m_length = L;
    m_mass = s.massKg * k * k * k;
    const float st = s.stocky;

    const float rump = h * (st > 0.5f ? 1.0f : 0.97f);
    m_joint[Pelvis] = {0.0f, rump - d * 0.42f, -L * 0.42f};
    m_joint[Chest] = {0.0f, h - d * 0.48f, 0.02f * L};
    m_joint[Neck] = {0.0f, h - d * 0.30f, L * 0.47f};
    const glm::vec3 nd(0.0f, std::sin(s.neckAngle), std::cos(s.neckAngle));
    m_joint[Head] = m_joint[Neck] + nd * (s.neckLength * k);
    glm::vec3 headDir = glm::normalize(glm::vec3(0.0f, -0.55f, 0.85f));
    if (s.tusks)
        headDir = glm::normalize(glm::vec3(0.0f, -0.42f, 0.9f));
    else if (st > 0.5f)
        headDir = glm::normalize(glm::vec3(0.0f, -0.28f, 0.96f));
    else if (s.canid)
        headDir = glm::normalize(glm::vec3(0.0f, -0.32f, 0.95f));
    m_end[Head] = m_joint[Head] + headDir * (s.headLength * k);

    m_joint[Tail] = {0.0f, rump - d * 0.14f, -L * 0.56f};
    glm::vec3 tailDir = glm::normalize(glm::vec3(0.0f, -0.8f, -0.6f));
    if (s.canid)
        tailDir = glm::normalize(glm::vec3(0.0f, -0.72f, -0.7f));
    else if (s.tailLength < 0.13f)
        tailDir = glm::normalize(glm::vec3(0.0f, -0.25f, -0.97f));
    m_end[Tail] = m_joint[Tail] + tailDir * (s.tailLength * k);

    // Legs: three bones each (upper, lower, and the long foot a hoofed
    // animal stands on tiptoe on). Stocky animals stand flatter on big paws.
    for (int side = 0; side < 2; ++side) {
        const float sx = side == 0 ? 1.0f : -1.0f;
        const int fu = side == 0 ? FrontUpperL : FrontUpperR;
        const int hu = side == 0 ? HindUpperL : HindUpperR;
        // Hind: hip, stifle (forward), hock (back), hoof.
        const glm::vec3 hip(sx * w * 0.38f, rump - d * 0.52f, -L * 0.34f);
        const float hy = hip.y;
        const float footFrac = glm::mix(0.27f, 0.12f, st);
        const float upperFrac = glm::mix(0.34f, 0.46f, st);
        m_joint[hu] = hip;
        m_joint[hu + 1] = hip + glm::vec3(0.0f, -hy * upperFrac, hy * glm::mix(0.11f, 0.05f, st));
        m_joint[hu + 2] = {hip.x, hy * footFrac, hip.z - hy * glm::mix(0.12f, 0.02f, st)};
        m_end[hu + 2] = {hip.x, 0.0f, m_joint[hu + 2].z + hy * glm::mix(0.03f, 0.1f, st)};
        // Front: shoulder, elbow (back), knee, hoof.
        const glm::vec3 shoulder(sx * w * 0.33f, h - d * 0.6f, L * 0.36f);
        const float sy = shoulder.y;
        m_joint[fu] = shoulder;
        m_joint[fu + 1] = shoulder + glm::vec3(0.0f, -sy * glm::mix(0.3f, 0.36f, st), -sy * 0.06f);
        m_joint[fu + 2] = {shoulder.x, sy * glm::mix(0.26f, 0.12f, st), shoulder.z - sy * 0.03f};
        m_end[fu + 2] = {shoulder.x, 0.0f, m_joint[fu + 2].z + sy * glm::mix(0.03f, 0.1f, st)};
    }
    // Each bone ends where its child starts.
    m_end[Pelvis] = m_joint[Chest];
    m_end[Chest] = m_joint[Neck];
    m_end[Neck] = m_joint[Head];
    for (int b : {FrontUpperL, FrontUpperR, HindUpperL, HindUpperR}) {
        m_end[b] = m_joint[b + 1];
        m_end[b + 1] = m_joint[b + 2];
    }

    const float lt = s.legThickness * k;
    m_radius[Pelvis] = std::min(w, d) * 0.5f;
    m_radius[Chest] = std::min(w * 1.05f, d) * 0.5f;
    m_radius[Neck] = d * 0.22f;
    m_radius[Head] = s.headLength * k * 0.3f;
    m_radius[Tail] = std::max(0.02f, s.tailLength * k * (s.canid ? 0.16f : 0.12f));
    for (int b : {FrontUpperL, FrontUpperR, HindUpperL, HindUpperR}) {
        m_radius[b] = lt * 1.25f;
        m_radius[b + 1] = lt * 0.7f;
        m_radius[b + 2] = lt * 0.5f;
    }
}

// ---------------------------------------------------------------------------
// Movement

Gait gaitFor(const SpeciesInfo& s, float speed)
{
    if (speed < s.trotSpeed * 0.75f)
        return Gait::Walk;
    if (speed < (s.trotSpeed + s.runSpeed) * 0.45f && s.runGait != Gait::Bound)
        return Gait::Trot;
    return s.runGait;
}

void animate(const AnimalSkeleton& sk, const AnimalMotion& m, AnimalPose& out)
{
    const SpeciesInfo& s = sk.info();
    out = AnimalPose{};
    const Gait gait = gaitFor(s, m.speed);
    // Phase offsets per leg: FL, FR, HL, HR.
    float off[4] = {0.25f, 0.75f, 0.0f, 0.5f}; // walk: the lateral four-beat
    float duty = 0.64f, amp = 0.36f, ref = s.walkSpeed;
    switch (gait) {
    case Gait::Walk: break;
    case Gait::Trot: off[0] = 0.5f; off[1] = 0.0f; off[2] = 0.0f; off[3] = 0.5f; duty = 0.5f; amp = 0.45f; ref = s.trotSpeed; break;
    case Gait::Gallop: off[0] = 0.52f; off[1] = 0.62f; off[2] = 0.0f; off[3] = 0.1f; duty = 0.38f; amp = 0.72f; ref = s.runSpeed * 0.7f; break;
    case Gait::Bound: off[0] = 0.5f; off[1] = 0.56f; off[2] = 0.0f; off[3] = 0.02f; duty = 0.34f; amp = 0.8f; ref = s.runSpeed * 0.6f; break;
    }
    const float moving = smooth01(m.speed / std::max(0.2f, s.walkSpeed * 0.5f));
    amp *= moving * std::clamp(0.55f + 0.45f * m.speed / std::max(ref, 0.1f), 0.0f, 1.15f);
    const glm::vec3 X(1, 0, 0), Y(0, 1, 0);
    auto rx = [&](float a) { return glm::angleAxis(a, X); };

    const int uppers[4] = {FrontUpperL, FrontUpperR, HindUpperL, HindUpperR};
    for (int i = 0; i < 4; ++i) {
        const float ph = m.phase + off[i];
        const float sph = ph - std::floor(ph);
        float swing, lift;
        if (sph < duty) {
            const float u = sph / duty;
            swing = glm::mix(-amp, amp, u);
            lift = 0.0f;
        } else {
            const float u = (sph - duty) / (1.0f - duty);
            swing = glm::mix(amp, -amp, smooth01(u));
            lift = std::sin(kPi * u) * moving;
        }
        const int u = uppers[i];
        const bool front = i < 2;
        if (front) {
            out.local[size_t(u)] = rx(swing * 0.75f - lift * 0.25f);
            out.local[size_t(u + 1)] = rx(lift * 1.25f);
            out.local[size_t(u + 2)] = rx(lift * 0.35f - std::max(0.0f, -swing) * 0.15f);
        } else {
            out.local[size_t(u)] = rx(swing * 0.7f - lift * 0.35f);
            out.local[size_t(u + 1)] = rx(lift * 0.85f);
            out.local[size_t(u + 2)] = rx(-lift * 0.7f + std::max(0.0f, swing) * 0.2f);
        }
    }

    // The body bobs and, at a gallop, flexes and rocks.
    const float tau = 2.0f * kPi;
    const float h = sk.height();
    if (gait == Gait::Gallop || gait == Gait::Bound) {
        out.rootOffset.y = std::sin(tau * m.phase) * 0.05f * h * moving;
        out.local[Pelvis] = rx(std::sin(tau * m.phase + 0.6f) * 0.09f * moving);
        out.local[Chest] = rx(std::sin(tau * m.phase + 2.2f) * 0.12f * moving);
    } else {
        out.rootOffset.y = -std::abs(std::sin(tau * m.phase * 2.0f)) * 0.015f * h * moving;
        out.local[Pelvis] = glm::angleAxis(std::sin(tau * m.phase) * 0.03f * moving, glm::vec3(0, 0, 1));
    }
    // Lean into turns and bend the spine round them.
    const float bend = std::clamp(m.turn * 0.12f, -0.25f, 0.25f);
    out.local[Chest] = glm::angleAxis(bend, Y) * out.local[Chest];

    // Rearing up on the hind legs (a bear standing to look, or to swipe).
    if (m.rear > 0.0f) {
        const float r = smooth01(m.rear);
        out.local[Pelvis] = rx(-1.05f * r) * out.local[Pelvis];
        out.rootOffset += glm::vec3(0.0f, h * 0.2f * r, -sk.length() * 0.25f * r);
        for (int b : {HindUpperL, HindUpperR}) {
            out.local[size_t(b)] = rx(0.9f * r) * out.local[size_t(b)];
            out.local[size_t(b + 1)] = rx(0.25f * r) * out.local[size_t(b + 1)];
        }
        for (int b : {FrontUpperL, FrontUpperR}) {
            out.local[size_t(b)] = rx(-0.4f * r) * out.local[size_t(b)];
            out.local[size_t(b + 1)] = rx(0.9f * r) * out.local[size_t(b + 1)];
        }
    }

    // Neck and head: grazing, alert, looking round, bobbing with the walk.
    float neck = 0.0f, head = 0.0f;
    neck += m.graze * (1.0f + 0.25f * (1.0f - s.neckAngle));
    head += m.graze * 0.55f;
    neck -= m.alert * 0.32f;
    head -= m.alert * 0.12f;
    if (gait == Gait::Gallop)
        neck += 0.35f * moving;
    neck += std::sin(tau * m.phase * 2.0f) * 0.05f * moving;
    // A little idle life: chewing, a glance, an ear twitch shows as a head turn.
    const float idle = (1.0f - moving) * (1.0f - m.alert);
    const float glance = std::sin(m.time * 0.37f) * std::sin(m.time * 0.23f + 1.0f) * 0.45f * idle;
    neck += m.lunge * -0.25f;
    head += m.lunge * -0.45f + std::sin(m.time * 7.0f) * 0.02f * m.graze;
    const float yaw = std::clamp(m.headYaw + glance, -1.4f, 1.4f);
    out.local[Neck] = glm::angleAxis(yaw * 0.6f, Y) * rx(neck);
    out.local[Head] = glm::angleAxis(yaw * 0.4f, Y) * rx(head);

    // Tail: a lazy swish, up in alarm (the whitetail's flag), streaming behind at a run.
    const float swish = std::sin(m.time * 2.3f) * 0.25f * (1.0f - m.tailUp);
    float lift = m.tailUp * 1.45f;
    if (s.canid)
        lift = std::max(lift, 0.55f * moving * (gait == Gait::Gallop ? 1.0f : 0.4f));
    out.local[Tail] = glm::angleAxis(swish, Y) * rx(lift);
}

void deathPose(const AnimalSkeleton& sk, float side, AnimalPose& out)
{
    out = AnimalPose{};
    const float sgn = side >= 0.0f ? 1.0f : -1.0f;
    // Lying on its side: the body rolled 90 degrees, legs out stiff, neck stretched.
    out.local[Pelvis] = glm::angleAxis(sgn * 1.5f, glm::vec3(0, 0, 1));
    out.rootOffset = glm::vec3(0.0f, -sk.height() * 0.55f + sk.radius(Chest) * 0.9f, 0.0f);
    out.local[Neck] = glm::angleAxis(-0.4f, glm::vec3(1, 0, 0)) * glm::angleAxis(sgn * 0.3f, glm::vec3(0, 0, 1));
    out.local[Head] = glm::angleAxis(0.2f, glm::vec3(1, 0, 0));
    for (int b : {FrontUpperL, FrontUpperR})
        out.local[size_t(b)] = glm::angleAxis(-0.5f, glm::vec3(1, 0, 0));
    for (int b : {HindUpperL, HindUpperR})
        out.local[size_t(b)] = glm::angleAxis(0.6f, glm::vec3(1, 0, 0));
}

void poseToWorld(const AnimalSkeleton& sk, const AnimalPose& pose, const glm::vec3& feet, const glm::quat& facing,
                 AnimalBones& out)
{
    for (int b = 0; b < AnimalBoneCount; ++b) {
        BoneTransform& t = out[size_t(b)];
        const int p = kParent[b];
        if (p < 0) {
            t.position = feet + facing * (sk.joint(b) + pose.rootOffset);
            t.rotation = facing * pose.local[size_t(b)];
        } else {
            const BoneTransform& pt = out[size_t(p)];
            t.position = pt.position + pt.rotation * (sk.joint(b) - sk.joint(p));
            t.rotation = glm::normalize(pt.rotation * pose.local[size_t(b)]);
        }
    }
}

void animalSkinMatrices(const AnimalSkeleton& /*skeleton*/, const AnimalBones& bones, const glm::vec3& anchor,
                        std::vector<glm::mat4>& out)
{
    out.resize(AnimalBoneCount);
    for (int b = 0; b < AnimalBoneCount; ++b) {
        const BoneTransform& t = bones[size_t(b)];
        glm::mat4 m = glm::mat4_cast(t.rotation);
        m[3] = glm::vec4(t.position - anchor, 1.0f);
        out[size_t(b)] = m;
    }
}

int raycastAnimal(const AnimalSkeleton& sk, const AnimalBones& bones, const glm::vec3& from, const glm::vec3& dir,
                  float maxDistance, float& distance, glm::vec3& normal)
{
    int best = -1;
    distance = maxDistance;
    for (int b = 0; b < AnimalBoneCount; ++b) {
        const BoneTransform& t = bones[size_t(b)];
        const glm::vec3 a = t.position;
        const glm::vec3 e = t.position + t.rotation * (sk.end(b) - sk.joint(b));
        const float r = sk.radius(b);
        // Ray against a capsule: march the closest approach, good enough for bullets.
        const glm::vec3 ab = e - a;
        const float abLen2 = std::max(glm::dot(ab, ab), 1e-8f);
        // Closest points between the ray and the segment.
        const glm::vec3 w0 = from - a;
        const float bdot = glm::dot(dir, ab), d = glm::dot(dir, w0), e2 = glm::dot(ab, w0);
        const float denom = abLen2 - bdot * bdot;
        float sRay = denom > 1e-8f ? (bdot * e2 - abLen2 * d) / denom : -d;
        sRay = std::clamp(sRay, 0.0f, distance);
        float tSeg = std::clamp((glm::dot(from + dir * sRay - a, ab)) / abLen2, 0.0f, 1.0f);
        const glm::vec3 c = a + ab * tSeg;
        // Sphere at the closest segment point.
        const glm::vec3 oc = from - c;
        const float bb = glm::dot(oc, dir), cc = glm::dot(oc, oc) - r * r;
        const float disc = bb * bb - cc;
        if (disc < 0.0f)
            continue;
        const float hit = -bb - std::sqrt(disc);
        if (hit < 0.0f || hit >= distance)
            continue;
        distance = hit;
        normal = glm::normalize(from + dir * hit - c);
        best = b;
    }
    return best;
}

glm::vec3 vitalsPoint(const AnimalSkeleton& sk, const AnimalBones& bones)
{
    const BoneTransform& c = bones[Chest];
    const glm::vec3 local = glm::mix(sk.joint(Chest), sk.end(Chest), 0.55f) + glm::vec3(0.0f, -sk.radius(Chest) * 0.35f, 0.0f);
    return c.position + c.rotation * (local - sk.joint(Chest));
}

// ---------------------------------------------------------------------------
// The body mesh

namespace {

enum class Part { Body, Neck, Head, Muzzle, Ear, Eye, Nose, Tail, Leg, Hoof, Antler, Tusk };

struct PartRange {
    size_t first, last;
    Part part;
    std::vector<int> bones; // candidate bones for its skin weights
};

class BodyBuilder {
public:
    BodyBuilder(const AnimalSkeleton& sk, bool detailed) : m_sk(sk), m_s(sk.info()), m_detailed(detailed) {}

    redline::SkinnedMeshData build()
    {
        torso();
        neckAndHead();
        tail();
        for (int u : {FrontUpperL, FrontUpperR})
            leg(u, true);
        for (int u : {HindUpperL, HindUpperR})
            leg(u, false);
        if (m_s.antlersOnMales && m_sk.look().male)
            for (float side : {1.0f, -1.0f})
                antler(side);
        if (m_s.tusks)
            for (float side : {1.0f, -1.0f})
                tusk(side);
        return finish();
    }

private:
    int seg(int detailed, int light) const { return m_detailed ? detailed : light; }

    void begin() { m_start = m_mb.vertexCount(); }
    void end(Part part, std::vector<int> bones) { m_parts.push_back({m_start, m_mb.vertexCount(), part, std::move(bones)}); }

    void torso()
    {
        const float k = m_sk.size();
        const float L = m_sk.length(), w = m_s.bodyWidth * k, d = m_s.bodyDepth * k, h = m_sk.height();
        const float rump = m_sk.joint(Pelvis).y + d * 0.42f;
        // Profile along the body: z (fraction of L from the rump), half width, half depth, top line.
        struct P { float z, w, d, top; };
        std::vector<P> prof = {
            {-0.62f, 0.12f, 0.16f, 0.94f}, {-0.58f, 0.52f, 0.62f, 0.985f}, {-0.50f, 0.82f, 0.86f, 1.0f},
            {-0.38f, 0.96f, 0.95f, 1.0f},  {-0.22f, 0.92f, 0.86f, 0.995f}, {-0.05f, 0.9f, 0.86f, 0.99f},
            {0.12f, 0.98f, 0.96f, 1.0f},   {0.28f, 1.0f, 1.0f, 1.0f},      {0.42f, 0.92f, 0.98f, 1.0f},
            {0.52f, 0.72f, 0.82f, 0.98f},  {0.58f, 0.34f, 0.5f, 0.9f},
        };
        const bool hump = m_s.hump;
        std::vector<LoftRing> rings;
        for (const P& p : prof) {
            const float z = p.z * L;
            // The back line runs from the rump to the withers.
            const float t = std::clamp((p.z + 0.6f) / 1.2f, 0.0f, 1.0f);
            float top = glm::mix(rump, h, t) * p.top;
            float hd = d * 0.5f * p.d;
            // A deer's belly tucks up at the flank; a bear's hangs.
            if (p.z > -0.3f && p.z < 0.1f)
                hd *= glm::mix(0.9f, 1.0f, m_s.stocky);
            if (hump && p.z > 0.2f && p.z < 0.5f) {
                top += d * 0.12f;
                hd += d * 0.06f;
            }
            rings.push_back({{0.0f, top - hd, z}, w * 0.5f * p.w, hd, glm::vec3(1.0f)});
        }
        begin();
        m_mb.loft(rings, {1, 0, 0}, {0, 1, 0}, seg(22, 10), Material::Plain);
        end(Part::Body, {Pelvis, Chest, Neck, HindUpperL, HindUpperR, FrontUpperL, FrontUpperR, Tail});
    }

    void neckAndHead()
    {
        const float k = m_sk.size();
        const float d = m_s.bodyDepth * k, w = m_s.bodyWidth * k;
        const glm::vec3 n0 = m_sk.joint(Neck), n1 = m_sk.joint(Head);
        const glm::vec3 nd = glm::normalize(n1 - n0);
        glm::vec3 a, b;
        sidesOf(nd, a, b);
        const float headR = m_sk.radius(Head);
        const float nl = glm::length(n1 - n0);
        // The neck: thick where it joins the shoulders, narrowing to the head.
        std::vector<LoftRing> neck = {
            {n0 - nd * (d * 0.3f), w * 0.36f, d * 0.4f, glm::vec3(1)},
            {n0 + nd * (nl * 0.15f), w * 0.3f, d * 0.34f, glm::vec3(1)},
            {n0 + nd * (nl * 0.55f), w * 0.22f, d * 0.26f, glm::vec3(1)},
            {n1 + nd * (headR * 0.2f), headR * 0.85f, headR * 1.0f, glm::vec3(1)},
        };
        if (m_s.stocky > 0.5f || m_s.tusks) // bears and boar: hardly any neck to speak of
            for (LoftRing& r : neck) {
                r.ra *= 1.25f;
                r.rb *= 1.2f;
            }
        if (m_sk.look().species == SpeciesId::Elk) // a shaggy mane
            for (size_t i = 1; i < 3; ++i)
                neck[i].rb *= 1.18f;
        begin();
        m_mb.loft(neck, a, b, seg(16, 8), Material::Plain, false, false);
        end(Part::Neck, {Chest, Neck, Head});

        // The head: skull to the tip of the nose.
        const glm::vec3 h0 = m_sk.joint(Head), h1 = m_sk.end(Head);
        const glm::vec3 hd = glm::normalize(h1 - h0);
        sidesOf(hd, a, b);
        const float hl = glm::length(h1 - h0);
        float muzzleW = 0.45f, muzzleH = 0.5f;
        if (m_s.canid) { muzzleW = 0.32f; muzzleH = 0.34f; }
        if (m_s.stocky > 0.5f) { muzzleW = 0.42f; muzzleH = 0.42f; }
        if (m_s.tusks) { muzzleW = 0.42f; muzzleH = 0.48f; }
        if (m_s.longEars) { muzzleW = 0.6f; muzzleH = 0.62f; }
        const float skullW = headR * (m_s.stocky > 0.5f ? 1.25f : 1.0f), skullH = headR * 1.05f;
        std::vector<LoftRing> head = {
            {h0 - hd * (headR * 0.55f), skullW * 0.55f, skullH * 0.6f, glm::vec3(1)},
            {h0 - hd * (headR * 0.1f), skullW * 0.98f, skullH * 1.0f, glm::vec3(1)},
            {h0 + hd * (hl * 0.3f), skullW * 0.9f, skullH * 0.88f, glm::vec3(1)},
            {h0 + hd * (hl * 0.62f) - b * (headR * 0.08f), skullW * muzzleW * 1.3f, skullH * muzzleH * 1.25f, glm::vec3(1)},
            {h0 + hd * (hl * 0.9f) - b * (headR * 0.12f), skullW * muzzleW, skullH * muzzleH, glm::vec3(1)},
            {h0 + hd * (hl * 1.0f) - b * (headR * 0.14f), skullW * muzzleW * 0.55f, skullH * muzzleH * 0.55f, glm::vec3(1)},
        };
        begin();
        m_mb.loft(head, a, b, seg(16, 8), Material::Plain);
        end(Part::Head, {Head});

        // Nose and eyes.
        const glm::vec3 tip = h0 + hd * hl - b * (headR * 0.14f);
        begin();
        if (m_s.tusks) { // a boar's flat disc of a snout
            m_mb.ellipsoid(tip, glm::vec3(skullW * muzzleW * 0.62f, skullH * muzzleH * 0.6f, headR * 0.08f), glm::vec3(1),
                           Material::Plain, seg(12, 6), seg(6, 4));
        } else {
            m_mb.ellipsoid(tip + hd * (headR * 0.02f), glm::vec3(skullW * muzzleW * 0.45f, skullH * muzzleH * 0.38f, headR * 0.12f),
                           glm::vec3(1), Material::Plain, seg(10, 6), seg(6, 4));
        }
        end(Part::Nose, {Head});
        if (m_detailed)
            for (float side : {1.0f, -1.0f}) {
                const glm::vec3 eye = h0 + hd * (hl * 0.3f) + a * (side * skullW * 0.78f) + b * (skullH * 0.35f);
                begin();
                m_mb.ellipsoid(eye, glm::vec3(headR * 0.14f), glm::vec3(1), Material::Plain, 8, 6);
                end(Part::Eye, {Head});
            }

        // Ears.
        for (float side : {1.0f, -1.0f}) {
            glm::vec3 base = h0 + hd * (-headR * 0.05f) + a * (side * skullW * 0.55f) + b * (skullH * 0.75f);
            glm::vec3 dir;
            float len, wid;
            if (m_s.longEars) { dir = glm::normalize(b * 1.0f + a * (side * 0.25f) - hd * 0.45f); len = headR * 3.4f; wid = headR * 0.5f; }
            else if (m_s.canid) { dir = glm::normalize(b * 1.0f + a * (side * 0.3f) - hd * 0.1f); len = headR * 1.35f; wid = headR * 0.55f; }
            else if (m_s.stocky > 0.5f) { dir = glm::normalize(b + a * (side * 0.5f)); len = headR * 0.55f; wid = headR * 0.38f; }
            else if (m_s.tusks) { dir = glm::normalize(b * 0.7f + a * (side * 0.6f) + hd * 0.3f); len = headR * 1.0f; wid = headR * 0.5f; }
            else { dir = glm::normalize(b * 0.55f + a * (side * 1.0f) - hd * 0.2f); len = headR * 1.8f; wid = headR * 0.65f; } // deer: big, out to the side
            glm::vec3 ea, eb;
            sidesOf(dir, ea, eb);
            // Flatten the ear: wide one way, thin the other (facing forward).
            const glm::vec3 flatA = glm::normalize(glm::cross(dir, hd)), flatB = glm::normalize(glm::cross(dir, flatA));
            std::vector<LoftRing> ear = {
                {base, wid * 0.55f, wid * 0.22f, glm::vec3(1)},
                {base + dir * (len * 0.4f), wid, wid * 0.25f, glm::vec3(1)},
                {base + dir * (len * 0.8f), wid * 0.6f, wid * 0.16f, glm::vec3(1)},
                {base + dir * len, wid * (m_s.canid ? 0.08f : 0.22f), wid * 0.06f, glm::vec3(1)},
            };
            begin();
            m_mb.loft(ear, flatA, flatB, seg(10, 6), Material::Plain);
            end(Part::Ear, {Head});
        }
    }

    void tail()
    {
        const glm::vec3 t0 = m_sk.joint(Tail), t1 = m_sk.end(Tail);
        const glm::vec3 td = glm::normalize(t1 - t0);
        glm::vec3 a, b;
        sidesOf(td, a, b);
        const float tl = glm::length(t1 - t0);
        const float r = m_sk.radius(Tail);
        std::vector<LoftRing> rings;
        if (m_s.canid) { // bushy
            rings = {{t0 - td * (r * 0.5f), r * 0.5f, r * 0.5f, glm::vec3(1)}, {t0 + td * (tl * 0.15f), r * 0.75f, r * 0.75f, glm::vec3(1)},
                     {t0 + td * (tl * 0.5f), r * 1.15f, r * 1.1f, glm::vec3(1)}, {t0 + td * (tl * 0.82f), r * 0.95f, r * 0.9f, glm::vec3(1)},
                     {t1, r * 0.25f, r * 0.25f, glm::vec3(1)}};
        } else if (m_s.longEars) { // a cotton ball
            begin();
            m_mb.ellipsoid(t0 + td * (tl * 0.4f), glm::vec3(r * 1.6f), glm::vec3(1), Material::Plain, seg(10, 6), seg(6, 4));
            end(Part::Tail, {Tail});
            return;
        } else if (m_sk.look().species == SpeciesId::Whitetail) { // broad and flat
            rings = {{t0 - td * (r * 0.4f), r * 0.8f, r * 0.5f, glm::vec3(1)}, {t0 + td * (tl * 0.4f), r * 1.5f, r * 0.55f, glm::vec3(1)},
                     {t0 + td * (tl * 0.85f), r * 1.2f, r * 0.45f, glm::vec3(1)}, {t1, r * 0.3f, r * 0.2f, glm::vec3(1)}};
        } else { // thin, with a tassel (boar), or a stub (bear, elk)
            rings = {{t0 - td * (r * 0.4f), r * 0.9f, r * 0.9f, glm::vec3(1)}, {t0 + td * (tl * 0.5f), r * 0.6f, r * 0.6f, glm::vec3(1)},
                     {t1, r * 0.3f, r * 0.3f, glm::vec3(1)}};
        }
        begin();
        m_mb.loft(rings, a, b, seg(10, 6), Material::Plain);
        end(Part::Tail, {Tail, Pelvis});
    }

    void leg(int upper, bool front)
    {
        const float k = m_sk.size();
        const float lt = m_s.legThickness * k;
        const float st = m_s.stocky;
        const glm::vec3 j0 = m_sk.joint(upper), j1 = m_sk.joint(upper + 1), j2 = m_sk.joint(upper + 2), j3 = m_sk.end(upper + 2);
        const float w = m_s.bodyWidth * k, L = m_sk.length(), d = m_s.bodyDepth * k;
        // The big muscles at the top (haunch, shoulder) blend into the body.
        const float topW = front ? w * 0.2f : w * 0.26f;
        const float topL = front ? L * 0.13f : L * 0.17f;
        const float side = j0.x > 0.0f ? 1.0f : -1.0f;
        const glm::vec3 inward(-side * lt * 0.3f, 0, 0);
        std::vector<LoftRing> rings = {
            {j0 + glm::vec3(0.0f, d * 0.18f, 0.0f) + inward, topW * 0.8f, topL * 0.8f, glm::vec3(1)},
            {j0 + inward * 0.5f, topW, topL, glm::vec3(1)},
            {glm::mix(j0, j1, 0.55f), lt * glm::mix(1.15f, 1.35f, st), lt * glm::mix(1.45f, 1.5f, st), glm::vec3(1)},
            {j1, lt * glm::mix(0.68f, 1.05f, st), lt * glm::mix(0.8f, 1.1f, st), glm::vec3(1)},
            {glm::mix(j1, j2, 0.5f), lt * glm::mix(0.5f, 0.95f, st), lt * glm::mix(0.6f, 0.95f, st), glm::vec3(1)},
            {j2, lt * glm::mix(0.42f, 0.85f, st), lt * glm::mix(0.5f, 0.85f, st), glm::vec3(1)},
            {glm::mix(j2, j3, 0.55f), lt * glm::mix(0.33f, 0.8f, st), lt * glm::mix(0.36f, 0.8f, st), glm::vec3(1)},
            {j3 + glm::vec3(0.0f, lt * glm::mix(0.6f, 0.5f, st), 0.0f), lt * glm::mix(0.36f, 0.85f, st), lt * glm::mix(0.4f, 0.9f, st), glm::vec3(1)},
        };
        begin();
        m_mb.loft(rings, {1, 0, 0}, {0, 0, 1}, seg(12, 6), Material::Plain);
        end(Part::Leg, {front ? Chest : Pelvis, upper, upper + 1, upper + 2});
        // Hoof or paw.
        const glm::vec3 foot = j3 + glm::vec3(0.0f, lt * 0.25f, lt * 0.15f);
        begin();
        if (st > 0.5f || m_s.canid || m_s.longEars)
            m_mb.ellipsoid(foot + glm::vec3(0.0f, 0.0f, lt * 0.35f), glm::vec3(lt * glm::mix(0.6f, 1.0f, st), lt * 0.42f, lt * glm::mix(0.9f, 1.35f, st)),
                           glm::vec3(1), Material::Plain, seg(10, 6), seg(6, 4));
        else
            m_mb.loft({{foot + glm::vec3(0, lt * 0.35f, -lt * 0.05f), lt * 0.4f, lt * 0.45f, glm::vec3(1)},
                       {foot + glm::vec3(0, -lt * 0.25f, lt * 0.12f), lt * 0.5f, lt * 0.62f, glm::vec3(1)}},
                      {1, 0, 0}, {0, 0, 1}, seg(10, 6), Material::Plain);
        end(Part::Hoof, {upper + 2});
    }

    void antler(float side)
    {
        // A main beam sweeping up, back and out, then forward; tines rise off it.
        const float k = m_sk.size();
        const bool elk = m_sk.look().species == SpeciesId::Elk;
        const glm::vec3 h0 = m_sk.joint(Head), h1 = m_sk.end(Head);
        const glm::vec3 hd = glm::normalize(h1 - h0);
        glm::vec3 a, b;
        sidesOf(hd, a, b);
        const float headR = m_sk.radius(Head);
        const glm::vec3 base = h0 + hd * (headR * 0.15f) + a * (side * headR * 0.45f) + b * (headR * 0.85f);
        const float L = elk ? 1.15f * k : 0.55f * k;
        const float r0 = elk ? 0.03f * k : 0.017f * k;
        const glm::vec3 up(0, 1, 0), out = glm::vec3(side, 0, 0), fwd(0, 0, 1);
        std::vector<glm::vec3> beam;
        const int steps = 7;
        for (int i = 0; i <= steps; ++i) {
            const float t = float(i) / float(steps);
            glm::vec3 p;
            if (elk) // long beams back over the shoulders
                p = base + (up * (0.85f * t) + out * (0.35f * std::sin(t * 2.2f)) - fwd * (0.55f * std::sin(t * 2.6f))) * L;
            else     // a whitetail's beam curves out and forward
                p = base + (up * (0.45f * std::sin(t * 1.7f)) + out * (0.55f * std::sin(t * 1.9f)) - fwd * (0.15f * t) +
                            fwd * (0.65f * t * t)) * L;
            beam.push_back(p);
        }
        const glm::vec3 bone(0.72f, 0.64f, 0.5f);
        auto tube = [&](const std::vector<glm::vec3>& pts, float rStart, float rEnd) {
            std::vector<LoftRing> rings;
            for (size_t i = 0; i < pts.size(); ++i) {
                const float t = float(i) / float(pts.size() - 1);
                const float r = glm::mix(rStart, rEnd, t);
                rings.push_back({pts[i], r, r, bone});
            }
            const glm::vec3 dir = glm::normalize(pts.back() - pts.front());
            glm::vec3 sa, sb;
            sidesOf(dir, sa, sb);
            m_mb.loft(rings, sa, sb, seg(7, 4), Material::Plain);
        };
        begin();
        tube(beam, r0, r0 * 0.35f);
        Random rng(m_sk.look().seed * 7u + (side > 0 ? 1u : 2u));
        const int points = std::max(1, m_sk.look().antlerPoints - 1);
        for (int i = 0; i < points; ++i) {
            const float t = glm::mix(elk ? 0.12f : 0.25f, 0.85f, float(i) / float(std::max(points - 1, 1)));
            const float ft = t * float(steps);
            const int ii = std::min(int(ft), steps - 1);
            const glm::vec3 p = glm::mix(beam[size_t(ii)], beam[size_t(ii + 1)], ft - float(ii));
            const float tl = L * (elk ? (i == 0 ? 0.32f : 0.26f) : 0.3f) * rng.range(0.75f, 1.1f);
            glm::vec3 dir = glm::normalize(up * 1.0f + fwd * (elk ? 0.55f : 0.15f) + out * (0.1f * rng.range(-1.0f, 1.0f)));
            if (elk && i == 0)
                dir = glm::normalize(fwd * 1.0f + up * 0.35f); // the brow tine points forward
            tube({p, p + dir * (tl * 0.5f) + out * (tl * 0.05f), p + dir * tl}, r0 * 0.65f, r0 * 0.18f);
        }
        end(Part::Antler, {Head});
    }

    void tusk(float side)
    {
        const glm::vec3 h0 = m_sk.joint(Head), h1 = m_sk.end(Head);
        const glm::vec3 hd = glm::normalize(h1 - h0);
        glm::vec3 a, b;
        sidesOf(hd, a, b);
        const float headR = m_sk.radius(Head);
        const glm::vec3 base = h0 + hd * (glm::length(h1 - h0) * 0.78f) + a * (side * headR * 0.32f) - b * (headR * 0.2f);
        const float l = headR * 0.7f;
        begin();
        m_mb.loft({{base, l * 0.12f, l * 0.12f, glm::vec3(1)},
                   {base + a * (side * l * 0.35f) + b * (l * 0.3f), l * 0.09f, l * 0.09f, glm::vec3(1)},
                   {base + a * (side * l * 0.45f) + b * (l * 0.85f) - hd * (l * 0.2f), l * 0.02f, l * 0.02f, glm::vec3(1)}},
                  a, b, 6, Material::Plain);
        end(Part::Tusk, {Head});
    }

    glm::vec3 colourAt(const PartRange& part, const redline::Vertex& v, size_t index) const
    {
        const Coat& c = m_s.coat;
        const glm::vec3 p = v.position, n = v.normal;
        glm::vec3 col;
        const float up = n.y;
        auto shade = [&](glm::vec3 back, glm::vec3 side, glm::vec3 belly) {
            return up > 0.0f ? glm::mix(side, back, smooth01(up / 0.75f)) : glm::mix(side, belly, smooth01(-up / 0.6f));
        };
        switch (part.part) {
        case Part::Body: {
            col = shade(c.back, c.side, c.belly);
            // Elk and deer: a pale rump patch around the tail.
            if (m_sk.look().species == SpeciesId::Elk && p.z < -m_sk.length() * 0.45f)
                col = glm::mix(col, c.tailTop, smooth01((-m_sk.length() * 0.45f - p.z) / (m_sk.length() * 0.08f)));
            if (m_sk.look().species == SpeciesId::Elk && p.z > m_sk.length() * 0.4f)
                col *= 0.7f; // dark chest
            break;
        }
        case Part::Neck: {
            col = shade(c.back, c.side, c.belly);
            if (m_sk.look().species == SpeciesId::Elk)
                col = shade(c.back * 0.6f, c.back * 0.75f, c.back * 0.55f);
            if (m_sk.look().species == SpeciesId::Whitetail && up < -0.4f)
                col = glm::mix(col, c.belly, 0.7f); // white throat
            break;
        }
        case Part::Head: {
            const glm::vec3 h0 = m_sk.joint(Head), h1 = m_sk.end(Head);
            const float t = glm::dot(p - h0, glm::normalize(h1 - h0)) / glm::length(h1 - h0);
            col = shade(c.back, c.side, c.belly);
            col = glm::mix(col, c.muzzle, smooth01((t - 0.45f) / 0.3f));
            if (m_s.canid && up < -0.2f)
                col = glm::mix(col, c.belly, 0.6f);
            break;
        }
        case Part::Ear: col = m_s.canid ? c.back * 0.8f : glm::mix(c.side, c.belly, n.z > 0.3f ? 0.5f : 0.0f); break;
        case Part::Eye: col = glm::vec3(0.02f, 0.015f, 0.01f); break;
        case Part::Nose: col = m_s.tusks ? glm::vec3(0.35f, 0.25f, 0.24f) : glm::vec3(0.04f, 0.035f, 0.035f); break;
        case Part::Tail: {
            col = up >= 0.0f ? c.tailTop : c.tailUnder;
            if (m_s.canid) {
                const float t = glm::length(p - m_sk.joint(Tail)) / std::max(glm::length(m_sk.end(Tail) - m_sk.joint(Tail)), 0.01f);
                if (t > 0.85f)
                    col = m_sk.look().species == SpeciesId::RedFox ? glm::vec3(0.95f) : glm::vec3(0.05f); // white or black tip
            }
            break;
        }
        case Part::Leg: {
            const float top = std::max(m_sk.joint(part.bones[1]).y, 0.01f);
            const float t = p.y / top;
            col = glm::mix(c.legs, shade(c.back, c.side, c.belly), smooth01((t - 0.35f) / 0.45f));
            if (m_sk.look().species == SpeciesId::Whitetail && t < 0.12f)
                col = glm::mix(col, glm::vec3(0.9f), 0.5f);
            break;
        }
        case Part::Hoof: col = m_s.stocky > 0.5f || m_s.canid || m_s.longEars ? c.legs * 0.6f : glm::vec3(0.07f, 0.06f, 0.05f); break;
        case Part::Antler: col = v.color; break;
        case Part::Tusk: col = glm::vec3(0.88f, 0.84f, 0.72f); break;
        case Part::Muzzle: col = c.muzzle; break;
        }
        const AnimalLook& look = m_sk.look();
        if (part.part != Part::Eye && part.part != Part::Nose && part.part != Part::Hoof && part.part != Part::Antler &&
            part.part != Part::Tusk) {
            if (look.albino)
                col = glm::mix(glm::vec3(0.93f, 0.92f, 0.88f), col, 0.08f);
            col *= look.tint;
            // Hair-to-hair variation, so the coat isn't a flat colour.
            const float n1 = hash01(uint32_t(index) * 2654435761u + look.seed);
            col *= 1.0f + (n1 - 0.5f) * 2.0f * c.speckle;
        }
        return glm::clamp(col, glm::vec3(0.0f), glm::vec3(1.0f));
    }

    redline::SkinnedMeshData finish()
    {
        redline::SkinnedMeshData out;
        out.bindPose = std::move(m_mb.data());
        auto& verts = out.bindPose.vertices;
        out.weights.resize(verts.size());
        out.inverseBind.resize(AnimalBoneCount);
        for (int b = 0; b < AnimalBoneCount; ++b) {
            glm::mat4 m(1.0f);
            m[3] = glm::vec4(-m_sk.joint(b), 1.0f);
            out.inverseBind[size_t(b)] = m;
        }
        for (const PartRange& part : m_parts)
            for (size_t i = part.first; i < part.last; ++i) {
                redline::Vertex& v = verts[i];
                v.color = colourAt(part, v, i);
                v.material = float(Material::Plain);
                // Skin weights: the nearest of the part's bones, blended smoothly.
                std::array<std::pair<float, int>, 8> cand{};
                size_t nc = 0;
                for (int b : part.bones) {
                    if (nc >= cand.size())
                        break;
                    float dist = segmentDistance(v.position, m_sk.joint(b), m_sk.end(b));
                    // Bones of the body are fat: measure from their surface.
                    dist = std::max(0.0f, dist - m_sk.radius(b) * 0.5f) + 0.01f * m_sk.size();
                    cand[nc++] = {dist, b};
                }
                for (size_t a = 1; a < nc; ++a) // insertion sort: a handful at most
                    for (size_t c = a; c > 0 && cand[c].first < cand[c - 1].first; --c)
                        std::swap(cand[c], cand[c - 1]);
                redline::SkinWeights sw;
                float total = 0.0f;
                const size_t use = std::min<size_t>(nc, 3);
                for (size_t c = 0; c < use; ++c) {
                    const float wgt = 1.0f / std::pow(cand[c].first, 3.0f);
                    sw.bone[c] = uint8_t(cand[c].second);
                    sw.weight[c] = wgt;
                    total += wgt;
                }
                for (size_t c = 0; c < use; ++c)
                    sw.weight[c] /= total;
                // Rigid parts follow one bone exactly.
                if (part.part == Part::Hoof || part.part == Part::Antler || part.part == Part::Eye || part.part == Part::Ear ||
                    part.part == Part::Nose || part.part == Part::Tusk || part.part == Part::Head) {
                    sw = {};
                    sw.bone[0] = uint8_t(part.bones[0]);
                    sw.weight[0] = 1.0f;
                }
                out.weights[i] = sw;
            }
        return out;
    }

    // A tiny PCG for antler variety (no dependency on the game's Random.h layout).
    class Random {
    public:
        explicit Random(uint32_t seed) : m_state(seed * 747796405u + 2891336453u) {}
        float range(float lo, float hi)
        {
            m_state = m_state * 747796405u + 2891336453u;
            uint32_t w = ((m_state >> ((m_state >> 28u) + 4u)) ^ m_state) * 277803737u;
            w = (w >> 22u) ^ w;
            return lo + (hi - lo) * float(w & 0xffffffu) / 16777216.0f;
        }

    private:
        uint32_t m_state;
    };

    const AnimalSkeleton& m_sk;
    const SpeciesInfo& m_s;
    bool m_detailed;
    MeshBuilder m_mb;
    size_t m_start = 0;
    std::vector<PartRange> m_parts;
};

} // namespace

redline::SkinnedMeshData buildAnimalMesh(const AnimalSkeleton& skeleton, bool detailed)
{
    BodyBuilder b(skeleton, detailed);
    return b.build();
}

} // namespace sandbox::wildlife
