#include "weather/LakeIce.h"

#include "weather/WeatherSystem.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <thread>
#include <vector>

namespace sandbox::weather {

namespace {

constexpr float kRhoIce = 917.0f;    // kg/m3
constexpr float kRhoSnow = 300.0f;   // kg/m3, settled snow on ice
constexpr float kRhoWater = 1000.0f;
constexpr float kLatent = 334000.0f; // J/kg
constexpr float kIceK = 2.24f;       // W/mK
constexpr float kSnowK = 0.25f;      // W/mK
constexpr float kWaterHeat = 4.19e6f; // J/m3K
constexpr float kDay = 86400.0f;
constexpr float kSolid = 0.004f;     // m: thinner than this is a skim nothing stands on

enum Kind : uint8_t { Land = 0, Lake = 1, Sea = 2, River = 3 };

float smooth(float a, float b, float x)
{
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

uint32_t hash2(int x, int z, uint32_t seed)
{
    uint32_t h = uint32_t(x) * 0x8da6b343u ^ uint32_t(z) * 0xd8163841u ^ seed * 0xcb1ab31fu;
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    h ^= h >> 15;
    return h;
}

float valueNoise(glm::vec2 p, uint32_t seed)
{
    const glm::vec2 f = glm::floor(p), t = p - f;
    const glm::vec2 u = t * t * (3.0f - 2.0f * t);
    const int x = int(f.x), z = int(f.y);
    auto v = [&](int i, int j) { return float(hash2(x + i, z + j, seed) & 0xffffu) / 65535.0f; };
    return glm::mix(glm::mix(v(0, 0), v(1, 0), u.x), glm::mix(v(0, 1), v(1, 1), u.x), u.y);
}

// The ice's ragged edge and its thin patches: a few octaves of noise (0..1).
float edgeNoise(glm::vec2 p)
{
    return 0.55f * valueNoise(p / 23.0f, 0x1CE1u) + 0.3f * valueNoise(p / 7.3f, 0x1CE2u) + 0.15f * valueNoise(p / 2.1f, 0x1CE3u);
}

// Shy Town's snowfall (Chicago 1991-2020: 36 in a year, 11 in January) as
// melted water per day, by month, at about 12:1.
constexpr float kSnowWaterPerDay[12] = {0.77f, 0.72f, 0.38f, 0.05f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.01f, 0.12f, 0.52f};

int monthOf(float day)
{
    constexpr int start[12] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
    int m = 0;
    for (int i = 0; i < 12; ++i)
        if (day >= float(start[i]))
            m = i;
    return m;
}

} // namespace

bool iceSeason(float day) { return day >= 320.0f || day < 100.0f; }

float IceHere::cover() const
{
    if (thickness > kSolid)
        return 1.0f;
    return std::clamp(brash, 0.0f, 1.0f) * 0.85f;
}

float IceHere::capacity() const
{
    if (thickness <= kSolid)
        return 0.0f;
    const float a = 8.0f * (1.0f - 0.5f * white) * (fresh ? 1.0f : 0.55f) * (1.0f - 0.85f * rot);
    const float cm = thickness * 100.0f;
    return a * cm * cm;
}

float IceHere::top(float stillLevel) const
{
    if (thickness <= kSolid)
        return stillLevel;
    const float freeboard = std::max(thickness * (1.0f - kRhoIce / kRhoWater) - snow * kRhoSnow / kRhoWater, 0.006f);
    return stillLevel + freeboard + snow + shelf;
}

float LakeIce::sunOnWater(float day)
{
    // Daily mean sunshine absorbed by open water at 42 N (albedo ~0.07), cloud
    // averaged: ~55 W/m2 at the solstice in December, ~250 in June.
    return 152.0f - 97.0f * std::cos(2.0f * 3.14159265f * (day + 10.0f) / 365.0f);
}

void LakeIce::physics(CellState& c, float dt, float air, float wind, float snowRate, float sun)
{
    const float H = 8.0f + 3.2f * wind; // sensible + latent + long-wave, linearised
    const float agit = c.open * std::clamp(wind / 8.0f, 0.0f, 2.0f);
    if (c.h > kSolid) {
        // --- A sheet of ice ---
        // Snow lands on it (part of it blows off open ice), and the wind scours it in streaks.
        const float fall = snowRate / 3600.0f / kRhoSnow * dt;
        c.snow += fall * (1.0f - 0.5f * c.open * smooth(4.0f, 12.0f, wind));
        if (wind > 5.0f)
            c.snow = std::max(c.snow - dt * 1.5e-8f * (wind - 5.0f) * (0.3f + c.open), 0.0f); // ~3 mm a day in a breeze
        float dh = 0.0f;
        if (air < c.tf) {
            // Stefan: heat conducted up through the ice and its snow blanket to the cold air.
            const float q = (c.tf - air) / (c.h / kIceK + c.snow / kSnowK + 1.0f / H);
            dh = (q - c.basal) * dt / (kRhoIce * kLatent);
            if (air < c.tf - 3.0f)
                c.rot = std::max(c.rot - dt / (7.0f * kDay), 0.0f); // a hard freeze firms it up again
        } else {
            // A thaw: warm air and the sun melt the snow first, then the ice from the top.
            const float albedoAbs = c.snow > 0.01f ? 0.15f : glm::mix(0.5f, 0.65f, c.rot);
            float q = H * (air - c.tf) + sun * albedoAbs / 0.93f;
            const float snowMelt = std::min(c.snow, q * dt / (kRhoSnow * kLatent));
            c.snow -= snowMelt;
            q -= snowMelt * kRhoSnow * kLatent / std::max(dt, 1e-3f);
            dh = -(std::max(q, 0.0f) + c.basal) * dt / (kRhoIce * kLatent);
            c.shelf = std::max(c.shelf - std::max(q, 0.0f) * dt / (kRhoIce * kLatent) * 0.5f, 0.0f);
            // Melt water runs down the crystals' boundaries: the ice candles and goes weak
            // (about 10 cm of melting rots it through; a long mild spell softens it too).
            c.rot = std::min(c.rot - dh / 0.1f + (air > c.tf + 2.0f ? dt / (20.0f * kDay) : 0.0f), 1.0f);
        }
        if (dh > 0.0f)
            c.white = c.white * c.h / (c.h + dh); // new ice grows clear underneath
        c.h += dh;
        // Snow heavier than the ice can float floods it: the slush freezes into white snow ice.
        const float reserve = c.h * (kRhoWater - kRhoIce);
        const float load = c.snow * kRhoSnow;
        if (load > reserve && air < c.tf) {
            const float excess = (load - reserve) / kRhoSnow;
            const float gain = excess * 0.55f;
            c.white = (c.white * c.h + gain) / (c.h + gain);
            c.h += gain;
            c.snow -= excess;
        }
        // Waves at an exposed edge break thin ice up into pancakes and brash.
        if (c.fast == false && agit > 0.6f && c.h < 0.035f * agit) {
            c.brash += c.h;
            c.h = 0.0f;
        }
        if (c.h <= kSolid) {
            // Gone: what's left floats off as brash, the snow sinks.
            c.brash += std::max(c.h, 0.0f);
            c.h = 0.0f;
            c.snow = 0.0f;
            c.white = 0.0f;
            c.rot = 0.0f;
            c.tw = c.tf;
        }
        return;
    }

    // --- Open water (perhaps with loose pancakes on it) ---
    // Above 4 C the cooled water sinks and the whole depth has to cool; fresh
    // water below 4 C floats on the denser 4 C water, so only a thin top
    // layer cools, as deep as the wind stirs it.
    float depth = c.depth;
    if (c.fresh && c.tw <= 4.0f)
        depth = std::min(c.depth, 1.5f + 18.0f * agit);
    const float cover = std::clamp(c.brash / 0.15f, 0.0f, 1.0f);
    const float Q = H * (c.tw - air) * (1.0f - 0.5f * cover) - sun * (1.0f - 0.6f * cover);
    c.tw -= Q * dt / (kWaterHeat * depth);
    if (c.tw < c.tf) {
        // At the freezing point: the heat still going out makes ice.
        const float made = (c.tf - c.tw) * kWaterHeat * depth / (kRhoIce * kLatent);
        c.tw = c.tf;
        // Calm water skins over (out from the fast ice when it's moderate);
        // stirred water makes frazil that clumps into pancakes.
        if (c.fresh ? (agit < 0.3f || (c.fast && agit < 0.9f)) : agit < 0.15f) {
            c.h += made;
            c.white = 0.0f;
        } else {
            c.brash += made;
        }
    } else if (c.brash > 0.0f && c.tw > c.tf + 0.02f) {
        // Loose ice melts in water above freezing, drawing the heat back out of it.
        const float m = std::min(c.brash, (c.tw - c.tf) * kWaterHeat * depth / (kRhoIce * kLatent) * std::min(1.0f, dt / 7200.0f));
        c.brash -= m;
        c.tw -= m * kRhoIce * kLatent / (kWaterHeat * depth);
    }
    // When the wind drops, packed pancakes freeze together into a rough white sheet.
    if (c.brash > 0.06f && agit < 0.25f + (c.fast ? 0.4f : 0.0f) && air < c.tf) {
        c.h = std::min(c.brash * 0.85f, 0.35f);
        c.brash = 0.0f;
        c.white = 1.0f;
    }
    // Pancakes piled deeper than that raft and ride up: rubble along the shore, or lost under the pack.
    if (c.brash > 0.6f) {
        if (c.shore)
            c.shelf = std::min(c.shelf + (c.brash - 0.6f) * 0.5f, 3.0f);
        c.brash = 0.6f;
    }
    // Spray off the waves freezes onto an exposed shore: shelf ice.
    if (c.shore && air < -3.0f && agit > 0.5f && c.tw <= c.tf + 1.5f)
        c.shelf = std::min(c.shelf + dt * 1.4e-7f * (-air - 3.0f) * agit, 3.0f);
    else if (air > 1.0f)
        c.shelf = std::max(c.shelf - dt * 2e-7f * (air - 1.0f), 0.0f);
}

// The grid is laid out the first time it's needed (a cold day, a winter start):
// summer games and the many checks that never see ice don't pay for it.
LakeIce::LakeIce(IceGeography geo, uint64_t seed) : m_geo(std::move(geo)), m_seed(seed) {}

void LakeIce::ensureBuilt()
{
    if (m_n == 0)
        build();
}

int LakeIce::index(glm::vec2 p) const
{
    const int ix = int(std::floor((p.x - m_geo.origin.x) / kCell));
    const int iz = int(std::floor((p.y - m_geo.origin.y) / kCell));
    if (ix < 0 || iz < 0 || ix >= m_n || iz >= m_n)
        return -1;
    return iz * m_n + ix;
}

void LakeIce::build()
{
    m_slice = -1;
    m_n = int(std::ceil(m_geo.size / kCell));
    m_cells.assign(size_t(m_n) * size_t(m_n), Cell{});
    for (int z = 0; z < m_n; ++z)
        for (int x = 0; x < m_n; ++x) {
            const glm::vec2 p = m_geo.origin + (glm::vec2(float(x), float(z)) + 0.5f) * kCell;
            Cell& c = m_cells[size_t(z * m_n + x)];
            const float shore = m_geo.shoreDistance ? m_geo.shoreDistance(p) : 100.0f;
            if (m_geo.inRiver && m_geo.inRiver(p)) {
                c.kind = River;
                c.depth = 3.0f;   // stirred top to bottom by the current
                c.basal = 14.0f;  // the current keeps bringing heat to the ice
            } else if (shore < 0.0f) {
                c.kind = (m_geo.inLake && m_geo.inLake(p)) ? Lake : Sea;
                // (the thermal depth is set below, once the openness is known)
                c.depth = m_geo.floor ? std::clamp(m_geo.stillLevel - m_geo.floor(p), 0.6f, 64.0f) : 10.0f;
                c.basal = c.kind == Lake ? 2.0f : 22.0f; // the sea: tides and the ocean's heat
            } else {
                c.kind = Land;
            }
            c.tw = 10.0f;
        }
    for (int z = 0; z < m_n; ++z)
        for (int x = 0; x < m_n; ++x) {
            Cell& c = m_cells[size_t(z * m_n + x)];
            if (c.kind == Land || c.kind == River)
                continue;
            for (const glm::ivec2 d : {glm::ivec2(1, 0), glm::ivec2(-1, 0), glm::ivec2(0, 1), glm::ivec2(0, -1)}) {
                const int nx = x + d.x, nz = z + d.y;
                if (nx >= 0 && nz >= 0 && nx < m_n && nz < m_n && m_cells[size_t(nz * m_n + nx)].kind == Land)
                    c.shore = true;
            }
        }
    // How sheltered each bit of water is: the open water round about, out to
    // 2.4 km (48 km of the real lake) in 16 directions.
    m_on = int(std::ceil(m_geo.size / kOpenCell));
    m_open.assign(size_t(m_on) * size_t(m_on), 0.0f);
    for (int z = 0; z < m_on; ++z)
        for (int x = 0; x < m_on; ++x) {
            const glm::vec2 p = m_geo.origin + (glm::vec2(float(x), float(z)) + 0.5f) * kOpenCell;
            if (!m_geo.shoreDistance || m_geo.shoreDistance(p) >= 0.0f)
                continue;
            float sum = 0.0f;
            for (int a = 0; a < 16; ++a) {
                const float ang = float(a) * (6.2831853f / 16.0f);
                const glm::vec2 dir(std::cos(ang), std::sin(ang));
                float dist = 0.0f;
                for (int i = 1; i <= 40; ++i) {
                    const glm::vec2 q = p + dir * (60.0f * float(i));
                    if (q.x < m_geo.origin.x || q.y < m_geo.origin.y || q.x > m_geo.origin.x + m_geo.size ||
                        q.y > m_geo.origin.y + m_geo.size) {
                        dist = 2400.0f; // the open ocean past the map
                        break;
                    }
                    if (m_geo.shoreDistance(q) >= 0.0f)
                        break;
                    dist += 60.0f;
                }
                sum += dist / 2400.0f;
            }
            m_open[size_t(z * m_on + x)] = sum / 16.0f;
        }
    m_tn = int(std::ceil(m_geo.size / kTile));
    m_tileStamp.assign(size_t(m_tn) * size_t(m_tn), m_version);
    m_tileChange.assign(m_tileStamp.size(), 0.0f);
    m_waterCells.clear();
    for (int z = 0; z < m_n; ++z)
        for (int x = 0; x < m_n; ++x) {
            Cell& c = m_cells[size_t(z * m_n + x)];
            if (c.kind != Land)
                m_waterCells.push_back(z * m_n + x);
            if (c.kind != Lake && c.kind != Sea)
                continue;
            const glm::vec2 p = m_geo.origin + (glm::vec2(float(x), float(z)) + 0.5f) * kCell;
            c.open = openness(p);
            // The island stands in for a coast about 20x bigger: offshore in open
            // water, the depth a cell has to cool is far more than the map's floor
            // shows. Sheltered basins (between the isles, in coves) act shallow.
            const float shore = m_geo.shoreDistance(p);
            const float offshore = smooth(60.0f, 600.0f, -shore) * smooth(0.12f, 0.55f, c.open);
            c.depth *= (1.0f + 4.0f * offshore) * (0.7f + 0.6f * valueNoise(p / 260.0f, 0xDE97u));
            if (c.kind == Sea)
                c.depth = std::max(c.depth, 8.0f); // stirred by the tide
        }
    buildRivers();
    ++m_version;
}

// ---- Spring S9: the rivers' break-up -----------------------------------------------

void LakeIce::buildRivers()
{
    // Which way each river cell runs: down the shortest way through the
    // channel to the lake or the sea (a breadth-first walk from the mouths).
    m_riverCells.clear();
    std::vector<int> dist(m_cells.size(), -1);
    std::vector<int> queue;
    const glm::ivec2 n8[8] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {-1, 1}, {1, -1}, {-1, -1}};
    for (int z = 0; z < m_n; ++z)
        for (int x = 0; x < m_n; ++x) {
            const int i = z * m_n + x;
            if (m_cells[size_t(i)].kind != River)
                continue;
            for (const glm::ivec2 d : n8) {
                const int nx = x + d.x, nz = z + d.y;
                if (nx < 0 || nz < 0 || nx >= m_n || nz >= m_n)
                    continue;
                const int j = nz * m_n + nx;
                const uint8_t k = m_cells[size_t(j)].kind;
                if (k == Lake || k == Sea) {
                    if (dist[size_t(i)] < 0) {
                        dist[size_t(i)] = 0;
                        queue.push_back(i);
                    }
                    m_cells[size_t(i)].down = j; // the mouth
                }
            }
        }
    for (size_t q = 0; q < queue.size(); ++q) {
        const int i = queue[q];
        m_riverCells.push_back(i);
        const int x = i % m_n, z = i / m_n;
        for (const glm::ivec2 d : n8) {
            const int nx = x + d.x, nz = z + d.y;
            if (nx < 0 || nz < 0 || nx >= m_n || nz >= m_n)
                continue;
            const int j = nz * m_n + nx;
            if (m_cells[size_t(j)].kind != River || dist[size_t(j)] >= 0)
                continue;
            dist[size_t(j)] = dist[size_t(i)] + 1;
            m_cells[size_t(j)].down = i;
            queue.push_back(j);
        }
    }
    // Channels that never reach open water (a pond-like stretch): no way down.
}

void LakeIce::stepRivers(float dtw)
{
    if (m_riverCells.empty())
        return;
    // The current: a slow winter river (~0.35 m/s) quickening to ~2 m/s in a
    // big freshet.
    m_flow = std::clamp(0.35f + 0.06f * m_freshet, 0.35f, 2.2f);
    constexpr float kJamPile = 1.2f; // m: floes heaped past this stop what comes behind
    constexpr float kMaxPile = 4.5f;
    // 1) Break-up: the sheet goes where it is weaker than what drives it (the
    //    rising water lifting it off its banks, and the floes ramming it).
    std::vector<float> ram(m_cells.size(), 0.0f);
    for (const int i : m_riverCells) {
        const Cell& c = m_cells[size_t(i)];
        if (c.down >= 0 && c.brash > 0.02f)
            ram[size_t(c.down)] = std::max(ram[size_t(c.down)], c.brash);
    }
    bool broke = false;
    for (const int i : m_riverCells) {
        Cell& c = m_cells[size_t(i)];
        if (c.h <= kSolid)
            continue;
        const float strength = c.h * (1.0f - 0.8f * c.rot);
        const float lift = 0.004f * m_freshet;                                  // 20 mm: ~8 cm of sound ice
        const float push = ram[size_t(i)] > 0.02f ? 0.08f * std::min(ram[size_t(i)], 2.0f) * m_flow : 0.0f; // the run (and a jam's weight) behind it
        if (strength < lift + push) {
            c.brash += c.h;
            c.h = 0.0f;
            c.snow = 0.0f;
            c.shelf = 0.0f;
            c.tw = 0.0f;
            broke = true;
            const int x = i % m_n, z = i / m_n;
            const glm::vec2 p = m_geo.origin + (glm::vec2(float(x), float(z)) + 0.5f) * kCell;
            const int tile = std::min(int((p.y - m_geo.origin.y) / kTile), m_tn - 1) * m_tn + std::min(int((p.x - m_geo.origin.x) / kTile), m_tn - 1);
            m_tileChange[size_t(tile)] += 1.0f;
        }
    }
    // 2) The run: floes go downstream with the current, unless what's below
    //    stops them (sheet ice, or a pile already); then they heap up (a jam).
    const float frac = std::min(1.0f, m_flow * dtw / kCell);
    std::vector<float> in(m_cells.size(), 0.0f);
    for (const int i : m_riverCells) {
        Cell& c = m_cells[size_t(i)];
        c.jam = false;
        if (c.brash <= 0.01f || c.down < 0)
            continue;
        const Cell& d = m_cells[size_t(c.down)];
        const bool blocked = d.h > kSolid || (d.kind == River && d.brash + in[size_t(c.down)] > kJamPile);
        if (blocked) {
            c.jam = c.brash > 0.3f;
            // Over the pile's limit the ice rafts and shoves up the banks (it stays).
            c.brash = std::min(c.brash, kMaxPile);
            continue;
        }
        // Floes thin enough to move go; a heap first slumps forward down to ~a layer.
        const float go = c.brash > kJamPile ? (c.brash - 0.3f) * frac : c.brash * frac;
        c.brash -= go;
        in[size_t(c.down)] += go;
    }
    for (size_t i = 0; i < m_cells.size(); ++i)
        if (in[i] > 0.0f)
            m_cells[i].brash += in[i];
    findJams();
    // What's drawn of the heaps (and the collision) rebuilds where they changed.
    m_riverWas.resize(m_riverCells.size(), 0.0f);
    for (size_t k = 0; k < m_riverCells.size(); ++k) {
        const int i = m_riverCells[k];
        const Cell& c = m_cells[size_t(i)];
        const float now = c.jam ? c.brash : 0.0f;
        if (std::abs(now - m_riverWas[k]) <= 0.08f)
            continue;
        m_riverWas[k] = now;
        const int x = i % m_n, z = i / m_n;
        const glm::vec2 p = m_geo.origin + (glm::vec2(float(x), float(z)) + 0.5f) * kCell;
        const int tile = std::min(int((p.y - m_geo.origin.y) / kTile), m_tn - 1) * m_tn + std::min(int((p.x - m_geo.origin.x) / kTile), m_tn - 1);
        m_tileChange[size_t(tile)] += 0.05f;
        broke = true;
    }
    if (broke)
        m_changed += 0.05f;
}

void LakeIce::findJams()
{
    // Where the jam stands: its toe (a jammed cell whose downstream isn't).
    m_jams.clear();
    for (const int i : m_riverCells) {
        const Cell& c = m_cells[size_t(i)];
        if (!c.jam || (c.down >= 0 && m_cells[size_t(c.down)].jam))
            continue;
        Jam j;
        const int x = i % m_n, z = i / m_n;
        j.pos = m_geo.origin + (glm::vec2(float(x), float(z)) + 0.5f) * kCell;
        j.pile = c.brash;
        // Count the piled cells behind it.
        for (const int k : m_riverCells) {
            int at = k, steps = 0;
            while (at >= 0 && at != i && m_cells[size_t(at)].jam && steps < 64) {
                at = m_cells[size_t(at)].down;
                ++steps;
            }
            j.length += at == i && m_cells[size_t(k)].jam ? 1 : 0;
        }
        m_jams.push_back(j);
    }
}

std::vector<glm::vec2> LakeIce::breakUp(float floes)
{
    ensureBuilt();
    std::vector<glm::vec2> toes;
    holdFreshet = std::max(holdFreshet, 30.0f);
    m_freshet = std::max(m_freshet, 30.0f);
    m_flow = std::clamp(0.35f + 0.06f * m_freshet, 0.35f, 2.2f);
    // Distance up from the mouth (in cells), from the walk built with the rivers.
    // (m_riverCells runs mouth first, so each cell's downstream one is done before it.)
    std::vector<int> up(m_cells.size(), -1);
    std::vector<uint8_t> held(m_cells.size(), 0);
    for (const int i : m_riverCells) {
        const Cell& c = m_cells[size_t(i)];
        const bool mouth = !(c.down >= 0 && m_cells[size_t(c.down)].kind == River);
        up[size_t(i)] = mouth ? 0 : up[size_t(c.down)] + 1;
        held[size_t(i)] = mouth ? uint8_t(c.down >= 0 && m_cells[size_t(c.down)].h > kSolid) : held[size_t(c.down)];
    }
    for (const int i : m_riverCells) {
        Cell& c = m_cells[size_t(i)];
        c.h = 0.0f;
        c.snow = 0.0f;
        c.shelf = 0.0f;
        c.rot = 0.7f;
        c.tw = 0.0f;
        const int u = up[size_t(i)];
        // The last few hundred metres above a mouth held by lake ice: a jam.
        if (held[size_t(i)] && u < 8) {
            c.brash = 2.6f - 0.22f * float(u);
            c.jam = true;
            if (u == 0) {
                const int x = i % m_n, z = i / m_n;
                toes.push_back(m_geo.origin + (glm::vec2(float(x), float(z)) + 0.5f) * kCell);
            }
        } else {
            c.brash = floes;
            c.jam = false;
        }
    }
    findJams();
    touchAll();
    return toes;
}

void LakeIce::riverIceNear(glm::vec2 p, float radius, std::vector<RiverIce>& out) const
{
    out.clear();
    if (m_n == 0)
        return;
    const int x0 = std::max(int(std::floor((p.x - radius - m_geo.origin.x) / kCell)), 0);
    const int z0 = std::max(int(std::floor((p.y - radius - m_geo.origin.y) / kCell)), 0);
    const int x1 = std::min(int(std::floor((p.x + radius - m_geo.origin.x) / kCell)), m_n - 1);
    const int z1 = std::min(int(std::floor((p.y + radius - m_geo.origin.y) / kCell)), m_n - 1);
    for (int z = z0; z <= z1; ++z)
        for (int x = x0; x <= x1; ++x) {
            const Cell& c = m_cells[size_t(z * m_n + x)];
            if (c.kind != River || c.brash <= 0.01f || c.h > kSolid)
                continue;
            RiverIce r;
            r.centre = m_geo.origin + (glm::vec2(float(x), float(z)) + 0.5f) * kCell;
            if (glm::length(r.centre - p) > radius)
                continue;
            if (c.down >= 0) {
                const glm::vec2 q = m_geo.origin + (glm::vec2(float(c.down % m_n), float(c.down / m_n)) + 0.5f) * kCell;
                r.down = glm::normalize(q - r.centre);
            }
            r.floes = c.brash;
            r.jammed = c.jam || (c.down >= 0 && m_cells[size_t(c.down)].h > kSolid);
            r.speed = r.jammed || c.down < 0 ? 0.0f : m_flow;
            out.push_back(r);
        }
}

float LakeIce::jamRise(glm::vec2 p, glm::vec2* toe) const
{
    if (m_jams.empty())
        return 0.0f;
    // The river cell at p, or the nearest one beside it (the flooded bank).
    int at = -1;
    float best = 1e9f;
    const int cx = int(std::floor((p.x - m_geo.origin.x) / kCell)), cz = int(std::floor((p.y - m_geo.origin.y) / kCell));
    // The open lake and the sea keep their level: the jam holds the river back, not them.
    // (Nor does the shore beside them, where these 32 m cells can't tell the lake
    // from the land: only the river and the banks up its valley rise.)
    if (cx < 0 || cz < 0 || cx >= m_n || cz >= m_n)
        return 0.0f;
    if (m_cells[size_t(cz * m_n + cx)].kind != River)
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx) {
                const int x = cx + dx, z = cz + dz;
                if (x >= 0 && z >= 0 && x < m_n && z < m_n && (m_cells[size_t(z * m_n + x)].kind == Lake || m_cells[size_t(z * m_n + x)].kind == Sea))
                    return 0.0f;
            }
    for (int dz = -2; dz <= 2; ++dz)
        for (int dx = -2; dx <= 2; ++dx) {
            const int x = cx + dx, z = cz + dz;
            if (x < 0 || z < 0 || x >= m_n || z >= m_n || m_cells[size_t(z * m_n + x)].kind != River)
                continue;
            const float d = float(dx * dx + dz * dz);
            if (d < best)
                best = d, at = z * m_n + x;
        }
    if (at < 0)
        return 0.0f;
    // Walk down to the jam's toe: the water stands highest just behind it and
    // slopes back to normal over ~a dozen cells (~400 m) upstream.
    for (int steps = 0; at >= 0 && steps < 40; ++steps) {
        const Cell& c = m_cells[size_t(at)];
        const bool isToe = c.jam && !(c.down >= 0 && m_cells[size_t(c.down)].jam);
        if (isToe) {
            if (toe)
                *toe = m_geo.origin + (glm::vec2(float(at % m_n), float(at / m_n)) + 0.5f) * kCell;
            return std::min(2.5f, 0.6f * c.brash) * std::exp(-float(steps) / 12.0f);
        }
        if (c.kind != River)
            break;
        at = c.down;
    }
    return 0.0f;
}

