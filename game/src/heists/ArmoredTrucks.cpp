#include "heists/ArmoredTrucks.h"

#include "Cars.h"
#include "ShyTown.h"
#include "Simulation.h"
#include "Traffic.h"
#include "World.h"
#include "city/CitySchedule.h"
#include "map/MapPlaces.h"

#include <algorithm>
#include <cmath>

namespace sandbox::heists {

using namespace vehicles::armored;
using valuables::LootSystem;
using valuables::Pose;

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kHandSwing = 2.4f;   // rad/s: a person swinging a heavy steel leaf (270 degrees in ~2 s)
constexpr float kReach = 1.9f;       // m from the rear door's middle (on foot)

uint32_t hash(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}
float unit(uint32_t& s)
{
    s = hash(s + 0x9e3779b9u);
    return float(s & 0xffffffu) / 16777216.0f;
}

glm::vec3 carPos(const Car& c) { return c.current.position; }
glm::quat carRot(const Car& c) { return c.current.rotation; }
glm::vec3 toWorld(const Car& c, const glm::vec3& local) { return carPos(c) + carRot(c) * local; }
glm::vec3 toLocal(const Car& c, const glm::vec3& world) { return glm::inverse(carRot(c)) * (world - carPos(c)); }

std::string money(long long v)
{
    std::string s = std::to_string(v);
    for (int i = int(s.size()) - 3; i > 0; i -= 3)
        s.insert(size_t(i), ",");
    return "$" + s;
}

} // namespace

ArmoredTrucks::ArmoredTrucks(valuables::Catalogue& catalogue) : m_catalogue(catalogue)
{
    m_model = carModelWithLivery(Livery::Armored);
}

ArmoredTruckState* ArmoredTrucks::stateFor(const Car* car)
{
    for (ArmoredTruckState& t : m_trucks)
        if (t.car == car)
            return &t;
    return nullptr;
}

void ArmoredTrucks::fillCargo(ArmoredTruckState& t, uint32_t seed)
{
    // What a cash truck carries on an afternoon's run (what the crew's manifest would say):
    // cassettes to fill the cash machines along the route, the branches' sealed pickups going
    // back to the vault, and change orders in bags of quarters.
    t.cargo.clear();
    t.cargoValue = 0;
    const int cassette = m_catalogue.find("atm_cassette"), bag = m_catalogue.find("currency_bag"),
              coins = m_catalogue.find("coin_bag");
    uint32_t s = seed;
    auto add = [&](int kind, glm::vec3 at, float yaw) {
        if (kind < 0)
            return;
        const valuables::Kind& k = m_catalogue.kind(kind);
        CargoPiece p;
        p.kind = kind;
        p.local = at + glm::vec3(0.0f, k.size.y * 0.5f + 0.002f, 0.0f);
        p.rotation = glm::angleAxis(yaw, glm::vec3(0, 1, 0));
        t.cargo.push_back(p);
        t.cargoValue += k.value;
    };
    // Cassettes stand on the two lower shelves, long side across the shelf, a hand's gap apart.
    const float shelfX = (kShelfIn + kHoldHalfX) * 0.5f;
    for (int shelf = 0; shelf < 2; ++shelf) {
        const int n = 3 + int(unit(s) * 4.0f); // 3..6 a shelf
        for (int i = 0; i < n; ++i) {
            const float z = kShelfZ1 - 0.12f - float(i) * 0.19f - unit(s) * 0.02f;
            add(cassette, {shelfX + (unit(s) - 0.5f) * 0.01f, kShelfTops[shelf], z}, kPi * 0.5f + (unit(s) - 0.5f) * 0.06f);
        }
    }
    // Sealed pickups lie flat on the top shelf, overlapping a little as they're thrown up there.
    const int bags = 2 + int(unit(s) * 3.0f);
    for (int i = 0; i < bags; ++i)
        add(bag, {shelfX - 0.02f, kShelfTops[2] + 0.095f * float(i % 2), kShelfZ1 - 0.32f - float(i / 2) * 0.52f},
            kPi * 0.5f + (unit(s) - 0.5f) * 0.3f);
    // Bags of quarters on the floor, in the aisle between the wheel wells, two by two.
    const int coinBags = 4 + int(unit(s) * 5.0f);
    for (int i = 0; i < coinBags; ++i) {
        const float x = (i % 2 == 0 ? -0.32f : 0.12f) + (unit(s) - 0.5f) * 0.06f;
        const float z = -0.62f - float(i / 2) * 0.40f;
        add(coins, {x, kHoldFloor, z}, (unit(s) - 0.5f) * 0.5f);
    }
}

