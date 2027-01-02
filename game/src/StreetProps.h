#pragma once
// Street furniture: lamps, fire hydrants, trash cans, benches, utility
// boxes and manhole covers. These are detailed photo-scanned models (see
// assets/CREDITS.md), far too detailed to bake into every chunk, so each
// kind is one mesh on the graphics card, drawn as many times as needed near
// the camera. Where they stand is worked out from the world plan, so the
// same street always has the same hydrant in the same place.

#include "World.h"

#include <array>
#include <glm/vec3.hpp>
#include <redline/Mesh.h>
#include <redline/Photometry.h>
#include <redline/Textures.h>
#include <vector>

namespace sandbox {

enum class StreetPropKind {
    Lamp, Hydrant, TrashCan, Bench, UtilityBox, Manhole, Payphone,
    // Shy Town set dressing (look step 11): modelled and baked in Blender by
    // tools/blender/make_street_props.py, kept in assets/models/redline_props.
    Dumpster, Newsboxes, ParkingMeter, BikeRack, TrashBags, Mailbox, Pallets,
    // Springfield only (springfield/StreetDressing): yellow until 1954, red since.
    StopSign, StopSignYellow,
    Count
};

struct StreetProp {
    StreetPropKind kind;
    glm::vec3 position; // where it stands (on the sidewalk or road)
    float yaw;          // radians, turning around +Y
    // vvslov's model that stands here (props/StreetKit: -1 = the older one of its kind), its state (0 new,
    // 1 worn) and paint variant (0 = the file's own). Chosen by streetPropsForBlock from the spot and district.
    int16_t piece = -1;
    uint8_t state = 0, variant = 0;
};

// The street furniture of one block: on its sidewalks, and on the roads
// along its low-X and low-Z sides (each road belongs to one block).
void streetPropsForBlock(const World& world, int bx, int bz, std::vector<StreetProp>& out);

// Props a car has knocked off their bases (destruction/PropKnocks): left out
// of the chunk's collision and of the drawn street until the city puts them
// back. Safe from any thread (collision is built on workers).
uint64_t streetPropId(const StreetProp& prop);
void setStreetPropKnocked(const StreetProp& prop, bool knocked);
bool streetPropKnocked(const StreetProp& prop);
bool anyStreetPropsKnocked();

// How far away each kind is still drawn (metres).
float streetPropDrawDistance(StreetPropKind kind);

// A solid box for the physics world, around a placed prop (none for manholes).
bool streetPropCollider(const StreetProp& prop, glm::vec3& min, glm::vec3& max);

// The kerbside dressing that has no collision (parking meters, newspaper boxes, mailboxes, bike racks: cars
// drive past them) as boxes for the camera only: how far along from..to a sphere of `radius` gets before
// touching one, 0..1 (1: none in the way). One the sweep starts inside is passed over (Teo against a meter).
// vvslov's 12-26 Solstice video, 2:10: the shoulder camera sat inside a parking meter's head.
float streetDressingSweep(const World& world, const glm::vec3& from, const glm::vec3& to, float radius);

// Loads the models (registering their textures, so call this before the
// texture library is built). A kind whose files are missing gets a simple
// stand-in shape, so the game always runs.
std::array<redline::MeshData, size_t(StreetPropKind::Count)> loadStreetPropModels(redline::TextureLibrary& textures);

// Simple stand-in shapes, drawn instead of the detailed models further away
// than streetPropDetailDistance (and used if a model's files are missing).
redline::MeshData streetPropSimpleMesh(StreetPropKind kind);
float streetPropDetailDistance(StreetPropKind kind);

// The model to draw for a kind in this world: the year's own in Springfield's
// past, or false to use the ones above.
bool streetPropMeshFor(const World& world, StreetPropKind kind, bool detail, redline::MeshData& out);

// Height of a street lamp's light above the ground (for the glowing bulb).
constexpr float kStreetLampLightHeight = 3.35f;
// Before this year street lamps burn gas (StreetProps.cpp): electric street light
// spread through American cities in the 1880s.
constexpr int kElectricStreetLights = 1885;
// Before this, hydrants are the tall cast-iron post kind (the squat one came later).
constexpr int kModernHydrants = 1900;

// What fixture a street lamp at this spot holds (Unreal 5.9 study U6: real
// fixtures). Shy Town is part way through swapping sodium for LED, like most
// real cities: downtown is crisp 4,000 K LED and ceramic metal halide, the
// mid-rise streets a mix of LED and sodium, the neighbourhoods still mostly
// amber sodium with a few warm LEDs and the odd old mercury lamp, the
// industrial side sodium, mercury and the deep yellow of low-pressure sodium.
// Outside the city: sodium, with LED on newer roads. Stable per lamp.
struct StreetLampFixture {
    redline::photometry::Fixture fixture;
    bool cycling; // an old sodium lamp at the end of its life (redline::photometry::sodiumCycling)
    unsigned seed;
};
StreetLampFixture streetLampFixture(const World& world, glm::vec3 lampPosition);

} // namespace sandbox
