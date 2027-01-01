#pragma once
// The world's layout: the island of Kaskaw, its counties, Shy Town and the
// smaller towns, and what stands on every block. This is pure data (no
// geometry) so the game can ask questions like "which county am I in?" or
// "is this road a bridge?" without building any meshes. WorldMeshes.cpp
// turns it into geometry, chunk by chunk.
//
// Everything is laid on one street grid: square blocks with a road along
// each side. Shy Town's streets, river, lakefront and landmarks come from
// the map draft (ShyTown.h); the land and water from Island.h.

#include "Island.h"
#include "ShyTown.h"
#include "places/PlaceCatalog.h"
#include "springfield/Changes.h"

#include <atomic>
#include <cmath>
#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace sandbox {

namespace airport {
class Airport;
}
namespace coast {
class Coast;
}
namespace roads {
class RoadNetwork;
}
namespace springfield {
class Map;
}

// Which map the world is: the crime game's island, or the time travel game's town (springfield/Springfield.h).
enum class Town : uint8_t { ShyTown, Springfield };

struct WorldSettings {
    static WorldSettings springfield(uint64_t seed, int year, const springfield::Changes& changed = {}); // its own size of block and map
    // Tells apart worlds that caches keep things for: the map, the seed, the year and what was changed.
    std::pair<uint64_t, int> key() const { return {seed ^ changed.mark(), year + int(town) * 100000}; }

    uint64_t seed = 1987;
    Town town = Town::ShyTown;
    int year = 0;              // 0 = today. An earlier year leaves out what wasn't built yet (time travel)
    springfield::Changes changed; // Springfield: what the player did to it in earlier years
    int chunksPerSide = 128;   // 128 chunks x 156 m = 20 km per side: the island and the sea around it
    int blocksPerChunk = 2;    // city blocks along each side of a streaming chunk
    float blockSize = 64.0f;   // metres, kerb to kerb
    float laneWidth = 3.5f;    // two lanes each way per road
    float sidewalkWidth = 4.0f;
    float kerbHeight = 0.18f;
    int arterialEvery = 8;     // a long road through the countryside every N blocks
};

struct County {
    std::string name;
    glm::vec2 seat; // its main town or city
};

struct Settlement {
    std::string name;
    glm::vec2 centre;
    float radius = 0.0f;  // metres
    float peak = 0.0f;    // 1 = big-city downtown, ~0.5 = small-town main street
    bool isCity = false;
    int county = 0;
};

enum class BlockKind {
    Urban,    // buildings
    Park,     // a city park: lawn, paths, trees
    Rural,    // fields and woods on the hills
    Shore,    // lakefront park and beach (Shy Town)
    River,    // the river and its banks
    Water,    // lake or sea
    Landmark, // built by its own code (Landmarks.cpp)
    Corridor, // cleared for an expressway or highway (roads/): grass verges under the road
};

enum class RoadKind : uint8_t {
    None,    // no road: grass, beach or water
    Street,  // a city or town street, flat at street level, with kerbs and parking
    Country, // a two-lane road draped over the hills
    Bridge,  // a deck over a river (or an inlet)
};

// Businesses you can walk into. More kinds (and homes) come later.
enum class ShopKind { None, CornerStore, Diner, Clothing };

// One building plot inside a city block.
// The kinds of house Springfield built (springfield/Houses.h); None: the engine's own houses.
enum class Home : uint8_t { None, TPlan, Foursquare, Bungalow, SlabRock, Minimal, Ranch, Suburban };
// The buildings round Springfield's square that are drawn as they really are (springfield/Square.h).
enum class Front : uint8_t { None, Heers, HeersAnnex, BakerBlock, Landers, Nathan, StateSavings, QueenCity, Electric, Reps, Holland, Dixie, Weaver,
                             WalkOver, LeviWolfe, Newberry, Woolworth, ShirtShop, Modern };

struct Lot {
    float x0, z0, x1, z1;  // footprint (world metres)
    uint64_t seed;         // its own random stream
    ShopKind shop = ShopKind::None;
    int facing = 0;        // which side the shop door is on: 0 -Z, 1 +Z, 2 -X, 3 +X
    bool house = false;    // small suburban home with a pitched roof
    PlaceId place = PlaceId::None; // a hand-built place (places/): its own building and interior
    bool utility = false;  // a power substation's yard (power/) or a gas station (fuel/): no building, the game draws it
    bool fuel = false;     // a gas station's forecourt (fuel/Forecourt.h)
    bool lowRise = false;  // an island town's main-street shop: two or three storeys at most
    int maxFloors = 0;     // the year's limit on its height (0 = none)
    bool masonry = false;  // before glass curtain walls
    Home home = Home::None; // Springfield's houses
    int16_t built = 0, year = 0; // the year it was built, and the year it is now (0 = today)
    bool garageInside = false; // in the front of the house
    bool driveRight = false;   // its drive is on the right, seen from the street
    Front front = Front::None; // one of the square's own buildings
    bool springfield = false;  // in Springfield (its own shops of the year)
    uint8_t open = 0;          // sides on the square, besides those on the block's edge (bit = as facing)
    springfield::BootShop bootShop = springfield::BootShop::AsBuilt; // Front::WalkOver: what became of it
};

