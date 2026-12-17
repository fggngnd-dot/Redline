#include "Simulation.h"
#include "WorldMeshes.h"

#include <redline/Log.h>

#include <Jolt/Physics/Collision/Shape/BoxShape.h>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox {

using namespace redline::physics;

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kPropDespawnDistance = 260.0f; // props further than this from the player are tidied away
constexpr size_t kMaxProps = 400;

CollisionStreamerSettings collisionSettings(const World& w)
{
    CollisionStreamerSettings s;
    s.chunkSize = w.chunkSize();
    s.origin = w.origin();
    s.minChunk = {0, 0};
    s.maxChunk = {w.settings().chunksPerSide - 1, w.settings().chunksPerSide - 1};
    s.loadRange = 170.0f;
    s.unloadMargin = 60.0f;
    s.workerThreads = 2;
    return s;
}

CollisionGenerator collisionGenerator(std::shared_ptr<const World> world)
{
    return [world](redline::ChunkCoord c) { return buildChunkCollision(*world, c.x, c.z); };
}

} // namespace

BoneTransform Moving::at(float t) const
{
    return {glm::mix(previous.position, current.position, t), glm::slerp(previous.rotation, current.rotation, t)};
}

namespace {

// Lets bullets and blows land on the pedestrians; witnesses hear about it.
class PedestrianTargets final : public combat::ShotTargets {
public:
    PedestrianTargets(PedestrianSystem& peds, std::vector<Disturbance>& disturbances, const uint32_t& incident)
        : m_peds(peds), m_disturbances(disturbances), m_incident(incident)
    {
    }
    bool raycast(const glm::vec3& from, const glm::vec3& dir, float maxDistance, uint32_t& who,
                 combat::HitResult& hit) const override
    {
        bool found = false;
        for (const auto& p : m_peds.people()) {
            using S = Pedestrian::State;
            if (p->state == S::Ragdoll && p->ragdoll && p->ragdoll->active())
                continue; // a physics body: findBody
            if (glm::length(p->position - from) > maxDistance + 2.0f)
                continue;
            combat::HitResult h;
            if (combat::raycastBones(p->bones, m_peds.rigOf(*p).scale(), from, dir, maxDistance, h)) {
                maxDistance = h.distance;
                hit = h;
                who = p->id;
                found = true;
            }
        }
        return found;
    }
    bool findBody(const JPH::BodyID& body, uint32_t& who, int& bone) const override
    {
        for (const auto& p : m_peds.people())
            if (p->ragdoll && p->ragdoll->active()) {
                const int b = p->ragdoll->boneOf(body);
                if (b >= 0) {
                    who = p->id;
                    bone = b;
                    return true;
                }
            }
        return false;
    }
    bool hit(uint32_t who, int bone, float damage, const glm::vec3& impulse, const glm::vec3& point, bool melee) override
    {
        Pedestrian* p = m_peds.find(who);
        if (!p)
            return false;
        const bool down = m_peds.hurt(*p, bone, damage, impulse, point, melee);
        Disturbance d;
        d.kind = Disturbance::Kind::PersonHit;
        d.position = point;
        d.radius = melee ? 18.0f : 30.0f;
        d.crime = true;
        d.incident = m_incident;
        d.what = melee ? "someone beaten up" : "someone shot";
        m_disturbances.push_back(d);
        return down;
    }

private:
    PedestrianSystem& m_peds;
    std::vector<Disturbance>& m_disturbances;
    const uint32_t& m_incident;
};

// Lets bullets, arrows and blows land on the animals (and the birds).
class AnimalTargets final : public combat::ShotTargets {
public:
    AnimalTargets(wildlife::WildlifeSystem& w, const combat::Combat& combat) : m_w(w), m_combat(combat) {}
    bool raycast(const glm::vec3& from, const glm::vec3& dir, float maxDistance, uint32_t& who, combat::HitResult& hit) const override
    {
        int bone = -1;
        float d;
        glm::vec3 n;
        if (!m_w.raycast(from, dir, maxDistance, who, bone, d, n))
            return false;
        hit.distance = d;
        hit.point = from + dir * d;
        hit.normal = n;
        hit.bone = bone;
        return true;
    }
    bool findBody(const JPH::BodyID& body, uint32_t& who, int& bone) const override { return m_w.findBody(body, who, bone); }
    bool hit(uint32_t who, int bone, float damage, const glm::vec3& impulse, const glm::vec3& point, bool melee) override
    {
        if (who & wildlife::WildlifeSystem::kBirdBit)
            return m_w.hurtBird(who, impulse);
        wildlife::Animal* a = m_w.find(who);
        if (!a)
            return false;
        const combat::WeaponClass weapon = combat::weaponInfo(m_combat.current()).cls;
        return m_w.hurt(*a, bone, damage, impulse, point, weapon, melee);
    }

private:
    wildlife::WildlifeSystem& m_w;
    const combat::Combat& m_combat;
};

// Animal ids are kept apart from people's with a high bit.
class BothTargets final : public combat::ShotTargets {
public:
    static constexpr uint32_t kAnimalBit = 0x80000000u;
    BothTargets(combat::ShotTargets& people, combat::ShotTargets& animals) : m_people(people), m_animals(animals) {}
    bool raycast(const glm::vec3& from, const glm::vec3& dir, float maxDistance, uint32_t& who, combat::HitResult& hit) const override
    {
        uint32_t a = 0, b = 0;
        combat::HitResult ha, hb;
        const bool pa = m_people.raycast(from, dir, maxDistance, a, ha);
        const bool pb = m_animals.raycast(from, dir, pa ? ha.distance : maxDistance, b, hb);
        if (pb) {
            who = b | kAnimalBit;
            hit = hb;
            return true;
        }
        if (pa) {
            who = a;
            hit = ha;
        }
        return pa;
    }
    bool findBody(const JPH::BodyID& body, uint32_t& who, int& bone) const override
    {
        if (m_people.findBody(body, who, bone))
            return true;
        if (m_animals.findBody(body, who, bone)) {
            who |= kAnimalBit;
            return true;
        }
        return false;
    }
    bool hit(uint32_t who, int bone, float damage, const glm::vec3& impulse, const glm::vec3& point, bool melee) override
    {
        if (who & kAnimalBit)
            return m_animals.hit(who & ~kAnimalBit, bone, damage, impulse, point, melee);
        return m_people.hit(who, bone, damage, impulse, point, melee);
    }

private:
    combat::ShotTargets& m_people;
    combat::ShotTargets& m_animals;
};

} // namespace

