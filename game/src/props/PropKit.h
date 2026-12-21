#pragma once
// Redline's shared prop library (prop kit PK1): every Blender-built kit prop
// (tools/blender/make_*_kit.py, baked into assets/models/redline_kits/<kit>/)
// is one entry here: its model, the simple stand-in drawn further off and in
// the far shadow cascades, how far it's drawn, and its collision box. Kits
// add entries; placement code (RoofProps, ...) hands back PlacedProps, which
// the game draws as instances near the camera and the chunk collision turns
// into boxes. Whatever the kit, a missing model never stops the game: its
// stand-in is drawn instead.

#include <array>
#include <cstdint>
#include <glm/vec3.hpp>
#include <redline/Mesh.h>
#include <redline/Textures.h>
#include <vector>

namespace sandbox::props {

enum class KitProp : uint16_t {
    // Rooftops (PK2, tools/blender/make_roof_kit.py)
    RtuSmall,      // packaged rooftop AC unit, 3-5 ton (1.9 x 1.2 m on its curb)
    RtuMedium,     // 7-12 ton (2.7 x 1.6 m)
    RtuLarge,      // 15-25 ton (4.2 x 2.1 m)
    Condenser,     // a split-system condenser on a pad (flats, small shops)
    ExhaustFan,    // upblast kitchen exhaust on a tall curb (diners, bars, restaurants)
    MushroomVent,  // a gravity relief vent
    TurbineVent,   // a whirlybird
    VentStacks,    // plumbing vents and a gooseneck
    RoofHatch,     // a roof access hatch with its safety post
    Skylight,      // a domed skylight on a curb
    SatelliteDish, // on a weighted mount
    Aerial,        // an old TV aerial on a guyed mast
    PipeRun,       // gas and conduit on sleeper blocks, 6 m
    // Wall lights (PK3, tools/blender/make_light_kit.py): their back on the wall at z = 0, facing +Z
    WallPack,      // LED wall pack: alleys, back walls, side walls
    Gooseneck,     // barn light on an arm: over shop fronts
    Bulkhead,      // caged oval: back doors, passages
    JellyJar,      // caged jar on a box: back doors, garages
    Sconce,        // coach lantern: beside front doors
    Floodlight,    // twin floods: loading docks, yards
    // Bins and back-lot clutter (PK4, tools/blender/make_bin_kit.py)
    GarbageCart,   // black 96-gallon city cart
    RecyclingCart, // the blue one
    RollOff,       // 20-yard roll-off dumpster (a building being gutted)
    ShoppingCart,  // wandered off from the supermarket
    Sofa,          // left out for bulk pickup
    Mattress,      // leaning on the wall
    BoxPile,       // flattened cardboard, tied, and loose boxes
    BagPile,       // a heap of bin bags
    TyreStack,     // old tyres behind a garage
    // Shopfronts and coin-op (PK6, tools/blender/make_street_kit.py): fronts face +Z
    VendingSoda,   // cold drinks, a lit selection column
    VendingSnack,  // rows of packets behind the window
    IceChest,      // the ice merchandiser outside a corner store
    PropaneCage,   // tank exchange
    SandwichBoard, // A-frame chalk board
    CafeSet,       // bistro table and two chairs
    Planter,       // concrete planter, boxwood and ivy
    DonationBin,   // clothing and shoes
    // Loading bays and works yards (kit "industry", PK7).
    PalletJack,    // hand pallet truck, parked
    IbcTote,       // 1,000-litre tote in its cage
    CableReel,     // empty cable drum on its rim
    PropaneRack,   // forklift cylinder cage
    PalletLoad,    // cartons, stretch-wrapped on a pallet
    PalletStack,   // empty pallets, stacked
    Stillage,      // wire-mesh pallet cage
    SpillPallet,   // two drums on a sump
    // Farmsteads (kit "farm", PK9).
    RoundBale,     // net-wrapped, on its side
    SquareBales,   // a hand-stacked pile of small bales
    GrainBin,      // corrugated steel bin, 8.2 m across
    StaveSilo,     // concrete stave silo, 16 m
    StockTank,     // galvanised water tank
    BaleFeeder,    // round-bale feeder ring
    FuelTank,      // farm diesel up on its stand
    PropaneTank,   // 500-gallon house tank
    Count
};

struct KitPropInfo {
    const char* name;      // the model folder: assets/models/redline_kits/<kit>/<name>/<name>.gltf
    const char* kit;
    float drawDistance;    // metres
    float detailDistance;  // the full model inside this, the stand-in outside
    glm::vec3 size;        // footprint (x along, z across) and height, metres: stand-in + collision
    bool collides;
    bool wall = false;     // hangs on a wall: model origin on the wall face at its mounting point, not stood on the ground
};

// A light's glowing face and the light it throws at night (model space).
struct KitGlow {
    glm::vec3 centre{0.0f}, half{0.0f}; // the lens (a box laid over it, Material::Emissive)
    float mirrorX = 0.0f;               // non-zero: a second lens at -centre.x (twin floods)
    glm::vec3 colour{1.0f};             // lens colour (linear; the shader scales it up at night)
    glm::vec3 lightAt{0.0f};            // where the light sits
    glm::vec3 lightDir{0, -1, 0};       // and points
    float cosOuter = -2.0f;             // its cone (below -1: all round)
    float radius = 8.0f;
    glm::vec3 light{1.0f};              // linear colour x brightness
};
// Null for props that give no light.
const KitGlow* kitPropGlow(KitProp id);

const KitPropInfo& kitPropInfo(KitProp id);

struct PlacedProp {
    KitProp id;
    glm::vec3 position; // where it stands
    float yaw;          // radians about +Y
};

// The models (registering their textures: call before the texture library is built).
struct KitModels {
    std::array<redline::MeshData, size_t(KitProp::Count)> near;
    std::array<redline::MeshData, size_t(KitProp::Count)> far;
};
KitModels loadKitModels(redline::TextureLibrary& textures);

// The stand-in: a box the prop's size, its colour.
redline::MeshData kitPropSimpleMesh(KitProp id);

// A collision box (world space, axis-aligned round the turned footprint).
bool kitPropCollider(const PlacedProp& p, glm::vec3& min, glm::vec3& max);

} // namespace sandbox::props
