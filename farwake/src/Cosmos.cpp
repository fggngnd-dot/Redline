#include "Cosmos.h"

#include <glm/geometric.hpp>

namespace farwake {

uint64_t firstUniverse() { return 0xFA12A4EULL; }

Universe universeOf(uint64_t seed)
{
    Universe u;
    u.seed = seed;
    Rng r(hashOf(seed, 1));
    u.name = makeName(hashOf(seed, 2), 2);
    u.law = seed == firstUniverse() ? Law::Even : Law(1 + r.pick(int(Law::Count) - 1));
    switch (u.law) {
    case Law::Heavy: u.gravity = 1.7f; u.brightness = 1.1f; u.rule = "Everything weighs more here. Jump packs tire quickly."; break;
    case Law::Feather: u.gravity = 0.38f; u.light = {0.9f, 0.96f, 1.0f}; u.rule = "Weight barely holds. A step is a leap."; break;
    case Law::Ember: u.light = {1.0f, 0.55f, 0.36f}; u.brightness = 0.85f; u.hostility = 2.2f; u.rule = "Old red stars, and hungry things under them."; break;
    case Law::Drifting: u.weirdness = 1.0f; u.light = {0.85f, 0.8f, 1.0f}; u.rule = "The stars do not keep still."; break;
    case Law::Dim: u.brightness = 0.45f; u.light = {0.7f, 0.82f, 1.0f}; u.life = 1.2f; u.rule = "The stars are failing. Life makes its own light."; break;
    case Law::Teeming: u.life = 2.0f; u.hostility = 0.5f; u.rule = "Something grows on every rock."; break;
    default: u.rule = "Nothing out of the ordinary."; break;
    }
    return u;
}
uint64_t nextUniverse(uint64_t from, int door) { return hashOf(from, 9001, door); }

uint64_t firstGalaxy(uint64_t universe) { return hashOf(universe, 31, 0); }
uint64_t nextGalaxy(uint64_t universe, uint64_t from, int door) { return hashOf(from, 32, int64_t(universe), door); }
Galaxy galaxyOf(uint64_t universe, uint64_t seed)
{
    Galaxy g;
    g.universe = universe;
    g.seed = seed;
    g.name = makeName(hashOf(seed, 3), 2) + (Rng(seed).chance(0.5f) ? " Reach" : " Spiral");
    Rng r(hashOf(seed, 4));
    const float h = r.unit();
    g.nebulaA = toLinear(hsv(h, r.range(0.35f, 0.65f), 1.0f)) * r.range(0.05f, 0.13f);
    g.nebulaB = toLinear(hsv(h + r.range(0.15f, 0.55f), r.range(0.35f, 0.65f), 1.0f)) * r.range(0.04f, 0.11f);
    g.skySeed = r.range(1.0f, 40.0f);
    return g;
}

namespace {
int starsInSector(const SystemAddress& a)
{
    const float r = std::sqrt(float(a.x) * float(a.x) + float(a.z) * float(a.z));
    const float thin = std::exp(-std::abs(float(a.y)) * 0.35f); // a disc, thick in the middle
    const float want = 4.5f * thin * (0.45f + 0.55f * std::exp(-r * 0.004f));
    Rng rng(hashOf(a.universe, 50, int64_t(a.galaxy), a.x, a.y, a.z));
    return int(want + rng.unit());
}
glm::vec3 starColour(uint64_t key, float* power = nullptr)
{
    Rng r(hashOf(key, 5));
    static const glm::vec3 kinds[] = {{1.0f, 0.93f, 0.82f}, {1.0f, 0.93f, 0.82f}, {1.0f, 0.80f, 0.58f}, {1.0f, 0.62f, 0.40f}, {0.80f, 0.88f, 1.0f}, {0.66f, 0.78f, 1.0f}};
    static const float powers[] = {1.0f, 1.0f, 0.95f, 0.8f, 1.12f, 1.25f};
    const int k = r.pick(6);
    if (power)
        *power = powers[k];
    return kinds[k];
}
} // namespace

glm::vec3 starPlace(const SystemAddress& a)
{
    Rng r(hashOf(a.key(), 6));
    return (glm::vec3(a.x, a.y, a.z) + glm::vec3(r.unit(), r.unit(), r.unit())) * kSectorSize;
}

std::vector<StarPin> starsNear(const SystemAddress& from, float ly)
{
    std::vector<StarPin> out;
    const glm::vec3 here = starPlace(from);
    const int n = int(std::ceil(ly / kSectorSize));
    for (int x = -n; x <= n; ++x)
        for (int y = -n; y <= n; ++y)
            for (int z = -n; z <= n; ++z) {
                SystemAddress a = from;
                a.x += x;
                a.y += y;
                a.z += z;
                const int count = starsInSector(a);
                for (a.star = 0; a.star < count; ++a.star) {
                    const glm::vec3 p = starPlace(a);
                    if (glm::distance(p, here) <= ly || a == from)
                        out.push_back({a, p, makeName(hashOf(a.key(), 7)), starColour(a.key())});
                }
            }
    return out;
}

const char* biomeName(Biome b)
{
    static const char* n[] = {"Garden", "Desert", "Frozen", "Toxic", "Scorched", "Fungal", "Crystalline", "Ocean", "Barren", "Strange"};
    return n[int(b)];
}
const char* stormName(Storm s)
{
    static const char* n[] = {"clear skies", "dust storm", "blizzard", "acid rain", "ash fall", "spore storm", "heavy rain"};
    return n[int(s)];
}

glm::dvec3 Planet::up(const glm::dvec3& at) const { return glm::normalize(at - center); }
double Planet::altitude(const glm::dvec3& at) const { return glm::distance(at, center) - radius; }

namespace {
Planet makePlanet(uint64_t seed, Biome b, double radius, const Universe& u)
{
    Planet p;
    p.seed = seed;
    p.biome = int(b);
    p.radius = radius;
    p.name = makeName(hashOf(seed, 1));
    Rng r(hashOf(seed, 2));
    p.gravity = std::clamp(9.8f * (0.55f + 0.45f * float(radius) / 34000.0f) * r.range(0.8f, 1.15f), 2.2f, 14.0f) * u.gravity;
    p.mountainScale = r.range(4500, 11000);
    p.warp = r.range(0.1f, 0.7f);
    p.continent = r.range(260, 620);
    p.mountain = r.range(500, 1500);
    p.hill = r.range(35, 110);
    p.lift = r.range(-40, 160);
    p.airHeight = r.range(1900, 3200);
    p.cloudHeight = r.range(1500, 2600);
    p.cloudCover = r.range(0.2f, 0.6f);
    p.life = clamp01(r.range(0.45f, 1.0f) * u.life);
    p.storminess = r.range(0.08f, 0.3f);
    glm::vec3 sky = hsv(r.range(0.55f, 0.62f), r.range(0.6f, 0.75f), 1.0f); // Earth-like blue unless told otherwise
    float thick = r.range(0.20f, 0.32f), hazy = r.range(0.015f, 0.05f);
    glm::vec3 hazeTint(1.0f);
    float leafHue = r.chance(0.5f) ? r.range(0.20f, 0.42f) : r.unit(); // half the worlds are green
    p.temperature = r.range(8, 28);
    switch (b) {
    case Biome::Lush:
        p.sea = 1;
        p.soil = hsv(leafHue + r.range(-0.03f, 0.03f), r.range(0.35f, 0.6f), r.range(0.36f, 0.5f));
        p.soil2 = hsv(r.range(0.06f, 0.14f), 0.45f, 0.45f);
        p.high = {0.62f, 0.62f, 0.6f};
        p.shore = hsv(r.range(0.09f, 0.14f), 0.3f, 0.8f);
        if (r.chance(0.35f))
            sky = hsv(r.unit(), 0.5f, 1.0f);
        p.storm = int(Storm::Rain);
        break;
    case Biome::Desert:
        p.sea = 0;
        p.soil = hsv(r.range(0.03f, 0.13f), r.range(0.4f, 0.65f), r.range(0.6f, 0.78f));
        p.soil2 = hsv(r.range(0.0f, 0.09f), 0.55f, 0.5f);
        p.dune = r.range(12, 38);
        p.canyon = r.chance(0.6f) ? r.range(120, 380) : 0;
        p.terrace = r.chance(0.6f) ? r.range(0.4f, 0.9f) : 0;
        p.high = p.soil * 0.9f;
        p.shore = p.soil;
        p.cloudCover = r.range(0.0f, 0.2f);
        p.life *= 0.4f;
        p.temperature = r.range(38, 66);
        p.hazardKind = 1;
        p.hazard = r.range(0.15f, 0.5f);
        p.storm = int(Storm::Dust);
        sky = hsv(r.chance(0.5f) ? r.range(0.04f, 0.1f) : r.range(0.5f, 0.6f), r.range(0.3f, 0.5f), 1.0f);
        hazy = r.range(0.08f, 0.2f);
        hazeTint = hsv(0.08f, 0.35f, 1.0f);
        break;
    case Biome::Frozen:
        p.sea = r.chance(0.5f) ? 1 : 0;
        p.soil = hsv(r.range(0.52f, 0.62f), r.range(0.03f, 0.12f), 0.88f);
        p.soil2 = hsv(0.58f, 0.2f, 0.7f);
        p.high = {0.93f, 0.95f, 0.98f};
        p.shore = {0.75f, 0.82f, 0.88f};
        p.life *= 0.5f;
        p.temperature = r.range(-85, -25);
        p.hazardKind = 2;
        p.hazard = r.range(0.2f, 0.6f);
        p.storm = int(Storm::Blizzard);
        p.cloudCover = r.range(0.4f, 0.75f);
        break;
    case Biome::Toxic:
        p.sea = 1;
        leafHue = r.range(0.12f, 0.28f);
        p.soil = hsv(leafHue, r.range(0.35f, 0.55f), r.range(0.34f, 0.46f));
        p.soil2 = hsv(leafHue - 0.08f, 0.5f, 0.35f);
        p.high = hsv(leafHue, 0.2f, 0.55f);
        p.shore = hsv(leafHue, 0.45f, 0.6f);
        p.hazardKind = 3;
        p.hazard = r.range(0.25f, 0.65f);
        p.storm = int(Storm::Acid);
        sky = hsv(r.range(0.18f, 0.3f), 0.5f, 1.0f);
        hazy = r.range(0.12f, 0.24f);
        hazeTint = hsv(0.2f, 0.4f, 1.0f);
        p.glow = r.range(0.1f, 0.5f);
        break;
    case Biome::Scorched:
        p.sea = 2;
        p.soil = hsv(r.range(0.0f, 0.06f), r.range(0.15f, 0.35f), r.range(0.2f, 0.3f));
        p.soil2 = hsv(0.02f, 0.5f, 0.28f);
        p.high = {0.3f, 0.27f, 0.26f};
        p.shore = {0.15f, 0.12f, 0.11f};
        p.mountain *= 1.4f;
        p.life *= 0.2f;
        p.temperature = r.range(110, 320);
        p.hazardKind = 1;
        p.hazard = r.range(0.5f, 0.9f);
        p.storm = int(Storm::Ash);
        sky = hsv(r.range(0.0f, 0.07f), 0.6f, 1.0f);
        hazy = r.range(0.15f, 0.3f);
        hazeTint = hsv(0.05f, 0.5f, 1.0f);
        break;
    case Biome::Fungal:
        p.sea = 1;
        leafHue = r.range(0.7f, 0.98f);
        p.soil = hsv(leafHue + r.range(-0.1f, 0.05f), r.range(0.25f, 0.5f), r.range(0.3f, 0.42f));
        p.soil2 = hsv(r.range(0.05f, 0.12f), 0.35f, 0.35f);
        p.high = hsv(leafHue, 0.15f, 0.55f);
        p.shore = hsv(leafHue + 0.1f, 0.3f, 0.6f);
        p.glow = r.range(0.3f, 0.9f);
        p.hazardKind = r.chance(0.5f) ? 3 : 0;
        p.hazard = p.hazardKind ? r.range(0.1f, 0.4f) : 0;
        p.storm = int(Storm::Spores);
        sky = hsv(r.range(0.45f, 0.9f), 0.45f, 1.0f);
        break;
    case Biome::Crystal:
        p.sea = r.chance(0.4f) ? 1 : 0;
        p.soil = hsv(r.unit(), r.range(0.1f, 0.3f), r.range(0.45f, 0.65f));
        p.soil2 = hsv(r.unit(), 0.3f, 0.5f);
        p.high = p.soil * 1.2f;
        p.shore = p.soil2;
        p.terrace = r.range(0.3f, 0.9f);
        p.glow = r.range(0.4f, 1.0f);
        p.life *= 0.6f;
        p.storm = int(Storm::Dust);
        sky = hsv(r.unit(), 0.45f, 1.0f);
        break;
    case Biome::Ocean:
        p.sea = 1;
        p.lift = r.range(-260, -170);
        p.soil = hsv(leafHue, r.range(0.4f, 0.6f), 0.42f);
        p.soil2 = hsv(0.1f, 0.4f, 0.5f);
        p.high = {0.55f, 0.56f, 0.55f};
        p.shore = hsv(r.range(0.08f, 0.15f), 0.25f, 0.86f);
        p.cloudCover = r.range(0.4f, 0.7f);
        p.storm = int(Storm::Rain);
        p.storminess *= 1.6f;
        break;
    case Biome::Barren:
        p.sea = 0;
        p.soil = hsv(r.range(0.0f, 0.12f), r.range(0.02f, 0.16f), r.range(0.36f, 0.6f));
        p.soil2 = p.soil * r.range(0.6f, 0.85f);
        p.high = p.soil * 1.15f;
        p.shore = p.soil;
        p.crater = r.range(0.6f, 1.0f);
        p.life = 0;
        p.cloudCover = 0;
        p.storm = 0;
        p.temperature = r.range(-150, -40);
        p.hazardKind = 4;
        p.hazard = r.range(0.1f, 0.35f);
        thick = hazy = 0;
        break;
    default: // Strange
        p.sea = r.chance(0.6f) ? 1 : 0;
        p.soil = hsv(r.unit(), r.range(0.4f, 0.75f), r.range(0.35f, 0.7f));
        p.soil2 = hsv(r.unit(), 0.6f, 0.5f);
        p.high = hsv(r.unit(), 0.4f, 0.75f);
        p.shore = hsv(r.unit(), 0.4f, 0.7f);
        p.terrace = r.chance(0.5f) ? 1.0f : 0.0f;
        p.canyon = r.chance(0.5f) ? 300.0f : 0.0f;
        p.weird = 1;
        p.glow = r.range(0.2f, 1.0f);
        p.storm = int(Storm::Spores);
        sky = hsv(r.unit(), 0.6f, 1.0f);
        break;
    }
    if (!p.sea)
        p.lift = std::max(p.lift, 0.0f) + 60.0f;
    p.rock = glm::mix(glm::vec3(0.42f, 0.4f, 0.38f), p.soil2, r.range(0.2f, 0.65f)) * r.range(0.75f, 1.0f);
    p.water = p.sea == 2 ? glm::vec3(1.0f, 0.32f, 0.06f) : hsv(b == Biome::Toxic ? r.range(0.2f, 0.4f) : r.range(0.48f, 0.62f), r.range(0.5f, 0.85f), r.range(0.16f, 0.30f));
    p.leaf = hsv(leafHue, r.range(0.5f, 0.8f), r.range(0.32f, 0.55f));
    p.leaf2 = hsv(leafHue + r.range(-0.12f, 0.12f), r.range(0.45f, 0.8f), r.range(0.4f, 0.7f));
    p.bloom = hsv(r.unit(), r.range(0.55f, 0.9f), r.range(0.75f, 1.0f));
    p.hide = hsv(r.unit(), r.range(0.15f, 0.6f), r.range(0.3f, 0.75f));
    p.hide2 = hsv(r.unit(), r.range(0.3f, 0.7f), r.range(0.4f, 0.8f));
    p.air = toLinear(sky) * (thick / p.airHeight);
    p.haze = toLinear(hazeTint) * (hazy / p.airHeight);
    p.clouds = glm::mix(glm::vec3(1.0f), sky, b == Biome::Lush || b == Biome::Ocean ? 0.0f : 0.3f);
    p.soilTexture = b == Biome::Lush || b == Biome::Fungal || b == Biome::Toxic ? r.pick(2) : (b == Biome::Scorched || b == Biome::Barren ? 1 + r.pick(2) : 2 + r.pick(2));
    p.rockTexture = r.pick(2);
    p.minerals = {int(Item::Iron), int(Item::Silica), int(r.chance(0.5f) ? Item::Copper : Item::Carbon), int(Item::Lumen)};
    if (b == Biome::Frozen)
        p.minerals[2] = int(Item::Ice);
    if (b == Biome::Crystal || b == Biome::Strange)
        p.minerals[2] = int(Item::Voidglass);
    return p;
}
} // namespace

glm::dvec3 StarSystem::toStar(double time) const
{
    const double a = time / kDaySeconds * 2.0 * kPi + double(at.key() % 628) * 0.01;
    return glm::normalize(glm::dvec3(std::cos(a), 0.22, std::sin(a)));
}

int StarSystem::nearest(const glm::dvec3& p, double* distance) const
{
    int best = -1;
    double d = 1e300;
    for (size_t i = 0; i < planets.size(); ++i)
        if (const double a = planets[i].altitude(p); a < d) {
            d = a;
            best = int(i);
        }
    if (distance)
        *distance = d;
    return best;
}

StarSystem systemOf(const SystemAddress& at)
{
    const Universe u = universeOf(at.universe);
    const uint64_t key = at.key();
    StarSystem s;
    s.at = at;
    s.name = makeName(hashOf(key, 7));
    s.starColor = starColour(key, &s.starPower) * u.light;
    s.starPower *= u.brightness;
    Rng r(hashOf(key, 8));
    s.piracy = clamp01(r.range(0.05f, 0.7f) * u.hostility);
    s.trade = r.range(0.3f, 1.0f);
    const int count = 3 + r.pick(4);
    double angle = r.range(0.0f, 6.28f);
    for (int i = 0; i < count; ++i) {
        const uint64_t seed = hashOf(key, 100, i);
        Rng q(hashOf(seed, 9));
        // Warm worlds near the star, cold ones far out, odd ones anywhere.
        const float warm = 1.0f - float(i) / float(std::max(count - 1, 1));
        Biome b;
        const float x = q.unit();
        if (warm > 0.75f)
            b = x < 0.4f ? Biome::Scorched : (x < 0.8f ? Biome::Desert : Biome::Crystal);
        else if (warm < 0.25f)
            b = x < 0.55f ? Biome::Frozen : (x < 0.75f ? Biome::Barren : (x < 0.9f ? Biome::Strange : Biome::Crystal));
        else
            b = x < 0.34f ? Biome::Lush : (x < 0.48f ? Biome::Ocean : (x < 0.62f ? Biome::Toxic : (x < 0.78f ? Biome::Fungal : (x < 0.9f ? Biome::Desert : Biome::Strange))));
        Planet p = makePlanet(seed, b, q.range(22000, 48000), u);
        angle += q.range(0.9f, 1.9f);
        const double away = 1.5e6 + double(i) * q.range(1.0e6f, 1.7e6f);
        p.center = {std::cos(angle) * away, q.range(-2.5e5f, 2.5e5f), std::sin(angle) * away};
        if (q.chance(0.22f))
            p.ring = p.radius * q.range(1.5f, 1.9f);
        s.planets.push_back(p);
        const int parent = int(s.planets.size()) - 1;
        const int moons = q.chance(0.55f) ? 1 + q.pick(2) : 0;
        for (int m = 0; m < moons; ++m) {
            const Biome mb = q.chance(0.65f) ? Biome::Barren : (q.chance(0.5f) ? Biome::Frozen : Biome::Fungal);
            Planet moon = makePlanet(hashOf(seed, 200, m), mb, q.range(8000, 14000), u);
            const double ma = q.range(0.0f, 6.28f), md = p.radius * q.range(5.0f, 8.0f) + m * 90000.0;
            moon.center = p.center + glm::dvec3(std::cos(ma) * md, q.range(-30000, 30000), std::sin(ma) * md);
            moon.parent = parent;
            s.planets.push_back(moon);
        }
    }
    const int home = r.pick(count > 1 ? 2 : 1); // the station keeps near one of the inner worlds
    int host = 0;
    for (int i = 0, n = 0; i < int(s.planets.size()); ++i)
        if (s.planets[size_t(i)].parent < 0 && n++ == home)
            host = i;
    const Planet& near = s.planets[size_t(host)];
    s.station = near.center + glm::normalize(glm::dvec3(r.range(-1, 1), 0.35, r.range(-1, 1))) * (near.radius * 2.6);
    s.stationName = makeName(hashOf(key, 11)) + " Station";
    const int belts = 2 + r.pick(3);
    for (int i = 0; i < belts; ++i) {
        const Planet& by = s.planets[size_t(r.pick(int(s.planets.size())))];
        const double ba = r.range(0.0f, 6.28f);
        s.belts.push_back({by.center + glm::dvec3(std::cos(ba), r.range(-0.2f, 0.2f), std::sin(ba)) * (by.radius * r.range(2.2f, 3.4f)), r.range(6000, 12000), hashOf(key, 300, i)});
    }
    return s;
}

SystemAddress startingSystem(uint64_t universe, int* planet)
{
    SystemAddress a;
    a.universe = universe;
    a.galaxy = firstGalaxy(universe);
    for (int i = 0;; ++i) {
        a.x = 40 + i % 16;
        a.z = 12 + i / 16;
        if (starsInSector(a) < 1)
            continue;
        const StarSystem s = systemOf(a);
        for (size_t p = 0; p < s.planets.size(); ++p)
            if (Biome(s.planets[p].biome) == Biome::Lush && s.planets[p].parent < 0 && s.planets[p].life > 0.6f &&
                s.planets[p].leaf.g > s.planets[p].leaf.r * 1.15f && s.planets[p].leaf.g > s.planets[p].leaf.b * 1.15f) {
                if (planet)
                    *planet = int(p);
                return a;
            }
    }
}

} // namespace farwake
