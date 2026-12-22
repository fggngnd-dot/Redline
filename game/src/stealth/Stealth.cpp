#include "stealth/Stealth.h"
#include "springfield/StreetDressing.h"

#include "Player.h"
#include "Random.h"
#include "power/PowerGrid.h"
#include "services/Services.h"

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>

#include <algorithm>
#include <cstdlib>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox::stealth {

namespace {

constexpr float kPi = 3.14159265f;
const glm::vec3 kDumpsterHalf{0.93f, 0.62f, 0.52f}; // across, up, depth

glm::vec2 xz(const glm::vec3& v) { return {v.x, v.z}; }
glm::vec2 facingOf(float yaw) { return {std::sin(yaw), std::cos(yaw)}; }
float smooth01(float x)
{
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}
bool calm(Pedestrian::State s)
{
    using S = Pedestrian::State;
    return s == S::Walking || s == S::Idle || s == S::Investigating || s == S::Startled;
}
bool upright(Pedestrian::State s)
{
    using S = Pedestrian::State;
    return s != S::Ragdoll && s != S::Down && s != S::Carried && s != S::GettingUp;
}
bool isBody(const Pedestrian& p)
{
    using S = Pedestrian::State;
    // Only the player's doing: anyone else's victims are already somebody's call.
    return p.hurtByPlayer && (p.state == S::Down || (p.state == S::Ragdoll && p.injury > 0.55f)) && !p.hidden;
}

// What the player is doing that's worth noticing, how alarming it is, and
// how far it can push someone's meter on its own.
struct Act {
    float level = 0.0f;
    float cap = 0.0f;
    StealthAlert::Kind kind = StealthAlert::Kind::SawWeapon;
    std::string what;
};

constexpr float kGlanceMeter = 0.15f; // what hearing someone alone can do (below Suspicious)
constexpr float kWeaponFill = 2.2f;   // weapons register this much faster than odd behaviour

Act actOf(const StealthInputs& in, float nearest)
{
    Act a;
    using W = combat::WeaponClass;
    if (in.hidden || in.inCar)
        return a;
    if (in.drawn != W::None) {
        const bool gun = in.drawn != W::Melee && in.drawn != W::Bow;
        a.level = in.aiming ? 1.0f : gun ? 0.85f : 0.55f;
        a.cap = 1.0f;
        a.kind = StealthAlert::Kind::SawWeapon;
        a.what = gun ? "someone with a gun" : "someone with a weapon";
    }
    if (in.trespassing >= 0 && a.level < 0.65f) {
        a.level = 0.65f;
        a.cap = 1.0f;
        a.kind = StealthAlert::Kind::SawProwler;
        a.what = "a prowler inside the fence at the ComEdy substation";
    }
    if (in.inTakedown) {
        a.level = 1.0f;
        a.cap = 1.0f;
        a.kind = StealthAlert::Kind::SawWeapon;
        a.what = "someone attacking a person";
    }
    // Creeping about close to people is odd, but not a crime.
    if (a.level <= 0.0f && in.crouched && nearest < 9.0f) {
        a.level = 0.3f;
        a.cap = 0.5f;
        a.kind = StealthAlert::Kind::SawProwler;
        a.what = "someone creeping about";
    }
    return a;
}

} // namespace

const char* alertName(Alert a)
{
    switch (a) {
    case Alert::Unaware: return "unaware";
    case Alert::Suspicious: return "suspicious";
    case Alert::Investigating: return "investigating";
    case Alert::Alerted: return "alerted";
    }
    return "";
}

Stealth::Stealth() = default;
Stealth::~Stealth() = default;

void Stealth::clear(redline::physics::PhysicsWorld& physics)
{
    for (Dumpster& d : m_dumpsters)
        if (!d.body.IsInvalid())
            physics.removeAndDestroy(d.body);
    m_dumpsters.clear();
    m_watchers.clear();
    m_cameras.clear(); // another town, or another year's: placed again
    m_camerasPlaced = false;
    m_alerts.clear();
    m_placedAround = glm::vec3(1e9f);
    m_hiddenIn = -1;
    m_victim = 0;
}

std::vector<StealthAlert> Stealth::takeAlerts()
{
    std::vector<StealthAlert> out;
    out.swap(m_alerts);
    return out;
}

std::vector<std::string> Stealth::takeMessages()
{
    std::vector<std::string> out;
    out.swap(m_messages);
    return out;
}

