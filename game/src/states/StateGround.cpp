#include "StateGround.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>

namespace sandbox::states {

namespace {

// Smooth value noise in [0, 1] (the same recipe Island uses for Kaskaw).
float valueNoise(glm::vec2 p, uint32_t seed)
{
    const glm::vec2 i = glm::floor(p), f = p - i;
    auto h = [&](int x, int y) {
        uint32_t n = uint32_t(x) * 0x27d4eb2du ^ uint32_t(y) * 0x165667b1u ^ seed * 0x9e3779b9u;
        n = (n ^ (n >> 15)) * 0x2c1b3c6du;
        n = (n ^ (n >> 12)) * 0x297a2d39u;
        n ^= n >> 15;
        return float(n >> 8) * (1.0f / 16777216.0f);
    };
    const int x = int(i.x), y = int(i.y);
    const glm::vec2 u = f * f * (3.0f - 2.0f * f);
    return glm::mix(glm::mix(h(x, y), h(x + 1, y), u.x), glm::mix(h(x, y + 1), h(x + 1, y + 1), u.x), u.y);
}

float fbm(glm::vec2 p, uint32_t seed, int octaves)
{
    float sum = 0.0f, amp = 0.5f, norm = 0.0f;
    for (int o = 0; o < octaves; ++o) {
        sum += valueNoise(p, seed + uint32_t(o) * 101u) * amp;
        norm += amp;
        amp *= 0.5f;
        p = glm::vec2(p.x * 1.6f - p.y * 1.2f, p.x * 1.2f + p.y * 1.6f);
    }
    return sum / norm;
}

float ridged(glm::vec2 p, uint32_t seed, int octaves)
{
    float sum = 0.0f, amp = 0.5f, norm = 0.0f, weight = 1.0f;
    for (int o = 0; o < octaves; ++o) {
        float n = 1.0f - std::abs(valueNoise(p, seed + uint32_t(o) * 131u) * 2.0f - 1.0f);
        n *= n * weight;
        weight = std::clamp(n * 1.6f, 0.0f, 1.0f);
        sum += n * amp;
        norm += amp;
        amp *= 0.5f;
        p = glm::vec2(p.x * 1.7f - p.y * 1.1f, p.x * 1.1f + p.y * 1.7f);
    }
    return sum / norm;
}

float smooth(float e0, float e1, float x)
{
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float segmentDistance(glm::vec2 p, glm::vec2 a, glm::vec2 b)
{
    const glm::vec2 ab = b - a;
    const float len2 = glm::dot(ab, ab);
    const float s = len2 > 0.0f ? std::clamp(glm::dot(p - a, ab) / len2, 0.0f, 1.0f) : 0.0f;
    return glm::length(p - (a + ab * s));
}

std::vector<glm::vec2> curveThrough(const std::vector<glm::vec2>& pts, int per)
{
    if (pts.size() < 3)
        return pts;
    std::vector<glm::vec2> out;
    for (size_t i = 0; i + 1 < pts.size(); ++i) {
        const glm::vec2 p0 = i > 0 ? pts[i - 1] : pts[i] * 2.0f - pts[i + 1];
        const glm::vec2 p1 = pts[i], p2 = pts[i + 1];
        const glm::vec2 p3 = i + 2 < pts.size() ? pts[i + 2] : pts[i + 1] * 2.0f - pts[i];
        for (int k = 0; k < per; ++k) {
            const float t = float(k) / float(per), t2 = t * t, t3 = t2 * t;
            out.push_back(0.5f * (2.0f * p1 + (p2 - p0) * t + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2 +
                                  (3.0f * p1 - p0 - 3.0f * p2 + p3) * t3));
        }
    }
    out.push_back(pts.back());
    return out;
}

// Turns a point a little about the origin, so noise can run along a direction.
glm::vec2 turn(glm::vec2 p, float a) { return {p.x * std::cos(a) - p.y * std::sin(a), p.x * std::sin(a) + p.y * std::cos(a)}; }

// ---------------------------------------------------------------------------
// Misery: the plateau and its valleys.
class MiseryGround final : public StateGround {
public:
    explicit MiseryGround(uint64_t seed) : StateGround(State::Misery, seed)
    {
        // A broad, blunt island, wider in the north, with St. Lose's river
        // mouth on the east coast and the Heel trailing off to the south-east.
        m_outline.push_back({{-7300, -6900}, {-6100, -7300}, {-5200, -7950}, {-4100, -7700}, {-3300, -8150}, {-1900, -8050},
                             {-1100, -7600}, {-300, -7900}, {900, -8150}, {2000, -7800}, {3100, -7950}, {4300, -7450},
                             {5300, -7550}, {6100, -6800}, {7000, -6300}, {7300, -5500}, {7900, -4900}, {7700, -4100},
                             {8100, -3300}, {7800, -2400}, {8150, -1500}, {8100, -900}, {8000, -200}, {8300, 500},
                             {7800, 1300}, {8000, 2100}, {7500, 2900}, {7600, 3600}, {6900, 4400}, {7400, 5000},
                             {7700, 5800}, {8300, 6600}, {8200, 7300}, {8500, 8000}, {7900, 8700}, {7000, 8800},
                             {6500, 9000}, {5800, 8500}, {5300, 8000}, {4900, 7300}, {4600, 6600}, {3600, 6500},
                             {2800, 6900}, {1900, 7300}, {500, 7700}, {-600, 7400}, {-1500, 7900}, {-2300, 7900},
                             {-3400, 7500}, {-4300, 7700}, {-4800, 7300}, {-5800, 6800}, {-6700, 6000}, {-7100, 5100},
                             {-7900, 4400}, {-7900, 3600}, {-8300, 2700}, {-8100, 1800}, {-8600, 1100}, {-8400, 700},
                             {-8600, -200}, {-8300, -1200}, {-8500, -2200}, {-8100, -3100}, {-8300, -3900}, {-7900, -4800},
                             {-7700, -5800}});
        // The Big Muddy, from its springs in the north-west to its mouth at
        // St. Lose; its tributaries; and a short river out to Kansas Pity.
        m_rivers.push_back({{{-6200, -5600}, {-5500, -4700}, {-4600, -4300}, {-3800, -4900}, {-3000, -4700}, {-2300, -3900},
                             {-1500, -3500}, {-600, -4200}, {300, -4000}, {1200, -3300}, {2400, -2900}, {3300, -2200},
                             {4400, -2000}, {5300, -1300}, {6100, -1000}, {7200, -700}, {8900, -600}},
                            95.0f, false});
        m_rivers.push_back({{{-6000, 2600}, {-5700, 1600}, {-5000, 800}, {-4700, -100}, {-4300, -800}, {-3900, -1700},
                             {-3600, -2400}, {-2900, -3100}, {-2250, -3950}},
                            30.0f, false});
        m_rivers.push_back({{{-1500, 5800}, {-1700, 4600}, {-1200, 3600}, {-900, 2500}, {-300, 1500}, {-100, 400}, {300, -500},
                             {200, -1700}, {600, -2800}, {500, -3750}},
                            24.0f, false});
        m_rivers.push_back({{{800, 5200}, {1500, 4300}, {2600, 3800}, {3400, 3000}, {4400, 2600}, {5300, 2400}, {6200, 2000},
                             {7000, 1400}, {7600, 1500}, {8900, 1400}},
                            28.0f, false});
        m_rivers.push_back({{{-5600, 1200}, {-6300, 700}, {-7000, 600}, {-7800, 300}, {-9000, 400}}, 30.0f, false});
        finishRivers();
        growCreeks(620.0f, 2600.0f, 3);

        m_counties = {"Riverfront County", "Capitol County", "Tanager County", "Heel County", "Prairie County"};
        m_places = {
            {"St. Lose", {7300, -500}, 1700.0f, true, 0, 1.0f},
            {"Jefferson Sitty", {-1400, -3300}, 560.0f, false, 1, 0.60f},
            {"Cannibal", {7000, -4700}, 340.0f, false, 0, 0.45f},
            {"Columbore", {-200, -1200}, 600.0f, false, 1, 0.62f},
            {"Branscam", {-3000, 5200}, 380.0f, false, 2, 0.48f},
            {"Jopless", {-6300, 4600}, 400.0f, false, 2, 0.50f},
            {"Kansas Pity", {-7500, 500}, 520.0f, false, 4, 0.58f},
            {"Heelsboro", {6400, 7600}, 300.0f, false, 3, 0.42f},
        };
    }

    float height(glm::vec2 p, float coast) const override
    {
        const uint32_t s = m_seed + 4100u;
        if (coast < 0.0f)
            return seaFloor(coast, 0.022f);
        // The plateau: highest in the south-west dome, lower to the north
        // and east, and nothing at all in the Heel.
        const glm::vec2 dome = p - glm::vec2(-3200.0f, 4200.0f);
        float top = 200.0f + 150.0f * fbm(p / 6000.0f, s, 3) + 170.0f * std::exp(-glm::dot(dome, dome) / (2.0f * 3800.0f * 3800.0f));
        top *= glm::mix(1.0f, 0.55f, smooth(3500.0f, 7000.0f, p.x)); // stepping down toward the strait
        const float heel = smooth(4300.0f, 5700.0f, p.y) * smooth(2800.0f, 4700.0f, p.x);
        // Rising from the shore: slowly on the beaches and the river plains,
        // fast where the bluffs face Kaskaw.
        const float bluff = eastBluff(p);
        const float riseOver = glm::mix(650.0f + 1100.0f * fbm(p / 3000.0f, s + 1, 3), 110.0f, bluff);
        const float rise = smooth(0.0f, riseOver, coast);
        // Hollows: winding dry valleys all over the plateau (zero lines of a warped noise).
        const glm::vec2 w = p / 1700.0f + glm::vec2(fbm(p / 2600.0f, s + 2, 2), fbm(p / 2600.0f + glm::vec2(5.2f, 1.3f), s + 3, 2)) * 1.6f;
        const float lineDist = std::abs(fbm(w, s + 4, 3) - 0.5f) * 2.0f;
        const float hollow = 0.8f + 0.2f * smooth(0.0f, 0.34f, lineDist);
        // The river valleys: a flat floor, then pale bluffs up to the plateau top.
        const RiverNear r = nearestRiver(p);
        const bool big = r.index == 0;
        const float floorHalf = r.halfWidth + (big ? 260.0f : 45.0f) + (big ? 420.0f : 120.0f) * fbm(p / 1900.0f, s + 5, 2);
        const float wall = (big ? 420.0f : 220.0f) + 380.0f * fbm(p / 2500.0f, s + 6, 2);
        const float valley = std::pow(smooth(floorHalf, floorHalf + wall, r.distance), 1.5f);
        const float floorH = 0.6f + 1.6f * smooth(r.halfWidth, floorHalf, r.distance);
        const float rolling = 7.0f * (fbm(p / 380.0f, s + 7, 3) - 0.5f);
        float upland = std::max(2.0f, top * hollow + rolling);
        // Benches on the valley sides (limestone beds weathering out).
        upland += 3.5f * std::sin(upland / 11.0f) * smooth(0.15f, 0.6f, valley) * (1.0f - valley);
        float h = floorH + (upland - floorH) * valley * rise;
        // The hollows: branching side valleys down to the rivers.
        h = carveCreeks(p, h, floorH + 0.5f, 0.92f);
        // The Heel: dead flat, a metre or three above the sea, with low levees.
        const float levee = 1.2f * std::exp(-std::pow((std::fmod(std::abs(p.x + p.y * 0.3f), 900.0f) - 450.0f) / 18.0f, 2.0f));
        h = glm::mix(h, 1.2f + 1.6f * fbm(p / 1500.0f, s + 8, 2) + levee, heel);
        // Beaches and low banks at the shore.
        h = std::min(h, 0.2f + coast * glm::mix(0.05f, 0.6f, bluff) + std::max(0.0f, coast - 140.0f) * 0.45f);
        // The riverbed.
        if (r.distance < r.halfWidth + 8.0f) {
            const float u = std::min(r.distance / std::max(r.halfWidth, 1.0f), 1.0f);
            const float bed = kWaterLevel - 0.6f - (big ? 4.0f : 2.2f) * (1.0f - u * u);
            h = glm::mix(bed, h, smooth(r.halfWidth - 3.0f, r.halfWidth + 8.0f, r.distance));
        }
        return h;
    }

    float cliff(glm::vec2 p, float coast, float* rocky) const override
    {
        const float b = std::abs(coast) < 700.0f ? eastBluff(p) : 0.0f;
        if (rocky)
            *rocky = b * 0.85f;
        return b * (22.0f + 28.0f * fbm(p / 400.0f, m_seed + 4120u, 2));
    }

private:
    // Limestone bluffs along the east coast facing Kaskaw, north of St.
    // Lose and between the river mouths (0..1).
    float eastBluff(glm::vec2 p) const
    {
        const float east = smooth(5200.0f, 6800.0f, p.x) * smooth(4200.0f, 3200.0f, p.y);
        const float pick = smooth(0.42f, 0.58f, fbm(p / 1300.0f, m_seed + 4130u, 3));
        const RiverNear r = nearestRiver(p);
        return east * pick * smooth(500.0f, 1100.0f, r.distance);
    }
};

// ---------------------------------------------------------------------------
// Mittengan: the mitten, the Upper and the Dune Wall.
class MittenganGround final : public StateGround {
public:
    explicit MittenganGround(uint64_t seed) : StateGround(State::Mittengan, seed)
    {
        // The mitten: fingers to the north, the thumb on the east with
        // Saggy-naw Bay inside it, Debtroit on the south-east corner.
        m_outline.push_back({{-6600, -3600}, {-7100, -2900}, {-7400, -2000}, {-7700, -1100}, {-7900, 500}, {-8000, 1500},
                             {-7900, 3200}, {-7700, 4300}, {-7500, 5600}, {-7000, 6600}, {-6300, 7600}, {-5200, 8200},
                             {-4200, 8500}, {-2700, 8500}, {-1200, 8700}, {300, 8400}, {1800, 8500}, {3000, 8300},
                             {4200, 8100}, {5000, 7800}, {5600, 7300}, {5900, 6600}, {6000, 5800}, {5800, 5100},
                             {5700, 4600}, {6400, 4500}, {7000, 4300}, {7700, 3900}, {8200, 3300}, {8500, 2500},
                             {8600, 1600}, {8400, 700}, {8100, 0}, {7600, -400}, {7000, -600}, {6400, -500},
                             {5900, -200}, {5400, 300}, {5000, 700}, {4500, 600}, {4200, 300}, {3900, -400},
                             {4000, -1300}, {4300, -2000}, {4600, -2800}, {4500, -3500}, {4300, -4200}, {3800, -4800},
                             {3000, -5300}, {2100, -5500}, {1200, -5800}, {300, -5950}, {-600, -5900}, {-1300, -5800},
                             {-1700, -5300}, {-1900, -5200}, {-2100, -6000}, {-2350, -6150}, {-2500, -5500}, {-2700, -5000},
                             {-3100, -5050}, {-3300, -5700}, {-3550, -5900}, {-3750, -5300}, {-4000, -4900}, {-4600, -4900},
                             {-5400, -4500}, {-6100, -4100}});
        // The Upper: long, rugged and wild, across the straits to the north.
        m_outline.push_back({{-7300, -8000}, {-6500, -7700}, {-5600, -7800}, {-5000, -7550}, {-4200, -7650}, {-3500, -7400},
                             {-2600, -7500}, {-1700, -7350}, {-600, -7500}, {400, -7700}, {1500, -7550}, {2500, -7800},
                             {3300, -7650}, {4000, -7800}, {5000, -7700}, {5800, -7950}, {6400, -7850}, {7000, -8150},
                             {7600, -8250}, {7400, -8700}, {6800, -9000}, {5800, -8900}, {5000, -9150}, {4200, -9100},
                             {3300, -9250}, {2500, -9100}, {1500, -9200}, {600, -9050}, {-300, -9200}, {-1200, -9150},
                             {-2200, -9250}, {-3000, -9050}, {-4000, -9200}, {-4900, -9050}, {-5600, -9200}, {-6400, -9050},
                             {-7100, -8900}, {-7700, -8650}, {-7900, -8300}});
        // The Grand River out west through the Dune Wall; the Saggy-naw into its bay.
        m_rivers.push_back({{{2200, -1500}, {1500, -600}, {600, 0}, {-500, 300}, {-1800, 900}, {-3100, 800}, {-4500, 1300},
                             {-5600, 1900}, {-6600, 1800}, {-8600, 1900}},
                            26.0f, false});
        m_rivers.push_back({{{500, 3200}, {1300, 2900}, {2100, 2200}, {2700, 1300}, {3400, 900}, {4300, 500}, {5000, 250}}, 24.0f, false});
        finishRivers();
        growCreeks(900.0f, 1800.0f, 2);

        m_counties = {"Harbor County", "Midland County", "Lakeshore County", "Thumb County", "Pine County", "Upper County"};
        m_places = {
            {"Debtroit", {4600, 7000}, 2000.0f, true, 0, 1.0f},
            {"Lancing", {-200, 2600}, 560.0f, false, 1, 0.60f},
            {"Grand Rabid", {-3500, 1400}, 600.0f, false, 2, 0.62f},
            {"Flinch", {2500, 3600}, 480.0f, false, 3, 0.55f},
            {"Ann Arbore", {2200, 6900}, 460.0f, false, 0, 0.55f},
            {"Saggy-naw", {4100, 1300}, 380.0f, false, 3, 0.50f},
            {"Travesty City", {-4500, -4200}, 360.0f, false, 4, 0.48f},
            {"Marquiet", {-3000, -8400}, 340.0f, false, 5, 0.45f},
            {"Salt Ste. Sorry", {6200, -8300}, 330.0f, false, 5, 0.40f},
        };
    }

    float height(glm::vec2 p, float coast) const override
    {
        const uint32_t s = m_seed + 5100u;
        // Debtroit's waterfront is a seawall, not a beach: deep water right at the wall, the land
        // level to the edge (World::seawall draws the wall).
        const float wall = smooth(2000.0f, 1700.0f, glm::distance(p, glm::vec2(4600.0f, 7950.0f)));
        if (coast < 0.0f)
            return glm::mix(seaFloor(coast, 0.012f), std::min(seaFloor(coast, 0.012f), -6.0f + coast * 0.01f), wall); // wide sandy shelves
        const bool upper = p.y < -6700.0f;
        const float rise = smooth(0.0f, 380.0f + 700.0f * fbm(p / 2800.0f, s, 3), coast);
        float h;
        if (upper) {
            // Rugged and wooded: knobs of old hard rock, sandstone on the north shore.
            h = 35.0f + 95.0f * fbm(p / 2600.0f, s + 1, 4) + 70.0f * ridged(p / 1100.0f, s + 2, 4);
            h *= rise;
        } else {
            // Glacial country: long moraine ridges running north-east, rolling
            // ground between, lower toward Debtroit and the thumb's bay.
            const float moraine = ridged(turn(p, 0.6f) / glm::vec2(2900.0f, 820.0f), s + 3, 3);
            h = 16.0f + 44.0f * fbm(p / 4200.0f, s + 4, 3) + 26.0f * moraine + 8.0f * (fbm(p / 300.0f, s + 5, 3) - 0.5f);
            h *= glm::mix(1.0f, 0.35f, smooth(5200.0f, 2200.0f, glm::distance(p, glm::vec2(4800.0f, 7400.0f))));
            // Debtroit stands on an old lake bed: the flat lacustrine plain the real city sits on
            // (glacial Lake Maumee's), a few metres of rise over three kilometres, then the moraines.
            h *= glm::mix(1.0f, 0.06f, smooth(3600.0f, 2000.0f, glm::distance(p, glm::vec2(4600.0f, 7000.0f))));
            h *= rise;
            // The Dune Wall: a sand bluff at the water, then dunes heaped on it.
            const float west = duneWest(p);
            if (west > 0.0f) {
                const glm::vec2 q = turn(p, -0.35f);
                const float crest = std::pow(ridged(q / glm::vec2(260.0f, 520.0f), s + 6, 3), 1.4f);
                const float band = smooth(0.0f, 140.0f, coast) * smooth(1500.0f, 700.0f, coast);
                const float bluff = 32.0f * smooth(0.0f, 120.0f, coast);
                const float big = 0.75f + 0.7f * fbm(p / 2400.0f, s + 7, 2);
                // (Crests and hollows all the way down: a floor under the crests left flat, mesa-like tops.)
                h = std::max(h, glm::mix(h, bluff + 120.0f * big * (0.15f + 0.85f * crest) * band, west));
            }
        }
        // Shelving beaches (none along Debtroit's seawall: level ground right to the edge).
        h = std::min(h, 0.25f + coast * 0.05f + std::max(0.0f, coast - 90.0f) * 0.5f);
        h = glm::mix(h, std::max(h, 1.3f), wall); // (a walk ~1.3 m over the water)
        // Shallow side valleys off the rivers (not through the dunes).
        h = carveCreeks(p, h, 1.0f, 0.7f);
        // Shallow river valleys and their beds.
        const RiverNear r = nearestRiver(p);
        if (r.distance < r.halfWidth + 400.0f) {
            const float floorHalf = r.halfWidth + 30.0f;
            const float v = std::pow(smooth(floorHalf, floorHalf + 260.0f, r.distance), 1.3f);
            h = 0.6f + (h - 0.6f) * v;
            if (r.distance < r.halfWidth + 6.0f) {
                const float u = std::min(r.distance / std::max(r.halfWidth, 1.0f), 1.0f);
                const float bed = kWaterLevel - 0.6f - 2.0f * (1.0f - u * u);
                h = glm::mix(bed, h, smooth(r.halfWidth - 3.0f, r.halfWidth + 6.0f, r.distance));
            }
        }
        return h;
    }

    float mountain(glm::vec2 p) const override { return p.y < -6700.0f ? 0.25f : 0.0f; }

    // The Dune Wall's reach along the west shore.
    static float duneWest(glm::vec2 p)
    {
        return smooth(-4600.0f, -6400.0f, p.x) * smooth(7600.0f, 6000.0f, p.y) * smooth(-4200.0f, -2800.0f, p.y);
    }
    bool mayHaveDunes(glm::vec2 p) const override { return p.x < -4600.0f && p.y > -4200.0f && p.y < 7600.0f; }
    float dune(glm::vec2 p, float coast) const override
    {
        const float d = duneWest(p) * smooth(0.0f, 90.0f, coast) * smooth(1400.0f, 900.0f, coast);
        if (d <= 0.0f)
            return 0.0f;
        const uint32_t s = m_seed + 5100u;
        // Open sand on the crests and in blowouts, and all down the face over the water; the
        // hollows and the lee, further in, held by marram, then jack pine and oak.
        const float crest = std::pow(ridged(turn(p, -0.35f) / glm::vec2(260.0f, 520.0f), s + 6, 3), 1.4f);
        const float blow = smooth(0.35f, 0.6f, crest + 0.4f * (fbm(p / 380.0f, s + 8, 2) - 0.5f));
        const float face = smooth(420.0f, 160.0f, coast);
        return d * glm::mix(0.35f, 1.0f, std::max(blow, face));
    }

    float cliff(glm::vec2 p, float coast, float* rocky) const override
    {
        // Streaked sandstone cliffs along the Upper's north shore.
        float c = 0.0f, r = 0.0f;
        if (std::abs(coast) < 700.0f && p.y < -8500.0f) {
            r = smooth(0.4f, 0.55f, fbm(p / 1200.0f, m_seed + 5130u, 3));
            c = r * (28.0f + 30.0f * fbm(p / 350.0f, m_seed + 5131u, 2));
        }
        if (rocky)
            *rocky = r;
        return c;
    }
};

} // namespace

float StateGround::cliff(glm::vec2, float, float* rocky) const
{
    if (rocky)
        *rocky = 0.0f;
    return 0.0f;
}

float StateGround::seaFloor(float coast, float shelf) const
{
    const float out = -coast;
    return kWaterLevel - 0.2f - std::min(out * shelf + std::max(0.0f, out - 500.0f) * 0.028f, 46.0f);
}

void StateGround::finishRivers()
{
    for (size_t i = 0; i < m_rivers.size(); ++i) {
        std::vector<glm::vec2> c = curveThrough(m_rivers[i].points, 12);
        for (size_t k = 1; k + 1 < c.size(); ++k) {
            const glm::vec2 along = glm::normalize(c[k + 1] - c[k - 1]);
            const float ends = std::min(smooth(0.0f, 6.0f, float(k)), smooth(0.0f, 6.0f, float(c.size() - 1 - k)));
            const float amp = std::clamp(m_rivers[i].halfWidth * 3.2f, 60.0f, 320.0f);
            const float scale = 380.0f + m_rivers[i].halfWidth * 6.0f;
            const float bend = (fbm(c[k] / scale, m_seed + 71u + uint32_t(i), 3) - 0.5f) * 2.0f * amp * ends;
            c[k] += glm::vec2(-along.y, along.x) * bend;
        }
        m_rivers[i].points = std::move(c);
    }
    // Bucket every segment into the grid cells it can reach.
    m_bucketsN = int(std::ceil(-2.0f * m_bucketOrigin.x / kBucket));
    m_buckets.assign(size_t(m_bucketsN) * size_t(m_bucketsN), {});
    for (size_t i = 0; i < m_rivers.size(); ++i) {
        const auto& pts = m_rivers[i].points;
        for (size_t k = 0; k + 1 < pts.size(); ++k) {
            const glm::vec2 lo = glm::min(pts[k], pts[k + 1]) - glm::vec2(kRiverReach + m_rivers[i].halfWidth);
            const glm::vec2 hi = glm::max(pts[k], pts[k + 1]) + glm::vec2(kRiverReach + m_rivers[i].halfWidth);
            const int x0 = std::max(0, int((lo.x - m_bucketOrigin.x) / kBucket)), x1 = std::min(m_bucketsN - 1, int((hi.x - m_bucketOrigin.x) / kBucket));
            const int z0 = std::max(0, int((lo.y - m_bucketOrigin.y) / kBucket)), z1 = std::min(m_bucketsN - 1, int((hi.y - m_bucketOrigin.y) / kBucket));
            for (int z = z0; z <= z1; ++z)
                for (int x = x0; x <= x1; ++x)
                    m_buckets[size_t(z) * size_t(m_bucketsN) + size_t(x)].push_back({int(i), int(k)});
        }
    }
}

StateGround::RiverNear StateGround::nearestRiver(glm::vec2 p) const
{
    RiverNear best;
    const int x = int(std::floor((p.x - m_bucketOrigin.x) / kBucket)), z = int(std::floor((p.y - m_bucketOrigin.y) / kBucket));
    if (x < 0 || z < 0 || x >= m_bucketsN || z >= m_bucketsN)
        return best;
    for (const auto& [ri, k] : m_buckets[size_t(z) * size_t(m_bucketsN) + size_t(x)]) {
        const Island::River& r = m_rivers[size_t(ri)];
        const float d = segmentDistance(p, r.points[size_t(k)], r.points[size_t(k) + 1]);
        if (d - r.halfWidth < best.distance - best.halfWidth) {
            best.distance = d;
            best.halfWidth = r.halfWidth;
            best.index = ri;
        }
    }
    return best;
}


bool StateGround::onLand(glm::vec2 p, float margin) const
{
    for (const auto& poly : m_outline) {
        bool inside = false;
        float best = 1e30f;
        for (size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++) {
            const glm::vec2 a = poly[j], b = poly[i];
            if ((b.y > p.y) != (a.y > p.y) && p.x < (a.x - b.x) * (p.y - b.y) / (a.y - b.y) + b.x)
                inside = !inside;
            best = std::min(best, segmentDistance(p, a, b));
        }
        if (inside && best >= margin)
            return true;
    }
    return false;
}

void StateGround::growCreeks(float spacing, float length, int levels)
{
    uint32_t rng = m_seed * 2654435761u + 977u;
    auto next = [&] {
        rng ^= rng << 13;
        rng ^= rng >> 17;
        rng ^= rng << 5;
        return float(rng >> 8) * (1.0f / 16777216.0f);
    };
    // Which 90 m cells a hollow already runs through, so they don't pile up.
    constexpr float kCell = 90.0f;
    const int cells = int(20480.0f / kCell);
    std::vector<int> taken(size_t(cells) * size_t(cells), -1);
    auto cellOf = [&](glm::vec2 p) {
        const int x = int((p.x + 10240.0f) / kCell), z = int((p.y + 10240.0f) / kCell);
        return x >= 0 && z >= 0 && x < cells && z < cells ? z * cells + x : -1;
    };
    auto vacant = [&](glm::vec2 p, int self, int parent) {
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx) {
                const int c = cellOf(p + glm::vec2(float(dx), float(dz)) * kCell);
                if (c >= 0 && taken[size_t(c)] >= 0 && taken[size_t(c)] != self && taken[size_t(c)] != parent)
                    return false;
            }
        return true;
    };
    struct Seed {
        glm::vec2 at, heading;
        float length, size;
        int level, parent, river;
    };
    std::vector<Seed> todo;
    for (size_t i = 0; i < m_rivers.size(); ++i) {
        const auto& pts = m_rivers[i].points;
        float run = 0.0f, nextAt = spacing * (0.3f + 0.7f * next());
        for (size_t k = 1; k < pts.size(); ++k) {
            run += glm::distance(pts[k - 1], pts[k]);
            if (run < nextAt)
                continue;
            nextAt = run + spacing * (0.7f + 0.6f * next());
            const glm::vec2 dir = glm::normalize(pts[k] - pts[k - 1]);
            const float side = next() < 0.5f ? -1.0f : 1.0f;
            const glm::vec2 perp = glm::vec2(-dir.y, dir.x) * side;
            const float a = glm::radians(50.0f + 25.0f * next()) * side;
            todo.push_back({pts[k] + perp * (m_rivers[i].halfWidth + 20.0f), turn(-dir, -a), length * (0.6f + 0.7f * next()), 1.0f, 0, -1, int(i)});
        }
    }
    // And from the coast: short runs that drain straight to the sea.
    for (const auto& poly : m_outline) {
        float run = 0.0f, nextAt = spacing * 1.4f * next();
        for (size_t i = 0; i < poly.size(); ++i) {
            const glm::vec2 a = poly[i], b = poly[(i + 1) % poly.size()];
            const float len = glm::distance(a, b);
            for (float u = 0.0f; u < len; u += 60.0f) {
                run += 60.0f;
                if (run < nextAt)
                    continue;
                nextAt = run + spacing * (1.1f + 0.8f * next());
                const glm::vec2 along = (b - a) / len, at = a + along * u;
                glm::vec2 in(-along.y, along.x);
                if (!onLand(at + in * 320.0f, 0.0f))
                    in = -in;
                if (!onLand(at + in * 320.0f, 220.0f))
                    continue;
                todo.push_back({at + in * 320.0f, turn(in, (next() - 0.5f) * 0.9f), length * (0.35f + 0.45f * next()), 0.8f, 1, -1, -1});
            }
        }
    }
    for (size_t t = 0; t < todo.size(); ++t) {
        const Seed sd = todo[t];
        Creek c;
        c.size = sd.size;
        const int self = int(m_creeks.size());
        glm::vec2 p = sd.at, h = sd.heading;
        c.points.push_back(p);
        c.along.push_back(0.0f);
        constexpr float kStep = 80.0f;
        for (float sAlong = kStep; sAlong <= sd.length; sAlong += kStep) {
            const float wander = (fbm(p / 700.0f, m_seed + 400u + uint32_t(self), 2) - 0.5f) * 0.9f;
            h = glm::normalize(turn(h, wander * 0.5f));
            const glm::vec2 q = p + h * kStep;
            if (!onLand(q, 220.0f) || !vacant(q, self, sAlong < 320.0f ? sd.parent : -2))
                break;
            const RiverNear r = nearestRiver(q);
            if (r.index != sd.river && r.distance < r.halfWidth + 160.0f)
                break; // ran into the next river over
            p = q;
            c.points.push_back(p);
            c.along.push_back(sAlong);
            if (const int cc = cellOf(p); cc >= 0)
                taken[size_t(cc)] = self;
        }
        if (c.points.size() < 5)
            continue;
        c.length = c.along.back();
        // Branches of its own, alternating sides, shorter each level.
        if (sd.level + 1 < levels)
            for (float at = 260.0f + 200.0f * next(); at < c.length - 250.0f; at += 380.0f + 320.0f * next()) {
                const size_t k = std::min(c.points.size() - 2, size_t(at / kStep));
                const glm::vec2 dir = glm::normalize(c.points[k + 1] - c.points[k]);
                const float side = next() < 0.5f ? -1.0f : 1.0f;
                todo.push_back({c.points[k], turn(dir, glm::radians(55.0f + 25.0f * next()) * side), (c.length - at) * (0.45f + 0.35f * next()),
                                sd.size * 0.62f, sd.level + 1, self, sd.river});
            }
        m_creeks.push_back(std::move(c));
    }
    m_creekBuckets.assign(size_t(m_bucketsN) * size_t(m_bucketsN), {});
    for (size_t i = 0; i < m_creeks.size(); ++i) {
        const auto& pts = m_creeks[i].points;
        for (size_t k = 0; k + 1 < pts.size(); ++k) {
            const glm::vec2 lo = glm::min(pts[k], pts[k + 1]) - glm::vec2(kCreekReach), hi = glm::max(pts[k], pts[k + 1]) + glm::vec2(kCreekReach);
            const int x0 = std::max(0, int((lo.x - m_bucketOrigin.x) / kBucket)), x1 = std::min(m_bucketsN - 1, int((hi.x - m_bucketOrigin.x) / kBucket));
            const int z0 = std::max(0, int((lo.y - m_bucketOrigin.y) / kBucket)), z1 = std::min(m_bucketsN - 1, int((hi.y - m_bucketOrigin.y) / kBucket));
            for (int z = z0; z <= z1; ++z)
                for (int x = x0; x <= x1; ++x)
                    m_creekBuckets[size_t(z) * size_t(m_bucketsN) + size_t(x)].push_back({int(i), int(k)});
        }
    }
}

float StateGround::carveCreeks(glm::vec2 p, float upland, float floorAtMouth, float deep) const
{
    const int x = int(std::floor((p.x - m_bucketOrigin.x) / kBucket)), z = int(std::floor((p.y - m_bucketOrigin.y) / kBucket));
    if (x < 0 || z < 0 || x >= m_bucketsN || z >= m_bucketsN || m_creekBuckets.empty() || upland <= floorAtMouth)
        return upland;
    float h = upland;
    for (const auto& [ci, k] : m_creekBuckets[size_t(z) * size_t(m_bucketsN) + size_t(x)]) {
        const Creek& c = m_creeks[size_t(ci)];
        const glm::vec2 a = c.points[size_t(k)], b = c.points[size_t(k) + 1];
        const glm::vec2 ab = b - a;
        const float t = std::clamp(glm::dot(p - a, ab) / std::max(glm::dot(ab, ab), 1e-4f), 0.0f, 1.0f);
        const float d = glm::length(p - (a + ab * t));
        if (d > kCreekReach)
            continue;
        const float frac = (c.along[size_t(k)] + t * (c.along[size_t(k) + 1] - c.along[size_t(k)])) / c.length;
        const float open = std::pow(1.0f - frac, 0.8f);
        const float cut = deep * c.size * open;
        const float floorH = upland - (upland - floorAtMouth) * cut;
        const float fh = 10.0f + 45.0f * c.size * open;
        // (never steeper than the ground can stand without bare rock: the wall widens with the cut)
        const float wall = std::max(60.0f + 230.0f * c.size * std::pow(1.0f - frac, 0.6f), (upland - floorH) * 1.3f);
        h = std::min(h, floorH + (upland - floorH) * std::pow(smooth(fh, fh + wall, d), 1.4f));
    }
    return h;
}

std::shared_ptr<const StateGround> makeGround(State s, uint64_t seed)
{
    switch (s) {
    case State::Misery: return std::make_shared<MiseryGround>(seed);
    case State::Mittengan: return std::make_shared<MittenganGround>(seed);
    default: return nullptr;
    }
}

} // namespace sandbox::states
