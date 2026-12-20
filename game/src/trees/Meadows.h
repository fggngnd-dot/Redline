#pragma once
// Kaskaw's wild meadows (trees T11): the tallgrass prairie left between the
// farms and the woods, and the freshwater marshes along the rivers, round the
// mountain tarns and in the low wet ground by the lake.
//
//   Big bluestem   the prairie's tallest grass: blue-green blades to a metre,
//                  flower stalks to two metres in August with three-branched
//                  "turkey foot" heads, copper-red and bronze in October, tawny
//                  all winter.
//   Switchgrass    upright clumps with airy open seed panicles, gold in fall.
//   Forbs          the prairie's flowers, one per variant: purple coneflower
//                  (June-July, black seed cones all winter), compass plant
//                  (tall yellow heads over big lobed leaves, July-August), rough
//                  blazing star (purple spikes, August) and goldenrod
//                  (arching yellow plumes, September-October).
//   Cattail        broad-leaved cattail in the shallows and on the wet banks:
//                  sword leaves past head height, brown "cigars", bursting to
//                  fluff over the winter.
//   Bulrush        softstem bulrush (variants 0-1: round green stems, brown
//                  spikelet tufts) and tussock sedge (2-3) at the marsh's edge.
//   Water lily     white water lily pads (flowers June-August) on still,
//                  shallow tarn water; gone under in winter.
//
// The plants are part of the undergrowth (trees/Undergrowth.h: Plant kinds
// after Ivy); the grasses are cards of a painted atlas (trees/CardKit.h).
#include "trees/Species.h"

#include <cstdint>
#include <glm/vec2.hpp>
#include <redline/MeshBuilder.h>
#include <redline/Renderer.h>

namespace sandbox {
class World;
}

namespace sandbox::trees {

enum class MeadowPlant : uint8_t { Bluestem, Switchgrass, Forb, Cattail, Bulrush, WaterLily, Count };

// The grass card atlas (painted in code). Register it with the texture
// library, then tell the builders its layer.
redline::TextureLayerDesc meadowAtlas();
void setMeadowAtlasLayer(int layer);

// One prepared plant, foot at the origin (variant 0..3). Grasses are a
// patch of clumps about two metres across.
redline::MeshData buildMeadowPlant(MeadowPlant plant, int variant, Season season);

// How much tallgrass prairie grows here (0..1): open, low country, away from
// the woods and the mountains, in patches a few hundred metres to a couple of
// kilometres across. Countryside only (the caller checks the block).
float prairieAt(const World& world, glm::vec2 p);

// Freshwater wetness here, ground height `ground`.
struct WetHere {
    float marsh = 0.0f;  // 0..1: how much marsh (cattails, bulrush, sedge) belongs here
    float depth = 0.0f;  // water depth over the ground (metres; 0 on land)
    float level = 0.0f;  // the water's surface height (when `water`)
    bool water = false;  // standing in water
    bool still = false;  // still water (a tarn), where lilies grow
};
WetHere wetAt(const World& world, glm::vec2 p, float ground);

} // namespace sandbox::trees
