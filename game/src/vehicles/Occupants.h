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
    // The driving pose's hands put on the model's own steering wheel (its "steering" piece: the rim round the column
    // at 10 and 2, turning with it), for a body of `rig` with its hips at `hips` (car frame). No steering piece:
    // left as it is. (The pose alone never looked at the wheel: on most, the hands sat below the rim or through it.)
    // Returns how far the worse hand is left short of its grip (m; 0 = both on the rim).
    static float gripWheel(const redline::physics::HumanoidRig& rig, redline::physics::HumanoidPose& pose, const CarModelData& model,
                          const glm::vec3& hips, float steer);

    // Sits a seated pose (driving or riding) into seat `seat` of the model as its cabin shapes it (vehicles/SeatFit.h):
    // the hips back in the crease and the shoulders on the backrest, the head kept level (eyes on the road) and under the
    // roof lining (sinking into the cushion, sliding the hips forward on it a little, the chin down: never laid back
    // past the seat's own angle); the driver's feet on the pedals. Upright seats (a truck's, an
    // old car's bench) keep him upright. `rig`: the body's. Returns how far the head is still into the lining (m).
    // What the last fitSeat on this thread did: how far the torso lies back from upright, the seat back's own angle,
    // his shoulder blades' distance off it (- = into the foam: the seat wants laying back to match him), and how far
    // his head is still into the lining (the cabin wants that much more room: a lower seat).
    struct SeatFitReport {
        bool measured = false;
        float torsoDegrees = 0.0f, backDegrees = 0.0f, bladeGap = 0.0f, over = 0.0f;
        float hipsBack = 0.0f; // (how far behind the model's hip point his hips sit, m)
        float slouch = 0.0f;   // (how far forward of the seat's crease he slid for headroom, m)
    };
    static thread_local SeatFitReport lastSeatFit;
    static float fitSeat(const redline::physics::HumanoidRig& rig, redline::physics::HumanoidPose& pose, const CarModelData& model, int seat);
    // The model's steering wheel: its pivot, column axis and lock to lock turn (false: none).
    static bool steeringOf(const CarModelData& model, glm::vec3& pivot, glm::vec3& axis, float& degrees);

private:
    struct Ride {
        std::array<uint32_t, 4> who{}; // seat -> person (0 = empty)
        float look = 0.0f;             // the driver's head, eased
    };
    bool wants(const Car& c, uint32_t playerCar, const glm::vec3& centre) const;
    std::unordered_map<uint32_t, Ride> m_rides;
};

} // namespace sandbox
