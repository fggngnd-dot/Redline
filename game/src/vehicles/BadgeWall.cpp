#include "BadgeWall.h"

#include "Badges.h"

#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>

namespace sandbox {

namespace {

void box(redline::MeshData& m, glm::vec3 lo, glm::vec3 hi, glm::vec3 colour)
{
    const glm::vec3 c[8] = {{lo.x, lo.y, lo.z}, {hi.x, lo.y, lo.z}, {hi.x, hi.y, lo.z}, {lo.x, hi.y, lo.z},
                            {lo.x, lo.y, hi.z}, {hi.x, lo.y, hi.z}, {hi.x, hi.y, hi.z}, {lo.x, hi.y, hi.z}};
    const int f[6][4] = {{4, 5, 6, 7}, {1, 0, 3, 2}, {0, 4, 7, 3}, {5, 1, 2, 6}, {3, 7, 6, 2}, {0, 1, 5, 4}};
    const glm::vec3 n[6] = {{0, 0, 1}, {0, 0, -1}, {-1, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, -1, 0}};
    for (int k = 0; k < 6; ++k) {
        const uint32_t base = uint32_t(m.vertices.size());
        for (int i = 0; i < 4; ++i) {
            redline::Vertex v{};
            v.position = c[f[k][i]];
            v.normal = n[k];
            v.color = colour;
            v.material = float(redline::Material::Plain);
            v.layer = -1.0f;
            m.vertices.push_back(v);
            m.bounds.include(v.position);
        }
        for (uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u})
            m.indices.push_back(base + i);
    }
}

} // namespace

redline::MeshData buildBadgeWall()
{
    redline::MeshData m;
    const std::vector<std::string> makes = badges::makes();
    if (makes.empty())
        return m;
    constexpr float kCell = 0.34f, kBadge = 0.24f, kRow = 0.36f;
    constexpr int kPerRow = 7, kBlocks = 3;
    const int rows = (int(makes.size()) + kBlocks - 1) / kBlocks;
    const float blockW = kPerRow * kCell + 0.3f;
    const float wallW = kBlocks * blockW + 0.2f, wallH = rows * kRow + 0.4f;
    const float foot = 0.25f;
    box(m, {-wallW * 0.5f, 0.0f, -0.08f}, {wallW * 0.5f, foot + wallH, 0.0f}, {0.035f, 0.037f, 0.042f});
    for (size_t i = 0; i < makes.size(); ++i) {
        const int block = int(i) / rows, row = int(i) % rows;
        const float x0 = -wallW * 0.5f + 0.25f + block * blockW + kCell * 0.5f;
        const float y = foot + wallH - 0.2f - (row + 0.5f) * kRow;
        // A thin lighter strip under each make's row.
        box(m, {x0 - kCell * 0.5f, y - kRow * 0.5f + 0.01f, 0.0f}, {x0 + (kPerRow - 0.5f) * kCell, y - kRow * 0.5f + 0.02f, 0.01f},
            {0.25f, 0.25f, 0.27f});
        const std::vector<std::string> names = badges::names(makes[i]);
        std::vector<std::pair<int, badges::Kind>> cells;
        static const std::pair<const char*, int> kEras[] = {{"classic", 1930}, {"chrome", 1960}, {"plastic", 1980}, {"jewel", 2000}, {"flat", 2022}};
        for (const auto& [era, year] : kEras)
            if (std::find(names.begin(), names.end(), std::string("badge-") + era) != names.end())
                cells.push_back({year, badges::Kind::Nose});
        cells.push_back({2022, badges::Kind::Cap});
        int c = 0;
        for (const auto& [year, kind] : cells) {
            const float x = x0 + float(c++) * kCell;
            badges::append(m, makes[i], year, kind, {x, y, 0.0f}, {0, 0, 1}, {0, 1, 0}, kind == badges::Kind::Cap ? kBadge * 0.8f : kBadge);
        }
        // One model's lettering after them, across the rest of the row (no taller than a badge's lettering).
        for (const std::string& n : names)
            if (n.rfind("word-", 0) == 0 && c < kPerRow) {
                const int year = std::atoi(n.c_str() + 5);
                const std::string text = n.substr(10);
                const redline::MeshData* w = badges::mesh(makes[i], year, badges::Kind::Word, text);
                const float aspect = w ? std::max(0.05f, w->bounds.max.y - w->bounds.min.y) : 0.2f;
                const float width = std::min((kPerRow - c) * kCell * 0.85f, 0.1f / aspect);
                const float x = x0 + (float(c) - 0.5f) * kCell + width * 0.5f + 0.04f;
                badges::append(m, makes[i], year, badges::Kind::Word, {x, y, 0.0f}, {0, 0, 1}, {0, 1, 0}, width, text);
                break;
            }
    }
    return m;
}

} // namespace sandbox
