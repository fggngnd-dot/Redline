#include "People.h"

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
    // White shirt, dark trousers, black shoes: nearly every man in 1964.
    c.denim = c.shortSleeves = c.shorts = false;
    c.shirt = {0.90f, 0.90f, 0.87f};
    c.shoes = {0.06f, 0.05f, 0.05f};
    c.soles = {0.10f, 0.09f, 0.08f};
    auto suit = [&](glm::vec3 cloth) { c.jacket = c.pants = cloth; };
    auto coat = [&](glm::vec3 cloth, float length) {
        c.coat = cloth;
        c.coatLength = length;
        c.coatClosed = true;
        if (lady)
            c.pants = {0.30f, 0.22f, 0.18f}; // stockings
    };
    switch (d) {
    case Dress::Croupier:
    case Dress::CroupierLady: suit({0.10f, 0.10f, 0.11f}); c.wearsJacket = false; break;
    case Dress::Barman: c.jacket = {0.86f, 0.85f, 0.80f}; c.pants = {0.08f, 0.08f, 0.09f}; break;
    case Dress::Guard: suit({0.07f, 0.09f, 0.15f}); break;
    case Dress::SuitGrey: suit({0.30f, 0.30f, 0.31f}); break;
    case Dress::SuitNavy: suit({0.10f, 0.13f, 0.22f}); break;
    case Dress::SuitBrown: suit({0.27f, 0.20f, 0.14f}); break;
    case Dress::SuitOld: suit({0.17f, 0.17f, 0.18f}); break;
    case Dress::DinnerJacket: c.jacket = {0.80f, 0.77f, 0.68f}; c.pants = {0.06f, 0.06f, 0.07f}; break;
    case Dress::LadyWine: coat({0.22f, 0.03f, 0.05f}, 0.85f); break;
    case Dress::LadyTeal: coat({0.05f, 0.27f, 0.29f}, 0.85f); break;
    case Dress::LadyIvory: coat({0.62f, 0.57f, 0.47f}, 0.85f); break;
    case Dress::Salaryman: suit({0.21f, 0.22f, 0.25f}); break;
    case Dress::SalarymanCoat: coat({0.52f, 0.45f, 0.33f}, 0.95f); break;
    case Dress::Officer: suit({0.09f, 0.11f, 0.20f}); break;
    case Dress::Labourer: c.wearsJacket = false; c.shirt = {0.62f, 0.58f, 0.48f}; c.pants = {0.35f, 0.32f, 0.25f}; break;
    case Dress::OldMan: coat({0.20f, 0.20f, 0.21f}, 0.8f); break;
    case Dress::OfficeLady: coat({0.72f, 0.55f, 0.50f}, 0.95f); break;
    case Dress::LadyCoat: coat({0.55f, 0.11f, 0.12f}, 1.0f); break;
    case Dress::Student: suit({0.055f, 0.055f, 0.065f}); c.shirt = {0.06f, 0.06f, 0.07f}; break; // the high-collared black uniform
    case Dress::MatBare: c.wearsJacket = false; c.pants = {0.10f, 0.10f, 0.11f}; break;
    case Dress::MatShirt: c.wearsJacket = false; c.shirt = {0.30f, 0.23f, 0.17f}; c.pants = {0.30f, 0.29f, 0.27f}; break;
    case Dress::MatWork: c.wearsJacket = false; c.shirt = {0.16f, 0.20f, 0.30f}; c.pants = {0.34f, 0.31f, 0.25f}; break;
    case Dress::MatSuit: suit({0.12f, 0.13f, 0.17f}); break;
    case Dress::MatGrey: suit({0.33f, 0.32f, 0.31f}); break;
    case Dress::MatOld: suit({0.25f, 0.21f, 0.16f}); break;
    default: break;
    }
    // Real cloth where Redline's wardrobe has something close: a jacket cut
    // loose, trousers, a plain white top. Coats have no garment yet.
    if (c.coatLength == 0.0f) {
        c.wardrobe = "teo";
        c.outfit = {"tee", "jeans", "trainers"};
        c.outfitTint = {c.shirt, glm::mix(glm::vec3(0.12f), c.pants, 0.5f), c.shoes};
        if (d >= Dress::MatShirt) { // shoes stay at the step
            c.outfit.pop_back();
            c.outfitTint.pop_back();
        }
        if (d == Dress::MatBare) { // stripped to the waist, so nobody can say he hides dice
            c.outfit = {"jeans"};
            c.outfitTint = {glm::mix(glm::vec3(0.12f), c.pants, 0.5f)};
        }
        if (c.wearsJacket) {
            c.outfit.push_back("bomber");
            c.outfitTint.push_back(glm::min(c.jacket * 2.2f, glm::vec3(1.0f)));
        }
    }
    return c;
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
    phase += sandbox::strideAdvance(metres, mps, sandbox::motion::Gait::Normal, seed);
}

