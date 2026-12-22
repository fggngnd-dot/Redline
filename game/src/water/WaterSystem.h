#pragma once
// Kaskaw's water (water milestone 1): the sea state everywhere, read by the
// physics (boats, swimmers, anything floating) and handed to the renderers.
//
// The waves come from the weather where the camera is (weatherAt: wind with
// gusts and storm outflow, storm severity). How much of that sea reaches a
// place depends on its fetch, the open water upwind of it: the far shore of
// Lake Kaskaw in a west wind takes the full sea, the Shy Town shore beside it
// stays calm, the walled Kessick only gets a ripple. Fetch is measured on the
// real map, then scaled by kFetchScale: the island is compressed about 20x
// against the real Lake Michigan it stands in for, so a gale on the lake
// still builds the 3-5 m seas the Great Lakes are known for.

#include "water/Wakes.h"
#include "water/Waves.h"

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace sandbox::water {

// Where the water is (kept out of World so the checks can make their own).
struct WaterGeography {
    // Signed distance to the lake / sea shore: + on land, - on open water.
    std::function<float(glm::vec2)> shoreDistance;
    // Inside a river channel (rivers are calm water whatever the wind).
    std::function<bool(glm::vec2)> inRiver;
    // 0..1 of the surface iced over (winter S5): waves die under the ice and
    // don't build over it. Optional.
    std::function<float(glm::vec2)> iceCover;
    float halfSize = 9984.0f; // the map spans -halfSize .. +halfSize; beyond is open ocean
    float stillLevel = -1.0f; // the still water surface (Island kWaterLevel)
};

class WaterSystem {
public:
    static constexpr float kFetchScale = 20.0f;
    static constexpr float kOceanFetch = 400000.0f; // m: past the map's edge the sea runs on for ever

    WaterSystem(uint64_t seed, WaterGeography geo);
    float stillLevel() const { return m_geo.stillLevel; }

    // The weather at the focus (the camera): wind over the water (m/s, x east,
    // y = world z) and storm severity 0..1. `focus` also moves the exposure grid.
    void step(float dt, glm::vec2 wind, float severity, glm::vec3 focus);
    // Jump the waves to what this wind would have built (screenshots, tests).
    void settle(glm::vec2 wind, float severity, glm::vec3 focus);
    // Where this map's origin sits in the atlas of island states (states/StateAtlas.h):
    // the waves' phases are measured from there, so a strait's sea is the same seen from either side.
    void setFrame(glm::dvec2 frame) { m_frame = frame; }

    // --- Reading the water (anywhere on the map) ---
    // 0 dry land .. 1 the full open-water sea.
    float exposureAt(glm::vec2 xz);
    // The water surface's height (m, world y) and normal at a fixed place,
    // `ahead` seconds after the last step (the physics reads 0: the step's own sea).
    // Boats' wakes are in it too unless `wakes` is false (a boat adds the others' itself).
    float heightAt(glm::vec2 xz, glm::vec3* normal = nullptr, float ahead = 0.0f, bool wakes = true);
    // How the surface water moves there (wave orbits; currents come later).
    glm::vec3 velocityAt(glm::vec2 xz, float ahead = 0.0f, bool wakes = true);
    // Boats' wakes (Wakes.h), on the same clock as the waves.
    WakeField& wakes() { return m_wakes; }
    const WakeField& wakes() const { return m_wakes; }
    // The shaders' copy of the wakes nearest `focus` (WakeField::pack), `renderAhead` on.
    int packWakes(glm::vec2 focus, glm::vec4* out) const { return m_wakes.pack(focus, clock() + double(renderAhead), out); }
    // Is there lake, sea or river water here (not dry land)?
    bool isWater(glm::vec2 xz) const;
    // Open water upwind of here (m, already scaled to Kaskaw's real-world size).
    float fetchAt(glm::vec2 xz, glm::vec2 windDir) const;

    const Surface& surface() const { return m_surface; }
    const SeaTarget& target() const { return m_target; }
    float referenceFetch() const { return m_referenceFetch; }
    float hsNow() const { return surfaceHs(m_surface); }
    double clock() const { return m_slots.clock(); }
    // Seconds after the last step (renderers interpolate between steps).
    float renderAhead = 0.0f;
    bool patchOn = true;

    // The shaders' copy: waves, grid round the focus, steepness.
    Packed pack();
    // A line for the dev menu / live stats: "Hs 1.6 m, Tp 5.6 s, wind 10 m/s, fetch 100 km".
    std::string describe() const;
    // Force a sea (dev menu "Gale on the lake", --sea WIND): overrides the
    // weather's wind until cleared (negative clears).
    void forceWind(float speed, glm::vec2 dir = {1.0f, 0.0f}) { m_forcedSpeed = speed; m_forcedDir = dir; }
    float forcedWind() const { return m_forcedSpeed; }
    // The wind over the water at the focus last step (m/s, x east, y = world z): the forced one if set.
    glm::vec2 wind() const { return m_wind; }

private:
    float exposureOfCell(int cx, int cz);
    float iced(int cx, int cz);
    float computeExposure(glm::vec2 centre) const;
    float regionFetch(glm::vec2 focus, glm::vec2 windDir) const;
    glm::vec2 windOver(glm::vec2 wind) const; // the weather's wind, or the forced one

    WaterGeography m_geo;
    WaveSlots m_slots;
    WakeField m_wakes;
    std::vector<WakeRing> m_ringScratch;
    SeaTarget m_target;
    Surface m_surface;
    glm::vec2 m_origin{0.0f};     // exposure grid's low corner (multiple of the cell)
    glm::dvec2 m_frame{0.0};      // the map's origin in the atlas
    float m_referenceFetch = 50000.0f;
    int m_windSector = 0;         // fetch cache key: wind direction in 10-degree steps
    int m_refetchBudget = 0;
    float m_fetchTimer = 0.0f;
    int m_epoch = 0;             // bumped when the wind's strength or the reference fetch moves a lot
    float m_cachedSpeed = 0.0f;
    int stamp() const { return m_windSector + 36 * m_epoch; }
    float m_forcedSpeed = -1.0f;
    glm::vec2 m_wind{0.0f};
    glm::vec2 m_forcedDir{1.0f, 0.0f};
    struct CellEntry { float exposure; int sector; };
    std::unordered_map<uint64_t, CellEntry> m_cells;
    struct IceEntry { float most; double when; };
    std::unordered_map<uint64_t, IceEntry> m_iceCells; // ice round a cell, kept ~2 s
};

} // namespace sandbox::water
