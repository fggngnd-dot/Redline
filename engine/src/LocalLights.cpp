#include "redline/Renderer.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <glm/common.hpp>
#include <glm/geometric.hpp>

namespace redline {

namespace {
uint32_t bits(float f)
{
    uint32_t u;
    std::memcpy(&u, &f, 4);
    return u;
}
glm::uvec4 bits(const glm::vec4& v) { return {bits(v.x), bits(v.y), bits(v.z), bits(v.w)}; }
} // namespace

void Renderer::buildLightGrid(const std::vector<LocalLight>& localLights, const CameraView& camera, glm::ivec2 size,
                              const glm::vec3& origin, LightGrid& grid)
{
    using G = LightGrid;
    grid.rows.clear();
    grid.lights = grid.indices = 0;

    // The nearest kMaxLocalLights, counting from the edge of each one's reach.
    std::vector<std::pair<float, const LocalLight*>> order;
    order.reserve(localLights.size());
    for (const LocalLight& l : localLights)
        if (l.radius > 0.0f && (l.color.r > 0.0f || l.color.g > 0.0f || l.color.b > 0.0f))
            order.push_back({std::max(glm::length(l.position - camera.position) - l.radius - glm::length(l.lineHalf), 0.0f), &l});
    const size_t n = std::min(order.size(), kMaxLocalLights);
    std::partial_sort(order.begin(), order.begin() + std::ptrdiff_t(n), order.end(),
                      [](const auto& a, const auto& b) { return a.first < b.first; });

    // Which clusters each light touches (a conservative box: its depth
    // range, and the screen rectangle of its bounding box).
    struct Range {
        int x0, x1, y0, y1, z0, z1;
    };
    std::vector<Range> ranges;
    ranges.reserve(n);
    const float logScale = G::sliceScale();
    auto sliceOf = [&](float d) {
        if (d < G::kNear)
            return 0;
        return std::min(1 + int(std::floor(std::log(d / G::kNear) * logScale)), G::kSlices - 1);
    };
    const glm::mat4 viewProj = camera.projection * camera.view;
    std::vector<uint32_t> counts(G::kClusters, 0);
    for (size_t i = 0; i < n; ++i) {
        const LocalLight& l = *order[i].second;
        const glm::vec3 v = glm::vec3(camera.view * glm::vec4(l.position, 1.0f));
        // Line lights: a box round the whole line (r grows by its half length on every axis).
        const glm::vec3 ext = l.radius + glm::abs(l.lineHalf);
        const float depth = -v.z, r = l.radius + glm::length(l.lineHalf);
        Range rg{0, G::kTilesX - 1, 0, G::kTilesY - 1, sliceOf(std::max(depth - r, 0.0f)), 0};
        if (depth + r <= 0.0f) {
            ranges.push_back({1, 0, 1, 0, 1, 0}); // behind the camera: nowhere
            continue;
        }
        rg.z1 = sliceOf(depth + r);
        if (depth - r > 0.05f) {
            // Project the corners of its box; all are in front of the camera.
            glm::vec2 lo(1e9f), hi(-1e9f);
            for (int c = 0; c < 8; ++c) {
                const glm::vec3 p = l.position + glm::vec3((c & 1) ? ext.x : -ext.x, (c & 2) ? ext.y : -ext.y, (c & 4) ? ext.z : -ext.z);
                const glm::vec4 clip = viewProj * glm::vec4(p, 1.0f);
                if (clip.w <= 0.01f) { // a corner behind the camera after all: be safe
                    lo = glm::vec2(-1.0f);
                    hi = glm::vec2(1.0f);
                    break;
                }
                const glm::vec2 ndc = glm::vec2(clip) / clip.w;
                lo = glm::min(lo, ndc);
                hi = glm::max(hi, ndc);
            }
            if (hi.x < -1.0f || lo.x > 1.0f || hi.y < -1.0f || lo.y > 1.0f) {
                ranges.push_back({1, 0, 1, 0, 1, 0}); // off screen
                continue;
            }
            auto tile = [](float ndc, int tiles) {
                return std::clamp(int(std::floor((ndc * 0.5f + 0.5f) * float(tiles))), 0, tiles - 1);
            };
            rg.x0 = tile(lo.x, G::kTilesX);
            rg.x1 = tile(hi.x, G::kTilesX);
            rg.y0 = tile(lo.y, G::kTilesY);
            rg.y1 = tile(hi.y, G::kTilesY);
        }
        ranges.push_back(rg);
        for (int z = rg.z0; z <= rg.z1; ++z)
            for (int y = rg.y0; y <= rg.y1; ++y)
                for (int x = rg.x0; x <= rg.x1; ++x)
                    ++counts[size_t((z * G::kTilesY + y) * G::kTilesX + x)];
    }
    (void)size;

    // Lay out: light rows, cluster headers, then the index list.
    grid.lights = uint32_t(n);
    grid.headerRow = grid.lights * 3;
    grid.indexRow = grid.headerRow + uint32_t(G::kClusters + 3) / 4;
    std::vector<uint32_t> first(G::kClusters);
    uint32_t total = 0;
    for (int c = 0; c < G::kClusters; ++c) {
        first[size_t(c)] = total;
        counts[size_t(c)] = std::min({counts[size_t(c)], 4095u, (1u << 20) - 1 - total}); // headers hold 20 + 12 bits
        total += counts[size_t(c)];
    }
    grid.indices = total;
    grid.rows.assign(grid.indexRow + (total + 3) / 4 + 1, glm::uvec4(0));
    for (size_t i = 0; i < n; ++i) {
        const LocalLight& l = *order[i].second;
        grid.rows[i * 3 + 0] = bits(glm::vec4(l.position - origin, l.radius));
        const bool line = l.lineHalf != glm::vec3(0.0f);
        grid.rows[i * 3 + 1] = bits(glm::vec4(l.color, line ? -3.0f : l.cosOuter));
        // (A point light has no direction: its row carries the halo instead, in x.)
        const bool point = !line && l.cosOuter <= -1.5f;
        grid.rows[i * 3 + 2] = line    ? bits(glm::vec4(l.lineHalf, 0.0f))
                               : point ? bits(glm::vec4(std::clamp(l.halo, 0.0f, 1.0f), 0.0f, 0.0f, l.cosInner))
                                       : bits(glm::vec4(glm::normalize(l.direction + glm::vec3(0.0f, 1e-6f, 0.0f)), l.cosInner));
    }
    std::vector<uint32_t> fill(G::kClusters, 0);
    auto index = [&](uint32_t at) -> uint32_t& { return grid.rows[grid.indexRow + at / 4][int(at % 4)]; };
    for (size_t i = 0; i < n; ++i) {
        const Range& rg = ranges[i];
        for (int z = rg.z0; z <= rg.z1; ++z)
            for (int y = rg.y0; y <= rg.y1; ++y)
                for (int x = rg.x0; x <= rg.x1; ++x) {
                    const size_t c = size_t((z * G::kTilesY + y) * G::kTilesX + x);
                    if (fill[c] < counts[c])
                        index(first[c] + fill[c]++) = uint32_t(i);
                }
    }
    for (int c = 0; c < G::kClusters; ++c)
        grid.rows[grid.headerRow + uint32_t(c) / 4][c % 4] = (first[size_t(c)] << 12) | fill[size_t(c)];
}

void Renderer::packBlackouts(glm::vec4* areas, float* levels) const
{
    for (size_t i = 0; i < kMaxBlackouts; ++i) {
        areas[i] = glm::vec4(0.0f);
        levels[i] = 0.0f;
    }
    for (size_t i = 0; i < blackouts.size() && i < kMaxBlackouts; ++i) {
        areas[i] = glm::vec4(blackouts[i].min, blackouts[i].max);
        levels[i] = std::clamp(blackouts[i].level, 0.0f, 1.0f);
    }
}

} // namespace redline