Simulation::Simulation(std::shared_ptr<const World> world) : m_world(std::move(world)), m_rig(1.78f, 75.0f)
{
    m_physics = std::make_unique<PhysicsWorld>();
    for (const CarDesign& d : carCatalogue())
        m_carModels.push_back(buildCarModel(d));
    m_cars = std::make_unique<CarSystem>(*m_physics, m_carModels);
    m_traffic = std::make_unique<TrafficSystem>(*m_physics, *m_cars, m_carModels);
    m_peds = std::make_unique<PedestrianSystem>(*m_physics);
    m_combat = std::make_unique<combat::Combat>(*m_physics, m_rig, *m_cars, m_carModels);
    m_pedTargets = std::make_unique<PedestrianTargets>(*m_peds, m_disturbances, m_shotIncident);
    m_wildlife = std::make_unique<wildlife::WildlifeSystem>(*m_physics);
    m_animalTargets = std::make_unique<AnimalTargets>(*m_wildlife, *m_combat);
    m_allTargets = std::make_unique<BothTargets>(*m_pedTargets, *m_animalTargets);
    m_combat->setTargets(m_allTargets.get());
    m_hunting = std::make_unique<hunting::Hunting>();
    m_collision = std::make_unique<CollisionStreamer>(*m_physics, collisionSettings(*m_world), collisionGenerator(m_world));

    // A floor under the whole map, below the river beds and the shallow lake
    // floor, so nothing falls forever if it gets somewhere before that spot's
    // collision has loaded (step() fishes the player back out).
    const float half = m_world->sizeMetres() * 0.5f + 4000.0f;
    const glm::vec2 mid = m_world->origin() + glm::vec2(m_world->sizeMetres() * 0.5f);
    JPH::RefConst<JPH::Shape> floor = new JPH::BoxShape(JPH::Vec3(half, 1.0f, half));
    m_safetyFloor = m_physics->addStatic(floor.GetPtr(), {mid.x, -61.0f, mid.y});

    glm::vec3 eye, look;
    m_world->findSpawn(eye, look);
    const glm::vec3 d = look - eye;
    m_player = std::make_unique<Player>(*m_physics, m_rig, glm::vec3(eye.x, 1.0f, eye.z), std::atan2(d.x, d.z));
    spawnPlayer(glm::vec3(eye.x, m_world->settings().kerbHeight + 0.05f, eye.z), std::atan2(d.x, d.z));
}