void People::registerTextures(redline::TextureLibrary& lib) { sandbox::registerHumanTextures(lib); }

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
    m_umbrella[0] = std::make_unique<redline::Mesh>(umbrella({0.36f, 0.07f, 0.05f}, true));
    m_umbrella[1] = std::make_unique<redline::Mesh>(umbrella({0.10f, 0.12f, 0.26f}, true));
    m_umbrella[2] = std::make_unique<redline::Mesh>(umbrella({0.035f, 0.035f, 0.04f}, false));
    m_umbrella[3] = std::make_unique<redline::Mesh>(umbrella({0.42f, 0.10f, 0.16f}, false));
    for (Body& b : m_bodies) {
        b.fullMesh = std::make_unique<redline::Mesh>(redline::skinnedMeshData(b.full));
        b.lightMesh = std::make_unique<redline::Mesh>(redline::skinnedMeshData(b.light));
    }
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
        l.seed = p.seed;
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
        if (p.umbrella)
            sandbox::holdUmbrella(pose, t);
    }
    if (p.act)
        p.act(pose, t, p.how);
    if (p.glance != 0.0f || p.nod != 0.0f)
        pose.local[Head] = about(p.glance, Y) * about(p.nod, X) * pose.local[Head];
    // Upright is against whatever's pulling them down, whichever way the deck lies.
    const glm::vec3 up = -glm::normalize(down);
    const glm::quat upright = glm::normalize(glm::quat(1.0f + up.y, glm::cross(Y, up)));
    std::array<BoneTransform, BoneCount> world;
    b.rig->poseToWorld(pose, p.at, upright * glm::angleAxis(p.yaw, Y), world);
    p.hand = world[ForeArmR].position + world[ForeArmR].rotation * glm::vec3(0, -0.31f, 0);
    const glm::vec3 anchor = world[Pelvis].position;
    const glm::mat4 turn(s.turn);
    m_bones.assign(BoneCount, glm::mat4(1.0f));
    for (size_t k = 0; k < size_t(BoneCount); ++k)
        m_bones[k] = turn * glm::translate(glm::mat4(1.0f), world[k].position - anchor) * glm::mat4_cast(world[k].rotation);
    const bool near = glm::distance(s.world(anchor), eye) < 12.0f;
    const redline::SkinnedMeshData& skin = near ? b.full : b.light;
    sandbox::restHair(skin, m_bones);
    redline::MeshInstance i;
    i.mesh = near ? b.fullMesh.get() : b.lightMesh.get();
    i.position = s.world(anchor);
    i.bones = redline::appendBonePalette(skin, m_bones, *s.bones);
    i.bounds = redline::poseBounds(m_bones, i.position, 0.45f);
    if (near && b.light.inverseBind.size() == skin.inverseBind.size())
        i.shadowMesh = b.lightMesh.get();
    s.out->push_back(i);
    if (!p.umbrella || p.stance != Stance::Move)
        return;
    const bool lady = p.dress == Dress::OfficeLady || p.dress == Dress::LadyCoat;
    const int kind = p.dress == Dress::OldMan || p.dress == Dress::Labourer || p.seed % 5 == 0 ? int(p.seed % 2) : lady && p.seed % 3 ? 3 : 2;
    const glm::vec3 ahead{std::sin(p.yaw), 0, std::cos(p.yaw)};
    const glm::vec3 top = glm::normalize(up + ahead * (0.10f + 0.06f * p.speed)), across = glm::normalize(glm::cross(top, ahead));
    s.put(m_umbrella[kind].get(), world[ForeArmR].position + world[ForeArmR].rotation * glm::vec3(0, -0.31f, 0), glm::mat3(across, top, glm::cross(across, top)));
}

} // namespace deck
