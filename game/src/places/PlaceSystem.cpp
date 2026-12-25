#include "places/PlaceSystem.h"

#include "Cars.h"
#include "Pedestrians.h"
#include "Player.h"
#include "Random.h"
#include "Simulation.h"
#include "combat/Combat.h"
#include "combat/Weapons.h"
#include "motion/Activities.h"

#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <redline/Log.h>
#include <redline/physics/PhysicsWorld.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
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
    if (seated())
        leaveSeat(sim, false);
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
    const struct Remember { // (however this step ends)
        glm::vec3 &last, now;
        ~Remember() { last = now; }
    } remember{m_lastMe, me};

    bool prompted = false;
    if (seated()) {
        updateSeat(sim, in, dt);
        prompted = true;
    }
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
        // A cupboard you're looking at comes before the home's own spots (turn away from it for those).
        const bool before = prompted;
        updatePieces(sim, i, p, in, me, onFoot && !m_decorating, dt, prompted);
        if (onFoot && !m_decorating && prompted == before)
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
            say("Furniture mode: N / M browse, Shift + N / M colour, Z / C turn, Enter buy, Backspace sell back, E done.");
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

namespace {
std::string lowerFirst(std::string s)
{
    if (!s.empty() && s[0] >= 'A' && s[0] <= 'Z')
        s[0] = char(s[0] - 'A' + 'a');
    return s;
}
} // namespace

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
    // The catalogue's pieces: solid in the boxes they were made with, so you can put your legs under a table.
    for (const HomePiece& h : p.pieces) {
        const furniture::Piece* piece = cataloguePiece(h.id);
        if (!piece)
            continue;
        const glm::quat rot = glm::angleAxis(h.yaw, glm::vec3(0, 1, 0));
        for (const furniture::SolidBox& b : piece->boxes) {
            const glm::vec3 half = glm::max(b.half, glm::vec3(0.012f));
            const float round = std::min(0.02f, std::min({half.x, half.y, half.z}) * 0.5f);
            JPH::RefConst<JPH::Shape> shape = new JPH::BoxShape(JPH::Vec3(half.x, half.y, half.z), round);
            p.furnitureBodies.push_back(physics.addStatic(shape, h.position + rot * b.centre, rot));
        }
    }
}

void PlaceSystem::setCatalogue(const std::vector<furniture::Piece>* pieces)
{
    m_catalogue = pieces;
    m_decorPiece = pieces && !pieces->empty() ? 0 : -1; // the shop opens on them
    m_decorColour = -1;
    for (PlaceState& p : m_places)
        p.furnitureDirty = true;
}

const furniture::Piece* PlaceSystem::cataloguePiece(const std::string& id) const
{
    if (m_catalogue)
        for (const furniture::Piece& p : *m_catalogue)
            if (p.id == id)
                return &p;
    return nullptr;
}

