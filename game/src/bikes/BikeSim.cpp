// Bikes in the simulation (fleet F1): getting on and off, the keys while
// riding, the rider's body on the bike, throws, and the share-bike docks along
// the city's sidewalks. (Members of Simulation, kept here with the bike code.)

#include "Simulation.h"
#include "vehicles/Occupants.h"
#include "bikes/BikePacks.h"
#include "bikes/BikeMeshes.h"
#include "Random.h"
#include "StreetProps.h"
#include "city/CitySchedule.h"
#include <redline/Log.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox {

using redline::physics::BoneCount;
using redline::physics::RayHit;

namespace {

constexpr float kDockSpacing = 0.8f;   // m between bays (a real dock's bays are 0.75-0.9 m apart)
constexpr float kDockFromKerb = 1.9f;  // the bikes' middle, in from the kerb (they stand across the sidewalk)
constexpr float kCorralFromKerb = 0.6f;
constexpr float kMotoFromKerb = 0.75f; // parked motorbikes (F3): along the kerb, on their side stands, in the furniture zone
constexpr float kMotoSpacing = 2.6f;  // the scooters' middle: in the furniture zone by the kerb, parked along it
constexpr float kDockStream = 140.0f;  // docks appear inside this
constexpr float kDockReal = 30.0f;     // ... and their bikes become physics bodies inside this
constexpr float kDockDrop = 200.0f;    // ... and empty again past this
constexpr float kLooseDrop = 600.0f;   // a bike someone left lying about goes past this

// How far over the bars the rider sits, by frame (0 upright .. 1 flat-backed on the drops).
float crouchFor(bikes::FrameStyle f)
{
    switch (f) {
    case bikes::FrameStyle::DockBike: return 0.05f;
    case bikes::FrameStyle::Hybrid:   return 0.3f;
    case bikes::FrameStyle::Bmx:      return 0.45f;
    case bikes::FrameStyle::Mountain: return 0.5f;
    case bikes::FrameStyle::Road:     return 0.85f;
    case bikes::FrameStyle::CargoBox: return 0.15f;
    case bikes::FrameStyle::ShareScooter:   return 0.05f;
    case bikes::FrameStyle::FoldingScooter: return 0.08f;
    case bikes::FrameStyle::DualScooter:    return 0.2f;
    case bikes::FrameStyle::KickScooter:    return 0.1f;
    // Motorbikes (F3): a superbike's rider is folded over the tank; a tourer's and a cruiser's sit up (the cruiser's
    // leans back a touch, arms out to wide bars); a dirt rider sits forward with elbows up.
    case bikes::FrameStyle::StepThrough:   return 0.05f;
    case bikes::FrameStyle::Supersport:    return 0.75f;
    case bikes::FrameStyle::Naked:         return 0.35f;
    case bikes::FrameStyle::ElectricNaked: return 0.35f;
    case bikes::FrameStyle::Cruiser:       return 0.0f;
    case bikes::FrameStyle::Tourer:        return 0.15f;
    case bikes::FrameStyle::Motocross:     return 0.4f;
    case bikes::FrameStyle::Enduro:        return 0.35f;
    case bikes::FrameStyle::MiniBike:      return 0.3f;
    default: break;
    }
    return 0.3f;
}

} // namespace

bikes::Bike* Simulation::bikeNearPlayer(int model)
{
    const glm::vec3 feet = m_player->feet();
    const float yaw = m_player->yaw();
    const glm::vec3 fwd(std::sin(yaw), 0.0f, std::cos(yaw)), left(fwd.z, 0.0f, -fwd.x);
    // Beside the player, pointing the way they face, so F picks it straight up.
    const glm::vec3 at = feet + left * 0.9f + fwd * 0.3f;
    m_collision->preload(at, 40.0f);
    const RayHit hit = m_physics->castRay(at + glm::vec3(0, 2.0f, 0), at - glm::vec3(0, 4.0f, 0));
    const glm::vec3 ground(at.x, hit.hit ? hit.point.y : feet.y, at.z);
    return m_bikes->spawnParked(bikes::currentBike(std::clamp(model, 0, int(bikes::BikeModel::Count) - 1)), ground, yaw);
}

void Simulation::putPlayerOnBike(bikes::Bike& bike)
{
    if (m_playerBike == &bike)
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
    const bikes::BikeDesign& d = m_bikes->design(bike);
    if (bike.docked) {
        // Out of its dock: the dock lets go of it for good (it can be ridden back to any dock later).
        bike.docked = false;
        for (BikeDock& dock : m_bikeDocks)
            for (int bay = 0; bay < dock.bays; ++bay)
                if (dock.bayBike[size_t(bay)] == &bike) {
                    dock.bayBike[size_t(bay)] = nullptr;
                    dock.bayModel[size_t(bay)] = -1;
                }
        m_messages.push_back(bikes::isScooter(d) ? "Unlocked a " + bikes::displayName(d) + ". $1 to unlock, then 39 cents a minute."
                                                 : "Unlocked a " + bikes::displayName(d) + ". First 30 minutes free.");
    }
    m_player->enterCar();
    m_playerBike = &bike;
    m_bikes->take(bike);
    stepBikeRider(true);
    for (int b = 0; b < BoneCount; ++b)
        m_playerBones[size_t(b)].previous = m_playerBones[size_t(b)].current = m_player->bones()[size_t(b)];
    redline::log::info("On a " + bikes::displayName(d));
}