// A detached garage in a back yard, at the end of its drive.
struct Shed {
    float x0, z0, x1, z1;
    int facing = 0; // its door: as Lot::facing
    uint64_t seed = 0;
    Home home = Home::None; // its house's kind
};

// The plot a hand-built place stands on: a rectangle of whole lots along
// one side of a block, with its front (and door) to the street.
struct PlaceSite {
    PlaceId id = PlaceId::None;
    int bx = 0, bz = 0;          // the block
    int i0 = 0, i1 = 0, j0 = 0, j1 = 0; // the block's lot cells it covers (inclusive)
    int facing = 0;              // which side faces the street: 0 -Z, 1 +Z, 2 -X, 3 +X
    float x0 = 0, z0 = 0, x1 = 0, z1 = 0; // footprint (world metres)
    bool valid() const { return id != PlaceId::None; }
};

// Where a power substation's fenced yard stands (power/Substations.h, in the
// same order). In Shy Town it takes a plot in a block; in the counties it's
// on open ground.
struct UtilitySite {
    std::string name;
    glm::vec2 want{0.0f};   // where the map draft puts it
    glm::vec2 centre{0.0f}; // the yard's middle
    float yaw = 0.0f;       // its gate faces this way (0 = +Z, the same as people's yaw)
    bool urban = false;
    PlaceSite plot;         // urban: the block's lots it took
};

// A gas station: its forecourt, pumps and kiosk on a corner-ish plot
// (fuel/Forecourt.h). From the map draft's "Gas station" places in Shy Town.
struct FuelSite {
    std::string name;
    glm::vec2 want{0.0f};   // where the map draft puts it
    PlaceSite plot;         // the block's lots it took
    glm::vec2 centre{0.0f}; // the forecourt's middle
    glm::vec2 half{0.0f};   // half size in its own frame (x along the street, y back from it)
    float yaw = 0.0f;       // the street side faces this way (0 = +Z, as people's yaw)
};

// A school the city shut (schools/ShutSchools.h): grade and high schools stand empty, boarded and
// chained, since the school money went missing and the families left. The children's museum too.
enum class ShutKind : uint8_t { HighSchool, Museum };
struct SchoolSite {
    std::string name;
    ShutKind kind = ShutKind::HighSchool;
    bool main = false;      // the biggest, most detailed one (Steinhaus High): the empty lot and the dumped bus are here
    glm::vec2 want{0.0f};   // where the map draft puts it
    PlaceSite plot;         // the block's lots it took
    glm::vec2 centre{0.0f}; // the grounds' middle
    glm::vec2 half{0.0f};   // half size in its own frame (x along the street, y back from it; +y is the street side)
    float yaw = 0.0f;       // the street side faces this way (0 = +Z, as people's yaw)
};

// A scrapyard or junkyard (schools/ShutSchools.h draws them): stacks of crushed cars, wrecks, the
// city's old school buses rusting in rows.
struct ScrapSite {
    std::string name;
    glm::vec2 want{0.0f};
    PlaceSite plot;
    glm::vec2 centre{0.0f};
    glm::vec2 half{0.0f};
    float yaw = 0.0f;
};

// The island towns with a look of their own (coast/CoastHouses.h).
enum class CoastTown : uint8_t { None, Deadbolt, KittySquawk, DamFine };

struct BlockPlan {
    int bx = 0, bz = 0;
    BlockKind kind = BlockKind::Rural;
    DistrictKind style = DistrictKind::Neighbour; // what the buildings are like
    int district = -1;     // index into shytown::districts(), -1 outside Shy Town
    float density = 0.0f;  // 0 countryside .. 1 downtown
    float x0, z0, x1, z1;  // the block inside its roads (world metres)
    uint64_t seed = 0;
    std::vector<Lot> lots;
    // Empty plots (no building): an old foundation, gravel and rubble gone
    // over to weeds, sumac and tree of heaven (trees/CityGreen.h). Not in
    // `lots`, so nothing else builds, staffs or breaks anything there.
    std::vector<Lot> vacant;
    LandmarkId landmark = LandmarkId::None;
    CoastTown coastTown = CoastTown::None; // an island town: its own houses
    // Springfield's blocks: car parks (x0, z0, x1, z1), house drives and yards, and yard trees (x, z).
    std::vector<glm::vec4> parking, drives, yards;
    std::vector<glm::vec2> yardTrees;
    std::vector<Shed> sheds;
    glm::vec4 plaza{0.0f}; // this block's corner of the square, paved (x0, z0, x1, z1)
};

