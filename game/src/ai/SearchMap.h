#pragma once
// Where could they be? A probability map for a lost suspect, after The Last
// of Us' search map (research doc, parts 4 and 5).
//
// When the police lose sight of you, the cell you were last seen in holds
// all the probability (smeared a little the way you were heading). Every
// tick it spreads to the neighbouring cells you could have walked to (never
// through a building), at about the pace you could have run. Whatever an
// officer looks at and doesn't find you in drops to zero, and what's left is
// scaled back up: the map is a running answer to "given everywhere we've
// looked, where's left?". Searchers are sent to the best cells nobody else is
// already heading for, so a few officers fan out and sweep an area instead
// of all walking to the same last known spot.
//
// What an officer can see is a fan of a few rays across their view cone; the
// same fan is what the minimap draws as their vision cone (stopped by walls,
// as in GTA V), so what the player sees on the map is exactly what clears the map.

#include <cstdint>
#include <functional>
#include <glm/vec2.hpp>
#include <unordered_map>
#include <vector>

namespace sandbox::ai {

struct SearchSettings {
    float cell = 4.0f;       // metres
    int size = 80;           // cells across (80 x 4 m = 320 m)
    float speed = 3.4f;      // m/s the suspect is assumed to keep up (a jog, hiding as they go)
    float seedSpread = 6.0f; // metres of doubt about the last sighting
    float headStart = 2.5f;  // seconds of their heading to smear the start along
    float claimRadius = 22.0f; // searchers keep this far from each other's targets
};

// One look: rays fanned across a view cone, each as far as it got.
struct VisionFan {
    glm::vec2 eye{0.0f};
    glm::vec2 dir{0.0f, 1.0f};
    float halfAngle = 0.9f;   // radians
    float range = 30.0f;
    std::vector<float> reach; // per ray, metres (rays evenly from -halfAngle to +halfAngle)
};

class SearchMap {
public:
    explicit SearchMap(SearchSettings s = {}) : m_settings(s) {}

    // Lost them at `at`, last seen going `velocity`. `blocked(p)` = somewhere
    // no one can be (inside a building). Clears any earlier search.
    void start(glm::vec2 at, glm::vec2 velocity, float time, const std::function<bool(glm::vec2)>& blocked);
    void stop();
    bool active() const { return m_active; }
    float started() const { return m_start; }
    glm::vec2 lastKnown() const { return m_lastKnown; }

    // Spread the probability on (call every step; it ticks at the suspect's pace).
    void step(float time);

    // Somebody looked: clear every cell inside the fan.
    void observe(const VisionFan& fan);

    // The best place for searcher `id` to look next, from `from`, keeping
    // clear of the others' targets. False if there's nothing worth looking at.
    bool pick(uint32_t id, glm::vec2 from, glm::vec2& out);
    void release(uint32_t id);
    // The way to look on arrival: toward the most probability around `at`.
    glm::vec2 likelyDirection(glm::vec2 at, float radius = 16.0f) const;

    float probabilityAt(glm::vec2 p) const; // of the cell containing p (0..1, all cells sum to 1)
    // Share of the reachable cells (the ones the suspect could be in by now) that have been looked at.
    float clearedShare() const;
    // Radius (metres) the suspect could have got to by now.
    float reach(float time) const;

    // The map's grid, for debug drawing.
    glm::vec2 origin() const { return m_origin; }
    const SearchSettings& settings() const { return m_settings; }
    void setSpeed(float metresPerSecond) { m_settings.speed = metresPerSecond; } // before start(): on foot or in a car
    const std::vector<float>& cells() const { return m_p; }

    // Rays to cast for a fan: n directions across the cone.
    static std::vector<glm::vec2> fanDirections(glm::vec2 dir, float halfAngle, int rays);

private:
    int index(glm::vec2 p) const;
    glm::vec2 centreOf(int i) const;
    void normalise();

    SearchSettings m_settings;
    bool m_active = false;
    float m_start = 0.0f, m_lastTick = 0.0f;
    glm::vec2 m_lastKnown{0.0f}, m_origin{0.0f};
    std::vector<float> m_p, m_scratch;
    std::vector<uint8_t> m_blocked, m_seen;
    std::unordered_map<uint32_t, glm::vec2> m_claims;
};

} // namespace sandbox::ai