Simulation::~Simulation()
{
    m_playerCar = nullptr;
    m_combat.reset();
    m_wildlife.reset();
    m_peds.reset();
    m_traffic.reset();
    m_cars.reset();
    for (const Prop& p : m_props)
        m_physics->removeAndDestroy(p.body);
    m_props.clear();
    m_player.reset();
    m_collision.reset();
    m_physics->removeAndDestroy(m_safetyFloor);
    m_physics.reset();
}

void Simulation::setWorld(std::shared_ptr<const World> world)
{
    for (const Prop& p : m_props)
        m_physics->removeAndDestroy(p.body);
    m_props.clear();
    m_playerCar = nullptr;
    m_combat->clear();
    m_peds->clear();
    m_wildlife->clear();
    m_traffic->clear();
    m_cars->clear();
    m_disturbances.clear();
    m_weaponShown = false;
    m_heardUpTo = -1.0;
    m_world = std::move(world);
    m_collision->reset(collisionGenerator(m_world));
    glm::vec3 eye, look;
    m_world->findSpawn(eye, look);
    const glm::vec3 d = look - eye;
    spawnPlayer(glm::vec3(eye.x, m_world->settings().kerbHeight + 0.05f, eye.z), std::atan2(d.x, d.z));
}

void Simulation::spawnPlayer(const glm::vec3& feet, float yaw)
{
    if (m_playerCar) {
        m_playerCar = nullptr;
        m_cars->playerCarId = 0;
    }
    m_collision->preload(feet, 60.0f);
    m_player->teleport(feet, yaw);
    for (int b = 0; b < BoneCount; ++b)
        m_playerBones[size_t(b)].previous = m_playerBones[size_t(b)].current = m_player->bones()[size_t(b)];
}

void Simulation::dropPlayerAt(float x, float z, float yaw, float castFrom)
{
    const float ground = m_world->groundHeight({x, z});
    m_collision->preload({x, ground, z}, 40.0f);
    // Find the top surface under that spot (a roof, a kerb, the road, a hilltop...).
    const RayHit hit = m_physics->castRay({x, castFrom, z}, {x, -59.0f, z});
    spawnPlayer({x, hit.hit ? hit.point.y + 0.05f : std::max(ground, 0.0f) + 0.5f, z}, yaw);
}

glm::vec3 Simulation::seatPosition(const Car& car) const
{
    return car.current.position + car.current.rotation * m_carModels[size_t(car.model)].driverSeat;
}

void Simulation::spawnPlayerInCar(int model, const glm::vec3& position, float yaw)
{
    m_collision->preload(position, 60.0f);
    const RayHit hit = m_physics->castRay(position + glm::vec3(0, 3.0f, 0), position - glm::vec3(0, 5.0f, 0));
    const glm::vec3 at(position.x, hit.hit ? hit.point.y + 0.05f : position.y, position.z);
    Car* car = m_cars->spawn(model, uint32_t(model * 7 + 3), at, yaw);
    if (!car)
        return;
    m_player->enterCar();
    m_playerCar = car;
    m_cars->playerCarId = car->id;
    m_player->sitIn(seatPosition(*car), car->current.rotation);
    for (int b = 0; b < BoneCount; ++b)
        m_playerBones[size_t(b)].previous = m_playerBones[size_t(b)].current = m_player->bones()[size_t(b)];
}

