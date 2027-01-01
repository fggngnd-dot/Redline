#include "destruction/DestructionView.h"
#include "destruction/Facades.h"
#include "fx/SmokeColumn.h"
#include "Surfaces.h"
#include <cstdio>
#include <cstdlib>

#include "Random.h"

#include <redline/MeshBuilder.h>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <map>
#include <set>
#include <tuple>

namespace sandbox::destruction {

using redline::Material;
using redline::MeshBuilder;
using redline::MeshData;
using redline::MeshInstance;
using redline::Vertex;

DestructionView::DestructionView()
{
    for (size_t m = 0; m < size_t(StructMat::Count); ++m) {
        MeshBuilder mb;
        mb.ellipsoid({0.0f, 0.0f, 0.0f}, {0.5f, 0.4f, 0.5f}, materialInfo(StructMat(m)).dust, Material::Plain, 12, 8);
        m_dust[m] = std::make_unique<redline::Mesh>(mb.data());
    }
    {
        MeshBuilder mb; // a tongue of flame (as on burning cars)
        mb.ellipsoid({0.0f, 0.5f, 0.0f}, {0.5f, 0.55f, 0.5f}, {1.0f, 0.4f, 0.07f}, Material::Emissive, 10, 8);
        m_flame = std::make_unique<redline::Mesh>(mb.data());
    }
    {
        MeshBuilder mb;
        mb.ellipsoid({0.0f, 0.35f, 0.0f}, {0.4f, 0.38f, 0.4f}, {1.0f, 0.75f, 0.32f}, Material::Emissive, 10, 8);
        m_flameCore = std::make_unique<redline::Mesh>(mb.data());
    }
    {
        // Smoke from synthetics is black; from a smouldering or knocked-down
        // room, grey-white (steam and pyrolysis).
        MeshBuilder mb;
        mb.ellipsoid({0.0f, 0.0f, 0.0f}, {0.5f, 0.42f, 0.5f}, {0.05f, 0.05f, 0.055f}, Material::Plain, 12, 8);
        m_smokeBlack = std::make_unique<redline::Mesh>(mb.data());
    }
    {
        MeshBuilder mb;
        mb.ellipsoid({0.0f, 0.0f, 0.0f}, {0.5f, 0.42f, 0.5f}, {0.42f, 0.42f, 0.43f}, Material::Plain, 12, 8);
        m_smokeGrey = std::make_unique<redline::Mesh>(mb.data());
    }
}

DestructionView::~DestructionView() = default;

MeshData DestructionView::chunkMesh(const Structure& s, const std::vector<int>& chunks, const std::vector<glm::vec3>& offsets,
                                    const glm::quat& rotation)
{
    MeshData out;
    const glm::mat3 rot = glm::mat3_cast(rotation);
    for (size_t k = 0; k < chunks.size(); ++k) {
        const Chunk& c = s.chunks()[size_t(chunks[k])];
        const Element& el = s.spec().elements[size_t(c.element)];
        const glm::vec3 offset = k < offsets.size() ? offsets[k] : glm::vec3(0.0f);
        for (const Face& f : c.cell.faces) {
            const bool cut = isCut(f.tag) || f.tag >= int(el.skins.size());
            const Skin& skin = cut ? el.core : el.skins[size_t(f.tag)];
            // Broken faces: the material's core colour under the skin's tint, a little darker.
            glm::vec3 tint = cut ? skin.tint * materialInfo(c.mat).core * 1.25f : skin.tint;
            if (c.charred > 0.01f) {
                // Fire: paint browns and blisters, then everything goes to soot.
                const float ch = c.charred;
                tint = glm::mix(tint, tint * glm::vec3(0.55f, 0.42f, 0.32f), std::min(1.0f, ch / 0.35f));
                tint = glm::mix(tint, glm::vec3(0.03f, 0.028f, 0.026f), std::clamp((ch - 0.25f) / 0.75f, 0.0f, 1.0f) * 0.92f);
            }
            const glm::vec3 n = rot * f.n;
            const auto base = uint32_t(out.vertices.size());
            for (const glm::vec3& p : f.points) {
                Vertex v;
                v.position = rot * (p - c.centroid) + offset;
                v.normal = n;
                v.color = tint;
                v.material = float(int(skin.material));
                v.uv = MeshBuilder::planarUV(p, f.n);
                v.layer = float(skin.texture);
                out.vertices.push_back(v);
                out.bounds.include(v.position);
            }
            for (uint32_t i = 1; i + 1 < uint32_t(f.points.size()); ++i)
                out.indices.insert(out.indices.end(), {base, base + i, base + i + 1});
        }
    }
    return out;
}

void DestructionView::puff(const glm::vec3& at, const glm::vec3& velocity, float size, float growth, float life, float opacity,
                           StructMat mat, const glm::vec3& dust)
{
    if (m_puffs.size() >= kMaxPuffs) {
        // The oldest goes (it's the faintest).
        auto oldest = std::max_element(m_puffs.begin(), m_puffs.end(),
                                       [](const Puff& a, const Puff& b) { return a.age / a.life < b.age / b.life; });
        *oldest = m_puffs.back();
        m_puffs.pop_back();
    }
    Puff p;
    p.position = at;
    p.velocity = velocity;
    p.size = size;
    p.growth = growth;
    p.life = life;
    p.opacity = opacity;
    p.colour = int(mat);
    p.dust = dust;
    p.turn = float(m_seed % 628u) * 0.01f;
    m_puffs.push_back(p);
}

void DestructionView::addEvents(const std::vector<DestructionEvent>& events)
{
    for (const DestructionEvent& e : events) {
        Random r(hashOf(m_seed++, 77));
        auto jitter = [&](float a) { return glm::vec3(r.range(-a, a), r.range(0.0f, a), r.range(-a, a)); };
        switch (e.kind) {
        case DestructionEvent::Kind::Wake: break;
        case DestructionEvent::Kind::Creak:
            puff(e.position, glm::vec3(0.0f, -0.4f, 0.0f), 0.35f, 0.25f, 3.0f, 0.25f, e.mat);
            break;
        case DestructionEvent::Kind::Snap:
            puff(e.position, jitter(0.6f), 0.6f, 0.5f, 4.0f, 0.4f, e.mat);
            break;
        case DestructionEvent::Kind::Smash:
            for (int i = 0; i < 2; ++i)
                puff(e.position + jitter(0.3f), jitter(1.5f), 0.8f, 0.9f, 5.0f, 0.5f, e.mat, e.dust);
            break;
        case DestructionEvent::Kind::Land: {
            const int n = std::clamp(int(e.size / 600.0f), 1, 6);
            // Hero collapses land hundreds of tonnes at once: bigger, wider clouds.
            const float big = std::clamp(std::cbrt(e.size / 20000.0f), 1.0f, 5.0f);
            for (int i = 0; i < n; ++i) {
                const glm::vec3 out = glm::vec3(r.range(-1.0f, 1.0f), 0.0f, r.range(-1.0f, 1.0f));
                puff(e.position + out * 0.6f * big * big, out * r.range(1.0f, 3.0f) * big + glm::vec3(0, 0.4f, 0), (1.0f + 0.25f * float(n)) * big,
                     1.2f * big, 9.0f * (0.7f + 0.3f * big), 0.55f, e.mat);
            }
            break;
        }
        case DestructionEvent::Kind::Collapse: {
            // The collapse cloud: a ring that rolls out low along the street and hangs
            // (scaled up for a 150 m cooling tower: a cloud that swallows the plant).
            const float big = std::clamp(e.size / 12.0f, 1.0f, 6.0f), fast = std::sqrt(big);
            const int n = 28;
            for (int i = 0; i < n; ++i) {
                const float a = float(i) / float(n) * 6.2831853f + r.range(-0.1f, 0.1f);
                const glm::vec3 dir{std::cos(a), 0.0f, std::sin(a)};
                puff(e.position + dir * e.size * 0.35f + glm::vec3(0.0f, 1.0f, 0.0f), dir * r.range(3.0f, 6.5f) * fast + glm::vec3(0, 0.3f, 0),
                     3.0f * big, 1.6f * big, 22.0f * (big > 1.0f ? 1.6f : 1.0f), 0.65f, e.mat);
            }
            const int column = 8 + int(4.0f * (big - 1.0f)); // a hero's cloud also boils up high
            for (int i = 0; i < column; ++i)
                puff(e.position + jitter(e.size * 0.3f) + glm::vec3(0.0f, 2.0f * big, 0.0f), glm::vec3(0.0f, r.range(0.8f, 2.0f) * fast, 0.0f),
                     4.0f * big, 1.2f * big, 26.0f * (big > 1.0f ? 1.6f : 1.0f), 0.6f, e.mat);
            break;
        }
        case DestructionEvent::Kind::Splash: {
            // Half a million litres hitting the yard: a low white surge rolling out
            // and spray thrown up off it.
            for (int i = 0; i < 24; ++i) {
                const float a = float(i) / 24.0f * 6.2831853f + r.range(-0.12f, 0.12f);
                const glm::vec3 dir{std::cos(a), 0.0f, std::sin(a)};
                puff(e.position + dir * 3.0f + glm::vec3(0.0f, 1.0f, 0.0f), dir * r.range(7.0f, 12.0f) + glm::vec3(0.0f, r.range(1.0f, 4.0f), 0.0f),
                     3.5f, 2.2f, 5.0f, 0.5f, StructMat::Concrete);
            }
            break;
        }
        case DestructionEvent::Kind::SteelGroan: // flakes of old paint and rust shaken off the girders
            puff(e.position, glm::vec3(0.0f, -0.6f, 0.0f), 0.3f, 0.3f, 3.5f, 0.2f, StructMat::Concrete);
            break;
        case DestructionEvent::Kind::SteelSnap:
            for (int i = 0; i < 2; ++i)
                puff(e.position + jitter(0.4f), jitter(1.2f), 0.7f, 0.7f, 4.5f, 0.35f, StructMat::Concrete);
            break;
        case DestructionEvent::Kind::SteelLand: {
            // Old ballast dust, rust and the street's grit thrown up where the steel came down.
            const float big = std::clamp(std::cbrt(e.size / 8000.0f), 0.6f, 3.0f);
            for (int i = 0; i < 4; ++i) {
                const glm::vec3 out = glm::vec3(r.range(-1.0f, 1.0f), 0.0f, r.range(-1.0f, 1.0f));
                puff(e.position + out * big, out * r.range(1.5f, 4.0f) * big + glm::vec3(0, 0.5f, 0), 1.2f * big, 1.0f * big, 8.0f, 0.5f,
                     StructMat::Concrete);
            }
            break;
        }
        default: break; // fire events: drawn from the fire's own state
        }
    }
}

void DestructionView::clear()
{
    m_glass.clear();
    m_marks.reset();
    m_marksVersion = ~0u;
    m_puffs.clear();
    m_built.clear();
    m_pieceMeshes.clear();
}

void DestructionView::update(float dt, const glm::vec3& wind)
{
    m_wind = wind;
    m_glass.update(dt);
    for (size_t i = 0; i < m_puffs.size();) {
        Puff& p = m_puffs[i];
        p.age += dt;
        if (p.age >= p.life) {
            p = m_puffs.back();
            m_puffs.pop_back();
            continue;
        }
        // Dust is heavy: it slows quickly, drifts with the wind, sinks a little.
        p.velocity *= std::exp(-1.1f * dt);
        p.velocity += (wind * 0.35f - p.velocity * 0.0f) * dt + glm::vec3(0.0f, -0.05f, 0.0f) * dt;
        p.position += p.velocity * dt;
        p.position.y = std::max(p.position.y, p.size * 0.3f - 0.5f);
        p.size += p.growth * dt * std::exp(-p.age * 0.15f);
        ++i;
    }
}

namespace {

float hash01(float x)
{
    const float s = std::sin(x * 12.9898f) * 43758.5453f;
    return s - std::floor(s);
}

// How hard a room is burning, for the eye (0 .. 1).
float roomBurn(const FireRoom& r)
{
    switch (r.stage) {
    case FireStage::Incipient: return 0.0f;
    case FireStage::Growth: {
        const float t = std::min(1.0f, r.stageTime / std::max(1.0f, r.growTime));
        return 0.75f * t * t;
    }
    case FireStage::FullyDeveloped: return r.hosed > 1.0f ? 0.55f : 1.0f;
    case FireStage::Decay: return std::max(0.0f, 0.4f - r.stageTime / 900.0f);
    default: return 0.0f;
    }
}

} // namespace

void DestructionView::drawFires(const DestructionSystem& system, const glm::vec3& viewPos, float time, std::vector<MeshInstance>& out,
                                std::vector<redline::LocalLight>* lights)
{
    struct Glow {
        redline::LocalLight light;
        float distance;
    };
    std::vector<Glow> glows;
    const glm::vec3 up{0.0f, 1.0f, 0.0f};
    const glm::vec2 wind2{m_wind.x, m_wind.z};
    struct Vent {
        glm::vec3 centre{0.0f}, out{0.0f, 1.0f, 0.0f};
        glm::vec2 size{0.0f}; // a window's (0: a hole in the roof)
    };
    int puffBudget = 0;
    // One room: flames out of its windows, its glow, its smoke.
    auto drawRoom = [&](const FireRoom& r, std::vector<Vent> vents, bool openTop, float rs) {
        const float burn = roomBurn(r);
        if (openTop)
            vents.push_back({{(r.lo.x + r.hi.x) * 0.5f, r.hi.y + 0.6f, (r.lo.z + r.hi.z) * 0.5f}, up, glm::vec2(0.0f)});
        if (vents.empty())
            vents.push_back({{(r.lo.x + r.hi.x) * 0.5f, r.hi.y, (r.lo.z + r.hi.z) * 0.5f}, up, glm::vec2(0.0f)});
        auto ventAt = [&](const Vent& v) { return v.centre + glm::vec3(0.0f, v.size.y * 0.3f, 0.0f); };

        // Flames: rolling out of the top of each window, licking up the wall.
        if (burn > 0.25f && (r.windowsOut || openTop)) {
            for (size_t v = 0; v < vents.size(); ++v) {
                const bool roof = vents[v].out.y > 0.5f;
                if (!roof && !r.windowsOut)
                    continue;
                const glm::vec3 outDir = vents[v].out;
                const int tongues = roof ? 5 : 3;
                for (int i = 0; i < tongues; ++i) {
                    const float k = float(i) + float(v) * 7.0f;
                    const float flick = 0.7f + 0.4f * std::sin(time * (7.0f + k * 1.1f) + k * 2.3f + rs);
                    const float h = (roof ? 2.6f : 1.4f) * (0.5f + burn) * flick * (0.7f + 0.5f * hash01(k + rs));
                    const float wdt = (roof ? 1.8f : 0.9f) * (0.6f + 0.5f * burn);
                    const glm::vec3 side = roof ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::normalize(glm::cross(up, outDir));
                    const float spread = (hash01(k * 1.7f + rs) - 0.5f) * (roof ? 3.0f : 0.8f);
                    const glm::vec3 base = ventAt(vents[v]) + side * spread + outDir * (roof ? 0.0f : 0.35f) +
                                           (roof ? glm::vec3(0.0f, 0.0f, (hash01(k * 2.9f + rs) - 0.5f) * 3.0f) : glm::vec3(0.0f));
                    // Up the wall, leaning out and with the wind.
                    glm::vec3 axis = glm::normalize(up + (roof ? glm::vec3(0.0f) : outDir * 0.45f) + glm::vec3(wind2.x, 0.0f, wind2.y) * 0.04f);
                    const glm::vec3 a = glm::normalize(glm::cross(axis, side));
                    // Baked flames where they're loaded (as the car fires), leaning out of the window.
                    if (fx::drawFireCard(roof ? fx::FireSim::Engine : fx::FireSim::Licks, base - outDir * (roof ? 0.0f : 0.2f),
                                         h / (2.0f * fx::fireSimWidth(roof ? fx::FireSim::Engine : fx::FireSim::Licks)) * 1.3f,
                                         k * 6.1f + rs * 3.0f, i % 2 == 1, axis - up, 0.92f, 2.4f, viewPos, time, out))
                        continue;
                    const glm::mat3 m(side * wdt, axis * h, a * wdt * 0.7f);
                    out.push_back({m_flame.get(), m, base});
                    out.push_back({m_flameCore.get(), m * 0.75f, base});
                }
            }
        }
        // The glow in the room, seen through the windows.
        if (burn > 0.05f && !vents.empty()) {
            const glm::vec3 at = vents[0].out.y > 0.5f ? ventAt(vents[0]) : ventAt(vents[0]) + vents[0].out * 1.2f;
            const float flick = 0.85f + 0.15f * std::sin(time * 11.0f + rs) * std::sin(time * 4.3f + rs * 2.0f);
            Glow g;
            g.light.position = at;
            g.light.radius = 10.0f + 14.0f * burn;
            g.light.color = glm::vec3(1.0f, 0.42f, 0.11f) * (40.0f + 160.0f * burn) * flick;
            g.distance = glm::length(at - viewPos);
            glows.push_back(g);
            if (r.stage != FireStage::FullyDeveloped)
                for (const Vent& o : vents)
                    if (o.out.y < 0.5f && o.size.x > 0.0f) {
                        const glm::vec3 side = glm::normalize(glm::cross(up, o.out));
                        const glm::mat3 m(side * o.size.x * 0.55f, up * o.size.y * 0.35f * (0.5f + burn), o.out * 0.15f);
                        out.push_back({m_flameCore.get(), m, o.centre - o.out * 0.6f - glm::vec3(0.0f, o.size.y * 0.35f, 0.0f)});
                    }
        }
        // Smoke: grey wisps from the incipient fire, banking down and
        // pouring out the window tops, black and heavy once it's going.
        const bool black = r.stage == FireStage::FullyDeveloped || (r.stage == FireStage::Growth && burn > 0.15f);
        const float thick = r.stage == FireStage::Incipient ? 0.25f : black ? 0.6f + 0.6f * burn : 0.45f;
        if (fx::smokeColumnReady()) {
            // A column from each vent (fx/SmokeColumn): out of the window top and up the wall,
            // black and lit orange at its foot by the flames once it's going.
            for (size_t v = 0; v < vents.size() && puffBudget > 0; ++v, puffBudget -= 7) {
                const bool roof = vents[v].out.y > 0.5f;
                const glm::vec3 outDir = roof ? glm::vec3(0.0f) : vents[v].out;
                fx::SmokeColumn col;
                col.base = ventAt(vents[v]) + outDir * 0.5f + glm::vec3(0.0f, roof ? 0.4f : vents[v].size.y * 0.2f, 0.0f);
                col.width = roof ? 2.2f : std::max(0.9f, vents[v].size.x * 0.7f);
                col.thickness = std::min(1.0f, thick);
                col.glow = burn > 0.25f && (r.windowsOut || roof) ? burn : 0.0f;
                col.black = black;
                col.segments = black ? 10 : 6;
                col.seed = rs + float(v) * 1.7f;
                fx::drawSmokeColumn(col, viewPos, glm::vec3(wind2.x, 0.0f, wind2.y), time, out);
            }
        }
        for (size_t v = 0; v < vents.size() && puffBudget > 0 && !fx::smokeColumnReady(); ++v) {
            const int puffs = black ? 10 : 5;
            for (int i = 0; i < puffs && puffBudget > 0; ++i, --puffBudget) {
                const float life = black ? 14.0f : 9.0f;
                const float age = std::fmod(time + float(i) * life / float(puffs) + rs + float(v), life) / life;
                const glm::vec3 outDir = vents[v].out.y > 0.5f ? glm::vec3(0.0f) : vents[v].out;
                const float rise = age * (black ? 26.0f : 12.0f) * thick;
                const glm::vec3 drift = glm::vec3(wind2.x, 0.0f, wind2.y) * (age * age * 4.5f);
                const glm::vec3 at = ventAt(vents[v]) + outDir * (0.4f + age * 1.5f) + glm::vec3(0.0f, rise, 0.0f) + drift +
                                     glm::vec3(std::sin(float(i) * 1.9f + rs) * age * 2.0f, 0.0f, std::cos(float(i) * 2.7f + rs) * age * 2.0f);
                const float size = (0.6f + age * (black ? 6.0f : 3.0f)) * thick;
                const float opacity = (black ? 0.95f : 0.55f) * (1.0f - age * age) * std::min(1.0f, age * 5.0f);
                if (opacity < 0.02f)
                    continue;
                out.push_back({(black ? m_smokeBlack : m_smokeGrey).get(), glm::mat3(size * 1.3f), at, glm::vec4(opacity, 2, 0, 288)});
            }
        }
    };
    for (const LiveStructure& s : system.structures()) {
        if (!s.fire)
            continue;
        const StructureSpec& sp = s.structure->spec();
        const glm::vec3 mid{(sp.lo.x + sp.hi.x) * 0.5f, sp.baseY, (sp.lo.y + sp.hi.y) * 0.5f};
        if (glm::length(mid - viewPos) > 700.0f)
            continue;
        const auto& rooms = s.fire->rooms();
        const auto& chunks = s.structure->chunks();
        const float seed = float(sp.id % 9973u) * 0.37f;
        puffBudget = 64;
        for (size_t ri = 0; ri < rooms.size(); ++ri) {
            const FireRoom& r = rooms[ri];
            if (r.stage == FireStage::None || r.stage == FireStage::Out)
                continue;
            // Where it vents: its windows (once out, or cracked by the heat
            // late in growth), else gaps overhead once the roof's burnt through.
            std::vector<Vent> vents;
            for (size_t k = 0; k < r.openings.size() && vents.size() < 4; ++k) {
                const Opening& o = sp.openings[size_t(r.openings[k])];
                vents.push_back({o.centre, o.out, glm::vec2(o.size.x, o.size.y)});
            }
            int ceilingGone = 0;
            for (int c : r.ceiling)
                ceilingGone += chunks[size_t(c)].attached ? 0 : 1;
            const bool openTop = !r.ceiling.empty() && ceilingGone * 3 > int(r.ceiling.size());
            drawRoom(r, std::move(vents), openTop, seed + float(ri) * 3.1f);
        }
    }
    // Framed buildings (TowerFire): each zone vents through its bays' windows.
    for (const TowerFire& f : system.towerFires()) {
        if (glm::length(f.centre() - viewPos) > 900.0f)
            continue;
        const float seed = float(f.lot() % 9973u) * 0.37f;
        puffBudget = 96;
        for (size_t zi = 0; zi < f.zones().size(); ++zi) {
            const TowerZone& z = f.zones()[zi];
            const FireRoom& r = z.room;
            if (r.stage == FireStage::None || r.stage == FireStage::Out)
                continue;
            std::vector<Vent> vents;
            for (size_t k = 0; k < z.windows.size() && vents.size() < 4; ++k)
                vents.push_back({z.windows[k].centre, z.windows[k].out, z.windows[k].size});
            drawRoom(r, std::move(vents), false, seed + float(zi) * 3.1f);
        }
    }
    if (lights && !glows.empty()) {
        std::sort(glows.begin(), glows.end(), [](const Glow& a, const Glow& b) { return a.distance < b.distance; });
        for (size_t i = 0; i < glows.size() && i < kMaxFireLights; ++i)
            if (glows[i].distance < 320.0f)
                lights->push_back(glows[i].light);
    }
}

void DestructionView::draw(const DestructionSystem& system, float blend, const glm::vec3& viewPos,
                           std::vector<MeshInstance>& out, float time, std::vector<redline::LocalLight>* lights)
{
    drawFires(system, viewPos, time, out, lights);
    m_glass.draw(system.glass(), viewPos, out);
    if (system.marks().version() != m_marksVersion || system.craters().version() != m_cratersVersion) {
        m_marksVersion = system.marks().version();
        m_cratersVersion = system.craters().version();
        if (std::getenv("REDLINE_MARKS_LOG"))
            std::fprintf(stderr, "[marks] version %u: %zu marks, layer %d\n", m_marksVersion, system.marks().marks().size(), surfaces().blastMarks);
        m_marks.reset();
        const int layer = surfaces().blastMarks;
        if (layer >= 0 && !system.marks().marks().empty()) {
            redline::MeshData md;
            m_marksOrigin = system.marks().marks().back().position;
            BlastMarks::cards(system.marks().marks(), layer, m_marksOrigin, md, &system.craters().craters());
            m_marks = std::make_unique<redline::Mesh>(md);
            if (std::getenv("REDLINE_MARKS_LOG"))
                std::fprintf(stderr, "[marks] %zu cards on layer %d at %.1f %.1f %.1f\n", system.marks().marks().size(), layer,
                             m_marksOrigin.x, m_marksOrigin.y, m_marksOrigin.z);
        }
    }
    if (m_marks)
        out.push_back({m_marks.get(), glm::mat3(1.0f), m_marksOrigin});
    {
        const auto& debris = system.facades().debris();
        bool moving = false;
        for (const FacadeDebris& d : debris)
            moving = moving || !d.body.IsInvalid();
        if (moving || system.facades().version() != m_facadeVersion) {
            m_facadeVersion = system.facades().version();
            redline::MeshData md;
            const bool same = m_facadeDebris && m_facadeDebris->vertexCount() == debris.size() * kDebrisVertices;
            if (!debris.empty()) {
                debrisMesh(debris, same ? m_facadeDebrisOrigin : debris.front().position, md);
                m_facadeDebrisOrigin = md.origin;
            }
            if (md.vertices.empty())
                m_facadeDebris.reset();
            else if (same && m_facadeDebris->vertexCount() == md.vertices.size())
                m_facadeDebris->updateVertices(md.vertices, md.bounds);
            else
                m_facadeDebris = std::make_unique<redline::Mesh>(md, redline::MeshUsage::Dynamic);
        }
        if (m_facadeDebris)
            out.push_back({m_facadeDebris.get(), glm::mat3(1.0f), m_facadeDebrisOrigin});
    }
    // What stands and what has come to rest.
    std::set<const Structure*> seen;
    for (const LiveStructure& s : system.structures()) {
        const Structure* key = s.structure.get();
        seen.insert(key);
        Built& b = m_built[key];
        if (b.version != s.version || (!b.standing && !b.rubble)) {
            b.version = s.version;
            const StructureSpec& sp = key->spec();
            b.origin = {sp.lo.x, sp.baseY, sp.lo.y};
            std::vector<int> standing;
            std::vector<glm::vec3> offsets;
            for (size_t i = 0; i < key->chunks().size(); ++i)
                if (key->chunks()[i].attached) {
                    standing.push_back(int(i));
                    offsets.push_back(key->chunks()[i].centroid - b.origin);
                }
            MeshData d = chunkMesh(*key, standing, offsets, glm::quat(1, 0, 0, 0));
            b.standing = d.vertices.empty() ? nullptr : std::make_unique<redline::Mesh>(d);
            MeshData rd;
            for (const Settled& st : s.rubble) {
                MeshData one = chunkMesh(*key, {st.chunk}, {st.position - b.origin}, st.rotation);
                const auto base = uint32_t(rd.vertices.size());
                rd.vertices.insert(rd.vertices.end(), one.vertices.begin(), one.vertices.end());
                for (uint32_t idx : one.indices)
                    rd.indices.push_back(base + idx);
                rd.bounds.include(one.bounds.min);
                rd.bounds.include(one.bounds.max);
            }
            b.rubble = rd.vertices.empty() ? nullptr : std::make_unique<redline::Mesh>(rd);
        }
        if (b.standing)
            out.push_back({b.standing.get(), glm::mat3(1.0f), b.origin});
        if (b.rubble)
            out.push_back({b.rubble.get(), glm::mat3(1.0f), b.origin});
    }
    for (auto it = m_built.begin(); it != m_built.end();)
        it = seen.count(it->first) ? std::next(it) : m_built.erase(it);

    // Falling pieces.
    std::set<uint32_t> bodies;
    for (const Piece& p : system.pieces()) {
        const uint32_t id = p.body.GetIndexAndSequenceNumber();
        bodies.insert(id);
        auto& mesh = m_pieceMeshes[id];
        if (!mesh) {
            const Structure& st = *system.structures()[size_t(p.structure)].structure;
            mesh = std::make_unique<redline::Mesh>(chunkMesh(st, p.chunks, p.offsets, glm::quat(1, 0, 0, 0)));
        }
        const glm::vec3 pos = glm::mix(p.previous, p.current, blend);
        const glm::quat rot = glm::slerp(p.previousRot, p.currentRot, blend);
        out.push_back({mesh.get(), glm::mat3_cast(rot), pos});
    }
    for (auto it = m_pieceMeshes.begin(); it != m_pieceMeshes.end();)
        it = bodies.count(it->first) ? std::next(it) : m_pieceMeshes.erase(it);

    // Dust: fades in fast, out slowly; thinner when you're inside it (so it never blinds).
    if (std::vector<redline::SmokeVolume>* vols = fx::smokeVolumeSink()) {
        // As ray-marched volumes (smoke round 8): the puffs gathered into one cloud per 6 m cell (the
        // renderer marches only the nearest few volumes), each in its material's colour.
        struct Cell { glm::vec3 sum{0.0f}, colour{0.0f}, lo{1e9f}, hi{-1e9f}; float w = 0.0f, a = 0.0f; };
        std::map<std::tuple<int, int, int>, Cell> cells;
        for (const Puff& p : m_puffs) {
            const float t = p.age / p.life;
            float a = p.opacity * std::min(1.0f, p.age * 4.0f) * (1.0f - t) * (1.0f - t);
            const float dv = glm::length(viewPos - p.position);
            if (dv < p.size * 0.8f)
                a *= std::max(0.15f, dv / (p.size * 0.8f)); // (thinner round the camera, as the puffs were: it never blinds)
            if (a < 0.01f || dv > 400.0f)
                continue;
            const glm::ivec3 k = glm::ivec3(glm::floor(p.position / 6.0f));
            Cell& c = cells[{k.x, k.y, k.z}];
            const float w = a * p.size;
            c.sum += p.position * w;
            c.colour += glm::pow(glm::max(p.dust.x >= 0.0f ? p.dust : materialInfo(StructMat(p.colour)).dust, glm::vec3(0.0f)), glm::vec3(2.2f)) * w;
            c.lo = glm::min(c.lo, p.position - p.size * 0.8f);
            c.hi = glm::max(c.hi, p.position + p.size * 0.8f);
            c.w += w;
            c.a = std::max(c.a, a);
        }
        std::vector<redline::SmokeVolume> dust;
        for (const auto& [key, c] : cells) {
            redline::SmokeVolume v;
            const glm::vec3 half = (c.hi - c.lo) * 0.5f;
            v.centre = c.sum / c.w;
            v.radius = std::max(std::max(half.x, half.z), 0.5f);
            v.stretch = std::clamp(half.y / v.radius, 0.4f, 1.6f);
            v.albedo = c.colour / c.w;
            v.density = 0.55f * c.a;
            v.seed = float((std::get<0>(key) * 73 + std::get<1>(key) * 19 + std::get<2>(key) * 151) & 255) * 0.37f;
            dust.push_back(v);
        }
        // The thickest few (blasts and fire columns need room in the renderer's sixteen too).
        std::sort(dust.begin(), dust.end(), [](const redline::SmokeVolume& a, const redline::SmokeVolume& b) {
            return a.density * a.radius > b.density * b.radius;
        });
        if (dust.size() > 6)
            dust.resize(6);
        vols->insert(vols->end(), dust.begin(), dust.end());
        return;
    }
    for (const Puff& p : m_puffs) {
        const float t = p.age / p.life;
        float a = p.opacity * std::min(1.0f, p.age * 4.0f) * (1.0f - t) * (1.0f - t);
        const float d = glm::length(viewPos - p.position);
        if (d < p.size * 0.8f)
            a *= std::max(0.15f, d / (p.size * 0.8f));
        if (a < 0.01f)
            continue;
        // As soft, torn puffs of the smoke's own kind, in the colour of what it came from (drawn as
        // lit balls, a facade's dust was bright white cotton with hard edges by the wall).
        const glm::vec3 colour = p.dust.x >= 0.0f ? p.dust : materialInfo(StructMat(p.colour)).dust;
        if (const redline::Mesh* card = fx::smokePuffCardTinted(colour)) {
            fx::pushSmokePuff(card, p.position, p.size * 0.9f, std::min(1.0f, a * 1.3f), p.turn, 0.0f, viewPos, out);
            continue;
        }
        out.push_back({m_dust[size_t(p.colour)].get(), glm::mat3(p.size * 1.6f), p.position, glm::vec4(a, 1, 0, 288)});
    }
}

} // namespace sandbox::destruction
