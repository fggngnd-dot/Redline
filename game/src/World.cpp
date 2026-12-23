#include "World.h"
#include "states/StateGround.h"

#include <string_view>

#include "coast/CoastFeatures.h"
#include "Random.h"
#include "map/MapPlaces.h"
#include "power/Substations.h"
#include "roads/RoadNetwork.h"
#include "services/Places.h"
#include "springfield/Houses.h"
#include "springfield/Springfield.h"
#include "springfield/Square.h"

#include <algorithm>
#include <queue>
#include <cmath>
#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>

namespace sandbox {

namespace {

// Smooth random hills of values in [0, 1], about one bump per `scale` units.
float valueNoise(glm::vec2 p, uint64_t seed)
{
    const glm::vec2 i = glm::floor(p), f = p - i;
    auto corner = [&](float dx, float dz) {
        return float(hashOf(seed, int64_t(i.x + dx), int64_t(i.y + dz)) >> 40) / float(1 << 24);
    };
    const glm::vec2 u = f * f * (3.0f - 2.0f * f);
    return glm::mix(glm::mix(corner(0, 0), corner(1, 0), u.x), glm::mix(corner(0, 1), corner(1, 1), u.x), u.y);
}

// Splits [lo, hi] into 1..maxPieces pieces, none narrower than minSize.
std::vector<float> splitRange(float lo, float hi, float minSize, int maxPieces, Random& rng)
{
    std::vector<float> cuts{lo};
    const int pieces = std::clamp(rng.range(1, maxPieces), 1, std::max(1, int((hi - lo) / minSize)));
    for (int i = 1; i < pieces; ++i) {
        const float even = lo + (hi - lo) * float(i) / float(pieces);
        cuts.push_back(even + rng.range(-0.12f, 0.12f) * (hi - lo) / float(pieces));
    }
    cuts.push_back(hi);
    return cuts;
}

constexpr float kUrbanThreshold = 0.12f;

bool cityLike(BlockKind k) { return k == BlockKind::Urban || k == BlockKind::Park; }

// The State of Kaskaw's counties and their towns (original names; Shy Town
// and Crook County are vvslov's). Positions in world metres.
struct TownDef {
    const char* name;
    int county;
    glm::vec2 centre;
    float radius, peak;
};
const char* const kCountyNames[] = {"Crook County", "Lark County", "Carver County", "Ironwood County", "Briar County",
                                    "Saltmarsh County"};
const TownDef kTowns[] = {
    {"Wrenfield", 1, {-1500, -5450}, 560, 0.6f},     {"Millbrook", 1, {-3600, -4600}, 340, 0.45f},
    {"Cedar Falls", 2, {-300, 5450}, 620, 0.62f},    {"Pike's Landing", 2, {2800, 4500}, 380, 0.45f},
    {"Fairhaven", 3, {-3950, -600}, 680, 0.66f},     {"Garnet", 3, {-4550, 2650}, 300, 0.42f},
    {"Redwater", 4, {-3200, 4550}, 480, 0.55f},      {"Port Halcyon", 5, {5950, 300}, 430, 0.6f},
    {"Sable Creek", 5, {5650, -1800}, 300, 0.42f},
};
// Island towns (island shape milestone 5), placed in the 20 km world: they
// level only their own island's ground.
const TownDef kIsleTowns[] = {
    {"Deadbolt", 2, {5330, 5000}, 380, 0.52f},     // Master Key, the end of the Lost Keys
    {"Kitty Squawk", 5, {7125, 850}, 230, 0.4f},   // Okay-Coke Island, over Halcyon Inlet from the port
    {"Dam Fine", 5, {3440, -2700}, 210, 0.34f},    // Eager Beaver Island's sheltered east shore
};
// Seats: the first town of each county (Shy Town for Crook).
const int kSeatTown[] = {-1, 0, 2, 4, 6, 7};

} // namespace

WorldSettings WorldSettings::springfield(uint64_t seed, int year)
{
    WorldSettings s;
    s.seed = seed;
    s.year = year;
    s.town = Town::Springfield;
    s.chunksPerSide = springfield::kBlocks / s.blocksPerChunk;
    s.blockSize = springfield::kPitch - s.laneWidth * 4.0f;
    return s;
}

void World::foundSpringfield()
{
    m_springfield = std::make_unique<springfield::Map>(m_s.year);
    const glm::vec2 square = m_origin + glm::vec2(float(springfield::kSquareLine) * pitch() + roadWidth() * 0.5f);
    m_settlements.push_back({"Springfield", square, 6000.0f, 1.0f, true, 0});
    m_counties.push_back({"Greene County", square});
    m_island = std::make_unique<Island>(m_s.seed, m_origin, sizeMetres(),
                                        Island::Inland([&](glm::vec2 p) { return m_springfield->height(p - square); }));
}

void World::foundState()
{
    auto ground = states::makeGround(m_s.state, m_s.seed);
    // Its city first (World::settlements().front() is always the big city), then its towns.
    // (The cities are names only for now: their streets and buildings come in S5/S6.)
    // Each town settles on the nearest low, open ground to where the plan puts it (a valley
    // floor, a river's bottoms or a coastal plain), so its streets only ease the hills back.
    const Island shape(Island::OfState{}, m_s.seed, m_origin, sizeMetres(), ground, {}, false);
    std::vector<Island::FlatArea> flats;
    std::vector<std::pair<glm::vec2, float>> taken;
    for (const states::StatePlace& p : ground->places()) {
        glm::vec2 at = p.centre;
        if (p.isCity && p.radius > 0.0f) {
            // A city stands where the plan puts it (St. Lose: its river's mouth); only the low
            // ground there is brought to street level, the bluffs keep their shape.
            Island::FlatArea f;
            f.centre = at;
            f.radius = p.radius;
            f.margin = 500.0f;
            f.lowOnly = 9.0f;
            flats.push_back(f);
        } else if (p.radius > 0.0f) {
            at = settleTown(*ground, shape, p.centre, p.radius, taken);
            taken.push_back({at, p.radius});
            Island::FlatArea f;
            f.centre = at;
            f.radius = p.radius * 0.8f;
            f.margin = 650.0f;
            flats.push_back(f);
        }
        if (p.isCity)
            taken.push_back({at, kCityRoom}); // kept clear for the city to come (S5/S6)
        m_settlements.push_back({p.name, at, p.radius, p.peak, p.isCity, p.county});
    }
    for (size_t k = 0; k < ground->counties().size(); ++k) {
        glm::vec2 seat = m_settlements.front().centre;
        for (const Settlement& t : m_settlements)
            if (size_t(t.county) == k) {
                seat = t.centre;
                break;
            }
        m_counties.push_back({ground->counties()[k], seat});
    }
    m_island = std::make_unique<Island>(Island::OfState{}, m_s.seed, m_origin, sizeMetres(), std::move(ground), std::move(flats));
    growStateCounties();
    if (m_s.state == states::State::Mittengan) {
        // Debtroit's waterfront: straight south (+z) from its centre to the shore.
        // Main Line Avenue runs on the street line nearest the city's centre.
        glm::vec2 c = m_settlements.front().centre;
        c.x = m_origin.x + std::round((c.x - m_origin.x - roadWidth() * 0.5f) / pitch()) * pitch() + roadWidth() * 0.5f;
        m_cityFront = c;
        for (float t = 0.0f; t < 2500.0f; t += 10.0f)
            if (m_island->shoreDistance(c + glm::vec2(0.0f, t)) < 0.0f) {
                m_cityFront = c + glm::vec2(0.0f, t - 10.0f);
                break;
            }
    }
    if (m_s.state == states::State::Mittengan && m_settlements.front().radius > 0.0f)
        placeDebtroitLandmarks();

    // St. Lose's arch stands on the levee park, its legs along the right bank of the Big Muddy
    // across from the downtown streets' end, like the real one over the Mississippi.
    const Settlement& city = m_settlements.front();
    if (m_s.state == states::State::Misery && city.isCity && city.radius > 0.0f) {
        const Island::River* river = nullptr;
        float best = 1e9f;
        for (const Island::River& r : m_island->rivers())
            for (const glm::vec2& q : r.points)
                if (r.halfWidth > 60.0f && glm::distance(q, city.centre) < best) {
                    best = glm::distance(q, city.centre);
                    river = &r;
                }
        const float coreX = city.centre.x - 150.0f;
        for (size_t i = 0; river && i + 1 < river->points.size(); ++i) {
            const glm::vec2 a = river->points[i], e = river->points[i + 1];
            if ((a.x - coreX) * (e.x - coreX) > 0.0f)
                continue;
            const glm::vec2 d = glm::normalize(e - a);
            const glm::vec2 at = a + (e - a) * ((coreX - a.x) / (e.x - a.x));
            LandmarkPlacement p;
            p.id = LandmarkId::RiverArch;
            p.name = "The River Arch";
            p.centre = at + glm::vec2(-d.y, d.x) * (river->halfWidth + 95.0f);
            claimLandmark(p, {200.0f, 50.0f});
            // The old courthouse up the hill from it, on the same axis (as in St. Louis, where the
            // arch frames the Old Courthouse's dome from the river).
            LandmarkPlacement ch;
            ch.id = LandmarkId::OldCourthouse;
            ch.name = "The Old Courthouse";
            ch.centre = p.centre + glm::vec2(-d.y, d.x) * 240.0f;
            claimLandmark(ch, {60.0f, 60.0f});
            break;
        }
    }
}

// Debtroit's skyline (S6 D3, reference board: Debtroit reference board doc): the glass cluster
// on the waterfront east of Main Line Avenue, the 1920s towers round the core, and the gilded
// tower at the uptown centre. Each stands on its own block (centres snapped to the blocks).
void World::placeDebtroitLandmarks()
{
    auto blockCentre = [&](glm::vec2 p) {
        const int bx = blockX(p.x), bz = blockZ(p.y);
        return blockMin(bx, bz) + glm::vec2(m_s.blockSize * 0.5f);
    };
    const glm::vec2 front = m_cityFront, core = front + glm::vec2(0.0f, -520.0f), upper = front + glm::vec2(0.0f, -2100.0f);
    const float p = pitch();
    struct Place {
        LandmarkId id;
        const char* name;
        glm::vec2 at;
        glm::vec2 size;
    };
    // Harbor Center: three blocks square, its south edge a block in from the water's edge.
    glm::vec2 harbor = blockCentre(front + glm::vec2(2.0f * p, 0.0f));
    for (int i = 0; i < 12 && m_island->shoreDistance(harbor + glm::vec2(0.0f, 1.6f * p)) < 20.0f; ++i)
        harbor.y -= p;
    const Place places[] = {
        {LandmarkId::HarborCenter, "Harbor Center", harbor, {200.0f, 200.0f}},
        {LandmarkId::BeaconTower, "Beacon Tower", blockCentre(core + glm::vec2(-1.0f * p, -1.0f * p)), {60.0f, 60.0f}},
        {LandmarkId::BankersHall, "Bankers' Hall", blockCentre(core + glm::vec2(-2.0f * p, 1.0f * p)), {60.0f, 60.0f}},
        {LandmarkId::SpireCenter, "Spire Center", blockCentre(core + glm::vec2(1.0f * p, -2.0f * p)), {60.0f, 60.0f}},
        {LandmarkId::GildedBuilding, "Gilded Building", blockCentre(upper + glm::vec2(1.0f * p, 0.0f)), {60.0f, 60.0f}},
        // Out west in the old station quarter, the station faces the water down its own drive.
        {LandmarkId::CentralStation, "Central Station", blockCentre(front + glm::vec2(-17.0f * p, -4.0f * p)) + glm::vec2(39.0f, 0.0f), {150.0f, 230.0f}},
        // Out east, the market quarter's sheds.
        {LandmarkId::MarketSheds, "Market Sheds", blockCentre(front + glm::vec2(11.0f * p, -19.0f * p)) + glm::vec2(39.0f, 39.0f), {150.0f, 150.0f}},
        // The two stadiums east of Main Line Avenue between the circus and downtown.
        {LandmarkId::Ballpark, "The Ballpark", blockCentre(circusPark() + glm::vec2(4.0f * p, 3.0f * p)), {230.0f, 230.0f}},
        {LandmarkId::DomeStadium, "Harbor Dome", blockCentre(circusPark() + glm::vec2(4.0f * p, 6.0f * p)), {230.0f, 230.0f}},
    };
    // Circus Park: a half each side of Main Line Avenue, the blocks inside the arc north of the
    // cross street (World::debtroitBlock keeps them park; the streets inside each half close).
    for (const float side : {-1.0f, 1.0f}) {
        LandmarkPlacement l;
        l.id = LandmarkId::CircusPark;
        l.name = "Circus Park";
        l.centre = circusPark() + glm::vec2(side * 78.0f, -78.0f);
        claimLandmark(l, {80.0f, 140.0f});
    }
    for (const Place& q : places) {
        if (m_island->shoreDistance(q.at) < 60.0f || std::abs(m_island->heightAt(q.at)) > 1.0f)
            continue; // (never out on the beach or the water)
        LandmarkPlacement l;
        l.id = q.id;
        l.name = q.name;
        l.centre = q.at;
        claimLandmark(l, q.size);
    }
}

void World::foundKaskaw()
{
    const WorldSettings& s = m_s;
    const float size = sizeMetres();

    // Shy Town: its heart is The Ring (the Loop), at map (690, 630).
    Settlement shy;
    shy.name = "Shy Town";
    shy.centre = shytown::toWorld({690, 630}, m_origin);
    shy.radius = 3600.0f;
    shy.peak = 1.0f;
    shy.isCity = true;
    shy.county = 0;
    m_settlements.push_back(shy);
    for (const TownDef& t : kTowns) // (centres placed in the 15 km world: grown with the state)
        m_settlements.push_back({t.name, shytown::growState(t.centre), t.radius, t.peak, false, t.county});
    for (const TownDef& t : kIsleTowns)
        m_settlements.push_back({t.name, t.centre, t.radius, t.peak, false, t.county});
    for (int k = 0; k < 6; ++k)
        m_counties.push_back({kCountyNames[k], k == 0 ? shy.centre : shytown::growState(kTowns[kSeatTown[k]].centre)});

    // Flat ground for the city and every town; hills and mountains elsewhere.
    std::vector<Island::FlatArea> flat;
    flat.push_back({shytown::toWorld({-20, -20}, m_origin), shytown::toWorld({1020, 1420}, m_origin), 700.0f});
    // Towns: a ragged round patch each. The four up in the Ironbacks sit in
    // valleys of their own that open out to the low country (drawn head ->
    // town -> mouth, in the 15 km layout like the centres).
    struct TownValley {
        const char* town;
        std::vector<glm::vec2> path;
        float rise;
    };
    const TownValley valleys[] = {
        {"Millbrook", {{-4250, -4050}, {-3600, -4600}, {-3050, -4950}, {-2450, -5300}}, 70.0f},
        {"Fairhaven", {{-4560, -1050}, {-3950, -600}, {-3050, -420}, {-2250, -260}}, 85.0f},
        {"Garnet", {{-5300, 2480}, {-4550, 2650}, {-3800, 2860}, {-3350, 3000}}, 60.0f},
        {"Redwater", {{-3980, 3900}, {-3200, 4550}, {-2750, 4850}, {-2250, 5150}}, 50.0f},
    };
    for (const TownDef& t : kTowns) {
        Island::FlatArea f{};
        f.centre = shytown::growState(t.centre);
        f.radius = t.radius * 1.15f;
        f.min = f.centre - glm::vec2(f.radius);
        f.max = f.centre + glm::vec2(f.radius);
        f.margin = 500.0f;
        for (const TownValley& v : valleys)
            if (std::string_view(v.town) == t.name) {
                for (const glm::vec2& q : v.path)
                    f.valley.push_back(shytown::growState(q));
                f.valleyRise = v.rise;
                f.along = glm::normalize(f.valley.back() - f.valley.front());
                f.across = 0.4f;
            }
        flat.push_back(std::move(f));
    }
    for (const TownDef& t : kIsleTowns) {
        Island::FlatArea f{};
        f.centre = t.centre;
        f.radius = t.radius * 0.9f;
        f.min = f.centre - glm::vec2(f.radius);
        f.max = f.centre + glm::vec2(f.radius);
        f.margin = 160.0f;
        f.isleOnly = true;
        flat.push_back(std::move(f));
    }
    // Kaskaw Point: the nuclear plant's site is graded flat (Plant.h).
    flat.push_back({shytown::toWorld({1715, 820}, m_origin), shytown::toWorld({1865, 940}, m_origin), 250.0f});
    m_island = std::make_unique<Island>(s.seed, m_origin, size, std::move(flat));

    // Landmarks claim the blocks under them.
    for (const LandmarkSite& site : shytown::landmarks()) {
        if (s.year > 0 && s.year < shytown::landmarkYear(site.id))
            continue; // not built yet
        LandmarkPlacement p;
        p.id = site.id;
        p.name = site.name;
        p.centre = shytown::toWorld(site.map, m_origin);
        claimLandmark(p, site.size);
    }

}

void World::claimLandmark(LandmarkPlacement p, glm::vec2 size)
{
    {
        const glm::vec2 half = size * 0.5f + glm::vec2(8.0f);
        // Blocks whose centres fall inside the footprint.
        auto centreX = [&](int bx) { return m_origin.x + float(bx) * pitch() + roadWidth() + m_s.blockSize * 0.5f; };
        auto centreZ = [&](int bz) { return m_origin.y + float(bz) * pitch() + roadWidth() + m_s.blockSize * 0.5f; };
        const int cbx = blockX(p.centre.x), cbz = blockZ(p.centre.y);
        p.bx0 = p.bx1 = cbx;
        p.bz0 = p.bz1 = cbz;
        for (int bx = cbx - 6; bx <= cbx + 6; ++bx)
            if (std::abs(centreX(bx) - p.centre.x) < half.x) {
                p.bx0 = std::min(p.bx0, bx);
                p.bx1 = std::max(p.bx1, bx);
            }
        for (int bz = cbz - 6; bz <= cbz + 6; ++bz)
            if (std::abs(centreZ(bz) - p.centre.y) < half.y) {
                p.bz0 = std::min(p.bz0, bz);
                p.bz1 = std::max(p.bz1, bz);
            }
        p.min = blockMin(p.bx0, p.bz0);
        p.max = blockMin(p.bx1, p.bz1) + glm::vec2(m_s.blockSize);
        p.anchorX = std::clamp(cbx, p.bx0, p.bx1);
        p.anchorZ = std::clamp(cbz, p.bz0, p.bz1);
        m_landmarks.push_back(p);
    }

}

World::World(const WorldSettings& s) : m_s(s)
{
    m_origin = glm::vec2(-sizeMetres() * 0.5f);
    if (s.town == Town::Springfield)
        foundSpringfield();
    else if (s.state != states::State::Kaskaw)
        foundState();
    else
        foundKaskaw();
    classifyBlocks();
    layRoads();
    if (kaskaw())
        layEl();
    else if (m_s.state == states::State::Mittengan)
        layDebtroitLoop();
    // The expressways and highways, then the city and town blocks their
    // corridors cut through (before the hand-built places pick their plots).
    m_roads = std::make_unique<roads::RoadNetwork>(*this);
    // Cut and fill the ground along them (one pass: carve() picks the nearest route).
    m_island->reshape(m_origin, m_origin + glm::vec2(sizeMetres()), [&](glm::vec2 p, float h) { return m_roads->carve(p, h); });
    // The coast's landmarks, found on the carved ground (the sea cave cuts its own channel).
    m_coast = std::make_unique<coast::Coast>(*this);
    if (kaskaw())
        m_coast->carve(*m_island);
    {
        const int n = blocksPerSide();
        for (int bz = 0; bz < n; ++bz)
            for (int bx = 0; bx < n; ++bx) {
                BlockInfo& b = m_blocks[size_t(bz) * size_t(n) + size_t(bx)];
                if (cityLike(b.kind) && m_roads->blockOnCorridor(bx, bz, 2.0f))
                    b.kind = BlockKind::Corridor;
            }
        // Streets that would sit too low over a trench, or run along one, are
        // closed: the whole stretch between two crossings, so traffic, parked
        // cars and crews all see a dead end (RoadNetwork::streetOverTrench).
        const float rw = roadWidth(), pitch = this->pitch();
        std::vector<size_t> closeX, closeZ;
        for (int line = 1; line < n; ++line)
            for (int k = 0; k < n; ++k)
                for (int axis = 0; axis < 2; ++axis) {
                    const Strip& s = axis == 0 ? m_stripsX[size_t(line) * size_t(n) + size_t(k)] : m_stripsZ[size_t(line) * size_t(n) + size_t(k)];
                    if (s.kind != RoadKind::Street)
                        continue;
                    // axis 0: along X at line z, block column k; axis 1: along Z at line x, block row k.
                    const glm::vec2 c = m_origin + (axis == 0 ? glm::vec2(float(k), float(line)) : glm::vec2(float(line), float(k))) * pitch;
                    bool cut = false;
                    for (float a = rw + 1.0f; a < pitch - 1.0f && !cut; a += 2.0f)
                        for (float across : {1.0f, rw * 0.5f, rw - 1.0f}) {
                            const glm::vec2 p = c + (axis == 0 ? glm::vec2(a, across) : glm::vec2(across, a));
                            if (m_roads->streetOverTrench(p) == roads::RoadNetwork::Over::Cut) {
                                cut = true;
                                break;
                            }
                        }
                    if (cut)
                        (axis == 0 ? closeX : closeZ).push_back(size_t(line) * size_t(n) + size_t(k));
                }
        // A crossing over a shallow trench: close every stretch into it.
        for (int lz = 1; lz < n; ++lz)
            for (int lx = 1; lx < n; ++lx) {
                const glm::vec2 c = m_origin + glm::vec2(float(lx), float(lz)) * pitch;
                bool cut = false;
                for (float u : {1.0f, rw * 0.5f, rw - 1.0f})
                    for (float v : {1.0f, rw * 0.5f, rw - 1.0f})
                        cut = cut || (intersectionKind(lx, lz) == RoadKind::Street &&
                                      m_roads->streetOverTrench(c + glm::vec2(u, v)) == roads::RoadNetwork::Over::Cut);
                if (!cut)
                    continue;
                if (lx - 1 >= 0) closeX.push_back(size_t(lz) * size_t(n) + size_t(lx - 1));
                closeX.push_back(size_t(lz) * size_t(n) + size_t(lx));
                if (lz - 1 >= 0) closeZ.push_back(size_t(lx) * size_t(n) + size_t(lz - 1));
                closeZ.push_back(size_t(lx) * size_t(n) + size_t(lz));
            }
        std::sort(closeX.begin(), closeX.end());
        closeX.erase(std::unique(closeX.begin(), closeX.end()), closeX.end());
        std::sort(closeZ.begin(), closeZ.end());
        closeZ.erase(std::unique(closeZ.begin(), closeZ.end()), closeZ.end());
        for (size_t i : closeX)
            m_stripsX[i].kind = RoadKind::None;
        for (size_t i : closeZ)
            m_stripsZ[i].kind = RoadKind::None;
        m_streetsClosed = int(closeX.size() + closeZ.size());
    }
    findPlaceSites();
}

World::~World() = default;

glm::vec2 World::settleTown(const states::StateGround& ground, const Island& shape, glm::vec2 want, float radius,
                            const std::vector<std::pair<glm::vec2, float>>& taken)
{
    auto height = [&](glm::vec2 p) { return ground.height(p, shape.mainlandDistance(p)); };
    glm::vec2 best = want;
    float bestScore = 1e30f;
    constexpr float kStep = 150.0f, kReach = 2700.0f;
    for (float dz = -kReach; dz <= kReach; dz += kStep)
        for (float dx = -kReach; dx <= kReach; dx += kStep) {
            const float moved = std::sqrt(dx * dx + dz * dz);
            if (moved > kReach)
                continue;
            const glm::vec2 c = want + glm::vec2(dx, dz);
            if (shape.mainlandDistance(c) < radius * 0.6f + 120.0f)
                continue; // on dry land, back from the shore
            bool crowded = false;
            for (const auto& [o, or_] : taken)
                crowded = crowded || glm::distance(c, o) < radius + or_ + 900.0f;
            if (crowded)
                continue; // its own country round it, not another town's edge
            const states::StateGround::RiverNear r = ground.nearestRiver(c);
            if (r.distance < r.halfWidth + 70.0f)
                continue; // beside the river, not in it
            const float h = height(c);
            if (h < 0.4f)
                continue; // dry
            // The ground round it: how far it would have to ease down (a rough, hilly ring
            // is a poor site), and a little for every metre it moves from the plan.
            float rise = 0.0f, wet = 0.0f;
            for (int k = 0; k < 8; ++k) {
                const float a = float(k) * 0.785398f;
                const glm::vec2 q = c + radius * 0.8f * glm::vec2(std::cos(a), std::sin(a));
                const float hq = height(q);
                rise = std::max(rise, hq);
                wet += hq < 0.2f ? 1.0f : 0.0f;
            }
            const float score = rise + std::max(0.0f, h - 14.0f) * 4.0f + wet * 6.0f + moved * 0.01f; // low ground first
            if (score < bestScore) {
                bestScore = score;
                best = c;
            }
        }
    return best;
}

CoastTown World::coastTownAt(glm::vec2 p) const
{
    const Settlement* t = settlementAt(p);
    if (!t)
        return CoastTown::None;
    if (t->name == "Deadbolt")
        return CoastTown::Deadbolt;
    if (t->name == "Kitty Squawk")
        return CoastTown::KittySquawk;
    if (t->name == "Dam Fine")
        return CoastTown::DamFine;
    return CoastTown::None;
}

bool World::lotGrid(int bx, int bz, std::vector<float>& xs, std::vector<float>& zs, bool& houses, bool& industrial) const
{
    // Must cut exactly as planBlock does (same random stream).
    const BlockInfo* in = info(bx, bz);
    if (in->kind != BlockKind::Urban || (m_springfield && springfield::onSquare(bx, bz)))
        return false; // (the square's blocks have their own lots: springfield/Square.h)
    const DistrictKind style = styleOf(in);
    const glm::vec2 lo = blockMin(bx, bz);
    Random rng(hashOf(m_s.seed, 1, legacyBlock(bx), legacyBlock(bz)));
    houses = style == DistrictKind::Bungalow || (in->district < 0 && in->style < 0 && in->density < 0.3f);
    // The island towns are all houses and little shops (coast/CoastHouses.h).
    if (in->district < 0 && coastTownAt(lo + glm::vec2(m_s.blockSize * 0.5f)) != CoastTown::None)
        houses = true;
    industrial = style == DistrictKind::Industrial;
    const float sw = m_s.sidewalkWidth;
    const float minLot = houses ? 12.0f : industrial ? 26.0f : 14.0f;
    const int maxPieces = houses ? 4 : industrial ? 2 : 3;
    if (m_springfield && !industrial) {
        // As the town was platted: two rows of narrow, deep lots back to back, fronting the streets that
        // are there (the longer, east-west ones for choice).
        const bool alongX = roadX(bx, bz) != RoadKind::None || roadX(bx, bz + 1) != RoadKind::None ||
                            (roadZ(bx, bz) == RoadKind::None && roadZ(bx + 1, bz) == RoadKind::None);
        const int across = houses ? rng.range(4, 6) : in->density > 0.45f ? rng.range(3, 6) : rng.range(2, 4);
        auto cut = [&](float lo2, float hi2, int pieces, float wander) {
            std::vector<float> v{lo2};
            for (int i = 1; i < pieces; ++i)
                v.push_back(lo2 + (hi2 - lo2) * (float(i) + rng.range(-wander, wander)) / float(pieces));
            v.push_back(hi2);
            return v;
        };
        const float w = m_s.blockSize - sw;
        xs = cut(lo.x + sw, lo.x + w, alongX ? across : 2, alongX && !houses ? 0.18f : 0.04f);
        zs = cut(lo.y + sw, lo.y + w, alongX ? 2 : across, !alongX && !houses ? 0.18f : 0.04f);
        return true;
    }
    xs = splitRange(lo.x + sw, lo.x + m_s.blockSize - sw, minLot, maxPieces, rng);
    zs = splitRange(lo.y + sw, lo.y + m_s.blockSize - sw, minLot, maxPieces, rng);
    if (houses && in->district < 0 && coastTownAt(lo + glm::vec2(m_s.blockSize * 0.5f)) != CoastTown::None) {
        // Island towns are close-built: cottage lots 11-16 m wide, never a whole-block house.
        for (std::vector<float>* v : {&xs, &zs}) {
            std::vector<float> fine{v->front()};
            for (size_t i = 0; i + 1 < v->size(); ++i) {
                const float a = (*v)[i], b = (*v)[i + 1];
                const int n = std::max(1, int(std::round((b - a) / 13.5f)));
                for (int k = 1; k <= n; ++k)
                    fine.push_back(a + (b - a) * float(k) / float(n));
            }
            v->swap(fine);
        }
    }
    return true;
}

PlaceSite World::bestPlot(glm::vec2 want, float minWidth, float maxWidth, float minDepth, float maxDepth,
                          const std::vector<std::pair<int, int>>& used, bool allowIndustrial) const
{
    // Whole lots along one side of a block, facing a street, as close to
    // `want` as possible and as snug a fit as possible.
    const int cbx = blockX(want.x), cbz = blockZ(want.y);
    PlaceSite best;
    float bestScore = 1e30f;
    for (int r = 0; r <= 8 && !best.valid(); ++r)
        for (int bz = cbz - r; bz <= cbz + r; ++bz)
            for (int bx = cbx - r; bx <= cbx + r; ++bx) {
                if (std::max(std::abs(bx - cbx), std::abs(bz - cbz)) != r)
                    continue;
                if (std::find(used.begin(), used.end(), std::pair{bx, bz}) != used.end())
                    continue;
                std::vector<float> xs, zs;
                bool houses = false, industrial = false;
                if (!lotGrid(bx, bz, xs, zs, houses, industrial) || (industrial && !allowIndustrial))
                    continue;
                const int nx = int(xs.size()) - 1, nz = int(zs.size()) - 1;
                const float lotGap = houses && !m_springfield ? 2.5f : 0.25f;
                for (int facing = 0; facing < 4; ++facing) {
                    const bool street = facing == 0 ? roadX(bx, bz) == RoadKind::Street
                                      : facing == 1 ? roadX(bx, bz + 1) == RoadKind::Street
                                      : facing == 2 ? roadZ(bx, bz) == RoadKind::Street
                                                    : roadZ(bx + 1, bz) == RoadKind::Street;
                    if (!street)
                        continue;
                    // Along the street: cells a0..a1; back from it: the first `deep` cells.
                    const bool alongX = facing <= 1;
                    const int nAlong = alongX ? nx : nz, nDeep = alongX ? nz : nx;
                    const auto& along = alongX ? xs : zs;
                    const auto& deepCuts = alongX ? zs : xs;
                    const bool fromLow = facing == 0 || facing == 2;
                    for (int a0 = 0; a0 < nAlong; ++a0)
                        for (int a1 = a0; a1 < nAlong; ++a1)
                            for (int deep = 1; deep <= nDeep; ++deep) {
                                const float w = along[size_t(a1 + 1)] - along[size_t(a0)] - 2.0f * lotGap;
                                const int d0 = fromLow ? 0 : nDeep - deep, d1 = fromLow ? deep - 1 : nDeep - 1;
                                float d = deepCuts[size_t(d1 + 1)] - deepCuts[size_t(d0)] - 2.0f * lotGap;
                                // Springfield's lots run back half a block: a place takes the front, its yard the rest.
                                const float nearer = deep > 1 ? std::abs(deepCuts[size_t(fromLow ? deep - 1 : nDeep - deep + 1)] - deepCuts[size_t(fromLow ? 0 : nDeep)]) - 2.0f * lotGap : 0.0f;
                                const float yard = m_springfield && nearer < minDepth ? std::max(d - maxDepth, 0.0f) : 0.0f;
                                d -= yard;
                                if (w < minWidth || w > maxWidth || d < minDepth || d > maxDepth)
                                    continue;
                                PlaceSite s;
                                s.bx = bx;
                                s.bz = bz;
                                s.facing = facing;
                                if (alongX) {
                                    s.i0 = a0; s.i1 = a1; s.j0 = d0; s.j1 = d1;
                                } else {
                                    s.j0 = a0; s.j1 = a1; s.i0 = d0; s.i1 = d1;
                                }
                                s.x0 = xs[size_t(s.i0)] + lotGap;
                                s.x1 = xs[size_t(s.i1 + 1)] - lotGap;
                                s.z0 = zs[size_t(s.j0)] + lotGap;
                                s.z1 = zs[size_t(s.j1 + 1)] - lotGap;
                                (facing == 0 ? s.z1 : facing == 1 ? s.z0 : facing == 2 ? s.x1 : s.x0) += fromLow ? -yard : yard;
                                const glm::vec2 mid{(s.x0 + s.x1) * 0.5f, (s.z0 + s.z1) * 0.5f};
                                const float score = glm::length(mid - want) + 3.0f * ((w - minWidth) + (d - minDepth));
                                if (score < bestScore) {
                                    bestScore = score;
                                    best = s;
                                    best.id = PlaceId(0); // marks it found (the caller sets the real id)
                                }
                            }
                }
            }
    return best;
}

void World::findPlaceSites()
{
    // Each place goes on the plot nearest where the map draft puts it that
    // fits it: whole lots along one side of a block, facing a street, one
    // place per block.
    m_sites.assign(size_t(kPlaceCount), PlaceSite{});
    if (neighbourState())
        return; // the named places, substations and yards are Kaskaw's (each state gets its own later)
    std::vector<std::pair<int, int>> used;
    for (int k = 0; k < kPlaceCount; ++k) {
        const PlaceInfo& pi = placeCatalog()[k];
        PlaceSite best = bestPlot(fromDraft(pi.map), pi.minWidth, pi.maxWidth, pi.minDepth, pi.maxDepth,
                                  used, false);
        if (best.valid()) {
            best.id = pi.id;
            m_sites[size_t(k)] = best;
            used.push_back({best.bx, best.bz});
        }
    }
    // The power substations (power/Substations.h): a fenced yard each. In
    // Shy Town they take a plot in a block (industrial ones too); out in the
    // counties they stand on the flattest open ground near the map's spot.
    for (const power::SubstationDef& def : power::substationDefs()) {
        UtilitySite u;
        u.want = fromDraft(def.map);
        u.name = def.name;
        const glm::vec2 half = power::kYardHalf;
        const bool inCity = def.map.x >= 0.0f && def.map.y >= 0.0f && def.map.x <= shytown::kMapWidth &&
                            def.map.y <= shytown::kMapHeight;
        if (inCity) {
            PlaceSite plot = bestPlot(u.want, half.x * 2.0f + 2.0f, 70.0f, half.y * 2.0f + 2.0f, 60.0f, used, true);
            if (plot.valid()) {
                plot.id = PlaceId::None;
                u.plot = plot;
                u.urban = true;
                u.centre = {(plot.x0 + plot.x1) * 0.5f, (plot.z0 + plot.z1) * 0.5f};
                // The yard's gate faces the street.
                u.yaw = plot.facing == 0 ? glm::pi<float>() : plot.facing == 1 ? 0.0f : plot.facing == 2 ? -glm::half_pi<float>()
                                                                                                    : glm::half_pi<float>();
                used.push_back({plot.bx, plot.bz});
            }
        }
        if (!u.urban) {
            // Open country: the flattest dry spot within ~300 m, off the roads.
            float bestScore = 1e30f;
            for (int iz = -12; iz <= 12; ++iz)
                for (int ix = -12; ix <= 12; ++ix) {
                    const glm::vec2 c = u.want + glm::vec2(float(ix), float(iz)) * 25.0f;
                    const int bx = blockX(c.x), bz = blockZ(c.y);
                    const glm::vec2 lo = blockMin(bx, bz);
                    const float r = std::max(half.x, half.y) + 3.0f;
                    if (c.x - r < lo.x || c.y - r < lo.y || c.x + r > lo.x + m_s.blockSize || c.y + r > lo.y + m_s.blockSize)
                        continue; // on or across a road
                    const BlockKind k = blockKind(bx, bz);
                    if (k == BlockKind::Water || k == BlockKind::River || k == BlockKind::Landmark || k == BlockKind::Urban)
                        continue;
                    float lo2 = 1e9f, hi2 = -1e9f;
                    for (int s = 0; s < 9; ++s) {
                        const glm::vec2 q = c + glm::vec2(float(s % 3 - 1) * half.x, float(s / 3 - 1) * half.y);
                        const float h = groundHeight(q);
                        lo2 = std::min(lo2, h);
                        hi2 = std::max(hi2, h);
                    }
                    if (lo2 < kWaterLevel + 1.0f)
                        continue;
                    const float score = (hi2 - lo2) * 40.0f + glm::length(c - u.want) * 0.05f;
                    if (score < bestScore) {
                        bestScore = score;
                        u.centre = c;
                    }
                }
            if (bestScore > 1e29f)
                u.centre = u.want;
            // Gate toward the nearest road (the block edge it's closest to).
            const glm::vec2 lo = blockMin(blockX(u.centre.x), blockZ(u.centre.y));
            const float dx0 = u.centre.x - lo.x, dx1 = lo.x + m_s.blockSize - u.centre.x;
            const float dz0 = u.centre.y - lo.y, dz1 = lo.y + m_s.blockSize - u.centre.y;
            const float m = std::min({dx0, dx1, dz0, dz1});
            u.yaw = m == dz0 ? glm::pi<float>() : m == dz1 ? 0.0f : m == dx0 ? -glm::half_pi<float>() : glm::half_pi<float>();
        }
        m_utility.push_back(u);
    }
    // Gas stations (the map draft's): a forecourt plot in a block, off an
    // ordinary street. Only in Shy Town; skipped where nothing fits nearby.
    for (const map::DraftPlace& dp : map::draftPlaces()) {
        if (std::string(dp.type) != "Gas station")
            continue;
        if (dp.map.x < 0.0f || dp.map.y < 0.0f || dp.map.x > shytown::kMapWidth || dp.map.y > shytown::kMapHeight)
            continue;
        FuelSite f;
        f.name = dp.name;
        f.want = fromDraft(dp.map);
        PlaceSite plot = bestPlot(f.want, 26.0f, 52.0f, 22.0f, 42.0f, used, false);
        if (!plot.valid() || glm::length(glm::vec2((plot.x0 + plot.x1) * 0.5f, (plot.z0 + plot.z1) * 0.5f) - f.want) > 260.0f)
            continue;
        plot.id = PlaceId::None;
        f.plot = plot;
        f.centre = {(plot.x0 + plot.x1) * 0.5f, (plot.z0 + plot.z1) * 0.5f};
        const bool alongX = plot.facing <= 1;
        f.half = alongX ? glm::vec2((plot.x1 - plot.x0) * 0.5f, (plot.z1 - plot.z0) * 0.5f)
                        : glm::vec2((plot.z1 - plot.z0) * 0.5f, (plot.x1 - plot.x0) * 0.5f);
        f.yaw = plot.facing == 0 ? glm::pi<float>() : plot.facing == 1 ? 0.0f : plot.facing == 2 ? -glm::half_pi<float>() : glm::half_pi<float>();
        used.push_back({plot.bx, plot.bz});
        m_fuel.push_back(f);
    }
}

glm::vec2 World::blockMin(int bx, int bz) const
{
    return m_origin + glm::vec2(float(bx), float(bz)) * pitch() + glm::vec2(roadWidth());
}

const std::vector<District>& World::districts() const
{
    static const std::vector<District> none; // a neighbour state's city has no districts yet
    return m_springfield ? springfield::districts() : neighbourState() ? none : shytown::districts();
}

glm::vec2 World::fromDraft(glm::vec2 map) const
{
    if (!m_springfield)
        return shytown::toWorld(map, m_origin);
    // The Ring's middle on the square; the draft's 4.9 x 6.8 km fit in the city as it is.
    const glm::vec2 at = m_settlements.front().centre + (map - glm::vec2(690.0f, 630.0f)) * glm::vec2(3.6f, 4.2f);
    return glm::clamp(at, m_origin + glm::vec2(600.0f), m_origin + glm::vec2(sizeMetres() - 600.0f));
}

std::string World::streetNameX(int lineZ, int bx) const
{
    return m_springfield ? springfield::streetAlongX(lineZ, bx) : services::streetAlongX(lineZ);
}

std::string World::streetNameZ(int lineX, int bz) const
{
    return m_springfield ? springfield::streetAlongZ(lineX, bz) : services::streetAlongZ(lineX);
}

const District* World::districtAt(glm::vec2 p) const
{
    if (m_springfield) {
        const int bx = blockX(p.x), bz = blockZ(p.y);
        if (bx < 0 || bz < 0 || bx >= blocksPerSide() || bz >= blocksPerSide())
            return nullptr;
        const int d = m_springfield->district(bx, bz);
        return d < 0 ? nullptr : &springfield::districts()[size_t(d)];
    }
    if (neighbourState())
        return nullptr;
    const glm::vec2 m = shytown::toMap(p, m_origin);
    if (m.x < 0.0f || m.y < 0.0f || m.x > shytown::kMapWidth || m.y > shytown::kMapHeight)
        return nullptr;
    for (const District& d : shytown::districts())
        if (shytown::pointInPolygon(d.poly, m))
            return &d;
    return nullptr;
}

float World::townDensity(glm::vec2 p) const
{
    float d = 0.0f;
    for (const Settlement& s : m_settlements) {
        if (s.isCity)
            continue;
        const float t = glm::distance(p, s.centre) / s.radius;
        if (t < 1.0f)
            d = std::max(d, s.peak * std::pow(1.0f - t, 1.6f));
    }
    if (d > 0.02f) // ragged edges, so towns aren't perfect circles
        d += (valueNoise(p / 350.0f, m_s.seed + 11) - 0.5f) * 0.15f;
    return std::clamp(d, 0.0f, 1.0f);
}

int World::cityStyle(glm::vec2 p) const
{
    const BlockInfo* in = info(blockX(p.x), blockZ(p.y));
    return in ? in->style : -1;
}

const char* World::cityQuarter(glm::vec2 p) const
{
    if (!neighbourState())
        return nullptr;
    const BlockInfo* in = info(blockX(p.x), blockZ(p.y));
    if (!in || (in->style < 0 && in->kind != BlockKind::Park))
        return nullptr;
    const Settlement* city = settlementAt(p);
    if (!city || !city->isCity)
        return nullptr;
    if (m_s.state == states::State::Mittengan) {
        const glm::vec2 core = m_cityFront + glm::vec2(0.0f, -520.0f);
        if (in->kind == BlockKind::Park)
        {
            if (glm::distance(p, circusPark()) < kCircusRadius + 40.0f)
                return "Circus Park";
            if (glm::distance(p, foundersSquare()) < 100.0f)
                return "Founders Square";
            return m_island->shoreDistance(p) < 150.0f ? "The Waterfront" : prairie(p) > 0.5f ? "The Prairie" : "Debtroit";
        }
        switch (DistrictKind(in->style)) {
        case DistrictKind::Downtown: return "Downtown";
        case DistrictKind::Midrise: return p.y < core.y - 1500.0f ? "Uptown Center" : "Midtown";
        case DistrictKind::Industrial: return p.x > core.x + 900.0f ? "Assembly Yards" : "The Docks";
        case DistrictKind::Neighbour: return p.x < core.x ? "Old Station" : "Market Side";
        default: return prairie(p) > 0.5f ? "The Prairie" : "Bungalow Belt";
        }
    }
    if (in->kind == BlockKind::Park)
        return glm::distance(p, city->centre) < 1200.0f ? "The Levee" : "Mound Park";
    switch (DistrictKind(in->style)) {
    case DistrictKind::Downtown: return "Downtown";
    case DistrictKind::Midrise: return "Midtown";
    case DistrictKind::Industrial: return p.y < city->centre.y + 200.0f ? "North Bank Yards" : "The Landing";
    case DistrictKind::Neighbour: return "Old Brick";
    default: return "Bluff View";
    }
}

DistrictKind World::styleOf(const BlockInfo* in) const
{
    if (in->district >= 0)
        return districts()[size_t(in->district)].kind;
    if (in->style >= 0)
        return DistrictKind(in->style);
    return in->density < 0.3f ? DistrictKind::Bungalow : DistrictKind::Neighbour;
}

// St. Lose, at the Big Muddy's mouth on Misery's east coast (S5). Its own city, after the way
// river cities of the Mississippi grew: downtown on the bank above the landing, a broad park on
// the levee where the wharves were (and the city's arch), warehouses and rail yards across the
// water and up the bank past the old landing, the brick neighbourhoods behind (two- and
// four-family flats, corner shops), a great park upstream, and the bungalow streets on the edge.
// Only on the low ground the city's flat area brought to street level: the bluffs stay wild.
bool World::cityBlock(glm::vec2 c, BlockInfo& b) const
{
    const Settlement* city = nullptr;
    for (const Settlement& s : m_settlements)
        if (s.isCity && s.radius > 0.0f)
            city = &s;
    if (!city || glm::distance(c, city->centre) > city->radius + 300.0f)
        return false;
    return m_s.state == states::State::Mittengan ? debtroitBlock(*city, c, b) : stLoseBlock(*city, c, b);
}

bool World::stLoseBlock(const Settlement& cityRef, glm::vec2 c, BlockInfo& b) const
{
    const Settlement* city = &cityRef;
    const float h = m_island->heightAt(c);
    if (std::abs(h) > 0.3f)
        return false; // (up on the bluffs, or down on the beach)
    // Which bank: the side of the city's river (the nearest big one) the block is on.
    const Island::River* river = nullptr;
    float best = 1e9f;
    for (const Island::River& r : m_island->rivers()) {
        for (size_t i = 0; i + 1 < r.points.size(); ++i) {
            const glm::vec2 a = r.points[i], e = r.points[i + 1];
            const float t = std::clamp(glm::dot(city->centre - a, e - a) / glm::dot(e - a, e - a), 0.0f, 1.0f);
            if (glm::distance(city->centre, a + (e - a) * t) < best && r.halfWidth > 60.0f) {
                best = glm::distance(city->centre, a + (e - a) * t);
                river = &r;
            }
        }
    }
    float side = 1.0f, toRiver = 1e9f;
    if (river)
        for (size_t i = 0; i + 1 < river->points.size(); ++i) {
            const glm::vec2 a = river->points[i], e = river->points[i + 1];
            const float t = std::clamp(glm::dot(c - a, e - a) / glm::dot(e - a, e - a), 0.0f, 1.0f);
            const float d = glm::distance(c, a + (e - a) * t);
            if (d < toRiver) {
                toRiver = d;
                const glm::vec2 dir = e - a, off = c - a;
                side = dir.x * off.y - dir.y * off.x > 0.0f ? 1.0f : -1.0f; // +: the right bank going downstream
            }
        }
    const float bank = river ? toRiver - river->halfWidth : 1e9f;
    Random rng(hashOf(m_s.seed, 1, legacyBlock(blockX(c.x)), legacyBlock(blockZ(c.y))));
    const float wobble = (valueNoise(c / 300.0f, m_s.seed + 211) - 0.5f) * 0.16f;
    // Downtown stands on the right bank (south, the Big Muddy flowing east), back from the levee.
    const glm::vec2 core = city->centre + glm::vec2(-150.0f, 560.0f);
    const float d = glm::distance(c, core);
    b.kind = BlockKind::Urban;
    if (side > 0.0f) {
        if (bank < 150.0f && std::abs(c.x - core.x) < 900.0f) {
            b.kind = BlockKind::Park; // the levee's park, under the arch
            b.density = 0.6f;
        } else if (glm::distance(c, city->centre + glm::vec2(-1750.0f, 650.0f)) < 420.0f) {
            b.kind = BlockKind::Park; // the great park upstream
            b.density = 0.3f;
        } else if (d < 380.0f) {
            b.style = int8_t(DistrictKind::Downtown);
            b.density = std::clamp(1.0f - d / 1400.0f + wobble, 0.6f, 1.0f);
        } else if (d < 750.0f) {
            b.style = int8_t(DistrictKind::Midrise);
            b.density = std::clamp(0.85f - d / 1800.0f + wobble, 0.45f, 0.8f);
        } else if (bank < 260.0f) {
            b.style = int8_t(DistrictKind::Industrial); // up the bank past the old landing
            b.density = 0.5f;
        } else if (d < 1450.0f) {
            b.style = int8_t(DistrictKind::Neighbour); // the brick flats and corner shops
            b.density = std::clamp(0.5f + wobble, 0.35f, 0.6f);
        } else {
            b.style = int8_t(DistrictKind::Bungalow);
            b.density = std::clamp(0.26f + wobble, 0.15f, 0.29f);
        }
    } else {
        // Across the water: the yards and warehouses on the flats, houses further back.
        if (bank < 700.0f || glm::distance(c, city->centre) < 900.0f) {
            b.style = int8_t(DistrictKind::Industrial);
            b.density = 0.45f;
        } else {
            b.style = int8_t(DistrictKind::Bungalow);
            b.density = 0.25f;
        }
    }
    if (b.kind == BlockKind::Urban && b.style != int8_t(DistrictKind::Downtown) && rng.chance(0.05f))
        b.kind = BlockKind::Park; // a square here and there
    if (b.style < 0)
        b.style = int8_t(DistrictKind::Neighbour); // (a park: part of the city all the same)
    return true;
}

// Debtroit, on Mittengan's south shore (S6). Its own city, after the way Detroit grew: a tight
// downtown just in from the waterfront, its towers on the water's edge and round the foot of the
// main avenue; mid-rises up that avenue inland to a second centre; works, yards and auto plants
// along the shore either side; brick two-flats round the core; then bungalow streets for miles,
// where whole runs of lots have gone back to grass (prairie()). The half-wheel of avenues, the
// squares and the landmarks come in D2-D4 (reference board: Debtroit reference board doc).
bool World::debtroitBlock(const Settlement& city, glm::vec2 c, BlockInfo& b) const
{
    const float h = m_island->heightAt(c);
    if (h < -0.2f || h > 1.5f)
        return false; // (the beach, or up on a ridge left as it is)
    const float shore = m_island->shoreDistance(c);
    Random rng(hashOf(m_s.seed, 1, legacyBlock(blockX(c.x)), legacyBlock(blockZ(c.y))));
    const float wobble = (valueNoise(c / 300.0f, m_s.seed + 213) - 0.5f) * 0.16f;
    // North is -z: the core stands 520 m in from the waterfront, the avenue runs on inland.
    const glm::vec2 core = m_cityFront + glm::vec2(0.0f, -520.0f);
    const glm::vec2 upper = m_cityFront + glm::vec2(0.0f, -2100.0f); // the second centre inland
    const float d = glm::distance(c, core);
    const float offAvenue = std::abs(c.x - core.x);
    b.kind = BlockKind::Urban;
    const glm::vec2 circus = circusPark(), founders = foundersSquare();
    if (glm::distance(c, circus) < kCircusRadius && c.y < circus.y) {
        b.kind = BlockKind::Park; // Circus Park: a half-round of lawn and trees, the avenues meet at its rim
        b.density = 0.4f;
        b.style = int8_t(DistrictKind::Downtown);
    } else if (glm::distance(c, founders) < 60.0f) {
        b.kind = BlockKind::Park; // Founders Square, at the foot of the avenue
        b.density = 0.7f;
        b.style = int8_t(DistrictKind::Downtown);
    } else if (shore < 110.0f && std::abs(c.x - m_cityFront.x) < 650.0f) {
        b.kind = BlockKind::Park; // the waterfront walk and its lawns
        b.density = 0.6f;
        b.style = int8_t(DistrictKind::Downtown);
    } else if (d < 430.0f + wobble * 400.0f) {
        b.style = int8_t(DistrictKind::Downtown);
        b.density = std::clamp(1.0f - d / 1500.0f + wobble, 0.65f, 1.0f);
    } else if (glm::distance(c, upper) < 260.0f) {
        b.style = int8_t(DistrictKind::Midrise); // the second centre, round its gilded tower
        b.density = 0.75f;
    } else if (offAvenue < 130.0f && c.y < core.y && c.y > upper.y || d < 560.0f + wobble * 300.0f) {
        // Up the avenue, one block either side, and a thin ring round downtown: the real Midtown
        // is a few blocks of mid-rises with open lots and car parks between.
        b.style = int8_t(DistrictKind::Midrise);
        b.density = std::clamp(0.62f - d / 4000.0f + wobble, 0.4f, 0.65f);
    } else if (shore < 420.0f || std::abs(c.x - (m_cityFront.x + 1500.0f)) < 300.0f && c.y > core.y - 1300.0f) {
        b.style = int8_t(DistrictKind::Industrial); // the shore works, and the auto plant east
        b.density = 0.5f;
    } else if (d < 1150.0f) {
        b.style = int8_t(DistrictKind::Neighbour); // brick two-flats and corner shops
        b.density = std::clamp(0.5f + wobble, 0.35f, 0.6f);
    } else {
        b.style = int8_t(DistrictKind::Bungalow);
        b.density = std::clamp(0.27f + wobble, 0.16f, 0.29f);
    }
    if (b.kind == BlockKind::Urban && b.style >= int8_t(0) && DistrictKind(b.style) != DistrictKind::Downtown &&
        DistrictKind(b.style) != DistrictKind::Industrial) {
        if (prairie(c) > 0.85f)
            b.kind = BlockKind::Park, b.density = 0.12f; // a whole block gone back to meadow
        else if (rng.chance(0.04f))
            b.kind = BlockKind::Park;
    }
    return true;
}

float World::prairie(glm::vec2 c) const
{
    // Detroit lost about a fifth to a quarter of its land to vacancy (15-29% by the estimates):
    // scattered lots everywhere past the core, and some neighbourhoods hollowed far worse.
    if (m_s.state != states::State::Mittengan || m_settlements.empty())
        return 0.0f;
    const float d = glm::distance(c, m_cityFront + glm::vec2(0.0f, -520.0f));
    if (d < 950.0f)
        return 0.0f;
    const float hollow = glm::smoothstep(0.55f, 0.8f, valueNoise(c / 700.0f, m_s.seed + 1967));
    return std::clamp(0.12f + 0.8f * hollow, 0.0f, 0.95f) * glm::smoothstep(950.0f, 1300.0f, d);
}

// A state city doesn't stop in a hard line of full blocks: a block standing out on its own (a
// strip of low ground along the shore) is left as open country, and the blocks on the city's
// edge (beside open ground, the bluffs or the water) thin out into loose houses on big yards
// with their sheds and trees, while the warehouse blocks there stay yards and sheds.
void World::cityEdges()
{
    const int n = blocksPerSide();
    auto at = [&](int bx, int bz) -> BlockInfo* {
        return bx >= 0 && bz >= 0 && bx < n && bz < n ? &m_blocks[size_t(bz) * size_t(n) + size_t(bx)] : nullptr;
    };
    auto inCity = [&](int bx, int bz) {
        const BlockInfo* b = at(bx, bz);
        return b && b->style >= 0;
    };
    auto around = [&](int bx, int bz) {
        int k = 0;
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx)
                k += (dx || dz) && inCity(bx + dx, bz + dz) ? 1 : 0;
        return k;
    };
    // Twice: a strip two blocks wide is still a loose edge once its neighbours go.
    for (int pass = 0; pass < 2; ++pass) {
        std::vector<std::pair<int, int>> drop;
        for (int bz = 0; bz < n; ++bz)
            for (int bx = 0; bx < n; ++bx)
                if (at(bx, bz)->style >= 0 && around(bx, bz) <= 3)
                    drop.push_back({bx, bz});
        for (auto [bx, bz] : drop) {
            BlockInfo& b = *at(bx, bz);
            b = BlockInfo{};
            b.kind = BlockKind::Rural;
        }
    }
    std::vector<std::pair<int, int>> edge;
    for (int bz = 0; bz < n; ++bz)
        for (int bx = 0; bx < n; ++bx) {
            const BlockInfo& b = *at(bx, bz);
            if (b.kind == BlockKind::Urban && b.style >= 0 && b.style != int8_t(DistrictKind::Downtown) && around(bx, bz) <= 6)
                edge.push_back({bx, bz});
        }
    for (auto [bx, bz] : edge) {
        BlockInfo& b = *at(bx, bz);
        if (b.style == int8_t(DistrictKind::Industrial)) {
            b.density = std::min(b.density, 0.3f);
            continue;
        }
        b.style = int8_t(DistrictKind::Bungalow);
        b.density = around(bx, bz) <= 4 ? 0.15f : 0.2f; // (World::planBlock leaves more unbuilt the thinner)
    }
    // A few of the main streets run on out into the country as lanes with houses strung along
    // them, instead of the city stopping at a whole-block line. The ground stays as it is: a
    // lane goes on only while it's dry and gentle enough for a country road (as layRoads
    // judges one), and the houses stand on their own footings (ruralBlock).
    const float rw = roadWidth(), p = pitch();
    m_ribbons.clear();
    auto laneOk = [&](int axis, int line, int i) {
        // axis 0: the strip on x line `line` beside block row i (running along z); 1: on z line `line`.
        const float across = m_origin[axis == 0 ? 0 : 1] + float(line) * p + rw * 0.5f;
        const float start = m_origin[axis == 0 ? 1 : 0] + float(i) * p + rw, end = start + m_s.blockSize;
        float prev = 0.0f;
        for (int k = 0; k <= 8; ++k) {
            const float t = glm::mix(start, end, float(k) / 8.0f);
            const glm::vec2 q = axis == 0 ? glm::vec2(across, t) : glm::vec2(t, across);
            const float h = m_island->heightAt(q);
            if (h < -0.2f || h > 120.0f || (k > 0 && std::abs(h - prev) > 0.12f * m_s.blockSize / 8.0f))
                return false;
            if (m_island->river(q).distance < m_island->river(q).halfWidth + 15.0f)
                return false;
            prev = h;
        }
        return true;
    };
    auto open = [&](int bx, int bz) {
        const BlockInfo* b = at(bx, bz);
        return b && b->kind == BlockKind::Rural && b->style < 0 && b->ribbon < 0;
    };
    for (int axis = 0; axis < 2; ++axis) // 0: north-south streets (a line of constant x), 1: east-west
        for (int line = 4; line < n; line += 4) {
            // The two blocks either side of the street at step i along it, and the face of each on it.
            auto side = [&](int i, int s) { return axis == 0 ? std::pair{line - 1 + s, i} : std::pair{i, line - 1 + s}; };
            const int8_t face[2] = {int8_t(axis == 0 ? 3 : 1), int8_t(axis == 0 ? 2 : 0)};
            int first = -1, last = -1;
            for (int i = 0; i < n; ++i)
                for (int s = 0; s < 2; ++s) {
                    auto [x, z] = side(i, s);
                    if (inCity(x, z)) {
                        first = first < 0 ? i : first;
                        last = i;
                    }
                }
            if (first < 0)
                continue;
            for (int dir = -1; dir <= 1; dir += 2) {
                Random rng(hashOf(m_s.seed, 1847, axis * 4096 + line, dir + 1));
                if (!rng.chance(0.65f))
                    continue;
                const int len = rng.range(3, 8);
                for (int k = 1; k <= len; ++k) {
                    const int i = (dir < 0 ? first : last) + dir * k;
                    if (i < 0 || i >= n || !laneOk(axis, line, i))
                        break;
                    auto [ax, az] = side(i, 0);
                    auto [bx2, bz2] = side(i, 1);
                    if (!open(ax, az) && !open(bx2, bz2))
                        break;
                    m_ribbons.push_back({axis, line, i});
                    if (rng.chance(0.2f))
                        continue; // a field between
                    const int which = rng.range(0, 2); // 0: this side, 1: that side, 2: both
                    for (int s = 0; s < 2; ++s) {
                        auto [x, z] = side(i, s);
                        if ((which == 2 || which == s) && open(x, z))
                            at(x, z)->ribbon = face[s];
                    }
                }
            }
        }
}

