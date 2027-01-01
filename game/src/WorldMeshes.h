#pragma once
#include "World.h"
#include <redline/Mesh.h>

#include <cstdint>
#include <vector>

namespace sandbox {

namespace springfield {
struct ShopFront;
}

// Streaming layers for each chunk of the world.
enum ChunkLayer : int {
    LayerDetailed = 0,  // close up: everything (road markings, lamps, shop fronts)
    LayerMid = 1,       // a few blocks off: the streets as close up, buildings as their simple shapes
                        // (the shader paints their windows), a fraction of the triangles
    LayerFar = 2,       // far away: just the big shapes
    LayerInteriors = 3, // shop furniture and fittings, only when you're near
};

// Builds one layer of one chunk. Safe to call from several threads at once.
redline::MeshData buildChunk(const World& world, int chunkX, int chunkZ, int layer);

// The solid parts of one chunk (ground, kerbs, walls, shop fittings) for
// physics, positioned relative to the chunk's corner. Leaves out things you
// can't bump into: tree canopies above head height and light glows.
// The far-off skyline of the blocks bx0..bx1, bz0..bz1 (inclusive): every
// town and city building as a simple shape, plus the landmarks, drawn
// beyond the streamed chunks so Shy Town's towers show from anywhere on
// the island. Built once per world, in tiles; safe to call from several threads.
redline::MeshData buildSkylineTile(const World& world, int bx0, int bz0, int bx1, int bz1);

redline::MeshData buildChunkCollision(const World& world, int chunkX, int chunkZ);

// The block's shop fronts that are open for business, as its buildings draw them, for the neon that
// hangs on them (springfield/ShopSigns.h). baseY = kerb height.
void shopFronts(const BlockPlan& block, float baseY, std::vector<springfield::ShopFront>& out);

// The simple shape of one lot's building, the same boxes the city draws
// (the main block, then any stepped-back upper parts): heights in metres
// above the ground. Houses are one low box; yards and hand-built places
// give nothing. For the minimap's 3D buildings.
struct BuildingBox {
    glm::vec2 min{0.0f}, max{0.0f};
    float y0 = 0.0f, y1 = 0.0f;
    bool farSide = false; // occluders: only its far walls hide things (see into it, not through it)
};
void buildingShape(const Lot& lot, float density, std::vector<BuildingBox>& out, bool evenRemoved = false);
// The walls of an ordinary (not island-town) house on a house lot.
void houseFootprint(const Lot& lot, glm::vec2& lo, glm::vec2& hi);

// How tall a city lot's building is (floors) and whether it's a glass tower:
// the same rolls the city builds it from.
struct LotShape {
    int floors = 1;
    bool glass = false;
};
LotShape lotShape(const Lot& lot, float density);

// A city building as its facade draws it, for its real interior
// (interiors/): its size, floors and where every window is. False if the
// lot's building isn't one the interiors can fit (a glass tower, a shop,
// a house, a yard, or a lot with no street side). `facing`: its front.
namespace buildings { struct BuildingInfo; }
namespace interiors { struct Shell; }
bool interiorShell(const BlockPlan& block, const Lot& lot, float baseY, const buildings::BuildingInfo& info,
                   interiors::Shell& shell, int& facing);
// A suburban house's walls and roof as house() builds them (same random draws):
// the walls' footprint, the eaves' height above the lot's base, the ridge's
// rise and direction, the roof's overhang. For decorations (holiday lights
// along the eaves, seasons S12).
struct HouseShape {
    float x0 = 0, z0 = 0, x1 = 0, z1 = 0; // walls (world metres)
    float eaves = 0.0f;                   // wall top above the base
    float rise = 0.0f;                    // ridge above the eaves
    float overhang = 0.4f;
    bool ridgeAlongX = true;
    int floors = 1;
};
HouseShape houseShape(const Lot& lot);

// Boxes that are solid all through, inside the block's buildings, for
// occlusion culling (heights above street level, kerb included). Smaller
// than the walls (set back behind glass lobbies), so they never hide
// anything you could see; a shop's ground floor, which you can see into,
// only hides what's beyond its far walls. Only city blocks.
void occluderShapes(const BlockPlan& block, float kerbHeight, std::vector<BuildingBox>& out);

// ---- Breakable buildings (destruction/) -------------------------------------

namespace destruction {
struct StructureSpec;
}

// Can this lot's building be broken apart? Suburban houses and low walk-ups
// (up to 4 floors, no shop, no hand-built place) can. If `out` is given, it
// gets the building as structural pieces (walls between the windows, floor
// slabs, columns, roof), matching what the city draws. `baseY` = ground level.
bool breakableBuilding(const BlockPlan& block, const Lot& lot, float baseY, destruction::StructureSpec* out);

// A window pane of a lot's building as the near city draws it (glass with
// the room behind): its corners (a b c d, counter-clockwise seen from
// outside: bottom left, bottom right, top right, top left) and its outward
// face. destruction/GlassSystem breaks them.
struct WindowPane {
    glm::vec3 corner[4]{};
    glm::vec3 normal{0.0f, 0.0f, 1.0f};
};
// Every pane of the building on `lot` (houses, walk-ups, shops, towers;
// nothing on yards, hand-built places or lots already gone). baseY = kerb height.
void windowPanes(const BlockPlan& block, const Lot& lot, float baseY, std::vector<WindowPane>& out);

// The building on `lot` exactly as the near city draws it (world positions,
// no LOD), for destruction/Skyscrapers to cut into storeys and bays when it
// comes down. Nothing for houses, yards, hand-built places. Safe from any thread.
void buildingMesh(const BlockPlan& block, const Lot& lot, float baseY, redline::MeshData& out);
// Is the lot's building one building() draws (a city block's shop, flats,
// offices or tower: not a house, yard, gas station or hand-built place)?
bool framedBuilding(const BlockPlan& block, const Lot& lot);

// One window bay of a building's facade, floor to ceiling: what a blast
// blows out of a tower or a shop block that stays standing
// (destruction/Facades). Built from the window panes, so every pane has its
// bay; `pane` is its index in windowPanes().
struct FacadeBay {
    int pane = 0;
    glm::vec3 centre{0.0f};       // on the wall's face, halfway up the bay
    glm::vec3 right{1, 0, 0};     // along the wall
    glm::vec3 normal{0, 0, 1};    // out of the building
    float halfWidth = 1.0f;       // the opening, pier to pier (a strip of pier left each side)
    float y0 = 0.0f, y1 = 3.0f;   // floor slab top .. ceiling (slab underside)
    int floor = 0;                // 0 = ground
    float storey = 3.4f;          // floor to floor here
    float depth = 5.0f;           // how far the room behind goes in
    bool glass = false;           // a glass tower's curtain wall
    bool shop = false;            // a ground-floor shop front (the shop's own room is behind)
    glm::vec3 wallTint{1.0f};     // the facade's own material, for the broken edges and the rubble
    int wallLayer = -1;
};
// Every bay of the lot's building (none for houses, breakable walk-ups'
// own pieces, yards, places or lots already gone). baseY = kerb height.
void facadeBays(const BlockPlan& block, const Lot& lot, float baseY, std::vector<FacadeBay>& out);

// Lots whose building is gone (blown up, fallen down): the city leaves them
// out of the chunks it builds from then on (and the destruction code draws
// what is left). Safe from any thread.
void setLotRemoved(uint64_t lotSeed, bool removed);
bool lotRemoved(uint64_t lotSeed);
bool anyLotsRemoved();
void clearRemovedLots();

// A street, park or lakefront tree the city bakes into its chunks (storm
// damage reads these to blow them down: weather/StormDamage).
struct StreetTreeSite {
    glm::vec3 base{0.0f};  // where the trunk meets the ground
    uint64_t seed = 0;     // broadleafTree's seed: the same tree, built again lying down
    float size = 1.0f;     // broadleafTree's size
    uint64_t key = 0;      // treeKey(base)
};
// The near-detail street trees of block (bx, bz), exactly as its chunk builds them.
void streetTreesForBlock(const World& world, int bx, int bz, std::vector<StreetTreeSite>& out);

} // namespace sandbox