Car* ArmoredTrucks::spawnParked(Simulation& sim, const glm::vec3& position, float yaw, bool unlocked)
{
    if (m_model < 0)
        return nullptr;
    Car* car = sim.cars().spawn(m_model, 0, position, yaw);
    if (!car)
        return nullptr;
    car->keep = true;
    ArmoredTruckState t;
    t.key = 0x80000000u | car->id;
    t.car = car;
    t.fleet = 200 + int(hash(car->id) % 90u);
    t.locked = !unlocked;
    fillCargo(t, hash(car->id * 7919u));
    m_trucks.push_back(std::move(t));
    return car;
}

void ArmoredTrucks::materialise(ArmoredTruckState& t, LootSystem& loot, const glm::vec3& blastFrom, float blast)
{
    if (!t.car)
        return;
    const Car& c = *t.car;
    const std::string where = "Lockjaw Armored truck " + std::to_string(t.fleet);
    for (CargoPiece& p : t.cargo) {
        if (p.loot != 0)
            continue;
        Pose pose;
        pose.position = toWorld(c, p.local);
        pose.rotation = carRot(c) * p.rotation;
        glm::vec3 v(0.0f), spin(0.0f);
        if (blast > 0.0f) {
            // The blast throws what was stacked near the doors out of the back: the nearer, the harder.
            const float d = glm::length(pose.position - blastFrom);
            const float k = blast * std::clamp(1.0f - (p.local.z - kHoldRear) / 1.6f, 0.0f, 1.0f) / std::max(d, 0.6f);
            if (k > 0.05f) {
                const glm::vec3 back = carRot(c) * glm::vec3(0.0f, 0.25f, -1.0f);
                v = glm::normalize(back) * std::min(k * 4.0f, 7.0f);
                spin = glm::vec3(k * 3.0f, k * 1.7f, -k * 2.3f);
            }
        }
        p.loot = loot.spawn(p.kind, pose, v, where, spin);
    }
}

void ArmoredTrucks::stow(ArmoredTruckState& t, LootSystem& loot)
{
    if (!t.car)
        return;
    std::vector<CargoPiece> kept;
    t.cargoValue = 0;
    for (CargoPiece& p : t.cargo) {
        const valuables::LootItem* it = p.loot ? loot.item(p.loot) : nullptr;
        if (p.loot == 0) {
            kept.push_back(p);
        } else if (it && it->alive) {
            const glm::vec3 local = toLocal(*t.car, it->pose.position);
            if (vehicles::insideArmoredHold(local, 0.02f)) {
                // Still in the hold: back on the manifest, where it lies now.
                p.local = local;
                p.rotation = glm::inverse(carRot(*t.car)) * it->pose.rotation;
                loot.remove(p.loot);
                p.loot = 0;
                kept.push_back(p);
            } // (outside: it's on the road now, the truck's lost it)
        }
    }
    for (const CargoPiece& p : kept)
        t.cargoValue += m_catalogue.kind(p.kind).value;
    t.cargo.swap(kept);
}

bool ArmoredTrucks::setDoors(ArmoredTruckState& t, bool open, LootSystem& loot)
{
    if (!t.car || !t.car->vehicle)
        return false;
    if (std::abs(t.car->vehicle->state().forwardSpeed) > 1.0f)
        return false;
    if (t.blown && !open)
        return false; // bent: they won't close again
    for (int s = 0; s < 2; ++s) {
        t.target[s] = open ? kOpenAngle : 0.0f;
        t.speed[s] = kHandSwing;
    }
    if (open)
        materialise(t, loot);
    return true;
}

