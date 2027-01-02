// Aircraft in the simulation (fleet F6): walking aboard up the airstairs and about the cabin while it flies,
// sitting down, taking the captain's seat and flying it. (Members of Simulation, kept here with the aircraft code.)

#include "Simulation.h"
#include "water/Boats.h"

#include <redline/Log.h>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox {

using redline::physics::BoneCount;
using redline::physics::RayHit;

namespace {

// What a seat is called in a prompt.
std::string seatWords(const std::string& seat)
{
    if (seat == "seat_captain")
        return "take the captain's seat";
    if (seat == "seat_pilot")
        return "take the pilot's seat";
    if (seat == "seat_copilot" || seat == "seat_first_officer")
        return "take the right-hand seat";
    if (seat == "seat_passenger")
        return "take the passenger seat";
    if (seat.rfind("seat_cabin", 0) == 0)
        return "take a seat in the cabin";
    if (seat == "seat_lounge")
        return "sit down in the lounge";
    if (seat == "seat_first")
        return "take a first class seat";
    return "take a seat";
}

} // namespace

aircraft::Aircraft* Simulation::parkAircraft(int model, glm::vec2 ground, float yaw)
{
    m_collision->preload({ground.x, 0.0f, ground.y}, 120.0f);
    const RayHit hit = m_physics->castRay({ground.x, 600.0f, ground.y}, {ground.x, -80.0f, ground.y});
    const float y = hit.hit ? hit.point.y : m_world->groundHeight(ground);
    return m_aircraft->spawnParked(model, {ground.x, y, ground.y}, yaw);
}

aircraft::Aircraft* Simulation::parkAtStand(int model, glm::vec2 noseWheel, glm::vec2 facing)
{
    const glm::vec2 at = m_aircraft->originForNoseWheel(model, noseWheel, facing);
    aircraft::Aircraft* a = parkAircraft(model, at, std::atan2(facing.x, facing.y));
    if (a) {
        // (At a gate the bridge or the stairs come to a shut door, and the gate agent opens it.)
        a->doorWanted = false;
        a->door = 0.0f;
    }
    return a;
}

bool Simulation::startFlight(aircraft::Aircraft& a, const aircraft::FlightPlan& plan)
{
    if (a.wrecked || a.id == m_pilotAircraft)
        return false;
    a.arrivedAt.clear();
    a.doorWanted = false;
    a.pilot.gentle = m_cabinAircraft == a.id;
    aircraft::FlightPlan p = plan;
    if (glm::length(p.arrivalFacing) > 1e-4f) {
        // Onto the gate's mark: 60 m straight in along the way the nose points there, then the mark itself.
        const glm::vec2 f = glm::normalize(p.arrivalFacing);
        const glm::vec2 at = m_aircraft->originForNoseWheel(a.model, p.arrivalNoseWheel, f);
        p.taxiIn.push_back(at - f * 60.0f);
        p.taxiIn.push_back(at);
    }
    a.pilot.fly(a, p);
    if (!a.pilot.engaged())
        return false;
    if (m_seatAircraft == a.id || m_cabinAircraft == a.id)
        m_messages.push_back("Pilot: \"Cabin crew, doors to automatic and cross-check.\"");
    return true;
}

void Simulation::putPlayerInCockpit(aircraft::Aircraft& a)
{
    seatPlayerInAircraft(a, m_aircraft->design(a).captainSeat);
}

void Simulation::seatPlayerInAircraft(aircraft::Aircraft& a, const std::string& seat)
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
    m_aircraft->ensureCabin(a);
    m_player->ignoreBodies({a.body});
    m_player->enterCar();
    m_seatAircraft = a.id;
    m_seatName = seat;
    m_cabinAircraft = a.id;
    m_pilotAircraft = seat == m_aircraft->design(a).captainSeat ? a.id : 0;
    a.piloted = m_pilotAircraft != 0;
    if (a.piloted && a.pilot.engaged()) {
        // The crew's pilot hands over (and stays on the flight deck, ready to take it back).
        a.pilot.standDown();
        m_messages.push_back("Pilot: \"Your aircraft.\" You have the controls (Y hands them back).");
    }
    if (seat == m_aircraft->design(a).proneSeat)
        m_player->lieProne(m_aircraft->seatHips(a, seat), m_aircraft->seatRotation(a, seat));
    else if (m_pilotAircraft)
        m_player->sitIn(m_aircraft->seatHips(a, seat), m_aircraft->seatRotation(a, seat));
    else
        m_player->sitInAsPassenger(m_aircraft->seatHips(a, seat), m_aircraft->seatRotation(a, seat));
    for (int b = 0; b < BoneCount; ++b)
        m_playerBones[size_t(b)].previous = m_playerBones[size_t(b)].current = m_player->bones()[size_t(b)];
    redline::log::info(std::string(m_pilotAircraft ? "Flying" : "Seated in") + " the " + m_aircraft->design(a).name);
}