void Simulation::getInOrOut()
{
    if (m_playerCar) {
        // Out through the driver's door (or the other one if that side is blocked).
        const Car& car = *m_playerCar;
        const CarModelData& model = m_carModels[size_t(car.model)];
        const glm::quat rot = car.current.rotation;
        glm::vec3 feet = car.current.position + rot * model.driverDoor;
        const glm::vec3 seat = seatPosition(car);
        const glm::vec3 seatLevel(feet.x, seat.y + 0.3f, feet.z);
        if (m_physics->castRay(seat + glm::vec3(0, 0.3f, 0), seatLevel, false).hit) {
            const glm::vec3 other = model.driverDoor * glm::vec3(-1.0f, 1.0f, 1.0f);
            feet = car.current.position + rot * other;
        }
        const RayHit ground = m_physics->castRay(feet + glm::vec3(0, 1.5f, 0), feet - glm::vec3(0, 3.0f, 0));
        if (ground.hit)
            feet.y = ground.point.y + 0.03f;
        const glm::vec3 fwd = rot * glm::vec3(0, 0, 1);
        m_player->exitCar(feet, std::atan2(fwd.x, fwd.z), m_playerCar->vehicle->state().velocity);
        m_playerCar = nullptr;
        m_cars->playerCarId = 0;
        redline::log::info("Out of the car");
        return;
    }
    if (m_player->state() != Player::State::OnFoot)
        return;
    Car* car = m_cars->nearest(m_player->feet(), 2.6f);
    if (!car)
        return;
    if (m_traffic->agentFor(car)) {
        // Carjacking: the driver is dragged out and runs for it.
        const uint32_t seed = m_traffic->agentFor(car)->driverSeed;
        m_traffic->release(car);
        const CarModelData& model = m_carModels[size_t(car->model)];
        const glm::vec3 door = car->current.position + car->current.rotation * (model.driverDoor + glm::vec3(0.9f, 0.0f, -0.6f));
        const uint32_t incident = newIncident();
        m_peds->spawnFleeing(*m_world, door, m_player->feet(), int(seed % uint32_t(pedLooks().size())), incident, "a carjacking");
        Disturbance d;
        d.kind = Disturbance::Kind::Carjacking;
        d.position = car->current.position;
        d.radius = 30.0f;
        d.crime = true;
        d.incident = incident;
        d.what = "a carjacking";
        m_disturbances.push_back(d);
        redline::log::info("Carjacked a " + carCatalogue()[size_t(car->model)].make + " " +
                           carCatalogue()[size_t(car->model)].model);
    }
    m_player->enterCar();
    m_playerCar = car;
    m_cars->playerCarId = car->id;
    m_playerCarVelocity = car->vehicle->state().velocity;
    const CarDesign& d = carCatalogue()[size_t(car->model)];
    redline::log::info("Driving a " + d.make + " " + d.model);
}

void Simulation::spawnProp(PropKind kind, const glm::vec3& position, float yaw, const glm::vec3& velocity)
{
    if (m_props.size() >= kMaxProps) {
        m_physics->removeAndDestroy(m_props.front().body);
        m_props.erase(m_props.begin());
    }
    const PropInfo& info = propInfo(kind);
    const glm::quat rot = glm::angleAxis(yaw, glm::vec3(0, 1, 0));
    Prop p{kind, m_physics->addDynamic(propShape(kind), position, rot, info.mass, info.friction, info.restitution), {}};
    if (glm::length(velocity) > 0.0f)
        m_physics->bodies().SetLinearVelocity(p.body, toJolt(velocity));
    p.motion.previous = p.motion.current = {position, rot};
    m_props.push_back(p);
}

