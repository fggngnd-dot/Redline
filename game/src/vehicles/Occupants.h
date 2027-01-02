#pragma once
// The people in the cars: every traffic car near the player has someone at
// the wheel (hands on it, turning with it, looking into the turn), some with
// a passenger or two. They are ordinary people of the town (pedLooks()),
// seated by the PedestrianSystem (Pedestrian::seatedIn) and drawn by the
// crowd's meshes like anyone on the street; out of the car's range they go.
#include <array>
#include <cstdint>
#include <unordered_map>
#include <vector>

#include <glm/glm.hpp>

#include <redline/physics/Humanoid.h>

namespace sandbox {

class CarSystem;
class PedestrianSystem;
struct CarModelData;
struct Car;

class Occupants {
public:
    // One step, after the cars have moved. `playerCar`: the player's (0 = on foot): nobody else is drawn in it.
    void update(CarSystem& cars, PedestrianSystem& people, const std::vector<CarModelData>& models, const glm::vec3& centre,
                uint32_t playerCar);
    // Empties every car (their people go).
    void clear(PedestrianSystem& people);

    float range = 75.0f;  // metres from the player
    int maxSeated = 40;   // people sitting in cars at once (each is a body to skin and draw)
    bool enabled = true;

    size_t seated() const;
    // Which of a car's `seats` are taken (bit per seat; the driver's always): a passenger in about a
    // third of cars, the back seat now and then (US traffic averages ~1.5 people a car, FHWA NHTS).
    static uint32_t whoRides(uint32_t carId, int seats);

    // The poses. `steer`: the wheel's turn (-1..1, + = right, as DriverInput); `look`: head turned (radians, + = left).
    static redline::physics::HumanoidPose driving(float steer, float look);
    // Dead in the seat (the car blown up round them): slumped, chin on the chest, arms hanging.
    static redline::physics::HumanoidPose deadInSeat(uint64_t seed);
    static redline::physics::HumanoidPose riding(uint64_t seed, float look);

private:
    struct Ride {
        std::array<uint32_t, 4> who{}; // seat -> person (0 = empty)
        float look = 0.0f;             // the driver's head, eased
        glm::vec3 lastV{0.0f};         // the car's velocity last step (a crash that stops it dead throws them out)
        bool hasV = false;
    };
    bool wants(const Car& c, uint32_t playerCar, const glm::vec3& centre) const;
    std::unordered_map<uint32_t, Ride> m_rides;
};

} // namespace sandbox
