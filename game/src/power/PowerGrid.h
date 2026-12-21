#pragma once
// Who has power. The eleven substations (Substations.h) each feed a
// district of Shy Town or a whole county; knock one out and its area goes
// dark: street and window lights, shop signs and interiors, traffic lights
// (junctions turn into all-way stops), security cameras. People see much
// less in the dark, which is what stealth play wants (stealth/).
//
// How a substation goes down:
//   * trip its breakers at the cabinet inside the yard (quiet; cut the
//     gate's padlock first). Quick for the utility to fix: reset and go.
//   * shoot its transformers until one blows, or blow them up. Loud, a
//     fire, and a long repair.
// Then Lakeshore Electric sends a crew: a truck drives in after a minute or
// so, two line workers get out and work at the transformers, and the power
// comes back (with a flicker) when they're done. If you're nowhere near,
// the repair just happens on the clock.
//
// The Blackout Sequence (an easter egg): trip the substations in one
// particular order, the one hinted at around town, and each step is
// remembered; the eleventh unseals Unit 0, the reactor at Kaskaw Point that
// officially never existed. A wrong substation starts the count again.
//
// Pure simulation: nothing in here draws (PowerView does).

#include "World.h"
#include "power/Substations.h"
#include "power/Yard.h"

#include <array>
#include <cstdint>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <iosfwd>
#include <redline/physics/PhysicsWorld.h>
#include <string>
#include <vector>

namespace sandbox {
class TrafficSystem;
class PedestrianSystem;
} // namespace sandbox

namespace sandbox::power {

struct Substation {
    enum class State {
        Online,
        Down,      // knocked out: its area is dark, waiting for a crew
        Repairing, // a crew at work
    };
    int index = 0;
    const SubstationDef* def = nullptr;
    const UtilitySite* site = nullptr;
    State state = State::Online;
    std::array<float, YardLayout::kTransformers> transformer{100.0f, 100.0f, 100.0f}; // hit points (0 = blown)
    std::array<float, YardLayout::kTransformers> fire{};                               // seconds of flames left
    bool gateOpen = false;
    bool tripped = false;       // breakers thrown by hand (no damage)
    float downAt = -1.0f;       // game time it went down
    float restoredAt = -100.0f; // game time power came back
    float crewDue = 0.0f;       // when the crew is sent
    float repairLeft = 0.0f;    // seconds of work left once they're at it
    uint32_t truck = 0;         // the crew's truck (a traffic agent), 0 if none
    std::vector<uint32_t> crew; // line workers (pedestrian ids)
    bool crewOnSite = false;
    float sparkTimer = 0.0f;
    glm::vec2 areaMin{0.0f}, areaMax{0.0f}; // world box of the area it feeds
    JPH::BodyID gateBody;                   // collision for the shut gate (only while the player is near)

    int blownTransformers() const;
    bool dark() const { return state != State::Online; }
};

// Something the rest of the game should hear about.
struct PowerEvent {
    enum class Kind {
        Outage,        // a substation went down (text: who lost power)
        Restored,
        Spark,         // a transformer hit: a burst of sparks
        Explosion,     // a transformer blew
        Tripped,       // breakers thrown at the cabinet (quiet)
        GateCut,
        SequenceStep,  // the Blackout Sequence moved on (value = steps so far)
        SequenceReset,
        Unit0Unsealed, // the whole sequence done
    };
    Kind kind = Kind::Outage;
    int substation = -1;
    glm::vec3 position{0.0f};
    int value = 0;
    std::string text;
};

// What the player can do at a yard this step.
struct PowerInput {
    bool interact = false;     // E pressed
    bool interactHeld = false; // E held
};

// A prompt for the HUD ("Hold E: cut the padlock").
struct PowerPrompt {
    std::string text;
    float progress = -1.0f; // 0..1 while holding, -1 = none
};

// One dark area for the renderer: a box on the ground and how dark (0..1, flickers).
struct BlackoutZone {
    glm::vec2 min{0.0f}, max{0.0f};
    float level = 0.0f;
};

class PowerGrid {
public:
    explicit PowerGrid(const World& world);
    ~PowerGrid();