void Simulation::spawnPlayground()
{
    // Lay things out on the pavement in front of and beside the player.
    const glm::vec3 feet = m_player->feet();
    const float yaw = m_player->yaw();
    const glm::vec3 fwd(std::sin(yaw), 0.0f, std::cos(yaw)), right(-fwd.z, 0.0f, fwd.x);
    const RayHit ground = m_physics->castRay(feet + glm::vec3(0, 1, 0), feet - glm::vec3(0, 2, 0));
    const float y = ground.hit ? ground.point.y : feet.y;
    auto at = [&](float side, float ahead, float lift) { return feet + right * side + fwd * ahead + glm::vec3(0, y - feet.y + lift, 0); };

    // A little pyramid of crates to run into.
    const float c = propInfo(PropKind::Crate).height;
    for (int row = 0; row < 3; ++row)
        for (int i = 0; i < 3 - row; ++i)
            spawnProp(PropKind::Crate, at(-3.0f + (float(i) - (2 - row) * 0.5f) * 0.62f, 2.0f, c * 0.5f + float(row) * c + 0.01f), yaw);
    // A line of traffic cones.
    for (int i = 0; i < 5; ++i)
        spawnProp(PropKind::TrafficCone, at(1.6f, 1.5f + float(i) * 1.2f, 0.36f), yaw);
    spawnProp(PropKind::Barrel, at(2.8f, 3.0f, 0.45f), yaw);
    spawnProp(PropKind::Barrel, at(3.4f, 3.4f, 0.45f), yaw + 0.7f);
    spawnProp(PropKind::TrashCan, at(-1.6f, 4.5f, 0.48f), yaw);
    for (int i = 0; i < 3; ++i)
        spawnProp(PropKind::CardboardBox, at(0.2f + float(i) * 0.55f, 3.6f, 0.19f + 0.0f), yaw + 0.3f * float(i));
    spawnProp(PropKind::CardboardBox, at(0.45f, 3.6f, 0.19f + 0.37f), yaw + 0.5f);
    spawnProp(PropKind::Basketball, at(-0.6f, 2.0f, 0.4f), 0.0f);
}

void Simulation::update(const SimInput& input, float frameSeconds)
{
    // Button presses are kept until a step has seen them.
    m_pending.jump |= input.jump;
    m_pending.toggleRagdoll |= input.toggleRagdoll;
    m_pending.dropProp |= input.dropProp;
    m_pending.blast |= input.blast;
    m_pending.enterExit |= input.enterExit;
    combat::CombatInput& pc = m_pending.combat;
    pc.firePressed |= input.combat.firePressed;
    pc.reload |= input.combat.reload;
    pc.spawnDummies |= input.combat.spawnDummies;
    pc.refillAmmo |= input.combat.refillAmmo;
    if (input.combat.select >= 0)
        pc.select = input.combat.select;
    if (input.combat.cycle != 0)
        pc.cycle = input.combat.cycle;

    m_accumulator += std::min(frameSeconds, 0.25f);
    int steps = 0;
    while (m_accumulator >= kStep && steps < 5) {
        SimInput in = input;
        in.jump = m_pending.jump;
        in.toggleRagdoll = m_pending.toggleRagdoll;
        in.dropProp = m_pending.dropProp;
        in.blast = m_pending.blast;
        in.enterExit = m_pending.enterExit;
        in.combat.firePressed = m_pending.combat.firePressed;
        in.combat.reload = m_pending.combat.reload;
        in.combat.spawnDummies = m_pending.combat.spawnDummies;
        in.combat.refillAmmo = m_pending.combat.refillAmmo;
        in.combat.select = m_pending.combat.select;
        in.combat.cycle = m_pending.combat.cycle;
        m_pending = SimInput{};
        step(in);
        m_accumulator -= kStep;
        ++steps;
    }
    if (steps == 5)
        m_accumulator = std::min(m_accumulator, kStep); // running slow: don't spiral
}

void Simulation::blastAt(const glm::vec3& centre, float radius, float strength)
{
    JPH::BodyInterface& bi = m_physics->bodies();
    for (const Prop& p : m_props) {
        const glm::vec3 pos = toGlm(bi.GetPosition(p.body));
        const glm::vec3 d = pos - centre;
        const float dist = glm::length(d);
        if (dist > radius)
            continue;
        const float falloff = 1.0f - dist / radius;
        const glm::vec3 dir = glm::normalize(d + glm::vec3(0.0f, 0.6f, 0.0f));
        bi.AddImpulse(p.body, toJolt(dir * strength * falloff * propInfo(p.kind).mass));
        bi.AddAngularImpulse(p.body, toJolt(glm::vec3(d.z, 0.0f, -d.x) * 0.2f * falloff * propInfo(p.kind).mass));
    }
    for (const auto& car : m_cars->cars()) {
        const glm::vec3 d = car->current.position - centre;
        const float dist = glm::length(d);
        if (dist > radius * 1.5f)
            continue;
        const float falloff = 1.0f - dist / (radius * 1.5f);
        const float mass = car->vehicle->settings().mass;
        bi.AddImpulse(car->vehicle->body(), toJolt(glm::normalize(d + glm::vec3(0.0f, 1.2f, 0.0f)) * strength * 0.6f * falloff * mass),
                      toJolt(car->current.position + glm::vec3(0.0f, 0.3f, 0.0f)));
    }
    if (m_playerCar)
        return; // safe inside (for now)
    const glm::vec3 d = m_player->bones()[Pelvis].position - centre;
    const float dist = glm::length(d);
    if (dist < radius) {
        const float falloff = 1.0f - dist / radius;
        m_player->knockDown(glm::normalize(d + glm::vec3(0.0f, 0.8f, 0.0f)) * strength * falloff);
    }
}