// Doors, drawers and lids: E opens (or shuts) everything on the piece you stand at and look towards.
void PlaceSystem::updatePieces(Simulation& sim, int place, PlaceState& p, const PlaceInput& in, const glm::vec3& me, bool canUse, float dt, bool& prompted)
{
    if (!p.owned)
        return;
    HomePiece* best = nullptr;
    const furniture::Piece* bestPiece = nullptr;
    float bestScore = 1.3f;
    glm::vec3 look{in.viewDir.x, 0.0f, in.viewDir.z};
    look = glm::length(look) > 1e-3f ? glm::normalize(look) : glm::vec3(0, 0, 1);
    for (HomePiece& h : p.pieces) {
        const furniture::Piece* piece = cataloguePiece(h.id);
        if (!piece || (piece->moving.empty() && piece->seats.empty()))
            continue;
        const bool satOn = m_seatPlace == place && size_t(m_seatPiece) < p.pieces.size() && &p.pieces[size_t(m_seatPiece)] == &h;
        if (h.open.size() != piece->moving.size()) { // new here: shut, its lamps lit, its tip-up seats up
            h.open = piece->resting();
            h.opened.assign(h.open.size(), false);
            for (size_t k = 0; k < h.open.size(); ++k)
                h.opened[k] = h.open[k] > 0.5f;
        }
        if (!satOn && (h.turned != 0.0f || h.spin != 0.0f || h.rock != 0.0f || h.rocking != 0.0f || glm::distance(me, h.position) < 1.5f)) {
            // Brushed past: the top gets pushed round by the way he goes by it.
            glm::vec3 lo, hi;
            piece->extent(lo, hi);
            const glm::vec3 r = me - h.position, v = (me - m_lastMe) / std::max(dt, 1e-3f);
            const float reach = std::max(hi.x - lo.x, hi.z - lo.z) * 0.5f + 0.4f, far = glm::length(glm::vec2(r.x, r.z)), speed = glm::length(v);
            const bool touches = canUse && far < reach && far > 0.1f && speed < 12.0f && std::abs(r.y) < 1.0f;
            const float push = touches ? (r.z * v.x - r.x * v.z) / (far * far) : 0.0f; // the turn he would give it (radians/s)
            moveChair(h, *piece, false, touches ? (push - h.spin) * 5.0f * std::min(speed, 1.0f) : 0.0f, dt);
        }
        for (size_t k = 0; k < h.open.size(); ++k) {
            // Starting quick and easing to its stop.
            const furniture::MovingPart& part = piece->moving[k];
            if (part.swivels()) {
                h.open[k] = h.turned * (part.axis.y > 0.0f ? 1.0f : -1.0f) / (std::abs(part.open - part.closed) > 1e-3f ? part.open - part.closed : 1.0f);
                continue;
            }
            if (part.tips >= 0) { // down under him, up again by its spring
                const bool down = satOn && part.tips == m_seatNumber && !(m_seatLeaving && m_seatT > 0.55f);
                h.open[k] += ((down ? 0.0f : 1.0f) - h.open[k]) * (1.0f - std::exp((down ? -9.0f : -4.0f) * dt));
                continue;
            }
            if (part.lumens > 0.0f) {
                h.open[k] += ((h.opened[k] ? 1.0f : 0.0f) - h.open[k]) * (1.0f - std::exp(-25.0f * dt));
                continue;
            }
            if (part.seat >= 0) { // a cushion: down with his weight, back up slower than it went
                const bool down = satOn && (part.seat == m_seatNumber || part.seat == furniture::MovingPart::kAnySeat) && !m_seatLeaving && m_seatT > 0.6f;
                h.open[k] += ((down ? 1.0f : 0.0f) - h.open[k]) * (1.0f - std::exp((down ? -7.0f : -2.5f) * dt));
                continue;
            }
            if (piece->waits(k, h.opened, h.open))
                continue;
            const float target = h.opened[k] ? 1.0f : 0.0f;
            h.open[k] += (target - h.open[k]) * (1.0f - std::exp(-5.0f * dt));
            if (std::abs(h.open[k] - target) < 0.002f)
                h.open[k] = target;
        }
        if (!canUse || prompted || h.position.y < me.y - 1.2f || h.position.y > me.y + (piece->stands == furniture::Piece::Stands::Floor ? 1.2f : 2.2f))
            continue;
        glm::vec3 lo, hi;
        piece->extent(lo, hi);
        const glm::vec3 local = glm::angleAxis(-h.yaw, glm::vec3(0, 1, 0)) * (me - h.position);
        const glm::vec3 near = glm::clamp(local, lo, hi);
        const float away = glm::length(glm::vec2(local.x - near.x, local.z - near.z));
        const glm::vec3 to = h.position + glm::angleAxis(h.yaw, glm::vec3(0, 1, 0)) * ((lo + hi) * 0.5f) - me;
        const glm::vec3 flat{to.x, 0.0f, to.z};
        if (away < bestScore && (glm::length(flat) < 0.1f || glm::dot(glm::normalize(flat), look) > 0.3f)) {
            bestScore = away;
            best = &h;
            bestPiece = piece;
        }
    }
    if (!best)
        return;
    // The door, drawer or tap he looks at; a piece to sit on needs a straight look at one.
    const glm::quat back = glm::angleAxis(-best->yaw, glm::vec3(0, 1, 0));
    const glm::vec3 eye = glm::distance(in.viewPos, me) < 8.0f ? in.viewPos : me + glm::vec3(0.0f, 1.6f, 0.0f);
    int part = bestPiece->partAt(back * (eye - best->position), back * in.viewDir, best->open, bestPiece->seats.empty());
    // A chest or ottoman to sit on: its shut lid lifts by its front edge; looking at the middle of it, he sits.
    if (part >= 0 && !bestPiece->seats.empty() && bestPiece->moving[size_t(part)].node.find("lid") != std::string::npos && !best->opened[size_t(part)]) {
        const furniture::MovingPart& lid = bestPiece->moving[size_t(part)];
        const glm::vec3 from = back * (eye - best->position), dir = back * in.viewDir;
        if (dir.y < -0.05f) {
            const glm::vec3 on = from + dir * ((lid.hi.y - from.y) / dir.y);
            if (on.z < lid.hi.z - 0.13f && on.z > lid.lo.z && on.x > lid.lo.x && on.x < lid.hi.x)
                part = -1;
        }
    }
    // Looking at a seat with a drawer under it (a sleeper sofa), he sits; the drawer opens by its front.
    if (part >= 0 && in.viewDir.y < -0.05f && bestPiece->moving[size_t(part)].node.find("lid") == std::string::npos) {
        const furniture::MovingPart& under = bestPiece->moving[size_t(part)];
        const glm::vec3 from = back * (eye - best->position), dir = back * in.viewDir;
        for (const furniture::Seat& s : bestPiece->seats) {
            const glm::vec3 on = from + dir * ((s.position.y - from.y) / dir.y);
            if (under.lumens <= 0.0f && under.hi.y < s.position.y && from.y > s.position.y
                && std::abs(on.x - s.position.x) < 0.28f && std::abs(on.z - s.position.z) < 0.28f) {
                part = -1;
                break;
            }
        }
    }
    if (part < 0 && bestPiece->seats.empty())
        return;
    if (part < 0) {
        // The seat he looks at (a pit sofa has them two deep), or else the one nearest to him.
        const glm::quat turn = glm::angleAxis(best->yaw, glm::vec3(0, 1, 0));
        int seat = 0;
        float nearest = 1e9f;
        const glm::vec3 from = back * (eye - best->position), dir = back * in.viewDir;
        for (size_t k = 0; k < bestPiece->seats.size(); ++k) {
            const float d = flatDistance(me, best->position + turn * bestPiece->seats[k].position);
            const glm::vec3& at = bestPiece->seats[k].position;
            const glm::vec3 on = from + dir * (dir.y < -0.05f ? (at.y - from.y) / dir.y : 0.0f);
            const float aimed = dir.y < -0.05f && from.y > at.y ? glm::length(glm::vec2(on.x - at.x, on.z - at.z)) : 1e9f;
            const float score = aimed < 0.45f ? aimed - 100.0f : d;
            if (score < nearest) {
                nearest = score;
                seat = int(k);
            }
        }
        m_prompt = "E: sit on the " + lowerFirst(bestPiece->name);
        m_progress = -1.0f;
        prompted = true;
        if (in.interact) {
            const furniture::Seat& s = bestPiece->seats[size_t(seat)];
            m_seatPlace = place;
            m_seatPiece = int(best - p.pieces.data());
            m_seatNumber = seat;
            m_seatAt = best->position + turn * s.position;
            m_seatYaw = best->yaw + s.yaw + best->turned;
            m_seatTurned = best->turned;
            m_seatRising = false;
            m_seatFrom = me;
            m_seatFromYaw = sim.player().yaw();
            m_seatT = m_seatTime = 0.0f;
            m_seatLeaving = false;
            sim.player().enterCar();
        }
        return;
    }
    m_prompt = std::string("E: ") + bestPiece->moving[size_t(part)].action(best->opened[size_t(part)]);
    m_progress = -1.0f;
    prompted = true;
    if (in.interact)
        bestPiece->work(size_t(part), !best->opened[size_t(part)], best->opened);
}