// Where a landmark stands: the blocks it covers (inclusive) and the ground they make up.
struct LandmarkPlacement {
    LandmarkId id = LandmarkId::None;
    std::string name;
    int bx0 = 0, bz0 = 0, bx1 = 0, bz1 = 0; // blocks it covers
    glm::vec2 min{0.0f}, max{0.0f};         // its ground, roads between its blocks included
    glm::vec2 centre{0.0f};                 // where the map draft puts it
    int anchorX = 0, anchorZ = 0;           // the block whose chunk builds it
};

// A crater blown in the ground (destruction/Craters.h has the sizes and the
// carving). Kept by World so the mesh and collision workers cut it in.
struct GroundCrater {
    glm::vec2 centre{0.0f};
    float radius = 0.0f;   // to the rim crest
    float depth = 0.0f;    // below the ground it was blown in
    float surfaceY = 0.0f; // that ground's height
    uint32_t seed = 0;
    bool soil = false;     // natural ground (else pavement over a base)
    enum class Stage : uint8_t { Open = 0, Coned = 1, Plated = 2, Patched = 3 } stage = Stage::Open;
    float hours = 0.0f;    // game hours since it was blown
    float scorch = 1.0f;   // 1 fresh soot .. 0 weathered
};

// A window bay blown out of a building that stays standing (destruction/
// Facades.h): the hole, the gutted room behind it, then the boards. Kept by
// World so the mesh and collision workers cut it in.
struct FacadeWound {
    uint64_t lot = 0;             // the lot's seed
    int pane = 0;                 // which bay (its window pane's index)
    glm::vec3 centre{0.0f};       // on the wall's face, halfway up the bay
    glm::vec3 right{1, 0, 0}, normal{0, 0, 1};
    float halfWidth = 1.0f, y0 = 0.0f, y1 = 3.0f, storey = 3.4f, depth = 5.0f;
    uint32_t seed = 0;
    bool glass = false, shop = false;
    bool slab = false;            // the floor above blown through too
    glm::vec3 wallTint{1.0f};     // the facade's material (broken edges, rubble)
    int wallLayer = -1;
    enum class Stage : uint8_t { Open = 0, Boarded = 1 } stage = Stage::Open;
    float hours = 0.0f;           // game hours since
    float scorch = 1.0f;          // soot (1 fresh)
};

class World {
public:
    explicit World(const WorldSettings& settings);
    ~World();
    World(const World&) = delete;
    World& operator=(const World&) = delete;

    const WorldSettings& settings() const { return m_s; }
    float roadWidth() const { return m_s.laneWidth * 4.0f; }
    float pitch() const { return m_s.blockSize + roadWidth(); }   // block + one road
    float chunkSize() const { return pitch() * float(m_s.blocksPerChunk); }
    int blocksPerSide() const { return m_s.chunksPerSide * m_s.blocksPerChunk; }
    glm::vec2 origin() const { return m_origin; }                 // world corner (min X/Z)
    float sizeMetres() const { return chunkSize() * float(m_s.chunksPerSide); }

    const Island& island() const { return *m_island; }
    float groundHeight(glm::vec2 p) const { return m_island->heightAt(p); }

    // 0 = open country, 1 = the heart of the big city.
    float density(glm::vec2 p) const;
    // Blocks with buildings or a city park on them (their roads are streets).
    bool isUrban(int bx, int bz) const;
    BlockKind blockKind(int bx, int bz) const;

    // The road strip on the low-Z side of block column bx at grid line lineZ (runs along X),
    // and the one on the low-X side of block row bz at grid line lineX (runs along Z).
    RoadKind roadX(int bx, int lineZ) const;
    RoadKind roadZ(int lineX, int bz) const;
    RoadKind intersectionKind(int lineX, int lineZ) const;
    // Street stretches closed off where an expressway trench runs (roads R2).
    int streetsClosed() const { return m_streetsClosed; }
    bool roadAlongX(int bx, int lineZ) const { return roadX(bx, lineZ) != RoadKind::None; }
    bool roadAlongZ(int lineX, int bz) const { return roadZ(lineX, bz) != RoadKind::None; }
    bool intersection(int lineX, int lineZ) const { return intersectionKind(lineX, lineZ) != RoadKind::None; }
    // Height of a bridge's deck (street level in the city).
    float bridgeDeckX(int bx, int lineZ) const;
    float bridgeDeckZ(int lineX, int bz) const;

