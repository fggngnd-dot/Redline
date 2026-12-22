#pragma once
// The launch between the Harumi quay and the Bellwether: the landing with its
// neon, the boat riding the bay's own waves, and you standing in the stern.
#include "../People.h"
#include "../ship/Aboard.h"
#include "../tokyo/Garage.h"
#include "../tokyo/City.h"
#include "Bay.h"

#include <redline/Neon.h>
#include <redline/physics/PhysicsWorld.h>

namespace deck {

class Trip {
public:
    Trip(tokyo::City& city, redline::physics::PhysicsWorld& physics); // clears the ground for the landing
    void build();                                            // meshes; once the textures are in
    enum class Going { No, Out, Back };
    enum class Arrived { No, Ship, Quay };
    bool under() const { return m_going != Going::No; }
    Going going() const { return m_going; }
    void start(Going g);
    bool atLanding(const glm::vec3& feet) const;
    static glm::vec2 pier(); // the landing, on the map
    glm::vec3 ashore(float* yaw) const; // where you step off
    // Runs the crossing. Moves the clock on while the screen is dark.
    Arrived update(float dt, const redline::Window& w, const Bay& bay, float& hour);
    Eye eye() const;
    float dark() const; // 0..1, the cut in the middle and at each end
    void draw(const Garage& garage, const People& people, const glm::vec3& eye, float seconds, float nightLights, std::vector<redline::MeshInstance>& out,
              std::vector<redline::LocalLight>& lights, std::vector<glm::vec4>& bones) const;
    void jump(float share) { m_t = share * length(); } // for pictures
    // Where the launch lies when nobody's in it, and how she sits on the water.
    void rest(const Bay& bay, float dt);

private:
    float length() const { return kLeg[0] + kLeg[1]; }
    glm::vec2 course(float t, glm::vec2* heading) const;
    void float_(const Bay& bay, glm::vec2 at, float heading, float dt);
    static constexpr float kLeg[2] = {24.0f, 30.0f};
    Going m_going = Going::No;
    float m_t = 0.0f, m_yaw = 0.0f, m_pitch = 0.0f;
    bool m_cut = false;
    glm::vec3 m_at{0.0f};
    glm::mat3 m_turn{1.0f};
    glm::vec2 m_tilt{0.0f};
    float m_lift = 0.0f, m_heading = 0.0f, m_speed = 0.0f, m_screw = 0.0f;
    std::unique_ptr<redline::Mesh> m_shed, m_neon, m_lit;
    std::vector<redline::neon::TubeLight> m_neonLights;
};

} // namespace deck