int World::ribbonFace(int bx, int bz) const
{
    const BlockInfo* in = info(bx, bz);
    return in ? in->ribbon : -1;
}

void World::laneHouses(int bx, int bz, std::vector<glm::vec4>& out) const
{
    const int face = ribbonFace(bx, bz);
    if (face < 0)
        return;
    // One to three houses facing the lane, each on its own plot, set back behind a front lawn
    // by its own depth: a loose line, not a row.
    Random rng(hashOf(m_s.seed, 1851, legacyBlock(bx), legacyBlock(bz)));
    const glm::vec2 lo = blockMin(bx, bz), hi = lo + glm::vec2(m_s.blockSize);
    const int count = rng.range(1, 3);
    const float slot = m_s.blockSize / float(count);
    for (int k = 0; k < count; ++k) {
        const float w = rng.range(11.0f, 15.0f), d = rng.range(10.0f, 13.0f);
        const float back = rng.range(5.0f, 16.0f);
        const float a = slot * float(k) + rng.range(2.0f, std::max(2.5f, slot - w - 2.0f)); // along the lane, from lo
        glm::vec4 r;
        switch (face) {
        case 0: r = {lo.x + a, lo.y + back, lo.x + a + w, lo.y + back + d}; break;
        case 1: r = {lo.x + a, hi.y - back - d, lo.x + a + w, hi.y - back}; break;
        case 2: r = {lo.x + back, lo.y + a, lo.x + back + d, lo.y + a + w}; break;
        default: r = {hi.x - back - d, lo.y + a, hi.x - back, lo.y + a + w}; break;
        }
        r.z = std::min(r.z, hi.x - 1.0f);
        r.w = std::min(r.w, hi.y - 1.0f);
        out.push_back(r);
    }
}

