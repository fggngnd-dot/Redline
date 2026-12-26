#pragma once
// Draws the boats that come as packs (BoatPacks.h): reads each model's packs on a worker when one comes near the
// camera, uploads them a few meshes a frame, picks the detail level by distance (the full model close by or with
// the player aboard), keeps the windows see-through glass at every distance, and moves the pieces the way the real
// ones move: the outboard or stern drives swing with the helm and their propellers turn with the engine, the
// wheel turns, the throttle levers and the tiller's grip follow the throttle, the gauges' needles read the speed
// and the revs, the gear levers go ahead or astern, and the outboard tilts up out of the water on a beached boat.
//
// Main thread only (it uploads meshes).

#include "water/BoatPacks.h"

#include <redline/Renderer.h>

#include <glm/gtc/quaternion.hpp>

#include <future>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace sandbox::water {

struct Boat;
struct BoatDesign;

class BoatPackView {
public:
    BoatPackView();
    ~BoatPackView();

    // One boat with a pack, drawn at `pos` / `rot` (its hull frame), `dist` metres from the camera; `aboard`:
    // the player is on it (the full model, wherever the camera is). False while its pack isn't in memory yet
    // (asked for now) or the boat has none: draw the code-built one then.
    bool draw(std::vector<redline::MeshInstance>& out, const Boat& b, const BoatDesign& d, const glm::vec3& pos,
              const glm::quat& rot, float dist, bool aboard, float time);
    // A boat with no state of its own (on show in the showroom, on a trailer): everything at rest.
    bool drawStill(std::vector<redline::MeshInstance>& out, const BoatDesign& d, const glm::vec3& pos, const glm::quat& rot,
                   float dist);
    // Reads and uploads a model's packs now, waiting for them (a load screen, the checks).
    void prefetch(const std::string& slug);
    bool fullModelReady(const std::string& slug) const;
    // Once a frame after drawing: takes in what the workers read, lets go of models not drawn for a while.
    void update(float seconds);
    void update(float seconds, double uploadBudget);
    void finishLoads();
    int resident() const;

    // Detail levels by distance (m): the full model (~0.5-1.3 M triangles) inside kNear, LOD1 (~150,000)
    // inside kLod1, LOD2 (~40,000) inside kLod2, then LOD3 (~9,000).
    static constexpr float kNear = 35.0f;
    static constexpr float kLod1 = 140.0f;
    static constexpr float kLod2 = 450.0f;
    static constexpr float kPreload = 160.0f; // the full model is read and put on the card from this far

    struct Slot;

private:
    std::map<std::string, std::unique_ptr<Slot>> m_slots;
    std::unordered_map<uint32_t, std::pair<float, float>> m_props; // per boat: propeller angle, time last drawn
    double m_clock = 0.0;
    std::vector<std::unique_ptr<redline::Mesh>> m_retired; // let go of by the last update(), freed at the next
    Slot* slot(const std::string& slug, bool wantNear);
    void put(std::vector<redline::MeshInstance>& out, Slot& s, const BoatPackInfo& info, const BoatDesign& d, const Boat* b,
             const glm::vec3& pos, const glm::quat& rot, float dist, bool aboard, float propAngle);
};

} // namespace sandbox::water