float Stealth::lightAt(const World& world, const power::PowerGrid* grid, const glm::vec3& p, float daylight)
{
    const glm::vec2 q{p.x, p.z};
    const float power = grid ? grid->power(q) : 1.0f;
    // Street lights, shop windows and the glow of the city: brighter downtown.
    const float density = world.density(q);
    const float artificial = density > 0.05f ? 0.2f + 0.32f * std::min(1.0f, density * 1.2f) : 0.04f;
    const float moon = 0.07f;
    return std::clamp(std::max(daylight, moon + (1.0f - daylight) * artificial * power), 0.0f, 1.0f);
}

float Stealth::sightOf(const World& world, const glm::vec3& eye, float yaw, const glm::vec3& target, float range, float cone,
                       float light, Watcher& w, redline::physics::PhysicsWorld& physics, float time) const
{
    (void)world;
    const glm::vec3 d3 = target - eye;
    const float d = glm::length(d3);
    const float effective = range * (0.28f + 0.72f * light);
    if (d > effective)
        return 0.0f;
    const glm::vec2 to = glm::length(xz(d3)) > 1e-3f ? glm::normalize(xz(d3)) : facingOf(yaw);
    const float dot = glm::dot(to, facingOf(yaw));
    float coneF;
    if (dot >= cone)
        coneF = 1.0f;
    else if (dot > -0.15f)
        coneF = 0.3f * smooth01((dot + 0.15f) / (cone + 0.15f)) + 0.05f; // the corner of the eye
    else
        coneF = d < 1.8f ? 0.35f : 0.0f; // right behind them: they can feel someone there
    if (coneF <= 0.0f)
        return 0.0f;
    const float distF = std::pow(std::clamp(1.0f - (d - 2.5f) / std::max(effective - 2.5f, 1.0f), 0.0f, 1.0f), 1.25f);
    const float lightF = 0.15f + 0.85f * light;
    if (time - w.losAt > 0.25f) {
        // A line of sight (walls, cars on the ground, the dumpster you're behind...).
        const redline::physics::RayHit hit = physics.castRay(eye, target, true);
        w.los = !hit.hit || hit.fraction * d > d - 0.6f;
        w.losAt = time;
    }
    return w.los ? coneF * distF * lightF : 0.0f;
}