    // The El (Shy Town Transit Authority) runs above these road strips.
    bool elX(int bx, int lineZ) const;
    bool elZ(int lineX, int bz) const;
    bool elAt(int lineX, int lineZ) const; // over this intersection

    // Spans brought down (destruction/Spans.h). Set from the main thread,
    // read by the mesh and collision workers (lock-free bytes per strip).
    //   kSpanDeckDown: a bridge's deck has fallen: roadX/roadZ say None there
    //                  (meshes, collision, roadHeight, traffic and the map see the gap).
    //   kSpanClosed:   closed to traffic (an El span lying across the street).
    //   kSpanBent0 << k: the El's k-th bent (column pair, 16 m apart) along the strip is down.
    static constexpr uint8_t kSpanDeckDown = 1, kSpanClosed = 2, kSpanBent0 = 4; // bents use bits 2..7
    static constexpr int kElBents = 4;
    uint8_t spanState(int axis, int line, int i) const;
    void setSpanState(int axis, int line, int i, uint8_t bits) const;
    bool anySpansDown() const { return m_spansDown.load(std::memory_order_relaxed) > 0; }
    void clearSpanStates() const;
    // The El's bents down along a strip (bit k = bent k), 0 if none.
    uint8_t elBentsDown(int axis, int line, int i) const { return uint8_t(spanState(axis, line, i) >> 2) & 0x0F; }
    bool closedX(int bx, int lineZ) const { return (spanState(0, lineZ, bx) & (kSpanClosed | kSpanDeckDown)) != 0; }
    bool closedZ(int lineX, int bz) const { return (spanState(1, lineX, bz) & (kSpanClosed | kSpanDeckDown)) != 0; }

    // Craters (destruction/CraterSystem): set from the main thread, read by
    // the mesh and collision workers as a snapshot.
    std::shared_ptr<const std::vector<GroundCrater>> craters() const;
    void setCraters(std::vector<GroundCrater> craters) const;
    bool anyCraters() const { return m_craterCount.load(std::memory_order_relaxed) > 0; }
    uint32_t craterVersion() const { return m_craterVersion.load(std::memory_order_relaxed); }
    // Blown-out bays (destruction/FacadeDamage), the same way.
    std::shared_ptr<const std::vector<FacadeWound>> wounds() const;
    void setWounds(std::vector<FacadeWound> wounds) const;
    bool anyWounds() const { return m_woundCount.load(std::memory_order_relaxed) > 0; }

    BlockPlan planBlock(int bx, int bz) const;

    // The expressways, tollways and highways above the grid, and the grid's
    // own street hierarchy and alleys (roads/RoadNetwork.h).
    const roads::RoadNetwork& roads() const { return *m_roads; }
    // Sea cliffs, arches, the sea cave, lighthouses and piers (coast/CoastFeatures.h).
    const coast::Coast& coast() const { return *m_coast; }
    // Kaskaw International Airport (airport/Airport.h).
    const airport::Airport& airport() const { return *m_airport; }
    // On the airport's pad (or within `margin` metres of it).
    static bool airportAt(glm::vec2 p, float margin = 60.0f);

    const std::vector<County>& counties() const { return m_counties; }
    const std::vector<Settlement>& settlements() const { return m_settlements; }
    const std::vector<LandmarkPlacement>& landmarks() const { return m_landmarks; }
    // Ground dug out below the lake's level: the expressway trenches (roads), and landmarks with
    // basements (Sentinel Tower's food hall and Skydeck museum, 10 m down). No water there: the
    // water plane has holes and the moving lake isn't drawn near one.
    bool dugBelowSea(glm::vec2 p) const;
    bool dugNear(glm::vec2 p, float radius) const;
    int countyAt(glm::vec2 p) const;
    // The settlement you're in, or nullptr out in the country.
    const Settlement* settlementAt(glm::vec2 p) const;
    // The city's district at a point, or nullptr.
    const District* districtAt(glm::vec2 p) const;
    const std::vector<District>& districts() const; // the city's (Shy Town's or Springfield's)
    // Where a spot on the Shy Town map draft is in this world. In Springfield the draft's places gather
    // round the square, at about the distances they have from The Ring.
    glm::vec2 fromDraft(glm::vec2 map) const;
    // Springfield's map, nullptr in Shy Town's world.
    const springfield::Map* springfield() const { return m_springfield.get(); }
    // The street on a grid line, by the block it runs along.
    std::string streetNameX(int lineZ, int bx) const;
    std::string streetNameZ(int lineX, int bz) const;

