#pragma once
// Kaskaw's weather (weather overhaul W1): what the sky is doing, where, and
// how it changes. Research and plan: "Redline weather overhaul: research and
// build plan" (project doc).
//
// Two layers, like a forecaster's day:
//   - A REGIME for the whole island: the kind of day it is (fair, overcast,
//     showery, a rainy front, thunderstorms, a squall line, fog, lake effect,
//     a tropical storm). It changes every few game hours through a seasonal
//     Markov chain, always easing through clouds before rain and clearing
//     slowly after (as GTA's weather chains do).
//   - CELLS that exist at a place and move with the wind: showers,
//     thunderstorms (grow -> mature with rain, lightning and a gust front ->
//     die back under their anvil), supercells, lake-effect bands off the
//     downwind shore of Lake Kaskaw, a squall line or front crossing the
//     island, a tropical storm's rain bands coming in from the south sea.
//     They are scaled to the island (a storm is 2-5 km across), so one side
//     of Kaskaw can be under a green-black storm while the other is sunny.
//
// Everything reads weatherAt(p). The game sets the renderer's Environment
// from it for the camera; NPCs, destruction (storm damage), audio and the
// ground's water read it wherever they are.
//
// Deterministic: the same seed and the same steps give the same weather, and
// a save holds only the regime, the cells, the random stream and the ground water.

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <cstdint>
#include <functional>
#include <iosfwd>
#include <string>
#include <vector>