void World::classifyBlocks()
{
    const int n = blocksPerSide();
    m_blocks.assign(size_t(n) * size_t(n), BlockInfo{});
    if (m_springfield) {
        for (int bz = 0; bz < n; ++bz)
            for (int bx = 0; bx < n; ++bx) {
                BlockInfo& b = m_blocks[size_t(bz) * size_t(n) + size_t(bx)];
                const springfield::Ground g = m_springfield->ground(bx, bz);
                b.kind = g == springfield::Ground::Town ? BlockKind::Urban : g == springfield::Ground::Park ? BlockKind::Park : BlockKind::Rural;
                b.district = int8_t(m_springfield->district(bx, bz));
                b.density = m_springfield->density(bx, bz);
            }
        return;
    }
    if (neighbourState()) {
        // Sea, rivers, open country and its towns (its two big cities come later).
        for (int bz = 0; bz < n; ++bz)
            for (int bx = 0; bx < n; ++bx) {
                BlockInfo& b = m_blocks[size_t(bz) * size_t(n) + size_t(bx)];
                const glm::vec2 c = blockMin(bx, bz) + glm::vec2(m_s.blockSize * 0.5f);
                const RiverInfo r = m_island->river(c);
                b.kind = m_island->shoreDistance(c) < 0.0f ? BlockKind::Water
                         : r.distance < r.halfWidth + 3.0f ? BlockKind::River
                                                           : BlockKind::Rural;
                if (b.kind != BlockKind::Rural)
                    continue;
                // A block a river cuts a corner off stays open ground: no square corner of
                // houses standing out into the water.
                bool wetCorner = false;
                for (const glm::vec2 k : {blockMin(bx, bz), blockMin(bx, bz) + glm::vec2(m_s.blockSize),
                                          blockMin(bx, bz) + glm::vec2(m_s.blockSize, 0.0f), blockMin(bx, bz) + glm::vec2(0.0f, m_s.blockSize)}) {
                    const RiverInfo rk = m_island->river(k);
                    wetCorner = wetCorner || rk.distance < rk.halfWidth + 6.0f || m_island->shoreDistance(k) < 4.0f;
                }
                if (!wetCorner && cityBlock(c, b))
                    continue;
                b.kind = BlockKind::Rural;
                b.style = -1;
                b.density = townDensity(c);
                if (b.density >= kUrbanThreshold && !wetCorner && std::abs(m_island->heightAt(c)) < 0.3f) {
                    Random rng(hashOf(m_s.seed, 1, legacyBlock(bx), legacyBlock(bz)));
                    b.kind = (b.density < 0.85f && rng.chance(b.density < 0.3f ? 0.06f : 0.1f)) ? BlockKind::Park : BlockKind::Urban;
                }
            }
        cityEdges();
        for (size_t li = 0; li < m_landmarks.size(); ++li) {
            const LandmarkPlacement& l = m_landmarks[li];
            for (int bz = l.bz0; bz <= l.bz1; ++bz)
                for (int bx = l.bx0; bx <= l.bx1; ++bx)
                    if (BlockInfo* b = bx >= 0 && bz >= 0 && bx < n && bz < n ? &m_blocks[size_t(bz) * size_t(n) + size_t(bx)] : nullptr;
                        b && (b->kind == BlockKind::Urban || b->kind == BlockKind::Park)) {
                        b->kind = BlockKind::Landmark;
                        b->landmark = int8_t(li);
                        b->density = 0.6f;
                    }
        }
        return;
    }
    const auto& dists = shytown::districts();
    const glm::vec2 ring = m_settlements.front().centre;
    for (size_t li = 0; li < m_landmarks.size(); ++li) {
        const LandmarkPlacement& l = m_landmarks[li];
        for (int bz = l.bz0; bz <= l.bz1; ++bz)
            for (int bx = l.bx0; bx <= l.bx1; ++bx)
                if (bx >= 0 && bz >= 0 && bx < n && bz < n) {
                    BlockInfo& b = m_blocks[size_t(bz) * size_t(n) + size_t(bx)];
                    b.kind = BlockKind::Landmark;
                    b.landmark = int8_t(li);
                    b.density = 0.9f;
                }
    }

    for (int bz = 0; bz < n; ++bz)
        for (int bx = 0; bx < n; ++bx) {
            BlockInfo& b = m_blocks[size_t(bz) * size_t(n) + size_t(bx)];
            const glm::vec2 lo = blockMin(bx, bz), hi = lo + glm::vec2(m_s.blockSize);
            const glm::vec2 c = (lo + hi) * 0.5f;
            if (const District* d = districtAt(c))
                b.district = int8_t(d - dists.data());
            if (b.kind == BlockKind::Landmark)
                continue;

            const float shore = m_island->shoreDistance(c);
            if (shore < 0.0f) {
                b.kind = BlockKind::Water;
                continue;
            }
            // Anywhere the river reaches into the block (or its sidewalks).
            const RiverInfo rc = m_island->river(c);
            if (rc.distance - rc.halfWidth < 52.0f) {
                bool river = false;
                for (int j = 0; j <= 4 && !river; ++j)
                    for (int i = 0; i <= 4 && !river; ++i) {
                        const RiverInfo r = m_island->river(glm::mix(lo, hi, glm::vec2(float(i), float(j)) * 0.25f));
                        river = r.distance < r.halfWidth + 3.0f;
                    }
                if (river) {
                    b.kind = BlockKind::River;
                    continue;
                }
            }
            if (b.district >= 0) {
                const District& d = dists[size_t(b.district)];
                if (shore < 150.0f) {
                    b.kind = BlockKind::Shore;
                    continue;
                }
                const glm::vec2 m = shytown::toMap(c, m_origin);
                bool park = false;
                for (const shytown::Park& pk : shytown::parks()) {
                    const glm::vec2 q = (m - pk.centre) / pk.radii;
                    park = park || glm::dot(q, q) < 1.0f;
                }
                float density = d.density * (0.88f + 0.24f * valueNoise(c / 420.0f, m_s.seed + 13));
                if (d.kind == DistrictKind::Downtown || d.kind == DistrictKind::Midrise)
                    density = std::max(density, 1.1f - glm::distance(c, ring) / 2300.0f);
                b.density = std::clamp(density, 0.15f, 1.0f);
                Random rng(hashOf(m_s.seed, 17, legacyBlock(bx), legacyBlock(bz)));
                if (!park && d.kind != DistrictKind::Downtown && d.kind != DistrictKind::Industrial)
                    park = rng.chance(0.045f);
                b.kind = park ? BlockKind::Park : BlockKind::Urban;
                continue;
            }
            // Towns.
            b.density = townDensity(c);
            // On an island the whole block must stand on dry land (no lots hanging over the water).
            bool onIsleShore = false;
            if (b.density >= kUrbanThreshold && m_island->isleAt(c) >= 0)
                for (const glm::vec2 k : {lo, hi, glm::vec2(lo.x, hi.y), glm::vec2(hi.x, lo.y)})
                    onIsleShore = onIsleShore || m_island->shoreDistance(k) < 6.0f;
            if (b.density >= kUrbanThreshold && !onIsleShore && std::abs(m_island->heightAt(c)) < 0.3f) {
                Random rng(hashOf(m_s.seed, 1, legacyBlock(bx), legacyBlock(bz)));
                b.kind = (b.density < 0.85f && rng.chance(b.density < 0.3f ? 0.06f : 0.1f)) ? BlockKind::Park : BlockKind::Urban;
            } else {
                b.kind = BlockKind::Rural;
            }
        }
}