void Stealth::placeAround(const World& world, const glm::vec3& player, redline::physics::PhysicsWorld& physics)
{
    // Security cameras: once (they're few). Outside each hand-built place
    // (the bank gets two), and one on each substation's control house.
    if (!m_camerasPlaced && world.springfield() && world.settings().year != 0 && world.settings().year < 1980)
        m_camerasPlaced = true; // nobody was filming the street yet
    if (!m_camerasPlaced) {
        m_camerasPlaced = true;
        for (const PlaceSite& s : world.placeSites()) {
            if (!s.valid())
                continue;
            const glm::vec2 mid{(s.x0 + s.x1) * 0.5f, (s.z0 + s.z1) * 0.5f};
            glm::vec2 front = mid, out{0.0f};
            switch (s.facing) {
            case 0: front.y = s.z0; out = {0, -1}; break;
            case 1: front.y = s.z1; out = {0, 1}; break;
            case 2: front.x = s.x0; out = {-1, 0}; break;
            default: front.x = s.x1; out = {1, 0}; break;
            }
            const glm::vec2 along{out.y, -out.x};
            const float halfWidth = std::abs(glm::dot(glm::vec2(s.x1 - s.x0, s.z1 - s.z0), along)) * 0.5f;
            const int count = s.id == PlaceId::ChasedBankHQ ? 2 : 1;
            for (int k = 0; k < count; ++k) {
                Camera c;
                const float side = (k == 0 ? 1.0f : -1.0f) * std::max(0.0f, halfWidth - 1.2f);
                const glm::vec2 p = front + out * 0.25f + along * side;
                c.position = {p.x, world.settings().kerbHeight + 3.4f, p.y};
                c.yaw = std::atan2(out.x, out.y) + (k == 0 ? -0.35f : 0.35f);
                c.where = std::string("outside ") + placeInfo(s.id).name;
                c.period = 8.0f + float(k) * 2.0f;
                m_cameras.push_back(c);
            }
        }
        const auto& sites = world.utilitySites();
        for (size_t i = 0; i < sites.size(); ++i) {
            const UtilitySite& u = sites[i];
            const glm::vec3 local{-7.85f, 3.0f, -5.45f};
            const glm::vec3 r = glm::mat3_cast(glm::angleAxis(u.yaw, glm::vec3(0, 1, 0))) * local;
            Camera c;
            const float ground = u.urban ? world.settings().kerbHeight : world.groundHeight(u.centre) + 0.3f;
            c.position = glm::vec3(u.centre.x, ground, u.centre.y) + r;
            c.yaw = u.yaw + 0.55f;
            c.sweep = 0.55f;
            c.range = 26.0f;
            c.where = std::string("at ComEdy ") + (i < 9 ? "Substation 0" : "Substation ") + std::to_string(i + 1);
            m_cameras.push_back(c);
        }
    }

    // Dumpsters: against the walls along the sidewalk, near the player.
    if (glm::length(xz(player - m_placedAround)) > 30.0f) {
        m_placedAround = player;
        std::vector<Dumpster> wanted;
        const int cbx = world.blockX(player.x), cbz = world.blockZ(player.z);
        const bool hadDumpsters = !world.springfield() || springfield::streetPropInYear(StreetPropKind::Dumpster, world.settings().year);
        const float sw = world.settings().sidewalkWidth, k = world.settings().kerbHeight;
        for (int bz = cbz - 2; bz <= cbz + 2; ++bz)
            for (int bx = cbx - 2; bx <= cbx + 2; ++bx) {
                if (world.blockKind(bx, bz) != BlockKind::Urban || !hadDumpsters)
                    continue;
                const BlockPlan plan = world.planBlock(bx, bz);
                int slot = 0;
                for (const Lot& lot : plan.lots) {
                    ++slot;
                    if (lot.shop != ShopKind::None || lot.house || lot.place != PlaceId::None || lot.utility)
                        continue;
                    Random rng(hashOf(lot.seed, 0xD0D0));
                    if (!rng.chance(0.24f))
                        continue;
                    // Which side of the lot meets the sidewalk (and a street).
                    glm::vec2 wall, out;
                    if (lot.z0 - plan.z0 < sw + 1.0f && world.roadAlongX(bx, bz)) {
                        wall = {lot.x0 + 1.5f, lot.z0};
                        out = {0, -1};
                    } else if (plan.z1 - lot.z1 < sw + 1.0f && world.roadAlongX(bx, bz + 1)) {
                        wall = {lot.x1 - 1.5f, lot.z1};
                        out = {0, 1};
                    } else if (lot.x0 - plan.x0 < sw + 1.0f && world.roadAlongZ(bx, bz)) {
                        wall = {lot.x0, lot.z1 - 1.5f};
                        out = {-1, 0};
                    } else if (plan.x1 - lot.x1 < sw + 1.0f && world.roadAlongZ(bx + 1, bz)) {
                        wall = {lot.x1, lot.z0 + 1.5f};
                        out = {1, 0};
                    } else {
                        continue;
                    }
                    const glm::vec2 along{out.y, -out.x};
                    const glm::vec2 c = wall + out * (kDumpsterHalf.z + 0.04f) + along * (kDumpsterHalf.x * (out.x + out.y > 0 ? -1.0f : 1.0f));
                    Dumpster d;
                    d.key = (uint64_t(uint32_t(bx + 4096)) << 40) ^ (uint64_t(uint32_t(bz + 4096)) << 16) ^ uint64_t(slot);
                    d.position = {c.x, k, c.y};
                    d.yaw = std::atan2(out.x, out.y);
                    wanted.push_back(d);
                }
            }
        // Keep the ones still wanted (with what's in them), drop the rest.
        std::vector<Dumpster> next;
        for (Dumpster& w : wanted) {
            auto it = std::find_if(m_dumpsters.begin(), m_dumpsters.end(), [&](const Dumpster& o) { return o.key == w.key; });
            if (it != m_dumpsters.end()) {
                next.push_back(*it);
                it->body = JPH::BodyID(); // moved over
                it->key = ~0ull;
            } else {
                next.push_back(w);
            }
        }
        for (size_t i = 0; i < m_dumpsters.size(); ++i)
            if (!m_dumpsters[i].body.IsInvalid())
                physics.removeAndDestroy(m_dumpsters[i].body);
        if (m_hiddenIn >= 0) {
            // The player is in one: make sure it stays (and keep its index right).
            const uint64_t key = m_dumpsters[size_t(m_hiddenIn)].key;
            auto it = std::find_if(next.begin(), next.end(), [&](const Dumpster& o) { return o.key == key; });
            if (it == next.end()) {
                Dumpster keep = m_dumpsters[size_t(m_hiddenIn)];
                keep.body = JPH::BodyID();
                next.push_back(keep);
                it = next.end() - 1;
            }
            m_hiddenIn = int(it - next.begin());
        }
        m_dumpsters = std::move(next);
    }
    // Collision only close by.
    for (Dumpster& d : m_dumpsters) {
        const float dist = glm::length(xz(d.position - player));
        if (dist < 70.0f && d.body.IsInvalid()) {
            JPH::RefConst<JPH::Shape> shape = new JPH::BoxShape(JPH::Vec3(kDumpsterHalf.x, kDumpsterHalf.y, kDumpsterHalf.z), 0.02f);
            d.body = physics.addStatic(shape, d.position + glm::vec3(0.0f, kDumpsterHalf.y + 0.12f, 0.0f),
                                       glm::angleAxis(d.yaw, glm::vec3(0, 1, 0)));
        } else if (dist > 100.0f && !d.body.IsInvalid()) {
            physics.removeAndDestroy(d.body);
            d.body = JPH::BodyID();
        }
    }
}

