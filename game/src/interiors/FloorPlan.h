#pragma once
// Floor plans for Shy Town's buildings: every room, wall opening, stair and
// lift behind a building's front door, worked out from the building catalog
// (buildings/Catalog.h) and the facade (where its windows are), the same
// every run from the lot's plan seed.
//
// A plan lives in the building's own frame:
//   u  along the street front, 0 .. W (the facade's width)
//   v  from the front wall (0) back into the lot, 0 .. D
//   y  above the ground floor's finished floor
// Rooms are rectangles on a floor; a room's sides are its walls. Two rooms
// side by side share a wall. Doors are openings on those shared lines, put
// there by the plan's connections; windows are where the facade's windows
// are, so a partition never cuts through one (walls that meet a windowed
// outside wall stand on the piers between the windows).
//
// Chicago's building types each have their own pattern (see the interiors
// research doc): the two-flat's long "railroad" flat (living room at the
// front, a side hall, bedrooms and bath along it, kitchen and back porch at
// the rear), the walk-up's central stair with a flat either side, flats over
// shops, offices round a core of stairs, lifts and washrooms, hotels along a
// corridor, open lofts, warehouses with an office in the corner.
//
// Pure data and maths: safe from any thread, no world or renderer needed.

#include "buildings/Catalog.h"

#include <cstdint>
#include <glm/vec2.hpp>
#include <string>
#include <vector>

namespace sandbox::interiors {

enum class RoomKind : uint8_t {
    StairHall,  // the common stair (front stair core)
    Vestibule,  // between the street door and the stair or lobby
    Hall,       // a flat's own passage
    Corridor,   // a public corridor (hotels, offices)
    Living,     // front room / parlour
    Dining,
    Kitchen,
    Bedroom,
    Bath,
    Closet,     // closets, pantries, laundry, storage
    Porch,      // the enclosed back porch (two-flats, walk-ups)
    Lobby,      // an office, hotel or loft building's lobby
    OpenOffice,
    Office,     // a private office
    Meeting,
    Breakroom,
    Washroom,   // public toilets
    ShopFloor,
    StockRoom,
    BackOffice,
    HotelRoom,
    Loft,       // an open loft studio
    Workshop,   // ground-floor workshop / gallery in a loft building
    Warehouse,  // the open warehouse floor
    Utility,    // boiler room, meters, a rear passage
    LiftShaft,
    LightCourt, // an open shaft to the sky in the middle of a deep block (Chicago's light courts):
                // the rooms round it get their windows onto it
    Count
};
const char* roomName(RoomKind k);
// Rooms people live, work or sleep in: they need a window (Chicago's 1902 rule).
bool habitable(RoomKind k);

struct Rect {
    float u0 = 0, v0 = 0, u1 = 0, v1 = 0;
    float width() const { return u1 - u0; }
    float depth() const { return v1 - v0; }
    float area() const { return width() * depth(); }
    glm::vec2 centre() const { return {(u0 + u1) * 0.5f, (v0 + v1) * 0.5f}; }
    bool contains(glm::vec2 p, float pad = 0.0f) const { return p.x >= u0 - pad && p.x <= u1 + pad && p.y >= v0 - pad && p.y <= v1 + pad; }
};

struct Room {
    Rect r;
    int floor = 0;
    RoomKind kind = RoomKind::Living;
    int unit = -1; // which unit it belongs to (-1: common parts)
};

enum class DoorKind : uint8_t {
    Interior, // a room door (swings)
    Cased,    // a wide cased opening, no door (parlour to dining room)
    Unit,     // a flat's / suite's front door off the stair or corridor
    Street,   // the building's street door
    Rear,     // a back door (porch, rear passage, loading)
    Lift,     // lift landing doors (sliding)
};

// An opening on the line between two rooms (or a room and the street).
struct Door {
    int floor = 0;
    int a = -1, b = -1;   // rooms either side (b = -1: outside)
    bool alongU = true;   // the wall runs along u (at v = line), else along v (at u = line)
    float line = 0.0f;    // the wall's constant coordinate
    float t0 = 0.0f, t1 = 0.0f; // the opening along the wall
    float height = 2.1f;
    DoorKind kind = DoorKind::Interior;
    float width() const { return t1 - t0; }
    glm::vec2 centre() const { return alongU ? glm::vec2((t0 + t1) * 0.5f, line) : glm::vec2(line, (t0 + t1) * 0.5f); }
};

// A dog-leg (U) stair from `floor` up to `floor + 1`, in a stair hall:
// the floor landing at the hall's front, the first flight back along one
// half, the half landing at the back, the second flight forward along the
// other half to the next floor's landing.
struct Stair {
    int floor = 0;
    Rect hall;               // the stair hall it stands in
    bool firstOnLow = true;  // first flight on the low-u half (else the high-u half)
    float landing = 1.2f;    // floor landing depth (at the hall's front, v0 side)
    float halfLanding = 1.2f;// half landing depth (at the back)
    int risers = 0;          // per flight
    float rise = 0.0f;       // riser height (m)
    float tread = 0.28f;     // tread depth (m)
    float width = 1.2f;      // flight width (m)
    float flightRun() const { return float(risers - 1) * tread; }
};

struct Lift {
    Rect shaft;
    int fromFloor = 0, toFloor = 0;
};

enum class UnitKind : uint8_t { Flat, Shop, Office, HotelRoom, Loft, Workshop, Warehouse };

// A flat, shop, office suite, hotel room...: someone's home or workplace.
struct Unit {
    int id = 0;
    UnitKind kind = UnitKind::Flat;
    int floor = 0;
    std::string label;      // as on the bell or the door: "1", "2R", "3B", "Suite 400", "Room 312"
    glm::vec2 door{0.0f};   // its front door (plan frame)
    int bedrooms = 0;
};

// The building as the facade draws it: its size, floor heights, and where
// its windows are (the interior has to match them exactly).
struct Shell {
    float W = 10.0f, D = 20.0f;
    int floors = 3;           // the facade's floors (base part)
    float groundH = 4.2f;     // ground floor, floor to floor
    float floorH = 3.4f;      // upper floors
    float slab = 0.3f;        // floor build-up (finished floor to the ceiling below)
    // Sides: 0 front (v = 0), 1 back (v = D), 2 low u (u = 0), 3 high u (u = W).
    int bays[4] = {3, 3, 6, 6};   // window bays along each side (windows centred in them)
    float windowW = 1.3f;
    float windowH = 1.9f;     // upper floors
    float sill = 0.85f;       // sill height above the floor's base line
    float headroom = 0.35f;   // at least this between a window's head and the next floor
    uint32_t windows[4] = {0, 0, 0, 0}; // per side: bit f set = floor f has windows on that side
    bool street[4] = {true, false, false, false};
    bool storefront[4] = {false, false, false, false}; // the ground floor of that side is a glass shopfront
    // The facade's whole width and depth when the plan only takes the front part
    // of a very big building (0: all of it). Window bays are spaced over these.
    float fullW = 0.0f, fullD = 0.0f;
    float sideLength(int side) const { return side <= 1 ? W : D; }
    float facadeLength(int side) const { return side <= 1 ? (fullW > 0.0f ? fullW : W) : (fullD > 0.0f ? fullD : D); }
    float bay(int side) const { return facadeLength(side) / float(bays[side] < 1 ? 1 : bays[side]); }
};

// How well a building is kept (I11b). The same scale as the facade's upkeep
// (buildings thread, B4: Catalog.h's Upkeep), so the inside matches the outside.
enum class Upkeep : uint8_t { Derelict, Rundown, Worn, Kept, Smart, Luxury, Count };
const char* upkeepName(Upkeep u);
struct Condition {
    Upkeep upkeep = Upkeep::Kept;
    float grime = 0.25f;  // 0 spotless .. 1 filthy
    bool burnt = false;   // gutted by an old fire: charred, stripped, boarded
    bool vacant = false;  // nobody lives or works here
};

struct FloorPlan {
    buildings::Use use = buildings::Use::TwoFlat;
    Condition condition;       // the building's (each unit rolls its own round it: unitCondition)
    Shell shell;
    uint64_t seed = 0;
    int floors = 0;            // real floors planned (from the ground up)
    std::vector<Room> rooms;
    std::vector<Door> doors;
    std::vector<Stair> stairs;
    std::vector<Lift> lifts;
    std::vector<Unit> units;
    int streetDoor = -1;       // index into doors

