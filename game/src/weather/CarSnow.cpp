#include "CarSnow.h"

#include <redline/MeshBuilder.h>

#include <algorithm>
#include <cmath>
#include <deque>

namespace sandbox::weather {

using redline::Material;
using redline::MeshBuilder;
using redline::MeshData;
using redline::Vertex;

namespace {

float hashF(int a, int b, uint32_t s)
{
    uint32_t h = uint32_t(a) * 374761393u + uint32_t(b) * 668265263u + s * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return float((h ^ (h >> 16)) & 0xffffffu) / 16777215.0f;
}

float valueNoise(float x, float y, uint32_t s)
{
    const int xi = int(std::floor(x)), yi = int(std::floor(y));
    const float fx = x - float(xi), fy = y - float(yi);
    const float ux = fx * fx * (3.0f - 2.0f * fx), uy = fy * fy * (3.0f - 2.0f * fy);
    const float a = hashF(xi, yi, s), b = hashF(xi + 1, yi, s), c = hashF(xi, yi + 1, s), d = hashF(xi + 1, yi + 1, s);
    return (a + (b - a) * ux) + ((c + (d - c) * ux) - (a + (b - a) * ux)) * uy;
}

float smooth(float e0, float e1, float x)
{
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

constexpr float kNone = -1e9f;

} // namespace

MeshData buildCarSnowCap(const MeshData& body, float depth, uint32_t seed)
{
    if (body.vertices.empty() || body.indices.size() < 3)
        return {};
    glm::vec3 lo(1e9f), hi(-1e9f);
    for (const Vertex& v : body.vertices) {
        lo = glm::min(lo, v.position);
        hi = glm::max(hi, v.position);
    }
    // A height map of the car's top, 7 cm cells, seen from above.
    const float cell = 0.07f;
    const int nx = int(std::ceil((hi.x - lo.x) / cell)) + 1, nz = int(std::ceil((hi.z - lo.z) / cell)) + 1;
    if (nx < 3 || nz < 3 || nx * nz > 200000)
        return {};
    auto at = [&](int i, int j) -> size_t { return size_t(j) * size_t(nx) + size_t(i); };
    std::vector<float> env(size_t(nx * nz), kNone);
    for (size_t t = 0; t + 2 < body.indices.size(); t += 3) {
        const glm::vec3 p0 = body.vertices[body.indices[t]].position;
        const glm::vec3 p1 = body.vertices[body.indices[t + 1]].position;
        const glm::vec3 p2 = body.vertices[body.indices[t + 2]].position;
        const glm::vec3 n = glm::cross(p1 - p0, p2 - p0);
        const float len = glm::length(n);
        // Faces that look up (or down: the winding of the odd panel is flipped,
        // and the highest face over a cell is the one the snow lands on anyway).
        if (len < 1e-9f || std::abs(n.y / len) < 0.2f)
            continue;
        const float e = std::max({glm::length(p1 - p0), glm::length(p2 - p0), glm::length(p2 - p1)});
        const int k = std::clamp(int(std::ceil(e / (cell * 0.5f))), 1, 80);
        for (int a = 0; a <= k; ++a)
            for (int b = 0; a + b <= k; ++b) {
                const glm::vec3 p = p0 + (p1 - p0) * (float(a) / float(k)) + (p2 - p0) * (float(b) / float(k));
                const int i = std::clamp(int((p.x - lo.x) / cell + 0.5f), 0, nx - 1);
                const int j = std::clamp(int((p.z - lo.z) / cell + 0.5f), 0, nz - 1);
                float& h = env[at(i, j)];
                h = std::max(h, p.y);
            }
    }
    // Keep the one big piece (the body's top): mirrors, aerials and the
    // like stand off on their own and carry no more than a pinch.
    {
        std::vector<int> comp(env.size(), -1);
        int best = -1;
        size_t bestSize = 0;
        int id = 0;
        for (size_t s = 0; s < env.size(); ++s) {
            if (env[s] == kNone || comp[s] >= 0)
                continue;
            std::deque<size_t> q{s};
            comp[s] = id;
            size_t count = 0;
            while (!q.empty()) {
                const size_t c = q.front();
                q.pop_front();
                ++count;
                const int ci = int(c % size_t(nx)), cj = int(c / size_t(nx));
                const int di[4] = {1, -1, 0, 0}, dj[4] = {0, 0, 1, -1};
                for (int d = 0; d < 4; ++d) {
                    const int ii = ci + di[d], jj = cj + dj[d];
                    if (ii < 0 || jj < 0 || ii >= nx || jj >= nz)
                        continue;
                    const size_t o = at(ii, jj);
                    if (env[o] != kNone && comp[o] < 0 && std::abs(env[o] - env[c]) < 0.25f) {
                        comp[o] = id;
                        q.push_back(o);
                    }
                }
            }
            if (count > bestSize) {
                bestSize = count;
                best = id;
            }
            ++id;
        }
        for (size_t s = 0; s < env.size(); ++s)
            if (comp[s] != best)
                env[s] = kNone;
    }
    // Pinholes (cells the rasteriser missed) filled from their neighbours.
    for (int pass = 0; pass < 2; ++pass) {
        std::vector<float> e2 = env;
        for (int j = 1; j + 1 < nz; ++j)
            for (int i = 1; i + 1 < nx; ++i) {
                if (env[at(i, j)] != kNone)
                    continue;
                float sum = 0.0f;
                int n = 0;
                for (int dj = -1; dj <= 1; ++dj)
                    for (int di = -1; di <= 1; ++di)
                        if (env[at(i + di, j + dj)] != kNone) {
                            sum += env[at(i + di, j + dj)];
                            ++n;
                        }
                if (n >= 6)
                    e2[at(i, j)] = sum / float(n);
            }
        env.swap(e2);
    }
    // How far each cell is from the edge of the top (in cells).
    std::vector<int> edge(env.size(), 1 << 20);
    {
        std::deque<size_t> q;
        for (int j = 0; j < nz; ++j)
            for (int i = 0; i < nx; ++i) {
                if (env[at(i, j)] == kNone)
                    continue;
                bool rim = i == 0 || j == 0 || i == nx - 1 || j == nz - 1;
                if (!rim)
                    rim = env[at(i - 1, j)] == kNone || env[at(i + 1, j)] == kNone || env[at(i, j - 1)] == kNone || env[at(i, j + 1)] == kNone;
                if (rim) {
                    edge[at(i, j)] = 0;
                    q.push_back(at(i, j));
                }
            }
        while (!q.empty()) {
            const size_t c = q.front();
            q.pop_front();
            const int ci = int(c % size_t(nx)), cj = int(c / size_t(nx));
            const int di[4] = {1, -1, 0, 0}, dj[4] = {0, 0, 1, -1};
            for (int d = 0; d < 4; ++d) {
                const int ii = ci + di[d], jj = cj + dj[d];
                if (ii < 0 || jj < 0 || ii >= nx || jj >= nz)
                    continue;
                const size_t o = at(ii, jj);
                if (env[o] != kNone && edge[o] > edge[c] + 1) {
                    edge[o] = edge[c] + 1;
                    q.push_back(o);
                }
            }
        }
    }
    // The snow: full depth on flat panels, thinning on steep glass (it slides
    // past ~50 degrees), a little wind-ripple in it.
    std::vector<float> top(env.size(), kNone);
    auto envAt = [&](int i, int j, float fallback) {
        if (i < 0 || j < 0 || i >= nx || j >= nz)
            return fallback;
        const float h = env[at(i, j)];
        return h == kNone ? fallback : h;
    };
    for (int j = 0; j < nz; ++j)
        for (int i = 0; i < nx; ++i) {
            const float h = env[at(i, j)];
            if (h == kNone)
                continue;
            const float gx = (envAt(i + 1, j, h) - envAt(i - 1, j, h)) / (2.0f * cell);
            const float gz = (envAt(i, j + 1, h) - envAt(i, j - 1, h)) / (2.0f * cell);
            const float cosT = 1.0f / std::sqrt(1.0f + gx * gx + gz * gz);
            const float x = lo.x + float(i) * cell, z = lo.z + float(j) * cell;
            const float ripple = 0.86f + 0.2f * valueNoise(x * 3.1f, z * 2.3f, seed) + 0.06f * valueNoise(x * 11.0f, z * 9.0f, seed + 3u);
            top[at(i, j)] = h + depth * smooth(0.5f, 0.85f, cosT) * ripple;
        }
    // Snow bridges the seams and the dip at the foot of the windscreen: a
    // blur over about the snow's own depth, never lower than it lies.
    {
        const int r = std::clamp(int(std::round(depth / cell)), 1, 5);
        std::vector<float> t2 = top;
        for (int j = 0; j < nz; ++j)
            for (int i = 0; i < nx; ++i) {
                if (top[at(i, j)] == kNone)
                    continue;
                float sum = 0.0f, wsum = 0.0f;
                for (int dj = -r; dj <= r; ++dj)
                    for (int di = -r; di <= r; ++di) {
                        const int ii = i + di, jj = j + dj;
                        if (ii < 0 || jj < 0 || ii >= nx || jj >= nz || top[at(ii, jj)] == kNone)
                            continue;
                        const float w = 1.0f / (1.0f + float(di * di + dj * dj));
                        sum += top[at(ii, jj)] * w;
                        wsum += w;
                    }
                const float h = env[at(i, j)];
                t2[at(i, j)] = std::min(std::max(top[at(i, j)], sum / wsum), h + depth * 1.6f);
            }
        top.swap(t2);
    }
    // Rounded at the edges where it overhangs the panel: a loaf, not a slab.
    const float round = std::max(1.0f, depth * 1.4f / cell);
    for (size_t s = 0; s < top.size(); ++s) {
        if (top[s] == kNone)
            continue;
        const float e = float(edge[s]);
        const float k = e == 0.0f ? 0.0f : 0.3f + 0.7f * std::sqrt(std::clamp(e / round, 0.0f, 1.0f));
        top[s] = env[s] + std::max(top[s] - env[s], 0.0f) * k + 0.004f;
        // Next to nothing on this cell (steep glass, a pillar): leave it bare.
        if (top[s] - env[s] < 0.008f && edge[s] > 0)
            top[s] = kNone;
    }

    MeshBuilder mb;
    std::vector<uint32_t> idx(top.size(), UINT32_MAX);
    auto topAt = [&](int i, int j, float fallback) {
        if (i < 0 || j < 0 || i >= nx || j >= nz)
            return fallback;
        const float h = top[at(i, j)];
        return h == kNone ? fallback : h;
    };
    for (int j = 0; j < nz; ++j)
        for (int i = 0; i < nx; ++i) {
            const float h = top[at(i, j)];
            if (h == kNone)
                continue;
            const float gx = (topAt(i + 1, j, h) - topAt(i - 1, j, h)) / (2.0f * cell);
            const float gz = (topAt(i, j + 1, h) - topAt(i, j - 1, h)) / (2.0f * cell);
            Vertex v{};
            v.position = glm::vec3(lo.x + float(i) * cell, h, lo.z + float(j) * cell);
            v.normal = glm::normalize(glm::vec3(-gx, 1.0f, -gz));
            // Fresh snow, a touch grey where it's thin over the dark paint.
            const float thick = std::clamp((h - env[at(i, j)]) / std::max(depth, 0.01f), 0.0f, 1.0f);
            v.color = glm::mix(glm::vec3(0.70f, 0.72f, 0.75f), glm::vec3(0.91f, 0.92f, 0.95f), std::sqrt(thick));
            v.material = float(Material::Plain);
            v.layer = -1.0f;
            idx[at(i, j)] = mb.vertex(v);
        }
    for (int j = 0; j + 1 < nz; ++j)
        for (int i = 0; i + 1 < nx; ++i) {
            const uint32_t a = idx[at(i, j)], b = idx[at(i + 1, j)];
            const uint32_t c = idx[at(i, j + 1)], d = idx[at(i + 1, j + 1)];
            const int n = int(a != UINT32_MAX) + int(b != UINT32_MAX) + int(c != UINT32_MAX) + int(d != UINT32_MAX);
            if (n == 4) {
                mb.addTriangle(a, c, b);
                mb.addTriangle(b, c, d);
            } else if (n == 3) {
                if (a == UINT32_MAX) mb.addTriangle(b, c, d);
                else if (b == UINT32_MAX) mb.addTriangle(a, c, d);
                else if (c == UINT32_MAX) mb.addTriangle(a, d, b);
                else mb.addTriangle(a, c, b);
            }
        }
    return mb.data();
}

MeshData buildPlowBank(float length, uint32_t seed)
{
    MeshBuilder mb;
    constexpr int nx = 9;
    const int nz = std::max(6, int(length / 0.3f));
    std::vector<uint32_t> idx(size_t(nx * nz));
    // u 0 (against the car) .. 1 (out toward the road), v 0..1 along. Thrown
    // up the car's flank: steep on the car side, a long slope to the road.
    auto height = [&](float u, float v) {
        const float rise = std::min(1.0f, u * 6.0f + 0.35f);
        const float fall = std::pow(std::clamp(1.0f - u, 0.0f, 1.0f), 0.8f);
        const float ends = std::min(1.0f, std::min(v, 1.0f - v) * 4.0f + 0.3f);
        const float lumps = 0.75f + 0.3f * valueNoise(v * length * 1.3f, u * 3.0f, seed) + 0.12f * valueNoise(v * length * 4.0f, u * 9.0f, seed + 5u);
        return rise * fall * ends * lumps;
    };
    for (int j = 0; j < nz; ++j)
        for (int i = 0; i < nx; ++i) {
            const float u = float(i) / float(nx - 1), v = float(j) / float(nz - 1);
            const float h = height(u, v);
            const float e = 0.02f;
            const float dhu = (height(std::min(u + e, 1.0f), v) - height(std::max(u - e, 0.0f), v)) / (2.0f * e);
            const float dhv = (height(u, std::min(v + e, 1.0f)) - height(u, std::max(v - e, 0.0f))) / (2.0f * e * length);
            Vertex vx{};
            vx.position = glm::vec3(u, h - 0.04f, (v - 0.5f) * length);
            vx.normal = glm::normalize(glm::vec3(-dhu, 1.0f, -dhv));
            // The road side grey-brown with grit and salt; whiter up the crest.
            const float grime = std::clamp(u * 1.3f - h * 0.6f, 0.0f, 1.0f) * (0.6f + 0.4f * valueNoise(v * 14.0f, u * 4.0f, seed + 9u));
            glm::vec3 c = glm::mix(glm::vec3(0.82f, 0.83f, 0.85f), glm::vec3(0.42f, 0.39f, 0.35f), grime);
            if (hashF(i, j, seed + 13u) < 0.07f)
                c *= 0.78f;
            vx.color = c;
            vx.material = float(Material::Plain);
            vx.layer = -1.0f;
            idx[size_t(j * nx + i)] = mb.vertex(vx);
        }
    for (int j = 0; j + 1 < nz; ++j)
        for (int i = 0; i + 1 < nx; ++i) {
            const uint32_t a = idx[size_t(j * nx + i)], b = idx[size_t(j * nx + i + 1)];
            const uint32_t c = idx[size_t((j + 1) * nx + i)], d = idx[size_t((j + 1) * nx + i + 1)];
            mb.addTriangle(a, c, b);
            mb.addTriangle(b, c, d);
        }
    return mb.data();
}

void stepCarSnow(float& depth, bool parkedLong, float speed, float snowRate, float groundDepth, float air, float dt)
{
    if (depth < 0.0f)
        depth = parkedLong ? groundDepth * 0.95f : 0.0f;
    // ~12 mm of fresh snow per mm of water; on a moving car most blows past.
    const float fall = std::max(snowRate, 0.0f) * 0.012f / 3600.0f * dt;
    if (speed > 0.7f) {
        // The cap creeps off: wind under its edges, lumps thrown at each stop.
        depth -= dt * (0.0012f + 0.00045f * speed);
        depth += fall * 0.3f;
    } else {
        depth += fall;
    }
    if (air > 0.0f) // melts about as the snow on the ground does in the open
        depth -= dt * air * 2.5e-6f;
    // Never far over what's lying beside it (a thaw takes both).
    depth = std::clamp(std::min(depth, groundDepth * 1.15f + 0.01f), 0.0f, 0.6f);
}

const redline::Mesh* CarSnowMeshes::cap(int model, float depth)
{
    if (depth < 0.012f || model < 0 || !m_models || size_t(model) >= m_models->size())
        return nullptr;
    if ((*m_models)[size_t(model)].bodyFar.empty())
        return nullptr; // (a supercar whose meshes aren't in yet: no cap to cache)
    int step = 0;
    for (int k = 1; k < int(kCarSnowSteps.size()); ++k)
        if (std::abs(kCarSnowSteps[size_t(k)] - depth) < std::abs(kCarSnowSteps[size_t(step)] - depth))
            step = k;
    const int key = model * 8 + step;
    auto it = m_caps.find(key);
    if (it == m_caps.end()) {
        const MeshData d = buildCarSnowCap((*m_models)[size_t(model)].bodyFar, kCarSnowSteps[size_t(step)], uint32_t(model) * 31u + 7u);
        it = m_caps.emplace(key, d.indices.empty() ? nullptr : std::make_unique<redline::Mesh>(d)).first;
    }
    return it->second.get();
}

const redline::Mesh* CarSnowMeshes::bank(int model)
{
    if (model < 0 || !m_models || size_t(model) >= m_models->size())
        return nullptr;
    auto it = m_banks.find(model);
    if (it == m_banks.end()) {
        const float len = std::max((*m_models)[size_t(model)].halfExtents.z * 2.0f * 0.95f, 1.5f);
        it = m_banks.emplace(model, std::make_unique<redline::Mesh>(buildPlowBank(len, uint32_t(model) * 13u + 1u))).first;
    }
    return it->second.get();
}

float CarSnowMeshes::bankHeight(float bermMM) { return std::min(bermMM / 500.0f * 7.0f, 1.2f) * 0.75f; }

} // namespace sandbox::weather
