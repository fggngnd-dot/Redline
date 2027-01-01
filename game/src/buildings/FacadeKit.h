#pragma once
// Shy Town's facade kit: every part of an ordinary building's face, modelled in Blender
// (tools/buildings/make_facade_kit.py, committed as assets/buildings/facade_kit.rfk) and only
// placed, stretched and painted here. No wall, window, storefront or roof part is drawn by the
// game's own code when the kit is in use (vvslov's rule, 2027-01-01: no assets made in game code).
//
// The kit holds:
//  - trim (the 12-22 B4 pieces): pressed-metal and stone cornices, coping, belt courses, lug sills,
//    segmental brick arches, keystone lintels, eared window caps, a steel fire escape;
//  - wall modules (round 1 of the buildings rebuild): one bay of wall with its window (double-hung
//    with arch / triple arch / lintel / cap / soldier course heads, some with a window air
//    conditioner, the Chicago window, industrial steel sash), ground-floor bays, a walk-up's street
//    door, storefront piers, display bays and a recessed entry, plain wall bands, a corbelled frieze,
//    the parapet;
//  - the roof: membrane deck, packaged rooftop units, condensers, exhaust fans, vent stacks,
//    goosenecks, hatches, chimneys, satellite dishes, skylights, the stair bulkhead, a timber water
//    tank on its stand; downspouts.
//
// A piece carries shape, light and what it's made of (normals, a ray-traced occlusion term, a part:
// stone trim, wall, iron, frame paint, dark, galvanised metal, wood, glass). It's painted with the
// building's own textures and colours, so it always matches its wall. Glass is drawn with the room
// shader (Material::Window), each pane with its own uv 0..1.
//
// Piece coordinates: x along the wall (to the right seen from outside), y up, z out of the wall face.

#include <redline/MeshBuilder.h>

#include <cstdint>
#include <string>
#include <vector>
#include <glm/glm.hpp>