void Simulation::dropPlayerBike()
{
    if (!m_playerBike)
        return;
    m_bikes->leave(*m_playerBike);
    m_playerBike = nullptr;
}

bool Simulation::getOffBike()
{
    bikes::Bike& bike = *m_playerBike;
    const glm::quat rot = bike.current.rotation;
    const glm::vec3 fwd = rot * glm::vec3(0, 0, 1);
    const float speed = m_bikes->speed(bike);
    const glm::vec3 hips = m_bikes->saddlePosition(bike);
    if (std::abs(speed) > 6.0f) {
        // Too fast to step off: bailing out is a fall.
        m_bikes->leave(bike);
        m_playerBike = nullptr;
        m_player->ejectFromCar(hips, rot, bike.velocity);
        redline::log::info("Bailed off the bike");
        return true;
    }
    // Step off to the left (the side a rider gets off), or the right if that's blocked.
    const glm::vec3 flatFwd = glm::normalize(glm::vec3(fwd.x, 0.0f, fwd.z) + glm::vec3(0.0f, 1e-4f, 0.0f));
    const glm::vec3 left(flatFwd.z, 0.0f, -flatFwd.x);
    for (float side : {1.0f, -1.0f}) {
        const glm::vec3 at = bike.current.position + left * (0.55f * side) - flatFwd * 0.1f;
        const glm::vec3 chest(at.x, hips.y + 0.3f, at.z);
        // (Not the bike itself: a kick scooter's body reaches up its stem past the rider's hips, so the look
        // started inside it and every side read as blocked: vvslov 12-26, "No room to get off here" in the open.)
        if (m_physics->castRayIgnoring(hips + glm::vec3(0, 0.3f, 0), chest, {bike.body}).hit)
            continue;
        const RayHit hit = m_physics->castRay(chest, chest - glm::vec3(0, 3.0f, 0));
        if (!hit.hit)
            continue;
        m_bikes->leave(bike);
        m_playerBike = nullptr;
        m_player->exitCar(hit.point + glm::vec3(0.0f, 0.03f, 0.0f), std::atan2(flatFwd.x, flatFwd.z), bike.velocity);
        redline::log::info("Off the bike");
        return true;
    }
    m_messages.push_back("No room to get off here.");
    return false;
}

// Off a bike that's going over slowly: onto his feet beside it, on whichever side has room and ground
// (the side it isn't falling to first). False: nowhere to stand (then he falls with it).
bool Simulation::footDownOff(const bikes::Bike& bike, const glm::quat& rot)
{
    const glm::vec3 fwd = rot * glm::vec3(0, 0, 1);
    const glm::vec3 flatFwd = glm::normalize(glm::vec3(fwd.x, 0.0f, fwd.z) + glm::vec3(0.0f, 1e-4f, 0.0f));
    const glm::vec3 left(flatFwd.z, 0.0f, -flatFwd.x);
    const glm::vec3 hips = m_bikes->saddlePosition(bike);
    const float fallingLeft = glm::dot(rot * glm::vec3(0, 1, 0), left) > 0.0f ? 1.0f : -1.0f; // its top leans that way
    for (float side : {-fallingLeft, fallingLeft}) {
        const glm::vec3 at = bike.current.position + left * (0.6f * side) - flatFwd * 0.1f;
        const glm::vec3 chest(at.x, std::max(hips.y, bike.current.position.y + 0.9f) + 0.2f, at.z);
        if (m_physics->castRay(hips + glm::vec3(0, 0.3f, 0), chest, false).hit)
            continue;
        const RayHit hit = m_physics->castRay(chest, chest - glm::vec3(0, 3.0f, 0));
        if (!hit.hit || hit.point.y > bike.current.position.y + 0.5f)
            continue; // (no ground, or "ground" is the car it leant on)
        m_player->exitCar(hit.point + glm::vec3(0.0f, 0.03f, 0.0f), std::atan2(flatFwd.x, flatFwd.z), glm::vec3(0.0f));
        return true;
    }
    return false;
}