float LakeIce::openness(glm::vec2 p) const
{
    if (m_on == 0)
        return 0.0f;
    const glm::vec2 g = (p - m_geo.origin) / kOpenCell - 0.5f;
    const glm::vec2 f0 = glm::floor(g), t = g - f0;
    auto v = [&](int x, int z) {
        x = std::clamp(x, 0, m_on - 1);
        z = std::clamp(z, 0, m_on - 1);
        return m_open[size_t(z * m_on + x)];
    };
    const int x = int(f0.x), z = int(f0.y);
    return glm::mix(glm::mix(v(x, z), v(x + 1, z), t.x), glm::mix(v(x, z + 1), v(x + 1, z + 1), t.x), t.y);
}

float LakeIce::waterTemperature(glm::vec2 p) const
{
    const int i = index(p);
    if (i >= 0 && m_cells[size_t(i)].kind != Land)
        return m_cells[size_t(i)].tw;
    float mean = 0.0f;
    for (const float a : m_air)
        mean += a;
    mean /= float(kAir * kAir);
    return m_sampled ? std::clamp(mean + 2.0f, 4.0f, 26.0f) : 18.0f;
}

bool LakeIce::water(glm::vec2 p) const
{
    const int i = index(p);
    return i >= 0 && m_cells[size_t(i)].kind != Land;
}

