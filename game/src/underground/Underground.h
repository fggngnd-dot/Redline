#pragma once
// Places dug into the ground: storm cellars on the farms, a Cold War bunker out
// in the country, and (later) basements, tunnels, sewers, mines and vaults.
//
// A site is a set of rooms below grade, the holes it cuts in the ground to get
// in (a real hole: the terrain's triangles and so its collision are clipped
// away there, see carveGround), its doors, lamps, ladders and loot. Sites are
// laid out in their own frame (x right, y up, z forward, metres, origin on the
// ground at the way in) and turned in quarter turns, so every room stays an
// axis-aligned box in the world (indoor light volumes, "am I inside").
//
// What a site is for decides how it's built (docs/wiki/Underground.md):
//   * Storm cellar (every farmstead): a poured concrete vault under an earth
//     mound beside the farmhouse, a slanted pair of doors over steep steps, a
//     vent pipe, benches and the root-cellar shelves. Shut the doors in a
//     tornado and nothing outside can reach you (sheltered()).
//   * The Halloway Hill bunker (one, hand-placed by search): a 1962 county
//     emergency operating centre, 9 m down, bought and stocked by a prepper. A
//     concrete headhouse, a switchback stair, a blast door, decon, a culvert
//     tunnel, the hall with bunks and a kitchen, the generator room, the radio
//     room, stores with a locked cage, and an escape ladder to a hatch in the
//     woods. Dark until you start the generator. A hideout: with the blast door
//     shut the police can't see or follow you.
//   * Kelly's Tap (Pilsner, Shy Town): a corner tavern's cellars, dug in 1911
//     and used ever since. Steel sidewalk doors over a steep stair into the
//     vault under the pavement, the beer cellar (kegs, the cooler, copper beer
//     lines up to the taps), the boiler room and the storeroom. Behind a shelf
//     unit that swings out on hidden hinges, a passage to a steel door with a
//     peephole, and the speakeasy that ran through Prohibition: bar, back bar,
//     booths, a piano, and a low door to a coal tunnel that comes up through a
//     coal hole on the next street. With the shelf swung back nobody upstairs
//     knows you're there.
//
// Everything here is cheap and safe to call from several threads (the chunk
// builders run on background threads); sites are made on demand per block and
// kept.

#include <redline/Mesh.h>

#include <cstdint>
#include <glm/mat3x3.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <string>
#include <vector>

namespace redline {
class MeshBuilder;
}

namespace sandbox {
class World;
}

namespace sandbox::underground {

enum class SiteKind : uint8_t {
    StormCellar,
    Bunker,
    Speakeasy, // a tavern's cellars, with the Prohibition bar hidden behind them
    FreightTunnel, // a junction of the old freight tunnels under The Ring, and its share of the bores
    Battery,       // the abandoned missile magazine under the lakefront park
};

// A box in the site's own frame.
struct Box {
    glm::vec3 lo{0.0f}, hi{0.0f};
    bool contains(const glm::vec3& p, float pad = 0.0f) const
    {
        return p.x > lo.x - pad && p.x < hi.x + pad && p.y > lo.y - pad && p.y < hi.y + pad && p.z > lo.z - pad && p.z < hi.z + pad;
    }
};

enum class LightKind : uint8_t {
    None,
    Lantern,  // a kerosene lantern: warm, flickers; lit by hand
    Tube,     // a fluorescent fitting: cold white, needs the generator
    Emergency, // a battery lamp: dim red, always on
    Bulb,      // a bare bulb on the mains: warm, always on
    Sconce,    // a shaded wall light (the speakeasy's): amber, always on
    Daylight,  // the day falling down an open shaft: a cone straight down, as bright as the sky
};

struct Room {
    Box box;
    std::string name;
};

enum class DoorKind : uint8_t {
    CellarLeaf, // one of a storm cellar's slanted pair: swings up on its outer edge
    Hinged,     // an ordinary steel door
    Blast,      // a bunker's blast door: 300 mm of steel and concrete, slow
    Hatch,      // a lid in the ground over a ladder
    Pavement,   // one of a pair of steel leaves flush in the sidewalk, over a stair
    Shelf,      // a shelf unit on hidden hinges: a door nobody knows is there
};

// A door leaf, closed: a slab from `hinge` along `across` (its width) and `up`
// (its height), `thickness` thick toward `inward`. It swings about the hinge
// line (through `hinge`, along `up`) by `openAngle` radians at full open.
struct Door {
    DoorKind kind = DoorKind::Hinged;
    glm::vec3 hinge{0.0f}, across{1, 0, 0}, up{0, 1, 0}, inward{0, 0, 1};
    float thickness = 0.05f;
    float openAngle = 1.6f;
    float speed = 1.6f;          // fraction of the swing per second
    bool openFromOutside = true; // the escape hatch: only once opened from below
    bool startsOpen = false;
    glm::vec3 handle{0.0f};      // where you stand to work it (either side within reach)
    glm::vec3 colour{0.5f};
    uint8_t look = 0;            // Hinged: 0 steel, 1 oak planks on steel with a peephole, 2 panelled to match a wainscot
};

struct Lamp {
    LightKind kind = LightKind::None;
    glm::vec3 at{0.0f};
    glm::vec3 lineHalf{0.0f}; // tubes: half the tube's length
    float radius = 6.0f;
    int room = -1;
    bool shaded = false; // under a shade: its light goes down (a cone), not up onto the ceiling
};

// A ladder: E at either end takes you to the other (through `hatch` if it has one, which must be open).
struct Ladder {
    glm::vec3 bottom{0.0f}, top{0.0f};
    int hatch = -1;
};

// Something worth taking (valuables/LootSystem catalogue ids), remembered once taken.
struct LootSpot {
    std::string kind;
    glm::vec3 at{0.0f};
    float yaw = 0.0f;
};

struct Site {
    uint64_t id = 0;
    SiteKind kind = SiteKind::StormCellar;
    std::string name;
    glm::vec3 origin{0.0f}; // world: on the ground at the way in
    int turn = 0;           // quarter turns: local +z points world +z, +x, -z, -x
    float floor = 0.0f;     // the lowest floor (local y)

