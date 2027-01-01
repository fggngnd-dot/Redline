#include "Activities.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/quaternion.hpp>
#include <mutex>
#include <unordered_map>

namespace sandbox::motion {

using redline::anim::MotionClip;
using namespace redline::physics;

namespace {

constexpr float kRestPelvis = 0.955f; // the rig's pelvis height for a 1.78 m person

using A = Activity;
using P = Prop;

// name, clips, prop, walkable, seated, mirrorable
const ActivityInfo kInfo[int(A::Count)] = {
    {"nothing", {nullptr}, P::None, false, false, false},
    {"texting", {"phone_text", "phone_dial", nullptr}, P::Phone, true, false, true},
    {"on the phone", {"phone_call", nullptr}, P::Phone, true, false, true},
    {"drinking coffee", {"drink_coffee", "drink_coffee_b", nullptr}, P::Cup, true, false, true},
    {"drinking a soda", {"drink_soda", nullptr}, P::Can, true, false, true},
    {"drinking water", {"drink_bottle", nullptr}, P::Bottle, true, false, true},
    {"drinking a beer", {"drink_beer", nullptr}, P::BeerBag, true, false, true},
    {"eating a sandwich", {"eat_sandwich", nullptr}, P::Sandwich, true, false, true},
    {"eating takeout", {"eat", nullptr}, P::FoodBox, false, false, true},
    {"smoking", {"smoke", nullptr}, P::Cigarette, true, false, true},
    {"talking", {"talk", "talk_b", "talk_c"}, P::None, false, false, true},
    {"listening", {"idle", "idle_b", "idle_still"}, P::None, false, false, true},
    {"arguing", {"argue", "argue_b", nullptr}, P::None, false, false, true},
    {"laughing", {"laugh", "laugh_b", nullptr}, P::None, false, false, true},
    {"waving", {"wave", nullptr}, P::None, false, false, true},
    {"stretching", {"stretch", "stretch_yawn", nullptr}, P::None, false, false, true},
    {"working out", {"exercise", nullptr}, P::None, false, false, false},
    {"waiting", {"wait_teen", "wait_lady", "wait_bus_b"}, P::None, false, false, true},
    {"sitting", {"sit_idle", "sit_chin", "sit_cross"}, P::None, false, true, true},
    {"chatting, sitting", {"sit_talk", "sit_fidget", nullptr}, P::None, false, true, true},
    {"sitting on the ground", {"sit_ground", nullptr}, P::None, false, true, true},
    {"sweeping", {"sweep", nullptr}, P::Broom, false, false, true},
    {"mopping", {"mop", nullptr}, P::Mop, false, false, true},
    {"washing windows", {"wash_window", nullptr}, P::Squeegee, false, false, true},
    {"raking", {"rake", nullptr}, P::Rake, false, false, true},
    {"hammering", {"hammer", nullptr}, P::Hammer, false, false, true},
    {"directing traffic", {"direct_traffic", nullptr}, P::TrafficWand, false, false, true},
    {"playing the violin", {"violin", nullptr}, P::Violin, false, false, false},
    {"drumming", {"drums", nullptr}, P::DrumSticks, false, false, false},
    {"dancing", {"dance_twist", "dance_charleston", nullptr}, P::None, false, false, true},
    {"throwing a frisbee", {"frisbee", nullptr}, P::Frisbee, false, false, true},
    {"playing catch", {"catch_throw", nullptr}, P::Football, false, false, true},
    {"eating a paleta", {"eat_sandwich", nullptr}, P::Paleta, true, false, true},
    {"eating elote", {"eat_sandwich", nullptr}, P::Elote, true, false, true},
    {"eating a hot dog", {"eat_sandwich", nullptr}, P::HotDog, true, false, true},
    {"eating ice cream", {"eat_sandwich", nullptr}, P::IceCream, true, false, true},
    {"selling StreetWiser", {"wave", "idle", nullptr}, P::Magazine, false, false, true},
    {"reporting live", {"talk", "talk_b", "talk_c"}, P::Microphone, false, false, false},
    {"shooting video", {"phone_call", nullptr}, P::NewsCamera, true, false, false},
    {"crossing guard", {"idle_still", "idle", nullptr}, P::StopPaddle, false, false, true},
};

uint32_t mix32(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

const MotionClip* pickClip(Activity a, uint32_t seed)
{
    const ActivityInfo& info = activityInfo(a);
    const MotionClip* found[3] = {};
    int n = 0;
    for (const char* c : info.clips) {
        if (!c)
            break;
        if (const MotionClip* m = clip(c))
            found[n++] = m;
    }
    if (n == 0)
        return nullptr;
    return found[mix32(seed ^ 0xA11CEu) % uint32_t(n)];
}

// Each person plays at their own pace, from their own point in the clip.
float localTime(float time, uint32_t seed)
{
    const uint32_t h = mix32(seed ^ 0x51DEu);
    const float rate = 0.88f + 0.24f * float(h & 1023u) / 1023.0f;
    return time * rate + float((h >> 10) % 997u) * 0.173f;
}

// The average pelvis height offset of a (seated) clip.
float meanPelvisY(const MotionClip* c)
{
    static std::mutex m;
    static std::unordered_map<const MotionClip*, float> cache;
    std::lock_guard<std::mutex> lock(m);
    auto it = cache.find(c);
    if (it != cache.end())
        return it->second;
    float sum = 0.0f;
    for (const auto& f : c->frames)
        sum += f.pelvis.y;
    const float v = c->frames.empty() ? 0.0f : sum / float(c->frames.size());
    cache[c] = v;
    return v;
}

glm::quat rotY(float a) { return glm::angleAxis(a, glm::vec3(0, 1, 0)); }
glm::quat rotX(float a) { return glm::angleAxis(a, glm::vec3(1, 0, 0)); }

} // namespace

const ActivityInfo& activityInfo(Activity a)
{
    return kInfo[std::clamp(int(a), 0, int(A::Count) - 1)];
}

const char* activityName(Activity a) { return activityInfo(a).name; }

bool mirrored(Activity a, uint32_t seed)
{
    const ActivityInfo& info = activityInfo(a);
    if (!info.mirrorable)
        return false;
    const uint32_t h = mix32(seed ^ 0x1EF7u) % 100u;
    // Things done with one hand: about one in eight people are left-handed.
    const bool handed = info.prop != Prop::None;
    return handed ? h < 12u : h < 50u;
}

void mirrorPose(HumanoidPose& p)
{
    auto reflect = [](glm::quat q) { return glm::quat(q.w, q.x, -q.y, -q.z); };
    const int pairs[][2] = {{UpperArmL, UpperArmR}, {ForeArmL, ForeArmR}, {ThighL, ThighR}, {ShinL, ShinR}, {FootL, FootR}};
    for (auto& pr : pairs)
        std::swap(p.local[size_t(pr[0])], p.local[size_t(pr[1])]);
    for (auto& q : p.local)
        q = reflect(q);
    p.pelvisOffset.x = -p.pelvisOffset.x;
}

bool activityPose(Activity a, float time, uint32_t seed, HumanoidPose& out)
{
    if (a == A::None)
        return false;
    const MotionClip* c = pickClip(a, seed);
    if (!c)
        return false;
    c->sample(localTime(time, seed), out);
    if (mirrored(a, seed))
        mirrorPose(out);
    return true;
}

bool layerActivity(Activity a, float time, uint32_t seed, HumanoidPose& base, float weight)
{
    if (weight <= 0.0f)
        return true;
    HumanoidPose act;
    if (!activityPose(a, time, seed, act))
        return false;
    weight = std::min(weight, 1.0f);
    // The arms (relative to the chest) and the head; the walk keeps the rest.
    for (int b : {UpperArmL, ForeArmL, UpperArmR, ForeArmR, Head}) {
        glm::quat q = act.local[size_t(b)];
        if (glm::dot(base.local[size_t(b)], q) < 0.0f)
            q = -q;
        base.local[size_t(b)] = glm::normalize(glm::slerp(base.local[size_t(b)], q, weight));
    }
    return true;
}

void sitAt(Activity a, uint32_t seed, float seatHeight, float scale, HumanoidPose& pose)
{
    const MotionClip* c = pickClip(a, seed);
    const float mean = c ? meanPelvisY(c) : -0.47f;
    // The hip joints sit about 9 cm above the seat (a little less for small people).
    const float want = seatHeight + 0.09f * scale - kRestPelvis * scale;
    pose.pelvisOffset.y += want - mean;
}

bool sitDownPose(float t01, HumanoidPose& out)
{
    const MotionClip* c = clip("sit_down");
    if (!c)
        return false;
    c->samplePhase(std::clamp(t01, 0.0f, 1.0f) * 0.999f, out);
    return true;
}

bool standUpPose(float t01, HumanoidPose& out)
{
    const MotionClip* c = clip("sit_stand");
    if (!c)
        return false;
    c->samplePhase(std::clamp(t01, 0.0f, 1.0f) * 0.999f, out);
    return true;
}

float sitDownSeconds()
{
    const MotionClip* c = clip("sit_down");
    return c ? c->duration() : 1.0f;
}

float standUpSeconds()
{
    const MotionClip* c = clip("sit_stand");
    return c ? c->duration() : 1.0f;
}

void lookAt(HumanoidPose& p, float yaw, float pitch, float weight)
{
    if (weight <= 0.0f)
        return;
    yaw = std::clamp(yaw, -1.3f, 1.3f) * weight;
    pitch = std::clamp(pitch, -0.5f, 0.6f) * weight;
    p.local[Chest] = rotY(yaw * 0.3f) * p.local[Chest];
    p.local[Head] = rotY(yaw * 0.7f) * rotX(pitch) * p.local[Head];
}

void limitNeck(HumanoidPose& p)
{
    // A real neck tips the head back about 40 degrees from the chest at most, and
    // only for a moment (drinking, looking up at a plane). Layers stack (clip +
    // look-at + fight stance + flinch), so cap the sum: no head thrown back at the sky.
    constexpr float kMaxBack = 0.5f;  // ~29 degrees chin-up relative to the chest
    constexpr float kMaxTotal = 1.05f; // ~60 degrees any way (turning to look over a shoulder)
    constexpr float kMaxNetBack = 0.14f; // ~8 degrees chin-up once the spine's bend is added in
    auto backOf = [](const glm::quat& r) {
        const glm::vec3 f = r * glm::vec3(0.0f, 0.0f, 1.0f);
        return std::atan2(f.y, std::max(f.z, 1e-3f));
    };
    glm::quat q = glm::normalize(p.local[Head]);
    const float back = backOf(q);
    // Some walk and run clips (the "lady" and "relaxed" walks, every run) carry the
    // head 20-35 degrees back with an upright chest: people walking along staring
    // at the sky. Judge the head against the hips (spine + chest + neck added up).
    const float net = back + backOf(p.local[Spine]) + backOf(p.local[Chest]);
    const float over = std::max(back - kMaxBack, net - kMaxNetBack);
    if (over > 0.0f)
        q = glm::normalize(rotX(over) * q);
    if (q.w < 0.0f)
        q = -q;
    const float angle = 2.0f * std::acos(std::clamp(q.w, -1.0f, 1.0f));
    if (angle > kMaxTotal)
        q = glm::normalize(glm::slerp(glm::quat(1.0f, 0.0f, 0.0f, 0.0f), q, kMaxTotal / angle));
    p.local[Head] = q;
}

float gaitPace(Gait g)
{
    const char* name = nullptr;
    switch (g) {
    case Gait::Cool: name = "walk_cool"; break;
    case Gait::Relaxed: name = "walk_relaxed"; break;
    case Gait::Sad: name = "walk_sad"; break;
    case Gait::Happy: name = "walk_happy"; break;
    case Gait::Confident: name = "walk_confident"; break;
    case Gait::Talk: name = "walk_talk"; break;
    case Gait::Carry: name = "walk_carry"; break;
    case Gait::Suitcase: name = "walk_suitcase"; break;
    default: return 0.0f;
    }
    const MotionClip* c = clip(name);
    return c ? c->speed : 0.0f;
}

} // namespace sandbox::motion