void LakeIce::sampleAir(const WeatherSystem& wx)
{
    m_sampled = true;
    float storage = 0.0f;
    for (int z = 0; z < kAir; ++z)
        for (int x = 0; x < kAir; ++x) {
            const glm::vec2 p = m_geo.origin + (glm::vec2(float(x), float(z)) + 0.5f) * (m_geo.size / float(kAir));
            const WeatherHere w = wx.at({p.x, 0.0f, p.y});
            const int i = z * kAir + x;
            m_air[i] = w.temperature;
            m_snowRate[i] = w.snowRate;
            m_wind[i] = {w.wind.x, w.wind.z};
            storage += wx.groundAt({p.x, 0.0f, p.y}).storage;
        }
    m_freshet = holdFreshet >= 0.0f ? holdFreshet : storage / float(kAir * kAir);
}

void LakeIce::stepCells(float dtw, const WeatherSystem& wx, float day, float cold, bool useWeather, float windIn, float snowIn)
{
    (void)wx;
    CellPass pass;
    pass.dtw = dtw;
    pass.day = day;
    pass.cold = cold;
    pass.useWeather = useWeather;
    pass.wind = windIn;
    pass.snow = snowIn;
    beginCells();
    // Each cell reads only last step's neighbours (m_prevH) and writes only itself, so the
    // cells split across threads freely. settle() runs this ~220 times over the whole sheet
    // at start-up in winter: 5.5 s on one core here, much more on vvslov's PC.
    const size_t n = m_waterCells.size();
    const size_t threads = std::clamp<size_t>(std::thread::hardware_concurrency(), 1, 8);
    if (threads < 2 || n < 4096) {
        cellRange(pass, 0, n);
    } else {
        std::vector<std::vector<float>> tiles(threads, std::vector<float>(m_tileChange.size(), 0.0f));
        std::vector<float> changed(threads, 0.0f);
        std::vector<std::thread> pool;
        for (size_t t = 1; t < threads; ++t)
            pool.emplace_back([&, t] { cellRange(pass, n * t / threads, n * (t + 1) / threads, tiles[t].data(), &changed[t]); });
        cellRange(pass, 0, n / threads, tiles[0].data(), &changed[0]);
        for (std::thread& th : pool)
            th.join();
        for (size_t t = 0; t < threads; ++t) { // (in a fixed order: the same sums every run)
            for (size_t k = 0; k < m_tileChange.size(); ++k)
                m_tileChange[k] += tiles[t][k];
            m_changed += changed[t];
        }
    }
    finishCells();
}

