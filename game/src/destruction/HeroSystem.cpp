#include "destruction/HeroSystem.h"

#include "Pedestrians.h"
#include "Random.h"
#include "ShyTown.h"
#include "World.h"
#include "WorldMeshes.h"
#include "IndustrialYards.h"
#include "nuclear/Plant.h"

#include <redline/Log.h>
#include <redline/Textures.h>

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <istream>
#include <ostream>
#include <sstream>

namespace sandbox::destruction {

using redline::physics::toGlm;
using redline::physics::toJolt;

namespace {

constexpr float kPi = 3.14159265358979f;

uint64_t mix(uint64_t x)
{
    x ^= x >> 33;
    x *= 0xff51afd7ed558ccdull;
    x ^= x >> 33;
    return x;
}

// How hard a blast at the foot has to be to bring each kind down (strength x falloff summed).
float toughness(HeroKind k)
{
    switch (k) {
    case HeroKind::CoolingTower: return 60.0f; // a ring of charges, or a tanker going up against it
    case HeroKind::PlantStack: return 30.0f;
    case HeroKind::Smokestack: return 18.0f;
    case HeroKind::WaterTower: return 14.0f;
    default: return 20.0f;
    }
}

} // namespace

glm::quat HeroSite::rotation() const { return glm::angleAxis(yaw, glm::vec3(0, 1, 0)); }
glm::vec3 HeroSite::toWorld(const glm::vec3& model) const { return base + rotation() * model; }

std::vector<HeroSite> heroSites(const World& world)
{
    std::vector<HeroSite> out;
    const nuclear::PlantLayout p = nuclear::plantLayout(world);
    if (p.valid) {
        for (int i = 0; i < 2; ++i) {
            HeroSite s;
            s.id = kHeroIdBase | uint64_t(1 + i);
            s.kind = HeroKind::CoolingTower;
            s.name = "Kaskaw Point cooling tower " + std::to_string(i + 1);
            s.base = {p.towers[i].x, p.ground, p.towers[i].y};
            s.cityBaked = true;
            out.push_back(s);
        }
        HeroSite s;
        s.id = kHeroIdBase | 3u;
        s.kind = HeroKind::PlantStack;
        s.name = "Kaskaw Point vent stack";
        s.base = {p.stack.x, p.ground, p.stack.y};
        s.cityBaked = true;
        out.push_back(s);
    }
    // The industrial districts: an old chimney or a water tower standing in
    // some of the open yards, never two within 350 m. Shy Town's grid only.
    int stacks = 0, tanks = 0;
    const int n = world.blocksPerSide();
    std::vector<glm::vec2> taken;
    for (int bz = 0; bz < n && (stacks < 9 || tanks < 6); ++bz)
        for (int bx = 0; bx < n && (stacks < 9 || tanks < 6); ++bx) {
            const glm::vec2 centre = world.origin() + (glm::vec2(float(bx), float(bz)) + 0.5f) * world.pitch();
            const District* d = world.districtAt(centre);
            if (!d || d->kind != DistrictKind::Industrial)
                continue;
            if ((mix(uint64_t(legacyBlock(bx)) * 73856093ull ^ uint64_t(legacyBlock(bz)) * 19349663ull) & 3u) != 0)
                continue; // a quarter of the industrial blocks are even looked at
            const BlockPlan block = world.planBlock(bx, bz);
            if (block.kind != BlockKind::Urban)
                continue;
            for (const Lot& lot : block.lots) {
                if (!isYardLot(block, lot) || lot.utility || lot.place != PlaceId::None)
                    continue;
                const glm::vec2 c{(lot.x0 + lot.x1) * 0.5f, (lot.z0 + lot.z1) * 0.5f};
                const float w = std::min(lot.x1 - lot.x0, lot.z1 - lot.z0);
                bool far = true;
                for (const glm::vec2& t : taken)
                    far = far && glm::distance(t, c) > 350.0f;
                if (!far)
                    continue;
                HeroKind kind;
                if (w >= 17.0f && tanks < 6 && (mix(lot.seed) & 1u))
                    kind = HeroKind::WaterTower;
                else if (w >= 10.0f && stacks < 9)
                    kind = HeroKind::Smokestack;
                else
                    continue;
                HeroSite s;
                s.id = kHeroIdBase | (0x100u + uint64_t(out.size()));
                s.kind = kind;
                const char* where = d->name;
                s.name = std::string(kind == HeroKind::WaterTower ? "water tower" : "smokestack") + " in " + where;
                s.base = {c.x, block.kind == BlockKind::Urban ? world.settings().kerbHeight : 0.0f, c.y};
                out.push_back(s);
                taken.push_back(c);
                (kind == HeroKind::WaterTower ? tanks : stacks)++;
                break;
            }
        }
    return out;
}

HeroSystem::HeroSystem(redline::physics::PhysicsWorld& physics, std::shared_ptr<const World> world)
    : m_physics(physics), m_world(std::move(world))
{
    m_sites = heroSites(*m_world);
    for (HeroSite& s : m_sites)
        if (!s.cityBaked)
            buildIntact(s);
}

HeroSystem::~HeroSystem()
{
    for (HeroSite& s : m_sites) {
        dropBody(s.intact);
        dropBody(s.ruin);
        for (JPH::BodyID& b : s.moverBodies)
            dropBody(b);
        if (lotRemoved(s.id))
            setLotRemoved(s.id, false);
    }
}

void HeroSystem::dropBody(JPH::BodyID& id)
{
    if (!id.IsInvalid())
        m_physics.removeAndDestroy(id);
    id = JPH::BodyID();
}

const HeroSite* HeroSystem::site(uint64_t id) const
{
    for (const HeroSite& s : m_sites)
        if (s.id == id)
            return &s;
    return nullptr;
}

const HeroBake* HeroSystem::bake(HeroKind k) const
{
    const size_t i = size_t(k);
    if (!m_bakeTried[i]) {
        m_bakeTried[i] = true;
        auto b = std::make_unique<HeroBake>();
        const std::string path = redline::assetPath(heroFile(k));
        if (b->read(path)) {
            m_bakes[i] = std::move(b);
        } else {
            redline::log::warn(std::string("Destruction: no baked collapse at ") + path + ", baking it now");
            *b = bakeHero(k, 1u + uint32_t(k)); // the same as tools/bake makes (a few seconds)
            m_bakes[i] = std::move(b);
        }
        // Hull shapes for the rubble heap (and the moving pieces).
        std::vector<JPH::Ref<JPH::Shape>>& hulls = const_cast<HeroSystem*>(this)->m_hulls[i];
        for (const HeroPiece& p : m_bakes[i]->pieces) {
            JPH::Array<JPH::Vec3> pts;
            for (const Face& f : p.faces)
                for (const glm::vec3& v : f.points)
                    pts.push_back(toJolt(v));
            JPH::ConvexHullShapeSettings hs(pts, 0.02f);
            JPH::ShapeSettings::ShapeResult r = hs.Create();
            hulls.push_back(r.IsValid() ? r.Get() : JPH::Ref<JPH::Shape>(new JPH::BoxShape(JPH::Vec3(0.3f, 0.3f, 0.3f))));
        }
    }
    return m_bakes[i].get();
}

void HeroSystem::buildIntact(HeroSite& s)
{
    dropBody(s.intact);
    std::vector<std::pair<glm::vec3, glm::vec3>> boxes;
    heroColliders(s.kind, boxes);
    if (boxes.empty())
        return;
    JPH::StaticCompoundShapeSettings settings;
    for (const auto& b : boxes)
        settings.AddShape(toJolt(b.first), JPH::Quat::sIdentity(), new JPH::BoxShape(toJolt(b.second), 0.05f));
    JPH::ShapeSettings::ShapeResult r = settings.Create();
    if (r.IsValid())
        s.intact = m_physics.addStatic(r.Get(), s.base, s.rotation());
}

void HeroSystem::requestRebuild(const HeroSite& s)
{
    if (!s.cityBaked)
        return;
    const World& w = *m_world;
    const float cs = w.chunkSize(), r = heroRadius(s.kind) + 4.0f;
    const int x0 = int(std::floor((s.base.x - r - w.origin().x) / cs)), x1 = int(std::floor((s.base.x + r - w.origin().x) / cs));
    const int z0 = int(std::floor((s.base.z - r - w.origin().y) / cs)), z1 = int(std::floor((s.base.z + r - w.origin().y) / cs));
    for (int z = z0; z <= z1; ++z)
        for (int x = x0; x <= x1; ++x)
            m_rebuilds.push_back({x, z});
}

const HeroSite* HeroSystem::nearestSite(const glm::vec3& p) const
{
    const HeroSite* best = nullptr;
    float bestD = 1e30f;
    for (const HeroSite& s : m_sites) {
        const float d = glm::distance(glm::vec2(p.x, p.z), glm::vec2(s.base.x, s.base.z));
        if (d < bestD)
            bestD = d, best = &s;
    }
    return best;
}

uint64_t HeroSystem::nearest(const glm::vec3& p, float reach) const
{
    uint64_t best = 0;
    float bestD = reach;
    for (const HeroSite& s : m_sites) {
        if (s.state != HeroSite::State::Standing)
            continue;
        const float d = std::max(0.0f, glm::length(glm::vec2(p.x - s.base.x, p.z - s.base.z)) - heroRadius(s.kind));
        if (d < bestD)
            bestD = d, best = s.id;
    }
    return best;
}

int HeroSystem::blast(const glm::vec3& centre, float radius, float strength)
{
    int down = 0;
    for (HeroSite& s : m_sites) {
        if (s.state != HeroSite::State::Standing)
            continue;
        // Only what reaches its foot counts: the legs, the base of the shell.
        const float footR = heroRadius(s.kind);
        const glm::vec2 rel(centre.x - s.base.x, centre.z - s.base.z);
        const float fromWall = std::abs(glm::length(rel) - (s.kind == HeroKind::CoolingTower ? footR : 0.0f));
        const float fromFoot = s.kind == HeroKind::CoolingTower ? fromWall : std::max(0.0f, glm::length(rel) - footR);
        const float up = centre.y - s.base.y;
        if (up > 14.0f || up < -4.0f || fromFoot > radius)
            continue;
        const float falloff = 1.0f - fromFoot / std::max(radius, 0.1f);
        s.damage += strength * falloff * falloff / toughness(s.kind);
        if (s.damage >= 1.0f) {
            // The side the blast took out gives way: it falls toward the blast.
            const glm::vec2 dir = glm::length(rel) > 0.1f ? glm::normalize(rel) : glm::vec2(1.0f, 0.0f);
            start(s, std::atan2(-dir.y, dir.x)); // the bake falls toward +X: turn +X onto the blast's side
            ++down;
        }
    }
    return down;
}

bool HeroSystem::bringDown(uint64_t id, const glm::vec3* toward)
{
    for (HeroSite& s : m_sites)
        if (s.id == id && s.state == HeroSite::State::Standing) {
            float yaw = float(mix(id) % 628u) / 100.0f;
            if (toward) {
                const glm::vec2 d(toward->x - s.base.x, toward->z - s.base.z);
                if (glm::length(d) > 0.1f)
                    yaw = std::atan2(-d.y, d.x);
            }
            start(s, yaw);
            return true;
        }
    return false;
}

void HeroSystem::start(HeroSite& s, float yaw)
{
    const HeroBake* b = bake(s.kind);
    if (!b)
        return;
    s.state = HeroSite::State::Falling;
    s.yaw = yaw;
    s.t = 0.0f;
    s.nextEvent = 0;
    s.damage = 1.0f;
    ++s.version;
    dropBody(s.intact);
    if (s.cityBaked) {
        setLotRemoved(s.id, true); // the plant's chunk meshes leave it out
        requestRebuild(s);
    }
    // Its biggest pieces move as bodies while it falls: cars and people get shoved.
    std::vector<int> order(b->pieces.size());
    for (size_t i = 0; i < order.size(); ++i)
        order[i] = int(i);
    std::sort(order.begin(), order.end(), [&](int a, int c) { return b->pieces[size_t(a)].mass > b->pieces[size_t(c)].mass; });
    order.resize(std::min<size_t>(order.size(), kMaxMovers));
    s.movers = order;
    auto& bi = m_physics.bodies();
    const auto& hulls = m_hulls[size_t(s.kind)];
    for (int i : s.movers) {
        const HeroKey k = b->sample(size_t(i), 0.0f);
        JPH::BodyCreationSettings bcs(hulls[size_t(i)].GetPtr(), JPH::RVec3(toJolt(s.toWorld(k.position))), toJolt(s.rotation() * k.rotation),
                                      JPH::EMotionType::Kinematic, redline::physics::Layers::Moving);
        s.moverBodies.push_back(bi.CreateAndAddBody(bcs, JPH::EActivation::Activate));
    }
    char line[200];
    std::snprintf(line, sizeof line, "Destruction: the %s is coming down (%zu pieces)", s.name.c_str(), b->pieces.size());
    redline::log::info(line);
    m_events.push_back({DestructionEvent::Kind::Wake, s.base, 1.0f, StructMat::Concrete});
}

void HeroSystem::settle(HeroSite& s)
{
    for (JPH::BodyID& id : s.moverBodies)
        dropBody(id);
    s.moverBodies.clear();
    s.movers.clear();
    s.state = HeroSite::State::Down;
    ++s.version;
    dropBody(s.ruin);
    const HeroBake* b = bake(s.kind);
    if (!b)
        return;
    const auto& hulls = m_hulls[size_t(s.kind)];
    JPH::StaticCompoundShapeSettings settings;
    size_t n = 0;
    for (size_t i = 0; i < b->pieces.size(); ++i) {
        const HeroKey k = b->sample(i, b->duration());
        if (k.position.y < -10.0f || b->pieces[i].mass < 60.0f)
            continue; // gone, or too small to stand on
        settings.AddShape(toJolt(s.rotation() * k.position), toJolt(s.rotation() * k.rotation), hulls[i]);
        ++n;
    }
    if (n == 0)
        return;
    JPH::ShapeSettings::ShapeResult r = settings.Create();
    if (r.IsValid())
        s.ruin = m_physics.addStatic(r.Get(), s.base);
}

void HeroSystem::step(float dt, PedestrianSystem* people, const glm::vec3& playerPos, float& playerDamage, glm::vec3& playerPush)
{
    for (HeroSite& s : m_sites) {
        if (s.state != HeroSite::State::Falling)
            continue;
        const HeroBake* b = bake(s.kind);
        const float t0 = s.t;
        s.t += dt;
        // What the bake says happens now.
        while (s.nextEvent < b->events.size() && b->events[s.nextEvent].time <= s.t) {
            const HeroBakeEvent& e = b->events[s.nextEvent++];
            DestructionEvent out;
            out.position = s.toWorld(e.at);
            out.size = e.size;
            out.mat = s.kind == HeroKind::Smokestack ? StructMat::Brick : StructMat::Concrete; // (steel heard as heavy, not wood)
            switch (e.kind) {
            case HeroBakeEvent::Kind::Crack: out.kind = DestructionEvent::Kind::Snap; break;
            case HeroBakeEvent::Kind::Groan: out.kind = DestructionEvent::Kind::Creak; break;
            case HeroBakeEvent::Kind::Land: out.kind = DestructionEvent::Kind::Land; break;
            case HeroBakeEvent::Kind::Collapse: out.kind = DestructionEvent::Kind::Collapse; break;
            case HeroBakeEvent::Kind::Splash: out.kind = DestructionEvent::Kind::Splash; break;
            }
            m_events.push_back(out);
        }
        // The moving bodies follow their tracks.
        auto& bi = m_physics.bodies();
        for (size_t m = 0; m < s.movers.size(); ++m) {
            const HeroKey k = b->sample(size_t(s.movers[m]), s.t);
            bi.MoveKinematic(s.moverBodies[m], JPH::RVec3(toJolt(s.toWorld(k.position))), toJolt(s.rotation() * k.rotation), dt);
        }
        // Fast pieces hurt whoever they reach (checked against a coarse cell around each person first).
        auto hits = [&](const glm::vec3& who, float reach, glm::vec3& moving, float& kg) {
            for (size_t i = 0; i < b->pieces.size(); ++i) {
                if (b->resting(i, s.t))
                    continue;
                const HeroKey now = b->sample(i, s.t), before = b->sample(i, t0);
                const glm::vec3 p = s.toWorld(now.position);
                const float r = b->pieces[i].radius() * 0.8f + reach;
                if (std::abs(p.x - who.x) > r || std::abs(p.z - who.z) > r || std::abs(p.y - who.y) > r)
                    continue;
                const glm::vec3 v = s.rotation() * (now.position - before.position) / std::max(dt, 1e-4f);
                if (glm::length(v) < 3.5f || glm::dot(p - who, p - who) > r * r)
                    continue;
                moving = v;
                kg = b->pieces[i].mass;
                return true;
            }
            return false;
        };
        const float footprint = heroHeight(s.kind) + 30.0f; // anything can land this far out
        glm::vec3 v;
        float kg = 0.0f;
        if (glm::distance(glm::vec2(playerPos.x, playerPos.z), glm::vec2(s.base.x, s.base.z)) < footprint &&
            hits(playerPos + glm::vec3(0.0f, 0.9f, 0.0f), 0.5f, v, kg)) {
            playerDamage += std::min(100.0f, kg * glm::length(v) / 250.0f);
            playerPush += v * 0.5f;
        }
        if (people)
            for (auto& person : people->people()) {
                if (glm::distance(glm::vec2(person->position.x, person->position.z), glm::vec2(s.base.x, s.base.z)) > footprint)
                    continue;
                if (hits(person->position + glm::vec3(0.0f, 0.9f, 0.0f), 0.6f, v, kg))
                    people->injure(*person, v * 0.6f, std::min(1.0f, kg * glm::length(v) / 6000.0f));
            }
        if (s.t >= b->duration())
            settle(s);
    }
}

void HeroSystem::clearRuin(uint64_t id)
{
    for (HeroSite& s : m_sites)
        if (s.id == id && s.state == HeroSite::State::Down) {
            dropBody(s.ruin);
            s.state = HeroSite::State::Cleared;
            ++s.version;
        }
}

void HeroSystem::restore(uint64_t id)
{
    for (HeroSite& s : m_sites)
        if (s.id == id && s.state != HeroSite::State::Standing) {
            for (JPH::BodyID& b : s.moverBodies)
                dropBody(b);
            s.moverBodies.clear();
            s.movers.clear();
            dropBody(s.ruin);
            s.state = HeroSite::State::Standing;
            s.damage = 0.0f;
            s.t = 0.0f;
            ++s.version;
            if (s.cityBaked) {
                setLotRemoved(s.id, false);
                requestRebuild(s);
            } else {
                buildIntact(s);
            }
        }
}

void HeroSystem::save(std::ostream& out) const
{
    for (const HeroSite& s : m_sites)
        if (s.state != HeroSite::State::Standing) {
            // Falling saves as down: a load mid-collapse lands it at once.
            const int st = s.state == HeroSite::State::Cleared ? 3 : 2;
            char line[80];
            std::snprintf(line, sizeof line, "hero %llx %d %.4f\n", static_cast<unsigned long long>(s.id), st, s.yaw);
            out << line;
        }
}

bool HeroSystem::loadLine(const std::string& line)
{
    std::istringstream in(line);
    std::string what, idHex;
    int st = 0;
    float yaw = 0.0f;
    in >> what;
    if (what != "hero")
        return false;
    if (!(in >> idHex >> st >> yaw))
        return true;
    const uint64_t id = std::strtoull(idHex.c_str(), nullptr, 16);
    for (HeroSite& s : m_sites)
        if (s.id == id && s.state == HeroSite::State::Standing) {
            start(s, yaw);
            m_events.clear(); // no dust or thunder for a ruin that's been there
            settle(s);
            if (st == 3)
                clearRuin(id);
        }
    return true;
}

void HeroSystem::clear()
{
    for (const HeroSite& s : m_sites)
        restore(s.id);
    m_events.clear();
}

} // namespace sandbox::destruction
