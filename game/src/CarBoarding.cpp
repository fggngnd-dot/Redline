// Into a car and out of it (Simulation.h: CarBoarding).
//
// Getting in takes about two seconds, as people do it (vvslov's reference
// footage: the door opened in about 0.3 s while still walking up, 0.6 s to
// duck and get a leg in, 0.8 s to sit and pull the door shut): a step or two to
// the driver's door, a hand on it as it swings open, the near leg in and the
// head down under the roof as the hips drop onto the seat, the other leg in as
// he turns to face the wheel, and a reach out for the door to pull it to. The
// engine isn't started by getting in (the vehicle menu or the throttle does that).
//
// Getting out is the same backwards and a little quicker: the door pushed open,
// a turn toward it with the near leg out on the ground, up out of the seat with
// the head ducked, stood up beside the car, and the door swung shut behind as he
// walks off. A high cab (a pickup on big tyres, a truck, a semi) adds a step:
// a foot up first, and a hop down at the end.
//
// Until he's in the seat the car is his (the police, the radio and the camera
// see him in it), but the driver's input is held: no throttle, no reverse, the
// handbrake on.

#include "Simulation.h"

#include "CarModels.h"
#include "Cars.h"
#include "Player.h"
#include "World.h"
#include "vehicles/Occupants.h"

#include <redline/Log.h>
#include <redline/physics/Vehicle.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <array>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <vector>

