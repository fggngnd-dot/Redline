// Everyday life on the streets of Kaskaw: what people do besides walking.
//
//   * Walkers: some text or talk on the phone, carry a coffee or a smoke,
//     shopping bags, a box or a suitcase; some walk in pairs chatting, some
//     walk their dog, some jog; everyone has their own walk (cool, relaxed,
//     happy, confident, now and then sad, and drunk late at night). Pausing at
//     a corner, they check their phone, light up, sip their coffee.
//   * Scenes, set up on the blocks around the player: people sitting on the
//     benches, friends chatting in a circle (taking turns to talk, laughing),
//     someone on their own against a wall, shopkeepers sweeping in front of
//     their door, window washers, crossing guards, an argument that can end
//     in a shove, buskers (violin, drums, dancers) with a little crowd, and in
//     the parks frisbee and catch, people sitting on the grass, working out.
//   * The hour changes the mix: coffee and dog walks in the morning, lunch at
//     noon, beers, smokes and arguments at night.
//   * People glance at whoever's close (the player, the person talking). When
//     something scares them, they drop what they're holding.
//
// The motions are motion capture (motion/Activities.h); the props and dogs are
// drawn by AmbientView.

#include "AmbientScene.h"
#include "Pedestrians.h"
#include "Population.h"
#include "Random.h"
#include "timetravel/Era.h"
#include "StreetProps.h"
#include "Streets.h"
#include "life/Life.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox {

using namespace redline::physics;
using motion::Activity;
using motion::Gait;
using motion::Prop;
using Kind = PedestrianSystem::Scene::Kind;

namespace {

constexpr float kPi = 3.14159265f;

float yawToward(glm::vec2 d) { return std::atan2(d.x, d.y); }
glm::vec2 heading(float yaw) { return {std::sin(yaw), std::cos(yaw)}; }
glm::vec2 flat(const glm::vec3& v) { return {v.x, v.z}; }

float wrapPi(float a)
{
    while (a > kPi) a -= 2.0f * kPi;
    while (a < -kPi) a += 2.0f * kPi;
    return a;
}

bool calmState(Pedestrian::State s)
{
    using S = Pedestrian::State;
    return s == S::Walking || s == S::Crossing || s == S::WaitingToCross || s == S::Idle;
}

// 0 morning (5-10), 1 midday (10-15), 2 evening (15-20), 3 night.
int dayPart(float hour)
{
    hour = std::fmod(std::fmod(hour, 24.0f) + 24.0f, 24.0f);
    if (hour >= 5.0f && hour < 10.0f) return 0;
    if (hour >= 10.0f && hour < 15.0f) return 1;
    if (hour >= 15.0f && hour < 20.0f) return 2;
    return 3;
}

struct Weighted {
    Activity a;
    float w[4]; // morning, midday, evening, night
};

// Something to do standing about (a pause at a corner, someone on their own).
const Weighted kPause[] = {
    {Activity::PhoneText, {3, 3, 3, 2}},
    {Activity::PhoneCall, {1, 1, 1, 1}},
    {Activity::Coffee, {4, 1, 1, 0.2f}},
    {Activity::Smoke, {1, 1, 2, 3}},
    {Activity::Wait, {2, 1, 2, 1}},
    {Activity::Water, {1, 1, 0.5f, 0.1f}},
    {Activity::Soda, {0.3f, 2, 1, 0.5f}},
    {Activity::Sandwich, {0.3f, 2, 0.5f, 0.3f}},
    {Activity::Eat, {0.2f, 2, 0.6f, 0.4f}},
    {Activity::Beer, {0, 0.1f, 0.8f, 2}},
    {Activity::Stretch, {0.4f, 0.3f, 0.3f, 0.1f}},
};

// In the hands while walking.
const Weighted kWalking[] = {
    {Activity::PhoneText, {3, 3, 3, 2}},
    {Activity::PhoneCall, {1.2f, 1.2f, 1.2f, 1}},
    {Activity::Coffee, {4, 1, 0.8f, 0.2f}},
    {Activity::Smoke, {0.6f, 0.6f, 1.5f, 2.5f}},
    {Activity::Water, {0.8f, 0.8f, 0.5f, 0.1f}},
    {Activity::Soda, {0.2f, 1.2f, 0.8f, 0.4f}},
    {Activity::Sandwich, {0.2f, 1.2f, 0.3f, 0.2f}},
    {Activity::Beer, {0, 0, 0.3f, 1.2f}},
};

template <size_t N>
Activity pick(const Weighted (&table)[N], int part, Random& rng)
{
    float total = 0.0f;
    for (const Weighted& w : table)
        total += w.w[part];
    float r = rng.range(0.0f, total);
    for (const Weighted& w : table) {
        if (r < w.w[part])
            return w.a;
        r -= w.w[part];
    }
    return table[0].a;
}

void startActivity(Pedestrian& p, Activity a, float forSeconds)
{
    p.activity = a;
    p.activityTime = 0.0f;
    p.activityBlend = 0.0f;
    p.activityFor = forSeconds;
}

// The nearest sidewalk corner of block (bx, bz) to a point (where they head when they move on).
int nearestCorner(const World& w, int bx, int bz, glm::vec2 at, float inset)
{
    int best = 0;
    float bestD = 1e30f;
    for (int c = 0; c < 4; ++c) {
        const float d = glm::length(streets::sidewalkCorner(w, bx, bz, c, inset) - at);
        if (d < bestD) {
            bestD = d;
            best = c;
        }
    }
    return best;
}

// A spot against the buildings along one side of a block (edge 0 low Z, 1
// high Z, 2 low X, 3 high X) at `t` (0..1) along it: where to stand, just off
// the wall, and the way out to the road. Without a wall near the sidewalk
// (a front yard, a gap) the inner edge of the sidewalk.
void wallSpot(const World& w, const BlockPlan& b, int edge, float t, glm::vec2& at, glm::vec2& out, bool& shopDoor)
{
    const float sw = w.settings().sidewalkWidth;
    const bool alongX = edge < 2;
    const float lo = alongX ? b.x0 : b.z0, hi = alongX ? b.x1 : b.z1;
    const float s = glm::mix(lo + 7.0f, hi - 7.0f, std::clamp(t, 0.0f, 1.0f));
    const float kerb = edge == 0 ? b.z0 : edge == 1 ? b.z1 : edge == 2 ? b.x0 : b.x1;
    const float sign = (edge == 0 || edge == 2) ? 1.0f : -1.0f; // from the kerb into the block
    float depth = sw - 0.35f; // default: the sidewalk's inner edge
    shopDoor = false;
    float bestGap = 1e30f;
    for (const Lot& lot : b.lots) {
        if (lot.utility)
            continue;
        const float a0 = alongX ? lot.x0 : lot.z0, a1 = alongX ? lot.x1 : lot.z1;
        if (s < a0 + 0.5f || s > a1 - 0.5f)
            continue;
        const float face = edge == 0 ? lot.z0 : edge == 1 ? lot.z1 : edge == 2 ? lot.x0 : lot.x1;
        const float gap = (face - kerb) * sign;
        if (gap > sw - 0.6f && gap < 8.0f && gap < bestGap) {
            bestGap = gap;
            depth = gap - 0.45f;
            shopDoor = lot.shop != ShopKind::None && lot.facing == edge;
        }
    }
    out = edge == 0 ? glm::vec2(0, -1) : edge == 1 ? glm::vec2(0, 1) : edge == 2 ? glm::vec2(-1, 0) : glm::vec2(1, 0);
    at = alongX ? glm::vec2(s, kerb + sign * depth) : glm::vec2(kerb + sign * depth, s);
}

} // namespace

// ---- Who's holding what ---------------------------------------------------------

Prop PedestrianSystem::heldProp(const Pedestrian& p)
{
    using S = Pedestrian::State;
    if (p.umbrella && calmState(p.state) && p.seatHeight < 0.0f && !p.hidden)
        return Prop::Umbrella; // (whatever else they're doing, that hand holds the umbrella)
    if (p.activity != Activity::None) {
        const auto& info = motion::activityInfo(p.activity);
        const bool working = p.state == S::Responding && p.orders.action == Pedestrian::Action::Work; // a city crew's tool
        if (p.state == S::Idle || working || (info.walkable && calmState(p.state)))
            if (info.prop != Prop::None && !(info.prop == Prop::Phone && p.onBoothPhone)) // (that phone's on its cord)
                return info.prop;
    }
    return onFootCarry(p) ? p.carry : Prop::None;
}

