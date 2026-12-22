#include "People.h"

#include "tokyo/Brolly.h"
#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtx/quaternion.hpp>

#include "Geo.h"
#include "Look.h"

#include "Core.h"

#include "CharacterMeshes.h"
#include "HairSim.h"
#include "HumanDetail.h"

#include <redline/Log.h>

#include <algorithm>
#include <atomic>
#include <set>
#include <thread>

namespace deck {
using namespace redline::physics;
using sandbox::CharacterLook;

namespace {
glm::quat about(float a, const glm::vec3& axis) { return glm::angleAxis(a, axis); }
constexpr glm::vec3 X{1, 0, 0}, Y{0, 1, 0}, Z{0, 0, 1};

CharacterLook lookOf(Dress d, float& height)
{
    CharacterLook c;
    const bool lady = d == Dress::CroupierLady || d == Dress::LadyWine || d == Dress::LadyTeal || d == Dress::LadyIvory || d == Dress::OfficeLady || d == Dress::LadyCoat;
    const bool western = d == Dress::Barman || d == Dress::SuitGrey || d == Dress::SuitBrown || d == Dress::DinnerJacket || d == Dress::LadyTeal || d == Dress::Croupier || d == Dress::Guard;
    const bool old = d == Dress::SuitOld || d == Dress::OldMan || d == Dress::MatOld;
    c.body = lady ? std::vector<std::pair<std::string, float>>{{western ? "caucasian-female-young" : "asian-female-young", 1.0f}}
                  : old ? std::vector<std::pair<std::string, float>>{{"asian-male-young", 0.45f}, {"caucasian-male-old", 0.55f}}
                        : std::vector<std::pair<std::string, float>>{{western ? "caucasian-male-young" : "asian-male-young", 1.0f}};
    c.female = lady;
    c.stubble = d == Dress::Labourer || d == Dress::MatWork || d == Dress::MatBare;
    c.skin = western ? glm::vec3(0.82f, 0.63f, 0.51f) : lady ? glm::vec3(0.87f, 0.70f, 0.56f) : glm::vec3(0.80f, 0.62f, 0.47f);
    c.hair = old ? glm::vec3(0.42f, 0.41f, 0.40f) : western && d != Dress::Croupier ? glm::vec3(0.26f, 0.17f, 0.10f) : glm::vec3(0.045f, 0.040f, 0.038f);
    c.hairLength = lady ? 0.45f : 0.0f; // set waves to the jaw; men short and oiled
    height = lady ? (western ? 1.65f : 1.57f) : western ? 1.77f : old ? 1.60f : 1.66f;
    // Everything they wear is the 1964 wardrobe's (docs/WARDROBE.md). The dyes are
    // sRGB and multiply a light cloth, so they are the colours you see.
    c.denim = c.shortSleeves = c.shorts = c.wearsJacket = false;
    c.coatLength = 0.0f;
    c.wardrobe = "deck64";
    using Dye = glm::vec3;
    static constexpr Dye kPlain{1.0f}, kInk{0.10f, 0.10f, 0.11f}, kBlack{0.14f, 0.14f, 0.15f}, kLeather{0.09f, 0.08f, 0.08f}, kTan{0.16f, 0.11f, 0.08f};
    auto wear = [&](const char* garment, Dye dye = kPlain) {
        c.outfit.push_back(garment);
        c.outfitTint.push_back(dye);
    };
    auto suit = [&](Dye cloth, Dye tie, Dye shoes = kLeather) {
        wear("shirt");
        wear("tie", tie);
        wear("trousers", cloth);
        wear("jacket", cloth);
        wear("shoes", shoes);
    };
    auto evening = [&](Dye dress, Dye shoes) {
        wear("dress", dress);
        wear("pumps", shoes);
    };
    switch (d) {
    case Dress::Croupier: wear("shirt"), wear("bowtie", kInk), wear("trousers", kBlack), wear("waistcoat", {0.36f, 0.09f, 0.12f}), wear("shoes", kLeather); break;
    case Dress::CroupierLady: wear("blouse"), wear("skirt", kBlack), wear("pumps", kInk); break;
    case Dress::Barman: wear("shirt"), wear("bowtie", kInk), wear("trousers", kBlack), wear("barman"), wear("shoes", kLeather); break;
    case Dress::Guard: suit({0.20f, 0.22f, 0.29f}, kInk); break;
    case Dress::SuitGrey: suit({0.42f, 0.42f, 0.44f}, {0.42f, 0.12f, 0.14f}); break;
    case Dress::SuitNavy: suit({0.18f, 0.22f, 0.34f}, {0.55f, 0.45f, 0.25f}); break;
    case Dress::SuitBrown: suit({0.43f, 0.33f, 0.25f}, {0.24f, 0.32f, 0.24f}, kTan); break;
    case Dress::SuitOld: suit({0.27f, 0.27f, 0.28f}, {0.34f, 0.34f, 0.38f}); break;
    case Dress::DinnerJacket: wear("shirt"), wear("bowtie", kInk), wear("trousers", kBlack), wear("jacket", {0.93f, 0.90f, 0.82f}), wear("shoes", kLeather); break;
    case Dress::LadyWine: evening({0.44f, 0.09f, 0.14f}, {0.30f, 0.07f, 0.09f}); break;
    case Dress::LadyTeal: evening({0.10f, 0.46f, 0.48f}, kInk); break;
    case Dress::LadyIvory: evening({0.88f, 0.84f, 0.74f}, {0.60f, 0.52f, 0.42f}); break;
    case Dress::Salaryman: suit({0.33f, 0.34f, 0.38f}, {0.20f, 0.26f, 0.40f}); break;
    case Dress::SalarymanCoat: suit({0.33f, 0.34f, 0.38f}, {0.20f, 0.26f, 0.40f}, kTan), wear("raincoat", {0.80f, 0.70f, 0.52f}), wear("fedora", {0.36f, 0.30f, 0.25f}); break;
    case Dress::Officer: suit({0.17f, 0.20f, 0.30f}, {0.12f, 0.13f, 0.18f}), wear("cap"); break;
    case Dress::Labourer: wear("workshirt", {0.86f, 0.80f, 0.66f}), wear("worktrousers", {0.42f, 0.40f, 0.33f}), wear("tabi", {0.22f, 0.22f, 0.25f}); break;
    case Dress::OldMan: suit({0.36f, 0.34f, 0.32f}, {0.30f, 0.24f, 0.22f}), wear("raincoat", {0.40f, 0.41f, 0.43f}), wear("fedora", {0.26f, 0.26f, 0.27f}); break;
    case Dress::OfficeLady: wear("blouse"), wear("skirt", {0.24f, 0.28f, 0.42f}), wear("pumps", {0.14f, 0.11f, 0.11f}); break;
    case Dress::LadyCoat: evening({0.62f, 0.57f, 0.50f}, kInk), wear("raincoat_w", {0.72f, 0.20f, 0.18f}); break;
    case Dress::Student: wear("trousers", {0.13f, 0.13f, 0.14f}), wear("student"), wear("shoes", kLeather); break;
    // On the mats: shoes stay at the step.
    case Dress::MatBare: wear("trousers", kBlack); break; // stripped to the waist, so nobody can say he hides dice
    case Dress::MatShirt: wear("workshirt", {0.56f, 0.48f, 0.40f}), wear("trousers", {0.40f, 0.38f, 0.35f}); break;
    case Dress::MatWork: wear("workshirt", {0.36f, 0.42f, 0.56f}), wear("worktrousers", {0.46f, 0.43f, 0.36f}); break;
    case Dress::MatSuit: suit({0.20f, 0.22f, 0.30f}, {0.38f, 0.12f, 0.12f}); break;
    case Dress::MatGrey: suit({0.44f, 0.43f, 0.42f}, {0.22f, 0.24f, 0.30f}); break;
    case Dress::MatOld: suit({0.40f, 0.34f, 0.27f}, {0.26f, 0.20f, 0.18f}); break;
    default: break;
    }
    if (d >= Dress::MatShirt && c.outfit.back() == "shoes") {
        c.outfit.pop_back();
        c.outfitTint.pop_back();
    }
    return c;
}

// An arm put to a bar: the hand closes round `at`, the elbow hangs, and the
// forearm turns over with the hand. Gives back the wrist's own bend.
glm::quat takeHold(std::array<BoneTransform, BoneCount>& w, const redline::anim::DetailRig& rig, bool left, const glm::vec3& at, const glm::vec3& palm, const glm::vec3& fingers)
{
    using namespace redline::anim;
    const size_t up = left ? UpperArmL : UpperArmR, fore = left ? ForeArmL : ForeArmR;
    const glm::vec3 mirror(left ? 1.0f : -1.0f, 1, 1), across = glm::normalize(rig.spreadAxis * mirror);
    auto frame = [](const glm::vec3& p, const glm::vec3& f) {
        const glm::vec3 u = glm::normalize(p), v = glm::normalize(f - u * glm::dot(f, u));
        return glm::mat3(u, v, glm::cross(u, v));
    };
    const glm::quat hand = glm::normalize(glm::quat_cast(frame(palm, fingers) * glm::transpose(frame(across, {0, -1, 0}))));
    const glm::vec3 shoulder = w[up].position, toElbow = glm::conjugate(w[up].rotation) * (w[fore].position - shoulder), toWrist = rig.offset[HandL] * mirror;
    const float a = glm::length(toElbow), b = glm::length(toWrist);
    glm::vec3 go = at - hand * (rig.offset[MiddleL1] * mirror * 0.85f + across * 0.022f) - shoulder;
    const float d = std::clamp(glm::length(go), std::abs(a - b) + 0.01f, (a + b) * 0.995f), along = (a * a - b * b + d * d) / (2.0f * d);
    go = glm::normalize(go);
    glm::vec3 pole{mirror.x * 0.45f, -1.0f, -0.25f};
    pole = glm::normalize(pole - go * glm::dot(pole, go));
    const glm::vec3 elbow = go * along + pole * std::sqrt(std::max(a * a - along * along, 0.0f));
    auto swing = [](const glm::vec3& from, const glm::vec3& to) { return glm::rotation(glm::normalize(from), glm::normalize(to)); };
    w[up].rotation = glm::normalize(swing(w[up].rotation * toElbow, elbow) * w[up].rotation);
    glm::quat lower = swing(w[up].rotation * toWrist, go * d - elbow) * w[up].rotation;
    const glm::vec3 bone = glm::normalize(toWrist);
    const glm::quat rel = glm::conjugate(lower) * hand;
    lower = lower * about(0.7f * std::remainder(2.0f * std::atan2(glm::dot(glm::vec3(rel.x, rel.y, rel.z), bone), rel.w), 6.2831853f), bone);
    w[fore] = {shoulder + elbow, glm::normalize(lower)};
    return glm::normalize(glm::conjugate(w[fore].rotation) * hand);
}
HumanoidPose sitting(const HumanoidRig& rig, float seat, float t, uint32_t seed)
{
    HumanoidPose p;
    const float sway = std::sin(t * 0.7f + float(seed)) * 0.02f;
    p.pelvisOffset.y = seat + 0.09f * rig.scale() - rig.restJoint(Pelvis).y;
    p.local[Spine] = about(0.10f + sway, X);
    p.local[Chest] = about(0.06f, X);
    p.local[Head] = about(0.10f + 0.05f * std::sin(t * 0.31f + float(seed) * 1.7f), X) * about(0.35f * std::sin(t * 0.23f + float(seed) * 2.1f), Y);
    p.local[ThighL] = about(-1.18f, X) * about(-0.14f, Z);
    p.local[ThighR] = about(-1.18f, X) * about(0.14f, Z);
    p.local[ShinL] = p.local[ShinR] = about(1.05f, X);
    // Forearms on the rail.
    p.local[UpperArmL] = about(-0.62f, X) * about(0.16f, Z);
    p.local[UpperArmR] = about(-0.62f + sway, X) * about(-0.16f, Z);
    p.local[ForeArmL] = about(-0.95f, X) * about(-0.35f, Z);
    p.local[ForeArmR] = about(-0.95f - sway * 3.0f, X) * about(0.35f, Z);
    return p;
}
} // namespace

void Person::walk(float metres, float mps)
{
    speed = mps;
    phase += sandbox::strideAdvance(metres, mps, sandbox::motion::Gait::Normal, steady(seed));
}

void People::registerTextures(redline::TextureLibrary& lib)
{
    sandbox::addCharacterPack("deck64", "deck/characters/deck64");
    sandbox::registerHumanTextures(lib);
}

bool People::load()
{
    m_bodies.resize(size_t(Dress::Count));
    std::atomic<bool> good{true};
    auto build = [&](size_t i) {
        Body& b = m_bodies[i];
        float height = 1.7f;
        const CharacterLook look = lookOf(Dress(i), height);
        b.rig = std::make_unique<HumanoidRig>(height, 22.0f * height * height);
        std::string error;
        redline::SkinnedMeshData lightHair;
        if (!sandbox::loadHumanBody(*b.rig, look, b.full, &error, &lightHair)) {
            redline::log::error("People: " + error);
            good = false;
            return;
        }
        CharacterLook lighter = look; // the same clothes with fewer triangles, for a few metres away
        for (std::string& garment : lighter.outfit)
            garment += "_far";
        if (!sandbox::loadHumanBody(*b.rig, lighter, b.middle, &error))
            b.middle = b.full;
        b.light = sandbox::simplifyBody(b.full, height, 0.045f);
        sandbox::appendSkinned(b.light, lightHair);
    };
    // The body files are cached as they're first read, by one thread only: one
    // person of each shape first, then everyone else together.
    std::vector<size_t> rest;
    std::set<std::string> seen;
    for (size_t i = 0; i < m_bodies.size(); ++i) {
        float height = 0.0f;
        bool fresh = false;
        for (const auto& [shape, share] : lookOf(Dress(i), height).body)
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
    size_t full = 0, light = 0;
    for (const Body& b : m_bodies)
        full += b.full.bindPose.indices.size() / 3, light += b.light.bindPose.indices.size() / 3;
    redline::log::info("People: " + std::to_string(m_bodies.size()) + " bodies, on average " + std::to_string(full / m_bodies.size()) + " triangles near and " + std::to_string(light / m_bodies.size()) + " far");
    return good;
}

namespace {
// Handle at the origin, shaft up +y. Paper umbrellas have some forty bamboo
// ribs and a white ring (the "snake's eye"); cloth ones eight, and a curve.
redline::MeshData umbrella(glm::vec3 cloth, bool paper)
{
    Geo g;
    const int ribs = paper ? 40 : 8;
    const float wide = paper ? 0.62f : 0.55f, top = 0.98f, drop = paper ? 0.21f : 0.27f;
    const Skin stick = paper ? deck::cloth(look().lacquer, {0.45f, 0.33f, 0.16f}) : finish::gunmetal();
    g.bar({{0, -0.02f, 0}, {0, top + 0.04f, 0}}, paper ? 0.011f : 0.006f, stick, 8);
    if (paper)
        g.turned({0, top - 0.03f, 0}, {{0.045f, 0}, {0.05f, 0.03f}, {0.02f, 0.06f}, {0, 0.07f}}, deck::cloth(look().lacquer, {0.05f, 0.04f, 0.04f}), 12);
    else
        g.bar({{0, 0, 0}, {0, -0.10f, 0}, {0, -0.13f, 0.02f}, {0, -0.13f, 0.06f}, {0, -0.10f, 0.08f}}, 0.011f, deck::cloth(look().lacquer, {0.25f, 0.12f, 0.05f}), 8);
    const float ring[] = {0.0f, paper ? 0.42f : 0.3f, paper ? 0.60f : 0.65f, 1.0f};
    for (int i = 0; i < ribs; ++i)
        for (int k = 0; k < 3; ++k) {
            auto at = [&](int rib, int step) {
                const float a = kTau * float(rib) / float(ribs), r = wide * ring[step];
                return glm::vec3(std::sin(a) * r, top - drop * (paper ? ring[step] : ring[step] * ring[step]), std::cos(a) * r);
            };
            const glm::vec3 p0 = at(i, k), p1 = at(i, k + 1), p2 = at(i + 1, k + 1), p3 = at(i + 1, k);
            const glm::vec3 dye = (paper && k == 1 ? glm::vec3(0.82f, 0.77f, 0.64f) : cloth) * (i % 2 ? 0.92f : 1.0f);
            const Skin out{dye, redline::Material::Plain, -1}, in{dye * 0.6f, redline::Material::Plain, -1};
            g.face(p0, p1, p2, p3, out);
            g.face(p3, p2, p1, p0, in);
        }
    return std::move(g.data());
}
} // namespace

void People::upload()
{
    m_umbrella[0][0] = std::make_unique<redline::Mesh>(umbrella({0.36f, 0.07f, 0.05f}, true));
    m_umbrella[0][1] = std::make_unique<redline::Mesh>(umbrella({0.10f, 0.12f, 0.26f}, true));
    m_umbrella[0][2] = std::make_unique<redline::Mesh>(umbrella({0.035f, 0.035f, 0.04f}, false));
    m_umbrella[0][3] = std::make_unique<redline::Mesh>(umbrella({0.42f, 0.10f, 0.16f}, false));
    for (int kind = 0; kind < 4; ++kind)
        for (int shape = 1; shape < 3; ++shape)
            m_umbrella[shape][kind] = std::make_unique<redline::Mesh>(tokyo::blownUmbrella(kind, shape));
    for (Body& b : m_bodies) {
        b.fullMesh = std::make_unique<redline::Mesh>(redline::skinnedMeshData(b.full));
        b.middleMesh = std::make_unique<redline::Mesh>(redline::skinnedMeshData(b.middle));
        b.lightMesh = std::make_unique<redline::Mesh>(redline::skinnedMeshData(b.light));
    }
}

int Person::umbrellaKind() const
{
    const bool lady = dress == Dress::OfficeLady || dress == Dress::LadyCoat;
    return dress == Dress::OldMan || dress == Dress::Labourer || seed % 5 == 0 ? int(seed % 2) : lady && seed % 3 ? 3 : 2;
}

void People::draw(const Stage& s, const Person& p, const glm::vec3& eye, float seconds, const glm::vec3& down) const
{
    const Body& b = m_bodies[size_t(p.dress)];
    const float t = seconds + float(p.seed % 97) * 1.37f;
    HumanoidPose pose;
    if (p.stance == Stance::Sit)
        pose = sitting(*b.rig, p.seat, t, p.seed);
    else {
        sandbox::LocomotionState l;
        l.speed = p.speed;
        l.phase = p.phase;
        l.time = t;
        l.seed = steady(p.seed);
        pose = sandbox::locomotionPose(l);
        if (p.stance == Stance::Talk)
            sandbox::talkGesture(pose, t);
        else if (p.stance == Stance::Deal || p.stance == Stance::Serve) { // bent to the work, both hands over it
            pose.pelvisOffset.x = pose.pelvisOffset.z = 0.0f; // planted at their post
            const float busy = std::sin(t * 1.3f) * std::sin(t * 0.37f);
            pose.local[Spine] = about(p.stance == Stance::Deal ? 0.20f : 0.10f, X) * pose.local[Spine];
            pose.local[Head] = about(0.22f, X) * about(0.3f * std::sin(t * 0.43f), Y);
            pose.local[UpperArmL] = about(-0.52f - 0.12f * busy, X) * about(0.10f, Z);
            pose.local[UpperArmR] = about(-0.52f + 0.18f * busy, X) * about(-0.10f, Z);
            pose.local[ForeArmL] = about(-0.85f, X) * about(-0.30f, Z);
            pose.local[ForeArmR] = about(-0.85f - 0.25f * busy, X) * about(0.30f, Z);
        }
        if (p.umbrella && p.stance == Stance::Move)
            sandbox::holdUmbrella(pose, t);
        if (p.hunch > 0.0f)
            sandbox::bundleUp(pose, p.umbrella ? 0.0f : p.hunch, p.seed % 2 ? 0.6f : -0.6f, p.seed % 3 == 0);
    }
    if (p.act)
        p.act(pose, t, p.how);
    if (p.glance != 0.0f || p.nod != 0.0f)
        pose.local[Head] = about(p.glance, Y) * about(p.nod, X) * pose.local[Head];
    // Upright is against whatever's pulling them down, whichever way the deck lies.
    const glm::vec3 up = glm::normalize(glm::vec3(p.lean.x, 0.0f, p.lean.y) - glm::normalize(down));
    const glm::quat upright = glm::normalize(glm::quat(1.0f + up.y, glm::cross(Y, up)));
    std::array<BoneTransform, BoneCount> world;
    b.rig->poseToWorld(pose, p.at, upright * glm::angleAxis(p.yaw, Y), world);
    glm::quat held[2];
    const bool holds = p.hold.on && b.full.detailRig;
    auto shortBy = [&] { // of the further hand
        float most = 0.0f;
        for (int i = 0; i < 2; ++i)
            most = std::max(most, glm::distance(world[i ? UpperArmR : UpperArmL].position, p.hold.at[i]));
        return most - 0.58f * b.rig->scale();
    };
    for (int n = 0; holds && n < 14 && shortBy() > 0.0f; ++n) { // lean to it
        pose.local[Spine] = about(0.04f, X) * pose.local[Spine];
        pose.local[Head] = about(-0.03f, X) * pose.local[Head];
        b.rig->poseToWorld(pose, p.at, upright * glm::angleAxis(p.yaw, Y), world);
    }
    for (int i = 0; holds && i < 2; ++i)
        held[i] = takeHold(world, *b.full.detailRig, i == 0, p.hold.at[i], p.hold.palm[i], p.hold.fingers[i]);
    p.hand = world[ForeArmR].position + world[ForeArmR].rotation * glm::vec3(0, -0.31f, 0);
    const glm::vec3 anchor = world[Pelvis].position;
    const glm::mat4 turn(s.turn);
    m_bones.assign(BoneCount, glm::mat4(1.0f));
    for (size_t k = 0; k < size_t(BoneCount); ++k)
        m_bones[k] = turn * glm::translate(glm::mat4(1.0f), world[k].position - anchor) * glm::mat4_cast(world[k].rotation);
    const float away = glm::distance(s.world(anchor), eye);
    const bool near = away < 12.0f, close = away < lighterFrom;
    const redline::SkinnedMeshData& skin = close ? b.full : near ? b.middle : b.light;
    // The hands: closed round what they hold, or hanging the way hands do.
    redline::anim::DetailPose fingers;
    if (skin.detailRig) {
        redline::anim::HandGrips hands = p.hands;
        if (p.umbrella && p.stance == Stance::Move)
            hands.right.from = hands.right.to = redline::anim::Grip::Handle; // (its shaft goes through the hollow of the hand, below)
        if (holds)
            hands.left.from = hands.left.to = hands.right.from = hands.right.to = redline::anim::Grip::Handle;
        fingers = hands.pose(*skin.detailRig);
        if (holds) {
            fingers.left.hand = held[0];
            fingers.right.hand = held[1];
        }
        if (p.wrist) {
            fingers.left.hand = p.wrist[0];
            fingers.right.hand = p.wrist[1];
        }
    }
    sandbox::restHair(skin, m_bones, &fingers);
    redline::MeshInstance i;
    i.mesh = close ? b.fullMesh.get() : near ? b.middleMesh.get() : b.lightMesh.get();
    i.position = s.world(anchor);
    i.bones = redline::appendBonePalette(skin, m_bones, *s.bones);
    i.bounds = redline::poseBounds(m_bones, i.position, 0.45f);
    if (near && b.light.inverseBind.size() == skin.inverseBind.size())
        i.shadowMesh = b.lightMesh.get();
    s.out->push_back(i);
    if (!p.umbrella || p.stance != Stance::Move)
        return;
    const glm::vec3 ahead{std::sin(p.yaw), 0, std::cos(p.yaw)};
    const glm::vec3 top = p.shaft != glm::vec3(0.0f) ? p.shaft : glm::normalize(up + ahead * (0.10f + 0.06f * p.speed)), across = glm::normalize(glm::cross(top, ahead));
    const redline::anim::DetailRig& own = b.full.detailRig ? *b.full.detailRig : redline::anim::defaultDetailRig();
    const glm::vec3 hollow = (own.offset[redline::anim::HandL] + own.offset[redline::anim::MiddleL1] * 0.85f + glm::normalize(own.spreadAxis) * 0.022f) * glm::vec3(-1, 1, 1);
    s.put(m_umbrella[std::min<int>(p.brolly, 2)][p.umbrellaKind()].get(), world[ForeArmR].position + world[ForeArmR].rotation * hollow, glm::mat3(across, top, glm::cross(across, top)));
}

} // namespace deck
