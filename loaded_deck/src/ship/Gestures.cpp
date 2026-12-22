#include "Gestures.h"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <array>
#include <cmath>

namespace deck::gesture {
using namespace redline::physics;

namespace {
glm::quat x(float a) { return glm::angleAxis(a, glm::vec3(1, 0, 0)); }
glm::quat y(float a) { return glm::angleAxis(a, glm::vec3(0, 1, 0)); }
glm::quat z(float a) { return glm::angleAxis(a, glm::vec3(0, 0, 1)); }
void to(Pose& p, Bone b, const glm::quat& q, float how) { p.local[b] = glm::slerp(p.local[b], q, how); }
} // namespace

void clap(Pose& p, float t, float how)
{
    // Three claps a second; the hands meet in front of the breastbone.
    const float apart = 0.5f + 0.5f * std::cos(t * 19.0f), in = 0.60f - 0.34f * apart;
    to(p, UpperArmL, x(-0.52f) * z(0.10f), how);
    to(p, UpperArmR, x(-0.52f) * z(-0.10f), how);
    to(p, ForeArmL, x(-1.30f) * z(-in), how);
    to(p, ForeArmR, x(-1.30f) * z(in), how);
}

void brawl(Pose& p, float t, float how)
{
    // Left, right, wait: a swing takes a third of a second.
    const float beat = std::fmod(t, 1.7f), l = std::exp(-40.0f * (beat - 0.35f) * (beat - 0.35f)), r = std::exp(-32.0f * (beat - 0.80f) * (beat - 0.80f));
    to(p, UpperArmL, x(-0.75f - 0.70f * l) * z(0.10f), how);
    to(p, UpperArmR, x(-0.70f - 0.75f * r) * z(-0.10f), how);
    to(p, ForeArmL, x(-1.95f + 1.65f * l), how);
    to(p, ForeArmR, x(-1.95f + 1.65f * r), how);
}

void cheer(Pose& p, float t, float how)
{
    const float shake = 0.16f * std::sin(t * 11.0f);
    to(p, UpperArmL, x(-2.45f + shake) * z(0.30f), how);
    to(p, UpperArmR, x(-2.55f - shake) * z(-0.30f), how);
    to(p, ForeArmL, x(-0.70f - shake), how);
    to(p, ForeArmR, x(-0.60f + shake), how);
    p.local[Spine] = x(-0.06f * how) * p.local[Spine];
}

void groan(Pose& p, float t, float how)
{
    p.local[Spine] = x(0.10f * how) * p.local[Spine];
    p.local[Head] = y(0.30f * how * std::sin(t * 4.2f)) * x(0.24f * how) * p.local[Head];
}

void watch(Pose& p, float t, float how)
{
    p.local[Spine] = x((0.09f + 0.02f * std::sin(t * 0.5f)) * how) * p.local[Spine];
    p.local[Head] = x(0.20f * how) * p.local[Head];
}

void behind(Pose& p, float, float how)
{
    to(p, UpperArmL, x(0.42f) * z(0.16f), how);
    to(p, UpperArmR, x(0.42f) * z(-0.16f), how);
    to(p, ForeArmL, x(-0.25f) * z(-0.72f), how);
    to(p, ForeArmR, x(-0.25f) * z(0.72f), how);
}

void carry(Pose& p, float t, float how)
{
    to(p, UpperArmR, x(-0.18f) * z(-0.10f), how);
    to(p, ForeArmR, x(-1.45f + 0.02f * std::sin(t * 1.1f)) * z(0.12f) * y(-1.45f), how); // palm up, under the tray
}

void offer(Pose& p, float t, float how)
{
    to(p, UpperArmR, x(-0.62f) * z(-0.05f), how);
    to(p, ForeArmR, x(-0.95f + 0.02f * std::sin(t * 1.1f)) * z(0.08f) * y(-1.45f), how);
}

Work* working = nullptr;

void work(Pose& p, float t, float how)
{
    if (!working || !working->hands)
        return;
    const Handwork& h = *working->hands;
    const float s = working->scale;
    const glm::vec3 me{h.stand().x, 0.0f, h.stand().y}, X{1, 0, 0}, Y{0, 1, 0};
    Pose q = p;
    std::array<BoneTransform, BoneCount> w;
    auto place = [&](int b) {
        const HumanoidBoneInfo& i = humanoidBone(b);
        if (i.parent < 0)
            w[size_t(b)] = {i.offset * s + q.pelvisOffset, q.local[size_t(b)]};
        else {
            const BoneTransform& up = w[size_t(i.parent)];
            w[size_t(b)] = {up.position + up.rotation * (i.offset * s), up.rotation * q.local[size_t(b)]};
        }
    };
    // Where the wrist has to be for the hand to do its work, and how the hand lies.
    struct Hand { glm::vec3 wrist; glm::mat3 lies; } to[2];
    auto aim = [&](int i, const glm::mat3& lies) {
        const Handwork::Side& hand = h.side(i);
        const glm::vec3 mirror{i ? -s : s, s, s};
        to[i].wrist = working->level * (hand.at - me) - lies * (h.reach(i).pad * mirror);
        const glm::vec3 up = working->level * Y;
        float low = 0.0f; // and no fingertip in the cloth
        for (const glm::vec3& tip : h.reach(i).tips)
            low = std::min(low, glm::dot(lies * (tip * mirror), up));
        to[i].wrist += up * std::max(0.0f, h.felt() + 0.004f - low - glm::dot(to[i].wrist, up));
    };
    for (int i = 0; i < 2; ++i) {
        const Handwork::Side& hand = h.side(i);
        const float in = i ? 1.0f : -1.0f; // toward the other hand
        const glm::vec3 d = glm::normalize(glm::vec3(in * std::sin(hand.in), -std::tan(hand.down), std::cos(hand.in)));
        glm::vec3 n = glm::normalize(-Y - d * glm::dot(-Y, d));
        n = glm::angleAxis(-in * hand.palm * 1.5708f, d) * n; // rolls the thumb up
        const glm::vec3 hx = i ? n : -n, hy = -d;
        to[i].lies = glm::mat3_cast(working->level) * glm::mat3(hx, hy, glm::cross(hx, hy));
        aim(i, to[i].lies);
    }
    const float upper = 0.259f * s, breath = 0.010f * std::sin(t * 1.4f);
    const float fore = glm::length(redline::anim::defaultDetailRig().offset[redline::anim::HandR]) * s;
    const float turn = std::clamp(std::atan2(0.5f * (to[0].wrist.x + to[1].wrist.x), 0.75f) + 0.6f * (to[1].wrist.z - to[0].wrist.z), -0.60f, 0.60f); // the working shoulder comes round
    // Feet planted a little apart, the weight going slowly from one to the other. (The captured ways of standing wander.)
    const float sway = 0.014f * std::sin(t * 0.41f) + 0.006f * std::sin(t * 0.93f);
    q.pelvisOffset = glm::vec3(sway, -0.004f, 0.0f) * s;
    glm::quat thighs[2];
    for (int i = 0; i < 2; ++i) {
        const float out = (i ? -0.055f : 0.055f) - sway / 0.87f;
        thighs[i] = z(out);
        q.local[i ? ShinR : ShinL] = {1, 0, 0, 0};
        q.local[i ? FootR : FootL] = z(-out) * y(i ? -0.14f : 0.14f);
    }
    // Bent from the hips and up the back, the legs left standing.
    auto bow = [&](float lean) {
        q.local[Pelvis] = x(lean * 0.40f);
        q.local[ThighL] = x(-lean * 0.40f) * thighs[0];
        q.local[ThighR] = x(-lean * 0.40f) * thighs[1];
        q.local[Spine] = y(turn * 0.5f) * x(0.04f + lean * 0.36f);
        q.local[Chest] = y(turn * 0.5f) * x(0.02f + lean * 0.24f + breath);
        for (int b : {int(Pelvis), int(Spine), int(Chest)})
            place(b);
    };
    auto shoulder = [&](int i) { return w[Chest].position + w[Chest].rotation * (humanoidBone(i ? UpperArmR : UpperArmL).offset * s); };
    // As much of a lean as the further hand needs.
    float lean = 0.05f;
    for (; lean < 0.90f; lean += 0.01f) {
        bow(lean);
        if (std::max(glm::distance(shoulder(0), to[0].wrist), glm::distance(shoulder(1), to[1].wrist)) < (upper + fore) * 0.90f)
            break;
    }
    bow(lean);
    glm::quat real[2];
    for (int k = 0; k < 12; ++k) { // left and right in turn: a wrist at its limit turns the hand, so aim again
        const int i = k % 2;
        const float out = i ? -1.0f : 1.0f;
        const glm::vec3 go = to[i].wrist - shoulder(i);
        const float d = std::clamp(glm::length(go), 0.14f * s, (upper + fore) * 0.985f);
        const glm::vec3 dir = glm::normalize(go);
        const float c = std::clamp((upper * upper + d * d - fore * fore) / (2.0f * upper * d), -1.0f, 1.0f);
        glm::vec3 pole{out * 0.55f, -0.80f, -0.35f}; // the elbow hangs, a little out
        pole = glm::normalize(pole - dir * glm::dot(pole, dir));
        const glm::vec3 a = dir * c + pole * std::sqrt(1.0f - c * c), b = glm::normalize(dir * d - a * upper);
        glm::vec3 hinge = -glm::cross(a, b);
        hinge = glm::length(hinge) < 0.02f ? X : glm::normalize(hinge);
        auto along = [&](const glm::vec3& bone) {
            const glm::vec3 yy = -bone, xx = glm::normalize(hinge - yy * glm::dot(hinge, yy));
            return glm::normalize(glm::quat_cast(glm::mat3(xx, yy, glm::cross(xx, yy))));
        };
        const glm::quat up = along(a), low = along(b);
        // The forearm turns over with the hand, most of the way; the wrist does the rest, as far as wrists go.
        const glm::vec3 hx = glm::transpose(glm::mat3_cast(low)) * to[i].lies[0];
        const glm::quat turned = low * y(std::clamp(std::atan2(-hx.z, hx.x), -1.75f, 1.75f) * 0.80f);
        glm::quat bend = glm::normalize(glm::inverse(turned) * glm::quat_cast(to[i].lies));
        if (bend.w < 0.0f)
            bend = -bend;
        const float angle = 2.0f * std::acos(std::min(1.0f, bend.w));
        working->wrist[i] = glm::slerp(glm::quat(1, 0, 0, 0), bend, how * std::min(1.0f, 1.35f / std::max(angle, 1e-3f)));
        const glm::quat lies = glm::normalize(turned * glm::slerp(glm::quat(1, 0, 0, 0), bend, std::min(1.0f, 1.35f / std::max(angle, 1e-3f))));
        real[i] = k < 2 ? lies : glm::slerp(real[i], lies, 0.6f);
        if (k < 10)
            aim(i, glm::mat3_cast(real[i]));
        q.local[i ? UpperArmR : UpperArmL] = glm::normalize(glm::inverse(w[Chest].rotation) * up);
        q.local[i ? ForeArmR : ForeArmL] = glm::normalize(glm::inverse(up) * turned);
    }
    // Eyes on the work.
    const glm::vec3 eyes = w[Chest].position + w[Chest].rotation * glm::vec3(0, 0.31f * s, 0.10f * s), see = glm::normalize(working->level * (h.look() - me) - eyes);
    const float yaw = std::clamp(std::atan2(see.x, see.z), -0.95f, 0.95f), pitch = std::clamp(-std::asin(see.y), -0.15f, 0.85f);
    q.local[Head] = glm::normalize(glm::inverse(w[Chest].rotation) * y(yaw) * x(pitch * 0.8f));
    const float k = glm::smoothstep(0.0f, 1.0f, how);
    for (size_t b = 0; b < size_t(BoneCount); ++b)
        p.local[b] = glm::slerp(p.local[b], q.local[b], k);
    p.pelvisOffset = glm::mix(p.pelvisOffset, q.pelvisOffset, k);
}

} // namespace deck::gesture