void LakeIce::beginCells()
{
    // Neighbours read last step's ice (-1 = land).
    m_prevH.resize(m_cells.size());
    for (size_t i = 0; i < m_cells.size(); ++i)
        m_prevH[i] = m_cells[i].kind == Land ? -1.0f : m_cells[i].h;
}

void LakeIce::cellRange(const CellPass& pass, size_t begin, size_t end, float* tileChange, float* changedOut)
{
    if (!tileChange)
        tileChange = m_tileChange.data();
    if (!changedOut)
        changedOut = &m_changed;
    const float sun = sunOnWater(pass.day);
    end = std::min(end, m_waterCells.size());
    float changed = 0.0f;
    bool flipped = false;
    for (size_t k = begin; k < end; ++k) {
            const int idx = m_waterCells[k];
            const int x = idx % m_n, z = idx / m_n;
            Cell& cell = m_cells[size_t(idx)];
            const glm::vec2 p = m_geo.origin + (glm::vec2(float(x), float(z)) + 0.5f) * kCell;
            float air, wind, snow;
            if (pass.useWeather) {
                const int ax = std::clamp(int((p.x - m_geo.origin.x) / m_geo.size * kAir), 0, kAir - 1);
                const int az = std::clamp(int((p.y - m_geo.origin.y) / m_geo.size * kAir), 0, kAir - 1);
                air = m_air[az * kAir + ax] + pass.cold;
                wind = glm::length(m_wind[az * kAir + ax]);
                snow = m_snowRate[az * kAir + ax];
            } else {
                air = pass.cold; // settle passes the whole air temperature in `cold`
                wind = pass.wind;
                snow = pass.snow;
            }
            CellState c;
            c.tw = cell.tw;
            c.h = cell.h;
            c.snow = cell.snow;
            c.white = cell.white;
            c.brash = cell.brash;
            c.rot = cell.rot;
            c.shelf = cell.shelf;
            c.depth = cell.depth;
            c.basal = cell.basal;
            c.fresh = cell.kind != Sea;
            c.tf = c.fresh ? 0.0f : -1.8f;
            c.open = cell.open;
            c.shore = cell.shore;
            // Ice grows out from the shore and from the fast ice; a sheet is only
            // open to the waves at its edge.
            bool byIce = false, edge = false;
            for (const glm::ivec2 d : {glm::ivec2(1, 0), glm::ivec2(-1, 0), glm::ivec2(0, 1), glm::ivec2(0, -1)}) {
                const int nx = x + d.x, nz = z + d.y;
                if (nx < 0 || nz < 0 || nx >= m_n || nz >= m_n)
                    continue;
                const float nh = m_prevH[size_t(nz * m_n + nx)];
                if (nh < 0.0f || nh > 0.03f)
                    byIce = true;
                if (nh >= 0.0f && nh <= kSolid)
                    edge = true;
            }
            c.fast = c.h > kSolid ? !edge : byIce;
            const float h0 = c.h;
            const bool solid0 = h0 > kSolid;
            // Long steps in pieces (the open water's cooling is explicit).
            float left = pass.dtw;
            while (left > 0.0f) {
                const float d = std::min(left, 6.0f * 3600.0f);
                physics(c, d, air, wind, snow, sun);
                left -= d;
            }
            cell.tw = c.tw;
            cell.h = c.h;
            cell.snow = c.snow;
            cell.white = c.white;
            cell.brash = c.brash;
            cell.rot = c.rot;
            cell.shelf = c.shelf;
            const float delta = std::abs(c.h - h0) + (solid0 != (c.h > kSolid) ? 1.0f : 0.0f);
            changed += delta;
            flipped = flipped || (solid0 != (c.h > kSolid));
            const int tile = std::min(int((p.y - m_geo.origin.y) / kTile), m_tn - 1) * m_tn + std::min(int((p.x - m_geo.origin.x) / kTile), m_tn - 1);
            tileChange[size_t(tile)] += delta;
        }
    (void)flipped;
    *changedOut += changed;
}

