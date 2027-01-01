#pragma once
// Sentinel Tower's base, after the real tower's 2017-22 renovation (Gensler; Thornton Tomasetti
// structure; OLIN and Forum landscape):
//
//   * The Ledger: a three-storey glass-and-black-steel annex wrapping the tower's south (Jackson)
//     side and its southwest corner, round a skylit atrium about 26 x 23 m (85 x 75 ft) and 21 m
//     (70 ft) high under a curved diagrid of 240 panes: a food hall with timber kiosks, long oak
//     tables and strings of globe lights, galleries on levels 2 and 3, a timber stair and a black
//     steel one, and a 2,800 m2 (30,000 sq ft) prairie roof garden with oaks and curving paths.
//   * Underground, two levels like the real tower's: the food hall's lower level (LL1, 5 m down,
//     open to the atrium, escalators both ways) and, 10 m down, the Skydeck experience: Shy Town's
//     own museum (the city's name in lightbox letters, an architecture wall of scale models, a
//     photo stage with the masts, a full-size El car, the ten-foot pizza, the Great Fire, the blues,
//     a film theatre) ending at the two Skydeck express cars.
//   * The Wacker Drive door: a white glazed-terracotta portal, then a lit-riser grand stair climbing
//     between black piers to the reception gallery, under a hanging murmuration of paper starlings.
//   * The Jackson facade: "the gust wall", 9 x 18 m of tilted steel tiles lit from behind.
//
// Names, artworks and exhibits are Shy Town's own: real layouts, sizes and materials, never the real
// companies, logos, photographs or artists' pieces. Research: docs/wiki/Sentinel-Tower.md.

#include "buildings/WheeliesTower.h"

#include <redline/Mesh.h>
#include <vector>

namespace redline { class MeshBuilder; }

namespace sandbox::buildings {

// Level heights above the street (local y), and the levels' floor numbers for the lifts.
constexpr float kLL2 = -10.0f;  // Skydeck experience
constexpr float kLL1 = -5.0f;   // the food hall's lower level
constexpr float kL2 = 5.0f;     // annex gallery 2
constexpr float kL3 = 10.0f;    // annex gallery 3
constexpr float kAnnexRoof = 15.0f;
constexpr int kFloorLL1 = -1, kFloorLL2 = -2;

// Is a point (local x/z) under the annex or the tower, where the ground is the building's own?
bool baseCovers(float x, float z, const glm::vec2& siteLo, const glm::vec2& siteHi);

// Outside: the annex's shell, roof garden, portals and the plaza round them (not under the
// building: the levels below are dug out).
void buildBaseExterior(redline::MeshBuilder& mb, const TowerFrame& F, glm::vec2 siteLo, glm::vec2 siteHi, bool far);
// Inside: the atrium, galleries, the two basement levels and the museum, the Wacker stair.
void buildBaseInteriors(redline::MeshBuilder& mb, const TowerFrame& F, glm::vec2 siteLo, glm::vec2 siteHi);
// The see-through glass (annex curtain walls, the skylight, rails).
void buildBaseGlass(redline::MeshBuilder& mb, const TowerFrame& F, glm::vec2 siteLo, glm::vec2 siteHi);
// Rooms (lit), furniture, solid glass.
void addBaseLayout(TowerLayout& L, glm::vec2 siteLo, glm::vec2 siteHi);
// Real lamps for the rooms (spots, light panels, glowing prints, sunlight, cove light). While sinks
// are set, addLamp() adds a light there (world space): `day`/`night` take the ones only lit by
// day / after dark (the renderer fades them with the time of day); without sinks it does nothing.
namespace draw { struct Ctx; }
void setLampSinks(std::vector<redline::LocalLight>* always, std::vector<redline::LocalLight>* day = nullptr,
                  std::vector<redline::LocalLight>* night = nullptr);
enum class LampWhen { Always, Day, Night };
void addLamp(const draw::Ctx& c, glm::vec3 at, glm::vec3 colour, float radius, glm::vec3 dir = glm::vec3(0.0f), float coneDeg = 0.0f,
             glm::vec3 half = glm::vec3(0.0f), LampWhen when = LampWhen::Always);
// A backlit picture (one of the museum's sheets in assets/textures/sentinel: "prints.jpg",
// "panorama.jpg", "sky.jpg", "down.jpg", "letters.jpg"): corner o (local; v0 is the top
// edge), across du, up dv; the part uv0..uv1 of the sheet; brightness gain.
void printPicture(const draw::Ctx& c, const char* sheet, glm::vec3 o, glm::vec3 du, glm::vec3 dv, glm::vec2 uv0, glm::vec2 uv1, float gain);

// Which level (kFloorLL2, kFloorLL1, 1 (street), 2, 3) a point is on, if it is in the annex or the
// basement; 0 if not.
int baseLevelAt(const TowerFrame& F, glm::vec2 siteLo, glm::vec2 siteHi, const glm::vec3& p);

} // namespace sandbox::buildings