void Simulation::reportCrime(uint32_t incident, const glm::vec3& where, const std::string& what)
{
    for (PoliceCall& old : m_policeLog)
        if (old.incident == incident) {
            ++old.callers;
            m_newCalls.push_back(old);
            return;
        }
    PoliceCall call{incident, m_time, where, what, 1};
    m_policeLog.push_back(call);
    m_newCalls.push_back(call);
}

std::vector<PoliceCall> Simulation::takePoliceCalls()
{
    std::vector<PoliceCall> out;
    out.swap(m_newCalls);
    return out;
}

void Simulation::lookAround(const SimInput& /*input*/)
{
    const bool onFoot = !m_playerCar && m_player->state() == Player::State::OnFoot;
    const glm::vec3 centre = m_playerCar ? m_playerCar->current.position : m_player->feet();

    // Weapons: what people around can see and hear of the fighting (the
    // last step's: the combat step comes after this one).
    const combat::CombatNoise& noise = m_combat->noise();
    using combat::WeaponClass;
    const bool shown = onFoot && noise.drawn != WeaponClass::None;
    if (shown) {
        if (!m_weaponShown)
            m_weaponIncident = newIncident();
        const bool gun = noise.drawn != WeaponClass::Melee;
        Disturbance d;
        d.kind = Disturbance::Kind::WeaponShown;
        d.position = noise.shooterPosition;
        d.radius = gun ? (noise.aiming ? 30.0f : 20.0f) : (noise.aiming ? 14.0f : 9.0f);
        d.crime = true;
        d.incident = m_weaponIncident;
        d.what = gun ? "someone waving a gun around" : "someone threatening people with a weapon";
        m_disturbances.push_back(d);
    }
    m_weaponShown = shown;
    double newest = m_heardUpTo;
    for (const combat::Gunshot& g : noise.recent) {
        if (g.time <= m_heardUpTo)
            continue;
        newest = std::max(newest, g.time);
        const bool gun = g.weapon != WeaponClass::None && g.weapon != WeaponClass::Melee;
        if (m_time - m_lastShot > 15.0f)
            m_shotIncident = newIncident();
        m_lastShot = m_time;
        Disturbance d;
        d.kind = gun ? Disturbance::Kind::Gunshot : Disturbance::Kind::Panic;
        d.position = g.position;
        d.radius = gun ? std::min(g.loudness * 0.5f, 140.0f) : 12.0f;
        d.crime = true;
        d.incident = m_shotIncident;
        d.what = gun ? "shots fired" : "a fight";
        m_disturbances.push_back(d);
        if (gun && glm::length(g.hitPoint - g.position) > 15.0f) {
            // Bullets landing near people scare them too, even far from the gun.
            Disturbance near = d;
            near.position = g.hitPoint;
            near.radius = 20.0f;
            m_disturbances.push_back(near);
        }
    }
    m_heardUpTo = newest;

    // Who's where: cars for the people, people for the drivers.
    m_scratchCars.clear();
    for (const auto& car : m_cars->cars()) {
        TrafficObstacle o;
        const glm::vec3 p = car->current.position;
        const glm::vec3 f = car->current.rotation * glm::vec3(0, 0, 1);
        const CarModelData& md = m_carModels[size_t(car->model)];
        o.position = {p.x, p.z};
        o.forward = glm::length(glm::vec2(f.x, f.z)) > 0.1f ? glm::normalize(glm::vec2(f.x, f.z)) : glm::vec2(0, 1);
        const glm::vec3 v = car->vehicle->state().velocity;
        o.velocity = {v.x, v.z};
        o.halfLength = md.halfExtents.z;
        o.halfWidth = md.halfExtents.x;
        o.carId = car->id;
        o.player = car.get() == m_playerCar;
        m_scratchCars.push_back(o);
    }
    m_scratchObstacles.clear();
    if (pedestriansEnabled)
        m_peds->obstacles(m_scratchObstacles);
    if (!m_playerCar) {
        TrafficObstacle me;
        const glm::vec3 f = m_player->feet();
        me.position = {f.x, f.z};
        const glm::vec3 v = m_player->velocity();
        me.velocity = {v.x, v.z};
        me.person = true;
        me.player = true;
        m_scratchObstacles.push_back(me);
    }

    if (trafficEnabled)
        m_traffic->beforePhysics(*m_world, centre, m_scratchObstacles, m_time, kStep);
    else
        m_traffic->clear();
    if (pedestriansEnabled) {
        m_peds->step(*m_world, centre, m_scratchCars, m_disturbances, m_time, kStep);
        if (onFoot)
            m_peds->makeWay(m_player->feet(), 0.6f);
    } else {
        m_peds->clear();
    }
    m_disturbances.clear();
    m_time += kStep;
}