namespace sandbox::weather {

enum class Regime : uint8_t {
    Fair,          // fair-weather cumulus, summer haze, a lake breeze in the afternoon
    Overcast,      // a flat grey deck, dry
    Showery,       // cumulus growing into showers, mostly over the Ironbacks
    Rainy,         // a front: steady rain spreading in from the west
    Thunderstorms, // hot and humid: green-grey storm cells in the afternoon
    Squall,        // a squall line (a derecho) crossing the island west to east
    Fog,           // lake fog / valley fog, burns off by midday
    LakeEffect,    // a cold north-east wind over the lake: bands off the downwind shore
    Tropical,      // a tropical storm coming ashore from the south sea
    Blizzard,      // winter only: a deep low's north-west gale with heavy, blowing snow
    Count
};
const char* regimeName(Regime r);
bool regimeFromName(const std::string& name, Regime& out); // case-insensitive, also "storm" etc.

enum class CellKind : uint8_t {
    Shower,       // 1-2 km, light-moderate rain, 10-25 min
    Thunderstorm, // 2-5 km, heavy rain, lightning, a gust front, 30-60 min
    Supercell,    // a long-lived severe storm: green, hail, the strongest gusts
    LakeBand,     // a lake-effect band: long and narrow, downwind of the lake
    Front,        // a line of steady rain crossing the island
    SquallLine,   // a line of storms with a gust front and shelf cloud
    Tropical,     // a tropical storm's spiral of rain bands, centred off the coast
    Count
};
const char* cellKindName(CellKind k);

struct Cell {
    uint32_t id = 0;
    CellKind kind = CellKind::Shower;
    glm::vec2 pos{0.0f};  // world metres (x east, y = world z, south)
    glm::vec2 vel{0.0f};  // m/s (game seconds)
    glm::vec2 axis{1.0f, 0.0f}; // lines and bands: the direction they lie along
    float radius = 1500.0f;     // m: across (circles), half width (lines and bands)
    float length = 0.0f;        // m: lines and bands only
    float peakRain = 20.0f;     // mm/h at the core when mature
    float severity = 0.3f;      // 0..1: darkness, green tint, gusts, lightning
    float age = 0.0f, life = 2400.0f; // game seconds
    float flashBudget = 0.0f;   // lightning owed (fractional flashes)
    // How grown the cell is now (0 forming .. 1 mature .. 0 gone): the
    // thunderstorm life cycle, cumulus stage, mature, dissipating.
    float strength() const;
    bool line() const { return kind == CellKind::LakeBand || kind == CellKind::Front || kind == CellKind::SquallLine; }
    // A supercell's main updraft: on its rear flank, right of its motion, under the rain-free base
    // and wall cloud. Where its tornado forms; the heavy rain and hail fall ahead and left of it.
    glm::vec2 updraft() const;
};

// The weather at one place.
struct WeatherHere {
    float cloudCover = 0.4f;  // 0 clear .. 1 overcast
    float stratus = 0.0f;     // 0..1: how much of the cloud is a flat grey deck
    float towering = 0.0f;    // 0..1: cumulonimbus (storm towers, anvils)
    float cloudBase = 1500.0f;// m: where the cloud starts (drops in rain and fog)
    float rainRate = 0.0f;    // mm/h of RAIN at the ground (liquid only: snow is snowRate)
    float snowRate = 0.0f;    // mm/h of SNOW, as melted water (1 mm/h ~ 1-1.5 cm/h of fresh snow)
    float hail = 0.0f;        // mm: the biggest hailstones falling here (0 none; 19+ dents cars, 44+ golf balls break windscreens)
    float snowFraction = 0.0f;// 0..1: how much of what falls here is snow (sleet in between)
    float temperature = 20.0f;// C, the air at head height
    float severity = 0.0f;    // 0..1: storm strength here (darkness, alerts)
    float tornadic = 0.0f;    // 0..1: under a strong supercell (the green-tinted sky before a tornado)
    float fog = 0.0f;         // 0..1: fog (1 = ~150 m of sight)
    // Summer S10: the air's moisture. Dew point (C) from Shy Town's normals,
    // the air mass and the lake; relative humidity (0..1) from it and the air.
    float dewPoint = 5.0f;
    float humidity = 0.65f;
    glm::vec3 wind{0.0f};     // m/s, with gusts and storm outflow
    float gustFront = 0.0f;   // 0..1: inside a storm's gust front (a sudden, violent wind shift)
    float lightningRate = 0.0f; // flashes per minute from storms overhead
    glm::vec3 stormWind{0.0f};  // (working value while summing the cells; zero in results)
};

// A lightning flash. Most stay in the cloud; about a quarter strike the ground.
struct Flash {
    glm::vec3 pos{0.0f};    // ground strikes: where it hits (y from groundHeight); in-cloud: in the cloud
    float strength = 1.0f;  // 0.5 .. 1.5
    float time = 0.0f;      // weather clock (game seconds) when it flashed
    bool ground = false;
    uint32_t seed = 0;      // the bolt's own shape
};

// The ground's water on one tile of the island (about 470 m across).
struct GroundWater {
    float wet = 0.0f;     // 0 dry .. 1 soaked surfaces (darker, shinier)
    float puddles = 0.0f; // 0 none .. 1 every low spot full
    float film = 0.0f;    // mm of water running over the road surface (the Gallaway film)
    float storage = 0.0f; // mm of rain held in the ground and drains (floods past ~20 mm)
    // Wetness W5: how the water dries, by an evaporation model (Penman 1948) rather than a timer.
    float porous = 0.0f;  // 0..1: water soaked into brick, concrete, wood and soil (darkest longest, dries in patches)
    float glass = 0.0f;   // 0..1: drops standing on glass and car paint (rain, dew; evaporate after)
    float humid = 0.7f;   // 0..1: the air's relative humidity here (near 1 in rain and fog, lowest on sunny afternoons)
    float evap = 0.0f;    // mm/h: how fast open water dries here now (0 in rain; ~0.6 on a hot sunny breezy day)
    // Winter (S1): the snowpack on open ground and roofs, and what is on the roads.
    float snowWater = 0.0f;   // mm of water held in the snowpack (snow water equivalent)
    float snowDepth = 0.0f;   // m of snow on open ground
    float fresh = 0.0f;       // 0 old, grey, crusted .. 1 just fallen (bright, sparkly, soft)
    float roadSnow = 0.0f;    // mm (water) of snow left on a typical road here: packed by traffic, not yet plowed
    float slush = 0.0f;       // mm of grey slush on the road (salted or melting snow)
    float ice = 0.0f;         // 0..1 of the road glazed with ice (melt and slush that froze again: black ice)
    float salt = 0.0f;        // 0..1 salt on the road (spreaders; washes off over a day)
    // Winter S7: hoar frost (clear, still, freezing nights: the ground radiates
    // its heat to the sky and drops below the frost point) and frozen puddles.
    float frost = 0.0f;       // 0..1 frost on grass, roofs and benches
    float puddleIce = 0.0f;   // 0..1 of the puddles frozen over
    // Spring S9: the frost in the soil (0 thawed .. 1 frozen ~0.6 m down, Shy
    // Town's design frost depth: it grows on cold nights without snow over it,
    // thaws from the top in March) and mud season: water from the melt and
    // the rain that can't soak away through the frozen layer below.
    float soilFrost = 0.0f;
    float soilThaw = 0.0f;    // the thawed top over it (same units): mud season is a thawed top on frozen ground
    float mud = 0.0f;         // 0 firm .. 1 a quagmire (unpaved ground, lawns, fields, verges)
    float berm = 0.0f;        // mm (water) of plowed snow piled along the kerbs
    // Autumn S11: fallen leaves on the ground (0 bare .. 1 every lawn, verge and
    // gutter covered) and how fresh their colour is (1 just fallen gold and red,
    // 0 brown and matted). Raked, bagged and swept in the city; left to rot in the woods.
    float leaves = 0.0f;
    float leafFresh = 0.0f;
    float air = 20.0f;        // C, the air here at the last ground step (not saved: set again each step)
    float fallen = 0.0f;      // mm (water) of snow fallen here since the game started, ever rising (not saved):
                              // the plows (S4) measure what's come down since their last pass by it
};

// What the snow and the roads are like at one place (from its tile), for the
// renderer, the cars and the crews.
struct SnowHere {
    float depth = 0.0f;     // m of snow on open ground
    float cover = 0.0f;     // 0..1: how much of open ground is white (a dusting leaves grass showing)
    float fresh = 0.0f;     // 0..1
    float roadCover = 0.0f; // 0..1: snow on the road (white, packed)
    float slush = 0.0f;     // 0..1: grey slush on the road
    float ice = 0.0f;       // 0..1: black ice on the road
    float berm = 0.0f;      // m: height of the plowed ridge along the kerbs
    float temperature = 20.0f; // C
};

// Where land, lake, sea and mountains are (kept out of World so the system
// and its checks need no world). Any member left empty uses Kaskaw's rough
// shape: the Ironbacks west of x -3000, Lake Kaskaw x 1000..5300, sea round the coast.
struct Geography {
    std::function<bool(glm::vec2)> inLake;        // on Lake Kaskaw
    std::function<float(glm::vec2)> shoreDistance; // + on land, - at sea or on the lake
    std::function<float(glm::vec2)> mountains;    // 0 lowland .. 1 high in the Ironbacks
    std::function<float(glm::vec2)> groundHeight; // m
    // Lightning goes for tall things: given a strike point, return where it
    // really hits (the top of a tower, a mast, a lone tree). Optional.
    std::function<glm::vec3(glm::vec3)> strikeTarget;
    // 0 open country .. 1 the heart of the city: city streets get salted and
    // plowed first, and the city is a degree or so warmer (the heat island).
    std::function<float(glm::vec2)> urban;
    // Local weather W6a: the wind at p3 as the buildings and land round it shape
    // it, given the open wind there (m/s, x east, y south). Optional.
    std::function<glm::vec2(glm::vec3, glm::vec2)> shelter;
    float halfSize = 9984.0f; // the world spans -halfSize .. +halfSize on x and z (Simulation sets it from the world)
};

class WeatherSystem {
public:
    explicit WeatherSystem(uint64_t seed, Geography geo = {});

