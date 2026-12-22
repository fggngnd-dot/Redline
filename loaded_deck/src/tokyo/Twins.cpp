#include "Twins.h"

#include "../Geo.h"
#include "../Look.h"

#include <redline/Log.h>
#include <redline/Model.h>
#include <redline/physics/Humanoid.h>

#include <algorithm>
#include <map>
#include <tuple>

namespace deck::tokyo {
using redline::Material;
using namespace redline::physics;

namespace {
// From assets/models/tokyo_twin.json.
constexpr glm::vec3 kHead{0.0f, 0.7846f, 0.366f}, kAxis{0.0f, 0.89879f, -0.43837f};
constexpr glm::vec3 kFrontAxle{0.0f, 0.31f, 0.6475f}, kRearAxle{0.0f, 0.315f, -0.6475f};
constexpr glm::vec3 kHeadlamp{0.0f, 0.80f, 0.545f}, kGrip{0.262f, 0.787f, 0.295f}, kPeg{0.185f, 0.366f, -0.303f}, kSeat{0.0f, 0.835f, -0.315f};

const glm::vec3 X{1, 0, 0}, Y{0, 1, 0}, Z{0, 0, 1};
glm::quat about(float a, const glm::vec3& axis) { return glm::angleAxis(a, axis); }

// The same shape from a distance: corners within `cell` pulled together.
redline::MeshData fromAfar(const redline::MeshData& in, float cell)
{
    using Box = std::tuple<int, int, int>;
    auto box = [&](const glm::vec3& p) { return Box{int(std::floor(p.x / cell)), int(std::floor(p.y / cell)), int(std::floor(p.z / cell))}; };
    std::map<Box, std::pair<glm::vec3, int>> boxes;
    for (const redline::Vertex& v : in.vertices) {
        auto& b = boxes[box(v.position)];
        b.first += v.position;
        ++b.second;
    }
    redline::MeshData out;
    std::vector<int> moved(in.vertices.size(), -1);
    for (size_t i = 0; i + 2 < in.indices.size(); i += 3) {
        const uint32_t* t = &in.indices[i];
        const Box a = box(in.vertices[t[0]].position), b = box(in.vertices[t[1]].position), c = box(in.vertices[t[2]].position);
        if (a == b || b == c || a == c)
            continue;
        for (int k = 0; k < 3; ++k) {
            int& m = moved[t[k]];
            if (m < 0) {
                m = int(out.vertices.size());
                redline::Vertex v = in.vertices[t[k]];
                const auto& mean = boxes[box(v.position)];
                v.position = mean.first / float(mean.second);
                out.vertices.push_back(v);
            }
            out.indices.push_back(uint32_t(m));
        }
    }
    return out;
}

glm::quat between(const glm::vec3& a, const glm::vec3& b)
{
    const glm::vec3 u = glm::normalize(a), v = glm::normalize(b);
    const float d = glm::dot(u, v);
    if (d < -0.9999f)
        return about(kPi, std::abs(u.x) < 0.9f ? X : Y);
    return glm::normalize(glm::quat(1.0f + d, glm::cross(u, v)));
}
// Elbow or knee of a limb from a to b, bent toward pole. b comes nearer if it is out of reach.
glm::vec3 joint(const glm::vec3& a, glm::vec3& b, float l1, float l2, const glm::vec3& pole)
{
    const glm::vec3 to = b - a, n = glm::normalize(to);
    const float d = std::clamp(glm::length(to), std::abs(l1 - l2) + 0.01f, (l1 + l2) * 0.998f), x = (l1 * l1 - l2 * l2 + d * d) / (2.0f * d);
    b = a + n * d;
    glm::vec3 side = pole - n * glm::dot(pole, n);
    side = glm::length(side) > 1e-4f ? glm::normalize(side) : Y;
    return a + n * x + side * std::sqrt(std::max(l1 * l1 - x * x, 0.0f));
}

// People poses with a plain function, so what it needs to know is left here just before the draw.
struct Doing {
    float scale = 1.0f, tuck = 0.0f, look = 0.0f, still = 0.0f, steer = 0.0f, time = 0.0f;
    glm::vec3 head{0.0f}; // out: the head's joint, and which way it is turned, in the stage's frame
    glm::quat headTurn{1, 0, 0, 0};
};
thread_local Doing doing;

using World = std::array<BoneTransform, BoneCount>;
void chain(World& w, int bone, const glm::quat& turn)
{
    const auto& i = humanoidBone(bone);
    const BoneTransform& p = w[size_t(i.parent)];
    w[size_t(bone)] = {p.position + p.rotation * (i.offset * doing.scale), glm::normalize(turn)};
}
void finish(const World& w, HumanoidPose& pose)
{
    for (int b = 0; b < BoneCount; ++b) {
        const int parent = humanoidBone(b).parent;
        pose.local[size_t(b)] = parent < 0 ? w[size_t(b)].rotation : glm::normalize(glm::conjugate(w[size_t(parent)].rotation) * w[size_t(b)].rotation);
    }
    pose.pelvisOffset = w[Pelvis].position - humanoidBone(Pelvis).offset * doing.scale;
    doing.head = w[Head].position;
    doing.headTurn = w[Head].rotation;
}
void arm(World& w, bool left, glm::vec3 palm, const glm::vec3& pole)
{
    const int up = left ? UpperArmL : UpperArmR, fore = up + 1;
    chain(w, up, w[Chest].rotation);
    const float l1 = 0.259f * doing.scale, l2 = 0.325f * doing.scale; // to the elbow; and on to the middle of the palm
    const glm::vec3 a = w[size_t(up)].position, e = joint(a, palm, l1, l2, pole);
    w[size_t(up)].rotation = between(-Y, e - a);
    w[size_t(fore)] = {e, glm::normalize(between(w[size_t(up)].rotation * -Y, palm - e) * w[size_t(up)].rotation)};
}
void leg(World& w, bool left, glm::vec3 ankle, const glm::quat& foot, const glm::vec3& pole)
{
    const int thigh = left ? ThighL : ThighR;
    chain(w, thigh, w[Pelvis].rotation);
    const float l1 = 0.438f * doing.scale, l2 = 0.443f * doing.scale;
    const glm::vec3 a = w[size_t(thigh)].position, k = joint(a, ankle, l1, l2, pole);
    w[size_t(thigh)].rotation = glm::normalize(between(w[Pelvis].rotation * -Y, k - a) * w[Pelvis].rotation);
    w[size_t(thigh + 1)] = {k, glm::normalize(between(w[size_t(thigh)].rotation * -Y, ankle - k) * w[size_t(thigh)].rotation)};
    w[size_t(thigh + 2)] = {ankle, foot};
}

void astride(HumanoidPose& pose, float t, float)
{
    const float k = doing.tuck, s = doing.scale, shake = 0.006f * std::sin(t * 31.0f);
    World w;
    const float hips = glm::mix(0.16f, 0.62f, k), back = glm::mix(0.30f, 0.98f, k), chest = glm::mix(0.42f, 1.12f, k);
    w[Pelvis] = {kSeat + glm::vec3(0, 0.095f * s, glm::mix(0.02f, -0.06f, k)), about(hips, X)};
    chain(w, Spine, about(back + shake, X));
    chain(w, Chest, about(chest, X));
    chain(w, Head, about(doing.look, Y) * about(glm::mix(0.08f, 0.30f, k) + shake, X)); // eyes on the road, whatever the back does
    for (bool left : {true, false}) {
        const float m = left ? 1.0f : -1.0f;
        const glm::vec3 grip = kHead + about(doing.steer, kAxis) * (kGrip * glm::vec3(m, 1, 1) - kHead);
        arm(w, left, grip + glm::vec3(0, 0.012f, -0.008f), {m * 0.9f, -0.35f, -0.35f});
        // The ball of the foot on the peg, the heel in.
        const glm::quat foot = about(m * 0.12f, Y) * about(0.30f, X);
        const glm::vec3 ankle = kPeg * glm::vec3(m, 1, 1) + glm::vec3(0, 0.018f, 0) + foot * glm::vec3(0, 0.082f * s, -0.105f * s);
        leg(w, left, ankle, foot, {m * 0.30f, 0.35f, 1.0f});
    }
    finish(w, pose);
}

// On the road: x-z the ground, going feet first toward +z; then sitting up.
void sprawled(HumanoidPose& pose, float t, float)
{
    const float up = glm::smoothstep(0.0f, 1.0f, doing.still), s = doing.scale, flail = (1.0f - up) * std::sin(t * 9.0f) * 0.12f;
    World w;
    const float lie = glm::mix(-1.45f, -0.35f, up);
    w[Pelvis] = {{0, 0.125f * s, 0}, about(lie, X)};
    chain(w, Spine, about(glm::mix(-1.42f, 0.10f, up), X));
    chain(w, Chest, about(glm::mix(-1.36f, 0.32f, up), X));
    chain(w, Head, about(glm::mix(-1.05f, 0.55f, up) + 0.1f * flail, X));
    for (bool left : {true, false}) {
        const float m = left ? 1.0f : -1.0f;
        const glm::vec3 out(m * 0.62f, 0.10f + 0.15f * std::max(0.0f, m * flail), -0.42f + flail), rest(m * 0.24f, 0.46f, 0.36f);
        arm(w, left, glm::mix(out, rest, up) * s, {m, -0.2f, -0.6f});
        const glm::vec3 ankle = glm::mix(glm::vec3(m * 0.22f + flail * 0.4f, 0.10f, 0.74f), glm::vec3(m * 0.17f, 0.085f, 0.60f), up) * s;
        leg(w, left, ankle, about(glm::mix(-0.7f, 0.0f, up), X), {m * 0.3f, 1.0f, 0.2f});
    }
    finish(w, pose);
}

// A pudding-bowl helmet with a leather skirt, a chin strap and goggles pushed down. Origin: the head's joint.
redline::MeshData puddingBowl()
{
    Geo g;
    const Skin shell = cloth(look().lacquer, {0.86f, 0.84f, 0.78f}), band = cloth(look().lacquer, {0.62f, 0.07f, 0.05f}), hide = cloth(look().leather, {0.16f, 0.10f, 0.06f});
    const glm::vec3 at{0.0f, 0.150f, 0.018f};
    std::vector<glm::vec2> dome{{0.126f, 0.0f}, {0.131f, 0.004f}, {0.130f, 0.028f}};
    for (int k = 1; k <= 9; ++k) {
        const float a = float(k) / 9.0f * kPi * 0.5f;
        dome.push_back({0.130f * std::cos(a), 0.028f + 0.104f * std::sin(a)});
    }
    const size_t from = g.data().vertices.size();
    g.turned(at, dome, shell, 36);
    g.turned(at + glm::vec3(0, 0.012f, 0), {{0.1305f, 0}, {0.1335f, 0.001f}, {0.1335f, 0.011f}, {0.1305f, 0.012f}}, band, 36);
    for (size_t i = from; i < g.data().vertices.size(); ++i) // a head is longer than it is wide
        g.data().vertices[i].position.z = at.z + (g.data().vertices[i].position.z - at.z) * 1.10f, g.data().vertices[i].position.x *= 0.95f;
    // The skirt: over the ears and the neck, open at the face.
    std::vector<glm::vec3> rim, hem;
    for (int k = 0; k <= 24; ++k) {
        const float a = glm::mix(0.42f, kTau - 0.42f, float(k) / 24.0f) , c = std::cos(a), n = std::sin(a); // 0 = ahead
        rim.push_back(at + glm::vec3(n * 0.119f, 0.006f, c * 0.136f));
        hem.push_back(at + glm::vec3(n * 0.103f, -0.098f + 0.018f * std::max(0.0f, -c), c * 0.118f));
    }
    for (size_t k = 0; k + 1 < rim.size(); ++k) {
        g.face(hem[k], hem[k + 1], rim[k + 1], rim[k], hide);
        g.face(hem[k + 1], hem[k], rim[k], rim[k + 1], hide);
    }
    g.bar({hem.front(), at + glm::vec3(0.052f, -0.150f, 0.072f), at + glm::vec3(0, -0.166f, 0.070f), at + glm::vec3(-0.052f, -0.150f, 0.072f), hem.back()}, 0.006f, hide, 6);
    // Goggles up on the shell, on their elastic.
    for (float m : {-1.0f, 1.0f}) {
        std::vector<glm::vec3> ring;
        for (int k = 0; k < 14; ++k) {
            const float a = float(k) / 14.0f * kTau;
            ring.push_back(at + glm::vec3(m * 0.036f + 0.030f * std::cos(a), 0.052f + 0.022f * std::sin(a), 0.146f - 0.010f * std::sin(a) - 0.35f * std::abs(m * 0.036f + 0.030f * std::cos(a)) * 0.5f));
        }
        g.bar(ring, 0.0055f, finish::chrome(), 6, true);
        const glm::vec3 mid = at + glm::vec3(m * 0.036f, 0.052f, 0.1365f);
        g.block(mid - glm::vec3(0.024f, 0.017f, 0.004f), mid + glm::vec3(0.024f, 0.017f, 0.003f), 0.003f, metal({0.10f, 0.11f, 0.12f}, 0.08f));
    }
    return std::move(g.data());
}
} // namespace

bool Twins::load(redline::TextureLibrary& lib)
{
    std::vector<std::string> names;
    std::vector<redline::MeshData> parts;
    std::string error;
    if (!redline::loadGltfParts(redline::assetPath("deck/models/tokyo_twin.gltf"), lib, names, parts, {}, &error)) {
        redline::log::error("Twins: " + error);
        return false;
    }
    int found = 0;
    for (size_t i = 0; i < names.size(); ++i) {
        const std::string& n = names[i];
        Part* to = nullptr;
        glm::vec3 pivot(0.0f);
        auto scheme = [&](const std::string& head) { return n == head ? 0 : n == head + "_b" ? 1 : n == head + "_c" ? 2 : -1; };
        if (const int k = scheme("twin_body"); k >= 0)
            to = &m_body[k];
        else if (const int f = scheme("twin_steering"); f >= 0)
            to = &m_fork[f], pivot = kHead;
        else if (n == "twin_wheel_f")
            to = &m_front, pivot = kFrontAxle;
        else if (n == "twin_wheel_r")
            to = &m_rear, pivot = kRearAxle;
        else if (n == "twin_lamps")
            to = &m_tail;
        else if (n == "twin_fork_lamps")
            to = &m_lamp, pivot = kHead;
        if (!to)
            continue;
        ++found;
        to->data = std::move(parts[i]);
        for (redline::Vertex& v : to->data.vertices) {
            v.position += to->data.origin - pivot;
            if (to == &m_tail || to == &m_lamp)
                v.material = float(Material::Lamp);
        }
        to->data.origin = glm::vec3(0.0f);
    }
    if (found != 10)
        redline::log::error("Twins: " + std::to_string(found) + " of 10 parts in tokyo_twin.gltf");
    return found == 10;
}

void Twins::upload()
{
    auto up = [](Part& p, float cell) {
        p.near = std::make_unique<redline::Mesh>(p.data);
        if (cell > 0.0f)
            p.far = std::make_unique<redline::Mesh>(fromAfar(p.data, cell));
        p.data = {};
    };
    for (int k = 0; k < 3; ++k) {
        up(m_body[k], 0.05f);
        up(m_fork[k], 0.05f);
    }
    up(m_front, 0.055f);
    up(m_rear, 0.055f);
    up(m_tail, 0.0f);
    up(m_lamp, 0.0f);
    m_helmet = std::make_unique<redline::Mesh>(puddingBowl());
}

Twins::Pose Twins::parked(const glm::vec3& at, float yaw, int scheme)
{
    Pose p;
    p.at = at;
    p.turn = glm::mat3_cast(about(yaw, Y) * about(-0.17f, Z)); // over to its left, onto the stand
    p.steer = 0.30f;
    p.scheme = scheme;
    p.lamps = false;
    return p;
}

void Twins::draw(const Pose& p, const glm::vec3& eye, float nightLights, std::vector<redline::MeshInstance>& out, std::vector<redline::LocalLight>& lights) const
{
    const float d = glm::distance(eye, p.at);
    if (d > 420.0f)
        return;
    const bool near = d < 14.0f;
    auto put = [&](const Part& part, const glm::vec3& at, const glm::mat3& r, float flags) {
        redline::MeshInstance i;
        i.mesh = near || !part.far ? part.near.get() : part.far.get();
        i.rotation = p.turn * r;
        i.position = p.at + p.turn * at;
        i.params = {1.0f, 0, 0, flags};
        if (part.far) {
            i.shadowMesh = part.far.get();
            i.shadowMeshEverywhere = true;
        }
        out.push_back(i);
    };
    const glm::quat fork = about(p.steer, kAxis);
    const glm::mat3 bars = glm::mat3_cast(fork), one(1.0f);
    const float bits = (p.lamps ? 1.0f : 0.0f) + (p.braking ? 2.0f : 0.0f);
    put(m_body[p.scheme], {}, one, 0);
    put(m_fork[p.scheme], kHead, bars, 0);
    put(m_tail, {}, one, bits);
    put(m_lamp, kHead, bars, bits);
    if (d < 160.0f) {
        put(m_front, kHead + fork * (kFrontAxle - kHead), glm::mat3_cast(fork * about(p.spin, X)), 0);
        put(m_rear, kRearAxle, glm::mat3_cast(about(p.spin, X)), 0);
    }
    if (p.lamps && nightLights > 0.02f && d < 170.0f) {
        redline::LocalLight l;
        l.position = p.at + p.turn * (kHead + fork * (kHeadlamp + glm::vec3(0, 0, 0.12f) - kHead));
        l.direction = p.turn * (fork * glm::normalize(glm::vec3(0.02f, -0.11f, 1.0f)));
        l.color = glm::vec3(1.0f, 0.86f, 0.62f) * 13.0f;
        l.radius = 34.0f;
        l.cosOuter = std::cos(radians(27.0f));
        l.cosInner = std::cos(radians(7.0f));
        lights.push_back(l);
        if (d < 60.0f) {
            redline::LocalLight t;
            t.position = p.at + p.turn * glm::vec3(0, 0.545f, -1.12f);
            t.color = glm::vec3(1.0f, 0.06f, 0.03f) * (p.braking ? 1.6f : 0.4f);
            t.radius = 3.0f;
            lights.push_back(t);
        }
    }
}

void Twins::hat(const Stage& s) const { s.put(m_helmet.get(), doing.head, glm::mat3_cast(doing.headTurn) * doing.scale); }

void Twins::rider(const People& people, const Pose& p, Dress dress, bool helmet, float tuck, float look, uint32_t seed, const glm::vec3& eye, float seconds,
                  std::vector<redline::MeshInstance>& out, std::vector<redline::LocalLight>& lights, std::vector<glm::vec4>& bones) const
{
    if (glm::distance(eye, p.at) > 260.0f)
        return;
    doing = {};
    doing.scale = people.height(dress) / 1.78f;
    doing.tuck = tuck;
    doing.look = std::clamp(look, -0.9f, 0.9f);
    doing.steer = p.steer;
    Person who;
    who.dress = dress;
    who.seed = seed;
    who.act = astride;
    const Stage s{p.turn, p.at, &out, &lights, &bones};
    people.draw(s, who, eye, seconds);
    if (helmet)
        hat(s);
}

void Twins::thrown(const People& people, const glm::vec3& hips, const glm::vec3& going, float still, Dress dress, bool helmet, uint32_t seed, const glm::vec3& eye,
                   float seconds, std::vector<redline::MeshInstance>& out, std::vector<redline::LocalLight>& lights, std::vector<glm::vec4>& bones) const
{
    if (glm::distance(eye, hips) > 200.0f)
        return;
    doing = {};
    doing.scale = people.height(dress) / 1.78f;
    doing.still = still;
    Person who;
    who.dress = dress;
    who.seed = seed;
    who.act = sprawled;
    const Stage s{yawed(std::atan2(going.x, going.z)), hips, &out, &lights, &bones};
    people.draw(s, who, eye, seconds);
    if (helmet)
        hat(s);
}

} // namespace deck::tokyo