bool PedestrianSystem::onFootCarry(const Pedestrian& p)
{
    using S = Pedestrian::State;
    return p.carry != Prop::None && p.state != S::Ragdoll && p.state != S::Down && p.state != S::GettingUp &&
           p.state != S::Carried && !p.hidden;
}

PedestrianSystem::AmbientStats PedestrianSystem::ambientStats() const
{
    AmbientStats s;
    s.scenes = int(m_scenes.size());
    for (const auto& sc : m_scenes) {
        if (sc->kind == Kind::Group)
            ++s.groups;
        if (sc->kind == Kind::Busker)
            ++s.buskers;
        if (sc->kind == Kind::Worker || sc->kind == Kind::Washer)
            ++s.workers;
    }
    for (const auto& pp : m_people) {
        const Pedestrian& p = *pp;
        if (p.activity != Activity::None && calmState(p.state)) {
            ++s.busy;
            ++s.activities[int(p.activity)];
        }
        if (p.seatHeight >= 0.0f)
            ++s.sitting;
        if (heldProp(p) != Prop::None)
            ++s.withProps;
        if (p.follow)
            ++s.pairs;
        if (p.dog)
            ++s.dogs;
    }
    return s;
}

// ---- Walkers ----------------------------------------------------------------------

bool PedestrianSystem::dressWalker(const World& w, Pedestrian& p, uint64_t seed)
{
    Random rng(hashOf(seed, 0xD7E55));
    const int part = dayPart(hour);
    const PedLook& look = pedLooks()[size_t(p.look)];
    // Their walk.
    const float r = rng.unit();
    if (part == 3 && r < 0.07f)
        p.style = Gait::Drunk;
    else if (r < 0.12f)
        p.style = Gait::Cool;
    else if (r < 0.22f)
        p.style = Gait::Relaxed;
    else if (r < 0.28f)
        p.style = Gait::Happy;
    else if (r < 0.36f && !look.older)
        p.style = Gait::Confident;
    else if (r < 0.39f)
        p.style = Gait::Sad;
    if (const float pace = motion::gaitPace(p.style); pace > 0.2f)
        p.walkSpeed = std::clamp(pace * rng.range(1.0f, 1.15f), 0.75f, 1.6f);

    // Joggers in the morning and evening (more by the lake and in the parks).
    const BlockKind bk = w.blockKind(p.bx, p.bz);
    const bool green = bk == BlockKind::Park || bk == BlockKind::Shore;
    const float jogChance = (part == 0 || part == 2) ? (green ? 0.16f : 0.05f) : (part == 1 ? 0.025f : 0.008f);
    if (!look.older && rng.chance(jogChance)) {
        p.jogger = era::since(year(), era::kJogging);
        p.style = Gait::Normal;
        if (p.jogger)
            p.walkSpeed = rng.range(2.6f, 3.2f);
        return false;
    }
    // A dog on a lead.
    const float dogChance = (part == 0 || part == 2) ? 0.08f : (part == 1 ? 0.04f : 0.03f);
    if (rng.chance(dogChance * (green ? 1.6f : 1.0f))) {
        p.dog = true;
        p.dogBuild = rng.range(0, 3);
        p.dogPos = p.position - glm::vec3(std::sin(p.yaw), 0.0f, std::cos(p.yaw)) * -1.2f;
        p.dogYaw = p.yaw;
        p.walkSpeed = std::min(p.walkSpeed, 1.25f);
    }
    // Something carried.
    const float c = rng.unit();
    if (!p.dog && c < (part == 3 ? 0.04f : 0.12f))
        p.carry = Prop::ShoppingBag;
    else if (!p.dog && c < 0.15f) {
        p.carry = Prop::Box;
        p.style = Gait::Carry;
        p.walkSpeed = std::min(p.walkSpeed, 1.1f);
        return false;
    } else if (!p.dog && c < 0.17f) {
        p.carry = Prop::Suitcase;
        p.style = Gait::Suitcase;
        p.walkSpeed = std::min(p.walkSpeed, 1.0f);
        return false;
    }
    // In their hands as they walk.
    const float busyChance = part == 3 ? 0.26f : 0.34f;
    if (rng.chance(busyChance))
        startActivity(p, pick(kWalking, part, rng), 0.0f);
    // Walking along with a friend (no phone: they're talking).
    if (!p.dog && p.carry == Prop::None && rng.chance(part == 3 ? 0.16f : 0.11f)) {
        if (p.activity == Activity::PhoneText || p.activity == Activity::PhoneCall)
            p.activity = Activity::None;
        p.style = Gait::Talk;
        p.walkSpeed = std::clamp(motion::gaitPace(Gait::Talk), 0.95f, 1.25f);
        return true;
    }
    return false;
}

void PedestrianSystem::addCompanion(const World& w, Pedestrian& leader)
{
    const glm::vec2 right(std::cos(leader.yaw), -std::sin(leader.yaw));
    const float side = (leader.seed & 1u) ? 0.75f : -0.75f;
    const glm::vec2 at = flat(leader.position) + right * side;
    Random rng(hashOf(leader.seed, 0xC0FFEE));
    int look = rng.range(0, kCivilianLooks - 1);
    // Usually someone of a similar age.
    for (int i = 0; i < 6 && pedLooks()[size_t(look)].older != pedLooks()[size_t(leader.look)].older; ++i)
        look = rng.range(0, kCivilianLooks - 1);
    Pedestrian& f = addPerson(w, at, leader.yaw, look, rng.next() | (uint64_t(rng.next()) << 32));
    f.state = Pedestrian::State::Walking;
    f.follow = leader.id;
    f.followSide = side;
    f.style = Gait::Talk;
    f.walkSpeed = leader.walkSpeed + 0.4f;
    f.bx = leader.bx;
    f.bz = leader.bz;
    f.corner = leader.corner;
    f.fromBx = leader.fromBx;
    f.fromBz = leader.fromBz;
    f.fromCorner = leader.fromCorner;
    f.inset = leader.inset;
    f.loco.phase = leader.loco.phase + 1.3f;
    if (rng.chance(0.25f))
        startActivity(f, Activity::Coffee, 0.0f);
    pose(f, 0.0f);
    f.previousBones = f.bones;
}

Pedestrian& PedestrianSystem::addPerson(const World& w, glm::vec2 at, float yaw, int look, uint64_t seed)
{
    auto person = std::make_unique<Pedestrian>();
    Pedestrian& p = *person;
    p.id = m_nextId++;
    p.seed = seed;
    const auto& looks = pedLooks();
    p.look = look >= 0 ? std::min(look, int(looks.size()) - 1) : pickLook(populationAt(w, at), seed, kCivilianLooks);
    p.walkSpeed = looks[size_t(p.look)].walkSpeed;
    p.position = {at.x, groundY(w, at), at.y};
    p.yaw = yaw;
    p.inset = 2.8f;
    p.bx = p.fromBx = w.blockX(at.x);
    p.bz = p.fromBz = w.blockZ(at.y);
    p.corner = nearestCorner(w, p.bx, p.bz, at, p.inset);
    p.fromCorner = (p.corner + 3) % 4;
    p.state = Pedestrian::State::Idle;
    p.loco.seed = uint32_t(p.seed ^ (p.seed >> 32));
    m_people.push_back(std::move(person));
    return p;
}

Pedestrian& PedestrianSystem::spawnResident(const World& w, uint32_t resident, int look, glm::vec2 at, float yaw, bool stay)
{
    Pedestrian& p = addPerson(w, at, yaw, look, hashOf(resident, uint64_t(m_time * 10.0f), 0xAE57));
    p.resident = resident;
    p.memoryApplied = false;
    if (stay) {
        p.stationed = true;
        p.post = p.position;
        p.postYaw = yaw;
    }
    pose(p, 0.0f);
    p.previousBones = p.bones;
    return p;
}