    std::vector<Room> rooms;
    std::vector<Box> cuts;  // holes in the ground (local x/z; y ignored)
    std::vector<Door> doors;
    std::vector<Lamp> lamps;
    std::vector<Ladder> ladders;
    std::vector<LootSpot> loot;
    glm::vec3 generator{0.0f}; // where its generator's starter is (bunker), else 0
    glm::vec3 lantern{0.0f};   // the lantern you light by hand (cellar), else 0
    bool paved = false;        // its holes go through the sidewalk, not just the earth
    int secretDoor = -1;       // the hidden door: shut, the rooms from `hiddenFrom` on are nobody's business
    int hiddenFrom = -1;
    Box extent;                // everything, built and dug (local)

    // Local <-> world.
    glm::mat3 rotation() const;
    glm::vec3 toWorld(const glm::vec3& local) const;
    glm::vec3 dirToWorld(const glm::vec3& local) const;
    glm::vec3 toLocal(const glm::vec3& world) const;
    redline::Bounds worldBox(const Box& b) const;
    redline::Bounds worldExtent() const { return worldBox(extent); }
    // The room a world point is in (-1: none).
    int roomAt(const glm::vec3& world, float pad = 0.0f) const;
    bool hasGenerator() const { return generator != glm::vec3(0.0f); }
};

// ---- Where they are ---------------------------------------------------------

// The sites whose way in lies in block (bx, bz). Cached; the reference stays valid.
const std::vector<Site>& sitesInBlock(const World& world, int bx, int bz);
// Sites whose extent comes within `radius` of p (x/z).
void sitesNear(const World& world, glm::vec2 p, float radius, std::vector<const Site*>& out);
// The site (and room) a point is inside, if any.
const Site* siteAround(const World& world, const glm::vec3& p, int* room = nullptr);
// The one bunker (nullptr in a world without one, e.g. Springfield).
const Site* bunker(const World& world);
// The city's sites are few and placed by hand (UndergroundCity.cpp): the first of a kind, or nullptr.
const Site* citySite(const World& world, SiteKind kind);
// Rooms dug below the lake's level (the city's cellars are): the sea plane gets a hole over them, and
// nobody swims there. World::dugBelowSea / dugNear ask these.
bool deepBelowSea(const World& world, glm::vec2 p);
bool deepNear(const World& world, glm::vec2 p, float radius);
// How far below the ground anything is dug at p (0: nothing). For the
// fell-through-the-world rescue and the water.
float dugDepth(const World& world, glm::vec2 p);
// Is the ground cut away here (or a site's mound, headhouse or hatch standing
// on it)? Grass, trees and rocks keep off: pad widens the test.
bool keepClear(const World& world, glm::vec2 p, float pad = 0.0f);
// Every site in a world-space rectangle, for the map screen (slow-ish: per block).
void sitesInRect(const World& world, glm::vec2 lo, glm::vec2 hi, std::vector<const Site*>& out);

// ---- Geometry -----------------------------------------------------------------

// The block's sites: rooms, stairs, fittings, mounds and headhouses (not the
// doors, which move: UndergroundView draws them, UndergroundSystem makes them
// solid when shut). far: just what shows above ground.
void buildSitesForBlock(redline::MeshBuilder& mb, const World& world, int bx, int bz, bool far, bool collision);
// Cuts the sites' holes out of the ground in a chunk's mesh: terrain triangles
// are clipped to the hole's edge (the rest of each stays), so the hole is clean
// and the collision built from the same triangles has the same hole.
void carveGround(redline::MeshData& data, const World& world, glm::vec2 lo, glm::vec2 hi);
// A door leaf's mesh, in the door's own frame: x along `across`, y along `up`,
// z along `inward` (origin at the hinge). Built once per kind/size.
redline::MeshData doorMesh(const Door& door);
// The lit parts of a site (tube glow, a lantern's flame), drawn only when lit.
redline::MeshData glowMesh(const Site& site, LightKind kind);

} // namespace sandbox::underground
