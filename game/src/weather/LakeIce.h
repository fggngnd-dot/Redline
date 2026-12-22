#pragma once
// Ice on Kaskaw's water (winter S5): the harbours, the river and the edges of
// Lake Kaskaw freeze over the winter; the open lake mostly doesn't.
//
// Each 32 m cell of water keeps its own surface temperature and ice, worked
// out from the weather over it:
//   - Open water loses heat to the air (H = 8 + 3.2 u W/m2K, wind u m/s) and
//     gains the sun's. A deep body cools slowly; fresh water below 4 C stops
//     sinking, so only a thin top layer has to cool to freezing (calm,
//     sheltered water skins over in days, open wind-stirred water takes weeks).
//   - Once at the freezing point (0 C fresh, -1.8 C for the salt sea) the heat
//     still being lost makes ice: a sheet where the water is calm, frazil and
//     pancakes where waves stir it. Pancakes drift downwind, pile against the
//     shore and the fast ice, and freeze together into a rough white sheet
//     when the wind drops.
//   - A sheet thickens by Stefan's law with the snow's insulation in the way:
//     q = (Tf - Ta) / (h/ki + hs/ks + 1/H), dh/dt = (q - Fw) / (rho_i L).
//     Ice: ki 2.24 W/mK, 917 kg/m3, L 334 kJ/kg. Snow: ks 0.25 W/mK, 300 kg/m3.
//     Fw is the heat the water brings to the ice's underside (more in a river).
//   - Snow heavier than the ice can float pushes it under: the snow floods and
//     freezes into white "snow ice". Wind blows snow off open ice in streaks.
//   - Above freezing the snow then the ice melt from the top (sun + warm air),
//     and the ice rots (candles) long before it is gone.
//   - Waves on exposed shores throw spray that freezes onto the beach and
//     the revetments: the lumpy shelf ice the Great Lakes grow.
//
// How much it holds: Gold's formula P = A h^2 (h in cm, P in kg): A = 8 for
// sound clear ice, about half for white ice, much less once rotten. A person
// (80 kg) goes through under ~3 cm of good ice; a car under ~14 cm.

#include <algorithm>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace sandbox::weather {

class WeatherSystem;

// Where the water is (kept out of World so the checks can make their own).
struct IceGeography {
    std::function<float(glm::vec2)> shoreDistance; // + on land, - on lake or sea
    std::function<bool(glm::vec2)> inRiver;        // a river channel (fresh, flowing)
    std::function<bool(glm::vec2)> inLake;         // Lake Kaskaw (fresh); other water is the salt sea
    std::function<float(glm::vec2)> floor;         // the bottom's height (m): depth = stillLevel - floor
    glm::vec2 origin{-7488.0f};                    // the map's low corner
    float size = 14976.0f;                         // m across
    float stillLevel = -1.0f;
};

// The ice at one place.
struct IceHere {
    float thickness = 0.0f; // m of solid sheet (0: open water, or only loose pancakes)
    float snow = 0.0f;      // m of snow lying on the sheet
    float white = 0.0f;     // 0 clear black ice .. 1 white (snow ice, frozen pancakes)
    float brash = 0.0f;     // 0..1 of the surface covered in loose pancakes and brash
    float rot = 0.0f;       // 0 sound .. 1 rotten (thawing ice: candled, grey, weak)
    float shelf = 0.0f;     // m: spray ice heaped on an exposed shore
    float water = 4.0f;     // C at the surface
    bool fresh = true;
    bool river = false;
    // Spring S9: rivers. The floes here (m, equivalent thickness: past ~0.4
    // they're heaped and rafted) and whether they're jammed (still).
    float pile = 0.0f;
    bool jammed = false;
    bool solid() const { return thickness > 0.004f; }
    // 0..1: how much of the surface is iced over (the waves die under it).
    float cover() const;
    // What it holds at one spot before it breaks (kg): Gold's P = A h^2.
    float capacity() const;
    // Top of the ice (m) for still water at `stillLevel`: it floats with
    // about a tenth showing, less under snow; heaped shelf ice stands up.
    float top(float stillLevel) const;
};

// Can there be ice on the water this day of the year (late November to early
// April)? Outside it a new game needn't run the season.
bool iceSeason(float dayOfYear);