void ArmoredTrucks::blowDoors(ArmoredTruckState& t, LootSystem& loot, const glm::vec3& from, float strength)
{
    t.blown = true;
    t.locked = false;
    uint32_t s = hash(t.key ^ 0xb10e0u);
    for (int i = 0; i < 2; ++i) {
        // Thrown wide on their hinges, bent: they stop where they hit, short of folding flat.
        t.target[i] = kOpenAngle * (0.62f + 0.3f * unit(s));
        t.speed[i] = 9.0f + 5.0f * unit(s);
    }
    materialise(t, loot, from, strength);
    m_message = "The rear doors blew open";
    m_messageAge = 0.0f;
}

bool ArmoredTrucks::kerbSpot(const World& world, glm::vec2 near, glm::vec3& at, float& yaw)
{
    const int bx = world.blockX(near.x), bz = world.blockZ(near.y);
    float best = 80.0f;
    bool found = false;
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx)
            for (int side = 0; side < 4; ++side) {
                const city::FaceGeometry g = city::faceGeometry(world, {bx + dx, bz + dz, side});
                if (!g.street || g.length() < 24.0f)
                    continue;
                const float along = std::clamp(glm::dot(near - g.from, g.drive), 12.0f, g.length() - 12.0f);
                const glm::vec2 lane = g.lane(along);
                const float d = glm::length(lane - near);
                if (d < best) {
                    best = d;
                    found = true;
                    at = glm::vec3(lane.x, 0.0f, lane.y);
                    yaw = std::atan2(g.drive.x, g.drive.y);
                }
            }
    return found;
}

void ArmoredTrucks::runFleet(float dt, Simulation& sim)
{
    if (m_model < 0)
        return;
    TrafficSystem& traffic = sim.traffic();
    const World& world = sim.world();
    const glm::vec3 player = sim.player().feet();
    const glm::vec2 here(player.x, player.z);
    // The runs already going: on to the next bank, a call there, then off out of town.
    for (auto it = m_runs.begin(); it != m_runs.end();) {
        TrafficAgent* a = traffic.findAgent(it->agent);
        if (!a) {
            it = m_runs.erase(it);
            continue;
        }
        const glm::vec2 at(a->position.x, a->position.z);
        if (glm::length(at - here) > 650.0f) { // out of the player's town: gone home
            traffic.removeAgent(it->agent);
            it = m_runs.erase(it);
            continue;
        }
        if (!it->leaving && a->arrived) {
            // The crew's call: about a minute at the kerb, engine running.
            a->hold = true;
            it->waited += dt;
            if (it->waited > 55.0f) {
                it->waited = 0.0f;
                a->hold = false;
                if (++it->next >= it->stops.size()) {
                    it->leaving = true;
                    const glm::vec2 away = at + glm::normalize(at - here + glm::vec2(0.01f, 0.0f)) * 900.0f;
                    traffic.setDestination(world, *a, away, true);
                } else {
                    traffic.setDestination(world, *a, it->stops[it->next], true);
                }
            }
        }
        ++it;
    }
    if (!fleet || int(m_runs.size()) >= fleetSize)
        return;
    m_fleetClock += dt;
    if (m_fleetClock < 25.0f)
        return;
    m_fleetClock = 0.0f;
    // Banks within reach of the player: the truck calls at two or three of them.
    std::vector<glm::vec2> banks;
    for (const map::DraftPlace& d : map::draftPlaces()) {
        const std::string type = d.type;
        if (type.find("ank") == std::string::npos)
            continue;
        const glm::vec2 at = shytown::toWorld(d.map, world.origin());
        const float far = glm::length(at - here);
        if (far < 120.0f || far > 600.0f)
            continue;
        // At the kerb of the nearest street face: where an armored truck double-parks.
        city::Face best{};
        float bestD = 1e30f;
        glm::vec2 kerb = at;
        const int bx = world.blockX(at.x), bz = world.blockZ(at.y);
        for (int side = 0; side < 4; ++side) {
            const city::FaceGeometry g = city::faceGeometry(world, {bx, bz, side});
            if (!g.street)
                continue;
            const float along = std::clamp(glm::dot(at - g.from, g.drive), 10.0f, std::max(10.0f, g.length() - 10.0f));
            const glm::vec2 lane = g.lane(along);
            const float dd = glm::length(lane - at);
            if (dd < bestD) {
                bestD = dd;
                best = {bx, bz, side};
                kerb = lane;
            }
        }
        (void)best;
        if (bestD < 1e29f)
            banks.push_back(kerb);
    }
    if (banks.empty())
        return;
    // Start out of sight, a couple of blocks off, heading for the first bank.
    Run run;
    const size_t first = size_t(unit(m_rng) * float(banks.size())) % banks.size();
    run.stops.push_back(banks[first]);
    for (int k = 0; k < 2 && banks.size() > 1; ++k) {
        const size_t j = size_t(unit(m_rng) * float(banks.size())) % banks.size();
        if (glm::length(banks[j] - run.stops.back()) > 80.0f)
            run.stops.push_back(banks[j]);
    }
    const float ang = unit(m_rng) * 2.0f * kPi;
    const glm::vec2 from = here + glm::vec2(std::cos(ang), std::sin(ang)) * 260.0f;
    TrafficAgent* a = traffic.spawnService(world, m_model, 0, from, run.stops.front(), 0xA2000000u + (m_rng & 0xffffu));
    if (!a)
        return;
    a->orders.speedCap = 13.0f; // a loaded cash truck doesn't hurry: ~30 mph in town
    a->orders.stopShort = 2.0f;
    traffic.setDestination(world, *a, run.stops.front(), true);
    run.agent = a->id;
    m_runs.push_back(run);
}

