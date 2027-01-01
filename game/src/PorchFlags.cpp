#include "PorchFlags.h"

#include "Random.h"
#include "ShyTown.h"
#include "Streets.h"
#include "World.h"
#include "WorldMeshes.h"
#include "weather/Holidays.h"

#include <redline/MeshBuilder.h>

#include <algorithm>
#include <cmath>
#include <functional>

namespace sandbox {

namespace wh = weather;
using redline::Material;
using redline::MeshBuilder;
using redline::MeshData;
using redline::Vertex;

namespace {

constexpr int kClothCols = 30; // drawn cells along the fly (near flags: the stars show)
constexpr int kClothRows = 26; // ... down the hoist (two a stripe)
constexpr int kStillCols = 10, kStillRows = 13; // far flags hanging still

// The cloth's colour at (u along the fly from the pole, v down from the top), sRGB.
glm::vec3 flagColour(FlagKind kind, float u, float v)
{
    const glm::vec3 white{0.93f, 0.92f, 0.9f};
    switch (kind) {
    case FlagKind::StarsAndStripes: {
        // 13 stripes, the union over the top seven at the hoist (0.76 of the
        // hoist wide on a 1.9:1 flag: 0.4 of a 3x5 flag's fly), 50 stars in 9 rows.
        const float cw = 0.4f, ch = 7.0f / 13.0f;
        if (u < cw && v < ch) {
            const float x = u / cw * 12.0f, y = v / ch * 10.0f; // star grid: x 1..11, y 1..9
            const int row = int(std::lround(y));
            if (row >= 1 && row <= 9) {
                const bool even = (row % 2) == 1; // rows 1,3,..9: six stars at x 1,3,..11; rows 2..8: five at 2,..10
                const int col = int(std::lround(x));
                if (col >= 1 && col <= 11 && (col % 2 == 1) == even && std::abs(x - float(col)) < 0.5f && std::abs(y - float(row)) < 0.5f)
                    return white;
            }
            return {0.05f, 0.12f, 0.33f};
        }
        return (int(v * 13.0f) % 2) == 0 ? glm::vec3(0.66f, 0.1f, 0.16f) : white;
    }
    case FlagKind::ShyTown: {
        // Shy Town's own: white, two sky-blue bars, three red stars between them.
        if ((v > 0.15f && v < 0.3f) || (v > 0.7f && v < 0.85f))
            return {0.5f, 0.75f, 0.92f};
        if (v > 0.4f && v < 0.6f)
            for (float c : {0.3f, 0.5f, 0.7f})
                if (std::abs(u - c) < 0.05f && std::abs(v - 0.5f) < 0.08f && std::abs(u - c) * 1.6f + std::abs(v - 0.5f) < 0.1f)
                    return {0.85f, 0.08f, 0.12f};
        return white;
    }
    case FlagKind::Rainbow: {
        static const glm::vec3 bands[6] = {{0.89f, 0.01f, 0.01f}, {1.0f, 0.55f, 0.0f}, {1.0f, 0.93f, 0.0f},
                                           {0.0f, 0.5f, 0.15f},   {0.0f, 0.3f, 1.0f},  {0.46f, 0.03f, 0.53f}};
        return bands[std::clamp(int(v * 6.0f), 0, 5)];
    }
    }
    return white;
}

// The flag's two faces as cells of flat colour, with their corners at `pos(u, v)`.
void emitFlag(std::vector<Vertex>& verts, std::vector<uint32_t>* idx, FlagKind kind, const std::function<glm::vec3(float, float)>& pos,
              const glm::vec3& origin, int kCols = kClothCols, int kRows = kClothRows)
{
    // Corner positions and normals first.
    static thread_local std::vector<glm::vec3> P, N;
    P.assign(size_t((kCols + 1) * (kRows + 1)), glm::vec3(0.0f));
    N.assign(P.size(), glm::vec3(0.0f));
    for (int j = 0; j <= kRows; ++j)
        for (int i = 0; i <= kCols; ++i)
            P[size_t(j * (kCols + 1) + i)] = pos(float(i) / kCols, float(j) / kRows) - origin;
    for (int j = 0; j <= kRows; ++j)
        for (int i = 0; i <= kCols; ++i) {
            const glm::vec3 du = P[size_t(j * (kCols + 1) + std::min(i + 1, kCols))] - P[size_t(j * (kCols + 1) + std::max(i - 1, 0))];
            const glm::vec3 dv = P[size_t(std::min(j + 1, kRows) * (kCols + 1) + i)] - P[size_t(std::max(j - 1, 0) * (kCols + 1) + i)];
            glm::vec3 n = glm::cross(dv, du);
            const float l = glm::length(n);
            N[size_t(j * (kCols + 1) + i)] = l > 1e-7f ? n / l : glm::vec3(0.0f, 0.0f, 1.0f);
        }
    for (int side = 0; side < 2; ++side) {
        const float s = side == 0 ? 1.0f : -1.0f;
        for (int j = 0; j < kRows; ++j)
            for (int i = 0; i < kCols; ++i) {
                // Seen from the back, the cloth shows the same print mirrored (it's dyed through).
                const glm::vec3 c = flagColour(kind, (float(i) + 0.5f) / kCols, (float(j) + 0.5f) / kRows);
                const uint32_t base = uint32_t(verts.size());
                const int corner[4][2] = {{i, j}, {i + 1, j}, {i + 1, j + 1}, {i, j + 1}};
                for (const auto& q : corner) {
                    const size_t k = size_t(q[1] * (kCols + 1) + q[0]);
                    Vertex vx{};
                    vx.position = P[k] + N[k] * (0.002f * s);
                    vx.normal = N[k] * s;
                    vx.color = c;
                    vx.material = float(Material::Plain);
                    vx.uv = glm::vec2(0.0f);
                    vx.layer = -1.0f;
                    verts.push_back(vx);
                }
                if (idx) {
                    if (side == 0)
                        idx->insert(idx->end(), {base, base + 1, base + 2, base, base + 2, base + 3});
                    else
                        idx->insert(idx->end(), {base, base + 2, base + 1, base, base + 3, base + 2});
                }
            }
    }
}

// A still flag hanging off its pole (far off, or before its cloth starts): down
// from the hoist with a few soft folds.
glm::vec3 hangingAt(const PorchFlags::Flag& f, float u, float v, float fly, float hoist)
{
    const glm::vec3 hoistPoint = f.top + f.down * (v * hoist);
    const glm::vec3 out{f.out.x, 0.0f, f.out.y};
    const glm::vec3 across = glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), out));
    const float s = u * fly;
    const float fold = 0.035f * std::sin(u * 14.0f + f.phase) * std::min(1.0f, s * 3.0f);
    return hoistPoint + out * (std::min(s, 0.12f) + 0.04f * v) + glm::vec3(0.0f, -std::max(0.0f, s - 0.12f), 0.0f) + across * fold;
}

} // namespace