void PedestrianSystem::pickPause(Pedestrian& p)
{
    if (!ambient)
        return;
    Random rng(hashOf(p.seed, uint64_t(m_time * 10.0f), 0x9A05E));
    if (p.jogger) {
        startActivity(p, rng.chance(0.6f) ? Activity::Stretch : Activity::Water, rng.range(7.0f, 14.0f));
        return;
    }
    // Already busy with something in their hands: carry on with it.
    if (p.activity != Activity::None && motion::activityInfo(p.activity).walkable) {
        p.activityFor = rng.range(6.0f, 16.0f);
        return;
    }
    startActivity(p, pick(kPause, dayPart(hour), rng), rng.range(6.0f, 18.0f));
}

void PedestrianSystem::endActivity(Pedestrian& p, bool drop)
{
    const Prop held = heldProp(p);
    if (drop && held != Prop::None) {
        // Dropped on the spot (a phone, a coffee...); bags and boxes too when they run.
        const bool tool = held == Prop::Broom || held == Prop::Mop || held == Prop::Rake || held == Prop::Squeegee ||
                          held == Prop::Violin || held == Prop::DrumSticks || held == Prop::TrafficWand ||
                          held == Prop::StopPaddle;
        if (!tool && m_dropped.size() < 48) {
            const BoneTransform& fore = p.bones[ForeArmR];
            DroppedProp d;
            d.prop = held;
            d.position = fore.position + fore.rotation * glm::vec3(0.0f, -0.32f, 0.0f);
            Random rng(hashOf(p.seed, p.id, 0xD20B));
            d.velocity = glm::vec3(p.velocity.x * 0.6f + rng.range(-0.8f, 0.8f), rng.range(0.5f, 1.6f),
                                   p.velocity.y * 0.6f + rng.range(-0.8f, 0.8f));
            d.yaw = rng.range(0.0f, 6.28f);
            m_dropped.push_back(d);
        }
        if (held == p.carry)
            p.carry = Prop::None;
        if (p.style == Gait::Carry || p.style == Gait::Suitcase)
            p.style = Gait::Normal;
    }
    if (p.seatHeight >= 0.0f) {
        // Off the seat in a hurry: ease from the sitting pose.
        p.blendFrom = p.bones;
        p.recoverBlend = 0.0f;
    }
    p.activity = Activity::None;
    p.activityFor = 0.0f;
    p.activityBlend = 0.0f;
    p.seatHeight = -1.0f;
    p.footrest = -1.0f;
    p.sitBlend = 0.0f;
    p.rising = 0.0f;
    p.facePoint = false;
    p.scene = 0;
    p.follow = 0;
    if (p.style == Gait::Talk)
        p.style = Gait::Normal;
}

// ---- Scenes ------------------------------------------------------------------------

uint32_t PedestrianSystem::spawnSceneAt(const World& w, int kind, const glm::vec3& near)
{
    const int bx = w.blockX(near.x), bz = w.blockZ(near.z);
    for (int ring = 0; ring < 4; ++ring)
        for (int dz = -ring; dz <= ring; ++dz)
            for (int dx = -ring; dx <= ring; ++dx) {
                if (std::max(std::abs(dx), std::abs(dz)) != ring)
                    continue;
                for (int attempt = 0; attempt < 8; ++attempt)
                    if (uint32_t id = makeScene(w, kind, bx + dx, bz + dz, hashOf(m_rng++, 0x5CE7E, attempt), flat(near)))
                        return id;
            }
    return 0;
}

void PedestrianSystem::spawnScenes(const World& w, glm::vec2 c, bool initial)
{
    if (!ambient)
        return;
    if (!initial && m_time < m_nextSceneTry)
        return;
    m_nextSceneTry = m_time + 0.75f;
    const PopRow here = populationAt(w, c);
    const float busy = std::clamp(w.density(c) * 1.25f * here.people + (w.settlementAt(c) ? 0.1f : 0.0f), 0.04f, 1.0f);
    const int budget = int(float(maxPeople) * busy * here.scenes);
    int inScenes = 0;
    for (const auto& p : m_people)
        if (p->scene)
            ++inScenes;
    // Everyone out on the street, whatever brought them. When a scene breaks up its
    // people stay on as walkers, so counting only those in scenes let a fresh one
    // start every few seconds: in one spot for ten minutes the street filled up past
    // three hundred (Monday night playtest). Walkers and scenes share one ceiling.
    auto onStreet = [&] {
        int n = 0;
        for (const auto& p : m_people)
            n += !p->seatedIn && !p->stationed && !p->keep ? 1 : 0;
        return n;
    };
    // (A fight or a shot scatters a scene: its people run off and stop counting as in one,
    // which is when this matters most.)
    const int ceiling = std::max(budget, int(float(maxPeople) * busy)) + 8;
    if (onStreet() >= ceiling)
        return;
    const int reach = int(range * 0.85f / w.pitch());
    const int cbx = w.blockX(c.x), cbz = w.blockZ(c.y);
    for (int attempt = 0; attempt < (initial ? 160 : 3) && inScenes < budget; ++attempt) {
        Random rng(hashOf(++m_rng, 0x5CE4E5));
        const int bx = cbx + rng.range(-reach, reach), bz = cbz + rng.range(-reach, reach);
        if (!streets::hasSidewalk(w, bx, bz))
            continue;
        // What kind of scene, by place and hour (the population table).
        const glm::vec2 mid(w.origin().x + (float(bx) + 0.5f) * w.pitch(), w.origin().y + (float(bz) + 0.5f) * w.pitch());
        const PopRow row = populationAt(w, mid);
        float weight[int(Kind::Count)] = {};
        static_assert(int(Kind::Count) == int(PopScene::Count), "scene kinds and the population table's scene keys match");
        for (int k = 0; k < int(Kind::Count); ++k)
            weight[k] = row.scene[size_t(k)];
        float total = 0.0f;
        for (float x : weight)
            total += x;
        float r = rng.range(0.0f, total);
        int kind = 0;
        for (int k = 0; k < int(Kind::Count); ++k) {
            if (r < weight[k]) {
                kind = k;
                break;
            }
            r -= weight[k];
            kind = k;
        }
        if (makeScene(w, kind, bx, bz, rng.next() | (uint64_t(rng.next()) << 32), c)) {
            inScenes = 0;
            for (const auto& p : m_people)
                if (p->scene)
                    ++inScenes;
            if (onStreet() >= ceiling)
                break;
        }
    }
}

