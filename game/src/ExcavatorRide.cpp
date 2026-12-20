// Into an excavator's cab, at its levers, and out again (Simulation.h: ExcavatorRide).
//
// Climbing in takes about two seconds, as an operator does it: a step to the
// machine, his right foot up on the track shoe and his left hand on the cab's
// grab rail, the cab door (hinged at its back edge) swung out, up onto the
// track, in sideways through the door, down into the seat, the door pulled
// shut. Climbing out is quicker, about 0.8 s: the door pushed open, out onto
// the track, a hop down to the ground.
//
// While he's sitting there, SimInput::excavator works the machine
// (CityServices::operateExcavator). Every excavator near him is solid: a
// kinematic box for the tracks and one for the house, moved with it every
// step, so it shoves cars it drives into and people can't walk through it.

#include "Simulation.h"

#include "Cars.h"
#include "Player.h"
#include "World.h"

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>

#include <redline/Log.h>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox {

using redline::physics::HumanoidPose;
namespace phys = redline::physics;

namespace {

constexpr float kPi = 3.14159265f;

glm::quat yawRot(float yaw) { return glm::angleAxis(yaw, glm::vec3(0, 1, 0)); }

// The body's key poses on the way in and out.
HumanoidPose standing() { return HumanoidPose{}; }

HumanoidPose footOnShoe()
{
    // Right foot up on the track shoe (knee high), left hand up on the grab rail.
    HumanoidPose p;
    const glm::vec3 X{1, 0, 0}, Z{0, 0, 1};
    p.local[phys::Spine] = glm::angleAxis(glm::radians(10.0f), X);
    p.local[phys::ThighR] = glm::angleAxis(glm::radians(-68.0f), X);
    p.local[phys::ShinR] = glm::angleAxis(glm::radians(78.0f), X);
    p.local[phys::FootR] = glm::angleAxis(glm::radians(-10.0f), X);
    p.local[phys::UpperArmL] = glm::angleAxis(glm::radians(-150.0f), X) * glm::angleAxis(glm::radians(-10.0f), Z);
    p.local[phys::ForeArmL] = glm::angleAxis(glm::radians(-20.0f), X);
    p.local[phys::UpperArmR] = glm::angleAxis(glm::radians(-70.0f), X) * glm::angleAxis(glm::radians(15.0f), Z); // reaching for the door
    p.local[phys::ForeArmR] = glm::angleAxis(glm::radians(-30.0f), X);
    p.local[phys::Head] = glm::angleAxis(glm::radians(-12.0f), X); // looking up at the cab
    return p;
}

HumanoidPose upOnTrack()
{
    // Stood up on the track, left knee coming up for the door sill, both hands on the cab.
    HumanoidPose p;
    const glm::vec3 X{1, 0, 0}, Z{0, 0, 1};
    p.local[phys::Spine] = glm::angleAxis(glm::radians(18.0f), X);
    p.local[phys::Chest] = glm::angleAxis(glm::radians(6.0f), X);
    p.local[phys::ThighL] = glm::angleAxis(glm::radians(-50.0f), X);
    p.local[phys::ShinL] = glm::angleAxis(glm::radians(65.0f), X);
    p.local[phys::UpperArmL] = glm::angleAxis(glm::radians(-120.0f), X) * glm::angleAxis(glm::radians(-8.0f), Z);
    p.local[phys::ForeArmL] = glm::angleAxis(glm::radians(-25.0f), X);
    p.local[phys::UpperArmR] = glm::angleAxis(glm::radians(-95.0f), X) * glm::angleAxis(glm::radians(10.0f), Z);
    p.local[phys::ForeArmR] = glm::angleAxis(glm::radians(-35.0f), X);
    return p;
}

HumanoidPose ducking()
{
    // Folded through the door frame, sideways.
    HumanoidPose p;
    const glm::vec3 X{1, 0, 0}, Z{0, 0, 1};
    p.local[phys::Spine] = glm::angleAxis(glm::radians(32.0f), X);
    p.local[phys::Chest] = glm::angleAxis(glm::radians(8.0f), X);
    p.local[phys::Head] = glm::angleAxis(glm::radians(-14.0f), X);
    p.local[phys::ThighL] = p.local[phys::ThighR] = glm::angleAxis(glm::radians(-72.0f), X);
    p.local[phys::ShinL] = p.local[phys::ShinR] = glm::angleAxis(glm::radians(82.0f), X);
    p.local[phys::UpperArmL] = glm::angleAxis(glm::radians(-80.0f), X) * glm::angleAxis(glm::radians(-10.0f), Z);
    p.local[phys::UpperArmR] = glm::angleAxis(glm::radians(-60.0f), X) * glm::angleAxis(glm::radians(12.0f), Z);
    p.local[phys::ForeArmL] = p.local[phys::ForeArmR] = glm::angleAxis(glm::radians(-40.0f), X);
    return p;
}

HumanoidPose stepDown()
{
    // Out on the track, about to hop: right leg reaching down, a hand still on the rail.
    HumanoidPose p;
    const glm::vec3 X{1, 0, 0}, Z{0, 0, 1};
    p.local[phys::Spine] = glm::angleAxis(glm::radians(14.0f), X);
    p.local[phys::ThighR] = glm::angleAxis(glm::radians(-30.0f), X);
    p.local[phys::ShinR] = glm::angleAxis(glm::radians(40.0f), X);
    p.local[phys::ThighL] = glm::angleAxis(glm::radians(-10.0f), X);
    p.local[phys::ShinL] = glm::angleAxis(glm::radians(25.0f), X);
    p.local[phys::UpperArmL] = glm::angleAxis(glm::radians(-110.0f), X) * glm::angleAxis(glm::radians(-12.0f), Z);
    p.local[phys::ForeArmL] = glm::angleAxis(glm::radians(-20.0f), X);
    p.local[phys::UpperArmR] = glm::angleAxis(glm::radians(-25.0f), X) * glm::angleAxis(glm::radians(20.0f), Z);
    return p;
}

HumanoidPose atTheLevers()
{
    // In the seat, forearms on the armrests, a hand on each joystick.
    HumanoidPose p = seatedPose();
    const glm::vec3 X{1, 0, 0}, Z{0, 0, 1};
    p.local[phys::Spine] = glm::angleAxis(glm::radians(-6.0f), X);
    p.local[phys::UpperArmL] = glm::angleAxis(glm::radians(-22.0f), X) * glm::angleAxis(glm::radians(-14.0f), Z);
    p.local[phys::UpperArmR] = glm::angleAxis(glm::radians(-22.0f), X) * glm::angleAxis(glm::radians(14.0f), Z);
    p.local[phys::ForeArmL] = glm::angleAxis(glm::radians(-68.0f), X) * glm::angleAxis(glm::radians(8.0f), Z);
    p.local[phys::ForeArmR] = glm::angleAxis(glm::radians(-68.0f), X) * glm::angleAxis(glm::radians(-8.0f), Z);
    return p;
}

HumanoidPose blendPose(const HumanoidPose& a, const HumanoidPose& b, float t)
{
    HumanoidPose p;
    for (int i = 0; i < phys::BoneCount; ++i)
        p.local[size_t(i)] = glm::slerp(a.local[size_t(i)], b.local[size_t(i)], t);
    p.pelvisOffset = glm::mix(a.pelvisOffset, b.pelvisOffset, t);
    return p;
}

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

// One beat of the climb: where the pelvis is (house frame), which way he faces (house frame), how he stands.
struct Beat {
    float t;
    glm::vec3 pelvis;
    float yaw;
    HumanoidPose pose;
};

void playBeats(const std::vector<Beat>& beats, float t, glm::vec3& pelvis, float& yaw, HumanoidPose& pose, float hop = 0.0f)
{
    size_t k = 0;
    while (k + 2 < beats.size() && t > beats[k + 1].t)
        ++k;
    const Beat& a = beats[k];
    const Beat& b = beats[k + 1];
    const float u = smooth((t - a.t) / std::max(b.t - a.t, 1e-3f));
    pelvis = glm::mix(a.pelvis, b.pelvis, u);
    pelvis.y += hop * std::sin(u * kPi) * (k + 2 == beats.size() ? 1.0f : 0.0f); // (the last beat: a little hop down)
    yaw = lerpAngle(a.yaw, b.yaw, u);
    pose = blendPose(a.pose, b.pose, u);
}

// The cab's places in the house frame (+X: the machine's left, where the cab is).
constexpr glm::vec3 kSeatHips{0.68f, 2.45f, 0.42f};
constexpr glm::vec3 kDoorway{1.08f, 0.0f, 0.62f};    // (y from the pose's pelvis height)
constexpr glm::vec3 kOnShoe{1.52f, 0.86f, 0.80f};    // the top of the left track's shoes, by the door
constexpr glm::vec3 kBeside{2.15f, 0.0f, 0.92f};     // on the ground beside the track
constexpr float kCabFloor = 1.95f;

} // namespace

