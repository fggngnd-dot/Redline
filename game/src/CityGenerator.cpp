#include "CityGenerator.h"
#include "Random.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include <redline/MeshBuilder.h>
#include <vector>

using redline::Material;
using redline::MeshBuilder;

namespace sandbox {

namespace {

// Colours are sRGB (what you'd pick in a paint program).
const glm::vec3 kAsphalt{0.21f, 0.21f, 0.22f};
const glm::vec3 kSidewalk{0.66f, 0.65f, 0.62f};
const glm::vec3 kMarkingWhite{0.86f, 0.86f, 0.84f};
const glm::vec3 kMarkingYellow{0.90f, 0.70f, 0.18f};
const glm::vec3 kRoofTar{0.30f, 0.30f, 0.32f};
const glm::vec3 kMetal{0.42f, 0.43f, 0.45f};
const glm::vec3 kTrunk{0.36f, 0.26f, 0.18f};
const glm::vec3 kGrass{0.36f, 0.55f, 0.24f};
const glm::vec3 kSoil{0.30f, 0.23f, 0.17f};

const glm::vec3 kFacadeColors[] = {
    {0.58f, 0.32f, 0.24f}, // brick
    {0.80f, 0.72f, 0.56f}, // sandstone
    {0.72f, 0.72f, 0.70f}, // concrete
    {0.88f, 0.85f, 0.75f}, // cream
    {0.40f, 0.40f, 0.43f}, // charcoal
    {0.76f, 0.47f, 0.34f}, // terracotta
    {0.55f, 0.76f, 0.73f}, // seafoam (coastal city pastels)
    {0.92f, 0.70f, 0.67f}, // salmon pink
    {0.95f, 0.90f, 0.80f}, // white stucco
};
const glm::vec3 kGlassTints[] = {
    {0.45f, 0.62f, 0.75f}, // blue
    {0.50f, 0.62f, 0.55f}, // green
    {0.62f, 0.52f, 0.42f}, // bronze
    {0.55f, 0.58f, 0.62f}, // grey
};
const glm::vec3 kCarColors[] = {
    {0.75f, 0.10f, 0.10f}, {0.92f, 0.92f, 0.90f}, {0.10f, 0.10f, 0.12f}, {0.20f, 0.30f, 0.62f},
    {0.62f, 0.64f, 0.66f}, {0.95f, 0.78f, 0.15f}, {0.10f, 0.45f, 0.40f}, {0.85f, 0.45f, 0.70f},
};

template <typename T, size_t N>
const T& pick(Random& rng, const T (&items)[N])
{
    return items[rng.next() % N];
}

glm::vec3 vary(Random& rng, glm::vec3 c, float amount)
{
    return glm::clamp(c * rng.range(1.0f - amount, 1.0f + amount), glm::vec3(0.0f), glm::vec3(1.0f));
}

// A road segment's frame: "along" runs with traffic, "across" runs kerb to kerb.
struct RoadFrame {
    bool alongX;
    float centre; // across-coordinate of the centre line

    // Rectangle in road coordinates -> flat quad in the world.
    void rect(MeshBuilder& mb, float a0, float a1, float c0, float c1, float y, const glm::vec3& color,
              Material m) const
    {
        if (a0 > a1) std::swap(a0, a1);
        if (c0 > c1) std::swap(c0, c1);
        if (alongX)
            mb.quadXZ(a0, centre + c0, a1, centre + c1, y, color, m);
        else
            mb.quadXZ(centre + c0, a0, centre + c1, a1, y, color, m);
    }