uint32_t PedestrianSystem::makeScene(const World& w, int kindIndex, int bx, int bz, uint64_t seed, glm::vec2 centre)
{
    if (!streets::hasSidewalk(w, bx, bz))
        return 0;
    const Kind kind = Kind(std::clamp(kindIndex, 0, int(Kind::Count) - 1));
    Random rng(seed);
    const BlockPlan b = w.planBlock(bx, bz);
    const bool green = b.kind == BlockKind::Park || b.kind == BlockKind::Shore;
    const int part = dayPart(hour);

    // Where.
    glm::vec2 at{0.0f}, out{0.0f, 1.0f};
    bool shopDoor = false;
    std::vector<StreetProp> props;
    StreetProp bench{};
    ScenarioPoint point{};
    if (kind == Kind::Point) {
        // Someone already at one of the block's scenario points (open at this hour).
        const PopDistrict pd = popDistrict(w, glm::vec2((b.x0 + b.x1) * 0.5f, (b.z0 + b.z1) * 0.5f));
        std::vector<const ScenarioPoint*> open;
        for (const ScenarioPoint& sp : blockPoints(w, bx, bz))
            if (sp.kind != PointKind::Bench && pointOpen(sp.kind, hour, pd) && pointUsers(sp.key) == 0) // (benches: Kind::Bench)
                open.push_back(&sp);
        if (open.empty())
            return 0;
        point = *open[size_t(rng.range(0, int(open.size()) - 1))];
        at = point.at;
        out = point.face;
    } else if (kind == Kind::Bench) {
        streetPropsForBlock(w, bx, bz, props);
        bool found = false;
        for (const StreetProp& sp : props)
            if (sp.kind == StreetPropKind::Bench) {
                bench = sp;
                found = true;
                if (rng.chance(0.5f))
                    break;
            }
        if (!found)
            return 0;
        at = flat(bench.position);
        out = heading(bench.yaw);
    } else if ((kind == Kind::Play || kind == Kind::Grass) || (green && (kind == Kind::Worker || kind == Kind::Busker))) {
        if (!green)
            return 0;
        // On the grass, away from the sidewalks.
        const float m = w.settings().sidewalkWidth + 6.0f;
        if (b.x1 - b.x0 < 2.0f * m + 4.0f || b.z1 - b.z0 < 2.0f * m + 4.0f)
            return 0;
        at = {rng.range(b.x0 + m, b.x1 - m), rng.range(b.z0 + m, b.z1 - m)};
        const float a = rng.range(0.0f, 6.28f);
        out = heading(a);
    } else {
        if (green && kind == Kind::Washer)
            return 0;
        wallSpot(w, b, rng.range(0, 3), rng.unit(), at, out, shopDoor);
        if (kind == Kind::Worker && !shopDoor && rng.chance(0.5f))
            wallSpot(w, b, rng.range(0, 3), rng.unit(), at, out, shopDoor); // rather by a shop door
    }
    // In range, not on top of the player or another scene.
    const float d = glm::length(at - centre);
    if (d > range - 10.0f || d < 9.0f)
        return 0;
    for (const auto& s : m_scenes)
        if (glm::length(s->centre - at) < 9.0f)
            return 0;
    for (const auto& o : m_people)
        if (glm::length(flat(o->position) - at) < 2.0f)
            return 0;

    auto scene = std::make_unique<Scene>();
    Scene& s = *scene;
    s.id = m_nextScene++;
    s.kind = kind;
    s.centre = at;
    s.until = m_time + rng.range(45.0f, 140.0f);
    const glm::vec2 along(out.y, -out.x);
    const float outYaw = yawToward(out), inYaw = yawToward(-out);
    std::vector<Pedestrian*> made;
    // The living city: people on benches, chatting in groups, playing in the park are residents
    // out of doors here now (not the workers, buskers and window washers, who keep their own looks).
    std::vector<uint32_t> active;
    const bool residents = life && kind != Kind::Worker && kind != Kind::Busker && kind != Kind::Washer;
    if (residents)
        for (const auto& o : m_people)
            if (o->resident)
                active.push_back(o->resident);
    auto person = [&](glm::vec2 pos, float yaw) -> Pedestrian& {
        Pedestrian& p = addPerson(w, pos, yaw, -1, rng.next() | (uint64_t(rng.next()) << 32));
        life::Walker wk;
        if (residents && life->pickWalker(pos, p.seed, active, wk)) {
            p.resident = wk.who.id;
            p.look = wk.who.look;
            p.walkSpeed = pedLooks()[size_t(p.look)].walkSpeed;
            p.passerBy = wk.passerBy;
            p.hasDest = wk.hasDest; // where they head when the scene breaks up
            p.dest = wk.dest;
            p.destBx = wk.destBx;
            p.destBz = wk.destBz;
            p.doing = uint8_t(wk.where.doing);
            active.push_back(p.resident);
        }
        p.scene = s.id;
        s.members.push_back(p.id);
        made.push_back(&p);
        return p;
    };
    auto face = [](Pedestrian& p, glm::vec2 point) {
        p.facePoint = true;
        p.faceTo = point;
        p.yaw = yawToward(point - flat(p.position));
    };
    const float longTime = 1e6f; // until the scene breaks up

    switch (kind) {
    case Kind::Bench: {
        const int n = rng.chance(0.45f) ? 2 : 1;
        const float slots[2] = {n == 2 ? -0.5f : rng.range(-0.45f, 0.45f), 0.5f};
        for (int i = 0; i < n; ++i) {
            // The hips over the middle of the seat, a little back from its front edge.
            Pedestrian& p = person(at + along * slots[i] - out * 0.06f, outYaw);
            p.seatHeight = 0.46f;
            p.sitBlend = 1.0f;
            Activity a = Activity::Sit;
            if (n == 2)
                a = Activity::SitTalk;
            else if (rng.chance(0.55f))
                a = pick(kWalking, part, rng); // a coffee, a phone, lunch on the bench
            startActivity(p, a, longTime);
        }
        break;
    }
    case Kind::Group: {
        const int n = rng.range(2, 4);
        const glm::vec2 mid = at + out * (n > 2 ? 1.1f : 0.8f);
        s.centre = mid;
        const float radius = n == 2 ? 0.58f : 0.75f;
        const float a0 = rng.range(0.0f, 6.28f);
        for (int i = 0; i < n; ++i) {
            const float a = a0 + 6.2832f * float(i) / float(n) + rng.range(-0.25f, 0.25f);
            Pedestrian& p = person(mid + heading(a) * radius, 0.0f);
            face(p, mid);
            Activity act = Activity::Listen;
            if (rng.chance(0.3f))
                act = part == 3 ? (rng.chance(0.5f) ? Activity::Beer : Activity::Smoke)
                                : (rng.chance(0.5f) ? Activity::Coffee : Activity::Smoke);
            startActivity(p, act, longTime);
        }
        s.nextTurn = m_time;
        break;
    }
    case Kind::Loner: {
        Pedestrian& p = person(at, outYaw + rng.range(-0.5f, 0.5f));
        startActivity(p, pick(kPause, part, rng), longTime);
        s.until = m_time + rng.range(30.0f, 90.0f);
        break;
    }
    case Kind::Worker: {
        if (green) {
            Pedestrian& p = person(at, rng.range(0.0f, 6.28f));
            startActivity(p, Activity::Rake, longTime);
        } else if (part == 0 && rng.chance(0.25f)) {
            // A school crossing guard by a corner's crosswalk, STOP paddle in hand. Not on
            // the corner itself: that's where the signal pole stands (TrafficLights.cpp puts it
            // 1 m in from both kerbs), and the 12-20 playtest found a guard standing inside it.
            // So: 0.7 m back from the kerb, 2.4 m along from the corner (beside the
            // crosswalk's mouth), facing the street the children cross, and only where
            // no street furniture (lamps, hydrants, boxes, benches) stands within 1 m.
            const int c = rng.range(0, 3);
            const glm::vec2 corner = streets::sidewalkCorner(w, bx, bz, c, 0.7f);
            const glm::vec2 mid(w.origin().x + (float(bx) + 0.5f) * w.pitch(), w.origin().y + (float(bz) + 0.5f) * w.pitch());
            const bool alongX = rng.chance(0.5f); // which of the corner's two crosswalks
            const glm::vec2 inward = glm::sign(mid - corner);
            glm::vec2 spot = corner, street = corner;
            if (alongX) {
                spot.x += inward.x * 1.7f;
                street = {spot.x, spot.y - inward.y * 5.0f};
            } else {
                spot.y += inward.y * 1.7f;
                street = {spot.x - inward.x * 5.0f, spot.y};
            }
            streetPropsForBlock(w, bx, bz, props);
            bool clear = true;
            for (const StreetProp& sp : props)
                if (glm::length(flat(sp.position) - spot) < 1.0f)
                    clear = false;
            if (!clear)
                return 0;
            Pedestrian& p = person(spot, yawToward(street - spot));
            startActivity(p, Activity::CrossingGuard, longTime);
        } else {
            // Sweeping the sidewalk in front of their door (or fixing something on the wall).
            const bool hammer = !shopDoor && rng.chance(0.25f);
            Pedestrian& p = person(at + out * (hammer ? 0.0f : 0.6f), hammer ? inYaw : outYaw + rng.range(-1.2f, 1.2f));
            startActivity(p, hammer ? Activity::Hammer : Activity::Sweep, longTime);
        }
        break;
    }
    case Kind::Point: {
        const PointInfo& info = pointInfo(point.kind);
        const int n = (info.capacity >= 2 && rng.chance(0.4f)) ? 2 : 1;
        for (int i = 0; i < n; ++i) {
            const float side = n == 2 ? (i == 0 ? -0.5f : 0.5f) * point.spread : 0.0f;
            Pedestrian& p = person(at + along * side, outYaw);
            p.pointKey = point.key;
            if (info.seat >= 0.0f) {
                p.seatHeight = info.seat;
                p.sitBlend = 1.0f;
            }
            int acts = 0;
            while (acts < 3 && info.acts[acts] != Activity::None)
                ++acts;
            startActivity(p, info.acts[rng.range(0, std::max(acts, 1) - 1)], longTime);
            p.onBoothPhone = point.kind == PointKind::Payphone;
            if (n == 2 && info.seat < 0.0f)
                face(p, at + out * 1.5f); // a little toward each other
        }
        s.until = m_time + rng.range(info.stayMin, info.stayMax) * 1.3f;
        break;
    }
    case Kind::Washer: {
        Pedestrian& p = person(at + out * 0.1f, inYaw);
        startActivity(p, Activity::WashWindow, longTime);
        break;
    }
    case Kind::Argument: {
        const glm::vec2 mid = at + out * 1.0f;
        s.centre = mid;
        const float a = rng.range(0.0f, 6.28f);
        Pedestrian& p1 = person(mid + heading(a) * 0.55f, 0.0f);
        Pedestrian& p2 = person(mid - heading(a) * 0.55f, 0.0f);
        face(p1, flat(p2.position));
        face(p2, flat(p1.position));
        startActivity(p1, Activity::Argue, longTime);
        startActivity(p2, rng.chance(0.6f) ? Activity::Argue : Activity::Talk, longTime);
        s.until = m_time + rng.range(25.0f, 60.0f);
        if (rng.chance(part == 3 ? 0.55f : 0.35f))
            s.escalateAt = m_time + rng.range(7.0f, 16.0f);
        break;
    }
    case Kind::Busker: {
        const float r = rng.unit();
        const Activity act = r < 0.4f ? Activity::Drums : r < 0.7f ? Activity::Violin : Activity::Dance;
        Pedestrian& p = person(at, outYaw);
        startActivity(p, act, longTime);
        const glm::vec2 front = at + out * 2.6f;
        s.centre = at + out * 1.3f;
        s.until = m_time + rng.range(150.0f, 300.0f);
        const int watchers = rng.range(1, 4);
        for (int i = 0; i < watchers; ++i) {
            const float t = (float(i) - float(watchers - 1) * 0.5f) * 0.95f;
            Pedestrian& v = person(front + along * t + out * rng.range(-0.2f, 0.5f), 0.0f);
            face(v, at);
            const float q = rng.unit();
            startActivity(v, q < 0.25f ? Activity::PhoneText /* filming it */ : q < 0.4f ? Activity::Laugh : Activity::Listen,
                          longTime);
        }
        break;
    }
    case Kind::Play: {
        const float q = rng.unit();
        if (q < 0.3f) {
            // Working out together.
            const int n = rng.range(1, 3);
            for (int i = 0; i < n; ++i) {
                Pedestrian& p = person(at + along * (float(i) * 1.6f), outYaw);
                startActivity(p, rng.chance(0.6f) ? Activity::Exercise : Activity::Stretch, longTime);
            }
        } else {
            const float gap = rng.range(6.5f, 9.0f);
            const Activity act = q < 0.65f ? Activity::Frisbee : Activity::Catch;
            Pedestrian& p1 = person(at - out * gap * 0.5f, 0.0f);
            Pedestrian& p2 = person(at + out * gap * 0.5f, 0.0f);
            face(p1, flat(p2.position));
            face(p2, flat(p1.position));
            startActivity(p1, act, longTime);
            startActivity(p2, act, longTime);
            p2.activityTime = 1.8f; // throwing back and forth, not both at once
        }
        break;
    }
    case Kind::Grass: {
        const int n = rng.range(1, 3);
        for (int i = 0; i < n; ++i) {
            const float a = 6.2832f * float(i) / float(n);
            Pedestrian& p = person(at + heading(a) * (n > 1 ? 0.9f : 0.0f), 0.0f);
            if (n > 1)
                face(p, at);
            else
                p.yaw = rng.range(0.0f, 6.28f);
            p.seatHeight = 0.0f;
            p.sitBlend = 1.0f;
            startActivity(p, Activity::SitGround, longTime);
        }
        break;
    }
    case Kind::Count:
        break;
    }
    if (made.empty())
        return 0;
    for (Pedestrian* p : made) {
        p->state = Pedestrian::State::Idle;
        p->stateTime = 0.0f;
        p->activityBlend = 1.0f;
        p->loco.time = rng.range(0.0f, 30.0f);
        pose(*p, 0.0f);
        p->previousBones = p->bones;
    }
    m_scenes.push_back(std::move(scene));
    return s.id;
}