    const std::vector<Substation>& substations() const { return m_stations; }
    const World& world() const { return m_world; }

    // 1 = the lights are on here, 0 = dark (in between while flickering).
    float power(glm::vec2 p) const;
    bool powered(glm::vec2 p) const { return power(p) > 0.5f; }
    // The dark areas right now (with their flicker), at most `max`, nearest `near` first.
    void blackoutZones(glm::vec2 near, size_t max, std::vector<BlackoutZone>& out) const;
    // Which substation feeds this point (-1: none).
    int feederOf(glm::vec2 p) const;
    // Storm damage (weather/StormDamage): the streets a downed line or a
    // struck transformer has cut off, on top of the substations' own dark
    // areas. Replaced whole whenever they change.
    void setLineOutages(std::vector<BlackoutZone> zones) { m_lineOutages = std::move(zones); }
    const std::vector<BlackoutZone>& lineOutages() const { return m_lineOutages; }

    // Damage: a bullet landing at `point`, a blast.
    void bulletHit(const glm::vec3& point, float damage, float time);
    void blast(const glm::vec3& centre, float radius, float strength, float time);
    // Knocks a substation out straight away (dev menu, tests). `blow`: destroy a transformer too.
    void knockOut(int index, bool blow, float time);
    void restore(int index, float time); // instant repair (dev menu, tests)

    // One step. `player`: the player's feet (crews and gates only exist near them).
    void step(const PowerInput& in, const glm::vec3& player, bool onFoot, TrafficSystem* traffic, PedestrianSystem* people,
              redline::physics::PhysicsWorld* physics, float time, float dt);
    std::vector<PowerEvent> takeEvents();
    const PowerPrompt& prompt() const { return m_prompt; }
    bool keysTaken() const { return !m_prompt.text.empty(); } // E belongs to the yard right now
    // Inside a yard's fence (trespassing, as far as anyone watching is concerned)?
    int yardAt(const glm::vec3& p, float margin = 0.0f) const;

    // The Blackout Sequence.
    static const std::array<int, 11>& sequenceOrder();     // substation indices, the order it wants
    static const char* sequenceClue(int step);             // the hint for each step (for later collectibles)
    int sequenceProgress() const { return m_sequence; }    // steps done (11 = complete)
    bool unit0Unsealed() const { return m_unit0; }

    void save(std::ostream& f) const;
    bool loadLine(const std::string& line); // true if the line was ours

    // Tuning (seconds).
    float crewDelayTripped = 45.0f, crewDelayBlown = 75.0f;
    float repairTripped = 40.0f, repairPerTransformer = 110.0f;

private:
    void goDown(Substation& s, bool tripped, float time);
    void bringUp(Substation& s, float time);
    void stepCrew(Substation& s, const glm::vec3& player, TrafficSystem* traffic, PedestrianSystem* people, float time, float dt);
    void stepGate(Substation& s, const glm::vec3& player, redline::physics::PhysicsWorld* physics);
    void advanceSequence(int index, float time);
    float level(const Substation& s, float time) const; // how dark its area is (0..1)
    glm::vec3 transformerWorld(const Substation& s, int k) const;

    const World& m_world;
    std::vector<Substation> m_stations;
    std::vector<PowerEvent> m_events;
    PowerPrompt m_prompt;
    float m_hold = 0.0f;  // seconds E has been held for the current action
    int m_holdStation = -1, m_holdAction = -1;
    float m_time = 0.0f;
    int m_sequence = 0;
    bool m_unit0 = false;
    uint32_t m_crewUnits = 0;
    std::vector<BlackoutZone> m_lineOutages;
};

} // namespace sandbox::power
