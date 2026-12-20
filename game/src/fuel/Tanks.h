#pragma once
// What's in each car's fuel tank, and how fast the engine drinks it (shops S1).
//
// The numbers are real ones (shops plan doc, "Real refuelling"):
//   * Tanks by size: compacts ~12 gal, midsize ~14-16, SUVs 18-24, full-size
//     pickups 26-36, work trucks and buses 50-100 (Edmunds; trucks from spec sheets).
//   * Burn from the work the engine does, not a fixed drain: power out of the
//     crank (throttle x torque x revs) times a brake-specific fuel
//     consumption that is best near full load (~245 g/kWh for a modern petrol
//     engine, diesels ~15 % better) and worse at light load (pumping losses),
//     plus the idle flow of a warm engine (about 0.25-0.6 gal/h by size).
//     That lands a midsize sedan near 30 mpg at a steady 65 mph and a V8
//     pickup near 20 (RedlineRefuelChecks measures it on the test track).
//   * Running low: below 2 % the pickup sucks air in corners and on hills and
//     the engine stumbles; empty, it dies.
//   * The wrong fuel: a diesel nozzle won't go into a petrol filler (it's
//     wider, as in life), but petrol goes into a diesel's tank: past ~10 % of
//     petrol in it a diesel knocks, smokes and soon stops. Too low an octane
//     for a car that wants premium costs a few percent of power (the knock
//     sensor retards the spark).
//
// Pure simulation: Cars.h's Car is read, nothing here draws or plays sounds.

#include <cstdint>
#include <iosfwd>
#include <string>
#include <unordered_map>

namespace redline::physics {
struct VehicleState;
struct VehicleSettings;
} // namespace redline::physics

namespace sandbox {
struct CarDesign;
}

namespace sandbox::fuel {

enum class Grade : uint8_t { Regular, Midgrade, Premium, Diesel, Count };
const char* gradeName(Grade g);   // "Regular"
const char* gradeOctane(Grade g); // "87", "89", "93", "DSL"

struct TankSpec {
    bool electric = false;     // no tank at all: charged, not filled (the fleet thread's chargers)
    bool diesel = false;
    float capacity = 14.0f;    // US gallons
    Grade wants = Grade::Regular; // what the maker recommends (Premium on sports and luxury cars)
    float idleGph = 0.3f;      // gallons an hour at a warm idle
    float bsfcBest = 245.0f;   // g/kWh at full load
    // Where the filler is, car frame (+Z forward, x to the car's left), and which side (+1 left, -1 right).
    float fillerX = 0.9f, fillerY = 0.85f, fillerZ = -1.4f;
    int fillerSide = 1;
};
TankSpec tankSpecFor(const CarDesign& design);

struct Tank {
    float gallons = 0.0f;
    float capacity = 14.0f;
    float wrongFuel = 0.0f;    // gallons of the wrong fuel in it (petrol in a diesel)
    Grade lastGrade = Grade::Regular; // what went in last (power on premium cars)
    float knock = 0.0f;        // 0..1: running rough (wrong fuel), for the engine's sound and smoke
    float dryFor = 0.0f;       // seconds since it ran dry (0 while there's fuel)
    float lastSpeed = 0.0f, accel = 0.0f; // (the burn's own look at how hard it's being driven)
    bool speedSeen = false;
    float fraction() const { return capacity > 0.0f ? gallons / capacity : 0.0f; }
};

class FuelTanks {
public:
    // The tank of car `carId` (a `design`): made the first time it's asked for,
    // with what a car on the street really has in it (a seeded 20-90 %).
    Tank& tank(uint32_t carId, const CarDesign& design);
    Tank* find(uint32_t carId);
    const Tank* find(uint32_t carId) const;
    void forget(uint32_t carId) { m_tanks.erase(carId); }
    void clear() { m_tanks.clear(); }

    // A car driving for dt seconds: burns what the engine used. `running`:
    // the engine is on (it isn't once it has died of thirst).
    // Returns the gallons burnt (the checks add them up).
    float burn(uint32_t carId, const CarDesign& design, const redline::physics::VehicleSettings& physics,
               const redline::physics::VehicleState& state, float dt);

    // What the engine can give right now (0..1): 1 with fuel; stumbles when
    // nearly dry or on the wrong fuel; 0 once it has died. Multiply the
    // throttle by it. `t` is game time (the stumbles come and go).
    float throttleFactor(uint32_t carId, float t) const;
    bool dead(uint32_t carId) const;   // ran dry or choked on the wrong fuel: won't run until fixed

    // Fill up (the pump): adds gallons of `grade` (petrol grades mix freely;
    // into a diesel tank they count as the wrong fuel). Returns what fitted.
    float add(uint32_t carId, const CarDesign& design, Grade grade, float gallons);

    // Save lines: "fuel_tank <carId> <gallons> <wrong> <grade>" (the last car, kept cars).
    void save(std::ostream& out, uint32_t carId) const;
    bool loadLine(const std::string& line);

    // How many times faster than real the game burns fuel (1 = real). The
    // island is 20 km across: at real rates one tank would last for hours of play,
    // so the game burns about 3x faster: a full tank still lasts most of a session.
    float burnScale = 3.0f;

private:
    std::unordered_map<uint32_t, Tank> m_tanks;
};

// Litres and gallons.
constexpr float kLitresPerGallon = 3.785411784f;

} // namespace sandbox::fuel