// Things out on the ice (and the warnings at its edge): ice fishing camps on
// the sheltered harbour ice once it's thick enough to trust, gone again when
// it starts to rot.
enum class IceThing : uint8_t {
    FlipOver, // a portable pop-up shelter on its sled, over a hole
    Shack,    // a plywood fishing shack on skids, stove pipe and all
    TipUp,    // a tip-up over its hole, a flag on a spring to show a bite
    Bucket,   // an angler's bucket seat, rods and a scoop by an open hole
    Sign,     // "Danger: thin ice, keep off" at the shore (placed by the sim)
};
struct IceCamp {
    glm::vec3 pos{0.0f}; // on the ice (y = its top) or the ground
    float yaw = 0.0f;
    IceThing kind = IceThing::FlipOver;
    uint32_t seed = 0;   // colours and small differences
    bool flag = false;   // tip-ups: the flag's up (a fish!)
};

class LakeIce {
public:
    static constexpr float kCell = 32.0f;     // m: the ice's own grid
    static constexpr float kOpenCell = 128.0f; // m: how sheltered the water is (fetch round about)

    explicit LakeIce(IceGeography geo, uint64_t seed = 1);

    // Game time passes `dt` seconds. Every couple of game seconds the ice runs
    // on the weather's clock (timeScale faster), with its air, wind and snow.
    void step(float dt, const WeatherSystem& weather);
    // The ice a typical winter would have made by this date (a new game, a
    // jump in the date): runs the season from 1 September a day at a time on
    // Shy Town's normals with their usual cold snaps and thaws (`seed`),
    // then the weather's own anomaly for the last few days. `cold` shifts every
    // day's air (C, negative = a harder winter).
    void settle(const WeatherSystem& weather, float cold = 0.0f);
    // The same in two halves: the season (reads nothing but these numbers and the
    // geography, so it can run on another thread while the game goes on: crossing
    // into another island state), then the snow lying on it from the weather's own
    // cover, on the game's thread.
    // `threads`: at most this many share each pass (0: as many as the machine has, up to 8).
    void settleSeason(float dayOfYear, float todayAnomaly, float cold = 0.0f, unsigned threads = 0);
    void settleFinish(const WeatherSystem& weather);
    // Sets every sheltered fresh-water cell to `metres` of ice (screenshots,
    // --ice), tapering out across the open lake; 0 clears all the ice.
    void force(float metres);

    // Reading it.
    IceHere at(glm::vec2 p) const; // smooth between cells; thickness as thicknessAt
    // Is there any ice (sheet, pancakes or shelf) in this rectangle at all?
    bool anyIn(glm::vec2 lo, glm::vec2 hi) const;
    // Solid sheet thickness at p, smooth between cells with a ragged edge
    // (what is drawn and walked on); holes broken in it are open or thin.
    float thicknessAt(glm::vec2 p) const;
    bool solidAt(glm::vec2 p) const { return thicknessAt(p) > 0.004f; }
    // The top of the ice at p (m), or the still level where there's none.
    float topAt(glm::vec2 p) const;
    // 0..1: how much the surface at p is iced (sheet or pancakes): the waves die under it.
    float coverAt(glm::vec2 p) const;
    float openness(glm::vec2 p) const; // 0 sheltered .. 1 open lake (fetch all round)
    // The water's surface temperature (C): the cell's own once the ice is running,
    // else a rough guess from the air over the island (summer: the lake is warm).
    float waterTemperature(glm::vec2 p) const;
    bool water(glm::vec2 p) const;      // a water cell at all
    float stillLevel() const { return m_geo.stillLevel; }

    // Breaking it.
    struct Hole {
        glm::vec2 pos{0.0f};
        float radius = 1.0f;   // m
        float ice = 0.0f;      // m: new ice grown over it since
        float age = 0.0f;      // weather seconds
        bool fishing = false;  // an ice fisherman's augered hole (20 cm across)
    };
    // Something of `kg` stands on the ice at p, spread over `radius` m: is the
    // ice bearing it (0..1 = share of what it holds), and does it break?
    // Loads near what it holds crack it; well over, it gives way at once;
    // over half, it creeps and gives way after a while if left there.
    struct Load {
        float stress = 0.0f;  // load / capacity
        bool cracking = false;// it's groaning and cracking under it
        bool breaks = false;  // it gave way: a hole is opened
    };
    // `id` keeps track of one load (its creep) from step to step; dt game seconds.
    Load bear(uint32_t id, glm::vec2 p, float kg, float radius, float dt);
    void breakAt(glm::vec2 p, float radius, bool fishing = false);
    const std::vector<Hole>& holes() const { return m_holes; }
    // A boat pushing through (m/s, its beam): breaks ice under its bow if it
    // can and returns the resisting force (N) the ice puts on it.
    float shove(glm::vec2 bow, glm::vec2 velocity, float beam, float dt);

