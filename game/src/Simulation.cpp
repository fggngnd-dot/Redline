#include "Simulation.h"
#include "construction/ConstructionView.h"
#include "coast/CoastFeatures.h"
#include "map/MapPlaces.h"
#include "vehicles/CarFences.h"
#include "schools/ShutSchools.h"
#include "weather/SnowCover.h"
#include "vehicles/WalkIn.h"

#include "CarPacks.h"
#include "PeriodTraffic.h"
#include "weather/Felled.h"
#include "weather/CarSnow.h"
#include <redline/Profiler.h>
#include <chrono>
#include <optional>
// A profiler section for one part of the step (shows in hitch logs and live stats).
#define RL_SIM_SCOPE(name) redline::profile::Scope simSection_(name)
// A section that isn't one block: started and ended by hand (std::optional holds the Scope).
#define RL_SIM_SECTION_BEGIN(var, name) std::optional<redline::profile::Scope> var; var.emplace(name)
#define RL_SIM_SECTION_END(var) var.reset()
#include "life/Life.h"
#include "memory/Memory.h"
#include "memory/Social.h"
#include "memory/Revenge.h"
#include "memory/Feuds.h"
#include "memory/Ties.h"
#include "investigation/Cases.h"
#include <redline/Profiler.h>
#include "destruction/Blast.h"
#include "roads/RoadNetwork.h"
#include "timetravel/Era.h"
#include "Random.h"
#include "Weather.h"
#include "vehicles/Handling.h"
#include "StreetProps.h"
#include "vehicles/softbody/CrashSystem.h"
#include "CharacterMeshes.h"
#include "WorldMeshes.h"
#include "services/Places.h"
#include "Streets.h"
#include "damage/Scene.h"
#include "gore/GoreSettings.h"
#include "water/BoatMeshes.h"

#include <glm/gtc/matrix_transform.hpp>
#include "weather/IceMesh.h"
#include "weather/RoadGrip.h"
#include "wildlife/Species.h"

#include <redline/Log.h>

#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>

#include <algorithm>
#include <sstream>
#include <unordered_map>
#include <iterator>
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>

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
    s.synchronous = Simulation::deterministic;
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
// What a weapon does to a body, in the wound model's terms (damage/Wounds.h).
void woundingOf(combat::WeaponId id, damage::Cause& cause, float& energy)
{
    using W = combat::WeaponId;
    switch (id) {
    case W::Fists: cause = damage::Cause::Blunt; energy = 0.3f; break;
    case W::Knife: cause = damage::Cause::Blade; energy = 1.0f; break;
    case W::Bat: cause = damage::Cause::Blunt; energy = 1.1f; break;
    case W::Pistol: cause = damage::Cause::Bullet; energy = 1.0f; break;
    case W::Smg: cause = damage::Cause::Bullet; energy = 0.9f; break;
    case W::Rifle: cause = damage::Cause::Bullet; energy = 2.4f; break;
    case W::Shotgun: cause = damage::Cause::Pellet; energy = 0.45f; break;
    case W::HuntingRifle: cause = damage::Cause::Bullet; energy = 3.2f; break;
    case W::Bow: cause = damage::Cause::Arrow; energy = 1.4f; break;
    default: cause = damage::Cause::Bullet; energy = 1.0f; break;
    }
}

class PedestrianTargets final : public combat::ShotTargets {
public:
    PedestrianTargets(PedestrianSystem& peds, std::vector<Disturbance>& disturbances, const uint32_t& incident, int& officersHit,
                      const combat::Combat& combat)
        : m_peds(peds), m_disturbances(disturbances), m_incident(incident), m_officersHit(officersHit), m_combat(combat)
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
        if (p)
            p->hurtByPlayer = true;
        if (!p)
            return false;
        damage::Cause cause;
        float energy;
        woundingOf(m_combat.current(), cause, energy);
        if (melee != (cause == damage::Cause::Blade || cause == damage::Cause::Blunt)) {
            cause = melee ? damage::Cause::Blunt : damage::Cause::Bullet; // (a gun swung as a club...)
            energy = melee ? damage / 32.0f : damage / 34.0f;
        }
        const bool down = m_peds.wound(*p, bone, cause, energy, impulse, point);
        if (p->role == Pedestrian::Role::Officer)
            m_officersHit += down ? 2 : 1; // attacking the police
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
    int& m_officersHit;
    const combat::Combat& m_combat;
};

// Lets bullets, arrows and blows land on the animals (and the birds).
class AnimalTargets final : public combat::ShotTargets {
public:
    AnimalTargets(wildlife::WildlifeSystem& w, const combat::Combat& combat, PedestrianSystem& blood)
        : m_w(w), m_combat(combat), m_blood(blood)
    {
    }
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
        if (who & wildlife::WildlifeSystem::kSnakeBit)
            return m_w.hurtSnake(who, damage);
        wildlife::Animal* a = m_w.find(who);
        if (!a)
            return false;
        const combat::WeaponClass weapon = combat::weaponInfo(m_combat.current()).cls;
        if (gore::bloodShown() && (!melee || m_combat.current() == combat::WeaponId::Knife)) {
            // Blood for the gore drawing (it lives with the people's: one queue).
            damage::BloodEvent e;
            e.kind = melee ? damage::BloodEvent::Kind::Cut : damage::BloodEvent::Kind::Entry;
            e.point = point;
            e.direction = glm::length(impulse) > 1e-4f ? -glm::normalize(impulse) : glm::vec3(0, 1, 0);
            e.amount = std::clamp(damage / 60.0f, 0.25f, 1.0f);
            e.animal = true;
            m_blood.addBloodEvent(e);
            if (!melee && damage > 30.0f) {
                e.kind = damage::BloodEvent::Kind::Exit;
                e.point = point - e.direction * 0.35f;
                e.direction = -e.direction;
                m_blood.addBloodEvent(e);
            }
        }
        return m_w.hurt(*a, bone, damage, impulse, point, weapon, melee);
    }

private:
    wildlife::WildlifeSystem& m_w;
    const combat::Combat& m_combat;
    PedestrianSystem& m_blood;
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

bool Simulation::reloadHandling(const std::string& path, std::string* report)
{
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f)
        return false;
    std::string text;
    char buf[4096];
    for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;)
        text.append(buf, n);
    std::fclose(f);
    if (!applyHandling(text, m_carModels, report))
        return false;
    if (m_cars) {
        for (const auto& c : m_cars->cars())
            if (c->vehicle && c->model >= 0 && size_t(c->model) < m_carModels.size())
                c->vehicle->retune(m_carModels[size_t(c->model)].physics);
        m_cars->rebuildCrashStructures();
    }
    return true;
}

// The player's car took damage past the bodywork: say so once per kind, and
// turn the cabin caving in around the driver into injuries.
size_t Simulation::dropUploadedCarMeshes(int model)
{
    if (model < 0 || size_t(model) >= m_carModels.size())
        return 0;
    CarModelData& m = m_carModels[size_t(model)];
    size_t freed = 0;
    for (redline::MeshData* d : {&m.bodyMid, &m.wheel, &m.wheelFar, &m.wheelRear, &m.wheelRearFar, &m.caliper, &m.caliperRear,
                              &m.wheelRim, &m.wheelRimFar, &m.tyreFlat, &m.tyreFlatFar}) {
        freed += d->vertices.capacity() * sizeof(redline::Vertex) + d->indices.capacity() * sizeof(uint32_t) +
                 d->skin.capacity() * sizeof(redline::SkinVertex);
        *d = redline::MeshData{};
    }
    return freed;
}

size_t Simulation::dropUploadedCarMeshes()
{
    size_t freed = 0;
    for (int i = 0; i < int(m_carModels.size()); ++i)
        freed += dropUploadedCarMeshes(i);
    return freed;
}

void Simulation::noteCarDamage(Car& car, bool hurtDriver)
{
    const softbody::CarCrash& c = *car.crash;
    if (m_damageNotesCar != car.id) {
        m_damageNotesCar = car.id;
        m_damageNotes = 0;
        m_cabinFelt = c.cabinIntrusion; // old damage on a car you just got into doesn't hurt
    }
    auto note = [&](uint32_t bit, bool now, const char* text) {
        if (now && !(m_damageNotes & bit)) {
            m_damageNotes |= bit;
            m_messages.push_back(text);
        }
    };
    note(1, c.coolantLeak > 0.0f, "Radiator's split: it's losing coolant");
    note(2, c.heat > 1.0f && !c.seized, "Engine's overheating: it's losing power");
    note(4, c.seized, "The engine seized");
    note(8, c.gearbox < 0.85f, "Gearbox is damaged: it won't find the top gears");
    note(16, c.axleBroken[0] || c.axleBroken[1], car.vehicle->driveLost() ? "A drive shaft snapped: the wheels aren't driven"
                                                                         : "A drive shaft snapped");
    note(32, c.steering < 0.9f, "The steering's bent");
    // The footwell, pillars or roof pushed in on the driver: legs and head take it.
    const float grew = c.cabinIntrusion - m_cabinFelt;
    if (grew > 0.04f) {
        m_cabinFelt = c.cabinIntrusion;
        if (hurtDriver) {
            m_body->hurt(body::Body::Cause::Crash, 8.0f + c.cabinIntrusion * 40.0f, body::HitZone::Leg);
            changeHealth(-grew * 120.0f);
            if (c.cabinIntrusion > 0.12f)
                note(64, true, "The cabin caved in around you");
        }
    }
}

Simulation::Simulation(std::shared_ptr<const World> world) : m_world(std::move(world)), m_rig(1.78f, 75.0f)
{
    animatedBoarding = !deterministic; // (tests get in and out at once, unless a check asks)
    m_physics = std::make_unique<PhysicsWorld>();
    // Made here, not on the first step: the HUD, the flood view and the sounds read it
    // every frame, and the title montage draws frames before the world has stepped once
    // (12-23: a crash at start-up reading the field through a null pointer).
    m_floods = std::make_unique<weather::FloodField>();
    for (const CarDesign& d : carCatalogue())
        m_carModels.push_back(buildCarModel(d, true));
    carpacks::attach(&m_carModels); // the supercars' meshes come and go (CarPacks.h)
    carpacks::waitForReads(deterministic); // same game every run: no racing the worker
    fitBuiltInTyres(m_carModels);
    {
        // Tyres and tuning from the handling file, when there is one.
        const std::string path = handlingPath();
        std::string report;
        if (!path.empty() && reloadHandling(path, &report) && !report.empty())
            redline::log::warn("Handling file " + path + ":\n" + report);
    }
    m_cars = std::make_unique<CarSystem>(*m_physics, m_carModels);
    m_carFences = std::make_unique<CarFences>(*m_physics);
    m_walkIn = std::make_unique<WalkIn>(*m_physics);
    m_traffic = std::make_unique<TrafficSystem>(*m_physics, *m_cars, m_carModels);
    m_peds = std::make_unique<PedestrianSystem>(*m_physics);
    m_life = std::make_unique<life::LifeSystem>(*m_world);
    m_memory = std::make_unique<memory::MemoryStore>();
    m_cases = std::make_unique<investigation::Cases>();
    m_revenge = std::make_unique<memory::RevengeDirector>();
    m_memorials = std::make_unique<memory::Memorials>();
    m_feuds = std::make_unique<memory::FeudBook>(m_life->census());
    m_scenes = std::make_unique<std::vector<investigation::CrimeScene>>();
    m_reputation = std::make_unique<memory::Reputation>();
    // Whether a witness calls it in: what they think of Teo, and his standing round here.
    m_peds->callBias = [this](const Pedestrian& p) {
        if (!lifeEnabled)
            return 1.0f;
        float bias = 1.0f;
        const double now = m_body->clock();
        if (p.resident)
            if (const memory::PersonMemory* m = m_memory->find(p.resident); m && m->recall(now) > 0.3f) {
                if (m->attitude > 0.4f)
                    bias *= 0.45f; // they like him: they didn't see anything
                else if (m->attitude < -0.3f)
                    bias *= 1.4f;  // they've been waiting for this
                if (m->fear > 0.6f)
                    bias *= 0.8f;  // and afraid of what he'd do
            }
        const memory::DistrictStanding& d =
            m_reputation->at(m_life->census(), m_world->blockX(p.position.x), m_world->blockZ(p.position.z));
        if (d.fame > 0.2f)
            bias *= 1.0f - 0.35f * d.standing * std::min(1.0f, d.fame * 1.5f); // round here they look after him, or want him gone
        return bias;
    };
    if (const char* off = std::getenv("REDLINE_NO_LIFE"); off && *off && *off != '0')
        lifeEnabled = false; // compare against the old random crowd
    m_combat = std::make_unique<combat::Combat>(*m_physics, m_rig, *m_cars, m_carModels);
    m_pedTargets = std::make_unique<PedestrianTargets>(*m_peds, m_disturbances, m_shotIncident, m_officersHit, *m_combat);
    m_services = std::make_unique<EmergencyServices>(m_carModels, serviceCarModel(Livery::Police, m_world->settings().year),
                                                     serviceCarModel(Livery::Ambulance, m_world->settings().year), carModelWithLivery(Livery::FireEngine));
    m_services->setYear(m_world->settings().year);
    m_wildlife = std::make_unique<wildlife::WildlifeSystem>(*m_physics);
    m_animalTargets = std::make_unique<AnimalTargets>(*m_wildlife, *m_combat, *m_peds);
    m_allTargets = std::make_unique<BothTargets>(*m_pedTargets, *m_animalTargets);
    m_combat->setTargets(m_allTargets.get());
    m_combat->ghostRay = [this](const glm::vec3& from, const glm::vec3& dir, float range, float& distance, glm::vec3& normal) {
        return trafficEnabled ? m_traffic->raycastGhost(from, dir, range, distance, normal) : 0u;
    };
    m_combat->solidGhost = [this](uint32_t ghost) {
        Car* car = m_traffic->makeSolid(ghost);
        redline::log::info("Combat: hit a far car with no body yet (traffic " + std::to_string(ghost) + ")" +
                           (car ? ": a physics car now" : ": stays a ghost (no ground under it yet)"));
        return car;
    };
    m_hunting = std::make_unique<hunting::Hunting>();
    m_body = std::make_unique<body::Body>();
    m_grid = std::make_unique<power::PowerGrid>(*m_world);
    {
        // The weather knows the island's shape: the lake (lake effect, lake
        // breeze, lake fog), the coast and the Ironbacks.
        weather::Geography geo;
        geo.inLake = [this](glm::vec2 p) { return m_world->island().inLake(p); };
        geo.shoreDistance = [this](glm::vec2 p) { return m_world->island().shoreDistance(p); };
        geo.mountains = [this](glm::vec2 p) { return m_world->island().mountainAmount(p); };
        geo.groundHeight = [this](glm::vec2 p) { return std::max(m_world->island().heightAt(p), 0.0f); };
        geo.halfSize = m_world->sizeMetres() * 0.5f;
        geo.urban = [this](glm::vec2 p) { return m_world->density(p); }; // winter S1: salt and plows, the heat island
        m_weather = std::make_unique<weather::WeatherSystem>(mixHash(m_world->settings().seed, 0x7EA7E3ULL), std::move(geo));
        // Traffic drivers ease off on wet, snowy and icy roads (winter S2).
        const weather::WeatherSystem* wx = m_weather.get();
        m_traffic->gripAt = [wx](glm::vec2 p) { return weather::expectedGrip(wx->groundAt({p.x, 0.0f, p.y})); };
    }
    {
        // The water knows where the lake, the sea and the rivers are.
        water::WaterGeography geo;
        geo.shoreDistance = [this](glm::vec2 p) { return m_world->island().shoreDistance(p); };
        geo.inRiver = [this](glm::vec2 p) {
            const RiverInfo r = m_world->island().river(p);
            if (r.distance < r.halfWidth)
                return true;
            // The Neverglades' sloughs and ponds: sheltered, flat calm water.
            return m_world->island().glades(p).wet > 0.5f && m_world->island().shoreDistance(p) > 0.0f;
        };
        geo.halfSize = m_world->sizeMetres() * 0.5f;
        geo.stillLevel = kWaterLevel;
        // Winter S5: the ice. Its geography first, so the waves can die under it.
        weather::IceGeography ig;
        ig.shoreDistance = geo.shoreDistance;
        ig.inRiver = geo.inRiver;
        ig.inLake = [this](glm::vec2 p) { return m_world->island().inLake(p); };
        ig.floor = [this](glm::vec2 p) { return m_world->island().heightAt(p); };
        ig.origin = m_world->origin();
        ig.size = m_world->sizeMetres();
        ig.stillLevel = kWaterLevel;
        m_ice = std::make_unique<weather::LakeIce>(std::move(ig), mixHash(m_world->settings().seed, 0x1CE5ULL));
        const weather::LakeIce* ice = m_ice.get();
        geo.iceCover = [ice](glm::vec2 p) { return ice->coverAt(p); };
        m_water = std::make_unique<water::WaterSystem>(mixHash(m_world->settings().seed, 0x3A7E5ULL), std::move(geo));
        m_sea = std::make_unique<water::SeaSampler>(*m_water);
    }
    m_boats = std::make_unique<water::BoatSystem>(*m_physics);
    m_boats->ground = [this](glm::vec2 p) { return m_world->groundHeight(p); }; // a hovercraft rides ashore too
    m_bikes = std::make_unique<bikes::BikeSystem>(*m_physics);
    m_aircraft = std::make_unique<aircraft::AircraftSystem>(*m_physics);
    m_aircraft->groundHeight = [this](float x, float z) { return m_world->groundHeight({x, z}); };
    placeMarina();
    m_city = std::make_unique<city::CityServices>(m_carModels);
    m_city->setWorld(m_world.get());
    m_dice = std::make_unique<dice::DiceSystem>();
    m_encounters = std::make_unique<encounters::EncounterSystem>();
    setParkingFilter(&city::CityServices::parkingFilter, m_city.get());
    m_stealth = std::make_unique<stealth::Stealth>();
    m_fight = std::make_unique<fight::FightSystem>();
    streets::setPowerQuery([](const void* grid, glm::vec2 p) { return static_cast<const power::PowerGrid*>(grid)->powered(p); },
                           m_grid.get());
    m_collision = std::make_unique<CollisionStreamer>(*m_physics, collisionSettings(*m_world), collisionGenerator(m_world));
    clearRemovedLots();
    makeDestruction();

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
    carpacks::detach(&m_carModels);
    m_walkIn.reset(); // (its cabins go with the physics world)
    m_playerCar = nullptr;
    m_playerBoat = nullptr;
    m_deckBoatId = m_climbBoatId = 0;
    m_ride = {};
    m_board = {};
    m_excavatorBodies.clear(); // (they go with the physics world)
    m_marina.clear();
    m_harbour.clear();
    m_boatTraffic.clear();
    m_boats.reset();
    m_playerBike = nullptr;
    m_bikes.reset();
    m_pilotAircraft = m_seatAircraft = m_cabinAircraft = 0;
    m_aircraft.reset();
    streets::setPowerQuery(nullptr, nullptr);
    setParkingFilter(nullptr, nullptr);
    m_city->clear(m_traffic.get(), m_peds.get());
    m_dice->clear(m_peds.get(), m_physics.get());
    m_encounters->clear(nullptr);
    m_stealth->clear(*m_physics);
    m_combat.reset();
    m_services.reset();
    m_skyscrapers.reset();
    m_spans.reset();
    m_heroes.reset();
    m_propKnocks.reset(); // its loose props are physics bodies: before the physics world goes
    m_destruction.reset();
    clearSiteCollision();
    clearCrewCones();
    m_construction.reset();
    m_fuel.reset();
    m_reactor.reset();
    m_wildlife.reset();
    m_peds.reset();
    m_traffic.reset();
    m_carFences.reset();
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
    m_services->clear(*m_traffic, *m_peds);
    m_city->clear(m_traffic.get(), m_peds.get());
    m_dice->clear(m_peds.get(), m_physics.get());
    m_encounters->clear(this);
    m_health = 100.0f;
    m_wastedTimer = m_bustedTimer = 0.0f;
    m_peds->clear();
    m_wildlife->clear();
    m_traffic->clear();
    m_walkIn->clear();
    m_walkCar = 0;
    m_walkSpot = -1;
    m_cars->clear();
    m_disturbances.clear();
    m_weaponShown = false;
    m_heardUpTo = -1.0;
    m_stealth->clear(*m_physics);
    m_fight->clear();
    m_fuel.reset(); // it looks at the old world
    clearSiteCollision();
    clearCrewCones();
    m_construction.reset();
    m_constructionEvents.clear();
    m_ruinQuiet.clear();
    m_fuelEvents.clear();
    m_reactor.reset();
    m_reactorScene.reset();
    m_reactorRig = 0.0f;
    m_reactorEvents.clear();
    m_dose = m_doseRate = 0.0f;
    m_doseStage = 0;
    m_playerBoat = nullptr;
    m_deckBoatId = m_climbBoatId = 0;
    m_ride = {};
    m_board = {};
    for (auto& [id, b] : m_excavatorBodies) {
        m_physics->removeAndDestroy(b.tracks);
        m_physics->removeAndDestroy(b.house);
    }
    m_excavatorBodies.clear();
    m_marina.clear();
    m_harbour.clear();
    m_boatTraffic.clear();
    m_boats->clear();
    m_playerBike = nullptr;
    m_bikeDocks.clear();
    m_bikeDockNoRoom.clear(); // the new world's blocks have their own kerbs
    m_bikes->clear();
    m_world = std::move(world);
    m_services->setCars(serviceCarModel(Livery::Police, m_world->settings().year), serviceCarModel(Livery::Ambulance, m_world->settings().year));
    m_services->setYear(m_world->settings().year);
    // The census is of this world's blocks (a new seed, or another year).
    if (m_peds)
        m_peds->life = nullptr;
    m_life = std::make_unique<life::LifeSystem>(*m_world);
    if (m_feuds)
        m_feuds->setCensus(m_life->census()); // (it held the old one)
    m_feudScene = {};
    placeMarina();
    m_city->setWorld(m_world.get());
    m_grid = std::make_unique<power::PowerGrid>(*m_world);
    streets::setPowerQuery([](const void* grid, glm::vec2 p) { return static_cast<const power::PowerGrid*>(grid)->powered(p); },
                           m_grid.get());
    m_skyscrapers.reset();
    m_spans.reset();
    m_heroes.reset();
    m_destruction.reset();
    clearRemovedLots();
    m_chunkRebuilds.clear();
    m_collision->reset(collisionGenerator(m_world));
    makeDestruction();
    glm::vec3 eye, look;
    m_world->findSpawn(eye, look);
    const glm::vec3 d = look - eye;
    spawnPlayer(glm::vec3(eye.x, m_world->settings().kerbHeight + 0.05f, eye.z), std::atan2(d.x, d.z));
}

void Simulation::resetAfterStressTest()
{
    endExcavatorRide();
    glm::vec3 feet = m_player->feet();
    if (m_playerCar)
        feet = m_playerCar->current.position + glm::vec3(0.0f, 0.5f, 0.0f);
    dropPlayerBike();
    if (m_playerBoat) {
        // Ashore: the nearest dry land (no swimming yet).
        const glm::vec3 land = m_world->nearestDryLand({feet.x, feet.z});
        feet = {land.x, std::max(land.y, 0.0f) + 0.5f, land.z};
        m_boats->leave(*m_playerBoat);
        m_playerBoat = nullptr;
    }
    const float yaw = m_player->yaw();
    for (const Prop& p : m_props)
        m_physics->removeAndDestroy(p.body);
    m_props.clear();
    m_playerCar = nullptr;
    m_cars->playerCarId = 0;
    m_combat->clear();
    m_services->clear(*m_traffic, *m_peds);
    m_heatSoak = fire::HeatExposure(); // (and what the fires had done to the cars round them)
    m_fireHeat.clear();
    m_lampPops.clear();
    m_city->clear(m_traffic.get(), m_peds.get());
    m_dice->clear(m_peds.get(), m_physics.get());
    m_encounters->clear(this);
    m_health = 100.0f;
    m_wastedTimer = m_bustedTimer = 0.0f;
    m_peds->clear();
    m_wildlife->clear();
    m_traffic->clear();
    m_walkIn->clear();
    m_walkCar = 0;
    m_walkSpot = -1;
    m_cars->clear();
    m_disturbances.clear();
    m_weaponShown = false;
    m_stealth->clear(*m_physics);
    m_fight->clear();
    clearConstruction();        // no sites (lots they took come back)
    m_destruction->clear(true); // every building stands again
    if (m_propKnocks) {
        m_propKnocks->clear(); // and every meter and lamp post
        if (m_openHydrants)
            m_openHydrants->clear();
        for (const glm::ivec2& c : m_propKnocks->takeCollisionRebuilds())
            m_collision->rebuild({c.x, c.y});
        m_destruction->ghostBoxes.clear();
    }
    m_heroes->clear();          // and every tower and stack
    m_spans->clear();           // and every bridge and El span
    m_skyscrapers->clear();     // and every tower standing again
    m_fuel->clear();           // and every gas station is back open
    m_fuelEvents.clear();
    m_reactor->clear();        // and Unit 0 sealed again, the fallout gone
    m_reactorRig = 0.0f;
    m_reactorEvents.clear();
    m_dose = m_doseRate = 0.0f;
    m_doseStage = 0;
    forwardChunkRebuilds();
    m_grid = std::make_unique<power::PowerGrid>(*m_world);
    streets::setPowerQuery([](const void* grid, glm::vec2 p) { return static_cast<const power::PowerGrid*>(grid)->powered(p); },
                           m_grid.get());
    dropPlayerAt(feet.x, feet.z, yaw, feet.y + 2.0f);
}

void Simulation::spawnPlayer(const glm::vec3& feet, float yaw, bool waitForGround)
{
    dropPlayerBike();
    endExcavatorRide();
    if (m_playerCar) {
        m_playerCar = nullptr;
        m_cars->playerCarId = 0;
    }
    if (m_playerBoat) {
        m_boats->leave(*m_playerBoat);
        m_playerBoat = nullptr;
    }
    if (waitForGround)
        m_collision->preload(feet, 60.0f);
    m_player->teleport(feet, yaw);
    for (int b = 0; b < BoneCount; ++b)
        m_playerBones[size_t(b)].previous = m_playerBones[size_t(b)].current = m_player->bones()[size_t(b)];
}

void Simulation::dropPlayerAt(float x, float z, float yaw, float castFrom)
{
    float ground = m_world->groundHeight({x, z});
    // Out in the lake: onto the nearest dry land instead (on foot; swimming starts from the shore).
    if (m_water && ground < m_water->heightAt({x, z}) - 1.45f && !m_world->dugBelowSea({x, z})) {
        const glm::vec3 land = m_world->nearestDryLand({x, z});
        x = land.x;
        z = land.z;
        ground = m_world->groundHeight({x, z});
    }
    m_collision->preload({x, ground, z}, 40.0f);
    // Find the top surface under that spot (a roof, a kerb, the road, a hilltop...).
    const RayHit hit = m_physics->castRay({x, castFrom, z}, {x, -59.0f, z});
    spawnPlayer({x, hit.hit ? hit.point.y + 0.05f : std::max(ground, 0.0f) + 0.5f, z}, yaw);
}

void Simulation::putPlayerInWater(float x, float z, float yaw)
{
    const float ground = m_world->groundHeight({x, z});
    const float surface = m_water ? m_water->heightAt({x, z}) : kWaterLevel;
    if (ground > surface - 1.45f) {
        dropPlayerAt(x, z, yaw);
        return;
    }
    m_collision->preload({x, surface, z}, 40.0f);
    spawnPlayer({x, surface - 1.6f, z}, yaw);
    m_player->startSwimming();
}

// The turn of the piece a machine's cab sits on (an excavator's upper on its swing lever), about its pivot: the
// identity when the seat is on the body. A cab that slides instead (a pushback tug's, raised to see over a nose)
// gives its rise in `shift`.
static glm::quat seatTurn(const CarModelData& md, const Car& car, glm::vec3& pivot, glm::vec3* shift = nullptr)
{
    pivot = glm::vec3(0.0f);
    if (shift)
        *shift = glm::vec3(0.0f);
    if (md.seatPiece < 0 || size_t(md.seatPiece) >= md.parts.size())
        return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    const PiecePart& p = md.parts[size_t(md.seatPiece)];
    if (p.driver != PieceDriver::Work || p.which < 0 || p.which >= 8)
        return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    const float v = std::clamp(car.work[size_t(p.which)], -1.0f, 1.0f);
    float at = v; // (its table: lever -1..1 to degrees, or to a share of a slide's travel)
    if (p.table.size() >= 2) {
        at = p.table.back().y;
        for (size_t i = 1; i < p.table.size(); ++i)
            if (v <= p.table[i].x) {
                const float k = (v - p.table[i - 1].x) / std::max(p.table[i].x - p.table[i - 1].x, 1e-6f);
                at = p.table[i - 1].y + (p.table[i].y - p.table[i - 1].y) * std::clamp(k, 0.0f, 1.0f);
                break;
            }
    }
    pivot = p.pivot;
    if (p.slide != 0.0f) {
        if (shift)
            *shift = glm::normalize(p.axis) * (at * p.slide);
        return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    }
    return glm::angleAxis(glm::radians(at * p.degrees), glm::normalize(p.axis));
}

glm::vec3 Simulation::seatPosition(const Car& car) const
{
    const CarModelData& md = m_carModels[size_t(car.model)];
    glm::vec3 pivot, shift;
    const glm::quat turn = seatTurn(md, car, pivot, &shift);
    return car.current.position + car.current.rotation * (pivot + turn * (md.driverSeat - pivot) + shift);
}

glm::quat Simulation::seatRotation(const Car& car) const
{
    glm::vec3 pivot;
    return car.current.rotation * seatTurn(m_carModels[size_t(car.model)], car, pivot);
}

void Simulation::spawnPlayerInCar(int model, const glm::vec3& position, float yaw)
{
    if (Car* car = spawnCar(model, uint32_t(model * 7 + 3), position, yaw))
        putPlayerInCar(*car);
}

void Simulation::spawnPlayerInRig(int tractorModel, int trailerModel, const glm::vec3& position, float yaw)
{
    if (Car* car = spawnRig(tractorModel, trailerModel, uint32_t(tractorModel * 7 + 3), position, yaw))
        putPlayerInCar(*car);
}

Car* Simulation::spawnRig(int tractorModel, int trailerModel, uint32_t paint, const glm::vec3& position, float yaw)
{
    m_collision->preload(position, 80.0f);
    const RayHit hit = m_physics->castRay(position + glm::vec3(0, 3.0f, 0), position - glm::vec3(0, 5.0f, 0));
    const glm::vec3 at(position.x, hit.hit ? hit.point.y + 0.05f : position.y, position.z);
    return m_cars->spawnRig(tractorModel, trailerModel, paint, at, yaw);
}

bool Simulation::collisionWarm(const glm::vec3& pos, float radius) { return m_collision->warm(pos, radius); }

Car* Simulation::spawnCar(int model, uint32_t paint, const glm::vec3& position, float yaw)
{
    m_collision->preload(position, 60.0f);
    const RayHit hit = m_physics->castRay(position + glm::vec3(0, 3.0f, 0), position - glm::vec3(0, 5.0f, 0));
    const glm::vec3 at(position.x, hit.hit ? hit.point.y + 0.05f : position.y, position.z);
    return m_cars->spawn(model, paint, at, yaw);
}

const Car* Simulation::lastCar() const
{
    if (!m_cars->lastCarId)
        return nullptr;
    for (const auto& c : m_cars->cars())
        if (c->id == m_cars->lastCarId)
            return c.get();
    return nullptr;
}

std::vector<vehicles::ControlEvent> Simulation::takeVehicleEvents()
{
    std::vector<vehicles::ControlEvent> out;
    out.swap(m_vehicleEvents);
    return out;
}

void Simulation::putPlayerInCar(Car& car)
{
    if (m_playerCar == &car)
        return;
    dropPlayerBike();
    endExcavatorRide();
    if (m_playerBoat) {
        m_boats->leave(*m_playerBoat);
        m_playerBoat = nullptr;
    }
    if (m_playerCar) {
        m_playerCar = nullptr;
        m_cars->playerCarId = 0;
    }
    m_player->enterCar();
    m_playerCar = &car;
    m_cars->playerCarId = car.id;
    car.controls.driverEntered();
    car.controls.setRunning(true); // put straight at the wheel (tests, missions): already running
    m_playerCarVelocity = car.vehicle->state().velocity;
    seatPlayerIn(car);
    for (int b = 0; b < BoneCount; ++b)
        m_playerBones[size_t(b)].previous = m_playerBones[size_t(b)].current = m_player->bones()[size_t(b)];
}

void Simulation::setWanted(int stars)
{
    if (!m_services)
        return;
    if (stars <= 0) {
        m_services->standDown();
        return;
    }
    reportPlayer(stars);
}

void Simulation::putPlayerInBoat(water::Boat& boat)
{
    if (m_playerBoat == &boat)
        return;
    dropPlayerBike();
    endExcavatorRide();
    if (m_playerCar) {
        m_playerCar = nullptr;
        m_cars->playerCarId = 0;
    }
    if (m_playerBoat)
        m_boats->leave(*m_playerBoat);
    m_player->enterCar();
    m_playerBoat = &boat;
    m_boats->take(boat);
    // His now: it's kept (saved) wherever he leaves it. A traffic boat's helmsman gives it up.
    if (!boat.owned) {
        boat.owned = true;
        if (boat.uid == 0)
            boat.uid = m_nextBoatUid++;
    }
    m_boatTraffic.erase(std::remove_if(m_boatTraffic.begin(), m_boatTraffic.end(),
                                       [&](const BoatTraffic& t) { return t.boat == &boat; }),
                        m_boatTraffic.end());
    m_player->sitIn(m_boats->helmPosition(boat), boat.current.rotation);
    for (int b = 0; b < BoneCount; ++b)
        m_playerBones[size_t(b)].previous = m_playerBones[size_t(b)].current = m_player->bones()[size_t(b)];
    const water::BoatDesign& d = m_boats->design(boat);
    redline::log::info("At the helm of a " + d.name);
}

void Simulation::saveBoats(std::ostream& f) const
{
    // owned <uid> <model key> <damage> <fuel> world x y z yaw <tied|anchor|adrift> [home x y z yaw] [aboard]
    f << "next " << m_nextBoatUid << "\n";
    const uint32_t deck = m_deckBoatId;
    for (const auto& bp : m_boats->boats()) {
        const water::Boat& b = *bp;
        if (!b.owned || b.sunk || b.carrier)
            continue; // (on a trailer: saved with the trailers below)
        const glm::vec3 fwd = b.current.rotation * glm::vec3(0, 0, 1);
        const float yaw = std::atan2(fwd.x, fwd.z);
        const char* lie = b.moored ? "tied" : (b.anchored || b.anchor.state != water::BoatAnchor::State::Stowed) ? "anchor" : "adrift";
        // Under way with him at the helm: it's kept where it is, at anchor (that's what leaving it does).
        if (&b == m_playerBoat && !b.moored)
            lie = "anchor";
        f << "owned " << b.uid << " " << water::boatModelKey(b.model) << " " << m_boats->floodShare(b) << " 1 world "
          << b.current.position.x << " " << b.current.position.y << " " << b.current.position.z << " " << yaw << " " << lie;
        const bool placed = std::find(m_marina.begin(), m_marina.end(), &b) != m_marina.end();
        if (placed)
            f << " home " << b.home.x << " " << b.home.y << " " << b.home.z << " " << b.homeYaw;
        if (&b == m_playerBoat || b.id == deck)
            f << " aboard";
        f << "\n";
    }
    // Hauled out (water/BoatSeasons.h): on a trailer where it stands (a winter yard, or wherever he towed it), or
    // laid up away at its slip's position.
    for (const StoredBoat& st : m_stored) {
        if (st.model < 0 || !st.uid)
            continue;
        glm::vec3 at = st.at;
        float yaw = st.yaw;
        float flood = st.flood;
        if (const Car* car = st.trailer ? const_cast<CarSystem&>(*m_cars).byId(st.trailer) : nullptr) {
            at = car->current.position;
            const glm::vec3 fwd = car->current.rotation * glm::vec3(0, 0, 1);
            yaw = std::atan2(fwd.x, fwd.z);
        }
        if (st.boat)
            flood = m_boats->floodShare(*st.boat);
        f << "owned " << st.uid << " " << water::boatModelKey(st.model) << " " << flood << " 1 world " << at.x << " " << at.y << " " << at.z
          << " " << yaw << " " << (st.yard < 0 && st.spot < 0 && st.haveHome && glm::length(at - st.home) < 0.5f ? "laidup" : "yard");
        if (st.haveHome)
            f << " home " << st.home.x << " " << st.home.y << " " << st.home.z << " " << st.homeYaw;
        f << "\n";
    }
}

bool Simulation::loadBoatLine(const std::string& line)
{
    std::istringstream s(line);
    std::string what;
    s >> what;
    if (what == "next") {
        uint32_t n = 1;
        if (s >> n)
            m_nextBoatUid = std::max(m_nextBoatUid, n);
        return true;
    }
    if (what != "owned")
        return false;
    PendingBoat p;
    std::string key, where;
    float damage = 0.0f, fuel = 1.0f;
    if (!(s >> p.uid >> key >> damage >> fuel >> where) || where != "world" || !(s >> p.at.x >> p.at.y >> p.at.z >> p.yaw >> p.lie))
        return false;
    p.model = water::boatModelByKey(key);
    p.flood = std::clamp(damage, 0.0f, 1.0f);
    for (std::string w; s >> w;) {
        if (w == "home" && (s >> p.home.x >> p.home.y >> p.home.z >> p.homeYaw))
            p.haveHome = true;
        else if (w == "aboard")
            p.aboard = true;
    }
    if (p.model < 0) {
        redline::log::warn("Save: a boat we no longer have (" + key + "), left out");
        return true;
    }
    m_nextBoatUid = std::max(m_nextBoatUid, p.uid + 1);
    m_pendingBoats.push_back(p);
    return true;
}

void Simulation::clearOwnedBoats()
{
    m_pendingBoats.clear();
    m_nextBoatUid = 1;
    // His hauled-out boats go; their slips are the season's again (the season puts their boats back in).
    for (size_t i = 0; i < m_stored.size(); ++i)
        if (m_stored[i].model >= 0 && m_stored[i].uid) {
            if (m_playerBoat && m_playerBoat == m_stored[i].boat)
                m_playerBoat = nullptr;
            releaseStored(int(i));
        }
    for (Berth& berth : m_berths)
        berth.ownedBy = 0;
    // Off the boat first, if he's on one of them.
    const water::Boat* deck = m_boats->byId(m_deckBoatId);
    if ((m_playerBoat && m_playerBoat->owned) || (deck && deck->owned) || m_climbBoatId != 0)
        spawnPlayer(m_player->feet() + glm::vec3(0.0f, 0.5f, 0.0f), m_player->yaw());
    m_deckBoatId = m_climbBoatId = 0;
    std::vector<water::Boat*> gone;
    for (const auto& bp : m_boats->boats()) {
        water::Boat& b = *bp;
        if (!b.owned)
            continue;
        if (std::find(m_marina.begin(), m_marina.end(), &b) != m_marina.end()) {
            // Back in its slip, dry and whole, nobody's.
            m_boats->relocate(b, b.home, b.homeYaw);
            m_boats->moor(b);
            b.holes.clear();
            b.flood = 0.0f;
            b.sunk = b.engineDrowned = false;
            b.collarLeft = 1.0f;
            b.collarChambers = 0x1f;
            b.owned = false;
            b.uid = 0;
        } else {
            gone.push_back(&b);
        }
    }
    for (water::Boat* b : gone) {
        if (b == m_playerBoat)
            m_playerBoat = nullptr;
        m_boats->remove(b);
        for (Berth& berth : m_berths)
            if (berth.boat == b)
                berth.boat = nullptr;
    }
    // The slips' boats that came back to them are the berths' own again.
    for (Berth& berth : m_berths)
        if (!berth.boat)
            for (water::Boat* b : berth.group == 1 ? m_harbour : m_marina)
                if (!b->owned && b->model == berth.model && glm::length(b->home - berth.at) < 3.0f) {
                    berth.boat = b;
                    break;
                }
    m_seasonSettle = std::max(m_seasonSettle, 3.0f);
}

void Simulation::finishBoatLoad()
{
    water::Boat* aboard = nullptr;
    for (const PendingBoat& p : m_pendingBoats) {
        if (p.lie == "yard" || p.lie == "laidup") {
            // Out of the water on its trailer (or laid up away): his, so its slip's own boat isn't there either.
            if (p.haveHome)
                for (Berth& berth : m_berths)
                    if (berth.model == p.model && glm::length(berth.at - p.home) < 3.0f && !berth.ownedBy) {
                        berth.ownedBy = p.uid;
                        if (water::Boat* nb = berth.boat) {
                            m_marina.erase(std::remove(m_marina.begin(), m_marina.end(), nb), m_marina.end());
                            m_harbour.erase(std::remove(m_harbour.begin(), m_harbour.end(), nb), m_harbour.end());
                            m_boats->remove(nb);
                            berth.boat = nullptr;
                        }
                        if (berth.stored >= 0)
                            releaseStored(berth.stored);
                        break;
                    }
            int yard = -1, spot = -1;
            if (p.lie == "yard")
                for (size_t y = 0; y < m_yards.size() && yard < 0; ++y)
                    for (size_t k = 0; k < m_yards[y].spots.size(); ++k)
                        if (m_yards[y].spots[k].taken < 0 && glm::length(glm::vec2(m_yards[y].spots[k].at.x - p.at.x, m_yards[y].spots[k].at.z - p.at.z)) < 3.0f) {
                            yard = int(y);
                            spot = int(k);
                            break;
                        }
            const int i = storeBoat(p.model, -1, yard, spot);
            StoredBoat& st = m_stored[size_t(i)];
            st.uid = p.uid;
            st.flood = p.flood;
            st.home = p.home;
            st.homeYaw = p.homeYaw;
            st.haveHome = p.haveHome;
            if (yard < 0) {
                st.at = p.at;
                st.yaw = p.yaw;
                if (p.lie == "yard")
                    st.spot = -2; // on its trailer out of any yard (towed off by him): still stands in the world
            }
            continue;
        }
        water::Boat* b = nullptr;
        if (p.haveHome)
            // One of the marina's: it's that boat, moved from its slip.
            for (water::Boat* m : m_marina)
                if (!m->owned && m->model == p.model && glm::length(m->home - p.home) < 3.0f) {
                    b = m;
                    break;
                }
        if (b)
            m_boats->relocate(*b, p.at, p.yaw);
        else
            b = m_boats->spawn(p.model, p.at, p.yaw);
        if (p.haveHome) {
            b->home = p.home;
            b->homeYaw = p.homeYaw;
        }
        b->owned = true;
        b->uid = p.uid;
        b->driven = false;
        if (p.lie == "tied")
            m_boats->moor(*b);
        else if (p.lie == "anchor")
            m_boats->dropAnchor(*b);
        if (p.flood > 0.0f)
            b->flood = p.flood * std::max(b->capacity, 0.5f);
        if (p.aboard)
            aboard = b;
    }
    m_pendingBoats.clear();
    if (aboard)
        putPlayerInBoat(*aboard);
}

void Simulation::placeMarina()
{
    // Navel Pier's south side: slips along the pier wall, out where the lake is deep enough.
    m_marina.clear();
    m_harbour.clear();
    m_boatTraffic.clear();
    // The berths and yards are laid again; the boats in them were cleared with the last world (its trailers go
    // now). Teo's boats that were hauled out are kept, laid up until their slips are found again.
    m_berths.clear();
    m_yards.clear();
    {
        std::vector<StoredBoat> kept;
        for (StoredBoat& st : m_stored) {
            if (Car* car = st.trailer ? m_cars->byId(st.trailer) : nullptr)
                m_cars->remove(car);
            if (st.model < 0 || !st.uid)
                continue;
            st.trailer = 0;
            st.boat = nullptr;
            st.berth = st.yard = st.spot = -1;
            if (st.haveHome) {
                st.at = st.home;
                st.yaw = st.homeYaw;
            }
            kept.push_back(st);
        }
        m_stored = std::move(kept);
    }
    m_seasonDay = -1000.0f;
    m_seasonSettle = 10.0f;
    const LandmarkPlacement* pier = nullptr;
    for (const LandmarkPlacement& l : m_world->landmarks())
        if (l.id == LandmarkId::NavelPier)
            pier = &l;
    if (!pier)
        return;
    // A mixed line-up, small boats nearest the shore end, the cruiser out where it's deepest.
    using water::BoatModel;
    const BoatModel lineUp[] = {BoatModel::Muskrat14,    BoatModel::WaveWeasel,     BoatModel::BigShoulders25, BoatModel::Largemouth20,
                                BoatModel::LazySusan22,  BoatModel::MarineUnitRib,  BoatModel::GoldCoast42,  BoatModel::Lightning39,
                                BoatModel::Stormcrow41};
    const float zc = (pier->min.y + pier->max.y) * 0.5f;
    float x0 = pier->min.x;
    for (float x = pier->min.x - 60.0f; x < pier->max.x; x += 2.0f)
        if (m_world->island().heightAt({x, zc}) < -0.2f) {
            x0 = x - 12.0f;
            break;
        }
    // Lays a line of boats along one of the pier's walls (side -1 south, +1 north), bows east.
    auto lay = [&](const BoatModel* line, size_t count, float side) {
        size_t next = 0;
        for (float x = x0 + 30.0f; x < pier->max.x - 20.0f && next < count;) {
            const int model = int(line[next]);
            const water::BoatDesign& d = water::boatCatalogue()[size_t(model)];
            const float half = d.hull.length * 0.5f;
            const float wall = side < 0.0f ? pier->min.y + 2.0f : pier->max.y - 2.0f;
            const float z = wall + side * (water::overallBeam(d.hull) * 0.5f + 0.7f); // the wall, plus fenders
            const float draft = water::boatRestWaterline(model);
            bool deep = true;
            for (float dx : {-half, 0.0f, half})
                deep = deep && m_world->island().heightAt({x + half + dx, z}) < kWaterLevel - std::max(draft + 0.8f, 1.6f);
            if (!deep) {
                x += 2.0f; // too shallow for the keel
                continue;
            }
            const glm::vec3 at(x + half, kWaterLevel - draft, z);
            layBerth(model, at, glm::half_pi<float>(), 0, m_marina);
            x += d.hull.length + 4.0f;
            ++next;
        }
    };
    lay(lineUp, std::size(lineUp), -1.0f);
    // The north side, along the promenade: the day boats and cruisers people come to look at,
    // the sailing yacht and the 118-footer out at the deep end.
    const BoatModel northLine[] = {BoatModel::Lanzon25,  BoatModel::Breezeway19, BoatModel::Tideway21,  BoatModel::Cormorant23,
                                   BoatModel::Ondina23,  BoatModel::Libeccio33,  BoatModel::Solenne40,  BoatModel::Fulgore118};
    lay(northLine, std::size(northLine), 1.0f);
    placeHarbours();
    // Out of town (batch 3): the airboat by the Saltmarsh airboat tours, the River Cat by Pike's Landing's fuel
    // dock, each tied up in the nearest water deep enough for it. (Until the map's swamp and river water are in
    // the ground, that's the lake shore nearest them.)
    const map::MapPlaces places(*m_world);
    auto tieUpNear = [&](const char* placeName, BoatModel model, float reach) {
        for (const map::MapPlace& pl : places.all()) {
            if (pl.name != placeName)
                continue;
            const water::BoatDesign& d = water::boatCatalogue()[size_t(model)];
            const float draft = water::boatRestWaterline(int(model));
            const float need = kWaterLevel - (draft + 0.3f); // (an airboat runs in a hand's depth of water)
            for (float r = 0.0f; r <= reach; r += r < 200.0f ? 4.0f : 10.0f)
                for (int k = 0; k < (r > 0.0f ? 24 : 1); ++k) {
                    const float a = float(k) * 0.2618f;
                    const glm::vec2 at = pl.position + glm::vec2(std::cos(a), std::sin(a)) * r;
                    const glm::vec2 fore(std::cos(a + 1.5708f), std::sin(a + 1.5708f)); // along the shore
                    bool deep = true;
                    for (float t : {-0.5f, 0.0f, 0.5f})
                        for (float w : {-0.5f, 0.5f})
                            deep = deep && m_world->island().heightAt(at + fore * (t * d.hull.length) +
                                                                       glm::vec2(fore.y, -fore.x) * (w * water::overallBeam(d.hull))) < need;
                    if (!deep)
                        continue;
                    layBerth(int(model), {at.x, kWaterLevel - draft, at.y}, std::atan2(fore.x, fore.y), 2, m_marina);
                    redline::log::info(std::string("Tied up the ") + d.name + " by " + placeName + " at " + std::to_string(int(at.x)) + ", " +
                                       std::to_string(int(at.y)));
                    return;
                }
            redline::log::info(std::string("No water deep enough for the ") + d.name + " near " + placeName);
            return;
        }
    };
    tieUpNear("Saltmarsh Airboat Tours", BoatModel::GladeRunner17, 3000.0f);
    tieUpNear("Pike's Landing Fuel Dock", BoatModel::RiverCat31, 3000.0f);
    tieUpNear("Elm Street Beach", BoatModel::SkirlH6, 3000.0f);
    tieUpNear("Deep Lake Divers Dock", BoatModel::Nautilid3, 3000.0f);
    // Where the trailerable ones spend the winter (water/BoatSeasons.h).
    findBoatYards();
    if (!m_marina.empty())
        redline::log::info("Marina: " + std::to_string(m_marina.size()) + " boats along Navel Pier, x " +
                           std::to_string(int(m_marina.front()->current.position.x)) + ".." +
                           std::to_string(int(m_marina.back()->current.position.x)) + ", z " +
                           std::to_string(int(m_marina.front()->current.position.z)));
}

void Simulation::placeHarbours()
{
    // Each coast pier gets the boats its town would keep there: Deadbolt's
    // charter and pleasure boats, Dam Fine's work skiffs and bass boat, the
    // fishing pier's jon boats and a canoe. They lie alongside the
    // pier's T-head and the outer end of its stem, wherever the water is deep
    // enough for their keels; the ferry pier is left clear for the ferry.
    using water::BoatModel;
    struct Fleet {
        const char* pier;
        bool ferry; // the ferry lands at the T-head: keep it clear
        std::vector<BoatModel> boats;
    };
    const Fleet fleets[] = {
        {"Master Key Pier", false, {BoatModel::BigShoulders25, BoatModel::Largemouth20, BoatModel::LazySusan22, BoatModel::WaveWeasel,
                             BoatModel::GoldCoast42, BoatModel::Muskrat14}},
        {"Eager Beaver Harbor Pier", true, {BoatModel::Muskrat14, BoatModel::BigShoulders25, BoatModel::Muskrat14, BoatModel::Largemouth20,
                                      BoatModel::PaddleDuck}},
        {"Confluence Point Fishing Pier", false, {BoatModel::Muskrat14, BoatModel::PaddleDuck, BoatModel::Muskrat14}},
    };
    const Island& isl = m_world->island();
    for (const Fleet& fleet : fleets) {
        const coast::Feature* f = nullptr;
        for (const coast::Feature& c : m_world->coast().features())
            if (c.kind == coast::FeatureKind::Pier && c.name.find(fleet.pier) != std::string::npos)
                f = &c;
        if (!f)
            continue;
        const glm::vec2 d = f->seaward, side(d.y, -d.x);
        const float end = f->size;
        int tied = 0;
        // Berths: along the T-head's sea face (boats lie across the pier, one each
        // side), unless the ferry lands there, then down both sides of the stem
        // toward shore (boats lie along it), each boat its own length apart.
        float cursor[2] = {end - 1.0f, end - 1.0f};
        int head = fleet.ferry ? 2 : 0;
        for (const BoatModel bm : fleet.boats) {
            const int model = int(bm);
            const water::BoatDesign& des = water::boatCatalogue()[size_t(model)];
            const float half = des.hull.length * 0.5f;
            const float beam = water::overallBeam(des.hull);
            const float draft = water::boatRestWaterline(model);
            for (int tries = 0; tries < 6; ++tries) {
                glm::vec2 c, out, bow;
                int sideUsed = -1;
                if (head < 2 && half < 6.5f) {
                    // Across the T-head's face: the head is 14 m wide.
                    const float sgn = head == 0 ? -1.0f : 1.0f;
                    out = d;
                    bow = sgn < 0.0f ? -side : side;
                    c = f->at + d * (end + 4.0f + beam * 0.5f + 0.7f) + side * (sgn * 3.6f);
                    ++head;
                } else {
                    sideUsed = cursor[0] >= cursor[1] ? 0 : 1;
                    const float sgn = sideUsed == 0 ? -1.0f : 1.0f;
                    if (cursor[sideUsed] - 2.0f * half < end * 0.3f)
                        break;
                    out = side * sgn;
                    bow = d;
                    c = f->at + d * (cursor[sideUsed] - half) + side * (sgn * (1.8f + beam * 0.5f + 0.7f));
                    cursor[sideUsed] -= 2.0f * half + 2.5f;
                }
                bool deep = true;
                for (float t : {-half, 0.0f, half})
                    for (float w : {-0.5f, 0.5f})
                        deep = deep && isl.heightAt(c + bow * t + out * (w * beam)) < kWaterLevel - std::max(draft + 0.6f, 1.2f);
                if (!deep)
                    continue; // too shallow here for the keel: the next berth along
                const glm::vec3 at(c.x, kWaterLevel - draft, c.y);
                layBerth(model, at, std::atan2(bow.x, bow.y), 1, m_harbour);
                ++tied;
                break;
            }
        }
        const glm::vec2 headAt = f->at + d * end;
        redline::log::info(std::string("Harbour: ") + f->name + ", " + std::to_string(tied) + " boats, T-head at " +
                           std::to_string(int(headAt.x)) + " " + std::to_string(int(headAt.y)) + ", seaward " +
                           std::to_string(d.x).substr(0, 5) + " " + std::to_string(d.y).substr(0, 5));
    }
    if (!m_harbour.empty())
        redline::log::info("Harbours: " + std::to_string(m_harbour.size()) + " boats tied up at the coast piers");
}

water::Boat* Simulation::boatOffPier(int model)
{
    for (water::Boat* b : m_marina)
        if (b->model == model)
            return b;
    const LandmarkPlacement* pier = nullptr;
    for (const LandmarkPlacement& l : m_world->landmarks())
        if (l.id == LandmarkId::NavelPier)
            pier = &l;
    if (!pier)
        return nullptr;
    const water::BoatDesign& d = water::boatCatalogue()[size_t(model)];
    const glm::vec3 at(pier->max.x + 40.0f + d.hull.length * 0.5f, kWaterLevel - water::boatRestWaterline(model),
                       (pier->min.y + pier->max.y) * 0.5f);
    return m_boats->spawn(model, at, glm::half_pi<float>());
}

bool Simulation::deepWater(glm::vec2 p, float depth) const
{
    return m_world->island().heightAt(p) < kWaterLevel - depth && m_water->isWater(p);
}

bool Simulation::clearRun(glm::vec2 a, glm::vec2 b, float depth) const
{
    const float len = glm::length(b - a);
    const int n = std::max(int(len / 20.0f), 1);
    for (int i = 0; i <= n; ++i)
        if (!deepWater(glm::mix(a, b, float(i) / float(n)), depth))
            return false;
    return true;
}

void Simulation::stepBoatTraffic(glm::vec3 me)
{
    using water::BoatModel;
    const glm::vec2 here(me.x, me.z);
    // Gone too far from the player, or sunk out of sight: tied off and taken away.
    for (size_t i = 0; i < m_boatTraffic.size();) {
        BoatTraffic& t = m_boatTraffic[i];
        const glm::vec2 at(t.boat->current.position.x, t.boat->current.position.z);
        if (!boatTrafficEnabled || glm::length(at - here) > 1800.0f || t.stuck > 30.0f) {
            if (m_playerBoat != t.boat)
                m_boats->remove(t.boat);
            m_boatTraffic[i] = m_boatTraffic.back();
            m_boatTraffic.pop_back();
            continue;
        }
        ++i;
    }
    if (!boatTrafficEnabled)
        return;

    // A new boat now and then, out of sight on open water round the player.
    m_boatTrafficTimer -= kStep;
    if (m_boatTrafficTimer <= 0.0f && int(m_boatTraffic.size()) < kMaxBoatTraffic) {
        m_boatTrafficTimer = 4.0f;
        Random rng(hashOf(m_boatTrafficSeed++, 0xB0A7));
        const float a = rng.range(0.0f, 6.2831853f), r = rng.range(600.0f, 1200.0f);
        const glm::vec2 p = here + glm::vec2(std::cos(a), std::sin(a)) * r;
        // What's about: mostly pleasure boats, a working boat now and then.
        struct Pick { BoatModel model; float weight; float cruiseLo, cruiseHi; };
        static const Pick picks[] = {
            {BoatModel::BigShoulders25, 3.0f, 0.4f, 0.9f}, {BoatModel::Largemouth20, 2.0f, 0.3f, 1.0f},
            {BoatModel::LazySusan22, 2.0f, 0.4f, 0.8f},    {BoatModel::GoldCoast42, 2.0f, 0.3f, 0.8f},
            {BoatModel::Muskrat14, 1.0f, 0.5f, 1.0f},      {BoatModel::WaveWeasel, 1.0f, 0.5f, 1.0f},
            {BoatModel::WaterTaxi, 1.0f, 0.7f, 0.9f},      {BoatModel::OreDog, 0.6f, 0.6f, 0.8f},
            {BoatModel::MarineUnitRib, 0.5f, 0.4f, 0.7f},  {BoatModel::Lightning39, 0.4f, 0.4f, 0.8f},
            {BoatModel::Brannigan, 0.2f, 0.5f, 0.7f},      {BoatModel::Stormcrow41, 0.3f, 0.4f, 0.8f},
            {BoatModel::Breezeway19, 1.5f, 0.4f, 0.9f},    {BoatModel::Cormorant23, 1.2f, 0.4f, 0.9f},
            {BoatModel::Tideway21, 1.2f, 0.4f, 0.9f},      {BoatModel::Ondina23, 0.6f, 0.5f, 0.9f},
            {BoatModel::Lanzon25, 0.8f, 0.5f, 0.9f},       {BoatModel::Libeccio33, 0.3f, 0.4f, 0.8f},
            {BoatModel::Solenne40, 0.5f, 0.6f, 0.9f},      {BoatModel::Fulgore118, 0.15f, 0.4f, 0.6f},
            {BoatModel::RiverCat31, 0.2f, 0.5f, 0.8f},
        };
        float total = 0.0f;
        for (const Pick& k : picks)
            total += k.weight;
        float roll = rng.range(0.0f, total);
        const Pick* pick = &picks[0];
        for (const Pick& k : picks) {
            if (roll < k.weight) {
                pick = &k;
                break;
            }
            roll -= k.weight;
        }
        const int model = int(pick->model);
        const float draft = water::boatRestWaterline(model);
        const float needs = std::max(draft + 1.5f, 3.0f);
        bool roomy = deepWater(p, needs);
        // Only in its season (water/BoatSeasons.h): nobody's out on a frozen lake, few in the cold shoulders.
        if (boatSeasonsEnabled)
            roomy = roomy && water::inSeason(model, water::boatCalendar(m_boatTrafficSeed * 31u + 7u), m_weather->dayOfYear(),
                                             m_ice->coverAt(p), m_ice->waterTemperature(p));
        for (const auto& b : m_boats->boats())
            roomy = roomy && glm::length(glm::vec2(b->current.position.x, b->current.position.z) - p) > 60.0f;
        if (roomy) {
            const float yaw = rng.range(0.0f, 6.2831853f);
            water::Boat* b = m_boats->spawn(model, {p.x, kWaterLevel - draft, p.y}, yaw);
            b->driven = true;
            BoatTraffic t;
            t.boat = b;
            t.target = p;
            t.cruise = rng.range(pick->cruiseLo, pick->cruiseHi);
            m_boatTraffic.push_back(t);
            if (std::getenv("REDLINE_WATER_DEBUG"))
                redline::log::info("Boat traffic: " + m_boats->design(*b).name + " out at " + std::to_string(int(p.x)) + ", " +
                                   std::to_string(int(p.y)));
        }
    }

    // Each helmsman: head for the waypoint, pick another deep-water one on arrival,
    // ease off near other boats, steer round them.
    for (BoatTraffic& t : m_boatTraffic) {
        water::Boat& b = *t.boat;
        if (&b == m_playerBoat)
            continue;
        const water::BoatDesign& d = m_boats->design(b);
        const glm::vec2 at(b.current.position.x, b.current.position.z);
        const float needs = std::max(water::boatRestWaterline(b.model) + 1.5f, 3.0f);
        if (glm::length(t.target - at) < 40.0f + d.hull.length) {
            Random rng(hashOf(m_boatTrafficSeed++, b.id, 0x7A7));
            for (int k = 0; k < 12; ++k) {
                const float a = rng.range(0.0f, 6.2831853f), r = rng.range(250.0f, 700.0f);
                const glm::vec2 next = at + glm::vec2(std::cos(a), std::sin(a)) * r;
                if (clearRun(at, next, needs)) {
                    t.target = next;
                    break;
                }
            }
        }
        const glm::vec3 fwd3 = b.current.rotation * glm::vec3(0, 0, 1);
        const glm::vec2 fwd = glm::normalize(glm::vec2(fwd3.x, fwd3.z) + glm::vec2(1e-6f, 0.0f));
        glm::vec2 want = glm::normalize(t.target - at + glm::vec2(1e-4f, 0.0f));
        float throttle = t.cruise;
        // Shallows ahead: turn back toward deep water.
        const float look = 30.0f + 4.0f * glm::length(glm::vec2(b.velocity.x, b.velocity.z));
        if (!clearRun(at, at + fwd * look, needs)) {
            want = -fwd;
            throttle = std::min(throttle, 0.25f);
        }
        // Other boats ahead (the player's included): steer away and slow.
        for (const auto& o : m_boats->boats()) {
            if (o.get() == &b)
                continue;
            const glm::vec2 rel(o->current.position.x - at.x, o->current.position.z - at.y);
            const float dist = glm::length(rel);
            const float ahead = glm::dot(rel, fwd);
            if (dist < 70.0f && ahead > 0.0f) {
                // Turn to the side it isn't on ((fwd.y, -fwd.x) is the side the heading grows toward).
                const float side = fwd.x * rel.y - fwd.y * rel.x;
                want = glm::normalize(want + glm::vec2(fwd.y, -fwd.x) * (side > 0.0f ? 1.0f : -1.0f) * 1.5f);
                throttle = std::min(throttle, 0.15f + 0.6f * dist / 70.0f);
            }
        }
        // The wheel: + steers right, turning the heading (atan2(x, z)) down; cross < 0 when
        // the way it wants to go has a bigger heading than the way it points.
        const float cross = fwd.x * want.y - fwd.y * want.x;
        const float dot = glm::dot(fwd, want);
        const float steer = std::clamp(2.0f * std::atan2(cross, dot), -1.0f, 1.0f);
        b.controls.throttle = dot < 0.0f ? std::min(throttle, 0.3f) : throttle;
        b.controls.steer = steer;
        t.stuck = glm::length(glm::vec2(b.velocity.x, b.velocity.z)) < 0.5f ? t.stuck + kStep : 0.0f;
    }
    if (std::getenv("REDLINE_WATER_DEBUG") && ++m_boatTrafficLog % 300 == 0)
        for (const BoatTraffic& t : m_boatTraffic) {
            char line[200];
            std::snprintf(line, sizeof line, "Boat traffic: %s at %.0f, %.0f doing %.1f m/s, %.0f m to its waypoint",
                          m_boats->design(*t.boat).name.c_str(), double(t.boat->current.position.x), double(t.boat->current.position.z),
                          double(m_boats->speed(*t.boat)),
                          double(glm::length(t.target - glm::vec2(t.boat->current.position.x, t.boat->current.position.z))));
            redline::log::info(line);
        }
}

bool Simulation::getOffBoat()
{
    // Onto a dock or the shore beside the boat, if there's one within a step.
    water::Boat& boat = *m_playerBoat;
    const water::BoatDesign& d = m_boats->design(boat);
    const glm::quat rot = boat.current.rotation;
    const glm::vec3 helm = m_boats->helmPosition(boat);
    const glm::vec3 tries[] = {{water::overallBeam(d.hull) * 0.5f + 0.6f, 0.0f, -0.5f}, {-(water::overallBeam(d.hull) * 0.5f + 0.6f), 0.0f, -0.5f},
                               {water::overallBeam(d.hull) * 0.5f + 0.6f, 0.0f, 1.5f},  {-(water::overallBeam(d.hull) * 0.5f + 0.6f), 0.0f, 1.5f},
                               {0.0f, 0.0f, d.hull.length * 0.5f + 0.8f}, {water::overallBeam(d.hull) * 0.5f + 1.1f, 0.0f, -2.0f},
                               {-(water::overallBeam(d.hull) * 0.5f + 1.1f), 0.0f, -2.0f}};
    for (const glm::vec3& t : tries) {
        glm::vec3 at = boat.current.position + rot * (t + glm::vec3(0.0f, d.hull.depth, 0.0f));
        at.y = boat.current.position.y + d.hull.depth;
        m_collision->preload(at, 20.0f);
        const RayHit hit = m_physics->castRay(at + glm::vec3(0, 2.5f, 0), at - glm::vec3(0, 3.5f, 0));
        if (!hit.hit)
            continue;
        const float water = m_water->heightAt({hit.point.x, hit.point.z});
        if (hit.point.y < water + 0.15f || hit.point.y > helm.y + 1.6f)
            continue;
        const glm::vec3 feet = hit.point + glm::vec3(0.0f, 0.03f, 0.0f);
        const glm::vec3 fwd = rot * glm::vec3(0, 0, 1);
        m_player->exitCar(feet, std::atan2(fwd.x, fwd.z), boat.velocity);
        if (glm::length(boat.velocity) < 1.5f && boat.anchor.state == water::BoatAnchor::State::Stowed)
            m_boats->moor(boat); // tied up alongside where she lies
        m_boats->leave(boat);
        m_playerBoat = nullptr;
        redline::log::info("Off the boat");
        return true;
    }
    return false;
}

void Simulation::standUpFromHelm()
{
    // Up from the wheel onto the deck (boats B1): the engine idles on and she carries on as she was.
    water::Boat& boat = *m_playerBoat;
    const glm::vec3 fwd = boat.current.rotation * glm::vec3(0, 0, 1);
    const glm::vec3 at = m_boats->standPosition(boat);
    m_boats->standUp(boat);
    m_playerBoat = nullptr;
    m_player->teleportMoving(at, std::atan2(fwd.x, fwd.z), boat.velocity + glm::cross(boat.angularVelocity, at - boat.current.position));
    m_deckBoatId = boat.id;
    redline::log::info("Up from the helm");
}

void Simulation::stepDeck()
{
    // Boats B1: standing on a boat's deck. He turns as she turns, and his weight presses where he stands.
    water::Boat* deck = nullptr;
    if (!m_playerCar && !m_playerBoat && m_player->state() == Player::State::OnFoot) {
        const JPH::BodyID g = m_player->groundBody();
        if (!g.IsInvalid())
            deck = m_boats->find(g);
    }
    if (deck) {
        m_player->turnWith(deck->angularVelocity.y * kStep);
        m_boats->addLoad(*deck, glm::vec3(0.0f, -m_player->rig().mass() * 9.81f, 0.0f), m_player->feet());
    }
    if (water::Boat* was = m_boats->byId(m_deckBoatId); was && !deck && m_player->state() == Player::State::OnFoot &&
                                                         m_player->onGround()) {
        // Stepped ashore (onto a dock or the beach): the engine's switched off, and alongside she's tied up.
        was->helmLeft = false;
        const glm::vec3 off = m_player->feet() - was->current.position;
        if (glm::length(was->velocity) < 1.5f && glm::length(glm::vec2(off.x, off.z)) < m_boats->design(*was).hull.length &&
            was->anchor.state == water::BoatAnchor::State::Stowed)
            m_boats->moor(*was);
        m_deckBoatId = 0;
    }
    if (deck)
        m_deckBoatId = deck->id;
    else if (m_player->state() != Player::State::OnFoot)
        m_deckBoatId = 0;
    // Climbing aboard: his weight on the rail while he hangs and pulls himself up (she rolls toward him).
    if (water::Boat* c = m_boats->byId(m_climbBoatId)) {
        if (m_player->climbing()) {
            if (m_player->climbTime() < 2.0f)
                m_boats->addLoad(*c, glm::vec3(0.0f, -m_player->rig().mass() * 9.81f, 0.0f),
                                 c->current.position + c->current.rotation * m_player->climbGrip().point);
        } else {
            m_climbBoatId = 0;
        }
    } else {
        m_climbBoatId = 0;
    }
}

void Simulation::getInOrOut(bool instant)
{
    if (m_board.phase == CarBoarding::Phase::Stop && m_playerCar && !instant) {
        // F again while he brakes to get out: out now (a jump at speed).
        m_board.phase = CarBoarding::Phase::None;
        finishLeaving(*m_playerCar);
        return;
    }
    if (boarding() && !walkingToCar() && m_board.phase != CarBoarding::Phase::Stop)
        return; // (halfway in or out already)
    if (walkingToCar() && instant) {
        m_board = {};
        return;
    }
    if (aircraftGetInOrOut())
        return;
    if (walkInGetInOrOut())
        return;
    if (m_playerBike) {
        getOffBike();
        return;
    }
    if (m_ride.phase == ExcavatorRide::Phase::Seated) {
        m_ride.phase = ExcavatorRide::Phase::ClimbOut; // out of the cab (ExcavatorRide.cpp)
        m_ride.t = 0.0f;
        m_city->leaveExcavator(m_ride.id);
        return;
    }
    if (m_ride.phase != ExcavatorRide::Phase::None)
        return; // (halfway in or out already)
    if (m_playerBoat) {
        // A submarine under the surface: the hatch stays shut until she's up.
        if (m_boats->design(*m_playerBoat).submarine && m_playerBoat->depth > 0.05f) {
            m_messages.push_back("Surface first (hold Space).");
            return;
        }
        // Slow alongside a dock or the shore: step off and tie her up. Anywhere else: up from the wheel.
        if (glm::length(m_playerBoat->velocity) > 1.2f || !getOffBoat())
            standUpFromHelm();
        return;
    }
    if (m_player->climbing())
        return;
    if (m_player->state() == Player::State::OnFoot && !m_playerCar) {
        // A bike in reach wins over a car only if it is the nearer of the two.
        const glm::vec3 me = m_player->feet();
        if (bikes::Bike* bike = m_bikes->nearest(me + glm::vec3(0.0f, 0.6f, 0.0f), 1.3f)) {
            const Car* car = m_cars->nearest(me, 2.6f);
            if (!car || glm::length(car->current.position - me) > glm::length(bike->current.position - me) + 0.8f) {
                putPlayerOnBike(*bike);
                return;
            }
        }
    }
    if (m_player->swimming()) {
        // Alongside a boat in the water: climb aboard at the nearest place on her gunwale (boats B1).
        const glm::vec3 chest = m_player->feet() + glm::vec3(0.0f, 1.35f, 0.0f);
        if (water::Boat* boat = m_boats->nearest(chest, 1.6f); boat && glm::length(boat->velocity) < 2.0f && !boat->sunk) {
            const std::vector<water::BoatGrip>& grips = m_boats->grips(boat->model);
            const water::BoatGrip* best = nullptr;
            float bestD = 1e9f;
            for (const water::BoatGrip& g : grips) {
                const glm::vec3 w = boat->current.position + boat->current.rotation * g.point;
                const float dd = glm::length(glm::vec2(w.x - chest.x, w.z - chest.z));
                if (dd < bestD && g.freeboard < 2.4f) {
                    bestD = dd;
                    best = &g;
                }
            }
            if (best) {
                water::BoatGrip g = *best;
                g.boat = boat->id;
                m_player->climbAboard(g, glm::translate(glm::mat4(1.0f), boat->current.position) * glm::mat4_cast(boat->current.rotation));
                m_climbBoatId = boat->id;
            } else {
                m_messages.push_back("Her sides are too high to climb from the water.");
            }
        }
        return;
    }
    if (water::Boat* deck = m_boats->byId(m_deckBoatId); deck && m_player->state() == Player::State::OnFoot) {
        // On deck by the helm: take the wheel.
        const glm::vec3 helm = m_boats->standPosition(*deck);
        if (glm::length(glm::vec2(helm.x - m_player->feet().x, helm.z - m_player->feet().z)) < 1.6f) {
            putPlayerInBoat(*deck);
            m_deckBoatId = 0;
            return;
        }
    }
    if (m_player->state() == Player::State::OnFoot && !m_playerCar) {
        // A boat alongside wins over a car only if no car is in reach.
        if (water::Boat* boat = m_boats->nearest(m_player->feet(), 1.8f); boat && !m_cars->nearest(m_player->feet(), 2.6f)) {
            putPlayerInBoat(*boat);
            return;
        }
    }
    if (m_playerCar) {
        // Out through the driver's door (or the other one if that side is blocked).
        const Car& car = *m_playerCar;
        const CarModelData& model = m_carModels[size_t(car.model)];
        const glm::quat rot = car.current.rotation;
        glm::vec3 feet = car.current.position + rot * model.driverDoor;
        const glm::vec3 seat = seatPosition(car);
        const glm::vec3 seatLevel(feet.x, seat.y + 0.3f, feet.z);
        int door = model.driverDoor.x > 0.0f ? 0 : 1; // (+x is the car's left: softbody PartKind order)
        if (m_physics->castRay(seat + glm::vec3(0, 0.3f, 0), seatLevel, false).hit) {
            const glm::vec3 other = model.driverDoor * glm::vec3(-1.0f, 1.0f, 1.0f);
            feet = car.current.position + rot * other;
            door = 1 - door;
        }
        (void)feet;
        // Stopped or nearly: he climbs out (CarBoarding.cpp). Moving faster, or thrown out: at once.
        const float speed = glm::length(m_playerCar->vehicle->state().velocity);
        if (!instant && animatedBoarding && !model.astride.on && speed < 2.0f) {
            startLeaving(door);
            return;
        }
        if (!instant && animatedBoarding && !model.astride.on && speed < kBrakeToLeave) {
            // Still rolling, not fast: brake to a stop first, then out (vvslov's 12-26 playtest: F at 30 km/h
            // in the semi threw him onto the floor). Faster than that, F is a jump out.
            m_board = {};
            m_board.phase = CarBoarding::Phase::Stop;
            m_board.carId = m_playerCar->id;
            m_board.door = door;
            return;
        }
        m_board.door = door;
        finishLeaving(*m_playerCar);
        return;
    }
    if (m_player->state() != Player::State::OnFoot)
        return;
    Car* car = walkingToCar() ? m_cars->byId(m_board.carId) : m_cars->nearest(m_player->feet(), 2.6f);
    if (!car) {
        // At an excavator's cab door: climb in (no car nearer to hand).
        if (const uint32_t ex = m_city->excavatorAtDoor(m_player->feet(), 1.8f))
            startExcavatorRide(ex);
        return;
    }
    if (animatedBoarding && !instant && !walkingToCar() && !m_carModels[size_t(car->model)].astride.on) {
        // Not at a door yet: walk up to the nearer one first (stepWalkToCar), then in.
        const CarModelData& md = m_carModels[size_t(car->model)];
        const glm::vec3 local = glm::inverse(car->current.rotation) * (m_player->feet() - car->current.position);
        const glm::vec3 stand(local.x > 0.0f ? std::abs(md.driverDoor.x) : -std::abs(md.driverDoor.x), 0.0f, md.driverDoor.z);
        if (glm::length(glm::vec2(local.x - stand.x, local.z - stand.z)) > 0.6f) {
            m_board = {};
            m_board.phase = CarBoarding::Phase::Walk;
            m_board.carId = car->id;
            return;
        }
    }
    if (walkingToCar())
        m_board = {};
    car->openDoor(m_carModels[size_t(car->model)].driverDoor.x > 0.0f ? 0 : 1, 0.7f); // in, and pulled shut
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
        SuspectDescription seen = describePlayer();
        seen.inCar = true;
        seen.carId = car->id;
        seen.carModel = car->model;
        seen.set(Trait::Vehicle, carCatalogue()[size_t(car->model)].make + " " + carCatalogue()[size_t(car->model)].model, 1.0f, m_time);
        seen.set(Trait::VehicleColour, colourName(car->paint.linear), 1.0f, m_time);
        seen.set(Trait::VehicleState, "stolen", 1.0f, m_time);
        seen.set(Trait::Plate, plateOf(car->id), 1.0f, m_time);
        m_incidentDescriptions[incident] = seen;
        m_services->record().reportStolen(car->id, m_time); // the driver's on the phone already
        redline::log::info("Carjacked a " + carCatalogue()[size_t(car->model)].make + " " +
                           carCatalogue()[size_t(car->model)].model);
    }
    else if (car->slot != 0 && !car->keep)
        m_services->record().reportStolen(car->id, m_time + 240.0f); // somebody's parked car: reported once they notice it's gone
    m_player->enterCar();
    m_playerCar = car;
    m_cars->playerCarId = car->id;
    m_playerCarVelocity = car->vehicle->state().velocity;
    // In at the wheel: a car someone just left running runs on; otherwise it stays off until the
    // engine is started from the vehicle menu or Teo drives off (the throttle turns the key: Cars.cpp).
    car->controls.driverEntered();
    const CarDesign& d = carCatalogue()[size_t(car->model)];
    if (animatedBoarding && !m_carModels[size_t(car->model)].astride.on)
        startBoarding(*car, m_carModels[size_t(car->model)].driverDoor.x > 0.0f ? 0 : 1);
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
    // A line of traffic cones (before rubber cones, about 1950: barrels).
    const int year = m_world->settings().year;
    for (int i = 0; i < 5; ++i) {
        if (year == 0 || year >= 1950)
            spawnProp(PropKind::TrafficCone, at(1.6f, 1.5f + float(i) * 1.2f, 0.36f), yaw);
        else if (i % 2 == 0)
            spawnProp(PropKind::Barrel, at(1.6f, 1.5f + float(i) * 1.2f, 0.45f), yaw + 0.4f * float(i));
    }
    spawnProp(PropKind::Barrel, at(2.8f, 3.0f, 0.45f), yaw);
    spawnProp(PropKind::Barrel, at(3.4f, 3.4f, 0.45f), yaw + 0.7f);
    if (year == 0 || year >= 1965) // a moulded plastic can with a domed lid: none on the street before then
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
    m_pending.greet |= input.greet;
    m_pending.antagonize |= input.antagonize;
    m_pending.blast |= input.blast;
    m_pending.enterExit |= input.enterExit;
    m_pending.diceAct |= input.diceAct;
    m_pending.leaveRunning |= input.leaveRunning;
    m_pending.vehicleCommands.insert(m_pending.vehicleCommands.end(), input.vehicleCommands.begin(), input.vehicleCommands.end());
    m_pending.encounterAct |= input.encounterAct;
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
    bool overBudget = false;
    const auto started = std::chrono::steady_clock::now();
    while (m_accumulator >= kStep && steps < 5) {
        SimInput in = input;
        in.jump = m_pending.jump;
        in.toggleRagdoll = m_pending.toggleRagdoll;
        in.dropProp = m_pending.dropProp;
        in.greet = m_pending.greet;
        in.antagonize = m_pending.antagonize;
        in.blast = m_pending.blast;
        in.enterExit = m_pending.enterExit;
        in.diceAct = m_pending.diceAct;
        in.leaveRunning = m_pending.leaveRunning;
        in.vehicleCommands = std::move(m_pending.vehicleCommands);
        in.encounterAct = m_pending.encounterAct;
        in.combat.firePressed = m_pending.combat.firePressed;
        in.combat.reload = m_pending.combat.reload;
        in.combat.spawnDummies = m_pending.combat.spawnDummies;
        in.combat.refillAmmo = m_pending.combat.refillAmmo;
        in.combat.select = m_pending.combat.select;
        in.combat.cycle = m_pending.combat.cycle;
        m_pending = SimInput{};
        const auto stepStart = std::chrono::steady_clock::now();
        const double namedBefore = redline::profile::frameSum("sim: ");
        step(in);
        const auto stepEnd = std::chrono::steady_clock::now();
        m_lastStepMs = std::chrono::duration<float, std::milli>(stepEnd - stepStart).count();
        // Whatever the step spent outside its named parts, so a slow step never goes unexplained.
        redline::profile::add("sim: other", std::max(0.0, double(m_lastStepMs) - (redline::profile::frameSum("sim: ") - namedBefore)));
        m_accumulator -= kStep;
        ++steps;
        if (stepBudgetMs > 0.0f && m_accumulator >= kStep &&
            std::chrono::duration<float, std::milli>(stepEnd - started).count() + m_lastStepMs > stepBudgetMs) {
            overBudget = true; // another step would run past the budget
            break;
        }
    }
    if (steps == 5 || overBudget) {
        // Running slow: drop the time we couldn't simulate instead of owing it to
        // the next frame (which would make that frame slower still).
        const float owed = m_accumulator;
        m_accumulator = std::min(m_accumulator, kStep * 0.999f);
        m_stepsDropped += uint64_t((owed - m_accumulator) / kStep + 0.5f);
    }
}

void Simulation::blastAt(const glm::vec3& centre, float radius, float strength, bool highExplosive)
{
    if (m_explosions.size() < 64)
        m_explosions.push_back({centre, radius, strength, m_blastFromCar});
    if (m_grid)
        m_grid->blast(centre, radius, strength, m_time);
    if (m_destruction) {
        m_destruction->blast(centre, radius, strength, highExplosive);
        if (m_heroes)
            m_heroes->blast(centre, radius, strength);
        if (m_spans)
            m_spans->blast(centre, destruction::chargeForRadius(radius), highExplosive);
        if (m_skyscrapers)
            m_skyscrapers->blast(centre, destruction::chargeForRadius(radius), highExplosive);
        forwardChunkRebuilds();
    }
    if (m_fuel)
        m_fuel->blast(centre, radius, strength);
    if (m_boats)
        m_boats->blast(centre, radius, strength);
    if (m_reactor)
        m_reactor->blast(centre, radius, strength);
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
        // The blast bends the bodywork (and a car blowing up blows itself apart).
        if (dist < radius * 1.5f)
            m_cars->crashes().blast(*car, centre, radius, strength, dist < 1.2f && radius >= 5.5f); // (a rocket strike counts)
        if (dist < radius * 0.55f && car.get() != m_playerCar)
            m_services->igniteCar(*car, 1.5f); // a blast this close sets the car alight
        // Chain reactions down a row of parked cars: a charge right against
        // one, or a car going up beside it, splits the tank and lights the
        // fuel; the fireball follows a few tenths of a second later.
        if (car.get() != m_playerCar && !(car->crash && car->crash->exploded)) {
            const float cook = m_blastFromCar ? 7.0f : (highExplosive ? std::max(2.4f, radius * 0.5f) : 0.0f);
            const uint32_t roll = (car->id * 2654435761u) ^ uint32_t(m_time * 61.0f);
            if (dist < cook && (!m_blastFromCar || (roll % 100u) < 70u))
                m_services->cookOff(*car, (m_blastFromCar ? 0.1f + 0.05f * dist : 0.05f + 0.06f * dist) + 0.002f * float(roll % 100u));
        }
        if (dist > radius * 1.5f)
            continue;
        const float falloff = 1.0f - dist / (radius * 1.5f);
        const float mass = car->vehicle->settings().mass;
        if (m_blastFromCar && dist < 1.2f) {
            // The car's own tank going up: it jumps a little on its springs and settles back on its wheels. (The
            // full push, off its middle, sent it up 8 m/s turning, and it landed on its roof, a heap that didn't
            // read as a car: the PC check of round 3.) Its panels and glass fly; the shell stays.
            bi.AddImpulse(car->vehicle->body(), toJolt(glm::vec3(0.0f, 1.0f, 0.0f) * std::min(2.2f, strength * 0.16f) * mass));
            continue;
        }
        bi.AddImpulse(car->vehicle->body(), toJolt(glm::normalize(d + glm::vec3(0.0f, 1.2f, 0.0f)) * strength * 0.6f * falloff * mass),
                      toJolt(car->current.position + glm::vec3(0.0f, 0.3f, 0.0f)));
    }
    m_peds->blast(centre, radius * 1.1f, strength);
    if (m_playerCar) {
        // Sitting in a car that blows up is the end; a blast next to it hurts through the glass.
        const float dist = glm::length(m_playerCar->current.position - centre);
        if (m_wastedTimer <= 0.0f && m_bustedTimer <= 0.0f && !godMode && dist < radius) {
            const float falloff = 1.0f - dist / radius;
            if (bodyEnabled)
                m_body->hurt(body::Body::Cause::Crash, strength * falloff * 3.0f);
            if (dist < 1.5f && radius >= 6.0f)
                goDown("Burned alive in the wreck");
            else
                changeHealth(-strength * falloff * 3.5f);
        }
        return;
    }
    const glm::vec3 d = m_player->bones()[Pelvis].position - centre;
    const float dist = glm::length(d);
    if (dist < radius) {
        const float falloff = 1.0f - dist / radius;
        // Close to a big blast is deadly even for Teo; further out it's burns and a beating.
        if (m_wastedTimer <= 0.0f && m_bustedTimer <= 0.0f && !godMode) {
            if (bodyEnabled)
                m_body->hurt(body::Body::Cause::Crash, strength * falloff * 3.0f);
            changeHealth(-strength * falloff * falloff * 9.0f);
        }
        m_player->knockDown(glm::normalize(d + glm::vec3(0.0f, 0.8f, 0.0f)) * strength * falloff);
    } else if (dist < radius * 1.4f) {
        // Further out: the blast shoves and staggers.
        motion::Hit hit;
        hit.kind = motion::Hit::Kind::Blast;
        hit.bone = Chest;
        hit.impulse = glm::normalize(d + glm::vec3(0.0f, 0.5f, 0.0f)) * strength * (1.4f - dist / radius) * 30.0f;
        m_player->stagger(hit);
    }
}

void Simulation::disturb(Disturbance d)
{
    if (d.crime && d.incident == 0) {
        d.incident = newIncident();
        m_incidentDescriptions[d.incident] = describePlayer();
    }
    m_disturbances.push_back(d);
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

void Simulation::lookAround(const SimInput& input)
{
    const bool onFoot = !m_playerCar && m_player->state() == Player::State::OnFoot;
    const glm::vec3 centre = m_playerCar ? m_playerCar->current.position : m_player->feet();

    // Weapons: what people around can see and hear of the fighting (the
    // last step's: the combat step comes after this one).
    const combat::CombatNoise& noise = m_combat->noise();
    using combat::WeaponClass;
    const bool shown = onFoot && noise.drawn != WeaponClass::None;
    if (shown && !m_weaponShown) {
        m_weaponIncident = newIncident();
        m_incidentDescriptions[m_weaponIncident] = describePlayer();
    }
    if (shown && !stealthEnabled) {
        // Without stealth: everyone near enough sees it at once (the old way).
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
    // With stealth, people notice the weapon one by one as their detection
    // meters fill (stealth/), and only they react (Disturbance::onlyFor).
    if (stealthEnabled)
        { RL_SIM_SCOPE("sim: stealth"); stepStealth(input); }
    { RL_SIM_SCOPE("sim: payphone"); stepPayphone(input); }
    double newest = m_heardUpTo;
    for (const combat::Gunshot& g : noise.recent) {
        if (g.time <= m_heardUpTo)
            continue;
        newest = std::max(newest, g.time);
        const bool gun = g.weapon != WeaponClass::None && g.weapon != WeaponClass::Melee;
        if (m_time - m_lastShot > 15.0f) {
            m_shotIncident = newIncident();
            m_incidentDescriptions[m_shotIncident] = describePlayer();
        }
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
    {
        RL_SIM_SCOPE("sim: who's where");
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
            o.burning = m_services->hasFire(car->id); // (traffic keeps back from it: Traffic.cpp)
            o.carId = car->id;
            o.player = car.get() == m_playerCar;
            if (o.player && p.y - groundUnder(o.position) > 2.0f)
                continue; // up in the air: nobody on the ground is in its way
            m_scratchCars.push_back(o);
        }
        // Emergency vehicles among them: people hold back at crossings for a siren and
        // step out of the way of one that wants to get by.
        for (const auto& a : m_traffic->agents())
            if (a->unit && a->car)
                for (TrafficObstacle& o : m_scratchCars)
                    if (o.carId == a->car->id) {
                        o.siren = a->orders.siren && !a->hold;
                        o.parkedService = a->hold || a->arrived;
                        o.serviceDriving = !o.parkedService && a->mode == TrafficAgent::Mode::Driving;
                        break;
                    }
    }
    // Old Shy Town's streetcars, wagons and motor cars (PeriodTraffic.h): people walk round them, and wait
    // for them at the crossings, like any other car.
    if (periodStreetLife(*m_world)) {
        m_scratchMovers.clear();
        periodMovers(*m_world, {centre.x, centre.z}, 90.0f, double(m_time), m_scratchMovers);
        for (const PeriodMover& m : m_scratchMovers) {
            float ahead = 0.0f;
            const glm::vec3 half = periodHalfExtents(m.kind, &ahead);
            TrafficObstacle o;
            o.forward = {std::sin(m.yaw), std::cos(m.yaw)};
            o.position = glm::vec2(m.position.x, m.position.z) + o.forward * ahead;
            o.velocity = o.forward * m.speed;
            o.halfLength = half.z;
            o.halfWidth = half.x;
            m_scratchCars.push_back(o);
        }
    }
    m_peds->today = today;
    if (pedestriansEnabled)
        { RL_SIM_SCOPE("sim: shocks"); postShocks(); }
    m_scratchObstacles.clear();
    if (pedestriansEnabled)
        m_peds->obstacles(m_scratchObstacles);
    if (!m_playerCar && !walkInCar()) { // (riding about inside a vehicle he's no one to stop for: its driver neither)
        TrafficObstacle me;
        const glm::vec3 f = m_player->feet();
        me.position = {f.x, f.z};
        const glm::vec3 v = m_player->velocity();
        me.velocity = {v.x, v.z};
        me.person = true;
        me.player = true;
        m_scratchObstacles.push_back(me);
    }
    // Trees and poles a storm left across the road: drivers go round, or wait.
    stormObstacles(m_scratchObstacles);
    // Blast craters in the road: drivers go round them too.
    if (m_destruction)
        for (const destruction::CraterSystem::Hole& h : m_destruction->craters().roadHoles()) {
            TrafficObstacle o;
            o.position = h.centre;
            o.halfLength = h.radius;
            o.halfWidth = h.radius;
            o.stalled = true;
            m_scratchObstacles.push_back(o);
        }
    // Lanes a city crew has coned off: drivers go round, as round a stalled car.
    for (const city::WorkZone& z : m_city->workZones()) {
        TrafficObstacle o;
        o.position = z.centre;
        o.forward = z.forward;
        o.halfLength = z.halfLength;
        o.halfWidth = z.halfWidth;
        o.stalled = !z.stop;
        m_scratchObstacles.push_back(o);
    }

    if (trafficEnabled && !periodStreetLife(*m_world)) // old Shy Town's traffic is its own (PeriodTraffic.h)
        { RL_SIM_SCOPE("sim: traffic"); m_traffic->beforePhysics(*m_world, centre, m_scratchObstacles, m_time, kStep); }
    else
        m_traffic->clear();
    m_traffic->spectacle = {}; // (shown again next step, if it's still there)
    if (pedestriansEnabled) {
        // Before the motor age took the streets, a downtown corner was packed on foot: 1920s photos of the
        // Loop show sidewalks full kerb to wall at the busy hours (PeriodTraffic.h has the rest of the street).
        const bool walkingCity = periodStreetLife(*m_world);
        m_peds->maxPeople = walkingCity ? 300 : 120;
        m_peds->range = walkingCity ? 75.0f : 130.0f; // the same crowd kept closer in: a full sidewalk round Teo, not a thin one far off
        m_peds->crowdBoost = !walkingCity ? 1.0f : m_world->settings().year < 1900 ? 2.8f : 3.6f;
        m_peds->packed = walkingCity;
        if (lifeEnabled) {
            // The residents' clock: today (from the body clock) at the hour the street is set to.
            const double today = std::floor(m_body->clock() / 24.0) * 24.0;
            m_life->setTime(today + double(m_peds->hour), m_weather->dayOfYear(), m_weather->at(centre).rainRate);
            m_peds->life = m_life.get();
        } else
            m_peds->life = nullptr;
        {
            const auto here = m_weather->at(centre);
            m_peds->rain = here.rainRate;
            m_peds->snowing = here.snowRate > 0.3f;
            // Winter look: bundled against a raw wind, people walk hunched, chin down, hands in pockets.
            const float wind = glm::length(glm::vec2(here.wind.x, here.wind.z));
            const float chill = windChill(here.temperature, wind * 1.4f);
            m_peds->hunch = std::clamp((-chill - 2.0f) / 16.0f, 0.0f, 1.0f) * std::clamp(0.45f + wind / 12.0f + (here.snowRate > 0.3f ? 0.25f : 0.0f), 0.0f, 1.0f);
            m_peds->windDir = wind > 0.5f ? glm::vec2(here.wind.x, here.wind.z) / wind : glm::vec2(0.0f);
        }
        { RL_SIM_SCOPE("sim: people"); m_peds->step(*m_world, centre, m_scratchCars, m_disturbances, m_time, kStep); }
        if (onFoot && !m_dice->playerIn()) // (shuffling round a dice game isn't barging)
            m_peds->bump(m_player->feet(), m_player->velocity(), 0.6f);
        if (lifeEnabled) {
            { RL_SIM_SCOPE("sim: memory"); stepMemory(); }
            { RL_SIM_SCOPE("sim: investigation"); stepInvestigation(); }
            { RL_SIM_SCOPE("sim: revenge"); stepRevenge(); }
        }
    } else {
        m_peds->clear();
    }
    { RL_SIM_SCOPE("sim: services"); serviceStep(m_disturbances); }
    { RL_SIM_SCOPE("sim: city"); stepCity(input); }
    { RL_SIM_SCOPE("sim: dice"); stepDice(); }
    { RL_SIM_SCOPE("sim: encounters"); stepEncounters(input); }
    m_disturbances.clear();
    // What the services did this step (officers' shots, a burning car) is seen next step.
    m_disturbances.insert(m_disturbances.end(), m_serviceDisturbances.begin(), m_serviceDisturbances.end());
    m_serviceDisturbances.clear();
    m_time += kStep;
}

void Simulation::stepCity(const SimInput& input)
{
    // Today's city crews (garbage and tow trucks, sweepers, street-paper sellers, school buses...) have no place
    // in old Shy Town, whose street life is its own (PeriodTraffic, Pedestrians).
    m_city->enabled = cityEnabled && !periodStreetLife(*m_world);
    city::CityInput in;
    in.clock = m_body->clock();
    in.player = m_playerCar ? m_playerCar->current.position : m_player->feet();
    in.onFoot = !m_playerCar && m_player->state() == Player::State::OnFoot;
    in.playerCar = m_playerCar;
    in.interact = input.cityAct;
    in.cash = input.cash;
    in.construction = m_construction.get();
    in.weather = m_weather.get();
    in.tracks = &m_tracks;
    in.time = m_time;
    in.browse = input.cityBrowse;
    {
        const weather::WeatherHere here = m_weather->at(in.player);
        in.temperature = here.temperature;
        in.rain = here.rainRate + here.snowRate;
    }
    if (servicesEnabled && m_services) {
        // The news: what's going on (the open calls, by how big a story each is), and the chase.
        for (const Incident& inc : m_services->incidents()) {
            if (inc.closed)
                continue;
            city::NewsLead l;
            l.id = inc.id;
            l.position = inc.position;
            l.what = inc.what;
            l.age = m_time - inc.time;
            const std::string& w = inc.what;
            auto has = [&](const char* s) { return w.find(s) != std::string::npos; };
            switch (inc.type) {
            case Incident::Type::Fire:
                l.weight = inc.structureFire ? 2 + (inc.alarm >= 2 ? 1 : 0) + (inc.alarm >= 3 ? 1 : 0) : 1;
                break;
            case Incident::Type::Crime:
                l.weight = has("nuclear") ? 5 : has("explosion") ? 3 : has("shots") || has("someone shot") ? 2 : has("carjacking") ? 1 : 0;
                break;
            case Incident::Type::Accident:
                l.weight = has("hit-and-run") || has("run down") ? 2 : 1;
                break;
            default: l.weight = 0; break;
            }
            if (has("nuclear"))
                l.weight = 5;
            if (l.weight > 0)
                in.leads.push_back(std::move(l));
        }
        const WantedLevel& wanted = m_services->wanted();
        in.wantedStars = wanted.active() ? wanted.stars() : 0;
        in.wantedAt = wanted.lastKnown();
        in.policeSeeYou = wanted.active() && wanted.sinceSeen(m_time) < 3.0f;
    }
    m_city->step(*m_world, in, trafficEnabled ? m_traffic.get() : nullptr, pedestriansEnabled ? m_peds.get() : nullptr, *m_cars,
                 kStep);
    for (city::CityEvent& e : m_city->takeEvents()) {
        // The news's live pictures show the police where you are (a sighting, as if an officer saw you).
        if (e.kind == city::CityEvent::Kind::Footage && servicesEnabled && m_services && m_services->wanted().active()) {
            m_services->wanted().sighting(e.position, m_time, describePlayer());
            RadioLine line;
            line.voice = RadioVoice::Dispatcher;
            line.who = "Dispatch";
            line.text = "Units be advised, " + e.text + " has him live on the air. Suspect is at " +
                        services::radioPlace(*m_world, e.position) + ".";
            m_services->radioLine(line, 1.5f);
        }
        m_cityEvents.push_back(std::move(e));
    }
    potholeJolts();
    if (m_cityEvents.size() > 64)
        m_cityEvents.erase(m_cityEvents.begin(), m_cityEvents.begin() + 32);
}

void Simulation::potholeJolts()
{
    // Your car's wheels dropping into an open pothole: a thump through the suspension.
    Car* car = m_playerCar;
    if (!car || !car->vehicle || car->id != m_potholeCar) {
        m_wheelInHole = {};
        m_potholeCar = car ? car->id : 0;
        if (!car || !car->vehicle)
            return;
    }
    const CarDesign& d = carCatalogue()[size_t(car->model)];
    const glm::vec3 pos = car->current.position;
    const glm::quat rot = car->current.rotation;
    const glm::vec3 vel = car->vehicle->state().velocity;
    const float speed = glm::length(glm::vec2(vel.x, vel.z));
    const float front = d.length * 0.5f - d.frontOverhang, rear = front - d.wheelbase;
    const glm::vec3 wheels[4] = {{d.frontTrack * 0.5f, 0.0f, front}, {-d.frontTrack * 0.5f, 0.0f, front},
                                 {d.rearTrack * 0.5f, 0.0f, rear}, {-d.rearTrack * 0.5f, 0.0f, rear}};
    for (int i = 0; i < 4; ++i) {
        const glm::vec3 at = pos + rot * wheels[i];
        float depth = 0.0f;
        const bool in = m_city->potholeUnder(*m_world, {at.x, at.z}, depth);
        if (in && !m_wheelInHole[size_t(i)] && speed > 2.0f) {
            // A sharp push down at that corner, harder the deeper the hole and the faster you hit it.
            const float mass = d.physics.mass;
            const float hit = std::min(1.0f, depth / 0.1f) * std::min(1.0f, speed / 15.0f);
            auto& bi = m_physics->bodies();
            bi.AddImpulse(car->vehicle->body(), toJolt(glm::vec3(0.0f, -mass * (0.6f + 2.2f * hit), 0.0f)), toJolt(at));
            m_lastThump = {at, hit};
            ++m_potholeHits;
        }
        m_wheelInHole[size_t(i)] = in;
    }
}

bool Simulation::sendCityCrew(city::CrewKind kind)
{
    if (!m_traffic || !m_peds)
        return false;
    const glm::vec3 at = m_playerCar ? m_playerCar->current.position : m_player->feet();
    const glm::vec2 near{at.x, at.z};
    switch (kind) {
    case city::CrewKind::Garbage: return m_city->sendGarbageTruck(*m_world, *m_traffic, *m_peds, near);
    case city::CrewKind::Sweeper: return m_city->sendSweeper(*m_world, *m_traffic, near);
    case city::CrewKind::SnowPlow: return m_city->sendSnowPlow(*m_world, *m_traffic, near);
    case city::CrewKind::ParkingAide: return m_city->sendParkingAide(*m_world, *m_peds, near);
    case city::CrewKind::Tow: return towNearestCar();
    case city::CrewKind::Pothole: return m_city->sendPotholeCrew(*m_world, *m_traffic, *m_peds, near);
    case city::CrewKind::LineCrew: return m_city->sendLineCrew(*m_world, *m_traffic, *m_peds, near);
    case city::CrewKind::Rodent: return m_city->sendRodentCrew(*m_world, *m_traffic, *m_peds, near);
    case city::CrewKind::Construction: {
        // Everything the nearest building site's stage still needs, now.
        const construction::Site* best = nullptr;
        float bestD = 400.0f;
        for (const construction::Site& s : m_construction->sites()) {
            const float d = glm::length(glm::max(glm::abs(near - s.centre) - s.halfSize, glm::vec2(0.0f)));
            if (s.stage != construction::Stage::Done && d < bestD)
                bestD = d, best = &s;
        }
        if (!best)
            return false;
        const uint32_t id = best->id;
        const uint8_t missing = uint8_t(best->needs & ~best->worked);
        bool any = false;
        for (uint8_t bit : {uint8_t(construction::Dig), uint8_t(construction::Haul), uint8_t(construction::Pour),
                            uint8_t(construction::Lift), uint8_t(construction::Crew)})
            if (missing & bit)
                any |= m_city->sendSiteCrew(*m_world, *m_traffic, *m_peds, *m_construction, id, bit);
        return any;
    }
    case city::CrewKind::AnimalControl: {
        // The nearest dog whose owner is dead or down.
        uint32_t best = 0;
        float bestD = 250.0f;
        for (const auto& p : m_peds->people())
            if (p->dog && !p->dogHandler &&
                (p->wounds.dead || p->state == Pedestrian::State::Down || p->state == Pedestrian::State::Carried)) {
                const float d = glm::length(glm::vec2(p->position.x - near.x, p->position.z - near.y));
                if (d < bestD) {
                    bestD = d;
                    best = p->id;
                }
            }
        return best && m_city->sendAnimalControl(*m_world, *m_traffic, *m_peds, best);
    }
    case city::CrewKind::Coroner: {
        // The nearest body (not one a van's already coming for). Called in by hand, that includes
        // someone still waiting on an ambulance held up in traffic: they're past its help.
        uint32_t best = 0;
        float bestD = 250.0f;
        for (const auto& p : m_peds->people())
            if (p->wounds.dead && !p->hidden && !p->dog && !p->riding && p->state != Pedestrian::State::Carried) {
                const float d = glm::length(glm::vec2(p->position.x - near.x, p->position.z - near.y));
                if (d < bestD) {
                    bestD = d;
                    best = p->id;
                }
            }
        return best && m_city->sendCoroner(*m_world, *m_traffic, *m_peds, best);
    }
    case city::CrewKind::Mail: return m_city->sendMailCarrier(*m_world, *m_traffic, *m_peds, near);
    case city::CrewKind::SchoolBus: return false; // no school buses run: the schools are shut (schools/ShutSchools.h)
    case city::CrewKind::Landscaper: return m_city->sendLandscapers(*m_world, *m_traffic, *m_peds, near);
    default: break;
    }
    return false;
}

bool Simulation::sendStreetVendor(city::VendorKind kind)
{
    if (!m_traffic || !m_peds)
        return false;
    const glm::vec3 at = m_playerCar ? m_playerCar->current.position : m_player->feet();
    return m_city->sendVendor(*m_world, *m_traffic, *m_peds, kind, glm::vec2(at.x, at.z));
}

bool Simulation::sendNewsVan()
{
    if (!m_traffic || !m_peds)
        return false;
    const glm::vec3 at = m_playerCar ? m_playerCar->current.position : m_player->feet();
    // The nearest open story within a few blocks, or a "developing story" right here.
    glm::vec3 scene = at;
    std::string what = "a developing story";
    uint32_t lead = 0;
    float best = 300.0f;
    if (servicesEnabled && m_services)
        for (const Incident& inc : m_services->incidents())
            if (!inc.closed && inc.type != Incident::Type::Hoax && glm::length(inc.position - at) < best) {
                best = glm::length(inc.position - at);
                scene = inc.position;
                what = inc.what;
                lead = inc.id;
            }
    return m_city->sendNewsVan(*m_world, *m_traffic, *m_peds, scene, what, lead);
}

bool Simulation::sendNewsChopper()
{
    const glm::vec3 at = m_playerCar ? m_playerCar->current.position : m_player->feet();
    const bool chase = servicesEnabled && m_services && m_services->wanted().active();
    m_city->sendNewsChopper(chase ? m_services->wanted().lastKnown() : at, chase ? "a police chase" : "a developing story", chase);
    return true;
}

bool Simulation::towNearestCar()
{
    if (!m_traffic || !m_peds)
        return false;
    const glm::vec3 at = m_playerCar ? m_playerCar->current.position : m_player->feet();
    const Car* best = nullptr;
    float bestD = 60.0f;
    for (const auto& c : m_cars->cars()) {
        if (c.get() == m_playerCar || c->traffic || !c->slot || c->id == m_cars->lastCarId || m_city->towComing(c->id))
            continue;
        const float d = glm::length(glm::vec2(c->current.position.x - at.x, c->current.position.z - at.z));
        if (d < bestD) {
            bestD = d;
            best = c.get();
        }
    }
    return best && m_city->sendTowTruck(*m_world, *m_traffic, *m_peds, *best, false);
}

void Simulation::impoundAfterArrest()
{
    // Arrested in or beside your own car: it goes to the auto pound. A stolen one goes back to
    // its owner (it just isn't yours to come back for).
    const uint32_t id = m_arrestCarId;
    m_arrestCarId = 0;
    if (!id)
        return;
    if (m_cars->lastCarId == id)
        m_cars->lastCarId = 0;
    for (const auto& c : m_cars->cars()) {
        if (c->id != id)
            continue;
        if (c->keep || c->traffic || c->slot != 0 || m_services->record().stolen(c->id, 1e30f))
            return;
        m_city->impoundAfterArrest(*m_world, *m_cars, *c);
        return;
    }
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
        if (godMode)
            continue;
        m_hunting->playerHurt(a.damage, a.species, a.name);
        if (a.name && !a.venom) // a snake bite
            noteAttack({a.from, hud::AttackKind::Melee, a.damage, 0x40000000u | a.animal});
        else if (!a.venom)
            for (const auto& animal : m_wildlife->animals())
                if (animal->id == a.animal)
                    noteAttack({animal->position + glm::vec3(0.0f, 0.6f, 0.0f), hud::AttackKind::Melee, a.damage,
                                0x40000000u | a.animal});
        if (bodyEnabled)
            m_body->hurt(body::Body::Cause::Animal, a.damage);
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

void Simulation::step(const SimInput& rawInput)
{
    // Busted or wasted: no say in what happens for a few seconds.
    SimInput input = rawInput;
    m_wakePressed = m_wakePressed || (rawInput.wakeUp && wastedWaiting());
    {
        // The supercars' light copies: kept while a car of the model is about (CarPacks.h).
        std::vector<bool> inUse(m_carModels.size(), false);
        for (const auto& c : m_cars->cars())
            if (c->model >= 0 && size_t(c->model) < inUse.size())
                inUse[size_t(c->model)] = true;
        // A torn-off wheel or panel still lying about keeps its model's light copy too (the wheel is drawn with it).
        for (const softbody::Debris& d : m_cars->crashes().debris())
            if (d.model >= 0 && size_t(d.model) < inUse.size())
                inUse[size_t(d.model)] = true;
        // (A crew's truck or a bus made straight into traffic, TrafficSystem::spawnService, never went through
        // CarSystem::spawn: its light copy is asked for here. request() does nothing once it's in, or for a model
        // that isn't read on demand.)
        for (const auto& a : m_traffic->agents())
            if (a->model >= 0 && size_t(a->model) < inUse.size() && !inUse[size_t(a->model)]) {
                inUse[size_t(a->model)] = true;
                carpacks::request(a->model);
            }
        carpacks::update(inUse, kStep);
    }
    { RL_SIM_SCOPE("sim: weather"); m_weather->step(kStep, m_hourOfDay, glm::vec3(0.0f)); }
    { RL_SIM_SCOPE("sim: ice"); m_ice->step(kStep, *m_weather); }
    {
        RL_SIM_SCOPE("sim: water");
        // The waves follow the weather over the water near the camera.
        const glm::vec3 focus = m_waterFocusSet ? m_waterFocus : m_player->feet();
        const weather::WeatherHere here = m_weather->at(focus);
        m_water->step(kStep, {here.wind.x, here.wind.z}, here.severity, focus);
        m_waterWind = m_water->wind();
    }
    if (m_bustedTimer > 0.0f || m_wastedTimer > 0.0f) {
        input = SimInput{};
        input.cameraYaw = rawInput.cameraYaw;
        input.combat.cameraPos = rawInput.combat.cameraPos;
        input.combat.cameraDir = rawInput.combat.cameraDir;
    }
    { RL_SIM_SCOPE("sim: dice input"); readDice(input); } // in a dice game the keys are for the game
    for (Moving& m : m_playerBones)
        m.previous = m.current;
    for (Prop& p : m_props)
        p.motion.previous = p.motion.current;
    for (auto& [key, c] : m_crewCones)
        c.motion.previous = c.motion.current;

    // F belongs to stealth (a takedown, a dumpster) when it has something to offer.
    m_stealthAct = false;
    m_fightGrab = false;
    if (stealthEnabled && input.enterExit && !m_playerCar && !inExcavator() && (m_stealth->keysTaken() || m_stealth->hidden()))
        m_stealthAct = true; // handled in stepStealth
    else if (fightEnabled && input.enterExit && !m_playerCar && !inExcavator() && m_fight->takesGrabKey())
        m_fightGrab = true;  // grab, shove, slam (fight/)
    else if (input.enterExit && m_player->state() != Player::State::Hidden)
        getInOrOut();
    { RL_SIM_SCOPE("sim: excavator"); stepExcavatorRide(input); stepExcavatorBodies(); }
    { RL_SIM_SCOPE("sim: look around"); lookAround(input); }
    { RL_SIM_SCOPE("sim: power"); stepPower(input); }
    { RL_SIM_SCOPE("sim: storm damage"); stepStormDamage(); }
    { RL_SIM_SCOPE("sim: boat damage"); stepBoatDamage(); }
    { RL_SIM_SCOPE("sim: wildlife"); stepWildlife(input); }
    { RL_SIM_SCOPE("sim: ice step"); stepIce(input); }
    { RL_SIM_SCOPE("sim: road grip"); stepRoadGrip(); }
    // The driver's switches: what the menu and the keys asked for, then the car left running.
    m_ducking = input.duck && m_playerCar != nullptr;
    if (m_playerCar) {
        vehicles::VehicleControls& vc = m_playerCar->controls;
        for (vehicles::Command c : input.vehicleCommands)
            vc.command(c);
        vc.setHighBeamFlash(input.flashHighBeams);
        if (input.carBoost && m_playerCar->vehicle) {
            // Testing (dev menu "Boost for cars"): a shove along the car's nose, about 1.2 g on top of its own
            // engine, easing off towards 110 m/s (~400 km/h). Pushed at the centre of mass, so it doesn't lift the nose.
            const glm::vec3 nose = m_playerCar->current.rotation * glm::vec3(0.0f, 0.0f, 1.0f);
            const float along = glm::dot(m_playerCar->vehicle->state().velocity, nose);
            const float ease = std::clamp(1.0f - along / 110.0f, 0.0f, 1.0f);
            const float mass = m_playerCar->vehicle->settings().mass;
            m_physics->bodies().AddForce(m_playerCar->vehicle->body(), toJolt(nose * (12.0f * mass * ease)));
            m_physics->bodies().ActivateBody(m_playerCar->vehicle->body());
        }
    }
    if (input.leaveRunning && !m_playerCar && m_cars->lastCarId)
        for (const auto& c : m_cars->cars())
            if (c->id == m_cars->lastCarId)
                c->controls.command(vehicles::Command::LeaveRunning);
    if (m_playerCar)
        m_playerCar->levers = input.levers;
    {
        // A working machine's levers, shown for its first ten seconds at the controls.
        const CarModelData* md = m_playerCar ? &m_carModels[size_t(m_playerCar->model)] : nullptr;
        const uint32_t id = md && md->levers ? m_playerCar->id : 0u;
        if (id != m_machineHintCar) {
            m_machineHintCar = id;
            m_machineHintUntil = m_time + 10.0f;
        }
        m_machinePrompt.clear();
        if (id && m_time < m_machineHintUntil) {
            static const char* keys[6] = {"I/K", "Q/E", "T/G", "Shift+I/K", "Shift+Q/E", "Shift+T/G"};
            for (size_t k = 0; k < 6; ++k)
                if (!md->leverNames[k].empty())
                    m_machinePrompt += (m_machinePrompt.empty() ? "" : "    ") + std::string(keys[k]) + ": " + md->leverNames[k];
        }
    }
    { RL_SIM_SCOPE("sim: cars before"); m_cars->beforePhysics(m_playerCar, boardingInput(input.drive), kStep); }
    { RL_SIM_SCOPE("sim: amphibians"); stepAmphibians(boardingInput(input.drive)); }
    { RL_SIM_SCOPE("sim: bike docks"); stepBikeDocks(m_playerBike ? m_playerBike->current.position : m_playerCar ? m_playerCar->current.position : m_player->feet()); }
    { RL_SIM_SCOPE("sim: bikes before"); stepBikesBefore(input); }
    { RL_SIM_SCOPE("sim: aircraft before"); stepAircraftBefore(input); }
    { RL_SIM_SCOPE("sim: walk-in before"); stepWalkInBefore(input); } // (after the aircraft's: both set his ignore list)
    {
        // Collect what the switches did (sounds, the menu's notes): the player's car and the one they left.
        auto collect = [&](Car& c) {
            for (vehicles::ControlEvent& e : c.controls.takeEvents())
                if (m_vehicleEvents.size() < 256)
                    m_vehicleEvents.push_back(std::move(e));
        };
        for (const auto& c : m_cars->cars()) {
            if (c.get() == m_playerCar || c->id == m_cars->lastCarId)
                collect(*c);
            else if (!c->controls.events().empty())
                c->controls.takeEvents(); // nobody's listening: traffic's own switches
        }
    }
    if (m_playerBoat) {
        // W/S: throttle ahead and astern; A/D: the wheel.
        m_playerBoat->controls.throttle = std::clamp(input.drive.throttle - input.drive.brake, -1.0f, 1.0f);
        m_playerBoat->controls.steer = input.drive.steer;
        m_playerBoat->controls.dive = input.boatDive; // (a submarine's)
    }
    {
        RL_SIM_SCOPE("sim: boats before");
        const glm::vec3 me = m_playerBoat ? m_playerBoat->current.position : m_playerCar ? m_playerCar->current.position : m_player->feet();
        stepBoatTraffic(me);
        stepBoatSeasons(me);
        m_boats->beforePhysics(*m_water, m_waterWind, kStep, me, true);
        // Winter S5: ice in the way. Pancakes drag like porridge; a sheet has to be
        // broken by the bow (thin ice opens up a channel, thick ice stops it dead).
        for (const auto& b : m_boats->boats()) {
            if (b->body.IsInvalid() || b->sunk || b->carrier)
                continue;
            const glm::vec2 v(b->velocity.x, b->velocity.z);
            const float speed = glm::length(v);
            if (speed < 0.05f)
                continue;
            const water::BoatDesign& d = m_boats->design(*b);
            const glm::vec3 bow = b->current.position + b->current.rotation * glm::vec3(0.0f, 0.0f, d.hull.length * 0.5f);
            if (m_ice->coverAt({bow.x, bow.z}) <= 0.0f)
                continue;
            const float force = m_ice->shove({bow.x, bow.z}, v, water::overallBeam(d.hull), kStep);
            // Never more than stops it this step (the ice pushes back, it doesn't throw the boat).
            const float stop = d.mass * speed / kStep;
            const glm::vec2 f = -v / speed * std::min(force, stop * 0.9f);
            m_physics->bodies().AddForce(b->body, JPH::Vec3(f.x, 0.0f, f.y), toJolt(bow));
        }
    }
    {
        // How the body is doing changes how you move and shoot.
        const body::Effects fx = bodyEnabled ? m_body->effects() : body::Effects{};
        Player::BodyMods& mods = m_player->body;
        mods.speed = fx.moveSpeed;
        mods.canSprint = fx.canSprint;
        mods.canJump = fx.canJump;
        mods.limp = fx.limp;
        mods.limpLeft = fx.limpLeft;
        mods.stagger = fx.stagger;
        mods.frozen = fx.frozen;
        m_combat->bodySpread = fx.extraSpread;
    }
    { RL_SIM_SCOPE("sim: body cold"); stepBodyCold(); } // after the body's own mods: the cold slows and shakes him on top
    if (m_sea) {
        m_player->water = m_sea.get();
        const glm::vec3 f = m_player->feet();
        m_player->swimBottom = m_world->groundHeight({f.x, f.z});
    }
    { RL_SIM_SCOPE("sim: floods"); stepFloods(); } // after the body's mods (wading slows on top) and the sea (floods float a swimmer too)
    { RL_SIM_SCOPE("sim: combat"); m_combat->beforePlayer(input.combat, *m_player, m_playerCar, kStep, double(m_time)); }
    { RL_SIM_SCOPE("sim: fight"); stepFight(input, m_fightGrab, false); }
    if (fightEnabled && input.fight.guard && m_combat->current() == combat::WeaponId::Fists)
        input.jump = false; // (jump while guarding slips instead)
    if (water::Boat* c = m_boats->byId(m_climbBoatId); c && m_player->climbing())
    {
        m_player->climbFrame = glm::translate(glm::mat4(1.0f), c->current.position) * glm::mat4_cast(c->current.rotation);
        m_player->climbFrameVelocity = c->velocity;
    }
    { RL_SIM_SCOPE("sim: car fences"); m_carFences->step(m_cars->cars(), m_carModels, m_player->feet(), m_playerCar, kStep); }
    if (walkingToCar())
        stepWalkToCar(input); // (steers his feet to the door)
    { RL_SIM_SCOPE("sim: player"); m_player->step(input, kStep); }
    {
        RL_SIM_SCOPE("sim: combat");
        m_combat->afterPlayer(*m_player, m_playerCar);
        m_combat->dummies().beforePhysics(kStep);
    }
    { RL_SIM_SCOPE("sim: body"); stepBody(input); }

    const glm::vec3 fwd(std::sin(m_player->yaw()), 0.0f, std::cos(m_player->yaw()));
    if (input.dropProp) {
        static uint32_t next = 0;
        const PropKind kind = PropKind(next++ % uint32_t(PropKind::Count));
        spawnProp(kind, m_player->feet() + fwd * 2.0f + glm::vec3(0.0f, 2.2f, 0.0f), m_player->yaw(),
                  glm::vec3(0.0f, -1.0f, 0.0f));
    }
    if (input.blast) {
        glm::vec3 at = m_player->feet() + fwd * blastAhead + glm::vec3(0.0f, 0.3f, 0.0f);
        if (blastSpot)
        {
            const RayHit g = m_physics->castRay({blastSpot->x, 80.0f, blastSpot->y}, {blastSpot->x, -59.0f, blastSpot->y});
            at = {blastSpot->x, (g.hit ? g.point.y : 0.0f) + 0.3f, blastSpot->y};
        }
        if (blastChargeKg > 0.0f)
            blastAt(at, destruction::blastRadius(blastChargeKg), destruction::blastStrength(blastChargeKg), true);
        else
            blastAt(at, 9.0f, 14.0f);
    }
    if ((input.greet || input.antagonize) && !m_playerCar && m_player->state() == Player::State::OnFoot)
        { RL_SIM_SCOPE("sim: speaking"); playerSpeaks(input.antagonize); }
    shutSchoolRemarks();

    // Keep solid ground under the player, and ahead of a fast car.
    RL_SIM_SECTION_BEGIN(collisionSection, "sim: collision");
    if (m_playerCar) {
        const glm::vec3 p = m_playerCar->current.position, v = m_playerCar->vehicle->state().velocity;
        m_collision->update({p, p + v * 1.5f});
    } else if (m_playerBoat) {
        const glm::vec3 p = m_playerBoat->current.position, v = m_playerBoat->velocity;
        m_collision->update({p, p + v * 1.5f});
    } else if (m_playerBike) {
        const glm::vec3 p = m_playerBike->current.position, v = m_playerBike->velocity;
        m_collision->update({p, p + v * 1.5f});
    } else if (const aircraft::Aircraft* a = m_aircraft->find(m_pilotAircraft ? m_pilotAircraft : m_cabinAircraft)) {
        // Its wheels need the ground ahead: a takeoff run covers 70 m a second.
        const glm::vec3 p = a->position, v = a->velocity;
        m_collision->update({p, p + v * 1.5f, p + v * 3.0f});
    } else {
        m_collision->update({m_player->feet()});
    }
    RL_SIM_SECTION_END(collisionSection);

    if (beforePhysicsStep) {
        RL_SIM_SCOPE("sim: lifts"); // (main.cpp's hook: the towers' lifts)
        beforePhysicsStep(kStep);
    }
    { RL_SIM_SCOPE("sim: physics"); m_physics->step(kStep); }
    { RL_SIM_SCOPE("sim: aircraft after"); stepAircraftAfter(); } // (before the player's: it carries him)
    { RL_SIM_SCOPE("sim: walk-in after"); stepWalkInAfter(); }
    { RL_SIM_SCOPE("sim: player after"); m_player->afterPhysics(); }
    // Standing still in a flying aircraft's cabin: the floor banks and pitches with it, and a real one's people
    // feel the pull square to the floor (a turn flown properly), so they don't slide. Ours feels the world's
    // gravity, so he crept down the slope of every turn and out through the wall: held where he stopped.
    if (const aircraft::Aircraft* ca = m_aircraft->find(m_cabinAircraft);
        ca && m_player->state() == Player::State::OnFoot && !ca->state.onGround) {
        const glm::vec3 here = ca->toLocal(m_player->feet());
        const bool still = glm::length(input.move) < 0.05f;
        if (still && m_cabinStandHeld) {
            const glm::vec3 want = ca->toWorld(glm::vec3(m_cabinStand.x, here.y, m_cabinStand.z));
            m_player->carry(glm::translate(glm::mat4(1.0f), want - m_player->feet()), 0.0f);
        } else {
            m_cabinStand = here;
        }
        m_cabinStandHeld = still;
    } else {
        m_cabinStandHeld = false;
    }
    { RL_SIM_SCOPE("sim: people after"); m_peds->afterPhysics(); }
    { RL_SIM_SCOPE("sim: wildlife after"); m_wildlife->afterPhysics(); }
    { RL_SIM_SCOPE("sim: combat"); m_combat->afterPhysics(*m_player); }
    // Grenades, charges and rockets that went off: a blast sized by the charge
    // (destruction/Blast.h), through the one path every explosion takes.
    for (const combat::Detonation& d : m_combat->takeDetonations())
        blastAt(d.position, destruction::blastRadius(d.tntKg), destruction::blastStrength(d.tntKg), true);
    { RL_SIM_SCOPE("sim: building shots"); stepBuildingShots(); }
    { RL_SIM_SCOPE("sim: fight after"); stepFight(input, false, true); }
    { RL_SIM_SCOPE("sim: boats after"); m_boats->afterPhysics(kStep); }
    { RL_SIM_SCOPE("sim: bikes after"); stepBikesAfter(); }
    if (m_playerBoat)
        m_player->sitIn(m_boats->helmPosition(*m_playerBoat), m_playerBoat->current.rotation);
    RL_SIM_SECTION_BEGIN(deckSection, "sim: deck + swim");
    stepDeck();
    m_boatPrompt.clear();
    if (water::Boat* deck = m_boats->byId(m_deckBoatId)) {
        const glm::vec3 helm = m_boats->standPosition(*deck);
        if (glm::length(glm::vec2(helm.x - m_player->feet().x, helm.z - m_player->feet().z)) < 1.6f)
            m_boatPrompt = "F: take the helm";
    } else if (!m_playerCar && !m_playerBoat && m_player->state() == Player::State::OnFoot)
        if (const water::Boat* b = m_boats->nearest(m_player->feet(), 1.8f); b && !m_cars->nearest(m_player->feet(), 2.6f))
            m_boatPrompt = "F: take the " + m_boats->design(*b).name;
    if (m_player->swimming())
        if (const water::Boat* b = m_boats->nearest(m_player->feet() + glm::vec3(0.0f, 1.35f, 0.0f), 1.6f))
            m_boatPrompt = "F: climb aboard the " + m_boats->design(*b).name;
    if (!m_playerCar && !m_playerBoat && !m_playerBike)
        stepSwimming(input);
    if (!m_playerCar && !m_playerBoat && !m_playerBike && !m_player->swimming() && !m_seatAircraft) {
        // Fell through the world before its collision loaded: back to the nearest dry land. (Where
        // the ground is dug out, an expressway trench or a basement, only well below its floor.)
        // (Not seated in an aircraft: where it goes, he goes. Nose first into the lake, the cockpit went under its
        // bed a moment before the wreck stopped, and this had him out of the seat and safe ashore.)
        const glm::vec3 f = m_player->feet();
        const float ground = m_world->groundHeight({f.x, f.z});
        if (f.y < ground - (m_world->dugBelowSea({f.x, f.z}) ? 14.0f : 4.0f)) {
            const glm::vec3 land = m_world->nearestDryLand({f.x, f.z});
            m_collision->preload(land, 60.0f);
            const RayHit hit = m_physics->castRay(land + glm::vec3(0, 40.0f, 0), land - glm::vec3(0, 10.0f, 0));
            spawnPlayer({land.x, (hit.hit ? hit.point.y : land.y) + 0.05f, land.z}, m_player->yaw());
        }
    }
    RL_SIM_SECTION_END(deckSection);
    { RL_SIM_SCOPE("sim: cars after"); m_cars->afterPhysics(kStep); }
    // The people in the traffic: in their seats where the cars went.
    {
        RL_SIM_SCOPE("sim: occupants");
        if (pedestriansEnabled && occupantsEnabled)
            m_occupants.update(*m_cars, *m_peds, m_carModels, m_playerCar ? m_playerCar->current.position : m_player->feet(),
                               m_playerCar ? m_playerCar->id : 0);
        else
            m_occupants.clear(*m_peds);
    }
    { RL_SIM_SCOPE("sim: snow tracks"); stepSnowTracks(); }
    { RL_SIM_SCOPE("sim: car snow"); stepCarSnow(); }
    RL_SIM_SECTION_BEGIN(fireSection, "sim: car fires + player car");
    // Crash damage that turns into fire: a wrecked engine, a spark in leaking fuel.
    for (const softbody::CrashSystem::Ignition& ig : m_cars->crashes().takeIgnitions())
        for (const auto& c : m_cars->cars())
            if (c->id == ig.carId) {
                m_services->igniteCar(*c, ig.smoulder);
                if (ig.hurry)
                    m_services->hurryExplosion(c->id, 25.0f);
            }
    // Burning with fuel pouring out of it: it won't be long.
    for (const auto& c : m_cars->cars())
        if (c->crash && c->crash->leaking() && !c->crash->exploded && m_services->burning(c->id))
            m_services->hurryExplosion(c->id, 20.0f);
    if (m_playerCar && m_services->burning(m_playerCar->id) && !godMode && m_wastedTimer <= 0.0f) {
        // Sitting in a burning car: get out.
        if (m_health > 0.0f && std::fmod(m_time, 4.0f) < kStep)
            m_messages.push_back("The car's on fire: get out!");
        changeHealth(-5.0f * kStep);
    }
    if (boarding() && !walkingToCar() && (!m_playerCar || m_playerCar->id != m_board.carId))
        m_board = {}; // (thrown out, wasted, moved by a mission: whatever he was doing at the door is over)
    if (m_playerCar) {
        Car& car = *m_playerCar;
        const glm::vec3 v = car.vehicle->state().velocity;
        const glm::vec3 lost = m_playerCarVelocity - v;
        const float hit = glm::length(lost);
        if (hit > 9.0f && bodyEnabled && m_wastedTimer <= 0.0f) {
            // A hard knock in the car: bruises, maybe worse, and some health.
            m_body->hurt(body::Body::Cause::Crash, hit);
            changeHealth(-(hit - 9.0f) * 3.0f);
        }
        if (car.crash)
            noteCarDamage(car, bodyEnabled && !godMode && m_wastedTimer <= 0.0f);
        // Ridden astride (a quad, the trike): nothing holds the rider in, so a much smaller knock throws them off.
        const bool astride = m_carModels[size_t(car.model)].astride.on;
        if (hit > (astride ? 7.0f : 17.0f) && glm::length(m_playerCarVelocity) > (astride ? 7.0f : 18.0f)) {
            // A crash that stops the car dead throws the driver out through the windscreen (a rider over the bars).
            const CarDesign& d = carCatalogue()[size_t(car.model)];
            const glm::quat rot = car.current.rotation;
            const glm::vec3 fwd = rot * glm::vec3(0, 0, 1);
            const float cowlZ = d.length * 0.5f - d.windshieldBase;
            const glm::vec3 hips = astride ? seatPosition(car) + rot * glm::vec3(0.0f, 0.3f, 0.25f)
                                           : car.current.position + rot * glm::vec3(0.0f, d.roofHeight + 0.35f, cowlZ + 0.2f);
            m_player->ejectFromCar(hips, rot, m_playerCarVelocity * 0.8f + glm::vec3(0.0f, 2.5f, 0.0f) - fwd * 0.0f);
            m_playerCar = nullptr;
            m_cars->playerCarId = 0;
        } else {
            m_playerCarVelocity = v;
            if (!stepBoarding(car)) // (on his way in or out: placed by that; it may let go of the car)
                seatPlayerIn(car);
        }
    }
    RL_SIM_SECTION_END(fireSection);
    { RL_SIM_SCOPE("sim: parked cars"); m_cars->updateParked(*m_world, m_player->feet()); }
    { RL_SIM_SCOPE("sim: destruction"); stepDestruction(); }
    { RL_SIM_SCOPE("sim: construction"); stepConstruction(); }
    { RL_SIM_SCOPE("sim: reactor"); stepReactor(input); }

    RL_SIM_SECTION_BEGIN(tailSection, "sim: law, calls, props");
    // Traffic law: how the player is driving (TrafficLaw.h). The police only
    // care if one of them sees it (services/TrafficStops.cpp).
    if (m_playerCar) {
        law::DrivingSample ds;
        ds.position = m_playerCar->current.position;
        ds.velocity = m_playerCar->vehicle->state().velocity;
        ds.forward = m_playerCar->current.rotation * glm::vec3(0, 0, 1);
        ds.time = m_time;
        ds.dt = kStep;
        ds.night = m_daylight < 0.25f;
        ds.headlights = m_playerCar->headlights;
        ds.damage = m_playerCar->damage;
        ds.onPhone = playerOnPhone;
        for (const CrashEvent& e : m_cars->stepCrashes()) {
            if (!e.involvesPlayer || e.speed < 3.0f)
                continue;
            const uint32_t other = e.carA == m_playerCar->id ? e.carB : e.carA;
            if (other == 0)
                continue;
            bool police = false;
            for (const auto& car : m_cars->cars())
                if (car->id == other)
                    if (const TrafficAgent* a = m_traffic->agentFor(car.get()))
                        if (const ServiceUnit* u = m_services->unitForAgent(a->id))
                            police = u->kind == UnitKind::Police;
            if (police && m_time - m_lastRam > 2.0f) {
                m_offences.push_back({law::Offence::RamPolice, 0, 0});
                m_lastRam = m_time;
            } else if (!police && m_time - m_lastCarHit > 1.5f) {
                ++ds.carHits;
                m_lastCarHit = m_time;
            }
        }
        for (const law::Happened& h : m_drivingWatch.step(*m_world, ds))
            m_offences.push_back(h);
        if (m_offences.size() > 32)
            m_offences.erase(m_offences.begin(), m_offences.begin() + 16);
    } else {
        m_drivingWatch.reset();
    }

    {
        RL_SIM_SCOPE("sim: calls and crashes");
        // What people will react to next step: crashes, people knocked down.
        for (const CrashEvent& e : m_cars->stepCrashes()) {
            if (e.speed > 19.0f)
                for (const auto& car : m_cars->cars())
                    if (car->damage > 0.6f && glm::length(car->current.position - e.position) < 4.0f && car.get() != m_playerCar)
                        m_services->igniteCar(*car, 10.0f); // a hard smash: smoke, then flames
            if (e.speed > 5.0f) {
                m_peds->shock(Shock::Crash, e.position);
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
                // What the callers could tell: the closer the nearest one stood, the more they saw.
                const SuspectDescription truth = it != m_incidentDescriptions.end() ? it->second : describePlayer();
                m_services->call(*m_world, c, witnessed(truth, c.distance, c.saw, c.callers, c.incident * 31u + uint32_t(c.callers), m_time),
                                 m_time);
            }
        }
    }

    for (int b = 0; b < BoneCount; ++b)
        m_playerBones[size_t(b)].current = m_player->bones()[size_t(b)];

    JPH::BodyInterface& bi = m_physics->bodies();
    const glm::vec3 playerPos = m_player->feet();
    syncCrewCones(playerPos);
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
    RL_SIM_SECTION_END(tailSection);
}

// ---- Hand-to-hand fighting -------------------------------------------------------------

void Simulation::stepFight(const SimInput& input, bool grab, bool afterPhysics)
{
    m_fight->enabled = fightEnabled && pedestriansEnabled;
    fight::FightSystem::Context ctx{*m_peds, *m_player, *m_combat, *m_cars, m_carModels, *m_physics, *m_world};
    ctx.playerOnFoot = !m_playerCar && m_player->state() != Player::State::Hidden && m_wastedTimer <= 0.0f && m_bustedTimer <= 0.0f;
    ctx.time = m_time;
    fight::FightEvents ev;
    if (afterPhysics) {
        m_fight->afterPhysics(ctx, kStep, ev);
    } else {
        // Cuts close, eyes open back up, ribs knit: on the game clock (a skip to morning heals a night's worth).
        if (m_fightHealHour >= 0.0f) {
            float dh = m_hourOfDay - m_fightHealHour;
            if (dh < 0.0f)
                dh += 24.0f;
            if (dh > 0.0f)
                m_fight->heal(dh);
        }
        m_fightHealHour = m_hourOfDay;
        fight::FightInput in = input.fight;
        in.grab = grab;
        in.grabHeld = input.enterHeld;
        in.dodge = input.fight.dodge || (input.jump && input.fight.guard);
        in.move = input.move;
        in.sprint = input.sprint;
        in.cameraYaw = input.cameraYaw;
        m_fight->step(in, ctx, kStep, ev);
    }
    applyFight(ev);
}

void Simulation::applyFight(const fight::FightEvents& ev)
{
    for (const fight::PlayerHit& h : ev.playerHits) {
        if (godMode || m_wastedTimer > 0.0f || m_bustedTimer > 0.0f || m_playerCar)
            continue;
        const auto zone = body::HitZone(std::clamp(h.zone, 0, 3));
        if (bodyEnabled)
            m_body->hurt(h.gun ? body::Body::Cause::Gunshot : body::Body::Cause::Melee, h.damage, zone);
        changeHealth(-m_body->resilience.hitDamage(zone, h.damage));
        noteAttack({h.from, h.gun ? hud::AttackKind::Gun : hud::AttackKind::Melee, h.damage, 0x20000000u | h.source});
        if (m_wastedTimer > 0.0f)
            continue;
        if (h.knockdown) {
            m_player->knockDown(h.impulse / 70.0f + glm::vec3(0.0f, 1.2f, 0.0f));
        } else {
            motion::Hit hit;
            hit.kind = h.gun ? motion::Hit::Kind::Bullet : motion::Hit::Kind::Blow;
            hit.bone = h.zone == 0 ? Head : h.zone == 1 ? Chest : h.zone == 2 ? UpperArmR : ThighR;
            hit.impulse = h.impulse * 0.6f;
            hit.severity = std::min(1.0f, h.damage / 60.0f);
            // Light blows are shrugged off on the feet (Teo is tough); proper ones rock him.
            if (h.gun)
                m_player->shot(hit, h.zone == 0 || h.zone == 3); // same rules as police fire
            else if (!h.held && (h.damage > 6.0f || glm::length(h.impulse) > 70.0f))
                m_player->stagger(hit);
        }
    }
    for (Disturbance d : ev.disturbances) {
        if (d.crime) {
            // One assault (and one description) for a run of blows.
            if (m_time - m_lastAssault > 15.0f) {
                m_assaultIncident = newIncident();
                m_incidentDescriptions[m_assaultIncident] = describePlayer();
            }
            m_lastAssault = m_time;
            d.incident = m_assaultIncident;
        }
        m_disturbances.push_back(d);
    }
    m_officersHit += ev.officersHit;
    for (const std::string& m : ev.messages)
        m_messages.push_back(m);
}

// ---- The emergency services ----------------------------------------------------------

namespace {
// Hair colour as a witness would put it.
std::string hairColour(const glm::vec3& c)
{
    const float lum = 0.3f * c.r + 0.55f * c.g + 0.15f * c.b;
    if (lum > 0.45f && c.r > c.b * 1.3f)
        return "blond";
    if (lum > 0.5f)
        return "grey";
    if (c.r > c.g * 1.6f && c.r > 0.25f)
        return "red";
    if (lum < 0.07f)
        return "black";
    if (lum < 0.16f)
        return "dark brown";
    return "light brown";
}
} // namespace

SuspectDescription Simulation::describePlayer() const
{
    // Everything a witness could see right now (witnessed() picks what one of them actually noticed).
    SuspectDescription d;
    const float t = m_time;
    const CharacterLook& look = m_playerLook;
    d.set(Trait::Sex, look.female ? "female" : "male", 1.0f, t);
    d.set(Trait::Age, "twenties", 1.0f, t);
    d.set(Trait::Build, "medium build", 1.0f, t);
    d.set(Trait::Height, look.female ? "5'6\"" : "5'10\"", 1.0f, t);
    const std::string length = look.hairLength < 0.25f ? "short" : look.hairLength < 0.6f ? "medium-length" : "shoulder-length";
    // A mask hides the hair and the face: all a witness can give is the mask.
    if (!m_gearMask.empty())
        d.set(Trait::Hair, "face hidden by " + m_gearMask, 1.0f, t);
    else
        d.set(Trait::Hair, length + " " + hairColour(look.hair) + " hair", 1.0f, t);
    if (!look.female && look.stubble && m_gearMask.empty())
        d.set(Trait::FacialHair, "stubble", 1.0f, t);
    if (look.wearsJacket) {
        d.set(Trait::Top, std::string(colourName(look.jacket)) + " bomber jacket", 1.0f, t);
        d.set(Trait::Shirt, std::string(colourName(look.shirt)) + " T-shirt", 1.0f, t);
    } else {
        d.set(Trait::Top, std::string(colourName(look.shirt)) + (look.shortSleeves ? " T-shirt" : " long-sleeved shirt"), 1.0f, t);
    }
    d.set(Trait::Bottoms, look.shorts ? std::string(colourName(look.pants)) + " shorts"
                          : look.denim ? (look.denimTint.r < 0.7f ? std::string("dark blue jeans") : std::string("blue jeans"))
                                       : std::string(colourName(look.pants)) + " pants",
          1.0f, t);
    d.set(Trait::Shoes, std::string(colourName(look.shoes)) + " sneakers", 1.0f, t);
    if (!m_carrying.empty())
        d.set(Trait::Carrying, m_carrying, 1.0f, t);
    else if (!m_gearCarrying.empty() || !m_gearTool.empty())
        d.set(Trait::Carrying, !m_gearTool.empty() ? m_gearTool : m_gearCarrying, 1.0f, t);
    using combat::WeaponId;
    const WeaponId w = m_combat->current();
    if (!m_playerCar && w != WeaponId::Fists) {
        const char* what = w == WeaponId::Knife ? "knife" : w == WeaponId::Bat ? "baseball bat" : w == WeaponId::Pistol ? "handgun"
                         : w == WeaponId::Smg ? "submachine gun" : w == WeaponId::Rifle ? "assault rifle" : "shotgun";
        d.set(Trait::Weapon, what, 1.0f, t);
    }
    glm::vec3 v = m_player->velocity();
    glm::vec3 at = m_player->feet();
    if (m_playerCar) {
        const CarDesign& cd = carCatalogue()[size_t(m_playerCar->model)];
        d.inCar = true;
        d.carId = m_playerCar->id;
        d.carModel = m_playerCar->model;
        d.set(Trait::Vehicle, cd.make + " " + cd.model, 1.0f, t);
        d.set(Trait::VehicleColour, colourName(m_playerCar->paint.linear), 1.0f, t);
        d.set(Trait::Plate, plateOf(m_playerCar->id), 1.0f, t);
        std::string state;
        if (m_playerCar->damage > 0.5f)
            state = "badly smashed up";
        else if (m_playerCar->damage > 0.15f)
            state = "dented";
        for (int k = 0; k < 4; ++k)
            if (m_playerCar->vehicle->flat(k)) {
                state += state.empty() ? "a flat tire" : ", with a flat tire";
                break;
            }
        if (!state.empty())
            d.set(Trait::VehicleState, state, 1.0f, t);
        v = m_playerCar->vehicle->state().velocity;
        at = m_playerCar->current.position;
    }
    if (glm::length(glm::vec2(v.x, v.z)) > 1.5f)
        d.set(Trait::Heading, compassName(v.x, v.z), 1.0f, t);
    const services::StreetTravel street = services::streetTravel(*m_world, at, v);
    if (!street.street.empty())
        d.set(Trait::Street, street.street + (street.toward.empty() ? "" : "|" + street.toward), 1.0f, t);
    return d;
}

std::vector<RadioLine> Simulation::takeRadio()
{
    std::vector<RadioLine> out;
    out.swap(m_radio);
    return out;
}

std::vector<std::string> Simulation::takeMessages()
{
    std::vector<std::string> out;
    out.swap(m_messages);
    return out;
}

std::vector<Simulation::Explosion> Simulation::takeExplosions()
{
    std::vector<Explosion> out;
    out.swap(m_explosions);
    return out;
}

std::vector<glm::vec3> Simulation::takeServiceShots()
{
    std::vector<glm::vec3> out;
    out.swap(m_serviceShots);
    return out;
}

bool Simulation::cookOffNearestCar(const glm::vec3& near, float seconds, float reach)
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
    if (const TrafficAgent* a = m_traffic->agentFor(best); a && !a->unit)
        m_traffic->release(best);
    m_services->cookOff(*best, seconds);
    return true;
}

bool Simulation::igniteNearestCar(const glm::vec3& near, float reach)
{
    Car* best = nullptr;
    float bestD = reach;
    for (const auto& c : m_cars->cars()) {
        const float d = glm::length(c->current.position - near);
        if (c.get() != m_playerCar && d < bestD && d > 3.0f && !m_services->hasFire(c->id)) { // (the next one along: Shift+J again lights another)
            bestD = d;
            best = c.get();
        }
    }
    if (!best)
        return false;
    best->damage = std::max(best->damage, 0.7f);
    if (const TrafficAgent* a = m_traffic->agentFor(best); a && !a->unit)
        m_traffic->release(best); // its driver gets out (the car stops being traffic)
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
    m_peds->injure(*best, glm::vec3(std::sin(best->yaw), 0.0f, std::cos(best->yaw)) * -2.0f + glm::vec3(0.0f, 1.0f, 0.0f), 0.9f);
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
    m_combat->select(combat::WeaponId::Fists);
    m_services->standDown();
    m_health = 100.0f;
    m_player->stayDown = false;
    if (kind == StationKind::Hospital && bodyEnabled) {
        m_body->treat(true); // stitched and set while you were out
        m_body->takeHealthChange();
    }
    if (kind == StationKind::Hospital)
        m_fight->bodyFor(0).treatFace(); // the ER iced and stitched the face: both eyes open again

    if (s) {
        dropPlayerAt(s->door.x + std::sin(s->yaw) * 1.5f, s->door.y + std::cos(s->yaw) * 1.5f, s->yaw);
        m_messages.push_back(std::string(what) + " " + s->name);
        redline::log::info(std::string(what) + " " + s->name);
    }
}

void Simulation::serviceStep(const std::vector<Disturbance>& seen)
{
    if (!servicesEnabled || !trafficEnabled || !pedestriansEnabled) {
        if (!m_services->units().empty() || m_services->wanted().active())
            m_services->clear(*m_traffic, *m_peds);
        return;
    }
    const bool inCar = m_playerCar != nullptr;
    const combat::CombatNoise& noise = m_combat->noise();
    PlayerStatus ps;
    ps.feet = inCar ? m_playerCar->current.position : m_player->feet();
    ps.chest = inCar ? ps.feet + glm::vec3(0.0f, 1.1f, 0.0f) : m_player->bones()[Chest].position;
    ps.velocity = inCar ? m_playerCar->vehicle->state().velocity : m_player->velocity();
    ps.car = m_playerCar;
    ps.onFoot = !inCar && m_player->state() == Player::State::OnFoot;
    ps.down = !inCar && (m_player->state() == Player::State::Ragdoll || m_player->state() == Player::State::GettingUp);
    ps.weaponOut = !inCar && noise.drawn != combat::WeaponClass::None && noise.drawn != combat::WeaponClass::Melee;
    ps.aiming = ps.weaponOut && noise.aiming;
    ps.aimDirection = noise.aimDirection;
    ps.fired = !noise.recent.empty() && noise.recent.back().time > noise.now - 0.05;
    ps.description = describePlayer();
    {
        const glm::vec2 at{ps.feet.x, ps.feet.z};
        float level = kWaterLevel;
        const bool inland = m_world->island().inlandWater(at, &level);
        ps.inWater = !inCar && (ps.feet.y < (inland ? level : kWaterLevel) + 0.15f) &&
                     (inland || (m_world->groundHeight(at) < kWaterLevel && !m_world->dugBelowSea(at)));
        ps.wind = m_wildlife->wind();
    }
    ps.visibility = stealthEnabled ? m_stealth->visibility() : 1.0f;
    ps.hidden = m_player->state() == Player::State::Hidden;
    // Traffic law: what the driving broke, and what an officer at the window would find.
    ps.offences = std::move(m_offences);
    m_offences.clear();
    ps.daylight = m_daylight;
    if (inCar) {
        ps.carOwned = m_playerCar->slot == 0 && !m_playerCar->keep && !m_services->record().stolen(m_playerCar->id, 1e30f);
        ps.darkCar = m_daylight < 0.25f && !m_playerCar->headlights;
        ps.gunInCar = noise.drawn != combat::WeaponClass::None && noise.drawn != combat::WeaponClass::Melee;
    }
    if (bodyEnabled) {
        using body::Substance;
        const float drunk = m_body->level(Substance::Alcohol) * (1.0f - 0.5f * m_body->dependence(Substance::Alcohol));
        ps.intoxication = std::clamp(std::max({drunk / 5.0f, m_body->level(Substance::Rush) / 2.0f, m_body->level(Substance::Haze) / 2.0f}), 0.0f, 1.0f);
        ps.drugs = m_body->pocketCount(body::ItemId::Rush) > 0 || m_body->pocketCount(body::ItemId::Haze) > 0 ||
                   m_body->pocketCount(body::ItemId::Vial9) > 0;
    }

    // Attacking officers: the heat goes way up, and they've seen you do it.
    if (m_officersHit > 0) {
        m_services->crime(m_officersHit >= 2 ? 5 : 4, ps.feet, m_time, ps.description, true);
        m_services->officerRadio(m_officersHit >= 2 ? "officer down! Officer down! " + services::radioPlace(*m_world, ps.feet) + ". Shots fired, we need help now!"
                                                    : "shots fired at officers, " + services::radioPlace(*m_world, ps.feet) + "! Requesting immediate backup!",
                                 true);
        m_officersHit = 0;
    }

    shareStructureFires();
    ServiceEvents ev;
    m_services->step(*m_world, *m_traffic, *m_peds, *m_cars, *m_physics, ps, seen, m_time, kStep, ev);
    // Firefighters' water on burning buildings.
    if (m_destruction)
        for (const HoseLine& h : ev.hoses)
            for (const auto& [shortId, lot] : m_structureFireIds)
                if (shortId == h.fire)
                    m_destruction->hose(lot, h.at, h.seconds);
    for (const HoseLine& h : ev.hoses) {
        for (const auto& [shortId, station] : m_fuelFireIds)
            if (shortId == h.fire)
                m_fuel->hose(station, h.at, h.seconds);
    }
    // Crews at Unit 0 rig their pumps to the lake and feed water in, as at
    // Fukushima, where it took far longer: hose from the shore, a way into
    // the fire-protection line, and the reactor vented down to a pressure a
    // fire pump can beat. ~2 h 45 min of the reactor's time on scene, so
    // they win only if they're called early and nothing holds them up.
    if (std::any_of(ev.hoses.begin(), ev.hoses.end(), [&](const HoseLine& h) { return h.fire == m_reactorFireId; }) &&
        !m_reactor->injecting()) {
        if (m_reactorRig <= 0.0f)
            m_messages.push_back("Firefighters at Unit 0 are laying hose from the lake and venting the reactor: hours yet before any water gets in.");
        m_reactorRig += kStep * m_reactor->timeScale;
        if (m_reactorRig >= kReactorRigSeconds)
            m_reactor->inject(2);
    }
    for (const glm::vec3& shot : ev.shots)
        m_serviceShots.push_back(shot);
    // Soldiers' rifles: through combat/ so they sound like rifles and leave tracers and impacts.
    for (const ServiceEvents::RifleShot& r : ev.rifleShots) {
        combat::ShotEvent e;
        e.weapon = combat::WeaponId::Rifle;
        e.muzzle = r.muzzle;
        e.end = r.end;
        e.hit = true;
        m_combat->pushShot(e);
    }
    // A tyre that ran over spikes giving out: the pop and the puff of a tyre shot out.
    for (const ServiceEvents::TyreGone& t : ev.tyresGone) {
        combat::ImpactEvent e;
        e.point = t.position;
        e.normal = {0.0f, 1.0f, 0.0f};
        e.direction = {0.0f, -1.0f, 0.0f};
        e.surface = combat::Surface::Tyre;
        e.carId = t.carId;
        m_combat->pushImpact(e);
    }
    m_serviceDisturbances = std::move(ev.disturbances);
    for (const glm::vec3& at : ev.explosions) {
        m_blastFromCar = true; // (its neighbours' tanks: blastAt)
        blastAt(at, 9.0f, 16.0f);
        m_blastFromCar = false;
        Disturbance d;
        d.kind = Disturbance::Kind::Gunshot;
        d.position = at;
        d.radius = 120.0f;
        m_serviceDisturbances.push_back(d); // (the bang itself: takeExplosions)
    }
    for (RadioLine& m : ev.radio)
        m_radio.push_back(std::move(m));
    if (ev.ticket > 0)
        m_ticketsDue += ev.ticket;
    if (ev.bail > 0)
        m_bailDue += ev.bail;
    for (std::string& m : ev.messages) {
        redline::log::info(m);
        m_messages.push_back(std::move(m));
    }
    // Detectives canvassing: whoever saw something tells them (better than a phone call:
    // they're face to face), and anyone who knows him and sees him nearby points him out.
    for (const ServiceEvents::Interview& iv : ev.interviews) {
        const Pedestrian* q = m_peds->find(iv.person);
        if (!q || !q->resident || !lifeEnabled)
            continue;
        const glm::vec3 qp = q->position;
        const double now = m_body->clock();
        for (const investigation::CrimeScene& sc : *m_scenes) {
            investigation::CaseFile* c = m_cases->byId(sc.caseId);
            if (!c || sc.unit == 0 || glm::length(glm::vec2(sc.centre.x - qp.x, sc.centre.z - qp.z)) > 80.0f)
                continue;
            const memory::PersonMemory* m = m_memory->find(q->resident);
            const memory::Impression* saw = nullptr;
            if (m)
                for (const memory::Impression& d : m->deeds)
                    if ((d.incident && d.incident == c->incident) ||
                        (std::abs(d.when - c->opened) < 0.25 && glm::length(d.where - c->where) < 60.0f && d.deed != memory::Deed::Met &&
                         d.deed != memory::Deed::Greeted && d.deed != memory::Deed::Bought))
                        saw = &d;
            if (!saw)
                break; // (didn't see anything)
            investigation::Evidence e;
            e.kind = investigation::EvidenceKind::Statement;
            e.when = now;
            e.quality = std::clamp(0.4f + 0.08f * float(std::min<int>(m->meetings, 6)), 0.0f, 1.0f);
            e.source = q->resident;
            e.outfit = m->outfit;
            e.named = m->knowsName;
            e.note = std::string("told a detective: ") + memory::deedName(saw->deed);
            m_cases->add(*c, e);
            const glm::vec3 me = m_playerCar ? m_playerCar->current.position : m_player->feet();
            if (glm::length(me - qp) < 30.0f && m_memory->recognition(q->resident, now, memory::outfitHash(describePlayer())) > 0.5f) {
                m_messages.push_back("The witness points you out to the detectives");
                m_services->wanted().crime(2, me, m_time, describePlayer(), true);
            }
            break;
        }
    }

    // Hurt by gunfire: health comes back slowly once out of it.
    if (ev.playerDamage > 0.0f && m_wastedTimer <= 0.0f && m_bustedTimer <= 0.0f && !godMode) {
        // Teo is tougher than anyone else on the street (body::Resilience):
        // a headshot dazes him instead of killing him outright.
        for (const ServiceEvents::PlayerHit& h : ev.playerHits) {
            const auto zone = body::HitZone(h.zone);
            if (bodyEnabled)
                m_body->hurt(body::Body::Cause::Gunshot, h.damage, zone);
            changeHealth(-m_body->resilience.hitDamage(zone, h.damage));
            noteAttack({h.from, hud::AttackKind::Gun, h.damage, h.shooter});
            // The body reels from it (and catches itself, mostly: Teo is tough).
            if (!m_playerCar && m_wastedTimer <= 0.0f) {
                motion::Hit hit;
                hit.kind = motion::Hit::Kind::Bullet;
                hit.bone = h.zone == 0 ? Head : h.zone == 1 ? Chest : h.zone == 2 ? Pelvis
                         : ((uint32_t(m_time * 997.0f) & 1u) ? ThighL : ThighR);
                // Pushed away from the shooter (straight back if we don't know where they were).
                const float yaw = m_player->yaw();
                glm::vec3 back(-std::sin(yaw), 0.0f, -std::cos(yaw));
                const glm::vec3 away = m_player->feet() - h.from;
                if (h.shooter != 0 && glm::length(glm::vec2(away.x, away.z)) > 0.5f)
                    back = glm::normalize(glm::vec3(away.x, 0.0f, away.z));
                hit.impulse = back * (10.0f + h.damage * 0.4f);
                hit.severity = std::min(1.0f, h.damage / 90.0f);
                // A round to the body: he flinches and keeps going. The legs or
                // the head: a stagger (not more often than every couple of seconds).
                m_player->shot(hit, h.zone == 0 || h.zone == 3);
            }
        }
    } else if (m_time - m_lastHurt > 8.0f && m_health < 100.0f && m_wastedTimer <= 0.0f) {
        // Health comes back faster on a full stomach (the health core).
        const float regen = bodyEnabled ? m_body->effects().healthRegen : 1.0f;
        m_health = std::min(100.0f, m_health + kStep * 4.0f * regen);
    }
    if (ev.busted && m_bustedTimer <= 0.0f && m_wastedTimer <= 0.0f) {
        m_bustedTimer = 3.0f;
        m_carrying.clear(); // evidence
        // The car Teo was arrested in or beside (dealt with once he's been taken in).
        m_arrestCarId = 0;
        if (m_playerCar)
            m_arrestCarId = m_playerCar->id;
        else
            for (const auto& c : m_cars->cars())
                if (c->id == m_cars->lastCarId && glm::length(glm::vec2(c->current.position.x - m_player->feet().x,
                                                                         c->current.position.z - m_player->feet().z)) < 40.0f)
                    m_arrestCarId = c->id;
        m_combat->select(combat::WeaponId::Fists);
        m_messages.push_back("BUSTED");
    }
    if (m_wastedTimer > 0.0f) {
        // After the banner, the game can hold here (the aftermath plays on) until you choose to wake up.
        if (holdWhenWasted && m_wastedTimer <= kWakeFade && !m_waking) {
            m_waking = m_wakePressed;
            m_wakePressed = false;
        } else {
            m_wastedTimer -= kStep;
        }
        if (m_wastedTimer <= 0.0f) {
            m_waking = false;
            m_wokeAt = float(m_time);
            respawnAt(StationKind::Hospital, "Wasted: taken to");
        }
    } else {
        m_wakePressed = false;
    }
    if (m_bustedTimer > 0.0f) {
        m_bustedTimer -= kStep;
        if (m_bustedTimer <= 0.0f) {
            respawnAt(StationKind::Police, "Busted: released from");
            impoundAfterArrest();
        }
    }
}

void Simulation::makeDestruction()
{
    m_fuel = std::make_unique<fuel::FuelSystem>(*m_world);
    m_reactor = std::make_unique<nuclear::Reactor>(*m_world);
    m_construction = std::make_unique<construction::ConstructionSystem>(*m_world);
    m_destruction = std::make_unique<destruction::DestructionSystem>(*m_physics, m_world);
    m_heroes = std::make_unique<destruction::HeroSystem>(*m_physics, m_world);
    for (const auto& [id, body] : m_stormBodies)
        m_physics->removeAndDestroy(body);
    m_stormBodies.clear();
    m_stormEvents.clear();
    m_stormRebuilds.clear();
    clearFelled();
    m_storm = std::make_unique<weather::StormDamage>(m_world);
    if (m_floods)
        m_floods->clear();
    m_carFlooded.clear();
    m_hydrolocked.clear();
    m_stormOutages = 0;
    m_spans = std::make_unique<destruction::SpanSystem>(*m_physics, m_world);
    m_spans->collisionPending = [this](redline::ChunkCoord c) { return m_collision->rebuilding(c); };
    m_skyscrapers = std::make_unique<destruction::SkyscraperSystem>(*m_physics, m_world);
    m_destruction->extraContact = [this](const JPH::Body& a, const JPH::Body& b, const glm::vec3& p) {
        // A boat on its trailer lies on the bunks where the game holds it (stepCarriedBoats): the two don't push.
        if (!m_carryPairs.empty()) {
            const uint32_t x = a.GetID().GetIndexAndSequenceNumber(), y = b.GetID().GetIndexAndSequenceNumber();
            for (const auto& q : m_carryPairs)
                if ((q.first == x && q.second == y) || (q.first == y && q.second == x))
                    return false;
        }
        return !m_spans || m_spans->allowContact(a, b, p);
    };
    m_propKnocks = std::make_unique<destruction::PropKnocks>(m_world, *m_physics);
    m_openHydrants = std::make_unique<city::OpenHydrants>(m_world);
    // A woken building's pieces may only move once the baked walls' collision is gone.
    m_destruction->collisionClear = [this](glm::vec2 lo, glm::vec2 hi) {
        for (const glm::vec2 c : {lo, hi, glm::vec2(lo.x, hi.y), glm::vec2(hi.x, lo.y)})
            if (m_collision->rebuilding(m_collision->chunkOf({c.x, 0.0f, c.y})))
                return false;
        return true;
    };
}

// Cars snapping street furniture off its base (destruction/PropKnocks).
void Simulation::stepPropKnocks()
{
    std::vector<destruction::PropKnocker> knockers;
    const glm::vec3 me = m_playerCar ? m_playerCar->current.position : m_player->feet();
    for (const auto& car : m_cars->cars()) {
        if (glm::length(car->current.position - me) > 250.0f)
            continue; // nobody to see it
        destruction::PropKnocker k;
        k.position = car->current.position;
        k.rotation = car->current.rotation;
        k.velocity = car->vehicle->state().velocity;
        if (glm::length(k.velocity) < 1.0f)
            continue;
        const auto& hull = car->vehicle->settings().hullPoints;
        if (!hull.empty()) {
            glm::vec3 lo(1e9f), hi(-1e9f);
            for (const glm::vec3& p : hull) {
                lo = glm::min(lo, p);
                hi = glm::max(hi, p);
            }
            k.halfExtents = {std::max(std::abs(lo.x), std::abs(hi.x)), hi.y * 0.5f, (hi.z - lo.z) * 0.5f};
            k.centreZ = (hi.z + lo.z) * 0.5f;
        }
        k.mass = car->vehicle->settings().mass;
        knockers.push_back(k);
    }
    m_propKnocks->step(kStep, knockers, me);
    // Summer S10: hydrants opened on a hot day (checked once a second).
    m_hydrantTimer += kStep;
    if (m_hydrantTimer >= 1.0f) {
        m_hydrantTimer = 0.0f;
        const weather::WeatherHere here = m_weather->at(me);
        m_openHydrants->step(m_body->clock(), weather::WeatherSystem::heatIndex(here.temperature, here.humidity), me);
    }
    for (const glm::ivec2& c : m_propKnocks->takeCollisionRebuilds())
        m_collision->rebuild({c.x, c.y});
    m_destruction->ghostBoxes.clear();
    for (const destruction::KnockedProp& k : m_propKnocks->knocked()) {
        glm::vec3 lo, hi;
        if (streetPropCollider(k.prop, lo, hi))
            m_destruction->ghostBoxes.push_back({lo - glm::vec3(0.03f, 0.0f, 0.03f), hi + glm::vec3(0.03f)});
    }
    for (const auto& g : m_destruction->facades().ghostBoxes())
        m_destruction->ghostBoxes.push_back(g);
    for (const destruction::PropKnockEvent& e : m_propKnocks->takeEvents())
        m_propKnockEvents.push_back(e);
}

int Simulation::knockPropsNear(float radius)
{
    const glm::vec3 me = m_playerCar ? m_playerCar->current.position : m_player->feet();
    const glm::vec3 fwd = m_playerCar ? m_playerCar->current.rotation * glm::vec3(0, 0, 1) : glm::vec3(std::sin(m_player->yaw()), 0.0f, std::cos(m_player->yaw()));
    const int n = m_propKnocks->knockNear(me, radius, glm::normalize(glm::vec3(fwd.x, 0.0f, fwd.z) + glm::vec3(1e-4f)) * 11.0f);
    for (const glm::ivec2& c : m_propKnocks->takeCollisionRebuilds())
        m_collision->rebuild({c.x, c.y});
    return n;
}

void Simulation::forwardChunkRebuilds()
{
    std::vector<redline::ChunkCoord> chunks = m_destruction->takeChunkRebuilds();
    if (m_heroes)
        for (const redline::ChunkCoord& c : m_heroes->takeChunkRebuilds())
            chunks.push_back(c);
    if (m_spans)
        for (const redline::ChunkCoord& c : m_spans->takeChunkRebuilds())
            chunks.push_back(c);
    if (m_skyscrapers)
        for (const redline::ChunkCoord& c : m_skyscrapers->takeChunkRebuilds())
            chunks.push_back(c);
    for (const redline::ChunkCoord& c : chunks) {
        m_collision->rebuild(c);
        if (std::find(m_chunkRebuilds.begin(), m_chunkRebuilds.end(), c) == m_chunkRebuilds.end())
            m_chunkRebuilds.push_back(c);
    }
}

void Simulation::shareStructureFires()
{
    m_structureFireIds.clear();
    std::vector<StructureFire> fires;
    if (m_destruction)
        for (const destruction::FireSite& f : m_destruction->fireSites()) {
            StructureFire s;
            s.id = uint32_t(f.id ^ (f.id >> 32)) | 1u;
            s.position = f.centre;
            s.hottest = f.hottest;
            s.halfSize = f.halfSize;
            s.alarm = f.alarm;
            s.roomsAlight = f.roomsInvolved;
            s.floors = f.floors;
            s.burning = f.burning;
            s.house = f.house;
            s.smokeAlarm = f.since > 20.0f; // the detectors go off ~20 s in
            fires.push_back(s);
            m_structureFireIds.push_back({s.id, f.id});
        }
    m_fuelFireIds.clear();
    if (m_fuel)
        for (const fuel::FuelFireSite& f : m_fuel->fireSites()) {
            StructureFire s;
            s.id = 0x9E000000u + uint32_t(f.station) * 2u + 1u;
            s.position = f.centre;
            s.hottest = f.hottest;
            s.halfSize = f.halfSize;
            s.alarm = f.alarm;
            s.roomsAlight = f.burning ? 1 : 0;
            s.floors = 1;
            s.burning = f.burning;
            s.house = false;
            s.smokeAlarm = true; // a forecourt on fire is seen (and the clerk calls) at once
            s.place = "the " + f.name + " gas station";
            fires.push_back(s);
            m_fuelFireIds.push_back({s.id, f.station});
        }
    // Unit 0 without cooling: the plant calls the fire department for its pumps (Site Area Emergency on).
    if (m_reactor && int(m_reactor->ecl()) >= int(nuclear::Ecl::SiteAreaEmergency) && !m_reactor->injecting() &&
        m_reactor->phase() != nuclear::Phase::Stabilised) {
        const nuclear::PlantLayout& pl = m_reactor->plant();
        StructureFire s;
        s.id = m_reactorFireId;
        // The engines draw up in the nearest street to Unit 0 (lake water by hose from there).
        if (!m_reactorScene) {
            const World& w = *m_world;
            const float rw = w.roadWidth(), pitch = w.pitch();
            const glm::vec2 u = pl.unit0, rel = u - w.origin() - glm::vec2(rw * 0.5f);
            const int gx = int(std::round(rel.x / pitch)), gz = int(std::round(rel.y / pitch));
            float best = 1e30f;
            glm::vec2 at = u + glm::vec2(0.0f, pl.unit0FenceHalf.y + 6.0f);
            for (int k = -1; k <= 1; ++k) {
                const float zLine = w.origin().y + rw * 0.5f + float(gz + k) * pitch; // a road along X
                if (w.roadAlongX(w.blockX(u.x), gz + k) && std::abs(zLine - u.y) < best) {
                    best = std::abs(zLine - u.y);
                    at = {u.x, zLine};
                }
                const float xLine = w.origin().x + rw * 0.5f + float(gx + k) * pitch; // a road along Z
                if (w.roadAlongZ(gx + k, w.blockZ(u.y)) && std::abs(xLine - u.x) < best) {
                    best = std::abs(xLine - u.x);
                    at = {xLine, u.y};
                }
            }
            m_reactorScene = at;
        }
        s.position = {m_reactorScene->x, pl.ground, m_reactorScene->y};
        s.hottest = {pl.unit0Annex.x, pl.ground + 1.0f, pl.unit0Annex.y + pl.unit0AnnexHalf.y};
        s.halfSize = pl.unit0FenceHalf;
        s.alarm = 3; // a 2-11: the plant phones it in itself, no witness needed, and wants every pump it can get
        s.roomsAlight = 1;
        s.burning = true;
        s.house = false;
        s.smokeAlarm = true;
        s.place = "Kaskaw Point Unit 0";
        fires.push_back(s);
    }
    m_services->setStructureFires(std::move(fires));
}

bool Simulation::setNearestBuildingOnFire(float reach, bool accelerant)
{
    if (!m_destruction)
        return false;
    const glm::vec3 at = m_playerCar ? m_playerCar->current.position : m_player->feet();
    return m_destruction->igniteNear(at, reach, accelerant) >= 0;
}

bool Simulation::setNearestTowerOnFire(float reach, int floor)
{
    if (!m_destruction)
        return false;
    const glm::vec3 at = m_playerCar ? m_playerCar->current.position : m_player->feet();
    return m_destruction->igniteTower(at, reach, floor, true) >= 0;
}

void Simulation::stepDestruction()
{
    // A car burning against a house sets it alight (petrol and tyres: fast).
    for (const CarFire& f : m_services->fires()) {
        if (f.out || f.intensity < 0.6f ||
            std::find(m_carFiresSpread.begin(), m_carFiresSpread.end(), f.carId) != m_carFiresSpread.end())
            continue;
        if (m_destruction->igniteNear(f.position, 1.5f, true) >= 0) {
            m_carFiresSpread.push_back(f.carId);
            redline::log::info("Destruction: a burning car set a building alight");
        }
    }
    // Cars driven into breakable buildings (and gas pumps).
    const std::vector<CrashEvent> crashes = m_cars->stepCrashes();
    stepFuel(crashes);
    stepFireHeat();
    for (const CrashEvent& e : crashes) {
        // Plate glass gives at a walking-pace knock from a car: shop fronts, bus shelters, house windows down low.
        if (e.speed >= 3.0f)
            m_destruction->glass().strike(e.position + glm::vec3(0.0f, 0.4f, 0.0f), std::clamp(0.5f + e.speed * 0.08f, 0.6f, 2.2f),
                                          e.position);
        if (e.speed < 8.0f)
            continue;
        glm::vec3 dir(0.0f, 0.0f, 1.0f);
        float mass = 1500.0f;
        float best = 6.0f;
        for (const auto& car : m_cars->cars()) {
            const float d = glm::length(car->current.position - e.position);
            if (d < best) {
                best = d;
                mass = car->vehicle->settings().mass;
                const glm::vec3 v = car->vehicle->state().velocity;
                dir = glm::length(v) > 0.5f ? glm::normalize(v) : car->current.rotation * glm::vec3(0, 0, 1);
            }
        }
        m_destruction->carImpact(e.position, e.speed, mass, dir);
        m_destruction->facades().impact(e.position, dir, 0.5f * mass * e.speed * e.speed); // through a shop front
        m_spans->carImpact(e.position, e.speed, mass, dir); // El columns
        m_skyscrapers->hit(e.position, 0.5f * mass * e.speed * e.speed); // a truck into a tower's columns
    }
    stepPropKnocks();
    forwardChunkRebuilds();
    float damage = 0.0f;
    glm::vec3 push(0.0f);
    m_destruction->step(kStep, m_peds.get(), m_playerCar ? m_playerCar->current.position : m_player->feet(), damage, push);
    m_heroes->step(kStep, m_peds.get(), m_playerCar ? m_playerCar->current.position : m_player->feet(), damage, push);
    std::vector<destruction::DestructionEvent> heroEvents = m_heroes->takeEvents();
    {
        // Within sight of a tower coming down: say so (once per collapse).
        const glm::vec3 me = m_playerCar ? m_playerCar->current.position : m_player->feet();
        for (const destruction::DestructionEvent& e : heroEvents)
            if (e.kind == destruction::DestructionEvent::Kind::Wake && glm::distance(glm::vec2(me.x, me.z), glm::vec2(e.position.x, e.position.z)) < 900.0f)
                if (const destruction::HeroSite* h = m_heroes->nearestSite(e.position))
                    m_messages.push_back(std::string("The ") + destruction::heroName(h->kind) + " is coming down. Get clear!");
    }
    m_destruction->addEvents(heroEvents);
    // Bridges and the El.
    m_spans->step(kStep, m_peds.get(), m_playerCar ? m_playerCar->current.position : m_player->feet(), damage, push);
    m_destruction->addEvents(m_spans->takeEvents());
    {
        const glm::vec3 me = m_playerCar ? m_playerCar->current.position : m_player->feet();
        for (auto& msg : m_spans->takeMessages())
            if (glm::distance(glm::vec2(me.x, me.z), glm::vec2(msg.first.x, msg.first.z)) < 700.0f)
                m_messages.push_back(std::move(msg.second));
    }
    // Whole towers. Fires weaken their frames: once a second, every zone's
    // exposure against what its frame is rated for.
    m_towerFireFeed -= kStep;
    if (m_towerFireFeed <= 0.0f) {
        m_towerFireFeed = 1.0f;
        for (const destruction::TowerFire& f : m_destruction->towerFires())
            for (const destruction::TowerZone& z : f.zones())
                if (z.room.exposure > 0.0f)
                    m_skyscrapers->fireExposure(f.lot(), f.bx(), f.bz(), 0.5f * (z.room.lo + z.room.hi), z.room.floor,
                                                z.room.exposure / f.rating(z));
    }
    m_skyscrapers->step(kStep, m_peds.get(), m_playerCar ? m_playerCar->current.position : m_player->feet(), damage, push);
    m_destruction->addEvents(m_skyscrapers->takeEvents());
    {
        const glm::vec3 me = m_playerCar ? m_playerCar->current.position : m_player->feet();
        for (auto& msg : m_skyscrapers->takeMessages())
            if (glm::distance(glm::vec2(me.x, me.z), glm::vec2(msg.first.x, msg.first.z)) < 900.0f)
                m_messages.push_back(std::move(msg.second));
    }
    forwardChunkRebuilds();
    if (damage > 0.0f && !godMode && m_wastedTimer <= 0.0f) {
        // Hit by falling masonry.
        if (bodyEnabled)
            m_body->hurt(body::Body::Cause::Crash, damage * 0.5f);
        changeHealth(-damage);
        if (!m_playerCar && damage > 12.0f)
            m_player->knockDown(push);
    }
}

std::string Simulation::bringDownNearestHero(float reach)
{
    const glm::vec3 at = m_playerCar ? m_playerCar->current.position : m_player->feet();
    const uint64_t id = m_heroes->nearest(at, reach);
    const destruction::HeroSite* site = id ? m_heroes->site(id) : nullptr;
    const glm::vec3 away = site ? site->base * 2.0f - at : at; // it falls away from whoever set it off
    if (!id || !m_heroes->bringDown(id, &away))
        return {};
    forwardChunkRebuilds();
    return m_heroes->site(id)->name;
}

std::string Simulation::blowCraterAt(glm::vec2 p, float kg, int stage)
{
    if (!m_destruction)
        return "no destruction";
    m_collision->preload({p.x, 0.0f, p.y}, 40.0f);
    const auto hit = m_physics->castRay({p.x, 400.0f, p.y}, {p.x, -40.0f, p.y}, true);
    const float ground = hit.hit ? hit.point.y : 0.0f;
    blastAt({p.x, ground + 0.1f, p.y}, 6.58f * std::cbrt(std::max(kg, 0.01f)), 14.0f, true);
    const auto& all = m_destruction->craters().craters();
    if (all.empty())
        return "no crater";
    if (stage > 0)
        m_destruction->craters().forceStage(GroundCrater::Stage(std::clamp(stage, 0, 3)));
    forwardChunkRebuilds();
    const GroundCrater& c = all.back();
    char line[160];
    std::snprintf(line, sizeof line, "%.1f m across, %.2f m deep at %.1f %.1f (%s)", c.radius * 2.0f, c.depth, c.centre.x, c.centre.y,
                  c.soil ? "soil" : "pavement");
    return line;
}

std::string Simulation::blowFacadeNear(float kg, float reach, glm::vec3* charge, glm::vec3* facing)
{
    if (!m_destruction)
        return "no destruction";
    const World& w = *m_world;
    const glm::vec3 me = m_playerCar ? m_playerCar->current.position : m_player->feet();
    const float kerb = w.settings().kerbHeight;
    float best = reach;
    FacadeBay pick{};
    bool found = false;
    std::vector<FacadeBay> bays;
    for (int bz = w.blockZ(me.z - reach); bz <= w.blockZ(me.z + reach); ++bz)
        for (int bx = w.blockX(me.x - reach); bx <= w.blockX(me.x + reach); ++bx) {
            if (bx < 0 || bz < 0 || bx >= w.blocksPerSide() || bz >= w.blocksPerSide() || w.blockKind(bx, bz) != BlockKind::Urban)
                continue;
            const BlockPlan plan = w.planBlock(bx, bz);
            glm::vec2 lo{1e9f}, hi{-1e9f};
            for (const Lot& q : plan.lots)
                lo = glm::min(lo, glm::vec2(q.x0, q.z0)), hi = glm::max(hi, glm::vec2(q.x1, q.z1));
            for (const Lot& lot : plan.lots) {
                if (lot.house || lot.place != PlaceId::None || lot.utility || lotRemoved(lot.seed) || breakableBuilding(plan, lot, 0.0f, nullptr))
                    continue;
                bays.clear();
                facadeBays(plan, lot, kerb, bays);
                if (bays.size() < 40)
                    continue; // something tall
                for (const FacadeBay& b : bays) {
                    if (b.floor != 1)
                        continue;
                    const glm::vec3 out = b.centre + b.normal * 6.0f;
                    if (!(out.x < lo.x - 1.0f || out.x > hi.x + 1.0f || out.z < lo.y - 1.0f || out.z > hi.y + 1.0f))
                        continue; // faces a neighbour or a yard
                    const float d = glm::length(glm::vec2(out.x - me.x, out.z - me.z));
                    if (d < best)
                        best = d, pick = b, found = true;
                }
            }
        }
    if (!found)
        return "";
    const glm::vec3 at = glm::vec3(pick.centre.x, kerb + 0.6f, pick.centre.z) + pick.normal * 5.0f;
    m_collision->preload(at, 60.0f);
    blastAt(at, 6.58f * std::cbrt(std::max(kg, 0.01f)), 14.0f, true);
    forwardChunkRebuilds();
    if (charge)
        *charge = at;
    if (facing)
        *facing = pick.normal;
    char line[200];
    std::snprintf(line, sizeof line, "%.0f kg at %.1f %.1f %.1f in front of a %s face (out %.2f %.2f): %zu bays out", kg, at.x, at.y, at.z,
                  pick.glass ? "curtain-wall" : "masonry", pick.normal.x, pick.normal.z, m_destruction->facades().wounds().size());
    return line;
}

std::string Simulation::bringDownNearestSkyscraper(float reach, const std::string& how, int storey)
{
    const glm::vec3 at = m_playerCar ? m_playerCar->current.position : m_player->feet();
    std::string what = m_skyscrapers->bringDownNearest(at, reach, how, storey);
    forwardChunkRebuilds();
    return what;
}

std::string Simulation::bringDownNearestSpan(float reach, bool bridge)
{
    const glm::vec3 at = m_playerCar ? m_playerCar->current.position : m_player->feet();
    std::string what = m_spans->bringDownNearest(at, reach, bridge);
    forwardChunkRebuilds();
    return what;
}

int Simulation::setNearestPumpOnFire(float reach)
{
    const glm::vec3 at = m_playerCar ? m_playerCar->current.position : m_player->feet();
    return m_fuel->pumpFireNear(at, reach);
}

std::vector<fuel::FuelEvent> Simulation::takeFuelEvents()
{
    std::vector<fuel::FuelEvent> out;
    out.swap(m_fuelEvents);
    return out;
}

void Simulation::stepFuel(const std::vector<CrashEvent>& crashes)
{
    // Cars into pumps.
    for (const CrashEvent& e : crashes)
        if (e.speed > 3.0f)
            m_fuel->carImpact(e.position, e.speed);
    // Burning cars light any spill they're in or next to (once a second is plenty).
    m_fuelFlameTimer -= kStep;
    const bool flameCheck = m_fuelFlameTimer <= 0.0f;
    if (flameCheck) {
        m_fuelFlameTimer = 1.0f;
        for (const CarFire& f : m_services->fires())
            if (!f.out && f.intensity > 0.2f)
                m_fuel->flameAt(f.position, 2.0f);
    }
    m_fuel->step(kStep);
    for (const fuel::FuelBlast& b : m_fuel->takeBlasts()) {
        blastAt(b.centre, b.radius, b.strength);
        Disturbance d;
        d.kind = Disturbance::Kind::Panic;
        d.position = b.centre;
        d.radius = std::min(400.0f, b.radius * 6.0f + 60.0f);
        d.what = "an explosion";
        m_disturbances.push_back(d);
        // A big blast sets the houses around it alight.
        if (b.radius > 20.0f && m_destruction)
            for (int k = 0; k < 6; ++k) {
                const float a = float(k) * 1.047f;
                m_destruction->igniteNear(b.centre + glm::vec3(std::cos(a), 0.0f, std::sin(a)) * b.radius * 0.6f, b.radius * 0.35f, false);
            }
    }
    for (fuel::FuelEvent& e : m_fuel->takeEvents()) {
        if (e.kind == fuel::FuelEvent::Kind::Ignite || e.kind == fuel::FuelEvent::Kind::Venting) {
            Disturbance d;
            d.kind = Disturbance::Kind::Panic;
            d.position = e.position;
            d.radius = e.kind == fuel::FuelEvent::Kind::Ignite ? 70.0f : 40.0f;
            d.what = "a fire";
            m_disturbances.push_back(d);
        }
        if (m_fuelEvents.size() < 256)
            m_fuelEvents.push_back(e);
    }
    if (m_fuel->stations().empty() && m_fuel->fireballs().empty() && m_fuel->flyers().empty())
        return;
    // Cars sitting in a burning spill catch.
    if (flameCheck)
        for (const auto& car : m_cars->cars()) {
            if (std::find(m_fuelCarsLit.begin(), m_fuelCarsLit.end(), car->id) != m_fuelCarsLit.end())
                continue;
            if (m_fuel->burningSpillAt(car->current.position, 1.0f) && m_fuel->heatAt(car->current.position + glm::vec3(0.0f, 0.5f, 0.0f)) > 60.0f) {
                m_services->igniteCar(*car, 4.0f);
                m_fuelCarsLit.push_back(car->id);
            }
        }
    // (Their heat on Teo and the people round them: stepFireHeat, with every other fire's.)
}

float Simulation::fireHeatAt(const glm::vec3& p, uint32_t skipCar) const
{
    return m_fuel->heatAt(p) + m_fireHeat.at(p, skipCar);
}

void Simulation::stepFireHeat()
{
    // The fires as heat sources, each step (cheap: a few dozen points at most).
    m_fireHeat.clear();
    for (const CarFire& f : m_services->fires()) {
        if (f.out || f.smoulder > 0.0f || f.intensity <= 0.0f)
            continue;
        // Where the car is now (CarFire's own copy of it is only kept up for the cars the fire view draws).
        const Car* car = nullptr;
        for (const auto& c : m_cars->cars())
            if (c && c->id == f.carId) {
                car = c.get();
                break;
            }
        if (!car)
            continue;
        const glm::vec3 half = m_carModels[size_t(car->model)].halfExtents;
        // A fully caught car fire radiates ~2 MW (of 4-8 MW released), shared by its spots as they catch.
        for (const CarFireSpot& sp : carFireSpots()) {
            const float k = carFireSpotStrength(sp, f.burning) * sp.flames * f.intensity;
            if (k <= 0.01f)
                continue;
            fire::HeatSource h;
            h.at = car->current.position + car->current.rotation * (sp.at * half + sp.out * 0.35f);
            h.kw = 280.0f * k;
            h.flameRadius = 0.35f + 0.5f * k;
            h.carId = f.carId;
            m_fireHeat.add(h);
        }
    }
    for (const StructureFire& b : m_services->structureFires()) {
        if (!b.burning || b.roomsAlight <= 0)
            continue;
        // Rooms alight: ~1.5 MW each out of its windows (a flashed-over room), radiated from the worst of them.
        fire::HeatSource h;
        h.at = b.hottest;
        h.kw = 450.0f * float(std::min(b.roomsAlight, 8));
        h.flameRadius = 2.0f;
        m_fireHeat.add(h);
    }
    const bool fuelFire = !m_fuel->stations().empty() || !m_fuel->fireballs().empty();
    if (!m_fireHeat.any() && !fuelFire) {
        m_heatSoak.prune(m_time);
        return;
    }

    // Teo: about 5 kW/m² hurts within seconds, 35 kills in a minute, in the flames far less.
    const glm::vec3 me = m_playerCar ? m_playerCar->current.position + glm::vec3(0.0f, 0.8f, 0.0f) : m_player->feet() + glm::vec3(0.0f, 1.0f, 0.0f);
    const float q = fireHeatAt(me, m_playerCar ? m_playerCar->id : 0);
    if (q > 4.0f && !godMode && m_wastedTimer <= 0.0f) {
        const float shield = m_playerCar ? 0.4f : 1.0f; // the car's body takes some of it
        const float dps = shield * std::min(60.0f, (q - 4.0f) * 0.25f + (q > 100.0f ? 15.0f : 0.0f));
        if (bodyEnabled)
            m_body->hurt(body::Body::Cause::Crash, dps * kStep * 0.3f);
        changeHealth(-dps * kStep);
        if (m_health <= 0.0f)
            redline::log::info("Fire: Teo burned (" + std::to_string(int(q)) + " kW/m2)");
    }

    // Twice a second: the people round the fires, and the cars soaking up its heat.
    m_heatSoakTimer -= kStep;
    if (m_heatSoakTimer > 0.0f)
        return;
    const float dt = 0.5f;
    m_heatSoakTimer = dt;
    if (pedestriansEnabled)
        for (const auto& p : m_peds->people()) {
            if (p->hidden || p->state == Pedestrian::State::Ragdoll || p->state == Pedestrian::State::Down || p->state == Pedestrian::State::Carried)
                continue;
            const glm::vec3 at = p->position + glm::vec3(0.0f, 1.0f, 0.0f);
            const float h = fireHeatAt(at);
            if (h > 45.0f) {
                // Thrown down by it (how people burn and react is the pedestrian side's).
                glm::vec3 away = -m_fireHeat.from(at) * 6.0f + glm::vec3(0.0f, 1.5f, 0.0f);
                for (const fuel::Fireball& f : m_fuel->fireballs())
                    if (glm::length(p->position - f.centre) < f.radius * 2.0f)
                        away += glm::normalize(p->position - f.centre + glm::vec3(0.0f, 0.1f, 0.0f)) * 6.0f;
                m_peds->injure(*p, away, std::min(1.0f, h / 120.0f));
            }
        }
    for (const auto& car : m_cars->cars()) {
        if (!car || m_services->hasFire(car->id))
            continue; // (a burning or smouldering car's own fire chars it: EmergencyServices::updateFires)
        const CarModelData& md = m_carModels[size_t(car->model)];
        // Near any fire at all? (Cheap test first: most cars are nowhere near one.)
        bool near = fuelFire;
        for (const fire::HeatSource& h : m_fireHeat.sources())
            near = near || glm::length(h.at - car->current.position) < 14.0f + md.halfExtents.z;
        if (!near)
            continue;
        float qf[fire::HeatExposure::kFaces];
        for (int f = 0; f < fire::HeatExposure::kFaces; ++f) {
            const glm::vec3 out = car->current.rotation * fire::HeatExposure::kFaceOut[f];
            const glm::vec3 at = car->current.position + car->current.rotation * (fire::HeatExposure::kFaceAt[f] * md.halfExtents) + out * 0.05f;
            // What reaches that face: the heat there, as much of it as comes from outside (a side faces its fire).
            const float heat = fireHeatAt(at, car->id);
            const glm::vec3 from = m_fireHeat.from(at, car->id);
            const float facing = glm::length(from) > 0.5f ? std::max(0.0f, glm::dot(from, out)) : 0.6f; // (fuel heat: no direction, most)
            qf[f] = heat * (0.25f + 0.75f * facing);
        }
        bool changed = false;
        int popped = 0;
        const bool catches = m_heatSoak.soak(car->id, qf, dt, m_time, changed, popped);
        if (changed) {
            Car& c = *car;
            const fire::HeatExposure::CarSoak* soak = m_heatSoak.find(car->id);
            for (int f = 0; f < fire::HeatExposure::kFaces && soak; ++f) {
                if (soak->scorch[f] <= 0.0f)
                    continue;
                const glm::vec3 point = fire::HeatExposure::kFaceAt[f] * md.halfExtents;
                auto it = std::find_if(c.dents.begin(), c.dents.end(), [&](const Dent& d) {
                    return d.scorch > 0.0f && d.depth <= 0.0f && d.shatter <= 0.0f && glm::length(d.point - point) < 1e-3f;
                });
                if (it != c.dents.end()) {
                    it->scorch = soak->scorch[f];
                } else if (c.dents.size() < 60) {
                    Dent d;
                    d.point = point;
                    d.direction = -fire::HeatExposure::kFaceOut[f];
                    d.scorch = soak->scorch[f];
                    c.dents.push_back(d);
                }
            }
            for (int k = 0; k < fire::HeatExposure::kCorners && soak; ++k) {
                if (!(popped & (1 << k)))
                    continue;
                // The lamps at that corner burst: a dent that shatters the lenses there (no depth).
                Dent d;
                d.point = fire::HeatExposure::kCornerAt[k] * md.halfExtents;
                d.direction = -glm::normalize(fire::HeatExposure::kCornerAt[k] * glm::vec3(1.0f, 0.0f, 1.0f));
                d.shatter = 0.45f;
                c.dents.push_back(d);
                if (m_lampPops.size() < 64)
                    m_lampPops.push_back({car->id, k});
            }
            ++c.damageVersion;
        }
        if (catches) {
            m_services->igniteCar(*car, 3.0f);
            m_heatSoak.forget(car->id);
            redline::log::info("Fire: car " + std::to_string(car->id) + " caught from the heat of a fire beside it");
        }
    }
    m_heatSoak.prune(m_time);
}

std::vector<nuclear::ReactorEvent> Simulation::takeReactorEvents()
{
    std::vector<nuclear::ReactorEvent> out;
    out.swap(m_reactorEvents);
    return out;
}

std::string Simulation::reactorPrompt() const
{
    using P = nuclear::Phase;
    const P ph = m_reactor->phase();
    if (m_playerCar || m_reactor->injecting() || (ph != P::StationBlackout && ph != P::CoreUncovering && ph != P::CoreDamage))
        return {};
    const nuclear::PlantLayout& pl = m_reactor->plant();
    const glm::vec2 door{pl.unit0Annex.x, pl.unit0Annex.y + pl.unit0AnnexHalf.y + 0.8f};
    const glm::vec3 f = m_player->feet();
    if (glm::length(glm::vec2(f.x, f.z) - door) > 2.5f)
        return {};
    return "E: open Unit 0's emergency cooling valve";
}

void Simulation::stepReactor(const SimInput& input)
{
    const glm::vec3 u0 = m_reactor->unit0Position();
    m_reactor->step(kStep, windAt(u0 + glm::vec3(0.0f, 30.0f, 0.0f), m_time));
    if (input.reactorValve && !reactorPrompt().empty())
        m_reactor->inject(1);
    for (nuclear::ReactorEvent& e : m_reactor->takeEvents()) {
        using K = nuclear::ReactorEvent::Kind;
        if (!e.text.empty() && e.kind != K::PhoneAlert) {
            redline::log::info("Kaskaw Point: " + e.text);
            m_messages.push_back(e.text);
        }
        if (e.kind == K::Classification && servicesEnabled) {
            RadioLine line;
            line.who = "Dispatch";
            line.text = std::string("All units, Kaskaw Point has declared a ") + nuclear::eclName(nuclear::Ecl(e.value)) + " at Unit 0." +
                        (e.value >= int(nuclear::Ecl::GeneralEmergency) ? " Evacuation ordered two miles out and five miles downwind. Set up traffic control on the outbound routes."
                         : e.value >= int(nuclear::Ecl::SiteAreaEmergency) ? " Fire units respond to the plant to assist with cooling."
                                                                            : " Stand by.");
            m_services->radioLine(line, 3.0f);
        }
        if (e.kind == K::HydrogenExplosion) {
            blastAt(e.position, 45.0f, 16.0f);
            Disturbance d;
            d.kind = Disturbance::Kind::Panic;
            d.position = e.position;
            d.radius = 1500.0f;
            d.what = "an explosion at the nuclear plant";
            m_disturbances.push_back(d);
        }
        if (m_reactorEvents.size() < 128)
            m_reactorEvents.push_back(std::move(e));
    }
    // Evacuation: people in the zone (and plenty outside it: the "shadow
    // evacuation" every real one sees) head away from the plant.
    m_evacuateTimer -= kStep;
    if (m_evacuateTimer <= 0.0f && m_reactor->ecl() == nuclear::Ecl::GeneralEmergency && pedestriansEnabled) {
        m_evacuateTimer = 8.0f;
        Disturbance d;
        d.kind = Disturbance::Kind::Panic;
        d.position = u0;
        d.radius = m_reactor->evacuationDownwind() * 1.1f;
        d.what = "the nuclear evacuation";
        m_disturbances.push_back(d);
    }
    // The player's dose: a car's body stops a little of it, not much.
    const glm::vec3 me = m_playerCar ? m_playerCar->current.position + glm::vec3(0.0f, 1.0f, 0.0f) : m_player->feet() + glm::vec3(0.0f, 1.0f, 0.0f);
    m_doseRate = m_reactor->doseRate(me) * (m_playerCar ? 0.7f : 1.0f);
    if (m_wastedTimer > 0.0f || godMode)
        return;
    m_dose += m_doseRate * kStep / 3600.0f;
    // Acute radiation syndrome by dose (ICRP / IAEA): 1 Sv nausea within hours, 2-6 Sv
    // severe (sped up here: it shows within minutes), past ~6 Sv lethal without care.
    static const struct {
        float sv;
        const char* text;
    } stages[] = {
        {0.02f, "Your dosimeter has passed 20 mSv: a nuclear worker's yearly limit."},
        {0.1f, "100 mSv: the dose where the cancer risk starts to show. Get out of the plume."},
        {1.0f, "1 Sv: radiation sickness. Nausea is coming."},
        {3.0f, "3 Sv: severe radiation sickness. Without a hospital, this can kill."},
        {6.0f, "6 Sv: a lethal dose."},
    };
    while (m_doseStage < int(std::size(stages)) && m_dose >= stages[m_doseStage].sv) {
        m_messages.push_back(stages[m_doseStage].text);
        ++m_doseStage;
    }
    if (m_dose > 1.0f) {
        const float drain = m_dose > 6.0f ? 2.0f : m_dose > 3.0f ? 0.25f : 0.03f; // health per second
        changeHealth(-drain * kStep);
    }
}

void Simulation::changeHealth(float amount)
{
    if (amount == 0.0f || m_wastedTimer > 0.0f || m_bustedTimer > 0.0f || (godMode && amount < 0.0f))
        return;
    m_health = std::min(100.0f, m_health + amount);
    if (amount < 0.0f)
        m_lastHurt = m_time;
    if (m_health <= 0.0f)
        goDown("Wasted");
}

void Simulation::goDown(const std::string& why)
{
    m_health = 0.0f;
    m_wastedTimer = 6.0f;
    m_waking = m_wakePressed = false;
    m_player->stayDown = true;
    m_carrying.clear(); // the bag stays where you fell
    if (m_playerCar)
        getInOrOut(true);
    m_player->knockDown(glm::vec3(0.0f, 0.5f, 0.0f) - m_player->velocity() * 0.2f);
    m_combat->select(combat::WeaponId::Fists);
    if (why != "Wasted")
        m_messages.push_back(why);
    m_messages.push_back("WASTED");
    redline::log::info("Wasted: " + why);
}

void Simulation::stepBody(const SimInput& input)
{
    if (!bodyEnabled)
        return;
    body::Activity a;
    a.inCar = m_playerCar != nullptr;
    const glm::vec3 v = m_player->velocity();
    a.speed = a.inCar ? 0.0f : glm::length(glm::vec2(v.x, v.z));
    a.sprinting = input.sprint && !a.inCar && m_player->state() == Player::State::OnFoot;
    a.aiming = m_combat->aiming();
    a.wantedStars = m_services->wanted().stars();
    a.ragdoll = m_player->state() == Player::State::Ragdoll;
    a.swimming = m_player->swimming();
    if (m_playerBike) {
        // Pedalling a bicycle (or an e-bike) is cardio; a scooter or motorbike isn't.
        const bikes::BikeKind k = m_bikes->design(*m_playerBike).kind;
        a.cycling = k == bikes::BikeKind::Bicycle || k == bikes::BikeKind::EBike;
        a.speed = glm::length(glm::vec2(m_playerBike->velocity.x, m_playerBike->velocity.z));
    }
    {
        // Blows landed: the fight's hit streak going up (it resets on a miss or a pause).
        const int streak = m_fight->hitStreak();
        a.blowsLanded = streak > m_bodyStreak ? streak - m_bodyStreak : 0;
        m_bodyStreak = streak;
    }
    for (const combat::Gunshot& g : m_combat->noise().recent)
        if (g.time > m_bodyShotsUpTo) {
            a.firedShot = true;
            m_bodyShotsUpTo = g.time;
        }
    m_body->step(a, kStep);
    m_body->applyCheats();

    // A hard landing: bruises, maybe a broken leg, and a knock to health.
    if (const float landing = m_player->takeLanding(); landing > 0.0f && m_wastedTimer <= 0.0f) {
        m_body->hurt(body::Body::Cause::Fall, landing);
        if (landing > 8.0f)
            changeHealth(-(landing - 8.0f) * 6.0f);
    }
    // Passing out drunk: down you go.
    if (m_body->effects().blackout > 0.8f && m_player->state() == Player::State::OnFoot && !m_playerCar)
        m_player->knockDown(m_player->velocity() * 0.3f + glm::vec3(0.0f, 0.2f, 0.0f));
    changeHealth(m_body->takeHealthChange());
    if (const std::string why = m_body->takeCollapse(); !why.empty() && m_wastedTimer <= 0.0f && !godMode)
        goDown(why);
    // (The body's own messages are read by BodyView from body().takeMessages().)
}

void Simulation::reportPlayer(int stars)
{
    if (!m_services || stars <= 0)
        return;
    PoliceCall call;
    call.time = m_time;
    call.position = m_playerCar ? m_playerCar->vehicle->state().position : m_player->feet();
    call.what = stars >= 3 ? "shots fired" : "a person with a gun";
    call.kind = stars >= 3 ? Disturbance::Kind::Gunshot : Disturbance::Kind::WeaponShown;
    const SuspectDescription d = describePlayer();
    m_services->call(*m_world, call, d, m_time);
    if (m_services->dispatchMode() == DispatchMode::Down)
        return; // nobody picked up: it waits with the other calls
    for (int i = 0; i < 6 && m_services->wanted().stars() < stars; ++i)
        m_services->crime(stars, call.position, m_time, d, false);
}


// ---- Payphones: a fake 911 call to pull the police somewhere else ----------------------

EmergencyServices::PhoneCallAnswer Simulation::phone911(int kind)
{
    if (!m_services)
        return {"...", "No answer.", false};
    const glm::vec3 at = m_playerCar ? m_playerCar->current.position : m_player->feet();
    bool down = false;
    if (m_peds)
        for (const auto& p : m_peds->people())
            if (p->state == Pedestrian::State::Down && !p->hidden && glm::length(glm::vec2(p->position.x - at.x, p->position.z - at.z)) < 150.0f)
                down = true;
    return m_services->phoneCall(*m_world, at, kind, down, describePlayer(), m_time);
}

void Simulation::stepPayphone(const SimInput& input)
{
    m_payphonePrompt.clear();
    if (!m_services || m_playerCar || m_player->state() != Player::State::OnFoot) {
        m_payphoneNear = false;
        return;
    }
    m_payphoneScan -= kStep;
    if (m_payphoneScan <= 0.0f) {
        m_payphoneScan = 0.25f;
        m_payphoneNear = false;
        const glm::vec3 f = m_player->feet();
        const int bx = m_world->blockX(f.x), bz = m_world->blockZ(f.z);
        std::vector<StreetProp> props;
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx)
                streetPropsForBlock(*m_world, bx + dx, bz + dz, props);
        float best = 1.6f;
        for (const StreetProp& p : props)
            if (p.kind == StreetPropKind::Payphone) {
                const float d = glm::length(glm::vec2(p.position.x - f.x, p.position.z - f.z));
                if (d < best) {
                    best = d;
                    m_payphoneNear = true;
                    m_payphoneAt = p.position;
                }
            }
    }
    if (!m_payphoneNear)
        return;
    if (m_time < m_payphoneBusyUntil) {
        m_payphonePrompt = "(you just hung up)";
        return;
    }
    m_payphonePrompt = era::emergencyNumber(today / 10000) ? "E: call 911 and report shots fired here (pulls police cars to this corner)"
                                                           : "E: ask the operator for the police and report shots fired here (pulls police cars to this corner)";
    if (input.payphone) {
        m_messages.push_back(m_services->hoaxCall(*m_world, m_payphoneAt, m_time));
        m_payphoneBusyUntil = m_time + 6.0f;
    }
}

// ---- Stealth and power ---------------------------------------------------------------

void Simulation::stepStealth(const SimInput& /*input*/)
{
    using combat::WeaponClass;
    const combat::CombatNoise& noise = m_combat->noise();
    const bool inCar = m_playerCar != nullptr;
    stealth::StealthInputs in;
    in.feet = inCar ? m_playerCar->current.position : m_player->feet();
    in.chest = inCar ? in.feet + glm::vec3(0.0f, 1.1f, 0.0f) : m_player->bones()[Chest].position;
    in.velocity = inCar ? m_playerCar->vehicle->state().velocity : m_player->velocity();
    in.yaw = m_player->yaw();
    in.inCar = inCar;
    in.onFoot = !inCar && m_player->state() == Player::State::OnFoot;
    in.crouched = m_player->crouched();
    in.hidden = m_player->state() == Player::State::Hidden;
    in.inTakedown = m_player->inTakedown();
    in.drawn = in.onFoot ? noise.drawn : WeaponClass::None;
    in.aiming = in.onFoot && noise.aiming;
    in.trespassing = in.onFoot ? m_grid->yardAt(in.feet) : -1;
    in.daylight = m_daylight;
    in.act = m_stealthAct;
    m_stealth->step(*m_world, m_grid.get(), *m_peds, *m_player, servicesEnabled ? m_services.get() : nullptr, *m_physics, in,
                    m_time, kStep);
    for (std::string& m : m_stealth->takeMessages())
        m_messages.push_back(std::move(m));

    for (const stealth::StealthAlert& a : m_stealth->takeAlerts()) {
        using K = stealth::StealthAlert::Kind;
        Pedestrian* p = m_peds->find(a.person);
        switch (a.kind) {
        case K::SawWeapon: {
            // A tough guy close by goes for the weapon instead of running (fight/).
            if (p && fightEnabled && a.what != "someone attacking a person" &&
                m_fight->tryDisarm(*p, in.feet, in.aiming, a.what == "someone with a gun"))
                break;
            // Their meter filled with a weapon in view: they react as anyone would (and only they do).
            if (m_weaponIncident == 0) {
                m_weaponIncident = newIncident();
                m_incidentDescriptions[m_weaponIncident] = describePlayer();
            }
            Disturbance d;
            d.kind = Disturbance::Kind::WeaponShown;
            d.position = in.chest;
            d.radius = 1.0e4f;
            d.crime = true;
            d.incident = m_weaponIncident;
            d.what = a.what == "someone with a gun" ? "someone waving a gun around" : a.what;
            d.onlyFor = a.person;
            m_disturbances.push_back(d);
            break;
        }
        case K::SawProwler:
        case K::FoundBody:
        case K::FoundHiding: {
            if (!p)
                break;
            if (p->role == Pedestrian::Role::Officer) {
                if (a.kind != K::FoundBody && servicesEnabled)
                    m_services->crime(1, in.feet, m_time, describePlayer(), true);
                break;
            }
            if (a.kind == K::FoundBody && servicesEnabled) {
                // Already being dealt with (units on their way or there): no second call about the same scene.
                bool handled = false;
                for (const auto& u : m_services->units())
                    handled = handled || glm::length(u->scene - glm::vec2(a.where.x, a.where.z)) < 60.0f;
                if (handled)
                    break;
            }
            uint32_t incident;
            if (a.kind == K::FoundBody) {
                incident = newIncident();
                m_incidentDescriptions[incident] = SuspectDescription{}; // they saw a body, not who did it
            } else {
                if (m_time - m_prowlTime > 90.0f || m_prowlIncident == 0) {
                    m_prowlIncident = newIncident();
                    m_incidentDescriptions[m_prowlIncident] = describePlayer();
                }
                m_prowlTime = m_time;
                incident = m_prowlIncident;
            }
            p->witnessed = incident;
            p->witnessedWhat = a.what;
            p->witnessedWhere = a.where;
            p->witnessedFrom = glm::length(p->position - a.where);
            p->witnessedSaw = a.kind != K::FoundBody;
            p->witnessedKind = Disturbance::Kind::Panic;
            p->witnessedCrime = true;
            p->willCall = true;
            p->called = false;
            p->orders = {};
            p->state = Pedestrian::State::CallingPolice;
            p->stateTime = 0.0f;
            if (a.kind == K::FoundHiding) {
                // A fright: they back off before they call.
                p->fear = 0.8f;
                p->threat = a.where;
            }
            break;
        }
        case K::Camera: {
            // A camera doesn't miss a thing: an exact description, straight to the police.
            const uint32_t incident = newIncident();
            const SuspectDescription d = describePlayer();
            m_incidentDescriptions[incident] = d;
            PoliceCall c;
            c.incident = incident;
            c.time = m_time;
            c.position = a.where;
            c.what = "caught on a security camera: " + a.what;
            c.callers = 1;
            c.crime = true;
            c.kind = a.what.find("gun") != std::string::npos || a.what.find("weapon") != std::string::npos ? Disturbance::Kind::WeaponShown
                                                                                                           : Disturbance::Kind::Panic;
            c.distance = 5.0f;
            c.saw = true;
            m_policeLog.push_back(c);
            m_newCalls.push_back(c);
            if (servicesEnabled)
                m_services->call(*m_world, c, d, m_time);
            m_messages.push_back("Caught on a security camera");
            break;
        }
        }
    }
}

void Simulation::stepSwimming(const SimInput& input)
{
    if (!m_water)
        return;
    const glm::vec3 f = m_player->feet();
    const glm::vec2 xz(f.x, f.z);
    const float ground = m_world->groundHeight(xz);
    const float surface = m_water->heightAt(xz);
    // Lake or sea here (not a dry expressway trench below lake level).
    const bool wet = ground < surface - 0.05f && !m_world->dugBelowSea(xz);
    const float deep = surface - ground;
    using S = Player::State;
    switch (m_player->state()) {
    case S::OnFoot:
        // Waded out past chest depth, or came down into it (off the pier, off a sinking boat).
        if (wet && deep > 1.45f && f.y < surface - 1.05f) {
            m_player->startSwimming();
        }
        break;
    case S::Ragdoll:
        // Knocked into the water: the body comes round and swims.
        if (wet && deep > 1.3f && m_player->bones()[redline::physics::Chest].position.y < surface - 0.2f && !m_player->stayDown) {
            m_player->startSwimming();
        }
        break;
    case S::Swimming: {
        const water::Swimmer& sw = m_player->swimmer();
        if (!wet || (deep < 1.3f && !sw.under)) {
            // Found their feet: walk out.
            const RayHit hit = m_physics->castRay(f + glm::vec3(0.0f, 2.5f, 0.0f), f - glm::vec3(0.0f, 2.0f, 0.0f));
            m_player->stopSwimming({f.x, (hit.hit ? hit.point.y : ground) + 0.05f, f.z});
            m_toldBreath = false;
            break;
        }
        // Swimming at a ledge (a dock, the pier steps, a boat ramp) low enough to haul out onto.
        if (!sw.under && glm::length(input.move) > 0.5f) {
            const glm::vec3 fwd(std::sin(sw.yaw), 0.0f, std::cos(sw.yaw));
            const glm::vec3 ahead = sw.chest + fwd * 0.75f;
            const RayHit hit = m_physics->castRay(glm::vec3(ahead.x, surface + 1.6f, ahead.z), glm::vec3(ahead.x, surface - 0.3f, ahead.z));
            const bool boat = hit.hit && m_boats->find(hit.body) != nullptr;
            if (hit.hit && !boat && hit.normal.y > 0.7f && hit.point.y > surface + 0.12f && hit.point.y < surface + 1.15f) {
                m_player->stopSwimming(hit.point + glm::vec3(0.0f, 0.05f, 0.0f));
                redline::log::info("Hauled out of the water");
                m_toldBreath = false;
                break;
            }
        }
        if (!m_toldBreath && sw.under && sw.breath < water::Swimmer::kBreath * 0.3f) {
            m_messages.push_back("Running out of air!");
            m_toldBreath = true;
        }
        if (!sw.under)
            m_toldBreath = false;
        if (sw.drowning)
            changeHealth(-14.0f * kStep);
        break;
    }
    default:
        break;
    }
}

int Simulation::groundKindAt(glm::vec2 p) const
{
    const World& w = *m_world;
    const int bx = w.blockX(p.x), bz = w.blockZ(p.y);
    const float pitch = w.pitch(), road = w.roadWidth();
    const glm::vec2 o = w.origin();
    const float lx = p.x - o.x - float(bx) * pitch, lz = p.y - o.y - float(bz) * pitch;
    const bool inX = lx < road, inZ = lz < road; // in the strip on the block's low-X / low-Z side
    if (inX && inZ && w.intersection(bx, bz))
        return 0;
    if (inX && !inZ && w.roadAlongZ(bx, bz))
        return 0;
    if (inZ && !inX && w.roadAlongX(bx, bz))
        return 0;
    if (w.roads().onCorridor(p, 0.5f))
        return 0;
    // Inside a block: the city's are paved (pavements, lots, plazas, drives);
    // the countryside's are fields and woods.
    if (!inX && !inZ && w.isUrban(bx, bz))
        return 1;
    return 2;
}

bool Simulation::pavedAt(glm::vec2 p) const { return groundKindAt(p) != 2; }

void Simulation::stepAmphibians(const redline::physics::DriverInput& drive)
{
    // Which models float (looked up once).
    static const std::vector<const vehicles::AmphibianDesign*> designs = [] {
        std::vector<const vehicles::AmphibianDesign*> out;
        for (const CarDesign& d : carCatalogue())
            out.push_back(vehicles::amphibianFor(d.slug));
        return out;
    }();
    for (const auto& c : m_cars->cars()) {
        const size_t model = size_t(c->model);
        if (!c->vehicle || model >= designs.size() || !designs[model])
            continue;
        const glm::vec3 at = c->current.position;
        const glm::vec2 xz{at.x, at.z};
        float level = kWaterLevel;
        const bool inland = m_world->island().inlandWater(xz, &level);
        const bool sea = !inland && m_sea && m_world->groundHeight(xz) < kWaterLevel && !m_world->dugBelowSea(xz);
        if (!inland && !sea) {
            m_amphibians.erase(c->id);
            continue;
        }
        water::FlatWater lake; // (a lake inland lies flat at its own level)
        lake.level = level;
        water::WaterSampler& w = inland ? static_cast<water::WaterSampler&>(lake) : static_cast<water::WaterSampler&>(*m_sea);
        const bool player = c.get() == m_playerCar;
        const float throttle = player ? drive.throttle - drive.brake : 0.0f; // (the brake pedal backs the propeller)
        const float steer = player ? drive.steer : 0.0f;
        vehicles::stepAmphibian(*m_physics, *c->vehicle, carCatalogue()[model].physics.mass, *designs[model],
                                m_amphibians[c->id], w, throttle, steer, kStep);
    }
}

void Simulation::stepRoadGrip()
{
    if (!m_weather)
        return;
    const weather::WeatherSystem& wx = *m_weather;
    for (const auto& c : m_cars->cars()) {
        if (!c->vehicle)
            continue;
        const float speed = glm::length(c->vehicle->state().velocity);
        for (int i = 0; i < 4; ++i) {
            const redline::physics::WheelState& ws = c->wheels[size_t(i)];
            const glm::vec3 at = ws.onGround ? ws.contactPoint : (ws.position == glm::vec3(0.0f) ? c->vehicle->state().position : ws.position);
            weather::RoadGripInput in;
            // Indoors (a tower's car park, the vehicle showroom): a dry floor, whatever the weather outside.
            const bool indoors = indoorsAt && indoorsAt(at);
            if (!indoors)
                in.ground = wx.groundAt(at);
            in.kind = indoors || pavedAt({at.x, at.z}) ? weather::Ground::Road : weather::Ground::OffRoad;
            if (!indoors && ws.onGround && onLakeIce(at)) {
                const weather::IceHere ice = m_ice->at({at.x, at.z});
                in.kind = weather::Ground::LakeIce;
                in.iceSnow = ice.snow;
                in.iceRot = ice.rot;
            }
            if (in.kind == weather::Ground::Road && !indoors)
                m_city->winterRoad(*m_world, {at.x, at.z}, in.ground); // a plowed, salted lane
            in.position = {at.x, at.z};
            in.speed = speed;
            const weather::RoadGrip g = weather::roadGrip(in);
            redline::physics::WheelSurface under = g.surface;
            // (How much of it is snow or ice, for a snowmobile's skis and track: VehicleSettings::snowRunner.)
            under.snow = std::clamp(g.snow + 0.6f * g.slush + g.ice + (g.onIce || in.kind == weather::Ground::LakeIce ? 1.0f : 0.0f),
                                    0.0f, 1.0f);
            c->vehicle->setWheelSurface(i, under);
            WheelRoad& r = c->road[size_t(i)];
            r.wet = g.wet;
            r.snow = g.snow;
            r.depth = in.kind == weather::Ground::OffRoad ? in.ground.snowDepth : in.kind == weather::Ground::LakeIce ? in.iceSnow : 0.0f;
            r.slush = g.slush;
            r.ice = g.onIce;
            r.offRoad = in.kind != weather::Ground::Road;
            r.grip = g.surface.grip;
        }
    }
}

glm::vec3 Simulation::groundNormalAt(glm::vec2 p) const
{
    const float e = 0.6f;
    const float hx = m_world->groundHeight({p.x + e, p.y}) - m_world->groundHeight({p.x - e, p.y});
    const float hz = m_world->groundHeight({p.x, p.y + e}) - m_world->groundHeight({p.x, p.y - e});
    return glm::normalize(glm::vec3(-hx, 2.0f * e, -hz));
}

bool Simulation::coveredAt(const glm::vec3& p) const
{
    if (indoorsAt && indoorsAt(p))
        return true;
    // A roof, a floor above, a bridge deck: anything solid within 40 m overhead.
    return m_physics->castRay(p + glm::vec3(0.0f, 0.4f, 0.0f), p + glm::vec3(0.0f, 40.0f, 0.0f)).hit;
}

weather::TrackGround Simulation::trackGroundAt(const glm::vec3& p, bool roofCheck) const
{
    weather::TrackGround t;
    if (roofCheck ? coveredAt(p) : (indoorsAt && indoorsAt(p)))
        return t; // indoors, or under a roof: no snow to print in (shoes, bodies, tyres)
    weather::GroundWater g = m_weather->groundAt(p);
    t.fresh = g.fresh;
    if (onLakeIce(p, 0.6f)) {
        // On the lake ice: prints only where snow lies on it (bare ice takes none).
        const float snow = m_ice->at({p.x, p.z}).snow;
        if (snow > 0.008f) {
            t.snow = true;
            t.depth = snow;
        }
        return t;
    }
    const int kind = groundKindAt({p.x, p.z});
    if (kind == 0)
        m_city->winterRoad(*m_world, {p.x, p.z}, g); // plowed lanes print like bare road
    switch (kind) {
    case 0: // a road: packed snow traffic hasn't cleared, or slush
        if (g.slush > 0.5f && g.slush * 1.5f > g.roadSnow) {
            t.slush = true;
        } else if (g.roadSnow > 0.8f) {
            t.snow = true;
            t.packed = true;
        }
        break;
    case 1: // pavements: trodden, part shovelled (no print on the bare strip the shaders draw there)
        if (g.snowDepth > 0.01f && (p.y > 30.0f || weather::pavementSnowShown({p.x, p.z}, g.snowDepth) > 0.5f)) {
            t.snow = true;
            t.depth = g.snowDepth * 0.35f;
        }
        break;
    default:
        if (g.snowDepth > 0.008f) {
            t.snow = true;
            t.depth = g.snowDepth;
        }
        break;
    }
    return t;
}

void Simulation::stepCarSnow()
{
    if (!m_weather)
        return;
    // Each car about twice a second (spread over the steps), it's slow stuff.
    for (auto& c : m_cars->cars()) {
        c->snowClock += kStep;
        if (c->snow >= 0.0f && c->snowClock < 0.5f)
            continue;
        const float dt = c->snow < 0.0f ? 0.0f : c->snowClock;
        c->snowClock = 0.0f;
        const glm::vec3 p = c->current.position;
        const weather::GroundWater& g = m_weather->groundAt(p);
        const weather::WeatherHere here = m_weather->at(p);
        // A car the game just woke at the kerb has stood there through the snow.
        const bool parkedLong = c->slot != 0 && !c->traffic && !c->driven;
        weather::stepCarSnow(c->snow, parkedLong, glm::length(c->vehicle->state().velocity),
                             here.snowRate, g.snowDepth, here.temperature, dt);
    }
}

void Simulation::stepSnowTracks()
{
    if (!m_weather)
        return;
    const glm::vec3 me = m_player->feet();
    // Nothing to print in anywhere near (summer, or a thaw): skip the work.
    {
        const weather::GroundWater& g = m_weather->groundAt(me);
        if (g.snowDepth < 0.004f && g.roadSnow < 0.3f && g.slush < 0.3f && m_tracks.count() == 0)
            return;
    }
    const float now = m_time;

    // Tyres: every car near the player.
    for (const auto& c : m_cars->cars()) {
        if (!c->vehicle)
            continue;
        const auto& st = c->vehicle->state();
        const bool near = glm::length(st.position - me) < 160.0f;
        for (int w = 0; w < 4; ++w) {
            const uint32_t key = c->id * 4u + uint32_t(w);
            const redline::physics::WheelState& ws = c->wheels[size_t(w)];
            if (!near || !ws.onGround || ws.detached) {
                m_tracks.tyreLifted(key);
                continue;
            }
            const weather::TrackGround tg = trackGroundAt(ws.contactPoint, false);
            const glm::vec3 n = groundKindAt({ws.contactPoint.x, ws.contactPoint.z}) == 2 ? groundNormalAt({ws.contactPoint.x, ws.contactPoint.z})
                                                                                         : glm::vec3(0, 1, 0);
            const glm::vec3 fwd = ws.steering * glm::vec3(0, 0, 1);
            // A flat or a bare rim cuts a narrower, deeper groove.
            const float width = c->vehicle->settings().wheelWidth * (ws.tyre.condition == redline::physics::TyreCondition::Rim ? 0.5f : 1.0f);
            m_tracks.tyre(key, ws.contactPoint, n, fwd, width, tg, now);
        }
    }

    // Footfalls: a foot lands each half stride (left, right, left...).
    auto walker = [&](uint32_t id, const LocomotionState& loco, const glm::vec3& feet, float yaw, float scale) {
        auto [it, fresh] = m_trackPhase.try_emplace(id, loco.phase);
        const float before = it->second;
        it->second = loco.phase;
        if (fresh || !loco.grounded || loco.speed < 0.3f)
            return;
        const int a = int(std::floor(before / kPi)), b = int(std::floor(loco.phase / kPi));
        if (a == b)
            return;
        const weather::TrackGround tg = trackGroundAt(feet);
        if (!tg.snow && !tg.slush)
            return;
        const bool left = (b & 1) == 0;
        const glm::vec3 fwd(std::sin(yaw), 0.0f, std::cos(yaw)), side(fwd.z, 0.0f, -fwd.x); // side: to the left
        // Feet land ~10 cm either side of the line of travel; running, almost on it.
        const float spread = loco.speed > 2.8f ? 0.05f : 0.1f;
        const glm::vec3 at = feet + side * (left ? spread : -spread) + fwd * 0.05f;
        const glm::vec3 n = groundKindAt({at.x, at.z}) == 2 ? groundNormalAt({at.x, at.z}) : glm::vec3(0, 1, 0);
        // Toes turn out a few degrees.
        const float splay = (left ? 1.0f : -1.0f) * 0.12f;
        m_tracks.foot({at.x, feet.y, at.z}, n, yaw + splay, left ? weather::TrackKind::BootLeft : weather::TrackKind::BootRight, scale, tg,
                      now, id);
    };
    if (m_player->state() == Player::State::OnFoot)
        walker(0, m_player->locomotion(), m_player->feet(), m_player->yaw(), 1.05f);
    // Lying in the snow: the player's shape, once each time they go down.
    if (m_player->state() == Player::State::Ragdoll) {
        if (!m_playerPrinted && m_player->locomotion().speed < 0.5f) {
            const weather::TrackGround tg = trackGroundAt(m_player->feet());
            if (tg.snow) {
                const glm::vec3 p = m_player->feet();
                m_tracks.foot(p, groundNormalAt({p.x, p.z}), m_player->yaw(), weather::TrackKind::Body, 1.0f, tg, now, 0);
                m_playerPrinted = true;
            }
        }
    } else {
        m_playerPrinted = false;
    }
    for (const auto& p : m_peds->people()) {
        if (glm::length(p->position - me) > 90.0f || p->hidden || p->riding)
            continue;
        const uint32_t id = 0x100000u + p->id;
        if (p->state == Pedestrian::State::Down) {
            if (m_trackBodies.insert(id).second) {
                const weather::TrackGround tg = trackGroundAt(p->position);
                if (tg.snow)
                    m_tracks.foot(p->position, groundNormalAt({p->position.x, p->position.z}), p->yaw, weather::TrackKind::Body, 1.0f, tg,
                                  now, id);
            }
            continue;
        }
        if (p->state == Pedestrian::State::Ragdoll || p->state == Pedestrian::State::Carried)
            continue;
        walker(id, p->loco, p->position, p->yaw, 1.0f);
    }

    // Animals: a print every stride, sized to the animal; trotting and
    // galloping animals put their hind feet in their front prints, so one
    // line of single prints (a walk leaves pairs, side by side).
    for (const auto& a : m_wildlife->animals()) {
        if (glm::length(a->position - me) > 120.0f || a->state == wildlife::AnimalState::Dead)
            continue;
        const uint32_t id = 0x400000u + a->id;
        auto [lit, first] = m_trackLast.try_emplace(id, a->position);
        const glm::vec3 moved = a->position - lit->second;
        lit->second = a->position;
        if (first)
            continue;
        const wildlife::SpeciesInfo& info = wildlife::species(a->species);
        const float step = std::max(0.25f, info.bodyLength * 0.6f);
        float& acc = m_trackStride[id];
        acc += glm::length(glm::vec2(moved.x, moved.z));
        if (acc < step)
            continue;
        acc = std::fmod(acc, step);
        const weather::TrackGround tg = trackGroundAt(a->position);
        if (!tg.snow)
            continue;
        weather::TrackKind kind = weather::TrackKind::Paw;
        float scale = std::clamp(info.shoulderHeight / 0.6f, 0.35f, 2.6f);
        switch (info.feet) {
        case wildlife::Feet::Hoof: kind = weather::TrackKind::Hoof; scale = std::clamp(info.shoulderHeight / 0.95f, 0.5f, 2.2f); break;
        case wildlife::Feet::Paw: kind = weather::TrackKind::Paw; break;
        case wildlife::Feet::Pad: kind = weather::TrackKind::CatPaw; break;
        case wildlife::Feet::Claw: kind = weather::TrackKind::Paw; scale *= 1.2f; break;
        }
        const glm::vec3 fwd(std::sin(a->yaw), 0.0f, std::cos(a->yaw)), side(fwd.z, 0.0f, -fwd.x);
        const float spread = a->speed > 2.5f ? 0.0f : info.shoulderHeight * 0.12f;
        const glm::vec3 n = groundNormalAt({a->position.x, a->position.z});
        for (int s2 = -1; s2 <= 1; s2 += 2) {
            if (spread == 0.0f && s2 > 0)
                break;
            const glm::vec3 at = a->position + side * (float(s2) * spread);
            m_tracks.foot({at.x, a->position.y, at.z}, n, a->yaw, kind, scale, tg, now, id);
        }
    }

    // Birds walking about on the snow (crows, pigeons, turkeys): little arrows, a hop apart.
    for (const wildlife::Bird& b : m_wildlife->birds()) {
        if (!b.landed || b.dead || b.walkSpeed < 0.05f || glm::length(b.position - me) > 60.0f)
            continue;
        const uint32_t id = 0x800000u + b.id;
        auto [lit, first] = m_trackLast.try_emplace(id, b.position);
        const glm::vec3 moved = b.position - lit->second;
        lit->second = b.position;
        if (first)
            continue;
        float& acc = m_trackStride[id];
        acc += glm::length(glm::vec2(moved.x, moved.z));
        if (acc < 0.09f)
            continue;
        acc = 0.0f;
        const weather::TrackGround tg = trackGroundAt(b.position);
        if (!tg.snow)
            continue;
        const glm::vec3 fwd(std::sin(b.yaw), 0.0f, std::cos(b.yaw)), side(fwd.z, 0.0f, -fwd.x);
        const float hop = (m_trackStride.size() & 1) ? 0.025f : -0.025f;
        m_tracks.foot(b.position + side * hop, glm::vec3(0, 1, 0), b.yaw, weather::TrackKind::Bird, 0.7f, tg, now, id);
    }

    // New snow and wind fill them in; slush closes up.
    {
        const weather::WeatherHere wh = m_weather->at(me);
        m_tracks.step(kStep, wh.snowRate, glm::length(wh.wind));
    }
    // Every few seconds: drop prints where the snow has gone, or far behind.
    m_trackPrune -= kStep;
    if (m_trackPrune <= 0.0f) {
        m_trackPrune = 3.0f;
        const weather::WeatherSystem& wx = *m_weather;
        m_tracks.prune([&](const weather::TrackMark& m) {
            if (glm::length(glm::vec2(m.position.x - me.x, m.position.z - me.z)) > 600.0f)
                return true;
            const weather::GroundWater& g = wx.groundAt(m.position);
            // A plow's lane and its salt last as long as it's wintry (salt goes down ahead of the snow).
            if (m.kind == weather::TrackKind::Plowed || m.kind == weather::TrackKind::Salt)
                return g.air > 3.0f && g.snowDepth < 0.004f && g.roadSnow < 0.3f;
            return g.snowDepth < 0.004f && g.roadSnow < 0.3f && g.slush < 0.2f;
        });
        if (m_trackPhase.size() > 600)
            m_trackPhase.clear();
        if (m_trackStride.size() > 600) {
            m_trackStride.clear();
            m_trackLast.clear();
        }
        if (m_trackBodies.size() > 300)
            m_trackBodies.clear();
    }
}

void Simulation::demoTracks(const glm::vec3& centre)
{
    // A walker's trail curving past, a deer's line crossing it, a car's ruts,
    // and someone who fell flat: the screenshot for the tracks (winter S3).
    const float now = m_time;
    auto groundAt = [&](float x, float z) { return glm::vec3(x, m_world->groundHeight({x, z}), z); };
    for (int i = 0; i < 40; ++i) {
        const float t = float(i) * 0.36f;
        const glm::vec3 p = groundAt(centre.x + std::sin(t * 0.06f) * 6.0f - 3.0f, centre.z + 4.0f + t);
        const float yaw = std::atan2(std::cos(t * 0.06f) * 0.36f, 1.0f);
        const glm::vec3 side(std::cos(yaw), 0.0f, -std::sin(yaw));
        const bool left = (i & 1) == 0;
        const glm::vec3 at = p + side * (left ? 0.1f : -0.1f);
        m_tracks.foot(at, groundNormalAt({at.x, at.z}), yaw + (left ? 0.12f : -0.12f),
                      left ? weather::TrackKind::BootLeft : weather::TrackKind::BootRight, 1.05f, trackGroundAt(at), now, 0);
    }
    for (int i = 0; i < 26; ++i) {
        const glm::vec3 p = groundAt(centre.x - 9.0f + float(i) * 0.75f, centre.z + 14.0f - float(i) * 0.2f);
        for (int s2 = -1; s2 <= 1; s2 += 2) {
            const glm::vec3 at = p + glm::vec3(0.0f, 0.0f, float(s2) * 0.11f);
            m_tracks.foot(at, groundNormalAt({at.x, at.z}), 1.31f, weather::TrackKind::Hoof, 1.0f, trackGroundAt(at), now, 1);
        }
    }
    for (int w = 0; w < 2; ++w) {
        const uint32_t key = 0xDE0000u + uint32_t(w);
        for (int i = 0; i <= 300; ++i) {
            const float t = float(i) * 0.1f;
            const glm::vec3 p = groundAt(centre.x + 4.0f + float(w) * 1.6f + std::sin(t * 0.05f) * 2.0f, centre.z + 2.0f + t);
            m_tracks.tyre(key, p, groundNormalAt({p.x, p.z}), {0, 0, 1}, 0.24f, trackGroundAt(p), now);
        }
    }
    const glm::vec3 body = groundAt(centre.x - 2.0f, centre.z + 9.0f);
    m_tracks.foot(body, groundNormalAt({body.x, body.z}), 0.4f, weather::TrackKind::Body, 1.0f, trackGroundAt(body), now, 2);
    for (int i = 0; i < 14; ++i) {
        const glm::vec3 p = groundAt(centre.x - 4.0f + float(i) * 0.09f, centre.z + 6.0f + std::sin(float(i)) * 0.05f);
        m_tracks.foot(p, glm::vec3(0, 1, 0), 1.5f, weather::TrackKind::Bird, 0.7f, trackGroundAt(p), now, 3);
    }
}

void Simulation::stepBoatDamage()
{
    using combat::WeaponClass;
    // Rounds that struck a hull.
    const combat::CombatNoise& noise = m_combat->noise();
    double newest = m_boatShotsUpTo;
    for (const combat::Gunshot& g : noise.recent) {
        if (g.time <= m_boatShotsUpTo)
            continue;
        newest = std::max(newest, g.time);
        water::BoatRound round;
        switch (g.weapon) {
        case WeaponClass::Handgun: round = water::BoatRound::Handgun; break;
        case WeaponClass::Smg: round = water::BoatRound::Smg; break;
        case WeaponClass::Rifle: round = water::BoatRound::Rifle; break;
        case WeaponClass::Shotgun: round = water::BoatRound::Shotgun; break;
        case WeaponClass::Bow: round = water::BoatRound::Arrow; break;
        default: continue;
        }
        if (glm::length(g.direction) < 1e-4f)
            continue;
        if (water::Boat* b = m_boats->struck(g.hitPoint, 0.3f))
            m_boats->shoot(*b, g.hitPoint, glm::normalize(g.direction), round, *m_water);
    }
    m_boatShotsUpTo = newest;

    // The player's own boat: tell them it's leaking, that the engine's gone, and get them off as it goes under.
    if (!m_playerBoat) {
        m_toldLeak = m_toldEngine = false;
        return;
    }
    water::Boat& boat = *m_playerBoat;
    if (!m_toldLeak && boat.flood > 0.05f && boat.inflow > 0.0f) {
        m_messages.push_back("She's taking on water.");
        m_toldLeak = true;
    }
    if (!m_toldEngine && boat.engineDrowned) {
        m_messages.push_back("The engine's drowned.");
        m_toldEngine = true;
    }
    const glm::vec3 helm = m_boats->helmPosition(boat);
    const bool dryInside = m_boats->design(boat).submarine && boat.holes.empty() && boat.flood <= 0.0f; // (a sound sub's sphere)
    if (!dryInside && helm.y < m_water->heightAt({helm.x, helm.z}) - 0.25f) {
        // Under at the helm: off the boat and into the water (swim for it).
        const glm::vec3 fwd = boat.current.rotation * glm::vec3(0, 0, 1);
        m_player->exitCar(helm, std::atan2(fwd.x, fwd.z), boat.velocity);
        m_boats->leave(boat);
        m_playerBoat = nullptr;
        m_messages.push_back("She's going down.");
        redline::log::info("Off a sinking boat");
    }
}

// Every round fired (Teo's, police, gangs, the Guard) that landed on a
// building: windows it went through break, a standing breakable takes the
// knock, and a long burst into one spot of a house opens it up.
void Simulation::stepBuildingShots()
{
    using combat::WeaponClass;
    double newest = m_buildingShotsUpTo;
    for (const combat::Gunshot& g : m_combat->noise().recent) {
        if (g.time <= m_buildingShotsUpTo)
            continue;
        newest = std::max(newest, g.time);
        float damage = 0.0f;
        switch (g.weapon) {
        case WeaponClass::Handgun: damage = 16.0f; break;
        case WeaponClass::Smg: damage = 13.0f; break;
        case WeaponClass::Rifle: damage = 28.0f; break;
        case WeaponClass::Shotgun: damage = 30.0f; break;
        case WeaponClass::Bow: damage = 6.0f; break;
        default: break;
        }
        if (damage <= 0.0f)
            continue;
        const glm::vec3 dir = glm::length(g.direction) > 1e-3f ? glm::normalize(g.direction) : glm::vec3(0.0f, 0.0f, 1.0f);
        m_destruction->bulletHit(g.hitPoint, dir, damage, g.position);
    }
    m_buildingShotsUpTo = newest;
}

void Simulation::stepPower(const SimInput& input)
{
    using combat::WeaponClass;
    const bool onFoot = !m_playerCar && m_player->state() == Player::State::OnFoot;
    // Bullets landing on a substation's transformers.
    const combat::CombatNoise& noise = m_combat->noise();
    double newest = m_powerShotsUpTo;
    for (const combat::Gunshot& g : noise.recent) {
        if (g.time <= m_powerShotsUpTo)
            continue;
        newest = std::max(newest, g.time);
        float damage = 0.0f;
        switch (g.weapon) {
        case WeaponClass::Handgun: damage = 16.0f; break;
        case WeaponClass::Smg: damage = 13.0f; break;
        case WeaponClass::Rifle: damage = 28.0f; break;
        case WeaponClass::Shotgun: damage = 30.0f; break;
        case WeaponClass::Bow: damage = 6.0f; break;
        default: break;
        }
        if (damage > 0.0f) {
            m_grid->bulletHit(g.hitPoint, damage, m_time);
            m_fuel->bulletHit(g.hitPoint, damage);
        }
    }
    m_powerShotsUpTo = newest;
    const glm::vec3 me = m_playerCar ? m_playerCar->current.position : m_player->feet();
    m_grid->step(input.power, me, onFoot, trafficEnabled ? m_traffic.get() : nullptr, pedestriansEnabled ? m_peds.get() : nullptr,
                 m_physics.get(), m_time, kStep);
    for (auto it = m_powerSparks.begin(); it != m_powerSparks.end();)
        it = m_time - it->second > 0.6f ? m_powerSparks.erase(it) : std::next(it);
    for (const power::PowerEvent& e : m_grid->takeEvents()) {
        using K = power::PowerEvent::Kind;
        const power::Substation& st = m_grid->substations()[size_t(std::max(e.substation, 0))];
        switch (e.kind) {
        case K::Outage:
            if (!e.text.empty()) {
                redline::log::info(e.text);
                m_messages.push_back(e.text);
            }
            if (e.value == 0 && servicesEnabled)
            {
                RadioLine line;
                line.who = "Dispatch";
                line.text = std::string("All units be advised, ComEdy reports a power failure in ") + st.def->district +
                            ". Traffic signals are out in the area, use caution.";
                m_services->radioLine(line, 3.0f);
            }
            break;
        case K::Restored:
            redline::log::info(e.text);
            m_messages.push_back(e.text);
            break;
        case K::Spark:
            m_powerSparks.push_back({e.position, m_time});
            break;
        case K::Explosion: {
            // A transformer going up: a bang heard blocks away, a shock wave, and fire.
            m_powerSparks.push_back({e.position, m_time}); // its bang: blastAt below (takeExplosions)
            Disturbance d;
            d.kind = Disturbance::Kind::Gunshot;
            d.position = e.position;
            d.radius = 110.0f;
            d.crime = false;
            m_disturbances.push_back(d);
            blastAt(e.position + glm::vec3(0.0f, -1.0f, 0.0f), 7.0f, 9.0f);
            m_messages.push_back(std::string("A transformer blew at ") + st.def->name);
            break;
        }
        case K::Tripped:
        case K::GateCut:
            m_messages.push_back(e.text);
            break;
        case K::SequenceStep:
            if (!e.text.empty())
                m_messages.push_back(e.text);
            redline::log::info("Blackout Sequence: step " + std::to_string(e.value) + " of 11");
            break;
        case K::SequenceReset:
            redline::log::info("Blackout Sequence: reset");
            break;
        case K::Unit0Unsealed:
            redline::log::info(e.text);
            m_messages.push_back(e.text);
            m_reactor->unseal();
            break;
        }
    }
}

} // namespace sandbox

namespace sandbox {

std::vector<damage::BloodEvent> Simulation::takeBloodEvents() { return m_peds->takeBloodEvents(); }

damage::SceneSeverity Simulation::sceneSeverity(const glm::vec3& centre, float radius) const
{
    return damage::assessScene(*m_peds, centre, radius);
}


// ---- Shocking events and greetings (perf/feel step 10) -------------------------------

void Simulation::postShocks()
{
    // Sirens going by, cars on fire.
    for (const TrafficObstacle& o : m_scratchCars)
        if (o.siren)
            m_peds->shock(Shock::Siren, glm::vec3(o.position.x, groundUnder(o.position), o.position.y), o.carId);
    for (const CarFire& f : m_services->fires())
        if (!f.out && f.intensity > 0.2f)
            m_peds->shock(Shock::CarFire, f.position, 0x40000000u | f.carId);
    // What the player is up to.
    constexpr uint32_t kPlayerSource = 0x7FFFFF00u;
    if (m_playerCar) {
        const glm::vec3 p = m_playerCar->current.position;
        const glm::vec3 v = m_playerCar->vehicle->state().velocity;
        const float speed = glm::length(glm::vec2(v.x, v.z));
        // On the sidewalk (inside a city block's kerbs).
        const int bx = m_world->blockX(p.x), bz = m_world->blockZ(p.z);
        const glm::vec2 local = glm::vec2(p.x, p.z) - m_world->blockMin(bx, bz);
        const float size = m_world->settings().blockSize;
        if (p.y - groundUnder({p.x, p.z}) < 2.0f && speed > 3.0f && local.x > 0.3f && local.y > 0.3f && local.x < size - 0.3f && local.y < size - 0.3f &&
            streets::hasSidewalk(*m_world, bx, bz))
            m_peds->shock(Shock::CarOnSidewalk, p, kPlayerSource | 1u, true);
        // A head-turner rolling by slowly.
        const BodyStyle style = carCatalogue()[size_t(m_playerCar->model)].style;
        if (p.y - groundUnder({p.x, p.z}) < 2.0f && (style == BodyStyle::Coupe || style == BodyStyle::Muscle) && speed > 1.5f && speed < 12.0f)
            m_peds->shock(Shock::NiceCar, p, kPlayerSource | 2u, true);
    } else {
        const glm::vec3 feet = m_player->feet();
        const glm::vec3 v = m_player->velocity();
        if (m_player->state() == Player::State::OnFoot && glm::length(glm::vec2(v.x, v.z)) > 4.2f)
            m_peds->shock(Shock::Running, feet, kPlayerSource | 3u, true);
        else if (m_player->state() == Player::State::Ragdoll)
            m_peds->shock(Shock::Strange, feet, kPlayerSource | 4u, true);
    }
}

void Simulation::showOff(Shock kind, const glm::vec3& at, uint32_t source)
{
    const uint32_t id = m_peds->shock(kind, at, source, true);
    if (kind == Shock::OddCar)
        return; // a look from the driver's seat, no more
    TrafficSystem::Spectacle& s = m_traffic->spectacle;
    s.id = id;
    s.at = at;
    s.radius = 0.8f * shockInfo(kind, m_peds->year()).radius;
    s.alarming = today != 0 && today < 19700101;
}

float Simulation::groundUnder(glm::vec2 p) const
{
    return m_world->groundHeight(p);
}

void Simulation::shutSchoolRemarks()
{
    // Walking past a shut school, now and then someone going by says something about it (the
    // city's story, lightly: schools/ShutSchools.h). Not more than once every few minutes.
    if (m_playerCar || m_time < m_nextSchoolRemark || m_world->schoolSites().empty())
        return;
    m_nextSchoolRemark = m_time + 2.0f;
    const glm::vec3 me = m_player->feet();
    bool near = false;
    for (const SchoolSite& s : m_world->schoolSites())
        if (glm::length(s.centre - glm::vec2(me.x, me.z)) < glm::length(s.half) + 15.0f)
            near = true;
    if (!near)
        return;
    const Pedestrian* best = nullptr;
    float bestD = 12.0f;
    for (const auto& p : m_peds->people())
        if (p->role == Pedestrian::Role::Civilian && (p->state == Pedestrian::State::Walking || p->state == Pedestrian::State::Idle)) {
            const float d = glm::length(p->position - me);
            if (d < bestD) {
                bestD = d;
                best = p.get();
            }
        }
    if (!best)
        return;
    const auto& lines = schools::passingLines();
    m_peds->remark(best->id, lines[size_t(hashOf(uint64_t(m_time), best->id) % lines.size())]);
    m_nextSchoolRemark = m_time + 240.0f;
}

PedestrianSystem::Exchange Simulation::playerSpeaks(bool antagonize)
{
    const glm::vec2 facing(std::sin(m_player->yaw()), std::cos(m_player->yaw()));
    const bool armed = m_combat->current() != combat::WeaponId::Fists;
    PedestrianSystem::Exchange e = m_peds->playerSpeaks(*m_world, m_player->feet(), facing, antagonize, armed);
    if (e.outcome == PedestrianSystem::Exchange::Outcome::SquaresUp && fightEnabled)
        if (Pedestrian* p = m_peds->find(e.who))
            m_fight->engage(*p, 0, true, true);
    return e;
}

std::vector<HornEvent> Simulation::takeHorns()
{
    std::vector<HornEvent> horns = m_traffic->takeHorns();
    for (const HornEvent& h : horns)
        m_peds->shock(Shock::Horn, h.position);
    return horns;
}

// ---- Construction: wrecked things rebuilt over in-game days (construction/) ----

bool Simulation::collisionRebuilding(glm::vec2 p) const
{
    return m_collision && m_collision->rebuilding(m_collision->chunkOf({p.x, 0.0f, p.y}));
}

void Simulation::rebuildChunksAround(glm::vec2 lo, glm::vec2 hi)
{
    const World& w = *m_world;
    const float cs = w.chunkSize();
    const int x0 = int(std::floor((lo.x - 2.0f - w.origin().x) / cs)), x1 = int(std::floor((hi.x + 2.0f - w.origin().x) / cs));
    const int z0 = int(std::floor((lo.y - 2.0f - w.origin().y) / cs)), z1 = int(std::floor((hi.y + 2.0f - w.origin().y) / cs));
    for (int z = z0; z <= z1; ++z)
        for (int x = x0; x <= x1; ++x) {
            const redline::ChunkCoord c{x, z};
            m_collision->rebuild(c);
            if (std::find(m_chunkRebuilds.begin(), m_chunkRebuilds.end(), c) == m_chunkRebuilds.end())
                m_chunkRebuilds.push_back(c);
        }
}

namespace {
// Does the baked building stand on this lot while the site is at this stage?
// (false: taken off the map, the site's own meshes stand in for it.)
bool lotStandsDuring(construction::SiteKind kind, construction::Stage stage)
{
    using construction::SiteKind;
    using construction::Stage;
    switch (kind) {
    case SiteKind::Rebuild: return stage == Stage::Debris || stage >= Stage::Finishing; // Debris: the ruin itself
    case SiteKind::NewBuild: return stage >= Stage::Finishing;
    default: return true;
    }
}
} // namespace

void Simulation::clearConstruction()
{
    if (!m_construction)
        return;
    for (const construction::Site& s : m_construction->sites()) {
        if (s.kind == construction::SiteKind::GasStation) {
            if (m_fuel)
                m_fuel->setRebuildStage(int(s.building), -1);
            continue;
        }
        if (!lotStandsDuring(s.kind, s.stage)) {
            setLotRemoved(s.building, false);
            rebuildChunksAround(s.centre - s.halfSize, s.centre + s.halfSize);
        }
    }
    clearSiteCollision();
    m_construction->clear();
    m_constructionEvents.clear();
    m_ruinQuiet.clear();
}

namespace {
constexpr float kConeHalf = 0.355f; // the cone's hull (Props.cpp) is centred: its foot is this far below the body
constexpr float kCrewConeRange = 120.0f;
} // namespace

void Simulation::clearCrewCones()
{
    for (auto& [key, c] : m_crewCones)
        m_physics->removeAndDestroy(c.body);
    m_crewCones.clear();
}

void Simulation::syncCrewCones(const glm::vec3& me)
{
    // A crew's standing cones (conesOut of its coneSpots) within range are bodies; picked up, gone or far: removed.
    JPH::BodyInterface& bi = m_physics->bodies();
    std::map<std::pair<uint32_t, int>, CrewCone> keep;
    if (m_city)
        for (const auto& c : m_city->crews()) {
            if (c->kind != city::CrewKind::Pothole && c->kind != city::CrewKind::LineCrew)
                continue;
            for (int i = 0; i < c->conesOut && i < int(c->coneSpots.size()); ++i) {
                const glm::vec2 spot = c->coneSpots[size_t(i)];
                if (glm::length(spot - glm::vec2(me.x, me.z)) > kCrewConeRange)
                    continue;
                const std::pair<uint32_t, int> key{c->id, i};
                auto it = m_crewCones.find(key);
                if (it == m_crewCones.end()) {
                    const glm::vec3 at(spot.x, std::max(0.0f, m_world->groundHeight(spot)) + kConeHalf + 0.01f, spot.y);
                    const glm::quat rot = glm::angleAxis(float(i) * 0.9f, glm::vec3(0, 1, 0)); // (as CityView turned them)
                    const PropInfo& info = propInfo(PropKind::TrafficCone);
                    CrewCone cone;
                    cone.body = m_physics->addDynamic(propShape(PropKind::TrafficCone), at, rot, info.mass, info.friction, info.restitution);
                    cone.motion.previous = cone.motion.current = {at, rot};
                    keep[key] = cone;
                    continue;
                }
                JPH::RVec3 pos;
                JPH::Quat rot;
                bi.GetPositionAndRotation(it->second.body, pos, rot);
                it->second.motion.current = {toGlm(pos), toGlm(rot)};
                keep[key] = it->second;
                m_crewCones.erase(it);
            }
        }
    for (auto& [key, c] : m_crewCones) // picked up, or out of range
        m_physics->removeAndDestroy(c.body);
    m_crewCones = std::move(keep);
}

bool Simulation::crewConePose(uint32_t crew, int i, float blend, glm::vec3& foot, glm::quat& rotation) const
{
    const auto it = m_crewCones.find({crew, i});
    if (it == m_crewCones.end())
        return false;
    const redline::physics::BoneTransform t = it->second.motion.at(blend);
    rotation = t.rotation;
    foot = t.position + t.rotation * glm::vec3(0.0f, -kConeHalf, 0.0f);
    return true;
}

void Simulation::clearSiteCollision()
{
    for (auto& [id, b] : m_siteBodies)
        if (!b.body.IsInvalid())
            m_physics->removeAndDestroy(b.body);
    m_siteBodies.clear();
}

void Simulation::updateSiteCollision(const glm::vec3& me)
{
    // Sites were only drawn (ConstructionView): Teo, cars, bullets and rockets went through their fences,
    // scaffolding, skips and frames. Each site near the player gets a static body of what is drawn of it now
    // , built again when its stage or progress changes, like the view's mesh.
    constexpr float kNear = 260.0f;
    std::unordered_map<uint32_t, SiteBody> keep;
    int budget = 2; // rebuilt a check (a site's mesh and shape take a few ms)
    for (const construction::Site& s : m_construction->sites()) {
        if (glm::length(glm::vec2(me.x, me.z) - s.centre) > kNear + glm::length(s.halfSize))
            continue;
        const int step = int(s.progress() * 8.0f);
        auto it = m_siteBodies.find(s.id);
        if (it != m_siteBodies.end() && it->second.version == s.version && it->second.step == step) {
            keep[s.id] = it->second;
            m_siteBodies.erase(it);
            continue;
        }
        if (budget <= 0) {
            if (it != m_siteBodies.end()) { // keep the old one till its turn
                keep[s.id] = it->second;
                m_siteBodies.erase(it);
            }
            continue;
        }
        --budget;
        if (it != m_siteBodies.end()) {
            if (!it->second.body.IsInvalid())
                m_physics->removeAndDestroy(it->second.body);
            m_siteBodies.erase(it);
        }
        SiteBody body;
        body.version = s.version;
        body.step = step;
        const redline::MeshData mesh = construction::ConstructionView::siteMesh(s, *m_world);
        const glm::vec3 o(s.centre.x, s.baseY, s.centre.y);
        JPH::VertexList vertices;
        JPH::IndexedTriangleList triangles;
        vertices.reserve(mesh.vertices.size());
        for (const redline::Vertex& v : mesh.vertices) {
            const glm::vec3 p = v.position + mesh.origin - o;
            vertices.push_back(JPH::Float3(p.x, p.y, p.z));
        }
        for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
            const auto m = redline::Material(int(mesh.vertices[mesh.indices[i]].material + 0.5f));
            if (m == redline::Material::Emissive || m == redline::Material::Water)
                continue; // lamps' glow, puddles
            triangles.push_back(JPH::IndexedTriangle(mesh.indices[i], mesh.indices[i + 1], mesh.indices[i + 2], 0));
        }
        if (!triangles.empty()) {
            JPH::Ref<JPH::MeshShapeSettings> settings = new JPH::MeshShapeSettings(std::move(vertices), std::move(triangles));
            JPH::ShapeSettings::ShapeResult result = settings->Create();
            if (!result.HasError())
                body.body = m_physics->addStatic(result.Get().GetPtr(), o);
        }
        keep[s.id] = body;
    }
    for (auto& [id, b] : m_siteBodies) // gone, or too far now
        if (!b.body.IsInvalid())
            m_physics->removeAndDestroy(b.body);
    m_siteBodies = std::move(keep);
}

void Simulation::applyConstructionLots()
{
    if (!m_construction)
        return;
    for (const construction::Site& s : m_construction->sites()) {
        if (s.kind == construction::SiteKind::GasStation) {
            if (m_fuel)
                m_fuel->setRebuildStage(int(s.building), int(s.stage));
            continue;
        }
        if (!lotStandsDuring(s.kind, s.stage) && !lotRemoved(s.building)) {
            // A ruin that's already been hauled away: gone from destruction too.
            m_destruction->removeRuin(s.building, false);
            setLotRemoved(s.building, true);
            rebuildChunksAround(s.centre - s.halfSize, s.centre + s.halfSize);
        }
    }
    forwardChunkRebuilds();
}

bool Simulation::finishNearestConstructionStage(float reach)
{
    const glm::vec3 me = m_playerCar ? m_playerCar->current.position : m_player->feet();
    const construction::Site* best = nullptr;
    float bestD = reach;
    for (const construction::Site& s : m_construction->sites()) {
        const glm::vec2 d = glm::max(glm::abs(glm::vec2(me.x, me.z) - s.centre) - s.halfSize, glm::vec2(0.0f));
        if (glm::length(d) < bestD)
            bestD = glm::length(d), best = &s;
    }
    if (!best || !m_construction->advance(best->id))
        return false;
    stepConstruction(); // apply it now
    return true;
}

uint32_t Simulation::startRebuildNear(float reach, int stage)
{
    const glm::vec3 at = m_playerCar ? m_playerCar->current.position : m_player->feet();
    const int idx = m_destruction->wakeNear(at, reach);
    if (idx < 0)
        return 0;
    const std::vector<destruction::DestructionSystem::Ruin> ruins = m_destruction->ruins();
    if (idx >= int(ruins.size()))
        return 0;
    const destruction::DestructionSystem::Ruin& r = ruins[size_t(idx)];
    const uint32_t id = m_construction->addBuilding(r.id, r.lo, r.hi, r.baseY, r.topY, r.floors, r.house, false);
    for (int guard = 0; guard < 8; ++guard) {
        const construction::Site* s = nullptr;
        for (const construction::Site& o : m_construction->sites())
            if (o.id == id)
                s = &o;
        if (!s || int(s->stage) >= stage || !m_construction->advance(id))
            break;
    }
    m_constructionQuiet = true;
    stepConstruction();
    m_constructionQuiet = false;
    return id;
}

uint32_t Simulation::startGasRebuildNear(float reach, int stage)
{
    const glm::vec3 at = m_playerCar ? m_playerCar->current.position : m_player->feet();
    int best = -1;
    float bestD = reach;
    const std::vector<FuelSite>& sites = m_world->fuelSites();
    for (size_t i = 0; i < sites.size(); ++i) {
        const float d = glm::distance(glm::vec2(at.x, at.z), sites[i].centre) - glm::length(sites[i].half);
        if (d < bestD)
            bestD = d, best = int(i);
    }
    if (best < 0)
        return 0;
    const FuelSite& fs = sites[size_t(best)];
    const uint32_t id = m_construction->addGasStation(best, fs.centre, fs.half, fs.yaw);
    for (int guard = 0; guard < 8; ++guard) {
        const construction::Site* s = nullptr;
        for (const construction::Site& o : m_construction->sites())
            if (o.id == id)
                s = &o;
        if (!s || int(s->stage) >= stage || !m_construction->advance(id))
            break;
    }
    m_constructionQuiet = true;
    stepConstruction();
    m_constructionQuiet = false;
    return id;
}

void Simulation::stepConstruction()
{
    if (!m_construction)
        return;
    // New sites: once every couple of seconds, wrecks that have gone quiet.
    m_constructionScan -= kStep;
    if (m_constructionScan <= 0.0f) {
        m_constructionScan = 2.0f;
        std::vector<std::pair<uint64_t, float>> seen;
        for (const destruction::DestructionSystem::Ruin& r : m_destruction->ruins()) {
            if (!r.quiet || !r.damaged || m_construction->siteFor(r.id, false))
                continue;
            float since = m_time;
            for (const auto& q : m_ruinQuiet)
                if (q.first == r.id)
                    since = q.second;
            seen.push_back({r.id, since});
            // Quiet for half a minute: the dust has settled, the fire's out.
            if (m_time - since >= 30.0f)
                m_construction->addBuilding(r.id, r.lo, r.hi, r.baseY, r.topY, r.floors, r.house, r.standing >= 0.6f && r.charred < 0.5f);
        }
        // Fallen towers and stacks: once the heap has lain quiet as long.
        if (m_heroes)
            for (const destruction::HeroSite& h : m_heroes->sites()) {
                if (h.state != destruction::HeroSite::State::Down || m_construction->siteFor(h.id, false))
                    continue;
                float since = m_time;
                for (const auto& q : m_ruinQuiet)
                    if (q.first == h.id)
                        since = q.second;
                seen.push_back({h.id, since});
                if (m_time - since >= 30.0f)
                    m_construction->addHero(h.id, glm::vec2(h.base.x, h.base.z), h.base.y, destruction::heroRadius(h.kind),
                                            destruction::heroHeight(h.kind));
            }
        // Fallen bridge decks and El spans, the same way.
        if (m_spans)
            for (const destruction::Span& sp : m_spans->spans()) {
                if (sp.state != destruction::Span::State::Down || m_construction->siteFor(sp.id, false))
                    continue;
                float since = m_time;
                for (const auto& q : m_ruinQuiet)
                    if (q.first == sp.id)
                        since = q.second;
                seen.push_back({sp.id, since});
                if (m_time - since >= 30.0f)
                    m_construction->addSpan(sp.id, sp.lo, sp.hi, sp.deckDown ? sp.bed : 0.0f, sp.deckDown ? sp.deck : 7.2f, !sp.deckDown);
            }
        m_ruinQuiet = std::move(seen);
        if (m_fuel)
            for (const fuel::Station& st : m_fuel->stations())
                if (m_fuel->wrecked(st) && !m_construction->siteFor(uint64_t(st.site), true) && st.site >= 0 &&
                    st.site < int(m_world->fuelSites().size())) {
                    const FuelSite& fs = m_world->fuelSites()[size_t(st.site)];
                    m_construction->addGasStation(st.site, fs.centre, fs.half, fs.yaw);
                }
    }
    const glm::vec3 me = m_playerCar ? m_playerCar->current.position : m_player->feet();
    m_construction->keepCityBusy(me, m_body->clock());
    m_construction->step(m_body->clock());
    updateSiteCollision(me);
    if (m_destruction) {
        m_destruction->craters().step(m_body->clock(), me); // coned, plated, patched; grass back
        m_destruction->facades().upkeep(m_body->clock(), me); // boarded up, then rebuilt
        forwardChunkRebuilds();
    }

    using construction::SiteKind;
    using construction::Stage;
    for (const construction::ConstructionEvent& e : m_construction->takeEvents()) {
        const construction::Site* s = nullptr;
        for (const construction::Site& o : m_construction->sites())
            if (o.id == e.site)
                s = &o;
        const glm::vec2 c(e.position.x, e.position.z);
        const glm::vec2 half = s ? s->halfSize : glm::vec2(12.0f);
        switch (e.kind) {
        case SiteKind::Rebuild:
            if (e.stage == Stage::Cleared)
                m_destruction->removeRuin(e.building, false); // hauled away: a bare lot
            else if (e.stage == Stage::Finishing)
                m_destruction->removeRuin(e.building, true);  // up again (scaffolding still on it)
            break;
        case SiteKind::Repair:
            if (e.stage == Stage::Finishing)
                m_destruction->removeRuin(e.building, true);
            break;
        case SiteKind::NewBuild:
            if (e.stage < Stage::Finishing && !lotRemoved(e.building)) {
                setLotRemoved(e.building, true);
                rebuildChunksAround(c - half, c + half);
            } else if (e.stage >= Stage::Finishing && lotRemoved(e.building)) {
                setLotRemoved(e.building, false);
                rebuildChunksAround(c - half, c + half);
            }
            break;
        case SiteKind::GasStation:
            if (e.stage == Stage::Finishing) {
                m_fuel->restore(int(e.building)); // pumps, canopy and kiosk back
                m_fuel->setRebuildStage(int(e.building), int(Stage::Finishing));
            } else {
                m_fuel->setRebuildStage(int(e.building), e.stage == Stage::Done ? -1 : int(e.stage));
            }
            break;
        case SiteKind::Hero:
            if (e.stage == Stage::Cleared)
                m_heroes->clearRuin(e.building); // the heap hauled away
            else if (e.stage == Stage::Finishing)
                m_heroes->restore(e.building);   // standing again (scaffold still on one side)
            break;
        case SiteKind::Span:
            if (e.stage == Stage::Cleared)
                m_spans->clearRuin(e.building); // the wreck cut up and lifted out
            else if (e.stage == Stage::Finishing)
                m_spans->restore(e.building);   // the deck or the El carrying again
            break;
        default: break;
        }
        // Tell the player about their own wrecks, if they're about.
        const bool theirs = e.kind == SiteKind::Rebuild || e.kind == SiteKind::Repair || e.kind == SiteKind::GasStation || e.kind == SiteKind::Hero ||
                            e.kind == SiteKind::Span;
        const float near = e.kind == SiteKind::Hero || e.kind == SiteKind::Span ? 600.0f : 250.0f;
        if (theirs && !m_constructionQuiet && glm::distance(glm::vec2(me.x, me.z), c) < near) {
            std::string heroName;
            if (e.kind == SiteKind::Hero)
                if (const destruction::HeroSite* h = m_heroes->site(e.building))
                    heroName = destruction::heroName(h->kind);
            if (e.kind == SiteKind::Span)
                heroName = s && s->house ? "El" : "bridge";
            const char* what = e.kind == SiteKind::GasStation ? "gas station" : e.kind == SiteKind::Hero || e.kind == SiteKind::Span ? heroName.c_str() : "building";
            if (e.stage == Stage::Debris)
                m_messages.push_back(std::string("A wrecking crew is coming for what's left of the ") + what + ".");
            else if (e.stage == Stage::Fenced && e.kind == SiteKind::Repair)
                m_messages.push_back("The damaged building is fenced off for repairs.");
            else if (e.stage == Stage::Done)
                m_messages.push_back(std::string("The ") + what +
                                     (e.kind == SiteKind::Hero ? " stands again." : e.kind == SiteKind::Span ? " is carrying again." : " is open again."));
        }
        m_constructionEvents.push_back(e);
    }
    forwardChunkRebuilds();
}

namespace {
glm::vec3 memorialSpot(const World& w, const glm::vec3& at, float& yaw);
}

void Simulation::noteCustomer(const glm::vec3& staffFeet)
{
    for (const auto& p : m_peds->people())
        if (p->stationed && p->resident && glm::length(p->post - staffFeet) < 2.5f) {
            memory::PersonMemory& m = m_memory->note(p->resident, memory::Deed::Bought, m_body->clock(), {p->position.x, p->position.z});
            p->playerMood = p->moodSynced = m.attitude;
            return;
        }
}

void Simulation::stepMemory()
{
    // Four times a second: who of the residents round Teo sees him, what he's done to them,
    // and those who know him reacting when they do.
    m_memoryTick -= kStep;
    if (m_memoryTick > 0.0f)
        return;
    m_memoryTick = 0.25f;
    const double now = m_body->clock();
    const glm::vec3 feet = m_playerCar ? m_playerCar->current.position : m_player->feet();
    const bool inCar = m_playerCar != nullptr;
    const uint32_t outfit = memory::outfitHash(describePlayer());
    const int stars = m_services->wanted().stars();
    for (const auto& pp : m_peds->people()) {
        Pedestrian& p = *pp;
        if (p.stationed && !p.resident && !p.memoryApplied && p.role == Pedestrian::Role::Civilian) {
            // Shop staff behind the counter: one of the people who work on this block (a clerk,
            // a cook, a bartender), so the corner store's clerk is the same person every day.
            p.memoryApplied = true; // (looked for once)
            const int bx = m_world->blockX(p.post.x), bz = m_world->blockZ(p.post.z);
            const auto workers = m_life->census().workersOn(bx, bz);
            const uint64_t pick = uint64_t(std::llround(p.post.x * 4.0f)) * 73856093ull ^ uint64_t(std::llround(p.post.z * 4.0f)) * 19349663ull;
            for (int k = 0; k < std::min(workers.second, 24); ++k) {
                const life::ResidentId id = workers.first[(pick + uint64_t(k)) % uint64_t(workers.second)];
                const life::Resident who = m_life->census().resident(id);
                const life::Occupation job = who.job;
                // (not someone who's died, left, quit or moved on to another job since: someone new serves)
                if (who.gone || who.workBx != bx || who.workBz != bz)
                    continue;
                if (job == life::Occupation::Retail || job == life::Occupation::Food || job == life::Occupation::Bar) {
                    p.resident = id;
                    p.memoryApplied = false;
                    break;
                }
            }
        }
        if (!p.resident || p.hidden || p.role != Pedestrian::Role::Civilian)
            continue;
        memory::MemoryStore& mem = *m_memory;
        if (!p.memoryApplied) {
            // Just appeared: they bring what they remember of him with them.
            p.memoryApplied = true;
            const memory::PersonMemory* m = mem.find(p.resident);
            if (m && (m->meetings > 0 || m->outfit == outfit))
                p.playerMood = m->attitude * std::max(0.3f, m->recall(now)); // (heard of him: only if he looks the part)
            else if (!m) {
                // A stranger: what people round here say about him, if they say anything.
                const memory::DistrictStanding& d = m_reputation->at(m_life->census(), m_world->blockX(p.position.x), m_world->blockZ(p.position.z));
                if (d.fame > 0.15f)
                    p.playerMood = std::clamp(d.standing * d.fame * 0.5f, -0.4f, 0.4f);
            }
            p.moodSynced = p.playerMood;
        }
        const glm::vec2 at{p.position.x, p.position.z};
        // What he did to them (Shocks.cpp moves playerMood when he talks to them).
        if (std::abs(p.playerMood - p.moodSynced) > 0.01f) {
            const memory::Deed d = p.playerMood > p.moodSynced ? memory::Deed::Greeted : memory::Deed::Needled;
            memory::PersonMemory& m = mem.note(p.resident, d, now, at);
            m.attitude = std::clamp(p.playerMood, -1.0f, 1.0f);
            p.moodSynced = p.playerMood;
        }
        if (p.hurtByPlayer && !p.hurtNoted) {
            p.hurtNoted = true;
            mem.note(p.resident, memory::Deed::Hurt, now, at);
            if (!p.wounds.dead) // (a death reaches them below, harder)
                memory::spreadHarm(mem, m_life->census(), p.resident, false, now, at, outfit);
        }
        // Living city L12: whoever killed them, a resident who dies stays dead (a funeral follows).
        if (p.wounds.dead && !m_life->changes().dead(p.resident))
            m_life->changes().died(p.resident, now);
        if (p.hurtByPlayer && p.wounds.dead && !p.deathNoted) {
            // Killed: their family will hear what happened, and what the man who did it was wearing.
            p.deathNoted = true;
            // The case it belongs to (the shooting or fight just called in near here) is a homicide now.
            for (const investigation::CaseFile* c : m_cases->openCases())
                if (now - c->opened < 1.0 && glm::length(c->where - at) < 80.0f)
                    if (investigation::CaseFile* w = m_cases->byId(c->id)) {
                        w->kind = investigation::CrimeKind::Homicide;
                        w->what = "a person killed: " + w->what;
                        w->lastLead = now;
                        break;
                    }
            // Everyone close to them hears: family and close friends take it personally.
            memory::spreadHarm(mem, m_life->census(), p.resident, true, now, at, outfit);
            // Some of the family can't bear to stay (the timid, the frightened): they leave town
            // within a fortnight. The bold stay, and some of them want him to pay.
            for (const memory::Tie& t : memory::tiesOf(m_life->census(), p.resident))
                if ((t.kind == memory::TieKind::Household || t.kind == memory::TieKind::Kin) &&
                    memory::nerveOf(m_life->census(), t.id) < 0.3f && (t.id * 2654435761u >> 28) < 9u)
                    m_life->changes().leaveTown(t.id, now + 48.0 + double((t.id * 40503u) % 288u));
            // A memorial where they fell, facing the street.
            const life::Resident who = m_life->census().resident(p.resident);
            if (who.id != life::kNobody)
            {
                float yaw = p.yaw;
                const glm::vec3 spot = memorialSpot(*m_world, p.position, yaw);
                m_memorials->add(p.resident, who.first + " " + who.last, spot, yaw, now);
            }
        }
        // A crime they saw: his, if he's wanted now and was right there.
        if (p.witnessedCrime && p.witnessed && p.crimeNoted != p.witnessed && stars > 0 &&
            glm::length(glm::vec2(p.witnessedWhere.x - feet.x, p.witnessedWhere.z - feet.z)) < 30.0f) {
            p.crimeNoted = p.witnessed;
            const memory::Deed d = p.witnessedKind == Disturbance::Kind::Gunshot && stars >= 2 ? memory::Deed::SawKilling : memory::Deed::SawCrime;
            mem.note(p.resident, d, now, at, p.witnessed);
        }
        // Seeing him: near enough to make out his face, and looking his way (or right beside him).
        const glm::vec3 to = feet - p.position;
        const float d = glm::length(glm::vec2(to.x, to.z));
        const glm::vec2 facing{std::sin(p.yaw), std::cos(p.yaw)};
        const bool looking = d < 3.5f || (d > 0.01f && glm::dot(facing, glm::vec2(to.x, to.z) / d) > -0.1f);
        if (d > (inCar ? 8.0f : 14.0f) || !looking)
            continue;
        const float before = mem.recognition(p.resident, now, outfit);
        memory::PersonMemory& m = mem.saw(p.resident, now, at, outfit, p.id);
        // Seen often enough, and on good terms, they've got his name by now (the clerk who rings
        // him up most days, the neighbour he says hello to).
        if (!m.knowsName && m.meetings >= 10 && m.attitude > 0.2f)
            m.knowsName = true;
        // A grudge: someone he hurt, robbed or shamed, or whose family he took, who isn't afraid of
        // him, comes at him when they know him again. Personal only.
        if (!p.confronted && !inCar && d < 9.0f && before >= 0.5f && p.state != Pedestrian::State::Fighting &&
            !(p.wounds.hurt() || p.wounds.dead) && m.fear < 0.45f && !m_dice->playerIn()) {
            const fight::Temper t = m_fight->temper(p);
            const bool kin = m.has(memory::Deed::KinKilled);
            if (m.grudge || kin || (m.attitude < -0.6f && (t == fight::Temper::Hothead || t == fight::Temper::Trained)) ||
                (m.attitude < -0.85f && t == fight::Temper::Average)) {
                p.confronted = true;
                p.acknowledged = true;
                m.grudge = true;
                const uint64_t h = (uint64_t(p.resident) * 0x9E3779B97F4A7C15ull) ^ uint64_t(now * 4.0);
                static const char* const kKin[] = {"You! You killed my family!", "It was you. I know it was you!", "That's him. That's the one!"};
                static const char* const kHurt[] = {"Hey! Remember me?", "You think I forgot?", "You and me, right now.", "Not so tough now, huh?"};
                m_peds->acknowledge(p, feet, false, kin ? kKin[h % 3] : kHurt[h % 4]);
                if (t != fight::Temper::Coward || kin)
                    m_fight->engage(p, 0, true, true);
                continue;
            }
        }
        // Someone who knows him (three meetings or more, and still remembers) lets it show, once a meeting.
        if (p.acknowledged || inCar || d > 9.0f || m.meetings < 3 || before < 0.55f)
            continue;
        if (m.fear > 0.5f) {
            p.acknowledged = true; // (frightened of him: they look away and hurry on, Shocks handles the fleeing)
            continue;
        }
        const uint64_t h = (uint64_t(p.resident) * 0x9E3779B97F4A7C15ull) ^ uint64_t(now * 4.0);
        if (m.attitude > 0.12f || (m.meetings >= 6 && m.attitude > -0.1f)) {
            static const char* const kKnows[] = {"Hey, Teo!", "Teo! How you doing?", "Hey, Teo."};
            static const char* const kFace[] = {"Hey, man.", "Morning!", "How's it going?", "Hey again."};
            const std::string line = m.knowsName ? kKnows[h % 3] : kFace[h % 4];
            m_peds->acknowledge(p, feet, true, (h >> 8) % 3 == 0 ? std::string() : line);
        } else if (m.attitude < -0.3f) {
            // Shunned or threatened: what they'd like to do about him decides what they say.
            const memory::RevengeStage st =
                memory::revengeStage(memory::revengeResolve(m, memory::nerveOf(m_life->census(), p.resident), now));
            static const char* const kCold[] = {"You again.", "Keep walking.", "Oh, great.", ""};
            static const char* const kThreat[] = {"You've got some nerve showing your face here.", "Watch yourself. People know what you did.",
                                                  "One day, man. One day.", "I see you. I always see you."};
            if (st >= memory::RevengeStage::Threaten)
                m_peds->acknowledge(p, feet, false, kThreat[(h >> 4) % 4]);
            else
                m_peds->acknowledge(p, feet, false, kCold[(h >> 4) % 4]);
        } else {
            p.acknowledged = true; // they know the face; a glance, nothing more
            p.lookPoint = feet + glm::vec3(0.0f, 1.6f, 0.0f);
            p.lookWant = 1.5f;
        }
    }
    // Word gets round: once a game hour, and his standing district by district every half minute.
    if (m_lastGossip < 0.0 || now - m_lastGossip >= 1.0) {
        m_lastGossip = now;
        memory::gossip(*m_memory, m_life->census(), now, uint64_t(now * 7.0));
    }
    m_reputationTick -= 0.25f;
    if (m_reputationTick <= 0.0f) {
        m_reputationTick = 30.0f;
        m_reputation->rebuild(*m_memory, m_life->census(), now);
    }
    m_forgetTick -= 0.25f;
    if (m_forgetTick <= 0.0f) {
        m_forgetTick = 60.0f;
        m_memory->forget(now);
    }
}


namespace {

investigation::CrimeKind crimeOf(const PoliceCall& c)
{
    using K = investigation::CrimeKind;
    const auto has = [&](const char* w) { return c.what.find(w) != std::string::npos; };
    if (has("body") || has("dead") || has("kill"))
        return K::Homicide;
    if (has("rob") || has("hold-up") || has("vault"))
        return K::Robbery;
    if (c.kind == Disturbance::Kind::Carjacking || has("carjack") || has("stolen"))
        return K::CarTheft;
    if (c.kind == Disturbance::Kind::Gunshot || has("shot"))
        return K::Shooting;
    if (has("beaten") || has("attack") || has("fight") || has("thrown") || has("punch") || c.kind == Disturbance::Kind::WeaponShown)
        return K::Assault;
    if (has("fire") || has("explosion") || has("smash") || has("window"))
        return K::Vandalism;
    return K::Other;
}

} // namespace

void Simulation::stepInvestigation()
{
    // Once a second: new crimes he's behind open case files, with what the scene gives up
    // (a camera on the block, casings, the car he left in); witnesses who remember him give
    // statements while the case is hot; and once a game hour the detectives work them.
    m_caseTick -= kStep;
    if (m_caseTick > 0.0f)
        return;
    m_caseTick = 1.0f;
    const double now = m_body->clock();
    const glm::vec3 feet = m_playerCar ? m_playerCar->current.position : m_player->feet();
    const life::Census& census = m_life->census();
    if (m_caseCursor > m_policeLog.size())
        m_caseCursor = 0; // (the log was cleared)
    for (; m_caseCursor < m_policeLog.size(); ++m_caseCursor) {
        const PoliceCall& call = m_policeLog[m_caseCursor];
        if (!call.crime)
            continue;
        const auto it = m_incidentDescriptions.find(call.incident);
        const bool his = it != m_incidentDescriptions.end() ||
                         glm::length(glm::vec2(call.position.x - feet.x, call.position.z - feet.z)) < 45.0f;
        if (!his)
            continue;
        const SuspectDescription seen = it != m_incidentDescriptions.end() ? it->second : describePlayer();
        const uint32_t outfit = memory::outfitHash(seen);
        const glm::vec2 at{call.position.x, call.position.z};
        const int bx = m_world->blockX(call.position.x), bz = m_world->blockZ(call.position.z);
        const bool inCity = census.inside(bx, bz);
        const int district = inCity ? census.block(bx, bz).district : -1;
        investigation::CaseFile& c = m_cases->open(call.incident, crimeOf(call), call.what, at, district, now, outfit);
        // A camera on the block: a pole camera or a shop's, footage the detectives have to go
        // and ask for. Dark hours and a car window make for a poor still.
        const int kind = inCity ? int(census.block(bx, bz).kind) : int(PopDistrict::Country);
        if (investigation::blockHasCamera(bx, bz, kind) || call.what.find("security camera") != std::string::npos) {
            investigation::Evidence e;
            e.kind = investigation::EvidenceKind::Camera;
            e.when = now;
            const bool dark = m_hourOfDay < 6.5f || m_hourOfDay > 19.5f;
            e.quality = (dark ? 0.4f : 0.75f) * (m_playerCar ? 0.6f : 1.0f);
            e.source = uint32_t(bx + 512) << 16 | uint32_t(bz + 512);
            e.outfit = outfit;
            e.pulled = call.what.find("security camera") != std::string::npos; // (the alarm company already sent it)
            e.note = m_playerCar ? "a camera on the block: him at the wheel" : "a camera on the block";
            m_cases->add(c, e);
        }
        const combat::WeaponId gun = m_combat->current();
        if (call.kind == Disturbance::Kind::Gunshot && combat::isFirearm(gun)) {
            investigation::Evidence e;
            e.kind = investigation::EvidenceKind::Casing;
            e.when = now;
            e.quality = 0.5f;
            e.source = uint32_t(gun) + 1;
            e.note = std::string("casings from a ") + combat::weaponInfo(gun).name;
            m_cases->add(c, e);
        }
        if (m_playerCar && call.saw) {
            // Somebody got some of the plate as he drove off.
            const uint64_t h = uint64_t(call.incident) * 0x9E3779B97F4A7C15ull;
            investigation::Evidence e;
            e.kind = investigation::EvidenceKind::Plate;
            e.when = now;
            e.quality = 0.25f + float((h >> 40) % 50) / 100.0f;
            e.source = call.incident;
            e.note = e.quality > 0.55f ? "the whole plate" : "part of the plate";
            m_cases->add(c, e);
        }
    }

    // Statements: residents who saw it, or who it happened to, and remember him.
    for (const investigation::CaseFile* cf : m_cases->openCases()) {
        if (now - cf->opened > investigation::Cases::kHotHours)
            continue;
        investigation::CaseFile& c = *m_cases->byId(cf->id);
        for (const auto& [id, m] : m_memory->all()) {
            const memory::Impression* saw = nullptr;
            for (const memory::Impression& d : m.deeds) {
                const bool same = d.incident && d.incident == c.incident;
                const bool there = (d.deed == memory::Deed::Hurt || d.deed == memory::Deed::Robbed || d.deed == memory::Deed::Threatened ||
                                    d.deed == memory::Deed::SawCrime || d.deed == memory::Deed::SawKilling) &&
                                   std::abs(d.when - c.opened) < 0.25 && glm::length(d.where - c.where) < 60.0f;
                if (same || there)
                    saw = &d;
            }
            if (!saw)
                continue;
            // Some won't talk: friends of his, and the frightened (fewer the closer it came to them).
            const uint64_t h = (uint64_t(id) << 20 ^ c.incident) * 0xBF58476D1CE4E5B9ull;
            const float roll = float((h >> 40) & 0xFFFF) / 65535.0f;
            float talks = 0.75f;
            if (m.attitude > 0.4f)
                talks = 0.25f;
            talks *= 1.0f - 0.5f * std::clamp(m.fear - 0.5f, 0.0f, 1.0f);
            if (saw->deed == memory::Deed::Hurt || saw->deed == memory::Deed::Robbed)
                talks = std::max(talks, 0.8f); // victims nearly always do
            if (roll > talks)
                continue;
            investigation::Evidence e;
            e.kind = investigation::EvidenceKind::Statement;
            e.when = now;
            e.quality = std::clamp(0.25f + 0.08f * float(std::min<int>(m.meetings, 6)) +
                                       (saw->deed == memory::Deed::Hurt || saw->deed == memory::Deed::Robbed ? 0.2f : 0.0f) +
                                       (saw->deed == memory::Deed::SawKilling ? 0.1f : 0.0f),
                                   0.0f, 1.0f);
            e.source = id;
            e.outfit = m.outfit;
            e.named = m.knowsName;
            e.note = std::string(e.named ? "a witness who knows him by name: " : "a witness statement: ") + memory::deedName(saw->deed);
            m_cases->add(c, e);
        }
    }

    stepScenes(feet);

    // The detectives' day.
    const double hour = std::floor(now);
    if (hour == m_caseHour)
        return;
    m_caseHour = hour;
    const investigation::Cases::Step step = m_cases->work(now);
    for (uint32_t id : step.sketched)
        if (const investigation::CaseFile* c = m_cases->byId(id))
            m_messages.push_back("On the news: police release a sketch (" + std::string(investigation::crimeName(c->kind)) + ")");
    for (uint32_t id : step.named)
        if (const investigation::CaseFile* c = m_cases->byId(id))
            m_messages.push_back("On the news: police name Teo Marisol (" + std::string(investigation::crimeName(c->kind)) + ")");
    for (uint32_t id : step.warrants)
        if (const investigation::CaseFile* c = m_cases->byId(id)) {
            m_services->record().addWarrant(investigation::crimeName(c->kind));
            m_messages.push_back("A warrant is out for Teo (" + std::string(investigation::crimeName(c->kind)) + ")");
        }
}

int Simulation::reportSighting(const glm::vec3& where, const std::string& source)
{
    return m_cases->reportSighting(glm::vec2(where.x, where.z), m_body->clock(), memory::outfitHash(describePlayer()), source);
}

const std::vector<investigation::CrimeScene>& Simulation::crimeScenes() const { return *m_scenes; }

void Simulation::stepScenes(const glm::vec3& feet)
{
    // Once a second (from stepInvestigation).
    const int stars = m_services->wanted().stars();
    // Scenes that are done: the detectives gone, the tape taken down.
    for (size_t i = 0; i < m_scenes->size();) {
        investigation::CrimeScene& sc = (*m_scenes)[i];
        bool working = false;
        for (const auto& u : m_services->units())
            if (u->id == sc.unit && u->detective)
                working = u->phase != ServiceUnit::Phase::Returning;
        if (working)
            sc.until = std::max(sc.until, m_time + 60.0f);
        if (m_time > sc.until)
            m_scenes->erase(m_scenes->begin() + std::ptrdiff_t(i));
        else
            ++i;
    }
    // A fresh case: once it's gone quiet (no manhunt on), the scene is taped off and two
    // detectives come out to it, if it's near enough to matter (out of sight it all happens
    // on paper: stepInvestigation's statements).
    const double now = m_body->clock();
    for (const investigation::CaseFile* c : m_cases->openCases()) {
        const bool serious = c->kind == investigation::CrimeKind::Homicide || c->kind == investigation::CrimeKind::Shooting ||
                             c->kind == investigation::CrimeKind::Robbery || c->kind == investigation::CrimeKind::Assault;
        if (!serious || now - c->opened > 3.0 || std::find(m_scened.begin(), m_scened.end(), c->id) != m_scened.end())
            continue;
        const float away = glm::length(c->where - glm::vec2(feet.x, feet.z));
        if (stars > 0 || away > 450.0f || m_scenes->size() >= 3)
            continue;
        // Detectives come out a while after the patrol: a quarter of a game hour.
        if (now - c->opened < 0.25)
            continue;
        m_scened.push_back(c->id);
        investigation::CrimeScene sc;
        sc.caseId = c->id;
        const auto it = std::find_if(m_policeLog.begin(), m_policeLog.end(), [&](const PoliceCall& p) { return p.incident == c->incident; });
        const float y = it != m_policeLog.end() ? it->position.y : m_world->groundHeight(c->where);
        sc.centre = {c->where.x, y, c->where.y};
        sc.since = m_time;
        sc.until = m_time + 360.0f; // (three game hours, if nobody comes to work it)
        // The tape: tied off round the scene at about 9 m (more for a killing), shorter where a
        // wall or a pole is in the way (it's tied to that instead).
        const float r = c->kind == investigation::CrimeKind::Homicide ? 12.0f : 9.0f;
        const int n = 8;
        const float turn = float(c->id % 7) * 0.4f;
        for (int k = 0; k < n; ++k) {
            const float a = turn + float(k) * 2.0f * glm::pi<float>() / float(n);
            const glm::vec3 dir{std::cos(a), 0.0f, std::sin(a)};
            const glm::vec3 from = sc.centre + glm::vec3(0.0f, 1.0f, 0.0f);
            glm::vec3 to = from + dir * r;
            const auto hit = m_physics->castRay(from, to);
            if (hit.hit)
                to = hit.point - dir * 0.3f;
            const auto down = m_physics->castRay(to + glm::vec3(0.0f, 1.5f, 0.0f), to - glm::vec3(0.0f, 4.0f, 0.0f));
            sc.posts.push_back(down.hit ? down.point : to - glm::vec3(0.0f, 1.0f, 0.0f));
        }
        // Evidence tents: where the casings landed (a few metres right of where he stood), and
        // by anyone left lying there.
        if (c->weapon) {
            const int casings = 2 + int(c->id % 4);
            for (int k = 0; k < casings; ++k) {
                const float a = float((c->id * 37u + uint32_t(k) * 101u) % 628u) / 100.0f;
                const float d = 0.6f + float((c->id * 13u + uint32_t(k) * 7u) % 25u) / 10.0f;
                glm::vec3 at = sc.centre + glm::vec3(std::cos(a) * d, 0.0f, std::sin(a) * d);
                const auto down = m_physics->castRay(at + glm::vec3(0.0f, 1.5f, 0.0f), at - glm::vec3(0.0f, 3.0f, 0.0f));
                if (down.hit)
                    at = down.point;
                sc.markers.push_back(at);
            }
        }
        for (const auto& pp : m_peds->people())
            if (!pp->hidden && (pp->wounds.dead || pp->state == Pedestrian::State::Down) && glm::length(pp->position - sc.centre) < r)
                sc.markers.push_back(pp->position + glm::vec3(0.5f, 0.0f, 0.3f));
        if (ServiceUnit* u = m_services->sendDetectives(*m_world, sc.centre, std::string("detectives: ") + investigation::crimeName(c->kind), m_time))
            sc.unit = u->id;
        m_scenes->push_back(std::move(sc));
        if (away < 200.0f)
            m_messages.push_back("Police tape goes up where the " + std::string(investigation::crimeName(c->kind)) + " was");
    }

    // An officer who's seen the sketch, or knows his name, looking twice at him.
    float sketch = 0.0f;
    bool outfitMatch = false;
    const uint32_t outfit = memory::outfitHash(describePlayer());
    for (const investigation::CaseFile* c : m_cases->openCases()) {
        if (c->heat(now) == investigation::Heat::Cold || (!c->sketched && !c->named))
            continue;
        sketch = std::max(sketch, c->named ? 0.9f : c->sketchQuality());
        outfitMatch |= c->outfit == outfit;
    }
    if (sketch > 0.0f && stars == 0) {
        for (const auto& pp : m_peds->people()) {
            const Pedestrian& p = *pp;
            if (p.hidden || p.role != Pedestrian::Role::Officer || p.wounds.dead)
                continue;
            const glm::vec3 to = feet - p.position;
            const float d = glm::length(glm::vec2(to.x, to.z));
            if (d > (m_playerCar ? 9.0f : 18.0f) || d < 0.01f)
                continue;
            const glm::vec2 facing{std::sin(p.yaw), std::cos(p.yaw)};
            if (glm::dot(facing, glm::vec2(to.x, to.z) / d) < 0.3f)
                continue;
            if (std::find(m_sketchSpotted.begin(), m_sketchSpotted.end(), p.id) != m_sketchSpotted.end())
                continue;
            // Each officer gets one good look (a second or so); closer and in the same clothes is likelier.
            m_sketchSpotted.push_back(p.id);
            if (m_sketchSpotted.size() > 64)
                m_sketchSpotted.erase(m_sketchSpotted.begin());
            const float chance = sketch * (outfitMatch ? 0.6f : 0.3f) * (1.0f - d / 24.0f);
            const uint64_t h = (uint64_t(p.id) * 0x9E3779B97F4A7C15ull) ^ uint64_t(now * 60.0);
            if (float((h >> 40) & 0xFFFF) / 65535.0f < chance) {
                m_messages.push_back("An officer recognises you from the sketch");
                m_services->wanted().crime(2, feet, m_time, describePlayer(), true);
                break;
            }
        }
    }

    // A warrant: detectives wait outside one of his places (once a game day), and serve it when
    // he turns up.
    if (m_cases->warrant() && stars == 0 && !homeDoors.empty()) {
        const ServiceUnit* stake = nullptr;
        for (const auto& u : m_services->units())
            if (u->id == m_stakeout && u->detective && u->phase != ServiceUnit::Phase::Returning)
                stake = u.get();
        if (!stake && m_time - m_stakeoutAt > 24.0f * 120.0f) {
            const glm::vec3* best = nullptr;
            for (const glm::vec3& door : homeDoors)
                if (glm::length(door - feet) < 300.0f && (!best || glm::length(door - feet) < glm::length(*best - feet)))
                    best = &door;
            if (best)
                if (ServiceUnit* u = m_services->sendDetectives(*m_world, *best, "detectives: serving a warrant", m_time, 900.0f)) {
                    m_stakeout = u->id;
                    m_stakeoutAt = m_time;
                }
        } else if (stake && stake->crewOut) {
            for (uint32_t id : stake->crew)
                if (const Pedestrian* p = m_peds->find(id))
                    if (!p->hidden && glm::length(p->position - feet) < 16.0f) {
                        m_messages.push_back("Detectives at your door: \"Teo Marisol? We have a warrant.\"");
                        m_services->wanted().crime(2, feet, m_time, describePlayer(), true);
                        m_stakeout = 0;
                        break;
                    }
        }
    }
}

uint32_t Simulation::stageCrimeScene(const glm::vec3& at)
{
    const uint32_t incident = newIncident();
    PoliceCall call;
    call.incident = incident;
    call.time = m_time;
    call.position = at;
    call.what = "shots fired";
    call.kind = Disturbance::Kind::Gunshot;
    m_policeLog.push_back(call);
    m_caseCursor = m_policeLog.size(); // (opened here, not by the log)
    const double now = m_body->clock();
    investigation::CaseFile& c = m_cases->open(incident, investigation::CrimeKind::Shooting, call.what, glm::vec2(at.x, at.z), -1, now - 0.3,
                                               memory::outfitHash(describePlayer()));
    investigation::Evidence e;
    e.kind = investigation::EvidenceKind::Casing;
    e.when = now;
    e.source = uint32_t(combat::WeaponId::Pistol) + 1;
    e.note = "casings";
    m_cases->add(c, e);
    m_caseTick = 0.0f;
    redline::log::info("Crime scene staged at " + std::to_string(at.x) + " " + std::to_string(at.y) + " " + std::to_string(at.z));
    return c.id;
}

// --- Winter S5: lake ice -----------------------------------------------------

bool Simulation::onLakeIce(const glm::vec3& p, float above) const
{
    if (!m_ice->solidAt({p.x, p.z}))
        return false;
    const float top = m_ice->topAt({p.x, p.z});
    return p.y > top - 0.25f && p.y < top + above;
}

void Simulation::updateIceCollision(bool force)
{
    // 64 m squares of ice within reach of the player (and their car), sampled
    // every metre, each a static mesh; rebuilt when the ice there changes.
    constexpr float kSquare = 64.0f, kReach = 48.0f;
    std::vector<glm::vec3> focus{m_player->feet()};
    if (m_playerCar)
        focus.push_back(m_playerCar->current.position);
    // The squares wanted, with how far each is from the nearest focus (0: one stands in it).
    std::unordered_map<uint64_t, float> wanted;
    for (const glm::vec3& f : focus)
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx) {
                const glm::vec2 p = glm::vec2(f.x, f.z) + glm::vec2(float(dx), float(dz)) * kReach;
                const int x = int(std::floor(p.x / kSquare)), z = int(std::floor(p.y / kSquare));
                const uint64_t key = (uint64_t(uint32_t(x + 0x8000)) << 32) | uint64_t(uint32_t(z + 0x8000));
                const glm::vec2 lo(float(x) * kSquare, float(z) * kSquare);
                const float d = glm::length(glm::clamp(glm::vec2(f.x, f.z), lo, lo + glm::vec2(kSquare)) - glm::vec2(f.x, f.z));
                auto it = wanted.find(key);
                wanted[key] = it == wanted.end() ? d : std::min(it->second, d);
            }
    for (auto it = m_iceBodies.begin(); it != m_iceBodies.end();) {
        if (!wanted.count(it->first)) {
            if (!it->second.body.IsInvalid())
                m_physics->removeAndDestroy(it->second.body);
            it = m_iceBodies.erase(it);
        } else {
            ++it;
        }
    }
    std::vector<std::pair<float, uint64_t>> order;
    for (const auto& [key, d] : wanted)
        order.push_back({d, key});
    std::sort(order.begin(), order.end());
    int budget = force ? 16 : 1; // one more square a check (a ~4 ms build) unless the ice just broke
    for (const auto& [dist, key] : order) {
        const int x = int(uint32_t(key >> 32)) - 0x8000, z = int(uint32_t(key & 0xffffffffu)) - 0x8000;
        const glm::vec2 origin(float(x) * kSquare, float(z) * kSquare);
        auto it = m_iceBodies.find(key);
        if (it != m_iceBodies.end() && it->second.version >= m_ice->stampIn(origin, origin + glm::vec2(kSquare)))
            continue;
        // The square someone stands in is always brought up to date; the rest a few at a time.
        if (it != m_iceBodies.end() && dist > 0.0f && budget <= 0)
            continue;
        --budget;
        weather::IceChunkMesh mesh;
        weather::buildIceChunk(*m_ice, origin, kSquare, 1.0f, false, true, mesh);
        if (it != m_iceBodies.end()) {
            it->second.version = m_ice->version();
            if (it->second.signature == mesh.signature)
                continue;
            if (!it->second.body.IsInvalid())
                m_physics->removeAndDestroy(it->second.body);
            m_iceBodies.erase(it);
        }
        IceBody body;
        body.version = m_ice->version();
        body.signature = mesh.signature;
        if (mesh.topIndices >= 3) {
            JPH::VertexList vertices;
            vertices.reserve(mesh.data.vertices.size());
            for (const redline::Vertex& v : mesh.data.vertices)
                vertices.push_back(JPH::Float3(v.position.x, v.position.y, v.position.z));
            JPH::IndexedTriangleList triangles;
            for (size_t i = 0; i + 2 < mesh.topIndices; i += 3)
                triangles.push_back(JPH::IndexedTriangle(mesh.data.indices[i], mesh.data.indices[i + 1], mesh.data.indices[i + 2], 0));
            JPH::Ref<JPH::MeshShapeSettings> settings = new JPH::MeshShapeSettings(std::move(vertices), std::move(triangles));
            JPH::ShapeSettings::ShapeResult result = settings->Create();
            if (!result.HasError())
                body.body = m_physics->addStatic(result.Get().GetPtr(), glm::vec3(origin.x, 0.0f, origin.y));
        }
        m_iceBodies[key] = body; // (no ice there: an invalid body, remembered so it isn't rebuilt every check)
    }
}

void Simulation::stepIce(const SimInput& input)
{
    const uint32_t before = m_ice->version();
    m_iceTimer -= kStep;
    m_iceTalk = std::max(m_iceTalk - kStep, 0.0f);
    bool broke = false;
    // What stands on the ice, and whether it holds.
    using S = Player::State;
    if (!m_playerCar && !m_playerBoat && m_player->state() == S::OnFoot) {
        const glm::vec3 f = m_player->feet();
        if (onLakeIce(f)) {
            const glm::vec3 v = m_player->velocity();
            const float moving = glm::length(glm::vec2(v.x, v.z));
            const float kg = 80.0f * (moving > 3.5f ? 1.35f : 1.0f); // a running stride stamps down
            const weather::LakeIce::Load load = m_ice->bear(1, {f.x, f.z}, kg, 0.3f, kStep);
            if (load.breaks) {
                broke = true;
                m_messages.push_back("The ice gave way!");
            } else if (load.cracking && m_iceTalk <= 0.0f) {
                m_messages.push_back(load.stress > 0.85f ? "The ice is cracking all round you. Get off it!" : "The ice creaks and cracks under you...");
                m_iceTalk = 6.0f;
            }
            // Bare ice is slick underfoot; snow on it gives the boots some grip.
            const weather::IceHere here = m_ice->at({f.x, f.z});
            const float bare = weather::iceFriction(m_weather->temperatureAt(f)) * (1.0f - 0.3f * here.rot);
            m_player->footGrip = glm::mix(bare + 0.05f, 0.45f, std::clamp(here.snow / 0.03f, 0.0f, 1.0f));
        } else {
            m_player->footGrip = 1.0f;
        }
    } else {
        m_player->footGrip = 1.0f;
    }
    for (const auto& c : m_cars->cars()) {
        if (!c->vehicle)
            continue;
        int onIce = 0;
        for (const redline::physics::WheelState& ws : c->wheels)
            if (ws.onGround && onLakeIce(ws.contactPoint))
                ++onIce;
        if (onIce < 2)
            continue;
        const glm::vec3 at = c->current.position;
        const float mass = c->vehicle->settings().mass * float(onIce) / 4.0f;
        const weather::LakeIce::Load load = m_ice->bear(1000u + c->id, {at.x, at.z}, mass, 1.6f, kStep);
        if (load.breaks) {
            broke = true;
            if (c.get() == m_playerCar)
                m_messages.push_back("The ice broke under the car!");
        } else if (load.cracking && c.get() == m_playerCar && m_iceTalk <= 0.0f) {
            m_messages.push_back("The ice is groaning under the car's weight...");
            m_iceTalk = 6.0f;
        }
    }
    if (broke || m_iceTimer <= 0.0f || m_ice->version() != before) {
        updateIceCollision(broke);
        m_iceTimer = 0.25f;
    }
    // The warning signs follow the ice along the shore (rechecked now and then).
    m_iceSignsTimer -= kStep;
    if (m_ice->version() != m_iceSignsVersion && m_iceSignsTimer <= 0.0f) {
        m_iceSignsVersion = m_ice->version();
        m_iceSignsTimer = 20.0f;
        const World* w = m_world.get();
        m_iceSigns = m_ice->shoreSigns([this, w](glm::vec2 p) { return groundKindAt(p) != 0 && !w->roads().onCorridor(p, 3.0f); },
                                       [w](glm::vec2 p) { return w->groundHeight(p); });
    }

    // In the water: how cold it is, and the holes in the ice.
    if (m_player->swimming()) {
        const glm::vec3 chest = m_player->swimmer().chest;
        const float tw = m_ice->waterTemperature({chest.x, chest.z});
        if (tw < 12.0f) {
            // Cold shock (the first minute's gasping), then the cold takes the
            // strength from the arms over the next ten (the "1-10-1" of cold water).
            m_coldWater += kStep;
            const float cold = std::clamp((12.0f - tw) / 12.0f, 0.0f, 1.0f);
            if (!m_toldCold && cold > 0.5f) {
                m_messages.push_back("The cold water knocks the breath out of you. Get out, fast!");
                m_toldCold = true;
            }
            changeHealth(-kStep * cold * (m_coldWater < 60.0f ? 0.45f : 0.3f));
            water::Swimmer& sw = m_player->swimmer();
            sw.stamina = std::max(sw.stamina - kStep * cold / 300.0f, 0.0f);
        }
        // A swimmer in an ice hole can't swim off under the ice: the edge is all round.
        const auto& holes = m_ice->holes();
        int inHole = -1;
        float best = 1e9f;
        for (size_t i = 0; i < holes.size(); ++i) {
            const float d = glm::distance(holes[i].pos, glm::vec2(chest.x, chest.z));
            if (d < holes[i].radius + 1.5f && d < best) {
                best = d;
                inHole = int(i);
            }
        }
        float rimIce = 0.0f; // the ice round the hole (open water once it's all gone)
        if (inHole >= 0)
            for (int k = 0; k < 6; ++k) {
                const float a = float(k) * 1.047f;
                rimIce = std::max(rimIce, m_ice->thicknessAt(holes[size_t(inHole)].pos +
                                                             glm::vec2(std::cos(a), std::sin(a)) * (holes[size_t(inHole)].radius * 1.3f + 0.6f)));
            }
        if (inHole >= 0 && rimIce > 0.0f) {
            water::Swimmer& sw = m_player->swimmer();
            const weather::LakeIce::Hole& h = holes[size_t(inHole)];
            glm::vec2 off = glm::vec2(chest.x, chest.z) - h.pos;
            const float r = std::max(h.radius * 0.8f - 0.35f, 0.2f);
            const float d = glm::length(off);
            if (d > r) {
                off *= r / d;
                sw.chest.x = h.pos.x + off.x;
                sw.chest.z = h.pos.y + off.y;
                const glm::vec2 n = off / std::max(glm::length(off), 1e-3f);
                const float out = sw.velocity.x * n.x + sw.velocity.z * n.y;
                if (out > 0.0f) {
                    sw.velocity.x -= out * n.x;
                    sw.velocity.z -= out * n.y;
                }
            }
            // Hauling out: kick flat and roll onto the ice, toward where it's thickest.
            const glm::vec3 fwd(std::sin(sw.yaw), 0.0f, std::cos(sw.yaw));
            const glm::vec2 ahead = glm::vec2(chest.x, chest.z) + glm::vec2(fwd.x, fwd.z) * (h.radius * 0.5f + 1.0f);
            if (!sw.under && glm::length(input.move) > 0.5f && m_ice->solidAt(ahead)) {
                m_climbOut += kStep * (sw.stamina > 0.2f ? 1.0f : 0.4f);
                if (m_climbOut > 0.2f && m_climbOut < 0.2f + kStep * 1.5f)
                    m_messages.push_back("Kicking and hauling yourself up onto the ice...");
                if (m_climbOut >= 2.5f) {
                    m_climbOut = 0.0f;
                    const weather::IceHere edge = m_ice->at(ahead);
                    if (edge.capacity() < 90.0f) {
                        // Too thin at the edge: it breaks off under you again.
                        m_ice->breakAt(ahead, 1.0f);
                        updateIceCollision(true);
                        m_messages.push_back("The edge breaks off under you!");
                    } else {
                        updateIceCollision(true);
                        m_player->stopSwimming({ahead.x, m_ice->topAt(ahead) + 0.05f, ahead.y});
                        m_messages.push_back("You crawl out onto the ice. Spread your weight and get to shore.");
                        m_toldCold = false;
                    }
                }
            } else {
                m_climbOut = std::max(m_climbOut - kStep, 0.0f);
            }
        }
    } else {
        m_coldWater = std::max(m_coldWater - kStep * 0.2f, 0.0f);
        m_climbOut = 0.0f;
        if (m_coldWater <= 0.0f)
            m_toldCold = false;
    }
}

void Simulation::stepBodyCold()
{
    // Winter S6: the cold on Teo (weather/BodyCold.h).
    const glm::vec3 feet = m_player->feet();
    const weather::WeatherHere here = m_weather->at(feet);
    m_shelterCheck -= kStep;
    if (m_shelterCheck <= 0.0f) {
        // Indoors: a roof over him and walls on at least three sides.
        m_shelterCheck = 1.0f;
        const glm::vec3 head = feet + glm::vec3(0.0f, 1.6f, 0.0f);
        bool roof = m_physics->castRay(head, head + glm::vec3(0.0f, 30.0f, 0.0f)).hit;
        int walls = 0;
        if (roof)
            for (int k = 0; k < 4; ++k) {
                const float a = float(k) * 1.5708f + 0.3f;
                if (m_physics->castRay(head, head + glm::vec3(std::cos(a), 0.0f, std::sin(a)) * 10.0f).hit)
                    ++walls;
            }
        m_sheltered = roof && walls >= 3;
    }
    weather::ColdInput in;
    in.airC = here.temperature;
    in.windMs = glm::length(glm::vec2(here.wind.x, here.wind.z));
    in.rainMmh = m_sheltered ? 0.0f : here.rainRate;
    in.snowMmh = m_sheltered ? 0.0f : here.snowRate;
    in.sheltered = m_sheltered;
    in.inCar = m_playerCar != nullptr;
    in.swimming = m_player->swimming();
    if (in.swimming) {
        const glm::vec3 chest = m_player->swimmer().chest;
        in.waterC = m_ice->waterTemperature({chest.x, chest.z});
    }
    const glm::vec3 v = m_player->velocity();
    in.speed = in.inCar ? 0.0f : glm::length(glm::vec2(v.x, v.z));
    // Summer S10: the air's water and the sun on him (out from under any roof).
    in.humidity = here.humidity;
    if (!m_sheltered && !in.inCar) {
        const float h = m_hourOfDay;
        const float sunUp = std::clamp(std::sin((h - 6.0f) / 12.0f * 3.14159f), 0.0f, 1.0f);
        const glm::vec3 head = feet + glm::vec3(0.0f, 1.8f, 0.0f);
        m_shadeCheck -= kStep;
        if (m_shadeCheck <= 0.0f) {
            m_shadeCheck = 2.0f;
            // In the shade of a building or a tree: anything right above him or toward the afternoon sun.
            m_shaded = m_physics->castRay(head, head + glm::vec3(-0.3f, 1.0f, 0.25f) * 60.0f).hit;
        }
        in.sun = sunUp * (1.0f - 0.85f * here.cloudCover) * (m_shaded ? 0.15f : 1.0f);
    }
    weather::stepCold(m_cold, in, kStep);
    if (godMode) {
        m_cold.chill = 0.0f;
        m_cold.frost = 0.0f;
    }

    // What he feels, and what it does to him.
    const int level = m_cold.chill > 2.0f ? 3 : m_cold.chill > 1.2f ? 2 : m_cold.chill > 0.45f ? 1 : 0;
    if (level > m_toldChill) {
        static const char* kTold[] = {"", "You're getting cold. Get inside or into a car to warm up.",
                                      "You're shaking with cold. Your hands won't stay steady.",
                                      "Hypothermia is setting in. Get somewhere warm, now!"};
        m_messages.push_back(m_cold.wet > 0.5f && level == 1 ? "You're soaked through and getting cold. Get somewhere warm." : kTold[level]);
        m_toldChill = level;
    } else if (level + 1 < m_toldChill) {
        m_toldChill = level + 1; // warmed up a stage: tell again if it comes back
    }
    if (level == 0 && m_cold.chill < 0.1f)
        m_toldChill = 0;
    if (m_cold.chill > 2.0f)
        changeHealth(-kStep * 0.12f * (m_cold.chill - 1.8f));
    // Summer S10: heat. Exhaustion past ~38 C core (dizzy, weak: his aim
    // wanders), heat stroke past ~39.5 C (it hurts him, fast). Shade, a car's
    // air conditioning, a building or a swim bring him back.
    if (godMode) {
        m_cold.heat = 0.0f;
        m_cold.sweat = 0.0f;
    }
    const int hot = m_cold.heat > 2.5f ? 2 : m_cold.heat > 1.0f ? 1 : 0;
    if (hot > m_toldHeat) {
        m_messages.push_back(hot == 1 ? "The heat's getting to you: dizzy and drained. Get in the shade or somewhere cool."
                                      : "Heat stroke! Your head's pounding and you've stopped sweating right. Get cool, now!");
        m_toldHeat = hot;
    } else if (hot == 0 && m_cold.heat < 0.5f) {
        m_toldHeat = 0;
    }
    if (m_cold.heat > 2.5f)
        changeHealth(-kStep * 0.15f * (m_cold.heat - 2.3f));
    m_combat->bodySpread += 0.008f * std::clamp((m_cold.heat - 1.0f) / 1.5f, 0.0f, 1.0f);
    if (m_cold.frost >= 1.0f && !m_toldFrost) {
        m_messages.push_back("Frostnip: your ears and fingers burn, then go numb. Cover up and get warm!");
        changeHealth(-4.0f);
        m_toldFrost = true;
    } else if (m_cold.frost < 0.3f) {
        m_toldFrost = false;
    }
    // Stiff, slow legs; shaky hands.
    m_player->body.speed *= 1.0f - 0.12f * std::clamp(m_cold.chill - 1.0f, 0.0f, 1.0f) - 0.15f * std::clamp(m_cold.chill - 2.0f, 0.0f, 1.0f);
    if (m_cold.chill > 2.6f)
        m_player->body.canSprint = false;
    m_combat->bodySpread += 0.012f * m_cold.shiver;
}

// --- Living city L7: revenge and mourning ---------------------------------------------

namespace {
// Where a street memorial goes for someone who fell at `at`: on a city block, against the
// building line on the nearest sidewalk (out of the road and the walkway), facing the street;
// elsewhere where they fell. `yaw` gets the way it faces.
glm::vec3 memorialSpot(const World& w, const glm::vec3& at, float& yaw)
{
    const int bx = w.blockX(at.x), bz = w.blockZ(at.z);
    if (w.blockKind(bx, bz) != BlockKind::Urban)
        return at;
    const float size = w.settings().blockSize, inset = w.settings().sidewalkWidth - 0.45f;
    const glm::vec2 lo = w.blockMin(bx, bz);
    const glm::vec2 raw = glm::vec2(at.x, at.z) - lo;
    glm::vec2 l = glm::clamp(raw, glm::vec2(0.0f), glm::vec2(size));
    const float up = l != raw ? w.settings().kerbHeight : 0.0f; // (fell in the road: up onto the sidewalk)
    // The nearest edge of the block: the street is past it.
    const float d[4] = {l.x, size - l.x, l.y, size - l.y};
    const int e = int(std::min_element(d, d + 4) - d);
    switch (e) {
    case 0: l.x = inset; yaw = -1.5708f; break;        // street to -X
    case 1: l.x = size - inset; yaw = 1.5708f; break;  // to +X
    case 2: l.y = inset; yaw = 3.14159f; break;         // to -Z
    default: l.y = size - inset; yaw = 0.0f; break;     // to +Z
    }
    l = glm::clamp(l, glm::vec2(inset), glm::vec2(size - inset));
    return {lo.x + l.x, at.y + up, lo.y + l.y};
}
} // namespace

bool Simulation::refusesService(const glm::vec3& staffFeet) const
{
    if (!lifeEnabled)
        return false;
    const double now = m_body->clock();
    for (const auto& pp : m_peds->people()) {
        const Pedestrian& p = *pp;
        if (!p.stationed || !p.resident || glm::length(p.post - staffFeet) > 2.5f)
            continue;
        const memory::PersonMemory* m = m_memory->find(p.resident);
        if (!m || m_memory->recognition(p.resident, now, memory::outfitHash(describePlayer())) < 0.5f)
            return false;
        const float res = memory::revengeResolve(*m, memory::nerveOf(m_life->census(), p.resident), now);
        return memory::revengeStage(res) >= memory::RevengeStage::Shun || m->attitude < -0.55f;
    }
    return false;
}

bool Simulation::sendAvenger() { return spawnAvenger(true); }

bool Simulation::spawnAvenger(bool force)
{
    const double now = m_body->clock();
    const glm::vec3 feet = m_player->feet();
    memory::RevengePlan plan;
    memory::RevengeDirector dir = *m_revenge;
    if (force)
        dir.reach = 1e9f;
    if (!dir.next(*m_memory, m_life->census(), now, glm::vec2(feet.x, feet.z), plan))
        return false;
    const life::Census& census = m_life->census();
    // They come up the sidewalk from behind him, out of sight, a little apart.
    const float yaw = m_player->yaw();
    const glm::vec2 back{-std::sin(yaw), -std::cos(yaw)}, side{back.y, -back.x};
    std::vector<memory::ResidentId> who{plan.avenger};
    who.insert(who.end(), plan.crew.begin(), plan.crew.end());
    m_avengerPeds.clear();
    for (size_t k = 0; k < who.size(); ++k) {
        const life::Resident r = census.resident(who[k]);
        if (r.id == life::kNobody)
            continue;
        const glm::vec2 at = glm::vec2(feet.x, feet.z) + back * (16.0f + 1.5f * float(k)) + side * (float(k) - 0.5f * float(who.size() - 1)) * 1.4f;
        Pedestrian& p = m_peds->spawnResident(*m_world, who[k], r.look, at, yaw, false);
        p.memoryApplied = true;
        p.acknowledged = true;
        p.confronted = true;
        p.keep = true; // (not culled or steered off while they come for him)
        if (k == 0) {
            p.carried = plan.weapon;
            p.carriedRounds = plan.weapon == uint8_t(combat::WeaponId::Pistol) ? 12 : 0;
        } else if (plan.stage >= memory::RevengeStage::Ambush) {
            p.carried = uint8_t((who[k] % 2) ? combat::WeaponId::Bat : combat::WeaponId::Knife);
        }
        m_avengerPeds.push_back(p.id);
    }
    if (m_avengerPeds.empty())
        return false;
    // The one with the grudge says it, then they come at him.
    if (Pedestrian* lead = m_peds->find(m_avengerPeds.front()))
        m_peds->acknowledge(*lead, feet, false, plan.line);
    for (uint32_t id : m_avengerPeds)
        if (Pedestrian* p = m_peds->find(id))
            m_fight->engage(*p, 0, true, plan.stage == memory::RevengeStage::Confront);
    memory::RevengeDirector::tried(*m_memory, plan.avenger, now);
    ++m_revengeTries;
    redline::log::info(std::string("Revenge: ") + census.resident(plan.avenger).name() + " (" + memory::revengeStageName(plan.stage) + ", " +
                       std::to_string(plan.crew.size()) + " with them): " + plan.line);
    return true;
}

void Simulation::stepRevenge()
{
    m_revengeTick -= kStep;
    if (m_revengeTick > 0.0f)
        return;
    m_revengeTick = 1.0f;
    const double now = m_body->clock();
    const glm::vec3 feet = m_player->feet();
    m_memorials->step(now);
    // The avengers from the last try: gone, down or far off, it's over.
    m_avengerPeds.erase(std::remove_if(m_avengerPeds.begin(), m_avengerPeds.end(),
                                       [&](uint32_t id) {
                                           const Pedestrian* p = m_peds->find(id);
                                           return !p || p->wounds.dead || glm::length(p->position - feet) > 120.0f;
                                       }),
                        m_avengerPeds.end());
    for (uint32_t id : m_avengerPeds)
        if (Pedestrian* p = m_peds->find(id); p && p->state != Pedestrian::State::Fighting && (p->wounds.hurt() || p->state == Pedestrian::State::Fleeing))
            p->keep = false; // (beaten or scared off: they're just people again)
    // Someone comes for him: now and then, only on foot, not mid-chase, not while others are at it.
    m_revengeLook -= 1.0f;
    if (revengeEnabled && m_revengeLook <= 0.0f && m_avengerPeds.empty()) {
        m_revengeLook = 45.0f;
        if (!m_playerCar && m_services->wanted().stars() == 0 && !m_dice->playerIn() && m_player->state() == Player::State::OnFoot)
            spawnAvenger(false);
    }
    // The vigil, the evening after: family and friends at the memorial with candles.
    if (memory::Memorial* m = m_memorials->vigilDue(now, m_hourOfDay); m && !m_vigilFor) {
        m->vigilHeld = true;
        if (glm::length(m->at - feet) < 260.0f)
            startVigil(*m);
    }
    stepLives(now, feet);
    stepFeuds(now, feet);
    if (m_vigilFor && !m_vigilForced && (m_hourOfDay > 21.5f || m_hourOfDay < 12.0f)) {
        for (uint32_t id : m_mourners)
            if (Pedestrian* p = m_peds->find(id); p && p->state == Pedestrian::State::Idle) {
                p->stationed = false; // they go home
                p->keep = false;
                p->activityFor = 0.5f; // (the ambient step ends it and sends them off)
            }
        m_mourners.clear();
        m_vigilFor = 0;
    }
}

int Simulation::startVigil(memory::Memorial& m)
{
    m_vigilFor = m.who;
    const auto ties = memory::tiesOf(m_life->census(), m.who);
    int n = 0;
    for (const memory::Tie& t : ties) {
        if (n >= 9 || t.kind == memory::TieKind::Workmate)
            continue;
        const life::Resident r = m_life->census().resident(t.id);
        if (r.id == life::kNobody || r.gone)
            continue;
        // In an arc round the candles, facing them, the closest family nearest.
        const float a = m.yaw + (float(n) - 4.0f) * 0.32f;
        const glm::vec2 at = glm::vec2(m.at.x, m.at.z) + glm::vec2(std::sin(a), std::cos(a)) * (1.6f + 0.5f * float(n % 2));
        const float face = std::atan2(m.at.x - at.x, m.at.z - at.y);
        Pedestrian& p = m_peds->spawnResident(*m_world, t.id, r.look, at, face, true);
        p.memoryApplied = true; // (stepMemory still sees them: a mourner who knows him reacts)
        p.keep = true;
        p.activity = n % 3 == 0 ? motion::Activity::PhoneText : motion::Activity::Listen; // (a phone held up as a light, or heads bowed)
        p.activityTime = 0.0f;
        p.activityBlend = 0.0f;
        p.activityFor = 1e6f;
        m_mourners.push_back(p.id);
        ++n;
    }
    m_messages.push_back("A vigil for " + m.name + " where they died");
    return n;
}

int Simulation::stageMemorial(const glm::vec3& at, float yaw, bool vigil)
{
    // Someone from the nearest block with people on it, as though they'd died here.
    const life::Census& census = m_life->census();
    const int bx0 = m_world->blockX(at.x), bz0 = m_world->blockZ(at.z);
    memory::ResidentId who = 0;
    for (int r = 0; r < 6 && !who; ++r)
        for (int dz = -r; dz <= r && !who; ++dz)
            for (int dx = -r; dx <= r && !who; ++dx)
                if (census.inside(bx0 + dx, bz0 + dz))
                    who = census.residentOn(bx0 + dx, bz0 + dz, 0);
    if (!who)
        return -1;
    const double now = m_body->clock();
    const glm::vec3 spot = memorialSpot(*m_world, at, yaw);
    memory::Memorial& m = m_memorials->add(who, census.resident(who).name(), spot, yaw, now - 20.0);
    m.candles = 14;
    m.flowers = 8;
    if (!vigil)
        return 0;
    m.vigilHeld = true;
    m_vigilForced = true;
    return startVigil(m);
}

// --- Living city L12: lives that move on --------------------------------------------------

void Simulation::stepLives(double now, const glm::vec3& feet)
{
    life::LifeChanges& ch = m_life->changes();
    const life::Census& census = m_life->census();
    // Every half game hour: the frightened leave, the robbed quit.
    m_livesTick -= 1.0f;
    if (m_livesTick <= 0.0f) {
        m_livesTick = 60.0f;
        for (const auto& [id, m] : m_memory->all()) {
            if (ch.gone(id, now))
                continue;
            const float nerve = memory::nerveOf(census, id);
            // Too frightened of him to stay (robbed at gunpoint, a beating, their street shot up).
            if (m.fear > 0.8f && nerve < 0.3f && m.attitude < -0.3f && (id * 2246822519u >> 28) < 7u)
                ch.leaveTown(id, now + 72.0 + double((id * 40503u) % 240u));
            // Held up at work: some don't go back.
            if (m.has(memory::Deed::Robbed) && nerve < 0.55f) {
                const life::Resident r = census.resident(id);
                if (r.employed() && glm::length(m.lastWhere - r.work) < 45.0f)
                    ch.quitJob(id, now + 24.0);
            }
        }
    }
    // Funerals: a weekday morning at the church, family and friends outside the doors.
    if (life::LifeChanges::Funeral* f = ch.funeralAt(now); f && !m_funeralFor) {
        f->held = true;
        if (glm::length(f->door - glm::vec2(feet.x, feet.z)) < 300.0f)
            startFuneral(*f);
    }
    if (m_funeralFor && !m_funeralForced && (m_hourOfDay > 12.75f || m_hourOfDay < 9.0f)) {
        for (uint32_t id : m_funeralGoers)
            if (Pedestrian* p = m_peds->find(id); p && p->stationed) {
                p->stationed = false;
                p->keep = false;
                p->activityFor = 0.5f;
            }
        m_funeralGoers.clear();
        m_funeralFor = 0;
    }
}

int Simulation::startFuneral(const life::LifeChanges::Funeral& f)
{
    const life::Census& census = m_life->census();
    m_funeralFor = f.who;
    // The church steps: along the sidewalk either side of the door, facing it.
    float yaw = 0.0f;
    const glm::vec3 door = memorialSpot(*m_world, glm::vec3(f.door.x, 0.0f, f.door.y), yaw);
    const glm::vec2 out{std::sin(yaw), std::cos(yaw)}, along{out.y, -out.x};
    int n = 0;
    for (const memory::Tie& t : memory::tiesOf(census, f.who)) {
        if (n >= 14)
            break;
        const life::Resident r = census.resident(t.id);
        if (r.id == life::kNobody || r.gone)
            continue;
        // Family nearest the door, the rest behind them.
        const int row = n < 6 ? 0 : 1, col = n < 6 ? n : n - 6;
        const float side = (col % 2 ? 1.0f : -1.0f) * (0.9f + 0.75f * float(col / 2));
        const glm::vec2 at = glm::vec2(door.x, door.z) + out * (1.6f + 0.9f * float(row)) + along * side;
        const float face = std::atan2(door.x - at.x, door.z - at.y);
        // In their funeral clothes: a dark suit, a black dress or coat (by sex and age).
        using RL = ResponderLook;
        const RL dark = r.female ? (r.age >= 55 ? ((t.id & 1) ? RL::MournerOldWoman : RL::MournerOldWoman2)
                                                : ((t.id & 1) ? RL::MournerWoman : RL::MournerWoman2))
                                 : (r.age >= 55 ? RL::MournerOldMan
                                                : (t.id % 3 == 0 ? RL::MournerMan : t.id % 3 == 1 ? RL::MournerMan2 : RL::MournerMan3));
        Pedestrian& p = m_peds->spawnResident(*m_world, t.id, responderLook(dark), at, face, true);
        p.memoryApplied = true;
        p.keep = true; // (held there till it's over, wherever he is)
        p.activity = (n % 4 == 1) ? motion::Activity::Talk : motion::Activity::Listen;
        p.activityTime = 0.0f;
        p.activityBlend = 0.0f;
        p.activityFor = 1e6f;
        m_funeralGoers.push_back(p.id);
        ++n;
    }
    const life::Resident who = census.baseResident(f.who);
    m_messages.push_back("The funeral of " + who.name() + " at the church");
    return n;
}

int Simulation::holdFuneral(uint32_t resident)
{
    life::LifeChanges& ch = m_life->changes();
    if (!ch.dead(resident))
        ch.died(resident, m_body->clock() - 24.0 * 6.0);
    for (life::LifeChanges::Funeral& f : ch.funerals())
        if (f.who == resident && f.churchBx >= 0) {
            f.held = true;
            m_funeralForced = true;
            return startFuneral(f);
        }
    return -1;
}


// --- Living city L13: residents' own feuds ----------------------------------------------

namespace {

bool feudReady(const Pedestrian& p)
{
    return p.resident != 0 && p.role == Pedestrian::Role::Civilian && !p.stationed && !p.hidden && !p.keep && !p.inFight &&
           !p.wounds.dead && !p.wounds.hurt() &&
           (p.state == Pedestrian::State::Walking || p.state == Pedestrian::State::Idle || p.state == Pedestrian::State::WaitingToCross);
}

void argueWith(Pedestrian& p, const Pedestrian& other)
{
    // (Responding, like a crew on a job: the crowd code leaves them to it)
    p.keep = true;
    p.state = Pedestrian::State::Responding;
    p.stateTime = 0.0f;
    p.orders = {};
    p.orders.hasFace = true;
    p.orders.face = other.position + glm::vec3(0.0f, 1.5f, 0.0f);
    p.yaw = std::atan2(other.position.x - p.position.x, other.position.z - p.position.z);
    p.activity = motion::Activity::Argue;
    p.activityTime = 0.0f;
    p.activityBlend = 0.0f;
    p.activityFor = 1e6f;
}

void walkOff(Pedestrian& p)
{
    p.keep = false;
    p.orders = {};
    p.activityFor = 0.5f; // (the ambient step ends it)
    if (p.state == Pedestrian::State::Idle || p.state == Pedestrian::State::Responding) {
        p.state = Pedestrian::State::Walking;
        p.stateTime = 0.0f;
    }
}

} // namespace

bool Simulation::startFeudScene(Pedestrian& a, Pedestrian& b, int kind)
{
    const memory::Clash k = memory::Clash(kind);
    if (k == memory::Clash::Blows) {
        if (!m_fight->startFeudFight(a, b))
            return false;
    } else {
        // The one who can't let it go walks over; the other stops and turns round.
        a.keep = true;
        b.keep = true;
        a.state = Pedestrian::State::Responding;
        a.stateTime = 0.0f;
        a.orders = {};
        a.orders.hasGoal = true;
        a.orders.goal = glm::vec2(b.position.x, b.position.z);
        a.orders.speed = 1.7f;
        a.orders.arriveWithin = 1.3f;
        a.orders.hasFace = true;
        a.orders.face = b.position + glm::vec3(0.0f, 1.5f, 0.0f);
    }
    m_feudScene = {};
    m_feudScene.a = a.id;
    m_feudScene.b = b.id;
    m_feudScene.ra = a.resident;
    m_feudScene.rb = b.resident;
    m_feudScene.kind = kind;
    ++m_feudClashes;
    const memory::Feud f = m_feuds->feud(a.resident, b.resident, m_body->clock());
    const life::Census& census = m_life->census();
    redline::log::info("Feud: " + census.resident(a.resident).name() + " and " + census.resident(b.resident).name() + " over " +
                       memory::feudCauseName(f.cause) + (k == memory::Clash::Blows ? " (blows)" : " (words)"));
    return true;
}

void Simulation::stepFeuds(double now, const glm::vec3& feet)
{
    FeudScene& sc = m_feudScene;
    if (sc.a) {
        Pedestrian* a = m_peds->find(sc.a);
        Pedestrian* b = m_peds->find(sc.b);
        const memory::Clash kind = memory::Clash(sc.kind);
        const memory::Feud f = m_feuds->feud(sc.ra, sc.rb, now);
        const life::Census& census = m_life->census();
        sc.time += 1.0f;
        bool over = !a || !b || a->wounds.dead || b->wounds.dead;
        auto lines = [&](Pedestrian& x, Pedestrian& y) {
            // Back and forth, a line every couple of seconds.
            const uint64_t seed = (uint64_t(sc.ra) << 20) ^ sc.rb ^ uint64_t(sc.lines * 7919 + m_feudClashes);
            if (sc.lines % 2 == 0)
                m_peds->remark(x.id, memory::FeudBook::opener(f.cause, census.resident(sc.rb).first, seed + uint64_t(sc.lines)));
            else
                m_peds->remark(y.id, memory::FeudBook::reply(f.cause, seed + uint64_t(sc.lines)));
            ++sc.lines;
        };
        if (!over && kind == memory::Clash::Blows) {
            if (sc.stage == 0) {
                lines(*a, *b);
                sc.stage = 1;
            } else if (sc.lines < 3 && int(sc.time) % 2 == 0) {
                lines(*a, *b);
            }
            over = (!a->inFight && !b->inFight && sc.time > 4.0f) || sc.time > 120.0f;
        } else if (!over) {
            const float d = glm::length(glm::vec2(a->position.x - b->position.x, a->position.z - b->position.z));
            if (sc.stage == 0) {
                a->orders.goal = glm::vec2(b->position.x, b->position.z);
                a->orders.face = b->position + glm::vec3(0.0f, 1.5f, 0.0f);
                if (d < 7.0f && b->activity != motion::Activity::Argue)
                    argueWith(*b, *a); // (stops and turns: here we go)
                if (d < 2.2f) {
                    argueWith(*a, *b);
                    argueWith(*b, *a);
                    sc.stage = 1;
                    sc.time = 0.0f;
                    lines(*a, *b);
                } else if (sc.time > 35.0f || a->state != Pedestrian::State::Responding) {
                    over = true; // (lost them in the crowd, or something else came up)
                }
            } else {
                if (a->state != Pedestrian::State::Responding || b->state != Pedestrian::State::Responding)
                    over = true; // (a scare, a car, Teo: it's broken up)
                else if (int(sc.time) % 3 == 0 && sc.lines < 5)
                    lines(*a, *b);
                if (sc.time > 16.0f)
                    over = true;
            }
        }
        if (over) {
            if (sc.stage >= 1)
                m_feuds->record(sc.ra, sc.rb, kind, now);
            if (kind == memory::Clash::Words) {
                if (a)
                    walkOff(*a);
                if (b)
                    walkOff(*b);
            }
            sc = {};
            m_feudLook = 45.0f; // (not one after another)
        }
        return;
    }
    m_feudLook -= 1.0f;
    if (m_feudLook > 0.0f)
        return;
    m_feudLook = 3.0f;
    if (m_services->wanted().stars() > 0)
        return; // (with sirens about, everyone keeps their head down)
    // Residents out in the street round Teo, and anyone among them they're at odds with.
    std::unordered_map<uint32_t, Pedestrian*> byResident;
    for (auto& pp : m_peds->people())
        if (feudReady(*pp) && glm::length(pp->position - feet) < 110.0f)
            byResident[pp->resident] = pp.get();
    if (byResident.size() < 2)
        return;
    const life::Census& census = m_life->census();
    for (auto& [rid, p] : byResident)
        for (const memory::Feud& f : m_feuds->feudsOf(rid, now)) {
            const uint32_t foe = f.a == rid ? f.b : f.a;
            auto it = byResident.find(foe);
            if (it == byResident.end())
                continue;
            Pedestrian* q = it->second;
            if (glm::length(p->position - q->position) > 40.0f)
                continue;
            if (census.resident(rid).gone || census.resident(foe).gone) {
                m_feuds->settle(rid, foe, now);
                continue;
            }
            const memory::Clash kind = m_feuds->clashKind(f, now);
            if (kind == memory::Clash::None)
                continue;
            // The one with more nerve starts it.
            const bool first = memory::nerveOf(census, rid) >= memory::nerveOf(census, foe);
            if (startFeudScene(first ? *p : *q, first ? *q : *p, int(kind)))
                return;
        }
}

bool Simulation::stageFeud(bool blows)
{
    const glm::vec3 feet = m_player->feet();
    Pedestrian* a = nullptr;
    float best = 60.0f;
    for (auto& pp : m_peds->people())
        if (feudReady(*pp) && glm::length(pp->position - feet) < best) {
            best = glm::length(pp->position - feet);
            a = pp.get();
        }
    if (!a)
        return false;
    Pedestrian* b = nullptr;
    best = 30.0f;
    for (auto& pp : m_peds->people())
        if (pp.get() != a && feudReady(*pp) && pp->resident != a->resident && glm::length(pp->position - a->position) < best) {
            best = glm::length(pp->position - a->position);
            b = pp.get();
        }
    if (!b)
        return false;
    const double now = m_body->clock();
    m_feuds->start(a->resident, b->resident, blows ? memory::FeudCause::Money : memory::FeudCause::Parking, blows ? 0.9f : 0.35f, now);
    const memory::Feud f = m_feuds->feud(a->resident, b->resident, now);
    const memory::Clash kind = m_feuds->clashKind(f, now) == memory::Clash::None ? (blows ? memory::Clash::Blows : memory::Clash::Words)
                                                                               : m_feuds->clashKind(f, now);
    if (m_feudScene.a)
        m_feudScene = {};
    return startFeudScene(*a, *b, int(blows ? memory::Clash::Blows : kind == memory::Clash::Blows ? memory::Clash::Words : kind));
}

} // namespace sandbox