void PlaceSystem::shownRoom(int place, glm::vec3& lo, glm::vec3& hi) const
{
    float most = 0.0f;
    for (const FloorArea& a : m_places[size_t(place)].design.floors) {
        const float area = (a.max.x - a.min.x) * (a.max.z - a.min.z);
        if (area > most) {
            most = area;
            lo = a.min;
            hi = a.max;
        }
    }
}

void PlaceSystem::moveChair(HomePiece& h, const furniture::Piece& piece, bool sat, float push, float dt) const
{
    if (std::any_of(piece.moving.begin(), piece.moving.end(), [](const furniture::MovingPart& p) { return p.swivels(); })) {
        h.spin = std::clamp(h.spin + push * dt, -6.0f, 6.0f) * std::exp((sat ? -2.0f : -0.9f) * dt);
        if (std::abs(h.spin) < 0.01f && push == 0.0f)
            h.spin = 0.0f;
        h.turned = std::remainder(h.turned + h.spin * dt, 2.0f * kPi);
    }
    if (piece.rockRadius > 0.0f) {
        // It swings to and fro like a pendulum; someone in it leans it back a little and keeps it going with his feet.
        const bool rocks = sat && !m_seatLeaving && !m_seatRising && m_seatT >= 1.0f;
        const float w = 2.0f * kPi / 1.9f, drag = sat && !rocks ? 6.0f : 0.8f;
        const float rest = rocks ? piece.rockBack * 0.25f : 0.0f;
        const float drive = rocks ? drag * w * piece.rockBack * 0.35f * std::cos(w * m_seatTime) * std::min(m_seatTime * 0.5f, 1.0f) : 0.0f;
        h.rocking += (-w * w * (h.rock - rest) - drag * h.rocking + drive) * dt;
        h.rock += h.rocking * dt;
        if (h.rock > piece.rockBack || h.rock < -piece.rockForward) {
            h.rock = std::clamp(h.rock, -piece.rockForward, piece.rockBack);
            h.rocking = 0.0f;
        }
        if (std::abs(h.rock) < 1e-4f && std::abs(h.rocking) < 1e-3f && !sat)
            h.rock = h.rocking = 0.0f;
    }
}