float flagShare(int year, int day)
{
    // About one house in fifteen flies a flag all year. More go up from the week
    // before Memorial Day, the most for the Fourth, and stay till Labor Day;
    // a bump for Flag Day (14 June) and Veterans Day (11 November).
    float share = 0.065f;
    const int memorial = wh::dayOfYearOf(wh::memorialDay(year)), july4 = wh::dayOfYearOf({year, 7, 4}),
              labor = wh::dayOfYearOf(wh::laborDay(year)), vets = wh::dayOfYearOf({year, 11, 11});
    if (day >= memorial - 5 && day <= labor) {
        float k = day <= july4 ? 0.12f + 0.12f * float(day - (memorial - 5)) / float(july4 - (memorial - 5)) : 0.24f - 0.13f * float(day - july4) / float(labor - july4);
        if (day > july4 + 3)
            k = std::min(k, 0.14f);
        share += k;
    }
    if (std::abs(day - vets) <= 3)
        share += 0.07f;
    return share;
}

void PorchFlags::update(const World& world, const glm::vec3& view, float dayOfYear, float dt, int budget, const glm::vec3& wind, float wet)
{
    m_time += dt;
    const int day = int(std::floor(dayOfYear));
    const int year = wh::yearForDay(dayOfYear);
    if (day != m_day) {
        m_day = day;
        m_blocks.clear(); // who has a flag out changes with the day
        for (Cloth& c : m_cloth)
            c.used = false;
    }
    const glm::vec2 v{view.x, view.z};
    for (auto it = m_blocks.begin(); it != m_blocks.end();)
        it = glm::length(it->second.centre - v) > kRange + 120.0f ? m_blocks.erase(it) : std::next(it);
    // New blocks in range, nearest first.
    const int cx = world.blockX(view.x), cz = world.blockZ(view.z);
    const int reach = int(std::ceil(kRange / world.pitch())) + 1;
    std::vector<std::pair<float, std::pair<int, int>>> missing;
    for (int bz = cz - reach; bz <= cz + reach; ++bz)
        for (int bx = cx - reach; bx <= cx + reach; ++bx) {
            if (m_blocks.count({bx, bz}))
                continue;
            const glm::vec2 c = world.blockMin(bx, bz) + glm::vec2(world.settings().blockSize * 0.5f);
            const float d = glm::length(c - v);
            if (d < kRange + world.pitch())
                missing.push_back({d, {bx, bz}});
        }
    std::sort(missing.begin(), missing.end());
    const float share = flagShare(year, day);
    const int jun = wh::dayOfYearOf({year, 6, 1});
    const bool june = day >= jun && day < jun + 30;
    const weather::FlagCloth proto;
    for (size_t k = 0; k < missing.size() && int(k) < budget; ++k) {
        const auto [bx, bz] = missing[k].second;
        Block b;
        b.centre = world.blockMin(bx, bz) + glm::vec2(world.settings().blockSize * 0.5f);
        const BlockPlan plan = world.planBlock(bx, bz);
        MeshBuilder still;
        if (plan.coastTown == CoastTown::None)
            for (const Lot& lot : plan.lots) {
                if (!lot.house || lotRemoved(lot.seed))
                    continue;
                Random r(hashOf(lot.seed, 0x5114));
                const float keen = r.range(0.0f, 1.0f); // the year-rounders are the keenest
                if (keen > share)
                    continue;
                const HouseShape hs = houseShape(lot);
                const glm::vec2 centre{(lot.x0 + lot.x1) * 0.5f, (lot.z0 + lot.z1) * 0.5f};
                const float gaps[4] = {centre.y - plan.z0, plan.z1 - centre.y, centre.x - plan.x0, plan.x1 - centre.x};
                int side = 0;
                for (int q = 1; q < 4; ++q)
                    if (gaps[q] < gaps[side])
                        side = q;
                const glm::vec2 out = side == 0 ? glm::vec2(0, -1) : side == 1 ? glm::vec2(0, 1) : side == 2 ? glm::vec2(-1, 0) : glm::vec2(1, 0);
                const glm::vec2 along{-out.y, out.x};
                const float halfWall = out.y != 0.0f ? (hs.x1 - hs.x0) * 0.5f : (hs.z1 - hs.z0) * 0.5f;
                const glm::vec2 wallMid = out.y != 0.0f ? glm::vec2((hs.x0 + hs.x1) * 0.5f, out.y < 0.0f ? hs.z0 : hs.z1)
                                                        : glm::vec2(out.x < 0.0f ? hs.x0 : hs.x1, (hs.z0 + hs.z1) * 0.5f);
                const float y0 = streets::roadHeight(world, centre) + world.settings().kerbHeight;
                // On the wall beside the door, ~2.2 m up, the pole out and up at 45 degrees
                // (tipped a little along the wall).
                const float spot = r.range(0.35f, 0.75f) * (r.chance(0.5f) ? -1.0f : 1.0f);
                const glm::vec2 at = wallMid + along * (spot * halfWall) + out * 0.04f;
                Flag f;
                f.socket = {at.x, y0 + std::min(hs.eaves - 0.3f, 2.2f), at.y};
                const glm::vec3 poleDir = glm::normalize(glm::vec3(out.x, 1.0f, out.y) + glm::vec3(along.x, 0.0f, along.y) * (0.15f * spot));
                const float poleLen = 1.83f; // 6 ft
                f.top = f.socket + poleDir * (poleLen - 0.06f);
                f.down = -poleDir;
                f.out = out;
                f.phase = r.range(0.0f, 6.28f);
                const float rk = r.range(0.0f, 1.0f);
                f.kind = june && rk < 0.12f ? FlagKind::Rainbow : rk > 0.86f ? FlagKind::ShyTown : FlagKind::StarsAndStripes;
                // The pole (white aluminium), its gold ball, the bracket.
                {
                    MeshBuilder pole;
                    pole.cylinder({0.0f, 0.0f, 0.0f}, 0.0125f, poleLen, {0.88f, 0.88f, 0.86f}, Material::Metal, 8, false, false);
                    pole.ellipsoid({0.0f, poleLen + 0.03f, 0.0f}, glm::vec3(0.035f), {0.85f, 0.65f, 0.2f}, Material::Metal, 10, 6);
                    const glm::vec3 y = poleDir, x = glm::normalize(glm::cross(y, glm::vec3(out.x, 0.0f, out.y)) + glm::vec3(1e-4f));
                    const glm::mat3 rot(x, y, glm::cross(x, y));
                    still.append(pole.data(), rot, f.socket);
                    still.box(f.socket + glm::vec3(-0.04f, -0.08f, -0.04f) - glm::vec3(out.x, 0, out.y) * 0.02f,
                              f.socket + glm::vec3(0.04f, 0.06f, 0.04f) - glm::vec3(out.x, 0, out.y) * 0.02f, {0.12f, 0.12f, 0.12f}, Material::Metal);
                }
                b.flags.push_back(f);
            }
        MeshData flagsStill;
        for (const Flag& f : b.flags)
            emitFlag(flagsStill.vertices, &flagsStill.indices, f.kind,
                     [&](float u, float v) { return hangingAt(f, u, v, proto.fly, proto.hoist); }, glm::vec3(0.0f), kStillCols, kStillRows);
        // The flags hanging still (the near ones get swapped for their cloth when drawn).
        MeshData d = still.data();
        if (!b.flags.empty()) {
            if (m_meshes) {
                for (const Vertex& vx : d.vertices)
                    d.bounds.include(vx.position);
                b.still = d.indices.empty() ? nullptr : std::make_unique<redline::Mesh>(d);
                for (const Vertex& vx : flagsStill.vertices)
                    flagsStill.bounds.include(vx.position);
                b.hanging = std::make_unique<redline::Mesh>(flagsStill);
            }
        }
        m_blocks[{bx, bz}] = std::move(b);
    }

    // The nearest flags get real cloth.
    // (Whole blocks at a time: a block draws either its hanging flags or its cloth.)
    std::vector<std::pair<float, std::pair<std::pair<int, int>, int>>> near;
    for (auto& [key, b] : m_blocks) {
        float closest = 1e9f;
        for (const Flag& f : b.flags)
            closest = std::min(closest, glm::length(f.top - view));
        b.cloth = closest < kClothRange && int(near.size() + b.flags.size()) <= kMaxCloth;
        if (b.cloth)
            for (size_t i = 0; i < b.flags.size(); ++i)
                near.push_back({closest, {key, int(i)}});
    }
    for (Cloth& c : m_cloth)
        c.used = c.used && std::any_of(near.begin(), near.end(), [&](const auto& n) { return n.second.first == c.block && n.second.second == c.index; });
    for (const auto& n : near) {
        auto it = std::find_if(m_cloth.begin(), m_cloth.end(), [&](const Cloth& c) { return c.used && c.block == n.second.first && c.index == n.second.second; });
        if (it != m_cloth.end())
            continue;
        auto slot = std::find_if(m_cloth.begin(), m_cloth.end(), [](const Cloth& c) { return !c.used; });
        if (slot == m_cloth.end()) {
            m_cloth.emplace_back();
            slot = std::prev(m_cloth.end());
        }
        const Flag& f = m_blocks[n.second.first].flags[size_t(n.second.second)];
        slot->used = true;
        slot->block = n.second.first;
        slot->index = n.second.second;
        slot->kind = f.kind;
        slot->origin = f.top;
        slot->sim.hang(f.top, f.down, {f.out.x, 0.0f, f.out.y}, f.phase);
        // Settle it a moment in the wind before it's seen.
        for (int s = 0; s < 45; ++s)
            slot->sim.step(1.0f / 30.0f, wind * 0.6f, wet);
    }
    // Step them. The wind by a house: about 60% of the open wind at roof
    // height, with eddies (gusts and swings of direction every few seconds).
    for (Cloth& c : m_cloth) {
        if (!c.used)
            continue;
        const Flag& f = m_blocks[c.block].flags[size_t(c.index)];
        const float t = m_time + f.phase * 3.0f;
        const float gust = 1.0f + 0.28f * std::sin(t * 0.73f) + 0.17f * std::sin(t * 1.91f + 1.3f) + 0.1f * std::sin(t * 4.3f);
        const float swing = 0.25f * std::sin(t * 0.41f + 0.7f) + 0.12f * std::sin(t * 1.37f);
        const float cs = std::cos(swing), sn = std::sin(swing);
        const glm::vec3 w = glm::vec3(wind.x * cs - wind.z * sn, wind.y, wind.x * sn + wind.z * cs) * (0.6f * std::max(0.2f, gust));
        c.sim.step(dt, w, wet);
    }
}

