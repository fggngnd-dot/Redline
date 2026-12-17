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
    m_traffic = std::make_unique<TrafficSystem>(*m_physics, *m_cars, m_carModels);
    m_peds = std::make_unique<PedestrianSystem>(*m_physics);
    m_services = std::make_unique<EmergencyServices>(m_carModels, carModelWithLivery(Livery::Police),
                                                     carModelWithLivery(Livery::Ambulance), carModelWithLivery(Livery::FireEngine));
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
    m_services.reset();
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
    m_services->clear(*m_traffic, *m_peds);
    m_health = 100.0f;
    m_wastedTimer = m_bustedTimer = 0.0f;
    m_peds->clear();
    m_traffic->clear();
    m_cars->clear();
    m_disturbances.clear();
    m_weaponOut = false;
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
        SuspectDescription seen;
        seen.inCar = true;
        seen.carId = car->id;
        seen.carModel = car->model;
        seen.text = std::string("driving off in a stolen ") + colourName(car->paint.linear) + " " +
                    carCatalogue()[size_t(car->model)].make + " " + carCatalogue()[size_t(car->model)].model;
        m_incidentDescriptions[incident] = seen;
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
    m_pending.toggleWeapon |= input.toggleWeapon;
    m_pending.fire |= input.fire;

    m_accumulator += std::min(frameSeconds, 0.25f);
    int steps = 0;
    while (m_accumulator >= kStep && steps < 5) {
        SimInput in = input;
        in.jump = m_pending.jump;
        in.toggleRagdoll = m_pending.toggleRagdoll;
        in.dropProp = m_pending.dropProp;
        in.blast = m_pending.blast;
        in.enterExit = m_pending.enterExit;
        in.toggleWeapon = m_pending.toggleWeapon;
        in.fire = m_pending.fire;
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
        if (dist < radius * 0.55f && car.get() != m_playerCar)
            m_services->igniteCar(*car, 1.5f); // a blast this close sets the car alight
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

std::vector<glm::vec3> Simulation::takeShots()
{
    std::vector<glm::vec3> out;
    out.swap(m_shots);
    return out;
}

std::vector<PoliceCall> Simulation::takePoliceCalls()
{
    std::vector<PoliceCall> out;
    out.swap(m_newCalls);
    return out;
}

void Simulation::lookAround(const SimInput& input)
{
    const bool onFoot = !m_playerCar && m_player->state() == Player::State::OnFoot;
    const glm::vec3 centre = m_playerCar ? m_playerCar->current.position : m_player->feet();

    // The pistol.
    if (input.toggleWeapon && onFoot) {
        m_weaponOut = !m_weaponOut;
        if (m_weaponOut) {
            m_weaponIncident = newIncident();
            m_incidentDescriptions[m_weaponIncident] = describePlayer();
        }
        redline::log::info(m_weaponOut ? "Pistol out" : "Pistol away");
    }
    if (m_weaponOut && onFoot) {
        Disturbance d;
        d.kind = Disturbance::Kind::WeaponShown;
        d.position = m_player->feet() + glm::vec3(0.0f, 1.3f, 0.0f);
        d.radius = input.aiming ? 30.0f : 20.0f;
        d.crime = true;
        d.incident = m_weaponIncident;
        d.what = "someone waving a gun around";
        m_disturbances.push_back(d);
        if (input.fire) {
            if (m_time - m_lastShot > 15.0f) {
                m_shotIncident = newIncident();
                m_incidentDescriptions[m_shotIncident] = describePlayer();
            }
            m_lastShot = m_time;
            const auto& hand = m_player->bones()[ForeArmR];
            const glm::vec3 muzzle = hand.position + hand.rotation * glm::vec3(0.0f, -m_rig.boneLength(ForeArmR) - 0.2f, 0.0f);
            m_shots.push_back(muzzle);
            Disturbance g;
            g.kind = Disturbance::Kind::Gunshot;
            g.position = muzzle;
            g.radius = 95.0f;
            g.crime = true;
            g.incident = m_shotIncident;
            g.what = "shots fired";
            m_disturbances.push_back(g);
        }
    }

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
    serviceStep(input, m_disturbances);
    m_disturbances.clear();
    // What the services did this step (officers' shots, a burning car) is seen next step.
    m_disturbances.insert(m_disturbances.end(), m_serviceDisturbances.begin(), m_serviceDisturbances.end());
    m_serviceDisturbances.clear();
    m_time += kStep;
}

void Simulation::step(const SimInput& rawInput)
{
    // Busted or wasted: no say in what happens for a few seconds.
    SimInput input = rawInput;
    if (m_bustedTimer > 0.0f || m_wastedTimer > 0.0f) {
        input = SimInput{};
        input.cameraYaw = rawInput.cameraYaw;
    }
    for (Moving& m : m_playerBones)
        m.previous = m.current;
    for (Prop& p : m_props)
        p.motion.previous = p.motion.current;

    if (input.enterExit)
        getInOrOut();
    lookAround(input);
    m_cars->beforePhysics(m_playerCar, input.drive, kStep);
    PlayerInput playerInput = input;
    playerInput.weaponOut = m_weaponOut && !m_playerCar;
    playerInput.aiming = playerInput.aiming && playerInput.weaponOut;
    m_player->step(playerInput, kStep);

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
    for (const CrashEvent& e : m_cars->stepCrashes()) {
        if (e.speed > 19.0f)
            for (const auto& car : m_cars->cars())
                if (car->damage > 0.6f && glm::length(car->current.position - e.position) < 4.0f && car.get() != m_playerCar)
                    m_services->igniteCar(*car, 10.0f); // a hard smash: smoke, then flames
        if (e.speed > 5.0f) {
            Disturbance d;
            d.kind = Disturbance::Kind::Crash;
            d.position = e.position;
            d.radius = 18.0f + e.speed * 1.5f;
            m_disturbances.push_back(d);
        }
    }
    for (Disturbance d : m_peds->takeNewDisturbances()) {
        d.incident = newIncident();
        if (d.crime)
            m_incidentDescriptions[d.incident] = describePlayer();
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
        if (servicesEnabled) {
            auto it = m_incidentDescriptions.find(c.incident);
            m_services->call(*m_world, c, it != m_incidentDescriptions.end() ? it->second : describePlayer(), m_time);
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

// ---- The emergency services ----------------------------------------------------------

SuspectDescription Simulation::describePlayer() const
{
    SuspectDescription d;
    if (m_playerCar) {
        const CarDesign& cd = carCatalogue()[size_t(m_playerCar->model)];
        d.inCar = true;
        d.carId = m_playerCar->id;
        d.carModel = m_playerCar->model;
        d.text = std::string("driving a ") + colourName(m_playerCar->paint.linear) + " " + cd.make + " " + cd.model;
    } else {
        d.text = "on foot: dark bomber jacket over a white tee, jeans, white trainers";
    }
    return d;
}

std::vector<std::string> Simulation::takeMessages()
{
    std::vector<std::string> out;
    out.swap(m_messages);
    return out;
}

bool Simulation::igniteNearestCar(const glm::vec3& near, float reach)
{
    Car* best = nullptr;
    float bestD = reach;
    for (const auto& c : m_cars->cars()) {
        const float d = glm::length(c->current.position - near);
        if (c.get() != m_playerCar && d < bestD) {
            bestD = d;
            best = c.get();
        }
    }
    if (!best)
        return false;
    best->damage = std::max(best->damage, 0.7f);
    m_services->igniteCar(*best, 1.0f);
    redline::log::info("A car caught fire " + std::to_string(int(bestD)) + " m away");
    return true;
}

bool Simulation::injureNearestPerson(const glm::vec3& near, float reach)
{
    Pedestrian* best = nullptr;
    float bestD = reach;
    for (auto& p : m_peds->people()) {
        const float d = glm::length(p->position - near);
        if (p->role == Pedestrian::Role::Civilian && p->state != Pedestrian::State::Down &&
            p->state != Pedestrian::State::Ragdoll && !p->hidden && d < bestD && d > 2.0f) {
            bestD = d;
            best = p.get();
        }
    }
    if (!best)
        return false;
    m_peds->injure(*best, glm::vec3(0.0f, 1.5f, 0.0f) + glm::vec3(std::sin(best->yaw), 0.0f, std::cos(best->yaw)) * -2.0f, 0.9f);
    redline::log::info("Someone collapsed " + std::to_string(int(bestD)) + " m away");
    return true;
}

void Simulation::respawnAt(StationKind kind, const char* what)
{
    const glm::vec3 f = m_playerCar ? m_playerCar->current.position : m_player->feet();
    const Station* s = services::nearest(*m_world, kind, {f.x, f.z});
    if (m_playerCar) {
        m_playerCar = nullptr;
        m_cars->playerCarId = 0;
    }
    m_weaponOut = false;
    m_services->standDown();
    m_health = 100.0f;
    if (s) {
        dropPlayerAt(s->door.x + std::sin(s->yaw) * 1.5f, s->door.y + std::cos(s->yaw) * 1.5f, s->yaw);
        m_messages.push_back(std::string(what) + " " + s->name);
        redline::log::info(std::string(what) + " " + s->name);
    }
}

void Simulation::serviceStep(const SimInput& input, const std::vector<Disturbance>& seen)
{
    if (!servicesEnabled || !trafficEnabled || !pedestriansEnabled) {
        if (!m_services->units().empty() || m_services->wanted().active())
            m_services->clear(*m_traffic, *m_peds);
        return;
    }
    const bool inCar = m_playerCar != nullptr;
    PlayerStatus ps;
    ps.feet = inCar ? m_playerCar->current.position : m_player->feet();
    ps.chest = inCar ? ps.feet + glm::vec3(0.0f, 1.1f, 0.0f) : m_player->bones()[Chest].position;
    ps.velocity = inCar ? m_playerCar->vehicle->state().velocity : m_player->velocity();
    ps.car = m_playerCar;
    ps.onFoot = !inCar && m_player->state() == Player::State::OnFoot;
    ps.down = !inCar && (m_player->state() == Player::State::Ragdoll || m_player->state() == Player::State::GettingUp);
    ps.weaponOut = m_weaponOut && !inCar;
    ps.aiming = ps.weaponOut && input.aiming;
    ps.aimDirection = {std::sin(m_player->yaw()), 0.0f, std::cos(m_player->yaw())};
    ps.fired = ps.weaponOut && input.fire;
    ps.description = describePlayer();

    ServiceEvents ev;
    m_services->step(*m_world, *m_traffic, *m_peds, *m_cars, *m_physics, ps, seen, m_time, kStep, ev);
    for (const glm::vec3& shot : ev.shots)
        m_shots.push_back(shot);
    m_serviceDisturbances = std::move(ev.disturbances);
    for (const glm::vec3& at : ev.explosions) {
        blastAt(at, 9.0f, 16.0f);
        Disturbance d;
        d.kind = Disturbance::Kind::Gunshot;
        d.position = at;
        d.radius = 120.0f;
        m_serviceDisturbances.push_back(d);
        m_shots.push_back(at); // a bang
    }
    for (std::string& m : ev.messages) {
        redline::log::info(m);
        m_messages.push_back(std::move(m));
    }

    // Hurt by gunfire: health comes back slowly once out of it.
    if (ev.playerDamage > 0.0f && m_wastedTimer <= 0.0f && m_bustedTimer <= 0.0f) {
        m_health -= ev.playerDamage;
        m_lastHurt = m_time;
        if (m_health <= 0.0f) {
            m_health = 0.0f;
            m_wastedTimer = 6.0f;
            if (m_playerCar)
                getInOrOut();
            m_player->knockDown(glm::vec3(0.0f, 0.5f, 0.0f) - m_player->velocity() * 0.2f);
            m_weaponOut = false;
            m_messages.push_back("WASTED");
            redline::log::info("Wasted");
        }
    } else if (m_time - m_lastHurt > 8.0f && m_health < 100.0f && m_wastedTimer <= 0.0f) {
        m_health = std::min(100.0f, m_health + kStep * 4.0f);
    }
    if (ev.busted && m_bustedTimer <= 0.0f && m_wastedTimer <= 0.0f) {
        m_bustedTimer = 3.0f;
        m_weaponOut = false;
        m_messages.push_back("BUSTED");
    }
    if (m_wastedTimer > 0.0f) {
        m_wastedTimer -= kStep;
        if (m_wastedTimer <= 0.0f)
            respawnAt(StationKind::Hospital, "Wasted: taken to");
    }
    if (m_bustedTimer > 0.0f) {
        m_bustedTimer -= kStep;
        if (m_bustedTimer <= 0.0f)
            respawnAt(StationKind::Police, "Busted: released from");
    }
}

} // namespace sandbox
