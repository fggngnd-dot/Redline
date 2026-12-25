#include "Motion.h"

#include <redline/Log.h>
#include <redline/Textures.h>

#include <algorithm>
#include <cmath>
#include <mutex>
#include <string>
#include <vector>

namespace sandbox::motion {

using redline::anim::MotionClip;
using redline::anim::MotionLibrary;
using redline::physics::HumanoidPose;

namespace {

struct Rung {
    const MotionClip* clip = nullptr;
    float speed = 0.0f;
    float stride = 0.0f;
    float floor = 0.0f; // runs: how far over the ground the capture's lowest footfall is on our rig
};

struct Ladders {
    // Per gait, two variants (picked by seed), each a ladder of cycles by speed.
    std::vector<Rung> gait[int(Gait::Count)][2];
    std::vector<const MotionClip*> idles, talks;
};

MotionLibrary& lib()
{
    static MotionLibrary library;
    return library;
}

float lowestSole(const HumanoidPose& p);

const Ladders& ladders()
{
    static Ladders l;
    static std::once_flag once;
    std::call_once(once, [] {
        MotionLibrary& m = lib();
        const int n = m.load(redline::assetPath("motion"));
        if (n == 0) {
            redline::log::warn("No motion capture clips in " + redline::assetPath("motion") +
                               ": people use the hand-made animation");
            return;
        }
        redline::log::info("Motion capture: " + std::to_string(n) + " clips");
        auto rung = [&](const char* name) {
            Rung r;
            r.clip = m.find(name);
            if (r.clip) {
                r.speed = r.clip->speed;
                r.stride = r.clip->distance;
            }
            return r;
        };
        auto build = [&](std::vector<Rung>& out, std::initializer_list<const char*> style, float breakInto) {
            for (const char* s : style)
                if (Rung r = rung(s); r.clip)
                    out.push_back(r);
            std::sort(out.begin(), out.end(), [](const Rung& a, const Rung& b) { return a.speed < b.speed; });
            if (out.size() == 1) {
                // A lone style walk also covers a quicker pace (quicker steps)
                // before it hands over to the everyday walk.
                Rung quick = out.back();
                // Same stride, quicker cadence: a longer stride than the clip's own
                // would leave the planted foot skating along the ground.
                quick.speed *= 1.35f;
                out.push_back(quick);
                if (Rung w = rung("walk"); w.clip && w.speed > quick.speed + 0.2f)
                    out.push_back(w);
            }
            const float top = out.empty() ? 0.0f : out.back().speed;
            for (const char* s : {"jog", "run", "sprint"})
                if (Rung r = rung(s); r.clip && r.speed > std::max(top * breakInto, top + 0.6f))
                    out.push_back(r);
            std::sort(out.begin(), out.end(), [](const Rung& a, const Rung& b) { return a.speed < b.speed; });
        };
        auto both = [&](Gait g, std::initializer_list<const char*> a, std::initializer_list<const char*> b) {
            build(l.gait[int(g)][0], a, 1.4f);
            build(l.gait[int(g)][1], b, 1.4f);
        };
        // The everyday ladder: two walks (one each), a brisk walk, then the runs.
        build(l.gait[int(Gait::Normal)][0], {"walk_slow", "walk", "walk_brisk"}, 1.4f);
        build(l.gait[int(Gait::Normal)][1], {"walk_slow", "walk_b", "walk_brisk"}, 1.4f);
        both(Gait::Brisk, {"walk_brisk"}, {"walk_brisk"});
        both(Gait::Lady, {"walk_lady"}, {"walk_lady"});
        both(Gait::Old, {"walk_old"}, {"walk_old"});
        both(Gait::Heavy, {"walk_heavy"}, {"walk_heavy"});
        both(Gait::Drunk, {"walk_drunk"}, {"walk_drunk"});
        both(Gait::HurtLeg, {"walk_hurt_leg"}, {"walk_hurt_leg"});
        both(Gait::HurtLegLeft, {"walk_hurt_leg_m"}, {"walk_hurt_leg_m"});
        both(Gait::HurtBelly, {"walk_hurt_belly"}, {"walk_hurt_belly"});
        both(Gait::Scared, {"walk_scared"}, {"walk_scared"});
        both(Gait::Cool, {"walk_cool"}, {"walk_cool"});
        both(Gait::Relaxed, {"walk_relaxed"}, {"walk_relaxed"});
        both(Gait::Sad, {"walk_sad"}, {"walk_sad"});
        both(Gait::Happy, {"walk_happy"}, {"walk_happy"});
        both(Gait::Confident, {"walk_confident"}, {"walk_confident"});
        both(Gait::Talk, {"walk_talk"}, {"walk_talk"});
        both(Gait::Carry, {"walk_carry"}, {"walk_carry"});
        both(Gait::Suitcase, {"walk_suitcase"}, {"walk_suitcase"});
        // Crouched: no breaking into a run.
        for (int v = 0; v < 2; ++v) {
            for (Gait g : {Gait::Crouch, Gait::Sneak}) {
                auto& out = l.gait[int(g)][v];
                // (Not a ?: between two initializer_lists: their arrays die
                // before the loop runs.)
                static const char* const kCrouch[] = {"walk_sneak", "walk_crouch"};
                const size_t count = g == Gait::Crouch ? 2 : 1;
                for (size_t i = 0; i < count; ++i)
                    if (Rung r = rung(kCrouch[i]); r.clip)
                        out.push_back(r);
            }
        }
        // A second jog for variety in the everyday ladder.
        if (Rung r = rung("jog_b"); r.clip) {
            auto& v1 = l.gait[int(Gait::Normal)][1];
            for (Rung& x : v1)
                if (x.clip && x.clip->name == "jog")
                    x = r;
        }
        for (auto& gait : l.gait)
            for (auto& ladder : gait)
                for (Rung& r : ladder) {
                    r.floor = 1.0f;
                    HumanoidPose p;
                    for (int k = 0; k < 32; ++k) {
                        r.clip->samplePhase(float(k) / 32.0f, p);
                        r.floor = std::min(r.floor, lowestSole(p));
                    }
                    r.floor = std::clamp(r.floor, 0.0f, 0.14f);
                }
        for (const char* s : {"idle", "idle_b", "idle_still", "idle_wait", "idle_wait_b", "idle_shift", "idle_bus"})
            if (const MotionClip* c = m.find(s))
                l.idles.push_back(c);
        for (const char* s : {"talk"})
            if (const MotionClip* c = m.find(s))
                l.talks.push_back(c);
    });
    return l;
}

const std::vector<Rung>& ladderFor(Gait g, uint32_t seed)
{
    const Ladders& l = ladders();
    const auto& v = l.gait[int(g)][seed & 1u];
    if (!v.empty())
        return v;
    return l.gait[int(Gait::Normal)][seed & 1u];
}

float smooth01(float x)
{
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

void blendInto(HumanoidPose& a, const HumanoidPose& b, float t)
{
    for (size_t i = 0; i < a.local.size(); ++i) {
        glm::quat q = b.local[i];
        if (glm::dot(a.local[i], q) < 0.0f)
            q = -q;
        a.local[i] = glm::normalize(glm::slerp(a.local[i], q, t));
    }
    a.pelvisOffset = glm::mix(a.pelvisOffset, b.pelvisOffset, t);
}

// Our rig's legs: how high the hips stand, thigh and shin, and ankle to sole (Humanoid.cpp's kBones).
constexpr float kHipHeight = 0.955f, kThigh = 0.438f, kShin = 0.443f, kSole = kHipHeight - 0.006f - kThigh - kShin;

// How high over the ground the lowest heel or ball of a foot is.
float lowestSole(const HumanoidPose& p)
{
    using namespace redline::physics;
    float low = 1.0f;
    for (const int thigh : {int(ThighL), int(ThighR)}) {
        const glm::quat hip = p.local[Pelvis] * p.local[size_t(thigh)], shin = hip * p.local[size_t(thigh + 1)], foot = shin * p.local[size_t(thigh + 2)];
        const glm::vec3 ankle = p.local[Pelvis] * glm::vec3(thigh == ThighL ? 0.112f : -0.112f, -0.006f, -0.011f) + hip * glm::vec3(0.0f, -kThigh, 0.0f) + shin * glm::vec3(0.0f, -kShin, 0.0f);
        for (const float z : {-0.06f, 0.12f})
            low = std::min(low, kHipHeight + p.pelvisOffset.y + (ankle + foot * glm::vec3(0.0f, -kSole, z)).y);
    }
    return low;
}

// The captures were of people with longer legs than our rig's: played as they are, everybody hovers some 5 cm over
// the ground with knees about 13 degrees too bent. `ground` 0..1 puts the lowest heel or ball of a foot on it;
// `tall` 0..1 eases the bend off while a leg is near straight (a leg swinging through keeps its own), the ankle
// staying on its line from the hip and the foot at its angle to the ground.
void onTheGround(HumanoidPose& p, float ground, float tall)
{
    using namespace redline::physics;
    const glm::vec3 thighDown(0.0f, -kThigh, 0.0f), shinDown(0.0f, -kShin, 0.0f);
    const glm::quat level(1.0f, 0.0f, 0.0f, 0.0f);
    for (const int thigh : {int(ThighL), int(ThighR)}) {
        glm::quat& T = p.local[size_t(thigh)];
        glm::quat& S = p.local[size_t(thigh + 1)];
        glm::quat& F = p.local[size_t(thigh + 2)];
        const float bend = 2.0f * std::acos(std::min(1.0f, std::abs(S.w)));
        if (tall > 0.01f && bend > 1e-3f) {
            const float off = glm::radians(13.0f) * tall * (1.0f - smooth01((bend - glm::radians(32.0f)) / glm::radians(28.0f)));
            const float want = std::max(std::min(bend, glm::radians(3.0f)), bend - off);
            const glm::quat flat = T * S * F, straighter = glm::slerp(level, S.w < 0.0f ? -S : S, want / bend);
            const glm::vec3 before = glm::normalize(T * (thighDown + S * shinDown)), after = glm::normalize(T * (thighDown + straighter * shinDown));
            T = glm::normalize(glm::quat(after, before) * T);
            S = glm::normalize(straighter);
            F = glm::normalize(glm::inverse(T * S) * flat);
        }
    }
    p.pelvisOffset.y -= std::clamp(lowestSole(p), -0.08f, 0.14f) * ground;
}

// Which rungs a speed falls between, and how far (below the first: idle -> first).
struct Pick {
    int lo = -1, hi = 0;
    float t = 0.0f;
};

Pick pick(const std::vector<Rung>& ladder, float speed)
{
    Pick p;
    if (speed <= ladder.front().speed) {
        p.lo = -1;
        p.hi = 0;
        p.t = smooth01(speed / std::max(ladder.front().speed, 0.1f));
        return p;
    }
    for (size_t i = 0; i + 1 < ladder.size(); ++i)
        if (speed <= ladder[i + 1].speed) {
            p.lo = int(i);
            p.hi = int(i + 1);
            p.t = (speed - ladder[i].speed) / std::max(ladder[i + 1].speed - ladder[i].speed, 0.01f);
            return p;
        }
    p.lo = p.hi = int(ladder.size() - 1);
    p.t = 0.0f;
    return p;
}

} // namespace

const MotionLibrary& library()
{
    ladders();
    return lib();
}

const MotionClip* clip(const char* name)
{
    ladders();
    return lib().find(name);
}

bool available()
{
    return !ladders().idles.empty() && !ladders().gait[0][0].empty();
}

static bool rawIdle(float time, uint32_t seed, HumanoidPose& out)
{
    const Ladders& l = ladders();
    if (l.idles.empty())
        return false;
    // Mostly the calm idles; now and then a fidgety one.
    const MotionClip* c = l.idles[(seed / 2u) % l.idles.size()];
    c->sample(time + float(seed % 97u) * 0.37f, out);
    return true;
}

bool idle(float time, uint32_t seed, HumanoidPose& out)
{
    if (!rawIdle(time, seed, out))
        return false;
    onTheGround(out, 1.0f, 1.0f);
    return true;
}

bool talking(float time, uint32_t seed, HumanoidPose& out)
{
    const Ladders& l = ladders();
    if (l.talks.empty())
        return idle(time, seed, out);
    l.talks[seed % l.talks.size()]->sample(time + float(seed % 53u) * 0.41f, out);
    onTheGround(out, 1.0f, 1.0f);
    return true;
}

float strideLength(Gait gait, float speed, uint32_t seed)
{
    if (!available())
        return 1.25f + 0.22f * std::max(speed, 0.0f);
    const auto& ladder = ladderFor(gait, seed);
    const Pick p = pick(ladder, speed);
    if (p.lo < 0)
        return ladder.front().stride * (0.55f + 0.45f * p.t); // shorter steps shuffling off
    if (p.lo == p.hi) {
        // Past the fastest clip: longer strides, quicker cadence.
        const Rung& top = ladder.back();
        return top.stride * std::sqrt(std::max(speed / std::max(top.speed, 0.1f), 1.0f));
    }
    return glm::mix(ladder[size_t(p.lo)].stride, ladder[size_t(p.hi)].stride, p.t);
}

bool locomotion(Gait gait, float speed, float phase01, float time, uint32_t seed, HumanoidPose& out)
{
    if (!available())
        return false;
    const auto& ladder = ladderFor(gait, seed);
    const Pick p = pick(ladder, speed);
    phase01 -= std::floor(phase01);
    // Running has its moments in the air, and a crouch, a limp or an old or tired walk its bent knees.
    const bool crouching = gait == Gait::Crouch || gait == Gait::Sneak;
    const bool bent = crouching || gait == Gait::Old || gait == Gait::Heavy || gait == Gait::Drunk || gait == Gait::HurtLeg || gait == Gait::HurtLegLeft || gait == Gait::HurtBelly || gait == Gait::Scared;
    const float walking = 1.0f - smooth01(speed - 2.2f);
    if (p.lo < 0) {
        const bool crouched = gait == Gait::Crouch || gait == Gait::Sneak;
        if (crouched) {
            // Holding still crouched: the first frame of the sneak, gently breathing.
            ladder.front().clip->samplePhase(0.25f, out);
        } else {
            rawIdle(time, seed, out);
        }
        if (p.t > 0.0f) {
            HumanoidPose moving;
            ladder.front().clip->samplePhase(phase01, moving);
            blendInto(out, moving, p.t);
        }
        onTheGround(out, walking, bent ? 0.0f : walking);
        return true;
    }
    ladder[size_t(p.lo)].clip->samplePhase(phase01, out);
    if (p.hi != p.lo && p.t > 0.0f) {
        HumanoidPose b;
        ladder[size_t(p.hi)].clip->samplePhase(phase01, b);
        blendInto(out, b, p.t);
    }
    onTheGround(out, walking, bent ? 0.0f : walking);
    // A run keeps its moments in the air: the whole of it comes down until its footfalls land.
    out.pelvisOffset.y -= glm::mix(ladder[size_t(p.lo)].floor, ladder[size_t(p.hi)].floor, p.t) * (1.0f - walking);
    if (walking < 1.0f) {
        const float over = lowestSole(out); // one footfall of a capture can be a couple of centimetres higher than the other
        out.pelvisOffset.y -= over * (1.0f - smooth01(over / 0.06f)) * (1.0f - walking);
    }
    return true;
}

} // namespace sandbox::motion