void PedestrianSystem::rightThingForTheYear(Pedestrian& p)
{
    if (today == 0 || era::filming(year()))
        return; // (everything there is now)
    const bool standing = p.state == Pedestrian::State::Idle;
    if (p.activity == Activity::PhoneText && !era::texting(year()))
        startActivity(p, standing ? Activity::Wait : Activity::None, p.activityFor);
    else if (p.activity == Activity::PhoneCall && !era::mobileCalls(year()) && !(p.onBoothPhone && standing))
        startActivity(p, standing ? Activity::Smoke : Activity::None, p.activityFor);
    else if (p.activity == Activity::Water && !era::since(year(), era::kBottledWater))
        startActivity(p, standing ? Activity::Wait : Activity::None, p.activityFor);
    if (p.activity != Activity::PhoneCall && !p.toPoint)
        p.onBoothPhone = false;
}

void PedestrianSystem::stepAmbient(const World& w, float dt)
{
    using S = Pedestrian::State;
    stepShocks(w, dt);
    const glm::vec2 player = flat(m_player);
    // Scenes: turns in the conversation, arguments boiling over, breaking up.
    for (size_t i = 0; i < m_scenes.size();) {
        Scene& s = *m_scenes[i];
        std::vector<Pedestrian*> live;
        for (uint32_t id : s.members)
            if (Pedestrian* p = find(id); p && p->scene == s.id && p->state == S::Idle)
                live.push_back(p);
        // (Someone working out on their own in the park is a scene of one.)
        const size_t needed = (s.kind == Kind::Argument || s.kind == Kind::Play) ? std::min<size_t>(2, s.members.size()) : 1;
        const bool busker = s.kind == Kind::Busker;
        // Gone if too few are left, the busker left, or its time is up.
        bool over = live.size() < needed || m_time > s.until ||
                    (busker && (live.empty() || live.front()->id != s.members.front()));
        if (over) {
            Random rng(hashOf(s.id, 0xB4EA));
            for (Pedestrian* p : live) {
                // Finish up over the next few seconds and walk on.
                p->activityFor = p->stateTime + rng.range(0.2f, 4.0f);
                p->scene = 0;
            }
            m_scenes.erase(m_scenes.begin() + std::ptrdiff_t(i));
            continue;
        }
        ++i;
        if (s.kind == Kind::Group && m_time >= s.nextTurn && live.size() >= 2) {
            Random rng(hashOf(s.id, uint64_t(m_time * 3.0f), 0x7A1C));
            Pedestrian* speaker = live[size_t(rng.range(0, int(live.size()) - 1))];
            if (speaker->id == s.speaker)
                speaker = live[(size_t(rng.range(0, int(live.size()) - 1)) + 1) % live.size()];
            s.speaker = speaker->id;
            s.nextTurn = m_time + rng.range(3.0f, 8.0f);
            for (Pedestrian* p : live) {
                const Activity a = p->activity;
                const bool handsBusy = a == Activity::Beer || a == Activity::Smoke || a == Activity::Coffee;
                if (p == speaker) {
                    if (!handsBusy)
                        startActivity(*p, Activity::Talk, 1e6f);
                } else if (!handsBusy) {
                    startActivity(*p, rng.chance(0.2f) ? Activity::Laugh : Activity::Listen, 1e6f);
                }
                p->activityBlend = std::min(p->activityBlend, 0.3f); // ease into the new clip
            }
        }
        if (s.kind == Kind::Argument && s.escalateAt > 0.0f && m_time >= s.escalateAt && live.size() >= 2) {
            // It boils over: one shoves the other, then storms off.
            s.escalateAt = -1.0f;
            Pedestrian& a = *live[0];
            Pedestrian& b = *live[1];
            glm::vec2 dir = flat(b.position) - flat(a.position);
            dir = glm::length(dir) > 1e-3f ? glm::normalize(dir) : glm::vec2(0, 1);
            motion::Hit h;
            h.kind = motion::Hit::Kind::Push;
            h.bone = Chest;
            h.impulse = glm::vec3(dir.x, 0.06f, dir.y) * 115.0f;
            endActivity(a, false);
            a.state = S::Walking;
            a.stateTime = 0.0f;
            stagger(b, h);
            s.until = m_time; // it's over
            // Everyone nearby turns to look.
            for (auto& op : m_people) {
                Pedestrian& o = *op;
                if (&o == &a || &o == &b || o.role != Pedestrian::Role::Civilian)
                    continue;
                if (glm::length(flat(o.position) - flat(b.position)) < 16.0f && calmState(o.state)) {
                    o.lookPoint = b.position + glm::vec3(0.0f, 1.4f, 0.0f);
                    o.lookWant = 3.5f; // > 1: held for a few seconds
                }
            }
        }
        // Who's looking at whom.
        for (Pedestrian* p : live) {
            Pedestrian* target = nullptr;
            if (s.kind == Kind::Group && s.speaker) {
                if (p->id != s.speaker)
                    target = find(s.speaker);
                else if (live.size() > 1)
                    target = live[size_t(uint32_t(m_time * 0.4f + float(p->id)) % live.size())];
                if (target == p)
                    target = nullptr;
            } else if (s.kind == Kind::Busker && p->id != s.members.front()) {
                target = find(s.members.front());
            } else if (s.kind == Kind::Argument || (s.kind == Kind::Bench && live.size() > 1)) {
                target = live[0] == p ? (live.size() > 1 ? live[1] : nullptr) : live[0];
            }
            if (target && p->lookWant <= 1.0f) {
                p->lookPoint = target->bones[Head].position;
                p->lookWant = s.kind == Kind::Bench ? 0.6f : 1.0f;
            }
        }
    }

    for (auto& pp : m_people) {
        Pedestrian& p = *pp;
        // Done with their scenario point (or called away from it).
        if (p.toPoint && p.state != S::Walking) {
            p.toPoint = false;
            p.pointKey = 0;
        } else if (p.pointKey && !p.toPoint && p.state != S::Idle) {
            p.pointKey = 0;
        }
        // Sitting down on a seat they walked up to.
        if (p.state == S::Idle && p.seatHeight > 0.05f && p.sitBlend < 1.0f && p.rising <= 0.0f)
            p.sitBlend = std::min(1.0f, p.sitBlend + dt / std::max(0.4f, motion::sitDownSeconds()));
        // Walking by: now and then they stop at something on the way.
        if (ambient && p.state == S::Walking && !p.pointKey && m_time >= p.nextPointLook) {
            p.nextPointLook = m_time + 2.0f + float(p.id % 7u) * 0.15f;
            lookForPoint(w, p);
        }
        p.activityTime += dt;
        if (p.activity != Activity::None && calmState(p.state))
            p.activityBlend = std::min(1.0f, p.activityBlend + dt / 0.6f);
        // Friends walking together stop together: the one who stopped talks, the other listens.
        if (p.follow && p.state == S::Idle) {
            if (Pedestrian* l = find(p.follow); l && l->state == S::Idle) {
                if (!p.facePoint) {
                    p.facePoint = true;
                    l->facePoint = true;
                    startActivity(p, Activity::Listen, 0.0f);
                    if (l->activity == Activity::None || !motion::activityInfo(l->activity).walkable)
                        startActivity(*l, Activity::Talk, l->activityFor > 0.0f ? l->activityFor : 8.0f);
                }
                p.faceTo = flat(l->position);
                l->faceTo = flat(p.position);
                p.lookPoint = l->bones[Head].position;
                l->lookPoint = p.bones[Head].position;
                p.lookWant = l->lookWant = 1.0f;
            }
        } else if (p.follow && p.facePoint && p.state != S::Idle) {
            p.facePoint = false;
            if (p.activity == Activity::Listen)
                p.activity = Activity::None;
        }
        // Glancing at the player when they come close (and not already looking at someone).
        if (p.role == Pedestrian::Role::Civilian && calmState(p.state) && p.lookWant <= 1.0f && !p.scene) {
            const glm::vec2 to = player - flat(p.position);
            const float dist = glm::length(to);
            const bool curious = (p.seed >> 11) % 3u != 0u;
            const float ahead = dist > 1e-3f ? glm::dot(to / dist, heading(p.yaw)) : 1.0f;
            if (curious && dist < 7.0f && ahead > -0.2f && std::abs(m_player.y - p.position.y) < 2.0f) {
                p.lookPoint = m_player + glm::vec3(0.0f, 1.55f, 0.0f);
                p.lookWant = 0.85f * std::clamp((7.0f - dist) / 3.0f, 0.0f, 1.0f);
            } else if (!(p.follow || p.facePoint)) {
                p.lookWant = 0.0f;
            }
        }
        if (p.lookWant > 1.0f)
            p.lookWant = std::max(1.0f, p.lookWant - dt); // something caught their eye: held a few seconds
        const float want = std::min(p.lookWant, 1.0f);
        p.lookWeight += (want - p.lookWeight) * std::min(1.0f, dt * 3.0f);
        if (p.dog)
            stepDog(w, p, dt);
    }

    // Dropped things fall and lie there.
    for (size_t i = 0; i < m_dropped.size();) {
        DroppedProp& d = m_dropped[i];
        d.age += dt;
        if (d.age > 150.0f || glm::length(flat(d.position) - player) > range + 20.0f) {
            m_dropped.erase(m_dropped.begin() + std::ptrdiff_t(i));
            continue;
        }
        if (!d.resting) {
            d.velocity.y -= 9.81f * dt;
            d.position += d.velocity * dt;
            d.tilt += dt * 7.0f;
            const float g = groundY(w, flat(d.position));
            if (d.position.y <= g + 0.03f) {
                d.position.y = g + 0.03f;
                if (std::abs(d.velocity.y) < 1.2f) {
                    d.resting = true;
                    d.tilt = 1.5708f; // on its side
                } else {
                    d.velocity *= glm::vec3(0.5f, -0.3f, 0.5f);
                }
            }
        }
        ++i;
    }
}

