#pragma once
// Measures stats by watching the game each frame (save/Stats.h), so systems
// don't have to report them: distances on foot, swimming, driving and by
// boat, top speeds, time behind the wheel and while wanted, times wanted,
// most stars, stars evaded, flatlined and cuffed, money earned and spent,
// days passed, favourite vehicle.
//
// main.cpp fills a StatsFrame from the simulation and calls update(); after a
// load or a new game it calls reset() so the jump in position or money isn't
// counted.

#include "save/Stats.h"

#include <glm/vec3.hpp>
#include <string>

namespace sandbox::save {

struct StatsFrame {
    float dt = 0.0f;          // game seconds this frame (0 while paused)
    glm::vec3 position{0.0f}; // Teo, or the vehicle he's in
    bool inCar = false;
    bool onBoat = false;
    bool swimming = false;
    bool flying = false;      // the dev fly camera: nothing counts
    std::string vehicle;      // the car's name, for the favourite
    int stars = 0;
    bool flatlined = false;
    bool cuffed = false;
    int cash = 0;
    double gameHours = 0.0;   // the body clock (game hours since the start)
};

class StatsTracker {
public:
    void update(const StatsFrame& f, Stats& s);
    void reset() { m_primed = false; }

private:
    bool m_primed = false;
    StatsFrame m_last;
    double m_driveRun = 0.0; // metres in this vehicle (a new vehicle counts as driven after 50 m)
    bool m_counted = false;
    int m_peakThisChase = 0;
};

} // namespace sandbox::save