    float floorY(int f) const { return f <= 0 ? 0.0f : shell.groundH + float(f - 1) * shell.floorH; }
    float storeyHeight(int f) const { return f <= 0 ? shell.groundH : shell.floorH; }
    float ceilingY(int f) const { return floorY(f) + storeyHeight(f) - shell.slab; }
    bool valid() const { return floors > 0 && !rooms.empty(); }
    // Rooms on one floor, and the room a point is in (-1: none).
    int roomAt(int floor, glm::vec2 p) const;
};

// One unit's condition (-1: the common parts): mostly the building's, now and then
// a step better (just done up) or worse (a tenant who let it go). A burnt
// building is burnt throughout; a derelict one is empty but for the odd squat.
Condition unitCondition(const FloorPlan& plan, int unit);

// Works out the plan for a building of this use in this shell. `maxFloors`
// caps the floors with real rooms (the rest keep the window shader's rooms).
FloorPlan planBuilding(buildings::Use use, const Shell& shell, uint64_t seed, int maxFloors = 8);

// Can this use have a generated interior (I1: flats, walk-ups, flats over
// shops, apartments, offices, hotels, lofts, warehouses)?
bool plannable(buildings::Use use);

// Every rule the plan breaks, in words (empty: it passes). The rules are the
// research doc's: stairs (riser, tread, headroom, width), doors (width,
// clear of corners and windows), every room reachable from the street, a
// window in every habitable room, no bedroom opening into a bedroom or a
// kitchen, bathrooms never off a kitchen, no partition through a window,
// rooms inside the shell and not overlapping, every flat with a kitchen,
// a bath and somewhere to sit.
std::vector<std::string> checkPlan(const FloorPlan& plan);

// Wall thicknesses: the inside face of an outside wall is this far in from
// the facade; partitions stand this far either side of their line.
constexpr float kOuterWallInset = 0.32f;
constexpr float kPartitionHalf = 0.06f;
// A room's floor inside its walls.
Rect innerRect(const FloorPlan& p, const Rect& r);

// Where the windows of one side and floor are, along the side (centres).
// Empty if that side has none on that floor.
std::vector<float> windowCentres(const Shell& shell, int side, int floor);
// Windows a room has onto a light court along one of its sides (centres
// along that side, on the facade's window bay grid). A light court's own
// sides list the windows of the rooms facing it.
std::vector<float> courtWindows(const FloorPlan& plan, int room, int side);
// The window opening's bottom and top above the floor's finished floor.
void windowSpan(const FloorPlan& plan, int floor, float& y0, float& y1);

} // namespace sandbox::interiors