void Simulation::standPlayerInAircraft(aircraft::Aircraft& a, const glm::vec3& local, float yaw)
{
    m_aircraft->ensureCabin(a);
    if (m_seatAircraft) {
        if (aircraft::Aircraft* was = m_aircraft->find(m_seatAircraft))
            was->piloted = false;
        m_seatAircraft = m_pilotAircraft = 0;
        m_seatName.clear();
    }
    // Onto the floor under that point (the cabin is a body that moves, so look at everything solid).
    const glm::vec3 from = a.toWorld(local + glm::vec3(0.0f, 0.9f, 0.0f));
    const glm::vec3 down = a.rotation * glm::vec3(0.0f, -1.0f, 0.0f);
    // (Its own floor only: the ray starts inside the hull's solid pieces, which would stop it at once.)
    const float t = m_aircraft->cabinRay(a, from, from + down * 2.6f);
    const glm::vec3 feet = t < 1.0f ? from + down * (2.6f * t) - down * 0.03f : a.toWorld(local);
    const glm::vec3 nose = a.rotation * glm::vec3(std::sin(yaw), 0.0f, std::cos(yaw));
    m_player->ignoreBodies({a.body});
    // (No velocity of its own: the aircraft's move carries whoever stands in it.)
    if (m_player->state() == Player::State::OnFoot)
        m_player->teleport(feet, std::atan2(nose.x, nose.z));
    else
        m_player->exitCar(feet, std::atan2(nose.x, nose.z), glm::vec3(0.0f));
    m_cabinAircraft = a.id;
    for (int b = 0; b < BoneCount; ++b)
        m_playerBones[size_t(b)].previous = m_playerBones[size_t(b)].current = m_player->bones()[size_t(b)];
}

void Simulation::standUpInAircraft()
{
    aircraft::Aircraft* a = m_aircraft->find(m_seatAircraft);
    if (!a) {
        m_seatAircraft = m_pilotAircraft = 0;
        return;
    }
    const aircraft::AirPackInfo* info = m_aircraft->info(*a);
    const glm::vec3* eye = info ? info->point(m_seatName) : nullptr;
    glm::vec3 local = eye ? *eye : glm::vec3(0.0f);
    // Out into the aisle beside the seat (the cockpit's middle for the pilots), a step back.
    // (Pilots: back behind the seats, clear of the centre pedestal between them.)
    const aircraft::AircraftDesign& d = m_aircraft->design(*a);
    const bool pilot = m_seatName == d.captainSeat || m_seatName == d.firstOfficerSeat;
    // A one-seater in the air (a racer): there's nowhere to go but the controls (Y lets the pilot fly it).
    if (!m_aircraft->walkable(*a) && (!a->state.onGround || a->speed() > 0.5f) && m_seatName == d.captainSeat &&
        m_aircraft->passengerSeat(*a) == d.captainSeat) {
        m_messages.push_back("Just the one seat: you stay at the controls (Y and the pilot flies her).");
        return;
    }
    // Out of the captain's seat in the air (or with a flight planned): the crew's pilot takes over.
    if (m_seatName == d.captainSeat && !a->pilot.engaged() && (!a->state.onGround || !a->pilot.plan().route.empty()))
        askPilot(*a);
    if (!m_aircraft->walkable(*a)) {
        // A cabin too low to stand in: from the controls back to a cabin seat in the air, or out of the door
        // and down its steps on the ground.
        if (!a->state.onGround || a->speed() > 0.5f) {
            // (A blimp's gondola has only the seat beside the pilot's: that one.)
            const std::string to = m_aircraft->passengerSeat(*a);
            if (m_seatName == d.captainSeat && to != d.captainSeat)
                seatPlayerInAircraft(*a, to);
            else if (m_seatName != d.captainSeat)
                seatPlayerInAircraft(*a, d.captainSeat); // from the cabin up front: take the controls
            return;
        }
        climbOutOfAircraft(*a);
        return;
    }
    local.x = std::abs(local.x) < 1.2f ? 0.0f : local.x - std::copysign(0.75f, local.x);
    local.z -= pilot ? 2.3f : 0.55f; // (2.3 m: clear of the pedestal and the observer's console behind it)
    local.y -= 1.25f; // (about the seat's height: standPlayerInAircraft finds the floor beneath)
    standPlayerInAircraft(*a, local, 3.14159265f);
}