void LakeIce::finishCells()
{
    // Tiles whose ice has changed enough since they were last stamped get the new version.
    bool any = false;
    for (const float c : m_tileChange)
        any = any || c > 0.03f;
    if (any) {
        ++m_version;
        for (size_t t = 0; t < m_tileChange.size(); ++t)
            if (m_tileChange[t] > 0.03f) {
                m_tileStamp[t] = m_version;
                m_tileChange[t] = 0.0f;
            }
        m_changed = 0.0f;
    }
}

void LakeIce::drift(float dtw, glm::vec2 wind)
{
    // Loose ice moves at ~3% of the wind (and a little to its right), piling
    // up against the shore and the fast ice it can't get past.
    const float speed = glm::length(wind);
    if (speed < 0.5f)
        return;
    const glm::vec2 dir = wind / speed;
    const glm::vec2 v = (dir + glm::vec2(-dir.y, dir.x) * 0.35f) * (0.03f * speed);
    const glm::vec2 move = v * dtw / kCell; // in cells
    if (glm::length(move) < 1e-3f)
        return;
    std::vector<float> out(m_cells.size(), 0.0f);
    for (int z = 0; z < m_n; ++z)
        for (int x = 0; x < m_n; ++x) {
            const Cell& c = m_cells[size_t(z * m_n + x)];
            if (c.kind == Land || c.kind == River || c.brash <= 0.0f)
                continue;
            // Several cells' worth of travel: walk it a cell at a time until something stops it.
            glm::vec2 at = glm::vec2(float(x), float(z));
            glm::vec2 left = move;
            while (glm::length(left) > 1e-4f) {
                const glm::vec2 step = glm::length(left) > 1.0f ? left / glm::length(left) : left;
                const glm::vec2 next = at + step;
                const int nx = int(std::floor(next.x + 0.5f)), nz = int(std::floor(next.y + 0.5f));
                if (nx < 0 || nz < 0 || nx >= m_n || nz >= m_n)
                    break;
                const Cell& n = m_cells[size_t(nz * m_n + nx)];
                if (n.kind == Land || n.h > kSolid)
                    break;
                at = next;
                left -= step;
            }
            // Spread over the four cells round where it ended up (only onto open water).
            const glm::vec2 f0 = glm::floor(at), t = at - f0;
            const float w[4] = {(1 - t.x) * (1 - t.y), t.x * (1 - t.y), (1 - t.x) * t.y, t.x * t.y};
            const int cx[4] = {int(f0.x), int(f0.x) + 1, int(f0.x), int(f0.x) + 1};
            const int cz[4] = {int(f0.y), int(f0.y), int(f0.y) + 1, int(f0.y) + 1};
            float kept = 0.0f;
            for (int k = 0; k < 4; ++k) {
                const bool ok = cx[k] >= 0 && cz[k] >= 0 && cx[k] < m_n && cz[k] < m_n &&
                                m_cells[size_t(cz[k] * m_n + cx[k])].kind != Land && m_cells[size_t(cz[k] * m_n + cx[k])].h <= kSolid;
                if (ok)
                    out[size_t(cz[k] * m_n + cx[k])] += c.brash * w[k];
                else
                    kept += w[k];
            }
            out[size_t(z * m_n + x)] += c.brash * kept; // up against something: it stays and piles
        }
    for (size_t i = 0; i < m_cells.size(); ++i)
        if (m_cells[i].kind != Land && m_cells[i].kind != River)
            m_cells[i].brash = out[i];
}

void LakeIce::step(float dt, const WeatherSystem& wx)
{
    m_timer += dt;
    if (!wx.frozen)
        m_pending += dt * wx.timeScale;
    // The holes freeze over (and the ice fisherman's stay open while in use).
    for (Hole& h : m_holes)
        h.age += wx.frozen ? 0.0f : dt * wx.timeScale;
    // A pass under way: the next slice of the sheet this frame, the rest after the last one.
    if (m_slice >= 0) {
        const size_t n = m_waterCells.size();
        cellRange(m_pass, n * size_t(m_slice) / kSlices, n * size_t(m_slice + 1) / kSlices);
        if (++m_slice >= kSlices) {
            m_slice = -1;
            finishCells();
            finishStep(m_pass.dtw);
        }
        return;
    }
    if (m_timer < 2.0f)
        return;
    m_timer = 0.0f;
    if (m_pending <= 0.0f)
        return;
    const float dtw = m_pending;
    m_pending = 0.0f;
    sampleAir(wx);
    if (m_n == 0) {
        // Nothing to do until the water could start to cool toward freezing.
        float coldest = 1e9f;
        for (const float a : m_air)
            coldest = std::min(coldest, a);
        if (coldest > 6.0f)
            return;
        build();
        for (Cell& c : m_cells)
            c.tw = std::max(coldest + 4.0f, c.kind == Sea ? -1.8f : 0.0f); // roughly where the season has it
    }
    m_pass = CellPass{};
    m_pass.dtw = dtw;
    m_pass.day = wx.dayOfYear();
    beginCells();
    const size_t n = m_waterCells.size();
    cellRange(m_pass, 0, n / kSlices);
    m_slice = 1;
}