void World::layRoads()
{
    const int n = blocksPerSide();
    m_stripsX.assign(size_t(n + 1) * size_t(n), Strip{});
    m_stripsZ.assign(size_t(n + 1) * size_t(n), Strip{});
    m_spanX.reset(new std::atomic<uint8_t>[size_t(n + 1) * size_t(n)]);
    m_spanZ.reset(new std::atomic<uint8_t>[size_t(n + 1) * size_t(n)]);
    for (size_t k = 0; k < size_t(n + 1) * size_t(n); ++k) {
        m_spanX[k].store(0, std::memory_order_relaxed);
        m_spanZ[k].store(0, std::memory_order_relaxed);
    }
    if (m_springfield) {
        // As the Census has them: town streets where they pass a town block, country roads elsewhere.
        for (int line = 1; line < n; ++line)
            for (int i = 0; i < n; ++i)
                for (int axis = 0; axis < 2; ++axis) {
                    if (!(axis == 0 ? m_springfield->streetX(i, line) : m_springfield->streetZ(line, i)))
                        continue;
                    const BlockInfo* a = axis == 0 ? info(i, line - 1) : info(line - 1, i);
                    const BlockInfo* b = axis == 0 ? info(i, line) : info(line, i);
                    (axis == 0 ? m_stripsX : m_stripsZ)[size_t(line) * size_t(n) + size_t(i)].kind =
                        cityLike(a->kind) || cityLike(b->kind) ? RoadKind::Street : RoadKind::Country;
                }
        return;
    }
    const float rw = roadWidth(), p = pitch();

    enum State { Good, Wet, Gap, Blocked };
    struct Seg { State state; RoadKind kind; float hLo, hHi, h0, h1; };
    std::vector<Seg> segs(static_cast<size_t>(n));

    for (int axis = 0; axis < 2; ++axis)
        for (int line = 1; line < n; ++line) {
            for (int i = 0; i < n; ++i) {
                // Blocks on either side of the strip, and points along its middle.
                const BlockInfo* a = axis == 0 ? info(i, line - 1) : info(line - 1, i);
                const BlockInfo* b = axis == 0 ? info(i, line) : info(line, i);
                const float across = m_origin[1 - axis] + float(line) * p + rw * 0.5f;
                const float start = m_origin[axis] + float(i) * p + rw, end = start + m_s.blockSize;
                float lo = 1e9f, hi = -1e9f, h0 = 0, h1 = 0, maxStep = 0, prev = 0;
                for (int k = 0; k <= 8; ++k) {
                    const float t = glm::mix(start, end, float(k) / 8.0f);
                    const glm::vec2 q = axis == 0 ? glm::vec2(t, across) : glm::vec2(across, t);
                    float h = m_island->heightAt(q);
                    // Hug the strip's kerbs too: a river along its edge still makes it wet.
                    for (float off : {-rw * 0.5f, rw * 0.5f}) {
                        const glm::vec2 e = axis == 0 ? glm::vec2(t, across + off) : glm::vec2(across + off, t);
                        h = std::min(h, m_island->heightAt(e));
                    }
                    lo = std::min(lo, h);
                    hi = std::max(hi, h);
                    if (k == 0) h0 = h;
                    if (k == 8) h1 = h;
                    if (k > 0) maxStep = std::max(maxStep, std::abs(h - prev));
                    prev = h;
                }
                Seg s{Blocked, RoadKind::None, lo, hi, h0, h1};
                const bool wet = lo < -0.25f;
                const bool sameLandmark = a->kind == BlockKind::Landmark && b->kind == BlockKind::Landmark && a->landmark == b->landmark;
                auto onLand = [&](const BlockInfo* x) {
                    if (x->kind != BlockKind::Landmark)
                        return cityLike(x->kind);
                    const glm::vec2 c = (m_landmarks[size_t(x->landmark)].min + m_landmarks[size_t(x->landmark)].max) * 0.5f;
                    return m_island->heightAt(c) > -0.3f;
                };
                if (sameLandmark) {
                    s.state = Blocked;
                } else if (onLand(a) || onLand(b)) {
                    s.state = wet ? Wet : Good;
                    s.kind = RoadKind::Street;
                } else if (line % m_s.arterialEvery == m_s.arterialEvery / 2 && !(a->district >= 0 && b->district >= 0)) {
                    const bool gentle = maxStep < 0.12f * m_s.blockSize / 8.0f && hi < 160.0f;
                    s.state = wet ? Wet : gentle ? Good : Blocked;
                    s.kind = RoadKind::Country;
                } else {
                    s.state = wet ? Wet : Gap;
                }
                segs[size_t(i)] = s;
            }
            // Bridges: short runs of wet (or in-between) strips with good road at both ends.
            for (int i = 0; i < n;) {
                if (segs[size_t(i)].state != Wet && segs[size_t(i)].state != Gap) {
                    ++i;
                    continue;
                }
                int j = i;
                bool anyWet = false;
                while (j < n && (segs[size_t(j)].state == Wet || segs[size_t(j)].state == Gap)) {
                    anyWet = anyWet || segs[size_t(j)].state == Wet;
                    ++j;
                }
                const bool ends = i > 0 && j < n && segs[size_t(i - 1)].state == Good && segs[size_t(j)].state == Good;
                const bool bridge = anyWet && ends && j - i <= 5;
                float deck = 0.0f;
                if (bridge) {
                    const Seg& before = segs[size_t(i - 1)];
                    const Seg& after = segs[size_t(j)];
                    if (before.kind == RoadKind::Country || after.kind == RoadKind::Country)
                        deck = std::max({before.h1, after.h0, 0.0f});
                }
                for (int k = i; k < j; ++k) {
                    segs[size_t(k)].kind = bridge ? RoadKind::Bridge : RoadKind::None;
                    segs[size_t(k)].state = bridge ? Good : Blocked;
                    Strip& st = axis == 0 ? m_stripsX[size_t(line) * size_t(n) + size_t(k)]
                                          : m_stripsZ[size_t(line) * size_t(n) + size_t(k)];
                    st.deck = deck;
                }
                i = j;
            }
            for (int i = 0; i < n; ++i) {
                Strip& st = axis == 0 ? m_stripsX[size_t(line) * size_t(n) + size_t(i)]
                                      : m_stripsZ[size_t(line) * size_t(n) + size_t(i)];
                st.kind = segs[size_t(i)].state == Good ? segs[size_t(i)].kind : RoadKind::None;
            }
        }
    if (neighbourState()) {
        // A state city's lanes out into the country (cityEdges), kept even where they end.
        for (const std::array<int, 3>& r : m_ribbons) {
            Strip& st = (r[0] == 0 ? m_stripsZ : m_stripsX)[size_t(r[1]) * size_t(n) + size_t(r[2])];
            if (st.kind == RoadKind::None)
                st.kind = RoadKind::Country;
            st.lane = true;
        }
        mergeTownBlocks();
        pruneCountryStubs();
    }
}

