#pragma once
// Everywhere there is to go. A universe is a number; so is each galaxy in it;
// a galaxy is an endless grid of sectors with a few stars in each; a star has
// its planets, moons, a station and rock belts. All of it follows from the
// address, so nothing is stored until somebody finds it (Save.h keeps what
// was found, whole, so it never changes afterwards).
#include "Core.h"

#include <array>

namespace farwake {

// How a universe differs from the last one.
enum class Law { Even, Heavy, Feather, Ember, Drifting, Dim, Teeming, Count };
struct Universe {
    uint64_t seed = 1;
    std::string name;
    Law law = Law::Even;
    float gravity = 1.0f;     // multiplies every planet's
    glm::vec3 light{1.0f};    // tints every star
    float brightness = 1.0f;
    float hostility = 1.0f;   // creatures, pirates
    float life = 1.0f;        // how much grows
    float weirdness = 0.0f;   // 0..1: the sky swims
    const char* rule = "";    // one line for the player
};
Universe universeOf(uint64_t seed);
uint64_t firstUniverse();
uint64_t nextUniverse(uint64_t from, int door); // through the Veil: three doors out of every universe

struct Galaxy {
    uint64_t universe = 0, seed = 0;
    std::string name;
    glm::vec3 nebulaA{0.1f}, nebulaB{0.1f}; // linear
    float skySeed = 0.0f;
};
Galaxy galaxyOf(uint64_t universe, uint64_t seed);
uint64_t firstGalaxy(uint64_t universe);
uint64_t nextGalaxy(uint64_t universe, uint64_t from, int door);

struct SystemAddress {
    uint64_t universe = 0, galaxy = 0;
    int32_t x = 0, y = 0, z = 0; // sector
    int32_t star = 0;            // which star in it
    bool operator==(const SystemAddress&) const = default;
    uint64_t key() const { return hashOf(universe, int64_t(galaxy), x, y, z, star); }
};
struct StarPin { // a star on the map
    SystemAddress at;
    glm::vec3 place{0.0f}; // light years, from the galaxy's middle sector
    std::string name;
    glm::vec3 color{1.0f};
};
constexpr float kSectorSize = 12.0f; // light years
std::vector<StarPin> starsNear(const SystemAddress& from, float lightYears);
glm::vec3 starPlace(const SystemAddress& at);

enum class Biome { Lush, Desert, Frozen, Toxic, Scorched, Fungal, Crystal, Ocean, Barren, Strange, Count };
const char* biomeName(Biome b);
enum class Storm { None, Dust, Blizzard, Acid, Ash, Spores, Rain };
const char* stormName(Storm s);

// Things you can carry.
enum class Item : int {
    Iron, Carbon, Silica, Copper, Lumen, Nectar, Ice, Voidglass, Relic, // from worlds
    Circuit, Plate, JumpCell, GulfCore, VeilKey, Charge, Medkit,         // made or bought
    PartThruster, PartPulse, PartJump, PartGulf, PartVeil, PartShield, PartGun, PartScanner, // ship parts
    Count
};

struct Planet {
    // Everything that makes the planet what it is. Saved whole when found.
    uint64_t seed = 0;
    std::string name;
    int biome = 0;
    int parent = -1;             // moons: which planet
    glm::dvec3 center{0.0};      // metres from the star system's middle
    double radius = 30000.0;
    double ring = 0.0;           // ring's inner radius, 0 = none
    float gravity = 9.8f;
    float temperature = 15.0f;   // C at noon
    float hazard = 0.0f;         // 0..1: heat, cold, poison, radiation
    int hazardKind = 0;          // 0 none 1 heat 2 cold 3 toxin 4 radiation
    int storm = 0;
    float storminess = 0.2f;     // share of the time
    float life = 0.6f;           // plants and creatures 0..1
    int sea = 0;                 // 0 dry 1 water 2 lava
    // The ground
    float continent = 500, mountain = 900, hill = 60, dune = 0, canyon = 0, crater = 0, terrace = 0, lift = 0;
    float mountainScale = 7000, warp = 0.3f;
    // Colours (sRGB for surfaces, linear for light)
    glm::vec3 soil{0.4f}, soil2{0.4f}, high{0.6f}, rock{0.35f}, shore{0.6f}, water{0.02f};
    glm::vec3 leaf{0.3f}, leaf2{0.4f}, bloom{0.8f}, hide{0.5f}, hide2{0.4f};
    glm::vec3 air{0.0f}, haze{0.0f}; // scattering per metre at sea level
    glm::vec3 clouds{1.0f};
    float airHeight = 2500, cloudCover = 0.4f, cloudHeight = 1800;
    int soilTexture = 0, rockTexture = 0; // indices into Look's lists
    float glow = 0.0f;           // how much the plants shine
    std::array<int, 4> minerals{int(Item::Iron), int(Item::Silica), int(Item::Copper), int(Item::Lumen)};
    float weird = 0.0f;

