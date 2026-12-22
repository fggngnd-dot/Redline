#pragma once
// Aboard the Bellwether: walking the hall, sitting down to play, the bar, the
// cage, and the sea working at all of it.
#include "../Night.h"
#include "../Ship.h"
#include "Company.h"
#include "Games.h"
#include "PumpRoom.h"
#include "Rivals.h"

#include <redline/Window.h>
#include <redline/physics/CharacterController.h>
#include <redline/physics/PhysicsWorld.h>

namespace deck {

// Where the camera is, in the world.
struct Eye {
    glm::vec3 at{0.0f}, forward{0, 0, -1}, up{0, 1, 0};
    float fov = 62.0f; // degrees, vertical
};

class Aboard {
public:
    Aboard(const Kit& kit, const People& people, uint64_t seed);
    void enter(); // through the gangway doors
    // Returns false when you've gone back to the launch.
    bool update(float dt, const redline::Window& window, const Weather& weather, Night& night);
    // Fills the frame's instances and lamps, and says where the camera is.
    Eye draw(std::vector<redline::MeshInstance>& out, std::vector<redline::LocalLight>& lights, std::vector<glm::vec4>& bones, float seconds) const;
    void hud(Hud& hud, const Night& night) const;
    bool wantsPointer() const { return m_at >= 0; } // seated: a free pointer
    const Ship& ship() const { return m_ship; }
    void showPool(float seconds, float lean, float bow);
    Stage frame() const { return stage(); }
    void ride(float dt, const Weather& weather) { m_ship.setSea(weather.sea); m_ship.step(dt); } // while you're elsewhere
    glm::vec3 worldAt(const glm::vec3& p) const { return stage().world(p); }

    void sit(int table)
    {
        m_at = table;
        m_lean = 0.0f;
        if (table >= 0 && size_t(table) < m_tables.size() && m_tables[size_t(table)] && m_tables[size_t(table)]->spot().thing == hall::Thing::Stud)
            m_feet->teleport(cabin::kIn); // that one's through a door
    }
    void glance(glm::vec2 pointer) { m_glance = pointer; m_glancing = true; } // for pictures: Q held down
    void below(); // straight into the pump room
    void setBallast(float b) { m_ship.setBallast(b); }
    PumpRoom& pumps() { return m_pumps; }
    Company& company() { return m_company; }
    Rivals& rivals() { return m_rivals; }
    bool inCabin() const { return !m_below && cabin::holds(m_feet->position()); }
    void look(const glm::vec3& feet, float yaw, float pitch) { m_feet->teleport(feet); m_yaw = yaw; m_pitch = pitch; }
    bool isBelow() const { return m_below; }
    float walked() const { return m_bob; } // metres, all told
    glm::vec3 feet() const { return m_feet->position(); } // in the ship's frame
    float dark() const { return m_dark; } // 0..1: going up or down the ladder
    void stand(const glm::vec3& feet, float yaw, float pitch);
    // Where she lies: about a mile off the piers, starboard side to the city.
    static constexpr glm::vec3 kAnchorage{700.0f, 6.6f, 3700.0f};
    static constexpr float kHeading = 1.5708f;

private:
    Stage stage() const;
    void walk(float dt, const redline::Window& window);
    void watch(float dt, Night& night); // the house's eye on you
    void useThings(const redline::Window& window, Night& night);

    const Kit& m_kit;
    const People& m_people;
    Company m_company;
    Props m_props;
    Hall m_hall;
    Cabin m_cabin;
    Rivals m_rivals;
    Ship m_ship;
    PumpRoom m_pumps;
    std::vector<std::unique_ptr<Table>> m_tables;
    redline::physics::PhysicsWorld m_physics;
    std::unique_ptr<redline::physics::CharacterController> m_feet;
    float m_yaw = 0.0f, m_pitch = 0.0f, m_fall = 0.0f, m_bob = 0.0f, m_lean = 0.0f;
    int m_at = -1;        // the table you're at
    int m_near = -1;      // the thing you could use (index into spots)
    bool m_leaving = false, m_spaceHeld = false;
    bool m_below = false;
    enum class Going { No, Down, Up, Caught, Out } m_going = Going::No; // while the screen goes dark
    float m_dark = 0.0f;
    float m_list = 0.0f;       // how long she has leaned, for the bridge to notice
    bool m_levelling = false, m_warned = false;
    glm::vec2 m_window{1920, 1080};
    glm::vec2 m_glance{0.0f}; // seated with Q held: where you look round the room
    float m_round = 0.0f;     // 0 at the felt .. 1 round the room
    bool m_glancing = false;
};

} // namespace deck
