#pragma once

// Flash floods (storm damage SD4).
//
// Water that lands faster than the drains can take it runs off and lies in the
// low places: between the kerbs first (a street holds ~18 cm before it spills
// onto the sidewalks), then in the dips, the underpasses and the sunk
// expressway trenches, which in real Chicago storms fill to the car roofs when
// the pump stations are overwhelmed or lose power (the Eisenhower in July 2023,
// the Kennedy in 2010 and 2011).
//
// A shallow-water grid of 2 m cells round the player (the "virtual pipes" model:
// Mei, Decaudin & Hu 2007, with the flux between two cells set by the water over
// the higher of their two beds, so water climbs a kerb only once it is deeper
// than the kerb, and Manning friction for asphalt and grass). Water comes from
// the rain (on the weather's clock, which runs `timeScale` times faster than the
// game's) and leaves by:
//   - storm drains in the streets: ~80 mm/h of their own area while the sewers
//     have room; full sewers (the ground's storage past ~25 mm) take less and
//     less, and surcharged ones (past ~50 mm) push water back up out of the
//     manholes (lids lift and fountains rise);
//   - pump stations in a trench (while the power is on);
//   - soaking into open ground (until it is soaked);
//   - the lake and rivers (cells under the lake's level hold it at that level).
// Flow itself runs on game time: water moves at its real speed.

#include <glm/glm.hpp>

#include <cstdint>
#include <functional>
#include <vector>

namespace sandbox::weather {

class WeatherSystem;

// What the ground is like in one cell.
enum class FloodBed : uint8_t {
    Street,  // a road between the kerbs: storm drains
    Paved,   // sidewalks, lots, plazas: runs off into the street
    Ground,  // grass, dirt, fields: soaks some up
    Trench,  // a sunk expressway: pumps
    Lake,    // the lake, a river, the harbour: holds its level
    Unknown, // not looked at yet (the ground's collision isn't there yet)
};

struct FloodGround {
    float height = 0.0f;
    FloodBed kind = FloodBed::Ground;
    float level = -1.0f; // Lake: the water's own level there (the lake's, a stream's)
    bool rough = false;  // only the terrain and the road plan (the collision isn't loaded yet): look again later
};

// A manhole pushing water up out of a surcharged sewer.
struct FloodGeyser {
    glm::vec2 at{0.0f};
    float strength = 0.0f; // 0..1 (how high it fountains)
    uint32_t key = 0;      // the manhole's own (stays with the place)
};

class FloodField {
public:
    static constexpr int kN = 192;        // cells across
    static constexpr float kCell = 2.0f;  // metres
    static constexpr float kHalf = kN * kCell * 0.5f;
    static constexpr float kShow = 0.012f; // m: thinner water is just a wet road (the road's own film)

    // The ground under a point (the caller looks at the world: collision, roads, blocks).
    std::function<FloodGround(glm::vec2)> ground;
    // Is the pump station for a trench at p running (power on)?
    std::function<bool(glm::vec2)> pumpsPowered;
    // Storm damage SD5: rivers backing up. How far (m) the water stands above its
    // usual level at a river or lake cell (an ice jam downstream, a spring freshet),
    // asked once a second for every Lake cell; and the most it rises anywhere within
    // `radius` of a point (to wake the grid where the river is up). Unset = never.
    std::function<float(glm::vec2)> lakeRise;
    std::function<float(glm::vec2, float)> lakeRiseNear;
    float riseAt(int x, int z) const { return m_rise.empty() ? 0.0f : m_rise[idx(x, z)]; }
    float maxRise() const { return m_maxRise; }
    // Screenshots and the dev menu: lay the backed-up river straight out at its
    // level over every bank it could reach (the hours a real jam takes), rather
    // than waiting for the flow to carry it there. Returns the cells it filled.
    int settleRise();

    bool enabled = true;
    // Tests and the dev menu: rain this hard here (mm/h on the weather clock); < 0 = the weather.
    float rainOverride = -1.0f;
    // Tests and the dev menu: the sewers this full (mm of ground storage); < 0 = the weather.
    float storageOverride = -1.0f;
    // When the grid first goes down in the middle of a flood: lay down the water the
    // hours of rain before would have left (off for tests that pour their own).
    bool spinUp = true;