    bool airless() const { return air.x + air.y + air.z < 1e-8f; }
    glm::dvec3 up(const glm::dvec3& at) const;
    double altitude(const glm::dvec3& at) const; // over sea level
};

// Calls f(name, field) for each of a planet's saved fields: the one list both saving and loading use.
template <typename P, typename F>
void eachField(P& p, F&& f)
{
    f("seed", p.seed); f("name", p.name); f("biome", p.biome); f("parent", p.parent); f("center", p.center); f("radius", p.radius);
    f("ring", p.ring); f("gravity", p.gravity); f("temperature", p.temperature); f("hazard", p.hazard); f("hazardKind", p.hazardKind);
    f("storm", p.storm); f("storminess", p.storminess); f("life", p.life); f("sea", p.sea); f("continent", p.continent);
    f("mountain", p.mountain); f("hill", p.hill); f("dune", p.dune); f("canyon", p.canyon); f("crater", p.crater);
    f("terrace", p.terrace); f("lift", p.lift); f("mountainScale", p.mountainScale); f("warp", p.warp); f("soil", p.soil);
    f("soil2", p.soil2); f("high", p.high); f("rock", p.rock); f("shore", p.shore); f("water", p.water); f("leaf", p.leaf);
    f("leaf2", p.leaf2); f("bloom", p.bloom); f("hide", p.hide); f("hide2", p.hide2); f("air", p.air); f("haze", p.haze);
    f("clouds", p.clouds); f("airHeight", p.airHeight); f("cloudCover", p.cloudCover); f("cloudHeight", p.cloudHeight);
    f("soilTexture", p.soilTexture); f("rockTexture", p.rockTexture); f("glow", p.glow); f("mineral0", p.minerals[0]);
    f("mineral1", p.minerals[1]); f("mineral2", p.minerals[2]); f("mineral3", p.minerals[3]); f("weird", p.weird);
}

struct Belt { // drifting rocks to crack for fuel
    glm::dvec3 center{0.0};
    double radius = 9000.0;
    uint64_t seed = 0;
};
enum class Faction { Traders, Pirates, Settlers, None };
struct StarSystem {
    SystemAddress at;
    std::string name;
    glm::vec3 starColor{1.0f}; // linear
    float starPower = 1.0f;
    std::vector<Planet> planets;
    glm::dvec3 station{0.0};
    std::string stationName;
    std::vector<Belt> belts;
    float piracy = 0.3f, trade = 0.5f;
    // Toward the star at `time` seconds: worlds here keep their places, the star's light goes round.
    glm::dvec3 toStar(double time) const;
    int nearest(const glm::dvec3& p, double* distance = nullptr) const; // the planet whose ground is nearest, -1 none
};
constexpr double kDaySeconds = 1500.0;
StarSystem systemOf(const SystemAddress& at);
// The calm world the game starts on, always the same for a given seed.
SystemAddress startingSystem(uint64_t universe, int* planet);

} // namespace farwake