namespace sandbox::buildings {

enum class KitPiece : int {
    CorniceMetal,     // a 1 m repeat; roof line at y = 0, from -0.95 to +0.24
    CorniceMetalEnd,  // the console at each end of a metal cornice
    CorniceStone,     // a 1 m repeat; roof line at y = 0, from -1.05 to +0.24
    Coping,           // parapet coping, a 1 m stone; sits on the parapet (y = 0), z -0.38 .. 0.07
    Belt,             // belt course, a 1 m repeat centred on y = 0
    Sill,             // lug sill: y = 0 the bottom of the opening
    Arch2_10,
    Arch2_13,
    Arch2_18,
    Arch2_24,
    Arch3_18,
    Arch3_24,
    LintelKeystone,
    WindowCap,
    FireLanding,      // fire escape landing, x 0 .. 4.6, y = 0 its floor
    FireStairRight,   // a flight up one floor (3.4 m) from the landing, climbing to +x / -x
    FireStairLeft,
    FireLadder,
    // Wall modules: centred on x, y = 0 the floor line, as tall as their floor (3.4 m, ground 4.2 m).
    BayArch,          // 3.0 m bay, 1-over-1 double-hung under a two-ring brick arch
    BayArch3,         // 2-over-2 with horns under a three-ring arch (older fronts)
    BayLintel,        // 1-over-1 under a stone lintel with a keystone
    BayCap,           // tall 1-over-1 under an eared stone cap (greystones)
    BaySoldier,       // 1-over-1 under a soldier course on a steel lintel (later brick)
    BayArchAc,        // BayArch with a window air conditioner
    BaySoldierAc,
    BayChicago,       // 4.2 m bay: the Chicago window
    BaySteel,         // 3.4 m bay: industrial steel sash with a hopper vent
    GroundWindow,     // 4.2 m tall: a raised ground-floor window under a lintel
    GroundEntry,      // 3.0 m: the walk-up's street door, steps and surround
    ShopDisplay,      // 2.4 m storefront bay: bulkhead, plate glass, prism transom, sign band, cornice
    ShopPier,         // 0.5 m cast-iron pilaster between fronts
    ShopEntry,        // 1.8 m recessed entry with its door
    WallFloor,        // plain wall, 3.0 x 3.4
    WallGround,       // plain wall, 3.0 x 4.2
    Frieze,           // 0.6 m band under the cornice with a corbel table
    FriezePlain,
    Parapet,          // 0.9 m parapet, both faces and the roof's flashing
    RoofDeck,         // 10 x 10 m membrane, stretched on x and z
    RoofUnit,         // packaged rooftop unit on its curb, 2.6 x 1.4 m
    Condenser,
    ExhaustFan,
    VentStack,
    Gooseneck,
    RoofHatch,
    Chimney,
    SatDish,
    Skylight,
    StairBulkhead,    // 3.6 x 3.2 m, its door facing +z
    WaterTank,        // 4 m timber tank on a 3.2 m stand
    Downspout,        // stretched to the wall's height: leader head at the top, shoe at the bottom
    // Round 2 (2027-01-01).
    ShopShutter,      // a closed shop: roll-down shutter between guide channels, coil box, fascia over it
    ShopAwning,       // striped canvas awning on its iron frame, hung from the head of the shop front (y = 3.1)
    Plinth,           // the base course at the sidewalk, a 1 m repeat, 0.5 m tall
    Quoin,            // a floor of corner stones at a wall's right-hand end (x = 0), turning back into -z
    WallGroundRustic, // a ground-floor band in banded rustication (the wall's own texture)
    Garage,           // a 4.4 m ground-floor module: a 3.2 x 2.9 m sectional garage door, guards, bollards
    Loading,          // a 5.6 m module: a 4.2 x 3.7 m roll-up loading door, dock seals, bumpers, canopy
    Count
};

// How a piece is painted: texture set (-1 none) and colour for each part.
struct KitPaint {
    int trimTexture = -1;
    glm::vec3 trim{1.0f};
    int brickTexture = -1;          // the wall ("brick" in the B4 pieces; stone or plaster walls too)
    glm::vec3 brick{0.45f, 0.22f, 0.16f};
    int ironTexture = -1;
    glm::vec3 iron{0.07f, 0.07f, 0.075f};
    glm::vec3 frame{0.9f};          // window and door joinery paint
    glm::vec3 dark{0.09f, 0.09f, 0.1f};
    int metalTexture = -1;          // galvanised sheet, rooftop units
    glm::vec3 metal{0.72f, 0.73f, 0.74f};
    int woodTexture = -1;
    glm::vec3 wood{0.5f, 0.42f, 0.34f};
    glm::vec3 canvas{0.45f, 0.08f, 0.06f};   // awning stripes (no texture)
    glm::vec3 canvas2{0.88f, 0.86f, 0.8f};
    glm::vec3 signBoard{0.06f, 0.08f, 0.07f}; // the shop's fascia board
    glm::vec3 letters{0.85f, 0.7f, 0.35f};    // channel letters (Material::Sign: lit after dark)
    glm::vec3 safety{0.85f, 0.68f, 0.1f};     // bollards, jamb guards
    float room = 0.0f;              // the room code behind the glass (buildings::roomCode, + 8 for a real room)
    float roomGlow = 1.0f;          // how bright that room is through the glass (shop windows sit lower)
    bool glass = true;              // false: no glass written (the collision mesh)
};

// Is the kit loaded (assets/buildings/facade_kit.rfk)? Loads it the first time it's asked, from any
// thread. Without it the city keeps its old procedural faces.
bool facadeKitReady();
// The kit is in use for whole building faces (ready, and not turned off with REDLINE_FACADE_KIT=0).
bool facadeKitOn();

// The piece's own width / height, as modelled (metres).
float kitWidth(KitPiece piece);
float kitHeight(KitPiece piece);

// Adds one piece. `origin` is the piece's (0, 0, 0) in the world, `right` and `out` its x and z
// axes (y is up). width > 0 fits it to that width: the ends (ears, consoles) and the middle (an
// opening and its trim) keep their size, the rest stretches. height > 0 does the same up the piece
// (its top and bottom caps keep their size); depth > 0 scales it along `out`.
// Vertices with x past [xMin, xMax] are pulled back to it, minus/plus their z: a mitre.
struct KitMitre {
    float xMin = -1e9f, xMax = 1e9f;
};
void placeKit(redline::MeshBuilder& mb, KitPiece piece, const glm::vec3& origin, const glm::vec3& right,
              const glm::vec3& out, float width, const KitPaint& paint, const KitMitre& mitre = {}, float height = 0.0f,
              float depth = 0.0f);

// A run of a repeating piece (cornice, coping, belt, wall modules) along a wall from x = 0 to
// `length`, its repeats stretched to fit whole; with `mitreEnds` it reaches past both ends and is
// mitred at 45 degrees there. `missing` (0..1) leaves that share of the repeats out.
void kitRun(redline::MeshBuilder& mb, KitPiece piece, const glm::vec3& origin, const glm::vec3& right,
            const glm::vec3& out, float length, const KitPaint& paint, bool mitreEnds, float missing = 0.0f,
            uint64_t gapSeed = 0, float height = 0.0f);

KitPiece archFor(float width, int rings);

// Channel letters (Blender, from the sign font: tools/buildings/make_facade_kit.py): `text` set along a
// fascia centred at `centre` (on the board's face), capital letters `height` tall, squeezed to `maxWidth`.
// Letters the kit doesn't have are left out (a space is a gap). Returns false if the kit has none.
bool kitLetters(redline::MeshBuilder& mb, const char* text, const glm::vec3& centre, const glm::vec3& right,
                const glm::vec3& out, float height, float maxWidth, const KitPaint& paint);

// While on (this thread), placeKit writes only the pieces' window panes, in place (no shared copies) and kitLetters
// nothing: for windowPanes, which builds a building only to keep its panes.
void setKitPanesOnly(bool on);

// Shared copies (round 2 of the rebuild). Baking every piece into the chunk meshes made a near chunk
// ten times slower to build and five times bigger. With placements recorded, placeKit keeps one
// copy of each fitted, painted piece (a "variant": the piece at one width, height and depth, in one
// paint, facing one way) and notes only where it goes; KitField draws the copies.
//
// A variant's vertices are world-oriented, relative to its origin, with its wall textures' uv worked
// out the way the chunks do (MeshBuilder::planarUV) but from that origin: the shader adds the
// origin's own planarUV back (MeshInstance flag kKitUvFlag), so bricks run on across pieces.
struct KitPlacement {
    uint32_t variant = 0;
    glm::vec3 position{0.0f};
    float roomSeed = 0.0f; // the fraction of its glass's room code (buildings::roomCode), 0 = none
    float roomGlow = 1.0f; // KitPaint::roomGlow
};
constexpr float kKitUvFlag = 4194304.0f; // MeshInstance::params.w: uv += planarUV(instance origin)

enum class KitMode : uint8_t {
    Bake,   // write the piece into the MeshBuilder (collision, interiors' window panes, tests)
    Record, // keep a shared variant and note a KitPlacement in the sink
};
// This thread's mode (Bake until set). The sink must live while Record is on.
void setKitRecord(std::vector<KitPlacement>* sink);
// Draw calls (PR 434's perf check, 2027-01-01): every variant seen is one draw, and most variants (a building's own
// paint and sizes) are used only a few times. With a chunk builder set, placements into that builder are noted, and
// finishKitChunk writes those whose variant the chunk uses fewer than kKitMinCopies times in place into it (like
// round 1) and drops them from the list; the common ones (the runs of one window down a street) stay shared copies.
constexpr int kKitMinCopies = 12;
void setKitChunkBuilder(redline::MeshBuilder* chunk);
void finishKitChunk(std::vector<KitPlacement>& placements);
std::vector<KitPlacement>* kitRecordSink();

// The variants so far (only ever added to). Safe from any thread; the data of one stays put.
size_t kitVariantCount();
// Null past the end. The data is released once the GPU copy is made (releaseKitVariantData).
const redline::MeshData* kitVariantData(uint32_t id);
void releaseKitVariantData(uint32_t id);
struct KitVariantStats {
    size_t variants = 0, triangles = 0, bytes = 0;
    std::string byPiece; // "name count, ..." (for REDLINE_KIT_LOG)
};
KitVariantStats kitVariantStats();

// Triangles in a piece (for budgets and tests).
size_t kitTriangles(KitPiece piece);

} // namespace sandbox::buildings