namespace sandbox {

using redline::physics::HumanoidPose;
namespace phys = redline::physics;

namespace {

constexpr float kPi = 3.14159265f;

glm::quat yawRot(float yaw) { return glm::angleAxis(yaw, glm::vec3(0, 1, 0)); }

float smooth(float t)
{
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float lerpAngle(float a, float b, float t)
{
    float d = b - a;
    while (d > kPi)
        d -= 2.0f * kPi;
    while (d < -kPi)
        d += 2.0f * kPi;
    return a + d * t;
}

HumanoidPose blendPose(const HumanoidPose& a, const HumanoidPose& b, float t)
{
    HumanoidPose p;
    for (int i = 0; i < phys::BoneCount; ++i)
        p.local[size_t(i)] = glm::slerp(a.local[size_t(i)], b.local[size_t(i)], t);
    p.pelvisOffset = glm::mix(a.pelvisOffset, b.pelvisOffset, t);
    return p;
}

// The bones on the door's side and the far side (door 0 is on the car's left, +x: his left as he sits).
struct Sides {
    phys::Bone armOut, foreOut, thighOut, shinOut, armIn, foreIn, thighIn, shinIn;
    float out; // +1: the door is on his left
};

Sides sidesFor(int door)
{
    if (door == 0)
        return {phys::UpperArmL, phys::ForeArmL, phys::ThighL, phys::ShinL, phys::UpperArmR, phys::ForeArmR, phys::ThighR, phys::ShinR, 1.0f};
    return {phys::UpperArmR, phys::ForeArmR, phys::ThighR, phys::ShinR, phys::UpperArmL, phys::ForeArmL, phys::ThighL, phys::ShinL, -1.0f};
}

const glm::vec3 X{1, 0, 0}, Z{0, 0, 1};

// Stood at the door, his near hand on the handle (forward and down: the handle's at his hip).
HumanoidPose atTheHandle(const Sides& s)
{
    HumanoidPose p;
    p.local[s.armOut] = glm::angleAxis(glm::radians(-48.0f), X);
    p.local[s.foreOut] = glm::angleAxis(glm::radians(-28.0f), X);
    p.local[phys::Head] = glm::angleAxis(glm::radians(8.0f), X); // glancing down at it
    return p;
}

// A foot up on the cab's step, a hand on the grab handle (a truck, a lifted pickup).
HumanoidPose footUp(const Sides& s)
{
    HumanoidPose p;
    p.local[phys::Spine] = glm::angleAxis(glm::radians(10.0f), X);
    p.local[s.thighIn] = glm::angleAxis(glm::radians(-62.0f), X);
    p.local[s.shinIn] = glm::angleAxis(glm::radians(72.0f), X);
    p.local[s.armOut] = glm::angleAxis(glm::radians(-120.0f), X);
    p.local[s.foreOut] = glm::angleAxis(glm::radians(-25.0f), X);
    p.local[s.armIn] = glm::angleAxis(glm::radians(-70.0f), X);
    p.local[phys::Head] = glm::angleAxis(glm::radians(-8.0f), X);
    return p;
}

// Halfway in: folded at the hips under the roof line, the near leg (the one toward the wheel) in,
// a hand on the door frame, the other leg still on the ground.
HumanoidPose duckingIn(const Sides& s)
{
    HumanoidPose p;
    p.local[phys::Spine] = glm::angleAxis(glm::radians(30.0f), X);
    p.local[phys::Chest] = glm::angleAxis(glm::radians(8.0f), X);
    p.local[phys::Head] = glm::angleAxis(glm::radians(-10.0f), X);
    p.local[s.thighIn] = glm::angleAxis(glm::radians(-78.0f), X);
    p.local[s.shinIn] = glm::angleAxis(glm::radians(84.0f), X);
    p.local[s.thighOut] = glm::angleAxis(glm::radians(-34.0f), X);
    p.local[s.shinOut] = glm::angleAxis(glm::radians(46.0f), X);
    p.local[s.armOut] = glm::angleAxis(glm::radians(-95.0f), X);
    p.local[s.foreOut] = glm::angleAxis(glm::radians(-30.0f), X);
    p.local[s.armIn] = glm::angleAxis(glm::radians(-55.0f), X);
    p.local[s.foreIn] = glm::angleAxis(glm::radians(-35.0f), X);
    return p;
}

// Down on the seat, still turned toward the door, the outer leg still out on the sill.
HumanoidPose sideSitting(const Sides& s)
{
    HumanoidPose p = seatedPose();
    p.local[phys::Spine] = glm::angleAxis(glm::radians(8.0f), X);
    p.local[s.thighOut] = glm::angleAxis(glm::radians(-70.0f), X);
    p.local[s.shinOut] = glm::angleAxis(glm::radians(55.0f), X);
    p.local[s.armOut] = glm::angleAxis(glm::radians(-40.0f), X);
    p.local[s.armIn] = glm::angleAxis(glm::radians(-50.0f), X);
    p.local[s.foreIn] = glm::angleAxis(glm::radians(-40.0f), X);
    return p;
}

// At the wheel, the near arm reaching out for the door's pull to swing it shut.
HumanoidPose pullingShut(const Sides& s)
{
    HumanoidPose p = Occupants::driving(0.0f, 0.15f * s.out);
    p.local[s.armOut] = glm::angleAxis(glm::radians(-62.0f), X) * glm::angleAxis(glm::radians(-28.0f * s.out), Z);
    p.local[s.foreOut] = glm::angleAxis(glm::radians(-18.0f), X);
    p.local[phys::Head] = glm::angleAxis(glm::radians(0.35f * s.out), glm::vec3(0, 1, 0));
    return p;
}

struct Beat {
    float t;
    glm::vec3 pelvis; // car frame
    float yaw;        // car frame
    HumanoidPose pose;
};

void playBeats(const std::vector<Beat>& beats, float t, glm::vec3& pelvis, float& yaw, HumanoidPose& pose)
{
    size_t k = 0;
    while (k + 2 < beats.size() && t > beats[k + 1].t)
        ++k;
    const Beat& a = beats[k];
    const Beat& b = beats[k + 1];
    const float u = smooth((t - a.t) / std::max(b.t - a.t, 1e-3f));
    pelvis = glm::mix(a.pelvis, b.pelvis, u);
    yaw = lerpAngle(a.yaw, b.yaw, u);
    pose = blendPose(a.pose, b.pose, u);
}

// Where to stand to use this door (car frame): the model's driver's door, mirrored for the other side.
glm::vec3 standPoint(const CarModelData& m, int door)
{
    const float x = std::abs(m.driverDoor.x);
    return {door == 0 ? x : -x, m.driverDoor.y, m.driverDoor.z};
}

// The top of the door opening over z (car frame): the roof line there less its skin and the door's frame. 0: not known.
float doorTopAt(const CarModelData& m, float z)
{
    const std::vector<CarSection>& sec = m.shape.sections;
    for (size_t i = 1; i < sec.size(); ++i)
        if (z >= sec[i - 1].z && z <= sec[i].z && sec[i].z > sec[i - 1].z) {
            const float t = (z - sec[i - 1].z) / (sec[i].z - sec[i - 1].z);
            return glm::mix(sec[i - 1].top, sec[i].top, t) - 0.07f;
        }
    return 0.0f;
}

// Ducking through the door: his head kept under the opening's top (it slid through the roof rail in low cars: from
// his eyes, the view went through the lining). He folds further at the hips and chest first, then sinks lower over
// the sill, no lower than `lowest`. REDLINE_OLD_DOOR_DUCK=1: as before.
void duckUnderRoof(const CarModelData& m, const phys::HumanoidRig& rig, float z, glm::vec3& sill, float lowest, HumanoidPose& duck)
{
    static const bool old = std::getenv("REDLINE_OLD_DOOR_DUCK") != nullptr;
    const float top = doorTopAt(m, z);
    if (old || top <= 0.0f)
        return;
    auto headTopOver = [&](const HumanoidPose& p) {
        std::array<phys::BoneTransform, phys::BoneCount> w;
        rig.poseToWorld(p, glm::vec3(0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), w);
        return w[phys::Head].position.y + 0.2f - w[phys::Pelvis].position.y; // (the crown about 20 cm over the head's joint)
    };
    const glm::quat spine = duck.local[phys::Spine], chest = duck.local[phys::Chest];
    float over = sill.y + headTopOver(duck) - (top - 0.03f);
    for (int k = 1; k <= 5 && over > 0.0f; ++k) {
        duck.local[phys::Spine] = glm::angleAxis(glm::radians(5.0f * float(k)), X) * spine;
        duck.local[phys::Chest] = glm::angleAxis(glm::radians(2.5f * float(k)), X) * chest;
        over = sill.y + headTopOver(duck) - (top - 0.03f);
    }
    if (over > 0.0f)
        sill.y = std::max(sill.y - over, lowest);
}

// The whole way in or out, as beats (car frame). `pelvisUp`: his pelvis over his feet stood up.
std::vector<Beat> beatsFor(const CarBoarding& b, const CarModelData& m, const phys::HumanoidRig& rig, float pelvisUp, float steer, float look)
{
    const Sides s = sidesFor(b.door);
    const glm::vec3 seat = b.across ? m.driverSeat * glm::vec3(-1.0f, 1.0f, 1.0f) : m.driverSeat; // (the seat by his door)
    const glm::vec3 stand = standPoint(m, b.door);
    const glm::vec3 standPelvis{stand.x, b.standY + pelvisUp, stand.z}; // beside the opening (where he stands when out)
    // The sill: the hips pass over it, low under the roof, a hand's width over the seat.
    glm::vec3 sill{glm::mix(seat.x, standPelvis.x, 0.55f), std::max(seat.y + 0.12f, b.standY + pelvisUp * 0.72f), seat.z + 0.05f};
    const float facingCar = -s.out * 0.35f; // stood at the door: facing forward, turned a little toward the car
    const float turnedOut = s.out * 0.9f;   // sat down sideways, back to the far seat
    const bool high = seat.y - b.standY > pelvisUp * 0.75f; // a cab he has to climb up into
    static const HumanoidPose kStand{};
    const HumanoidPose handle = atTheHandle(s), side = sideSitting(s), pull = pullingShut(s), step = footUp(s);
    HumanoidPose duck = duckingIn(s);
    duckUnderRoof(m, rig, seat.z, sill, seat.y + 0.05f, duck);
    HumanoidPose wheel = Occupants::driving(steer, look);
    Occupants::gripWheel(rig, wheel, m, m.driverSeat, steer); // (as he'll sit once in: no jump at the end)
    std::vector<Beat> beats;
    if (b.phase == CarBoarding::Phase::In) {
        const float w = b.approach - 0.4f; // (the rest of it starts once he's at the door)
        beats.push_back({0.0f, b.startPelvis, b.startYaw, kStand});
        beats.push_back({b.approach, standPelvis, facingCar, handle}); // at the door as it swings open
        if (high) {
            const glm::vec3 up{standPelvis.x - s.out * 0.15f, standPelvis.y + (seat.y - b.standY - pelvisUp * 0.6f) * 0.6f, standPelvis.z};
            beats.push_back({w + 0.75f, up, facingCar * 0.5f, step}); // a foot up on the step, hand on the grab handle
            beats.push_back({w + 1.1f, sill + glm::vec3(0.0f, 0.05f, 0.0f), turnedOut * 0.6f, duck});
        } else {
            beats.push_back({w + 0.85f, sill, turnedOut * 0.55f, duck}); // the near leg in, ducking under the roof
        }
        beats.push_back({w + 1.3f, seat + glm::vec3(s.out * 0.1f, 0.0f, 0.0f), turnedOut * 0.5f, side}); // down on the seat
        beats.push_back({w + 1.6f, seat, 0.0f, pull});                                                    // legs in, reaching for the door
        beats.push_back({w + CarBoarding::kIn, seat, 0.0f, wheel});                                         // pulled it shut
        if (b.across) // in on the passenger's side: over to the wheel
            beats.push_back({b.length(), m.driverSeat, 0.0f, wheel});
    } else {
        beats.push_back({0.0f, seat, 0.0f, wheel});
        beats.push_back({0.35f, seat + glm::vec3(s.out * 0.1f, 0.0f, 0.0f), turnedOut * 0.5f, side}); // the door pushed open, turned to it
        beats.push_back({0.8f, sill, turnedOut * 0.45f, duck});                                       // up and out under the roof
        if (high) {
            const glm::vec3 down{standPelvis.x, standPelvis.y + (seat.y - b.standY - pelvisUp * 0.6f) * 0.5f, standPelvis.z};
            beats.push_back({1.15f, down, facingCar * 0.3f, step});
        }
        beats.push_back({1.4f, standPelvis - glm::vec3(s.out * 0.08f, 0.0f, 0.0f), s.out * 0.25f, kStand}); // stood up beside it
        beats.push_back({CarBoarding::kOut, standPelvis + glm::vec3(s.out * 0.14f, 0.0f, 0.0f), 0.0f, kStand}); // a step clear of the body
    }
    return beats;
}

float yawOf(const glm::quat& q)
{
    const glm::vec3 f = q * glm::vec3(0, 0, 1);
    return std::atan2(f.x, f.z);
}

} // namespace

void Simulation::startBoarding(Car& car, int door)
{
    const glm::quat inv = glm::inverse(car.current.rotation);
    m_board = {};
    m_board.phase = CarBoarding::Phase::In;
    m_board.carId = car.id;
    m_board.door = door;
    m_board.startPelvis = inv * (m_player->bones()[phys::Pelvis].position - car.current.position);
    m_board.startYaw = m_player->yaw() - yawOf(car.current.rotation);
    const CarModelData& m = m_carModels[size_t(car.model)];
    // From the passenger's side (his feet nearer that door): in that way and over to the wheel.
    const glm::vec3 local = inv * (m_player->feet() - car.current.position);
    const int near = local.x > 0.0f ? 0 : 1;
    if (near != door && std::abs(local.x) > 0.3f && m.seats.size() >= 2) {
        m_board.door = door = near;
        m_board.across = true;
    }
    const glm::vec3 standLocal = standPoint(m, door);
    // A step or two at a walk to where he stands to open it (round the end if he's past it).
    const float walk = glm::length(glm::vec2(local.x - standLocal.x, local.z - standLocal.z));
    m_board.approach = std::clamp(walk / 1.5f, 0.3f, 1.4f);
    const glm::vec3 stand = car.current.position + car.current.rotation * standLocal;
    const redline::physics::RayHit ground = m_physics->castRay(stand + glm::vec3(0, 1.5f, 0), stand - glm::vec3(0, 3.0f, 0));
    const glm::vec3 g = ground.hit ? ground.point : glm::vec3(stand.x, m_player->feet().y, stand.z);
    m_board.standY = (inv * (g - car.current.position)).y;
    car.openDoor(door, 1.0f + m_board.approach); // open as he steps up (pulled to as he sits: stepBoarding)
}

void Simulation::stepWalkToCar(SimInput& input)
{
    Car* car = m_cars->byId(m_board.carId);
    m_board.t += kStep;
    if (!car || m_player->state() != Player::State::OnFoot || m_board.t > 4.0f || glm::length(input.move) > 0.3f) {
        m_board = {}; // it went, he fell, it took too long, or he walked off himself
        return;
    }
    const CarModelData& m = m_carModels[size_t(car->model)];
    const glm::quat inv = glm::inverse(car->current.rotation);
    const glm::vec3 local = inv * (m_player->feet() - car->current.position);
    const float sx = local.x > 0.0f ? 1.0f : -1.0f;
    const glm::vec3 stand(sx * std::abs(m.driverDoor.x), 0.0f, m.driverDoor.z);
    glm::vec3 to = stand;
    // Past the end of the car (in front of it or behind): round the corner first, not through it.
    const float halfLength = m.halfExtents.z + 0.5f, halfWidth = std::abs(m.driverDoor.x);
    if (std::abs(local.z) > halfLength - 0.3f && std::abs(local.x) < halfWidth - 0.1f)
        to = {sx * halfWidth, 0.0f, local.z > 0.0f ? halfLength : -halfLength};
    const glm::vec3 d = car->current.rotation * (to - local);
    const glm::vec2 flat(d.x, d.z);
    const float dist = glm::length(glm::vec2(local.x - stand.x, local.z - stand.z));
    if (dist < 0.4f) {
        input.move = {0.0f, 0.0f};
        getInOrOut(); // at the door: in
        return;
    }
    // Into camera-relative keys (Player.cpp: forward = (sin yaw, -cos yaw), right = (cos yaw, sin yaw)).
    const glm::vec2 dir = flat / std::max(glm::length(flat), 1e-4f);
    const float cy = input.cameraYaw;
    const glm::vec2 fwd(std::sin(cy), -std::cos(cy)), right(std::cos(cy), std::sin(cy));
    const float speed = dist < 1.0f ? 0.6f : 1.0f; // slowing for the last step
    input.move = glm::vec2(glm::dot(dir, right), glm::dot(dir, fwd)) * speed;
    input.walk = true;
    input.sprint = false;
}

void Simulation::startLeaving(int door)
{
    if (!m_playerCar)
        return;
    Car& car = *m_playerCar;
    const glm::quat inv = glm::inverse(car.current.rotation);
    m_board = {};
    m_board.phase = CarBoarding::Phase::Out;
    m_board.carId = car.id;
    m_board.door = door;
    const CarModelData& m = m_carModels[size_t(car.model)];
    const glm::vec3 stand = car.current.position + car.current.rotation * standPoint(m, door);
    const redline::physics::RayHit ground = m_physics->castRay(stand + glm::vec3(0, 1.5f, 0), stand - glm::vec3(0, 3.0f, 0));
    const glm::vec3 g = ground.hit ? ground.point : stand;
    m_board.standY = (inv * (g - car.current.position)).y;
    car.openDoor(door, 1.6f); // pushed open, and swung shut behind him (finishLeaving)
    car.controls.driverLeft(); // the key turns as he gets out (unless he leaves it running)
}

redline::physics::DriverInput Simulation::boardingInput(const redline::physics::DriverInput& wanted) const
{
    if (!boarding())
        return wanted;
    redline::physics::DriverInput d{0.0f, 0.0f, 0.0f, true}; // getting in or out: held on the handbrake, no pedals
    if (m_board.phase == CarBoarding::Phase::Stop && m_playerCar) {
        // Braking to get out: on the brake (never into reverse), still steering; the handbrake at a crawl.
        const float speed = glm::length(m_playerCar->vehicle->state().velocity);
        d = {0.0f, speed > 1.5f ? 1.0f : 0.0f, wanted.steer, speed <= 1.5f};
    }
    return d;
}

bool Simulation::stepBoarding(Car& car)
{
    if (m_board.phase == CarBoarding::Phase::None || m_board.carId != car.id)
        return false;
    if (m_board.phase == CarBoarding::Phase::Stop) {
        // F while it was still rolling: he brakes it to a stop, then climbs out (F again on the way: he jumps).
        m_board.t += kStep;
        if (glm::length(car.vehicle->state().velocity) < 1.0f)
            startLeaving(m_board.door);
        else if (m_board.t > 8.0f)
            m_board = {}; // (it won't stop: a hill, ice; he stays at the wheel)
        return false; // (sat at the wheel meanwhile)
    }
    m_board.t += kStep;
    const CarModelData& m = m_carModels[size_t(car.model)];
    const float pelvisUp = m_player->rig().restJoint(phys::Pelvis).y;
    glm::vec3 pelvis;
    float yaw = 0.0f;
    HumanoidPose pose;
    playBeats(beatsFor(m_board, m, m_player->rig(), pelvisUp, 0.0f, 0.0f), m_board.t, pelvis, yaw, pose);
    if (m_board.phase == CarBoarding::Phase::In) {
        if (m_board.t < 1.05f + m_board.approach)
            car.doorTarget[size_t(m_board.door)] = 1.0f, car.doorHold[size_t(m_board.door)] = 0.3f;
        else
            car.doorTarget[size_t(m_board.door)] = 0.0f, car.doorHold[size_t(m_board.door)] = 0.0f; // pulled to
        if (m_board.t >= m_board.length()) {
            m_board = {};
            return false; // in the seat: seatPlayerIn from now on
        }
    } else {
        if (m_board.t < 1.35f)
            car.doorTarget[size_t(m_board.door)] = 1.0f, car.doorHold[size_t(m_board.door)] = 0.3f;
        if (m_board.t >= CarBoarding::kOut) {
            finishLeaving(car);
            return true;
        }
    }
    m_player->placePosed(pose, car.current.position + car.current.rotation * pelvis, car.current.rotation * yawRot(yaw));
    return true;
}

void Simulation::finishLeaving(Car& car)
{
    const CarModelData& model = m_carModels[size_t(car.model)];
    const glm::quat rot = car.current.rotation;
    const int door = m_board.door;
    const bool walked = m_board.phase == CarBoarding::Phase::Out; // (stood beside it already: the door goes to behind him)
    glm::vec3 feet = car.current.position + rot * standPoint(model, door);
    if (walked)
        feet = car.current.position + rot * glm::vec3(standPoint(model, door).x, m_board.standY, standPoint(model, door).z);
    car.openDoor(door, walked ? 0.25f : 1.6f); // out, and it swings shut behind
    const redline::physics::RayHit ground = m_physics->castRay(feet + glm::vec3(0, 1.5f, 0), feet - glm::vec3(0, 3.0f, 0));
    if (ground.hit && !walked)
        feet.y = ground.point.y + 0.03f;
    if (!walked)
        car.controls.driverLeft(); // the key turns as Teo gets out (unless he leaves it running)
    m_board = {};
    m_player->exitCar(feet, yawOf(rot), car.vehicle->state().velocity, walked); // (eased from the last beat's pose)
    m_cars->lastCarId = car.id; // left where you parked it (towed if it's in the street cleaning's way)
    m_playerCar = nullptr;
    m_cars->playerCarId = 0;
    redline::log::info("Out of the car");
}

} // namespace sandbox
