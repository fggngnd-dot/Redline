// The simulation's side of walking about inside a road vehicle (vehicles/WalkIn.h): F at its door, at the wheel,
// at a seat, the bed or a locker; sitting and lying in its places as it moves; what F would do, for the HUD.
#include <cstdio>
#include <cstdlib>
#include "Simulation.h"

#include "Animation.h"
#include "Traffic.h"
#include "vehicles/CarFences.h"
#include "vehicles/WalkIn.h"

#include <redline/Log.h>

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>

namespace sandbox {

namespace {

constexpr float kPi = 3.14159265f;

glm::quat yawQ(float yaw) { return glm::angleAxis(yaw, glm::vec3(0.0f, 1.0f, 0.0f)); }

// Sitting at ease on a sofa or a bench: the car seat's legs and back, hands in the lap.
redline::physics::HumanoidPose lapPose()
{
    using namespace redline::physics;
    HumanoidPose p = seatedPose();
    const glm::vec3 X{1, 0, 0}, Z{0, 0, 1};
    p.local[UpperArmL] = glm::angleAxis(glm::radians(-22.0f), X) * glm::angleAxis(glm::radians(-6.0f), Z);
    p.local[UpperArmR] = glm::angleAxis(glm::radians(-22.0f), X) * glm::angleAxis(glm::radians(6.0f), Z);
    p.local[ForeArmL] = glm::angleAxis(glm::radians(-48.0f), X) * glm::angleAxis(glm::radians(8.0f), Z);
    p.local[ForeArmR] = glm::angleAxis(glm::radians(-48.0f), X) * glm::angleAxis(glm::radians(-8.0f), Z);
    return p;
}

std::string pieceWords(const WalkInPlan::Use& u)
{
    if (!u.words.empty())
        return u.words;
    std::string w = u.piece;
    std::replace(w.begin(), w.end(), '_', ' ');
    return "the " + w;
}

// Its stairs (index 0 up from the foot, 1 down from the top) or its ladder (2, 3).
const std::vector<glm::vec3>& flightOf(const WalkInPlan& plan, bool ladder) { return ladder ? plan.ladder : plan.stairs; }

float flightLength(const std::vector<glm::vec3>& f)
{
    float length = 0.0f;
    for (size_t k = 0; k + 1 < f.size(); ++k)
        length += glm::length(f[k + 1] - f[k]);
    return length;
}

glm::vec3 toLocal(const Car& c, const glm::vec3& world) { return glm::inverse(c.current.rotation) * (world - c.current.position); }
glm::vec3 toWorld(const Car& c, const glm::vec3& local) { return c.current.position + c.current.rotation * local; }

// What F does inside (or at the door of) a walk-in vehicle, for the player standing at `local`.
struct WalkAct {
    enum class Kind { None, Wheel, Spot, Use, Door, Stairs } kind = Kind::None;
    int index = -1;
};

WalkAct walkActAt(const Car& car, const CarModelData& md, const WalkInPlan& plan, const glm::vec3& local, float worldYaw)
{
    // The nearest within reach, the one he faces first (a coach's window seat beside the aisle seat).
    WalkAct best;
    float bestD = 1e9f;
    const glm::vec3 face = glm::inverse(car.current.rotation) * glm::vec3(std::sin(worldYaw), 0.0f, std::cos(worldYaw));
    auto consider = [&](WalkAct::Kind k, int i, const glm::vec3& at, float reach, float up, float bonus = 0.0f) {
        const float d = glm::length(glm::vec2(local.x - at.x, local.z - at.z));
        const glm::vec2 to(at.x - local.x, at.z - local.z);
        const float score = d - 0.8f * std::max(0.0f, glm::dot(glm::vec2(face.x, face.z), to / std::max(d, 0.01f)));
        if (d < reach && std::abs(local.y - at.y) < up && score - bonus < bestD) {
            bestD = score - bonus;
            best = {k, i};
        }
    };
    // The wheel: from where the plan says to stand for it (a spot no further than the seat beside it).
    if (plan.noWheel)
        ;
    else if (glm::length(plan.wheel) > 0.0f)
        consider(WalkAct::Kind::Wheel, 0, plan.wheel, 0.8f, 1.0f);
    else if (!md.seats.empty())
        consider(WalkAct::Kind::Wheel, 0, md.seats[0] - glm::vec3(0.0f, 0.45f, 0.0f), 1.0f, 1.0f);
    for (size_t s = 0; s < plan.spots.size(); ++s)
        consider(WalkAct::Kind::Spot, int(s), plan.spots[s].at - glm::vec3(0.0f, 0.45f, 0.0f), 1.0f, 1.3f);
    for (size_t u = 0; u < plan.uses.size(); ++u)
        if (!plan.uses[u].door && plan.uses[u].part >= 0)
            consider(WalkAct::Kind::Use, int(u), (plan.uses[u].lo + plan.uses[u].hi) * 0.5f - glm::vec3(0.0f, 0.6f, 0.0f), 0.8f, 1.4f);
    // (The way out wins over a cupboard beside it.)
    // Its stairs (a double-decker's tight spiral): from their foot up, or from their top down (index 0 / 1).
    if (plan.stairs.size() >= 2) {
        consider(WalkAct::Kind::Stairs, 0, plan.stairs.front(), 0.8f, 0.5f, 0.2f);
        consider(WalkAct::Kind::Stairs, 1, plan.stairs.back(), 0.8f, 0.5f, 0.2f);
    }
    // Its ladder, from the top (its foot is outside, where F by the door climbs it).
    if (plan.ladder.size() >= 2)
        consider(WalkAct::Kind::Stairs, 3, plan.ladder.back(), 0.8f, 0.5f, 0.2f);
    if (!plan.opening) // (an open platform: he just walks off it)
        consider(WalkAct::Kind::Door, plan.door, (plan.doorLo + plan.doorHi) * 0.5f - glm::vec3(0.0f, 0.9f, 0.0f), 1.0f, 1.6f, 0.3f);
    return best;
}

// Just inside a door too low to walk through (WalkInPlan::duck), and the way that faces: in from the door.
glm::vec3 duckInside(const WalkInPlan& plan)
{
    const glm::vec3 mid = (plan.doorLo + plan.doorHi) * 0.5f;
    glm::vec3 in = mid - plan.outside;
    in.y = 0.0f;
    in = glm::length(in) > 0.01f ? glm::normalize(in) : glm::vec3(0.0f, 0.0f, -1.0f);
    return glm::vec3(mid.x, plan.doorLo.y, mid.z) + in * 0.7f;
}

float duckFacing(const WalkInPlan& plan)
{
    const glm::vec3 in = (plan.doorLo + plan.doorHi) * 0.5f - plan.outside;
    return std::atan2(in.x, in.z);
}

} // namespace

const Car* Simulation::walkInCar() const
{
    const uint32_t id = m_walkCar ? m_walkCar : m_stairCar ? m_stairCar : m_walkIn->inside();
    return id ? m_cars->byId(id) : nullptr;
}

// A folding camper's camp control (its pieces' `work:camp`), or -1.
static int campControl(const CarModelData& md)
{
    if (!md.walk || !md.walk->camp)
        return -1;
    for (size_t k = 0; k < md.workNames.size(); ++k)
        if (md.workNames[k] == "camp")
            return int(k);
    return -1;
}

// Standing at its front, by the coupler (where a folding camper's lift crank is), in its frame.
static bool atCampCrank(const CarModelData& md, const glm::vec3& local)
{
    const glm::vec2 crank(0.0f, md.coupling.z - 0.3f);
    return glm::length(glm::vec2(local.x, local.z) - crank) < 1.6f && std::abs(local.y) < 1.0f;
}

// A caravan hitched behind a pickup, the two standing still, with him on foot by its coupler (or null).
Car* Simulation::hitchedCaravanAt(const glm::vec3& feet)
{
    for (const auto& cp : m_cars->cars()) {
        Car& car = *cp;
        const CarModelData& md = m_carModels[size_t(car.model)];
        if (!md.physics.trailer || md.hitch == 0 || car.crash || !car.hitch || !car.hitch->coupled())
            continue;
        const Car* tower = m_cars->coupledTo(car);
        if (glm::length(car.vehicle->state().velocity) > 0.5f || (tower && glm::length(tower->vehicle->state().velocity) > 0.5f))
            continue;
        const glm::vec3 local = toLocal(car, feet);
        // (Beside the ball; a fifth wheel's pin box is over the pickup's bed: beside the bed.)
        const float reach = md.hitch == 2 ? 2.2f : 1.8f;
        if (glm::length(glm::vec2(local.x - md.coupling.x, local.z - md.coupling.z)) < reach && std::abs(local.y) < 1.0f)
            return &car;
    }
    return nullptr;
}

float Simulation::walkInCameraRay(const glm::vec3& from, const glm::vec3& to) const
{
    const Car* c = walkInCar();
    return c ? m_walkIn->cabinRay(c->id, from, to) : 1.0f;
}

void Simulation::walkInDriver()
{
    // At the wheel of one you can stand up in: a driver takes over and drives on round town like traffic,
    // and he gets up into the back.
    if (m_playerCar && m_carModels[size_t(m_playerCar->model)].walk && !m_carModels[size_t(m_playerCar->model)].walk->low &&
        !m_carModels[size_t(m_playerCar->model)].walk->noWheel) {
        Car& car = *m_playerCar;
        const WalkInPlan& plan = *m_carModels[size_t(car.model)].walk;
        if (!m_world || !m_traffic->adopt(*m_world, car)) {
            m_messages.push_back("There's no road here for a driver to take it on.");
            return;
        }
        if (!walkInStand(car, plan.wheel, kPi)) {
            m_traffic->release(&car);
            m_messages.push_back("There's no room to stand up here.");
            return;
        }
        car.controls.driverLeft();
        car.controls.command(vehicles::Command::LeaveRunning); // (the driver drives on with it running)
        m_cars->lastCarId = car.id;
        m_playerCar = nullptr;
        m_cars->playerCarId = 0;
        m_messages.push_back("Driver: \"I've got it. Make yourself at home.\"");
        redline::log::info("A driver took the wheel of the " + carCatalogue()[size_t(car.model)].model);
        return;
    }
    // Inside (walking about, sitting, lying down) while the driver has it: pull over, or drive on.
    const uint32_t in = m_walkCar ? m_walkCar : (m_player->state() == Player::State::OnFoot ? m_walkIn->inside() : 0u);
    if (Car* car = m_cars->byId(in))
        if (TrafficAgent* a = m_traffic->agentFor(car); a && a->chauffeur) {
            a->hold = !a->hold;
            m_messages.push_back(a->hold ? "Driver: \"Pulling over.\"" : "Driver: \"Off we go.\"");
        }
}

bool Simulation::walkInDriverHas(const Car& car) const
{
    const TrafficAgent* a = m_traffic->agentFor(const_cast<Car*>(&car));
    return a && a->chauffeur;
}

void Simulation::stepWalkInBefore(const SimInput& input)
{
    if (input.askPilot)
        walkInDriver();
    m_walkIn->before(m_cars->cars(), m_carModels, *m_player, m_playerCar, m_carFences.get(), kStep);
    // A low inside (a double-decker's decks, under the landing over its stairs): he stoops, as low as the roof
    // over him and just ahead of him makes him (down to a deep stoop), and straightens up where there's room.
    {
        const Car* in = m_player->state() == Player::State::OnFoot ? m_cars->byId(m_walkIn->inside()) : nullptr;
        float room = 0.0f;
        const WalkInPlan* walk = in ? m_carModels[size_t(in->model)].walk.get() : nullptr;
        // (Through a low doorway: as low as its top over his feet, within a step of it.)
        if (walk && walk->doorway > 0.0f) {
            const glm::vec3 local = glm::inverse(in->current.rotation) * (m_player->feet() - in->current.position);
            const glm::vec3 mid = (walk->doorLo + walk->doorHi) * 0.5f;
            if (glm::length(glm::vec2(local.x - mid.x, local.z - mid.z)) < 0.9f)
                room = std::max(walk->doorway - local.y - 0.04f, 1.35f);
        }
        if (walk && walk->headroom > 0.0f) {
            const glm::vec3 feet = m_player->feet(), v = m_player->velocity();
            const float yaw = glm::length(glm::vec2(v.x, v.z)) > 0.3f ? std::atan2(v.x, v.z) : m_player->yaw();
            const float tall = m_player->rig().height() + 0.1f;
            room = room > 0.0f ? std::min(room, tall) : tall;
            for (const glm::vec2 o : {glm::vec2(0.0f, 0.0f), glm::vec2(0.0f, 0.45f), glm::vec2(-0.25f, 0.35f), glm::vec2(0.25f, 0.35f),
                                      glm::vec2(-0.3f, 0.0f), glm::vec2(0.3f, 0.0f)}) {
                const glm::vec3 at = feet + glm::vec3(std::sin(yaw) * o.y + std::cos(yaw) * o.x, 0.0f, std::cos(yaw) * o.y - std::sin(yaw) * o.x);
                const float f = m_walkIn->cabinRay(in->id, at + glm::vec3(0.0f, 0.6f, 0.0f), at + glm::vec3(0.0f, tall, 0.0f));
                room = std::min(room, 0.6f + (tall - 0.6f) * f);
            }
            room = std::max(room, 1.35f); // (any lower is a wall, not a roof)
        }
        m_player->setHeadroom(room);
    }
    // Sitting: a push left or right shifts him over onto the seat beside him (a coach's window seat past the
    // aisle one).
    m_walkSlideWait = std::max(0.0f, m_walkSlideWait - kStep);
    const Car* car = m_cars->byId(m_walkCar);
    if (!car || m_walkSpot < 0 || std::abs(input.move.x) < 0.5f || m_walkSlideWait > 0.0f)
        return;
    const WalkInPlan& plan = *m_carModels[size_t(car->model)].walk;
    const WalkInPlan::Spot& at = plan.spots[size_t(m_walkSpot)];
    if (at.kind != WalkInPlan::Spot::Kind::Sit)
        return;
    const glm::vec3 right = glm::vec3(-std::cos(at.yaw), 0.0f, std::sin(at.yaw)) * (input.move.x > 0.0f ? 1.0f : -1.0f);
    int best = -1;
    float bestD = 0.8f;
    for (size_t k = 0; k < plan.spots.size(); ++k) {
        const WalkInPlan::Spot& o = plan.spots[k];
        const glm::vec3 d = o.at - at.at;
        if (int(k) == m_walkSpot || o.kind != WalkInPlan::Spot::Kind::Sit || std::abs(d.y) > 0.2f || std::cos(o.yaw - at.yaw) < 0.9f)
            continue;
        const float along = glm::dot(d, right);
        if (along > 0.3f && glm::length(glm::vec2(d.x, d.z)) < bestD && std::abs(glm::dot(d, glm::vec3(std::sin(at.yaw), 0.0f, std::cos(at.yaw)))) < 0.25f) {
            bestD = glm::length(glm::vec2(d.x, d.z));
            best = int(k);
        }
    }
    if (best >= 0) {
        m_walkSpot = best;
        m_walkSlideWait = 0.4f;
    }
}

bool Simulation::walkInStand(const Car& car, const glm::vec3& local, float faceYaw, const glm::vec3* from)
{
    // (`from`: where he is, for the clear way to the floor; else over `local`.)
    // Somewhere to stand near `local` (car frame): on the cabin's floor, with head room, nothing in between.
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    auto floorAt = [&](const glm::vec3& q, float& y) {
        const glm::vec3 a = toWorld(car, q + glm::vec3(0.0f, 0.35f, 0.0f)), b = toWorld(car, q - glm::vec3(0.0f, 1.7f, 0.0f));
        const float f = m_walkIn->cabinRay(car.id, a, b);
        if (f >= 1.0f)
            return false;
        y = q.y + 0.35f - 2.05f * f;
        return true;
    };
    std::vector<glm::vec3> tries{local};
    for (float r : {0.55f, 0.8f, 1.05f, 1.3f, 1.6f})
        for (int k = 0; k < 8; ++k) {
            const float a = faceYaw + float(k) * kPi / 4.0f;
            tries.push_back(local + glm::vec3(std::sin(a), 0.0f, std::cos(a)) * r);
        }
    const WalkInPlan& plan = *m_carModels[size_t(car.model)].walk;
    for (const glm::vec3& q : tries) {
        if (!plan.contains(q, -0.15f))
            continue;
        float y = 0.0f;
        if (!floorAt(q, y) || y < local.y - 0.8f)
            continue; // (no floor, or only something far below the one he's getting up onto)
        const glm::vec3 feet(q.x, y, q.z);
        // Head room, and a clear way from where he was (sitting, lying, at the wheel) to there.
        const float head = plan.headroom > 0.0f ? 1.3f : 1.75f; // (a low deck: room to stand stooped)
        if (m_walkIn->cabinRay(car.id, toWorld(car, feet + up * 0.4f), toWorld(car, feet + up * head)) < 1.0f)
            continue;
        const glm::vec3 start = from ? *from : glm::vec3(local.x, y + 0.9f, local.z);
        const glm::vec3 end = from ? glm::vec3(feet.x, from->y, feet.z) : feet + up * 0.9f;
        // (Off a bed he climbs down past its end: only the head room counts there.)
        if (!from && glm::length(glm::vec2(q.x - local.x, q.z - local.z)) > 0.05f && m_walkIn->cabinRay(car.id, toWorld(car, start), toWorld(car, end)) < 1.0f)
            continue;
        const glm::vec3 f = car.current.rotation * glm::vec3(std::sin(faceYaw), 0.0f, std::cos(faceYaw));
        m_player->exitCar(toWorld(car, feet + up * 0.03f), std::atan2(f.x, f.z), glm::vec3(0.0f)); // (carried, not thrown)
        return true;
    }
    return false;
}

bool Simulation::walkInGetInOrOut()
{
    if (m_stairCar)
        return true; // (on the stairs: he carries on up or down them)
    // Sitting or lying in one of its places: up, on the floor beside it.
    if (Car* car = m_cars->byId(m_walkCar); car && m_walkSpot >= 0) {
        const WalkInPlan& plan = *m_carModels[size_t(car->model)].walk;
        const WalkInPlan::Spot& s = plan.spots[size_t(m_walkSpot)];
        const glm::vec3 floor = s.at - glm::vec3(0.0f, s.kind == WalkInPlan::Spot::Kind::Bed ? 0.6f : 0.45f, 0.0f);
        const glm::vec3 front = floor + glm::vec3(std::sin(s.yaw), 0.0f, std::cos(s.yaw)) * 0.45f;
        if (plan.low) {
            // Too low to stand up in: out through its door, onto the ground beside it.
            const glm::vec3 f = car->current.rotation * (plan.outside - (plan.doorLo + plan.doorHi) * 0.5f);
            m_player->exitCar(toWorld(*car, plan.outside + glm::vec3(0.0f, 0.1f, 0.0f)), std::atan2(f.x, f.z), glm::vec3(0.0f));
            m_walkCar = 0;
            m_walkSpot = -1;
            return true;
        }
        // (Up from the other front seat: where getting up from the wheel leaves him, across the cab; its front is
        // only the footwell.)
        // (Off a bed: onto the floor beside it, however high it stands; the way there over the mattress.)
        const bool cab = s.name == "front_seat" && glm::length(plan.wheel) > 0.0f;
        const bool bed = s.kind == WalkInPlan::Spot::Kind::Bed;
        const glm::vec3 to = cab ? glm::vec3(-plan.wheel.x, plan.wheel.y, plan.wheel.z) : bed ? glm::vec3(s.at.x, plan.floor, s.at.z) : front;
        const glm::vec3 over = s.at + glm::vec3(0.0f, 0.25f, 0.0f);
        // (A bed up a step from the main floor, a fifth wheel's over its pin box: else onto the floor up there.)
        const glm::vec3 upThere(s.at.x, s.at.y - 1.0f, s.at.z);
        // (No room in front, the footwell full of pedals and column, as in a fortress's cab: up beside it, inboard.)
        const glm::vec3 inboard = floor + glm::vec3(-std::copysign(0.6f, s.at.x), 0.0f, 0.0f);
        if (walkInStand(*car, to, cab ? kPi : s.yaw, bed ? &over : nullptr) ||
            (bed && upThere.y > plan.floor + 0.3f && walkInStand(*car, upThere, s.yaw, &over)) ||
            (!bed && !cab && std::abs(s.at.x) > 0.3f && walkInStand(*car, inboard, s.yaw, nullptr))) {
            m_walkCar = 0;
            m_walkSpot = -1;
        } else {
            m_messages.push_back("There's no room to stand up here.");
        }
        return true;
    }
    // At the wheel of one you can stand up in: up into it, behind the seat.
    if (m_playerCar && m_carModels[size_t(m_playerCar->model)].walk && !m_carModels[size_t(m_playerCar->model)].walk->low &&
        !m_carModels[size_t(m_playerCar->model)].walk->noWheel) {
        Car& car = *m_playerCar;
        const WalkInPlan& plan = *m_carModels[size_t(car.model)].walk;
        if (!walkInStand(car, plan.wheel, kPi))
            return false; // (no room: out through the door as usual)
        car.controls.driverLeft();
        m_cars->lastCarId = car.id;
        m_playerCar = nullptr;
        m_cars->playerCarId = 0;
        redline::log::info("Up from the wheel");
        return true;
    }
    if (m_player->state() != Player::State::OnFoot || m_playerCar)
        return false;
    // Walking inside one: the wheel, a seat or the bed, a locker, the door.
    if (Car* car = m_cars->byId(m_walkIn->inside())) {
        const CarModelData& md = m_carModels[size_t(car->model)];
        const WalkInPlan& plan = *md.walk;
        const glm::vec3 local = toLocal(*car, m_player->feet());
        const WalkAct act = walkActAt(*car, md, plan, local, m_player->yaw());
        switch (act.kind) {
        case WalkAct::Kind::Wheel:
            if (walkInDriverHas(*car)) {
                // The driver gets up and goes to sit in the back (out of the picture: Occupants draws whoever drives).
                m_traffic->release(car);
                m_messages.push_back("Driver: \"All yours.\"");
            }
            m_player->enterCar();
            m_playerCar = car;
            m_cars->playerCarId = car->id;
            m_playerCarVelocity = car->vehicle->state().velocity;
            car->controls.driverEntered();
            redline::log::info("At the wheel of the " + carCatalogue()[size_t(car->model)].model);
            return true;
        case WalkAct::Kind::Spot:
            m_player->enterCar();
            m_walkCar = car->id;
            m_walkSpot = act.index;
            return true;
        case WalkAct::Kind::Stairs: {
            m_stairLadder = act.index >= 2;
            const float length = flightLength(flightOf(plan, m_stairLadder));
            m_player->enterCar();
            m_stairCar = car->id;
            m_stairDir = act.index % 2 == 0 ? 1.0f : -1.0f;
            m_stairS = act.index % 2 == 0 ? 0.0f : length;
            return true;
        }
        case WalkAct::Kind::Use:
            if (size_t(act.index) < car->useTarget.size())
                car->useTarget[size_t(act.index)] = car->useTarget[size_t(act.index)] > 0.5f ? 0.0f : 1.0f;
            return true;
        case WalkAct::Kind::Door:
            if (plan.duck && car->door[size_t(plan.door & 3)] > 0.8f && !plan.contains(local, 0.0f)) {
                // In its doorway from outside, a door too low to walk through upright: he ducks in.
                if (!walkInStand(*car, duckInside(plan), duckFacing(plan)))
                    m_messages.push_back("There's no room just inside.");
                return true;
            }
            if (plan.duck && car->door[size_t(plan.door & 3)] > 0.8f) {
                // A door too low to walk through upright: he ducks out through it, onto the ground.
                const glm::vec3 f = car->current.rotation * (plan.outside - (plan.doorLo + plan.doorHi) * 0.5f);
                m_player->exitCar(toWorld(*car, plan.outside + glm::vec3(0.0f, 0.1f, 0.0f)), std::atan2(f.x, f.z), glm::vec3(0.0f));
                return true;
            }
            if (car->doorTarget[size_t(plan.door & 3)] > 0.5f)
                car->doorTarget[size_t(plan.door & 3)] = 0.0f;
            else
                car->openDoor(plan.door & 3, 6.0f);
            return true;
        default:
            if (plan.contains(local, 0.05f))
                return true; // (nothing in reach: F inside never puts him in the driving seat from outside)
            break;           // (in its doorway from outside: as at its door, below)
        }
    }
    // Outside, at its door: open it (a low one: straight in onto its first seat).
    const glm::vec3 me = m_player->feet();
    // At a hitched caravan's coupler, the rig standing: unhitch it (it stands on its jack; backing onto it again
    // hitches it).
    if (Car* car = hitchedCaravanAt(me)) {
        m_cars->uncouple(*car);
        m_messages.push_back("Unhitched: it stands on its jack.");
        return true;
    }
    for (const auto& cp : m_cars->cars()) {
        Car& car = *cp;
        const CarModelData& md = m_carModels[size_t(car.model)];
        if (!md.walk || car.crash || glm::length(car.vehicle->state().velocity) > 1.0f)
            continue;
        const WalkInPlan& plan = *md.walk;
        const glm::vec3 local = toLocal(car, me);
        // A folding camper, at its front (where the crank is): winds it up for camp, or packs it down for the road.
        if (const int camp = campControl(md); camp >= 0 && atCampCrank(md, local) && !m_cars->coupledTo(car)) {
            car.workTarget[size_t(camp)] = car.workTarget[size_t(camp)] > 0.5f ? 0.0f : 1.0f;
            if (car.workTarget[size_t(camp)] < 0.5f)
                car.doorTarget[size_t(plan.door & 3)] = 0.0f; // (shut before the roof comes down)
            m_messages.push_back(car.workTarget[size_t(camp)] > 0.5f ? "Setting it up for camp." : "Packing it down for the road.");
            return true;
        }
        const float toDoor = glm::length(glm::vec2(local.x - plan.outside.x, local.z - plan.outside.z));
        const float toDriver = glm::length(glm::vec2(local.x - md.driverDoor.x, local.z - md.driverDoor.z));
        if (plan.opening || toDoor > 1.4f || toDoor > toDriver || std::abs(local.y - plan.outside.y) > 1.0f)
            continue; // (an open platform: walk on, nothing to open)
        if (plan.low && !plan.spots.empty()) {
            car.openDoor(plan.door & 3, 1.5f);
            m_player->enterCar();
            m_walkCar = car.id;
            // (Onto the seat nearest its door.)
            const glm::vec3 door = (plan.doorLo + plan.doorHi) * 0.5f;
            m_walkSpot = 0;
            for (size_t k = 1; k < plan.spots.size(); ++k)
                if (glm::length(plan.spots[k].at - door) < glm::length(plan.spots[size_t(m_walkSpot)].at - door))
                    m_walkSpot = int(k);
            return true;
        }
        if (const int camp = campControl(md); plan.camp && camp >= 0 && car.work[size_t(camp)] < 0.99f) {
            m_messages.push_back("It's packed for the road: wind it up at the front first.");
            return true;
        }
        if (plan.ladder.size() >= 2) {
            // Its door is up its side: F at the foot of its ladder climbs it, onto the step by the door.
            m_player->enterCar();
            m_stairCar = car.id;
            m_stairLadder = true;
            m_stairDir = 1.0f;
            m_stairS = 0.0f;
            return true;
        }
        if (plan.duck && car.door[size_t(plan.door & 3)] > 0.8f) {
            // Too low to walk through upright: he ducks in through it, onto the floor just inside.
            if (!walkInStand(car, duckInside(plan), duckFacing(plan)))
                m_messages.push_back("There's no room just inside.");
            return true;
        }
        if (car.doorTarget[size_t(plan.door & 3)] > 0.5f)
            car.doorTarget[size_t(plan.door & 3)] = 0.0f;
        else
            car.openDoor(plan.door & 3, 6.0f);
        return true;
    }
    return false;
}

void Simulation::stepWalkInAfter()
{
    // The vehicle he rides in (walking or in one of its places) carries the camera along.
    const uint32_t rider = m_walkCar ? m_walkCar : m_stairCar ? m_stairCar : (m_player->state() == Player::State::OnFoot ? m_walkIn->inside() : 0u);
    glm::mat4 move(1.0f);
    float turn = 0.0f;
    if (m_walkIn->after(m_cars->cars(), *m_player, rider, move, turn)) {
        m_cabinCarry = move * m_cabinCarry;
        m_cabinCarryTurn += turn;
        m_cabinCarried = true;
    }
    m_walkPrompt.clear();
    // On its stairs: he climbs (or comes down) them at a careful pace, side-on and stooped round the spiral.
    if (m_stairCar) {
        Car* car = m_cars->byId(m_stairCar);
        const WalkInPlan* plan = car ? m_carModels[size_t(car->model)].walk.get() : nullptr;
        if (!car || !plan || flightOf(*plan, m_stairLadder).size() < 2 || m_player->state() != Player::State::InCar || m_playerCar) {
            m_stairCar = 0;
            return;
        }
        // (A ladder: hand over hand, slower, facing its rungs: along the vehicle, up its vertical legs.)
        const std::vector<glm::vec3>& flight = flightOf(*plan, m_stairLadder);
        const float length = flightLength(flight);
        const float pace = m_stairLadder ? 0.45f : 0.6f;
        m_stairS = std::clamp(m_stairS + m_stairDir * pace * kStep, 0.0f, length);
        // Where that is along the line, and which way it runs there.
        glm::vec3 at = flight.front(), dir(0.0f, 0.0f, 1.0f);
        if (m_stairLadder && flight.size() >= 2) // (he faces the rungs: from the foot toward the top)
            dir = glm::vec3(flight.back().x - flight.front().x, 0.0f, flight.back().z - flight.front().z);
        float left = m_stairS;
        for (size_t k = 0; k + 1 < flight.size(); ++k) {
            const glm::vec3 d = flight[k + 1] - flight[k];
            const float len = glm::length(d);
            if (left <= len || k + 2 == flight.size()) {
                at = flight[k] + d * std::clamp(left / std::max(len, 1e-3f), 0.0f, 1.0f);
                if (glm::length(glm::vec2(d.x, d.z)) > 0.01f)
                    dir = m_stairLadder ? d : d * m_stairDir; // (off a ladder's top backwards, facing it)
                break;
            }
            left -= len;
        }
        const float yaw = std::atan2(dir.x, dir.z);
        m_stairPhase = std::fmod(m_stairPhase + strideAdvance(pace * kStep, pace), 2.0f * kPi);
        LocomotionState loco;
        loco.speed = pace;
        loco.phase = m_stairPhase;
        loco.time = m_time;
        m_player->holdPose(locomotionPose(loco), toWorld(*car, at), car->current.rotation * yawQ(yaw));
        const bool done = m_stairDir > 0.0f ? m_stairS >= length - 1e-3f : m_stairS <= 1e-3f;
        if (done) {
            const glm::vec3 f = car->current.rotation * glm::vec3(std::sin(yaw), 0.0f, std::cos(yaw));
            m_player->exitCar(toWorld(*car, at + glm::vec3(0.0f, 0.03f, 0.0f)), std::atan2(f.x, f.z), glm::vec3(0.0f));
            m_stairCar = 0;
        }
        return;
    }
    // In one of its places, as it moves.
    if (m_walkCar) {
        Car* car = m_cars->byId(m_walkCar);
        if (!car || m_player->state() != Player::State::InCar || m_playerCar || !m_carModels[size_t(car->model)].walk) {
            m_walkCar = 0;
            m_walkSpot = -1;
        } else {
            const WalkInPlan& plan = *m_carModels[size_t(car->model)].walk;
            const WalkInPlan::Spot& s = plan.spots[size_t(std::clamp(m_walkSpot, 0, int(plan.spots.size()) - 1))];
            const glm::vec3 hips = toWorld(*car, s.at);
            if (s.kind == WalkInPlan::Spot::Kind::Bed) {
                // On the back, head the spot's way: the standing body turned to face away from the head, tipped back.
                const glm::quat r = car->current.rotation * yawQ(s.yaw + kPi) * glm::angleAxis(-kPi * 0.5f, glm::vec3(1.0f, 0.0f, 0.0f));
                m_player->placePosed(lyingPose(), hips, r);
                m_walkPrompt = "F: get up";
            } else {
                m_player->sitIn(hips, car->current.rotation * yawQ(s.yaw), lapPose());
                m_walkPrompt = plan.spots.size() >= 8 ? "F: stand up    Left/right: shift over" : "F: stand up";
            }
            if (plan.low)
                m_walkPrompt = plan.spots.size() >= 8 ? "F: climb out    Left/right: shift over" : "F: climb out";
        }
        return;
    }
    if (m_player->state() != Player::State::OnFoot || m_playerCar)
        return;
    if (const Car* car = m_cars->byId(m_walkIn->inside())) {
        const CarModelData& md = m_carModels[size_t(car->model)];
        const WalkInPlan& plan = *md.walk;
        const WalkAct act = walkActAt(*car, md, plan, toLocal(*car, m_player->feet()), m_player->yaw());
        switch (act.kind) {
        case WalkAct::Kind::Wheel: m_walkPrompt = walkInDriverHas(*car) ? "F: take the wheel back" : "F: take the wheel"; break;
        case WalkAct::Kind::Stairs:
            m_walkPrompt = act.index == 0 ? "F: up the stairs" : act.index == 1 ? "F: down the stairs" : "F: down the ladder";
            break;
        case WalkAct::Kind::Spot:
            m_walkPrompt = plan.spots[size_t(act.index)].kind == WalkInPlan::Spot::Kind::Bed ? "F: lie down" : "F: sit down";
            break;
        case WalkAct::Kind::Use:
            m_walkPrompt = std::string(car->useTarget[size_t(act.index)] > 0.5f ? "F: shut " : "F: open ") + pieceWords(plan.uses[size_t(act.index)]);
            break;
        case WalkAct::Kind::Door:
            m_walkPrompt = plan.duck && car->door[size_t(plan.door & 3)] > 0.8f ? "F: duck out"
                           : car->doorTarget[size_t(plan.door & 3)] > 0.5f      ? "F: shut the door"
                                                                                 : "F: open the door";
            break;
        default: break;
        }
        return;
    }
    const glm::vec3 me = m_player->feet();
    if (hitchedCaravanAt(me)) {
        m_walkPrompt = "F: unhitch it";
        return;
    }
    for (const auto& cp : m_cars->cars()) {
        const Car& car = *cp;
        const CarModelData& md = m_carModels[size_t(car.model)];
        if (!md.walk || car.crash || glm::length(car.vehicle->state().velocity) > 1.0f || md.walk->opening)
            continue;
        const WalkInPlan& plan = *md.walk;
        const glm::vec3 local = toLocal(car, me);
        if (const int camp = campControl(md); camp >= 0 && atCampCrank(md, local) && !m_cars->coupledTo(car)) {
            m_walkPrompt = car.workTarget[size_t(camp)] > 0.5f ? "F: pack it down for the road" : "F: set it up for camp";
            return;
        }
        const float toDoor = glm::length(glm::vec2(local.x - plan.outside.x, local.z - plan.outside.z));
        const float toDriver = glm::length(glm::vec2(local.x - md.driverDoor.x, local.z - md.driverDoor.z));
        if (toDoor > 1.4f || toDoor > toDriver || std::abs(local.y - plan.outside.y) > 1.0f)
            continue;
        if (const int camp = campControl(md); plan.camp && camp >= 0 && car.work[size_t(camp)] < 0.99f) {
            m_walkPrompt = "Packed for the road: set it up at the front";
            return;
        }
        m_walkPrompt = plan.ladder.size() >= 2 ? "F: up the ladder" : plan.low ? "F: climb in" : plan.duck && car.door[size_t(plan.door & 3)] > 0.8f ? "F: duck in" : car.doorTarget[size_t(plan.door & 3)] > 0.5f ? "F: shut the door" : "F: open the door";
        return;
    }
}

} // namespace sandbox