// A neighbour state's towns aren't all one block size: here and there the street between two
// town blocks isn't built, making a long block (never on a through line, and never leaving a
// dead end: both corners keep three streets).
void World::mergeTownBlocks()
{
    const int n = blocksPerSide();
    auto degree = [&](int x, int z) {
        int d = 0;
        if (z > 0 && z < n) {
            d += x > 0 && m_stripsX[size_t(z) * size_t(n) + size_t(x - 1)].kind != RoadKind::None;
            d += x < n && m_stripsX[size_t(z) * size_t(n) + size_t(x)].kind != RoadKind::None;
        }
        if (x > 0 && x < n) {
            d += z > 0 && m_stripsZ[size_t(x) * size_t(n) + size_t(z - 1)].kind != RoadKind::None;
            d += z < n && m_stripsZ[size_t(x) * size_t(n) + size_t(z)].kind != RoadKind::None;
        }
        return d;
    };
    auto town = [&](const BlockInfo* b) { return b->kind == BlockKind::Urban; };
    // Only a town's through streets (every fourth line) bridge its river, and every eighth across
    // the city's big one; the rest end at the bank.
    const Settlement* city = nullptr;
    for (const Settlement& s : m_settlements)
        if (s.isCity && s.radius > 0.0f)
            city = &s;
    for (int axis = 0; axis < 2; ++axis)
        for (int line = 1; line < n; ++line)
            for (int i = 0; i < n; ++i) {
                Strip& st = (axis == 0 ? m_stripsX : m_stripsZ)[size_t(line) * size_t(n) + size_t(i)];
                if (st.kind != RoadKind::Bridge)
                    continue;
                const glm::vec2 c = m_origin + (axis == 0 ? glm::vec2(float(i) + 0.5f, float(line)) : glm::vec2(float(line), float(i) + 0.5f)) * pitch();
                const bool inCity = city && glm::distance(c, city->centre) < city->radius + 300.0f;
                if (inCity ? line % 8 != 4 : (line % 4 != 2 && townDensity(c) > 0.02f))
                    st.kind = RoadKind::None;
            }
    for (int axis = 0; axis < 2; ++axis)
        for (int line = 1; line < n; ++line) {
            if (line % 4 == 2)
                continue; // (the through streets, every fourth line)
            for (int i = 0; i < n; ++i) {
                Strip& st = (axis == 0 ? m_stripsX : m_stripsZ)[size_t(line) * size_t(n) + size_t(i)];
                if (st.kind != RoadKind::Street)
                    continue;
                const BlockInfo* a = axis == 0 ? info(i, line - 1) : info(line - 1, i);
                const BlockInfo* b = axis == 0 ? info(i, line) : info(line, i);
                if (!town(a) || !town(b) || !Random(hashOf(m_s.seed, 4242, axis, line, i)).chance(0.22f))
                    continue;
                const glm::ivec2 e0 = axis == 0 ? glm::ivec2(i, line) : glm::ivec2(line, i);
                const glm::ivec2 e1 = axis == 0 ? glm::ivec2(i + 1, line) : glm::ivec2(line, i + 1);
                if (degree(e0.x, e0.y) < 4 || degree(e1.x, e1.y) < 4)
                    continue; // (both corners keep three streets)
                st.kind = RoadKind::None;
            }
        }
}

