#include "shops/KioskView.h"

#include "Simulation.h"
#include "World.h"
#include "fuel/FuelSystem.h"
#include "gear/GearProps.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <redline/Log.h>
#include <redline/MeshBuilder.h>

namespace sandbox::shops {

using redline::Material;
using redline::MeshData;
using redline::MeshInstance;

namespace {

constexpr float kTint = 32.0f; // MeshInstance::params.w: see-through glass

// Splits a kit node into its solid part and its glass (drawn see-through), and makes
// a charred copy for a burnt-out shop (no glass, nothing lit, black with a little of
// the colour left in the deepest parts).
void split(const MeshData& in, MeshData& body, MeshData& glass, MeshData& burnt)
{
    auto take = [&](MeshData& out, bool wantGlass) {
        std::vector<int32_t> remap(in.vertices.size(), -1);
        for (size_t t = 0; t + 2 < in.indices.size(); t += 3) {
            const uint32_t a = in.indices[t];
            const bool isGlass = Material(uint32_t(in.vertices[a].material)) == Material::CarGlass;
            if (isGlass != wantGlass)
                continue;
            for (int k = 0; k < 3; ++k) {
                const uint32_t v = in.indices[t + size_t(k)];
                if (remap[v] < 0) {
                    remap[v] = int32_t(out.vertices.size());
                    out.vertices.push_back(in.vertices[v]);
                }
                out.indices.push_back(uint32_t(remap[v]));
            }
        }
        for (const redline::Vertex& v : out.vertices)
            out.bounds.include(v.position);
    };
    take(body, false);
    take(glass, true);
    burnt = body;
    for (redline::Vertex& v : burnt.vertices) {
        const float lum = (v.color.r + v.color.g + v.color.b) / 3.0f;
        v.color = glm::vec3(0.035f, 0.03f, 0.027f) + v.color * 0.04f + glm::vec3(lum * 0.02f);
        v.material = float(Material::Plain);
        v.uv = glm::vec2(0.0f);
    }
}

// A plain box standing in for a node when the kit's missing.
MeshData standIn(const std::string& node)
{
    redline::MeshBuilder mb;
    glm::vec3 lo{-0.5f, 0.0f, -0.4f}, hi{0.5f, 1.4f, 0.4f};
    if (node == "cooler")
        lo = {-1.18f, 0.0f, -0.45f}, hi = {1.18f, 2.1f, 0.5f};
    else if (node == "counter")
        lo = {-1.52f, 0.0f, -0.38f}, hi = {1.52f, 1.0f, 0.45f};
    else if (node == "tobacco")
        lo = {-1.2f, 0.0f, -0.17f}, hi = {1.2f, 2.4f, 0.2f};
    else if (node == "door")
        lo = {-0.46f, 0.0f, -0.03f}, hi = {0.46f, 2.13f, 0.03f};
    mb.box(lo, hi, {0.6f, 0.6f, 0.62f}, Material::Plain, false);
    return mb.data();
}

} // namespace

KioskView::KioskView()
{
    m_pane = std::make_unique<redline::Mesh>(buildKioskPane());
    m_board = std::make_unique<redline::Mesh>(buildKioskBoard());
}

KioskView::~KioskView() = default;

bool KioskView::loadKit(const std::string& path)
{
    std::unordered_map<std::string, MeshData> kit;
    std::string error;
    m_kitLoaded = gear::GearProps::loadKit(path, kit, &error);
    if (!m_kitLoaded)
        redline::log::warn("Kiosk kit not loaded (" + error + "): plain boxes instead");
    for (const char* node : {"atm", "coffee", "cooler", "counter", "door", "gondola_a", "gondola_b", "gondola_c", "gondola_end", "ice_chest",
                             "tobacco"}) {
        auto it = kit.find(node);
        const MeshData src = it != kit.end() ? it->second : standIn(node);
        MeshData body, glass, burnt;
        split(src, body, glass, burnt);
        Piece& p = m_kit[node];
        p.body = std::make_unique<redline::Mesh>(body);
        if (!glass.indices.empty())
            p.glass = std::make_unique<redline::Mesh>(glass);
        p.burnt = std::make_unique<redline::Mesh>(burnt);
    }
    return m_kitLoaded;
}

const KioskView::Piece* KioskView::piece(const std::string& node) const
{
    auto it = m_kit.find(node);
    return it == m_kit.end() ? nullptr : &it->second;
}

void KioskView::draw(const Simulation& sim, const Kiosks& kiosks, const glm::vec3& viewPos, const std::vector<glm::vec3>& people, float dt,
                     std::vector<MeshInstance>& out, std::vector<redline::LocalLight>* lights)
{
    const fuel::FuelSystem& fs = sim.fuel();
    const World& world = fs.world();
    const auto& sites = world.fuelSites();
    if (m_kit.empty())
        loadKit(redline::assetPath("models/kiosk/kiosk_kit.gltf"));
    if (m_sites.size() < sites.size())
        m_sites.resize(sites.size());
    const glm::vec3 up{0.0f, 1.0f, 0.0f};
    for (size_t si = 0; si < sites.size() && si < kiosks.size(); ++si) {
        const FuelSite& site = sites[si];
        const glm::vec3 origin = fuel::forecourtToWorld(world, site, glm::vec3(0.0f));
        const float dist = glm::length(origin - viewPos);
        if (dist > 800.0f)
            continue;
        const int rebuild = fs.rebuildStage(int(si));
        if (rebuild >= 1 && rebuild <= 4)
            continue; // (a cleared lot: construction/ draws the new one going up)
        const fuel::Station* st = nullptr;
        for (const fuel::Station& s : fs.stations())
            if (s.site == int(si))
                st = &s;
        const bool burnt = st && st->kioskBurnt;
        const bool gutted = burnt || (st && st->kioskBurning && st->kioskHeat > 300.0f);
        const KioskLayout& k = kiosks.layout(si);
        SiteMeshes& m = m_sites[si];
        if (!m.shell) {
            m.shell = std::make_unique<redline::Mesh>(buildKiosk(site, k, KioskPart::Shell));
            m.burnt = std::make_unique<redline::Mesh>(buildKiosk(site, k, KioskPart::ShellBurnt));
            m.lights = std::make_unique<redline::Mesh>(buildKiosk(site, k, KioskPart::Lights));
        }
        const glm::mat3 R = fuel::forecourtRotation(site);
        auto at = [&](const glm::vec3& local) { return origin + R * local; };
        out.push_back({(gutted ? m.burnt : m.shell).get(), R, origin});
        const bool powered = sim.grid().powered(site.centre);
        if (powered && !gutted && !(st && st->kioskBurning))
            out.push_back({m.lights.get(), R, origin});

        // The doors: swing out when someone's within a couple of metres (both sides).
        const glm::vec3 doorWorld = at({k.doorX, 0.0f, k.glassZ});
        bool near = false;
        for (const glm::vec3& p : people)
            near = near || (glm::length(glm::vec2(p.x - doorWorld.x, p.z - doorWorld.z)) < 2.2f && std::abs(p.y - doorWorld.y) < 2.5f);
        m.door = std::clamp(m.door + (near ? dt * 1.6f : -dt * 0.9f), 0.0f, 1.0f);
        if (dist > 260.0f)
            continue;

        // The storefront glass, pane by pane.
        const KioskGlass& g = kiosks.glass(si);
        for (size_t i = 0; i < k.panes.size() && i < g.panes.size(); ++i) {
            if (g.panes[i] == PaneState::Broken || gutted)
                continue;
            const KioskPane& p = k.panes[i];
            const glm::mat3 S(glm::vec3(p.x1 - p.x0, 0.0f, 0.0f), glm::vec3(0.0f, p.y1 - p.y0, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f));
            const glm::vec3 c = at({(p.x0 + p.x1) * 0.5f, (p.y0 + p.y1) * 0.5f, k.glassZ});
            if (g.panes[i] == PaneState::Boarded)
                out.push_back({m_board.get(), R * S, c + R * glm::vec3(0.0f, 0.0f, 0.03f)});
            else
                out.push_back({m_pane.get(), R * S, c, glm::vec4(0.0f, 0.0f, 0.0f, kTint)});
        }

        // The doors (hinged at the outer jambs, swinging out to 85°).
        if (const Piece* d = piece("door")) {
            const float swing = glm::radians(85.0f) * (m.door * m.door * (3.0f - 2.0f * m.door));
            for (int side = -1; side <= 1; side += 2) {
                const float a = side < 0 ? -swing : swing;
                const glm::mat3 r = glm::mat3_cast(glm::angleAxis(a, up));
                const glm::vec3 hinge{k.doorX + float(side) * KioskLayout::kDoorHalf, 0.0f, k.glassZ};
                const glm::vec3 centre = hinge + r * glm::vec3(-float(side) * KioskLayout::kDoorHalf * 0.5f, 0.0f, 0.0f);
                const glm::mat3 Rd = R * r;
                if (gutted) {
                    out.push_back({d->burnt.get(), Rd, at(centre)});
                    continue;
                }
                out.push_back({d->body.get(), Rd, at(centre)});
                if (d->glass)
                    out.push_back({d->glass.get(), Rd, at(centre), glm::vec4(0.0f, 0.0f, 0.0f, kTint)});
            }
        }

        // The furniture (inside only close by; the ice chest outside a bit further).
        for (const KioskItem& it : k.items) {
            if (!it.outside && dist > 140.0f)
                continue;
            const Piece* pc = piece(it.node);
            if (!pc)
                continue;
            const glm::mat3 Ri = R * glm::mat3_cast(glm::angleAxis(it.yaw, up));
            if (gutted) {
                out.push_back({pc->burnt.get(), Ri, at(it.local)});
                continue;
            }
            out.push_back({pc->body.get(), Ri, at(it.local)});
            if (pc->glass)
                out.push_back({pc->glass.get(), Ri, at(it.local), glm::vec4(0.0f, 0.0f, 0.0f, kTint)});
        }

        // Light on the walk out front from the awning's downlights and the windows.
        if (lights && powered && !gutted && dist < 180.0f) {
            redline::LocalLight l;
            l.position = at({k.doorX, 2.9f, k.shellMax.z + 0.6f});
            l.radius = 11.0f;
            l.color = glm::vec3(1.0f, 0.93f, 0.8f) * 22.0f;
            l.direction = glm::normalize(R * glm::vec3(0.0f, -1.0f, 0.55f));
            l.cosOuter = 0.2f;
            l.cosInner = 0.6f;
            lights->push_back(l);
        }
    }
}

void KioskView::litRooms(const Simulation& sim, const Kiosks& kiosks, const glm::vec3& viewPos, float reach,
                         std::vector<redline::IndoorVolume>& out, size_t max) const
{
    const fuel::FuelSystem& fs = sim.fuel();
    const World& world = fs.world();
    const auto& sites = world.fuelSites();
    for (size_t si = 0; si < sites.size() && si < kiosks.size() && out.size() < max; ++si) {
        const FuelSite& site = sites[si];
        const glm::vec3 origin = fuel::forecourtToWorld(world, site, glm::vec3(0.0f));
        if (glm::length(origin - viewPos) > reach)
            continue;
        const int rebuild = fs.rebuildStage(int(si));
        if (rebuild >= 1 && rebuild <= 4)
            continue;
        bool gutted = false;
        for (const fuel::Station& s : fs.stations())
            if (s.site == int(si))
                gutted = s.kioskBurnt || s.kioskBurning;
        const KioskLayout& k = kiosks.layout(si);
        const glm::mat3 R = fuel::forecourtRotation(site);
        redline::Bounds b;
        for (int i = 0; i < 8; ++i) {
            const glm::vec3 c{(i & 1) ? k.inMax.x : k.inMin.x, (i & 2) ? k.inMax.y : 0.0f, (i & 4) ? k.inMax.z : k.inMin.z};
            b.include(origin + R * c);
        }
        const float power = gutted ? 0.02f : std::max(sim.grid().power(site.centre), 0.04f);
        out.push_back({b, glm::vec3(1.0f, 0.97f, 0.9f) * (0.7f * power)}); // (cool-white fluorescent / LED troffers)
    }
}

} // namespace sandbox::shops