uint32_t Simulation::parkExcavatorAhead(float ahead)
{
    const glm::vec3 f = m_player->feet();
    const float yaw = m_player->yaw();
    const glm::vec2 at = glm::vec2(f.x, f.z) + glm::vec2(std::sin(yaw), std::cos(yaw)) * ahead;
    // Side on to him, its cab (on its left) toward him.
    const uint32_t id = m_city->parkExcavator(*m_world, at, yaw + kPi * 0.5f);
    redline::log::info("Parked a Cattypillar 320 excavator " + std::to_string(int(ahead)) + " m ahead");
    return id;
}

void Simulation::startExcavatorRide(uint32_t id)
{
    city::Excavator* e = m_city->excavator(id);
    if (!e)
        return;
    dropPlayerBike();
    const glm::vec3 base = city::CityServices::excavatorBase(*e);
    const glm::quat house = city::CityServices::excavatorHouse(*e);
    const glm::quat inv = glm::inverse(house);
    m_ride = {};
    m_ride.id = id;
    m_ride.phase = ExcavatorRide::Phase::ClimbIn;
    const glm::vec3 pelvis = m_player->bones()[phys::Pelvis].position;
    m_ride.startPelvis = inv * (pelvis - base);
    const float worldYaw = m_player->yaw();
    m_ride.startYaw = worldYaw - (e->yaw + e->swing);
    m_player->enterCar();
    m_city->takeExcavator(id);
    redline::log::info("Climbing into a Cattypillar 320 excavator");
}