void Stealth::handleAct(const World& world, PedestrianSystem& people, Player& player, const StealthInputs& in, float time)
{
    (void)world;
    m_prompt = {};
    // In a dumpster: F climbs out.
    if (m_hiddenIn >= 0) {
        m_prompt.text = "F: climb out";
        if (in.act) {
            Dumpster& d = m_dumpsters[size_t(m_hiddenIn)];
            const glm::vec2 out = facingOf(d.yaw);
            const glm::vec3 feet = d.position + glm::vec3(out.x, 0.0f, out.y) * (kDumpsterHalf.z + 0.75f);
            player.unhide(feet + glm::vec3(0.0f, 0.05f, 0.0f), d.yaw);
            d.lidTime = time;
            m_hiddenIn = -1;
            m_messages.push_back("Out of the dumpster");
        }
        return;
    }
    if (!in.onFoot || in.inTakedown || m_victim)
        return;
    const glm::vec2 me = xz(in.feet);
    const glm::vec2 fwd = facingOf(in.yaw);

    // 1. A takedown: someone close, in front of you, with their back to you, who hasn't clocked you.
    Pedestrian* victim = nullptr;
    float best = 1.9f;
    for (auto& pp : people.people()) {
        Pedestrian& p = *pp;
        if (p.hidden || !upright(p.state) || p.state == Pedestrian::State::Carried)
            continue;
        if (p.role != Pedestrian::Role::Civilian && p.role != Pedestrian::Role::Officer)
            continue;
        const glm::vec2 to = xz(p.position) - me;
        const float d = glm::length(to);
        if (d > best || d < 0.2f)
            continue;
        const glm::vec2 dir = to / d;
        if (glm::dot(dir, fwd) < 0.45f || glm::dot(facingOf(p.yaw), dir) < 0.15f)
            continue; // not in front of you, or they're facing you
        auto it = m_watchers.find(p.id);
        if (it != m_watchers.end() && (it->second.meter > 0.6f && it->second.seeing > 0.05f))
            continue; // they're watching you
        victim = &p;
        best = d;
    }
    if (victim) {
        using W = combat::WeaponClass;
        const bool armed = in.drawn == W::Melee;
        m_prompt.text = armed ? "F: take down (lethal)" : "F: take down (choke out)";
        if (in.act) {
            m_victim = victim->id;
            m_takedownArmed = armed;
            m_takedownLeft = armed ? 0.75f : 1.6f;
            const glm::vec2 dir = glm::normalize(xz(victim->position) - me);
            const float yaw = std::atan2(dir.x, dir.y);
            m_victimYaw = yaw; // facing away from the player
            m_victimSpot = in.feet + glm::vec3(dir.x, 0.0f, dir.y) * 0.55f;
            m_victimSpot.y = victim->position.y;
            player.startTakedown(yaw, m_takedownLeft);
            victim->state = Pedestrian::State::Investigating;
            victim->orders = {};
            victim->stateTime = 0.0f;
        }
        return;
    }

    // 2. A body at your feet and a dumpster nearby: in it goes.
    Pedestrian* body = nullptr;
    for (auto& pp : people.people())
        if (isBody(*pp) && !pp->keep && glm::length(xz(pp->position) - me) < 2.0f)
            body = pp.get();
    int nearDumpster = -1;
    float dumpDist = 1e9f;
    for (size_t i = 0; i < m_dumpsters.size(); ++i) {
        const Dumpster& d = m_dumpsters[i];
        const glm::vec2 front = xz(d.position) + facingOf(d.yaw) * (kDumpsterHalf.z + 0.6f);
        const float dist = glm::length(front - me);
        if (dist < dumpDist) {
            dumpDist = dist;
            nearDumpster = int(i);
        }
    }
    if (body && nearDumpster >= 0 && dumpDist < 5.0f) {
        m_prompt.text = "F: put the body in the dumpster";
        if (in.act) {
            Dumpster& d = m_dumpsters[size_t(nearDumpster)];
            ++d.bodies;
            d.lidTime = time;
            people.remove(body->id);
            m_watchers.erase(body->id);
            m_messages.push_back("Body hidden in the dumpster");
        }
        return;
    }
    // 3. Hide in a dumpster.
    if (nearDumpster >= 0 && dumpDist < 1.3f) {
        m_prompt.text = "F: hide in the dumpster";
        if (in.act) {
            Dumpster& d = m_dumpsters[size_t(nearDumpster)];
            m_hiddenIn = nearDumpster;
            m_hiddenSince = time;
            d.lidTime = time;
            // Who saw you get in?
            m_hiddenSeen = 0.0f;
            for (auto& [id, w] : m_watchers)
                if (w.seeing > 0.05f && !w.camera)
                    m_hiddenSeen = std::max(m_hiddenSeen, w.meter);
            player.hide(d.position + glm::vec3(0.0f, 0.3f, 0.0f), d.yaw + kPi);
            m_messages.push_back(m_hiddenSeen > 0.5f ? "Hiding... but someone saw you get in" : "Hiding in the dumpster");
        }
    }
}