    // Game time passes `dt` seconds (the sim step). The weather runs on its own
    // clock, `timeScale` times faster (default 8: a storm cell lives 4-8 real
    // minutes, a regime 20-60). `hourOfDay` 0..24 (storms prefer afternoons,
    // fog mornings); `focus` = the player, where the ground water is tracked most closely.
    void step(float dt, float hourOfDay, glm::vec3 focus);

    WeatherHere at(glm::vec3 p) const;
    // Hail everywhere of this size (mm) for tests and the dev menu; < 0 = the storms decide.
    float hailOverride = -1.0f;
    float downpourOverride = -1.0f; // --downpour MM: screenshots, this rain (mm/h) everywhere, whatever the storms say
    // Scripted weather (missions, set pieces, eras): each field forces that part of
    // the weather everywhere while set; a field left negative (or wind unset) stays
    // the sky's own. Storm cells still drift and flash, but their rain, cloud and
    // wind give way. Clear it (script = {}) to hand the sky back. Not saved: the
    // mission that wants it sets it again on load.
    struct Script {
        float rain = -1.0f;        // mm/h (0 = dry, however dark the cells)
        float cloudCover = -1.0f;  // 0..1
        float temperature = -1.0e9f; // C (default: not forced)
        float dewPoint = -1.0e9f;    // C: sets the humidity (dry: well below the temperature)
        bool windSet = false;
        glm::vec2 wind{0.0f};      // m/s, the open, steady wind (x east, y = world z, south)
        float gustiness = -1.0f;   // 0 steady .. 1 violent gusts (default 0.45 + a storm's share)
        bool any() const { return rain >= 0.0f || cloudCover >= 0.0f || temperature > -1.0e8f || dewPoint > -1.0e8f || windSet || gustiness >= 0.0f; }
    };
    Script script;
    // Shorthands for other systems (destruction's storm damage, NPCs, audio).
    float rainRateAt(glm::vec3 p) const { return at(p).rainRate; }
    float stormSeverityAt(glm::vec3 p) const { return at(p).severity; }
    glm::vec3 windAt(glm::vec3 p) const { return at(p).wind; }
    float gustFrontAt(glm::vec3 p) const { return at(p).gustFront; }
    // Local weather W6e: the bumps an aircraft feels at p. edr = eddy dissipation
    // rate (m^2/3 s^-1), the ICAO turbulence measure: < 0.1 smooth, 0.1-0.3 light,
    // 0.3-0.5 moderate, > 0.5 severe (for a mid-size aircraft). gust = the gust
    // hitting it right now (m/s, mostly vertical), which changes over seconds and
    // over ~100 m of flight. inCloud = the cloud's density there (Simulation passes
    // the clouds' own, CloudSky::densityAt), 0 if unknown.
    struct Turbulence {
        float edr = 0.0f;
        glm::vec3 gust{0.0f};
    };
    Turbulence turbulenceAt(glm::vec3 p, float inCloud = 0.0f) const;
    // 0 dry .. 1 flooded low ground (from the rain held in the ground).
    float groundWaterAt(glm::vec3 p) const;
    const GroundWater& groundAt(glm::vec3 p) const;