void Simulation::climbOutOfAircraft(aircraft::Aircraft& a)
{
    // Down the door's steps onto the ground beside it, facing away from the aircraft.
    const aircraft::AircraftDesign& d = m_aircraft->design(a);
    if (aircraft::Aircraft* was = m_aircraft->find(m_seatAircraft))
        was->piloted = false;
    m_seatAircraft = m_pilotAircraft = m_cabinAircraft = 0;
    m_seatName.clear();
    glm::vec3 at = a.toWorld(d.doorOutside + glm::vec3(0.3f, 0.0f, 0.0f));
    const RayHit h = m_physics->castRay(at + glm::vec3(0.0f, 3.0f, 0.0f), at - glm::vec3(0.0f, 4.0f, 0.0f), false);
    if (h.hit)
        at = h.point + glm::vec3(0.0f, 0.03f, 0.0f);
    const glm::vec3 out = a.rotation * glm::vec3(1.0f, 0.0f, 0.0f);
    m_player->ignoreBodies({});
    m_player->exitCar(at, std::atan2(out.x, out.z), glm::vec3(0.0f));
    for (int b = 0; b < BoneCount; ++b)
        m_playerBones[size_t(b)].previous = m_playerBones[size_t(b)].current = m_player->bones()[size_t(b)];
}

bool Simulation::atLadderTop(const aircraft::Aircraft& a) const
{
    // In a ladder-boarded cabin, standing by the door's sill with it parked and the door open: F climbs down.
    const aircraft::AircraftDesign& d = m_aircraft->design(a);
    if (!d.ladder || m_player->state() != Player::State::OnFoot || m_seatAircraft || !a.state.onGround ||
        a.speed() > 0.5f || a.door < 0.85f)
        return false;
    const glm::vec3 me = a.toLocal(m_player->feet());
    return glm::length(glm::vec2(me.x - d.doorSill.x, me.z - d.doorSill.z)) < 1.4f && std::abs(me.y - d.doorSill.y) < 1.3f;
}

aircraft::Aircraft* Simulation::aircraftToBoard()
{
    // On foot by a small aircraft's door (open, parked): it has no cabin to walk into, so F climbs aboard. (Or one
    // you walk in, boarded up its own ladder: F climbs up into it.)
    if (m_player->state() != Player::State::OnFoot || m_seatAircraft)
        return nullptr;
    const glm::vec3 me = m_player->feet();
    for (const auto& ap : m_aircraft->aircraft()) {
        aircraft::Aircraft& a = *ap;
        if ((m_aircraft->walkable(a) && !m_aircraft->design(a).ladder) || !a.state.onGround || a.speed() > 0.5f ||
            a.door < 0.85f || a.wrecked)
            continue;
        const glm::vec3 spot = a.toWorld(m_aircraft->design(a).doorOutside);
        if (glm::length(glm::vec2(me.x - spot.x, me.z - spot.z)) < 1.8f && std::abs(me.y - spot.y) < 2.0f)
            return &a;
    }
    return nullptr;
}

