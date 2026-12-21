#include "weather/Floods.h"

#include "Island.h"
#include "weather/WeatherSystem.h"

#include <algorithm>
#include <cmath>

namespace sandbox::weather {

namespace {

constexpr float kG = 9.81f;
constexpr float kArea = FloodField::kCell * FloodField::kCell;

float smooth(float a, float b, float x)
{
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

uint32_t hashCell(int x, int z)
{
    uint32_t h = uint32_t(x) * 0x8da6b343u ^ uint32_t(z) * 0xd8163841u;
    h ^= h >> 15;
    h *= 0x2c1b3c6du;
    h ^= h >> 12;
    return h;
}

// Manning's n: smooth asphalt and concrete 0.016, short grass and dirt 0.035.
float manning(FloodBed k) { return (k == FloodBed::Ground || k == FloodBed::Unknown) ? 0.035f : 0.016f; }

// How much of the rain runs off (the rest soaks in or wets things): pavement ~0.9.
float runoff(FloodBed k)
{
    switch (k) {
    case FloodBed::Street:
    case FloodBed::Paved:
    case FloodBed::Trench:
        return 0.9f;
    case FloodBed::Ground:
        return 0.45f;
    default:
        return 0.0f;
    }
}

} // namespace

void FloodField::clear()
{
    m_active = false;
    m_b.clear();
    m_lake.clear();
    m_rise.clear();
    m_maxRise = 0.0f;
    m_h.clear();
    m_fL.clear();
    m_fR.clear();
    m_fT.clear();
    m_fB.clear();
    m_v.clear();
    m_silt.clear();
    m_kind.clear();
    m_manhole.clear();
    m_rough.clear();
    m_geysers.clear();
    m_pumpMs.clear();
    m_acc = 0.0f;
    m_wetFor = 0.0f;
    m_anyWater = false;
    m_spunFor = 0.0f;
    ++m_version;
}

void FloodField::sampleCell(int x, int z)
{
    const int i = idx(x, z);
    const glm::vec2 p = m_origin + (glm::vec2(float(x), float(z)) + 0.5f) * kCell;
    FloodGround g;
    if (ground)
        g = ground(p);
    else
        g.height = 0.0f, g.kind = FloodBed::Street;
    m_b[i] = g.height;
    m_kind[i] = g.kind;
    const int wx = int(std::floor(p.x / kCell)), wz = int(std::floor(p.y / kCell));
    m_manhole[i] = (g.kind == FloodBed::Street && hashCell(wx, wz) % 211u == 0u) ? 1 : 0;
    m_lake[i] = g.level;
    m_rough[i] = g.rough ? 1 : 0;
    if (g.kind == FloodBed::Lake)
        m_h[i] = std::max(0.0f, g.level - m_b[i]);
}

void FloodField::place(glm::vec2 focus)
{
    const size_t n = size_t(kN) * kN;
    m_origin = glm::floor((focus - glm::vec2(kHalf)) / kCell) * kCell;
    m_b.assign(n, 0.0f);
    m_h.assign(n, 0.0f);
    m_lake.assign(n, kWaterLevel);
    m_rise.assign(n, 0.0f);
    m_riseIn = 0.0f;
    m_fL.assign(n, 0.0f);
    m_fR.assign(n, 0.0f);
    m_fT.assign(n, 0.0f);
    m_fB.assign(n, 0.0f);
    m_v.assign(n, glm::vec2(0.0f));
    m_silt.assign(n, 0.3f);
    m_kind.assign(n, FloodBed::Unknown);
    m_manhole.assign(n, 0);
    m_rough.assign(n, 0);
    for (int z = 0; z < kN; ++z)
        for (int x = 0; x < kN; ++x)
            sampleCell(x, z);
    m_active = true;
    ++m_version;
}

void FloodField::shift(int dx, int dz)
{
    // Move everything by whole cells; the new edge strips look at the ground and
    // start at the water level of the cell they border (a flooded street goes on
    // being flooded past the old edge).
    const size_t n = size_t(kN) * kN;
    std::vector<float> b(n), lake(n, kWaterLevel), h(n, 0.0f), fl(n, 0.0f), fr(n, 0.0f), ft(n, 0.0f), fb(n, 0.0f), silt(n, 0.3f);
    std::vector<glm::vec2> v(n, glm::vec2(0.0f));
    std::vector<FloodBed> kind(n, FloodBed::Unknown);
    std::vector<uint8_t> man(n, 0), rough(n, 0), fresh(n, 1);
    for (int z = 0; z < kN; ++z)
        for (int x = 0; x < kN; ++x) {
            const int ox = x + dx, oz = z + dz;
            if (ox < 0 || oz < 0 || ox >= kN || oz >= kN)
                continue;
            const int i = idx(x, z), o = idx(ox, oz);
            b[i] = m_b[o], lake[i] = m_lake[o], h[i] = m_h[o], fl[i] = m_fL[o], fr[i] = m_fR[o], ft[i] = m_fT[o], fb[i] = m_fB[o];
            v[i] = m_v[o], silt[i] = m_silt[o], kind[i] = m_kind[o], man[i] = m_manhole[o], rough[i] = m_rough[o];
            fresh[i] = 0;
        }
    m_b.swap(b), m_lake.swap(lake), m_h.swap(h), m_fL.swap(fl), m_fR.swap(fr), m_fT.swap(ft), m_fB.swap(fb);
    m_v.swap(v), m_silt.swap(silt), m_kind.swap(kind), m_manhole.swap(man), m_rough.swap(rough);
    m_origin += glm::vec2(float(dx), float(dz)) * kCell;
    for (int z = 0; z < kN; ++z)
        for (int x = 0; x < kN; ++x)
            if (fresh[idx(x, z)])
                sampleCell(x, z);
    // Water level carried in from the old edge, row by row outward.
    const auto carry = [&](int x, int z, int fx, int fz) {
        const int i = idx(x, z), f = idx(fx, fz);
        if (m_kind[i] == FloodBed::Lake || m_h[f] < kShow)
            return;
        const float level = m_b[f] + m_h[f];
        m_h[i] = std::max(m_h[i], level - m_b[i]);
        m_silt[i] = m_silt[f];
    };
    if (dx > 0)
        for (int x = kN - dx; x < kN; ++x)
            for (int z = 0; z < kN; ++z)
                carry(x, z, x - 1, z);
    if (dx < 0)
        for (int x = -dx - 1; x >= 0; --x)
            for (int z = 0; z < kN; ++z)
                carry(x, z, x + 1, z);
    if (dz > 0)
        for (int z = kN - dz; z < kN; ++z)
            for (int x = 0; x < kN; ++x)
                carry(x, z, x, z - 1);
    if (dz < 0)
        for (int z = -dz - 1; z >= 0; --z)
            for (int x = 0; x < kN; ++x)
                carry(x, z, x, z + 1);
    // The river's rise is asked again at once for the new cells.
    m_rise.assign(n, 0.0f);
    m_riseIn = 0.0f;
    ++m_version;
}

void FloodField::lookAgain(int budget)
{
    // Cells whose ground wasn't there yet (collision still streaming in): look again, a few a step.
    if (m_b.empty())
        return;
    const int n = kN * kN;
    for (int k = 0; k < n && budget > 0; ++k) {
        m_lookCursor = (m_lookCursor + 1) % n;
        if (m_kind[m_lookCursor] != FloodBed::Unknown && !m_rough[m_lookCursor])
            continue;
        const int i = m_lookCursor;
        const float oldH = m_h[i], level = m_b[i] + oldH;
        sampleCell(i % kN, i / kN);
        if (m_kind[i] != FloodBed::Lake)
            m_h[i] = oldH > 0.0f ? std::max(0.0f, level - m_b[i]) : 0.0f; // keep the water's level
        --budget;
    }
}

void FloodField::substep(float dt, float rainMs, float drainMs, float pumpMs, float soakMs, float surgeM3s)
{
    const float l = kCell;
    const auto flux = [&](float& f, int i, int j) {
        const float ei = m_b[i] + m_h[i], ej = m_b[j] + m_h[j];
        const float hEdge = std::max(ei, ej) - std::max(m_b[i], m_b[j]);
        if (hEdge <= 1e-5f || m_h[i] <= 0.0f) {
            f = 0.0f;
            return;
        }
        f = std::max(0.0f, f + dt * kG * hEdge * (ei - ej));
        // Manning friction on the flow through this side.
        const float v = f / (l * std::max(hEdge, 0.005f));
        const float n = manning(m_kind[i]);
        const float k = kG * n * n * v / std::pow(std::max(hEdge, 0.005f), 4.0f / 3.0f);
        f /= 1.0f + dt * k;
    };
    for (int z = 0; z < kN; ++z)
        for (int x = 0; x < kN; ++x) {
            const int i = idx(x, z);
            if (m_h[i] <= 0.0f) {
                m_fL[i] = m_fR[i] = m_fT[i] = m_fB[i] = 0.0f;
                continue;
            }
            if (x > 0)
                flux(m_fL[i], i, i - 1);
            else
                m_fL[i] = 0.0f;
            if (x + 1 < kN)
                flux(m_fR[i], i, i + 1);
            else
                m_fR[i] = 0.0f;
            if (z > 0)
                flux(m_fT[i], i, i - kN);
            else
                m_fT[i] = 0.0f;
            if (z + 1 < kN)
                flux(m_fB[i], i, i + kN);
            else
                m_fB[i] = 0.0f;
            // Never more out than the cell holds.
            const float out = (m_fL[i] + m_fR[i] + m_fT[i] + m_fB[i]) * dt;
            if (out > m_h[i] * kArea && out > 0.0f) {
                const float s = m_h[i] * kArea / out;
                m_fL[i] *= s, m_fR[i] *= s, m_fT[i] *= s, m_fB[i] *= s;
            }
        }
    bool any = false;
    for (int z = 0; z < kN; ++z)
        for (int x = 0; x < kN; ++x) {
            const int i = idx(x, z);
            const float inL = x > 0 ? m_fR[i - 1] : 0.0f, inR = x + 1 < kN ? m_fL[i + 1] : 0.0f;
            const float inT = z > 0 ? m_fB[i - kN] : 0.0f, inB = z + 1 < kN ? m_fT[i + kN] : 0.0f;
            const float in = inL + inR + inT + inB;
            const float out = m_fL[i] + m_fR[i] + m_fT[i] + m_fB[i];
            const float before = m_h[i];
            float h = before + dt * (in - out) / kArea;
            // The silt comes with the water flowing in.
            if (in > 1e-6f && h > 1e-4f) {
                float s = 0.0f;
                if (x > 0)
                    s += inL * m_silt[i - 1];
                if (x + 1 < kN)
                    s += inR * m_silt[i + 1];
                if (z > 0)
                    s += inT * m_silt[i - kN];
                if (z + 1 < kN)
                    s += inB * m_silt[i + kN];
                const float w = std::min(1.0f, in * dt / (h * kArea));
                m_silt[i] = glm::mix(m_silt[i], s / in, w);
            }
            const FloodBed k = m_kind[i];
            h += dt * rainMs * runoff(k);
            switch (k) {
            case FloodBed::Street:
                h -= std::min(std::max(h, 0.0f), dt * drainMs);
                if (m_manhole[i])
                    h += dt * surgeM3s / kArea;
                break;
            case FloodBed::Trench:
                h -= std::min(std::max(h, 0.0f), dt * pumpMs);
                break;
            case FloodBed::Ground:
                h -= std::min(std::max(h, 0.0f), dt * soakMs);
                break;
            case FloodBed::Lake:
                h = std::max(0.0f, m_lake[i] + m_rise[i] - m_b[i]);
                break;
            default:
                break;
            }
            if (!m_pumpMs.empty() && m_pumpMs[i] > 0.0f)
                h -= std::min(std::max(h, 0.0f), dt * m_pumpMs[i]);
            m_h[i] = std::max(0.0f, h);
            // Velocity: the mean of what crosses the cell each way.
            const float hm = std::max(0.5f * (before + m_h[i]), 0.01f);
            const glm::vec2 q(0.5f * (inL - m_fL[i] + m_fR[i] - inR), 0.5f * (inT - m_fT[i] + m_fB[i] - inB));
            m_v[i] = m_h[i] > 0.002f ? q / (kCell * hm) : glm::vec2(0.0f);
            // Fast water picks up silt off the ground (and off dirty streets); still water lets it settle.
            const float speed = glm::length(m_v[i]);
            const float target = (k == FloodBed::Ground ? 0.75f : 0.4f) + 0.4f * smooth(0.4f, 2.0f, speed);
            m_silt[i] += (std::min(target, 1.0f) - m_silt[i]) * std::min(1.0f, dt * (speed > 0.3f ? 0.08f : 0.004f));
            if (k != FloodBed::Lake && m_h[i] > kShow)
                any = true;
        }
    m_anyWater = any;
}

void FloodField::findGeysers(float surge)
{
    m_geysers.clear();
    if (surge <= 0.02f)
        return;
    for (int z = 0; z < kN; ++z)
        for (int x = 0; x < kN; ++x) {
            const int i = idx(x, z);
            if (!m_manhole[i])
                continue;
            const glm::vec2 p = m_origin + (glm::vec2(float(x), float(z)) + 0.5f) * kCell;
            const int wx = int(std::floor(p.x / kCell)), wz = int(std::floor(p.y / kCell));
            // Not every manhole blows: the ones lowest on the sewer's line, a share that grows with the surge.
            const uint32_t key = hashCell(wx, wz);
            // (About a third of them at the worst: the rest bubble round their lids.)
            if (float(key >> 8) * (1.0f / 16777216.0f) > 0.35f * surge)
                continue;
            m_geysers.push_back({p, std::clamp(surge * 1.4f - 0.1f, 0.05f, 1.0f), key});
        }
}

void FloodField::spinUpTo(float storage)
{
    // The water that would already be lying here: what the sewers couldn't take
    // in the hours of rain before (the ground's storage past ~25 mm), run in quickly.
    // A third of it lies where it fell (puddled in the streets' own dips), the rest has run
    // off to the lowest ground: filled up from the bottom to one level, as water
    // that had hours to run would be (no time to move it there cell by cell).
    const auto backed = [](float s) { return std::clamp(s - 25.0f, 0.0f, 160.0f) * 0.001f; };
    const float excess = backed(storage) - backed(m_spunFor);
    m_spunFor = storage;
    if (excess > 0.0f) {
        double runoffVol = 0.0;
        for (int i = 0; i < kN * kN; ++i)
            if (m_kind[i] != FloodBed::Lake && m_kind[i] != FloodBed::Unknown) {
                m_h[i] += 0.3f * excess * runoff(m_kind[i]);
                runoffVol += 0.7 * excess * runoff(m_kind[i]) * kArea;
            }
        std::vector<float> beds;
        beds.reserve(size_t(kN) * kN);
        for (int i = 0; i < kN * kN; ++i)
            if (m_kind[i] != FloodBed::Lake && m_kind[i] != FloodBed::Unknown)
                beds.push_back(m_b[i] + m_h[i]);
        std::sort(beds.begin(), beds.end());
        // The level L where the cells below it hold the run-off.
        double held = 0.0;
        float level = beds.empty() ? 0.0f : beds.front();
        for (size_t k = 0; k + 1 < beds.size(); ++k) {
            const double more = double(beds[k + 1] - beds[k]) * double(k + 1) * kArea;
            if (held + more >= runoffVol) {
                level = beds[k] + float((runoffVol - held) / (double(k + 1) * kArea));
                break;
            }
            held += more;
            level = beds[k + 1];
        }
        for (int i = 0; i < kN * kN; ++i)
            if (m_kind[i] != FloodBed::Lake && m_kind[i] != FloodBed::Unknown)
                m_h[i] += std::max(0.0f, level - (m_b[i] + m_h[i]));
        for (int k = 0; k < 200; ++k)
            substep(kSub, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
    }
}

void FloodField::updateRise()
{
    // Rivers backing up (SD5): each river and lake cell holds its usual level plus
    // the rise the ice jams (or the freshet) give it there. The grid's lake cells
    // are a fixed head, so the raised river runs out over its banks through the
    // shallow-water flow like any other water, and drains back when the jam lets go.
    m_maxRise = 0.0f;
    const glm::vec2 c = m_origin + glm::vec2(kHalf);
    const bool any = lakeRise && (!lakeRiseNear || lakeRiseNear(c, kHalf * 1.5f) > 0.02f);
    for (int z = 0; z < kN; ++z)
        for (int x = 0; x < kN; ++x) {
            const int i = idx(x, z);
            float r = 0.0f;
            if (any && m_kind[i] == FloodBed::Lake)
                r = std::clamp(lakeRise(m_origin + (glm::vec2(float(x), float(z)) + 0.5f) * kCell), 0.0f, 4.0f);
            m_rise[i] = r;
            m_maxRise = std::max(m_maxRise, r);
            if (m_kind[i] == FloodBed::Lake)
                m_h[i] = std::max(0.0f, m_lake[i] + r - m_b[i]);
        }
    // Where the raised river lies open to water still at its own level (the lake
    // beside a mouth, round the jam's flanks) it can't stand a step above it: it
    // runs out over ~20 m. A distance-to-open-water pass, out to 10 cells.
    if (m_maxRise > 0.0f) {
        constexpr int kRamp = 10;
        std::vector<uint8_t> dist(m_h.size(), uint8_t(kRamp));
        std::vector<int> ring;
        for (int i = 0; i < kN * kN; ++i)
            if (m_kind[i] == FloodBed::Lake && m_rise[i] <= 0.0f) {
                dist[size_t(i)] = 0;
                ring.push_back(i);
            }
        for (int d = 1; d < kRamp && !ring.empty(); ++d) {
            std::vector<int> next;
            for (const int i : ring) {
                const int x = i % kN, z = i / kN;
                const int nx[4] = {x - 1, x + 1, x, x}, nz[4] = {z, z, z - 1, z + 1};
                for (int e = 0; e < 4; ++e) {
                    if (nx[e] < 0 || nz[e] < 0 || nx[e] >= kN || nz[e] >= kN)
                        continue;
                    const int j = idx(nx[e], nz[e]);
                    if (dist[size_t(j)] > d) {
                        dist[size_t(j)] = uint8_t(d);
                        next.push_back(j);
                    }
                }
            }
            ring.swap(next);
        }
        m_maxRise = 0.0f;
        for (int i = 0; i < kN * kN; ++i) {
            if (m_rise[i] <= 0.0f)
                continue;
            m_rise[i] *= float(dist[size_t(i)]) / float(kRamp);
            m_maxRise = std::max(m_maxRise, m_rise[i]);
            m_h[i] = std::max(0.0f, m_lake[i] + m_rise[i] - m_b[i]);
        }
    }
    if (m_maxRise > 0.0f)
        m_anyWater = true;
}

int FloodField::settleRise()
{
    if (!m_active || m_maxRise < 0.02f)
        return 0;
    // Spread each raised river cell's level out through the cells below it (a
    // breadth-first fill, highest water first, so a bank only takes the level
    // of the water that can actually reach it over lower ground).
    std::vector<float> level(m_h.size(), -1e9f);
    std::vector<int> open;
    for (int z = 0; z < kN; ++z)
        for (int x = 0; x < kN; ++x) {
            const int i = idx(x, z);
            if (m_kind[i] == FloodBed::Lake && m_rise[i] > 0.0f) {
                level[size_t(i)] = m_lake[i] + m_rise[i];
                open.push_back(i);
            }
        }
    int filled = 0;
    for (size_t k = 0; k < open.size(); ++k) {
        const int i = open[k];
        const int x = i % kN, z = i / kN;
        const float lv = level[size_t(i)];
        const int nx[4] = {x - 1, x + 1, x, x};
        const int nz[4] = {z, z, z - 1, z + 1};
        for (int d = 0; d < 4; ++d) {
            if (nx[d] < 0 || nz[d] < 0 || nx[d] >= kN || nz[d] >= kN)
                continue;
            const int j = idx(nx[d], nz[d]);
            if (m_kind[j] == FloodBed::Lake || m_kind[j] == FloodBed::Unknown || m_b[j] >= lv - 0.01f || level[size_t(j)] >= lv)
                continue;
            // Ground that runs down to water still at its own level (the open lake
            // past the jam) drains into it: the backwater can't stand there.
            const int jx = nx[d], jz = nz[d];
            bool drains = false;
            for (int e = 0; e < 4 && !drains; ++e) {
                const int ex = jx + (e == 0 ? -1 : e == 1 ? 1 : 0), ez = jz + (e == 2 ? -1 : e == 3 ? 1 : 0);
                if (ex < 0 || ez < 0 || ex >= kN || ez >= kN)
                    continue;
                const int q = idx(ex, ez);
                drains = m_kind[q] == FloodBed::Lake && m_lake[q] + m_rise[q] < lv - 0.3f;
            }
            if (drains)
                continue;
            level[size_t(j)] = lv;
            if (m_h[j] < lv - m_b[j]) {
                filled += m_h[j] < 0.01f ? 1 : 0;
                m_h[j] = lv - m_b[j];
            }
            open.push_back(j);
        }
    }
    if (filled > 0)
        m_anyWater = true;
    return filled;
}

void FloodField::step(float dt, const WeatherSystem& weather, glm::vec2 focus)
{
    if (!enabled) {
        if (m_active)
            clear();
        return;
    }
    const glm::vec3 here(focus.x, 0.0f, focus.y);
    const float rain = rainOverride >= 0.0f ? rainOverride : weather.at(here).rainRate;
    const float storage = storageOverride >= 0.0f ? storageOverride : weather.groundAt(here).storage;
    m_rainUsed = rain;
    m_drainFree = 1.0f - smooth(25.0f, 55.0f, storage);
    m_surcharge = smooth(50.0f, 80.0f, storage);
    // Nothing to do with no rain, no water and the sewers keeping up: sleep (and let the grid go).
    if (!m_active) {
        const bool riverUp = lakeRiseNear && lakeRiseNear(focus, kHalf) > 0.05f;
        if (rain < 2.0f && storage < 20.0f && !riverUp)
            return;
        place(focus);
        m_spunFor = 0.0f;
        if (spinUp)
            spinUpTo(storage);
        else
            m_spunFor = storage;
    }
    // Set fuller by hand (the dev menu, a test) than when the grid last laid down the
    // backed-up water: lay down the difference. (In play the grid's own rain does it.)
    if (spinUp && storageOverride >= 0.0f && storage > m_spunFor + 5.0f)
        spinUpTo(storage);
    // Keep the player within the middle of the grid.
    const glm::vec2 c = m_origin + glm::vec2(kHalf);
    const glm::vec2 off = focus - c;
    if (std::abs(off.x) > kHalf * 0.3f || std::abs(off.y) > kHalf * 0.3f) {
        const int dx = int(std::round(off.x / kCell)), dz = int(std::round(off.y / kCell));
        if (std::abs(dx) >= kN || std::abs(dz) >= kN)
            place(focus);
        else
            shift(dx, dz);
    }
    lookAgain(200);
    if (lakeRise && (m_riseIn -= dt) <= 0.0f) {
        m_riseIn = 1.0f;
        updateRise();
    }

    const float ts = weather.timeScale;
    const float perHour = ts / 3600.0f * 0.001f; // mm an hour (weather clock) -> m a game second
    const float rainMs = rain * perHour;
    const float drainMs = 80.0f * m_drainFree * perHour;
    // Trench pump stations: a few m3/s (Chicago's expressway stations run ~2-6), which over a
    // trench's floor is ~150 mm/h: enough for its walls and ramps in a normal storm.
    const float pumpMs = 150.0f * perHour;
    const bool pumps = !pumpsPowered || pumpsPowered(c);
    // Open ground soaks ~12 mm/h until it is saturated.
    const float soakMs = 12.0f * (1.0f - smooth(20.0f, 50.0f, storage)) * perHour;
    // A surcharged manhole: up to ~0.08 m3/s (a strong fountain).
    const float surge = 0.08f * m_surcharge;

    for (size_t i = m_pumps.size(); i-- > 0;)
        if (m_pumps[i].life >= 0.0f && (m_pumps[i].life -= dt) <= 0.0f)
            m_pumps.erase(m_pumps.begin() + std::ptrdiff_t(i));
    m_ts = weather.timeScale;
    pumpField();
    m_acc += dt;
    int steps = 0;
    while (m_acc >= kSub && steps < 6) {
        m_acc -= kSub;
        ++steps;
        if (!m_anyWater && rainMs * 0.9f <= drainMs * 0.35f && surge <= 0.0f && m_maxRise < 0.02f)
            continue; // nothing lies anywhere and the drains keep up: no need to move water
        substep(kSub, rainMs, drainMs, pumps ? pumpMs : 0.0f, soakMs, surge);
    }
    if (m_acc > kSub)
        m_acc = 0.0f; // behind (a hitch): let the time go
    if (steps > 0) {
        ++m_version;
        findGeysers(m_surcharge);
    }
    m_wetFor = m_anyWater ? m_wetFor + dt : 0.0f;
    // All dry, no rain and the sewers coping: put the grid away.
    if (!m_anyWater && rain < 1.0f && storage < 20.0f && m_geysers.empty() && m_maxRise < 0.02f)
        clear();
}

void FloodField::setPump(uint32_t id, glm::vec2 at, float radius, float m3s, float seconds)
{
    for (Pump& p : m_pumps)
        if (p.id == id) {
            p = {id, at, radius, m3s, seconds};
            return;
        }
    m_pumps.push_back({id, at, radius, m3s, seconds});
}

void FloodField::removePump(uint32_t id)
{
    m_pumps.erase(std::remove_if(m_pumps.begin(), m_pumps.end(), [id](const Pump& p) { return p.id == id; }), m_pumps.end());
}

bool FloodField::pumping(uint32_t id) const
{
    for (const Pump& p : m_pumps)
        if (p.id == id)
            return true;
    return false;
}

void FloodField::pumpField()
{
    if (m_pumps.empty() || !m_active) {
        m_pumpMs.clear();
        return;
    }
    m_pumpMs.assign(size_t(kN) * kN, 0.0f);
    for (const Pump& p : m_pumps) {
        // Spread over the wet cells in reach (the hoses go where the water is).
        const glm::ivec2 lo = glm::max(glm::ivec2(glm::floor((p.at - p.radius - m_origin) / kCell)), glm::ivec2(0));
        const glm::ivec2 hi = glm::min(glm::ivec2(glm::floor((p.at + p.radius - m_origin) / kCell)), glm::ivec2(kN - 1));
        int wet = 0;
        for (int z = lo.y; z <= hi.y; ++z)
            for (int x = lo.x; x <= hi.x; ++x) {
                const glm::vec2 c = m_origin + (glm::vec2(float(x), float(z)) + 0.5f) * kCell;
                if (glm::length(c - p.at) <= p.radius && m_h[idx(x, z)] > 0.0f && m_kind[idx(x, z)] != FloodBed::Lake)
                    ++wet;
            }
        if (wet == 0)
            continue;
        const float each = p.rate * m_ts / (float(wet) * kArea);
        for (int z = lo.y; z <= hi.y; ++z)
            for (int x = lo.x; x <= hi.x; ++x) {
                const glm::vec2 c = m_origin + (glm::vec2(float(x), float(z)) + 0.5f) * kCell;
                if (glm::length(c - p.at) <= p.radius && m_h[idx(x, z)] > 0.0f && m_kind[idx(x, z)] != FloodBed::Lake)
                    m_pumpMs[size_t(idx(x, z))] += each;
            }
    }
}

bool FloodField::covers(glm::vec2 p) const
{
    if (!m_active)
        return false;
    const glm::vec2 g = (p - m_origin) / kCell;
    return g.x >= 0.0f && g.y >= 0.0f && g.x < float(kN) && g.y < float(kN);
}

float FloodField::depthAt(glm::vec2 p) const
{
    if (!covers(p))
        return 0.0f;
    const glm::ivec2 g((p - m_origin) / kCell);
    const int i = idx(g.x, g.y);
    return m_kind[i] == FloodBed::Lake ? 0.0f : m_h[i];
}

float FloodField::levelAt(glm::vec2 p) const
{
    if (!covers(p))
        return -1e9f;
    const glm::ivec2 g((p - m_origin) / kCell);
    const int i = idx(g.x, g.y);
    return m_b[i] + m_h[i];
}

glm::vec2 FloodField::flowAt(glm::vec2 p) const
{
    if (!covers(p))
        return glm::vec2(0.0f);
    const glm::ivec2 g((p - m_origin) / kCell);
    return m_v[idx(g.x, g.y)];
}

float FloodField::volume() const
{
    double v = 0.0;
    for (size_t i = 0; i < m_h.size(); ++i)
        if (m_kind[i] != FloodBed::Lake)
            v += m_h[i];
    return float(v * kArea);
}

float FloodField::deepest(glm::vec2* at) const
{
    float best = 0.0f;
    for (int z = 0; z < kN && m_active; ++z)
        for (int x = 0; x < kN; ++x) {
            const int i = idx(x, z);
            if (m_kind[i] != FloodBed::Lake && m_h[i] > best) {
                best = m_h[i];
                if (at)
                    *at = m_origin + (glm::vec2(float(x), float(z)) + 0.5f) * kCell;
            }
        }
    return best;
}

void FloodField::pour(glm::vec2 p, float m3)
{
    if (!m_active)
        place(p);
    const glm::ivec2 g((p - m_origin) / kCell);
    int cells = 0;
    for (int z = g.y - 1; z <= g.y + 1; ++z)
        for (int x = g.x - 1; x <= g.x + 1; ++x)
            if (x >= 0 && z >= 0 && x < kN && z < kN)
                ++cells;
    for (int z = g.y - 1; z <= g.y + 1; ++z)
        for (int x = g.x - 1; x <= g.x + 1; ++x)
            if (x >= 0 && z >= 0 && x < kN && z < kN)
                m_h[idx(x, z)] += m3 / (float(cells) * kArea);
    m_anyWater = true;
    ++m_version;
}

} // namespace sandbox::weather