// A neighbour state's house blocks, kept like Springfield's: each house on its lawn with a drive
// up beside it from the street, its back yard with trees and now and then a shed or garage; a lot
// left unbuilt (keep: the share built, thinning out at the town's edge) is all lawn and trees.
void World::stateYards(BlockPlan& b, float gap, float keep) const
{
    // At a state city's edge the houses stop at a ragged line, not the block's: on each side
    // that looks out on open country, the lots within a depth of their own (none to most of
    // the block) are left as lawn and trees.
    float inset[4] = {0.0f, 0.0f, 0.0f, 0.0f}; // north (-z), south, west (-x), east
    if (const BlockInfo* in = info(b.bx, b.bz); in && in->style >= 0) {
        const int nb[4][2] = {{0, -1}, {0, 1}, {-1, 0}, {1, 0}};
        Random edge(hashOf(b.seed, 1849));
        for (int k = 0; k < 4; ++k) {
            const BlockInfo* o = info(b.bx + nb[k][0], b.bz + nb[k][1]);
            const float depth = edge.range(-12.0f, 40.0f);
            if (o && o->kind != BlockKind::Urban && o->kind != BlockKind::Park && o->kind != BlockKind::Landmark)
                inset[k] = std::max(depth, 0.0f);
        }
    }
    std::vector<Lot> kept;
    for (Lot& lot : b.lots) {
        if (!lot.house || lot.place != PlaceId::None || lot.utility || lot.shop != ShopKind::None) {
            kept.push_back(lot);
            continue;
        }
        Random rng(hashOf(lot.seed, 41));
        const glm::vec2 lc{(lot.x0 + lot.x1) * 0.5f, (lot.z0 + lot.z1) * 0.5f};
        const bool past = lc.y - b.z0 < inset[0] || b.z1 - lc.y < inset[1] || lc.x - b.x0 < inset[2] || b.x1 - lc.x < inset[3];
        const bool built = rng.chance(keep) && !past;
        // The whole plot, to the middle of the gaps either side, is lawn.
        const glm::vec4 plot{lot.x0 - gap, lot.z0 - gap, lot.x1 + gap, lot.z1 + gap};
        b.yards.push_back(plot);
        // Which street it fronts: the block edge it's nearest.
        const float dn = lot.z0 - b.z0, ds = b.z1 - lot.z1, dw = lot.x0 - b.x0, de = b.x1 - lot.x1;
        const float least = std::min({dn, ds, dw, de});
        const int facing = least == dn ? 0 : least == ds ? 1 : least == dw ? 2 : 3;
        const bool alongX = facing <= 1; // fronting north or south: the plot runs along X
        auto tree = [&](float u, float v) { // u across (0..1), v back from the street (0..1)
            const float a = alongX ? glm::mix(plot.x, plot.z, u) : glm::mix(plot.y, plot.w, u);
            const float c = facing == 0 ? glm::mix(plot.y, plot.w, v) : facing == 1 ? glm::mix(plot.w, plot.y, v)
                          : facing == 2 ? glm::mix(plot.x, plot.z, v) : glm::mix(plot.z, plot.x, v);
            b.yardTrees.push_back(alongX ? glm::vec2(a, c) : glm::vec2(c, a));
        };
        if (!built) {
            for (int i = rng.range(1, 4); i > 0; --i)
                tree(rng.range(0.15f, 0.85f), rng.range(0.2f, 0.9f));
            continue;
        }
        lot.facing = facing;
        // The drive, in the gap beside the house, from the street to the back of it.
        const float side = rng.chance(0.5f) ? 0.0f : 1.0f;
        const float deep = alongX ? plot.w - plot.y : plot.z - plot.x;
        const float u0 = alongX ? (side == 0.0f ? plot.x + 0.2f : plot.z - 2.9f) : (side == 0.0f ? plot.y + 0.2f : plot.w - 2.9f);
        const float v0 = 0.0f, v1 = deep * 0.75f;
        auto along = [&](float v) {
            return facing == 0 ? plot.y + v : facing == 1 ? plot.w - v : facing == 2 ? plot.x + v : plot.z - v;
        };
        const float c0 = std::min(along(v0), along(v1)), c1 = std::max(along(v0), along(v1));
        b.drives.push_back(alongX ? glm::vec4(u0, c0, u0 + 2.7f, c1) : glm::vec4(c0, u0, c1, u0 + 2.7f));
        // A tree or two out back, and now and then a garage at the end of the drive.
        for (int i = rng.range(0, 2); i > 0; --i)
            tree(rng.range(0.2f, 0.8f), rng.range(0.85f, 0.97f));
        if (rng.chance(0.35f) && gap >= 2.0f) {
            const float g0 = along(deep * 0.75f), g1 = along(std::min(deep - 0.3f, deep * 0.75f + 6.0f));
            const float s0 = std::min(g0, g1), s1 = std::max(g0, g1);
            const float a0 = side == 0.0f ? (alongX ? plot.x : plot.y) + 0.1f : (alongX ? plot.z : plot.w) - 3.8f;
            Shed shed{0, 0, 0, 0, facing, hashOf(lot.seed, 0x6A7A), Home::None};
            if (alongX) {
                shed.x0 = a0, shed.x1 = a0 + 3.7f, shed.z0 = s0, shed.z1 = s1;
            } else {
                shed.z0 = a0, shed.z1 = a0 + 3.7f, shed.x0 = s0, shed.x1 = s1;
            }
            if (s1 - s0 > 4.0f && !lotOverlaps(lot, shed))
                b.sheds.push_back(shed);
        }
        kept.push_back(lot);
    }
    b.lots.swap(kept);
}

// A neighbour state's country roads only where they go somewhere: its plateau and rivers break
// the county grid into short pieces, so a country road that ends in a field is taken back to
// the last junction, again and again, leaving the ones that join towns and each other.
void World::pruneCountryStubs()
{
    const int n = blocksPerSide();
    // Strips meeting at grid point (x, z): X strips (z, x-1) and (z, x); Z strips (x, z-1) and (x, z).
    auto degree = [&](int x, int z) {
        int d = 0;
        if (z > 0 && z < n) {
            if (x > 0 && m_stripsX[size_t(z) * size_t(n) + size_t(x - 1)].kind != RoadKind::None)
                ++d;
            if (x < n && m_stripsX[size_t(z) * size_t(n) + size_t(x)].kind != RoadKind::None)
                ++d;
        }
        if (x > 0 && x < n) {
            if (z > 0 && m_stripsZ[size_t(x) * size_t(n) + size_t(z - 1)].kind != RoadKind::None)
                ++d;
            if (z < n && m_stripsZ[size_t(x) * size_t(n) + size_t(z)].kind != RoadKind::None)
                ++d;
        }
        return d;
    };
    // A bridge on a country road goes with it.
    auto rural = [](RoadKind k) { return k == RoadKind::Country || k == RoadKind::Bridge; };
    for (bool changed = true; changed;) {
        changed = false;
        for (int line = 1; line < n; ++line)
            for (int i = 0; i < n; ++i) {
                Strip& sx = m_stripsX[size_t(line) * size_t(n) + size_t(i)];
                if (rural(sx.kind) && !sx.lane && (degree(i, line) == 1 || degree(i + 1, line) == 1)) {
                    sx.kind = RoadKind::None;
                    changed = true;
                }
                Strip& sz = m_stripsZ[size_t(line) * size_t(n) + size_t(i)];
                if (rural(sz.kind) && !sz.lane && (degree(line, i) == 1 || degree(line, i + 1) == 1)) {
                    sz.kind = RoadKind::None;
                    changed = true;
                }
            }
    }
    // ...and a loop of them out in the fields that no town's streets reach goes too.
    std::vector<uint8_t> reached(size_t(n + 1) * size_t(n + 1), 0);
    std::vector<glm::ivec2> todo;
    auto reach = [&](int x, int z) {
        uint8_t& r = reached[size_t(z) * size_t(n + 1) + size_t(x)];
        if (!r) {
            r = 1;
            todo.push_back({x, z});
        }
    };
    for (int line = 1; line < n; ++line)
        for (int i = 0; i < n; ++i) {
            if (m_stripsX[size_t(line) * size_t(n) + size_t(i)].kind == RoadKind::Street) {
                reach(i, line);
                reach(i + 1, line);
            }
            if (m_stripsZ[size_t(line) * size_t(n) + size_t(i)].kind == RoadKind::Street) {
                reach(line, i);
                reach(line, i + 1);
            }
        }
    while (!todo.empty()) {
        const glm::ivec2 c = todo.back();
        todo.pop_back();
        if (c.y > 0 && c.y < n) {
            if (c.x > 0 && rural(m_stripsX[size_t(c.y) * size_t(n) + size_t(c.x - 1)].kind))
                reach(c.x - 1, c.y);
            if (c.x < n && rural(m_stripsX[size_t(c.y) * size_t(n) + size_t(c.x)].kind))
                reach(c.x + 1, c.y);
        }
        if (c.x > 0 && c.x < n) {
            if (c.y > 0 && rural(m_stripsZ[size_t(c.x) * size_t(n) + size_t(c.y - 1)].kind))
                reach(c.x, c.y - 1);
            if (c.y < n && rural(m_stripsZ[size_t(c.x) * size_t(n) + size_t(c.y)].kind))
                reach(c.x, c.y + 1);
        }
    }
    for (int line = 1; line < n; ++line)
        for (int i = 0; i < n; ++i) {
            Strip& sx = m_stripsX[size_t(line) * size_t(n) + size_t(i)];
            if (rural(sx.kind) && !reached[size_t(line) * size_t(n + 1) + size_t(i)])
                sx.kind = RoadKind::None;
            Strip& sz = m_stripsZ[size_t(line) * size_t(n) + size_t(i)];
            if (rural(sz.kind) && !reached[size_t(i) * size_t(n + 1) + size_t(line)])
                sz.kind = RoadKind::None;
        }
}

void World::layEl()
{
    const int n = blocksPerSide();
    auto markX = [&](int lineZ, int a, int b) { // between intersections a and b on line lineZ
        const int bx = std::min(a, b);
        if (lineZ > 0 && lineZ < n && bx >= 0 && bx < n)
            m_stripsX[size_t(lineZ) * size_t(n) + size_t(bx)].el = true;
    };
    auto markZ = [&](int lineX, int a, int b) {
        const int bz = std::min(a, b);
        if (lineX > 0 && lineX < n && bz >= 0 && bz < n)
            m_stripsZ[size_t(lineX) * size_t(n) + size_t(bz)].el = true;
    };
    for (const ElLine& line : shytown::elLines()) {
        std::vector<glm::ivec2> pts;
        for (const glm::vec2& m : line.path)
            pts.push_back({int(std::lround(m.x / 16.0f)) + shytown::kGridLineX, int(std::lround(m.y / 16.0f)) + shytown::kGridLineZ});
        for (size_t k = 0; k + 1 < pts.size(); ++k) {
            glm::ivec2 c = pts[k];
            const glm::ivec2 e = pts[k + 1];
            const int dx = std::abs(e.x - c.x), dz = std::abs(e.y - c.y);
            const int sx = e.x > c.x ? 1 : -1, sz = e.y > c.y ? 1 : -1;
            // Walk the grid toward the end, in runs as long as the line's slope allows.
            int err = 0;
            while (c != e) {
                const bool stepX = c.y == e.y || (c.x != e.x && err + dz <= dx / 2 + dz / 2 && dx >= dz) ||
                                   (c.x != e.x && dx > 0 && float(std::abs(e.x - c.x)) / float(dx) > float(std::abs(e.y - c.y)) / float(std::max(dz, 1)));
                if (stepX) {
                    markX(c.y, c.x, c.x + sx);
                    c.x += sx;
                    err += dz;
                } else {
                    markZ(c.x, c.y, c.y + sz);
                    c.y += sz;
                    err -= dx;
                }
            }
        }
    }
}

// Debtroit's loop (reference board: the city's 1987 elevated people mover, 4.7 km one way round
// downtown with 13 stations): a rectangle of open streets round the core, the biggest of a few
// that runs on open streets only, kept off the landmarks' closed streets. Drawn as a concrete
// guideway on the El strips (GroundMeshes: guidewayStrip).
void World::layDebtroitLoop()
{
    if (m_settlements.empty() || !m_settlements.front().isCity)
        return;
    const int n = blocksPerSide();
    const glm::vec2 core = m_cityFront + glm::vec2(0.0f, -520.0f);
    const int cx = int(std::lround((core.x - m_origin.x) / pitch())), cz = int(std::lround((core.y - m_origin.y) / pitch()));
    auto open = [&](RoadKind k) { return k != RoadKind::None && k != RoadKind::Bridge; };
    auto fits = [&](int x0, int x1, int z0, int z1) {
        if (x0 < 1 || z0 < 1 || x1 >= n || z1 >= n)
            return false;
        for (int x = x0; x < x1; ++x)
            for (const int z : {z0, z1}) {
                if (!open(roadX(x, z)))
                    return false;
                const glm::vec2 c = m_origin + glm::vec2(float(x) + 0.5f, float(z)) * pitch();
                if (m_island->shoreDistance(c) < 40.0f || std::abs(m_island->heightAt(c)) > 1.5f)
                    return false;
            }
        for (int z = z0; z < z1; ++z)
            for (const int x : {x0, x1})
                if (!open(roadZ(x, z)))
                    return false;
        return true;
    };
    // The longest rectangle round the core, each side 2 to 7 lines out from it.
    glm::ivec4 best{0};
    int bestLength = 0;
    for (int w = 2; w <= 7; ++w)
        for (int e = 2; e <= 7; ++e)
            for (int no = 2; no <= 7; ++no)
                for (int so = 2; so <= 6; ++so) {
                    const int length = 2 * ((w + e) + (no + so));
                    if (length > bestLength && fits(cx - w, cx + e, cz - no, cz + so)) {
                        best = {cx - w, cz - no, cx + e, cz + so};
                        bestLength = length;
                    }
                }
    if (bestLength == 0)
        return;
    const int x0 = best.x, z0 = best.y, x1 = best.z, z1 = best.w;
    for (int x = x0; x < x1; ++x)
        for (const int z : {z0, z1})
            m_stripsX[size_t(z) * size_t(n) + size_t(x)].el = true;
    for (int z = z0; z < z1; ++z)
        for (const int x : {x0, x1})
            m_stripsZ[size_t(x) * size_t(n) + size_t(z)].el = true;
    m_loopLines = best;
}

