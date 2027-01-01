#pragma once
// Draws the motorbikes that come as packs (BikePacks.h): reads each model's packs on a worker when a bike of it
// comes near the camera, uploads them, picks the detail level by distance and moves every piece the way the
// real one moves: the bars and upper fork turn about the steering axis, the lower fork legs slide up it with the
// front suspension, the swingarm follows the rear axle, the side stand swings down when it's parked (and the
// bike leans over onto it), and the levers and pedals follow the rider's hands and feet.
//
// Main thread only (it uploads meshes).

#include <redline/Renderer.h>

#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <future>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace sandbox::bikes {

// What the moving pieces are doing (bike frame).
struct BikePackPose {
    float steer = 0.0f;               // radians about the steering axis (+ = toward the rider's left)
    bool wheelsKnown = false;         // axles and wheel turns below come from the physics (else: at rest)
    glm::vec3 axle[2]{};              // front, rear axle centres
    glm::quat wheel[2]{{1, 0, 0, 0}, {1, 0, 0, 0}}; // each wheel's turn, bike frame (steer and spin)
    float frontBrake = 0.0f, rearBrake = 0.0f, clutch = 0.0f, throttle = 0.0f; // 0..1 (clutch 1 = lever pulled in)
    float gearLever = 0.0f;           // -1 kicked down .. +1 lifted (a shift under way)
    bool standDown = false;           // parked on its side stand: the stand down and the bike leaning onto it
};

class BikePackView {
public:
    BikePackView();
    ~BikePackView();

    // Draw one bike of `model` (a catalogue index) whose bike-frame origin is at pos, rot, `dist` metres from
    // the camera. params: the paint (rgb, linear) and the lamp flags (w), as the drawn bikes get them. False if
    // the model has no pack or it isn't in memory yet (asked for now): draw the stand-in.
    bool draw(std::vector<redline::MeshInstance>& out, int model, const glm::vec3& pos, const glm::quat& rot,
              const BikePackPose& pose, const glm::vec4& params, float dist);
    // Once a frame after drawing: takes in what the workers read, lets go of models not drawn for a minute.
    void update(float seconds);
    // Wait for every read under way (screenshots).
    void finishLoads();
    int resident() const;

private:
    struct Slot;
    std::map<int, std::unique_ptr<Slot>> m_slots;
    double m_clock = 0.0;
    Slot* slot(int model, bool wantNear);
};

} // namespace sandbox::bikes