// The rider's body, from where the bike's saddle, bars and pedals are now.
void Simulation::stepBikeRider(bool snap)
{
    if (!m_playerBike)
        return;
    const bikes::Bike& b = *m_playerBike;
    const bikes::BikeDesign& d = m_bikes->design(b);
    const glm::quat rot = b.current.rotation;
    const glm::vec3 pos = b.current.position;
    Player::BikeRide ride;
    ride.rotation = rot;
    if (d.standing) {
        stepScooterRider(ride, snap);
        return;
    }
    if (bikes::hasEngine(d)) {
        stepMotoRider(ride, snap);
        return;
    }
    // Out of the saddle when sprinting (or always, near enough, on a BMX).
    const float wantStand = b.controls.sprint ? 1.0f : d.frame == bikes::FrameStyle::Bmx ? 0.55f : 0.0f;
    m_bikeStanding = snap ? wantStand : m_bikeStanding + (wantStand - m_bikeStanding) * std::min(kStep * 6.0f, 1.0f);
    ride.standing = m_bikeStanding;
    ride.crouch = std::clamp(crouchFor(d.frame) + 0.15f * b.controls.shift, 0.0f, 1.0f);
    ride.hips = pos + rot * (d.saddle + glm::vec3(0.0f, 0.13f * ride.standing, 0.12f * ride.standing + 0.06f * b.controls.shift));
    // Hands on the grips: the bars turn with the steering, about the fork's axis through the front axle.
    const float rake = glm::radians(d.rakeDegrees);
    const glm::vec3 axis = glm::normalize(glm::vec3(0.0f, 1.0f, -std::tan(rake)));
    const glm::vec3 pivot(0.0f, d.frontRadius, 0.5f * d.wheelbase);
    const glm::quat turn = glm::angleAxis(b.wheels[0].steer, axis);
    // Each fist round the middle of its grip as the bars are drawn (the hood on drop bars; a BMX's grips 20 cm up on
    // its risers). They were put on the bar's straight line 3 cm inside the bar ends, off the rubber and, on the risers
    // and drops, in the air. REDLINE_OLD_BIKE_GRIPS=1: as before.
    static const bool oldGrips = std::getenv("REDLINE_OLD_BIKE_GRIPS") != nullptr;
    const bool drawnBars = d.pack.empty() && d.frame != bikes::FrameStyle::CargoBox && !oldGrips;
    auto grip = [&](float side) {
        const glm::vec3 g = drawnBars ? bikes::bicycleGrip(d, side) : d.grips + glm::vec3(side * d.barWidth * 0.47f, 0.0f, 0.0f);
        return pos + rot * (pivot + turn * (g - pivot));
    };
    ride.handL = grip(1.0f);
    ride.handR = grip(-1.0f);
    // Feet on the pedals, going round with the cranks (right arm down at crank angle 0).
    const float L = d.crankLength, out = 0.11f, c = b.crank;
    ride.footR = pos + rot * (d.bottomBracket + glm::vec3(-out, -L * std::cos(c), -L * std::sin(c)));
    ride.footL = pos + rot * (d.bottomBracket + glm::vec3(out, L * std::cos(c), L * std::sin(c)));
    m_player->rideBike(ride);
}

// On a motorbike: seated with feet on the pegs (or the floorboards, or the scooter's floor). Shift is the rider's
// race tuck on a road bike (chin to the tank, hips back) and stood on the pegs on a dirt bike. At a stop the left
// foot comes off its peg and down to the road (the right stays on the brake pedal).
void Simulation::stepMotoRider(Player::BikeRide& ride, bool snap)
{
    const bikes::Bike& b = *m_playerBike;
    const bikes::BikeDesign& d = m_bikes->design(b);
    const glm::quat rot = b.current.rotation;
    const glm::vec3 pos = b.current.position;
    const bool dirt = d.frame == bikes::FrameStyle::Motocross || d.frame == bikes::FrameStyle::Enduro;
    const bool sit = d.frame == bikes::FrameStyle::Cruiser || d.frame == bikes::FrameStyle::StepThrough || d.frame == bikes::FrameStyle::Tourer;
    const float want = b.controls.sprint && !sit ? 1.0f : 0.0f;
    m_bikeStanding = snap ? want : m_bikeStanding + (want - m_bikeStanding) * std::min(kStep * 5.0f, 1.0f);
    const float tuck = dirt ? 0.0f : m_bikeStanding, stand = dirt ? m_bikeStanding : 0.0f;
    ride.standing = 0.55f * stand;
    ride.crouch = std::clamp(crouchFor(d.frame) + 0.25f * tuck + 0.2f * stand + 0.12f * b.controls.shift, 0.0f, 1.0f);
    ride.hipTip = dirt ? 0.0f : glm::radians(24.0f) * ride.crouch; // (a superbike's rider folds over the tank from the hips)
    ride.hips = pos + rot * (d.saddle + glm::vec3(0.0f, 0.3f * stand - 0.02f * tuck, -0.06f * tuck + 0.08f * stand + 0.05f * b.controls.shift));
    const float rake = glm::radians(d.rakeDegrees);
    const glm::vec3 axis = glm::normalize(glm::vec3(0.0f, 1.0f, -std::tan(rake)));
    const glm::vec3 pivot(0.0f, d.frontRadius, 0.5f * d.wheelbase);
    const glm::quat turn = glm::angleAxis(b.wheels[0].steer, axis);
    auto grip = [&](float side) { return pos + rot * (pivot + turn * (d.grips + glm::vec3(side * (d.barWidth * 0.5f - 0.07f), 0.0f, 0.0f) - pivot)); };
    ride.handL = grip(1.0f);
    ride.handR = grip(-1.0f);
    // Feet: the balls of the feet on the pegs (a little inboard, toes forward), heels on a cruiser's boards.
    const glm::vec3 pg = d.pegs;
    const float ahead = d.frame == bikes::FrameStyle::Cruiser ? 0.04f : 0.02f;
    glm::vec3 left(pg.x + 0.02f, pg.y + 0.03f, pg.z + ahead), right(-pg.x - 0.02f, pg.y + 0.03f, pg.z + ahead);
    if (d.frame == bikes::FrameStyle::StepThrough) { // both feet flat on the floor
        left = glm::vec3(0.09f, pg.y + 0.03f, pg.z + 0.04f);
        right = glm::vec3(-0.09f, pg.y + 0.03f, pg.z + 0.04f);
    }
    // Stopped (or nearly): the left foot goes down beside the bike, out a little and just ahead of the peg.
    const float speed = glm::length(b.velocity);
    float down = std::clamp(1.0f - (speed - 0.4f) / 1.2f, 0.0f, 1.0f);
    if (!b.engineOn)
        down = 1.0f;
    m_motoFootDown = snap ? down : m_motoFootDown + (down - m_motoFootDown) * std::min(kStep * 4.0f, 1.0f);
    const float w = m_motoFootDown * m_motoFootDown * (3.0f - 2.0f * m_motoFootDown);
    // (The bike leans onto that foot a few degrees when it stops, so the ground is a touch higher than the tyres.)
    const glm::vec3 ground = glm::vec3(pg.x + 0.2f, 0.03f, pg.z + 0.08f);
    left = glm::mix(left, ground, w) + glm::vec3(0.0f, 0.12f * std::sin(3.14159265f * w), 0.0f);
    ride.footL = pos + rot * left;
    ride.footR = pos + rot * right;
    m_player->rideBike(ride);
}