void LakeIce::finishStep(float dtw)
{
    stepRivers(dtw);
    glm::vec2 wind(0.0f);
    for (const glm::vec2& w : m_wind)
        wind += w;
    drift(dtw, wind / float(kAir * kAir));
    // New ice over the holes: Stefan from nothing, no snow on it yet.
    bool changed = false;
    for (Hole& h : m_holes) {
        const int ax = std::clamp(int((h.pos.x - m_geo.origin.x) / m_geo.size * kAir), 0, kAir - 1);
        const int az = std::clamp(int((h.pos.y - m_geo.origin.y) / m_geo.size * kAir), 0, kAir - 1);
        const float air = m_air[az * kAir + ax];
        const float H = 8.0f + 3.2f * glm::length(m_wind[az * kAir + ax]);
        const float before = h.ice;
        if (air < 0.0f)
            h.ice += (-air) / (h.ice / kIceK + 1.0f / H) * dtw / (kRhoIce * kLatent);
        else
            h.ice = std::max(h.ice - H * air * dtw / (kRhoIce * kLatent), 0.0f);
        if ((before > kSolid) != (h.ice > kSolid))
            changed = true;
    }
    const size_t n = m_holes.size();
    m_holes.erase(std::remove_if(m_holes.begin(), m_holes.end(),
                                 [&](const Hole& h) {
                                     const int i = index(h.pos);
                                     const float field = i >= 0 ? m_cells[size_t(i)].h : 0.0f;
                                     return field <= kSolid || h.ice >= field * 0.9f;
                                 }),
                  m_holes.end());
    if (changed || n != m_holes.size()) {
        ++m_version;
        for (const Hole& h : m_holes)
            touchAround(h.pos, h.radius + 2.0f);
        if (n != m_holes.size())
            touchAll(); // (which hole went isn't kept: rare enough to redo everything)
    }
    // The anglers come and go with the ice (not every small change: every few versions).
    if (m_version - m_campsVersion > 6)
        placeCamps();
}

void LakeIce::settle(const WeatherSystem& wx, float cold)
{
    // A season from 1 September, a day at a time, on the normals with the
    // usual run of cold snaps and thaws (a slow random wander, ~4.5 C).
    m_slice = -1; // (a pass under way is overtaken by the whole season)
    const float today = wx.dayOfYear();
    const float start = 243.0f;
    float end = today;
    if (end < start)
        end += 365.0f;
    ensureBuilt();
    for (Cell& c : m_cells) {
        const int down = c.down;
        c = Cell{c.tw, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, c.depth, c.basal, c.open, c.kind, c.shore};
        c.down = down;
        c.tw = 19.0f; // the lake at the end of summer
    }
    m_holes.clear();
    uint64_t rng = m_seed * 0x9E3779B97F4A7C15ULL + 0x1CEULL;
    auto unit = [&]() {
        rng = rng * 6364136223846793005ULL + 1442695040888963407ULL;
        return float(uint32_t(rng >> 40) & 0xffffffu) / 16777216.0f;
    };
    float anomaly = 0.0f;
    float windAnom = 0.0f;
    for (float day = start; day < end; day += 1.0f) {
        const float d = std::fmod(day, 365.0f);
        anomaly = anomaly * 0.75f + (unit() - 0.5f) * 2.0f * 4.5f * 0.66f;
        windAnom = windAnom * 0.5f + (unit() - 0.5f) * 6.0f;
        const float last = end - day; // the last few days lean toward today's own weather
        const float todayAnom = wx.anomaly();
        const float a = last < 4.0f ? glm::mix(todayAnom, anomaly, last / 4.0f) : anomaly;
        const float air = WeatherSystem::normalTemperature(d) + a + cold;
        const float wind = std::clamp(5.0f + windAnom, 1.0f, 14.0f);
        const float snow = air < 1.0f ? kSnowWaterPerDay[monthOf(d)] / 24.0f * (1.0f + std::max(-a, 0.0f) * 0.15f) : 0.0f;
        // Two half-days: the night's frost and the day's sun.
        for (int half = 0; half < 2; ++half) {
            const float swing = half == 0 ? -3.0f : 3.0f;
            stepCells(kDay * 0.5f, wx, d, air + swing, false, wind, snow);
            if ((int(day) & 3) == 0 && half == 1) {
                // Now and then a windy spell pushes the pancakes about.
                const float ang = unit() * 6.2831853f;
                drift(kDay * 0.25f, glm::vec2(std::cos(ang), std::sin(ang)) * wind);
            }
        }
    }
    // The snow on the ice matches the snow lying on land nearby (the weather's
    // own settled cover): less on open ice, where the wind takes it.
    for (const int idx : m_waterCells) {
        Cell& c = m_cells[size_t(idx)];
        if (c.h <= kSolid)
            continue;
        const glm::vec2 p = m_geo.origin + (glm::vec2(float(idx % m_n), float(idx / m_n)) + 0.5f) * kCell;
        const float onLand = wx.groundAt({p.x, 0.0f, p.y}).snowDepth;
        c.snow = std::max(c.snow, onLand * (0.75f - 0.5f * c.open));
        const float reserve = c.h * (kRhoWater - kRhoIce) / kRhoSnow; // the snow it floats without flooding
        if (c.snow > reserve) {
            const float gain = (c.snow - reserve) * 0.55f;
            c.white = (c.white * c.h + gain) / (c.h + gain);
            c.h += gain;
            c.snow = reserve;
        }
    }
    m_changed = 0.0f;
    touchAll();
    placeCamps();
}

void LakeIce::force(float metres)
{
    ensureBuilt();
    for (int z = 0; z < m_n; ++z)
        for (int x = 0; x < m_n; ++x) {
            Cell& c = m_cells[size_t(z * m_n + x)];
            if (c.kind == Land)
                continue;
            const float tf = c.kind == Sea ? -1.8f : 0.0f;
            float h = 0.0f;
            if (metres > 0.0f) {
                const float open = c.open;
                const float keep = 1.0f - smooth(0.25f, 0.6f, open);
                h = metres * keep * (c.kind == Sea ? 0.3f : c.kind == River ? 0.6f : 1.0f);
            }
            c.h = h > kSolid ? h : 0.0f;
            c.brash = metres > 0.0f && c.h <= kSolid && c.open < 0.75f && c.kind == Lake ? 0.04f : 0.0f;
            c.snow = c.h > 0.0f ? std::min(0.04f, c.h * 0.3f) : 0.0f;
            c.white = c.h > 0.0f ? 0.25f : 0.0f;
            c.rot = 0.0f;
            c.tw = metres > 0.0f ? tf : 4.0f;
            c.shelf = metres > 0.0f && c.shore && c.open > 0.3f ? std::min(metres * 4.0f, 1.6f) : 0.0f;
        }
    m_holes.clear();
    touchAll();
    placeCamps();
}

float LakeIce::cellThickness(int ix, int iz) const
{
    ix = std::clamp(ix, 0, m_n - 1);
    iz = std::clamp(iz, 0, m_n - 1);
    const Cell& c = m_cells[size_t(iz * m_n + ix)];
    if (c.kind != Land)
        return c.h;
    // Land: the ice runs on up to the shore (and under the beach, hidden).
    float best = 0.0f;
    for (const glm::ivec2 d : {glm::ivec2(1, 0), glm::ivec2(-1, 0), glm::ivec2(0, 1), glm::ivec2(0, -1)}) {
        const int nx = std::clamp(ix + d.x, 0, m_n - 1), nz = std::clamp(iz + d.y, 0, m_n - 1);
        const Cell& n = m_cells[size_t(nz * m_n + nx)];
        if (n.kind != Land)
            best = std::max(best, n.h);
    }
    return best;
}

