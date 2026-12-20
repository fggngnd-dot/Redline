#include "trees/Fields.h"

#include "GroundMeshes.h"
#include "Island.h"
#include "Random.h"
#include "World.h"
#include "coast/CoastFeatures.h"
#include "roads/RoadNetwork.h"
#include "wild/WildCountry.h"

#include <algorithm>
#include <cmath>
#include <atomic>
#include <map>
#include <mutex>
#include <unordered_map>

#include <glm/glm.hpp>

namespace sandbox::trees {

namespace {

float smooth(float e0, float e1, float x)
{
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float noise2(glm::vec2 p, uint64_t seed)
{
    const glm::vec2 i = glm::floor(p), f = p - i;
    auto corner = [&](float dx, float dz) { return float(hashOf(seed, int64_t(i.x + dx), int64_t(i.y + dz)) >> 40) / float(1 << 24); };
    const glm::vec2 u = f * f * (3.0f - 2.0f * f);
    return glm::mix(glm::mix(corner(0, 0), corner(1, 0), u.x), glm::mix(corner(0, 1), corner(1, 1), u.x), u.y);
}

int floorDiv(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }

// A logistic growth curve: `top` at full size, half of it `mid` days in, `rate` days per e-fold.
float logistic(float days, float top, float mid, float rate) { return top / (1.0f + std::exp(-(days - mid) / rate)); }

// A field's own dates: draws of its own, the same every year.
struct Dates {
    float plant, dry, harvest, jitter;
    bool fallTill, doubleCrop;
};

Dates datesFor(const Field& f, Crop crop)
{
    Random r(hashOf(f.seed, 7, int(crop)));
    Dates d{};
    d.jitter = r.range(-1.0f, 1.0f);
    switch (crop) {
    case Crop::Corn:
        d.plant = r.range(117.0f, 136.0f);    // 27 Apr .. 16 May
        d.dry = d.plant + r.range(114.0f, 124.0f);
        d.harvest = r.range(278.0f, 305.0f);  // 5 Oct .. 1 Nov
        break;
    case Crop::Soy:
        d.plant = r.range(125.0f, 145.0f);    // 5 .. 25 May
        d.dry = r.range(250.0f, 262.0f);      // gold in mid September
        d.harvest = std::max(d.dry + 18.0f, r.range(271.0f, 292.0f));
        break;
    case Crop::Wheat:
        d.plant = r.range(276.0f, 290.0f);    // sown in early October
        d.harvest = r.range(177.0f, 192.0f);  // late June .. early July
        d.dry = d.harvest - r.range(18.0f, 24.0f);
        break;
    case Crop::Hay:
        d.plant = r.range(143.0f, 153.0f);    // the first cut
        d.dry = 0.0f;
        d.harvest = 0.0f;
        break;
    default: break;
    }
    d.fallTill = r.chance(0.3f);
    d.doubleCrop = r.chance(0.4f);
    return d;
}

glm::vec3 mixc(glm::vec3 a, glm::vec3 b, float t) { return glm::mix(a, b, std::clamp(t, 0.0f, 1.0f)); }

// Far-off colours (linear albedo), measured off photos of Illinois fields.
const glm::vec3 kSoil(0.13f, 0.095f, 0.07f);
const glm::vec3 kCornGreen(0.07f, 0.13f, 0.035f), kCornDent(0.16f, 0.15f, 0.07f), kCornDry(0.30f, 0.23f, 0.14f);
const glm::vec3 kCornStover(0.36f, 0.30f, 0.20f);
const glm::vec3 kSoyGreen(0.075f, 0.15f, 0.04f), kSoyGold(0.36f, 0.30f, 0.07f), kSoyBare(0.22f, 0.15f, 0.08f);
const glm::vec3 kWheatGreen(0.08f, 0.15f, 0.045f), kWheatWinter(0.07f, 0.11f, 0.05f), kWheatGold(0.48f, 0.37f, 0.17f);
const glm::vec3 kStraw(0.50f, 0.42f, 0.25f);
const glm::vec3 kAlfalfa(0.06f, 0.14f, 0.04f), kAlfalfaBloom(0.13f, 0.12f, 0.15f), kHayCut(0.17f, 0.19f, 0.08f);

// A crop's leavings over the ground, from its harvest till the ground's worked again.
CropState residueOf(Crop crop)
{
    CropState s;
    s.residue = true;
    switch (crop) {
    case Crop::Corn: s.look = CropLook::CornStubble, s.height = 0.35f, s.cover = 0.55f, s.colour = kCornStover; break;
    case Crop::Soy: s.look = CropLook::SoyStubble, s.height = 0.12f, s.cover = 0.3f, s.colour = mixc(kSoil, kSoyBare, 0.6f); break;
    case Crop::Wheat: s.look = CropLook::WheatStubble, s.height = 0.25f, s.cover = 0.7f, s.colour = kStraw; break;
    default: s.look = CropLook::HayDormant, s.height = 0.1f, s.cover = 0.8f, s.colour = mixc(kAlfalfa, kSoyBare, 0.6f); break;
    }
    return s;
}

CropState bare()
{
    CropState s;
    s.colour = kSoil;
    return s;
}

CropState cornOn(const Dates& d, float day, float across)
{
    const float g = day - d.plant;
    if (g < 7.0f)
        return bare(); // just planted: rows of turned soil
    if (day >= d.harvest + 1.6f * across) // the combine works across the field over a day or two
        return d.fallTill && day > d.harvest + 12.0f ? bare() : residueOf(Crop::Corn);
    CropState s;
    s.height = logistic(g, 2.6f, 58.0f, 9.5f) + 0.03f;
    s.grow = 1.0f;
    s.cover = smooth(0.1f, 1.6f, s.height) * 0.97f + 0.03f;
    s.colour = kCornGreen;
    if (s.height < 0.28f)
        s.look = CropLook::CornSprout, s.grow = s.height / 0.28f;
    else if (s.height < 1.2f)
        s.look = CropLook::CornKnee, s.grow = s.height / 1.2f;
    else if (g < 74.0f)
        s.look = CropLook::CornTall, s.grow = std::min(s.height / 2.3f, 1.0f);
    else
        s.look = CropLook::CornTassel, s.grow = std::min(s.height / 2.6f, 1.0f);
    // Dry-down: the dent stage greys the canopy, then it's all brown.
    if (day >= d.dry) {
        const float t = (day - d.dry) / 16.0f;
        s.look = t < 1.0f ? CropLook::CornTurning : CropLook::CornDry;
        s.colour = t < 1.0f ? mixc(kCornGreen, kCornDent, t) : mixc(kCornDent, kCornDry, t - 1.0f);
        s.height = 2.6f;
        s.grow = 1.0f;
    }
    return s;
}

CropState soyOn(const Dates& d, float day, float across, float plantOffset = 0.0f, float topHeight = 0.95f)
{
    const float g = day - (d.plant + plantOffset);
    if (g < 8.0f)
        return bare();
    const float harvest = d.harvest + plantOffset * 0.35f;
    if (day >= harvest + 1.2f * across)
        return residueOf(Crop::Soy);
    CropState s;
    s.height = logistic(g, topHeight, 46.0f, 8.0f) + 0.02f;
    s.cover = smooth(0.04f, 0.65f, s.height);
    s.colour = kSoyGreen;
    if (s.height < 0.16f)
        s.look = CropLook::SoySprout, s.grow = s.height / 0.16f;
    else if (s.height < 0.5f)
        s.look = CropLook::SoyBush, s.grow = s.height / 0.5f;
    else
        s.look = CropLook::SoyFull, s.grow = s.height / 0.95f;
    const float dry = d.dry + plantOffset * 0.35f;
    if (day >= dry) {
        const float t = (day - dry) / 9.0f;
        s.look = t < 1.0f ? CropLook::SoyYellow : CropLook::SoyBare;
        s.colour = t < 1.0f ? mixc(kSoyGreen, kSoyGold, t * 1.6f) : mixc(kSoyGold, kSoyBare, (t - 1.0f) * 2.0f);
        s.cover = t < 1.0f ? s.cover : 0.55f;
        s.height = std::max(s.height, topHeight * 0.85f);
    }
    return s;
}

// Winter wheat, in its calendar year: sown last fall, combined this summer.
CropState wheatOn(const Dates& d, float day, float across)
{
    CropState s;
    s.colour = kWheatGreen;
    if (day < d.harvest + 1.4f * across) {
        if (day < 80.0f) {
            s.look = CropLook::WheatShoots, s.height = 0.1f, s.cover = 0.75f, s.colour = kWheatWinter;
            s.grow = 0.85f;
        } else if (day < 98.0f) {
            s.look = CropLook::WheatShoots, s.height = 0.1f + (day - 80.0f) * 0.005f, s.cover = 0.85f;
            s.grow = 1.0f;
        } else if (day < 136.0f) {
            s.look = CropLook::WheatJointing, s.height = 0.2f + (day - 98.0f) * 0.016f, s.cover = 0.95f;
            s.grow = s.height / 0.8f;
        } else {
            s.height = 0.9f, s.cover = 1.0f;
            const float t = (day - d.dry) / 12.0f;
            if (t < 0.0f)
                s.look = CropLook::WheatHeaded, s.grow = 1.0f;
            else if (t < 1.0f)
                s.look = CropLook::WheatTurning, s.colour = mixc(kWheatGreen, kWheatGold, t);
            else
                s.look = CropLook::WheatRipe, s.colour = kWheatGold, s.height = 0.85f;
        }
        return s;
    }
    // After the combine: straw stubble, maybe a second crop of soybeans in it,
    // then the ground's worked and next year's wheat sown.
    if (d.doubleCrop && day < 300.0f) {
        CropState soy = soyOn({d.harvest + 4.0f, 268.0f, 296.0f, 0.0f, false, false}, day, across, 0.0f, 0.75f);
        if (soy.look == CropLook::Bare || soy.look == CropLook::SoySprout) {
            CropState stub = residueOf(Crop::Wheat);
            if (soy.look == CropLook::SoySprout)
                stub.colour = mixc(stub.colour, kSoyGreen, soy.grow * 0.4f);
            return stub; // soybeans drilled straight into the straw
        }
        return soy;
    }
    if (day < d.plant - 6.0f)
        return residueOf(Crop::Wheat);
    if (day < d.plant + 9.0f)
        return bare();
    s.look = CropLook::WheatShoots;
    s.grow = std::clamp((day - d.plant - 9.0f) / 30.0f, 0.15f, 0.85f);
    s.height = 0.1f * s.grow;
    s.cover = 0.75f * s.grow;
    s.colour = mixc(kSoil, kWheatWinter, s.cover * 1.2f);
    return s;
}

CropState hayOn(const Dates& d, float day, float across)
{
    CropState s;
    if (day < 88.0f || day > 318.0f) {
        s.look = CropLook::HayDormant, s.height = 0.1f, s.cover = 0.8f, s.colour = mixc(kAlfalfa, kSoyBare, 0.6f);
        return s;
    }
    // The cuts: the first in late May, then every ~5 weeks; four a year.
    float cuts[4] = {d.plant, d.plant + 34.0f + 2.0f * d.jitter, d.plant + 69.0f + 3.0f * d.jitter, d.plant + 105.0f};
    float since = day - 88.0f;
    float rate = 0.0085f; // slow in the cold spring
    for (float c : cuts) {
        const float cut = c + 0.8f * across;
        if (day >= cut)
            since = day - cut, rate = 0.024f;
    }
    if (since < 3.0f && day > cuts[0]) {
        s.look = CropLook::HaySwath, s.height = 0.08f, s.cover = 0.75f, s.colour = kHayCut;
        return s;
    }
    if (since < 13.0f && day > cuts[0]) {
        s.look = CropLook::HayBales, s.height = 0.1f, s.cover = 0.8f, s.colour = mixc(kHayCut, kAlfalfa, (since - 3.0f) / 10.0f);
        return s;
    }
    s.height = std::min(0.08f + rate * since, 0.78f);
    s.cover = smooth(0.0f, 0.3f, s.height) * 0.15f + 0.85f;
    s.grow = s.height / 0.78f;
    s.colour = kAlfalfa;
    s.look = CropLook::HayGrowing;
    if (since > 26.0f && day < 290.0f) {
        s.look = CropLook::HayBloom;
        s.colour = mixc(kAlfalfa, kAlfalfaBloom, (since - 26.0f) / 8.0f);
    }
    if (day > 290.0f)
        s.colour = mixc(kAlfalfa, kSoyBare, (day - 290.0f) / 28.0f * 0.6f);
    return s;
}

} // namespace

const char* cropName(Crop c)
{
    switch (c) {
    case Crop::Corn: return "corn";
    case Crop::Soy: return "soybeans";
    case Crop::Wheat: return "winter wheat";
    case Crop::Hay: return "alfalfa hay";
    default: return "?";
    }
}

const char* cropLookName(CropLook l)
{
    static const char* const names[kCropLooks] = {
        "bare soil",       "corn sprouts",   "knee-high corn",    "tall corn",   "tasselled corn", "dented corn",
        "dry corn",        "corn stubble",   "soy sprouts",       "young soy",   "soy canopy",     "golden soy",
        "bare soy pods",   "soy stubble",    "wheat shoots",      "jointing wheat", "headed wheat", "turning wheat",
        "ripe wheat",      "wheat stubble",  "growing alfalfa",   "alfalfa in bloom", "hay in swaths", "hay bales",
        "dormant alfalfa"};
    return names[size_t(l)];
}

glm::vec3 soilColour() { return kSoil; }

namespace {

struct HarvestRegistry {
    std::mutex lock;
    std::unordered_map<uint64_t, std::pair<float, uint32_t>> cells; // share, the cell's version
    std::unordered_map<uint64_t, uint32_t> versions;                // kept after a clear, so tiles still redraw
    std::atomic<uint32_t> version{0};
    std::atomic<bool> any{false};
};

HarvestRegistry& harvests()
{
    static HarvestRegistry r;
    return r;
}

uint64_t cellKey(int x, int z) { return (uint64_t(uint32_t(x)) << 32) | uint32_t(z); }

// The day a cut row at `across` is combined (the calendar's sweep).
float sweepDay(const Field& f, const Dates& d, float across)
{
    switch (f.crop) {
    case Crop::Corn: return d.harvest + 1.6f * across;
    case Crop::Soy: return d.harvest + 1.2f * across;
    case Crop::Wheat: return d.harvest + 1.4f * across;
    default: return -1.0f;
    }
}

} // namespace

void setHarvested(int cellX, int cellZ, float share)
{
    HarvestRegistry& r = harvests();
    std::lock_guard<std::mutex> g(r.lock);
    uint32_t& v = r.versions[cellKey(cellX, cellZ)];
    auto& c = r.cells[cellKey(cellX, cellZ)];
    share = std::clamp(share, 0.0f, 1.0f);
    if (c.second != 0 && c.first == share)
        return;
    c = {share, ++v};
    r.any = true;
    ++r.version;
}

void clearHarvest(int cellX, int cellZ)
{
    HarvestRegistry& r = harvests();
    std::lock_guard<std::mutex> g(r.lock);
    if (r.cells.erase(cellKey(cellX, cellZ))) {
        ++r.versions[cellKey(cellX, cellZ)];
        r.any = !r.cells.empty();
        ++r.version;
    }
}

float harvestedShare(int cellX, int cellZ)
{
    HarvestRegistry& r = harvests();
    if (!r.any)
        return -1.0f;
    std::lock_guard<std::mutex> g(r.lock);
    auto it = r.cells.find(cellKey(cellX, cellZ));
    return it == r.cells.end() ? -1.0f : it->second.first;
}

uint32_t harvestVersion() { return harvests().version; }

uint32_t harvestVersion(int cellX, int cellZ)
{
    HarvestRegistry& r = harvests();
    if (r.version == 0)
        return 0;
    std::lock_guard<std::mutex> g(r.lock);
    auto it = r.versions.find(cellKey(cellX, cellZ));
    return it == r.versions.end() ? 0 : it->second;
}

float harvestDay(const Field& f)
{
    if (!f.valid() || f.crop == Crop::Hay)
        return -1.0f;
    return datesFor(f, f.crop).harvest;
}

bool harvestDue(const Field& f, float day)
{
    if (!f.valid() || f.crop == Crop::Hay)
        return false;
    day = std::fmod(std::max(day, 0.0f), 365.0f);
    const Dates d = datesFor(f, f.crop);
    const float from = f.crop == Crop::Wheat ? d.harvest - 6.0f : d.dry + (f.crop == Crop::Corn ? 20.0f : 7.0f);
    return day >= from && day < sweepDay(f, d, 1.0f);
}

CropState cropState(const Field& f, float day, float across)
{
    if (!f.valid())
        return bare();
    day = std::fmod(std::max(day, 0.0f), 365.0f);
    across = std::clamp(across, 0.0f, 1.0f);
    const Dates d = datesFor(f, f.crop);
    if (f.crop != Crop::Hay && harvests().any) {
        // A field being worked from outside: ripe ahead of the cut, stubble behind it.
        const float share = harvestedShare(f.cellX, f.cellZ);
        if (share >= 0.0f) {
            const float cut = sweepDay(f, d, across);
            day = across < share ? std::max(day, cut + 0.05f) : std::min(day, d.harvest - 0.05f);
        }
    }
    switch (f.crop) {
    case Crop::Wheat: return wheatOn(d, day, across);
    case Crop::Hay: return hayOn(d, day, across);
    default: break;
    }
    // Corn and soy: last year's leavings till the ground's worked in spring.
    if (day < 100.0f + 6.0f * d.jitter) {
        const Crop last = f.crop == Crop::Corn ? Crop::Soy : Crop::Corn;
        const Dates ld = datesFor(f, last);
        return last == Crop::Corn && ld.fallTill ? bare() : residueOf(last);
    }
    if (f.crop == Crop::Corn)
        return cornOn(d, day, across);
    return soyOn(d, day, across);
}

// ---------------------------------------------------------------------------

Farmland::Farmland(const World& w) : m_world(w)
{
    m_n = w.blocksPerSide();
    m_blocks.reset(new std::atomic<int8_t>[size_t(m_n) * size_t(m_n)]);
    for (size_t i = 0; i < size_t(m_n) * size_t(m_n); ++i)
        m_blocks[i].store(-1, std::memory_order_relaxed);
}

bool Farmland::evaluate(int bx, int bz) const
{
    const World& w = m_world;
    if (w.blockKind(bx, bz) != BlockKind::Rural)
        return false;
    const uint64_t worldSeed = w.settings().seed;
    const glm::vec2 lo = w.blockMin(bx, bz), hi = lo + glm::vec2(w.settings().blockSize), mid = (lo + hi) * 0.5f;
    const Island& isl = w.island();
    // Some cells are left to pasture and meadow.
    const int cx = floorDiv(bx, kCell), cz = floorDiv(bz, kCell);
    Random cell(hashOf(worldSeed, 0xF1E1D, cx, cz));
    if (!cell.chance(0.82f))
        return false;
    // The odd farmstead stands on its own block (WorldMeshes ruralBlock's draws).
    const uint64_t blockSeed = hashOf(worldSeed, 1, legacyBlock(bx), legacyBlock(bz));
    {
        Random farm(hashOf(blockSeed, 41));
        if (noise2(mid / 600.0f, worldSeed + 31) < 0.5f && isl.mountainAmount(mid) < 0.05f && farm.chance(0.07f))
            return false;
    }
    if (isl.mountainAmount(mid) > 0.04f)
        return false;
    const glm::vec2 corners[5] = {mid, lo, hi, {lo.x, hi.y}, {hi.x, lo.y}};
    for (const glm::vec2& c : corners)
        if (w.density(c) > 0.0f || wild::forestCover(w, c) > (c == mid ? 0.03f : 0.3f) || isl.inlandWater(c) ||
            isl.shoreDistance(c) < 150.0f)
            return false;
    const RiverInfo r = isl.river(mid);
    if (r.distance < r.halfWidth + 70.0f)
        return false;
    // Flat ground: a few metres of fall across the block at most.
    float low = 1e9f, high = -1e9f;
    for (int j = 0; j <= 3; ++j)
        for (int i = 0; i <= 3; ++i) {
            const glm::vec2 p = glm::mix(lo, hi, glm::vec2(float(i), float(j)) / 3.0f);
            const float h = groundAt(w, p);
            low = std::min(low, h);
            high = std::max(high, h);
            if (glm::length(isl.slopeAt(p)) > 0.11f)
                return false;
        }
    if (low < 2.0f || high > 280.0f || high - low > 4.5f)
        return false;
    if (w.roads().blockOnCorridor(bx, bz, 6.0f) || w.coast().clearing(mid))
        return false;
    const wild::WildCountry& wc = wild::wildCountry(w);
    if (wc.nearPoi(mid, 60.0f))
        return false;
    for (const glm::vec2& c : corners)
        if (wc.trailDistance(c) < 30.0f)
            return false;
    for (int k = 0; k < 4; ++k) {
        const glm::vec2 e = k == 0 ? glm::vec2(mid.x, lo.y) : k == 1 ? glm::vec2(mid.x, hi.y) : k == 2 ? glm::vec2(lo.x, mid.y) : glm::vec2(hi.x, mid.y);
        if (wc.trailDistance(e) < 8.0f)
            return false;
    }
    return true;
}

bool Farmland::fieldBlock(int bx, int bz) const
{
    if (bx < 0 || bz < 0 || bx >= m_n || bz >= m_n)
        return false;
    std::atomic<int8_t>& slot = m_blocks[size_t(bz) * size_t(m_n) + size_t(bx)];
    int8_t v = slot.load(std::memory_order_relaxed);
    if (v < 0) {
        v = evaluate(bx, bz) ? 1 : 0; // the same answer from any thread
        slot.store(v, std::memory_order_relaxed);
    }
    return v == 1;
}

Crop Farmland::cropFor(int cx, int cz, int year) const
{
    Random r(hashOf(m_world.settings().seed, 0xC50F, cx, cz));
    const float pick = r.unit();
    if (pick < 0.11f)
        return Crop::Wheat;
    if (pick < 0.19f)
        return Crop::Hay;
    // Corn and soybeans in rotation: half the cells start each way.
    const bool cornFirst = pick < 0.62f;
    return ((year & 1) == 0) == cornFirst ? Crop::Corn : Crop::Soy;
}

Field Farmland::fieldOfBlock(int bx, int bz) const
{
    Field f;
    if (!fieldBlock(bx, bz))
        return f;
    f.cellX = floorDiv(bx, kCell);
    f.cellZ = floorDiv(bz, kCell);
    f.seed = hashOf(m_world.settings().seed, 0xF1E1D5, f.cellX, f.cellZ) | 1u;
    f.crop = cropFor(f.cellX, f.cellZ, m_year);
    Random r(f.seed);
    f.alongX = r.chance(0.5f);
    switch (f.crop) {
    case Crop::Corn: f.rowSpacing = 0.76f; break;              // 30-inch rows
    case Crop::Soy: f.rowSpacing = r.chance(0.5f) ? 0.38f : 0.76f; break; // 15 or 30 inch
    default: f.rowSpacing = 0.19f; break;                     // drilled, 7.5 inch
    }
    f.rowPhase = r.range(0.0f, f.rowSpacing);
    const float pitch = m_world.pitch();
    f.cellMin = m_world.origin() + glm::vec2(float(f.cellX * kCell), float(f.cellZ * kCell)) * pitch;
    f.cellMax = f.cellMin + glm::vec2(float(kCell) * pitch);
    return f;
}

bool Farmland::laneInField(int bx, int bz, int axis) const
{
    // axis 1: the lane along Z on the block's low-X side (roadZ(bx, bz)), between bx-1 and bx;
    // axis 0: the lane along X on its low-Z side (roadX(bx, bz)), between bz-1 and bz.
    const int nx = axis == 1 ? bx - 1 : bx, nz = axis == 0 ? bz - 1 : bz;
    if (!fieldBlock(bx, bz) || !fieldBlock(nx, nz))
        return false;
    if (floorDiv(bx, kCell) != floorDiv(nx, kCell) || floorDiv(bz, kCell) != floorDiv(nz, kCell))
        return false;
    return (axis == 1 ? m_world.roadZ(bx, bz) : m_world.roadX(bx, bz)) == RoadKind::None;
}

bool Farmland::laneIsHeadland(int bx, int bz, int axis) const
{
    const int nx = axis == 1 ? bx - 1 : bx, nz = axis == 0 ? bz - 1 : bz;
    if ((axis == 1 ? m_world.roadZ(bx, bz) : m_world.roadX(bx, bz)) != RoadKind::None)
        return false;
    if (m_world.blockKind(nx, nz) != BlockKind::Rural)
        return false;
    return (fieldBlock(bx, bz) || fieldBlock(nx, nz)) && !laneInField(bx, bz, axis);
}

Field Farmland::fieldAt(glm::vec2 p) const
{
    const float pitch = m_world.pitch(), rw = m_world.roadWidth();
    const glm::vec2 rel = (p - m_world.origin()) / pitch;
    const int bx = int(std::floor(rel.x)), bz = int(std::floor(rel.y));
    const glm::vec2 local = (rel - glm::vec2(float(bx), float(bz))) * pitch;
    const bool inX = local.x >= rw, inZ = local.y >= rw;
    if (inX && inZ)
        return fieldOfBlock(bx, bz);
    if (inX)
        return laneInField(bx, bz, 0) ? fieldOfBlock(bx, bz) : Field{};
    if (inZ)
        return laneInField(bx, bz, 1) ? fieldOfBlock(bx, bz) : Field{};
    // The corner where four lanes meet: all four blocks one field, no roads.
    if (m_world.intersectionKind(bx, bz) != RoadKind::None)
        return {};
    if (laneInField(bx, bz, 0) && laneInField(bx, bz, 1) && laneInField(bx - 1, bz, 0) && laneInField(bx, bz - 1, 1))
        return fieldOfBlock(bx, bz);
    return {};
}

const Farmland& farmland(const World& world)
{
    // Asked for every terrain vertex: the last world is remembered per thread.
    thread_local const World* lastWorld = nullptr;
    thread_local uint64_t lastSeed = 0;
    thread_local const Farmland* last = nullptr;
    if (last && lastWorld == &world && lastSeed == world.settings().seed)
        return *last;
    static std::mutex lock;
    static std::map<std::pair<const World*, uint64_t>, std::unique_ptr<Farmland>> cache;
    std::lock_guard<std::mutex> guard(lock);
    const auto key = std::make_pair(&world, world.settings().seed);
    auto it = cache.find(key);
    if (it == cache.end()) // kept for good (64 KB a world): threads remember them
        it = cache.emplace(key, std::make_unique<Farmland>(world)).first;
    lastWorld = &world;
    lastSeed = world.settings().seed;
    last = it->second.get();
    return *last;
}

} // namespace sandbox::trees
