#pragma once
// The State of Kaskaw is one big island. This is its ground: the coast and
// the sea around it, Lake Kaskaw (an inland sea that reaches the ocean
// through the Kaskaw Narrows), the rivers, rolling farmland, and the
// Ironback Mountains along the west side.
//
// Heights are worked out once for the whole island on an 8 m grid when the
// world is made (a few hundred milliseconds on several threads), then read
// from anywhere with heightAt(), which is cheap and thread-safe.

#include "IslandShape.h"

#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec4.hpp>
#include <string>
#include <functional>
#include <memory>
#include <vector>

namespace sandbox {

namespace states {
class StateGround;
}

// Sea level (Lake Kaskaw, the rivers and the ocean): just below the city's streets.
constexpr float kWaterLevel = -1.0f;

struct RiverInfo {
    float distance = 1e9f;   // to the river's centre line (metres)
    float halfWidth = 0.0f;  // the channel's half width there
    glm::vec2 direction{1, 0};
    bool walled = false;     // in the city: concrete walls instead of natural banks
};

class Island {
public:
    struct FlatArea {
        glm::vec2 min, max; // a rectangle kept flat at street level (a town or city)
        float margin;       // over how many metres the hills ease back in
        bool isleOnly = false; // an island town: levels that island's own ground, nothing else
        // A state's city (> 0): only the low ground is brought to street level, at most this many
        // metres; the bluffs above it keep their shape, a little lower near the city.
        float lowOnly = 0.0f;
        // A town (radius > 0): a round, ragged patch round `centre` instead of
        // the rectangle, so its edge never reads as a cut in the hills.
        glm::vec2 centre{0.0f};
        float radius = 0.0f;
        // A mountain town: the valley it sits in, from its head up in the
        // range, through the centre, out to its mouth in the low country. The
        // floor rises to `valleyRise` metres at the head; the mountains fall
        // to it in concave slopes on either side.
        std::vector<glm::vec2> valley;
        float valleyRise = 80.0f;
        // A valley town is long and narrow, strung along its floor: `along`
        // (unit) is its long axis, `across` how wide it is over how long (< 1).
        glm::vec2 along{1.0f, 0.0f};
        float across = 1.0f;
    };

    // `origin` is the world's low corner, `size` its width (metres).
    Island(uint64_t seed, glm::vec2 origin, float size, std::vector<FlatArea> flat);

    // Inland country: no sea, lakes or mountains of its own, just `height` at every point.
    struct Inland {
        explicit Inland(std::function<float(glm::vec2)> h) : height(std::move(h)) {}
        std::function<float(glm::vec2)> height;
    };
    Island(uint64_t seed, glm::vec2 origin, float size, const Inland& land);
    bool inland() const { return m_inland; }
    // One of the states beside Kaskaw (states/StateGround.h): its own coast,
    // rivers and terrain, in its own local metres.
    // (The tag keeps `Island(seed, origin, size, {})` meaning no flat areas.)
    struct OfState {};
    // `bakeGround` false: only the coast's shape (mainlandDistance), for the map's light outline.
    // `flat`: its towns (round FlatAreas): the hills above street level ease down round them.
    Island(OfState, uint64_t seed, glm::vec2 origin, float size, std::shared_ptr<const states::StateGround> ground,
           std::vector<FlatArea> flat, bool bakeGround = true);
    const states::StateGround* ground() const { return m_ground.get(); }

    // Ground height (metres; street level is 0, water is at kWaterLevel).
    float heightAt(glm::vec2 p) const;
    // The slope there, as the ground's normal.
    glm::vec2 slopeAt(glm::vec2 p) const;
    // Signed distance to the nearest shore (positive on land, negative in the water).
    float shoreDistance(glm::vec2 p) const;
    // In Lake Kaskaw's water (not on one of its islands).
    bool inLake(glm::vec2 p) const;

    // The islands off the coasts and in the lake (IslandShape.h).
    const std::vector<IsleSpec>& isles() const;
    // Which island this point is on (its index in isles()), or -1: the
    // mainland or the water. `margin` metres of its shore count too.
    int isleAt(glm::vec2 p, float margin = 0.0f) const;
    // How tall a sea cliff or bluff stands on the ocean coast here (0: none),
    // and how rocky that shore is (0 sand .. 1 rock).
    float cliffHeight(glm::vec2 p, float* rocky = nullptr) const;
    // Signed distance to the mainland's ocean coast alone (no islands, no
    // lake): positive inside the mainland's outline.
    float mainlandDistance(glm::vec2 p) const;
    // Dunes off the shore (states::StateGround::dune; none on Kaskaw): 0 none, ~0.35 held by
    // pine and grass, toward 1 open blowing sand.
    float dune(glm::vec2 p) const;
    RiverInfo river(glm::vec2 p) const;
    // 0 in the lowlands, 1 high in the mountains (for rock and snow).
    float mountainAmount(glm::vec2 p) const;
    // How much of the salt marsh behind the Outer Blanks is here (0..1): the
    // mainland's low shore with its tidal creeks (cordgrass country).
    float saltMarsh(glm::vec2 p) const;