void Simulation::endExcavatorRide()
{
    if (m_ride.phase == ExcavatorRide::Phase::None)
        return;
    glm::vec3 feet = m_player->feet();
    float yaw = m_player->yaw();
    if (city::Excavator* e = m_city->excavator(m_ride.id)) {
        m_city->leaveExcavator(m_ride.id);
        e->doorTarget = 0.0f;
        const glm::quat house = city::CityServices::excavatorHouse(*e);
        feet = city::CityServices::excavatorBase(*e) + house * kBeside;
        feet.y = m_world->groundHeight({feet.x, feet.z}) + 0.05f;
        yaw = e->yaw + e->swing + kPi * 0.5f;
    }
    m_ride = {};
    if (m_player->state() == Player::State::InCar && !m_playerCar && !m_playerBoat)
        m_player->exitCar(feet, yaw, glm::vec3(0.0f)); // (straight onto the ground beside it)
}

void Simulation::stepExcavatorRide(const SimInput& input)
{
    m_excavatorPrompt.clear();
    if (m_ride.phase == ExcavatorRide::Phase::None) {
        if (!m_playerCar && !m_playerBoat && m_player->state() == Player::State::OnFoot && !m_player->swimming())
            if (m_city->excavatorAtDoor(m_player->feet(), 1.8f) && !m_cars->nearest(m_player->feet(), 2.6f))
                m_excavatorPrompt = "F: climb into the Cattypillar 320";
        return;
    }
    city::Excavator* e = m_city->excavator(m_ride.id);
    if (!e || m_player->state() != Player::State::InCar) {
        // The machine went (a reset) or he was taken out of it some other way (wasted, a mission teleport).
        endExcavatorRide();
        return;
    }
    m_ride.t += kStep;
    const glm::vec3 base = city::CityServices::excavatorBase(*e);
    const glm::quat house = city::CityServices::excavatorHouse(*e);
    const float pelvisUp = m_player->rig().restJoint(phys::Pelvis).y; // standing: the pelvis this high over the feet
    glm::vec3 pelvis;
    float yaw = 0.0f;
    HumanoidPose pose;
    switch (m_ride.phase) {
    case ExcavatorRide::Phase::ClimbIn: {
        static const HumanoidPose kStand = standing(), kShoe = footOnShoe(), kUp = upOnTrack(), kDuck = ducking(), kSeat = atTheLevers();
        const std::vector<Beat> beats = {
            {0.00f, m_ride.startPelvis, m_ride.startYaw, kStand},
            {0.35f, kBeside + glm::vec3(0.0f, pelvisUp, 0.0f), -kPi * 0.5f, kStand},       // at the track, facing the cab
            {0.70f, kBeside + glm::vec3(-0.12f, pelvisUp + 0.04f, 0.0f), -kPi * 0.5f, kShoe}, // foot on the shoe, hand on the rail
            {1.10f, kOnShoe + glm::vec3(0.0f, pelvisUp * 0.97f, 0.0f), -kPi * 0.5f, kUp},  // up on the track
            {1.45f, kDoorway + glm::vec3(0.0f, kCabFloor + pelvisUp * 0.72f, 0.0f), -1.0f, kDuck}, // in through the door, turning
            {1.80f, kSeatHips, 0.0f, kSeat},                                               // down into the seat
            {ExcavatorRide::kClimbIn, kSeatHips, 0.0f, kSeat},
        };
        playBeats(beats, m_ride.t, pelvis, yaw, pose);
        // The door: swung out as his foot goes up, pulled shut once he's in the seat.
        e->doorTarget = m_ride.t >= 0.55f && m_ride.t < 1.6f ? 1.0f : 0.0f;
        if (m_ride.t >= ExcavatorRide::kClimbIn) {
            m_ride.phase = ExcavatorRide::Phase::Seated;
            m_ride.t = 0.0f;
            redline::log::info("At the levers of a Cattypillar 320");
        }
        break;
    }
    case ExcavatorRide::Phase::Seated: {
        static const HumanoidPose kSeat = atTheLevers();
        pelvis = kSeatHips;
        yaw = 0.0f;
        pose = kSeat;
        // Something in the tracks' way: a ray a little above the shoes, from each end.
        city::ExcavatorControls c = input.excavator;
        const glm::quat tracks = yawRot(e->yaw);
        const glm::vec3 fwd = tracks * glm::vec3(0, 0, 1);
        for (float side : {-1.0f, 1.0f}) {
            for (float lane : {-1.1f, 0.0f, 1.1f}) {
                const glm::vec3 from = base + tracks * glm::vec3(lane, 0.6f, side * 2.32f);
                const redline::physics::RayHit hit = m_physics->castRay(from, from + fwd * (side * 0.9f), false);
                if (hit.hit && hit.point.y > m_world->groundHeight({hit.point.x, hit.point.z}) + 0.25f)
                    (side > 0.0f ? c.blockedAhead : c.blockedBehind) = true;
            }
        }
        m_city->operateExcavator(*m_world, m_ride.id, c, kStep);
        e->doorTarget = 0.0f;
        break;
    }
    case ExcavatorRide::Phase::ClimbOut: {
        static const HumanoidPose kStand = standing(), kDown = stepDown(), kDuck = ducking(), kSeat = atTheLevers();
        const std::vector<Beat> beats = {
            {0.00f, kSeatHips, 0.0f, kSeat},
            {0.28f, kDoorway + glm::vec3(0.05f, kCabFloor + pelvisUp * 0.75f, 0.0f), kPi * 0.5f, kDuck}, // up and out of the door
            {0.50f, kOnShoe + glm::vec3(0.05f, pelvisUp * 0.95f, -0.05f), kPi * 0.5f, kDown},         // out on the track
            {ExcavatorRide::kClimbOut, kBeside + glm::vec3(0.0f, pelvisUp, 0.0f), kPi * 0.5f, kStand},  // hopped down
        };
        playBeats(beats, m_ride.t, pelvis, yaw, pose, 0.12f);
        e->doorTarget = m_ride.t < 0.6f ? 1.0f : 0.0f;
        if (m_ride.t >= ExcavatorRide::kClimbOut) {
            glm::vec3 feet = base + house * kBeside;
            const redline::physics::RayHit ground = m_physics->castRay(feet + glm::vec3(0, 1.5f, 0), feet - glm::vec3(0, 2.5f, 0));
            feet.y = ground.hit ? ground.point.y + 0.03f : m_world->groundHeight({feet.x, feet.z}) + 0.03f;
            const uint32_t id = m_ride.id;
            m_ride = {};
            m_city->leaveExcavator(id);
            e->doorTarget = 0.0f; // (he pushes it to behind him)
            m_player->exitCar(feet, e->yaw + e->swing + kPi * 0.5f, glm::vec3(0.0f));
            redline::log::info("Out of the excavator");
            return;
        }
        break;
    }
    default: return;
    }
    m_player->placePosed(pose, base + house * pelvis, house * yawRot(yaw));
}

