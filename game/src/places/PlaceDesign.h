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
    PoolTable,   // a pool table's centre on the floor, facing along its length (activities/Pool.h)
    Dartboard,   // the oche in front of a dart board, facing it
    Shuffleboard,// a table shuffleboard's centre on the floor, facing along its length (activities/BarShuffle.h)
    BarDice,     // a stool's place at a bar, facing the counter: bar dice with the bartender (activities/BarDice.h)
    Cornhole,    // a bags lane's middle on the ground, facing along it (activities/BarCornhole.h)
    BattingCage, // a batting cage's home plate, facing the pitching machine; index = which cage (speed) (activities/BattingCage.h)
    MiniGolf,    // Bogey Bay mini golf: 0 the booth, 1 the course's corner, 2 a metre along its x, 3 a metre along its y (activities/GolfRound.h)
    ChessTable,  // a park chess table's centre on the ground, facing from Teo's stool to the hustler's; index = which hustler (activities/ParkChess.h)
    KartTrack,   // Lead Foot Raceway: 0 the booth, 1 the track's origin, 2 a metre along its x, 3 a metre along its y (activities/Raceway.h)
    SkatePark,   // Grindhouse skate plaza: 0 Wheel Bite's window, 1 the plaza's origin, 2 a metre along its x, 3 a metre along its y (activities/SkateSession.h)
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
    float seat = -1.0f;    // >= 0: sits on a seat this high (a stool, a bench) instead of standing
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

// Adds the photo-scanned floors and finishes the places use (call once at
// startup, before the texture library is built).
void registerPlaceSurfaces(redline::TextureLibrary& library);
// Those finishes' texture sets (-1 until registered), for other interiors.
struct PlaceSurfaceIds {
    int parquet = -1, plank = -1, kitchenWood = -1, granite = -1, marble = -1, bathTile = -1, beigeWall = -1,
        panelWood = -1, garageFloor = -1, wool = -1;
};
PlaceSurfaceIds placeSurfaceIds();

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