    // Rivers as world-space polylines (for bridges and walls).
    struct River {
        std::vector<glm::vec2> points;
        float halfWidth;
        bool walled;
    };
    const std::vector<River>& rivers() const { return m_rivers; }

    // Mountain lakes (tarns) sitting in hollows of the Ironbacks, each at its
    // own level above the sea, and the streams that run out of them down
    // toward the lowlands. Their water is drawn by buildWaterPlane.
    struct Tarn {
        glm::vec2 centre{0.0f};
        float radius = 80.0f;  // metres
        float level = 0.0f;    // water surface height
        std::string name;
    };
    struct Stream {
        std::vector<glm::vec2> points; // from the lake's outlet downhill
        std::vector<float> levels;     // water surface at each point
        float halfWidth = 3.0f;
        glm::vec2 min{0.0f}, max{0.0f}; // bounding box (with the banks)
    };
    const std::vector<Tarn>& tarns() const { return m_tarns; }
    const std::vector<Stream>& streams() const { return m_streams; }
    // Is there lake or stream water above the ground here? Then its surface height.
    bool inlandWater(glm::vec2 p, float* level = nullptr) const;

    // The height grid's spacing (metres).
    static constexpr float kCell = 8.0f;
    glm::vec2 origin() const { return m_origin; }
    float size() const { return m_size; }

    // Reshapes the ground (cuts and embankments for roads): every height
    // grid point inside lo..hi becomes f(point, its height). Call before
    // anything reads the ground from other threads.
    void reshape(glm::vec2 lo, glm::vec2 hi, const std::function<float(glm::vec2, float)>& f);

    // The height function itself (slow: use heightAt).
    float computeHeight(glm::vec2 p) const;

private:
    float coastDistance(glm::vec2 p) const; // positive inside the island's outline (islands too)
    struct IsleField {
        int index = -1;
        float d = -1e9f;       // signed distance to its shore (+ on the island)
        float lateral = 0.0f;  // across the spine, + toward its seaward side
        float halfWidth = 0.0f;
    };
    IsleField isleField(glm::vec2 p) const;         // the nearest island's
    IsleField isleFieldOf(int index, glm::vec2 p) const;
    float isleHeight(const IsleField& f, glm::vec2 p) const;
    void bakeShape();
    float lakeDistance(glm::vec2 p) const;  // positive outside the lake
    float flatness(glm::vec2 p) const;
    float easeToStreet(glm::vec2 p, float h) const; // a state's ground brought down round its towns and city
    float flatAmount(const FlatArea& a, glm::vec2 p) const;
    // The town valleys: their pull on the ground here (0..1) and the floor's height.
    struct Valley {
        std::vector<glm::vec2> path; // head -> mouth, densified
        std::vector<float> s;        // distance along it
        float townS = 0.0f, length = 0.0f, radius = 0.0f, rise = 0.0f;
        glm::vec2 lo{0.0f}, hi{0.0f};
    };
    float valleyPull(glm::vec2 p, float* floor) const;
    float ridgeAmount(glm::vec2 p) const; // the range before the valleys
    std::vector<Valley> m_valleys;
    // How much an island town levels the island's ground here (0..1).
    float isleFlatness(glm::vec2 p) const;      // 1 = keep flat (towns), 0 = hills allowed
    float baseHeight(glm::vec2 p) const;
    float saltMarshWeight(const IsleField& isle, bool oceanSide, float ocean, float flat) const;    // the land before lakes and streams are cut
    float carveTarns(glm::vec2 p, float h) const;
    float carveStreams(glm::vec2 p, float h) const;
    void placeTarns();
    void runStreams();

    void bakeHeights(const std::function<float(glm::vec2)>& height);
    bool m_inland = false;
    std::shared_ptr<const states::StateGround> m_ground; // a neighbour state's (else Kaskaw's own shape)
    uint64_t m_seed;
    glm::vec2 m_origin;
    float m_size;
    std::vector<FlatArea> m_flat;
    std::vector<River> m_rivers;
    std::vector<glm::vec2> m_lake;      // polygon, world metres
    std::vector<glm::vec2> m_peninsula; // museum campus: land reaching into the lake
    std::vector<glm::vec2> m_ridge;     // the mountains' spine
    // The mainland's outline as a signed-distance grid (no noise) and, per
    // cell, the island nearest it (-1: none within reach).
    static constexpr float kShapeCell = 24.0f;
    int m_shapeN = 0;
    std::vector<float> m_landSdf;
    std::vector<int16_t> m_isleId;
    std::vector<glm::vec4> m_isleBoxes; // each island's reach: min x, min y, max x, max y
    std::vector<Tarn> m_tarns;
    std::vector<Stream> m_streams;
    int m_n = 0;                        // grid points per side
    std::vector<float> m_heights;
};

} // namespace sandbox
