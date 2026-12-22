#include "Kneel.h"

#include <redline/physics/Humanoid.h>

#include <algorithm>

namespace deck::rooms {
using namespace redline::physics;

namespace {
// Person::act is a plain function, so whoever is being drawn waits here. Drawing is on one thread.
const Kneeler* g_now = nullptr;
float g_scale = 1.0f;

constexpr float kHand = 0.33f; // from the elbow to what the hand holds

glm::quat about(float a, const glm::vec3& axis) { return glm::angleAxis(a, axis); }

// Turns a bone that hangs down (-y) along `dir`, its hinge (x) along `hinge`.
glm::quat along(const glm::vec3& dir, const glm::vec3& hinge)
{
    const glm::vec3 y = -dir, x = glm::normalize(hinge - y * glm::dot(hinge, y));
    return glm::normalize(glm::quat_cast(glm::mat3(x, y, glm::cross(x, y))));
}

void kneelAct(HumanoidPose& p, float t, float)
{
    const Kneeler& k = *g_now;
    const float s = g_scale, breath = 0.012f * std::sin(t * 1.5f);
    auto joint = [&](int b) { return humanoidBone(b).offset * s; };
    const float hip = k.cross ? 0.125f * s : 0.235f * s; // above the cushion
    p = HumanoidPose{};
    p.pelvisOffset = {0.0f, hip - joint(Pelvis).y, k.cross ? -0.10f : -0.06f};
    const glm::quat face = glm::inverse(about(k.person.yaw, {0, 1, 0}));
    const glm::vec3 X{1, 0, 0};

    // The rest is worked out in the body's own frame: feet at the origin, facing +z.
    std::array<BoneTransform, BoneCount> w;
    auto place = [&](int b) {
        const int up = humanoidBone(b).parent;
        if (up < 0)
            w[size_t(b)] = {joint(b) + p.pelvisOffset, p.local[size_t(b)]};
        else
            w[size_t(b)] = {w[size_t(up)].position + w[size_t(up)].rotation * joint(b), w[size_t(up)].rotation * p.local[size_t(b)]};
    };
    auto set = [&](int b, const glm::quat& world) {
        p.local[size_t(b)] = glm::normalize(glm::inverse(w[size_t(humanoidBone(b).parent)].rotation) * world);
        place(b);
    };
    // Bowed from the hips as well as the back, and further when a hand has to get somewhere.
    auto bow = [&](float lean) {
        p.local[Pelvis] = about((k.cross ? -0.14f : 0.0f) + lean * 0.45f, X);
        p.local[Spine] = about((k.cross ? 0.22f : 0.05f) + lean * 0.33f, X);
        p.local[Chest] = about((k.cross ? 0.10f : 0.02f) + lean * 0.22f + breath, X);
        p.local[Head] = about(k.turn, {0, 1, 0}) * about(k.nod - lean * 0.45f, X);
        for (int b : {int(Pelvis), int(Spine), int(Chest), int(Head)})
            place(b);
    };
    float lean = k.lean;
    for (int side = 0; side < 2; ++side) {
        if (k.reach[side] <= 0.0f)
            continue;
        const glm::vec3 to = face * (k.hand[side] - k.person.at);
        float need = k.lean;
        for (; need < 1.15f; need += 0.05f) {
            bow(need);
            if (glm::distance(w[Chest].position + w[Chest].rotation * joint(side ? UpperArmR : UpperArmL), to) < (0.259f + kHand) * 0.96f * s)
                break;
        }
        lean = std::max(lean, glm::mix(k.lean, need, glm::smoothstep(0.0f, 1.0f, k.reach[side])));
    }
    bow(lean);
    for (int side = 0; side < 2; ++side) { // 0 left (+x), 1 right
        const float out = side ? -1.0f : 1.0f;
        const int thigh = side ? ThighR : ThighL, shin = side ? ShinR : ShinL, foot = side ? FootR : FootL;
        if (k.cross) {
            // Knees wide, the shins folded across in front, one before the other.
            const glm::vec3 a = glm::normalize(glm::vec3(out * 0.80f, -0.10f, 0.66f)), b = glm::normalize(glm::vec3(-out * 0.96f, -0.04f, side ? 0.10f : -0.16f));
            const glm::vec3 hinge = glm::cross(a, b);
            set(thigh, along(a, hinge));
            set(shin, along(b, hinge));
            set(foot, w[size_t(shin)].rotation * about(0.7f, X));
        } else {
            const float drop = (hip - 0.052f * s) / (0.438f * s);
            const glm::vec3 a = glm::normalize(glm::vec3(out * 0.16f, -drop, std::sqrt(std::max(0.0f, 1.0f - drop * drop)))), b = glm::normalize(glm::vec3(-out * 0.10f, -0.02f, -1.0f));
            set(thigh, along(a, X));
            set(shin, along(b, X));
            set(foot, w[size_t(shin)].rotation * about(1.35f, X));
        }
        // The arm: shoulder and elbow bent so the hand lands where it's wanted.
        const int upper = side ? UpperArmR : UpperArmL, fore = side ? ForeArmR : ForeArmL;
        const glm::vec3 shoulder = w[Chest].position + w[Chest].rotation * joint(upper);
        const glm::vec3 knee = w[size_t(thigh)].position + w[size_t(thigh)].rotation * glm::vec3(0, -0.29f * s, 0);
        const glm::vec3 rest = knee + glm::vec3(-out * 0.01f, 0.095f * s, 0.0f);
        const glm::vec3 local = face * (k.hand[side] - k.person.at);
        const float r = glm::smoothstep(0.0f, 1.0f, k.reach[side]);
        const glm::vec3 to = glm::mix(rest, local, r) + glm::vec3(0, 0.10f * std::sin(r * kPi), 0) - shoulder;
        const float l1 = 0.259f * s, l2 = kHand * s, d = std::clamp(glm::length(to), 0.12f, (l1 + l2) * 0.995f);
        const glm::vec3 dir = glm::normalize(to);
        const float c = std::clamp((l1 * l1 + d * d - l2 * l2) / (2.0f * l1 * d), -1.0f, 1.0f);
        glm::vec3 pole = glm::vec3(out * 0.60f, -0.35f, -0.75f); // elbows back and a little out
        pole = glm::normalize(pole - dir * glm::dot(pole, dir));
        const glm::vec3 a = dir * c + pole * std::sqrt(1.0f - c * c);
        const glm::vec3 b = glm::normalize(dir * d - a * l1);
        glm::vec3 hinge = -glm::cross(a, b);
        if (glm::length(hinge) < 0.02f)
            hinge = X;
        hinge = glm::normalize(hinge);
        set(upper, along(a, hinge));
        set(fore, along(b, hinge) * about(-out * 1.15f, {0, 1, 0})); // palm down
    }
}

template <class P>
bool act(P& p)
{
    if constexpr (requires { p.act; }) {
        p.act = &kneelAct;
        p.how = 1.0f;
        return true;
    } else
        return false;
}
} // namespace

void drawKneeling(const People& people, const Stage& s, const Kneeler& k, const glm::vec3& eye, float seconds)
{
    Person p = k.person;
    p.stance = Stance::Sit;
    p.seat = 0.15f;
    if (act(p))
        p.stance = Stance::Move;
    g_now = &k;
    g_scale = people.height(p.dress) / 1.78f;
    people.draw(s, p, eye, seconds);
    g_now = nullptr;
}

} // namespace deck::rooms
