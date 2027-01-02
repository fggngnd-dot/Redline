// Aircraft in the simulation (fleet F6): walking aboard up the airstairs and about the cabin while it flies,
// sitting down, taking the captain's seat and flying it. (Members of Simulation, kept here with the aircraft code.)

#include "Simulation.h"
#include "airport/Airport.h"
#include "water/Boats.h"

#include <cstdio>
#include <cstdlib>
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
    // (A blimp isn't held by its brakes: at the controls it's off its mast, and the wind rocks it on its one
    // wheel and drifts it along at walking pace. Bobbing on the wheel, or just off it, it's still down: F
    // climbs out. Before, F then took Teo to the gondola's other seat some runs: Windows CI, 01-02.)
    const bool airship = d.flight && d.flight->envelope.present;
    bool down = a->state.onGround;
    if (airship && !down)
        for (const aircraft::AircraftDesign::Leg& leg : d.legs) { // its wheel within a metre of the ground
            const glm::vec3 w = a->toWorld(leg.axle);
            down = down || w.y - leg.radius - m_world->groundHeight({w.x, w.z}) < 1.0f;
        }
    // Out of the captain's seat in the air (or with a flight planned): the crew's pilot takes over.
    if (m_seatName == d.captainSeat && !a->pilot.engaged() && (!down || !a->pilot.plan().route.empty()))
        askPilot(*a); // (getting up to walk about: the whole tour, no landing sprung on him; Y gives a short ride)
    if (!m_aircraft->walkable(*a)) {
        // A cabin too low to stand in: from the controls back to a cabin seat in the air, or out of the door
        // and down its steps on the ground.
        if (!down || a->speed() > (airship ? 2.0f : 0.5f)) {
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
    // What's under a point: the first thing down from just above it (not from 3 m up: under a high wing that met
    // the wing, and he stood on top of it), the ground if nothing.
    auto floorUnder = [&](const glm::vec3& p) {
        const float groundY = m_world->groundHeight({p.x, p.z});
        const RayHit h = m_physics->castRay(p + glm::vec3(0.0f, 0.6f, 0.0f), glm::vec3(p.x, std::min(p.y - 40.0f, groundY - 1.0f), p.z), false);
        return h.hit ? h.point.y : groundY;
    };
    // A door well up (an airliner's, at the top of its airstairs): at the foot of the flight, on the ground.
    // (Well up over what it stands on, not over the terrain: parked on a raised road the Zephyrine's door was
    // "20 m up", and he was put out 40 m away.)
    // (Without a stair truck, a business jet's own fold-down steps, a metre or so: straight down beside it.)
    // (With a stair truck, over the ground itself: right under the door stands the truck's own top step.)
    // (From the lower of the door's sill and the point outside it: on a light plane that point sits up by the
    // wing, while a big helicopter's or the Zephyrine's sill is above its step, and measured from the sill
    // they were put out 5-7 m away.)
    if (const float high = std::min(at.y, a.toWorld(d.doorSill).y) - (d.airstairs ? m_world->groundHeight({at.x, at.z}) : floorUnder(at));
        high > (d.airstairs ? 1.0f : 1.8f)) {
        const float side = d.doorOutside.x >= 0.0f ? 1.0f : -1.0f;
        at = a.toWorld(d.doorOutside + glm::vec3(side * (1.5f + 1.9f * std::min(high, 6.0f)), 0.0f, 0.0f));
    }
    at.y = floorUnder(at) + 0.03f;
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

bool Simulation::atDoorOnGround(const aircraft::Aircraft& a) const
{
    if (!m_aircraft->walkable(a) || m_player->state() != Player::State::OnFoot || m_seatAircraft || !a.state.onGround ||
        a.speed() > 0.5f || a.pilot.flying() || a.door < 0.85f)
        return false;
    const glm::vec3 me = a.toLocal(m_player->feet());
    const glm::vec3& sill = m_aircraft->design(a).doorSill;
    return glm::length(glm::vec2(me.x - sill.x, me.z - sill.z)) < 1.4f && std::abs(me.y - sill.y) < 1.3f;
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

aircraft::FlightPlan Simulation::tourPlan(const aircraft::Aircraft& a, bool fullTour) const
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
        wp.speed = std::min(115.0f, spec.cruiseSpeed); // 225 kt (or its own cruise, slower): a sightseeing pace, flaps up
        if (spec.tourHeight < 600.0f) {
            // Helicopters and the airship: low over the towns, above the city's towers.
            wp.altitude = t.isCity ? 700.0f : m_world->groundHeight(t.centre) + spec.tourHeight;
            wp.lowest = t.isCity ? 650.0f : 0.0f; // (an airship under a headwind: never down among the towers)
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
    if (!fullTour && !plan.route.empty()) {
        // A short ride: the nearest stops, one after another, as many as fit in about ten minutes with the way
        // back to the airfield (two or three for a plane, the city and the next town for the blimp). Always one.
        const glm::vec2 field(2500.0f, 4000.0f); // (Kaskaw International's middle)
        const float speed = std::max(10.0f, plan.route.front().speed);
        const float budget = 600.0f - (spec.tourHeight < 600.0f ? 60.0f : 240.0f); // (the approach and landing)
        std::vector<aircraft::Waypoint> left = plan.route, ride;
        glm::vec2 at = here;
        float flown = 0.0f;
        while (!left.empty() && ride.size() < 3) {
            size_t best = 0;
            for (size_t i = 1; i < left.size(); ++i)
                if (glm::length(left[i].at - at) < glm::length(left[best].at - at))
                    best = i;
            const float leg = glm::length(left[best].at - at);
            if (!ride.empty() && (flown + leg + glm::length(field - left[best].at)) / speed > budget)
                break;
            flown += leg;
            at = left[best].at;
            ride.push_back(left[best]);
            left.erase(left.begin() + long(best));
        }
        plan.route = ride;
    }
    // Once round, then down at Kaskaw International (Y on the way lands it sooner).
    plan.repeat = false;
    landAtKaskaw(a, plan);
    return plan;
}

void Simulation::landAtKaskaw(const aircraft::Aircraft& a, aircraft::FlightPlan& plan) const
{
    const airport::Airport& field = m_world->airport();
    const aircraft::FlightSpec& spec = *m_aircraft->design(a).flight;
    const glm::vec2 here(a.position.x, a.position.z);
    // Where the tour ends: its last stop (or here, if it has none).
    const glm::vec2 from = plan.route.empty() ? here : plan.route.back().at;
    plan.hasArrival = true;
    plan.taxiIn.clear();
    if (spec.rotor.present || spec.envelope.present) {
        // A helicopter or the airship: back onto the clear ground it lifted off from, or else the airport's helipad.
        const bool fromGround = a.state.onGround || a.moored;
        glm::vec2 spot = fromGround ? here : field.helipad();
        if (!fromGround && spec.envelope.present) {
            // The airship: not the helipad (60 m of hull, tucked in by the terminal piers, and it ran into one rolling
            // the last bit): the most open grass on the field, as far as it can be from the runways (in 160 m), any
            // taxiway or apron (80 m), any building (200 m: the hull swings round on the ground) and the tower (300 m).
            const auto plan = field.mapPlan();
            const glm::vec3 cab = field.towerCab();
            float best = -1e30f;
            for (float x = 900.0f; x <= 4200.0f; x += 40.0f)
                for (float z = 3300.0f; z <= 4950.0f; z += 40.0f) {
                    const glm::vec2 p(x, z);
                    if (!airport::Airport::inside(p, -100.0f)) // (100 m inside the fence)
                        continue;
                    float open = glm::length(p - glm::vec2(cab.x, cab.z)) / 300.0f;
                    for (const auto& r : plan)
                        open = std::min(open, glm::length(p - glm::clamp(p, r.lo, r.hi)) / (r.kind == 3 ? 200.0f : r.kind == 0 ? 160.0f : 80.0f));
                    const float score = std::min(open, 1.0f) * 10000.0f - glm::length(p - field.helipad());
                    if (score > best)
                        best = score, spot = p;
                }
        }
        const float y = m_world->groundHeight(spot);
        glm::vec2 into = glm::length(spot - from) > 1.0f ? glm::normalize(spot - from) : glm::vec2(1.0f, 0.0f);
        // The airship comes in low along a straight line for its last 700 m: one with no building near it (of the
        // four ways in, the clear one nearest the way it's coming from).
        if (!fromGround && spec.envelope.present) {
            const auto rects = field.mapPlan();
            float bestScore = -1e30f;
            for (const glm::vec2 c : {glm::vec2(1, 0), glm::vec2(-1, 0), glm::vec2(0, 1), glm::vec2(0, -1)}) {
                float nearest = 1e30f;
                for (float k = 0.0f; k <= 700.0f; k += 25.0f) {
                    const glm::vec2 p = spot - c * k;
                    for (const auto& r : rects)
                        if (r.kind == 3)
                            nearest = std::min(nearest, glm::length(p - glm::clamp(p, r.lo, r.hi)));
                }
                const float score = std::min(nearest, 80.0f) * 10.0f + glm::dot(c, into);
                if (score > bestScore)
                    bestScore = score, into = c;
            }
        }
        plan.arrival.name = fromGround ? "where it took off" : spec.envelope.present ? "the airfield" : "the helipad";
        if (spec.envelope.present && !fromGround) {
            plan.finalLine = 700.0f;
            plan.arrivalInside = [](glm::vec2 p) { return airport::Airport::inside(p); };
        }
        if (std::getenv("REDLINE_PILOT_TRACE"))
            std::printf("    [pilot] arrival spot %.0f %.0f, in along %.0f %.0f\n", spot.x, spot.y, into.x, into.y);
        plan.arrival.start = {spot.x, y, spot.y};
        plan.arrival.end = {spot.x + into.x * 100.0f, y, spot.y + into.y * 100.0f};
        plan.arrival.width = 30.0f;
        return;
    }
    // A plane: the longest runway, landing toward the end that puts the start of its approach (20 km out on the
    // centreline for a jet, nearer for a slow plane: Pilot's approach) closest to where the tour ends.
    const airport::Runway* best = nullptr;
    for (const airport::Runway& r : field.runways())
        if (!best || glm::length(r.east - r.west) > glm::length(best->east - best->west))
            best = &r;
    if (!best) {
        plan.hasArrival = false;
        return;
    }
    const float vapp = aircraft::Pilot::approachSpeed(spec);
    const float k = std::clamp(std::pow(vapp / 60.0f, 2.0f), 0.2f, 1.0f);
    const glm::vec2 we = glm::normalize(best->east - best->west);
    // Each end's approach: how far under its 3 deg glide path (aiming 300 m in) the ground comes in the last 4 km.
    // An end with ground too close under it (a ridge just short of the threshold) isn't used.
    auto clearance = [&](glm::vec2 threshold, glm::vec2 inward) {
        float least = 1e9f;
        for (float out = 0.0f; out <= 4000.0f; out += 50.0f) {
            const glm::vec2 p = threshold - inward * out;
            least = std::min(least, airport::Airport::kPadY + (out + 300.0f) * 0.0524f - m_world->groundHeight(p));
        }
        return least;
    };
    const float clearWest = clearance(best->west, we), clearEast = clearance(best->east, -we);
    const bool nearerWest = glm::length(best->west - we * (20000.0f * k) - from) <= glm::length(best->east + we * (20000.0f * k) - from);
    const bool eastbound = (clearWest >= 25.0f && clearEast >= 25.0f) ? nearerWest : clearWest >= clearEast;
    const glm::vec2 t0 = eastbound ? best->west : best->east, t1 = eastbound ? best->east : best->west;
    const size_t slash = best->name.find('/');
    plan.arrival.name = "runway " + (eastbound ? best->name.substr(0, slash) : best->name.substr(slash + 1));
    const float y = airport::Airport::kPadY + 0.07f; // (the runway's top, a little proud of the pad)
    plan.arrival.start = {t0.x, y, t0.y};
    plan.arrival.end = {t1.x, y, t1.y};
    plan.arrival.width = best->width;
    // Off the runway at the first exit past where it slows to a taxi (touchdown 300 m in, then about 2.5 m/s^2 of
    // braking from its approach speed), through the hold onto the parallel taxiway, and stopped there straight
    // along it with its tail clear of the hold.
    const glm::vec2 d = glm::normalize(t1 - t0);
    const float slowAt = 300.0f + vapp * vapp / (2.0f * 2.5f);
    const int rwIndex = int(best - field.runways().data());
    // Off the runway at the first exit at least `minAlong` down it: the exit, its hold, onto the taxiway and along
    // clear of the exit. (Planned where it should be down to taxi speed, and again where it really is once it is:
    // a Solstice that rolled past the planned exit turned round on the runway, and stuck off the taxiway.)
    const float span = spec.span;
    auto taxiFrom = [&field, rwIndex, t0, t1, d, span](float minAlong) {
        std::vector<glm::vec2> out;
        const auto& nodes = field.taxiNodes();
        const auto& edges = field.taxiEdges();
        int entry = -1, lastEntry = -1;
        float entryAlong = 1e9f, lastAlong = -1e9f;
        for (int i = 0; i < int(nodes.size()); ++i) {
            const airport::TaxiNode& n = nodes[size_t(i)];
            if (n.kind != airport::TaxiNode::RunwayEntry || n.ref != rwIndex)
                continue;
            const float al = glm::dot(n.p - t0, d);
            if (al >= minAlong && al < entryAlong)
                entry = i, entryAlong = al;
            if (al > lastAlong && al < glm::length(t1 - t0) - 100.0f)
                lastEntry = i, lastAlong = al;
        }
        if (entry < 0)
            entry = lastEntry;
        if (entry < 0)
            return out; // (no exit: it stops on the runway)
        auto neighbour = [&](int n, int notThis, airport::TaxiNode::Kind kind) {
            for (const auto& e : edges) {
                const int o = e.a == n ? e.b : e.b == n ? e.a : -1;
                if (o >= 0 && o != notThis && nodes[size_t(o)].kind == kind)
                    return o;
            }
            return -1;
        };
        out.push_back(nodes[size_t(entry)].p);
        const int hold = neighbour(entry, -1, airport::TaxiNode::Hold);
        if (hold < 0)
            return out;
        out.push_back(nodes[size_t(hold)].p);
        const int twy = neighbour(hold, entry, airport::TaxiNode::Taxiway);
        if (twy < 0)
            return out;
        out.push_back(nodes[size_t(twy)].p);
        out.push_back(nodes[size_t(twy)].p + d * std::max(80.0f, span * 1.3f));
        return out;
    };
    plan.taxiIn = taxiFrom(slowAt);
    // (The airport lives as long as the world; the pilot asks again from where it slowed, with room to turn off.)
    plan.taxiFrom = [taxiFrom, t0, d](glm::vec2 at) { return taxiFrom(glm::dot(at - t0, d) + 40.0f); };
}

void Simulation::askPilot(aircraft::Aircraft& a, bool fullTour)
{
    if (a.pilot.plan().route.empty()) {
        a.pilot.fly(a, tourPlan(a, fullTour));
        const auto& route = a.pilot.plan().route;
        std::string over;
        for (size_t i = 0; i < route.size(); ++i)
            over += (i == 0 ? "" : i + 1 == route.size() ? " and " : ", ") + route[i].name;
        if (a.pilot.flying() && fullTour)
            m_messages.push_back("Pilot: \"Sit back and enjoy it: we're taking you all the way round Kaskaw.\"");
        else if (a.pilot.flying())
            m_messages.push_back("Pilot: \"A short ride over " + over + ", then down at Kaskaw International.\" (Shift+Y: the whole island; Y: land sooner)");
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
    // By the door with it stopped on the ground: off, down its steps (its own, the stair truck's, or its ladder).
    if (atLadderTop(*a) || atDoorOnGround(*a)) {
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
            askPilot(*a, input.askPilotFull);
            if (a->pilot.engaged())
                standUpInAircraft();
            else
                a->piloted = true;
        } else if (aircraft::Aircraft* c = m_aircraft->find(m_cabinAircraft ? m_cabinAircraft : m_seatAircraft)) {
            aircraft::FlightPlan whole;
            if (c->pilot.flying() && input.askPilotFull && c->pilot.phase() == aircraft::PilotPhase::Route &&
                (whole = tourPlan(*c, true)).route.size() > c->pilot.plan().route.size()) {
                // Shift+Y on a short ride: the whole island instead.
                c->pilot.fly(*c, whole);
                m_messages.push_back("Pilot: \"Change of plan: we'll take you all the way round Kaskaw.\"");
            } else if (c->pilot.flying() && c->pilot.plan().hasArrival)
                c->pilot.landNow(), m_messages.push_back("Pilot: \"We'll head in and land.\"");
            else if (c->pilot.flying())
                m_messages.push_back("Pilot: \"Enjoy the view: we'll keep going round.\"");
            else
                askPilot(*c, input.askPilotFull);
        }
    }
    for (const auto& a : m_aircraft->aircraft())
        a->piloted = a->id == m_pilotAircraft;
    if (aircraft::Aircraft* a = m_aircraft->find(m_pilotAircraft)) {
        if (input.flight.assistToggle) {
            a->assist.on = !a->assist.on;
            a->assist.reset();
            m_messages.push_back(a->assist.on ? "Flight assist on: a bank turns it, let go and it holds its bank and climb (K: raw controls)."
                                              : "Flight assist off: raw controls (K turns it back on).");
        }
        a->input = a->assist.apply(*a, *m_aircraft->design(*a).flight, input.flight, kStep);
    }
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
    // An aircraft going up: its fuel (AircraftDamage.cpp), as any blast.
    for (const aircraft::AircraftSystem::Boom& b : m_aircraft->takeBooms())
        blastAt(b.at, b.radius, b.strength);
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
    // Heading in to land with Teo up and about in the cabin: the seat-belt sign comes on and he takes the nearest
    // seat (F gets him up again). (Turns held to a walker's 10 deg, the approach never lined up: round and round.)
    if (aircraft::Aircraft* a = m_aircraft->find(m_cabinAircraft); a && !m_seatAircraft && m_player->state() == Player::State::OnFoot) {
        const bool landing = a->pilot.phase() == aircraft::PilotPhase::Approach && !a->piloted;
        if (landing && m_seatBeltFor != a->id) {
            m_seatBeltFor = a->id;
            const aircraft::AircraftDesign& d = m_aircraft->design(*a);
            const glm::vec3 me = a->toLocal(m_player->feet());
            std::string best;
            float bestD = 1e9f;
            if (const aircraft::AirPackInfo* info = m_aircraft->info(*a))
                for (const auto& [name, p] : info->points) {
                    if (name.rfind("seat_", 0) != 0 || name == d.captainSeat || name == d.firstOfficerSeat || name == "seat_lounge")
                        continue;
                    const float dist = glm::length(glm::vec2(p.x - me.x, p.z - me.z)) + 4.0f * std::abs(p.y - 1.6f - me.y);
                    if (dist < bestD)
                        bestD = dist, best = name;
                }
            if (best.empty())
                best = m_aircraft->passengerSeat(*a);
            m_messages.push_back("The seat-belt sign comes on for landing: you take a seat.");
            seatPlayerInAircraft(*a, best);
        } else if (!landing) {
            m_seatBeltFor = 0;
        }
    }
    // The pilot's word as each stop comes up, for whoever rides along.
    if (aircraft::Aircraft* a = m_aircraft->find(m_cabinAircraft ? m_cabinAircraft : m_seatAircraft)) {
        const auto& plan = a->pilot.plan();
        if (const int reached = a->pilot.takeReached(); reached >= 0) {
            if (plan.hasArrival && !plan.repeat && reached + 1 >= int(plan.route.size()))
                m_messages.push_back("Pilot: \"That's the tour. We're heading in to land at Kaskaw International, " +
                                     plan.arrival.name + ".\"");
            else if (const aircraft::Waypoint* next = a->pilot.nextWaypoint(); next && !next->name.empty())
                m_messages.push_back("Pilot: \"Coming up next: " + next->name + ".\"");
        }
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
            m_aircraftPrompt = "F: take the controls   Y: a ride with the pilot (Shift+Y: round Kaskaw)";
        else if (low)
            m_aircraftPrompt = "F: go up front and take the controls";
        else if (!a->state.onGround && !a->pilot.flying() && !m_aircraft->find(m_pilotAircraft))
            m_aircraftPrompt = "F: stand up   Y: a ride with the pilot (Shift+Y: round Kaskaw)";
        else
            m_aircraftPrompt = "F: stand up";
    } else if (const aircraft::Aircraft* b = aircraftToBoard()) {
        m_aircraftPrompt = "F: climb aboard the " + m_aircraft->design(*b).model;
    } else if (const aircraft::Aircraft* c = m_aircraft->find(m_cabinAircraft); c && m_player->state() == Player::State::OnFoot) {
        const aircraft::AirPackInfo* info = m_aircraft->info(*c);
        const glm::vec3 me = c->toLocal(m_player->feet());
        if (atLadderTop(*c))
            m_aircraftPrompt = "F: climb down";
        else if (atDoorOnGround(*c))
            m_aircraftPrompt = "F: get off, down the steps";
        else if (info)
            for (const auto& [name, p] : info->points)
                if (name.rfind("seat_", 0) == 0 && std::abs(me.y - (p.y - 1.6f)) < 0.9f &&
                    glm::length(glm::vec2(me.x - p.x, me.z - p.z)) < m_aircraft->design(*c).seatReach)
                    m_aircraftPrompt = "F: " + seatWords(name);
        if (m_aircraftPrompt.empty() && !c->state.onGround && !c->pilot.flying() && !c->piloted)
            m_aircraftPrompt = "Y: a ride with the pilot (Shift+Y: round Kaskaw)";
    }
}

} // namespace sandbox