    // Lightning that flashed during the last step() (ground strikes and in-cloud).
    const std::vector<Flash>& lightningStrikes() const { return m_newFlashes; }
    // A ground flash at p (dev menu, flags, checks): it comes out of the next step like any other
    // (thunder, the strike's target and damage), strength 0.5..1.5.
    void forceGroundFlash(glm::vec3 p, float strength = 1.0f);
    // How bright the lightning is right now, seen from `eye` (0 .. ~1.5):
    // flickers over a fraction of a second after each flash, fades with distance.
    float flashAt(glm::vec3 eye) const;
    // Thunder reaching `ear` since the last call with the same `since` time:
    // each flash's thunder arrives distance / 343 m/s later. W4's audio plays these.
    struct Thunder { float distance; float strength; bool ground; glm::vec3 from{0.0f}; }; // from: the flash
    std::vector<Thunder> thunderBetween(glm::vec3 ear, float fromClock, float toClock) const;

    Regime regime() const { return m_regime; }
    Regime nextRegime() const { return m_next; }
    float transition() const { return m_blend; } // 0 .. 1 into the next regime
    float clock() const { return m_clock; }      // weather seconds since the game started
    int month() const { return m_month; }        // 1..12 (default 7: July, like the reference)
    void setMonth(int m);                        // the middle of that month
    // The date (winter S1): day of the year, 0 = 1 January .. 365. The season
    // clock (weather/Seasons.h) sets it every frame; the month follows.
    float dayOfYear() const { return m_day; }
    void setDayOfYear(float day);
    // How far today runs warmer (+) or colder (-) than the normal for the date
    // (C): cold snaps and thaws, wandering over days. Saved.
    float anomaly() const { return m_anomaly; }
    // Push it colder (-) or warmer (+) by `c` C now; fades over a couple of days.
    void pushAnomaly(float c) { m_push += c; m_anomaly += c; }
    // The air temperature (C) at a place right now: the date's normal (Shy
    // Town's climate, from Chicago's 1991-2020 normals), the time of day
    // (less swing under cloud), the cold snap or thaw, the lake (milder in
    // winter, cooler on summer afternoons), the city's heat, height (6.5 C
    // colder per km) and cooling under heavy precipitation.
    float temperatureAt(glm::vec3 p) const;
    // The normal daily mean (C) for a day of the year (no weather, no place).
    static float normalTemperature(float dayOfYear);
    // Summer S10: Shy Town's normal mean dew point (C) for the day (Chicago:
    // ~-9 C in January, ~17 C in July), and Lake Kaskaw's surface temperature
    // off the city (C: ~1-2 C in late winter, ~22 C in late August).
    static float normalDewPoint(float dayOfYear);
    static float lakeSurfaceTemperature(float dayOfYear);
    // Relative humidity (0..1) of air at `t` C with dew point `dew` C (Magnus).
    static float relativeHumidity(float t, float dew);
    // The heat index (C, "feels like" in the shade): the NWS's Rothfusz
    // regression (Steadman's apparent temperature) above ~27 C, the air below.
    static float heatIndex(float t, float rh);
    // The snow and the roads here (winter S1).
    SnowHere snowAt(glm::vec3 p) const;
    // Height (m) above which the ground stays white this time of year (the
    // Ironbacks' snow line), never above the old summer snowcaps (~580 m).
    float snowLine() const;
    // Winter S7: how green the grass is (0 dormant straw .. 1 lush): it follows
    // the last fortnight's warmth (Kaskaw's lawns green up in April, brown off
    // after the hard freezes of late November).
    float grassGreen() const;
    // Spring S9: one step of a tile's soil frost and mud (air C, 0..1 city,
    // seconds, sun 0..1, mm of melt or rain reaching the ground).
    static void stepSoil(GroundWater& g, float T, float urban, float dtw, float sun, float waterMM);
    // Spring S9: freeze-thaw cycles (a day whose high is above 0 C and low
    // below) over the last few weeks, weighted to the recent ones (e-folding
    // 20 days), from the date's normal and this spell's anomaly. Water in the
    // road's cracks freezes, swells 9% and pries the asphalt apart: Shy Town
    // sees ~10-12 in a weighted window from Jan to Mar, ~8 in April.
    float freezeThawCycles() const;
    // How hard pothole season is biting (0 none .. 1 the March bloom): the
    // cycles, and the thaw that lets the loosened asphalt break out under tyres.
    float potholeSeason() const;
    static float freezeThawCyclesOn(float dayOfYear, float anomaly);
    static float potholeSeasonOn(float dayOfYear, float anomaly);
    // The worst pothole season of the last months, faded over ~3 (new games:
    // the patches the spring has left on the streets).
    float patchSeasonGuess() const;
    // The odds that today is a freeze-thaw day (0..1), for a mean (C) and half-swing (C).
    static float freezeThawOdds(float mean, float swing);
    // One step of a tile's hoar frost and puddle ice (sunUp 0 night .. 1 noon sun).
    static void stepFrost(GroundWater& g, const WeatherHere& w, float dtw, float sunUp);
    // Puts snow on the ground everywhere cold enough, as if `depth` metres had
    // fallen and the city had been out plowing and salting (screenshots,
    // --snow, the dev menu). 0 clears it.
    void settleSnow(float depth);
    // Leaves `mm` (water) of packed snow on every snowy tile's roads, unplowed and
    // unsalted, as if the storm had just ended before the crews got round
    // (screenshots of the plows, --road-snow, tests).
    void setRoadSnow(float mm);
    // The night's hoar frost and puddle ice as they would stand at `hour` after
    // the last ten hours of today's weather (a new game, screenshots, a time
    // skip). `puddles` >= 0 first leaves that much standing water on every tile
    // (meltwater for a frozen-puddle shot: --puddles); `frost` >= 0 then sets the
    // hoar frost everywhere outright (screenshots: --frost).
    void settleFrost(float hour, float puddles = -1.0f, float frost = -1.0f);
    // Spring S9: the frost in the soil and the mud on top as the season would
    // have them today (a new game, screenshots); `mud` >= 0 sets it outright (--mud).
    void settleSoil(float mud = -1.0f);
    // Autumn S11: the leaves on the ground as the season would have them today;
    // `leaves` >= 0 sets the cover outright (--leaves).
    void settleLeaves(float leaves = -1.0f);
    // Share of the broadleaf canopy in leaf on a day (0 bare .. 1 full summer
    // leaf): Shy Town's leaf-out in late April-May, the drop from about 10 Oct to
    // mid November, a warm autumn holding it a few days longer.
    static float canopyShareOn(float dayOfYear, float anomaly);
    // Leaves still on the trees now (wind strips them early in a gale).
    float leavesOnTrees() const { return m_leafOn; }
    // How hard they're coming down now, 0..1 (1 = a windy day at the peak of the drop).
    float leafFall() const { return m_leafFall; }
    // How much of a tile's ground lies under broadleaf trees (street trees, yards, woods).
    static float leafCoverFor(float urban);
    float leafCoverAt(glm::vec2 p) const { return leafCoverFor(urbanAt(p)); }
    // How built-up p is (0 country .. 1 downtown).
    float urbanAt(glm::vec2 p) const;
    static void stepLeaves(GroundWater& g, float T, float urban, float dtw, float dropped, float wind, float rainMM);
    const std::vector<Cell>& cells() const { return m_cells; }

