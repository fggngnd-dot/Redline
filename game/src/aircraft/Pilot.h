#pragma once
// The pilot who flies an aircraft for you (fleet A2): a crew member at the controls who can line up and take
// off, fly a route of waypoints (a sightseeing tour around the map, or a scheduled flight between airports),
// come down a 3 degree glide path onto a runway, flare, land, roll out and stop, while Teo walks about the
// cabin or sits in the lounge. Teo can take the controls from the pilot at any time (sitting in the
// captain's seat) and hand them back; the pilot picks the flight up from wherever it is.
//
// The pilot only moves the controls a person would (FlightInput: yoke, rudder, thrust levers, flaps, gear,
// brakes, reversers), so the aircraft flies by the same flight model either way. Its control laws: wings
// banked toward the next leg's heading (up to 25 deg), pitch set from the angle of attack plus the climb or
// descent wanted, thrust levers trimmed to hold the speed for the flaps out, flaps and gear on the real
// schedule (by speed and height), the runway's centreline held on the ground with rudder and nosewheel.
// Built for the Solstice first; the numbers come from the aircraft's own FlightSpec, so the other
// airliners and jets use it unchanged. (Helicopters and the blimp get their own laws when they come in.)

#include "aircraft/FlightModel.h"

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <functional>
#include <string>
#include <vector>

namespace sandbox::aircraft {

struct Aircraft;

// A runway, from the end you take off or land at (`start`, on the threshold's centre) to the far end.
struct Runway {
    std::string name;        // "09L"
    glm::vec3 start{0.0f}, end{0.0f};
    float width = 60.0f;
    float length() const;
    glm::vec2 dir() const;   // unit, along it (xz)
};

struct Waypoint {
    glm::vec2 at{0.0f};      // world x, z
    float altitude = 600.0f; // m above sea level (raised if the ground ahead is higher)
    float speed = 115.0f;    // m/s true airspeed on the leg toward it
    std::string name;        // "Shy Town skyline", for the cabin's announcements
    float lowest = 0.0f;     // m above sea level the airship may come down to, under a headwind (over the
                             // city: above the towers); 0: 130 m over the ground
};

struct FlightPlan {
    // Where it takes off from (lined up on its start, or on the ground near it) and lands. Without a
    // departure it starts in the air; without an arrival it flies the route round and round.
    bool hasDeparture = false, hasArrival = false;
    Runway departure, arrival;
    std::vector<Waypoint> route;
    // Taxiing in from where it really is once it has slowed on the runway (empty: the planned taxiIn stands).
    std::function<std::vector<glm::vec2>(glm::vec2)> taxiFrom;
    // An airship's last straight line in to its spot, along the arrival's start to end (m; 0: straight at the
    // spot from wherever it is).
    float finalLine = 0.0f;
    // Where an airship down short in the wind may count as arrived (the airfield); empty: anywhere.
    std::function<bool(glm::vec2)> arrivalInside;
    bool repeat = false;            // fly the route again until asked to land (a tour on a loop)
    std::vector<glm::vec2> taxiIn;  // after landing: off the runway to the stand (world x, z), then stop
    // From a gate: the tug pushes it back, tail first, through these points (where the aircraft's origin goes,
    // world x, z), then it taxis out on its own engines through `taxiOut` to the departure runway.
    std::vector<glm::vec2> pushback, taxiOut;
    std::string arrivalStand;       // the gate it taxis in to ("E3"), told when it gets there (Aircraft::arrivedAt)
    // That gate's stop mark for the nose wheel and the way the nose points there (x, z): Simulation::startFlight
    // ends taxiIn with a straight lead-in onto it (where the origin goes). Facing (0, 0): taxiIn as given.
    glm::vec2 arrivalNoseWheel{0.0f}, arrivalFacing{0.0f};
};

enum class PilotPhase {
    Off,        // not flying it (Teo has the controls, or nobody does)
    LineUp,     // on the runway: flaps for take-off, brakes off
    TakeoffRoll,
    Climb,      // off the ground: gear up, the climb out to a safe height, flaps away
    Route,      // flying the route
    Approach,   // onto the arrival runway's centreline and glide path, flaps and gear out
    Flare,
    Rollout,    // on the runway: spoilers, reversers, brakes, slowing to a taxi
    TaxiIn,
    Parked,     // stopped, brake set, engines at idle
    Pushback,   // off the gate behind the tug, tail first
    TaxiOut,    // to the departure runway (then LineUp)
};
const char* pilotPhaseName(PilotPhase p);

class Pilot {
public:
    // Takes over with this plan, from wherever the aircraft is now (on the ground it lines up and takes off;
    // in the air it joins the route at the nearest leg ahead).
    void fly(const Aircraft& a, const FlightPlan& plan);
    // Hands the aircraft back to whoever sits in the captain's seat (Teo takes it).
    void standDown() { m_phase = PilotPhase::Off; }
    // Teo hands it back: the pilot picks up from here (as fly() with the same plan).
    void resume(const Aircraft& a);
    // Someone walking about the cabin: the wings held within 3 deg of level for the first 45 s, then turns
    // kept gentle (10 deg of bank, not 25), climbs and descents easy, so the floor stays near level under their
    // feet (the walking capsule feels the world's gravity, not the turn's).
    bool gentle = false;
    // Ends the route now and heads for the arrival runway (if the plan has one).
    void landNow();