void Simulation::stepWildlife(const SimInput& input)
{
    m_wildlife->enabled = wildlifeEnabled;
    wildlife::WildlifeInputs in;
    in.player = m_playerCar ? m_playerCar->current.position : m_player->feet();
    in.playerVelocity = m_playerCar ? m_playerCar->vehicle->state().velocity : m_player->velocity();
    in.playerInCar = m_playerCar != nullptr;
    in.playerDown = m_player->state() == Player::State::Ragdoll || m_player->state() == Player::State::GettingUp;
    in.noise = &m_combat->noise();
    in.cars = m_cars.get();
    m_wildlife->step(*m_world, in, kStep);

    // Bites and swipes.
    for (const wildlife::AnimalAttack& a : m_wildlife->takeAttacks()) {
        if (m_playerCar || m_player->state() != Player::State::OnFoot)
            continue;
        m_hunting->playerHurt(a.damage, a.species);
        if (a.knockDown || m_hunting->playerHealth() <= 0.0f) {
            m_player->knockDown(a.push + glm::vec3(0.0f, 2.0f, 0.0f));
            if (m_hunting->playerHealth() <= 0.0f)
                m_hunting->mauled();
        }
    }
    hunting::HuntingContext ctx;
    ctx.world = m_world.get();
    ctx.wildlife = m_wildlife.get();
    ctx.combat = m_combat.get();
    ctx.player = m_player->feet();
    ctx.playerYaw = m_player->yaw();
    ctx.onFoot = !m_playerCar && m_player->state() == Player::State::OnFoot;
    ctx.time = m_time;
    m_hunting->step(input.hunting, ctx, m_wildlife->takeDeaths(), kStep);
}

