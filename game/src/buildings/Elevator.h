#pragma once
// Elevators as a machine, with no geometry and no physics: banks of cars in
// their shafts, the stops each bank serves, hall calls and car calls, doors
// that open and close, and a ride that speeds up and slows down the way a
// real lift does (acceleration and jerk limited, so it never lurches).
//
// The numbers come from lift makers' ride-comfort specs: about 1 m/s2 of
// acceleration and 0.7-1.4 m/s3 of jerk, top speeds of 3-7 m/s for office
// banks, and 8.1 m/s (1,600 ft/min) for the Willis Tower's Skydeck cars.
// See the buildings research doc (redline-buildings in project memory).
//
// Everything here is plain, deterministic arithmetic, so the same calls give
// the same ride every time (tests/TowerChecks.cpp).

#include <cstdint>
#include <string>
#include <vector>

namespace sandbox::buildings {

// One floor a bank stops at.
struct ElevatorStop {
    float y = 0.0f;       // the landing's floor height (world metres)
    std::string label;    // what the car's panel calls it, e.g. "103  Skydeck"
    std::string floor;    // short floor name for the display: "L", "3", "103"
};

struct ElevatorMotion {
    float maxSpeed = 6.0f;  // m/s
    float accel = 1.0f;     // m/s2
    float jerk = 1.2f;      // m/s3
    float doorTime = 1.7f;  // s, shut to fully open
    float dwell = 7.0f;     // s the doors stay open at a stop before closing
};

enum class CarState : uint8_t {
    Idle,      // parked at a stop, doors shut
    Opening,
    Open,
    Closing,
    Moving,
};

struct ElevatorCar {
    float y = 0.0f;         // car floor height (world metres)
    float v = 0.0f;         // m/s, + up
    float a = 0.0f;         // m/s2
    float door = 0.0f;      // 0 shut .. 1 wide open
    CarState state = CarState::Idle;
    int at = 0;             // the stop it is at (or last left)
    int target = -1;        // the stop it is heading for (-1: none)
    float openFor = 0.0f;   // seconds the doors have been open
    bool hold = false;      // someone is holding the doors (stays Open)
    std::vector<uint8_t> calls; // per stop: wanted (a car call or an assigned hall call)
    float travelled = 0.0f; // metres moved in total (tests, wear)
};

class ElevatorBank {
public:
    ElevatorBank(std::string name, std::vector<ElevatorStop> stops, int cars, const ElevatorMotion& motion);

    const std::string& name() const { return m_name; }
    const std::vector<ElevatorStop>& stops() const { return m_stops; }
    const ElevatorMotion& motion() const { return m_motion; }
    int carCount() const { return int(m_cars.size()); }
    const ElevatorCar& car(int i) const { return m_cars[size_t(i)]; }
    ElevatorCar& car(int i) { return m_cars[size_t(i)]; }

    // Someone pressed the call button at a stop: the best car is sent (one
    // already there opens its doors). Returns that car.
    int callAt(int stop);
    // Someone in car `c` pressed the button for a stop. If the doors are
    // open they close now (the rider chose), unless `wait` is set.
    void press(int c, int stop, bool wait = false);
    // Keeps the doors of car `c` open (someone standing in them).
    void holdDoors(int c, bool hold) { m_cars[size_t(c)].hold = hold; }
    // Moves the car straight to its target and opens there (a skipped ride).
    void arriveNow(int c);

    void update(float dt);

    // The nearest stop to a height, and whether a car is level with it.
    int stopNear(float y) const;
    bool levelAt(int c, int stop) const;
    // Seconds a ride from one stop to another takes, doors aside (by simulation).
    float rideTime(int from, int to) const;

private:
    void stepMotion(ElevatorCar& car, float dt) const;
    int nextTarget(const ElevatorCar& car) const;

    std::string m_name;
    std::vector<ElevatorStop> m_stops;
    ElevatorMotion m_motion;
    std::vector<ElevatorCar> m_cars;
};

} // namespace sandbox::buildings
