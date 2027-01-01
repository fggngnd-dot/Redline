#pragma once
// A column of smoke: soft round puffs facing the camera (MeshInstance flags 32 + 256 + 32768,
// params.y < 0) whose lumps the shader cuts from one field of turbulence, so they merge; each born just over the flames at its own time, with its own size, turn and
// speed, growing and drifting apart as it rises, curving over with the wind, thick near its
// source and thinning high up; under a roof they roll out along it. Shared by every fire: cars,
// fuel spills and tankers, buildings, blasts.

#include "fx/FireFlipbooks.h"

#include <redline/Renderer.h>

#include <glm/vec3.hpp>
#include <vector>

namespace sandbox::fx {

struct SmokeColumn {
    glm::vec3 base{0.0f};  // where it leaves the fire
    float width = 1.6f;    // across at its foot, metres (about three times that at its top)
    float thickness = 1.0f; // 0..1: how much it hides (1: fresh soot near the fire)
    float glow = 0.0f;     // 0..1: how strongly the flames under it light its foot
    bool black = true;     // soot from a fire, or grey from a smoulder or steam
    bool blast = false;    // a blast's cloud: lighter brown-grey soot, lit grey-brown by day (black read as a hole)
    int segments = 11;     // how tall and full it is: 6 puffs each (8 under a roof) at full detail, ~0.75 x width of climb each
    float seed = 0.0f;     // its own point in the loop and its own wander
};

// Roofs that smoke can't rise through (the dev showroom's hall, a room): a column whose foot is
// inside one of these boxes climbs to its top and spreads out flat under it. Set once a frame.
void setSmokeCeilings(const std::vector<redline::Bounds>& rooms);

// Smoke volumes (smoke round 8): while a sink is set (the renderer's smokeVolumes, when it marches them),
// fire columns outdoors and blasts add soft ray-marched volumes there instead of puff cards. Set it every
// frame before the effects draw; null = cards.
void setSmokeVolumeSink(std::vector<redline::SmokeVolume>* sink);
std::vector<redline::SmokeVolume>* smokeVolumeSink();

// False until the plume flipbook is loaded (textures off: callers draw their old puffs).
bool smokeColumnReady();
// Adds the column's cards to `out`. `wind` in m/s (horizontal part used).
void drawSmokeColumn(const SmokeColumn& c, const glm::vec3& viewPos, const glm::vec3& wind, float time,
                     std::vector<redline::MeshInstance>& out);

// The puff card in a soot colour (0 black, 1 grey, 2 a blast's brown-grey); null with textures off.
const redline::Mesh* smokePuffCard(int kind);
// The puff card in any soot or dust colour (sRGB), cached a few steps per channel; null with textures off.
const redline::Mesh* smokePuffCardTinted(const glm::vec3& colour);
// One puff of radius `r` centred on `centre`, facing the camera: params (opacity, -(1 + turn), z).
// z = 0..1 how much the flames under it light its underside, or 4 + heat for a fireball's puff
// (heat 0 cold soot .. 1 orange-yellow .. 1.2 a white-hot core: the shader burns it from the same field).
void pushSmokePuff(const redline::Mesh* card, const glm::vec3& centre, float r, float opacity, float turn, float z,
                   const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out);

// One flame card from a baked fire simulation (flags 32 + 512 + 32768): standing on `foot`,
// turned to the camera about the vertical, `scale` x the simulation's own size, at `phase`
// frames into its loop, leaning by `lean` (a share of its height). False with textures off.
bool drawFireCard(FireSim sim, const glm::vec3& foot, float scale, float phase, bool mirror, const glm::vec3& lean,
                  float opacity, float bright, const glm::vec3& viewPos, float time, std::vector<redline::MeshInstance>& out);

} // namespace sandbox::fx
