#include "World.h"
#include "Random.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>

namespace sandbox {

namespace {

// Original place names. Shuffled per seed.
const char* const kCountyNames[] = {"Carver County", "Saltmarsh County", "Hollow Pines County", "Ironwood County",
                                    "Lark County", "Briar County", "Cobalt County"};
const char* const kCityNames[] = {"Shy Town", "Port Halcyon", "Vesper City"};
// The big city in the middle is always Shy Town, in Crook County (vvslov's
// names; the other county and town names are shuffled per seed).
const char* const kBigCityName = "Shy Town";
const char* const kBigCityCounty = "Crook County";
const char* const kTownNames[] = {"Cedar Falls", "Redwater", "Brookhaven", "Dunmore", "Ashby", "Kestrel",
                                  "Fairhope", "Millbrook", "Garnet", "Pike's Landing", "Sable Creek", "Halden",
                                  "Wrenfield", "Tallow", "Juniper Flats", "Coldwell"};

template <typename T, size_t N>
std::vector<T> shuffled(const T (&items)[N], Random& rng)
{
    std::vector<T> v(items, items + N);
    for (size_t i = N - 1; i > 0; --i)
        std::swap(v[i], v[rng.next() % (i + 1)]);
    return v;
}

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

} // namespace

World::World(const WorldSettings& s) : m_s(s)
{
    const float size = sizeMetres();
    m_origin = glm::vec2(-size * 0.5f);
    const float half = size * 0.5f;

    Random rng(hashOf(s.seed, 0xC0FFEE));
    const auto countyNames = shuffled(kCountyNames, rng);
    (void)shuffled(kCityNames, rng); // still drawn, so every seed's map stays the same as before
    const auto townNames = shuffled(kTownNames, rng);
    size_t nextTown = 0;

    // Five counties: one in the middle around the big city, four around it.
    constexpr int kCounties = 5;
    for (int k = 0; k < kCounties; ++k) {
        glm::vec2 seat;
        if (k == 0) {
            seat = {rng.range(-0.08f, 0.08f) * size, rng.range(-0.08f, 0.08f) * size};
        } else {
            const float angle = glm::radians(45.0f + 90.0f * float(k - 1) + rng.range(-20.0f, 20.0f));
            const float dist = rng.range(0.28f, 0.36f) * size;
            seat = {std::cos(angle) * dist, std::sin(angle) * dist};
        }
        m_counties.push_back({k == 0 ? kBigCityCounty : countyNames[size_t(k)], seat});

        Settlement st;
        st.centre = seat;
        st.county = k;
        if (k == 0) {
            st.name = kBigCityName;
            st.isCity = true;
            st.radius = 0.17f * size; // ~1.5 km
            st.peak = 1.0f;
        } else {
            st.name = townNames[nextTown++];
            st.radius = rng.range(480.0f, 680.0f);
            st.peak = rng.range(0.55f, 0.7f);
        }
        m_settlements.push_back(st);
    }

    // A couple of small towns in each outer county.
    for (int k = 1; k < kCounties; ++k) {
        int placed = 0, wanted = rng.range(1, 2);
        for (int attempt = 0; attempt < 60 && placed < wanted; ++attempt) {
            const glm::vec2 p{rng.range(-0.9f, 0.9f) * half, rng.range(-0.9f, 0.9f) * half};
            const float r = rng.range(220.0f, 380.0f);
            if (countyAt(p) != k)
                continue;
            bool clear = true;
            for (const Settlement& o : m_settlements)
                if (glm::distance(p, o.centre) < o.radius + r + 900.0f)
                    clear = false;
            if (!clear)
                continue;
            m_settlements.push_back({townNames[nextTown++ % townNames.size()], p, r, rng.range(0.35f, 0.5f), false, k});
            ++placed;
        }
    }
}

float World::density(glm::vec2 p) const
{
    float d = 0.0f;
    for (const Settlement& s : m_settlements) {
        const float t = glm::distance(p, s.centre) / s.radius;
        if (t < 1.0f)
            d = std::max(d, s.peak * std::pow(1.0f - t, 1.6f));
    }
    if (d > 0.02f) // ragged edges, so towns aren't perfect circles
        d += (valueNoise(p / 350.0f, m_s.seed + 11) - 0.5f) * 0.15f;
    return std::clamp(d, 0.0f, 1.0f);
}

bool World::isUrban(int bx, int bz) const
{
    const int n = blocksPerSide();
    if (bx < 0 || bz < 0 || bx >= n || bz >= n)
        return false;
    const float half = m_s.blockSize * 0.5f;
    const glm::vec2 c = m_origin + glm::vec2(float(bx), float(bz)) * pitch() + glm::vec2(roadWidth() + half);
    return density(c) >= kUrbanThreshold;
}

bool World::roadAlongX(int bx, int lineZ) const
{
    if (lineZ <= 0 || lineZ >= blocksPerSide() || bx < 0 || bx >= blocksPerSide())
        return false; // no roads along the very edge of the map
    return lineZ % m_s.arterialEvery == m_s.arterialEvery / 2 || isUrban(bx, lineZ - 1) || isUrban(bx, lineZ);
}

bool World::roadAlongZ(int lineX, int bz) const
{
    if (lineX <= 0 || lineX >= blocksPerSide() || bz < 0 || bz >= blocksPerSide())
        return false;
    return lineX % m_s.arterialEvery == m_s.arterialEvery / 2 || isUrban(lineX - 1, bz) || isUrban(lineX, bz);
}

bool World::intersection(int lineX, int lineZ) const
{
    return roadAlongX(lineX - 1, lineZ) || roadAlongX(lineX, lineZ) || roadAlongZ(lineX, lineZ - 1) ||
           roadAlongZ(lineX, lineZ);
}

BlockPlan World::planBlock(int bx, int bz) const
{
    BlockPlan b;
    b.bx = bx;
    b.bz = bz;
    b.x0 = m_origin.x + float(bx) * pitch() + roadWidth();
    b.z0 = m_origin.y + float(bz) * pitch() + roadWidth();
    b.x1 = b.x0 + m_s.blockSize;
    b.z1 = b.z0 + m_s.blockSize;
    b.seed = hashOf(m_s.seed, 1, bx, bz);
    b.density = density({(b.x0 + b.x1) * 0.5f, (b.z0 + b.z1) * 0.5f});
    if (b.density < kUrbanThreshold) {
        b.kind = BlockKind::Rural;
        return b;
    }

    Random rng(b.seed);
    const bool suburb = b.density < 0.3f;
    if (b.density < 0.85f && rng.chance(suburb ? 0.06f : 0.1f)) {
        b.kind = BlockKind::Park;
        return b;
    }
    b.kind = BlockKind::Urban;

    const float sw = m_s.sidewalkWidth;
    const auto xs = splitRange(b.x0 + sw, b.x1 - sw, suburb ? 12.0f : 14.0f, suburb ? 4 : 3, rng);
    const auto zs = splitRange(b.z0 + sw, b.z1 - sw, suburb ? 12.0f : 14.0f, suburb ? 4 : 3, rng);
    const float gap = suburb ? 2.5f : 0.25f;
    for (size_t i = 0; i + 1 < xs.size(); ++i)
        for (size_t j = 0; j + 1 < zs.size(); ++j) {
            Lot lot{xs[i] + gap, zs[j] + gap, xs[i + 1] - gap, zs[j + 1] - gap, hashOf(b.seed, 7, i, j)};
            lot.house = suburb;
            // Shops sit on the edge of the block, with the door to the street.
            const bool edge = i == 0 || j == 0 || i + 2 == xs.size() || j + 2 == zs.size();
            Random shopRng(hashOf(lot.seed, 5));
            if (!suburb && edge && lot.x1 - lot.x0 >= 11.0f && lot.z1 - lot.z0 >= 11.0f && shopRng.chance(0.3f)) {
                lot.shop = ShopKind(1 + shopRng.next() % 3);
                lot.facing = j == 0 ? 0 : j + 2 == zs.size() ? 1 : i == 0 ? 2 : 3;
            }
            b.lots.push_back(lot);
        }
    return b;
}

int World::countyAt(glm::vec2 p) const
{
    // Wobble the borders so counties aren't straight-edged.
    const glm::vec2 q = p + glm::vec2(valueNoise(p / 1500.0f, m_s.seed + 21) - 0.5f,
                                      valueNoise(p / 1500.0f, m_s.seed + 22) - 0.5f) * 900.0f;
    int best = 0;
    float bestD = 1e30f;
    for (size_t k = 0; k < m_counties.size(); ++k) {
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
    const Settlement* best = nullptr;
    float bestScore = 0.0f;
    for (const Settlement& s : m_settlements) {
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
    const int cbx = int((c.x - m_origin.x) / pitch()), cbz = int((c.y - m_origin.y) / pitch());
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

} // namespace sandbox