aircraft::FlightPlan Simulation::tourPlan(const aircraft::Aircraft& a) const
{
    aircraft::FlightPlan plan;
    plan.repeat = true;
    // Every town and the city, in order round the island's middle, starting from the one nearest ahead.
    const auto& towns = m_world->settlements();
    glm::vec2 mid(0.0f);
    for (const auto& t : towns)
        mid += t.centre;
    if (!towns.empty())
        mid /= float(towns.size());
    struct Stop {
        float angle;
        aircraft::Waypoint wp;
    };
    std::vector<Stop> stops;
    const aircraft::FlightSpec& spec = *m_aircraft->design(a).flight;
    for (const auto& t : towns) {
        aircraft::Waypoint wp;
        wp.at = t.centre;
        wp.name = t.name;
        // Over the city high enough to clear Sentinel Tower's masts; low over the small towns to see them.
        wp.altitude = t.isCity ? 800.0f : 600.0f;
        wp.speed = 115.0f; // 225 kt: a sightseeing pace, flaps up
        if (spec.tourHeight < 600.0f) {
            // Helicopters and the airship: low over the towns, above the city's towers.
            wp.altitude = t.isCity ? 700.0f : m_world->groundHeight(t.centre) + spec.tourHeight;
            wp.speed = spec.cruiseSpeed;
        }
        stops.push_back({std::atan2(t.centre.y - mid.y, t.centre.x - mid.x), wp});
    }
    std::sort(stops.begin(), stops.end(), [](const Stop& x, const Stop& y) { return x.angle < y.angle; });
    // Close together stops (inside one turn's room) become one.
    for (const Stop& st : stops)
        if (plan.route.empty() || glm::length(plan.route.back().at - st.wp.at) > 3000.0f)
            plan.route.push_back(st.wp);
    if (plan.route.size() > 1 && glm::length(plan.route.back().at - plan.route.front().at) < 3000.0f)
        plan.route.pop_back();
    // Start with the stop nearest ahead of the nose.
    const glm::vec3 f = a.rotation * glm::vec3(0.0f, 0.0f, 1.0f);
    const glm::vec2 here(a.position.x, a.position.z), fwd = glm::length(glm::vec2(f.x, f.z)) > 0.1f
                                                              ? glm::normalize(glm::vec2(f.x, f.z))
                                                              : glm::vec2(0.0f, 1.0f);
    size_t first = 0;
    float best = 1e30f;
    for (size_t i = 0; i < plan.route.size(); ++i) {
        const glm::vec2 to = plan.route[i].at - here;
        const float d = glm::length(to) * (glm::dot(to, fwd) > 0.0f ? 1.0f : 2.5f);
        if (d > 3500.0f && d < best) {
            best = d;
            first = i;
        }
    }
    std::rotate(plan.route.begin(), plan.route.begin() + long(first), plan.route.end());
    // (Kaskaw International's runways for the take-off and landing come with the airport.)
    return plan;
}

void Simulation::askPilot(aircraft::Aircraft& a)
{
    if (a.pilot.plan().route.empty()) {
        a.pilot.fly(a, tourPlan(a));
        if (a.pilot.flying())
            m_messages.push_back("Pilot: \"Sit back and enjoy it: we're taking you all the way round Kaskaw.\"");
    } else {
        a.pilot.resume(a);
        if (a.pilot.flying())
            m_messages.push_back("Pilot: \"I have the aircraft.\"");
    }
    if (!a.pilot.flying()) {
        a.pilot.standDown();
        m_messages.push_back("Pilot: \"Not from here: she needs a runway.\"");
    }
}