const World::BlockInfo* World::info(int bx, int bz) const
{
    static const BlockInfo kOutside{BlockKind::Water, -1, -1, -1, 0.0f};
    const int n = blocksPerSide();
    if (bx < 0 || bz < 0 || bx >= n || bz >= n)
        return &kOutside;
    return &m_blocks[size_t(bz) * size_t(n) + size_t(bx)];
}

const World::Strip* World::stripX(int bx, int lineZ) const
{
    const int n = blocksPerSide();
    if (bx < 0 || bx >= n || lineZ <= 0 || lineZ >= n)
        return nullptr;
    return &m_stripsX[size_t(lineZ) * size_t(n) + size_t(bx)];
}

const World::Strip* World::stripZ(int lineX, int bz) const
{
    const int n = blocksPerSide();
    if (bz < 0 || bz >= n || lineX <= 0 || lineX >= n)
        return nullptr;
    return &m_stripsZ[size_t(lineX) * size_t(n) + size_t(bz)];
}

RoadKind World::roadX(int bx, int lineZ) const
{
    const Strip* s = stripX(bx, lineZ);
    if (!s)
        return RoadKind::None;
    if (s->kind == RoadKind::Bridge && anySpansDown() && (spanState(0, lineZ, bx) & kSpanDeckDown))
        return RoadKind::None; // fallen into the river
    return s->kind;
}

std::atomic<uint8_t>* World::spanSlot(int axis, int line, int i) const
{
    const int n = blocksPerSide();
    if (i < 0 || i >= n || line <= 0 || line >= n || !m_spanX)
        return nullptr;
    return &(axis == 0 ? m_spanX : m_spanZ)[size_t(line) * size_t(n) + size_t(i)];
}

uint8_t World::spanState(int axis, int line, int i) const
{
    if (!anySpansDown())
        return 0;
    const std::atomic<uint8_t>* a = spanSlot(axis, line, i);
    return a ? a->load(std::memory_order_acquire) : 0;
}

void World::setSpanState(int axis, int line, int i, uint8_t bits) const
{
    std::atomic<uint8_t>* a = spanSlot(axis, line, i);
    if (!a)
        return;
    const uint8_t before = a->exchange(bits, std::memory_order_acq_rel);
    if ((before != 0) != (bits != 0))
        m_spansDown.fetch_add(bits != 0 ? 1 : -1, std::memory_order_relaxed);
}

void World::clearSpanStates() const
{
    const int n = blocksPerSide();
    if (!m_spanX)
        return;
    for (size_t k = 0; k < size_t(n + 1) * size_t(n); ++k) {
        m_spanX[k].store(0, std::memory_order_relaxed);
        m_spanZ[k].store(0, std::memory_order_relaxed);
    }
    m_spansDown.store(0, std::memory_order_release);
}

RoadKind World::roadZ(int lineX, int bz) const
{
    const Strip* s = stripZ(lineX, bz);
    if (!s)
        return RoadKind::None;
    if (s->kind == RoadKind::Bridge && anySpansDown() && (spanState(1, lineX, bz) & kSpanDeckDown))
        return RoadKind::None;
    return s->kind;
}

float World::bridgeDeckX(int bx, int lineZ) const
{
    const Strip* s = stripX(bx, lineZ);
    return s ? s->deck : 0.0f;
}

float World::bridgeDeckZ(int lineX, int bz) const
{
    const Strip* s = stripZ(lineX, bz);
    return s ? s->deck : 0.0f;
}

RoadKind World::intersectionKind(int lineX, int lineZ) const
{
    const RoadKind k[4] = {roadX(lineX - 1, lineZ), roadX(lineX, lineZ), roadZ(lineX, lineZ - 1), roadZ(lineX, lineZ)};
    for (RoadKind want : {RoadKind::Street, RoadKind::Bridge, RoadKind::Country})
        for (RoadKind r : k)
            if (r == want)
                return want;
    return RoadKind::None;
}

bool World::elX(int bx, int lineZ) const
{
    const Strip* s = stripX(bx, lineZ);
    return s && s->el;
}

bool World::elZ(int lineX, int bz) const
{
    const Strip* s = stripZ(lineX, bz);
    return s && s->el;
}

bool World::elAt(int lineX, int lineZ) const
{
    return elX(lineX - 1, lineZ) || elX(lineX, lineZ) || elZ(lineX, lineZ - 1) || elZ(lineX, lineZ);
}

float World::density(glm::vec2 p) const
{
    const BlockInfo* b = info(blockX(p.x), blockZ(p.y));
    return b->density;
}

float World::densitySmooth(glm::vec2 p) const
{
    const glm::vec2 g = (p - m_origin) / pitch() - 0.5f;
    const glm::vec2 f = glm::fract(g);
    const int bx = int(std::floor(g.x)), bz = int(std::floor(g.y));
    auto at = [&](int x, int z) { return info(x, z)->density; };
    return glm::mix(glm::mix(at(bx, bz), at(bx + 1, bz), f.x), glm::mix(at(bx, bz + 1), at(bx + 1, bz + 1), f.x), f.y);
}

BlockKind World::blockKind(int bx, int bz) const { return info(bx, bz)->kind; }

bool World::isUrban(int bx, int bz) const
{
    const BlockKind k = info(bx, bz)->kind;
    return cityLike(k);
}

BlockPlan World::planBlock(int bx, int bz) const
{
    BlockPlan b;
    b.bx = bx;
    b.bz = bz;
    const glm::vec2 lo = blockMin(bx, bz);
    b.x0 = lo.x;
    b.z0 = lo.y;
    b.x1 = b.x0 + m_s.blockSize;
    b.z1 = b.z0 + m_s.blockSize;
    b.seed = hashOf(m_s.seed, 1, legacyBlock(bx), legacyBlock(bz));
    const BlockInfo* in = info(bx, bz);
    b.kind = in->kind;
    b.density = in->density;
    b.district = in->district;
    if (in->landmark >= 0)
        b.landmark = m_landmarks[size_t(in->landmark)].id;
    b.style = styleOf(in);
    if (b.district < 0)
        b.coastTown = coastTownAt(lo + glm::vec2(m_s.blockSize * 0.5f));
    if (b.kind != BlockKind::Urban)
        return b;
    if (m_springfield && springfield::onSquare(bx, bz)) {
        springfield::squareLots(b, roadWidth() * 0.5f, m_s.year);
        return b;
    }

    std::vector<float> xs, zs;
    bool houses = false, industrial = false;
    lotGrid(bx, bz, xs, zs, houses, industrial);
    const PlaceSite* site = nullptr;
    for (const PlaceSite& ps : m_sites)
        if (ps.valid() && ps.bx == bx && ps.bz == bz)
            site = &ps;
    if (!site)
        for (const UtilitySite& u : m_utility)
            if (u.urban && u.plot.bx == bx && u.plot.bz == bz)
                site = &u.plot;
    bool fuel = false;
    if (!site)
        for (const FuelSite& f : m_fuel)
            if (f.plot.bx == bx && f.plot.bz == bz) {
                site = &f.plot;
                fuel = true;
            }
    if (site) {
        Lot lot{site->x0, site->z0, site->x1, site->z1, hashOf(b.seed, 77)};
        lot.place = site->id;
        lot.utility = site->id == PlaceId::None; // a substation yard (power/) or gas station (fuel/), drawn by the game
        lot.fuel = fuel;
        lot.facing = site->facing;
        b.lots.push_back(lot);
    }
    const float gap = houses && !m_springfield ? 2.5f : 0.25f;
    for (size_t i = 0; i + 1 < xs.size(); ++i)
        for (size_t j = 0; j + 1 < zs.size(); ++j) {
            if (site && int(i) >= site->i0 && int(i) <= site->i1 && int(j) >= site->j0 && int(j) <= site->j1)
                continue; // the hand-built place stands here
            Lot lot{xs[i] + gap, zs[j] + gap, xs[i + 1] - gap, zs[j + 1] - gap, hashOf(b.seed, 7, i, j)};
            lot.house = houses;
            // Shops sit on the edge of the block, with the door to the street.
            const bool edge = i == 0 || j == 0 || i + 2 == xs.size() || j + 2 == zs.size();
            Random shopRng(hashOf(lot.seed, 5));
            const float shopChance = industrial ? 0.08f : b.style == DistrictKind::Downtown ? 0.4f : 0.3f;
            // (An island town's main street has little shops among the houses.)
            const bool mainStreet = b.coastTown != CoastTown::None && b.density > 0.3f;
            if ((!houses || mainStreet) && edge && lot.x1 - lot.x0 >= 11.0f && lot.z1 - lot.z0 >= 11.0f && shopRng.chance(shopChance)) {
                lot.shop = ShopKind(1 + shopRng.next() % 3);
                lot.facing = j == 0 ? 0 : j + 2 == zs.size() ? 1 : i == 0 ? 2 : 3;
                // The door must open onto a street, not a riverbank or a park.
                const bool streetThere = lot.facing == 0 ? roadX(bx, bz) == RoadKind::Street
                                       : lot.facing == 1 ? roadX(bx, bz + 1) == RoadKind::Street
                                       : lot.facing == 2 ? roadZ(bx, bz) == RoadKind::Street
                                                         : roadZ(bx + 1, bz) == RoadKind::Street;
                if (!streetThere)
                    lot.shop = ShopKind::None;
                if (lot.shop != ShopKind::None) {
                    lot.house = false;
                    lot.lowRise = mainStreet;
                }
            }
            if (m_springfield) {
                lot.maxFloors = m_springfield->maxFloors(bx, bz);
                if (lot.maxFloors == 2 && Random(hashOf(lot.seed, 9)).chance(0.6f))
                    lot.maxFloors = 1; // out on the highway streets most shops have one floor
                lot.masonry = true;
            } else if (m_s.year > 0 && m_s.year < 1969) {
                // How tall the city could be (List of tallest buildings in Chicago): 23 storeys and the odd
                // tower until the Board of Trade's 44 (1930), then nothing past 45 until 1969. The Loop got
                // no new skyscraper between the Depression and the Inland Steel Building (1957), which also
                // brought the first glass and steel walls, so before it only one tall lot in three is built up.
                Random then(hashOf(lot.seed, 1957));
                const bool rare = m_s.year < 1957 && !then.chance(0.33f);
                lot.maxFloors = m_s.year < 1930 || rare ? 12 + then.range(0, 11) : 45;
                lot.masonry = m_s.year < 1957;
            } else if (in->style >= 0) {
                // A state city's own look (St. Lose after St. Louis): a brick and terracotta downtown
                // of ten to twenty floors with only the odd tower past thirty (the tallest there is
                // 42), warehouses of five or six, and two- and three-storey red-brick flats behind.
                // Debtroit after Detroit: a 1920s downtown of stone and coloured brick, twelve to
                // twenty-five floors with towers of thirty to forty-seven (the Penobscot's 47, the
                // Guardian's 43), mid-rises of four to ten up the avenue, factories of one to four
                // floors, and brick bungalows and two-flats of one and a half to two.
                const bool debtroit = m_s.state == states::State::Mittengan;
                Random own(hashOf(lot.seed, 1764));
                switch (DistrictKind(in->style)) {
                case DistrictKind::Downtown:
                    if (debtroit)
                        lot.maxFloors = own.chance(0.12f) ? 30 + own.range(0, 17) : 12 + own.range(0, 13);
                    else
                        lot.maxFloors = own.chance(0.08f) ? 30 + own.range(0, 12) : 10 + own.range(0, 10);
                    lot.masonry = !own.chance(0.2f);
                    break;
                case DistrictKind::Midrise:
                    lot.maxFloors = debtroit ? 4 + own.range(0, 6) : 5 + own.range(0, 7);
                    lot.masonry = true;
                    break;
                case DistrictKind::Industrial:
                    lot.maxFloors = debtroit ? 1 + own.range(0, 3) : 2 + own.range(0, 4);
                    lot.masonry = true;
                    break;
                default:
                    lot.maxFloors = lot.shop != ShopKind::None ? 2 + own.range(0, 1) : debtroit ? 2 : 3;
                    lot.masonry = true;
                    break;
                }
            }
            b.lots.push_back(lot);
        }
    // A city avenue on the slant (Debtroit's half-wheel) takes the lots it crosses: the rest of the
    // block stays, in wedges either side of it.
    if (neighbourState() && m_roads && !b.lots.empty()) {
        std::vector<Lot> kept;
        for (const Lot& lot : b.lots) {
            bool under = false;
            const int nu = 1 + int((lot.x1 - lot.x0) / 6.0f), nv = 1 + int((lot.z1 - lot.z0) / 6.0f);
            for (int i = 0; i <= nu && !under; ++i)
                for (int j = 0; j <= nv && !under; ++j)
                    under = m_roads->onAvenue({glm::mix(lot.x0, lot.x1, float(i) / float(nu)), glm::mix(lot.z0, lot.z1, float(j) / float(nv))}, 2.5f);
            if (!under) {
                kept.push_back(lot);
                continue;
            }
            // What's left of the lot beside the avenue: a little lawn with trees (like the real
            // city's small triangle parks between the diagonals), or a car park.
            if (lot.x1 - lot.x0 < 8.0f || lot.z1 - lot.z0 < 8.0f)
                continue;
            Random own(hashOf(lot.seed, 0xA7E));
            if (own.chance(0.55f)) {
                b.yards.push_back({lot.x0, lot.z0, lot.x1, lot.z1});
                for (int t = 0; t < 6; ++t) {
                    const glm::vec2 q{own.range(lot.x0 + 3.0f, lot.x1 - 3.0f), own.range(lot.z0 + 3.0f, lot.z1 - 3.0f)};
                    if (!m_roads->onAvenue(q, 4.0f))
                        b.yardTrees.push_back(q);
                }
            } else
                b.parking.push_back({lot.x0 + 0.5f, lot.z0 + 0.5f, lot.x1 - 0.5f, lot.z1 - 0.5f});
        }
        b.lots.swap(kept);
    }
    // A neighbour state's town thins out at its edge into loose houses on their own yards, not a
    // hard line of full blocks: the thinner the block, the more of its houses are left unbuilt.
    if (neighbourState() && houses && !site) {
        float keep = b.density < kUrbanThreshold + 0.22f
                         ? 0.3f + 0.6f * glm::smoothstep(kUrbanThreshold, kUrbanThreshold + 0.22f, b.density)
                         : 1.0f;
        keep *= 1.0f - prairie(glm::vec2(b.x0 + b.x1, b.z0 + b.z1) * 0.5f); // Debtroit's empty lots
        stateYards(b, gap, keep);
    }
    if (m_springfield)
        townLots(b);
    return b;
}