// Teo on a seat: down onto it (turning as he goes), sitting, and up again to where he stood.
void PlaceSystem::updateSeat(Simulation& sim, const PlaceInput& in, float dt)
{
    using redline::physics::HumanoidPose;
    Player& player = sim.player();
    if (player.state() != Player::State::InCar || sim.playerCar()) { // something else took him
        m_seatPlace = -1;
        return;
    }
    PlaceState& p = m_places[size_t(m_seatPlace)];
    const furniture::Piece* piece = size_t(m_seatPiece) < p.pieces.size() ? cataloguePiece(p.pieces[size_t(m_seatPiece)].id) : nullptr;
    if (!piece || size_t(m_seatNumber) >= piece->seats.size()) {
        leaveSeat(sim, false);
        return;
    }
    // The chair under him: it turns as he looks round, and turns back before he gets up.
    HomePiece& chair = p.pieces[size_t(m_seatPiece)];
    const furniture::Seat& seat = piece->seats[size_t(m_seatNumber)];
    const auto top = std::find_if(piece->moving.begin(), piece->moving.end(), [](const furniture::MovingPart& m) { return m.swivels(); });
    const bool settled = m_seatT >= 1.0f && !m_seatLeaving;
    const float lookYaw = std::atan2(in.viewDir.x, in.viewDir.z);
    m_seatLook = settled ? m_seatLook + std::remainder(lookYaw - m_seatLookFrom, 2.0f * kPi) : 0.0f;
    m_seatLookFrom = lookYaw;
    float push = 0.0f;
    if (settled && top != piece->moving.end()) {
        const float to = std::remainder((m_seatRising ? 0.0f : m_seatLook) - (chair.turned - m_seatTurned), 2.0f * kPi);
        const float slack = m_seatRising ? 0.0f : 0.3f; // (his head turns that far by itself)
        const float off = to > slack ? to - slack : to < -slack ? to + slack : 0.0f;
        push = 14.0f * std::clamp(off, -1.0f, 1.0f) - 5.0f * chair.spin;
    } else if (!settled) {
        push = -8.0f * chair.spin;
    }
    moveChair(chair, *piece, true, push, dt);
    glm::mat3 tip(1.0f);
    glm::vec3 slid(0.0f), at = seat.position;
    if (top != piece->moving.end())
        at = top->pivot + glm::angleAxis(chair.turned, glm::vec3(0, 1, 0)) * (at - top->pivot);
    if (piece->rockRadius > 0.0f)
        piece->rockPose(chair.rock, tip, slid);
    m_seatAt = chair.position + glm::angleAxis(chair.yaw, glm::vec3(0, 1, 0)) * (tip * at + slid);
    m_seatYaw = chair.yaw + seat.yaw + chair.turned;
    constexpr uint32_t kSeed = 7;
    const float scale = player.rig().height() / 1.78f, hip = player.hipHeight();
    const float floor = p.pieces[size_t(m_seatPiece)].position.y;
    const glm::vec3 up(0, 1, 0);
    const glm::quat facing = glm::angleAxis(m_seatYaw, up);
    const glm::quat leaning = glm::angleAxis(chair.yaw, up) * glm::quat_cast(tip) * glm::angleAxis(-chair.yaw, up);
    const glm::vec3 seatHips = m_seatAt + leaning * up * (0.09f * scale);

    HumanoidPose pose;
    glm::vec3 hips = seatHips;
    glm::quat turn = leaning * facing;
    if (!m_seatLeaving && m_seatT >= 1.0f) {
        m_seatTime += dt;
        HumanoidPose down;
        motion::activityPose(motion::Activity::Sit, m_seatTime, kSeed, pose);
        // Out of the end of sitting down into how he sits.
        if (const float w = 1.0f - m_seatTime / 0.5f; w > 0.0f && motion::sitDownPose(1.0f, down))
            for (size_t b = 0; b < pose.local.size(); ++b)
                pose.local[b] = glm::slerp(pose.local[b], down.local[b], w);
        m_prompt = "E: get up";
        m_progress = -1.0f;
        m_seatRising = m_seatRising || in.interact;
        const bool still = std::abs(std::remainder(chair.turned - m_seatTurned, 2.0f * kPi)) < 0.08f && std::abs(chair.spin) < 0.6f &&
                           std::abs(chair.rock) < 0.02f && std::abs(chair.rocking) < 0.15f;
        if (m_seatRising && still) {
            m_seatRising = false;
            m_seatLeaving = true;
            m_seatT = 0.0f;
        }
    } else {
        m_seatT = std::min(1.0f, m_seatT + dt / std::max(0.4f, m_seatLeaving ? motion::standUpSeconds() : motion::sitDownSeconds()));
        const float t = m_seatT;
        HumanoidPose seated; // the clip's own seated end
        const bool clips = m_seatLeaving ? motion::standUpPose(t, pose) && motion::standUpPose(0.0f, seated)
                                         : motion::sitDownPose(t, pose) && motion::sitDownPose(1.0f, seated);
        // His feet: where the clip has them with its hips on the seat, blended from (or to) where he stood.
        const float standing = m_seatLeaving ? t : 1.0f - t;
        const float away = glm::smoothstep(0.55f, 1.0f, standing), high = std::clamp((1.0f - standing) * 1.6f, 0.0f, 1.0f);
        turn = glm::slerp(facing, glm::angleAxis(m_seatLeaving ? m_seatYaw : m_seatFromYaw, up), away);
        if (clips) {
            const glm::vec3 end = facing * glm::vec3(seated.pelvisOffset.x, 0.0f, seated.pelvisOffset.z);
            glm::vec3 feet{m_seatAt.x - end.x, floor, m_seatAt.z - end.z};
            feet = glm::mix(feet, glm::vec3(m_seatFrom.x, floor, m_seatFrom.z), away);
            hips = feet + up * (hip + pose.pelvisOffset.y) + turn * glm::vec3(pose.pelvisOffset.x, 0.0f, pose.pelvisOffset.z);
            hips.y += (seatHips.y - floor - hip - seated.pelvisOffset.y) * high;
        } else {
            hips = glm::mix(seatHips, glm::vec3(m_seatFrom.x, floor + hip, m_seatFrom.z), standing);
        }
        if (m_seatLeaving && t >= 1.0f) {
            leaveSeat(sim, true);
            return;
        }
    }
    pose.pelvisOffset = glm::vec3(0.0f); // (it's in `hips`)
    player.placePosed(pose, hips, turn);
}