void ArmoredTrucks::update(float dt, Simulation& sim, LootSystem& loot, const ArmoredInput& in, const std::vector<ArmoredBlast>& blasts)
{
    m_messageAge += dt;
    if (m_messageAge > 4.0f)
        m_message.clear();
    m_prompt.clear();
    m_detail.clear();
    if (m_model < 0)
        return;
    runFleet(dt, sim);

    TrafficSystem& traffic = sim.traffic();
    // Cars that went away (back to being traffic far off, or tidied away).
    for (ArmoredTruckState& t : m_trucks) {
        if (!t.car)
            continue;
        bool still = false;
        for (const auto& up : sim.cars().cars())
            still |= up.get() == t.car;
        if (!still) {
            for (CargoPiece& p : t.cargo)
                if (p.loot) { // its things lying out stay lying out; the manifest forgets them
                    p.kind = -1;
                    p.loot = 0;
                }
            t.cargo.erase(std::remove_if(t.cargo.begin(), t.cargo.end(), [](const CargoPiece& p) { return p.kind < 0; }), t.cargo.end());
            t.car = nullptr;
            for (int s = 0; s < 2; ++s)
                t.angle[s] = t.target[s] = t.blown ? t.target[s] : 0.0f;
        }
    }
    // Which trucks are cars now (parked, driven, traffic near the player); keep each one's state.
    for (ArmoredTruckState& t : m_trucks)
        t.seen += dt;
    for (const auto& up : sim.cars().cars()) {
        Car* car = up.get();
        if (car->model != m_model)
            continue;
        ArmoredTruckState* t = stateFor(car);
        if (!t) {
            const TrafficAgent* a = traffic.agentFor(car);
            const uint32_t key = a ? a->id : (0x80000000u | car->id);
            for (ArmoredTruckState& s : m_trucks)
                if (s.key == key && (!s.car || s.car == car))
                    t = &s;
            if (!t) {
                ArmoredTruckState s;
                s.key = key;
                s.fleet = 200 + int(hash(key) % 90u);
                fillCargo(s, hash(key * 7919u));
                m_trucks.push_back(std::move(s));
                t = &m_trucks.back();
            }
            t->car = car;
            t->shape = vehicles::ArmoredDoors::Shut; // a new car's body starts shut
        }
        t->seen = 0.0f;
    }
    m_trucks.erase(std::remove_if(m_trucks.begin(), m_trucks.end(),
                                  [&](const ArmoredTruckState& t) {
                                      if (t.car || t.seen < 30.0f)
                                          return false;
                                      return !traffic.findAgent(t.key); // nobody's driving it anywhere
                                  }),
                   m_trucks.end());

    // Blasts at the back blow the doors.
    for (const ArmoredBlast& b : blasts)
        for (ArmoredTruckState& t : m_trucks) {
            if (!t.car || t.blown)
                continue;
            const glm::vec3 rear = toWorld(*t.car, {0.0f, 1.9f, kHingeZ - 0.1f});
            const float d = glm::length(b.position - rear);
            // A charge on the doors (or a fuel tank going up right behind): within a couple of metres.
            if (d < std::max(2.6f, b.radius * 0.35f) && b.strength > 0.25f)
                blowDoors(t, loot, b.position, b.strength * (1.0f + std::max(0.0f, 2.6f - d)));
        }

    // The doors swing; the body's shape follows (shut, swinging, open); cargo comes out and goes back.
    for (ArmoredTruckState& t : m_trucks) {
        if (!t.car)
            continue;
        for (int s = 0; s < 2; ++s) {
            const float d = t.target[s] - t.angle[s];
            const float step = t.speed[s] * dt;
            t.angle[s] = std::abs(d) <= step ? t.target[s] : t.angle[s] + (d > 0 ? step : -step);
        }
        const bool shut = t.angle[0] < 1e-3f && t.angle[1] < 1e-3f;
        const bool open = t.angle[0] > kOpenAngle - 1e-3f && t.angle[1] > kOpenAngle - 1e-3f;
        const vehicles::ArmoredDoors want = shut ? vehicles::ArmoredDoors::Shut
                                          : open ? vehicles::ArmoredDoors::Open
                                                 : vehicles::ArmoredDoors::Swinging;
        if (want != t.shape && t.car->vehicle) {
            const_cast<Car*>(t.car)->vehicle->setBodyBoxes(vehicles::armoredBodyBoxes(want));
            if (want == vehicles::ArmoredDoors::Shut)
                stow(t, loot);
            t.shape = want;
        }
        // Moving with the doors open: wake what's in the hold so it rides (or slides out).
        if (!shut && t.car->vehicle && glm::length(t.car->vehicle->state().velocity) > 0.3f)
            for (const CargoPiece& p : t.cargo)
                if (p.loot)
                    if (const valuables::LootItem* it = loot.item(p.loot); it && it->body >= 0)
                        loot.physics().push(it->body, glm::vec3(0.0f));
    }

    // The player at the back of a stopped truck.
    if (!in.onFoot)
        return;
    ArmoredTruckState* best = nullptr;
    float bestD = kReach;
    for (ArmoredTruckState& t : m_trucks) {
        if (!t.car || !t.car->vehicle)
            continue;
        const glm::vec3 rear = toWorld(*t.car, {0.0f, 0.0f, kHingeZ - 0.55f});
        const float d = glm::length(glm::vec2(in.feet.x - rear.x, in.feet.z - rear.z));
        const glm::vec3 local = toLocal(*t.car, in.feet);
        const bool inHold = vehicles::insideArmoredHold(local + glm::vec3(0, 0.1f, 0));
        if ((d < bestD && std::abs(in.feet.y - rear.y) < 1.5f) || inHold) {
            best = &t;
            bestD = inHold ? 0.0f : d;
        }
    }
    if (!best)
        return;
    ArmoredTruckState& t = *best;
    const bool moving = std::abs(t.car->vehicle->state().forwardSpeed) > 1.0f;
    const bool shut = t.target[0] < 1e-3f;
    if (t.locked) {
        m_prompt = "Rear doors: locked";
        m_detail = "Lockjaw " + std::to_string(t.fleet) + "  -  armored steel, the crew has the keys  -  " + money(t.cargoValue) +
                   " on the manifest";
        if (in.use) {
            m_message = "Locked. Steel doors, a deadbolt and the keys are in the crew's pockets";
            m_messageAge = 0.0f;
        }
        return;
    }
    if (moving)
        return;
    if (t.blown) {
        m_prompt = "The rear doors are blown open";
        m_detail = "Bent on their hinges: climb in and take what's there";
        return;
    }
    m_prompt = shut ? "E  Open the rear doors" : "E  Shut the rear doors";
    m_detail = "Lockjaw " + std::to_string(t.fleet);
    if (in.use)
        setDoors(t, shut, loot);
}

} // namespace sandbox::heists
