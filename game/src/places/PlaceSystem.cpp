#include "places/PlaceSystem.h"

#include "Cars.h"
#include "Pedestrians.h"
#include "Player.h"
#include "Random.h"
#include "Simulation.h"
#include "combat/Combat.h"
#include "combat/Weapons.h"

#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <redline/Log.h>
#include <redline/physics/PhysicsWorld.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <sstream>

namespace sandbox {

namespace {

constexpr float kPi = 3.14159265f;

// The middle of a door's opening, as it stands shut.
glm::vec3 doorCentre(const DoorSpec& d)
{
    const glm::vec3 up{0, 1, 0};
    switch (d.style) {
    case DoorSpec::Style::Overhead: return d.hinge - up * (d.height * 0.5f);
    case DoorSpec::Style::Vault: return d.hinge + d.along * (d.width * 0.5f);
    case DoorSpec::Style::Swing: break;
    }
    return d.hinge + d.along * (d.width * 0.5f) + up * (d.height * 0.5f);
}

std::string dollars(int amount)
{
    std::string digits = std::to_string(std::abs(amount));
    for (int i = int(digits.size()) - 3; i > 0; i -= 3)
        digits.insert(size_t(i), ",");
    return (amount < 0 ? "-$" : "$") + digits;
}

bool isBusiness(const PlaceState& p) { return placeInfo(p.design.id).kind == PlaceKind::Business; }

glm::vec3 siteCentre(const PlaceState& p)
{
    const PlaceSite& s = p.design.site;
    return {(s.x0 + s.x1) * 0.5f, p.design.entrance.y, (s.z0 + s.z1) * 0.5f};
}

float flatDistance(const glm::vec3& a, const glm::vec3& b) { return glm::length(glm::vec2(a.x - b.x, a.z - b.z)); }

const char* placeShortName(PlaceId id)
{
    switch (id) {
    case PlaceId::PortlysBeef: return "Portly's";
    case PlaceId::SevenElevated: return "7-Elevated";
    case PlaceId::ChasedBankHQ: return "Union Lake Bank";
    case PlaceId::MillAveTwoFlat: return "the Mill Ave flat";
    case PlaceId::LorranceBungalow: return "the Lorrance Ave bungalow";
    case PlaceId::PoliceHQ: return "the 1st District";
    case PlaceId::PackersTavern: return "Packers Tavern";
    case PlaceId::KessickYard: return "Kessick Yard";
    case PlaceId::CheckPoint: return "Check Point";
    case PlaceId::BogeyBay: return "Bogey Bay";
    case PlaceId::SweetSpot: return "Sweet Spot";
    case PlaceId::LeadFoot: return "Lead Foot";
    case PlaceId::Grindhouse: return "the Grindhouse";
    default: return "here";
    }
}

} // namespace

PlaceSystem::PlaceSystem(const World& world) : m_world(world)
{
    m_places.resize(size_t(kPlaceCount));
    for (int i = 0; i < kPlaceCount; ++i) {
        PlaceState& p = m_places[size_t(i)];
        const PlaceSite& site = world.placeSite(PlaceId(i));
        if (!site.valid())
            continue;
        p.design = designPlace(world, site);
        p.doors.resize(p.design.doors.size());
        p.spotUsed.assign(p.design.spots.size(), 0);
        p.staffOutAt.assign(p.design.staff.size(), -1.0f);
        char line[260];
        std::snprintf(line, sizeof line,
                      "Place %d %s: plot x %.1f..%.1f z %.1f..%.1f facing %d, front door (%.1f, %.1f, %.1f), inside (%.1f, %.1f, %.1f)",
                      i, placeInfo(PlaceId(i)).name, site.x0, site.x1, site.z0, site.z1, site.facing, p.design.entrance.x,
                      p.design.entrance.y, p.design.entrance.z, p.design.inside.x, p.design.inside.y, p.design.inside.z);
        redline::log::info(line);
    }
}

PlaceSystem::~PlaceSystem() = default;

void PlaceSystem::shutdown(Simulation& sim)
{
    auto& physics = sim.physics();
    for (PlaceState& p : m_places) {
        for (DoorState& d : p.doors)
            if (!d.blocker.IsInvalid()) {
                physics.removeAndDestroy(d.blocker);
                d.blocker = {};
            }
        for (JPH::BodyID b : p.furnitureBodies)
            physics.removeAndDestroy(b);
        p.furnitureBodies.clear();
        for (uint32_t id : p.staffIds)
            if (id)
                sim.pedestrians().removeStaff(id);
        p.staffIds.clear();
        p.staffHere = false;
    }
}

void PlaceSystem::say(const std::string& text)
{
    m_message = text;
    m_messageAge = 0.0f;
}

void PlaceSystem::update(Simulation& sim, const PlaceInput& in, float dt)
{
    m_prompt.clear();
    m_status.clear();
    m_messageAge += dt;
    const Player& player = sim.player();
    const bool inCar = sim.playerCar() != nullptr;
    const glm::vec3 me = inCar ? sim.playerCar()->current.position : player.feet();
    const bool onFoot = !inCar && player.state() == Player::State::OnFoot;

    bool prompted = false;
    for (int i = 0; i < kPlaceCount; ++i) {
        PlaceState& p = m_places[size_t(i)];
        if (p.design.id == PlaceId::None)
            continue;
        const float distance = flatDistance(me, siteCentre(p));
        if (distance > 400.0f && p.incident) { // gone: the place calms down and restocks
            p.incident = 0;
            p.alarm = false;
            p.bell = false;
            std::fill(p.spotUsed.begin(), p.spotUsed.end(), uint8_t(0));
            p.drill = -1.0f;
            p.vaultOpen = false;
        }
        updateStaff(sim, p, distance);
        updateDoors(sim, p, i, me, inCar, dt);
        updateGarage(sim, p, distance);
        updateFurnitureBodies(sim, p, distance);
        if (distance > 80.0f)
            continue;
        if (isBusiness(p))
            updateRobbery(sim, p, in);
        // The vault drill works on its own once set.
        if (p.drill >= 0.0f && !p.vaultOpen) {
            p.drill += dt;
            const float left = 30.0f - p.drill;
            char s[96];
            std::snprintf(s, sizeof s, "Drilling the vault's time lock: %.0f s", std::max(left, 0.0f));
            m_status = s;
            if (left <= 0.0f) {
                p.vaultOpen = true;
                say("The time lock gives. The vault door swings open.");
            }
        }
        if (onFoot && !m_decorating)
            interact(sim, p, i, in, me, dt, prompted);
    }
    if (!prompted) {
        m_progress = -1.0f;
        m_holdPlace = m_holdSpot = -1;
    }
    if (m_decorating) {
        PlaceState& p = m_places[size_t(m_decorPlace)];
        if (!onFoot || flatDistance(me, siteCentre(p)) > 60.0f)
            m_decorating = false;
        else
            decorate(sim, p, in, me);
    }
}

// ---------------------------------------------------------------------------
// Staff

void PlaceSystem::updateStaff(Simulation& sim, PlaceState& p, float distance)
{
    PedestrianSystem& peds = sim.pedestrians();
    const float now = sim.time();
    // Anyone taken down or killed stays out (their post empty) until the next shift.
    for (size_t s = 0; s < p.staffIds.size() && s < p.staffOutAt.size(); ++s) {
        if (p.staffOutAt[s] >= 0.0f || !p.staffIds[s])
            continue;
        const Pedestrian* who = peds.find(p.staffIds[s]);
        if (!who || who->state == Pedestrian::State::Down || (who->state == Pedestrian::State::Ragdoll && who->injury > 0.3f))
            p.staffOutAt[s] = now;
    }
    // A relief shift (and a radio tech) come in while you're away from the building.
    if (distance > 120.0f) {
        for (float& out : p.staffOutAt)
            if (out >= 0.0f && now - out > reliefAfter) {
                out = -1.0f;
                if (p.staffHere) { // the ones lying there go with the coroner; a fresh face at the post next time
                    for (uint32_t id : p.staffIds)
                        if (id)
                            peds.removeStaff(id);
                    p.staffIds.clear();
                    p.staffHere = false;
                }
            }
        if (p.rackWreckedAt >= 0.0f && now - p.rackWreckedAt > reliefAfter)
            p.rackWreckedAt = -1.0f;
    }
    if (!p.staffHere && distance < 90.0f && sim.pedestriansEnabled) {
        p.staffIds.clear();
        for (size_t s = 0; s < p.design.staff.size(); ++s) {
            const StaffPost& post = p.design.staff[s];
            const bool out = s < p.staffOutAt.size() && p.staffOutAt[s] >= 0.0f;
            p.staffIds.push_back(out ? 0u : peds.spawnStaff(post.feet, post.yaw, post.look, post.seat));
        }
        p.staffHere = true;
    } else if (p.staffHere && distance > 140.0f) {
        for (uint32_t id : p.staffIds)
            if (id)
                peds.removeStaff(id);
        p.staffIds.clear();
        p.staffHere = false;
    }
}

DispatchDesk PlaceSystem::dispatchDesk(Simulation& sim) const
{
    DispatchDesk desk;
    const PlaceState& p = m_places[size_t(int(PlaceId::PoliceHQ))];
    if (p.design.id != PlaceId::PoliceHQ)
        return desk; // no HQ in this world: dispatch just works
    desk.known = true;
    desk.radio = p.rackWreckedAt < 0.0f;
    desk.dispatchers = 0;
    for (size_t s = 0; s < p.design.staff.size(); ++s) {
        const StaffPost& post = p.design.staff[s];
        if (post.duty != 1 || (s < p.staffOutAt.size() && p.staffOutAt[s] >= 0.0f))
            continue;
        if (!p.staffHere || s >= p.staffIds.size()) {
            ++desk.dispatchers; // nobody's bothering them
            continue;
        }
        // Here: at the console and working, not hands up, hiding or run off.
        const Pedestrian* who = sim.pedestrians().find(p.staffIds[s]);
        using S = Pedestrian::State;
        if (who && flatDistance(who->position, post.feet) < 4.0f &&
            (who->state == S::Idle || who->state == S::Startled || who->state == S::Investigating || who->state == S::CallingPolice))
            ++desk.dispatchers;
    }
    return desk;
}

bool PlaceSystem::guardComplies(Simulation& sim, const PlaceState& p, int guards) const
{
    for (size_t s = 0; s < p.design.staff.size() && s < p.staffIds.size(); ++s) {
        if (p.design.staff[s].guards != guards)
            continue;
        const Pedestrian* who = sim.pedestrians().find(p.staffIds[s]);
        if (!who)
            return true; // nobody minding it
        return who->state != Pedestrian::State::Idle;
    }
    return true;
}

// ---------------------------------------------------------------------------
// Doors

void PlaceSystem::updateDoors(Simulation& sim, PlaceState& p, int /*index*/, const glm::vec3& me, bool inCar, float dt)
{
    auto& physics = sim.physics();
    const bool business = isBusiness(p);
    const bool robbing = p.incident != 0;
    for (size_t i = 0; i < p.design.doors.size(); ++i) {
        const DoorSpec& spec = p.design.doors[i];
        DoorState& st = p.doors[i];
        switch (spec.lock) {
        case DoorSpec::Lock::Never: st.locked = false; break;
        case DoorSpec::Lock::UntilOwned: st.locked = !p.owned; break;
        case DoorSpec::Lock::VaultDrill: st.locked = !p.vaultOpen; break;
        case DoorSpec::Lock::Always: st.locked = !(business && robbing); break; // staff buzz you through in a hold-up
        }
        const glm::vec3 c = doorCentre(spec);
        const float d = glm::length(me - c);
        bool want = false;
        if (spec.style == DoorSpec::Style::Vault)
            want = !st.locked;
        else if (spec.style == DoorSpec::Style::Overhead)
            want = !st.locked && d < (inCar ? 11.0f : 4.5f);
        else
            want = !st.locked && !inCar && d < 2.4f;
        const float speed = spec.style == DoorSpec::Style::Vault ? 0.12f : spec.style == DoorSpec::Style::Overhead ? 0.45f : 1.8f;
        st.open = want ? std::min(1.0f, st.open + dt * speed) : std::max(0.0f, st.open - dt * speed);

        // Shut and locked: a solid panel in the opening.
        const bool solid = st.locked && st.open < 0.05f;
        if (solid && st.blocker.IsInvalid()) {
            const glm::vec3 up{0, 1, 0};
            const glm::vec3 z = glm::normalize(glm::cross(spec.along, up));
            const glm::quat rot = glm::quat_cast(glm::mat3(spec.along, up, z));
            const float t = std::max(spec.thickness, 0.12f);
            JPH::RefConst<JPH::Shape> shape =
                new JPH::BoxShape(JPH::Vec3(spec.width * 0.5f, spec.height * 0.5f, t * 0.5f), 0.02f);
            st.blocker = physics.addStatic(shape, c, rot);
        } else if (!solid && !st.blocker.IsInvalid()) {
            physics.removeAndDestroy(st.blocker);
            st.blocker = {};
        }
    }
}

// ---------------------------------------------------------------------------
// Robbery

void PlaceSystem::updateRobbery(Simulation& sim, PlaceState& p, const PlaceInput& in)
{
    const combat::Combat& c = sim.combat();
    if (sim.playerCar() || !c.raised() || !combat::isFirearm(c.current()))
        return;
    const PlaceInfo& info = placeInfo(p.design.id);
    PedestrianSystem& peds = sim.pedestrians();
    const glm::vec3 dir = glm::normalize(in.viewDir);
    for (size_t s = 0; s < p.design.staff.size() && s < p.staffIds.size(); ++s) {
        const StaffPost& post = p.design.staff[s];
        if (post.guards < 0)
            continue;
        Pedestrian* who = peds.find(p.staffIds[s]);
        if (!who || (who->state != Pedestrian::State::Idle && who->state != Pedestrian::State::HandsUp &&
                     who->state != Pedestrian::State::Startled))
            continue;
        const glm::vec3 chest = who->position + glm::vec3(0, 1.3f, 0);
        const glm::vec3 to = chest - in.viewPos;
        const float len = glm::length(to);
        if (len > 14.0f || len < 0.3f || glm::dot(to / len, dir) < std::cos(glm::radians(14.0f)))
            continue;
        // A gun on them: hands up, and once it's over they call it in.
        if (!p.incident) {
            p.incident = sim.openIncident();
            p.robbedAt = sim.time();
            say(std::string("Hold-up at ") + placeShortName(p.design.id) + "! Grab the cash.");
        }
        who->state = Pedestrian::State::HandsUp;
        who->stateTime = 0.0f;
        who->threat = sim.player().feet();
        who->fear = 1.0f;
        who->witnessed = p.incident;
        who->witnessedWhat = std::string("an armed robbery at ") + info.name;
        who->witnessedWhere = who->position;
        who->willCall = true;
        who->called = false;
        if (info.robTier >= 3 && !p.alarm) { // banks: a silent alarm under the counter
            p.alarm = true;
            sim.reportCrime(p.incident, who->position, std::string("silent alarm: armed robbery at ") + info.name);
        }
    }
}

// ---------------------------------------------------------------------------
// Prompts and actions

void PlaceSystem::interact(Simulation& sim, PlaceState& p, int index, const PlaceInput& in, const glm::vec3& me, float dt,
                           bool& prompted)
{
    if (prompted)
        return;
    const PlaceInfo& info = placeInfo(p.design.id);
    // The nearest spot in reach.
    int best = -1;
    float bestD = 1e9f;
    for (size_t s = 0; s < p.design.spots.size(); ++s) {
        const Spot& spot = p.design.spots[s];
        if (spot.kind == SpotKind::GarageBay)
            continue;
        const glm::vec3 d = me - spot.position;
        const float flat = glm::length(glm::vec2(d.x, d.z));
        if (flat < spot.radius && std::abs(d.y) < 1.6f && flat < bestD) {
            best = int(s);
            bestD = flat;
        }
    }
    if (best < 0)
        return;
    const Spot& spot = p.design.spots[size_t(best)];
    Random rng(hashOf(m_rng++, 17));

    // Hold E for a moment (taking cash, cracking a safe).
    auto hold = [&](const std::string& label, float seconds) -> bool {
        m_prompt = "Hold E: " + label;
        prompted = true;
        if (m_holdPlace != index || m_holdSpot != best) {
            m_holdPlace = index;
            m_holdSpot = best;
            m_progress = 0.0f;
        }
        if (in.interactHeld)
            m_progress = std::min(1.0f, m_progress + dt / seconds);
        else
            m_progress = std::max(0.0f, m_progress - dt * 0.5f);
        if (m_progress >= 1.0f) {
            m_progress = -1.0f;
            m_holdSpot = -1;
            return true;
        }
        return false;
    };
    auto press = [&](const std::string& label) -> bool {
        m_prompt = "E: " + label;
        prompted = true;
        m_progress = -1.0f;
        return in.interact;
    };
    auto take = [&](int lo, int hi, const char* what) {
        const int amount = rng.range(lo, hi) / 10 * 10;
        m_cash += amount;
        if (spot.kind == SpotKind::Register || spot.kind == SpotKind::TellerDrawer)
            noteSound(PlaceSoundKind::TillOpen, spot.position + glm::vec3(0, 1.0f, 0));
        else if (spot.kind == SpotKind::Safe)
            noteSound(PlaceSoundKind::SafeOpen, spot.position + glm::vec3(0, 0.6f, 0));
        p.spotUsed[size_t(best)] = 1;
        say(std::string("You took ") + dollars(amount) + " from the " + what + ".");
        // Big money goes in a bag, and a bag of cash is something witnesses remember.
        if (amount >= 1000 && sim.carrying().empty())
            sim.setCarrying("black duffel bag");
    };

    switch (spot.kind) {
    case SpotKind::Register:
    case SpotKind::TellerDrawer: {
        const char* what = spot.kind == SpotKind::Register ? "register" : "teller's drawer";
        if (p.spotUsed[size_t(best)]) {
            m_prompt = std::string("The ") + what + " is empty";
            prompted = true;
        } else if (!guardComplies(sim, p, spot.index)) {
            // The 7-Elevated's till also sells things (body/BodyShops): its menu shows instead.
            if (p.design.id == PlaceId::SevenElevated && spot.kind == SpotKind::Register && spot.index == 0)
                break;
            m_prompt = spot.kind == SpotKind::Register ? "Point a gun at the cashier to rob the register"
                                                       : "Point a gun at the teller to empty the drawer";
            prompted = true;
        } else if (hold(std::string("empty the ") + what, spot.kind == SpotKind::Register ? 2.5f : 3.0f)) {
            if (spot.kind == SpotKind::Register)
                take(180, 900, what);
            else
                take(1500, 4200, what);
        }
        break;
    }
    case SpotKind::Safe:
        if (p.spotUsed[size_t(best)]) {
            m_prompt = "The safe is empty";
            prompted = true;
        } else if (hold("crack the safe", 8.0f)) {
            take(2500, 7500, "safe");
        }
        break;
    case SpotKind::VaultDoor:
        if (p.vaultOpen)
            break;
        if (p.drill >= 0.0f) {
            m_prompt = "The drill is working on the time lock";
            prompted = true;
        } else if (press("set the drill on the vault's time lock")) {
            p.drill = 0.0f;
            if (!p.incident)
                p.incident = sim.openIncident();
            if (!p.alarm) {
                p.alarm = true;
                sim.reportCrime(p.incident, spot.position, std::string("vault alarm at ") + info.name);
            }
            p.bell = true;
            say("Drill set. 30 seconds on the time lock - the alarm is ringing.");
        }
        break;
    case SpotKind::CashCart:
        if (!p.vaultOpen)
            break;
        if (p.spotUsed[size_t(best)]) {
            m_prompt = "This cart is empty";
            prompted = true;
        } else if (hold("load the cash into your bag", 3.0f)) {
            take(18000, 32000, "cash cart");
        }
        break;
    case SpotKind::FoodCounter:
        break; // the menu is body/BodyShops' (what you eat feeds the body)
    case SpotKind::BuyHome:
        if (p.owned)
            break;
        if (press(std::string("buy ") + info.name + " for " + dollars(info.price))) {
            if (m_cash < info.price) {
                say("Not enough cash: it's " + dollars(info.price) + ".");
            } else {
                m_cash -= info.price;
                p.owned = true;
                p.furniture = p.design.starterFurniture;
                p.furnitureDirty = true;
                say(std::string("It's yours. Welcome home to ") + info.name + ".");
                persist();
            }
        }
        break;
    case SpotKind::SaveBed:
        if (!p.owned)
            break;
        if (press("sleep 8 hours (saves the game)")) {
            const std::string slept = sim.body().sleep(8.0f);
            if (persist())
                say(slept + " Game saved.");
            else
                say(slept + " (Couldn't write the save file.)");
        }
        break;
    case SpotKind::Decorate:
        if (!p.owned)
            break;
        if (press("furnish your home")) {
            m_decorating = true;
            m_decorPlace = index;
            say("Furniture mode: N / M browse, Z / C turn, Enter buy, Backspace sell back, E done.");
        }
        break;
    case SpotKind::GarageBay: break;
    case SpotKind::PoolTable: // (activities/: the bar games prompt for themselves)
    case SpotKind::Dartboard: break;
    case SpotKind::Shuffleboard: break;
    case SpotKind::BarDice: break;
    case SpotKind::Cornhole: break;
    case SpotKind::ChessTable: break;
    case SpotKind::MiniGolf: break;
    case SpotKind::BattingCage: break;
    case SpotKind::KartTrack: break;
    case SpotKind::SkatePark: break;
    case SpotKind::RadioRack:
        if (p.rackWreckedAt >= 0.0f) {
            m_prompt = "The radio racks are dead: Shy Town dispatch is off the air";
            prompted = true;
        } else if (hold("rip out the radio equipment (dispatch goes off the air)", 5.0f)) {
            p.rackWreckedAt = sim.time();
            say("Cables out, racks dark. The city's 911 room just went off the air. County dispatch will pick it up in a few minutes.");
        }
        break;
    }
}

// ---------------------------------------------------------------------------
// Garages: a car left in a bay of a home you own is kept (and saved).

void PlaceSystem::updateGarage(Simulation& sim, PlaceState& p, float distance)
{
    if (!p.owned)
        return;
    CarSystem& cars = sim.cars();
    auto findCar = [&](uint32_t id) -> Car* {
        for (const auto& c : cars.cars())
            if (c->id == id)
                return c.get();
        return nullptr;
    };
    bool changed = false;
    // Cars in their bays still? (Driven off: no longer kept.)
    for (size_t i = 0; i < p.cars.size();) {
        StoredCar& sc = p.cars[i];
        if (sc.carId) {
            const Car* car = findCar(sc.carId);
            if (!car) {
                sc.carId = 0; // tidied away with the player far off: it comes back when they return
            } else if (flatDistance(car->current.position, sc.position) > 3.5f) {
                p.cars.erase(p.cars.begin() + std::ptrdiff_t(i));
                changed = true;
                continue;
            } else {
                sc.damage = car->damage; // shot or rammed where it stands: kept that way
                sc.miles = car->miles;
            }
        }
        ++i;
    }
    // Bring kept cars back when the player comes near.
    if (distance < 100.0f)
        for (StoredCar& sc : p.cars)
            if (!sc.carId)
                if (Car* car = cars.spawn(sc.model, sc.paint, sc.position + glm::vec3(0, 0.15f, 0), sc.yaw)) {
                    sc.carId = car->id;
                    car->damage = sc.damage;
                    if (sc.miles >= 0.0)
                        car->miles = sc.miles;
                }
    // A car left standing in an empty bay is now kept.
    if (distance < 60.0f) {
        const Car* driving = sim.playerCar();
        for (const Spot& bay : p.design.spots) {
            if (bay.kind != SpotKind::GarageBay)
                continue;
            const bool taken = std::any_of(p.cars.begin(), p.cars.end(), [&](const StoredCar& s) { return s.bay == bay.index; });
            if (taken)
                continue;
            for (const auto& c : cars.cars()) {
                if (c.get() == driving || c->traffic || c->driven || c->slot != 0)
                    continue;
                const glm::vec3 at = c->current.position;
                if (flatDistance(at, bay.position) > bay.radius || std::abs(at.y - bay.position.y) > 2.0f)
                    continue;
                if (glm::length(c->current.position - c->previous.position) > 0.01f)
                    continue; // still rolling
                const bool already = std::any_of(p.cars.begin(), p.cars.end(), [&](const StoredCar& s) { return s.carId == c->id; });
                if (already)
                    continue;
                const glm::vec3 fwd = c->current.rotation * glm::vec3(0, 0, 1);
                StoredCar sc;
                sc.bay = bay.index;
                sc.model = c->model;
                sc.paint = c->paintPick;
                sc.position = at;
                sc.yaw = std::atan2(fwd.x, fwd.z);
                sc.damage = c->damage;
                sc.miles = c->miles;
                sc.carId = c->id;
                p.cars.push_back(sc);
                changed = true;
                say(std::string("Car kept at ") + placeShortName(p.design.id) + " (" +
                    std::to_string(p.cars.size()) + " of " + std::to_string(placeInfo(p.design.id).carSlots) + ").");
                break;
            }
        }
    }
    if (changed)
        persist();
}

// ---------------------------------------------------------------------------
// Furniture

void PlaceSystem::updateFurnitureBodies(Simulation& sim, PlaceState& p, float distance)
{
    auto& physics = sim.physics();
    const bool want = p.owned && distance < 120.0f;
    if (!p.furnitureBodies.empty() && (!want || p.furnitureDirty)) {
        for (JPH::BodyID b : p.furnitureBodies)
            physics.removeAndDestroy(b);
        p.furnitureBodies.clear();
    }
    if (!want || !p.furnitureBodies.empty() || !p.furnitureDirty)
        return;
    p.furnitureDirty = false;
    for (const Fitting& f : p.furniture) {
        const FurnitureInfo& info = furnitureInfo(f.model);
        if (info.hangs)
            continue;
        const glm::vec3 size = furnitureSize(f.model);
        if (size.y < 0.25f || size.x * size.z < 0.04f)
            continue; // too small to bump into
        const glm::vec3 half = glm::max(size * 0.5f - glm::vec3(0.04f), glm::vec3(0.03f));
        JPH::RefConst<JPH::Shape> shape = new JPH::BoxShape(JPH::Vec3(half.x, half.y, half.z), 0.02f);
        const glm::quat rot = glm::angleAxis(f.yaw, glm::vec3(0, 1, 0));
        p.furnitureBodies.push_back(physics.addStatic(shape, f.position + glm::vec3(0, half.y + 0.04f, 0), rot));
    }
}

void PlaceSystem::decorate(Simulation& /*sim*/, PlaceState& p, const PlaceInput& in, const glm::vec3& me)
{
    // Browse the shop's catalogue (pieces with a price).
    std::vector<FurnitureId> forSale;
    for (int i = 0; i < kFurnitureCount; ++i)
        if (furnitureInfo(FurnitureId(i)).price > 0)
            forSale.push_back(FurnitureId(i));
    if (forSale.empty()) {
        m_decorating = false;
        return;
    }
    auto at = std::find(forSale.begin(), forSale.end(), m_decorItem);
    int k = at == forSale.end() ? 0 : int(at - forSale.begin());
    if (in.browse)
        k = (k + in.browse + int(forSale.size())) % int(forSale.size());
    m_decorItem = forSale[size_t(k)];
    if (in.rotate)
        m_decorYaw += float(in.rotate) * kPi / 8.0f;

    // The piece stands a little in front of you, on the floor of the room you're in.
    const FurnitureInfo& info = furnitureInfo(m_decorItem);
    const glm::vec3 size = furnitureSize(m_decorItem);
    glm::vec3 fwd{in.viewDir.x, 0.0f, in.viewDir.z};
    fwd = glm::length(fwd) > 1e-3f ? glm::normalize(fwd) : glm::vec3(0, 0, 1);
    glm::vec3 want = me + fwd * (0.9f + std::max(size.x, size.z) * 0.5f);
    m_ghostValid = false;
    for (const FloorArea& a : p.design.floors) {
        if (me.x < a.min.x - 0.6f || me.x > a.max.x + 0.6f || me.z < a.min.z - 0.6f || me.z > a.max.z + 0.6f ||
            std::abs(me.y - a.min.y) > 1.2f)
            continue;
        const float r = std::max(size.x, size.z) * 0.5f;
        want.x = std::clamp(want.x, a.min.x + std::min(r, (a.max.x - a.min.x) * 0.5f), a.max.x - std::min(r, (a.max.x - a.min.x) * 0.5f));
        want.z = std::clamp(want.z, a.min.z + std::min(r, (a.max.z - a.min.z) * 0.5f), a.max.z - std::min(r, (a.max.z - a.min.z) * 0.5f));
        want.y = info.hangs ? a.max.y - furnitureDrop(m_decorItem) : a.min.y;
        m_ghostValid = true;
        break;
    }
    m_ghost = {m_decorItem, want, m_decorYaw};

    if (in.place) {
        if (!m_ghostValid)
            say("Stand in a room of your home to put furniture down.");
        else if (m_cash < info.price)
            say(std::string("Not enough cash for the ") + info.name + ".");
        else {
            m_cash -= info.price;
            p.furniture.push_back(m_ghost);
            p.furnitureDirty = true;
            say(std::string("Bought: ") + info.name + " (" + dollars(info.price) + ").");
        }
    }
    if (in.remove) {
        int nearest = -1;
        float nd = 1.6f;
        for (size_t i = 0; i < p.furniture.size(); ++i) {
            const float d = glm::length(p.furniture[i].position - want);
            if (d < nd) {
                nd = d;
                nearest = int(i);
            }
        }
        if (nearest >= 0) {
            const FurnitureInfo& sold = furnitureInfo(p.furniture[size_t(nearest)].model);
            const int back = std::max(sold.price / 2, 0);
            m_cash += back;
            p.furniture.erase(p.furniture.begin() + nearest);
            p.furnitureDirty = true;
            say(std::string("Sold back: ") + sold.name + " (" + dollars(back) + ").");
        }
    }
    if (in.interact) {
        m_decorating = false;
        persist();
        say("Furniture mode off. Saved.");
    }
}

void PlaceSystem::litRooms(const glm::vec3& around, float reach, std::vector<redline::Bounds>& out) const
{
    std::vector<std::pair<float, redline::Bounds>> rooms;
    for (const PlaceState& p : m_places)
        for (const redline::Bounds& b : p.design.rooms) {
            const glm::vec3 c = (b.min + b.max) * 0.5f;
            const glm::vec3 half = (b.max - b.min) * 0.5f;
            const glm::vec3 d = glm::max(glm::abs(around - c) - half, glm::vec3(0.0f));
            const float dist = glm::length(d);
            if (dist < reach)
                rooms.push_back({dist, b});
        }
    std::sort(rooms.begin(), rooms.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (const auto& r : rooms)
        out.push_back(r.second);
}

bool PlaceSystem::inRoom(const glm::vec3& p) const
{
    for (const PlaceState& s : m_places)
        for (const redline::Bounds& b : s.design.rooms)
            if (p.x >= b.min.x && p.x <= b.max.x && p.z >= b.min.z && p.z <= b.max.z && p.y >= b.min.y - 0.3f && p.y <= b.max.y)
                return true;
    return false;
}

void PlaceSystem::teleport(Simulation& sim, int index)
{
    if (index < 0 || index >= kPlaceCount || m_places[size_t(index)].design.id == PlaceId::None || sim.playerCar())
        return;
    m_lastTeleport = index;
    const PlaceDesign& d = m_places[size_t(index)].design;
    sim.spawnPlayer(d.entrance + glm::vec3(0, 0.05f, 0), d.entranceYaw);
    say(std::string("Welcome to ") + placeInfo(d.id).name + ".");
}

// ---------------------------------------------------------------------------
// Saving: a small text file next to the game.
//   cash 300000
//   home <place> owned
//   furniture <place> <model> <x> <y> <z> <yaw>
//   car <place> <bay> <model> <paint> <x> <y> <z> <yaw>

bool PlaceSystem::save(const std::string& path) const
{
    std::ofstream f(path, std::ios::trunc);
    if (!f)
        return false;
    f << "redline-save 1\n";
    writeLines(f);
    if (saveExtra)
        saveExtra(f);
    return bool(f);
}

void PlaceSystem::writeLines(std::ostream& f) const
{
    f << "cash " << m_cash << "\n";
    for (int i = 0; i < kPlaceCount; ++i) {
        const PlaceState& p = m_places[size_t(i)];
        if (!p.owned)
            continue;
        f << "home " << i << " owned\n";
        for (const Fitting& ft : p.furniture)
            f << "furniture " << i << " " << int(ft.model) << " " << ft.position.x << " " << ft.position.y << " "
              << ft.position.z << " " << ft.yaw << "\n";
        for (const StoredCar& c : p.cars)
            f << "car " << i << " " << c.bay << " " << c.model << " " << c.paint << " " << c.position.x << " "
              << c.position.y << " " << c.position.z << " " << c.yaw << " " << c.damage << " " << std::fixed << std::setprecision(1) << c.miles
              << std::defaultfloat << std::setprecision(6) << "\n";
    }
}

void PlaceSystem::ownAllHomes()
{
    for (PlaceState& p : m_places)
        if (p.design.id != PlaceId::None && placeInfo(p.design.id).kind == PlaceKind::Home) {
            p.owned = true;
            p.furniture = p.design.starterFurniture;
            p.furnitureDirty = true;
        }
}

bool PlaceSystem::load(const std::string& path)
{
    std::ifstream f(path);
    if (!f)
        return false;
    std::string line;
    bool any = false;
    beginLoad();
    while (std::getline(f, line)) {
        if (loadExtra)
            loadExtra(line);
        if (readLine(line) && line.rfind("cash ", 0) == 0)
            any = true;
    }
    if (any)
        redline::log::info("Loaded the saved game from " + path);
    return any;
}

void PlaceSystem::beginLoad()
{
    for (PlaceState& p : m_places) {
        p.owned = false;
        p.furniture.clear();
        p.cars.clear();
        p.furnitureDirty = true;
    }
}

bool PlaceSystem::readLine(const std::string& line)
{
    std::istringstream s(line);
    std::string what;
    s >> what;
    int i = -1;
    if (what == "cash") {
        s >> m_cash;
        return true;
    }
    if (what == "home") {
        if ((s >> i) && i >= 0 && i < kPlaceCount)
            m_places[size_t(i)].owned = m_places[size_t(i)].design.id != PlaceId::None;
        return true;
    }
    if (what == "furniture") {
        int model = 0;
        Fitting ft;
        if ((s >> i) && i >= 0 && i < kPlaceCount && (s >> model >> ft.position.x >> ft.position.y >> ft.position.z >> ft.yaw) &&
            model >= 0 && model < kFurnitureCount) {
            ft.model = FurnitureId(model);
            m_places[size_t(i)].furniture.push_back(ft);
        }
        return true;
    }
    if (what == "car") {
        StoredCar c;
        if ((s >> i) && i >= 0 && i < kPlaceCount && (s >> c.bay >> c.model >> c.paint >> c.position.x >> c.position.y >> c.position.z >> c.yaw)) {
            if (!(s >> c.damage)) // saves before the damage was kept
                c.damage = 0.0f;
            if (!(s >> c.miles)) // saves before the odometer
                c.miles = -1.0;
            c.damage = std::clamp(c.damage, 0.0f, 1.0f);
            m_places[size_t(i)].cars.push_back(c);
        }
        return true;
    }
    return false;
}

} // namespace sandbox
