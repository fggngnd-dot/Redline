#include "Cast.h"

#include "../Geo.h"
#include "../Look.h"
#include "../People.h"
#include "Brolly.h"
#include "StreetProps.h"

#include "CharacterMeshes.h"
#include "HairSim.h"
#include "HumanDetail.h"
#include "motion/Activities.h"

#include <redline/Log.h>

#include <algorithm>
#include <atomic>
#include <set>
#include <thread>

namespace deck::tokyo {
using namespace redline::physics;
using namespace redline::anim;
using sandbox::CharacterLook;
using sandbox::motion::Gait;

namespace {
constexpr glm::vec3 X{1, 0, 0}, Y{0, 1, 0}, Z{0, 0, 1};
glm::quat about(float a, const glm::vec3& axis) { return glm::angleAxis(a, axis); }
float ease(float t) { t = std::clamp(t, 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }
using World = std::array<BoneTransform, BoneCount>;

bool ivy(Role r) { return r >= Role::IvyNavy && r <= Role::IvyScarf; }
Gait gaitOf(Role r)
{
    switch (r) {
    case Role::DrunkOne:
    case Role::DrunkTwo: return Gait::Drunk;
    case Role::FlowerSeller:
    return Gait::Lady;
    case Role::WatchLantern: return Gait::Old;
    case Role::IvyNavy:
    case Role::IvyOlive: return Gait::Cool;
    case Role::Guitarist: return Gait::Relaxed;
    default: return Gait::Normal;
    }
}

CharacterLook lookOf(Role r, float& height)
{
    CharacterLook c;
    auto body = [&](std::vector<std::pair<std::string, float>> b, float tall) { c.body = std::move(b); height = tall; };
    c.female = lady(r);
    c.stubble = false;
    c.skin = c.female ? glm::vec3(0.86f, 0.69f, 0.55f) : glm::vec3(0.79f, 0.61f, 0.46f);
    c.hair = {0.045f, 0.040f, 0.038f};
    c.iris = {0.16f, 0.10f, 0.06f};
    c.hairLength = c.female ? 0.45f : 0.0f;
    c.denim = false;
    c.shoes = {0.09f, 0.08f, 0.08f};
    c.soles = {0.10f, 0.09f, 0.08f};
    c.wearsJacket = false;
    c.shirt = {0.90f, 0.90f, 0.87f};
    // The 1964 wardrobe where it's there; else Redline's tee, trousers and jacket, dyed.
    const bool deck64 = sandbox::characterPack("deck64") != nullptr;
    c.wardrobe = deck64 ? "deck64" : "teo";
    auto wear = [&](const char* garment, glm::vec3 dye) {
        c.outfit.push_back(garment);
        c.outfitTint.push_back(dye);
    };
    const glm::vec3 white{0.95f, 0.95f, 0.92f}, black{0.11f, 0.10f, 0.10f};
    auto man = [&](glm::vec3 shirt, glm::vec3 trousers, glm::vec3 shoes, const glm::vec3* jacket, const glm::vec3* tie, const char* hat = nullptr, glm::vec3 felt = glm::vec3(0.3f)) {
        c.shirt = shirt, c.pants = trousers, c.shoes = shoes;
        if (deck64) {
            wear("shirt", shirt);
            if (tie)
                wear("tie", *tie);
            wear("trousers", trousers);
            if (jacket)
                wear("jacket", *jacket);
            wear("shoes", shoes);
            if (hat)
                wear(hat, felt);
        } else {
            wear("tee", shirt), wear("jeans", glm::mix(glm::vec3(0.12f), trousers, 0.7f)), wear("trainers", shoes);
            if (jacket) {
                c.wearsJacket = true;
                wear("bomber", glm::min(*jacket * 2.2f, glm::vec3(1.0f)));
            }
        }
    };
    auto woman = [&](glm::vec3 top, glm::vec3 skirt, glm::vec3 shoes, const glm::vec3* coat, bool frock = false) {
        c.shoes = shoes;
        if (deck64) {
            if (frock)
                wear("dress", top);
            else
                wear("blouse", top), wear("skirt", skirt);
            if (coat)
                wear("raincoat_w", *coat);
            wear("pumps", shoes);
        } else { // the painted coat: no women's garments in Redline's
            c.outfit.clear(), c.outfitTint.clear(), c.wardrobe.clear();
            c.coat = coat ? *coat : glm::mix(top, skirt, 0.55f);
            c.coatLength = 0.9f, c.coatClosed = true;
            c.pants = {0.30f, 0.22f, 0.18f};
        }
    };
    switch (r) {
    case Role::Guitarist: {
        body({{"asian-male-young", 0.75f}, {"caucasian-male-old", 0.25f}}, 1.66f);
        c.stubble = true;
        const glm::vec3 jacket{0.30f, 0.15f, 0.13f};
        man({0.80f, 0.76f, 0.66f}, {0.20f, 0.19f, 0.20f}, black, &jacket, nullptr);
        break;
    }
    case Role::FlowerSeller:
        body({{"asian-female-young", 1.0f}}, 1.55f);
        c.hairLength = 0.12f; // tucked away under the scarf
        woman({0.80f, 0.77f, 0.68f}, {0.25f, 0.21f, 0.27f}, black, nullptr);
        break;
    case Role::WatchClappers:
    case Role::WatchLantern: {
        const bool old = r == Role::WatchLantern;
        body(old ? std::vector<std::pair<std::string, float>>{{"asian-male-young", 0.45f}, {"caucasian-male-old", 0.55f}} : std::vector<std::pair<std::string, float>>{{"asian-male-young", 0.8f}, {"caucasian-male-old", 0.2f}},
             old ? 1.58f : 1.65f);
        c.hair = old ? glm::vec3(0.40f, 0.39f, 0.38f) : c.hair;
        c.stubble = true;
        const glm::vec3 indigo{0.17f, 0.22f, 0.36f}, drab{0.40f, 0.38f, 0.32f};
        c.shirt = indigo, c.pants = drab;
        if (deck64)
            wear("workshirt", old ? indigo : glm::vec3(0.22f, 0.26f, 0.38f)), wear("worktrousers", drab), wear("tabi", {0.16f, 0.16f, 0.20f});
        else
            wear("tee", indigo), wear("jeans", drab), wear("trainers", {0.13f, 0.13f, 0.16f}), wear("bomber", indigo * 1.6f), c.wearsJacket = true;
        break;
    }
    case Role::NoodleRider:
        body({{"asian-male-young", 1.0f}}, 1.64f);
        c.shirt = white, c.pants = {0.24f, 0.24f, 0.27f};
        if (deck64)
            wear("workshirt", {0.93f, 0.92f, 0.88f}), wear("trousers", c.pants), wear("tabi", {0.20f, 0.20f, 0.23f});
        else
            wear("tee", white), wear("jeans", c.pants), wear("trainers", {0.22f, 0.21f, 0.21f});
        break;
    case Role::TouristMan: {
        body({{"caucasian-male-old", 0.55f}, {"caucasian-male-young", 0.45f}}, 1.80f);
        c.skin = {0.83f, 0.63f, 0.52f}, c.hair = {0.42f, 0.36f, 0.28f}, c.iris = {0.24f, 0.36f, 0.44f};
        const glm::vec3 jacket{0.52f, 0.47f, 0.36f}, tie{0.18f, 0.30f, 0.26f};
        man({0.92f, 0.91f, 0.86f}, {0.36f, 0.34f, 0.30f}, {0.30f, 0.17f, 0.09f}, &jacket, &tie, "fedora", {0.46f, 0.40f, 0.30f});
        break;
    }
    case Role::TouristLady: {
        body({{"caucasian-female-young", 1.0f}}, 1.68f);
        c.skin = {0.86f, 0.67f, 0.57f}, c.hair = {0.44f, 0.27f, 0.13f}, c.iris = {0.30f, 0.34f, 0.22f};
        const glm::vec3 coat{0.70f, 0.57f, 0.22f};
        woman({0.32f, 0.44f, 0.52f}, {}, {0.36f, 0.24f, 0.15f}, &coat, true);
        break;
    }
    case Role::DrunkOne: {
        body({{"asian-male-young", 0.55f}, {"caucasian-male-old", 0.45f}}, 1.63f);
        c.skin = {0.84f, 0.55f, 0.43f}; // four large bottles of beer
        const glm::vec3 suit{0.33f, 0.34f, 0.37f}, tie{0.40f, 0.14f, 0.12f};
        man(white, suit, black, &suit, &tie);
        break;
    }
    case Role::DrunkTwo: {
        body({{"asian-male-young", 0.9f}, {"caucasian-male-old", 0.1f}}, 1.69f);
        c.skin = {0.83f, 0.57f, 0.44f};
        const glm::vec3 suit{0.20f, 0.23f, 0.33f}, tie{0.24f, 0.34f, 0.46f};
        man(white, suit, black, nullptr, &tie); // his jacket is in the last bar
        break;
    }
    case Role::IvyNavy: {
        body({{"asian-male-young", 1.0f}}, 1.68f);
        const glm::vec3 blazer{0.13f, 0.17f, 0.30f}, tie{0.42f, 0.10f, 0.12f};
        man({0.94f, 0.94f, 0.92f}, {0.72f, 0.63f, 0.47f}, {0.24f, 0.11f, 0.07f}, &blazer, &tie);
        break;
    }
    case Role::IvyKhaki: {
        body({{"asian-male-young", 1.0f}}, 1.65f);
        const glm::vec3 jacket{0.62f, 0.53f, 0.38f};
        man({0.66f, 0.76f, 0.90f}, {0.24f, 0.25f, 0.27f}, {0.20f, 0.10f, 0.07f}, &jacket, nullptr);
        break;
    }
    case Role::IvyOlive: {
        body({{"asian-male-young", 1.0f}}, 1.71f);
        man({0.80f, 0.36f, 0.30f}, {0.90f, 0.88f, 0.82f}, {0.22f, 0.11f, 0.07f}, nullptr, nullptr);
        break;
    }
    case Role::IvyGirl:
        body({{"asian-female-young", 1.0f}}, 1.56f);
        woman({0.95f, 0.95f, 0.93f}, {0.21f, 0.25f, 0.38f}, {0.24f, 0.13f, 0.09f}, nullptr);
        break;
    case Role::Policeman: {
        body({{"asian-male-young", 0.8f}, {"caucasian-male-old", 0.2f}}, 1.71f);
        const glm::vec3 serge{0.17f, 0.20f, 0.30f}, tie{0.12f, 0.13f, 0.18f};
        man(white, serge, black, &serge, &tie, "cap", {1.0f, 1.0f, 1.0f});
        break;
    }
    default:
        body({{"asian-female-young", 0.95f}, {"caucasian-female-young", 0.05f}}, 1.59f);
        c.hairLength = 0.10f;
        woman({0.93f, 0.92f, 0.88f}, {0.52f, 0.18f, 0.17f}, {0.14f, 0.11f, 0.11f}, nullptr);
        break;
    }
    return c;
}

// --- Putting hands and feet where they belong ---------------------------------
glm::quat between(const glm::vec3& a, const glm::vec3& b)
{
    const glm::vec3 u = glm::normalize(a), v = glm::normalize(b);
    const float d = glm::dot(u, v);
    if (d < -0.9999f)
        return about(kPi, std::abs(u.x) < 0.9f ? X : Y);
    return glm::normalize(glm::quat(1.0f + d, glm::cross(u, v)));
}
// The middle joint of a limb from a to b, bent toward pole.
glm::vec3 middle(const glm::vec3& a, glm::vec3& b, float l1, float l2, const glm::vec3& pole)
{
    glm::vec3 to = b - a;
    const float d = std::clamp(glm::length(to), std::abs(l1 - l2) + 0.01f, (l1 + l2) * 0.998f);
    const glm::vec3 n = glm::normalize(to);
    b = a + n * d;
    const float x = (l1 * l1 - l2 * l2 + d * d) / (2.0f * d);
    glm::vec3 side = pole - n * glm::dot(pole, n);
    side = glm::length(side) > 1e-4f ? glm::normalize(side) : Y;
    return a + n * x + side * std::sqrt(std::max(l1 * l1 - x * x, 0.0f));
}
// A turn that points the hand's palm and fingers these ways (they're squared up to each other, the palm first).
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
struct Hands {
    const DetailRig* rig;
    DetailPose pose;
    float miss = 0.0f;
    // The hand closes on `point`, palm and fingers as given (world), the elbow toward `pole`. weight eases in.
    void reach(World& w, Side s, const glm::vec3& point, const glm::vec3& palm, const glm::vec3& fingers, const glm::vec3& pole, Grip grip, float weight = 1.0f)
    {
        const size_t up = s == Side::Left ? UpperArmL : UpperArmR, fore = s == Side::Left ? ForeArmL : ForeArmR;
        const HandPose shape = gripPose(grip, s, *rig);
        const float m = s == Side::Left ? 1.0f : -1.0f;
        const glm::vec3 mirror(m, 1, 1);
        const glm::vec3 socket = rig->offset[MiddleL1] * mirror * 0.85f + rig->spreadAxis * mirror * 0.022f;
        const glm::quat hand = handFacing(s, *rig, palm, fingers);
        const glm::vec3 toElbow = glm::conjugate(w[up].rotation) * (w[fore].position - w[up].position), toWrist = rig->offset[HandL] * mirror;
        glm::vec3 wrist = point - hand * socket;
        const glm::vec3 wanted = wrist;
        const glm::vec3 elbow = middle(w[up].position, wrist, glm::length(toElbow), glm::length(toWrist), pole);
        if (weight > 0.99f)
            miss = std::max(miss, glm::distance(wanted, wrist));
        glm::quat upper = between(w[up].rotation * toElbow, elbow - w[up].position) * w[up].rotation;
        glm::quat lower = between(upper * toWrist, wrist - elbow) * upper;
        // The forearm turns over with the hand: most of the twist, about its own length.
        const glm::vec3 axis = glm::normalize(toWrist);
        const glm::quat rel = glm::conjugate(lower) * hand;
        const float t = 2.0f * std::atan2(glm::dot(glm::vec3(rel.x, rel.y, rel.z), axis), rel.w);
        const float twist = wrapPi(t);
        lower = lower * about(twist * 0.62f, axis);
        upper = upper * about(std::clamp(twist * 0.18f, -0.5f, 0.5f), glm::normalize(toElbow));
        lower = glm::normalize(lower);
        const glm::vec3 shoulder = w[up].position;
        w[up].rotation = glm::normalize(glm::slerp(w[up].rotation, upper, weight));
        w[fore].position = shoulder + w[up].rotation * toElbow;
        w[fore].rotation = glm::normalize(glm::slerp(w[fore].rotation, lower, weight));
        HandPose h = shape;
        h.hand = glm::normalize(glm::conjugate(w[fore].rotation) * hand);
        HandPose& mine = pose.hand(s);
        blendHand(mine, h, weight);
    }
    BoneTransform socket(const World& w, Side s) const
    {
        std::array<BoneTransform, DetailCount> d;
        detailTransforms(w, pose, *rig, d);
        return gripSocket(d, s, *rig);
    }
};
// A foot, its ankle there, pointing so.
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

// Standing recordings drift until the weight hangs beside the feet: bring the body
// back over them and leave the feet where they are.
void balance(World& w, const HumanoidRig& rig, float weight)
{
    const glm::vec3 foot[2] = {w[FootL].position, w[FootR].position}, knee[2] = {w[ShinL].position, w[ShinR].position}, hip[2] = {w[ThighL].position, w[ThighR].position};
    const glm::quat sole[2] = {w[FootL].rotation, w[FootR].rotation};
    const glm::vec3 mid = (foot[0] + foot[1]) * 0.5f + w[Pelvis].rotation * Z * 0.045f; // over the arches
    glm::vec3 off = w[Chest].position - mid;
    const float tall = off.y;
    off.y = 0.0f;
    const float far = glm::length(off), spare = far - 0.03f;
    if (spare <= 0.0f || tall < 0.5f)
        return;
    const glm::quat q = about(-std::atan2(spare, tall) * weight, glm::normalize(glm::cross(Y, off)));
    for (BoneTransform& b : w) {
        b.position = mid + q * (b.position - mid);
        b.rotation = glm::normalize(q * b.rotation);
    }
    for (int i = 0; i < 2; ++i)
        plant(w, rig, i == 0, foot[i], sole[i], q * (knee[i] - (hip[i] + foot[i]) * 0.5f) + w[Pelvis].rotation * Z * 0.03f);
}

HumanoidPose poseOf(const Actor& a, float t)
{
    const Gait gait = gaitOf(a.role);
    sandbox::LocomotionState l;
    l.speed = a.speed;
    l.phase = a.phase;
    l.time = t;
    l.gait = gait;
    l.seed = steady(a.seed);
    HumanoidPose p = sandbox::locomotionPose(l);
    using sandbox::motion::Activity;
    const float standing = 1.0f - ease(a.speed / 0.5f);
    auto layer = [&](Activity k, float weight) {
        if (weight > 0.01f)
            sandbox::motion::layerActivity(k, t, a.seed, p, weight);
    };
    auto acts = [&](Act act, float k) {
        switch (act) {
        case Act::Talk: layer(Activity::Talk, k); break;
        case Act::Listen: layer(Activity::Listen, k * standing); break;
        case Act::Idle:
            if (ivy(a.role))
                layer(Activity::Wait, k * standing * 0.8f);
            break;
        case Act::Bow:
            p.local[Spine] = about(0.42f * k, X) * p.local[Spine];
            p.local[Chest] = about(0.20f * k, X) * p.local[Chest];
            p.local[Head] = about(0.20f * k, X) * p.local[Head];
            break;
        default: break;
        }
    };
    acts(a.last, 1.0f - ease(a.blend));
    acts(a.act, ease(a.blend));
    if (a.soaked > 0.01f && a.act != Act::Perform)
        sandbox::bundleUp(p, a.soaked * 0.7f, 0.0f, false);
    if (std::abs(a.lookYaw) + std::abs(a.lookPitch) > 0.01f)
        sandbox::motion::lookAt(p, std::clamp(a.lookYaw, -1.1f, 1.1f), a.lookPitch, 1.0f);
    return p;
}

// --- Things wrapped round the body -----------------------------------------------
// The outline of a cloud of points in a plane, with two more it has to pass through: a tight belt.
std::vector<glm::vec2> hullOf(std::vector<glm::vec2> p)
{
    std::sort(p.begin(), p.end(), [](const glm::vec2& a, const glm::vec2& b) { return a.x < b.x || (a.x == b.x && a.y < b.y); });
    std::vector<glm::vec2> h(p.size() * 2 + 2);
    size_t k = 0;
    auto turn = [](const glm::vec2& o, const glm::vec2& a, const glm::vec2& b) { return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x); };
    for (size_t i = 0; i < p.size(); ++i) {
        while (k >= 2 && turn(h[k - 2], h[k - 1], p[i]) <= 0)
            --k;
        h[k++] = p[i];
    }
    for (size_t i = p.size() - 1, lower = k + 1; i-- > 0;) {
        while (k >= lower && turn(h[k - 2], h[k - 1], p[i]) <= 0)
            --k;
        h[k++] = p[i];
    }
    h.resize(k > 1 ? k - 1 : k);
    return h;
}
} // namespace

void Actor::step(float dt, float metres, float mps)
{
    speed += (mps - speed) * std::min(1.0f, dt * 6.0f);
    phase += role == Role::NoodleRider ? metres / 1.9f * 1.0f : sandbox::strideAdvance(metres, speed, gaitOf(role), steady(seed));
    blend = std::min(1.0f, blend + dt * 2.4f);
    strike += dt;
}
void Actor::become(Act a)
{
    if (a == act)
        return;
    last = act;
    act = a;
    blend = 0.0f;
}

void Cast::registerTextures(redline::TextureLibrary& lib) { props::registerTextures(lib); }

bool Cast::load()
{
    m_bodies = std::vector<Body>(size_t(Role::Count));
    std::atomic<bool> good{true};
    auto build = [&](size_t i) {
        Body& b = m_bodies[i];
        float height = 1.7f;
        const CharacterLook look = lookOf(Role(i), height);
        b.rig = std::make_unique<HumanoidRig>(height, 22.0f * height * height);
        std::string error;
        redline::SkinnedMeshData lightHair;
        if (!sandbox::loadHumanBody(*b.rig, look, b.full, &error, &lightHair)) {
            redline::log::error("Street characters: " + error);
            good = false;
            return;
        }
        b.light = sandbox::simplifyBody(b.full, height, 0.045f);
        sandbox::appendSkinned(b.light, lightHair);
        dress(Role(i), b);
    };
    // The body files are cached by the first to read them: one of each shape first, then the rest together.
    std::vector<size_t> rest;
    std::set<std::string> seen;
    for (size_t i = 0; i < m_bodies.size(); ++i) {
        float height = 0.0f;
        bool fresh = false;
        for (const auto& [shape, share] : lookOf(Role(i), height).body)
            fresh = seen.insert(shape).second || fresh;
        if (fresh)
            build(i);
        else
            rest.push_back(i);
    }
    std::atomic<size_t> next{0};
    std::vector<std::thread> crew;
    for (unsigned k = 0; k < std::clamp(std::thread::hardware_concurrency(), 1u, 6u); ++k)
        crew.emplace_back([&] {
            for (size_t i; (i = next++) < rest.size();)
                build(rest[i]);
        });
    for (std::thread& t : crew)
        t.join();
    return good;
}

// Where the guitar hangs, in the chest's own space.
namespace {
constexpr float kNeckUp = 0.40f, kNeckOut = 0.16f;
glm::mat3 guitarTurn()
{
    // Strings to the player's left and up; the front ahead, tipped up a little.
    const glm::vec3 along = glm::normalize(glm::vec3(std::cos(kNeckUp) * std::cos(kNeckOut), std::sin(kNeckUp), std::cos(kNeckUp) * std::sin(kNeckOut)));
    glm::vec3 face = glm::normalize(Z - along * glm::dot(Z, along));
    face = glm::normalize(about(-0.10f, along) * face);
    return glm::mat3(along, face, glm::cross(along, face));
}
} // namespace

void Cast::dress(Role r, Body& b)
{
    // The body as it stands at rest, and which core bone each point mostly goes with.
    const float k = b.rig->scale();
    std::vector<int> main(b.full.weights.size());
    for (size_t i = 0; i < main.size(); ++i) {
        const auto& w = b.full.weights[i];
        size_t best = 0;
        for (size_t j = 1; j < 4; ++j)
            if (w.weight[j] > w.weight[best])
                best = j;
        main[i] = coreBoneOf(int(w.bone[best]));
    }
    // The mesh is stored as it was modelled: stand it on the rest skeleton first.
    std::vector<redline::Vertex> v = b.full.bindPose.vertices;
    for (size_t i = 0; i < v.size(); ++i) {
        const auto& w = b.full.weights[i];
        glm::vec3 p(0.0f), n(0.0f);
        float sum = 0.0f;
        for (size_t j = 0; j < 4; ++j) {
            const float share = float(w.weight[j]);
            const int core = coreBoneOf(int(w.bone[j]));
            const glm::mat4& in = b.full.inverseBind[size_t(core)];
            p += share * (b.rig->restJoint(core) + glm::vec3(in * glm::vec4(v[i].position, 1.0f)));
            n += share * (glm::mat3(in) * v[i].normal);
            sum += share;
        }
        v[i].position = p / std::max(sum, 1e-6f);
        v[i].normal = glm::length(n) > 1e-6f ? glm::normalize(n) : Y;
    }
    auto trunk = [&](size_t i) { return main[i] == Pelvis || main[i] == Spine || main[i] == Chest; };
    const glm::vec3 chest = b.rig->restJoint(Chest), head = b.rig->restJoint(Head);
    b.front = 0.0f;
    for (size_t i = 0; i < v.size(); ++i)
        if (trunk(i) && std::abs(v[i].position.x) < 0.17f && std::abs(v[i].position.y - (chest.y - 0.10f * k)) < 0.16f)
            b.front = std::max(b.front, v[i].position.z - chest.z);

    auto wear = [&](int bone, redline::MeshData&& m) {
        m.bounds = {};
        for (redline::Vertex& p : m.vertices) {
            p.position -= b.rig->restJoint(bone);
            m.bounds.include(p.position);
        }
        b.worn.push_back({bone, std::move(m), nullptr});
    };
    // A strap from one end to the other the long way round the body, in the plane through them and `over`.
    auto strap = [&](const glm::vec3& from, const glm::vec3& to, const glm::vec3& over, float width, const Skin& s) {
        const glm::vec3 n = glm::normalize(glm::cross(to - from, over - from)), u = glm::normalize(to - from), w = glm::cross(n, u);
        auto flat = [&](const glm::vec3& p) { return glm::vec2(glm::dot(p - from, u), glm::dot(p - from, w)); };
        std::vector<glm::vec2> cloud{flat(from), flat(to)};
        for (size_t i = 0; i < v.size(); ++i)
            if (trunk(i) && std::abs(glm::dot(v[i].position - from, n)) < width * 0.6f + 0.012f)
                cloud.push_back(flat(v[i].position + v[i].normal * 0.011f));
        const std::vector<glm::vec2> h = hullOf(cloud);
        size_t a = 0, z = 0;
        for (size_t i = 0; i < h.size(); ++i) {
            if (glm::distance(h[i], cloud[0]) < glm::distance(h[a], cloud[0])) a = i;
            if (glm::distance(h[i], cloud[1]) < glm::distance(h[z], cloud[1])) z = i;
        }
        std::vector<glm::vec2> way[2];
        for (size_t i = a; i != z; i = (i + 1) % h.size())
            way[0].push_back(h[i]);
        way[0].push_back(h[z]);
        for (size_t i = a; i != z; i = (i + h.size() - 1) % h.size())
            way[1].push_back(h[i]);
        way[1].push_back(h[z]);
        auto length = [](const std::vector<glm::vec2>& p) { float l = 0; for (size_t i = 1; i < p.size(); ++i) l += glm::distance(p[i - 1], p[i]); return l; };
        const std::vector<glm::vec2>& best = length(way[0]) > length(way[1]) ? way[0] : way[1];
        // Even steps, corners eased.
        std::vector<glm::vec3> line, across;
        const float total = length(best);
        const int steps = std::max(8, int(total / 0.022f));
        std::vector<glm::vec2> even;
        for (int i = 0; i <= steps; ++i) {
            float d = total * float(i) / float(steps);
            size_t j = 1;
            while (j + 1 < best.size() && d > glm::distance(best[j - 1], best[j]))
                d -= glm::distance(best[j - 1], best[j]), ++j;
            even.push_back(glm::mix(best[j - 1], best[j], std::clamp(d / std::max(glm::distance(best[j - 1], best[j]), 1e-5f), 0.0f, 1.0f)));
        }
        for (const glm::vec2& p : even) {
            line.push_back(from + u * p.x + w * p.y);
            across.push_back(n);
        }
        wear(Chest, props::ribbon(line, across, width, 0.003f, s));
    };
    if (r == Role::Guitarist) {
        const glm::mat3 g = guitarTurn();
        const glm::vec3 hole = chest + glm::vec3(-0.055f, -0.155f, b.front + props::kGuitarDepth + 0.022f);
        strap(hole + g * props::kGuitarTail, hole + g * props::kGuitarHeel, chest + glm::vec3(0.085f, 0.20f, -0.02f), 0.036f, cloth(look().leather, {0.20f, 0.11f, 0.06f}));
    }
    if (r == Role::TouristMan) {
        const glm::vec3 at = chest + glm::vec3(0, -0.085f, b.front + 0.012f);
        glm::vec3 l = props::kCameraLug;
        strap(at + glm::vec3(-l.x, l.y, l.z), at + l, head + glm::vec3(0, -0.055f, -0.10f), 0.011f, cloth(look().leather, {0.07f, 0.06f, 0.06f}));
    }

    // Round the head: how far it (hair and all) reaches in every direction.
    if (r == Role::FlowerSeller || r == Role::IvyScarf || r == Role::NoodleRider || r == Role::WatchClappers) {
        float top = 0.0f, faceFront = 0.0f;
        for (size_t i = 0; i < v.size(); ++i)
            if (main[i] == Head) {
                top = std::max(top, v[i].position.y);
                faceFront = std::max(faceFront, v[i].position.z);
            }
        const glm::vec3 mid = glm::vec3(0.0f, top - 0.105f * k, head.z + 0.018f);
        constexpr int U = 72, V = 40;
        std::vector<float> reach(size_t(U) * size_t(V + 1), 0.0f);
        auto cell = [&](int i, int j) -> float& { return reach[size_t(std::clamp(j, 0, V) * U + ((i % U) + U) % U)]; };
        for (size_t i = 0; i < v.size(); ++i) {
            if (main[i] != Head && !(main[i] == Chest && v[i].position.y > head.y - 0.02f && std::abs(v[i].position.x) < 0.07f))
                continue;
            const glm::vec3 d = v[i].position - mid;
            float l = glm::length(d);
            if (l < 1e-4f)
                continue;
            const float lat = std::asin(std::clamp(d.y / l, -1.0f, 1.0f)), lon = std::atan2(d.x, d.z);
            // Long hair hangs out below the cloth instead of filling it like a sack.
            if (std::abs(lon) > 1.0f)
                l = std::min(l, glm::mix(0.112f, 0.140f, glm::smoothstep(-0.75f, 0.1f, lat)) * k);
            const int a = int(std::floor((lon / kTau + 0.5f) * U)), e = int(std::lround((lat / kPi + 0.5f) * V));
            for (int y = -1; y <= 1; ++y)
                for (int x = -1; x <= 1; ++x)
                    cell(a + x, e + y) = std::max(cell(a + x, e + y), l);
        }
        for (int pass = 0; pass < 6; ++pass) { // cloth spans the hollows; never less than what's under it
            std::vector<float> was = reach;
            for (int j = 0; j <= V; ++j)
                for (int i = 0; i < U; ++i) {
                    float sum = 0.0f;
                    for (int y = -1; y <= 1; ++y)
                        for (int x = -1; x <= 1; ++x)
                            sum += was[size_t(std::clamp(j + y, 0, V) * U + ((i + x + U) % U))];
                    cell(i, j) = std::max(was[size_t(j * U + i)], sum / 9.0f);
                }
        }
        auto out = [&](float lon, float lat, float off) {
            const float x = (lon / kTau + 0.5f) * U - 0.5f, y = std::clamp((lat / kPi + 0.5f) * V, 0.0f, float(V));
            const int i = int(std::floor(x)), j = int(std::floor(y));
            const float fx = x - float(i), fy = y - float(j);
            const float l = glm::mix(glm::mix(cell(i, j), cell(i + 1, j), fx), glm::mix(cell(i, j + 1), cell(i + 1, j + 1), fx), fy);
            return mid + glm::vec3(std::sin(lon) * std::cos(lat), std::sin(lat), std::cos(lon) * std::cos(lat)) * (l + off);
        };
        Geo g;
        if (r == Role::NoodleRider || r == Role::WatchClappers) { // a towel twisted round the brow, knotted at the side
            const glm::vec3 white{0.80f, 0.79f, 0.74f}, blue{0.18f, 0.24f, 0.42f};
            std::vector<glm::vec3> ring;
            for (int i = 0; i < 60; ++i)
                ring.push_back(out(kTau * float(i) / 60.0f - kPi, 0.30f + 0.10f * std::cos(kTau * float(i) / 60.0f - kPi), 0.007f));
            for (int s = 0; s < 3; ++s) { // three plies
                std::vector<glm::vec3> ply;
                for (size_t i = 0; i < ring.size(); ++i) {
                    const glm::vec3 t = glm::normalize(ring[(i + 1) % 60] - ring[(i + 59) % 60]), o = glm::normalize(ring[i] - mid), w = glm::cross(t, o);
                    const float a = kTau * (float(i) / 60.0f * 7.0f + float(s) / 3.0f);
                    ply.push_back(ring[i] + (o * std::cos(a) + w * std::sin(a)) * 0.0062f);
                }
                g.bar(ply, 0.0082f, cloth(-1, s ? white : r == Role::NoodleRider ? blue : white * 0.92f), 8, true);
            }
            const glm::vec3 knot = out(-0.95f, 0.34f, 0.016f), away = glm::normalize(knot - mid);
            g.ellipsoid(knot, {0.014f, 0.012f, 0.014f}, white, redline::Material::Plain, 14, 10);
            for (float s : {-1.0f, 1.0f})
                g.bar({knot, knot + away * 0.014f + Y * (0.016f * s) - X * 0.004f, knot + away * 0.026f + Y * (0.036f * s) - X * 0.010f}, 0.0075f, cloth(-1, white), 8);
        } else { // a scarf folded to a triangle, over the hair and tied under the chin
            const glm::vec3 dye = r == Role::FlowerSeller ? glm::vec3(0.62f, 0.60f, 0.52f) : glm::vec3(0.62f, 0.12f, 0.12f), dot = r == Role::FlowerSeller ? glm::vec3(0.22f, 0.28f, 0.46f) : glm::vec3(0.86f, 0.84f, 0.78f);
            constexpr int N = 56, M = 26;
            // From the edge round the face back to the nape: each strip starts on the opening.
            auto spot = [&](int i, int j, float off) {
                const float a = glm::mix(-2.62f, 2.62f, float(i) / N); // round the face, chin to crown to chin
                const float back = float(j) / M;
                // The opening: an egg round the face; the back: the crown and nape.
                const glm::vec2 open{std::sin(a) * 1.02f, std::cos(a) * (std::cos(a) > 0 ? 0.62f : 0.86f) - 0.02f};
                const glm::vec3 d0 = glm::normalize(glm::vec3(std::sin(open.x) * std::cos(open.y), std::sin(open.y), std::cos(open.x) * std::cos(open.y)));
                const glm::vec3 d1 = glm::normalize(glm::vec3(std::sin(a) * 0.35f, std::cos(a) * 0.42f - 0.16f, -1.0f));
                const float t = back;
                const glm::vec3 up = glm::normalize(glm::vec3(std::sin(a), std::cos(a) + 0.05f, -0.15f));
                const glm::vec3 d = glm::normalize(d0 * (1 - t) * (1 - t) + up * 2.0f * t * (1 - t) + d1 * t * t);
                const float fold = 0.0022f * std::sin(a * 9.0f + back * 5.0f) * (1.0f - back) + 0.0015f;
                return out(std::atan2(d.x, d.z), std::asin(d.y), off + fold);
            };
            for (int j = 0; j < M; ++j)
                for (int i = 0; i < N; ++i) {
                    const bool band = j == 1 || j == 2; // a stripe inside the hem
                    const Skin s{band ? dot : dye, redline::Material::Plain, -1}, in{dye * 0.6f, redline::Material::Plain, -1};
                    const glm::vec3 a = spot(i, j, 0.008f), c = spot(i + 1, j, 0.008f), d = spot(i + 1, j + 1, 0.008f), e = spot(i, j + 1, 0.008f);
                    const bool turned = glm::dot(glm::cross(d - a, e - c), (a + d) * 0.5f - mid) < 0.0f;
                    turned ? g.face(e, d, c, a, s) : g.face(a, c, d, e, s);
                    if (j < 3) // its inside shows at the edge
                        turned ? g.face(a, c, d, e, in) : g.face(e, d, c, a, in);
                }
            // Smooth over the facets.
            {
                auto& m = g.data().vertices;
                std::vector<std::pair<std::array<int, 3>, size_t>> key;
                for (size_t i = 0; i < m.size(); ++i)
                    key.push_back({{int(std::lround(m[i].position.x * 5e4f)), int(std::lround(m[i].position.y * 5e4f)), int(std::lround(m[i].position.z * 5e4f))}, i});
                std::sort(key.begin(), key.end());
                std::vector<glm::vec3> normal(m.size());
                for (size_t i = 0; i < key.size();) {
                    size_t e = i;
                    while (e < key.size() && key[e].first == key[i].first)
                        ++e;
                    for (size_t p = i; p < e; ++p) {
                        glm::vec3 sum(0.0f);
                        for (size_t q = i; q < e; ++q)
                            if (glm::dot(m[key[q].second].normal, m[key[p].second].normal) > 0.2f)
                                sum += m[key[q].second].normal;
                        normal[key[p].second] = glm::length(sum) > 1e-5f ? glm::normalize(sum) : m[key[p].second].normal;
                    }
                    i = e;
                }
                for (size_t i = 0; i < m.size(); ++i)
                    m[i].normal = normal[i];
            }
            std::vector<glm::vec3> hem;
            for (int i = 0; i <= N; ++i)
                hem.push_back(spot(i, 0, 0.008f));
            g.bar(hem, 0.0032f, cloth(-1, dye * 0.9f), 6);
            const glm::vec3 chin = (spot(0, 0, 0.010f) + spot(N, 0, 0.010f)) * 0.5f + glm::vec3(0, -0.004f, 0.004f);
            for (int i : {0, N})
                g.bar({spot(i, 1, 0.009f), glm::mix(spot(i, 0, 0.010f), chin, 0.6f), chin}, 0.0085f, cloth(-1, dye), 8);
            g.ellipsoid(chin, {0.017f, 0.012f, 0.012f}, dye, redline::Material::Plain, 14, 10);
            for (float s : {-1.0f, 1.0f})
                g.append(props::ribbon({chin, chin + glm::vec3(s * 0.016f, -0.014f, 0.012f), chin + glm::vec3(s * 0.030f, -0.040f, 0.013f), chin + glm::vec3(s * 0.036f, -0.066f, 0.010f)},
                                       {glm::normalize(glm::vec3(1, s * 0.6f, 0)), glm::normalize(glm::vec3(1, s * 0.5f, 0)), X, X}, 0.026f, 0.0025f, cloth(-1, dye)),
                         glm::mat3(1.0f), glm::vec3(0.0f));
        }
        wear(Head, std::move(g.data()));
    }
}

void Cast::upload()
{
    for (Body& b : m_bodies) {
        b.fullMesh = std::make_unique<redline::Mesh>(redline::skinnedMeshData(b.full));
        b.lightMesh = std::make_unique<redline::Mesh>(redline::skinnedMeshData(b.light));
        for (Body::Worn& w : b.worn) {
            w.mesh = std::make_unique<redline::Mesh>(w.data);
            w.data = {};
        }
    }
    auto make = [&](Prop p, redline::MeshData&& d) { m_props[size_t(p)] = std::make_unique<redline::Mesh>(std::move(d)); };
    make(Guitar, props::guitar());
    make(Basket, props::flowerBasket(4));
    make(Flowers, props::flowers(3));
    make(Clapper, props::clapper());
    make(Lantern, props::lantern());
    make(Paper, props::lanternPaper());
    make(Pole, props::lanternPole());
    make(Trays, props::trays(9, 1));
    make(Fallen, props::fallenTrays(2));
    make(Frame, props::bicycleFrame());
    make(Fork, props::bicycleFork());
    make(Wheel, props::bicycleWheel());
    make(Cranks, props::bicycleCranks());
    make(Pedal, props::bicyclePedal());
    make(BagA, props::paperBag(1));
    make(BagB, props::paperBag(6));
    make(Sushi, props::sushiBox());
    make(Camera, props::camera());
    make(Map, props::map());
    for (int k = 0; k < 4; ++k)
        make(Prop(UmbrellaA + k), props::umbrella(k));
    for (int k = 0; k < 4; ++k) {
        make(Prop(TurnedA + k), blownUmbrella(k, 1));
        make(Prop(BrokenA + k), blownUmbrella(k, 2));
    }
    make(Dish, props::catDish());
}

float Cast::worstMiss() const
{
    const float m = m_miss;
    m_miss = 0.0f;
    return m;
}
void Cast::dish(const Stage& s, const glm::vec3& at) const { s.put(m_props[Dish].get(), at); }

namespace {
void putBicycle(const Stage& s, const std::array<const redline::Mesh*, 5>& m, const glm::vec3& at, const glm::mat3& turn, float steer, float roll, float crank)
{
    using B = props::Bicycle;
    const auto [frame, fork, wheel, cranks, pedal] = m;
    s.put(frame, at, turn);
    const glm::mat3 round = glm::mat3_cast(about(roll, X)), steered = glm::mat3_cast(about(steer, B::steerAxis())), pedalling = glm::mat3_cast(about(crank, X));
    s.put(fork, at + turn * (B::head - steered * B::head), turn * steered);
    s.put(wheel, at + turn * glm::vec3(0, B::wheel, B::rear), turn * round);
    s.put(wheel, at + turn * (B::head + steered * (glm::vec3(0, B::wheel, B::front) - B::head)), turn * steered * round);
    const glm::vec3 bracket{0, B::bracket, 0};
    s.put(cranks, at + turn * bracket, turn * pedalling);
    for (float side : {1.0f, -1.0f})
        s.put(pedal, at + turn * (bracket + pedalling * glm::vec3(side * B::pedalOut, side * B::crank, 0)), turn);
}
} // namespace

void Cast::spill(const Stage& s, const glm::vec3& at, float yaw) const { s.put(m_props[Fallen].get(), at, yawed(yaw)); }

void Cast::draw(const Stage& s, const Actor& a, const glm::vec3& eye, float seconds, float night, float close) const
{
    using B = props::Bicycle;
    const Body& b = m_bodies[size_t(a.role)];
    const HumanoidRig& rig = *b.rig;
    const float t = seconds + float(a.seed % 97) * 1.37f, k = rig.scale();
    const bool near = glm::distance(s.world(a.at + glm::vec3(0, 1, 0)), eye) < close;
    HumanoidPose pose = poseOf(a, t);
    World w;
    const glm::quat facing = about(a.yaw, Y);
    const glm::mat3 turn = glm::mat3_cast(facing);
    const DetailRig& hand = b.full.detailRig ? *b.full.detailRig : defaultDetailRig();
    Hands h{&hand, {}, 0.0f};
    h.pose.left = gripPose(Grip::Relaxed, Side::Left, hand);
    h.pose.right = gripPose(Grip::Relaxed, Side::Right, hand);
    auto away = [&](const glm::vec3& v) { return turn * v; };              // the body's directions, in the stage's
    auto from = [&](const glm::vec3& v) { return a.at + turn * (v * k); }; // a spot by the feet, for a person of 1.78 m
    const float k1 = ease(a.blend);
    auto share = [&](Act x) { return a.act == x ? (a.last == x ? 1.0f : k1) : a.last == x ? 1.0f - k1 : 0.0f; };
    float crank = 0.0f;
    const bool riding = a.role == Role::NoodleRider;
    glm::quat bike = facing;
    if (riding) {
        // Upright on the saddle, a hand on the bars, the other holding up his supper trade.
        crank = a.phase * kTau;
        bike = facing * about(-a.lean, Z);
        pose = HumanoidPose{};
        pose.local[Pelvis] = about(0.06f, X) * about(-0.035f * std::cos(crank), Z);
        pose.local[Spine] = about(0.09f + 0.01f * std::sin(t * 1.9f), X) * about(0.03f * std::cos(crank), Z);
        pose.local[Chest] = about(0.02f, X) * about(a.empty ? 0.0f : 0.05f, Z);
        pose.local[Head] = about(-0.10f, X);
        sandbox::motion::lookAt(pose, std::clamp(a.lookYaw + a.steer, -1.0f, 1.0f), a.lookPitch, 1.0f);
        const glm::vec3 seat = B::saddle + glm::vec3(0, 0.082f * k + 0.015f, 0.005f);
        const glm::vec3 pelvis = rig.restJoint(Pelvis);
        rig.poseToWorld(pose, a.at + bike * (seat - pelvis), bike, w);
        for (bool left : {true, false}) {
            const float side = left ? 1.0f : -1.0f;
            const glm::vec3 pedal = glm::vec3(0, B::bracket, 0) + about(crank, X) * glm::vec3(side * B::pedalOut, side * B::crank, 0);
            const float tip = 0.16f + 0.16f * std::sin(crank + (left ? 0.0f : kPi) + 0.6f);
            const glm::quat foot = about(tip, X);
            const glm::vec3 ankle = pedal + glm::vec3(0, 0.0125f, 0) + foot * glm::vec3(0.0f, 0.070f * k + 0.018f, -0.125f * k);
            plant(w, rig, left, a.at + bike * ankle, bike * foot, bike * glm::vec3(side * 0.10f, 0.25f, 1.0f));
        }
        const glm::vec3 grip = B::head + about(a.steer, B::steerAxis()) * (B::grip - B::head);
        h.reach(w, Side::Left, a.at + bike * grip, bike * glm::vec3(0, -1, 0.15f), bike * glm::vec3(0.25f, -0.1f, 1.0f), bike * glm::vec3(0.8f, -0.5f, -0.4f), Grip::Handle);
        if (a.empty) {
            const glm::vec3 g2 = B::head + about(a.steer, B::steerAxis()) * (B::grip * glm::vec3(-1, 1, 1) - B::head);
            h.reach(w, Side::Right, a.at + bike * g2, bike * glm::vec3(0, -1, 0.15f), bike * glm::vec3(-0.25f, -0.1f, 1.0f), bike * glm::vec3(-0.8f, -0.5f, -0.4f), Grip::Handle);
        }
    } else {
        rig.poseToWorld(pose, a.at, facing, w);
        if (const float still = 1.0f - ease(a.speed / 0.5f); still > 0.01f && a.act != Act::Bow && a.last != Act::Bow)
            balance(w, rig, still);
    }

    // --- What they hold ---
    struct Held { Prop prop; glm::vec3 at; glm::mat3 turn; glm::vec4 params{0.0f}; };
    std::vector<Held> held;
    auto put = [&](Prop p, const glm::vec3& at, const glm::mat3& r) { held.push_back({p, at, r, glm::vec4(0.0f)}); };
    const float sway = std::sin(a.phase) * 0.10f * ease(a.speed / 1.2f) + 0.02f * std::sin(t * 1.3f);
    // Carried hanging from a hand at the side: the arm hangs a little clear so nothing brushes the leg.
    auto carry = [&](Side side, float clear, float forward) {
        const float m = side == Side::Left ? 1.0f : -1.0f;
        const size_t up = side == Side::Left ? UpperArmL : UpperArmR;
        const float swing = std::sin(a.phase + (m > 0 ? 0.0f : kPi)) * 0.10f * ease(a.speed / 1.2f);
        const glm::vec3 hang = glm::normalize(away({m * clear, -1.0f, forward + swing}));
        const float arm = 0.259f * k + glm::length(hand.offset[HandL]);
        h.reach(w, side, w[up].position + hang * (arm * 0.975f + 0.095f * k), away({-m, 0.0f, 0.12f}), away({m * 0.10f, -1, 0.05f}), away({m * 0.35f, 0, -1}), Grip::Fist);
        return h.socket(w, side).position;
    };
    // Closed round a shaft that points past the thumb, palm this way: where the fingers lie.
    auto grasp = [](Side side, const glm::vec3& shaft, const glm::vec3& palm) { return glm::cross(shaft, palm) * (side == Side::Left ? 1.0f : -1.0f); };
    auto umbrella = [&](Side side) {
        // At chest height before the shoulder, the shaft straight up past the head.
        const float m = side == Side::Left ? 1.0f : -1.0f;
        const glm::vec3 up = a.shaft != glm::vec3(0.0f) ? glm::normalize(a.shaft) : glm::normalize(glm::vec3(0, 1, 0) + away({0, 0, 0.10f + 0.05f * a.speed}));
        h.reach(w, side, from({m * 0.20f, 1.16f + 0.006f * std::sin(t * 5.5f) * ease(a.speed), 0.25f}), away({-m, 0, 0.35f}), grasp(side, up, away({-m, 0, 0.35f})), away({m * 0.4f, -1, -0.3f}), Grip::Handle);
        const glm::vec3 ahead = away(Z), across = glm::normalize(glm::cross(up, ahead));
        put(Prop((a.brolly == 1 ? TurnedA : a.brolly == 2 ? BrokenA : UmbrellaA) + umbrellaKind(a)), h.socket(w, side).position, glm::mat3(across, up, glm::cross(across, up)));
    };

    switch (a.role) {
    case Role::Guitarist: {
        const glm::mat3 ribs = glm::mat3_cast(w[Chest].rotation), g = ribs * guitarTurn();
        const glm::vec3 hole = w[Chest].position + ribs * glm::vec3(-0.055f, -0.155f, b.front + props::kGuitarDepth + 0.022f);
        put(Guitar, hole, g);
        const float play = share(Act::Perform);
        // Fretting: the hand moves between chords.
        const float chord = std::floor(t * 0.62f), slide = ease((t * 0.62f - chord) * 7.0f);
        auto fret = [&](float c) { return 0.375f + 0.045f * std::sin(c * 2.4f) + 0.02f * std::sin(c * 5.1f); };
        const float along = glm::mix(0.40f, glm::mix(fret(chord - 1.0f), fret(chord), slide), play);
        const glm::vec3 neck = hole + g * glm::vec3(along, -0.012f, 0.004f);
        h.reach(w, Side::Left, neck, g * glm::normalize(glm::vec3(0.0f, 0.25f, -1.0f)), g * glm::normalize(glm::vec3(-0.18f, 1.0f, 0.25f)), away({0.55f, -1, 0.05f}), Grip::Cup);
        if (a.act == Act::Offer || a.last == Act::Offer) { // a hand out for the coin
            const float o = share(Act::Offer);
            h.reach(w, Side::Right, from({-0.40f, 1.13f, 0.33f}), away({0.15f, 1, -0.1f}), away({-0.25f, 0.05f, 1}), away({-0.5f, -1, -0.5f}), Grip::Cup, o);
        } else {
            // Strumming: down on the beat, up between; from the forearm, over the top of the body.
            const float beat = t * 2.35f * kTau * 0.5f, stroke = std::sin(beat) * 0.046f * play;
            const glm::vec3 at = hole + g * glm::vec3(-0.035f, 0.034f, -0.012f + stroke);
            h.reach(w, Side::Right, at, g * glm::vec3(0.10f, -1.0f, 0.0f), g * glm::vec3(0.52f, 0.05f, 0.85f), away({-1.0f, 0.10f, 0.35f}), Grip::Pinch);
        }
        break;
    }
    case Role::FlowerSeller: {
        const glm::vec3 grip = carry(Side::Left, 0.42f, 0.06f);
        put(Basket, grip, turn * glm::mat3_cast(about(sway * 0.35f, X)));
        const float o = share(Act::Offer);
        if (a.umbrella && a.act != Act::Offer)
            umbrella(Side::Right);
        else {
            const glm::vec3 low = from({-0.16f, 1.03f, 0.24f}), out = from({-0.12f, 1.16f, 0.44f});
            const glm::vec3 up = glm::normalize(away({0.0f, 1.0f, glm::mix(0.12f, 0.45f, o)}));
            const glm::vec3 palm = away({1, 0, -0.2f});
            h.reach(w, Side::Right, glm::mix(low, out, o), palm, grasp(Side::Right, up, palm), away({-0.5f, -1, -0.25f}), Grip::Handle);
            const glm::vec3 side = glm::normalize(glm::cross(up, away(Z)));
            put(Flowers, h.socket(w, Side::Right).position, glm::mat3(side, up, glm::cross(side, up)));
        }
        break;
    }
    case Role::WatchClappers: {
        // Held out before the chest and struck twice: kan, kan.
        const float since = a.strike;
        const float perform = share(Act::Perform);
        float open = 0.35f;
        const float one = kStrikes[0], two = kStrikes[1]; // apart, together; apart, together
        if (since < one)
            open = glm::mix(0.35f, 1.0f, ease(since / (one - 0.08f))) * (1.0f - ease((since - one + 0.08f) / 0.08f));
        else if (since < two)
            open = 0.8f * ease((since - one) / (two - one - 0.1f)) * (1.0f - ease((since - two + 0.08f) / 0.08f));
        else
            open = std::min(0.35f, (since - two) * 0.5f);
        const float gap = 0.0205f + 0.085f * open;
        const float high = glm::mix(1.06f, 1.24f, perform);
        for (float m : {1.0f, -1.0f}) {
            const glm::vec3 up = glm::normalize(away({m * -0.10f, 1.0f, 0.30f}));
            const glm::vec3 palm = away({-m, 0, 0.0f});
            const Side side = m > 0 ? Side::Left : Side::Right;
            h.reach(w, side, from({m * gap, high, 0.36f}), palm, grasp(side, up, palm), away({m, -0.8f, -0.1f}), Grip::Handle);
            const glm::vec3 x = glm::normalize(away({m, 0, 0}) - up * glm::dot(away({m, 0, 0}), up));
            put(Clapper, h.socket(w, side).position, glm::mat3(x, up, glm::cross(x, up)));
        }
        break;
    }
    case Role::WatchLantern: {
        const glm::vec3 pole = glm::normalize(away({-0.10f, 0.14f, 1.0f}));
        const glm::vec3 palm = away({1, 0, 0});
        h.reach(w, Side::Right, from({-0.23f, 0.98f, 0.27f}), palm, grasp(Side::Right, pole, palm), away({-0.6f, -0.6f, -0.8f}), Grip::Handle);
        const glm::vec3 side = glm::normalize(glm::cross(Y, pole)), up = glm::cross(pole, side);
        const glm::mat3 r(side, up, pole);
        const glm::vec3 at = h.socket(w, Side::Right).position, hook = at + r * props::kPoleTip;
        put(Pole, at, r);
        const glm::mat3 hang = turn * glm::mat3_cast(about(sway * 0.8f, X) * about(0.06f * std::sin(t * 1.9f), Z));
        put(Lantern, hook, hang);
        put(Paper, hook, hang);
        const glm::vec3 flame = hook + hang * glm::vec3(0, -props::kLanternMiddle, 0);
        const float flicker = 0.92f + 0.05f * std::sin(t * 9.0f) + 0.03f * std::sin(t * 23.0f);
        if (night > 0.05f)
            s.lamp(flame, glm::vec3(2.6f, 1.35f, 0.55f) * (flicker * night), 5.5f);
        if (a.umbrella)
            umbrella(Side::Left);
        break;
    }
    case Role::NoodleRider: {
        const glm::mat3 bk = glm::mat3_cast(bike);
        if (!a.empty) {
            // The board rides on the shoulder and a flat hand, and stays level whatever the bicycle does.
            const glm::vec3 shoulder = w[UpperArmR].position;
            const float wobble = 0.018f * std::sin(t * 1.7f) + a.lean * 0.30f;
            const glm::mat3 level = turn * glm::mat3_cast(about(-wobble, Z) * about(0.014f * std::sin(t * 2.3f), X));
            const glm::vec3 board = shoulder + away({-0.075f, 0.066f * k + 0.006f, 0.03f});
            h.reach(w, Side::Right, board + level * glm::vec3(-0.030f, -0.003f, 0.150f), level * glm::vec3(0, 1, 0), level * glm::vec3(-0.30f, 0, 1.0f), away({-0.75f, -1, 0.25f}), Grip::Flat);
            put(Trays, board, level);
        }
        putBicycle(s, {m_props[Frame].get(), m_props[Fork].get(), m_props[Wheel].get(), m_props[Cranks].get(), m_props[Pedal].get()}, a.at, bk, a.steer, a.phase * 1.9f / B::wheel, crank);
        if (night > 0.05f) {
            const glm::vec3 lamp = a.at + bk * (B::lamp + glm::vec3(0, 0, 0.05f));
            s.spot(lamp, bk * glm::vec3(0, -0.10f, 1), glm::vec3(5.0f, 4.0f, 2.6f) * night, 13.0f, 0.42f, 0.16f);
        }
        break;
    }
    case Role::TouristMan: {
        const glm::mat3 ribs = glm::mat3_cast(w[Chest].rotation);
        put(Camera, w[Chest].position + ribs * glm::vec3(0, -0.085f, b.front + 0.012f), ribs);
        if (a.umbrella)
            umbrella(Side::Right);
        else if (a.act == Act::Look || a.act == Act::Talk || a.act == Act::Idle || a.act == Act::Listen) {
            // The map, both hands, tipped back to read by.
            const glm::mat3 tip = turn * glm::mat3_cast(about(0.42f, X));
            const glm::vec3 foot = from({0.0f, 1.05f, 0.36f});
            for (float m : {1.0f, -1.0f})
                h.reach(w, m > 0 ? Side::Left : Side::Right, foot + tip * glm::vec3(m * (props::kMapSize.x * 0.5f - 0.006f), 0.075f, -0.058f), tip * glm::vec3(-m, 0, 0.1f), // the edge lies in the palm, fingers behind it
                        grasp(m > 0 ? Side::Left : Side::Right, tip * glm::normalize(glm::vec3(0, 1, -0.35f)), tip * glm::vec3(-m, 0, 0.1f)), away({m, -0.7f, -0.3f}), Grip::Pinch);
            put(Map, foot, tip);
        }
        break;
    }
    case Role::TouristLady:
        if (a.umbrella)
            umbrella(Side::Left);
        break;
    case Role::DrunkOne: {
        if (!a.empty) {
            const glm::vec3 grip = carry(Side::Right, 0.27f, 0.08f);
            put(Sushi, grip - glm::vec3(0, 0.012f, 0), turn * glm::mat3_cast(about(sway * 1.6f, X) * about(0.12f * std::sin(t * 1.1f), Z)));
        }
        if (a.act == Act::Perform || a.last == Act::Perform) { // conducting himself
            const float o = share(Act::Perform);
            h.reach(w, Side::Left, from({0.26f + 0.10f * std::sin(t * 1.9f), 1.38f + 0.10f * std::sin(t * 3.8f), 0.36f}), away({-0.4f, -0.3f, 1}), away({0.1f, 1, 0.2f}), away({0.8f, -0.8f, -0.2f}), Grip::Relaxed, o);
        }
        break;
    }
    case Role::DrunkTwo:
        if (a.act == Act::Perform || a.last == Act::Perform) {
            const float o = share(Act::Perform);
            h.reach(w, Side::Right, from({-0.24f - 0.08f * std::sin(t * 1.9f), 1.44f + 0.08f * std::sin(t * 3.8f), 0.34f}), away({0.4f, -0.2f, 1}), away({-0.1f, 1, 0.2f}), away({-0.8f, -0.8f, -0.2f}), Grip::Fist, o);
        }
        break;
    case Role::IvyNavy:
    case Role::IvyOlive:
    case Role::IvyGirl:
    case Role::IvyKhaki: { // the school uniform, in a bag
        const Side side = a.role == Role::IvyOlive ? Side::Right : Side::Left;
        const glm::vec3 grip = carry(side, 0.26f, 0.04f);
        put(a.seed % 2 ? BagA : BagB, grip, turn * glm::mat3_cast(about(kPi * 0.5f, Y) * about(sway * 0.4f, Z)));
        if (a.umbrella)
            umbrella(side == Side::Left ? Side::Right : Side::Left);
        break;
    }
    default:
        if (a.umbrella)
            umbrella(Side::Right);
        break;
    }
    if (a.act == Act::Point || a.last == Act::Point) {
        const float o = share(Act::Point);
        const Side side = a.role == Role::IvyOlive || a.role == Role::DrunkOne ? Side::Left : Side::Right;
        const float m = side == Side::Left ? 1.0f : -1.0f;
        const glm::vec3 dir = away(glm::normalize(glm::vec3(m * 0.35f, 0.06f, 1.0f)));
        h.reach(w, side, w[side == Side::Left ? UpperArmL : UpperArmR].position + dir * (0.56f * k), away({0, -1, 0}), dir, away({m * 0.4f, -1, 0}), Grip::Point, o);
    }
    if (a.act == Act::Cower || a.last == Act::Cower) {
        const float o = share(Act::Cower);
        if (a.role == Role::DrunkTwo || a.role == Role::TouristLady || a.role == Role::IvyScarf)
            for (float m : {1.0f, -1.0f}) // hands up over the head
                h.reach(w, m > 0 ? Side::Left : Side::Right, w[Head].position + away({m * 0.10f, 0.20f * k, 0.12f}), away({-m * 0.2f, -1, -0.2f}), away({-m, 0.1f, 0.1f}), away({m, -0.3f, 0.6f}), Grip::Flat, o);
    }
    m_miss = std::max(m_miss, h.miss);

    // --- Draw them ---
    const glm::vec3 anchor = w[Pelvis].position;
    const glm::mat4 roll(s.turn);
    m_bones.assign(BoneCount, glm::mat4(1.0f));
    for (size_t i = 0; i < size_t(BoneCount); ++i)
        m_bones[i] = roll * glm::translate(glm::mat4(1.0f), w[i].position - anchor) * glm::mat4_cast(w[i].rotation);
    const redline::SkinnedMeshData& skin = near ? b.full : b.light;
    sandbox::restHair(skin, m_bones, &h.pose);
    redline::MeshInstance i;
    i.mesh = near ? b.fullMesh.get() : b.lightMesh.get();
    i.position = s.world(anchor);
    i.bones = redline::appendBonePalette(skin, m_bones, *s.bones);
    i.bounds = redline::poseBounds(m_bones, i.position, 0.45f);
    if (near && b.light.inverseBind.size() == skin.inverseBind.size())
        i.shadowMesh = b.lightMesh.get();
    s.out->push_back(i);
    // Past 40 m a strap or a paper bag is under a pixel; what shows is what is big, or lit.
    const bool small = glm::distance(i.position, eye) < 40.0f;
    for (const Body::Worn& x : b.worn)
        if (small)
            s.put(x.mesh.get(), w[size_t(x.bone)].position, glm::mat3_cast(w[size_t(x.bone)].rotation));
    auto big = [](Prop p) { return (p >= Trays && p <= Cranks) || p == Paper || p == Guitar || (p >= UmbrellaA && p <= UmbrellaD); };
    for (const Held& x : held)
        if (small || big(x.prop))
            s.put(m_props[x.prop].get(), x.at, x.turn, x.params);
}

} // namespace deck::tokyo