void World::townLots(BlockPlan& b) const
{
    // Highway streets are car parks with shops behind them; downtown is built up to the pavement, with the
    // odd gap where something came down.
    const float openShare = b.style == DistrictKind::Neighbour && b.density < 0.4f ? 0.45f
                          : b.style == DistrictKind::Industrial ? 0.3f : m_s.year > 0 && m_s.year < 1965 ? 0.05f : 0.14f;
    std::vector<Lot> kept;
    for (Lot& lot : b.lots) {
        if (lot.place != PlaceId::None || lot.utility) {
            kept.push_back(lot);
            continue;
        }
        Random rng(hashOf(lot.seed, 1838)); // the year the town was laid out
        const float w = lot.x1 - lot.x0, d = lot.z1 - lot.z0;
        lot.year = int16_t(m_s.year);
        if (!lot.house) {
            if (lot.shop == ShopKind::None && rng.chance(openShare))
                b.parking.push_back({lot.x0, lot.z0, lot.x1, lot.z1});
            else
                kept.push_back(lot);
            continue;
        }
        // A house stands back from its street behind a lawn, its drive beside it, its yard and trees behind.
        const bool alongX = d >= w;                // the row runs along X: it fronts north or south
        const float mid = alongX ? (b.z0 + b.z1) * 0.5f : (b.x0 + b.x1) * 0.5f;
        const bool low = (alongX ? (lot.z0 + lot.z1) : (lot.x0 + lot.x1)) * 0.5f < mid;
        const float width = alongX ? w : d, deep = alongX ? d : w;
        // The kind of house that street was built with (springfield/Houses.h): its walls stand 1 m inside the lot.
        const glm::vec2 fromSquare(float(b.bx - springfield::kSquareLine) + 0.5f, float(b.bz - springfield::kSquareLine) + 0.5f);
        const springfield::Plot plot = springfield::plotFor(lot.seed, glm::length(fromSquare), width, m_s.year);
        const float houseW = std::min(plot.width + 2.0f, width - 0.4f), houseD = std::min(plot.depth + 2.0f, deep - 9.0f);
        lot.home = plot.kind;
        lot.built = int16_t(plot.built);
        lot.garageInside = plot.garageInside;
        const float back = rng.range(6.0f, 9.0f); // from the pavement: 25 to 35 ft to the walls
        const bool driveLow = rng.chance(0.5f);
        // u across the lot, v in from its street.
        auto rect = [&](float u0, float u1, float v0, float v1) {
            const float a0 = (alongX ? lot.x0 : lot.z0) + u0, a1 = (alongX ? lot.x0 : lot.z0) + u1;
            const float front = alongX ? (low ? lot.z0 : lot.z1) : (low ? lot.x0 : lot.x1);
            const float c0 = low ? front + v0 : front - v1, c1 = low ? front + v1 : front - v0;
            return alongX ? glm::vec4(a0, c0, a1, c1) : glm::vec4(c0, a0, c1, a1);
        };
        const glm::vec4 h = driveLow ? rect(width - houseW, width, back, back + houseD) : rect(0.0f, houseW, back, back + houseD);
        // u runs one way along the street whatever side the house is on; the house's own left and right (seen from
        // the street) flip with it.
        b.yards.push_back(rect(-0.25f, width + 0.25f, -0.25f, deep + 0.25f));
        const bool flipped = alongX ? low : !low;
        const float hu0 = driveLow ? width - houseW : 0.0f;
        lot.driveRight = driveLow == flipped;
        if (plot.garageInside) {
            // Straight up to the garage door in the front of the house.
            const float du0 = driveLow ? hu0 + 1.3f : hu0 + houseW - 1.3f - plot.garageWidth;
            b.drives.push_back(rect(du0, du0 + plot.garageWidth, -0.5f, back + 1.02f));
        } else if (width - houseW > 2.4f) {
            const float end = plot.garageBehind ? back + houseD + 2.0f : back + houseD * 0.7f;
            const float du = driveLow ? 0.3f : width - 3.0f;
            if (plot.built < 1945) { // two strips of concrete, grass between, for the car's wheels
                b.drives.push_back(rect(du + 0.2f, du + 0.95f, -0.5f, end));
                b.drives.push_back(rect(du + 1.75f, du + 2.5f, -0.5f, end));
            } else {
                b.drives.push_back(rect(du, du + 2.7f, -0.5f, end));
            }
            if (plot.garageBehind && end + 6.2f < deep) {
                const glm::vec4 g = driveLow ? rect(0.0f, 3.7f, end, end + 6.0f) : rect(width - 3.7f, width, end, end + 6.0f);
                b.sheds.push_back({g.x, g.y, g.z, g.w, alongX ? (low ? 0 : 1) : (low ? 2 : 3), hashOf(lot.seed, 0x6A7A), plot.kind});
            }
        }
        // The front walk, from the pavement to the foot of the steps.
        {
            Lot sited = lot;
            const glm::vec4 h2 = driveLow ? rect(width - houseW, width, back, back + houseD) : rect(0.0f, houseW, back, back + houseD);
            sited.x0 = h2.x, sited.z0 = h2.y, sited.x1 = h2.z, sited.z1 = h2.w;
            sited.facing = alongX ? (low ? 0 : 1) : (low ? 2 : 3);
            const float door = springfield::houseLook(sited).door;
            const float u = hu0 + 1.0f + (houseW - 2.0f) * (flipped ? 1.0f - door : door);
            b.drives.push_back(rect(u - 0.55f, u + 0.55f, -0.5f, back + 1.0f));
        }
        auto point = [&](float u, float v) {
            const float a = (alongX ? lot.x0 : lot.z0) + u;
            const float c = alongX ? (low ? lot.z0 + v : lot.z1 - v) : (low ? lot.x0 + v : lot.x1 - v);
            return alongX ? glm::vec2(a, c) : glm::vec2(c, a);
        };
        if (rng.chance(0.4f)) // one on the front lawn, off the drive
            b.yardTrees.push_back(point(driveLow ? width * 0.7f : width * 0.3f, back * 0.45f));
        for (int i = rng.range(1, 3); i > 0 && back + houseD + 5.0f < deep; --i)
            b.yardTrees.push_back(point(rng.range(2.0f, width - 2.0f), rng.range(back + houseD + 4.0f, deep - 0.5f)));
        lot.x0 = h.x;
        lot.z0 = h.y;
        lot.x1 = h.z;
        lot.z1 = h.w;
        lot.facing = alongX ? (low ? 0 : 1) : (low ? 2 : 3);
        kept.push_back(lot);
    }
    b.lots.swap(kept);
}

void World::growStateCounties()
{
    // Grow every county out from its towns at once (Dijkstra over a 100 m grid). A step costs its
    // length, more again for the climb (so ridges part counties) and a lot to cross a river
    // outside a town (so rivers do). Where two counties' growth meets is the border: like real
    // county lines, which mostly follow rivers and divides, not a box round the middle.
    m_countyN = int(std::ceil(sizeMetres() / m_countyCell));
    const int n = m_countyN;
    std::vector<float> h(size_t(n) * n), cost(size_t(n) * n, 1e30f);
    std::vector<uint8_t> river(size_t(n) * n, 0);
    m_countyGrid.assign(size_t(n) * n, 0);
    auto at = [&](int x, int z) { return m_origin + (glm::vec2(x, z) + 0.5f) * m_countyCell; };
    auto inTown = [&](glm::vec2 p) {
        for (const Settlement& t : m_settlements)
            if (glm::distance(p, t.centre) < t.radius * 1.1f)
                return true;
        return false;
    };
    for (int z = 0; z < n; ++z)
        for (int x = 0; x < n; ++x) {
            const glm::vec2 p = at(x, z);
            h[size_t(z) * n + x] = std::max(m_island->heightAt(p), kWaterLevel);
            const RiverInfo r = m_island->river(p);
            river[size_t(z) * n + x] = r.distance < r.halfWidth + m_countyCell * 1.1f && !inTown(p);
        }
    using Item = std::pair<float, int>;
    std::priority_queue<Item, std::vector<Item>, std::greater<Item>> open;
    for (const Settlement& t : m_settlements) {
        if (t.county < 0 || t.county >= int(m_counties.size()))
            continue;
        const int x = std::clamp(int((t.centre.x - m_origin.x) / m_countyCell), 0, n - 1);
        const int z = std::clamp(int((t.centre.y - m_origin.y) / m_countyCell), 0, n - 1);
        cost[size_t(z) * n + x] = 0.0f;
        m_countyGrid[size_t(z) * n + x] = int8_t(t.county);
        open.push({0.0f, z * n + x});
    }
    const int dx[8] = {1, -1, 0, 0, 1, 1, -1, -1}, dz[8] = {0, 0, 1, -1, 1, -1, 1, -1};
    while (!open.empty()) {
        const auto [c, i] = open.top();
        open.pop();
        if (c > cost[size_t(i)])
            continue;
        const int x = i % n, z = i / n;
        for (int k = 0; k < 8; ++k) {
            const int nx = x + dx[k], nz = z + dz[k];
            if (nx < 0 || nz < 0 || nx >= n || nz >= n)
                continue;
            const size_t j = size_t(nz) * n + nx;
            const float step = m_countyCell * (k < 4 ? 1.0f : 1.41421f);
            const float climb = std::abs(h[j] - h[size_t(i)]);
            // Open water parts counties too (an island off the coast is its own, or its nearest
            // town's), and a river is a border unless a town spans it.
            const bool wet = h[j] <= kWaterLevel + 0.05f;
            const float add = step * (wet ? 6.0f : 1.0f) + climb * 18.0f + (river[j] && !river[size_t(i)] ? 4000.0f : 0.0f);
            if (c + add < cost[j]) {
                cost[j] = c + add;
                m_countyGrid[j] = m_countyGrid[size_t(i)];
                open.push({cost[j], int(j)});
            }
        }
    }
}

int World::countyAt(glm::vec2 p) const
{
    if (m_springfield)
        return 0;
    if (!m_countyGrid.empty()) {
        // A little wobble so the 100 m cells don't show as steps on the map.
        const glm::vec2 q = p + glm::vec2(valueNoise(p / 90.0f, m_s.seed + 23) - 0.5f,
                                          valueNoise(p / 90.0f, m_s.seed + 24) - 0.5f) * 70.0f;
        const int x = std::clamp(int((q.x - m_origin.x) / m_countyCell), 0, m_countyN - 1);
        const int z = std::clamp(int((q.y - m_origin.y) / m_countyCell), 0, m_countyN - 1);
        return m_countyGrid[size_t(z) * m_countyN + x];
    }
    const glm::vec2 m = shytown::toMap(p, m_origin);
    if (m.x > -60.0f && m.y > -60.0f && m.x < 1060.0f && m.y < 1460.0f)
        return 0; // Shy Town is all Crook County
    // Wobble the borders so counties aren't straight-edged.
    const glm::vec2 q = p + glm::vec2(valueNoise(p / 1500.0f, m_s.seed + 21) - 0.5f,
                                      valueNoise(p / 1500.0f, m_s.seed + 22) - 0.5f) * 900.0f;
    int best = 0;
    float bestD = 1e30f;
    for (size_t k = 1; k < m_counties.size(); ++k) {
        const float d = glm::distance(q, m_counties[k].seat);
        if (d < bestD) {
            bestD = d;
            best = int(k);
        }
    }
    return best;
}

const Settlement* World::settlementAt(glm::vec2 p) const
{
    if (districtAt(p))
        return &m_settlements.front();
    const Settlement* best = nullptr;
    float bestScore = 0.0f;
    for (const Settlement& s : m_settlements) {
        if (s.isCity && !(neighbourState() && s.radius > 0.0f))
            continue;
        const float t = glm::distance(p, s.centre) / s.radius;
        const float score = s.peak * (1.0f - t);
        if (t < 0.85f && score > bestScore) {
            bestScore = score;
            best = &s;
        }
    }
    return best;
}

void World::findSpawn(glm::vec3& position, glm::vec3& lookAt) const
{
    const glm::vec2 c = m_settlements.front().centre;
    const int cbx = blockX(c.x), cbz = blockZ(c.y);
    for (int r = 0; r < 12; ++r)
        for (int bz = cbz - r; bz <= cbz + r; ++bz)
            for (int bx = cbx - r; bx <= cbx + r; ++bx) {
                if (std::max(std::abs(bx - cbx), std::abs(bz - cbz)) != r)
                    continue;
                const BlockPlan b = planBlock(bx, bz);
                for (const Lot& lot : b.lots) {
                    if (lot.shop == ShopKind::None)
                        continue;
                    const glm::vec2 mid{(lot.x0 + lot.x1) * 0.5f, (lot.z0 + lot.z1) * 0.5f};
                    glm::vec2 door, out;
                    switch (lot.facing) {
                    case 0: door = {mid.x, lot.z0}; out = {0, -1}; break;
                    case 1: door = {mid.x, lot.z1}; out = {0, 1}; break;
                    case 2: door = {lot.x0, mid.y}; out = {-1, 0}; break;
                    default: door = {lot.x1, mid.y}; out = {1, 0}; break;
                    }
                    // Stand at the kerb, a little off to one side.
                    const glm::vec2 side{-out.y, out.x};
                    const glm::vec2 p = door + out * 3.6f + side * 4.5f;
                    position = {p.x, 1.85f, p.y};
                    lookAt = {door.x, 2.0f, door.y};
                    return;
                }
            }
    position = {c.x, 40.0f, c.y + 200.0f};
    lookAt = {c.x, 30.0f, c.y};
}

glm::vec3 World::nearestDryLand(glm::vec2 p) const
{
    for (float r = 4.0f; r < 3000.0f; r *= 1.25f) {
        const int steps = std::max(8, int(r * 6.283f / 6.0f));
        for (int i = 0; i < steps; ++i) {
            const float a = 6.2831853f * float(i) / float(steps);
            const glm::vec2 q = p + glm::vec2(std::cos(a), std::sin(a)) * r;
            const float h = m_island->heightAt(q);
            if (h > 0.05f || (h > -0.05f && m_island->shoreDistance(q) > 30.0f)) {
                const RiverInfo ri = m_island->river(q);
                if (ri.distance > ri.halfWidth + 3.0f)
                    return {q.x, h, q.y};
            }
        }
    }
    return {p.x, 0.0f, p.y};
}

std::shared_ptr<const std::vector<GroundCrater>> World::craters() const
{
    std::lock_guard<std::mutex> lock(m_craterMutex);
    return m_craters;
}

void World::setCraters(std::vector<GroundCrater> craters) const
{
    auto next = std::make_shared<const std::vector<GroundCrater>>(std::move(craters));
    std::lock_guard<std::mutex> lock(m_craterMutex);
    m_craterCount.store(int(next->size()), std::memory_order_relaxed);
    m_craters = std::move(next);
    m_craterVersion.fetch_add(1, std::memory_order_relaxed);
}

std::shared_ptr<const std::vector<FacadeWound>> World::wounds() const
{
    std::lock_guard<std::mutex> lock(m_craterMutex);
    return m_wounds;
}

void World::setWounds(std::vector<FacadeWound> wounds) const
{
    auto next = std::make_shared<const std::vector<FacadeWound>>(std::move(wounds));
    std::lock_guard<std::mutex> lock(m_craterMutex);
    m_woundCount.store(int(next->size()), std::memory_order_relaxed);
    m_wounds = std::move(next);
}

} // namespace sandbox
