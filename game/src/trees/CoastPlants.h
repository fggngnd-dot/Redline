#pragma once
// The coast's low plants, prepared like the rest of the undergrowth (a
// small library of variants, dressed for the season):
//
//   Dune grass   American beachgrass: blue-green blades in clumps that bind
//                the foredunes, gold seed spikes in late summer, straw in winter.
//   Cordgrass    smooth cordgrass (Spartina): the salt marsh's tall meadow,
//                bright green in summer, gold in fall, tawny and beaten down in winter.
//   Bayberry     a dense olive-green shrub, half evergreen, grey waxy berries
//                through the winter.
//   Beach plum   a twiggy shrub smothered in white blossom in May before its
//                leaves, purple plums in early fall, red-orange leaves after.
//   Rugosa rose  a prickly, wrinkled-leaved rose: magenta and white flowers all
//                summer, fat red hips into winter, yellow-orange leaves in fall.
//   Sea grape    big round leathery leaves with red veins on the keys; evergreen.
#include "trees/Species.h"

#include <redline/MeshBuilder.h>

namespace sandbox::trees {

enum class CoastPlant : uint8_t { DuneGrass, Cordgrass, Bayberry, BeachPlum, RugosaRose, SeaGrape, Count };

// One prepared plant, foot at the origin (variant 0..3).
redline::MeshData buildCoastPlant(CoastPlant plant, int variant, Season season);

} // namespace sandbox::trees
