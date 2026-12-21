#pragma once
#include "World.h"
#include <redline/Mesh.h>

#include <cstdint>
#include <vector>

namespace sandbox {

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

// The simple shape of one lot's building, the same boxes the city draws
// (the main block, then any stepped-back upper parts): heights in metres
// above the ground. Houses are one low box; yards and hand-built places
// give nothing. For the minimap's 3D buildings.
struct BuildingBox {
    glm::vec2 min{0.0f}, max{0.0f};
    float y0 = 0.0f, y1 = 0.0f;
    bool farSide = false; // occluders: only its far walls hide things (see into it, not through it)
};
void buildingShape(const Lot& lot, float density, std::vector<BuildingBox>& out);

// How tall a city lot's building is (floors) and whether it's a glass tower:
// the same rolls the city builds it from.
struct LotShape {
    int floors = 1;
    bool glass = false;
};
LotShape lotShape(const Lot& lot, float density);

// A building's top roof as the city builds it, for the rooftop kit
// (props/RoofProps): the gravel area, its height, the building's use and
// size, and the rectangles already taken (stair housing, water tower, mast,
// a glass tower's plant room, a rooftop neon sign's frame) as x0, z0, x1, z1.
struct RoofTop {
    glm::vec2 min{0.0f}, max{0.0f};
    float y = 0.0f;
    int floors = 1;
    bool glass = false;
    uint8_t use = 0;  // buildings::Use
    ShopKind shop = ShopKind::None;
    uint64_t seed = 0; // the lot's
    std::vector<glm::vec4> taken;
};
void roofTops(const BlockPlan& block, float baseY, std::vector<RoofTop>& out);

// A billboard on a low building's roof (prop kit PK10), facing the street:
// a 14.6 x 4.3 m bulletin face standing `lift` metres over the roof on two
// posts, `along` the street edge, `out` toward the street. props/Billboards
// builds it; roofTops() counts it as taken, so the rooftop kit keeps clear.
struct RoofBillboard {
    glm::vec3 base{0.0f};  // the roof, under the face's middle
    glm::vec2 along{1.0f, 0.0f}, out{0.0f, -1.0f};
    float width = 14.6f, height = 4.3f, lift = 2.6f;
    int ad = 0;            // which ad (props::kBillboardAds)
    uint64_t seed = 0;
};
bool roofBillboardFor(const BlockPlan& block, const Lot& lot, float baseY, RoofBillboard& out);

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

// A building's garage door or loading bay, where it has one (the BackGarage
// access tier): on the wall `side` (0 -Z, 1 +Z, 2 -X, 3 +X), `width` wide,
// centred `along` metres from `origin` in direction `t`; `n` points out.
struct GarageOpening {
    int side = 0;
    bool loading = false; // a warehouse or loft loading bay (4.2 m), else a garage door (3.2 m)
    float width = 0.0f, wallLength = 0.0f, along = 0.0f;
    glm::vec2 origin{0.0f}, t{1.0f, 0.0f}, n{0.0f, 1.0f};
    glm::vec2 centre() const { return origin + t * along; }
};
bool garageOpeningFor(const BlockPlan& block, const Lot& lot, GarageOpening& out);

// A farm on a rural block, where it has one: the farmhouse lot and the barn
// (x0, z0, x1, z1), the ground (`base` the yard's level, `lowest` the
// foundations'), the barn's paint, and its silo and grain bins as
// (x, z, radius, height to the top).
struct Farmstead {
    glm::vec4 home{0.0f}, barn{0.0f};
    float base = 0.0f, lowest = 0.0f;
    glm::vec3 red{0.55f, 0.16f, 0.12f};
    uint64_t seed = 0;
    std::vector<glm::vec4> towers;
};
bool farmsteadFor(const World& world, const BlockPlan& block, Farmstead& out);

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

} // namespace sandbox
