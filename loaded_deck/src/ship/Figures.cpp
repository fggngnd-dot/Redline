#include "Figures.h"

#include "../Geo.h"
#include "../Look.h"

#include "Animation.h"
#include "CharacterMeshes.h"
#include "HairSim.h"
#include "HumanDetail.h"

#include <redline/Log.h>

#include <algorithm>
#include <atomic>
#include <functional>
#include <thread>

namespace deck {
using namespace redline::physics;
using namespace redline::anim;
using redline::Material;
using sandbox::CharacterLook;

namespace {
constexpr glm::vec3 X{1, 0, 0}, Y{0, 1, 0}, Z{0, 0, 1};
glm::quat about(float a, const glm::vec3& axis) { return glm::angleAxis(a, axis); }
using World = std::array<BoneTransform, BoneCount>;

CharacterLook lookOf(Who w, float& height)
{
    CharacterLook c;
    c.denim = c.shortSleeves = c.shorts = c.wearsJacket = false;
    c.coatLength = 0.0f;
    c.wardrobe = "deck64";
    c.expressions = "teo";
    auto body = [&](std::vector<std::pair<std::string, float>> b, float tall) { c.body = std::move(b); height = tall; };
    auto wear = [&](const char* garment, glm::vec3 dye = glm::vec3(1.0f)) {
        c.outfit.push_back(garment);
        c.outfitTint.push_back(dye);
    };
    const glm::vec3 black{0.12f, 0.12f, 0.13f}, leather{0.09f, 0.08f, 0.08f};
    c.female = w == Who::Star || w == Who::Widow;
    c.stubble = false;
    switch (w) {
    case Who::Heir: // Shintaro Kuze, thirty-one, midnight blue and a silver tie
        body({{"asian-male-young", 0.72f}, {"characters/people/p22", 0.28f}}, 1.70f);
        c.skin = {0.80f, 0.63f, 0.49f}, c.hair = {0.040f, 0.037f, 0.036f}, c.iris = {0.14f, 0.09f, 0.06f};
        wear("shirt"), wear("tie", {0.66f, 0.66f, 0.70f}), wear("trousers", {0.11f, 0.13f, 0.24f}), wear("jacket", {0.11f, 0.13f, 0.24f}), wear("shoes", leather);
        break;
    case Who::Sharp: // Amos Teller, sixty-eight, in his shirtsleeves whoever's looking
        body({{"caucasian-male-old", 0.65f}, {"characters/people/p24", 0.35f}}, 1.75f);
        c.skin = {0.82f, 0.62f, 0.52f}, c.hair = {0.62f, 0.60f, 0.57f}, c.iris = {0.33f, 0.44f, 0.50f};
        wear("shirt", {0.95f, 0.93f, 0.88f}), wear("tie", {0.34f, 0.10f, 0.10f}), wear("trousers", {0.30f, 0.28f, 0.26f}), wear("waistcoat", {0.32f, 0.29f, 0.24f}), wear("shoes", {0.16f, 0.11f, 0.08f});
        break;
    case Who::Star: // Reiko Asagiri
        body({{"asian-female-young", 0.80f}, {"characters/people/p21", 0.20f}}, 1.62f);
        c.skin = {0.90f, 0.73f, 0.60f}, c.hair = {0.040f, 0.034f, 0.034f}, c.iris = {0.16f, 0.10f, 0.06f};
        c.hairLength = 0.55f;
        wear("dress", {0.62f, 0.05f, 0.08f}), wear("pumps", {0.45f, 0.05f, 0.07f});
        break;
    case Who::Cook: // Walt Dubiak, commissaryman second class, in his whites
        body({{"caucasian-male-young", 0.45f}, {"characters/people/p18", 0.55f}}, 1.79f);
        c.skin = {0.86f, 0.62f, 0.51f}, c.hair = {0.34f, 0.22f, 0.12f}, c.iris = {0.28f, 0.40f, 0.50f};
        c.stubble = true;
        wear("workshirt", {0.97f, 0.97f, 0.95f}), wear("trousers", {0.97f, 0.97f, 0.95f}), wear("shoes", leather);
        break;
    case Who::Widow: // Mrs Edith Vane
        body({{"caucasian-female-old", 0.55f}, {"characters/people/p17", 0.45f}}, 1.61f);
        c.skin = {0.86f, 0.70f, 0.61f}, c.hair = {0.56f, 0.55f, 0.54f}, c.iris = {0.38f, 0.42f, 0.42f};
        c.hairLength = 0.08f;
        wear("dress", black), wear("pumps", leather);
        break;
    default: // Captain Lindqvist
        body({{"caucasian-male-old", 0.80f}, {"caucasian-male-young", 0.20f}}, 1.84f);
        c.skin = {0.78f, 0.55f, 0.44f}, c.hair = {0.72f, 0.71f, 0.69f}, c.iris = {0.32f, 0.46f, 0.58f};
        c.stubble = true;
        wear("shirt"), wear("tie", black), wear("trousers", {0.11f, 0.13f, 0.20f}), wear("jacket", {0.11f, 0.13f, 0.20f}), wear("shoes", leather);
        break;
    }
    return c;
}

// --- Hands and feet put where they belong ---------------------------------------
glm::quat between(const glm::vec3& a, const glm::vec3& b)
{
    const glm::vec3 u = glm::normalize(a), v = glm::normalize(b);
    const float d = glm::dot(u, v);
    if (d < -0.9999f)
        return about(kPi, std::abs(u.x) < 0.9f ? X : Y);
    return glm::normalize(glm::quat(1.0f + d, glm::cross(u, v)));
}
// The middle joint of a limb from a to b, bent toward pole; b comes in if it's out of reach.
glm::vec3 middle(const glm::vec3& a, glm::vec3& b, float l1, float l2, const glm::vec3& pole)
{
    const glm::vec3 to = b - a;
    const float d = std::clamp(glm::length(to), std::abs(l1 - l2) + 0.01f, (l1 + l2) * 0.998f);
    const glm::vec3 n = glm::normalize(to);
    b = a + n * d;
    const float x = (l1 * l1 - l2 * l2 + d * d) / (2.0f * d);
    glm::vec3 side = pole - n * glm::dot(pole, n);
    side = glm::length(side) > 1e-4f ? glm::normalize(side) : Y;
    return a + n * x + side * std::sqrt(std::max(l1 * l1 - x * x, 0.0f));
}
glm::quat handFacing(Side s, const DetailRig& rig, const glm::vec3& palm, const glm::vec3& fingers)
{
    const float m = s == Side::Left ? 1.0f : -1.0f;
    const glm::vec3 p0 = glm::normalize(rig.spreadAxis * glm::vec3(m, 1, 1));
    glm::vec3 f0{0, -1, 0};
    f0 = glm::normalize(f0 - p0 * glm::dot(f0, p0));
    const glm::vec3 p1 = glm::normalize(palm), f1 = glm::normalize(fingers - p1 * glm::dot(fingers, p1));
    const glm::mat3 from(p0, f0, glm::cross(p0, f0)), to(p1, f1, glm::cross(p1, f1));
    return glm::normalize(glm::quat_cast(to * glm::transpose(from)));
}
// The hand closes on `point`, the elbow toward `pole`. weight eases it in over the pose.
void reach(World& w, DetailPose& pose, const DetailRig& rig, Side s, const glm::vec3& point, const glm::vec3& palm, const glm::vec3& fingers, const glm::vec3& pole, Grip grip, float weight)
{
    const size_t up = s == Side::Left ? UpperArmL : UpperArmR, fore = s == Side::Left ? ForeArmL : ForeArmR;
    const glm::vec3 mirror(s == Side::Left ? 1.0f : -1.0f, 1, 1);
    const glm::vec3 socket = rig.offset[MiddleL1] * mirror * 0.85f + rig.spreadAxis * mirror * 0.022f;
    const glm::quat hand = handFacing(s, rig, palm, fingers);
    const glm::vec3 toElbow = glm::conjugate(w[up].rotation) * (w[fore].position - w[up].position), toWrist = rig.offset[HandL] * mirror;
    glm::vec3 wrist = point - hand * socket;
    const glm::vec3 elbow = middle(w[up].position, wrist, glm::length(toElbow), glm::length(toWrist), pole);
    glm::quat upper = between(w[up].rotation * toElbow, elbow - w[up].position) * w[up].rotation;
    glm::quat lower = between(upper * toWrist, wrist - elbow) * upper;
    // The forearm turns over with the hand: most of the twist, about its own length.
    const glm::vec3 axis = glm::normalize(toWrist);
    const glm::quat rel = glm::conjugate(lower) * hand;
    const float twist = wrapPi(2.0f * std::atan2(glm::dot(glm::vec3(rel.x, rel.y, rel.z), axis), rel.w));
    lower = glm::normalize(lower * about(twist * 0.62f, axis));
    upper = upper * about(std::clamp(twist * 0.18f, -0.5f, 0.5f), glm::normalize(toElbow));
    const glm::vec3 shoulder = w[up].position;
    w[up].rotation = glm::normalize(glm::slerp(w[up].rotation, upper, weight));
    w[fore].position = shoulder + w[up].rotation * toElbow;
    w[fore].rotation = glm::normalize(glm::slerp(w[fore].rotation, lower, weight));
    HandPose h = gripPose(grip, s, rig);
    h.hand = glm::normalize(glm::conjugate(w[fore].rotation) * hand);
    blendHand(pose.hand(s), h, weight);
}
void plant(World& w, const HumanoidRig& rig, bool left, glm::vec3 ankle, const glm::quat& foot, const glm::vec3& pole)
{
    const size_t thigh = left ? ThighL : ThighR, shin = thigh + 1, ft = thigh + 2;
    const glm::vec3 knee0 = rig.restOffset(int(shin)), ankle0 = rig.restOffset(int(ft));
    const glm::vec3 knee = middle(w[thigh].position, ankle, glm::length(knee0), glm::length(ankle0), pole);
    w[thigh].rotation = glm::normalize(between(w[Pelvis].rotation * knee0, knee - w[thigh].position) * w[Pelvis].rotation);
    w[shin].position = knee;
    w[shin].rotation = glm::normalize(between(w[thigh].rotation * ankle0, ankle - knee) * w[thigh].rotation);
    w[ft].position = ankle;
    w[ft].rotation = foot;
}
} // namespace

void Figure::walk(float metres, float mps)
{
    speed = mps;
    phase += sandbox::strideAdvance(metres, mps, sandbox::motion::Gait::Normal, seed);
}

bool Figures::load()
{
    m_bodies.clear();
    m_bodies.resize(size_t(Who::Count));
    std::atomic<bool> good{true};
    auto build = [&](size_t i) {
        Body& b = m_bodies[i];
        float height = 1.7f;
        const CharacterLook look = lookOf(Who(i), height);
        b.rig = std::make_unique<HumanoidRig>(height, 22.0f * height * height);
        std::string error;
        redline::SkinnedMeshData full, lightHair;
        if (!sandbox::loadHumanBody(*b.rig, look, full, &error, &lightHair, nullptr, nullptr, &b.moves)) {
            redline::log::error("Rivals: " + error);
            good = false;
            return;
        }
        b.light = sandbox::simplifyBody(full, height, 0.045f);
        sandbox::appendSkinned(b.light, lightHair);
        dress(Who(i), b, full);
        split(b, full);
        b.state.seed = 77u + uint32_t(i) * 131u;
        b.state.time = float(i) * 3.7f;
    };
    // The files are cached by whoever reads them first, so one after another until all have been read.
    build(0);
    build(1);
    build(4);
    std::vector<std::thread> crew;
    for (size_t i : {size_t(2), size_t(3), size_t(5)})
        crew.emplace_back([&, i] { build(i); });
    for (std::thread& t : crew)
        t.join();
    return good;
}

// Cuts the mesh in two: the triangles an expression can move, and the rest. Only the first is
// sent to the card again as it changes, some thousands of vertices instead of forty.
void Figures::split(Body& b, redline::SkinnedMeshData& full)
{
    const size_t n = full.bindPose.vertices.size();
    std::vector<char> moves(n, 0);
    for (const auto& u : b.moves.units)
        for (const auto& [v, d] : u.offsets)
            if (v < n)
                moves[v] = 1;
    std::vector<uint32_t> to[2] = {std::vector<uint32_t>(n, UINT32_MAX), std::vector<uint32_t>(n, UINT32_MAX)};
    redline::SkinnedMeshData* part[2] = {&b.rest, &b.face};
    for (redline::SkinnedMeshData* p : part) {
        *p = {};
        p->inverseBind = full.inverseBind;
        p->firstDetailBone = full.firstDetailBone;
        p->detailRig = full.detailRig;
        p->bindPose.origin = full.bindPose.origin;
    }
    const auto& idx = full.bindPose.indices;
    for (size_t i = 0; i + 2 < idx.size(); i += 3) {
        const int k = moves[idx[i]] || moves[idx[i + 1]] || moves[idx[i + 2]] ? 1 : 0;
        for (size_t c = 0; c < 3; ++c) {
            uint32_t& t = to[k][idx[i + c]];
            if (t == UINT32_MAX) {
                t = uint32_t(part[k]->bindPose.vertices.size());
                part[k]->bindPose.vertices.push_back(full.bindPose.vertices[idx[i + c]]);
                part[k]->bindPose.bounds.include(full.bindPose.vertices[idx[i + c]].position);
                part[k]->weights.push_back(full.weights[idx[i + c]]);
            }
            part[k]->bindPose.indices.push_back(t);
        }
    }
    for (auto& u : b.moves.units) {
        std::vector<std::pair<uint32_t, glm::vec3>> kept;
        for (const auto& [v, d] : u.offsets)
            if (v < n && to[1][v] != UINT32_MAX)
                kept.emplace_back(to[1][v], d);
        u.offsets = std::move(kept);
    }
    b.shown = b.face.bindPose.vertices;
}

// What the wardrobe hasn't got, fitted to each of them: hats, spectacles, pearls, braid.
void Figures::dress(Who who, Body& b, const redline::SkinnedMeshData& full)
{
    // Stood on the rest skeleton, with the bone each point mostly follows.
    const auto& src = full.bindPose.vertices;
    std::vector<int> main(src.size());
    std::vector<glm::vec3> v(src.size());
    for (size_t i = 0; i < src.size(); ++i) {
        const auto& w = full.weights[i];
        size_t best = 0;
        glm::vec3 p(0.0f);
        float sum = 0.0f;
        for (size_t j = 0; j < 4; ++j) {
            best = w.weight[j] > w.weight[best] ? j : best;
            const int core = coreBoneOf(int(w.bone[j]));
            p += w.weight[j] * (b.rig->restJoint(core) + glm::vec3(full.inverseBind[size_t(core)] * glm::vec4(src[i].position, 1.0f)));
            sum += w.weight[j];
        }
        v[i] = p / std::max(sum, 1e-6f);
        main[i] = coreBoneOf(int(w.bone[best]));
    }
    auto is = [&](size_t i, Material m) { return int(src[i].material + 0.01f) == int(m); };
    glm::vec3 eye[2]{};
    int eyes[2]{};
    float crown = 0.0f, brow = -1.0f, back = 1.0f;
    for (size_t i = 0; i < v.size(); ++i) {
        if (main[i] != Head)
            continue;
        if (is(i, Material::Eye)) {
            const int k = v[i].x < 0.0f;
            eye[k] += v[i];
            ++eyes[k];
        } else if (is(i, Material::Skin))
            crown = std::max(crown, v[i].y);
    }
    for (int k = 0; k < 2; ++k)
        eye[k] = eyes[k] ? eye[k] / float(eyes[k]) : b.rig->restJoint(Head) + glm::vec3(k ? -0.032f : 0.032f, 0.09f, 0.08f);
    float wide = 0.07f;
    for (size_t i = 0; i < v.size(); ++i)
        if (main[i] == Head && is(i, Material::Skin) && std::abs(v[i].y - (eye[0].y + 0.055f)) < 0.012f) { // the forehead's own ring
            brow = std::max(brow, v[i].z);
            back = std::min(back, v[i].z);
            wide = std::max(wide, std::abs(v[i].x));
        }
    const glm::vec3 skull{0.0f, eye[0].y + 0.055f, (brow + back) * 0.5f};
    const float deep = (brow - back) * 0.5f;
    // The hair a hat has to go over: most of it, where a band would sit.
    float hair = wide;
    {
        std::vector<float> out;
        for (size_t i = 0; i < v.size(); ++i)
            if (main[i] == Head && is(i, Material::Strands) && std::abs(v[i].y - (skull.y + 0.02f)) < 0.015f)
                out.push_back(std::hypot(v[i].x, (v[i].z - skull.z) * wide / deep));
        if (out.size() > 50) {
            std::nth_element(out.begin(), out.begin() + ptrdiff_t(out.size() * 8 / 10), out.end());
            hair = std::max(hair, out[out.size() * 8 / 10]);
        }
    }

    // A loop laid round the body where height(a) says, just off what's there. a: 0 the front.
    auto loop = [&](const std::function<float(float)>& height, const std::function<bool(size_t)>& of, glm::vec2 centre, float off, int n) {
        std::vector<float> r(size_t(n), 0.0f);
        for (size_t i = 0; i < v.size(); ++i) {
            if (!of(i))
                continue;
            const glm::vec2 d{v[i].x - centre.x, v[i].z - centre.y};
            const float a = std::atan2(d.x, d.y);
            if (std::abs(v[i].y - height(a)) > 0.012f)
                continue;
            const int k = int(std::lround((a / kTau + 1.0f) * float(n))) % n;
            for (int j = -2; j <= 2; ++j)
                r[size_t((k + j + n) % n)] = std::max(r[size_t((k + j + n) % n)], glm::length(d));
        }
        for (int pass = 0; pass < 3; ++pass) { // spans what it can't touch
            const std::vector<float> was = r;
            for (int k = 0; k < n; ++k)
                r[size_t(k)] = std::max(was[size_t(k)], (was[size_t((k + 1) % n)] + was[size_t((k + n - 1) % n)]) * 0.5f);
        }
        for (int pass = 0; pass < n / 15; ++pass) { // cloth and string don't follow every crease
            const std::vector<float> was = r;
            for (int k = 0; k < n; ++k)
                r[size_t(k)] = was[size_t(k)] * 0.5f + (was[size_t((k + 1) % n)] + was[size_t((k + n - 1) % n)]) * 0.25f;
        }
        std::vector<glm::vec3> p;
        for (int k = 0; k < n; ++k) {
            const float a = kTau * float(k) / float(n), rr = r[size_t(k)] + off;
            p.push_back({centre.x + std::sin(a) * rr, height(a > kPi ? a - kTau : a), centre.y + std::cos(a) * rr});
        }
        return p;
    };
    auto wear = [&](int bone, Geo& g, bool glass = false) {
        redline::MeshData m = std::move(g.data());
        m.bounds = {};
        for (redline::Vertex& p : m.vertices) {
            p.position -= b.rig->restJoint(bone);
            m.bounds.include(p.position);
        }
        b.worn.push_back({bone, std::move(m), glass, nullptr});
    };
    // Something turned about the skull's own axis, tipped forward and round the longer way.
    auto hat = [&](const std::vector<glm::vec2>& profile, const Skin& s, const glm::vec3& at, float tip) {
        Geo raw, g;
        raw.turned({0, 0, 0}, profile, s, 48);
        redline::MeshData m = std::move(raw.data());
        const glm::mat3 t = glm::mat3_cast(about(tip, X));
        for (redline::Vertex& p : m.vertices) {
            p.position.z *= deep / wide;
            p.position = t * p.position;
            p.normal = glm::normalize(t * p.normal);
        }
        g.append(m, glm::mat3(1.0f), at);
        wear(Head, g);
    };
    const glm::vec3 neck = b.rig->restJoint(Head);
    auto throat = [&](size_t i) { return (main[i] == Head || main[i] == Chest) && std::abs(v[i].x) < 0.13f && !is(i, Material::Strands); };

    if (who == Who::Sharp) { // steel spectacles, low on the nose
        Geo g, panes;
        for (int k = 0; k < 2; ++k) {
            const float s = k ? -1.0f : 1.0f;
            const glm::vec3 c = eye[k] + glm::vec3(0.0f, -0.006f, 0.026f);
            std::vector<glm::vec3> rim;
            for (int i = 0; i < 28; ++i) {
                const float a = kTau * float(i) / 28.0f;
                rim.push_back(c + glm::vec3(0.0205f * std::cos(a), 0.0165f * std::sin(a), -0.003f * std::abs(std::cos(a))));
            }
            g.bar(rim, 0.0009f, metal({0.80f, 0.78f, 0.72f}, 0.2f), 6, true);
            g.bar({c + glm::vec3(s * 0.0205f, 0.003f, -0.003f), {s * (wide + 0.001f), c.y + 0.006f, c.z - 0.030f}, {s * (wide + 0.002f), c.y + 0.004f, skull.z + 0.005f}}, 0.0008f, metal({0.80f, 0.78f, 0.72f}, 0.2f), 6);
            const uint32_t m = panes.put(c, Z, {{0.9f, 0.95f, 0.95f}, Material::Glass, -1}, {0, 0});
            for (const glm::vec3& p : rim)
                panes.put(p, Z, {{0.9f, 0.95f, 0.95f}, Material::Glass, -1}, {0, 0});
            for (uint32_t i = 0; i < 28; ++i)
                panes.addTriangle(m, m + 1 + i, m + 1 + (i + 1) % 28);
        }
        const glm::vec3 a = eye[0] + glm::vec3(-0.0205f, -0.004f, 0.026f), c = eye[1] + glm::vec3(0.0205f, -0.004f, 0.026f);
        g.bar({a, (a + c) * 0.5f + glm::vec3(0, 0.005f, 0.004f), c}, 0.0009f, metal({0.80f, 0.78f, 0.72f}, 0.2f), 6);
        wear(Head, g);
        wear(Head, panes, true);
    }
    if (who == Who::Star || who == Who::Widow) { // pearls; the star's are paste
        auto drop = [&](float a) { return neck.y - 0.012f - (who == Who::Star ? 0.040f : 0.050f) * (0.5f + 0.5f * std::cos(a)); };
        const auto line = loop(drop, throat, {0.0f, neck.z}, 0.0035f, 180);
        Geo g;
        float gone = 1.0f;
        for (size_t i = 0; i < line.size(); ++i) {
            gone += i ? glm::distance(line[i], line[i - 1]) : 0.0f;
            const float size = who == Who::Star ? 0.0044f : 0.0036f;
            if (gone < size * 2.02f)
                continue;
            gone = 0.0f;
            g.ellipsoid(line[i], glm::vec3(size), who == Who::Star ? glm::vec3(0.88f, 0.84f, 0.76f) : glm::vec3(0.70f, 0.68f, 0.64f), Material::Plain, 10, 7);
        }
        wear(Chest, g);
        Geo ears; // and at the ears
        for (float s : {-1.0f, 1.0f}) {
            glm::vec3 lobe{s * wide, eye[0].y - 0.03f, skull.z};
            float most = 0.0f;
            for (size_t i = 0; i < v.size(); ++i)
                if (main[i] == Head && is(i, Material::Skin) && v[i].x * s > most && std::abs(v[i].y - (eye[0].y - 0.035f)) < 0.010f) {
                    most = v[i].x * s;
                    lobe = v[i];
                }
            ears.ellipsoid(lobe + glm::vec3(s * 0.003f, -0.004f, 0.002f), glm::vec3(0.0056f), {0.88f, 0.84f, 0.76f}, Material::Plain, 12, 8);
        }
        wear(Head, ears);
    }
    if (who == Who::Widow) { // a pillbox, and a net to the cheekbones
        const float r = wide * 1.02f;
        const glm::vec3 at{0.0f, crown - 0.012f, skull.z - 0.018f};
        const Skin felt = cloth(look().wool, {0.035f, 0.035f, 0.040f});
        hat({{0.0f, 0.0f}, {r, 0.0f}, {r * 1.02f, 0.020f}, {r, 0.043f}, {r * 0.93f, 0.049f}, {0.0f, 0.051f}}, felt, at, -0.14f);
        Geo net;
        const Skin thread{{0.02f, 0.02f, 0.02f}, Material::Plain, -1};
        auto P = [&](float a, float t) { // from the hat's edge out over the brow and down
            const float swell = std::sin(t * kPi * 0.62f), rx = glm::mix(r, wide + 0.026f, swell), rz = glm::mix(r * deep / wide, deep + 0.040f, swell);
            return glm::vec3(std::sin(a) * rx, glm::mix(at.y + 0.016f, eye[0].y - 0.024f, t), glm::mix(at.z, skull.z, t) + std::cos(a) * rz);
        };
        constexpr int kLines = 46, kSteps = 12;
        for (int k = 0; k < kLines; ++k)
            for (float slant : {-1.0f, 1.0f}) {
                std::vector<glm::vec3> line;
                for (int i = 0; i <= kSteps; ++i) {
                    const float t = float(i) / kSteps, a = -1.75f + 3.5f * float(k) / float(kLines - 1) + slant * 0.42f * t;
                    if (std::abs(a) < 1.78f)
                        line.push_back(P(a, t));
                }
                if (line.size() > 1)
                    net.bar(line, 0.00036f, thread, 3);
            }
        std::vector<glm::vec3> hem;
        for (int i = 0; i <= 40; ++i)
            hem.push_back(P(-1.76f + 3.52f * float(i) / 40.0f, 1.0f));
        net.bar(hem, 0.0009f, thread, 5);
        wear(Head, net);
    }
    if (who == Who::Cook) { // the white hat, squared, and a black neckerchief
        const float r = std::min(hair, wide * 1.35f) * 1.02f;
        const Skin duck = cloth(look().wool, {0.93f, 0.93f, 0.90f});
        hat({{r * 0.99f, 0.0f}, {r * 1.10f, 0.004f}, {r * 1.16f, 0.052f}, {r * 1.13f, 0.055f}, {r * 1.04f, 0.030f}, {r * 1.00f, 0.030f}, {r * 0.94f, 0.062f}, {r * 0.70f, 0.082f}, {0.0f, 0.090f}}, duck,
            {0.0f, skull.y + 0.004f, skull.z - 0.004f}, 0.06f);
        auto low = [&](float a) { return neck.y + 0.004f - 0.060f * std::pow(0.5f + 0.5f * std::cos(a), 1.4f); };
        const auto line = loop(low, throat, {0.0f, neck.z}, 0.007f, 90);
        const Skin silk = cloth(look().wool, {0.025f, 0.025f, 0.030f});
        Geo g;
        g.bar(line, 0.0085f, silk, 10, true);
        const glm::vec3 knot = line[0] + glm::vec3(0, -0.006f, 0.008f);
        g.ellipsoid(knot, {0.015f, 0.018f, 0.012f}, {0.025f, 0.025f, 0.030f}, Material::Plain, 16, 10);
        for (float s : {-1.0f, 1.0f})
            g.bar({knot, knot + glm::vec3(s * 0.012f, -0.035f, 0.010f), knot + glm::vec3(s * 0.020f, -0.080f, 0.016f), knot + glm::vec3(s * 0.022f, -0.115f, 0.018f)}, 0.0085f, silk, 8);
        wear(Chest, g);
    }
    if (who == Who::Captain) // four gold rings on each cuff
        for (int bone : {int(ForeArmL), int(ForeArmR)}) {
            const glm::vec3 j = b.rig->restJoint(bone);
            auto sleeve = [&](size_t i) { return main[i] == bone && !is(i, Material::Skin); };
            float low = j.y;
            glm::vec2 mid(0.0f);
            int n = 0;
            for (size_t i = 0; i < v.size(); ++i)
                if (sleeve(i))
                    low = std::min(low, v[i].y);
            for (size_t i = 0; i < v.size(); ++i)
                if (sleeve(i) && v[i].y < low + 0.09f) {
                    mid += glm::vec2(v[i].x, v[i].z);
                    ++n;
                }
            mid = n ? mid / float(n) : glm::vec2(j.x, j.z);
            Geo g;
            for (int k = 0; k < 4; ++k) {
                const float y = low + 0.034f + 0.0145f * float(k);
                g.bar(loop([y](float) { return y; }, sleeve, mid, 0.0012f, 48), 0.0032f, metal({0.92f, 0.70f, 0.30f}, 0.35f), 6, true);
            }
            wear(bone, g);
        }
}

void Figures::upload()
{
    size_t face = 0;
    for (Body& b : m_bodies) {
        b.restMesh = std::make_unique<redline::Mesh>(redline::skinnedMeshData(b.rest));
        b.faceMesh = std::make_unique<redline::Mesh>(redline::skinnedMeshData(b.face), redline::MeshUsage::Dynamic);
        b.lightMesh = std::make_unique<redline::Mesh>(redline::skinnedMeshData(b.light));
        face += b.face.bindPose.vertices.size();
        for (Worn& w : b.worn) {
            w.mesh = std::make_unique<redline::Mesh>(w.data);
            w.data = {};
        }
    }
    redline::log::info("Rivals: " + std::to_string(m_bodies.size()) + " people with " + std::to_string(m_bodies[0].moves.units.size()) + " face movements each, " + std::to_string(face / m_bodies.size()) +
                       " vertices to a face");
}

void Figures::draw(const Stage& s, const Figure& f, const glm::vec3& eye, float seconds, const glm::vec3& down) const
{
    const Body& b = m_bodies[size_t(f.who)];
    const HumanoidRig& rig = *b.rig;
    const float t = seconds + float(f.seed % 97) * 1.37f, k = rig.scale();
    const glm::quat facing = about(f.yaw, Y);
    const DetailRig& hands = b.rest.detailRig ? *b.rest.detailRig : defaultDetailRig();
    DetailPose detail;
    detail.left = gripPose(Grip::Relaxed, Side::Left, hands);
    detail.right = gripPose(Grip::Relaxed, Side::Right, hands);
    World w;
    HumanoidPose pose;
    if (f.sitting) {
        const float breath = 0.010f * std::sin(t * 1.4f), sway = 0.012f * std::sin(t * 0.37f);
        pose.pelvisOffset.y = f.seat + 0.095f * k - rig.restJoint(Pelvis).y;
        pose.local[Pelvis] = about(-0.06f + f.lean * 0.45f, X);
        pose.local[Spine] = about(0.09f + f.lean * 0.33f, X) * about(sway, Z);
        pose.local[Chest] = about(0.05f + f.lean * 0.22f + breath, X);
        pose.local[Head] = about(f.turn, Y) * about(f.nod - f.lean * 0.55f, X);
        rig.poseToWorld(pose, f.at, facing, w);
        for (bool left : {true, false}) {
            const float side = left ? 1.0f : -1.0f;
            const glm::vec3 ankle = f.at + facing * glm::vec3(side * (left ? 0.12f : 0.15f), 0.078f * k, left ? 0.34f : 0.42f);
            plant(w, rig, left, ankle, facing * about(side * 0.10f, Y), facing * glm::vec3(side * 0.12f, 0.9f, 0.5f));
        }
    } else {
        sandbox::LocomotionState l;
        l.speed = f.speed;
        l.phase = f.phase;
        l.time = t;
        l.seed = f.seed;
        if (f.who == Who::Star || f.who == Who::Widow)
            l.gait = sandbox::motion::Gait::Lady;
        pose = sandbox::locomotionPose(l);
        if (f.act)
            f.act(pose, t, f.how);
        pose.local[Head] = about(f.turn, Y) * about(f.nod, X) * pose.local[Head];
        const glm::vec3 up = -glm::normalize(down);
        rig.poseToWorld(pose, f.at, glm::normalize(glm::quat(1.0f + up.y, glm::cross(Y, up))) * facing, w);
    }
    for (int i = 0; i < 2; ++i)
        if (const Figure::Hand& h = f.hand[i]; h.how > 0.001f) {
            const float side = i ? -1.0f : 1.0f;
            reach(w, detail, hands, i ? Side::Right : Side::Left, h.at, facing * h.palm, facing * h.fingers, facing * glm::vec3(side * 0.75f, -0.75f, -0.35f), h.grip, h.how);
        }
    std::array<BoneTransform, DetailCount> all;
    detailTransforms(w, detail, hands, all);
    f.holds[0] = gripSocket(all, Side::Left, hands).position;
    f.holds[1] = gripSocket(all, Side::Right, hands).position;
    f.head = w[Head].position + w[Head].rotation * glm::vec3(0, 0.10f, 0.03f);

    const glm::vec3 anchor = w[Pelvis].position;
    const glm::mat4 turn(s.turn);
    m_bones.assign(BoneCount, glm::mat4(1.0f));
    for (size_t i = 0; i < size_t(BoneCount); ++i)
        m_bones[i] = turn * glm::translate(glm::mat4(1.0f), w[i].position - anchor) * glm::mat4_cast(w[i].rotation);
    const float far = glm::distance(s.world(anchor), eye);
    const bool near = far < 12.0f;
    const redline::SkinnedMeshData& skin = near ? b.rest : b.light;
    sandbox::restHair(skin, m_bones, &detail);
    redline::MeshInstance i;
    i.mesh = near ? b.restMesh.get() : b.lightMesh.get();
    i.position = s.world(anchor);
    i.bones = redline::appendBonePalette(skin, m_bones, *s.bones);
    i.bounds = redline::poseBounds(m_bones, i.position, 0.45f);
    if (near && b.light.inverseBind.size() == skin.inverseBind.size())
        i.shadowMesh = b.lightMesh.get();
    s.out->push_back(i);
    if (near) {
        const float dt = b.drawn < 0.0f ? 0.0f : seconds - b.drawn;
        if (far < 7.0f && dt != 0.0f) { // beyond that nobody can see a brow lift
            sandbox::FaceInputs in;
            in.fear = f.mood.strain * 0.95f;
            in.effort = std::max(0.0f, f.mood.strain - 0.55f) * 0.5f;
            in.smile = f.mood.smile;
            in.talk = f.mood.talk;
            in.anger = f.mood.anger;
            sandbox::updateFace(b.state, b.moves, in, std::clamp(dt, 0.0f, 0.1f));
            b.shown = b.face.bindPose.vertices;
            for (size_t u = 0; u < b.moves.units.size(); ++u)
                if (const float how = b.state.weight[u]; how > 0.002f)
                    for (const auto& [v, d] : b.moves.units[u].offsets)
                        b.shown[v].position += d * how;
            b.faceMesh->updateVertices(b.shown, b.face.bindPose.bounds);
        }
        b.drawn = seconds;
        i.mesh = b.faceMesh.get();
        i.shadowMesh = nullptr;
        s.out->push_back(i);
        for (const Worn& x : b.worn)
            s.put(x.mesh.get(), w[size_t(x.bone)].position, glm::mat3_cast(w[size_t(x.bone)].rotation), {0, 0, 0, x.glass ? 32.0f : 0.0f});
    }
}

} // namespace deck