void Simulation::step(const SimInput& input)
{
    for (Moving& m : m_playerBones)
        m.previous = m.current;
    for (Prop& p : m_props)
        p.motion.previous = p.motion.current;

    if (input.enterExit)
        getInOrOut();
    lookAround(input);
    stepWildlife(input);
    m_cars->beforePhysics(m_playerCar, input.drive, kStep);
    m_combat->beforePlayer(input.combat, *m_player, m_playerCar, kStep, double(m_time));
    m_player->step(input, kStep);
    m_combat->afterPlayer(*m_player, m_playerCar);
    m_combat->dummies().beforePhysics(kStep);

    const glm::vec3 fwd(std::sin(m_player->yaw()), 0.0f, std::cos(m_player->yaw()));
    if (input.dropProp) {
        static uint32_t next = 0;
        const PropKind kind = PropKind(next++ % uint32_t(PropKind::Count));
        spawnProp(kind, m_player->feet() + fwd * 2.0f + glm::vec3(0.0f, 2.2f, 0.0f), m_player->yaw(),
                  glm::vec3(0.0f, -1.0f, 0.0f));
    }
    if (input.blast)
        blastAt(m_player->feet() + fwd * 3.5f + glm::vec3(0.0f, 0.3f, 0.0f), 9.0f, 14.0f);

    // Keep solid ground under the player, and ahead of a fast car.
    if (m_playerCar) {
        const glm::vec3 p = m_playerCar->current.position, v = m_playerCar->vehicle->state().velocity;
        m_collision->update({p, p + v * 1.5f});
    } else {
        m_collision->update({m_player->feet()});
    }

    m_physics->step(kStep);
    m_player->afterPhysics();
    m_peds->afterPhysics();
    m_wildlife->afterPhysics();
    m_combat->afterPhysics(*m_player);
    if (!m_playerCar) {
        // Fell through the world before its collision loaded, or waded out
        // into deep water (no swimming yet): back to the nearest dry land.
        const glm::vec3 f = m_player->feet();
        const float ground = m_world->groundHeight({f.x, f.z});
        if (f.y < ground - 4.0f || f.y < kWaterLevel - 1.6f) {
            const glm::vec3 land = m_world->nearestDryLand({f.x, f.z});
            m_collision->preload(land, 60.0f);
            const RayHit hit = m_physics->castRay(land + glm::vec3(0, 40.0f, 0), land - glm::vec3(0, 10.0f, 0));
            spawnPlayer({land.x, (hit.hit ? hit.point.y : land.y) + 0.05f, land.z}, m_player->yaw());
        }
    }
    m_cars->afterPhysics();
    if (m_playerCar) {
        Car& car = *m_playerCar;
        const glm::vec3 v = car.vehicle->state().velocity;
        const glm::vec3 lost = m_playerCarVelocity - v;
        const float hit = glm::length(lost);
        if (hit > 17.0f && glm::length(m_playerCarVelocity) > 18.0f) {
            // A crash that stops the car dead throws the driver out through the windscreen.
            const CarDesign& d = carCatalogue()[size_t(car.model)];
            const glm::quat rot = car.current.rotation;
            const glm::vec3 fwd = rot * glm::vec3(0, 0, 1);
            const float cowlZ = d.length * 0.5f - d.windshieldBase;
            const glm::vec3 hips = car.current.position + rot * glm::vec3(0.0f, d.roofHeight + 0.35f, cowlZ + 0.2f);
            m_player->ejectFromCar(hips, rot, m_playerCarVelocity * 0.8f + glm::vec3(0.0f, 2.5f, 0.0f) - fwd * 0.0f);
            m_playerCar = nullptr;
            m_cars->playerCarId = 0;
        } else {
            m_player->sitIn(seatPosition(car), car.current.rotation);
            m_playerCarVelocity = v;
        }
    }
    m_cars->updateParked(*m_world, m_player->feet());

    // What people will react to next step: crashes, people knocked down.
    for (const CrashEvent& e : m_cars->stepCrashes())
        if (e.speed > 5.0f) {
            Disturbance d;
            d.kind = Disturbance::Kind::Crash;
            d.position = e.position;
            d.radius = 18.0f + e.speed * 1.5f;
            m_disturbances.push_back(d);
        }
    for (Disturbance d : m_peds->takeNewDisturbances()) {
        d.incident = newIncident();
        m_disturbances.push_back(d);
    }
    for (const PoliceCall& c : m_peds->takeCalls()) {
        bool known = false;
        for (PoliceCall& old : m_policeLog)
            if (old.incident == c.incident) {
                old.callers += 1;
                known = true;
                m_newCalls.push_back(old);
            }
        if (!known) {
            m_policeLog.push_back(c);
            m_newCalls.push_back(c);
        }
    }

    for (int b = 0; b < BoneCount; ++b)
        m_playerBones[size_t(b)].current = m_player->bones()[size_t(b)];

    JPH::BodyInterface& bi = m_physics->bodies();
    const glm::vec3 playerPos = m_player->feet();
    for (size_t i = 0; i < m_props.size();) {
        Prop& p = m_props[i];
        JPH::RVec3 pos;
        JPH::Quat rot;
        bi.GetPositionAndRotation(p.body, pos, rot);
        p.motion.current = {toGlm(pos), toGlm(rot)};
        if (glm::length(p.motion.current.position - playerPos) > kPropDespawnDistance || p.motion.current.position.y < -50.0f) {
            m_physics->removeAndDestroy(p.body);
            m_props.erase(m_props.begin() + std::ptrdiff_t(i));
            continue;
        }
        ++i;
    }
    ++m_propCounter;
}

} // namespace sandbox