// ---- Scenario points and the population table ------------------------------------

PopRow PedestrianSystem::populationAt(const World& w, glm::vec2 at) const
{
    return population().at(popDistrict(w, at), hour);
}

const std::vector<ScenarioPoint>& PedestrianSystem::blockPoints(const World& w, int bx, int bz)
{
    const uint64_t key = (uint64_t(uint32_t(bx)) << 32) | uint32_t(bz);
    auto it = m_points.find(key);
    if (it != m_points.end())
        return it->second;
    if (m_points.size() > 256) {
        // Forget the blocks far from the player.
        const int pbx = w.blockX(m_player.x), pbz = w.blockZ(m_player.z);
        for (auto i = m_points.begin(); i != m_points.end();) {
            const int kx = int(int32_t(uint32_t(i->first >> 32))), kz = int(int32_t(uint32_t(i->first)));
            if (std::max(std::abs(kx - pbx), std::abs(kz - pbz)) > 4)
                i = m_points.erase(i);
            else
                ++i;
        }
    }
    std::vector<ScenarioPoint> points;
    scenarioPointsForBlock(w, bx, bz, points);
    return m_points.emplace(key, std::move(points)).first->second;
}

int PedestrianSystem::pointUsers(uint32_t key) const
{
    int n = 0;
    for (const auto& p : m_people)
        if (p->pointKey == key)
            ++n;
    return n;
}

int PedestrianSystem::peopleAtPoints() const
{
    int n = 0;
    for (const auto& p : m_people)
        if (p->pointKey && !p->toPoint && p->state == Pedestrian::State::Idle)
            ++n;
    return n;
}

