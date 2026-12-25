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

struct EffectBudgetStats {
    size_t puffs = 0;         // see-through effect instances this frame
    size_t dropped = 0;       // ...left out to stay in budget
    float coverage = 0.0f;    // screens of coverage before
    float kept = 0.0f;        // ...and after
};

// The share of the screen (0..1) a sphere of `radius` at `distance` covers.
float screenCoverage(float radius, float distance, float tanHalfFovY, float aspect);

// One effect's cost and look, for choosing what goes.
struct EffectCost {
    float cover = 0.0f;   // share of the screen (screenCoverage)
    float opacity = 0.0f; // how much it shows (params.x)
};

// Which effects to leave out (true) so the rest fit in `screens`: the
// faintest first, between equals the costliest. Fills `st`.
std::vector<char> chooseDrops(const std::vector<EffectCost>& effects, float screens, EffectBudgetStats& st);

// Leaves out the faintest see-through effects until their coverage fits in
// `screens`. Other instances are untouched and keep their order.
EffectBudgetStats budgetEffects(std::vector<redline::MeshInstance>& instances, const glm::vec3& viewPos, float tanHalfFovY,
                                float aspect, float screens = kEffectScreens);

// Is this instance a see-through effect (smoke, steam, dust, spray, fire)?
bool isEffect(const redline::MeshInstance& in);

} // namespace sandbox::fx
