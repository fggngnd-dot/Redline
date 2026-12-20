// The street events' place in the simulation (members of Simulation, kept
// with the rest of the encounters code): what Teo is doing this step, and
// stepping the events.

#include "Simulation.h"
#include "encounters/Encounters.h"

#include <redline/physics/Vehicle.h>
#include <glm/geometric.hpp>
#include <cmath>

namespace sandbox {

encounters::EncounterInput Simulation::encounterInput(const SimInput& input) const
{
    encounters::EncounterInput in;
    in.driving = m_playerCar != nullptr;
    in.car = m_playerCar;
    in.feet = m_playerCar ? m_playerCar->current.position : m_player->feet();
    in.yaw = m_player->yaw();
    in.onFoot = !m_playerCar && m_player->state() == Player::State::OnFoot;
    if (m_playerCar && m_playerCar->vehicle)
        in.carSpeed = std::abs(m_playerCar->vehicle->state().forwardSpeed);
    in.down = m_player->state() == Player::State::Ragdoll || m_player->state() == Player::State::GettingUp || m_wastedTimer > 0.0f ||
              m_bustedTimer > 0.0f;
    in.act = input.encounterAct;
    in.actHeld = input.encounterHeld;
    in.aiming = m_combat->noise().aiming;
    in.stars = m_services->wanted().stars();
    in.hour = m_hourOfDay;
    in.rain = m_weather->rainRateAt(in.feet);
    in.paused = encountersPaused;
    const glm::vec3 dir = input.combat.cameraDir;
    if (glm::length(glm::vec2(dir.x, dir.z)) > 0.1f)
        in.cameraForward = glm::normalize(glm::vec2(dir.x, dir.z));
    else
        in.cameraForward = {std::sin(in.yaw), std::cos(in.yaw)};
    return in;
}

void Simulation::stepEncounters(const SimInput& input)
{
    m_encounters->enabled = encountersEnabled && pedestriansEnabled;
    m_encounters->step(*this, encounterInput(input), kStep, m_time);
    // A bag that isn't his, in his hands: it's what the witnesses describe.
    const std::string bag = m_encounters->carrying();
    if (!bag.empty() && (m_carrying.empty() || m_encounterCarrying)) {
        m_carrying = bag;
        m_encounterCarrying = true;
    } else if (bag.empty() && m_encounterCarrying) {
        m_carrying.clear();
        m_encounterCarrying = false;
    }
}

uint32_t Simulation::startEncounter(encounters::Kind kind, uint64_t seed)
{
    SimInput none;
    return m_encounters->start(*this, kind, encounterInput(none), m_time, seed);
}

} // namespace sandbox