float LakeIce::thicknessAt(glm::vec2 p) const
{
    if (m_n == 0)
        return 0.0f;
    const glm::vec2 g = (p - m_geo.origin) / kCell - 0.5f;
    const glm::vec2 f0 = glm::floor(g), t = g - f0;
    const int x = int(f0.x), z = int(f0.y);
    const float a = cellThickness(x, z), b = cellThickness(x + 1, z);
    const float c = cellThickness(x, z + 1), d = cellThickness(x + 1, z + 1);
    if (a <= 0.0f && b <= 0.0f && c <= 0.0f && d <= 0.0f)
        return 0.0f;
    float h = glm::mix(glm::mix(a, b, t.x), glm::mix(c, d, t.x), t.y);
    // A ragged edge with thin patches, not the grid's straight lines.
    h *= 0.45f + 1.1f * edgeNoise(p);
    for (const Hole& hole : m_holes) {
        const glm::vec2 d2 = p - hole.pos;
        const float r2 = glm::dot(d2, d2);
        if (r2 < hole.radius * hole.radius) {
            // A jagged rim: the break isn't a circle.
            const float ang = std::atan2(d2.y, d2.x);
            const float rim = hole.radius * (hole.fishing ? 1.0f : 0.8f + 0.35f * valueNoise(glm::vec2(ang * 2.2f, hole.pos.x * 0.1f), 0x401Eu));
            if (r2 < rim * rim)
                h = std::min(h, hole.ice);
        }
    }
    return h > kSolid ? h : 0.0f;
}

IceHere LakeIce::at(glm::vec2 p) const
{
    IceHere r;
    const int i = index(p);
    if (i < 0)
        return r;
    r.thickness = thicknessAt(p);
    // The look and the snow blend smoothly between the water cells round about
    // (land cells don't count: ice reaching up the shore takes the water's).
    const glm::vec2 g = (p - m_geo.origin) / kCell - 0.5f;
    const glm::vec2 f0 = glm::floor(g), t = g - f0;
    float wsum = 0.0f, snow = 0.0f, white = 0.0f, rot = 0.0f, shelf = 0.0f, brash = 0.0f, tw = 0.0f;
    for (int k = 0; k < 4; ++k) {
        const int cx = std::clamp(int(f0.x) + (k & 1), 0, m_n - 1), cz = std::clamp(int(f0.y) + (k >> 1), 0, m_n - 1);
        const Cell& c = m_cells[size_t(cz * m_n + cx)];
        if (c.kind == Land)
            continue;
        const float w = ((k & 1) ? t.x : 1.0f - t.x) * ((k >> 1) ? t.y : 1.0f - t.y) + 1e-4f;
        wsum += w;
        snow += w * (c.h > kSolid ? c.snow : 0.0f);
        white += w * c.white;
        rot += w * c.rot;
        shelf += w * c.shelf;
        brash += w * c.brash;
        tw += w * c.tw;
    }
    const Cell& own = m_cells[size_t(i)];
    if (wsum > 0.0f) {
        r.snow = r.thickness > 0.0f ? snow / wsum : 0.0f;
        r.white = white / wsum;
        r.rot = rot / wsum;
        r.shelf = shelf / wsum;
        r.brash = std::clamp(brash / wsum / 0.15f, 0.0f, 1.0f);
        r.water = tw / wsum;
    }
    r.fresh = own.kind != Sea;
    r.river = own.kind == River;
    r.pile = own.brash;
    r.jammed = own.jam;
    return r;
}

bool LakeIce::anyIn(glm::vec2 lo, glm::vec2 hi) const
{
    if (m_n == 0)
        return false;
    const int x0 = std::max(int(std::floor((lo.x - m_geo.origin.x) / kCell)) - 1, 0);
    const int z0 = std::max(int(std::floor((lo.y - m_geo.origin.y) / kCell)) - 1, 0);
    const int x1 = std::min(int(std::floor((hi.x - m_geo.origin.x) / kCell)) + 1, m_n - 1);
    const int z1 = std::min(int(std::floor((hi.y - m_geo.origin.y) / kCell)) + 1, m_n - 1);
    for (int z = z0; z <= z1; ++z)
        for (int x = x0; x <= x1; ++x) {
            const Cell& c = m_cells[size_t(z * m_n + x)];
            if (c.kind != Land && (c.h > kSolid || c.brash > 0.01f || c.shelf > 0.02f))
                return true;
        }
    return false;
}

float LakeIce::topAt(glm::vec2 p) const
{
    IceHere h = at(p);
    return h.top(m_geo.stillLevel);
}

float LakeIce::coverAt(glm::vec2 p) const
{
    const int i = index(p);
    if (i < 0)
        return 0.0f;
    const Cell& c = m_cells[size_t(i)];
    if (c.h > kSolid)
        return 1.0f;
    return std::clamp(c.brash / 0.15f, 0.0f, 1.0f) * 0.85f;
}

LakeIce::Load LakeIce::bear(uint32_t id, glm::vec2 p, float kg, float radius, float dt)
{
    Load l;
    IceHere here = at(p);
    if (!here.solid())
        return l;
    // A load spread wider than the ice is thick bends a bigger plate: a little more it can hold.
    const float spread = 1.0f + 0.15f * std::clamp(radius / std::max(here.thickness * 10.0f, 0.1f), 0.0f, 3.0f);
    const float cap = here.capacity() * spread;
    l.stress = kg / std::max(cap, 1e-3f);
    // Creep: a load over half what it holds sags the ice and breaks it in time.
    Creep* cr = nullptr;
    for (Creep& c : m_creep)
        if (c.id == id)
            cr = &c;
    if (!cr) {
        m_creep.push_back({id, 0.0f, 0.0f});
        cr = &m_creep.back();
    }
    cr->seen = 0.0f;
    if (l.stress > 0.5f)
        cr->strain += dt * (l.stress - 0.5f) / 0.5f / 600.0f;
    else
        cr->strain = std::max(cr->strain - dt / 300.0f, 0.0f);
    for (Creep& c : m_creep)
        if (c.id != id)
            c.seen += dt;
    m_creep.erase(std::remove_if(m_creep.begin(), m_creep.end(), [](const Creep& c) { return c.seen > 5.0f; }), m_creep.end());
    l.cracking = l.stress > 0.6f;
    l.breaks = l.stress > 1.0f || (cr->strain >= 1.0f);
    if (l.breaks) {
        breakAt(p, std::max(radius * 1.6f, 1.4f));
        for (Creep& c : m_creep)
            if (c.id == id)
                c.strain = 0.0f;
    }
    return l;
}

void LakeIce::breakAt(glm::vec2 p, float radius, bool fishing)
{
    if (m_n == 0)
        return;
    for (Hole& h : m_holes)
        if (glm::distance(h.pos, p) < h.radius * 0.6f && h.ice < 0.02f && !fishing) {
            h.radius = std::max(h.radius, glm::distance(h.pos, p) + radius);
            h.ice = 0.0f;
            touchAround(h.pos, h.radius + 2.0f);
            return;
        }
    Hole h;
    h.pos = p;
    h.radius = radius;
    h.fishing = fishing;
    m_holes.push_back(h);
    if (m_holes.size() > 256) {
        touchAround(m_holes.front().pos, m_holes.front().radius + 2.0f);
        m_holes.erase(m_holes.begin());
    }
    touchAround(p, radius + 2.0f);
}

float LakeIce::shove(glm::vec2 bow, glm::vec2 velocity, float beam, float dt)
{
    (void)dt;
    const float h = thicknessAt(bow);
    const float speed = glm::length(velocity);
    if (h <= kSolid) {
        // Pancakes and brash: a soft drag, like pushing through porridge.
        const float cover = coverAt(bow);
        return cover * 900.0f * beam * (0.3f + speed * speed);
    }
    // Breaking a channel: the bow bends the sheet down till it snaps (resistance
    // grows with the ice's flexural strength ~ h^1.5 and the speed it's hit at).
    const float force = 1.2e5f * beam * std::pow(h, 1.5f) * (1.0f + 0.6f * speed);
    if (speed > 0.15f && h < 0.25f)
        breakAt(bow + velocity / std::max(speed, 1e-3f) * (beam * 0.3f), beam * 0.55f);
    return force;
}