void PedestrianSystem::lookForPoint(const World& w, Pedestrian& p)
{
    if (p.role != Pedestrian::Role::Civilian || p.follow || p.dog || p.jogger || p.scene || p.stationed || p.hidden ||
        p.fear > 0.3f || p.injury > 0.1f || p.carry == Prop::Suitcase)
        return;
    for (const auto& o : m_people)
        if (o->follow == p.id)
            return; // a friend alongside: they keep walking together
    const glm::vec2 pos = flat(p.position);
    const PopRow row = populationAt(w, pos);
    const PopDistrict pd = popDistrict(w, pos);
    Random rng(hashOf(p.seed, uint64_t(m_time * 4.0f), 0x9017B));
    const glm::vec2 ahead = heading(p.yaw);
    for (const ScenarioPoint& sp : blockPoints(w, p.bx, p.bz)) {
        const glm::vec2 to = sp.at - pos;
        const float d = glm::length(to);
        if (d < 1.2f || d > 10.0f || glm::dot(to / d, ahead) < 0.35f)
            continue;
        const PointInfo& info = pointInfo(sp.kind);
        if (!pointOpen(sp.kind, hour, pd))
            continue;
        const int users = pointUsers(sp.key);
        if (users >= int(info.capacity))
            continue;
        // Mostly on their own; a free seat beside someone is fine too.
        if (!rng.chance(info.use * row.stops * (users ? 0.5f : 1.0f)))
            continue;
        const glm::vec2 along(sp.face.y, -sp.face.x);
        p.pointKey = sp.key;
        p.toPoint = true;
        p.pointAt = sp.at + along * (users ? 0.5f * sp.spread : (info.capacity >= 2 ? -0.5f * sp.spread : 0.0f));
        p.pointYaw = yawToward(sp.face);
        p.pointSeat = info.seat;
        p.pointStay = rng.range(info.stayMin, info.stayMax);
        int acts = 0;
        while (acts < 3 && info.acts[acts] != Activity::None)
            ++acts;
        p.pointAct = info.acts[rng.range(0, std::max(acts, 1) - 1)];
        p.onBoothPhone = sp.kind == PointKind::Payphone;
        // Already busy with a coffee or the phone on a bench: they keep it.
        if (info.seat >= 0.0f && p.activity != Activity::None && motion::activityInfo(p.activity).walkable)
            p.pointAct = p.activity;
        ++m_pointVisits;
        return;
    }
}

void PedestrianSystem::stepDog(const World& w, Pedestrian& p, float dt)
{
    using S = Pedestrian::State;
    const glm::vec2 owner = flat(p.position);
    const glm::vec2 fwd = heading(p.yaw), right(fwd.y, -fwd.x);
    const float ownerSpeed = glm::length(p.velocity);
    glm::vec2 dog = flat(p.dogPos);
    glm::vec2 target;
    float maxSpeed = std::max(1.3f, ownerSpeed * 1.25f);
    const Pedestrian* handler = p.dogHandler ? find(p.dogHandler) : nullptr;
    if (handler) {
        // On the catch pole: walks at the officer's side, a pole's length off.
        const glm::vec2 hf = heading(handler->yaw), hr(hf.y, -hf.x);
        target = flat(handler->position) + hf * 0.5f + hr * 1.1f;
        maxSpeed = std::max(1.2f, glm::length(handler->velocity) * 1.4f);
    } else if (p.state == S::Down || p.state == S::Ragdoll || p.wounds.dead) {
        // Stays by them.
        target = flat(p.bones[Pelvis].position) + right * 0.8f;
        maxSpeed = 1.0f;
    } else if (ownerSpeed > 0.4f) {
        target = owner + fwd * 1.15f + right * 0.45f;
        p.dogSniff = 0.0f;
    } else {
        // Sniffing about while they wait.
        p.dogSniff += dt;
        const float a = p.yaw + 1.2f * std::sin(p.dogSniff * 0.35f + float(p.id));
        target = owner + heading(a) * 1.3f;
        maxSpeed = 0.7f;
    }
    glm::vec2 d = target - dog;
    const float dist = glm::length(d);
    const float speed = std::min(maxSpeed, dist * 2.2f);
    glm::vec2 v = dist > 1e-3f ? d / dist * speed : glm::vec2(0.0f);
    dog += v * dt;
    // The lead (or the catch pole).
    const glm::vec2 holder = handler ? flat(handler->position) : owner;
    const float reach = handler ? 1.5f : 1.9f;
    const glm::vec2 lead = dog - holder;
    const float len = glm::length(lead);
    if (len > reach)
        dog = holder + lead / len * reach;
    const float moved = glm::length(dog - flat(p.dogPos));
    p.dogSpeed = dt > 0.0f ? moved / dt : 0.0f;
    if (p.dogSpeed > 0.15f) {
        const float want = yawToward(dog - flat(p.dogPos));
        p.dogYaw += std::clamp(wrapPi(want - p.dogYaw), -dt * 6.0f, dt * 6.0f);
    }
    p.dogPhase = std::fmod(p.dogPhase + moved / 1.1f, 1.0f);
    p.dogPos = {dog.x, groundY(w, dog), dog.y};
}

// ---- Following a friend ---------------------------------------------------------

bool PedestrianSystem::followLeader(Pedestrian& p, glm::vec2& want, float& faceYaw, bool& faceSet)
{
    Pedestrian* l = find(p.follow);
    if (!l)
        return false;
    const glm::vec2 lfwd = heading(l->yaw), right(lfwd.y, -lfwd.x);
    const glm::vec2 spot = flat(l->position) + right * p.followSide - lfwd * 0.1f;
    const glm::vec2 d = spot - flat(p.position);
    const float lspeed = glm::length(l->velocity);
    want = l->velocity + d * 2.5f;
    const float len = glm::length(want);
    const float cap = lspeed + 0.9f;
    if (len > cap)
        want *= cap / len;
    if (lspeed > 0.3f) {
        faceYaw = l->yaw;
        faceSet = true;
    }
    return true;
}

// ---- Poses ---------------------------------------------------------------------------

// Sitting, the legs are placed here rather than taken from the clip: the sitting clips were made
// for one seat height and one body, and on anyone else, or a stool or a bench, their knees and
// shins twisted and folded (the trouser legs crumpling with them) and the feet tipped into the
// floor. Thighs out over the seat, a little apart, knees bent, shins down, feet flat: on the floor
// for a chair or a bench, on the footring for a high stool. Each leg is a two-bone reach from the
// hip to where its ankle goes, worked out in the frame they face.
//
// Where the ankle goes comes from how real people sit (and is held to it by InteriorChecks' "seats
// fit the people on them" for every seat height in the game, short and tall people alike): the shin
// near enough upright under the knee, the feet a touch out in front, and the thigh taking up the
// rest of the height, sloping down off a high seat, rising a little off a low one. On a chair the
// knee comes out at 90-110 degrees, on a sofa or a lounge chair the feet go further out and it opens
// to 110-130; on a stool the heels hook on its ring, which sits about 0.48 m under the seat as on real
// ones (a counter stool's 0.19 m up, a bar stool's 0.27-0.32), so the knee bends about as at a chair
// rather than folding up under them. The old placing hooked the heels at a fixed 0.32 m ring right
// under the hips, which bent the knees to 55 degrees, "people sitting on chairs with scrunched up knees".
float PedestrianSystem::footrestHeight(float seat)
{
    return seat > kStoolSeat ? std::clamp(seat - 0.48f, 0.18f, 0.34f) : 0.0f;
}

