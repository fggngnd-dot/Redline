#pragma once
// Tokyo's ground plan (assets/city/tokyo.bin, made by tools/city/build_city.py
// from OpenStreetMap, ODbL): streets, blocks, lots, water, raised lines.
// Metres from the middle of the Ginza 4-chome crossing: +x east, +z south.
#include "../Core.h"

#include <redline/Mesh.h>
#include <redline/Textures.h>
#include <redline/WorldStreamer.h>

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace deck::tokyo {

enum class District : uint8_t { Ginza, Offices, Shimbashi, Tsukiji, Shiba, Docks, Elsewhere };

struct Lot {
    District district = District::Elsewhere;
    uint8_t kind = 0; // 0 concrete, 1 timber, 2 warehouse
    float height = 6.0f;
    std::vector<glm::vec2> points; // outside is on the right of (dz, -dx): see Wall in Buildings.cpp
    std::vector<float> street;     // width of the street the wall from each point faces, 0 = none
    glm::vec2 middle{0.0f};
    uint32_t seed = 0;
};
struct Road {
    int cls = 5; // 0 trunk, 1 primary, 2 secondary, 3 tertiary, 4 minor, 5 lane, 6 walking street
    bool oneWay = false, tram = false, bridge = false;
    float width = 6.0f;
    std::string name;
    std::vector<glm::vec2> points;
};
struct Raised {
    int kind = 0; // 0 expressway, 1 railway
    float width = 7.0f;
    std::vector<glm::vec2> points;
};
struct Edge {
    glm::vec2 a{0.0f}, b{0.0f}; // land on the left going a -> b
    uint8_t kind = 0;           // 0 kerb, 1 quay, 2 bridge side
};
// A street lamp or pole standing on the pavement.
struct Post {
    glm::vec2 at{0.0f};
    glm::vec2 toRoad{1.0f, 0.0f}; // unit
    glm::vec2 along{0.0f, 1.0f};
    uint8_t kind = 0; // 0 avenue lamp, 1 utility pole, 2 utility pole with a transformer
    int next = -1;    // the next pole along the same street (wires), index into posts
};

inline constexpr float kChunk = 128.0f;
inline constexpr float kPave = 0.15f;     // pavements stand this high
inline constexpr float kSea = -2.4f;      // still water below the streets
inline constexpr float kDeck[2] = {8.0f, 6.2f}; // raised road and railway decks

class City {
public:
    bool load(const std::string& file);
    std::vector<Lot> lots;
    std::vector<Road> roads;
    std::vector<Raised> raised;
    std::vector<Post> posts;

    struct Set { uint8_t kind; int extra; glm::vec3 at; float yaw; };   // street furniture: see Furniture.cpp
    struct Wire { glm::vec3 a, b; float radius; };
    struct Block { glm::vec2 at, half; float yaw, low, high; };         // something to bump into
    struct Cell {
        std::vector<glm::vec2> ground[3]; // triangles: asphalt, pavement, park
        std::vector<Edge> edges;
        std::vector<int> lots, posts;
        std::vector<Set> sets;
        std::vector<Wire> wires;
        std::vector<Block> blocks;
        std::vector<std::pair<int, int>> roadPieces, raisedPieces; // (line, segment)
    };
    // Knocks down whatever stands within `reach` of a spot, to build something else. Before any CityView.
    int clear(glm::vec2 at, float reach);
    int clear(const std::function<bool(const Lot&)>& goes);
    const Cell* cell(redline::ChunkCoord c) const;
    Cell* cellFor(glm::vec2 p);
    const Cell* cellFor(glm::vec2 p) const { return const_cast<City*>(this)->cellFor(p); }
    glm::ivec2 minCell{0}, maxCell{0};

    // The nearest road point: where a car or a lost pedestrian should be.
    struct Near { int road = -1, segment = 0; glm::vec2 at{0.0f}, along{1.0f, 0.0f}; float distance = 1e9f; };
    Near nearestRoad(glm::vec2 p, int maxClass = 5) const;
    // The legs under a piece of raised road or railway: off every carriageway.
    struct Pier { glm::vec2 at, x, z; }; // x across the line and z along it, each half its size
    std::vector<Pier> piers(int raised, int segment) const;
    // Does a block standing at m, reaching x and z either way, stand on a carriageway?
    bool inTheRoad(glm::vec2 m, glm::vec2 x, glm::vec2 z, float room) const;
    bool overWater(glm::vec2 p) const { return groundAt(p) < 0; }
    int groundAt(glm::vec2 p) const;   // 0 road, 1 pavement, 2 park, -1 water
    bool pavement(glm::vec2 p) const;  // paved and nothing built on it
    District districtAt(glm::vec2 p) const;

private:
    static int64_t key(int x, int z) { return (int64_t(x) << 32) ^ int64_t(uint32_t(z)); }
    void placePosts();
    std::map<int64_t, Cell> m_cells;
};

// What everything is made of: layers registered with the texture library.
struct Finishes {
    int asphalt = -1, paving = -1, granite = -1, setts = -1, grass = -1, concrete = -1, mortar = -1, stucco = -1, tile[3] = {-1, -1, -1}, boards = -1,
        kawara = -1, tin = -1, brick = -1, stone = -1;
};
void registerFinishes(redline::TextureLibrary& lib);
const Finishes& finishes();

// A chunk's mesh. lod 0: every window frame and gutter; 1: plain walls with
// windows in the shader; 2: outlines for the skyline.
redline::MeshData chunkMesh(const City& city, redline::ChunkCoord c, int lod);
redline::MeshData chunkCollision(const City& city, redline::ChunkCoord c);

} // namespace deck::tokyo