void PlaceSystem::showSeated(Simulation& sim, int place, int piece)
{
    PlaceState& p = m_places[size_t(place)];
    const furniture::Piece* what = piece >= 0 && size_t(piece) < p.pieces.size() ? cataloguePiece(p.pieces[size_t(piece)].id) : nullptr;
    if (!what || what->seats.empty())
        return;
    const HomePiece& h = p.pieces[size_t(piece)];
    const glm::quat turn = glm::angleAxis(h.yaw, glm::vec3(0, 1, 0));
    m_seatPlace = place;
    m_seatPiece = piece;
    m_seatNumber = 0;
    m_seatAt = h.position + turn * what->seats[0].position;
    m_seatYaw = h.yaw + what->seats[0].yaw + h.turned;
    m_seatTurned = h.turned;
    m_seatRising = false;
    m_seatFrom = m_seatAt + glm::angleAxis(m_seatYaw, glm::vec3(0, 1, 0)) * glm::vec3(0.0f, 0.0f, 0.8f);
    m_seatFrom.y = h.position.y;
    m_seatFromYaw = m_seatYaw;
    m_seatT = m_seatTime = 0.0f;
    m_seatLeaving = false;
    sim.spawnPlayer(m_seatFrom + glm::vec3(0.0f, 0.05f, 0.0f), m_seatYaw);
    sim.player().enterCar();
}

void PlaceSystem::leaveSeat(Simulation& sim, bool standUp)
{
    if (sim.player().state() == Player::State::InCar && !sim.playerCar())
        sim.player().exitCar(m_seatFrom, standUp ? m_seatYaw : m_seatFromYaw, glm::vec3(0.0f));
    m_seatPlace = -1;
}

float PlaceSystem::topAt(const PlaceState& p, float x, float z, float floor) const
{
    float top = floor;
    for (const HomePiece& h : p.pieces) {
        const furniture::Piece* piece = cataloguePiece(h.id);
        if (!piece || piece->stands != furniture::Piece::Stands::Floor || std::abs(h.position.y - floor) > 0.3f)
            continue;
        const glm::vec3 local = glm::angleAxis(-h.yaw, glm::vec3(0, 1, 0)) * (glm::vec3(x, 0.0f, z) - glm::vec3(h.position.x, 0.0f, h.position.z));
        for (const furniture::SolidBox& b : piece->boxes)
            if (std::abs(local.x - b.centre.x) < b.half.x && std::abs(local.z - b.centre.z) < b.half.z)
                top = std::max(top, h.position.y + b.centre.y + b.half.y);
    }
    return top;
}