    // Change the weather now (dev menu, --weather, missions). `instant` skips the build-up.
    void setRegime(Regime r, bool instant);
    // A storm right here (dev menu "Storm on me", --storm-here): a mature cell over `p`.
    void spawnStorm(glm::vec2 p, CellKind kind = CellKind::Thunderstorm, float severity = 0.8f);
    // A mature supercell placed so its updraft (where tornadoes form) is over p, moving with motion
    // (or the steering wind if that's zero); returns its motion.
    glm::vec2 spawnSupercellOver(glm::vec2 p, float severity = 0.95f, glm::vec2 motion = glm::vec2(0.0f));
    // Set the ground's water to what the current rain would leave after a
    // while (screenshots, a storm placed by hand, a loaded mission start).
    void settleGround();
    // Wetness W5 (tests, screenshots, --drying H): as if a heavy shower ended
    // `hours` ago (game hours, ending at hourNow) and everything has been
    // drying since under the weather here now: puddles part-gone, damp rims,
    // brick and soil still dark, a few drops left on the glass.
    void dryAfterRain(float hours, float hourNow);
    // Run the weather forward (skip time): `seconds` of weather time, coarse steps.
    void advance(float seconds, float hourOfDay, glm::vec3 focus);

    float timeScale = 8.0f;
    const Geography& geography() const { return m_geo; }
    bool frozen = false; // tests and screenshots: the weather holds still

