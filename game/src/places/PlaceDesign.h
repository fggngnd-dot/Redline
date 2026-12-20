#pragma once
// How each hand-built place is built: its walls, floors, windows (real
// glass you can see through, both ways), doors, counters, shelves and
// furniture, its lights, the staff who work there and the things you can
// do there (order food, rob the till, drill the vault, buy the house, park
// a car in the garage).
//
// A design is worked out from the place's plot alone, the same every time,
// so the world's chunks (geometry, physics) and the game (doors, staff,
// gameplay) can each ask for it on their own, from any thread.

#include "World.h"
#include "places/Furniture.h"

#include <glm/vec3.hpp>
#include <redline/Mesh.h>
#include <redline/Textures.h>
#include <vector>

namespace redline { class MeshBuilder; }

namespace sandbox {

// A model from the furniture catalogue standing in the place.
struct Fitting {
    FurnitureId model = FurnitureId::Sofa;
    glm::vec3 position{0.0f}; // base centre, on the floor (or where a hanging lamp's top is mounted, minus its height)
    float yaw = 0.0f;         // radians about +Y; 0 = the model's front faces +Z
};

// A door that swings (or rolls up) when someone comes near, unless locked.
struct DoorSpec {
    enum class Style { Swing, Overhead, Vault };
    enum class Lock { Never, UntilOwned, VaultDrill, Always };
    Style style = Style::Swing;
    Lock lock = Lock::Never;
    glm::vec3 hinge{0.0f};      // swing: the hinge at floor level; overhead: the middle of the opening's top
    glm::vec3 along{1, 0, 0};   // from the hinge across the opening (closed)
    glm::vec3 outward{0, 0, 1}; // the side it swings toward
    float width = 0.9f, height = 2.1f, thickness = 0.05f;
    glm::vec3 color{0.4f};
    int texture = -1;
    bool glass = false;         // a glass shop door: frame + pane
    bool autoOpen = true;       // opens by itself when someone is near (shop doors)
};

// Something to do at a spot (a prompt appears when you stand there).
enum class SpotKind {
    Register,    // a till: rob it at gunpoint
    Safe,        // the back-office safe (7-Elevated)
    TellerDrawer,// a bank teller's cash drawer
    VaultDoor,   // drill the vault's time lock
    CashCart,    // inside the vault: grab the cash
    FoodCounter, // order food
    BuyHome,     // at a home's front door: buy it
    SaveBed,     // sleep here to save the game
    GarageBay,   // a car parked here (inside the garage / on the pad) is kept
    Decorate,    // furniture mode for a home you own
    RadioRack,   // the police radio's equipment: rip it out and dispatch goes off the air
};

struct Spot {
    SpotKind kind = SpotKind::Register;
    glm::vec3 position{0.0f};
    float radius = 1.4f;
    float yaw = 0.0f; // garage bays: which way a stored car faces
    int index = 0;    // which register / drawer / cart / bay
};

// Someone who works (or shops) here: they stand at their post.
struct StaffPost {
    glm::vec3 feet{0.0f};
    float yaw = 0.0f;      // facing (0 = +Z)
    int look = 0;          // index into pedLooks()
    int guards = -1;       // the Register / TellerDrawer spot index they hand over at gunpoint (-1: a customer)
    int duty = 0;          // 1: a 911 dispatcher at a radio console (the police HQ)
};

// A box of floor a home owner may put furniture in (world, axis-aligned).
struct FloorArea {
    glm::vec3 min{0.0f}, max{0.0f}; // y: floor height .. ceiling
};

struct PlaceDesign {
    PlaceId id = PlaceId::None;
    PlaceSite site;
    redline::MeshData shell;   // walls, floors, roof, outside (the detailed layer)
    redline::MeshData inner;   // counters, shelves, products, fixtures (the interiors layer)
    redline::MeshData far;     // the building from a distance
    redline::MeshData glass;   // every window and glass partition (drawn see-through, last)
    std::vector<Fitting> fittings;
    std::vector<DoorSpec> doors;
    std::vector<Spot> spots;
    std::vector<StaffPost> staff;
    std::vector<redline::Bounds> rooms; // lit indoor spaces
    std::vector<FloorArea> floors;      // homes: where furniture can go
    std::vector<Fitting> starterFurniture; // homes: what's in it when you buy it
    std::vector<redline::Bounds> glassSolids; // windows are solid, even though you see through them
    glm::vec3 saleSign{0.0f};  // homes: where the "for sale" sign stands in the yard
    float saleSignYaw = 0.0f;
    glm::vec3 entrance{0.0f};  // on the sidewalk outside the front door
    float entranceYaw = 0.0f;  // facing the door (0 = +Z)
    glm::vec3 inside{0.0f};    // just inside the front door
};

// Prism's room, in the world (for the crowds: where the dancers go, the DJ, the
// LED wall and the light rig; crowds/Club.h). Worked out from the plot alone,
// with no art or furniture loaded.
struct ClubLayout {
    bool valid = false;
    glm::vec3 floorA{0.0f}, floorB{0.0f}, floorC{0.0f}; // dance floor corners: A, A + along, A + across (on the floor)
    glm::vec3 dj{0.0f};          // where the DJ stands, on the stage
    glm::vec3 stageFront{0.0f};  // the middle of the stage's front edge, on the dance floor
    glm::vec3 wallA{0.0f}, wallB{0.0f}; // the LED wall's bottom corners (left, right, seen from the floor)
    float wallHeight = 5.0f;
    glm::vec3 wallNormal{0.0f};  // out of the LED wall, toward the floor
    glm::vec3 barA{0.0f}, barB{0.0f}; // the bar's customer side, along the counter (people stand here)
    glm::vec3 barFacing{0.0f};   // from the customers toward the counter
    float truss = 6.6f;          // the light truss's height above the floor
    float floorY = 0.0f;         // the room's floor (world y)
    glm::vec3 door{0.0f};        // the street door, on the sidewalk side
    glm::vec3 out{0.0f};         // from the door toward the street
    glm::vec3 railA{0.0f}, railB{0.0f}; // the VIP deck's glass rail, where people lean and look down
    glm::vec3 railFacing{0.0f};  // from the deck out over the hall
    glm::vec3 mirrorBall{0.0f};
    std::vector<glm::vec4> seats; // the booths' places: feet (xyz) and which way they face (w, yaw: 0 = +Z)
    redline::Bounds room;        // the main hall
};
ClubLayout clubLayout(const World& world, const PlaceSite& site);

// Adds the photo-scanned floors and finishes the places use (call once at
// startup, before the texture library is built).
void registerPlaceSurfaces(redline::TextureLibrary& library);

// Works out a place's design from its plot. Safe from any thread (after
// loadFurnitureModels and registerPlaceArt, which it reads).
PlaceDesign designPlace(const World& world, const PlaceSite& site);

// For the world's chunks: the place's geometry for a layer
// (WorldMeshes.h: 0 detailed, 1 far, 2 interiors), and its solid fittings
// as boxes for physics.
void buildPlaceGeometry(redline::MeshBuilder& mb, const World& world, const Lot& lot, int layer);
void placeColliders(const World& world, const Lot& lot, std::vector<redline::Bounds>& out);

// The axis-aligned box a fitting takes up (for physics and placing).
redline::Bounds fittingBounds(const Fitting& f);

} // namespace sandbox