    void box(MeshBuilder& mb, float a0, float a1, float c0, float c1, float y0, float y1, const glm::vec3& color,
             Material m) const
    {
        if (a0 > a1) std::swap(a0, a1);
        if (c0 > c1) std::swap(c0, c1);
        if (alongX)
            mb.box({a0, y0, centre + c0}, {a1, y1, centre + c1}, color, m);
        else
            mb.box({centre + c0, y0, a0}, {centre + c1, y1, a1}, color, m);
    }
};

void parkedCar(MeshBuilder& mb, const RoadFrame& f, float a, float c, Random& rng)
{
    const glm::vec3 paint = pick(rng, kCarColors);
    const float len = rng.range(4.1f, 4.8f), wid = 1.8f;
    f.box(mb, a - len * 0.45f, a + len * 0.45f, c - wid * 0.45f, c + wid * 0.45f, 0.0f, 0.42f, {0.06f, 0.06f, 0.07f},
          Material::Plain); // tyres / underside
    f.box(mb, a - len * 0.5f, a + len * 0.5f, c - wid * 0.5f, c + wid * 0.5f, 0.38f, 1.0f, paint, Material::Plain);
    const float cabinShift = rng.range(-0.3f, 0.1f) * len;
    f.box(mb, a + cabinShift - len * 0.24f, a + cabinShift + len * 0.24f, c - wid * 0.42f, c + wid * 0.42f, 1.0f,
          1.45f, {0.16f, 0.2f, 0.25f}, Material::Glass);
}

// Lane markings, crosswalks and parked cars for one road between two intersections.
void roadSegment(MeshBuilder& mb, const RoadFrame& f, float a0, float a1, const CitySettings& s, Random& rng)
{
    constexpr float y = 0.03f; // just above the asphalt
    const float half = s.laneWidth * 2.0f;
    // Traffic drives on the right. For roads along X that puts the +X lanes on
    // the +Z side; for roads along Z the +Z lanes are on the -X side.
    const float side = f.alongX ? 1.0f : -1.0f;

    // Double yellow centre line.
    f.rect(mb, a0 + 4.5f, a1 - 4.5f, 0.08f, 0.2f, y, kMarkingYellow, Material::Plain);
    f.rect(mb, a0 + 4.5f, a1 - 4.5f, -0.2f, -0.08f, y, kMarkingYellow, Material::Plain);

    // Dashed lane dividers.
    for (float a = a0 + 6.0f; a + 3.0f < a1 - 5.0f; a += 9.0f) {
        f.rect(mb, a, a + 3.0f, s.laneWidth - 0.07f, s.laneWidth + 0.07f, y, kMarkingWhite, Material::Plain);
        f.rect(mb, a, a + 3.0f, -s.laneWidth - 0.07f, -s.laneWidth + 0.07f, y, kMarkingWhite, Material::Plain);
    }

    // Zebra crossings at both ends.
    for (float c = -half + 0.4f; c + 0.55f <= half - 0.3f; c += 1.1f) {
        f.rect(mb, a0 + 0.6f, a0 + 3.4f, c, c + 0.55f, y, kMarkingWhite, Material::Plain);
        f.rect(mb, a1 - 3.4f, a1 - 0.6f, c, c + 0.55f, y, kMarkingWhite, Material::Plain);
    }

    // Stop lines, on the side of the road that's approaching each intersection.
    f.rect(mb, a1 - 4.3f, a1 - 3.9f, side * 0.3f, side * half, y, kMarkingWhite, Material::Plain);
    f.rect(mb, a0 + 3.9f, a0 + 4.3f, -side * 0.3f, -side * half, y, kMarkingWhite, Material::Plain);

    // Parked cars in the kerbside lanes.
    const float kerbLane = s.laneWidth * 1.5f;
    for (float a = a0 + 10.0f; a < a1 - 10.0f; a += 6.5f) {
        if (rng.chance(0.3f)) parkedCar(mb, f, a, kerbLane, rng);
        if (rng.chance(0.3f)) parkedCar(mb, f, a + 3.0f, -kerbLane, rng);
    }
}

void tree(MeshBuilder& mb, glm::vec3 base, Random& rng)
{
    const float h = rng.range(2.2f, 3.0f);
    mb.box(base + glm::vec3(-0.16f, 0, -0.16f), base + glm::vec3(0.16f, h, 0.16f), kTrunk, Material::Plain);
    const glm::vec3 leaf = vary(rng, {0.28f, 0.48f, 0.20f}, 0.2f);
    const float r = rng.range(1.2f, 1.7f);
    mb.box(base + glm::vec3(-r, h - 0.3f, -r), base + glm::vec3(r, h + 1.8f, r), leaf, Material::Foliage);
    const float r2 = r * 0.65f;
    mb.box(base + glm::vec3(-r2, h + 1.8f, -r2), base + glm::vec3(r2, h + 2.8f, r2), leaf, Material::Foliage);
}

// out = direction toward the road.
void streetLamp(MeshBuilder& mb, glm::vec3 base, glm::vec3 out)
{
    constexpr float h = 7.0f;
    mb.box(base + glm::vec3(-0.25f, 0, -0.25f), base + glm::vec3(0.25f, 0.4f, 0.25f), kMetal, Material::Plain);
    mb.box(base + glm::vec3(-0.09f, 0, -0.09f), base + glm::vec3(0.09f, h, 0.09f), kMetal, Material::Plain);
    const glm::vec3 tip = base + out * 2.2f + glm::vec3(0, h - 0.2f, 0);
    const glm::vec3 lo = glm::min(base + glm::vec3(0, h - 0.25f, 0), tip), hi = glm::max(base + glm::vec3(0, h - 0.1f, 0), tip);
    mb.box(lo - glm::vec3(0.06f, 0, 0.06f), hi + glm::vec3(0.06f, 0, 0.06f), kMetal, Material::Plain);
    mb.box(tip + glm::vec3(-0.35f, -0.2f, -0.35f), tip + glm::vec3(0.35f, 0.0f, 0.35f), {1.0f, 0.95f, 0.8f},
           Material::Emissive);
}

void building(MeshBuilder& mb, float x0, float z0, float x1, float z1, float baseY, float centreFactor, Random& rng)
{
    // Taller toward downtown, with the occasional tower out of place.
    const float tall = rng.unit();
    int floors = int(rng.range(2.0f, 6.0f) + std::pow(tall, 2.2f) * 42.0f * centreFactor);
    if (rng.chance(0.04f)) floors += rng.range(10, 25);
    const float floorH = 3.4f;
    const float height = floors * floorH + 1.0f;
    const float footprint = std::min(x1 - x0, z1 - z0);

    const bool glass = floors >= 14 && rng.chance(0.55f);
    const glm::vec3 color = glass ? pick(rng, kGlassTints) : vary(rng, pick(rng, kFacadeColors), 0.08f);
    const Material mat = glass ? Material::Glass : Material::Facade;

    mb.box({x0, baseY, z0}, {x1, baseY + height, z1}, color, mat);
    float roofY = baseY + height;
    glm::vec2 rmin{x0, z0}, rmax{x1, z1};

    // Stepped-back upper tiers on tall buildings.
    if (floors >= 12 && footprint > 14.0f && rng.chance(0.55f)) {
        const int tiers = rng.range(1, 2);
        for (int t = 0; t < tiers; ++t) {
            const glm::vec2 size = rmax - rmin;
            rmin += size * rng.range(0.1f, 0.22f);
            rmax -= size * rng.range(0.1f, 0.22f);
            const float extra = float(rng.range(3, std::max(4, floors / 3))) * floorH;
            mb.box({rmin.x, roofY, rmin.y}, {rmax.x, roofY + extra, rmax.y}, color, mat);
            roofY += extra;
        }
    }

    // Roof: tar surface, a low wall around the edge, and rooftop clutter.
    mb.quadXZ(rmin.x + 0.3f, rmin.y + 0.3f, rmax.x - 0.3f, rmax.y - 0.3f, roofY + 0.06f, kRoofTar, Material::Plain);
    const glm::vec3 parapet = color * 0.8f;
    const float py = roofY + 0.9f;
    mb.box({rmin.x, roofY, rmin.y}, {rmax.x, py, rmin.y + 0.3f}, parapet, Material::Plain);
    mb.box({rmin.x, roofY, rmax.y - 0.3f}, {rmax.x, py, rmax.y}, parapet, Material::Plain);
    mb.box({rmin.x, roofY, rmin.y + 0.3f}, {rmin.x + 0.3f, py, rmax.y - 0.3f}, parapet, Material::Plain);
    mb.box({rmax.x - 0.3f, roofY, rmin.y + 0.3f}, {rmax.x, py, rmax.y - 0.3f}, parapet, Material::Plain);

    const glm::vec2 rs = rmax - rmin;
    if (rs.x > 6.0f && rs.y > 6.0f) {
        const int units = rng.range(1, 4);
        for (int i = 0; i < units; ++i) {
            const float ux = rng.range(rmin.x + 1.0f, rmax.x - 3.0f), uz = rng.range(rmin.y + 1.0f, rmax.y - 3.0f);
            const float w = rng.range(1.0f, 2.2f), d = rng.range(1.0f, 2.2f), h = rng.range(0.8f, 1.6f);
            mb.box({ux, roofY, uz}, {ux + w, roofY + h, uz + d}, kMetal, Material::Plain);
        }
        if (rng.chance(0.5f)) { // stairwell / lift housing
            const float ux = rng.range(rmin.x + 1.0f, rmax.x - 5.0f), uz = rng.range(rmin.y + 1.0f, rmax.y - 5.0f);
            mb.box({ux, roofY, uz}, {ux + 4.0f, roofY + 3.2f, uz + 4.0f}, parapet, Material::Plain);
        }
    }
    if (floors >= 25 && rng.chance(0.6f)) { // antenna mast
        const glm::vec2 c = (rmin + rmax) * 0.5f;
        mb.box({c.x - 0.2f, roofY, c.y - 0.2f}, {c.x + 0.2f, roofY + rng.range(8.0f, 22.0f), c.y + 0.2f}, kMetal,
               Material::Plain);
    }
}

// Splits [lo, hi] into 1..3 pieces, none narrower than minSize.
std::vector<float> splitRange(float lo, float hi, float minSize, Random& rng)
{
    std::vector<float> cuts{lo};
    const int pieces = std::clamp(rng.range(1, 3), 1, int((hi - lo) / minSize));
    for (int i = 1; i < pieces; ++i) {
        const float even = lo + (hi - lo) * float(i) / float(pieces);
        cuts.push_back(even + rng.range(-0.12f, 0.12f) * (hi - lo) / float(pieces));
    }
    cuts.push_back(hi);
    return cuts;
}

void cityBlock(MeshBuilder& mb, float x0, float z0, float x1, float z1, float centreFactor, const CitySettings& s,
               Random& rng)
{
    const float k = s.kerbHeight;
    mb.box({x0, 0.0f, z0}, {x1, k, z1}, kSidewalk, Material::Concrete);

    const float sw = s.sidewalkWidth;
    const float ix0 = x0 + sw, iz0 = z0 + sw, ix1 = x1 - sw, iz1 = z1 - sw;

    // Street lamps and trees along all four edges of the sidewalk.
    struct Edge { glm::vec3 start, dir, out; float length; };
    const Edge edges[] = {
        {{x0, k, z0}, {1, 0, 0}, {0, 0, -1}, x1 - x0},
        {{x1, k, z1}, {-1, 0, 0}, {0, 0, 1}, x1 - x0},
        {{x0, k, z1}, {0, 0, -1}, {-1, 0, 0}, z1 - z0},
        {{x1, k, z0}, {0, 0, 1}, {1, 0, 0}, z1 - z0},
    };
    for (const Edge& e : edges) {
        for (float t = 9.0f; t < e.length - 8.0f; t += 22.0f) {
            streetLamp(mb, e.start + e.dir * t - e.out * 0.6f, e.out);
            const glm::vec3 treeBase = e.start + e.dir * (t + 11.0f) - e.out * 1.6f;
            if (t + 11.0f < e.length - 8.0f && rng.chance(0.75f)) {
                mb.quadXZ(treeBase.x - 0.7f, treeBase.z - 0.7f, treeBase.x + 0.7f, treeBase.z + 0.7f, k + 0.03f, kSoil,
                          Material::Foliage);
                tree(mb, treeBase, rng);
            }
        }
    }

    // A few blocks become small parks.
    if (centreFactor < 0.9f && rng.chance(0.12f)) {
        mb.quadXZ(ix0, iz0, ix1, iz1, k + 0.03f, kGrass, Material::Foliage);
        const float cx = (ix0 + ix1) * 0.5f, cz = (iz0 + iz1) * 0.5f;
        mb.quadXZ(cx - 1.5f, iz0, cx + 1.5f, iz1, k + 0.06f, kSidewalk, Material::Concrete);
        mb.quadXZ(ix0, cz - 1.5f, ix1, cz + 1.5f, k + 0.07f, kSidewalk, Material::Concrete);
        for (int i = 0; i < 18; ++i) {
            const glm::vec3 p{rng.range(ix0 + 3.0f, ix1 - 3.0f), k, rng.range(iz0 + 3.0f, iz1 - 3.0f)};
            if (std::abs(p.x - cx) > 3.5f && std::abs(p.z - cz) > 3.5f)
                tree(mb, p, rng);
        }
        return;
    }

    // Otherwise: divide the block into lots, one building per lot.
    const auto xs = splitRange(ix0, ix1, 14.0f, rng);
    const auto zs = splitRange(iz0, iz1, 14.0f, rng);
    constexpr float gap = 0.25f;
    for (size_t i = 0; i + 1 < xs.size(); ++i)
        for (size_t j = 0; j + 1 < zs.size(); ++j)
            building(mb, xs[i] + gap, zs[j] + gap, xs[i + 1] - gap, zs[j + 1] - gap, k, centreFactor, rng);
}

} // namespace

City generateCity(const CitySettings& s)
{
    Random rng(s.seed);
    City city;
    MeshBuilder mb;

    const float roadWidth = s.laneWidth * 4.0f;
    const float pitch = s.blockSize + roadWidth;
    const float sizeX = float(s.blocksX) * pitch + roadWidth;
    const float sizeZ = float(s.blocksZ) * pitch + roadWidth;
    const float ox = -sizeX * 0.5f, oz = -sizeZ * 0.5f;
    const float maxDist = glm::length(glm::vec2(sizeX, sizeZ)) * 0.5f;

    // One big asphalt sheet under the whole grid; sidewalks sit on top of it.
    mb.quadXZ(ox, oz, ox + sizeX, oz + sizeZ, 0.0f, kAsphalt, Material::Asphalt);

    // Blocks.
    for (int bx = 0; bx < s.blocksX; ++bx)
        for (int bz = 0; bz < s.blocksZ; ++bz) {
            const float x0 = ox + roadWidth + float(bx) * pitch, z0 = oz + roadWidth + float(bz) * pitch;
            const float x1 = x0 + s.blockSize, z1 = z0 + s.blockSize;
            const float d = glm::length(glm::vec2((x0 + x1) * 0.5f, (z0 + z1) * 0.5f)) / maxDist;
            const float centreFactor = 1.0f - glm::smoothstep(0.0f, 0.85f, d) * 0.85f;
            cityBlock(mb, x0, z0, x1, z1, centreFactor, s, rng);
        }

    // Road markings between every pair of intersections.
    for (int i = 0; i <= s.blocksZ; ++i) { // roads running along X
        const RoadFrame f{true, oz + float(i) * pitch + roadWidth * 0.5f};
        for (int b = 0; b < s.blocksX; ++b) {
            const float a0 = ox + roadWidth + float(b) * pitch;
            roadSegment(mb, f, a0, a0 + s.blockSize, s, rng);
        }
    }
    for (int i = 0; i <= s.blocksX; ++i) { // roads running along Z
        const RoadFrame f{false, ox + float(i) * pitch + roadWidth * 0.5f};
        for (int b = 0; b < s.blocksZ; ++b) {
            const float a0 = oz + roadWidth + float(b) * pitch;
            roadSegment(mb, f, a0, a0 + s.blockSize, s, rng);
        }
    }

    city.streets = std::move(mb.data());
    city.cityBounds = city.streets.bounds;

    // Flat land out to the horizon (slightly below the road to avoid flicker).
    MeshBuilder ground;
    ground.quadXZ(-4000.0f, -4000.0f, 4000.0f, 4000.0f, -0.05f, {0.45f, 0.50f, 0.33f}, Material::Foliage);
    city.ground = std::move(ground.data());

    // Start standing in the middle of an avenue, a little above head height,
    // looking down it toward downtown.
    const float avenueX = ox + float(s.blocksX / 2) * pitch + roadWidth * 0.5f;
    city.spawnPosition = {avenueX - 2.0f, 6.0f, oz + sizeZ * 0.5f + pitch * 2.6f};
    city.spawnLookAt = {avenueX - 2.0f, 12.0f, oz};
    return city;
}

} // namespace sandbox