    // Save lines: "weather <regime> <next> <blend> <regimeAge> <regimeLen> <clock> <month> <rng> <nextId> <day> <anomaly>",
    // "wsnow <tile> <snowWater> <snowDepth> <fresh> <roadSnow> <slush> <ice> <salt> <berm>" (snowy tiles only),
    // "wcell <id> <kind> <x> <z> <vx> <vz> <ax> <az> <radius> <length> <peak> <severity> <age> <life> <flashes owed>",
    // "wground <tile> <wet> <puddles> <film> <storage>" (wet tiles only),
    // "wsoil <tile> <soilFrost> <mud> <soilThaw>" (spring S9).
    void save(std::ostream& f) const;
    bool loadLine(const std::string& line);

    static constexpr int kTiles = 32;

private:
    struct RegimeInfo;
    static const RegimeInfo& info(Regime r);
    uint32_t rand();
    float unit() { return float(rand() >> 8) * (1.0f / 16777216.0f); }
    float range(float a, float b) { return a + (b - a) * unit(); }

    void stepRegime(float dt, float hour);
    void stepCells(float dt, float hour);
    void spawnCells(float dt, float hour);
    void stepLightning(float dt);
    void stepGround(float dt, float hour);
    void stepSnow(GroundWater& g, const WeatherHere& w, float urban, float dtw, float sun);
    void stepDrying(GroundWater& g, const WeatherHere& w, float sunUp, float dtw, float mm);
    void stepAnomaly(float dtw);
    float coldFactor(float temperature) const;
    Regime pickNext(float hour);
    float lakeFetch(glm::vec2 p, glm::vec2 windDir) const;
    glm::vec2 prevailingWind() const;          // regime's steady wind (m/s)
    void cellAt(const Cell& c, glm::vec2 p, WeatherHere& w, float& rainCore, float cold, float lakeBoost) const;
    float dryTemperature(glm::vec3 p, float cloudCover) const;
    float airMassTemperature(float cloudCover) const; // the date, the hour, the anomaly and the regime (no place)
    bool inLake(glm::vec2 p) const;
    float shore(glm::vec2 p) const;
    float mountains(glm::vec2 p) const;
    int tileOf(glm::vec2 p) const;

