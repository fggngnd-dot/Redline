#pragma once
// Radiant heat from every fire in the game, in kW/m² (fire side of "cars and people scorch where fire burns",
// playtest 01-01). Each fire is a handful of point sources (a burning car: each of its spots that has caught;
// a building: its rooms alight), each radiating its share of the fire's heat release:
//     q = chi * Q / (4 pi d²)   (chi, the radiant fraction, folded into Q below)
// capped inside the flame. Fuel-station pools, jets and fireballs come from fuel::FuelSystem::heatAt and are
// added by Simulation::fireHeatAt.
//
// What it does to things round the fire (HeatExposure below): cars soak it up side by side. Past a dose the
// paint blisters and chars on the side facing the fire (Dent::scorch, drawn by the car damage look), a little
// more and the lamps there pop; a long, hot soak sets the car alight. People: Simulation hands each person's
// heat to the pedestrian system (how they react and burn is the characters' side).
//
// Numbers (SFPE handbook, car-park fire tests: Joyeux 1997, Mangs & Keski-Rahkonen 1994):
//   a passenger car fire peaks at 2-8 MW (radiant share ~0.3, so ~1-2 MW radiated);
//   ~2.5 kW/m² pain on skin in ~10 s, ~12.5 car paint and plastics start to char, ~20-30 the next car's
//   tyres and trim ignite (car to car across a 1 m gap in a car park: ~5-15 min; ~2 min here, as games are quicker).
#include <glm/glm.hpp>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace sandbox::fire {

struct HeatSource {
    glm::vec3 at{0.0f};
    float kw = 0.0f;         // radiated power, kW
    float flameRadius = 0.5f; // inside this, the flame itself (capped)
    uint32_t carId = 0;      // the burning car it belongs to (0: not a car): a car doesn't heat itself
};

class FireHeat {
public:
    void clear() { m_sources.clear(); }
    void add(const HeatSource& s) { if (s.kw > 0.0f) m_sources.push_back(s); }
    const std::vector<HeatSource>& sources() const { return m_sources; }
    bool any() const { return !m_sources.empty(); }
    // kW/m² at p from these sources (leaving out those of car `skipCar`).
    float at(const glm::vec3& p, uint32_t skipCar = 0) const;
    // Which way the heat comes from at p (unit, or 0 when none): the sources weighted by what each gives.
    glm::vec3 from(const glm::vec3& p, uint32_t skipCar = 0) const;

    static constexpr float kInFlame = 90.0f; // kW/m² inside a flame (sooty pool/car fires: 70-120)
    static constexpr float kReach = 30.0f;   // m: past this a source is left out (< 0.2 kW/m² from a whole car)

private:
    std::vector<HeatSource> m_sources;
};

// Heat soaked up by each car, side by side, and what it has done so far.
class HeatExposure {
public:
    // The five faces a car is heated on (car frame, in half extents): right, left, front, back, roof.
    static constexpr int kFaces = 5;
    struct CarSoak {
        float dose[kFaces] = {};    // kJ/m² taken above the charring threshold
        float scorch[kFaces] = {};  // m: the charred patch's radius on that face (0: none yet)
        bool lampsGone[4] = {};     // by corner (kCornerAt)
        float hot = 0.0f;           // seconds the hottest face has been past the ignition flux
        float lastSeen = 0.0f;      // game time the car was last near a fire
    };
    // Steps one car: q[face] kW/m² on each face for dt seconds. Returns true when the car should catch fire.
    // `changed` is set when a patch grew or lamps popped (the car's dents need rebuilding); `popped` gets a bit
    // (1 << corner) for each corner whose lamps burst this step.
    bool soak(uint32_t carId, const float q[kFaces], float dt, float now, bool& changed, int& popped);
    const CarSoak* find(uint32_t carId) const;
    void forget(uint32_t carId) { m_cars.erase(carId); }
    // Drops cars nothing has heated for a while (their patches stay on the car: dents are the car's).
    void prune(float now);

    static constexpr float kChar = 12.5f;   // kW/m²: paint and plastics start to char
    static constexpr float kIgnite = 28.0f; // kW/m²: tyres, trim and seals catch
    // s past kIgnite before the car goes up: two minutes, not the ten of the tests (45 s set whole rows of parked
    // cars going one after another before the fire engine came, CityServicesChecks 01-01).
    static constexpr float kIgniteAfter = 120.0f;
    // Face centres and the outward direction of each (car frame, in half extents: y up from the ground).
    static const glm::vec3 kFaceAt[kFaces];
    static const glm::vec3 kFaceOut[kFaces];
    // The lamps sit at the corners (front right, front left, back right, back left): each takes the heat of the end
    // and of the side it is on, and bursts at ~400 kJ/m² (polycarbonate softens, hot glass meets cold).
    static constexpr int kCorners = 4;
    static const glm::vec3 kCornerAt[kCorners];

private:
    std::unordered_map<uint32_t, CarSoak> m_cars;
};

} // namespace sandbox::fire