void Stealth::stepTakedown(PedestrianSystem& people, Player& player, float time, float dt)
{
    (void)time;
    if (!m_victim)
        return;
    Pedestrian* v = people.find(m_victim);
    if (!v || !upright(v->state)) {
        m_victim = 0;
        return;
    }
    if (!player.inTakedown() && m_takedownLeft > 0.15f) {
        // Interrupted (knocked over): they break free, and they know what happened.
        Watcher& w = m_watchers[v->id];
        w.id = v->id;
        w.meter = 1.0f;
        w.state = Alert::Alerted;
        w.fired = true;
        m_alerts.push_back({StealthAlert::Kind::SawWeapon, v->id, player.feet(), "someone who attacked them", false});
        v->state = Pedestrian::State::Walking;
        m_victim = 0;
        return;
    }
    // Held in front of you, struggling, while the hold lasts.
    m_takedownLeft -= dt;
    v->position.x = m_victimSpot.x;
    v->position.z = m_victimSpot.z;
    v->velocity = glm::vec2(0.0f);
    v->state = Pedestrian::State::Investigating;
    v->orders.hasGoal = false;
    v->orders.hasFace = true;
    v->orders.face = m_victimSpot + glm::vec3(std::sin(m_victimYaw), 1.5f, std::cos(m_victimYaw)) * 3.0f;
    v->yaw = m_victimYaw;
    if (m_takedownLeft <= 0.0f) {
        const glm::vec3 back = glm::vec3(-std::sin(m_victimYaw), 0.0f, -std::cos(m_victimYaw));
        // Choked out: down and out cold (they'll stay down). A blow: dead.
        v->hurtByPlayer = true;
        people.injure(*v, back * 0.8f + glm::vec3(0.0f, -0.4f, 0.0f), m_takedownArmed ? 1.0f : 0.58f);
        m_messages.push_back(m_takedownArmed ? "Taken out" : "Choked out cold");
        m_victim = 0;
        // A scuffle: anyone right there hears it.
        for (auto& [id, w] : m_watchers)
            if (!w.camera && id != v->id) {
                if (Pedestrian* o = people.find(id); o && glm::length(o->position - v->position) < 6.0f) {
                    w.meter = std::max(w.meter, std::min(w.meter + 0.35f, 0.6f));
                    w.lastKnown = v->position;
                    w.lastSaw = std::max(w.lastSaw, 0.0f);
                }
            }
    }
}

