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
#include <set>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace sandbox {
class VehicleMemory;
}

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
    // Count the models it holds in the vehicles' share of the card (VehicleMemory), which may ask the longest
    // unused to go sooner than kForget.
    void useMemory(VehicleMemory* memory);

    // Detail levels by distance (m): the full model (~0.5-1.3 M triangles) inside kNear, LOD1 (~150,000)
    // inside kLod1, LOD2 (~40,000) inside kLod2, then LOD3 (~9,000).
    static constexpr float kNear = 35.0f;
    static constexpr float kLod1 = 140.0f;
    static constexpr float kLod2 = 450.0f;
    // The full model is read and put on the card from this far (it's drawn inside kNear), and let go 20 s after
    // it's last wanted. 160 m held every full model at Navel Pier on the card at once: ~530 MB for its fourteen
    // handed-over boats (RedlineBoatChecks pack prints each one's cost), too much beside an 8 GB card's city.
    static constexpr float kPreload = 60.0f;
    // And no more than this many full models at once, the nearest (the boat Teo is aboard always): along a
    // marina the rest show their LOD1 (~150,000 triangles), and the card holds ~200 MB of boats, not ~600.
    static constexpr int kMaxFull = 3;
    // A card under 3 GB (the GTX 1050 laptop: 17 boats' light packs were 183 MB of its 1.6 GB): one full model
    // at a time (the boat Teo is aboard always), and no boat drawn past kLeanReach (a few pixels at 1080p; its
    // pack isn't read, and one already in goes when the vehicles' budget wants the room).
    static inline bool lean = false;
    static constexpr float kLeanReach = 300.0f;

    struct Slot;

private:
    std::map<std::string, std::unique_ptr<Slot>> m_slots;
    std::unordered_map<uint32_t, std::pair<float, float>> m_props; // per boat: propeller angle, time last drawn
    double m_clock = 0.0;
    std::map<std::string, float> m_wantFull;  // this frame: the models within kPreload, at their nearest (m)
    std::set<std::string> m_allowFull;        // from the last frame: the nearest kMaxFull of them
    bool fullWanted(const std::string& slug, float dist, bool aboard);
    std::vector<std::unique_ptr<redline::Mesh>> m_retired; // let go of by the last update(), freed at the next
    Slot* slot(const std::string& slug, bool wantNear);
    VehicleMemory* m_memory = nullptr;
    int m_memoryGroup = -1;
    void put(std::vector<redline::MeshInstance>& out, Slot& s, const BoatPackInfo& info, const BoatDesign& d, const Boat* b,
             const glm::vec3& pos, const glm::quat& rot, float dist, bool aboard, float propAngle);
};

} // namespace sandbox::water