// Stood on a scooter: feet on the deck, front foot ahead and the back foot behind, knees soft, hands on the
// T-bar. A kick takes the back foot off the deck, plants it beside the back wheel, sweeps it back along the
// ground and brings it back up; the standing leg bends as it does. Pulling away from a stop the rider's
// left hand comes off the bar and out for a moment (balancing, signalling) before it goes back.
void Simulation::stepScooterRider(Player::BikeRide& ride, bool snap)
{
    const bikes::Bike& b = *m_playerBike;
    const bikes::BikeDesign& d = m_bikes->design(b);
    const glm::quat rot = b.current.rotation;
    const glm::vec3 pos = b.current.position;
    constexpr float kPi = 3.14159265f;
    const float tuck = b.controls.sprint && d.frame == bikes::FrameStyle::DualScooter ? 1.0f : 0.0f;
    m_bikeStanding = snap ? tuck : m_bikeStanding + (tuck - m_bikeStanding) * std::min(kStep * 5.0f, 1.0f);
    ride.upright = 1.0f;
    ride.standing = 0.0f;
    ride.crouch = std::clamp(crouchFor(d.frame) + 0.45f * m_bikeStanding + 0.1f * b.controls.shift, 0.0f, 1.0f);
    const float k = b.kick >= 0.0f ? std::clamp(b.kick, 0.0f, 1.0f) : -1.0f;
    const float dip = k >= 0.0f ? std::sin(kPi * k) : 0.0f; // the standing knee bends through the kick
    // Stood a forearm's length behind the T-bar, not under it (the hands were at his hips: on the bar's own height and
    // only 0.15 m ahead of them, his arms folded back like hands on hips). A kick scooter's low bar bends his knees.
    glm::vec3 stance = d.saddle;
    stance.z = std::min(stance.z, d.grips.z - 0.32f);
    stance.y = std::min(stance.y, d.grips.y + 0.03f);
    ride.hips = pos + rot * (stance + glm::vec3(0.0f, -0.1f * m_bikeStanding - 0.09f * dip, 0.05f * b.controls.shift - 0.04f * dip));
    const float rake = glm::radians(d.rakeDegrees);
    const glm::vec3 axis = glm::normalize(glm::vec3(0.0f, 1.0f, -std::tan(rake)));
    const glm::vec3 pivot(0.0f, d.frontRadius, 0.5f * d.wheelbase);
    const glm::quat turn = glm::angleAxis(b.wheels[0].steer, axis);
    auto grip = [&](float side) { return pos + rot * (pivot + turn * (d.grips + glm::vec3(side * d.barWidth * 0.45f, 0.0f, 0.0f) - pivot)); };
    ride.handL = grip(1.0f);
    ride.handR = grip(-1.0f);
    if (b.pullAway >= 0.0f && b.pullAway < 1.4f && !b.controls.sprint) {
        const float w = std::sin(kPi * std::clamp(b.pullAway / 1.4f, 0.0f, 1.0f));
        const glm::vec3 out = pos + rot * (d.saddle + glm::vec3(0.62f, 0.32f, 0.12f));
        ride.handL = glm::mix(ride.handL, out, w * w * (3.0f - 2.0f * w));
    }
    const float deck = d.deckHeight;
    ride.footL = pos + rot * glm::vec3(0.035f, deck, d.deckFront);
    glm::vec3 back(-0.045f, deck, std::min(d.deckRear, stance.z - 0.08f)); // (behind his hips: he stands over the deck)
    if (k >= 0.0f) {
        // Off the deck and out (0-0.2), on the ground sweeping back (0.2-0.6), up and back on (0.6-1).
        const glm::vec3 plant(-0.2f, 0.02f, d.deckFront - 0.02f), end(-0.19f, 0.02f, d.deckRear - 0.45f);
        if (k < 0.2f) {
            const float t = k / 0.2f;
            back = glm::mix(back, plant, t) + glm::vec3(0.0f, 0.08f * std::sin(kPi * t), 0.0f);
        } else if (k < 0.6f) {
            back = glm::mix(plant, end, (k - 0.2f) / 0.4f);
        } else {
            const float t = (k - 0.6f) / 0.4f;
            back = glm::mix(end, back, t) + glm::vec3(0.0f, 0.14f * std::sin(kPi * t), 0.0f);
        }
    }
    ride.footR = pos + rot * back;
    m_player->rideBike(ride);
}