void Stealth::stepWatchers(const World& world, const power::PowerGrid* grid, PedestrianSystem& people,
                           const EmergencyServices* services, redline::physics::PhysicsWorld& physics, const StealthInputs& in,
                           float time, float dt)
{
    using S = Pedestrian::State;
    const glm::vec3 target = in.crouched ? in.feet + glm::vec3(0.0f, 0.9f, 0.0f) : in.chest;
    // The nearest civilian, for "creeping about" (odd only close up).
    float nearest = 1e9f;
    for (const auto& pp : people.people())
        if (pp->role == Pedestrian::Role::Civilian && upright(pp->state) && !pp->hidden)
            nearest = std::min(nearest, glm::length(xz(pp->position - in.feet)));
    const Act act = actOf(in, nearest);

    // How the player shows: light, how they move.
    m_light = lightAt(world, grid, in.feet + glm::vec3(0.0f, 1.0f, 0.0f), in.daylight);
    const float speed = glm::length(xz(in.velocity));
    float stance = in.crouched ? (speed > 1.0f ? 0.55f : 0.42f) : speed > 5.0f ? 1.25f : speed > 2.5f ? 1.0f : 0.85f;
    if (in.inCar)
        stance = 1.0f;
    m_visibility = in.hidden ? 0.0f : stance * (0.15f + 0.85f * m_light);
    m_noise = in.hidden || in.inCar ? 0.0f
            : in.crouched ? (speed > 1.0f ? 1.4f : 0.6f)
            : speed > 5.0f ? 15.0f : speed > 2.5f ? 7.5f : speed > 0.3f ? 3.0f : 0.0f;
    const bool hidden = in.hidden || m_hiddenIn >= 0;

    // Bodies that someone could stumble on.
    std::vector<const Pedestrian*> bodies;
    for (const auto& pp : people.people())
        if (isBody(*pp))
            bodies.push_back(pp.get());

    m_highest = 0.0f;
    m_highestAlert = Alert::Unaware;
    int casts = 0;
    auto update = [&](Watcher& w, float sight, float rateScale) {
        w.touched = time;
        w.seeing = sight;
        // A weapon is not a puzzle: it takes a moment to register, not a long stare.
        const float weaponRate = act.kind == StealthAlert::Kind::SawWeapon && act.level >= 0.5f ? kWeaponFill : 1.0f;
        const float gain = hidden ? 0.0f : sight * act.level * fillRate * rateScale * weaponRate;
        if (gain > 1e-4f) {
            // What they're seeing sets how far it can go ("creeping about" only makes them wonder).
            w.cap = act.cap;
            w.weapon = act.kind == StealthAlert::Kind::SawWeapon;
            if (w.meter < act.cap)
                w.meter = std::min(act.cap, w.meter + gain * dt);
            w.lastKnown = in.feet;
            w.lastSaw = time;
        } else if (sight > 0.05f && !hidden) {
            // In view, doing nothing odd now: they keep an eye on you, and slowly relax.
            w.lastKnown = in.feet;
            w.lastSaw = time;
            if (w.meter < 1.0f)
                w.meter = std::max(0.0f, w.meter - drainRate * 0.5f * dt);
        } else if (time - w.lastSaw > 1.5f && w.meter < 1.0f) {
            const float drain = w.state == Alert::Investigating ? drainRate * 0.6f : drainRate;
            w.meter = std::max(0.0f, w.meter - drain * dt);
        } else if (w.meter >= 1.0f && time - w.lastSaw > 12.0f) {
            w.meter = 0.95f; // lost you for good: back down (they stay wary a while)
        }
        // Hearing: running feet nearby make them look round.
        if (!hidden && m_noise > 0.0f && sight < 0.05f) {
            const float range = m_noise * (w.officer ? 1.25f : 1.0f);
            if (Pedestrian* p = people.find(w.id); p && glm::length(xz(p->position - in.feet)) < range) {
                // A glance, nothing more: footsteps alone never make anyone suspicious (playtest:
                // everyone stopping to stare whenever Teo jogged past).
                w.meter = std::max(w.meter, std::min(kGlanceMeter, w.meter + 0.6f * dt));
                w.lastKnown = in.feet;
            }
        }
        const Alert before = w.state;
        if (w.meter >= 0.999f)
            w.state = Alert::Alerted;
        else if (w.meter >= 0.55f || (before == Alert::Investigating && time < w.investigateUntil && w.meter > 0.1f))
            w.state = Alert::Investigating;
        else if (w.meter >= 0.2f)
            w.state = Alert::Suspicious;
        else
            w.state = Alert::Unaware;
        if (w.state == Alert::Alerted && !w.fired && act.level > 0.0f) {
            w.fired = true;
            StealthAlert a;
            a.kind = w.camera ? StealthAlert::Kind::Camera : act.kind;
            a.person = w.id;
            a.where = in.feet;
            a.what = act.what;
            a.officer = w.officer;
            m_alerts.push_back(a);
        }
        if (w.meter < 0.5f)
            w.fired = false;
        if (w.meter > m_highest) {
            m_highest = w.meter;
            m_highestAlert = w.state;
        }
    };

    // People (and officers on foot).
    const float maxRange = std::max(civilianRange, officerRange);
    for (auto& pp : people.people()) {
        Pedestrian& p = *pp;
        if (p.hidden || !upright(p.state) || p.id == m_victim)
            continue;
        const bool officer = p.role == Pedestrian::Role::Officer;
        if (p.role != Pedestrian::Role::Civilian && !officer)
            continue;
        const float dist = glm::length(xz(p.position - in.feet));
        if (dist > maxRange)
            continue;
        Watcher& w = m_watchers[p.id];
        if (w.id == 0) {
            w.id = p.id;
            w.officer = officer;
        }
        const glm::vec3 eye = p.position + glm::vec3(0.0f, 1.62f, 0.0f);
        // Scared people aren't studying anyone; they're already reacting.
        const bool watching = officer ? p.state == S::Responding : calm(p.state) || p.state == S::CallingPolice;
        float sight = 0.0f;
        if (watching && !hidden) {
            if (time - w.losAt > 0.25f && casts >= 24)
                w.losAt = time - 0.2f; // over budget: use the cached line of sight a little longer
            else if (time - w.losAt > 0.25f)
                ++casts;
            sight = sightOf(world, eye, p.yaw, target, officer ? officerRange : civilianRange, 0.5f, m_light, w, physics, time) *
                    stance;
        }
        update(w, sight, officer ? 1.3f : 1.0f);
        // Officers already hunting you: their own spotting counts too (shown the same way).
        if (officer && services)
            w.meter = std::max(w.meter, std::min(1.0f, services->spotted(p.id)));

        // Bodies: a calm civilian who sees one comes over, then calls it in.
        if (!officer && calm(p.state) && w.state != Alert::Alerted && !p.stationed) {
            for (const Pedestrian* b : bodies) {
                if (b->id == w.bodySeen)
                    continue;
                const float bd = glm::length(xz(b->position - p.position));
                if (bd > 28.0f)
                    continue;
                Watcher probe = w;
                const float s = sightOf(world, eye, p.yaw, b->position + glm::vec3(0.0f, 0.3f, 0.0f), 28.0f, 0.4f,
                                        lightAt(world, grid, b->position, in.daylight), probe, physics, time);
                ++casts;
                if (s > 0.0f) {
                    w.bodyMeter += s * 0.8f * dt;
                    if (w.bodyMeter > 0.35f && p.state != S::Investigating) {
                        p.state = S::Investigating;
                        p.stateTime = 0.0f;
                    }
                    if (p.state == S::Investigating) {
                        p.orders.hasGoal = bd > 2.2f;
                        p.orders.goal = xz(b->position);
                        p.orders.speed = 1.6f;
                        p.orders.arriveWithin = 1.6f;
                        p.orders.hasFace = true;
                        p.orders.face = b->position;
                    }
                    if (w.bodyMeter >= 1.0f) {
                        w.bodySeen = b->id;
                        w.bodyMeter = 0.0f;
                        m_alerts.push_back({StealthAlert::Kind::FoundBody, p.id, b->position, "someone lying on the ground, not moving", false});
                    }
                    break;
                }
            }
        }

        // What a curious civilian does about it.
        if (!officer && !p.stationed && calm(p.state)) {
            if (w.state == Alert::Suspicious || w.state == Alert::Investigating) {
                if (p.state != S::Investigating) {
                    p.state = S::Investigating;
                    p.stateTime = 0.0f;
                    p.orders = {};
                }
                p.orders.hasFace = true;
                if (w.state == Alert::Investigating && sight < 0.05f && !w.weapon) {
                    // Lost sight of you: go and look where you were.
                    p.orders.hasGoal = true;
                    p.orders.goal = xz(w.lastKnown);
                    p.orders.speed = 1.35f;
                    p.orders.arriveWithin = 1.3f;
                    p.orders.face = w.lastKnown + glm::vec3(0.0f, 1.0f, 0.0f);
                    if (glm::length(xz(p.position - w.lastKnown)) < 1.6f) {
                        if (w.investigateUntil < time)
                            w.investigateUntil = time + 6.0f + float(p.id % 4);
                        // Look around.
                        const float a = time * 0.9f + float(p.id);
                        p.orders.face = p.position + glm::vec3(std::sin(a) * 4.0f, 1.5f, std::cos(a) * 4.0f);
                        // Someone who saw you climb into the dumpster opens it.
                        if (m_hiddenIn >= 0 && m_hiddenSeen > 0.5f &&
                            glm::length(xz(m_dumpsters[size_t(m_hiddenIn)].position - p.position)) < 2.4f) {
                            m_alerts.push_back({StealthAlert::Kind::FoundHiding, p.id, m_dumpsters[size_t(m_hiddenIn)].position,
                                                "someone hiding in a dumpster", false});
                            m_hiddenSeen = 0.0f;
                            w.meter = 1.0f;
                        }
                    }
                } else {
                    p.orders.hasGoal = false;
                    p.orders.face = w.lastKnown + glm::vec3(0.0f, 1.2f, 0.0f);
                }
            } else if (p.state == S::Investigating && w.bodyMeter < 0.3f && time > w.investigateUntil) {
                // Nothing there: back to what they were doing.
                p.state = S::Walking;
                p.stateTime = 0.0f;
                p.orders = {};
            }
        }
    }

    // Cameras.
    for (size_t i = 0; i < m_cameras.size(); ++i) {
        Camera& c = m_cameras[i];
        c.powered = !grid || grid->powered({c.position.x, c.position.z});
        c.current = c.yaw + c.sweep * std::sin(time * 2.0f * kPi / c.period + float(i));
        const float dist = glm::length(in.feet - c.position);
        if (dist > c.range + 5.0f)
            continue;
        Watcher& w = m_watchers[kCameraId | uint32_t(i)];
        w.id = kCameraId | uint32_t(i);
        w.camera = true;
        float sight = 0.0f;
        if (c.powered && !hidden) {
            // Cameras see well in low light, but only straight ahead, and only within range.
            sight = sightOf(world, c.position, c.current, target, c.range, 0.82f, 0.55f + 0.45f * m_light, w, physics, time) * stance;
        }
        update(w, sight, 1.1f);
        if (!c.powered)
            w.meter = 0.0f;
    }

    // Forget anyone who's gone or long out of range.
    for (auto it = m_watchers.begin(); it != m_watchers.end();)
        it = time - it->second.touched > 3.0f ? m_watchers.erase(it) : std::next(it);
}

