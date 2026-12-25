#pragma once
// Handcuff 94's Lean: three window units on the observatory's east side that tip
// out over the city, 30 degrees, with you leaning on them (the real tower's TILT
// is the idea; this is Shy Town's own). E by a unit starts a ride: five seconds
// out, eight hanging there, five back. The glass and its frame are moving
// physics bodies, so you lean against them. Untested on Windows until vvslov plays it.

#include <glm/glm.hpp>
#include <redline/Mesh.h>
#include <string>
#include <vector>

namespace redline::physics { class PhysicsWorld; }

namespace sandbox {
class World;
}

namespace sandbox::interiors {

class TheLean {
public:
    explicit TheLean(const World& world);
    ~TheLean();
    TheLean(const TheLean&) = delete;
    TheLean& operator=(const TheLean&) = delete;

    bool present() const { return !m_units.empty(); }
    void setPhysics(redline::physics::PhysicsWorld* physics);

    // A fixed step (before physics): the tilt moves, the bodies follow.
    void step(float dt);
    // Once a frame: the prompt; `interact` (E) starts a ride when you stand at a unit.
    void update(const glm::vec3& feet, bool interact);
    const std::string& prompt() const { return m_prompt; }
    bool riding() const { return m_phase != Phase::Idle; }
    float angle() const { return m_angle; } // radians out from upright

    // Drawing: each unit's frame (opaque) and glass (see-through), in world.
    struct Pose {
        glm::mat3 basis{1.0f};
        glm::vec3 pivot{0.0f};
    };
    std::vector<Pose> poses() const;
    float unitWidth() const { return m_width; }
    float unitHeight() const { return m_height; }
    static redline::MeshData frameMesh(float width, float height);
    static redline::MeshData glassMesh(float width, float height);

    // Tests: start a ride from anywhere.
    void start();

private:
    enum class Phase { Idle, Out, Hold, In };
    struct Unit {
        glm::vec3 pivot{0.0f}; // world: the bottom of the window's outer edge, its middle
        uint32_t body = 0xFFFFFFFFu;
    };
    glm::mat3 basisAt(float angle) const;
    void makeBodies();
    void dropBodies();

    std::vector<Unit> m_units;
    glm::vec3 m_out{1.0f, 0.0f, 0.0f};
    float m_width = 3.0f, m_height = 3.3f;
    redline::physics::PhysicsWorld* m_physics = nullptr;
    Phase m_phase = Phase::Idle;
    float m_t = 0.0f, m_angle = 0.0f;
    std::string m_prompt;
};

} // namespace sandbox::interiors