void Simulation::stepBikesBefore(const SimInput& input)
{
    if (m_playerBike) {
        bikes::BikeControls& c = m_playerBike->controls;
        c.pedal = std::clamp(input.drive.throttle, 0.0f, 1.0f);
        c.brake = std::clamp(input.drive.brake, 0.0f, 1.0f);
        c.rearBrake = input.drive.handbrake ? 1.0f : 0.0f;
        c.steer = std::clamp(input.drive.steer, -1.0f, 1.0f);
        c.shift = std::clamp(input.bikeLean, -1.0f, 1.0f);
        c.sprint = input.sprint;
        c.hop = input.jump;
        c.gearUp = input.bikeGearUp;
        c.gearDown = input.bikeGearDown;
        if (input.bikeBell)
            m_bikes->ringBell(*m_playerBike); // (a horn on a motorbike)
        if (input.bikeSiren && m_bikes->design(*m_playerBike).police)
            m_playerBike->siren = !m_playerBike->siren;
    }
    // A car about to run into a bike on its stand: the bike is let go before the hit, so the car shunts
    // a 20 kg bike out of the way instead of stopping dead against something held still.
    for (const auto& bp : m_bikes->bikes()) {
        bikes::Bike& b = *bp;
        if (!b.parked)
            continue;
        for (const auto& cp : m_cars->cars()) {
            const Car& car = *cp;
            if (!car.vehicle)
                continue;
            const glm::vec3 v = car.vehicle->state().velocity;
            if (glm::dot(v, v) < 0.25f)
                continue;
            // Where the car will be a few steps from now, in its own frame.
            const glm::vec3 ahead = car.current.position + v * (4.0f * kStep);
            const glm::vec3 local = glm::inverse(car.current.rotation) * (b.current.position - ahead);
            if (std::abs(local.x) < 1.4f && std::abs(local.z) < 2.9f && std::abs(local.y) < 1.5f) {
                m_bikes->knock(b, v * (0.3f * m_bikes->design(b).mass));
                break;
            }
        }
    }
    m_bikes->beforePhysics(kStep);
}

void Simulation::stepBikesAfter()
{
    m_bikes->afterPhysics(kStep);
    for (const bikes::BikeEvent& e : m_bikes->takeEvents()) {
        m_bikeEvents.push_back({++m_bikeEventCount, e});
        if (m_bikeEvents.size() > 64)
            m_bikeEvents.erase(m_bikeEvents.begin());
        if (e.kind != bikes::BikeEventKind::Thrown || !m_playerBike || e.bike != m_playerBike->id)
            continue;
        // Off over the bars or down the road: the body carries the bike's speed from before the hit.
        const glm::quat rot = m_playerBike->current.rotation;
        bikes::Bike& fell = *m_playerBike;
        m_playerBike = nullptr;
        if (glm::length(e.velocity) < 3.0f && footDownOff(fell, rot)) {
            // Toppling at a walking pace (leant on a car, tipped at a standstill): a foot goes down and he
            // steps off it, not a tumble over whatever it leant on (vvslov's 12-26 playtest, 12:05).
            redline::log::info("Stepped off the bike as it went over");
            continue;
        }
        m_player->ejectFromCar(e.position, rot, e.velocity);
        redline::log::info("Thrown off the bike");
    }
    if (m_playerBike) {
        // Ridden into deep water: off, and swimming.
        const glm::vec3 hips = m_bikes->saddlePosition(*m_playerBike);
        if (hips.y < m_water->heightAt({hips.x, hips.z}) - 0.2f) {
            const glm::vec3 fwd = m_playerBike->current.rotation * glm::vec3(0, 0, 1);
            m_bikes->leave(*m_playerBike);
            m_player->exitCar(hips, std::atan2(fwd.x, fwd.z), m_playerBike->velocity);
            m_playerBike = nullptr;
            redline::log::info("Rode into the water");
        }
    }
    if (m_playerBike)
        stepBikeRider(false);

    m_bikePrompt.clear();
    if (!m_playerCar && !m_playerBoat && !m_playerBike && m_player->state() == Player::State::OnFoot)
        if (const bikes::Bike* b = m_bikes->nearest(m_player->feet() + glm::vec3(0.0f, 0.6f, 0.0f), 1.3f)) {
            const std::string name = bikes::displayName(m_bikes->design(*b));
            m_bikePrompt = b->docked ? "F: unlock a " + name : b->down ? "F: pick up the " + name : "F: ride the " + name;
        }
}