void PorchFlags::draw(std::vector<redline::MeshInstance>& out, const glm::vec3& view)
{
    const weather::FlagCloth proto;
    for (auto& [key, b] : m_blocks) {
        if (b.still)
            out.push_back({b.still.get(), glm::mat3(1.0f), glm::vec3(0.0f)});
        if (b.hanging && !b.cloth)
            out.push_back({b.hanging.get(), glm::mat3(1.0f), glm::vec3(0.0f)});
        (void)key;
    }
    static thread_local std::vector<Vertex> verts;
    static thread_local std::vector<uint32_t> idx;
    for (Cloth& c : m_cloth) {
        if (!c.used || !m_meshes)
            continue;
        const auto& sim = c.sim;
        auto pos = [&](float u, float v) {
            const float x = u * float(weather::FlagCloth::kNx - 1), y = v * float(weather::FlagCloth::kNy - 1);
            const int i = std::min(int(x), weather::FlagCloth::kNx - 2), j = std::min(int(y), weather::FlagCloth::kNy - 2);
            const float fx = x - float(i), fy = y - float(j);
            return glm::mix(glm::mix(sim.at(i, j), sim.at(i + 1, j), fx), glm::mix(sim.at(i, j + 1), sim.at(i + 1, j + 1), fx), fy);
        };
        verts.clear();
        if (!c.mesh) {
            idx.clear();
            emitFlag(verts, &idx, c.kind, pos, c.origin);
            MeshData d;
            d.vertices = verts;
            d.indices = idx;
            for (const Vertex& vx : d.vertices)
                d.bounds.include(vx.position);
            d.bounds.include(glm::vec3(-2.5f));
            d.bounds.include(glm::vec3(2.5f));
            c.mesh = std::make_unique<redline::Mesh>(d, redline::MeshUsage::Dynamic);
        } else {
            emitFlag(verts, nullptr, c.kind, pos, c.origin);
            redline::Bounds bounds;
            bounds.include(glm::vec3(-2.5f));
            bounds.include(glm::vec3(2.5f));
            c.mesh->updateVertices(verts, bounds);
        }
        out.push_back({c.mesh.get(), glm::mat3(1.0f), c.origin});
    }
    (void)proto;
    (void)view;
}

size_t PorchFlags::flagCount() const
{
    size_t n = 0;
    for (const auto& [k, b] : m_blocks)
        n += b.flags.size();
    return n;
}

const std::vector<PorchFlags::Flag>* PorchFlags::flagsOf(int bx, int bz) const
{
    auto it = m_blocks.find({bx, bz});
    return it == m_blocks.end() ? nullptr : &it->second.flags;
}

int PorchFlags::clothCount() const
{
    return int(std::count_if(m_cloth.begin(), m_cloth.end(), [](const Cloth& c) { return c.used; }));
}

} // namespace sandbox