void PlaceSystem::showPieces(int place, const std::vector<std::string>& ids)
{
    if (place < 0 || place >= kPlaceCount || m_places[size_t(place)].design.floors.empty())
        return;
    PlaceState& p = m_places[size_t(place)];
    p.owned = true;
    p.furniture.clear();
    p.pieces.clear();
    p.furnitureDirty = true;
    FloorArea room;
    shownRoom(place, room.min, room.max);
    // Backs to the far wall, then to the near one.
    float x = room.min.x + 0.3f;
    bool farWall = true;
    for (const std::string& what : ids) {
        const size_t colon = what.find(':');
        const furniture::Piece* piece = cataloguePiece(what.substr(0, colon));
        if (!piece)
            continue;
        glm::vec3 lo, hi;
        piece->extent(lo, hi);
        if (piece->stands == furniture::Piece::Stands::Top && !p.pieces.empty()) {
            // On the piece before it, a little to one side of the middle; the next one on the other side.
            size_t on = p.pieces.size() - 1;
            float side = -1.0f;
            while (on > 0 && cataloguePiece(p.pieces[on].id)->stands == furniture::Piece::Stands::Top) {
                --on;
                side = -side;
            }
            glm::vec3 a, b;
            cataloguePiece(p.pieces[on].id)->extent(a, b);
            HomePiece h;
            h.id = piece->id;
            h.variant = colon != std::string::npos ? what.substr(colon + 1) : std::string();
            h.yaw = p.pieces[on].yaw;
            h.position = p.pieces[on].position + glm::angleAxis(h.yaw, glm::vec3(0, 1, 0)) * glm::vec3((a.x + b.x) * 0.5f + side * (b.x - a.x) * 0.25f, 0.0f, (a.z + b.z) * 0.5f);
            h.position.y = topAt(p, h.position.x, h.position.z, room.min.y);
            p.pieces.push_back(h);
            continue;
        }
        const float w = hi.x - lo.x;
        if (x + w > room.max.x - 0.2f) {
            if (!farWall)
                break;
            farWall = false;
            x = room.min.x + 0.3f;
        }
        HomePiece h;
        h.id = piece->id;
        if (colon != std::string::npos)
            h.variant = what.substr(colon + 1);
        h.yaw = farWall ? kPi : 0.0f;
        h.position = {farWall ? x + hi.x : x - lo.x, room.min.y, farWall ? room.max.z - 0.12f + lo.z : room.min.z + 0.12f - lo.z};
        if (piece->stands == furniture::Piece::Stands::Wall) {
            h.position.y += piece->wallHeight;
            h.position.z = farWall ? room.max.z - 0.01f + lo.z : room.min.z + 0.01f - lo.z;
        } else if (piece->stands == furniture::Piece::Stands::Ceiling) {
            h.position = {h.position.x, room.max.y - hi.y, (room.min.z + room.max.z) * 0.5f};
        }
        p.pieces.push_back(h);
        x += w + 0.35f;
    }
}

glm::vec4 PlaceSystem::showLayout(int place, const std::string& file)
{
    if (place < 0 || place >= kPlaceCount || m_places[size_t(place)].design.floors.empty())
        return glm::vec4(0.0f);
    PlaceState& p = m_places[size_t(place)];
    p.owned = true;
    p.furniture.clear();
    p.pieces.clear();
    p.furnitureDirty = true;
    const std::vector<FloorArea>& areas = p.design.floors;
    for (size_t i = 0; i < areas.size(); ++i) {
        std::ostringstream s;
        s << "Floor area " << i << ": x " << areas[i].min.x << ".." << areas[i].max.x << " z " << areas[i].min.z << ".." << areas[i].max.z << " y " << areas[i].min.y << ".." << areas[i].max.y;
        redline::log::info(s.str());
    }
    glm::vec4 stand{(areas[0].min.x + areas[0].max.x) * 0.5f, areas[0].min.y, (areas[0].min.z + areas[0].max.z) * 0.5f, 0.0f};
    std::ifstream in(file);
    if (!in)
        redline::log::warn("No layout file " + file);
    for (std::string line; std::getline(in, line);) {
        std::istringstream words(line);
        std::string word, what;
        size_t area = 0;
        float x = 0.0f, z = 0.0f, degrees = 0.0f;
        if (!(words >> word) || word[0] == '#')
            continue;
        const bool piece = word == "piece";
        if (!(words >> area) || (piece && !(words >> what)) || !(words >> x >> z >> degrees) || area >= areas.size() || (!piece && word != "stand")) {
            redline::log::warn("Layout: can't read \"" + line + "\"");
            continue;
        }
        const FloorArea& a = areas[area];
        const glm::vec3 at{(a.min.x + a.max.x) * 0.5f + x, a.min.y, (a.min.z + a.max.z) * 0.5f + z};
        if (!piece) {
            stand = glm::vec4(at, glm::radians(degrees));
            continue;
        }
        const size_t colon = what.find(':');
        const furniture::Piece* made = cataloguePiece(what.substr(0, colon));
        if (!made) {
            redline::log::warn("Layout: no piece called " + what);
            continue;
        }
        HomePiece h;
        h.id = made->id;
        if (colon != std::string::npos)
            h.variant = what.substr(colon + 1);
        h.position = at;
        h.yaw = glm::radians(degrees);
        glm::vec3 lo, hi;
        made->extent(lo, hi);
        if (made->stands == furniture::Piece::Stands::Wall)
            h.position.y += made->wallHeight;
        else if (made->stands == furniture::Piece::Stands::Ceiling)
            h.position.y = a.max.y - hi.y;
        else if (made->stands == furniture::Piece::Stands::Top)
            h.position.y = topAt(p, at.x, at.z, a.min.y);
        p.pieces.push_back(h);
    }
    return stand;
}