void Simulation::stepBikeDocks(const glm::vec3& me)
{
    auto far2 = [&](const glm::vec3& p, float r) {
        const glm::vec2 d(p.x - me.x, p.z - me.z);
        return glm::dot(d, d) > r * r;
    };
    // Four times a second: the docked bikes near the player become real (they can be taken, knocked
    // over, run into); the far ones go back to being drawn in their bays.
    m_bikeRealTimer -= kStep;
    if (m_bikeRealTimer <= 0.0f) {
        m_bikeRealTimer = 0.25f;
        for (BikeDock& dock : m_bikeDocks) {
            const bool near = !far2(dock.position, kDockReal), farOff = far2(dock.position, kDockReal + 15.0f);
            for (int bay = 0; bay < dock.bays; ++bay) {
                bikes::Bike*& real = dock.bayBike[size_t(bay)];
                const int model = dock.bayModel[size_t(bay)];
                if (near && !real && model >= 0) {
                    real = m_bikes->spawnParked(model, dock.bayPosition(bay), dock.yaw, true);
                } else if (farOff && real && real->parked && real != m_playerBike &&
                           (real->docked || (dock.motos && glm::length(glm::vec2(real->current.position.x - dock.bayPosition(bay).x, real->current.position.z - dock.bayPosition(bay).z)) < 0.6f))) {
                    m_bikes->remove(real);
                    real = nullptr;
                }
            }
        }
    }

    // Every couple of seconds: fill the docks round the player, drop the far ones, tidy away bikes
    // left lying about far off.
    m_bikeDockTimer -= kStep;
    if (m_bikeDockTimer > 0.0f)
        return;
    m_bikeDockTimer = 2.0f;
    std::vector<bikes::Bike*> gone;
    for (const auto& b : m_bikes->bikes())
        if (b.get() != m_playerBike && !b->docked && far2(b->current.position, kLooseDrop))
            gone.push_back(b.get());
    for (size_t i = 0; i < m_bikeDocks.size();)
        if (far2(m_bikeDocks[i].position, kDockDrop)) {
            for (bikes::Bike* b : m_bikeDocks[i].bayBike)
                if (b && b->docked)
                    gone.push_back(b);
            m_bikeDocks.erase(m_bikeDocks.begin() + std::ptrdiff_t(i));
        } else {
            ++i;
        }
    for (bikes::Bike* b : gone)
        m_bikes->remove(b);
    if (!bikeDocksEnabled || m_world->settings().year != 0) // share bikes and scooters are today's
        return;

    // New docks: on the low-Z sidewalk of one city block in four with a street along it.
    const World& w = *m_world;
    const float pitch = w.pitch();
    const int r = int(std::ceil(kDockStream / pitch)) + 1;
    const int cx = w.blockX(me.x), cz = w.blockZ(me.z), n = w.blocksPerSide();
    const float kerb = w.settings().kerbHeight;
    // And scooter corrals (F2): a painted box with a lock-to rail on the sidewalk of another one block in
    // four, where the two rental fleets' scooters stand side by side on their stands.
    for (int bz = std::max(cz - r, 1); bz <= std::min(cz + r, n - 1); ++bz)
        for (int bx = std::max(cx - r, 0); bx <= std::min(cx + r, n - 1); ++bx) {
            const uint64_t h = hashOf(w.settings().seed, 0xB1CEu, legacyBlock(bx), legacyBlock(bz));
            const bool corral = h % 4 == 2;
            const bool motos = h % 4 == 1; // (F3) a few motorbikes parked along the kerb
            const bool along = corral || motos;
            if ((h % 4 != 0 && !along) || !w.isUrban(bx, bz) || w.roadX(bx, bz) != RoadKind::Street)
                continue;
            if (std::any_of(m_bikeDocks.begin(), m_bikeDocks.end(), [&](const BikeDock& k) { return k.id == h; }))
                continue;
            if (std::find(m_bikeDockNoRoom.begin(), m_bikeDockNoRoom.end(), h) != m_bikeDockNoRoom.end())
                continue;
            BikeDock dock;
            dock.id = h;
            dock.corral = corral;
            dock.motos = motos;
            dock.bays = motos ? 2 + int((h >> 8) % 3) : corral ? 3 + int((h >> 8) % 4) : 6 + int((h >> 8) % 7); // 2..4 motorbikes, 3..6 scooters, 6..12 bikes
            dock.spacing = motos ? kMotoSpacing : corral ? kCorralSpacing : kDockSpacing;
            const float length = float(dock.bays - 1) * dock.spacing;
            // Clear of the street furniture: lamps, meters, hydrants, racks, boxes and benches (StreetProps), and the
            // tree pits between the lamps (WorldMeshes: every 22 m from 20 m, 1.6 m in from the kerb, 1.4 m square).
            // Slide along the kerb from the spot the block's dice pick until the whole footprint is clear.
            const BlockPlan plan = w.planBlock(bx, bz);
            std::vector<StreetProp> props;
            streetPropsForBlock(w, bx, bz, props);
            // And the city's signs on posts at the kerb (city/CityView, SnowPlowView): street-cleaning days every
            // 19 m, snow route signs every 55 m on the arterials, and the overnight ban's beside them.
            std::vector<glm::vec2> posts;
            for (int side = 0; side < 4; ++side) {
                const city::Face f{bx, bz, side};
                const city::FaceGeometry g = city::faceGeometry(w, f);
                if (!g.street)
                    continue;
                for (float a = 7.0f; a < g.length() - 4.0f; a += 19.0f)
                    posts.push_back(g.kerb(a, 0.35f));
                if (city::snowRoute(w, f))
                    for (float a = 15.0f; a < g.length() - 10.0f; a += 55.0f) {
                        posts.push_back(g.kerb(a, 0.4f));
                        posts.push_back(g.kerb(a + 24.0f, 0.4f));
                    }
            }
            const float kerbZ = plan.z0;
            const float z = kerbZ + (motos ? kMotoFromKerb : corral ? kCorralFromKerb : kDockFromKerb);
            const float za = along ? kerbZ + 0.02f : z - 1.05f, zb = motos ? z + 0.75f : corral ? z + 0.62f : z + 1.15f;
            const float before = along ? 0.5f * dock.spacing + 0.2f : 1.45f, after = along ? 0.5f * dock.spacing + 0.2f : 0.5f;
            auto clearAt = [&](float xs) {
                const float xa = xs - before, xb = xs + length + after;
                if (xa < plan.x0 + 1.0f || xb > plan.x1 - 1.0f)
                    return false;
                for (const StreetProp& p : props)
                    if (p.kind != StreetPropKind::Manhole && p.position.x > xa - 0.45f && p.position.x < xb + 0.45f && p.position.z > za - 0.45f &&
                        p.position.z < zb + 0.45f)
                        return false;
                for (const glm::vec2& q : posts)
                    if (q.x > xa - 0.3f && q.x < xb + 0.3f && q.y > za - 0.3f && q.y < zb + 0.3f)
                        return false;
                for (float t = 20.0f; t < plan.x1 - plan.x0 - 8.0f; t += 22.0f) {
                    const float tx = plan.x0 + t, tz = kerbZ + 1.6f;
                    if (tx > xa - 0.8f && tx < xb + 0.8f && tz > za - 0.8f && tz < zb + 0.8f)
                        return false;
                }
                return true;
            };
            const float want = plan.x0 + (plan.x1 - plan.x0) * (0.3f + 0.3f * float((h >> 16) % 100) / 100.0f) - length * 0.5f;
            float x0 = want;
            bool room = false;
            for (int k = 0; k <= 60 && !room; ++k) {
                x0 = want + float((k + 1) / 2) * 0.75f * (k % 2 ? 1.0f : -1.0f);
                room = clearAt(x0);
            }
            if (!room) {
                m_bikeDockNoRoom.push_back(h); // nowhere clear on this block's kerb: don't ask again
                continue;
            }
            dock.position = {x0, 0.0f, z};
            // Bikes: noses +Z, into the block, back wheels toward the kerb. Scooters: parked along the kerb, noses +X.
            dock.yaw = along ? 0.5f * 3.14159265f : 0.0f;
            if (far2(dock.position, kDockStream))
                continue;
            // On clear, flat sidewalk at both ends (no lamp post, tree or step in the way), once the
            // ground there has loaded (no preload: that would change what's loaded round the player).
            float ys[3]{};
            bool flat = true;
            for (int e = 0; e < 3 && flat; ++e) {
                const glm::vec3 at(x0 + float(e) * 0.5f * length, 0.0f, z); // both ends and the middle (a tree pit, a meter)
                const float ground = w.groundHeight({at.x, at.z});
                const RayHit hit = m_physics->castRay(glm::vec3(at.x, ground + 4.0f, at.z), glm::vec3(at.x, ground - 3.0f, at.z));
                flat = hit.hit && std::abs(hit.point.y - (ground + kerb)) < 0.35f && hit.normal.y > 0.97f;
                ys[e] = hit.point.y;
            }
            if (!flat || std::abs(ys[0] - ys[2]) > 0.08f || std::abs(ys[1] - ys[0]) > 0.08f)
                continue;
            dock.position.y = 0.5f * (ys[0] + ys[2]);
            // Some bays full, some empty; about one bike in four is the electric one.
            dock.bayModel.assign(size_t(dock.bays), -1);
            dock.bayBike.assign(size_t(dock.bays), nullptr);
            for (int bay = 0; bay < dock.bays; ++bay) {
                const uint64_t bh = hashOf(h, bay);
                if (bh % 10 < (corral || motos ? 3u : 4u))
                    continue;
                if (motos) {
                    // vvslov's motorbikes where their packs are here (the dirt bikes don't park on city streets),
                    // else the drawn ones; never the police's.
                    static const std::vector<int> kParked = [] {
                        std::vector<int> v;
                        const auto& cat = bikes::bikeCatalogue();
                        for (int m = int(bikes::BikeModel::NightjarV4); m < int(bikes::BikeModel::Count); ++m)
                            if (cat[size_t(m)].kind != bikes::BikeKind::DirtBike && bikes::bikeAvailable(cat[size_t(m)]))
                                v.push_back(m);
                        if (v.empty())
                            v = {int(bikes::BikeModel::WaspaPrimadonna), int(bikes::BikeModel::RoninRWan), int(bikes::BikeModel::KaboomiZinja),
                                 int(bikes::BikeModel::BologneseMonstrosity), int(bikes::BikeModel::HogwashRoadBaron),
                                 int(bikes::BikeModel::BavariaRT), int(bikes::BikeModel::DirtsuCRUgh), int(bikes::BikeModel::KtnExcess),
                                 int(bikes::BikeModel::DirtsuGromish), int(bikes::BikeModel::ZerroVolt)};
                        return v;
                    }();
                    dock.bayModel[size_t(bay)] = kParked[size_t((bh >> 12) % kParked.size())];
                } else if (corral) // the two fleets, about half each
                    dock.bayModel[size_t(bay)] = int(bh >> 12) % 2 == 0 ? int(bikes::BikeModel::BurdOne) : int(bikes::BikeModel::LameGen4);
                else
                    dock.bayModel[size_t(bay)] = int(bh >> 12) % 4 == 0 ? int(bikes::BikeModel::DivvyUpE) : int(bikes::BikeModel::DivvyUp);
            }
            m_bikeDocks.push_back(dock);
            if (std::getenv("REDLINE_BIKE_DEBUG")) {
                char line[160];
                std::snprintf(line, sizeof line, "%s: %d bays at %.1f %.2f %.1f", motos ? "Motorbikes" : corral ? "Scooter corral" : "Bike dock", dock.bays, double(dock.position.x), double(dock.position.y),
                              double(dock.position.z));
                redline::log::info(line);
            }
        }
}

} // namespace sandbox