    // ---- Spring S9: the rivers' break-up ----
    // In the thaw the melt raises the rivers (the freshet): the rising,
    // quickening water lifts the rotting sheet off its banks and breaks it into
    // floes that run downstream, grinding, and ram the sheet below; where it
    // still holds (a bend, a bridge, the mouth into the lake ice) they jam,
    // pile metres thick and back the river up over its banks until the jam
    // lets go. Flow is m/s; `freshet` the mm of meltwater and rain the ground is
    // shedding (the weather's storage).
    struct RiverIce {
        glm::vec2 centre{0.0f};
        glm::vec2 down{0.0f, 1.0f}; // the way the river runs here
        float floes = 0.0f;         // m of broken ice (equivalent thickness; > ~0.4 piled)
        float speed = 0.0f;         // m/s the floes are moving (0: jammed or none)
        bool jammed = false;
    };
    // The river cells with floes on them within `radius` of p.
    void riverIceNear(glm::vec2 p, float radius, std::vector<RiverIce>& out) const;
    struct Jam {
        glm::vec2 pos{0.0f};
        float pile = 0.0f; // m of ice heaped at its toe
        int length = 0;    // cells of piled ice behind it
    };
    const std::vector<Jam>& jams() const { return m_jams; }
    // How far (m) a jam downstream backs the river up at p (0 if none, or not by a river).
    float jamRise(glm::vec2 p) const;
    float riverFlow() const { return m_flow; }    // m/s, the rivers' current now
    float freshet() const { return m_freshet; }   // mm the ground is shedding
    // Screenshots and the dev menu (--ice-run): the rivers broken up now, floes
    // `floes` m thick running, jams heaped at their mouths against the lake ice.
    // Returns where the jams' toes are.
    std::vector<glm::vec2> breakUp(float floes);
    // Tests: hold the freshet at this (mm), or < 0 to follow the weather.
    float holdFreshet = -1.0f;

    // The fishing camps out on the ice now (rechecked as the ice changes).
    const std::vector<IceCamp>& camps() const { return m_camps; }
    // Where the shore needs a warning sign: shore points next to ice, every few
    // hundred metres. `clear` says whether a sign can stand at a point (not on a
    // road, not in a building); `ground` gives the ground height there.
    std::vector<IceCamp> shoreSigns(const std::function<bool(glm::vec2)>& clear, const std::function<float(glm::vec2)>& ground) const;

    // Bumped whenever the ice changes enough to rebuild what's drawn and the
    // collision (chunks compare it against what they were built with).
    uint32_t version() const { return m_version; }
    // Its cells have been laid out (they are on first use: ~1 s for a whole state).
    bool built() const { return m_n != 0; }
    // Takes over from another sheet (a crossing's): every tile newer than anything it drew.
    void versionsPast(uint32_t v)
    {
        m_version = std::max(m_version, v);
        touchAll();
    }
    // The version at which the ice in (or right next to) this rectangle last
    // changed enough to look or hold differently: what's drawn and the
    // collision rebuild a square only when this moves past what they built.
    uint32_t stampIn(glm::vec2 lo, glm::vec2 hi) const;
    // Rough summary for the dev menu and logs: "Ice: harbour 21 cm, lake 3% covered, ...".
    std::string describe() const;
    // Totals over the whole map (checks).
    struct Totals {
        float solidArea = 0.0f;  // m2 of sheet ice
        float lakeArea = 0.0f, lakeIced = 0.0f; // Lake Kaskaw: m2, m2 under ice or pancakes
        float seaArea = 0.0f, seaIced = 0.0f;
        float riverArea = 0.0f, riverIced = 0.0f;
        float maxThickness = 0.0f;
    };
    Totals totals() const;
    int cellsX() const { return m_n; }