bool Simulation::aircraftGetInOrOut()
{
    if (m_seatAircraft) {
        aircraft::Aircraft* a = m_aircraft->find(m_seatAircraft);
        // The pilot leaves the seat only with it stopped on the ground, or for the cabin in the air (an
        // autopilot-free airliner keeps flying straight a while: it's trimmed).
        if (a && m_pilotAircraft && a->state.onGround && a->speed() > 3.0f) {
            m_messages.push_back("Stop her first: set the parking brake (P) once she's slowed.");
            return true;
        }
        standUpInAircraft();
        return true;
    }
    if (m_player->state() != Player::State::OnFoot)
        return false;
    if (aircraft::Aircraft* b = aircraftToBoard()) {
        if (m_aircraft->walkable(*b)) { // up its ladder onto the floor inside the door, facing in
            const aircraft::AircraftDesign& d = m_aircraft->design(*b);
            standPlayerInAircraft(*b, d.doorSill + glm::vec3(0.0f, 0.3f, 0.0f), d.doorSill.x > 0.0f ? -1.5708f : 1.5708f);
            return true;
        }
        seatPlayerInAircraft(*b, m_aircraft->design(*b).captainSeat);
        return true;
    }
    aircraft::Aircraft* a = m_aircraft->find(m_cabinAircraft);
    if (!a)
        return false;
    if (atLadderTop(*a)) {
        climbOutOfAircraft(*a);
        return true;
    }
    // A seat within reach.
    const aircraft::AirPackInfo* info = m_aircraft->info(*a);
    if (!info)
        return false;
    const glm::vec3 me = a->toLocal(m_player->feet());
    std::string best;
    float bestD = m_aircraft->design(*a).seatReach;
    for (const auto& [name, p] : info->points) {
        if (name.rfind("seat_", 0) != 0)
            continue;
        const float dy = me.y - (p.y - 1.6f);
        const float d = glm::length(glm::vec2(me.x - p.x, me.z - p.z));
        if (std::abs(dy) < 0.9f && d < bestD) {
            bestD = d;
            best = name;
        }
    }
    if (best.empty())
        return false;
    seatPlayerInAircraft(*a, best);
    return true;
}

void Simulation::stepAircraftBefore(const SimInput& input)
{
    // The crew's pilot turns gently while Teo walks about its cabin.
    for (const auto& a : m_aircraft->aircraft())
        a->pilot.gentle = a->id == m_cabinAircraft && !m_seatAircraft && m_player->state() == Player::State::OnFoot;
    // Y: at the controls, hand them to the crew's pilot (and get up); in the cabin, ask the pilot to fly.
    if (input.askPilot) {
        if (aircraft::Aircraft* a = m_aircraft->find(m_pilotAircraft)) {
            a->piloted = false;
            askPilot(*a);
            if (a->pilot.engaged())
                standUpInAircraft();
            else
                a->piloted = true;
        } else if (aircraft::Aircraft* c = m_aircraft->find(m_cabinAircraft ? m_cabinAircraft : m_seatAircraft)) {
            if (c->pilot.flying() && c->pilot.plan().hasArrival)
                c->pilot.landNow(), m_messages.push_back("Pilot: \"We'll head in and land.\"");
            else if (c->pilot.flying())
                m_messages.push_back("Pilot: \"Enjoy the view: we'll keep going round.\"");
            else
                askPilot(*c);
        }
    }
    for (const auto& a : m_aircraft->aircraft())
        a->piloted = a->id == m_pilotAircraft;
    if (aircraft::Aircraft* a = m_aircraft->find(m_pilotAircraft))
        a->input = input.flight;
    const glm::vec3 me = m_player->feet();
    m_aircraft->prepareCabins(me);
    // Inside a cabin (or in its doorway) the walking capsule passes through the aircraft's outer hull: the
    // cabin's own walls hold him in.
    if (m_player->state() == Player::State::OnFoot) {
        std::vector<JPH::BodyID> skip;
        const aircraft::Aircraft* inside = nullptr;
        for (const auto& a : m_aircraft->aircraft())
            if (m_aircraft->insideCabin(*a, me, 1.4f)) {
                skip.push_back(a->body);
                inside = a.get();
            }
        // The same inside a boat drawn from a handed-over model: its walk mesh holds him (BoatWalk.cpp).
        const water::Boat* insideBoat = nullptr;
        m_boats->prepareWalks(me);
        for (const auto& b : m_boats->boats())
            if (b.get() != m_playerBoat && m_boats->walkInside(*b, me + glm::vec3(0.0f, 0.9f, 0.0f), 0.6f)) {
                skip.push_back(b->body);
                insideBoat = b.get();
            }
        if (skip != m_player->ignoredBodies())
            m_player->ignoreBodies(std::move(skip));
        // Down an airliner's aisle (0.5-0.6 m between the seat backs) a person turns their shoulders in: his
        // capsule narrows inside a cabin and widens back once there's room again.
        m_player->setWalkRadius(inside ? std::min(0.22f, m_player->normalWalkRadius()) : m_player->normalWalkRadius());
        // His rigid copy (what bodies bump into) rides clear of that hull too, or the hull would meet it as a
        // wall standing still in the air.
        const JPH::BodyID inner = m_player->innerBody();
        if (!inner.IsInvalid()) {
            const JPH::CollisionGroup want = inside       ? m_aircraft->riderGroup(*inside)
                                             : insideBoat ? m_boats->riderGroup(*insideBoat)
                                                          : JPH::CollisionGroup();
            const JPH::CollisionGroup now = m_physics->bodies().GetCollisionGroup(inner);
            if (now.GetGroupID() != want.GetGroupID() || now.GetGroupFilter() != want.GetGroupFilter())
                m_physics->bodies().SetCollisionGroup(inner, want);
        }
    }
    m_aircraft->windAt = [this](const glm::vec3& p) {
        const weather::WeatherHere here = m_weather->at(p);
        // Wind grows with height over the ground (a 1/7 power law from the 10 m reading).
        const float h = std::max(10.0f, p.y - m_world->groundHeight({p.x, p.z}));
        return here.wind * std::pow(std::min(h, 600.0f) / 10.0f, 1.0f / 7.0f);
    };
    m_aircraft->beforePhysics(kStep, m_time);
}