namespace sandbox {

// Sat in a car's seat; or astride a quad or a trike: hips on the seat, hands on the grips as the bars turn with the
// front wheels (one to one, about the head stock), feet on the pegs or footboards, leaning toward the bars.
void Simulation::seatPlayerIn(const Car& car)
{
    const CarModelData& md = m_carModels[size_t(car.model)];
    if (!md.astride.on) {
        // At the wheel as the traffic's drivers sit (vehicles/Occupants): hands on the rim turning with it,
        // looking into the turn. Seen through the glass, and in an open car.
        const float steer = car.vehicle->steerAngleSmoothed();
        const glm::vec3 v = car.vehicle->state().velocity;
        const float sway = std::clamp(glm::dot(v, car.current.rotation * glm::vec3(1, 0, 0)) * 0.04f, -0.2f, 0.2f);
        m_driveLook += (-steer * 0.9f + sway - m_driveLook) * 0.08f;
        redline::physics::HumanoidPose pose = Occupants::driving(steer, m_driveLook);
        Occupants::gripWheel(m_player->rig(), pose, md, glm::inverse(car.current.rotation) * (seatPosition(car) - car.current.position), steer);
        m_player->sitIn(seatPosition(car), seatRotation(car), pose);
        return;
    }
    const CarModelData::Astride& a = md.astride;
    const glm::quat rot = car.current.rotation;
    const glm::vec3 pos = car.current.position;
    const auto& w = car.vehicle->wheels();
    const float steer = 0.5f * (w[0].steerAngle + w[1].steerAngle);
    const glm::quat turn = glm::angleAxis(steer, a.steerAxis);
    auto grip = [&](const glm::vec3& g) { return pos + rot * (a.steerPivot + turn * (g - a.steerPivot)); };
    Player::BikeRide ride;
    ride.rotation = rot;
    ride.hips = seatPosition(car);
    ride.handL = grip(a.gripL);
    ride.handR = grip(a.gripR);
    ride.footL = pos + rot * a.footL;
    ride.footR = pos + rot * a.footR;
    ride.crouch = a.crouch;
    m_player->rideBike(ride);
}

} // namespace sandbox
