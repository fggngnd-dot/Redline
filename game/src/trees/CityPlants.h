#pragma once
// The towns' planted and self-sown plants, built like the woods' undergrowth
// (a small library of prepared plants per season, copied round the blocks
// near the camera by UndergrowthField):
//
//   hedges      clipped privet, boxwood and yew, in segments along lot lines
//   foundation  the shrubs along a house front: spreading yew, boxwood
//               globes, burning bush (scarlet in October), creeping juniper
//   hydrangea   white, blue, pink mopheads and lime-to-pink panicles; the dry
//               heads stay on into winter
//   perennials  hosta, daylily, coneflower, feather reed grass
//   flowers     annual beds: tulips in spring, geraniums, marigolds, petunias
//               and impatiens in summer, mums in fall, bare mulch in winter
//   crack weeds dandelion, plantain and crabgrass, chicory, wiry grass in the
//               sidewalk joints, kerb lines and the foot of old walls
//   tall weeds  vacant-lot goldenrod, Queen Anne's lace, thistle, common reed
//   ivy         Boston ivy up old brick (green, then scarlet, then bare stems
//               with blue berries) and evergreen English ivy
//
// Each is built at the origin, foot on the ground (ivy: flat on a wall in the
// local x-y plane, leaves out toward +z).

#include "trees/Species.h"

#include <redline/Mesh.h>

namespace sandbox::trees {

enum class CityPlant : uint8_t { Hedge, Foundation, Hydrangea, Perennial, Flowers, CrackWeed, TallWeeds, Ivy, Count };

// One prepared plant of a kind (variant 0..3) dressed for the season. May be
// empty (hostas and flower beds die back to nothing in winter).
redline::MeshData buildCityPlant(CityPlant plant, int variant, Season season);

// The hedge segment's size (metres, x along the hedge): segments overlap a little.
constexpr float kHedgeSegment = 1.25f;
// How far an ivy patch reaches (metres, at scale 1): its width across the wall and its height.
void ivyReach(int variant, float& width, float& height);

} // namespace sandbox::trees
