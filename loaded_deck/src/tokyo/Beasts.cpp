#include "Beasts.h"

#include "../Geo.h"

#include <algorithm>
#include <atomic>
#include <functional>
#include <thread>

namespace deck::tokyo {
using redline::Material;

namespace {
constexpr glm::vec3 X{1, 0, 0}, Y{0, 1, 0}, Z{0, 0, 1};
glm::quat about(float a, const glm::vec3& axis) { return glm::angleAxis(a, axis); }
float ease(float t) { t = std::clamp(t, 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }

// --- The skeleton: the same for both, faces +z, feet at y = 0 ---------------
enum Bone : int {
    Pelvis, Loin, Chest, Neck, Head, EarL, EarR, Tail0, Tail1, Tail2, Tail3, Tail4, Tail5,
    ArmL, ForeL, PawL, ArmR, ForeR, PawR, ThighL, ShinL, HockL, FootL, ThighR, ShinR, HockR, FootR, kBones
};
struct Frame {
    glm::vec3 p{0.0f};
    glm::quat q{1.0f, 0.0f, 0.0f, 0.0f};
    glm::vec3 operator*(const glm::vec3& v) const { return p + q * v; }
};
using Frames = std::array<Frame, kBones>;
struct Kind {
    std::array<glm::vec3, kBones> rest{}; // joints, standing
    glm::vec3 tailEnd{0.0f};
    float size = 1.0f;     // against a cat
    float toe = 0.026f;    // from the wrist forward to the toes
    float drop = 0.105f;   // how far it sinks lying down
    // The parts are drawn on a plain figure, then fitted: a bigger head carried
    // lower, a longer back. (Coats are painted on the plain one.)
    float head = 1.0f, back = 0.0f;
    glm::vec3 headAt{0.0f}, headTo{0.0f};
    glm::vec3 fit(int bone, glm::vec3 p) const;
    glm::vec3 plain(int bone, glm::vec3 p) const;
};
constexpr float kRibs = 0.04f; // forward of here the trunk isn't stretched
glm::vec3 Kind::fit(int bone, glm::vec3 p) const
{
    if (bone >= Head && bone <= EarR)
        return headTo + (p - headAt) * head;
    if ((bone >= Tail0 && bone <= Tail5) || bone >= ThighL)
        p.z -= back;
    else if (bone <= Chest && p.z < kRibs)
        p.z = kRibs + (p.z - kRibs) * (1.0f + back / 0.155f);
    return p;
}
glm::vec3 Kind::plain(int bone, glm::vec3 p) const
{
    if (bone >= Head && bone <= EarR)
        return headAt + (p - headTo) / head;
    if ((bone >= Tail0 && bone <= Tail5) || bone >= ThighL)
        p.z += back;
    else if (bone <= Chest && p.z < kRibs)
        p.z = kRibs + (p.z - kRibs) / (1.0f + back / 0.155f);
    return p;
}
void pairUp(Kind& k, int left, int right, const glm::vec3& at)
{
    k.rest[size_t(left)] = at;
    k.rest[size_t(right)] = {-at.x, at.y, at.z};
}
// A small Japanese street cat, 25 cm at the shoulder. Bobtails run in the
// family: `tail` is the length of what there is.
Kind plainCat(float tail)
{
    Kind k;
    k.rest[Pelvis] = {0, 0.205f, -0.115f};
    k.rest[Loin] = {0, 0.212f, -0.02f};
    k.rest[Chest] = {0, 0.200f, 0.075f};
    k.rest[Neck] = {0, 0.215f, 0.125f};
    k.rest[Head] = {0, 0.275f, 0.180f};
    pairUp(k, EarL, EarR, {0.021f, 0.318f, 0.198f});
    for (int i = 0; i < 6; ++i)
        k.rest[size_t(Tail0 + i)] = {0, 0.224f - 0.01f * float(i) * tail / 0.24f, -0.160f - tail * float(i) / 6.0f};
    k.tailEnd = {0, 0.224f - 0.06f * tail / 0.24f, -0.160f - tail};
    pairUp(k, ArmL, ArmR, {0.034f, 0.180f, 0.090f});
    pairUp(k, ForeL, ForeR, {0.038f, 0.115f, 0.066f});
    pairUp(k, PawL, PawR, {0.036f, 0.035f, 0.093f});
    pairUp(k, ThighL, ThighR, {0.032f, 0.195f, -0.110f});
    pairUp(k, ShinL, ShinR, {0.042f, 0.125f, -0.068f});
    pairUp(k, HockL, HockR, {0.040f, 0.062f, -0.138f});
    pairUp(k, FootL, FootR, {0.040f, 0.014f, -0.118f});
    return k;
}
Kind catKind(float tail)
{
    Kind k = plainCat(tail);
    k.head = 1.15f;
    k.back = 0.030f;
    k.headAt = k.rest[Head];
    k.headTo = {0, 0.250f, 0.184f};
    for (int b = 0; b < kBones; ++b)
        k.rest[size_t(b)] = k.fit(b, k.rest[size_t(b)]);
    k.tailEnd = k.fit(Tail5, k.tailEnd);
    return k;
}
// A brown rat, 21 cm and the tail again.
Kind ratKind()
{
    Kind k;
    k.size = 0.36f;
    k.toe = 0.010f;
    k.drop = 0.01f;
    k.rest[Pelvis] = {0, 0.050f, -0.055f};
    k.rest[Loin] = {0, 0.056f, -0.015f};
    k.rest[Chest] = {0, 0.044f, 0.032f};
    k.rest[Neck] = {0, 0.044f, 0.055f};
    k.rest[Head] = {0, 0.046f, 0.072f};
    pairUp(k, EarL, EarR, {0.0125f, 0.060f, 0.084f});
    for (int i = 0; i < 6; ++i)
        k.rest[size_t(Tail0 + i)] = {0, 0.036f - 0.005f * float(i), -0.096f - 0.031f * float(i)};
    k.tailEnd = {0, 0.005f, -0.285f};
    pairUp(k, ArmL, ArmR, {0.016f, 0.036f, 0.040f});
    pairUp(k, ForeL, ForeR, {0.021f, 0.021f, 0.030f});
    pairUp(k, PawL, PawR, {0.018f, 0.0065f, 0.045f});
    pairUp(k, ThighL, ThighR, {0.018f, 0.046f, -0.056f});
    pairUp(k, ShinL, ShinR, {0.028f, 0.032f, -0.032f});
    pairUp(k, HockL, HockR, {0.026f, 0.013f, -0.066f});
    pairUp(k, FootL, FootR, {0.025f, 0.004f, -0.042f});
    return k;
}

struct Posture {
    glm::vec3 pelvis{0.0f}, chest{0.0f};      // moved from rest
    float pelvisPitch = 0, chestPitch = 0;    // + = nose down
    float bend = 0;                           // the back, to the left
    float neckPitch = 0, neckYaw = 0, headPitch = 0, headYaw = 0, headRoll = 0;
    glm::vec3 paw[4]{};                       // where each is, from where it stands at rest: fl fr hl hr
    float heel[4]{};                          // rolled up onto the toes
    bool flatHocks = false;                   // sat on them
    float knees = 0.0f;                       // turned out
    float tailLift[6]{}, tailSway[6]{};       // each piece against the one before
    float ears = 0.0f;                        // 1 = flat
    float earTwitch = 0.0f;
};

glm::quat between(const glm::vec3& a, const glm::vec3& b)
{
    const glm::vec3 u = glm::normalize(a), v = glm::normalize(b);
    const float d = glm::dot(u, v);
    if (d < -0.9999f)
        return about(kPi, X);
    return glm::normalize(glm::quat(1.0f + d, glm::cross(u, v)));
}
// The middle joint of a two-boned limb from a to b, bent toward pole. Lengthens a little sooner than letting go.
glm::vec3 middle(const glm::vec3& a, const glm::vec3& b, float l1, float l2, const glm::vec3& pole)
{
    const glm::vec3 to = b - a;
    const float d = std::max(glm::length(to), 1e-4f);
    const float over = std::max(1.0f, d / (l1 + l2) * 1.002f);
    l1 *= over;
    l2 *= over;
    const float x = std::clamp((l1 * l1 - l2 * l2 + d * d) / (2.0f * d), -l1, l1);
    const glm::vec3 n = to / d;
    glm::vec3 side = pole - n * glm::dot(pole, n);
    side = glm::length(side) > 1e-4f ? glm::normalize(side) : Y;
    return a + n * x + side * std::sqrt(std::max(l1 * l1 - x * x, 0.0f));
}

Frames framesOf(const Kind& k, const Posture& p)
{
    Frames f;
    const auto& r = k.rest;
    const glm::quat hips = about(-p.bend, Y) * about(p.pelvisPitch, X), ribs = about(p.bend, Y) * about(p.chestPitch, X);
    f[Pelvis] = {r[Pelvis] + p.pelvis, hips};
    f[Chest] = {r[Chest] + p.chest, ribs};
    f[Loin] = {(f[Pelvis] * (r[Loin] - r[Pelvis]) + f[Chest] * (r[Loin] - r[Chest])) * 0.5f, glm::slerp(hips, ribs, 0.5f)};
    f[Neck] = {f[Chest] * (r[Neck] - r[Chest]), about(p.neckYaw, Y) * about(p.neckPitch, X)};
    f[Head] = {f[Neck] * (r[Head] - r[Neck]), about(p.headYaw, Y) * about(p.headPitch, X) * about(p.headRoll, Z)};
    for (int e : {EarL, EarR}) {
        const float side = e == EarL ? 1.0f : -1.0f;
        f[size_t(e)] = {f[Head] * (r[size_t(e)] - r[Head]),
                        f[Head].q * about(-side * (1.0f * p.ears), Z) * about(-0.7f * p.ears, X) * about(side * p.earTwitch, Y)};
    }
    glm::vec3 at = f[Pelvis] * (r[Tail0] - r[Pelvis]);
    glm::quat turn = about(-p.bend, Y);
    const float ground = 0.004f + 0.006f * k.size;
    for (int i = 0; i < 6; ++i) {
        turn = turn * about(p.tailSway[i], Y) * about(p.tailLift[i], X);
        const glm::vec3 next = i < 5 ? r[size_t(Tail0 + i + 1)] : k.tailEnd;
        f[size_t(Tail0 + i)] = {at, turn};
        at = at + turn * (next - r[size_t(Tail0 + i)]);
        at.y = std::max(at.y, ground); // it lies on the ground, not in it
    }
    for (int side = 0; side < 2; ++side) {
        const float out = side ? -1.0f : 1.0f;
        { // front
            const size_t i = size_t(side ? ArmR : ArmL), leg = size_t(side);
            const glm::vec3 pawRest = r[i + 2];
            const glm::vec3 toe = glm::vec3(pawRest.x, 0, pawRest.z + k.toe) + p.paw[leg];
            const glm::quat roll = about(p.heel[leg], X);
            const glm::vec3 wrist = toe + roll * glm::vec3(0, pawRest.y, -k.toe);
            glm::vec3 s = f[Chest] * (r[i] - r[Chest]);
            s.z += std::clamp(p.paw[leg].z * 0.35f, -0.04f * k.size, 0.04f * k.size); // the shoulder blade slides
            const float l1 = glm::distance(r[i], r[i + 1]), l2 = glm::distance(r[i + 1], r[i + 2]);
            const glm::vec3 elbow = middle(s, wrist, l1, l2, {out * (0.15f + p.knees), 0.0f, -1.0f});
            f[i] = {s, between(r[i + 1] - r[i], elbow - s)};
            f[i + 1] = {elbow, between(r[i + 2] - r[i + 1], wrist - elbow)};
            f[i + 2] = {wrist, roll};
        }
        { // back
            const size_t i = size_t(side ? ThighR : ThighL), leg = size_t(2 + side);
            const glm::vec3 foot = r[i + 3] + p.paw[leg];
            const glm::vec3 metaRest = r[i + 2] - r[i + 3];
            const glm::quat roll = p.flatHocks ? between(metaRest, {0, 0.004f * k.size, -1.0f}) : about(p.heel[leg], X);
            const glm::vec3 hock = foot + roll * metaRest;
            const glm::vec3 h = f[Pelvis] * (r[i] - r[Pelvis]);
            const float l1 = glm::distance(r[i], r[i + 1]), l2 = glm::distance(r[i + 1], r[i + 2]);
            const glm::vec3 knee = middle(h, hock, l1, l2, {out * (0.15f + p.knees), p.flatHocks ? 0.9f : 0.25f, 1.0f});
            f[i] = {h, between(r[i + 1] - r[i], knee - h)};
            f[i + 1] = {knee, between(r[i + 2] - r[i + 1], hock - knee)};
            f[i + 2] = {hock, roll};
            f[i + 3] = {foot, p.flatHocks ? glm::quat(1, 0, 0, 0) : about(p.heel[leg] * 0.5f, X)};
        }
    }
    return f;
}

float strideOf(const Kind& k, float mps)
{
    const float v = mps / std::sqrt(k.size); // like animals of other sizes: by the square root
    const float walk = glm::mix(0.17f, 0.31f, std::clamp(v / 0.8f, 0.0f, 1.0f)), trot = glm::mix(0.31f, 0.52f, std::clamp((v - 0.9f) / 1.6f, 0.0f, 1.0f));
    return (v < 0.9f ? walk : v < 2.8f ? trot : glm::mix(0.52f, 1.05f, std::clamp((v - 2.8f) / 2.5f, 0.0f, 1.0f))) * k.size;
}

Posture moving(const Kind& k, float mps, float phase, float t)
{
    Posture p;
    const float v = mps / std::sqrt(k.size), trot = ease((v - 0.8f) / 0.5f), run = ease((v - 2.7f) / 0.8f), going = ease(v / 0.25f);
    const float duty = glm::mix(glm::mix(0.66f, 0.48f, trot), 0.30f, run);
    const float reach = strideOf(k, mps) * duty * going * glm::mix(1.0f, 0.85f, run), lift = glm::mix(glm::mix(0.022f, 0.034f, trot), 0.05f, run) * k.size * going;
    // fl fr hl hr: a walk goes hind, fore on the same side; a trot in diagonal pairs; a run in bounds.
    const float walk[] = {0.25f, 0.75f, 0.0f, 0.5f}, pairs[] = {0.5f, 1.0f, 0.0f, 0.5f}, bound[] = {0.62f, 0.50f, 0.0f, 0.12f};
    for (size_t i = 0; i < 4; ++i) {
        float a = phase + glm::mix(glm::mix(walk[i], pairs[i], trot), bound[i], run);
        a -= std::floor(a);
        if (a < duty) {
            const float s = a / duty;
            p.paw[i] = {0, 0, reach * (0.5f - s)};
            p.heel[i] = 0.75f * ease((s - 0.62f) / 0.38f) * going;
        } else {
            const float s = (a - duty) / (1.0f - duty);
            p.paw[i] = {0, lift * std::sin(kPi * std::pow(s, 0.8f)), reach * (-0.5f + ease(s))};
            p.heel[i] = (0.75f * (1.0f - ease(s * 1.6f)) + 0.55f * std::sin(kPi * s)) * going;
        }
        p.paw[i].x = (i % 2 ? 1.0f : -1.0f) * 0.010f * k.size * going; // feet fall nearly in one line
    }
    const float w = phase * kTau;
    const float low = -(0.008f * trot + 0.016f * run) * k.size;
    p.pelvis.y = low + going * k.size * (0.0035f * std::sin(2.0f * w) + 0.018f * run * std::sin(w + 0.6f));
    p.chest.y = low + going * k.size * (0.0035f * std::sin(2.0f * w + 1.6f) + 0.018f * run * std::sin(w - 2.2f));
    p.chest.z = 0.014f * k.size * run * std::sin(w + 0.4f);
    p.pelvisPitch = 0.26f * run * std::sin(w + 1.6f);
    p.chestPitch = -0.20f * run * std::sin(w + 1.6f);
    p.bend = 0.07f * going * (1.0f - run) * std::sin(w + 0.7f);
    p.pelvis.x = -0.004f * k.size * going * (1.0f - run) * std::sin(w);
    // Breath, when there's nothing else going on.
    p.chest.y += 0.0012f * k.size * (1.0f - going) * std::sin(t * 2.4f);
    return p;
}

Frames mix(const Frames& a, const Frames& b, float t)
{
    Frames f;
    for (size_t i = 0; i < f.size(); ++i)
        f[i] = {glm::mix(a[i].p, b[i].p, t), glm::slerp(a[i].q, b[i].q, t)};
    return f;
}

// --- The solid --------------------------------------------------------------
struct Lump { // a rounded cone from a to b, or an ellipsoid at a (b = radii)
    bool egg = false;
    int bone = 0;
    glm::vec3 a{0.0f}, b{0.0f};
    float ra = 0, rb = 0, blend = 0.01f;
    glm::quat tilt{1, 0, 0, 0}; // eggs
};
float smoothMin(float a, float b, float k)
{
    const float h = std::max(k - std::abs(a - b), 0.0f) / k;
    return std::min(a, b) - h * h * k * 0.25f;
}
struct Solid {
    std::vector<Lump> lumps; // placed in the pose
    std::vector<Lump> cuts;  // eggs taken away (eye sockets)
    static float one(const Lump& l, const glm::vec3& p)
    {
        if (l.egg) {
            const glm::vec3 q = glm::conjugate(l.tilt) * (p - l.a);
            const float k0 = glm::length(q / l.b), k1 = glm::length(q / (l.b * l.b));
            return k1 > 1e-6f ? k0 * (k0 - 1.0f) / k1 : -std::min({l.b.x, l.b.y, l.b.z});
        }
        const glm::vec3 ab = l.b - l.a;
        const float t = std::clamp(glm::dot(p - l.a, ab) / std::max(glm::dot(ab, ab), 1e-9f), 0.0f, 1.0f);
        return glm::distance(p, l.a + ab * t) - glm::mix(l.ra, l.rb, t);
    }
    float at(const glm::vec3& p) const
    {
        float d = 1.0f;
        for (const Lump& l : lumps)
            d = smoothMin(d, one(l, p), l.blend);
        for (const Lump& c : cuts)
            d = -smoothMin(-d, one(c, p), c.blend);
        return d;
    }
    glm::vec3 slope(const glm::vec3& p, float e) const
    {
        const glm::vec3 g{at(p + X * e) - at(p - X * e), at(p + Y * e) - at(p - Y * e), at(p + Z * e) - at(p - Z * e)};
        const float l = glm::length(g);
        return l > 1e-9f ? g / l : Y;
    }
};

struct Surface { std::vector<glm::vec3> points, normals; std::vector<uint32_t> index; };

// Surface nets: a point in every cell the surface passes through, joined up.
Surface skinOf(const Solid& s, float cell)
{
    glm::vec3 lo(1e9f), hi(-1e9f);
    for (const Lump& l : s.lumps) {
        const float r = l.egg ? std::max({l.b.x, l.b.y, l.b.z}) : std::max(l.ra, l.rb);
        lo = glm::min(lo, l.a - r);
        hi = glm::max(hi, l.a + r);
        if (!l.egg) {
            lo = glm::min(lo, l.b - r);
            hi = glm::max(hi, l.b + r);
        }
    }
    lo -= cell * 3.0f;
    constexpr int B = 6;
    const glm::ivec3 blocks = glm::ivec3((hi - lo + cell * 3.0f) / (cell * float(B))) + 1, n = blocks * B + 1;
    std::vector<float> d(size_t(n.x) * size_t(n.y) * size_t(n.z), 1.0f);
    auto id = [&](int x, int y, int z) { return size_t(x) + size_t(n.x) * (size_t(y) + size_t(n.y) * size_t(z)); };
    auto at = [&](int x, int y, int z) { return lo + glm::vec3(x, y, z) * cell; };
    for (int bz = 0; bz < blocks.z; ++bz)
        for (int by = 0; by < blocks.y; ++by)
            for (int bx = 0; bx < blocks.x; ++bx) {
                const float mid = s.at(at(bx * B, by * B, bz * B) + cell * float(B) * 0.5f);
                const bool far = std::abs(mid) > cell * float(B) * 1.9f; // the surface is nowhere near this block
                for (int z = bz * B; z <= bz * B + B; ++z)
                    for (int y = by * B; y <= by * B + B; ++y)
                        for (int x = bx * B; x <= bx * B + B; ++x) {
                            float& v = d[id(x, y, z)];
                            if (!far)
                                v = s.at(at(x, y, z));
                            else if (v == 1.0f)
                                v = mid;
                        }
            }
    Surface out;
    std::vector<int> cellPoint(d.size(), -1);
    for (int z = 0; z + 1 < n.z; ++z)
        for (int y = 0; y + 1 < n.y; ++y)
            for (int x = 0; x + 1 < n.x; ++x) {
                float v[8];
                int inside = 0;
                for (int c = 0; c < 8; ++c) {
                    v[c] = d[id(x + (c & 1), y + (c >> 1 & 1), z + (c >> 2 & 1))];
                    inside += v[c] < 0.0f;
                }
                if (inside == 0 || inside == 8)
                    continue;
                glm::vec3 sum(0.0f);
                int count = 0;
                for (int a = 0; a < 8; ++a)
                    for (int bit : {1, 2, 4})
                        if (!(a & bit) && (v[a] < 0.0f) != (v[a | bit] < 0.0f)) {
                            const float t = v[a] / (v[a] - v[a | bit]);
                            glm::vec3 p(a & 1, a >> 1 & 1, a >> 2 & 1);
                            (bit == 1 ? p.x : bit == 2 ? p.y : p.z) = t;
                            sum += p;
                            ++count;
                        }
                glm::vec3 p = at(x, y, z) + sum / float(count) * cell;
                for (int k = 0; k < 2; ++k) // onto the true surface, not far
                    p -= s.slope(p, cell * 0.4f) * std::clamp(s.at(p), -cell * 0.5f, cell * 0.5f);
                cellPoint[id(x, y, z)] = int(out.points.size());
                out.points.push_back(p);
                out.normals.push_back(s.slope(p, cell * 0.5f));
            }
    auto quad = [&](int a, int b, int c, int e, bool flip) {
        if (a < 0 || b < 0 || c < 0 || e < 0)
            return;
        const uint32_t q[4] = {uint32_t(a), uint32_t(flip ? e : b), uint32_t(c), uint32_t(flip ? b : e)};
        for (int k : {0, 1, 2, 0, 2, 3})
            out.index.push_back(q[k]);
    };
    for (int z = 1; z + 1 < n.z; ++z)
        for (int y = 1; y + 1 < n.y; ++y)
            for (int x = 1; x + 1 < n.x; ++x) {
                const bool in = d[id(x, y, z)] < 0.0f;
                if (in != (d[id(x + 1, y, z)] < 0.0f))
                    quad(cellPoint[id(x, y - 1, z - 1)], cellPoint[id(x, y, z - 1)], cellPoint[id(x, y, z)], cellPoint[id(x, y - 1, z)], !in);
                if (in != (d[id(x, y + 1, z)] < 0.0f))
                    quad(cellPoint[id(x - 1, y, z - 1)], cellPoint[id(x - 1, y, z)], cellPoint[id(x, y, z)], cellPoint[id(x, y, z - 1)], !in);
                if (in != (d[id(x, y, z + 1)] < 0.0f))
                    quad(cellPoint[id(x - 1, y - 1, z)], cellPoint[id(x, y - 1, z)], cellPoint[id(x, y, z)], cellPoint[id(x - 1, y, z)], !in);
            }
    return out;
}

// --- Coats ------------------------------------------------------------------
float hash(int x, int y, int z)
{
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + uint32_t(z) * 2147483647u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return float((h ^ (h >> 16)) & 0xffffffu) / 16777216.0f;
}
float noise(const glm::vec3& p)
{
    const glm::vec3 f = glm::floor(p), t = p - f, w = t * t * (3.0f - 2.0f * t);
    const int x = int(f.x), y = int(f.y), z = int(f.z);
    auto row = [&](int j, int k) { return glm::mix(hash(x, j, k), hash(x + 1, j, k), w.x); };
    return glm::mix(glm::mix(row(y, z), row(y + 1, z), w.y), glm::mix(row(y, z + 1), row(y + 1, z + 1), w.y), w.z);
}
struct Hair { glm::vec3 color; float length; };
using CoatOf = std::function<Hair(const glm::vec3& rest, int bone)>; // where on the standing animal

bool legBone(int b) { return b == ForeL || b == ForeR || b == PawL || b == PawR || b >= ThighL; }

Hair catHair(Beasts::Coat coat, const glm::vec3& p, int bone)
{
    using Coat = Beasts::Coat;
    const bool head = bone >= Head && bone <= EarR, tail = bone >= Tail0 && bone <= Tail5;
    const float ragged = (noise(p * 260.0f) - 0.5f) * 0.05f; // the edge of a patch, hair by hair
    const float face = head ? glm::smoothstep(0.205f, 0.245f, p.z) : 0.0f;
    Hair h;
    h.length = head ? glm::mix(0.0055f, 0.0022f, face) : tail ? 0.011f : 0.0085f;
    if (legBone(bone) || bone == ArmL || bone == ArmR)
        h.length = glm::mix(0.0025f, 0.0085f, glm::smoothstep(0.03f, 0.16f, p.y));
    const bool limbs = bone >= ArmL;
    const float belly = limbs ? 0.0f : 1.0f - glm::smoothstep(0.135f, 0.165f, p.y + ragged * 0.4f);
    const glm::vec3 white{0.78f, 0.76f, 0.72f}, black{0.035f, 0.032f, 0.032f};
    const float chin = head ? 1.0f - glm::smoothstep(0.272f, 0.282f, p.y + ragged * 0.12f) : 0.0f;
    // Mackerel stripes: down the flanks from a dark spine, rings on legs and tail.
    auto tabby = [&](glm::vec3 ground, glm::vec3 stripe, glm::vec3 pale) {
        float s;
        if (tail)
            s = std::sin(p.z * 210.0f);
        else if (head) // an M on the brow, lines back from the eyes
            s = p.y > 0.300f ? std::sin(std::abs(p.x) * 560.0f + 1.2f) * glm::smoothstep(0.298f, 0.312f, p.y) : std::sin(p.y * 520.0f) * glm::smoothstep(0.022f, 0.032f, std::abs(p.x)) * 0.9f - 0.1f;
        else if (legBone(bone))
            s = std::sin(p.y * 300.0f + noise(p * 40.0f) * 2.0f) * 0.8f;
        else
            s = std::sin(p.z * 235.0f + (0.20f - p.y) * 45.0f + noise(p * 32.0f) * 3.2f);
        const float spine = head || tail ? 0.0f : 1.0f - glm::smoothstep(0.006f, 0.014f, std::abs(p.x) + ragged * 0.05f);
        const float dark = std::max(glm::smoothstep(0.15f, 0.65f, s + ragged * 6.0f), spine * glm::smoothstep(0.2f, 0.23f, p.y));
        glm::vec3 c = glm::mix(ground, stripe, dark * (1.0f - belly * 0.8f));
        c = glm::mix(c, pale, std::max(belly * 0.75f, chin));
        return tail && p.z < -0.35f ? stripe : c;
    };
    switch (coat) {
    case Coat::Calico: {
        const glm::vec3 red{0.43f, 0.25f, 0.13f};
        float r, b;
        if (head) { // red over one eye, black over the other, a white blaze between
            const float blaze = glm::smoothstep(0.004f, 0.008f, std::abs(p.x + 0.003f) + ragged * 0.05f - (p.y < 0.3f ? (0.3f - p.y) * 0.45f : 0.0f));
            const float above = glm::smoothstep(0.284f, 0.292f, p.y + ragged * 0.1f);
            r = p.x > 0.0f ? blaze * above : 0.0f;
            b = p.x < 0.0f ? blaze * above : 0.0f;
        } else if (tail) {
            b = 1.0f, r = 0.0f;
        } else {
            float up = glm::smoothstep(0.155f, 0.185f, p.y + (noise(p * 22.0f) - 0.5f) * 0.05f);
            if (bone == Neck)
                up *= 1.0f - glm::smoothstep(0.12f, 0.14f, p.z);
            r = glm::smoothstep(0.50f, 0.54f, noise(p * glm::vec3(17, 15, 13) + 4.7f) + ragged) * up;
            b = glm::smoothstep(0.52f, 0.56f, noise(p * glm::vec3(16, 14, 14) + 31.3f) + ragged) * up;
        }
        h.color = glm::mix(glm::mix(white, red, r), black, b);
        break;
    }
    case Coat::Kijitora: h.color = tabby({0.33f, 0.27f, 0.20f}, {0.075f, 0.06f, 0.05f}, {0.55f, 0.49f, 0.41f}); break;
    case Coat::Chatora: h.color = tabby({0.56f, 0.37f, 0.21f}, {0.40f, 0.20f, 0.09f}, {0.74f, 0.65f, 0.54f}); break;
    default: { // black, with a bib, white feet and muzzle
        float w = std::max(chin, legBone(bone) ? 1.0f - glm::smoothstep(0.045f, 0.055f, p.y + ragged * 0.2f) : 0.0f);
        if (head)
            w = std::max(w, 1.0f - glm::smoothstep(0.004f, 0.007f, std::abs(p.x) - (0.300f - p.y) * 0.5f + ragged * 0.05f));
        else if (!tail && p.z > 0.05f)
            w = std::max(w, 1.0f - glm::smoothstep(0.165f, 0.19f, p.y - (p.z - 0.1f) * 0.6f + ragged * 0.3f));
        h.color = glm::mix(black, white, std::clamp(std::max(w, belly * 0.6f * glm::smoothstep(-0.05f, 0.05f, p.z)), 0.0f, 1.0f));
    }
    }
    if (head) // dark lids
        for (float side : {-1.0f, 1.0f})
            h.color = glm::mix(glm::vec3(0.05f, 0.04f, 0.035f), h.color, glm::smoothstep(0.0098f, 0.0118f, glm::distance(p, glm::vec3(side * 0.0175f, 0.2965f, 0.2345f))));
    h.color *= 0.92f + 0.16f * noise(p * 90.0f);
    return h;
}
Hair ratHair(const glm::vec3& p, int bone)
{
    Hair h{glm::mix(glm::vec3(0.34f, 0.29f, 0.24f), glm::vec3(0.145f, 0.110f, 0.080f), glm::smoothstep(0.022f, 0.045f, p.y)), 0.0055f};
    if (bone == Head)
        h.length = glm::mix(0.0045f, 0.002f, glm::smoothstep(0.09f, 0.11f, p.z));
    if (legBone(bone))
        h.length = bone == ThighL || bone == ThighR ? 0.005f : 0.002f;
    h.color *= 0.8f + 0.4f * noise(p * 300.0f);
    return h;
}

// --- Putting an animal together ---------------------------------------------
struct Parts {
    Kind kind, plain; // as fitted, and as drawn
    std::vector<Lump> lumps, cuts; // placed on the standing animal
    CoatOf coat;
    std::function<bool(const glm::vec3& rest, int bone)> bare; // no hair here: plain skin
    glm::vec3 skin{0.6f, 0.4f, 0.36f};
    bool rat = false;
};
Lump egg(int bone, glm::vec3 at, glm::vec3 radii, float blend, float pitch = 0.0f)
{
    Lump l;
    l.egg = true, l.bone = bone, l.a = at, l.b = radii, l.blend = blend, l.tilt = about(pitch, X);
    return l;
}
Lump limb(int bone, glm::vec3 a, glm::vec3 b, float ra, float rb, float blend)
{
    Lump l;
    l.bone = bone, l.a = a, l.b = b, l.ra = ra, l.rb = rb, l.blend = blend;
    return l;
}
void bothSides(std::vector<Lump>& out, Lump l, int right)
{
    out.push_back(l);
    l.a.x = -l.a.x;
    if (!l.egg)
        l.b.x = -l.b.x;
    l.bone = right;
    out.push_back(l);
}

Parts catParts(Beasts::Coat coat)
{
    Parts a;
    const bool bob = coat == Beasts::Coat::Calico || coat == Beasts::Coat::Tuxedo;
    a.kind = catKind(bob ? 0.062f : 0.24f);
    a.plain = plainCat(bob ? 0.062f : 0.24f);
    const auto& r = a.plain.rest;
    auto& l = a.lumps;
    l.push_back(egg(Chest, {0, 0.180f, 0.068f}, {0.050f, 0.065f, 0.080f}, 0.03f));
    l.push_back(limb(Loin, {0, 0.184f, 0.045f}, {0, 0.188f, -0.075f}, 0.053f, 0.048f, 0.03f));
    l.push_back(egg(Pelvis, {0, 0.193f, -0.112f}, {0.042f, 0.049f, 0.058f}, 0.03f));
    l.push_back(limb(Neck, {0, 0.203f, 0.105f}, {0, 0.250f, 0.176f}, 0.046f, 0.035f, 0.028f));
    // The head: skull, cheeks, brow, a short muzzle with its whisker pads, chin.
    l.push_back(egg(Head, {0, 0.294f, 0.204f}, {0.0375f, 0.0335f, 0.0385f}, 0.016f));
    bothSides(l, egg(Head, {0.0195f, 0.281f, 0.216f}, {0.0195f, 0.0175f, 0.0215f}, 0.013f), Head);
    l.push_back(limb(Head, {0, 0.3055f, 0.2275f}, {0, 0.2885f, 0.2515f}, 0.0120f, 0.0062f, 0.010f));
    bothSides(l, egg(Head, {0.0075f, 0.2790f, 0.2445f}, {0.0098f, 0.0082f, 0.0120f}, 0.0045f), Head);
    l.push_back(egg(Head, {0, 0.2700f, 0.2390f}, {0.0085f, 0.0065f, 0.0110f}, 0.004f));
    l.push_back(egg(Head, {0, 0.2872f, 0.2548f}, {0.0048f, 0.0034f, 0.0034f}, 0.0022f)); // nose leather
    bothSides(l, limb(Head, {0.008f, 0.3075f, 0.2325f}, {0.027f, 0.3055f, 0.2210f}, 0.0052f, 0.0058f, 0.009f), Head); // brow ridges
    bothSides(l, limb(Head, {0.017f, 0.313f, 0.200f}, {0.024f, 0.326f, 0.197f}, 0.012f, 0.007f, 0.012f), Head);        // where the ears grow
    for (float side : {1.0f, -1.0f})
    {
        a.cuts.push_back(egg(Head, {side * 0.0186f, 0.2960f, 0.2385f}, {0.0088f, 0.0060f, 0.0125f}, 0.0024f));
        a.cuts.back().tilt = about(side * 0.42f, Y) * about(side * 0.38f, Z); // slanting up and out
    }
    auto front = [&](const Lump& k, int right) { bothSides(l, k, right); };
    front(limb(ArmL, {0.031f, 0.185f, 0.082f}, {0.037f, 0.118f, 0.068f}, 0.026f, 0.0170f, 0.020f), ArmR);
    front(limb(ForeL, r[ForeL], r[PawL], 0.0150f, 0.0108f, 0.010f), ForeR);
    front(limb(PawL, {0.036f, 0.034f, 0.093f}, {0.036f, 0.016f, 0.100f}, 0.0112f, 0.0115f, 0.008f), PawR);
    front(egg(PawL, {0.036f, 0.0118f, 0.107f}, {0.0142f, 0.0118f, 0.0185f}, 0.006f), PawR);
    front(limb(ThighL, {0.029f, 0.188f, -0.106f}, {0.038f, 0.134f, -0.074f}, 0.038f, 0.0225f, 0.022f), ThighR);
    front(limb(ShinL, r[ShinL], r[HockL], 0.0195f, 0.0105f, 0.013f), ShinR);
    front(limb(HockL, r[HockL], r[FootL], 0.0108f, 0.0100f, 0.007f), HockR);
    front(egg(FootL, {0.040f, 0.0112f, -0.1085f}, {0.0132f, 0.0112f, 0.0190f}, 0.006f), FootR);
    for (int t = 0; t < 4; ++t) { // toes
        const float u = (float(t) - 1.5f) / 1.5f;
        front(egg(PawL, {0.036f + u * 0.0088f, 0.0078f, 0.1205f - u * u * 0.0045f}, {0.0047f, 0.0076f, 0.0080f}, 0.0022f), PawR);
        front(egg(FootL, {0.040f + u * 0.0085f, 0.0074f, -0.0945f - u * u * 0.0045f}, {0.0046f, 0.0072f, 0.0080f}, 0.0022f), FootR);
    }
    for (int i = 0; i < 6; ++i) {
        auto thick = [&](int j) { return bob ? (j == 6 ? 0.0135f : 0.0135f + 0.0045f * std::sin(float(j) / 5.0f * kPi)) : 0.0130f - 0.0008f * float(j); };
        l.push_back(limb(Tail0 + i, r[size_t(Tail0 + i)], i < 5 ? r[size_t(Tail0 + i + 1)] : a.plain.tailEnd, thick(i), thick(i + 1), 0.008f));
    }
    a.coat = [coat](const glm::vec3& p, int b) { return catHair(coat, p, b); };
    a.bare = [](const glm::vec3& p, int b) { return b == Head && glm::distance(p * glm::vec3(1.0f, 1.25f, 1.0f), glm::vec3(0, 0.2872f * 1.25f, 0.2572f)) < 0.0056f; };
    a.skin = coat == Beasts::Coat::Tuxedo ? glm::vec3(0.10f, 0.07f, 0.07f) : glm::vec3(0.46f, 0.27f, 0.24f);
    return a;
}

Parts ratParts()
{
    Parts a;
    a.rat = true;
    a.kind = a.plain = ratKind();
    const auto& r = a.kind.rest;
    auto& l = a.lumps;
    l.push_back(egg(Pelvis, {0, 0.0445f, -0.055f}, {0.0300f, 0.0330f, 0.0450f}, 0.014f));
    l.push_back(limb(Loin, {0, 0.047f, -0.035f}, {0, 0.041f, 0.030f}, 0.0300f, 0.0235f, 0.014f));
    l.push_back(egg(Chest, {0, 0.039f, 0.036f}, {0.0215f, 0.0235f, 0.0300f}, 0.012f));
    l.push_back(limb(Neck, {0, 0.042f, 0.050f}, {0, 0.044f, 0.078f}, 0.0200f, 0.0160f, 0.010f));
    l.push_back(egg(Head, {0, 0.0445f, 0.084f}, {0.0158f, 0.0152f, 0.0225f}, 0.007f, 0.12f));
    l.push_back(limb(Head, {0, 0.0430f, 0.094f}, {0, 0.0370f, 0.1200f}, 0.0118f, 0.0052f, 0.008f));
    l.push_back(egg(Head, {0, 0.0385f, 0.1245f}, {0.0026f, 0.0021f, 0.0022f}, 0.0015f));
    auto both = [&](const Lump& k, int right) { bothSides(l, k, right); };
    both(egg(Head, {0.0042f, 0.0345f, 0.1170f}, {0.0042f, 0.0036f, 0.0062f}, 0.0025f), Head);
    both(limb(ArmL, {0.015f, 0.034f, 0.039f}, r[ForeL], 0.0110f, 0.0066f, 0.008f), ArmR);
    both(limb(ForeL, r[ForeL], r[PawL], 0.0056f, 0.0031f, 0.004f), ForeR);
    both(egg(PawL, {0.018f, 0.0030f, 0.0495f}, {0.0042f, 0.0030f, 0.0066f}, 0.0025f), PawR);
    both(limb(ThighL, {0.016f, 0.043f, -0.054f}, {0.0265f, 0.031f, -0.036f}, 0.0205f, 0.0120f, 0.010f), ThighR);
    both(limb(ShinL, r[ShinL], r[HockL], 0.0095f, 0.0040f, 0.006f), ShinR);
    both(limb(HockL, r[HockL], r[FootL], 0.0036f, 0.0030f, 0.003f), HockR);
    both(egg(FootL, {0.025f, 0.0030f, -0.038f}, {0.0046f, 0.0030f, 0.0100f}, 0.0025f), FootR);
    for (int t = 0; t < 4; ++t) { // fingers and toes
        const float u = (float(t) - 1.5f) / 1.5f;
        both(limb(PawL, {0.018f + u * 0.0025f, 0.0026f, 0.053f}, {0.018f + u * 0.0055f, 0.0016f, 0.0600f - u * u * 0.002f}, 0.0014f, 0.0010f, 0.001f), PawR);
        both(limb(FootL, {0.025f + u * 0.0026f, 0.0026f, -0.031f}, {0.025f + u * 0.0055f, 0.0016f, -0.0225f - u * u * 0.002f}, 0.0015f, 0.0010f, 0.001f), FootR);
    }
    for (int i = 0; i < 6; ++i)
        l.push_back(limb(Tail0 + i, r[size_t(Tail0 + i)], i < 5 ? r[size_t(Tail0 + i + 1)] : a.kind.tailEnd, 0.0062f - 0.0009f * float(i), 0.0062f - 0.0009f * float(i + 1), 0.002f));
    a.coat = [](const glm::vec3& p, int b) { return ratHair(p, b); };
    a.bare = [](const glm::vec3& p, int b) {
        return (b >= Tail0 && b <= Tail5 && p.z < -0.101f) || b == PawL || b == PawR || b == FootL || b == FootR || b == HockL || b == HockR || (b == Head && p.z > 0.1225f);
    };
    a.skin = {0.47f, 0.31f, 0.27f};
    return a;
}

// Everything from `from` on hangs on one bone, wholly.
void pin(redline::SkinnedMeshData& m, size_t from, int bone)
{
    redline::SkinWeights w;
    w.bone[0] = uint8_t(bone);
    w.weight[0] = 1.0f;
    m.weights.resize(from);
    m.weights.resize(m.bindPose.vertices.size(), w);
}

struct Built { redline::SkinnedMeshData all, fur; };

// A curved leaf with thickness, its base inside the skull.
redline::MeshData earOf(const Parts& a, float side, bool fine)
{
    redline::MeshData e;
    const glm::vec3 root = a.plain.rest[size_t(side > 0 ? EarL : EarR)];
    const float tall = a.rat ? 0.0125f : 0.038f, wide = a.rat ? 0.0075f : 0.0165f, thick = a.rat ? 0.0006f : 0.0016f;
    const glm::vec3 up = glm::normalize(glm::vec3(side * (a.rat ? 0.75f : 0.34f), 1.0f, a.rat ? -0.25f : 0.02f));
    const glm::vec3 look = glm::normalize(glm::vec3(side * (a.rat ? 0.8f : 0.45f), 0.0f, 1.0f)), front = glm::normalize(look - up * glm::dot(look, up)), across = glm::cross(up, front);
    const int U = fine ? 12 : 6, V = fine ? 12 : 6;
    auto spot = [&](float u, float w, float back) {
        const float v = std::clamp(w, 0.0f, 1.0f);
        const float shape = a.rat ? std::sqrt(std::max(1.0f - std::pow(v * 2.0f - 1.0f, 2.0f) * (v > 0.5f ? 1.0f : 0.35f), 0.0f)) : std::pow(1.0f - v, 0.72f);
        return root - up * (a.rat ? 0.003f : 0.006f) + across * (u * wide * std::max(shape, 0.03f)) + up * (w * tall) +
               front * (u * u * (a.rat ? 0.0022f : 0.0085f) * shape - w * w * 0.05f * tall) - front * (back * thick * (1.0f - 0.6f * std::abs(u)));
    };
    const Hair h = a.coat(root + glm::vec3(side * 0.004f, 0.006f, -0.01f), Head);
    for (int face = 0; face < 2; ++face) { // the inside, then the back
        const auto first = uint32_t(e.vertices.size());
        for (int j = 0; j <= V; ++j)
            for (int i = 0; i <= U; ++i) {
                const float u = float(i) / float(U) * 2.0f - 1.0f, w = float(j) / float(V), m = w * 0.95f, d = 0.02f;
                redline::Vertex x{};
                x.position = spot(u, w, float(face));
                const glm::vec3 n = glm::normalize(glm::cross(spot(u + d, m, float(face)) - spot(u - d, m, float(face)), spot(u, m + d, float(face)) - spot(u, m - d, float(face))));
                x.normal = face ? -n : n;
                const float edge = glm::smoothstep(0.45f, 0.95f, std::abs(u));
                x.color = face ? h.color
                               : glm::mix(a.rat ? glm::vec3(0.45f, 0.31f, 0.27f) : glm::vec3(0.46f, 0.31f, 0.27f), a.rat ? glm::vec3(0.30f, 0.23f, 0.19f) : glm::mix(h.color, glm::vec3(0.8f), 0.4f), edge);
                const bool hairy = !a.rat && face;
                x.material = float(hairy ? Material::Fur : Material::Plain);
                x.layer = hairy ? redline::furLayer(0.002f) : -1.0f;
                x.uv = {-w * tall, u * wide};
                e.vertices.push_back(x);
            }
        for (int j = 0; j < V; ++j)
            for (int i = 0; i < U; ++i) {
                const uint32_t q = first + uint32_t(j * (U + 1) + i), r = q + uint32_t(U + 1);
                for (uint32_t k : face ? std::array<uint32_t, 6>{q, r + 1, q + 1, q, r, r + 1} : std::array<uint32_t, 6>{q, q + 1, r + 1, q, r + 1, r})
                    e.indices.push_back(k);
            }
    }
    return e;
}
// An eyeball; the iris fills what the lids leave open.
redline::MeshData eyeOf(const Parts& a, float side, bool fine)
{
    redline::MeshData e;
    const glm::vec3 at = a.rat ? glm::vec3(side * 0.0122f, 0.0500f, 0.0965f) : glm::vec3(side * 0.0166f, 0.2958f, 0.2266f);
    const float r = a.rat ? 0.0036f : 0.0094f;
    const glm::vec3 gaze = glm::normalize(a.rat ? glm::vec3(side, 0.35f, 0.45f) : glm::vec3(side * 0.24f, 0.04f, 1.0f)), over = glm::normalize(glm::cross(Y, gaze)), top = glm::cross(gaze, over);
    const int U = fine ? 20 : 10, V = fine ? 12 : 6;
    for (int j = 0; j <= V; ++j)
        for (int i = 0; i <= U; ++i) {
            const float th = float(j) / float(V) * kPi * 0.62f, ph = float(i) / float(U) * kTau;
            const glm::vec2 q = glm::vec2(std::cos(ph), std::sin(ph)) * std::sin(th);
            redline::Vertex x{};
            x.normal = over * q.x + top * q.y + gaze * std::cos(th);
            x.position = at + x.normal * r;
            x.material = float(Material::Eye);
            x.color = {0.40f, 0.38f, 0.13f};
            x.uv = q * (a.rat ? 0.10f : 0.37f);
            x.layer = -1.0f;
            e.vertices.push_back(x);
        }
    for (int j = 0; j < V; ++j)
        for (int i = 0; i < U; ++i) {
            const uint32_t q = uint32_t(j * (U + 1) + i), s = q + uint32_t(U + 1);
            for (uint32_t k : {q, s, s + 1, q, s + 1, q + 1})
                e.indices.push_back(k);
        }
    return e;
}
redline::MeshData whiskersOf(const Parts& a, float side)
{
    Geo g;
    const float size = a.kind.size;
    const Skin hair{a.rat ? glm::vec3(0.35f) : glm::vec3(0.86f), Material::Plain, -1};
    const float z = a.rat ? 0.118f : 0.247f, y = a.rat ? 0.036f : 0.280f, x = a.rat ? 0.006f : 0.0135f, reach = a.rat ? 0.026f : 0.046f, thin = a.rat ? 0.00012f : 0.00024f;
    for (int k = 0; k < 7; ++k) {
        const float u = float(k % 4) / 3.0f, row = float(k / 4), droop = 0.25f + 0.22f * row;
        const glm::vec3 from{side * x, y + (0.0022f - 0.0035f * row) * size, z - u * 0.010f * size};
        const glm::vec3 dir = glm::normalize(glm::vec3(side, 0.22f - 0.30f * row, 0.35f - 0.55f * u));
        std::vector<glm::vec3> line;
        for (int j = 0; j <= 4; ++j) {
            const float w = float(j) / 4.0f;
            line.push_back(from - dir * 0.003f * size + dir * (reach * (0.75f + 0.25f * u) * w) - Y * (droop * reach * 0.35f * w * w));
        }
        g.bar(line, thin, hair, 3);
    }
    return std::move(g.data());
}

Built build(const Parts& a, const Frames& pose, float cell, bool fine)
{
    const auto& rest = a.kind.rest;
    Solid s;
    auto place = [&](Lump l) {
        const Frame& f = pose[size_t(l.bone)];
        const glm::vec3 j = rest[size_t(l.bone)];
        const float big = l.bone >= Head && l.bone <= EarR ? a.kind.head : 1.0f;
        l.ra *= big, l.rb *= big, l.blend *= big;
        l.b = l.egg ? l.b * big : f * (a.kind.fit(l.bone, l.b) - j);
        l.a = f * (a.kind.fit(l.bone, l.a) - j);
        l.tilt = f.q * l.tilt;
        return l;
    };
    for (const Lump& l : a.lumps)
        s.lumps.push_back(place(l));
    for (const Lump& l : a.cuts)
        s.cuts.push_back(place(l));
    const Surface raw = skinOf(s, cell);

    Built out;
    redline::SkinnedMeshData& m = out.all;
    m.inverseBind.resize(kBones);
    std::array<glm::mat4, kBones> toRest;
    for (size_t b = 0; b < size_t(kBones); ++b) {
        m.inverseBind[b] = glm::inverse(glm::translate(glm::mat4(1.0f), pose[b].p) * glm::mat4_cast(pose[b].q));
        toRest[b] = glm::translate(glm::mat4(1.0f), rest[b]) * m.inverseBind[b];
    }
    // Which bones move each point, and where it is on the standing animal (coats are painted there).
    const float soft = 0.0065f * std::max(a.kind.size, 0.45f);
    std::vector<redline::SkinWeights> weights(raw.points.size());
    std::vector<glm::vec3> home(raw.points.size()), homeN(raw.points.size());
    std::vector<int> main(raw.points.size());
    for (size_t i = 0; i < raw.points.size(); ++i) {
        float best = 1e9f;
        std::array<float, kBones> near;
        near.fill(1e9f);
        for (const Lump& l : s.lumps) {
            const float d = Solid::one(l, raw.points[i]);
            near[size_t(l.bone)] = std::min(near[size_t(l.bone)], d);
            best = std::min(best, d);
        }
        std::array<std::pair<float, int>, kBones> w;
        for (int b = 0; b < kBones; ++b) {
            const float wide = b <= Neck || b == ArmL || b == ArmR || b == ThighL || b == ThighR ? 1.7f : 1.0f; // the trunk gives over a longer stretch
            w[size_t(b)] = {near[size_t(b)] > 1e8f ? 0.0f : std::exp(-(near[size_t(b)] - best) / (soft * wide)), b};
        }
        std::partial_sort(w.begin(), w.begin() + 4, w.end(), std::greater<>());
        float sum = 0.0f;
        for (size_t k = 0; k < 4; ++k)
            sum += w[k].first;
        glm::mat4 back(0.0f);
        for (size_t k = 0; k < 4; ++k) {
            weights[i].bone[k] = uint8_t(w[k].second);
            weights[i].weight[k] = w[k].first / sum;
            back += toRest[size_t(w[k].second)] * weights[i].weight[k];
        }
        main[i] = w[0].second;
        home[i] = glm::vec3(back * glm::vec4(raw.points[i], 1.0f));
        homeN[i] = glm::normalize(glm::mat3(back) * raw.normals[i]);
    }
    // Each triangle takes its hair map from the side it mostly faces; hair lies toward the tail, and down the legs.
    std::vector<std::array<int, 7>> made(raw.points.size(), {-1, -1, -1, -1, -1, -1, -1});
    for (size_t t = 0; t + 2 < raw.index.size(); t += 3) {
        const uint32_t v[3] = {raw.index[t], raw.index[t + 1], raw.index[t + 2]};
        const glm::vec3 n = glm::abs(homeN[v[0]] + homeN[v[1]] + homeN[v[2]]), c = (home[v[0]] + home[v[1]] + home[v[2]]) / 3.0f;
        const int bone = main[v[0]];
        const bool leg = legBone(bone) && !(bone == ThighL || bone == ThighR);
        const int axis = n.x > n.y && n.x > n.z ? 0 : n.y > n.z ? 1 : 2;
        const bool bare = a.bare(a.kind.plain(bone, c), bone);
        const size_t chart = bare ? 6 : size_t(axis + (leg ? 3 : 0));
        for (uint32_t i : v) {
            int& at = made[i][chart];
            if (at < 0) {
                at = int(m.bindPose.vertices.size());
                const glm::vec3 p = home[i];
                const Hair h = a.coat(a.kind.plain(main[i], p), main[i]);
                redline::Vertex x{};
                x.position = raw.points[i];
                x.normal = raw.normals[i];
                x.color = bare ? a.skin * (0.85f + 0.3f * noise(p * 700.0f)) : h.color;
                x.material = float(bare ? Material::Plain : Material::Fur);
                x.layer = bare ? -1.0f : redline::furLayer(h.length);
                x.uv = axis == 0 ? (leg ? glm::vec2(-p.y, p.z) : glm::vec2(-p.z, p.y)) : axis == 1 ? glm::vec2(-p.z, p.x + 0.37f) : glm::vec2(-p.y, p.x + 0.71f);
                m.bindPose.vertices.push_back(x);
                m.weights.push_back(weights[i]);
            }
            m.bindPose.indices.push_back(uint32_t(at));
            if (!bare)
                out.fur.bindPose.indices.push_back(uint32_t(at));
        }
    }
    out.fur.bindPose.vertices = m.bindPose.vertices;
    out.fur.weights = m.weights;
    out.fur.inverseBind = m.inverseBind;

    // Ears, eyes and whiskers are their own pieces, placed on the head.
    auto add = [&](const redline::MeshData& piece, int bone) {
        const Frame& f = pose[size_t(bone)];
        const size_t first = m.bindPose.vertices.size();
        for (redline::Vertex x : piece.vertices) {
            x.position = f * (a.kind.fit(bone, x.position) - rest[size_t(bone)]);
            x.normal = f.q * x.normal;
            m.bindPose.vertices.push_back(x);
        }
        for (uint32_t i : piece.indices)
            m.bindPose.indices.push_back(uint32_t(first) + i);
        pin(m, first, bone);
    };
    for (float side : {1.0f, -1.0f}) {
        add(earOf(a, side, fine), side > 0 ? EarL : EarR);
        add(eyeOf(a, side, fine), Head);
        if (fine)
            add(whiskersOf(a, side), Head);
    }
    return out;
}

// How each of the cat's shapes holds itself.
Posture sitting()
{
    Posture p;
    p.pelvis = {0, -0.145f, 0.060f};
    p.pelvisPitch = -0.80f;
    p.chest = {0, 0.000f, -0.006f};
    p.chestPitch = -0.62f;
    p.neckPitch = -0.38f;
    p.paw[0] = {-0.014f, 0, -0.022f};
    p.paw[1] = {0.014f, 0, -0.022f};
    p.paw[2] = {0.016f, 0, 0.128f};
    p.paw[3] = {-0.016f, 0, 0.128f};
    p.flatHocks = true;
    p.knees = 0.35f;
    return p;
}
Posture lying(const Kind& k)
{
    Posture p;
    p.pelvis = {0, -k.drop - 0.022f, 0.006f};
    p.pelvisPitch = 0.10f;
    p.chest = {0, -k.drop + 0.004f, -0.004f};
    p.neckPitch = -0.12f;
    p.paw[0] = {-0.012f, 0, 0.030f};
    p.paw[1] = {0.012f, 0, 0.030f};
    p.paw[2] = {0.010f, 0, 0.075f};
    p.paw[3] = {-0.010f, 0, 0.075f};
    p.flatHocks = true;
    p.knees = 0.15f;
    return p;
}
void carry(Posture& p, bool bob, float up, float sway, float t, bool down)
{
    // Up like a question mark, or hanging clear; round the feet when it's settled.
    for (int i = 0; i < 6; ++i) {
        const float u = float(i) / 5.0f;
        if (down) {
            p.tailLift[i] = i == 0 ? (bob ? -0.2f : -0.25f) : 0.0f;
            p.tailSway[i] = bob ? 0.1f : 0.12f + 0.34f * u;
        } else {
            p.tailLift[i] = i == 0 ? glm::mix(bob ? 0.35f : -0.75f, 1.35f, up) : glm::mix(0.13f, i > 3 ? 0.22f : 0.0f, up);
            p.tailSway[i] = 0.0f;
        }
        p.tailSway[i] += sway * (bob ? 0.10f : 0.14f) * std::sin(t * 1.7f - u * 1.6f) * (0.3f + u);
    }
}
bool bobtailed(Beasts::Coat c) { return c == Beasts::Coat::Calico || c == Beasts::Coat::Tuxedo; }
void place(std::vector<glm::mat4>& bones, const Frames& f)
{
    bones.resize(f.size());
    for (size_t i = 0; i < f.size(); ++i)
        bones[i] = glm::translate(glm::mat4(1.0f), f[i].p) * glm::mat4_cast(f[i].q);
}
} // namespace

void Beasts::Cat::step(float dt, float metres, float mps)
{
    static const Kind k = catKind(0.24f);
    speed += (mps - speed) * std::min(1.0f, dt * 7.0f);
    phase += metres / std::max(strideOf(k, speed), 0.05f);
    phase -= std::floor(phase);
    // Up out of one pose before going down into another.
    if (m_in == Pose::Stand)
        m_in = pose, m_settle = 0.0f;
    const bool rise = mps > 0.05f || m_in != pose;
    m_settle = std::clamp(m_settle + dt * (rise ? -2.6f : 1.5f), 0.0f, 1.0f);
    if (m_settle <= 0.0f && rise)
        m_in = Pose::Stand;
    m_yaw += (std::clamp(lookYaw, -1.2f, 1.2f) - m_yaw) * std::min(1.0f, dt * 6.0f);
    m_pitch += (std::clamp(lookPitch, -0.8f, 0.6f) - m_pitch) * std::min(1.0f, dt * 6.0f);
}
void Beasts::Rat::step(float metres, float mps)
{
    static const Kind k = ratKind();
    speed = mps;
    phase += metres / std::max(strideOf(k, mps), 0.02f);
    phase -= std::floor(phase);
}

void Beasts::load()
{
    std::vector<std::function<void()>> jobs;
    auto finish = [](Body& to, Built&& b, bool fine) {
        if (fine)
            to.full = std::move(b.all), to.fur = std::move(b.fur);
        else
            to.light = std::move(b.all);
    };
    for (bool fine : {true, false}) {
        for (size_t c = 0; c < size_t(Coat::Count); ++c)
            for (size_t p = 0; p < size_t(Pose::Count); ++p)
                jobs.push_back([this, finish, c, p, fine] {
                    const Parts parts = catParts(Coat(c));
                    Posture q = Pose(p) == Pose::Sit ? sitting() : Pose(p) == Pose::Loaf ? lying(parts.kind) : Posture{};
                    if (Pose(p) != Pose::Stand)
                        carry(q, bobtailed(Coat(c)), 0.0f, 0.0f, 0.0f, true);
                    finish(m_cats[c][p], build(parts, framesOf(parts.kind, q), fine ? 0.0024f : 0.0062f, fine), fine);
                });
        jobs.push_back([this, finish, fine] {
            const Parts parts = ratParts();
            finish(m_rat, build(parts, framesOf(parts.kind, Posture{}), fine ? 0.0011f : 0.0028f, fine), fine);
        });
    }
    std::atomic<size_t> next{0};
    std::vector<std::thread> crew;
    for (unsigned k = 0; k < std::clamp(std::thread::hardware_concurrency(), 1u, 12u); ++k)
        crew.emplace_back([&] {
            for (size_t i; (i = next++) < jobs.size();)
                jobs[i]();
        });
    for (std::thread& t : crew)
        t.join();
}

void Beasts::upload()
{
    auto up = [](Body& b) {
        b.fullMesh = std::make_unique<redline::Mesh>(redline::skinnedMeshData(b.full));
        b.lightMesh = std::make_unique<redline::Mesh>(redline::skinnedMeshData(b.light));
        b.furMesh = std::make_unique<redline::Mesh>(redline::skinnedMeshData(b.fur));
        for (redline::SkinnedMeshData* m : {&b.full, &b.light, &b.fur}) { // only the bones matter now
            m->bindPose = {};
            m->weights = {};
        }
    };
    for (auto& coat : m_cats)
        for (Body& b : coat)
            up(b);
    up(m_rat);
}

void Beasts::put(const Stage& s, const Body& b, const glm::vec3& at, float yaw, const glm::vec3& eye, float close, float pad) const
{
    const float far = glm::distance(s.world(at), eye);
    const bool near = far < close;
    const glm::mat4 turn = glm::mat4(s.turn) * glm::rotate(glm::mat4(1.0f), yaw, Y);
    for (glm::mat4& m : m_bones)
        m = turn * m;
    redline::MeshInstance i;
    i.mesh = near ? b.fullMesh.get() : b.lightMesh.get();
    if (near)
        i.shadowMesh = b.lightMesh.get();
    i.position = s.world(at);
    i.bones = redline::appendBonePalette(b.full, m_bones, *s.bones);
    i.bounds = redline::poseBounds(m_bones, i.position, pad);
    s.out->push_back(i);
    if (!near)
        return;
    // The coat: the same skin again, further and further out, more hairs missing each time.
    const int layers = far < close * 0.3f ? 10 : far < close * 0.6f ? 6 : 3;
    i.mesh = b.furMesh.get();
    i.shadowMesh = nullptr;
    for (int k = 1; k <= layers; ++k) {
        i.params = {float(k) / float(layers), 1.0f, 1.0f / float(layers), 8192.0f};
        s.out->push_back(i);
    }
}

void Beasts::draw(const Stage& s, const Cat& c, const glm::vec3& eye, float seconds) const
{
    const bool bob = bobtailed(c.coat);
    static const Kind kinds[2] = {catKind(0.24f), catKind(0.062f)};
    const Kind& k = kinds[bob];
    const float t = seconds + float(c.seed % 101) * 0.73f;
    // What the head does on top of any pose.
    const float glance = c.speed < 0.2f ? 0.22f * std::sin(t * 0.41f) * std::sin(t * 0.17f + 1.0f) : 0.0f;
    const float twitch = std::pow(std::max(0.0f, std::sin(t * 0.9f + float(c.seed % 7))), 60.0f) * std::sin(t * 40.0f) * 0.4f;
    auto top = [&](Posture& p, bool down) {
        const float yaw = c.m_yaw + glance * (1.0f - c.eat);
        p.neckYaw = yaw * 0.45f;
        p.headYaw = yaw;
        p.neckPitch = glm::mix(p.neckPitch + c.m_pitch * 0.25f, down ? 0.85f : 1.35f, c.eat) + 0.5f * c.fear;
        p.headPitch = glm::mix(c.m_pitch, 0.62f, c.eat) + c.eat * 0.07f * std::sin(t * 17.0f) + (c.speed > 2.0f ? 0.0f : 0.02f * std::sin(t * 1.1f));
        p.ears = c.fear;
        p.earTwitch = twitch;
        carry(p, bob, c.fear > 0.5f ? 0.0f : c.tail, 1.0f, t, down);
    };
    Posture up = moving(k, c.speed, c.phase, t);
    if (c.speed > 0.1f)
        up.neckPitch = 0.12f + 0.25f * ease((c.speed - 1.0f) / 3.0f);
    up.pelvis.y -= c.fear * 0.05f;
    up.chest.y -= c.fear * 0.05f;
    top(up, false);
    Frames f = framesOf(k, up);
    if (c.m_in != Pose::Stand && c.m_settle > 0.0f) {
        Posture down = c.m_in == Pose::Sit ? sitting() : lying(k);
        down.chest.y += 0.0016f * std::sin(t * (c.m_in == Pose::Loaf ? 1.7f : 2.2f));
        top(down, true);
        f = mix(f, framesOf(k, down), ease(c.m_settle));
    }
    place(m_bones, f);
    put(s, m_cats[size_t(c.coat)][size_t(c.m_settle > 0.5f ? c.m_in : Pose::Stand)], c.at, c.yaw, eye, 8.0f, 0.10f);
}

void Beasts::draw(const Stage& s, const Rat& r, const glm::vec3& eye, float seconds) const
{
    static const Kind k = ratKind();
    const float t = seconds + float(r.seed % 101) * 0.61f;
    Posture p = moving(k, r.speed, r.phase, t);
    const float still = 1.0f - ease(r.speed / 0.2f);
    p.headPitch = -0.05f + still * 0.12f * std::sin(t * 9.0f) * std::sin(t * 1.3f);
    p.headYaw = still * 0.4f * std::sin(t * 0.8f);
    p.neckYaw = p.headYaw * 0.5f;
    if (r.up > 0.0f) { // up on its haunches, hands to its chest
        const float u = ease(r.up);
        p.pelvisPitch = -0.55f * u;
        p.chest += glm::vec3(0, 0.034f, -0.020f) * u;
        p.chestPitch = -0.75f * u;
        p.neckPitch = -0.6f * u;
        for (int i : {0, 1}) {
            p.paw[i] = {(i ? 0.006f : -0.006f) * u, (0.036f + 0.002f * std::sin(t * 11.0f)) * u, 0.004f * u};
            p.heel[i] = 0.9f * u;
        }
    }
    for (int i = 0; i < 6; ++i) {
        p.tailSway[i] = 0.14f * std::sin(t * 1.3f + float(r.seed % 11) - float(i) * 0.8f) + 0.10f * ease(r.speed) * std::sin(r.phase * kTau - float(i));
        p.tailLift[i] = i == 0 ? 0.10f * ease(r.speed) : 0.02f;
    }
    place(m_bones, framesOf(k, p));
    put(s, m_rat, r.at, r.yaw, eye, 4.0f, 0.05f);
}

} // namespace deck::tokyo
