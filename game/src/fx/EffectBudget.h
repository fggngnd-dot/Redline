#pragma once
// A GPU budget for see-through effects: smoke, steam, dust, spray and fire
// (MeshInstance flags 32 with 256 or 512).
//
// Each such puff is shaded over every pixel it covers, on top of whatever is
// behind it, and the lit see-through shader isn't cheap: in vvslov's 12-24
// playtest a pile-up's smoke plus the (then square) tyre spray took the scene
// pass from 5 ms to 23-53 ms. So the frame gets a budget of overdraw, counted
// in whole screens of coverage: each puff's projected disc as a share of the
// screen. Over budget, the faintest puffs go first (old, thinned-out smoke and
// spray that adds least to the picture for what it costs) until it fits. A
// whole smoke column drawn as one big mesh counts the same way.
//
// The budget (kEffectScreens) is set so a bad pile-up stays near 3 ms of
// effects on the RTX 5060 at 1080p with DLSS Quality: at ~0.5-0.7 ms a full
// screen of the lit see-through shader, about five screens.

#include <redline/Renderer.h>

#include <cstddef>
#include <glm/vec3.hpp>
#include <vector>

namespace sandbox::fx {

inline constexpr float kEffectScreens = 5.0f;

// How much of each effect to draw (0.2..1): smoke columns and fires draw fewer, bigger puffs and
// fewer flame cards, far ones first, when the frame's effects run over budget, so the budget
// itself rarely has to leave anything out (it went for the faint smoke first: columns fell apart
// into separate balls while the flames, at full opacity, kept their place).
float effectDetail();
void setEffectDetail(float detail);
// Once a frame, from the budget's count (screens of cover before anything was left out).
void steerEffectDetail(float coverage, float screens = kEffectScreens);
// Whether to draw one of an effect's optional parts (a flame card round the main ones), `pick`
// 0..1 its own fixed draw, `dist` metres from the camera: 0 leave it out .. 1 full, fading between.
float effectKeep(float pick, float dist);

struct EffectBudgetStats {
    size_t puffs = 0;         // see-through effect instances this frame
    size_t dropped = 0;       // ...left out to stay in budget
    size_t thinned = 0;       // ...smoke puffs left out evenly through their cloud, the rest thickened to match
    float coverage = 0.0f;    // screens of coverage before
    float kept = 0.0f;        // ...and after
};

// The share of the screen (0..1) a sphere of `radius` at `distance` covers.
float screenCoverage(float radius, float distance, float tanHalfFovY, float aspect);

// One effect's cost and look, for choosing what goes.
struct EffectCost {
    float cover = 0.0f;   // share of the screen (screenCoverage)
    float opacity = 0.0f; // how much it shows (params.x)
    float distance = 0.0f; // metres from the camera
};

// Which effects to leave out (true) so the rest fit in `screens`: those that
// add least to the picture first (faint and far), between equals the costliest. Fills `st`.
std::vector<char> chooseDrops(const std::vector<EffectCost>& effects, float screens, EffectBudgetStats& st);

// Leaves out the faintest see-through effects until their coverage fits in
// `screens`. Other instances are untouched and keep their order.
// `viewDir` (unit, or zero): what lies wholly outside the view costs nothing (puffs over and
// behind the camera filled the budget and the smoke in front was left out).
EffectBudgetStats budgetEffects(std::vector<redline::MeshInstance>& instances, const glm::vec3& viewPos, float tanHalfFovY,
                                float aspect, float screens = kEffectScreens, const glm::vec3& viewDir = glm::vec3(0.0f));

// Is this instance a see-through effect (smoke, steam, dust, spray, fire)?
bool isEffect(const redline::MeshInstance& in);

} // namespace sandbox::fx
