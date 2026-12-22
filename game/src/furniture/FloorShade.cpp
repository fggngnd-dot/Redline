#include "furniture/FloorShade.h"

#include <algorithm>
#include <cmath>

namespace sandbox::furniture {

redline::MeshData floorShade(const std::vector<ShadeTriangle>& piece)
{
    redline::MeshData out;
    glm::vec3 lo(1e9f), hi(-1e9f);
    for (const ShadeTriangle& t : piece)
        for (const glm::vec3& p : {t.a, t.b, t.c}) {
            lo = glm::min(lo, p);
            hi = glm::max(hi, p);
        }
    if (piece.empty() || lo.y > 0.25f || lo.y < -0.1f || hi.y - lo.y < 0.05f) // hangs on a wall, or lies flat like a rug
        return out;

    // Things that stand on tables get a narrow margin, so it doesn't stick out past the edge.
    const bool small = std::max(hi.x - lo.x, hi.z - lo.z) < 0.45f && hi.y - lo.y < 0.75f;
    const float side = small ? 0.06f : 0.30f, back = small ? 0.06f : 0.08f;
    const glm::vec2 from(lo.x - side, lo.z - back), to(hi.x + side, hi.z + side);

    // The piece as columns of matter, 2 cm across: each keeps its lowest and highest point below 1 m. (What is
    // between those is taken as solid: from the floor you can't see over a seat into the back anyway.)
    const float cell = std::max({0.02f, (to.x - from.x) / 160.0f, (to.y - from.y) / 160.0f});
    const int nx = int(std::ceil((to.x - from.x) / cell)), nz = int(std::ceil((to.y - from.y) / cell));
    std::vector<float> low(size_t(nx * nz), 1e9f), high(size_t(nx * nz), -1e9f);
    for (const ShadeTriangle& t : piece) {
        const float reach = std::max({glm::length(t.b - t.a), glm::length(t.c - t.a), glm::length(t.c - t.b)});
        const int n = std::clamp(int(std::ceil(reach / (cell * 0.7f))), 1, 200);
        for (int i = 0; i <= n; ++i)
            for (int j = 0; j <= n - i; ++j) {
                const glm::vec3 p = t.a + (t.b - t.a) * (float(i) / float(n)) + (t.c - t.a) * (float(j) / float(n));
                if (p.y > 1.0f)
                    continue;
                const size_t k = size_t(std::clamp(int((p.z - from.y) / cell), 0, nz - 1) * nx + std::clamp(int((p.x - from.x) / cell), 0, nx - 1));
                low[k] = std::min(low[k], p.y);
                high[k] = std::max(high[k], p.y);
            }
    }

    // At points 4 cm apart: how much of the light from above is kept out, counting near things most.
    const float step = std::max(small ? 0.02f : 0.04f, cell);
    const int px = int(std::ceil((to.x - from.x) / step)) + 1, pz = int(std::ceil((to.y - from.y) / step)) + 1;
    constexpr int kTurns = 12, kRises = 4;
    constexpr float kReach = 0.7f;
    std::vector<float> dark(size_t(px * pz), 0.0f);
    for (int j = 0; j < pz; ++j)
        for (int i = 0; i < px; ++i) {
            const glm::vec2 p(std::min(from.x + float(i) * step, to.x), std::min(from.y + float(j) * step, to.y));
            float shut = 0.0f;
            for (int a = 0; a < kTurns; ++a)
                for (int r = 0; r < kRises; ++r) {
                    // Spread evenly over what a floor sees of the room (cosine-weighted).
                    const float across = std::sqrt((float(r) + 0.5f) / float(kRises)), up = std::sqrt(1.0f - across * across);
                    const float turn = (float(a) + 0.5f * float(r & 1)) * 6.2831853f / float(kTurns);
                    const glm::vec2 d(std::cos(turn) * across, std::sin(turn) * across);
                    for (float t = cell * 0.5f; t < kReach; t += cell / std::max(across, 0.35f)) {
                        const glm::vec2 q = p + d * t;
                        const int x = int(std::floor((q.x - from.x) / cell)), z = int(std::floor((q.y - from.y) / cell));
                        if (x < 0 || z < 0 || x >= nx || z >= nz)
                            break;
                        const size_t k = size_t(z * nx + x);
                        const float y = up * t;
                        if (y >= low[k] - cell && y <= high[k]) {
                            shut += 1.0f - t / kReach;
                            break;
                        }
                    }
                }
            // Runs out to nothing at the sheet's edges.
            const float edge = std::min({p.x - from.x, to.x - p.x, to.y - p.y}) / side, rear = (p.y - from.y) / back;
            const float ends = std::clamp(std::min(edge, rear), 0.0f, 1.0f);
            dark[size_t(j * px + i)] = shut / float(kTurns * kRises) * ends * ends * (3.0f - 2.0f * ends);
        }

    std::vector<int> index(size_t(px * pz), -1);
    auto vertex = [&](int i, int j) {
        int& v = index[size_t(j * px + i)];
        if (v < 0) {
            v = int(out.vertices.size());
            redline::Vertex x{};
            x.position = {std::min(from.x + float(i) * step, to.x), 0.004f, std::min(from.y + float(j) * step, to.y)};
            x.normal = {0.0f, 1.0f, 0.0f};
            x.color = glm::vec3(1.0f);
            x.material = float(uint32_t(redline::Material::Glass));
            x.uv = {dark[size_t(j * px + i)], 0.0f};
            out.vertices.push_back(x);
            out.bounds.include(x.position);
        }
        return uint32_t(v);
    };
    for (int j = 0; j + 1 < pz; ++j)
        for (int i = 0; i + 1 < px; ++i) {
            const float most = std::max({dark[size_t(j * px + i)], dark[size_t(j * px + i + 1)], dark[size_t((j + 1) * px + i)], dark[size_t((j + 1) * px + i + 1)]});
            if (most < 0.01f)
                continue;
            const uint32_t a = vertex(i, j), b = vertex(i, j + 1), c = vertex(i + 1, j + 1), d = vertex(i + 1, j);
            out.indices.insert(out.indices.end(), {a, b, c, a, c, d});
        }
    return out;
}

} // namespace sandbox::furniture
