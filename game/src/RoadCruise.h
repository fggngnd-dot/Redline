#pragma once
// A test driver for the player's car (--cruise KMH): follows the city's streets at a set speed, in the right-hand
// lane, straight on at most junctions and turning every few blocks (right, then left: a zig-zag across the city
// rather than a loop round one block), slowing for its turns and for a car ahead in its lane. For measuring what a
// fast drive costs (video memory, streaming, cars coming close at speed) the same way on any machine: a car held
// straight with --throttle 1 --steer 0 ends up in a wall within a block or two.
#include "Streets.h"

#include <redline/physics/Vehicle.h>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <vector>

namespace sandbox {

class RoadCruise {
public:
    explicit RoadCruise(float kmh) : m_speed(kmh / 3.6f) {}
    // The controls for this step. `others`: the cars about (positions), to slow for one ahead in the lane;
    // `velocities` (m/s, the same order; empty = not known, each taken as standing still) lets it follow a moving
    // car a time gap back and brake as soon as that car does.
    redline::physics::DriverInput step(const World& w, const redline::physics::VehicleState& car, const std::vector<glm::vec2>& others,
                                       const std::vector<glm::vec2>& velocities = {});
    // Junctions passed, and the one it drives toward (for the log).
    int junctions() const { return m_passed; }
    glm::ivec2 heading() const { return {m_lx, m_lz}; }

private:
    void pick(const World& w, glm::vec2 pos, glm::vec2 fwd);
    Heading nextHeading(const World& w, int lx, int lz, Heading h);
    glm::vec2 lanePoint(const World& w, int lx, int lz, Heading h, float along, float side) const;
    glm::vec2 pathPoint(const World& w, float along, float side) const; // along the stretch, then round the next junction

    float m_speed;
    bool m_started = false;
    int m_lx = 0, m_lz = 0;   // the junction the current stretch leaves
    Heading m_h = Heading::PosX, m_next = Heading::PosX; // its heading, and the heading after the next junction
    int m_passed = 0;
    int m_heldFor = 0;  // steps stopped behind something: after 3 s it edges by (cross traffic waiting on it), after
    int m_edgeFor = 0;  // 6 s it passes in the oncoming lane (a car stuck in a jam), as a driver would
    int m_backFor = 0;
    int m_turnAround = 0;     // a jam it can't pass (a junction gridlocked): steps into turning round
    bool m_aroundBack = false; // in its reversing leg
    int m_aroundLeg = 0, m_aroundStall = 0;  // steps backing up before it pulls out to pass
    float m_side = 1.0f; // +1 its own lane, -1 the oncoming one while passing
    int m_turnIn = 4;         // junctions until the next turn
    bool m_turnRight = true;  // which way that turn goes (they alternate)
};

} // namespace sandbox