void Stealth::step(const World& world, const power::PowerGrid* grid, PedestrianSystem& people, Player& player,
                   const EmergencyServices* services, redline::physics::PhysicsWorld& physics, const StealthInputs& in,
                   float time, float dt)
{
    placeAround(world, in.feet, physics);
    // Hidden in a dumpster that's gone (a new world): out you get.
    if (m_hiddenIn >= int(m_dumpsters.size()))
        m_hiddenIn = -1;
    StealthInputs ins = in;
    ins.hidden = in.hidden || m_hiddenIn >= 0;
    handleAct(world, people, player, ins, time);
    stepTakedown(people, player, time, dt);
    stepWatchers(world, grid, people, services, physics, ins, time, dt);
    for (const StealthAlert& a : m_alerts)
        if (a.kind == StealthAlert::Kind::FoundHiding && m_hiddenIn >= 0) {
            // Dragged out.
            Dumpster& d = m_dumpsters[size_t(m_hiddenIn)];
            const glm::vec2 out = facingOf(d.yaw);
            player.unhide(d.position + glm::vec3(out.x, 0.0f, out.y) * (kDumpsterHalf.z + 0.75f) + glm::vec3(0.0f, 0.05f, 0.0f), d.yaw);
            d.lidTime = time;
            m_hiddenIn = -1;
            m_messages.push_back("Found! Someone opened the lid");
        }
}

} // namespace sandbox::stealth