    // Game time passes dt. focus = where the grid is kept centred (the player).
    void step(float dt, const WeatherSystem& weather, glm::vec2 focus);

    float depthAt(glm::vec2 p) const;   // m of water over the ground (0 = dry or off the grid)
    float levelAt(glm::vec2 p) const;   // the water's surface height (the ground's if dry)
    glm::vec2 flowAt(glm::vec2 p) const; // m/s (x east, y south)
    bool covers(glm::vec2 p) const;
    // m3 of water on the grid (not counting the lake).
    float volume() const;
    // Deepest water on the grid and where.
    float deepest(glm::vec2* at = nullptr) const;
    const std::vector<FloodGeyser>& geysers() const { return m_geysers; }

    // Drawing: the grid's corner (world x, z of cell 0,0), its cells' water and beds.
    glm::vec2 origin() const { return m_origin; }
    bool active() const { return m_active; }
    uint32_t version() const { return m_version; }
    float depth(int x, int z) const { return m_h[idx(x, z)]; }
    float bed(int x, int z) const { return m_b[idx(x, z)]; }
    FloodBed kind(int x, int z) const { return m_kind[idx(x, z)]; }
    glm::vec2 velocity(int x, int z) const { return m_v[idx(x, z)]; }
    // How muddy the water in a cell is (0 clear rain .. 1 brown silt).
    float silt(int x, int z) const { return m_silt[idx(x, z)]; }

    // Pumps (a crew's pump trucks): take water out within `radius` of `at`, `m3s` a second
    // in all (on the weather's clock, like the rain), for `seconds` of game time (< 0: until
    // removed). Same id again moves/updates it.
    void setPump(uint32_t id, glm::vec2 at, float radius, float m3s, float seconds = -1.0f);
    void removePump(uint32_t id);
    bool pumping(uint32_t id) const;

    // Tests: water poured in at p (m3, spread over a few cells).
    void pour(glm::vec2 p, float m3);
    // Forget all water and the grid (a new game).
    void clear();
    // The weather's numbers the last step used (for the HUD/tests).
    float rainUsed() const { return m_rainUsed; }
    float drainFree() const { return m_drainFree; }
    float surcharge() const { return m_surcharge; }

    // The grid's own step in seconds (stable for water up to ~10 m deep).
    static constexpr float kSub = 0.05f;

private:
    static int idx(int x, int z) { return z * kN + x; }
    void place(glm::vec2 focus);
    void shift(int dx, int dz);
    void sampleCell(int x, int z);
    void substep(float dt, float rainMs, float drainMs, float pumpMs, float soakMs, float surgeM3s);
    void lookAgain(int budget);
    void findGeysers(float surge);
    void spinUpTo(float storage);

    bool m_active = false;
    glm::vec2 m_origin{0.0f};
    std::vector<float> m_b, m_h;          // bed height, water depth
    std::vector<float> m_lake;            // Lake cells: the level they hold
    std::vector<float> m_rise;            // Lake cells: how far above that the river stands now (SD5)
    float m_riseIn = 0.0f, m_maxRise = 0.0f;
    void updateRise();
    std::vector<float> m_fL, m_fR, m_fT, m_fB; // outflow through each side (m3/s); T = -z, B = +z
    std::vector<glm::vec2> m_v;
    std::vector<float> m_silt;
    std::vector<FloodBed> m_kind;
    std::vector<uint8_t> m_manhole;
    std::vector<uint8_t> m_rough;
    std::vector<FloodGeyser> m_geysers;
    float m_acc = 0.0f;
    float m_rainUsed = 0.0f, m_drainFree = 1.0f, m_surcharge = 0.0f;
    float m_wetFor = 0.0f; // seconds the grid has had any water on it
    uint32_t m_version = 0;
    int m_lookCursor = 0;
    bool m_anyWater = false;
    float m_spunFor = 0.0f;
    struct Pump {
        uint32_t id = 0;
        glm::vec2 at{0.0f};
        float radius = 30.0f, rate = 1.0f, life = -1.0f;
    };
    std::vector<Pump> m_pumps;
    std::vector<float> m_pumpMs; // per cell: what the pumps take (m/s)
    float m_ts = 8.0f;          // the weather clock's speed-up (pumping runs on it, like the rain)
    void pumpField(); // the ground storage whose backed-up water has been laid down
};

} // namespace sandbox::weather
