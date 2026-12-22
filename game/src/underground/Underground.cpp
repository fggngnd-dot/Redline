#include "underground/Underground.h"
#include "underground/UgBuild.h"

#include "GroundMeshes.h"
#include "Random.h"
#include "World.h"
#include "WorldMeshes.h"
#include "roads/RoadNetwork.h"
#include "wild/WildCountry.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <map>
#include <memory>
#include <mutex>
#include <unordered_map>

namespace sandbox::underground {

// ---- Site frame -----------------------------------------------------------------

namespace {

glm::vec2 forwardOf(int turn)
{
    switch (turn & 3) {
    case 1: return {1, 0};
    case 2: return {0, -1};
    case 3: return {-1, 0};
    default: return {0, 1};
    }
}

} // namespace

glm::mat3 Site::rotation() const
{
    const glm::vec2 f = forwardOf(turn);
    const glm::vec2 r{f.y, -f.x}; // local +x: right of forward
    return glm::mat3(glm::vec3(r.x, 0, r.y), glm::vec3(0, 1, 0), glm::vec3(f.x, 0, f.y));
}

glm::vec3 Site::dirToWorld(const glm::vec3& l) const { return rotation() * l; }
glm::vec3 Site::toWorld(const glm::vec3& l) const { return origin + rotation() * l; }
glm::vec3 Site::toLocal(const glm::vec3& w) const { return glm::transpose(rotation()) * (w - origin); }

redline::Bounds Site::worldBox(const Box& b) const
{
    redline::Bounds out;
    out.include(toWorld(b.lo));
    out.include(toWorld(b.hi));
    return out;
}

int Site::roomAt(const glm::vec3& w, float pad) const
{
    const glm::vec3 l = toLocal(w);
    if (!extent.contains(l, pad))
        return -1;
    for (size_t i = 0; i < rooms.size(); ++i)
        if (rooms[i].box.contains(l, pad))
            return int(i);
    return -1;
}

// ---- Layouts ------------------------------------------------------------------------

namespace {

Box box(glm::vec3 lo, glm::vec3 hi) { return {glm::min(lo, hi), glm::max(lo, hi)}; }

void finish(Site& s) { build::finishSite(s); }

} // namespace

// The storm cellar's numbers (metres, its own frame: the steps start at z = 0 and go down along +z).
namespace cellardims {
constexpr float kFloor = -2.3f;     // 7 ft 6 in down
constexpr float kHalfW = 1.4f;      // 2.8 m (9 ft) inside
constexpr float kZ0 = 2.45f, kZ1 = 6.45f; // the vault: 4 m (13 ft) long
constexpr float kSpring = -0.6f;    // where the arch starts
constexpr float kApex = 0.2f;       // its crown, just above the yard: the mound covers it
constexpr float kStairHalf = 0.65f; // the steps: 1.3 m wide
constexpr float kStairRun = 2.2f;
constexpr int kRisers = 8;
constexpr float kDoorLow = 0.3f, kDoorHigh = 0.85f; // the doors' slope: front curb, back at the headwall
constexpr float kMoundHalfW = 3.6f, kMoundZ1 = 8.4f;
} // namespace cellardims

namespace bunkerdims {
constexpr float kFloor = -9.0f;
constexpr float kRiser = 0.18f, kTread = 0.26f;
constexpr int kTreads = 24;                     // per flight; 25 risers = 4.5 m
constexpr float kFlightRun = kTread * float(kTreads);
constexpr float kShaftHalf = 1.4f;
constexpr float kShaftZ0 = -1.2f, kTopLanding = 1.2f, kMidLanding = kTopLanding + kFlightRun, kShaftZ1 = 9.1f;
constexpr float kHouseZ0 = 0.0f, kHouseZ1 = 5.2f, kHouseTop = 2.7f;
constexpr float kShaftCeiling = -0.5f;
} // namespace bunkerdims

namespace {

Site makeCellar(const World& w, const Farmstead& f, int bx, int bz)
{
    using namespace cellardims;
    Site s;
    s.kind = SiteKind::StormCellar;
    s.id = hashOf(0x5C3A11ull, bx, bz);
    s.name = "Storm cellar";
    // Beside the farmhouse, between it and the barn: the steps face the house's side, the vault runs back.
    const glm::vec2 at{f.home.x1 + 4.0f, f.home.z0 + 1.5f};
    s.origin = {at.x, groundAt(w, at), at.y};
    s.turn = 0;
    s.floor = kFloor;
    s.rooms.push_back({box({-kStairHalf, kFloor, 0.0f}, {kStairHalf, kDoorHigh, kZ0}), "the steps"});
    s.rooms.push_back({box({-kHalfW, kFloor, kZ0}, {kHalfW, kApex, kZ1}), "the cellar"});
    s.cuts.push_back(box({-kMoundHalfW, 0, -0.35f}, {kMoundHalfW, 0, kMoundZ1}));
    // The doors: two leaves meeting in the middle, sloping up from the front curb to the headwall.
    const glm::vec3 slope = glm::vec3(0.0f, kDoorHigh - kDoorLow, kStairRun);
    for (int side = -1; side <= 1; side += 2) {
        Door d;
        d.kind = DoorKind::CellarLeaf;
        d.hinge = {float(side) * kStairHalf, kDoorLow, 0.0f};
        d.across = {-float(side) * kStairHalf, 0.0f, 0.0f};
        d.up = slope;
        d.inward = glm::normalize(glm::cross(glm::normalize(slope), glm::vec3(1, 0, 0))) * -1.0f; // down into the steps
        if (d.inward.y > 0.0f)
            d.inward = -d.inward;
        d.thickness = 0.06f;
        d.openAngle = -float(side) * 1.9f; // up and over, past upright
        d.speed = 0.9f;
        d.handle = {0.0f, kDoorLow, 0.5f};
        d.colour = glm::vec3(0.36f, 0.42f, 0.36f); // old green paint
        s.doors.push_back(d);
    }
    Lamp lantern;
    lantern.kind = LightKind::Lantern;
    lantern.at = {0.0f, kApex - 0.45f, (kZ0 + kZ1) * 0.5f};
    lantern.radius = 6.5f;
    lantern.room = 1;
    s.lamps.push_back(lantern);
    s.lantern = {kHalfW - 0.25f, kFloor + 1.35f, kZ1 - 0.35f}; // the lighter on the shelf
    Random r(hashOf(s.id, 7));
    // What a farm family keeps down there: the coffee can of rainy-day money, sometimes the good whiskey.
    s.loot.push_back({"strap_20", {-kHalfW + 0.3f, kFloor + 1.36f, kZ1 - 0.25f}, 0.3f});
    if (r.chance(0.5f))
        s.loot.push_back({"old_coin", {-kHalfW + 0.55f, kFloor + 1.36f, kZ1 - 0.25f}, -0.2f});
    finish(s);
    return s;
}

// Rooms below the bunker's shaft, in its frame (origin at the headhouse door; +z into the headhouse).
Site makeBunker(const World& w, glm::vec3 origin, int turn)
{
    using namespace bunkerdims;
    (void)w;
    Site s;
    s.kind = SiteKind::Bunker;
    s.id = 0xB0C4E5ull;
    s.name = "Halloway Hill bunker";
    s.origin = origin;
    s.turn = turn;
    s.floor = kFloor;
    const float F = kFloor;
    // 0: the headhouse, 1: the stair shaft under it.
    s.rooms.push_back({box({-kShaftHalf, kShaftCeiling, 0.3f}, {kShaftHalf, kHouseTop, kHouseZ1 - 0.3f}), "the headhouse"});
    s.rooms.push_back({box({-kShaftHalf, F, kShaftZ0}, {kShaftHalf, kShaftCeiling, kShaftZ1}), "the stairs"});
    // 1: entry and decontamination.
    s.rooms.push_back({box({-5.0f, F, -1.4f}, {-1.7f, F + 2.4f, 1.4f}), "decontamination"});
    // 2: the culvert tunnel.
    s.rooms.push_back({box({-17.3f, F, -1.2f}, {-5.3f, F + 2.6f, 1.2f}), "the tunnel"});
    // 3: the hall.
    s.rooms.push_back({box({-27.6f, F, -4.0f}, {-17.6f, F + 3.1f, 4.0f}), "the hall"});
    // 4: generator room (north of the hall).
    s.rooms.push_back({box({-25.6f, F, 4.3f}, {-19.6f, F + 2.8f, 8.6f}), "the generator room"});
    // 5: radio room (south).
    s.rooms.push_back({box({-25.6f, F, -8.6f}, {-21.4f, F + 2.6f, -4.3f}), "the radio room"});
    // 6: stores (south).
    s.rooms.push_back({box({-21.1f, F, -8.6f}, {-17.6f, F + 2.6f, -4.3f}), "the stores"});
    // 7: the escape crawlway, 8: the ladder shaft up to the hatch.
    s.rooms.push_back({box({-33.0f, F, -0.6f}, {-27.9f, F + 2.0f, 0.6f}), "the escape tunnel"});
    s.rooms.push_back({box({-34.1f, F, -0.6f}, {-33.0f, 0.0f, 0.6f}), "the escape ladder"});

    // Holes in the ground: the headhouse and the escape hatch's collar.
    s.cuts.push_back(box({-1.7f, 0, kHouseZ0}, {1.7f, 0, kHouseZ1}));
    s.cuts.push_back(box({-34.4f, 0, -0.9f}, {-32.7f, 0, 0.9f}));

    // Doors. The headhouse's steel door (opens out), the blast door (into decon), the escape hatch.
    Door top;
    top.kind = DoorKind::Hinged;
    top.hinge = {-0.5f, 0.0f, 0.0f};
    top.across = {1.0f, 0.0f, 0.0f};
    top.up = {0.0f, 2.1f, 0.0f};
    top.inward = {0.0f, 0.0f, 1.0f};
    top.thickness = 0.06f;
    top.openAngle = 1.75f; // out toward -z
    top.speed = 1.1f;
    top.handle = {0.3f, 0.0f, 0.15f};
    top.colour = {0.30f, 0.34f, 0.30f};
    s.doors.push_back(top);
    Door blast;
    blast.kind = DoorKind::Blast;
    blast.hinge = {-1.4f, F, -0.65f};
    blast.across = {0.0f, 0.0f, 1.1f};
    blast.up = {0.0f, 2.1f, 0.0f};
    blast.inward = {-1.0f, 0.0f, 0.0f};
    blast.thickness = 0.3f;
    blast.openAngle = -1.7f; // swings into decon
    blast.speed = 0.28f;     // about 3.5 s: a tonne and a half on its hinges
    blast.handle = {-1.0f, F, 0.0f};
    blast.colour = {0.42f, 0.44f, 0.40f};
    s.doors.push_back(blast);
    Door hatch;
    hatch.kind = DoorKind::Hatch;
    hatch.hinge = {-34.1f, 0.12f, -0.6f};
    hatch.across = {1.1f, 0.0f, 0.0f};
    hatch.up = {0.0f, 0.0f, 1.2f};
    hatch.inward = {0.0f, -1.0f, 0.0f};
    hatch.thickness = 0.05f;
    hatch.openAngle = 1.75f;
    hatch.speed = 1.0f;
    hatch.openFromOutside = false; // rusted shut from above; open it from the ladder
    hatch.handle = {-33.55f, 0.0f, 0.0f};
    hatch.colour = {0.33f, 0.24f, 0.17f}; // rust
    s.doors.push_back(hatch);

    Ladder ladder;
    ladder.bottom = {-33.4f, F, 0.0f};
    ladder.top = {-33.55f, 0.0f, 1.4f};
    ladder.hatch = 2;
    s.ladders.push_back(ladder);

    // Lights: tubes on the generator, two red battery lamps that are always on.
    auto tube = [&](glm::vec3 at, glm::vec3 half, int room, float radius) {
        Lamp l;
        l.kind = LightKind::Tube;
        l.at = at;
        l.lineHalf = half;
        l.room = room;
        l.radius = radius;
        s.lamps.push_back(l);
    };
    tube({-0.75f, kHouseTop - 0.15f, 3.0f}, {0, 0, 0.6f}, 0, 6.0f);
    tube({0.75f, kShaftCeiling - 0.1f, 4.5f}, {0, 0, 0.6f}, 1, 7.0f);
    tube({0.0f, kShaftCeiling - 0.1f, 8.4f}, {0.6f, 0, 0}, 1, 7.0f);
    tube({0.3f, F + 2.4f, -1.1f}, {0.6f, 0, 0}, 1, 6.0f);
    tube({-3.35f, F + 2.3f, 0.0f}, {0, 0, 0.6f}, 2, 5.0f);
    for (float x : {-8.0f, -12.0f, -16.0f})
        tube({x, F + 2.4f, 0.0f}, {0.6f, 0, 0}, 3, 5.0f);
    for (float x : {-25.0f, -20.2f})
        for (float z : {-2.0f, 2.0f})
            tube({x, F + 3.0f, z}, {0.6f, 0, 0}, 4, 7.5f);
    tube({-22.6f, F + 2.7f, 6.45f}, {0.6f, 0, 0}, 5, 6.0f);
    tube({-23.5f, F + 2.5f, -6.45f}, {0, 0, 0.6f}, 6, 5.0f);
    tube({-19.35f, F + 2.5f, -6.45f}, {0, 0, 0.6f}, 7, 5.0f);
    tube({-30.5f, F + 1.9f, 0.0f}, {0.6f, 0, 0}, 8, 4.0f);
    Lamp red;
    red.kind = LightKind::Emergency;
    red.at = {-0.9f, F + 2.3f, -1.08f};
    red.radius = 5.0f;
    red.room = 1;
    s.lamps.push_back(red);
    red.at = {-17.9f, F + 2.6f, 3.7f};
    red.radius = 7.0f;
    red.room = 4;
    s.lamps.push_back(red);

    s.generator = {-24.2f, F, 7.0f};
    // The prepper's stash: cash in the radio room's desk and the stores' cage, gold coins in the floor safe.
    s.loot.push_back({"strap_20", {-24.9f, F + 0.78f, -7.9f}, 0.4f});
    s.loot.push_back({"strap_100", {-20.6f, F + 1.05f, -8.2f}, 0.0f});
    s.loot.push_back({"strap_100", {-20.2f, F + 1.05f, -8.2f}, 0.2f});
    s.loot.push_back({"gold_coin", {-18.4f, F + 0.62f, -8.0f}, 0.0f});
    s.loot.push_back({"gold_coin", {-18.3f, F + 0.62f, -7.9f}, 0.7f});
    s.loot.push_back({"silver_bar_100oz", {-18.5f, F + 0.62f, -7.85f}, 1.3f});
    finish(s);
    return s;
}

// The bunker's place: the first block (spiralling out from the hills north-west of
// Shy Town) that's open country, gently sloping, high and dry, off the
// expressways, without a farm, with room for the whole layout under even ground.
struct BunkerSpot {
    bool found = false;
    glm::vec3 origin{0.0f};
    int turn = 0;
    int bx = 0, bz = 0;
};

bool groundEvenUnder(const World& w, const Site& s, float tolerance)
{
    // The rooms' tops must stay 3 m under the ground everywhere above them, and the
    // ground round the headhouse and hatch must be level with their doors.
    const float g0 = s.origin.y;
    for (const Room& r : s.rooms) {
        for (float x = r.box.lo.x; x <= r.box.hi.x + 0.01f; x += 2.0f)
            for (float z = r.box.lo.z; z <= r.box.hi.z + 0.01f; z += 2.0f) {
                const glm::vec3 p = s.toWorld({x, 0.0f, z});
                const float g = groundAt(w, {p.x, p.z});
                if (r.box.hi.y < -1.0f && g - g0 < r.box.hi.y + 3.0f)
                    return false;
                if (std::abs(g - g0) > tolerance * 2.0f)
                    return false;
            }
    }
    for (const Box& c : s.cuts)
        for (float x = c.lo.x - 1.0f; x <= c.hi.x + 1.01f; x += 0.5f)
            for (float z = c.lo.z - 1.0f; z <= c.hi.z + 1.01f; z += 0.5f) {
                const glm::vec3 p = s.toWorld({x, 0.0f, z});
                if (std::abs(groundAt(w, {p.x, p.z}) - g0) > tolerance)
                    return false;
            }
    return true;
}

constexpr const char* kBunkerTown = "Fairhaven"; // the county seat: its emergency centre, out east in the hills
const glm::vec2 kBunkerOffset{1500.0f, 500.0f};

BunkerSpot findBunker(const World& w)
{
    BunkerSpot out;
    if (w.settings().town != Town::ShyTown || (w.settings().year != 0 && w.settings().year < 1962))
        return out;
    // Aim for the farm country out past a small county town, toward the Ironbacks.
    glm::vec2 target{0.0f};
    bool aimed = false;
    for (const Settlement& t : w.settlements())
        if (t.name == kBunkerTown) {
            target = t.centre + kBunkerOffset;
            aimed = true;
        }
    if (!aimed)
        return out;
    const int tx = w.blockX(target.x), tz = w.blockZ(target.y);
    const int maxBlock = w.settings().chunksPerSide * w.settings().blocksPerChunk - 1;
    const float pitch = w.pitch();
    for (int ring = 0; ring < 40 && !out.found; ++ring)
        for (int dz = -ring; dz <= ring && !out.found; ++dz)
            for (int dx = -ring; dx <= ring && !out.found; ++dx) {
                if (std::max(std::abs(dx), std::abs(dz)) != ring)
                    continue;
                const int bx = tx + dx, bz = tz + dz;
                if (bx < 1 || bz < 1 || bx >= maxBlock || bz >= maxBlock)
                    continue;
                if (w.blockKind(bx, bz) != BlockKind::Rural)
                    continue;
                const BlockPlan plan = w.planBlock(bx, bz);
                if (farmsteadIn(w, plan))
                    continue;
                const glm::vec2 mid{(plan.x0 + plan.x1) * 0.5f, (plan.z0 + plan.z1) * 0.5f};
                if (w.island().mountainAmount(mid) > 0.25f || w.roads().blockOnCorridor(bx, bz, 8.0f) ||
                    wild::wildCountry(w).nearPoi(mid, 60.0f))
                    continue;
                (void)pitch;
                for (int turn = 0; turn < 4 && !out.found; ++turn) {
                    // The layout runs 34 m back from the door along -x (local): centre it in the block.
                    Site probe;
                    probe.turn = turn;
                    const glm::vec2 f = forwardOf(turn), r{f.y, -f.x};
                    const glm::vec2 at = mid + r * 16.0f;
                    probe.origin = {at.x, groundAt(w, at), at.y};
                    if (probe.origin.y < 6.0f)
                        continue;
                    const Site s = makeBunker(w, probe.origin, turn);
                    if (groundEvenUnder(w, s, 0.35f)) {
                        out.found = true;
                        out.origin = probe.origin;
                        out.turn = turn;
                        out.bx = bx;
                        out.bz = bz;
                    }
                }
            }
    return out;
}

// ---- The cache --------------------------------------------------------------------------

struct WorldSites {
    std::mutex lock;
    std::unordered_map<uint64_t, std::unique_ptr<std::vector<Site>>> blocks;
    std::once_flag bunkerOnce;
    BunkerSpot bunker;
    std::unique_ptr<Site> bunkerSite;
    std::once_flag cityOnce;
    std::vector<Site> city;              // the city's hand-placed sites (UndergroundCity.cpp)
    std::vector<glm::vec4> deep;         // world x/z rectangles of their rooms below the lake's level
};

WorldSites& sitesFor(const World& w)
{
    static std::mutex lock;
    static std::map<std::pair<uint64_t, int>, std::unique_ptr<WorldSites>> all;
    std::lock_guard<std::mutex> g(lock);
    auto& p = all[w.settings().key()];
    if (!p)
        p = std::make_unique<WorldSites>();
    return *p;
}

const BunkerSpot& bunkerSpot(const World& w, WorldSites& ws)
{
    std::call_once(ws.bunkerOnce, [&] {
        ws.bunker = findBunker(w);
        if (ws.bunker.found)
            ws.bunkerSite = std::make_unique<Site>(makeBunker(w, ws.bunker.origin, ws.bunker.turn));
    });
    return ws.bunker;
}

const std::vector<Site>& citySites(const World& w, WorldSites& ws)
{
    std::call_once(ws.cityOnce, [&] {
        ws.city = build::makeCitySites(w);
        for (const Site& s : ws.city)
            for (const Room& r : s.rooms) {
                const redline::Bounds b = s.worldBox(r.box);
                if (b.min.y < kWaterLevel + 0.3f)
                    ws.deep.push_back({b.min.x - 0.6f, b.min.z - 0.6f, b.max.x + 0.6f, b.max.z + 0.6f});
            }
    });
    return ws.city;
}

std::vector<Site> makeSites(const World& w, int bx, int bz)
{
    std::vector<Site> out;
    if (w.blockKind(bx, bz) != BlockKind::Rural)
        return out;
    const BlockPlan plan = w.planBlock(bx, bz);
    Farmstead f;
    if (farmsteadIn(w, plan, &f))
        out.push_back(makeCellar(w, f, bx, bz));
    return out;
}

} // namespace

const std::vector<Site>& sitesInBlock(const World& w, int bx, int bz)
{
    // The last block asked for on this thread (grass and trees ask block by block).
    thread_local const World* lastWorld = nullptr;
    thread_local std::pair<uint64_t, int> lastKey;
    thread_local uint64_t lastBlock = ~0ull;
    thread_local const std::vector<Site>* last = nullptr;
    const uint64_t key = (uint64_t(uint32_t(bx)) << 32) | uint32_t(bz);
    if (last && lastWorld == &w && lastBlock == key && lastKey == w.settings().key())
        return *last;
    WorldSites& ws = sitesFor(w);
    const BunkerSpot& bs = bunkerSpot(w, ws);
    {
        std::lock_guard<std::mutex> g(ws.lock);
        auto it = ws.blocks.find(key);
        if (it != ws.blocks.end()) {
            lastWorld = &w, lastKey = w.settings().key(), lastBlock = key, last = it->second.get();
            return *last;
        }
    }
    auto made = std::make_unique<std::vector<Site>>(makeSites(w, bx, bz));
    if (bs.found && bs.bx == bx && bs.bz == bz)
        made->push_back(*ws.bunkerSite);
    for (const Site& c : citySites(w, ws))
        if (w.blockX(c.origin.x) == bx && w.blockZ(c.origin.z) == bz)
            made->push_back(c);
    std::lock_guard<std::mutex> g(ws.lock);
    auto& slot = ws.blocks[key];
    if (!slot)
        slot = std::move(made);
    lastWorld = &w, lastKey = w.settings().key(), lastBlock = key, last = slot.get();
    return *last;
}

const Site* citySite(const World& w, SiteKind kind)
{
    WorldSites& ws = sitesFor(w);
    for (const Site& c : citySites(w, ws))
        if (c.kind == kind)
            for (const Site& s : sitesInBlock(w, w.blockX(c.origin.x), w.blockZ(c.origin.z)))
                if (s.id == c.id)
                    return &s;
    return nullptr;
}

bool deepBelowSea(const World& w, glm::vec2 p)
{
    WorldSites& ws = sitesFor(w);
    citySites(w, ws);
    for (const glm::vec4& r : ws.deep)
        if (p.x >= r.x && p.x <= r.z && p.y >= r.y && p.y <= r.w)
            return true;
    return false;
}

bool deepNear(const World& w, glm::vec2 p, float radius)
{
    WorldSites& ws = sitesFor(w);
    citySites(w, ws);
    for (const glm::vec4& r : ws.deep) {
        const glm::vec2 q = glm::clamp(p, glm::vec2(r.x, r.y), glm::vec2(r.z, r.w));
        if (glm::length(q - p) < radius)
            return true;
    }
    return false;
}

const Site* bunker(const World& w)
{
    WorldSites& ws = sitesFor(w);
    const BunkerSpot& bs = bunkerSpot(w, ws);
    if (!bs.found)
        return nullptr;
    for (const Site& s : sitesInBlock(w, bs.bx, bs.bz))
        if (s.kind == SiteKind::Bunker)
            return &s;
    return nullptr;
}

void sitesNear(const World& w, glm::vec2 p, float radius, std::vector<const Site*>& out)
{
    // A site's way in is in its block; its rooms reach at most ~70 m from there (the speakeasy's coal tunnel).
    const float reach = radius + 70.0f;
    const int bx0 = w.blockX(p.x - reach), bx1 = w.blockX(p.x + reach);
    const int bz0 = w.blockZ(p.y - reach), bz1 = w.blockZ(p.y + reach);
    const int maxBlock = w.settings().chunksPerSide * w.settings().blocksPerChunk - 1;
    for (int bz = std::max(bz0, 0); bz <= std::min(bz1, maxBlock); ++bz)
        for (int bx = std::max(bx0, 0); bx <= std::min(bx1, maxBlock); ++bx)
            for (const Site& s : sitesInBlock(w, bx, bz)) {
                const redline::Bounds b = s.worldExtent();
                const glm::vec2 q = glm::clamp(p, glm::vec2(b.min.x, b.min.z), glm::vec2(b.max.x, b.max.z));
                if (glm::length(q - p) <= radius)
                    out.push_back(&s);
            }
}

void sitesInRect(const World& w, glm::vec2 lo, glm::vec2 hi, std::vector<const Site*>& out)
{
    const int maxBlock = w.settings().chunksPerSide * w.settings().blocksPerChunk - 1;
    for (int bz = std::max(w.blockZ(lo.y), 0); bz <= std::min(w.blockZ(hi.y), maxBlock); ++bz)
        for (int bx = std::max(w.blockX(lo.x), 0); bx <= std::min(w.blockX(hi.x), maxBlock); ++bx)
            for (const Site& s : sitesInBlock(w, bx, bz))
                out.push_back(&s);
}

const Site* siteAround(const World& w, const glm::vec3& p, int* room)
{
    std::vector<const Site*> near;
    sitesNear(w, {p.x, p.z}, 1.0f, near);
    for (const Site* s : near) {
        const int r = s->roomAt(p, 0.05f);
        if (r >= 0) {
            if (room)
                *room = r;
            return s;
        }
    }
    return nullptr;
}

float dugDepth(const World& w, glm::vec2 p)
{
    std::vector<const Site*> near;
    sitesNear(w, p, 0.5f, near);
    float deepest = 0.0f;
    for (const Site* s : near)
        for (const Room& r : s->rooms) {
            const redline::Bounds b = s->worldBox(r.box);
            if (p.x >= b.min.x - 0.5f && p.x <= b.max.x + 0.5f && p.y >= b.min.z - 0.5f && p.y <= b.max.z + 0.5f)
                deepest = std::max(deepest, s->origin.y - b.min.y);
        }
    return deepest;
}

bool keepClear(const World& w, glm::vec2 p, float pad)
{
    // Grass, bushes and trees ask point by point, block by block: keep this
    // block's neighbourhood's holes (world rectangles) per thread.
    thread_local const World* lastWorld = nullptr;
    thread_local std::pair<uint64_t, int> lastKey;
    thread_local int lastX = 1 << 30, lastZ = 1 << 30;
    thread_local std::vector<glm::vec4> rects;
    thread_local std::vector<float> clearings;
    const int bx = w.blockX(p.x), bz = w.blockZ(p.y);
    if (lastWorld != &w || lastKey != w.settings().key() || lastX != bx || lastZ != bz) {
        lastWorld = &w, lastKey = w.settings().key(), lastX = bx, lastZ = bz;
        rects.clear();
        clearings.clear();
        const int maxBlock = w.settings().chunksPerSide * w.settings().blocksPerChunk - 1;
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx) {
                const int x = bx + dx, z = bz + dz;
                if (x < 0 || z < 0 || x > maxBlock || z > maxBlock)
                    continue;
                for (const Site& s : sitesInBlock(w, x, z))
                    for (const Box& c : s.cuts) {
                        const redline::Bounds b = s.worldBox(c);
                        // The bunker's ground was grubbed out round its headhouse and hatch: no tree's
                        // crown leans over them (trees ask with a pad of 5 m or more; grass and bushes don't).
                        const float clearing = s.kind == SiteKind::Bunker ? 8.0f : 0.0f;
                        rects.push_back({b.min.x, b.min.z, b.max.x, b.max.z});
                        clearings.push_back(clearing);
                    }
            }
    }
    const float m = pad + 0.6f;
    for (size_t i = 0; i < rects.size(); ++i) {
        const glm::vec4& r = rects[i];
        const float mm = m + (pad >= 5.0f ? clearings[i] : 0.0f);
        if (p.x > r.x - mm && p.x < r.z + mm && p.y > r.y - mm && p.y < r.w + mm)
            return true;
    }
    return false;
}

} // namespace sandbox::underground