void Simulation::stepAircraftAfter()
{
    const auto carries = m_aircraft->afterPhysics(kStep);
    for (auto& arrived : m_aircraft->takeArrivals()) {
        if (arrived.aircraft == m_seatAircraft || arrived.aircraft == m_cabinAircraft)
            m_messages.push_back("Pilot: \"Welcome to Kaskaw. We've arrived at gate " + arrived.stand +
                                 ": please stay seated until the seat-belt sign is off.\"");
        m_aircraftArrivals.push_back(std::move(arrived));
    }
    // Crashed with him aboard (at the controls, in a seat or on his feet in the cabin): nobody walks away.
    for (const auto& a : m_aircraft->aircraft()) {
        if (!a->wrecked || a->wreckSeen)
            continue;
        a->wreckSeen = true;
        // (Or a moment ago and still by it: nose first into the lake, the water in the cockpit had him out of the
        // seat a few steps before the wreck's middle went in.)
        const bool justLeft = a->id == m_aboardLast && m_time - m_aboardLastAt < 2.0f && glm::distance(m_player->feet(), a->position) < 80.0f;
        const bool aboard = a->id == m_seatAircraft || a->id == m_pilotAircraft || a->id == m_cabinAircraft || justLeft ||
                            (m_player->state() == Player::State::OnFoot && m_aircraft->insideCabin(*a, m_player->feet(), 1.0f));
        if (!aboard || m_wastedTimer > 0.0f)
            continue;
        if (m_seatAircraft == a->id && m_player->state() == Player::State::InCar)
            climbOutOfAircraft(*a); // (thrown clear of the wreck, not left sitting in it)
        m_health = 0.0f;
        goDown("The " + m_aircraft->design(*a).name + " went " + a->wreckedBy);
    }
    if (const uint32_t now = m_seatAircraft ? m_seatAircraft : m_cabinAircraft) {
        m_aboardLast = now;
        m_aboardLastAt = m_time;
    }
    // Standing in a cabin: carried along by its aircraft's move. Which cabin: the one he stands on, or whose
    // walkable box he's in.
    if (m_player->state() == Player::State::OnFoot) {
        uint32_t in = m_aircraft->cabinOf(m_player->groundBody());
        // (Already in one: still in it for a step off its floor, a hop or a stumble, anywhere near its box. Lost
        // for a single step, he wasn't carried: the aircraft flew on 2 m without him and he fell through the back
        // of the Brambling's cabin.)
        if (!in && m_cabinAircraft)
            if (const aircraft::Aircraft* was = m_aircraft->find(m_cabinAircraft); was && m_aircraft->insideCabin(*was, m_player->feet(), 1.0f))
                in = m_cabinAircraft;
        if (!in)
            for (const auto& a : m_aircraft->aircraft())
                if (m_aircraft->insideCabin(*a, m_player->feet(), 0.2f))
                    in = a->id;
        m_cabinAircraft = in;
        for (const auto& c : carries)
            if (c.aircraft == in)
                m_player->carry(c.move, c.yaw);
    } else if (!m_seatAircraft) {
        m_cabinAircraft = 0;
    }
    // (The camera rides along too: in the cabin, or in a seat away from the controls.)
    const uint32_t riding = m_player->state() == Player::State::OnFoot ? m_cabinAircraft : m_pilotAircraft ? 0u : m_seatAircraft;
    for (const auto& c : carries)
        if (riding && c.aircraft == riding) {
            m_cabinCarry = c.move * m_cabinCarry;
            m_cabinCarryTurn += c.yaw;
            m_cabinCarried = true;
        }
    // Seated: in the seat as it moves.
    if (aircraft::Aircraft* a = m_aircraft->find(m_seatAircraft)) {
        if (m_player->state() != Player::State::InCar)
            m_seatAircraft = m_pilotAircraft = 0;
        else if (m_seatName == m_aircraft->design(*a).proneSeat)
            m_player->lieProne(m_aircraft->seatHips(*a, m_seatName), m_aircraft->seatRotation(*a, m_seatName));
        else if (m_pilotAircraft)
            m_player->sitIn(m_aircraft->seatHips(*a, m_seatName), m_aircraft->seatRotation(*a, m_seatName));
        else
            m_player->sitInAsPassenger(m_aircraft->seatHips(*a, m_seatName), m_aircraft->seatRotation(*a, m_seatName));
    }
    // The pilot's word as each stop comes up, for whoever rides along.
    if (aircraft::Aircraft* a = m_aircraft->find(m_cabinAircraft ? m_cabinAircraft : m_seatAircraft)) {
        if (a->pilot.takeReached() >= 0)
            if (const aircraft::Waypoint* next = a->pilot.nextWaypoint(); next && !next->name.empty())
                m_messages.push_back("Pilot: \"Coming up next: " + next->name + ".\"");
    }
    for (const auto& ap : m_aircraft->aircraft())
        if (ap->id != m_cabinAircraft && ap->id != m_seatAircraft)
            ap->pilot.takeReached();
    // Prompts.
    m_aircraftPrompt.clear();
    if (const aircraft::Aircraft* a = m_aircraft->find(m_seatAircraft)) {
        const bool low = !m_aircraft->walkable(*a);
        if (m_pilotAircraft)
            m_aircraftPrompt = a->state.onGround && a->speed() > 3.0f ? "Y: hand the controls to the pilot"
                               : a->state.onGround                    ? (low ? "F: climb out" : "F: leave the captain's seat")
                               : low ? "F: back to the cabin (the pilot flies)   Y: hand over"
                                     : "F: leave the seat to the pilot   Y: hand over";
        else if (low && a->state.onGround && a->speed() < 0.5f)
            m_aircraftPrompt = "F: climb out";
        else if (low && !a->pilot.flying())
            m_aircraftPrompt = "F: take the controls   Y: ask the pilot to fly you round Kaskaw";
        else if (low)
            m_aircraftPrompt = "F: go up front and take the controls";
        else if (!a->state.onGround && !a->pilot.flying() && !m_aircraft->find(m_pilotAircraft))
            m_aircraftPrompt = "F: stand up   Y: ask the pilot to fly you round Kaskaw";
        else
            m_aircraftPrompt = "F: stand up";
    } else if (const aircraft::Aircraft* b = aircraftToBoard()) {
        m_aircraftPrompt = "F: climb aboard the " + m_aircraft->design(*b).model;
    } else if (const aircraft::Aircraft* c = m_aircraft->find(m_cabinAircraft); c && m_player->state() == Player::State::OnFoot) {
        const aircraft::AirPackInfo* info = m_aircraft->info(*c);
        const glm::vec3 me = c->toLocal(m_player->feet());
        if (info)
            for (const auto& [name, p] : info->points)
                if (name.rfind("seat_", 0) == 0 && std::abs(me.y - (p.y - 1.6f)) < 0.9f &&
                    glm::length(glm::vec2(me.x - p.x, me.z - p.z)) < m_aircraft->design(*c).seatReach)
                    m_aircraftPrompt = "F: " + seatWords(name);
        if (m_aircraftPrompt.empty() && atLadderTop(*c))
            m_aircraftPrompt = "F: climb down";
        if (m_aircraftPrompt.empty() && !c->state.onGround && !c->pilot.flying() && !c->piloted)
            m_aircraftPrompt = "Y: ask the pilot to fly you round Kaskaw";
    }
}

} // namespace sandbox
