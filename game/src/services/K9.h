#pragma once
// Police dogs. Everyone on foot leaves a scent trail; the one that matters is
// the player's. A K9 team (a handler and a German shepherd, from a police
// station like everyone else) comes out when the police have lost sight of a
// wanted suspect, picks the scent up near the last known position, and
// follows it, freshest way first, to wherever the suspect is hiding.
//
// What spoils a trail:
//   - time: scent fades (about ten minutes to half strength on a dry day,
//     four in the wet);
//   - wind: it blows the scent off the line you walked and thins it faster;
//   - water: wading through a river or the lake leaves nothing behind;
//   - a car: the trail ends where you got in.
// Pure simulation: ServiceView draws the dogs.

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <cstdint>
#include <deque>
#include <string>

namespace sandbox {

struct ScentPoint {
    glm::vec2 position{0.0f};
    float height = 0.0f;
    float time = 0.0f;
    bool waterBefore = false; // the trail went through water just before this point
    bool vehicle = false;     // the trail ends here: they got into a car
};

class ScentTrail {
public:
    // Every step: where the player is and whether they're leaving scent (on foot, out of the water).
    void record(const glm::vec3& feet, bool onFoot, bool inWater, bool enteredVehicle, float time);
    void clear() { m_points.clear(); }

    // How strong a point's scent still is (1 fresh .. 0 gone).
    float strength(const ScentPoint& p, float time) const;
    // Where a dog actually smells it: blown downwind a little the older it is.
    glm::vec2 smellAt(const ScentPoint& p, float time) const;

    const std::deque<ScentPoint>& points() const { return m_points; }
    // Index of the first point still kept (indices keep counting as old points are dropped).
    uint64_t firstIndex() const { return m_first; }
    const ScentPoint* at(uint64_t index) const
    {
        if (index < m_first || index >= m_first + m_points.size())
            return nullptr;
        return &m_points[size_t(index - m_first)];
    }
    uint64_t endIndex() const { return m_first + m_points.size(); }

    glm::vec2 wind{1.5f, 0.5f}; // where the wind blows toward (m/s)
    bool wet = false;           // rain: scent fades faster
    float spacing = 1.2f;       // metres between points

private:
    std::deque<ScentPoint> m_points;
    uint64_t m_first = 0;
    glm::vec3 m_last{1e9f};
    bool m_wasInWater = false;
};

struct K9Dog {
    enum class State {
        InCar,      // riding in the back
        Casting,    // nose down, circling to pick up the scent
        Tracking,   // on the trail
        Checking,   // lost it for a moment: working round the last good spot
        Indicating, // found them: barking at the hiding place
        Holding,    // got hold of a suspect who ran
        Lost,       // the trail's gone cold
        Heel,       // back with the handler
    };
    uint32_t unit = 0;       // its K9 unit
    State state = State::InCar;
    float stateTime = 0.0f;
    glm::vec3 position{0.0f};
    glm::vec3 previousPosition{0.0f};
    float yaw = 0.0f, previousYaw = 0.0f;
    float speed = 0.0f;
    float phase = 0.0f;      // gait cycle
    float nose = 0.0f;       // 0 head up .. 1 nose to the ground
    float bark = 0.0f;       // > 0 while barking
    uint64_t trailAt = 0;    // the trail point it's working from
    bool onTrail = false;
    glm::vec2 checkCentre{0.0f};
    float castAngle = 0.0f;  // where it is on its search circle
    float castRadius = 3.0f; // how far out the circle is
    float reportAt = -1.0f;  // when the sighting it's working from came in
    float bestStrength = 0.0f; // how strong the scent is where it is
    std::string lostWhy;     // "water", "vehicle", "cold"
    float lastCall = -1e9f;  // when the handler last radioed the track
    float trackedMetres = 0.0f;
};

const char* k9StateName(K9Dog::State s);

} // namespace sandbox
