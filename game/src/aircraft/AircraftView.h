#pragma once
// Draws the aircraft that come as packs (AircraftPacks.h): reads each model's packs on a worker when one comes
// near the camera, uploads them, picks the detail level by distance (the full model, cabin and all, close by or
// from inside), and moves every piece the way the real one moves: ailerons, flight and ground spoilers, flaps
// (and their aft segments), slats, elevators, rudders, the gear legs, bogies and doors in their sequence, the
// nosewheel's steering, every wheel rolling, the fans spooling, the thrust levers, yokes, columns and pedals in
// the cockpit, the boarding door, and the lounge: its dance floor lit to the beat and the mirror ball turning.
// Also the airstairs at the door while it's parked, and the navigation, beacon and strobe lights.
//
// Main thread only (it uploads meshes).

#include "aircraft/Aircraft.h"

#include <redline/Renderer.h>

#include <future>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace sandbox::aircraft {

class AircraftView {
public:
    AircraftView();
    ~AircraftView();

    // One aircraft, `dist` metres from the camera; `inside`: the camera is in its cabin (the full model always).
    // False while its pack isn't in memory yet (asked for now).
    bool draw(std::vector<redline::MeshInstance>& out, const AircraftSystem& sys, const Aircraft& a, float dist, bool inside,
              float time);
    // The lamps as lights for the renderer (cabin lights, the lounge's colours, the landing lights).
    struct Lamp {
        glm::vec3 position{0.0f}, color{1.0f};
        float range = 6.0f;
    };
    void lamps(std::vector<Lamp>& out, const AircraftSystem& sys, const Aircraft& a, float time) const;
    // Once a frame after drawing: takes in what the workers read, lets go of models not drawn for a minute.
    void update(float seconds);
    void finishLoads();
    int resident() const;

private:
    struct Slot;
    std::map<int, std::unique_ptr<Slot>> m_slots;
    double m_clock = 0.0;
    std::unique_ptr<redline::Mesh> m_stairs, m_lamps[3];
    Slot* slot(int model, bool wantNear);
};

} // namespace sandbox::aircraft
