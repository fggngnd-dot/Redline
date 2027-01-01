#pragma once
// The interiors' fixture kit (I3): everything built into a room that the
// furniture catalogue doesn't sell. Modelled and baked in Blender by
// tools/blender/make_interior_kit.py into assets/models/redline_interior
// (one glTF, one shared atlas: the whole kit costs one texture set).
//
// A furnishing Piece that is a fixture (a kitchen run, a tub...) expands here
// into kit parts: a kitchen run becomes fridge, range under a hood, sink base,
// dishwasher, base and wall cabinets in one of three styles, sized to fill its
// wall exactly. Every room also gets its ceiling light(s).

#include "interiors/Furnish.h"

#include <glm/mat3x3.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <cstdint>
#include <vector>

namespace redline {
struct MeshData;
class TextureLibrary;
} // namespace redline

namespace sandbox::interiors {

enum class Kit : uint8_t {
    BaseWhite, BaseSage, BaseOak,
    SinkWhite, SinkSage, SinkOak,
    WallWhite, WallSage, WallOak,
    Dishwasher, Range, Hood, FridgeSteel, FridgeWhite,
    Toilet, VanityWhite, VanityWalnut, PedestalSink, TubAlcove, TubClawfoot, MedicineCabinet,
    Washer, Dryer,
    LightDome, LightPendant, LightTroffer, LightShop,
    Tv,
    Count
};
constexpr int kKitCount = int(Kit::Count);

const char* kitNodeName(Kit k);
// Its size as modelled (x across its front, y up, z front to back); the
// loaded model's once loadFixtureKit has run.
glm::vec3 kitSize(Kit k);
bool kitIsLight(Kit k);
constexpr float kTvStandTop = 0.48f; // the TV stand's top (InteriorMeshes draws the stand)

// One kit model placed in a plan: `at` is where its footprint's centre is
// (plan u, v), `y` how far above the floor its bottom is, `facing` as a
// Piece's, `scale` stretches it along its width (cabinets filling a wall).
struct KitPart {
    Kit kit = Kit::BaseWhite;
    int floor = 0;
    glm::vec2 at{0.0f};
    float y = 0.0f;
    int facing = 0;
    float scaleX = 1.0f;
    float scaleY = 1.0f;
};

// The fixture pieces the kit draws (InteriorMeshes leaves their look to it,
// keeping only their collision and what the kit doesn't model).
bool kitDraws(Fixture f);
// A fixture piece's kit parts.
void kitParts(const FloorPlan& plan, const Piece& pc, std::vector<KitPart>& out);
// A room's ceiling lights.
void roomLights(const FloorPlan& plan, int room, std::vector<KitPart>& out);
// Everything in a building: fixtures and lights on its real floors.
std::vector<KitPart> buildingKit(const FloorPlan& plan, const std::vector<Piece>& pieces);

// A kit part's rotation/scale for a MeshInstance, given the world direction of
// the plan's +u and +v (Frame::dir).
glm::mat3 kitMatrix(const KitPart& part, const glm::vec3& worldU, const glm::vec3& worldV);

// The kit's meshes, indexed by Kit (a missing file: plain boxes stand in).
std::vector<redline::MeshData> loadFixtureKit(redline::TextureLibrary& textures);

} // namespace sandbox::interiors