    // Where each hand-built place stands (indexed by PlaceId; invalid if no plot fitted).
    const PlaceSite& placeSite(PlaceId id) const { return m_sites[size_t(int(id))]; }
    const std::vector<PlaceSite>& placeSites() const { return m_sites; }
    // The power substations' yards (power/Substations.h order).
    const std::vector<UtilitySite>& utilitySites() const { return m_utility; }
    // The gas stations.
    const std::vector<FuelSite>& fuelSites() const { return m_fuel; }
    // The shut schools and the scrapyards (schools/).
    const std::vector<SchoolSite>& schoolSites() const { return m_schools; }
    const std::vector<ScrapSite>& scrapSites() const { return m_scrap; }

    // A good place to start: on the pavement outside a shop downtown.
    void findSpawn(glm::vec3& position, glm::vec3& lookAt) const;
    // The nearest dry land to a point (for someone who walked into the lake).
    glm::vec3 nearestDryLand(glm::vec2 p) const;

    // Block / grid line containing a world position.
    int blockX(float x) const { return int(std::floor((x - m_origin.x) / pitch())); }
    int blockZ(float z) const { return int(std::floor((z - m_origin.y) / pitch())); }
    glm::vec2 blockMin(int bx, int bz) const; // the block's corner inside its roads

private:
    struct BlockInfo {
        BlockKind kind = BlockKind::Rural;
        int8_t district = -1;
        int8_t landmark = -1; // index into m_landmarks
        float density = 0.0f;
    };
    struct Strip {
        RoadKind kind = RoadKind::None;
        bool el = false;
        float deck = 0.0f;
    };
    const BlockInfo* info(int bx, int bz) const;
    const Strip* stripX(int bx, int lineZ) const;
    const Strip* stripZ(int lineX, int bz) const;
    void foundKaskaw();
    void foundSpringfield();
    void classifyBlocks();
    void layRoads();
    void layEl();
    std::atomic<uint8_t>* spanSlot(int axis, int line, int i) const;
    float townDensity(glm::vec2 p) const;
    // How a building block is cut into lots: the cut lines along X and Z.
    CoastTown coastTownAt(glm::vec2 p) const;
    void townLots(BlockPlan& b) const; // Springfield: what each cell of the block's grid turns out as
    bool lotGrid(int bx, int bz, std::vector<float>& xs, std::vector<float>& zs, bool& houses, bool& industrial) const;
    void findPlaceSites();
    PlaceSite bestPlot(glm::vec2 want, float minWidth, float maxWidth, float minDepth, float maxDepth,
                       const std::vector<std::pair<int, int>>& used, bool allowIndustrial) const;

    WorldSettings m_s;
    std::unique_ptr<std::atomic<uint8_t>[]> m_spanX, m_spanZ; // per strip, like m_stripsX/Z (see spanState)
    mutable std::atomic<int> m_spansDown{0};                  // strips with any span state set
    mutable std::mutex m_craterMutex;
    mutable std::shared_ptr<const std::vector<GroundCrater>> m_craters;
    mutable std::atomic<int> m_craterCount{0};
    mutable std::atomic<uint32_t> m_craterVersion{0};
    mutable std::shared_ptr<const std::vector<FacadeWound>> m_wounds;
    mutable std::atomic<int> m_woundCount{0};
    glm::vec2 m_origin{0.0f};
    std::unique_ptr<springfield::Map> m_springfield;
    std::unique_ptr<Island> m_island;
    std::vector<County> m_counties;
    std::vector<Settlement> m_settlements;
    std::vector<LandmarkPlacement> m_landmarks;
    std::vector<BlockInfo> m_blocks;  // n x n
    std::vector<Strip> m_stripsX;     // (n + 1) lines x n segments
    std::vector<Strip> m_stripsZ;
    int m_streetsClosed = 0;          // street stretches closed off at a trench
    std::vector<PlaceSite> m_sites;   // one per PlaceId
    std::vector<UtilitySite> m_utility;
    std::vector<FuelSite> m_fuel;
    std::vector<SchoolSite> m_schools;
    std::vector<ScrapSite> m_scrap;
    std::unique_ptr<roads::RoadNetwork> m_roads;
    std::unique_ptr<coast::Coast> m_coast;
    std::unique_ptr<airport::Airport> m_airport;
};

} // namespace sandbox