void Simulation::stepExcavatorBodies()
{
    static JPH::RefConst<JPH::Shape> tracksShape = new JPH::BoxShape(JPH::Vec3(1.6f, 0.45f, 2.22f));
    static JPH::RefConst<JPH::Shape> houseShape = new JPH::BoxShape(JPH::Vec3(1.22f, 0.95f, 1.9f));
    const glm::vec3 me = m_player->feet();
    for (auto& [id, b] : m_excavatorBodies)
        b.seen = false;
    for (const city::Excavator& e : m_city->excavators()) {
        const glm::vec3 base = city::CityServices::excavatorBase(e);
        if (glm::length(glm::vec2(base.x - me.x, base.z - me.z)) > 180.0f)
            continue;
        const glm::quat tracks = yawRot(e.yaw), house = city::CityServices::excavatorHouse(e);
        const glm::vec3 tp = base + glm::vec3(0.0f, 0.46f, 0.0f);
        const glm::vec3 hp = base + house * glm::vec3(0.0f, 2.02f, -0.72f);
        auto it = m_excavatorBodies.find(e.id);
        if (it == m_excavatorBodies.end()) {
            m_collision->preload(base, 30.0f);
            ExcavatorBodies b;
            b.tracks = m_physics->addKinematic(tracksShape, tp, tracks);
            b.house = m_physics->addKinematic(houseShape, hp, house);
            it = m_excavatorBodies.emplace(e.id, b).first;
        } else {
            m_physics->moveKinematic(it->second.tracks, tp, tracks, kStep);
            m_physics->moveKinematic(it->second.house, hp, house, kStep);
        }
        it->second.seen = true;
    }
    for (auto it = m_excavatorBodies.begin(); it != m_excavatorBodies.end();) {
        if (!it->second.seen) {
            m_physics->removeAndDestroy(it->second.tracks);
            m_physics->removeAndDestroy(it->second.house);
            it = m_excavatorBodies.erase(it);
        } else {
            ++it;
        }
    }
}

} // namespace sandbox