void PlaceSystem::decorate(Simulation& /*sim*/, PlaceState& p, const PlaceInput& in, const glm::vec3& me)
{
    // Browse the shop's catalogue (pieces with a price).
    std::vector<FurnitureId> forSale;
    for (int i = 0; i < kFurnitureCount; ++i)
        if (furnitureInfo(FurnitureId(i)).price > 0)
            forSale.push_back(FurnitureId(i));
    // The hand-built catalogue comes first, the older models after it.
    const int handBuilt = m_catalogue ? int(m_catalogue->size()) : 0;
    const int total = handBuilt + int(forSale.size());
    if (total == 0) {
        m_decorating = false;
        return;
    }
    int k = m_decorPiece;
    if (k < 0 || k >= handBuilt) {
        const auto at = std::find(forSale.begin(), forSale.end(), m_decorItem);
        k = handBuilt + (at == forSale.end() ? 0 : int(at - forSale.begin()));
        if (k >= total)
            k = 0;
    }
    if (in.browse) {
        k = (k + in.browse + total) % total;
        m_decorColour = -1;
    }
    m_decorPiece = k < handBuilt ? k : -1;
    if (m_decorPiece < 0)
        m_decorItem = forSale[size_t(k - handBuilt)];
    const furniture::Piece* piece = m_decorPiece >= 0 ? &(*m_catalogue)[size_t(m_decorPiece)] : nullptr;
    if (piece && in.colour) {
        const int n = int(piece->variants.size()) + 1;
        m_decorColour = (m_decorColour + 1 + in.colour + n) % n - 1;
    }
    if (in.rotate)
        m_decorYaw += float(in.rotate) * kPi / 8.0f;

    // The piece stands a little in front of you, on the floor of the room you're in.
    const FurnitureInfo& info = furnitureInfo(m_decorItem);
    const char* name = piece ? piece->name.c_str() : info.name;
    const int price = piece ? piece->price : info.price;
    const bool hangs = !piece && info.hangs;
    glm::vec3 size = furnitureSize(m_decorItem), middle{0.0f};
    if (piece) {
        glm::vec3 lo, hi;
        piece->extent(lo, hi);
        size = hi - lo;
        middle = (lo + hi) * 0.5f;
    }
    glm::vec3 fwd{in.viewDir.x, 0.0f, in.viewDir.z};
    fwd = glm::length(fwd) > 1e-3f ? glm::normalize(fwd) : glm::vec3(0, 0, 1);
    glm::vec3 want = me + fwd * (0.9f + std::max(size.x, size.z) * 0.5f);
    m_ghostValid = false;
    for (const FloorArea& a : p.design.floors) {
        if (me.x < a.min.x - 0.6f || me.x > a.max.x + 0.6f || me.z < a.min.z - 0.6f || me.z > a.max.z + 0.6f ||
            std::abs(me.y - a.min.y) > 1.2f)
            continue;
        // As it's turned, so a long piece can stand right against a wall.
        const float c = std::abs(std::cos(m_decorYaw)), s = std::abs(std::sin(m_decorYaw));
        const float rx = std::min(0.5f * (size.x * c + size.z * s), (a.max.x - a.min.x) * 0.5f);
        const float rz = std::min(0.5f * (size.x * s + size.z * c), (a.max.z - a.min.z) * 0.5f);
        const glm::vec3 off = glm::angleAxis(m_decorYaw, glm::vec3(0, 1, 0)) * glm::vec3(middle.x, 0.0f, middle.z);
        want.x = std::clamp(want.x, a.min.x + rx, a.max.x - rx) - off.x;
        want.z = std::clamp(want.z, a.min.z + rz, a.max.z - rz) - off.z;
        want.y = hangs ? a.max.y - furnitureDrop(m_decorItem) : a.min.y;
        if (piece && piece->stands == furniture::Piece::Stands::Ceiling) {
            want.y = a.max.y - (middle.y + size.y * 0.5f);
        } else if (piece && piece->stands == furniture::Piece::Stands::Top) {
            want.y = topAt(p, want.x + off.x, want.z + off.z, a.min.y);
        } else if (piece && piece->stands == furniture::Piece::Stands::Wall) {
            // On the wall he looks at, its back flat against it, sliding along as he looks round.
            const float tx = std::abs(fwd.x) > 1e-4f ? ((fwd.x > 0.0f ? a.max.x : a.min.x) - me.x) / fwd.x : 1e9f;
            const float tz = std::abs(fwd.z) > 1e-4f ? ((fwd.z > 0.0f ? a.max.z : a.min.z) - me.z) / fwd.z : 1e9f;
            const glm::vec3 at = me + fwd * std::max(std::min(tx, tz), 0.0f);
            const float half = size.x * 0.5f, back = 0.01f - (middle.z - size.z * 0.5f);
            if (tx < tz) {
                m_decorYaw = fwd.x > 0.0f ? -kPi * 0.5f : kPi * 0.5f;
                want.x = fwd.x > 0.0f ? a.max.x - back : a.min.x + back;
                want.z = std::clamp(at.z, std::min(a.min.z + half, a.max.z - half), std::max(a.min.z + half, a.max.z - half));
            } else {
                m_decorYaw = fwd.z > 0.0f ? kPi : 0.0f;
                want.z = fwd.z > 0.0f ? a.max.z - back : a.min.z + back;
                want.x = std::clamp(at.x, std::min(a.min.x + half, a.max.x - half), std::max(a.min.x + half, a.max.x - half));
            }
            want.y = a.min.y + piece->wallHeight;
        }
        m_ghostValid = true;
        break;
    }
    m_ghost = {m_decorItem, want, m_decorYaw};
    if (piece)
        m_ghostPiece = {piece->id, m_decorColour >= 0 ? piece->variants[size_t(m_decorColour)].name : std::string(), want, m_decorYaw, {}, {}};

    if (in.place) {
        if (!m_ghostValid)
            say("Stand in a room of your home to put furniture down.");
        else if (m_cash < price)
            say(std::string("Not enough cash for the ") + name + ".");
        else {
            m_cash -= price;
            if (piece)
                p.pieces.push_back(m_ghostPiece);
            else
                p.furniture.push_back(m_ghost);
            p.furnitureDirty = true;
            say(std::string("Bought: ") + name + " (" + dollars(price) + ").");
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
        int nearestPiece = -1;
        for (size_t i = 0; i < p.pieces.size(); ++i) {
            const float d = glm::length(p.pieces[i].position - want);
            if (d < nd) {
                nd = d;
                nearestPiece = int(i);
            }
        }
        if (nearestPiece >= 0) {
            const furniture::Piece* sold = cataloguePiece(p.pieces[size_t(nearestPiece)].id);
            const int back = sold ? sold->price / 2 : 0;
            const std::string what = sold ? sold->name : p.pieces[size_t(nearestPiece)].id;
            m_cash += back;
            p.pieces.erase(p.pieces.begin() + nearestPiece);
            p.furnitureDirty = true;
            say("Sold back: " + what + " (" + dollars(back) + ").");
        } else if (nearest >= 0) {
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
//   piece <place> <id> <variant, or -> <x> <y> <z> <yaw>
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
        for (const HomePiece& h : p.pieces)
            f << "piece " << i << " " << h.id << " " << (h.variant.empty() ? "-" : h.variant) << " " << h.position.x << " "
              << h.position.y << " " << h.position.z << " " << h.yaw << "\n";
        for (const StoredCar& c : p.cars)
            f << "car " << i << " " << c.bay << " " << c.model << " " << c.paint << " " << c.position.x << " "
              << c.position.y << " " << c.position.z << " " << c.yaw << " " << c.damage << "\n";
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
        p.pieces.clear();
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
    if (what == "piece") { // (kept even if the catalogue hasn't got it just now: it comes back with it)
        HomePiece h;
        if ((s >> i) && i >= 0 && i < kPlaceCount && (s >> h.id >> h.variant >> h.position.x >> h.position.y >> h.position.z >> h.yaw)) {
            if (h.variant == "-")
                h.variant.clear();
            m_places[size_t(i)].pieces.push_back(h);
        }
        return true;
    }
    if (what == "car") {
        StoredCar c;
        if ((s >> i) && i >= 0 && i < kPlaceCount && (s >> c.bay >> c.model >> c.paint >> c.position.x >> c.position.y >> c.position.z >> c.yaw)) {
            if (!(s >> c.damage)) // saves before the damage was kept
                c.damage = 0.0f;
            c.damage = std::clamp(c.damage, 0.0f, 1.0f);
            m_places[size_t(i)].cars.push_back(c);
        }
        return true;
    }
    return false;
}

} // namespace sandbox
