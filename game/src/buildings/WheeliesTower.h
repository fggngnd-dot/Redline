#pragma once
// Wheelie's Tower ("the Fears Tower"), Shy Town's tallest. Inspired by
// Chicago's bundled-tube skyscrapers and built to their scale, but its own
// design (vvslov: Shy Town is its own city, never an exact copy):
//
//   * Nine square tubes, each 22.86 m across, in a 3 x 3 bundle 68.6 m
//     square, climbing in a stepped pinwheel: corners at floors 56 and 74,
//     the north/east/south tubes at 92/84/96, and the west and centre tubes
//     rising to 108 (roof 442 m).
//   * Graphite glass between brushed-steel fins; steel louvre bands at the
//     mechanical floors; a lit red stripe (the redline) round each sky lobby.
//   * The crown: "the Wheel", a 34 m spoked steel ring lit red, standing on
//     the twin top tubes, with a spire to about 520 m.
//   * Inside: a double-height lobby; the Skydeck entrance hall on the
//     Jackson (south) side with a grand stair up to the Skydeck museum on
//     floor 3; sky lobbies on 33 and 66; a law firm on 40, a trading floor on
//     70, the Sky Room event space on 99; and the Skydeck on 103 with five
//     glass Ledge boxes on the west face, 412 m above Wacky Drive.
//   * Elevators (buildings/Elevator.h): two Skydeck express cars (8.1 m/s,
//     about a minute to the top), two shuttles to the sky lobbies, and a local
//     car from each sky lobby to the floors above it.
//
// Everything here is laid out from the landmark's site alone, the same every
// time, so the world's chunks (geometry, collision) and the game (elevators,
// rooms, the HUD) can each ask for it from any thread.
// Research and sources: the buildings research doc (project memory
// redline-buildings). Untested on Windows until vvslov plays it.

#include "World.h"
#include "buildings/Elevator.h"
#include "places/PlaceDesign.h"

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <redline/Mesh.h>
#include <functional>
#include <string>
#include <vector>

namespace redline { class MeshBuilder; }

namespace sandbox::buildings {

constexpr float kTube = 22.86f;        // 75 ft
constexpr float kHalfBase = kTube * 1.5f;
constexpr float kFloorHeight = 4.04f;  // floor 103 at 412 m, as the real Skydeck
constexpr int kTopFloor = 108;
constexpr float kRoofHeight = 442.0f;  // above the street

// The floors you can walk on, and what they are.
enum class TowerFloor : int {
    Lobby = 1,        // double height (floors 1-2)
    Museum = 3,       // Skydeck entrance: the Shy Town museum
    SkyLobbyLow = 33,
    LawFirm = 40,
    SkyLobbyHigh = 66,
    TradingFloor = 70,
    SkyRoom = 99,
    Skydeck = 103,
};

// Where the tower stands.
struct TowerFrame {
    glm::vec2 centre{0.0f}; // world X/Z of the bundle's middle
    float base = 0.18f;     // street (kerb) height
    float floorY(int floor) const { return base + float(floor - 1) * kFloorHeight; }
    glm::vec3 local(float x, float y, float z) const { return {centre.x + x, base + y, centre.y + z}; }
};

// The tube at row r (0 north .. 2 south), column q (0 west .. 2 east): how many floors it has.
int tubeFloors(int r, int q);
bool tubeAt(int r, int q, int floor);

// One elevator shaft: where its car's doors face, and which bank/car it holds.
struct ShaftSpec {
    int bank = 0, car = 0;
    glm::vec2 centre{0.0f};    // world X/Z of the car's middle
    float doorSide = 1.0f;     // +1: the doors face +Z (south), -1: -Z (north)
};

struct BankSpec {
    std::string name;
    std::vector<int> floors;          // the floors it stops at
    std::vector<std::string> labels;  // what the panel calls them
    std::vector<float> heights;       // optional: each stop's floor height above the street (else the floor's)
    int cars = 1;
    ElevatorMotion motion;
};

// A room with its lights on (for the renderer's indoor lighting).
struct TowerRoom {
    redline::Bounds box;
    glm::vec3 light{1.0f, 0.92f, 0.8f};
    bool daylit = false;  // big windows: brighter by day
    const char* name = "";
};

// The five glass boxes off the Skydeck's west face.
struct LedgeBox {
    glm::vec3 floorMin{0.0f}, floorMax{0.0f}; // the glass floor (world), top surface at floorMax.y
    float height = 3.05f;
};

struct TowerLayout {
    TowerFrame frame;
    glm::vec2 halfExtent{kHalfBase, kHalfBase};
    float floorHeight = kFloorHeight;           // for the lift display's floor count // the building's footprint round frame.centre (lifts work inside it)
    std::function<redline::MeshData()> glass;   // its see-through glass (built when first drawn)
    std::vector<BankSpec> banks;
    std::vector<ShaftSpec> shafts;
    std::vector<TowerRoom> rooms;
    std::vector<LedgeBox> ledge;
    std::vector<Fitting> fittings;               // furniture (drawn by the game with the places' models)
    std::vector<redline::Bounds> glassSolids;    // windows and glass you can't walk through
    glm::vec3 wackerDoor{0.0f}, jacksonDoor{0.0f}; // just outside the doors (street level)
    glm::vec3 skydeck{0.0f};                     // middle of the Skydeck floor
    float cabWidth = 2.8f, cabDepth = 2.6f, cabHeight = 3.0f, doorWidth = 1.4f, doorHeight = 2.4f;
};

// The tower's site in this world (nullptr-safe: an empty layout if the world has no Wheelie's Tower).
const LandmarkPlacement* wheeliesPlacement(const World& world);
TowerFrame wheeliesFrame(const World& world);
const TowerLayout& wheeliesLayout(const World& world);

// World geometry. `far`: the skyline version. `collision`: the pass that
// builds the physics mesh (glass panes come out as solid boxes there).
void buildWheeliesTower(redline::MeshBuilder& mb, const World& world, const LandmarkPlacement& site, bool far);
// The floors you can walk on (the chunks' interiors layer).
void buildWheeliesInteriors(redline::MeshBuilder& mb, const World& world, const LandmarkPlacement& site);
// The see-through glass (window bands of the walkable floors, the lobby's
// glass walls, the Ledge boxes), drawn last by the game.
redline::MeshData wheeliesGlass(const World& world);
// Boxes for physics: the glass, and the furniture.
void wheeliesColliders(const World& world, std::vector<redline::Bounds>& out);

// Which floor (TowerFloor value) a point is on, if it is inside the tower; 0 if not.
int towerFloorAt(const World& world, const glm::vec3& p);
const char* towerFloorName(int floor);

} // namespace sandbox::buildings
