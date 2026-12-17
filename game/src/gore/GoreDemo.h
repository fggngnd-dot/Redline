#pragma once
// Staged wounds for screenshots and the headless checks (--gore-demo N F):
// a few people are stood in a row in front of the player and hurt in set
// ways, so every kind of wound can be looked at and tested.
//
//   1  a street shooting: a head shot, a rifle round through the chest, a
//      shotgun blast to the legs at point-blank range (the leg comes off), a
//      deer rifle to the head (it caves in) and a pistol round through the
//      inner thigh (the femoral artery: spurting, bleeding out)
//   2  the walking wounded: a gut shot, an arm shot and a shin shot that
//      don't put them down: they stagger, clutch the wound and limp off
//   3  a blast going off among them
//   4  a car's victims: struck at 9, 16 and 28 m/s

#include <cstdint>
#include <glm/vec3.hpp>
#include <vector>

namespace sandbox {
class Simulation;
}

namespace sandbox::gore {

class GoreDemo {
public:
    GoreDemo(int scene, long frame) : m_scene(scene), m_frame(frame) {}
    bool active() const { return m_scene > 0; }
    // Call once per frame (after the simulation's update).
    void step(Simulation& sim, long frame);
    bool staged() const { return m_staged; }
    bool fired() const { return m_fired; }
    // Where it happens (the middle of the row) and which way the row faces.
    glm::vec3 centre() const { return m_centre; }
    float facing() const { return m_yaw; }
    const std::vector<uint32_t>& people() const { return m_people; }

private:
    void stage(Simulation& sim);
    void fire(Simulation& sim);
    int m_scene = 0;
    long m_frame = -1;
    bool m_staged = false, m_fired = false;
    glm::vec3 m_centre{0.0f};
    float m_yaw = 0.0f;
    std::vector<uint32_t> m_people;
};

} // namespace sandbox::gore
