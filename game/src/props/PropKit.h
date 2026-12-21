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
    Count
};

struct KitPropInfo {
    const char* name;      // the model folder: assets/models/redline_kits/<kit>/<name>/<name>.gltf
    const char* kit;
    float drawDistance;    // metres
    float detailDistance;  // the full model inside this, the stand-in outside
    glm::vec3 size;        // footprint (x along, z across) and height, metres: stand-in + collision
    bool collides;
};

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
