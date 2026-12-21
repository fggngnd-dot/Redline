#pragma once

// Local weather W6a: the wind where you stand, as the buildings and the land
// round you shape it. The weather's wind (WeatherSystem::at) is the wind over
// open ground; here a grid of what stands up out of the ground round the player
// (roofs, towers, walls, tree crowns: from the collision, a few rays a frame)
// slows it in the lee of things, turns it down street canyons and speeds it up
// where a street lines up with it.
//
// The numbers (wind-tunnel and field studies of flow round buildings):
//  - Behind an obstacle of height H the near wake (recirculation, the wind
//    eddying back toward the wall) reaches ~1.5-3 H; the far wake recovers to
//    the free wind by ~10-15 H (Hosker 1984; Counihan et al. 1974: the wind
//    behind a fence/windbreak is back to ~80-90% by 10-15 H).
//  - Streets: Oke (1988) flow regimes by height over width. H/W < 0.3 the
//    buildings act alone (isolated roughness); 0.3-0.65 their wakes interfere;
//    above ~0.65 the wind skims over the roofs and the street gets a slow
//    vortex (at street level, ~0.1-0.3 of the roof-level wind, blowing back).
//  - Along a canyon lined up with the wind the street channels it: Nakamura
//    & Oke (1988, Kyoto, H/W ~1) measured the along-street wind at about two
//    thirds of the roof-level wind, i.e. about what open ground has near the
//    ground, and a little more where the street is narrow and tall (we allow up
//    to +20%). Oblique to the street, the wind at the bottom turns to run along
//    it (the canyon's helical flow).
//  - Above the roofs it is the open wind again (and a little more over the
//    edge of a tall roof).

#include <glm/glm.hpp>

#include <functional>
#include <vector>

namespace sandbox::weather {

class WindShelter {
public:
    static constexpr int kN = 128;         // cells a side
    static constexpr float kCell = 6.0f;   // m: 768 m round the player
    static constexpr float kHalf = kN * kCell * 0.5f;

    // Height (m above the ground) of whatever stands at p: a roof, a tree crown,
    // a wall top; 0 for open ground or a street. < 0: not known yet (not streamed).
    std::function<float(glm::vec2)> obstacleAt;

    // Each step: follow the focus, and look at `budget` more cells.
    void step(glm::vec2 focus, int budget = 240);
    // The wind at p (y = height above the ground there), given the open wind
    // over the ground there (m/s, x east, y south).
    glm::vec2 windAt(glm::vec3 p, float aboveGround, glm::vec2 open) const;
    // How much of the open wind reaches p (0..1.4) and how much of it has been
    // turned (for the dev overlay and the checks).
    float speedFactor(glm::vec3 p, float aboveGround, glm::vec2 open) const;

    // How high it stands at p (m above the ground; 0 if open or not known).
    float heightAt(glm::vec2 p) const;
    bool known(glm::vec2 p) const;
    int knownCells() const { return m_known; }
    glm::vec2 origin() const { return m_origin; }
    bool placed() const { return m_placed; }
    void clear();

private:
    int cellIndex(glm::vec2 p) const; // -1 outside
    void place(glm::vec2 focus);
    void shift(int dx, int dz);

    std::vector<float> m_h; // < 0 unknown
    glm::vec2 m_origin{0.0f};
    bool m_placed = false;
    int m_scan = 0;  // next cell to look at, in a spiral-ish order from the middle
    int m_known = 0;
    std::vector<int> m_order; // cells nearest the middle first
};

} // namespace sandbox::weather