void LakeIce::placeCamps()
{
    // Anglers go out where the ice is sheltered, 40-300 m off the shore, and
    // thick enough: ~10 cm for a person with a bucket, 15+ for a shack (the
    // usual rules of thumb), and only while it's sound.
    m_camps.clear();
    m_campsVersion = m_version;
    if (m_n == 0)
        return;
    constexpr float kGrid = 230.0f;
    const int gn = int(m_geo.size / kGrid);
    for (int gz = 0; gz < gn; ++gz)
        for (int gx = 0; gx < gn; ++gx) {
            const uint32_t seed = hash2(gx, gz, uint32_t(m_seed) ^ 0xF15Eu);
            if ((seed & 0xff) > 110)
                continue; // most stretches have no one out
            const glm::vec2 centre = m_geo.origin + (glm::vec2(float(gx), float(gz)) + 0.2f +
                                                     0.6f * glm::vec2(float((seed >> 8) & 0xff), float((seed >> 16) & 0xff)) / 255.0f) * kGrid;
            if (!m_geo.shoreDistance)
                continue;
            const float shore = m_geo.shoreDistance(centre);
            if (shore > -40.0f || shore < -300.0f)
                continue;
            const IceHere here = at(centre);
            if (here.thickness < 0.11f || here.rot > 0.35f || openness(centre) > 0.6f)
                continue;
            const int count = 2 + int((seed >> 24) % 6);
            for (int k = 0; k < count; ++k) {
                const uint32_t s = hash2(gx * 16 + k, gz, uint32_t(m_seed) ^ 0xCA3Bu);
                const float ang = float(s & 0xffff) / 65535.0f * 6.2831853f;
                const float r = k == 0 ? 0.0f : 6.0f + float((s >> 16) & 0xff) / 255.0f * 22.0f;
                const glm::vec2 p = centre + glm::vec2(std::cos(ang), std::sin(ang)) * r;
                const IceHere h = at(p);
                if (h.thickness < 0.1f || !water(p))
                    continue;
                IceCamp c;
                c.pos = glm::vec3(p.x, h.top(m_geo.stillLevel), p.y);
                c.yaw = float((s >> 5) & 0x3ff) / 1023.0f * 6.2831853f;
                c.seed = s;
                const uint32_t pick = (s >> 12) % 10;
                if (pick < 3)
                    c.kind = IceThing::FlipOver;
                else if (pick < 5 && h.thickness >= 0.15f)
                    c.kind = IceThing::Shack;
                else if (pick < 8)
                    c.kind = IceThing::TipUp;
                else
                    c.kind = IceThing::Bucket;
                c.flag = c.kind == IceThing::TipUp && ((s >> 20) % 5) == 0;
                m_camps.push_back(c);
                if (c.kind == IceThing::TipUp) {
                    // Tip-ups come in spreads: a few more across the ice from the first.
                    for (int t = 1; t < 3; ++t) {
                        IceCamp more = c;
                        const glm::vec2 q = p + glm::vec2(std::cos(c.yaw), std::sin(c.yaw)) * (9.0f * float(t));
                        if (thicknessAt(q) < 0.1f)
                            break;
                        more.pos = glm::vec3(q.x, topAt(q), q.y);
                        more.seed = s + uint32_t(t) * 7919u;
                        more.flag = ((more.seed >> 3) % 6) == 0;
                        m_camps.push_back(more);
                    }
                }
            }
        }
}

std::vector<IceCamp> LakeIce::shoreSigns(const std::function<bool(glm::vec2)>& clear, const std::function<float(glm::vec2)>& ground) const
{
    std::vector<IceCamp> out;
    if (m_n == 0 || !m_geo.shoreDistance)
        return out;
    // Walk the shore cells that have ice beside them; a sign every ~250 m.
    std::vector<glm::vec2> placed;
    for (const int idx : m_waterCells) {
        const Cell& c = m_cells[size_t(idx)];
        if (!c.shore || c.h <= kSolid || c.kind == Sea)
            continue;
        const glm::vec2 p = m_geo.origin + (glm::vec2(float(idx % m_n), float(idx / m_n)) + 0.5f) * kCell;
        bool near = false;
        for (const glm::vec2& q : placed)
            if (glm::distance(p, q) < 250.0f)
                near = true;
        if (near)
            continue;
        // Step inland from the water to a spot just up the bank.
        const float sd = m_geo.shoreDistance(p);
        const float e = 2.0f;
        const glm::vec2 grad = glm::vec2(m_geo.shoreDistance(p + glm::vec2(e, 0.0f)) - m_geo.shoreDistance(p - glm::vec2(e, 0.0f)),
                                         m_geo.shoreDistance(p + glm::vec2(0.0f, e)) - m_geo.shoreDistance(p - glm::vec2(0.0f, e)));
        if (glm::length(grad) < 1e-4f)
            continue;
        const glm::vec2 inland = glm::normalize(grad);
        const glm::vec2 spot = p + inland * (-sd + 4.0f);
        if (clear && !clear(spot))
            continue;
        const float g = ground ? ground(spot) : 0.0f;
        if (g < m_geo.stillLevel + 0.2f || g > m_geo.stillLevel + 8.0f)
            continue; // not on a bluff or a sea wall top
        IceCamp s;
        s.kind = IceThing::Sign;
        s.pos = glm::vec3(spot.x, g, spot.y);
        s.yaw = std::atan2(-inland.x, -inland.y); // facing the land (readable from the path)
        s.seed = uint32_t(idx);
        out.push_back(s);
        placed.push_back(p);
    }
    return out;
}

void LakeIce::touchAll()
{
    ++m_version;
    std::fill(m_tileStamp.begin(), m_tileStamp.end(), m_version);
}

void LakeIce::touchAround(glm::vec2 p, float r)
{
    ++m_version;
    if (m_tn == 0)
        return;
    const int x0 = std::clamp(int((p.x - r - m_geo.origin.x) / kTile), 0, m_tn - 1), x1 = std::clamp(int((p.x + r - m_geo.origin.x) / kTile), 0, m_tn - 1);
    const int z0 = std::clamp(int((p.y - r - m_geo.origin.y) / kTile), 0, m_tn - 1), z1 = std::clamp(int((p.y + r - m_geo.origin.y) / kTile), 0, m_tn - 1);
    for (int z = z0; z <= z1; ++z)
        for (int x = x0; x <= x1; ++x)
            m_tileStamp[size_t(z * m_tn + x)] = m_version;
}

uint32_t LakeIce::stampIn(glm::vec2 lo, glm::vec2 hi) const
{
    if (m_tn == 0)
        return m_version;
    // A margin: the smooth field and the ragged edge reach a cell or so across.
    const float m = kCell * 1.5f;
    const int x0 = std::clamp(int((lo.x - m - m_geo.origin.x) / kTile), 0, m_tn - 1), x1 = std::clamp(int((hi.x + m - m_geo.origin.x) / kTile), 0, m_tn - 1);
    const int z0 = std::clamp(int((lo.y - m - m_geo.origin.y) / kTile), 0, m_tn - 1), z1 = std::clamp(int((hi.y + m - m_geo.origin.y) / kTile), 0, m_tn - 1);
    uint32_t s = 0;
    for (int z = z0; z <= z1; ++z)
        for (int x = x0; x <= x1; ++x)
            s = std::max(s, m_tileStamp[size_t(z * m_tn + x)]);
    return s;
}

LakeIce::Totals LakeIce::totals() const
{
    Totals t;
    const float a = kCell * kCell;
    for (const Cell& c : m_cells) {
        if (c.kind == Land)
            continue;
        const bool iced = c.h > kSolid || c.brash > 0.05f;
        if (c.h > kSolid)
            t.solidArea += a;
        t.maxThickness = std::max(t.maxThickness, c.h);
        if (c.kind == Lake) {
            t.lakeArea += a;
            t.lakeIced += iced ? a : 0.0f;
        } else if (c.kind == Sea) {
            t.seaArea += a;
            t.seaIced += iced ? a : 0.0f;
        } else {
            t.riverArea += a;
            t.riverIced += iced ? a : 0.0f;
        }
    }
    return t;
}

std::string LakeIce::describe() const
{
    const Totals t = totals();
    char buf[200];
    std::snprintf(buf, sizeof buf, "Ice: lake %.0f%% covered, river %.0f%%, sea %.0f%%, thickest %.0f cm, %d holes",
                  double(100.0f * t.lakeIced / std::max(t.lakeArea, 1.0f)), double(100.0f * t.riverIced / std::max(t.riverArea, 1.0f)),
                  double(100.0f * t.seaIced / std::max(t.seaArea, 1.0f)), double(t.maxThickness * 100.0f), int(m_holes.size()));
    return buf;
}

} // namespace sandbox::weather
