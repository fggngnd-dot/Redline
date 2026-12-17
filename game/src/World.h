#pragma once
// The world's layout: counties, cities and towns, and what stands on every
// block. This is pure data (no geometry) so the game can ask questions like
// "which county am I in?" or "where is the nearest shop?" without building
// any meshes. WorldMeshes.cpp turns it into geometry, chunk by chunk.

#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <string>
#include <vector>

namespace sandbox {

struct WorldSettings {
    uint64_t seed = 1987;
    int chunksPerSide = 56;    // 56 chunks x 156 m = 8.7 km per side, about 76 km²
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

enum class BlockKind { Urban, Park, Rural };

// Businesses you can walk into. More kinds (and homes) come later.
enum class ShopKind { None, CornerStore, Diner, Clothing };

// One building plot inside a city block.
struct Lot {
    float x0, z0, x1, z1;  // footprint (world metres)
    uint64_t seed;         // its own random stream
    ShopKind shop = ShopKind::None;
    int facing = 0;        // which side the shop door is on: 0 -Z, 1 +Z, 2 -X, 3 +X
    bool house = false;    // small suburban home with a pitched roof
};

struct BlockPlan {
    int bx = 0, bz = 0;
    BlockKind kind = BlockKind::Rural;
    float density = 0.0f;  // 0 countryside .. 1 downtown
    float x0, z0, x1, z1;  // the block inside its roads (world metres)
    uint64_t seed = 0;
    std::vector<Lot> lots;
};

class World {
public:
    explicit World(const WorldSettings& settings);

    const WorldSettings& settings() const { return m_s; }
    float roadWidth() const { return m_s.laneWidth * 4.0f; }
    float pitch() const { return m_s.blockSize + roadWidth(); }   // block + one road
    float chunkSize() const { return pitch() * float(m_s.blocksPerChunk); }
    int blocksPerSide() const { return m_s.chunksPerSide * m_s.blocksPerChunk; }
    glm::vec2 origin() const { return m_origin; }                 // world corner (min X/Z)
    float sizeMetres() const { return chunkSize() * float(m_s.chunksPerSide); }

    // 0 = open country, 1 = the heart of the big city.
    float density(glm::vec2 p) const;
    bool isUrban(int bx, int bz) const;
    // Does the road strip on the low side of this block line exist?
    bool roadAlongX(int bx, int lineZ) const; // runs along X at line z=lineZ, next to block column bx
    bool roadAlongZ(int lineX, int bz) const;
    bool intersection(int lineX, int lineZ) const;

    BlockPlan planBlock(int bx, int bz) const;

    const std::vector<County>& counties() const { return m_counties; }
    const std::vector<Settlement>& settlements() const { return m_settlements; }
    int countyAt(glm::vec2 p) const;
    // The settlement you're in, or nullptr out in the country.
    const Settlement* settlementAt(glm::vec2 p) const;

    // A good place to start: on the pavement outside a shop near the city centre.
    void findSpawn(glm::vec3& position, glm::vec3& lookAt) const;

private:
    WorldSettings m_s;
    glm::vec2 m_origin{0.0f};
    std::vector<County> m_counties;
    std::vector<Settlement> m_settlements;
};

} // namespace sandbox