    // The physics in one place, exposed for the checks: one weather step of
    // `dt` seconds of a cell with this air (C), wind (m/s), snowfall (mm/h
    // water), sun (W/m2 absorbed by open water at noon-averaged) and openness.
    struct CellState {
        float tw = 8.0f;   // C surface water
        float h = 0.0f;    // m sheet
        float snow = 0.0f; // m snow on it
        float white = 0.0f;
        float brash = 0.0f; // m of loose pancake ice (equivalent thickness)
        float rot = 0.0f;
        float shelf = 0.0f;
        float depth = 10.0f; // m, thermal depth
        float open = 0.0f;   // 0..1
        float basal = 2.0f;  // W/m2 from the water below
        float tf = 0.0f;     // freezing point
        bool fresh = true;
        bool shore = false;  // touches the shore (shelf ice can grow)
        bool fast = false;   // a neighbour holds sheet ice (it grows out from there)
    };
    static void physics(CellState& c, float dt, float air, float wind, float snowRate, float sun);
    static float sunOnWater(float dayOfYear); // W/m2 absorbed, daily mean

    // True while a weather step is part-way through the sheet (it runs over kSlices frames).
    bool passUnderway() const { return m_slice >= 0; }

private:
    struct Cell {
        float tw = 8.0f, h = 0.0f, snow = 0.0f, white = 0.0f, brash = 0.0f, rot = 0.0f, shelf = 0.0f;
        float depth = 10.0f, basal = 2.0f, open = 0.0f;
        uint8_t kind = 0; // 0 land, 1 lake, 2 sea, 3 river
        bool shore = false;
        bool jam = false;    // river: floes piled against what's below (S9)
        int down = -1;       // river: the cell the water runs on into (-1 none)
    };
    std::vector<int> m_riverCells;  // river cells, mouth first
    std::vector<Jam> m_jams;
    std::vector<float> m_riverWas; // per river cell: the heap last drawn
    float m_flow = 0.35f, m_freshet = 0.0f;
    void buildRivers();
    void stepRivers(float dtw);
    int index(glm::vec2 p) const;
    void ensureBuilt();
    void build();
    void stepCells(float dtw, const WeatherSystem& wx, float dayOfYear, float cold, bool useWeather, float wind,
                   float snowRate);
    // stepCells in pieces: snapshot the sheet, run a range of m_waterCells, then stamp the tiles.
    struct CellPass { float dtw = 0.0f, day = 0.0f, cold = 0.0f, wind = 0.0f, snow = 0.0f; bool useWeather = true; };
    void beginCells();
    // A whole pass: beginCells, the cells split over up to `maxThreads` (0: the machine's, up to 8), finishCells.
    void runPass(const CellPass& pass, unsigned maxThreads);
    // tileChange/changed: where the tiles' change adds up (null: the ice's own m_tileChange and m_changed).
    void cellRange(const CellPass& pass, size_t begin, size_t end, float* tileChange = nullptr, float* changed = nullptr);
    void finishCells();
    void finishStep(float dtw);
    // A weather step's cells run over kSlices frames (one ~9 ms pass every 2 s was a hitch).
    static constexpr int kSlices = 8;
    int m_slice = -1; // the next slice of a pass under way (-1: none)
    CellPass m_pass;
    void drift(float dtw, glm::vec2 wind);
    void sampleAir(const WeatherSystem& wx);
    float cellThickness(int ix, int iz) const;

    IceGeography m_geo;
    uint64_t m_seed;
    int m_n = 0;               // cells along each side
    std::vector<Cell> m_cells; // m_n * m_n
    std::vector<int> m_waterCells; // indices of every cell that isn't land
    std::vector<float> m_prevH;    // scratch: last step's sheet (-1 land)
    int m_on = 0;              // openness grid cells along a side
    std::vector<float> m_open; // m_on * m_on
    std::vector<Hole> m_holes;
    std::vector<IceCamp> m_camps;
    uint32_t m_campsVersion = 0;
    void placeCamps();
    struct Creep { uint32_t id; float strain; float seen; };
    std::vector<Creep> m_creep;
    // The weather over the ice, on a coarse grid (sampled each ice step).
    static constexpr int kAir = 16;
    float m_air[kAir * kAir] = {};
    float m_snowRate[kAir * kAir] = {};
    glm::vec2 m_wind[kAir * kAir] = {};
    bool m_sampled = false;
    float m_timer = 0.0f;
    float m_pending = 0.0f; // weather seconds owed
    uint32_t m_version = 1;
    static constexpr float kTile = 256.0f; // m: change is tracked per tile
    int m_tn = 0;
    std::vector<uint32_t> m_tileStamp;
    std::vector<float> m_tileChange;
    void touchAll();                      // bump the version, every tile changed
    void touchAround(glm::vec2 p, float r); // bump the version, the tiles round p changed
    float m_changed = 0.0f; // accumulated change since the last version bump
};

} // namespace sandbox::weather
