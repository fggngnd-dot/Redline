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

Simulation::Simulation(std::shared_ptr<const World> world) : m_world(std::move(world)), m_rig(1.78f, 75.0f)
{
    m_physics = std::make_unique<PhysicsWorld>();
    for (const CarDesign& d : carCatalogue())
        m_carModels.push_back(buildCarModel(d));
    m_cars = std::make_unique<CarSystem>(*m_physics, m_carModels);
    m_combat = std::make_unique<combat::Combat>(*m_physics, m_rig, *m_cars, m_carModels);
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
    m_cars->clear();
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

void Simulation::dropPlayerAt(float x, float z, float yaw)
{
    const float ground = m_world->groundHeight({x, z});
    m_collision->preload({x, ground, z}, 40.0f);
    // Find the top surface under that spot (a roof, a kerb, the road, a hilltop...).
    const RayHit hit = m_physics->castRay({x, 1500.0f, z}, {x, -59.0f, z});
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

void Simulation::step(const SimInput& input)
{
    for (Moving& m : m_playerBones)
        m.previous = m.current;
    for (Prop& p : m_props)
        p.motion.previous = p.motion.current;

    if (input.enterExit)
        getInOrOut();
    m_time += kStep;
    m_cars->beforePhysics(m_playerCar, input.drive, kStep);
    m_combat->beforePlayer(input.combat, *m_player, m_playerCar, kStep, m_time);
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