void PedestrianSystem::seatedLegs(const Pedestrian& p, HumanoidPose& pose) const
{
    const HumanoidRig& rig = rigOf(p);
    std::array<BoneTransform, BoneCount> at;
    rig.poseToWorld(pose, glm::vec3(0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), at);
    const float ankleUp = rig.restJoint(FootL).y; // the ankle over the sole, standing
    const bool stool = p.seatHeight > kStoolSeat;
    const float rest = stool && p.footrest >= 0.0f ? p.footrest : footrestHeight(p.seatHeight);
    auto rx = [](float a) { return glm::angleAxis(a, glm::vec3(1.0f, 0.0f, 0.0f)); };
    auto ry = [](float a) { return glm::angleAxis(a, glm::vec3(0.0f, 1.0f, 0.0f)); };
    const glm::quat pelvisInv = glm::inverse(pose.local[Pelvis]);
    // A little each person's own: how far apart the knees are, how far out the feet.
    const float own = float((uint32_t(p.seed) >> 5) % 100u) / 100.0f;
    for (int side = 0; side < 2; ++side) {
        const int thigh = side == 0 ? ThighL : ThighR, shin = side == 0 ? ShinL : ShinR, foot = side == 0 ? FootL : FootR;
        const float lt = rig.boneLength(thigh), ls = rig.boneLength(shin);
        const glm::vec3 hip = at[size_t(thigh)].position;
        // The ankle over the floor or the ring (a hooked heel sits it lower over the bar than a flat foot).
        const float up = rest + (stool ? ankleUp * 0.75f : ankleUp);
        const float drop = hip.y - up;
        // The shin's lean from upright (radians, + the ankle back under the knee): on a chair the feet a
        // touch out in front, one leg a little more than the other; on a ring the heel a little back.
        const float lean = stool ? 0.12f + 0.06f * own : -(0.06f + 0.12f * own) - (side == 0 ? 0.0f : 0.05f);
        // The thigh's slope (radians, + down toward the knee) that leaves the shin at that lean; within
        // what a hip does sitting: up to 0.25 rad above level off a low seat, 0.75 below off a high one.
        const float sinT = std::clamp((drop - ls * std::cos(lean)) / lt, std::sin(-0.25f), std::sin(0.75f));
        const float tilt = std::asin(sinT);
        // A low seat: the thigh can't rise any further, so the feet go further out (the shin leans forward).
        float shinLean = lean;
        const float rest2 = (drop - lt * sinT) / ls;
        if (rest2 < std::cos(lean) && rest2 > -1.0f)
            shinLean = stool ? std::acos(std::min(rest2, 1.0f)) : -std::acos(std::min(rest2, 1.0f));
        const float forward = lt * std::cos(tilt) - ls * std::sin(shinLean);
        glm::vec2 h(0.0f, hip.y), a(forward, up); // (forward of the hip, up off the floor)
        glm::vec2 d = a - h;
        float len = glm::length(d);
        const float lo = std::abs(lt - ls) + 0.02f, hi = (lt + ls) * 0.995f;
        if (len > hi) { // can't reach (a short person on a tall stool): the foot hangs, toward it
            d *= hi / len;
            len = hi;
        } else if (len < lo) {
            d *= lo / std::max(len, 1e-4f);
            len = lo;
        }
        const glm::vec2 dir = d / len;
        // The knee on the upper, forward side of the line from hip to ankle.
        const float cosA = std::clamp((lt * lt + len * len - ls * ls) / (2.0f * lt * len), -1.0f, 1.0f);
        const float alpha = std::acos(cosA);
        const glm::vec2 up90(-dir.y, dir.x); // dir turned toward up/forward
        const glm::vec2 tdir = dir * std::cos(alpha) + up90 * std::sin(alpha) * (dir.x * up90.y - dir.y * up90.x > 0.0f ? 1.0f : -1.0f);
        const glm::vec2 knee = tdir * lt;
        const glm::vec2 sdir = glm::normalize(d - knee);
        // A bone's rest direction is straight down; rx(angle) swings it forward for a negative angle.
        auto pitchOf = [](glm::vec2 v) { return -std::atan2(v.x, -v.y); };
        const float splay = (side == 0 ? 1.0f : -1.0f) * (0.10f + 0.08f * own);
        const glm::quat T = ry(splay) * rx(pitchOf(tdir));
        const glm::quat S = ry(splay) * rx(pitchOf(sdir));
        const glm::quat F = ry(splay * 1.6f); // feet flat, toes turned out a touch more than the knees
        pose.local[size_t(thigh)] = pelvisInv * T;
        pose.local[size_t(shin)] = glm::inverse(T) * S;
        // On a chair the foot lies flat on the floor; on a stool's ring the heel hooks on and the foot
        // follows the shin back, the toes a touch up (flat there would bend the ankle past a real one).
        pose.local[size_t(foot)] = stool ? rx(-0.12f) * ry(splay * 0.6f) : glm::inverse(S) * F;
    }
}

void PedestrianSystem::ambientPose(Pedestrian& p, HumanoidPose& pose, float dt)
{
    (void)dt;
    using S = Pedestrian::State;
    const uint32_t seed = uint32_t(p.seed);
    const float scale = rigOf(p).height() / 1.78f;
    if (p.state == S::Idle) {
        HumanoidPose act = pose;
        const auto& info = motion::activityInfo(p.activity);
        if (p.rising > 0.0f) {
            // Getting up off the seat.
            const float dur = motion::standUpSeconds();
            const float t = 1.0f - p.rising / dur;
            if (motion::standUpPose(t, act)) {
                HumanoidPose seat;
                motion::sitAt(Activity::Sit, seed, p.seatHeight, scale, seat);
                act.pelvisOffset.y += seat.pelvisOffset.y * (1.0f - std::clamp(t * 1.6f, 0.0f, 1.0f));
                pose = act;
            }
            return;
        }
        if (p.seatHeight > 0.05f && p.sitBlend < 1.0f) {
            // Sitting down (on a bench they walked up to).
            const float t = p.sitBlend;
            if (motion::sitDownPose(t, act)) {
                HumanoidPose seat;
                motion::sitAt(Activity::Sit, seed, p.seatHeight, scale, seat);
                act.pelvisOffset.y += seat.pelvisOffset.y * std::clamp((t - 0.375f) * 1.6f, 0.0f, 1.0f);
                pose = act;
            }
            return;
        }
        if (p.seatHeight >= 0.0f) {
            // Sitting: the seated clip, with what's in their hands layered on.
            const Activity base = info.seated ? p.activity : Activity::Sit;
            if (motion::activityPose(base, p.activityTime + float(p.id % 17u), seed, act)) {
                if (base != Activity::SitGround)
                    motion::sitAt(base, seed, p.seatHeight, scale, act);
                if (!info.seated && p.activity != Activity::None)
                    motion::layerActivity(p.activity, p.activityTime, seed, act, 1.0f);
                if (p.seatPose == 1 || p.seatPose == 2) {
                    // How they hold themselves (Pedestrian::seatPose), over the clip's slouch; the head kept level.
                    auto rx = [](float a) { return glm::angleAxis(a, glm::vec3(1.0f, 0.0f, 0.0f)); };
                    const float sway = 0.03f * std::sin(p.activityTime * 0.7f + float(p.id % 13u));
                    if (p.seatPose == 1) { // back against the cushions, at ease
                        act.local[Spine] = rx(-0.26f + sway) * act.local[Spine];
                        act.local[Chest] = rx(-0.12f) * act.local[Chest];
                        act.local[Head] = rx(0.3f) * act.local[Head];
                    } else { // sat up
                        act.local[Spine] = rx(-0.15f + sway) * act.local[Spine];
                        act.local[Chest] = rx(-0.06f) * act.local[Chest];
                        act.local[Head] = rx(0.16f) * act.local[Head];
                    }
                }
                seatedLegs(p, act);
                pose = act;
            }
            return;
        }
        if (p.activity == Activity::None)
            return;
        if (info.walkable || p.activity == Activity::Eat) {
            // Hands only: their own idle stance underneath.
            motion::layerActivity(p.activity, p.activityTime, seed, pose, p.activityBlend);
        } else if (motion::activityPose(p.activity, p.activityTime, seed, act)) {
            const float k = p.activityBlend * p.activityBlend * (3.0f - 2.0f * p.activityBlend);
            pose = blendPoses(pose, act, k);
        }
        return;
    }
    // On the move: hand activities layered onto the walk (not when running).
    if (p.activity != Activity::None && motion::activityInfo(p.activity).walkable && p.loco.speed < 2.2f)
        motion::layerActivity(p.activity, p.activityTime, seed, pose, p.activityBlend * 0.95f);
}

} // namespace sandbox