    bool flying() const { return m_phase != PilotPhase::Off && m_phase != PilotPhase::Parked; }
    bool engaged() const { return m_phase != PilotPhase::Off; }
    PilotPhase phase() const { return m_phase; }
    const FlightPlan& plan() const { return m_plan; }
    int leg() const { return m_leg; }
    // The waypoint it's flying to (null when not on the route).
    const Waypoint* nextWaypoint() const;
    // Each time it reaches a waypoint, its index (for announcements); -1 when none since the last call.
    int takeReached();
    // Once, when it has taxied in and stopped at the plan's arrival stand: true.
    bool takeArrived();

    // One step at the controls: sets `in` (as a person's hands would) from the aircraft's state.
    // `ground(x, z)` is the ground's height.
    void step(const Aircraft& a, const FlightSpec& spec, const std::function<float(float, float)>& ground, float dt,
              FlightInput& in);

    // The speeds it flies, from the aircraft's own wing and weight (m/s): the 1 g stall speed with a flap
    // detent out, and the approach speed (1.3 times the stall speed with landing flaps).
    static float stallSpeed(const FlightSpec& spec, int detent, float altitude = 0.0f);
    static float approachSpeed(const FlightSpec& spec);

private:
    FlightPlan m_plan;
    PilotPhase m_phase = PilotPhase::Off;
    int m_leg = 0;
    float m_legTime = 0.0f; // s on the leg to m_leg (Route)
    int m_reached = -1;
    bool m_landWanted = false;
    float m_phaseTime = 0.0f, m_pressWait = 0.0f;
    float m_vsIntegral = 0.0f, m_rollIntegral = 0.0f, m_leverTrim = 0.5f, m_flarePitch = 0.0f;
    float m_iasAverage = 0.0f, m_gust = 0.0f; // (the gust allowance)
    float m_gentleTime = 0.0f, m_bankCmd = 0.0f;
    float m_lastYoke = 0.0f, m_flareYoke = 0.0f;
    bool m_onFinal = false;
    float m_gearHeight = 0.0f;   // the wheels' bottom under the origin (m), measured on the ground
    int m_taxiPoint = 0, m_pushPoint = 0, m_outPoint = 0;
    bool m_arrived = false;

    void setPhase(PilotPhase p);
    // A helicopter: lift off where it stands, fly the route low and slow, come to a hover over the arrival
    // spot and settle onto it (Rotorcraft.h's controls: cyclic, collective, pedals).
    void stepRotor(const Aircraft& a, const FlightSpec& spec, const std::function<float(float, float)>& ground, float groundY,
                   float agl, float dt, FlightInput& in);
    // An airship: cast off from the mast, up on the engines and the elevators, the route low and slow, a long
    // slow approach to the spot, onto its wheel, propellers reversed to stop, and back onto the mast.
    void stepAirship(const Aircraft& a, const FlightSpec& spec, const std::function<float(float, float)>& ground,
                     float groundY, float agl, float dt, FlightInput& in);
    float m_pitchIntegral = 0.0f;
    // The airship against the wind: how much of the leg's distance it still had to go, and since when (a stop it
    // can't make any way toward in ten minutes is given up), and how low it has come to get under the wind.
    float m_legBest = 1e9f, m_legStuck = 0.0f, m_windLow = 0.0f;
    float m_climbShort = 0.0f; // a helicopter: how far its climb rate fell short of what it wanted, last step
    float m_taxiPush = 0.0f; // extra taxi power to break away from a standstill
    bool m_goingAround = false; // past the aim point still flying after being on final: climbing away to try again
    glm::vec2 m_accelIntegral{0.0f};
    float m_collectiveIntegral = 0.0f;
    void joinRoute(const Aircraft& a);
    // The inner loops: wings to a bank, nose to a pitch, levers to a speed.
    void bankTo(const Aircraft& a, float bank, float dt, FlightInput& in);
    void pitchTo(const Aircraft& a, float pitch, float gain, FlightInput& in) const;
    void speedTo(const Aircraft& a, float speed, float dt, FlightInput& in);
    float climbPitch(const Aircraft& a, float vsWanted, float dt);
    void flapsTo(const Aircraft& a, int detent, FlightInput& in);
    void steerOnGround(const Aircraft& a, const Runway& rw, FlightInput& in) const;
};

} // namespace sandbox::aircraft