    uint64_t m_seed;
    uint64_t m_rng;
    Geography m_geo;
    Regime m_regime = Regime::Fair, m_next = Regime::Fair;
    float m_blend = 0.0f;       // 0..1 toward m_next (when they differ)
    float m_regimeAge = 0.0f, m_regimeLen = 6.0f * 3600.0f;
    float m_clock = 0.0f;
    float m_hour = 12.0f;
    int m_month = 7;
    float m_day = 196.0f;   // 15 July
    float m_anomaly = 0.0f; // C
    float m_leafOn = 1.0f;   // autumn S11: share of the broadleaf leaves still on the trees
    float m_leafFall = 0.0f; // 0..1 how hard they are falling now
    float m_push = 0.0f;    // C, fading
    uint32_t m_nextId = 1;
    float m_spawnDebt = 0.0f;
    float m_groundTimer = 0.0f;
    std::vector<Cell> m_cells;
    std::vector<Flash> m_flashes;    // the last ~2 minutes (for thunder and flicker)
    std::vector<Flash> m_newFlashes; // this step
    std::vector<Flash> m_forcedFlashes; // forceGroundFlash: out with the next step
    std::vector<GroundWater> m_ground;
};

// Water above the road's texture (mm) in rain of `rainRate` mm/h on a
// two-lane road (Gallaway, 7.3 m drainage path, 2% cross slope, 1 mm texture).
float roadFilmDepth(float rainRate);
// Wetness W5: how fast open water evaporates (mm/h), Penman (1948), from the
// air temperature (C), relative humidity (0..1), wind (m/s), sunshine on the
// ground (W/m2) and cloud cover (longwave loss to the sky).
float evaporationRate(float tempC, float humid, float wind, float sunWm2, float cloudCover);
// The sun's power on level ground (W/m2) from its height (0..1, sin of the
// elevation-ish) and the cloud cover (Kasten & Czeplak 1980).
float sunIrradiance(float sunUp, float cloudCover);
// How far you can see in rain alone (m): sigma = 0.16 R^0.74 per km (Shipley
// et al. 1974), visibility = 3 / sigma. Infinite when dry.
float rainVisibility(float rainRate);

} // namespace sandbox::weather
