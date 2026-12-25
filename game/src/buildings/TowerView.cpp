#include "buildings/TowerView.h"

#include "places/PlaceDesign.h"

#include <redline/MeshBuilder.h>
#include <redline/Textures.h>

#include <algorithm>
#include <cmath>

namespace sandbox::buildings {

using redline::Material;
using redline::MeshBuilder;
using redline::MeshData;
using redline::Rgba;

namespace {

constexpr float kGlassFlag = 32.0f;

glm::mat3 yawMatrix(float yaw)
{
    const float c = std::cos(yaw), s = std::sin(yaw);
    return {glm::vec3(c, 0, -s), glm::vec3(0, 1, 0), glm::vec3(s, 0, c)};
}

// The car seen from inside and out: brushed steel walls, a stone floor, a lit ceiling,
// handrail, the floor display over the doors. Origin: middle of the floor; doors toward +Z * side.
MeshData cabMesh(const TowerLayout& L, float side)
{
    MeshBuilder mb;
    const float w = L.cabWidth * 0.5f, d = L.cabDepth * 0.5f, h = L.cabHeight, t = 0.06f;
    const float jamb = (L.cabWidth - L.doorWidth) * 0.5f;
    const glm::vec3 steel{0.62f, 0.6f, 0.56f}, wood{0.36f, 0.24f, 0.16f}, stone{0.18f, 0.17f, 0.16f};
    auto boxS = [&](glm::vec3 lo, glm::vec3 hi, const glm::vec3& col, Material m) {
        if (side < 0.0f) {
            std::swap(lo.z, hi.z);
            lo.z = -lo.z;
            hi.z = -hi.z;
        }
        mb.box(lo, hi, col, m, false);
    };
    boxS({-w, -0.16f, -d}, {w, 0.0f, d}, stone, Material::Interior);          // floor
    // The sill across the running gap to the landing (TowerSystem's cabShape has it too), its
    // grooved aluminium face, and a dark strip of the gap's shadow along its outer edge.
    boxS({-L.doorWidth * 0.5f - 0.1f, -0.06f, d}, {L.doorWidth * 0.5f + 0.1f, 0.0f, d + 0.1f}, glm::vec3(0.55f, 0.55f, 0.53f), Material::Interior);
    for (float g = d + 0.015f; g < d + 0.095f; g += 0.02f)
        boxS({-L.doorWidth * 0.5f - 0.1f, 0.0f, g}, {L.doorWidth * 0.5f + 0.1f, 0.002f, g + 0.006f}, glm::vec3(0.3f), Material::Interior);
    boxS({-w, h, -d}, {w, h + 0.1f, d}, glm::vec3(0.3f), Material::Interior); // roof
    boxS({-w, 0.0f, -d}, {w, h, -d + t}, wood, Material::Interior);           // back: wood panels
    boxS({-w, 0.0f, -d}, {-w + t, h, d}, steel, Material::Metal);
    boxS({w - t, 0.0f, -d}, {w, h, d}, steel, Material::Metal);
    boxS({-w, 0.0f, d - t}, {-w + jamb, h, d}, steel, Material::Metal);
    boxS({w - jamb, 0.0f, d - t}, {w, h, d}, steel, Material::Metal);
    boxS({-L.doorWidth * 0.5f, L.doorHeight, d - t}, {L.doorWidth * 0.5f, h, d}, steel, Material::Metal);
    // Ceiling light panel, handrail, the display and the button panel.
    boxS({-w + 0.3f, h - 0.02f, -d + 0.3f}, {w - 0.3f, h, d - 0.3f}, glm::vec3(1.0f, 0.95f, 0.85f), Material::Emissive);
    boxS({-w + t, 0.9f, -d + t}, {w - t, 0.94f, -d + t + 0.05f}, glm::vec3(0.8f), Material::Metal);
    boxS({-0.3f, L.doorHeight + 0.15f, d - t - 0.01f}, {0.3f, L.doorHeight + 0.35f, d - t}, glm::vec3(0.9f, 0.25f, 0.08f),
         Material::Emissive);
    boxS({w - jamb + 0.15f, 0.95f, d - t - 0.01f}, {w - jamb + 0.45f, 1.55f, d - t}, glm::vec3(0.75f, 0.72f, 0.55f),
         Material::Emissive);
    return mb.data();
}

MeshData leafMesh(const TowerLayout& L, float depth)
{
    MeshBuilder mb;
    const float hw = L.doorWidth * 0.25f, hh = L.doorHeight * 0.5f;
    mb.box({-hw, -hh, -depth}, {hw, hh, depth}, glm::vec3(0.66f, 0.64f, 0.6f), Material::Metal, false);
    return mb.data();
}

} // namespace

TowerView::TowerView(const TowerSystem& tower, std::function<const redline::Mesh*(int)> furniture)
    : m_furniture(std::move(furniture))
{
    if (!tower.present())
        return;
    const TowerLayout& L = tower.layout();
    m_cabSouth = std::make_unique<redline::Mesh>(cabMesh(L, 1.0f));
    m_cabNorth = std::make_unique<redline::Mesh>(cabMesh(L, -1.0f));
    m_leaf = std::make_unique<redline::Mesh>(leafMesh(L, 0.025f));
    m_landingLeaf = std::make_unique<redline::Mesh>(leafMesh(L, 0.06f));
    (void)L;
}

TowerView::~TowerView() = default;

void TowerView::loadHud() { m_hudReady = m_hud.loadFont(redline::assetPath("fonts/bebasneue/BebasNeue-Regular.ttf")); }

void TowerView::draw(const TowerSystem& tower, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out,
                     std::vector<redline::LocalLight>* lights, float night)
{
    if (!tower.present())
        return;
    const TowerLayout& L = tower.layout();
    if (lights) { // the rooms' lamps: only near the eye (they light nothing seen from further)
        auto near = [&](const std::vector<redline::LocalLight>& lamps, float power) {
            if (power <= 0.01f)
                return;
            for (redline::LocalLight l : lamps) {
                const glm::vec3 d = l.position - viewPos;
                if (glm::dot(d, d) < 70.0f * 70.0f) {
                    l.color *= power;
                    lights->push_back(l);
                }
            }
        };
        near(L.lamps, 1.0f);
        near(L.dayLamps, 1.0f - night);
        near(L.nightLamps, night);
    }
    const glm::vec2 c = L.frame.centre;
    const float flat = glm::length(glm::vec2(viewPos.x, viewPos.z) - c);
    if (flat > 900.0f + std::max(L.halfExtent.x, L.halfExtent.y))
        return;
    // The glass: built the first time anyone comes near (it is big).
    if (!m_glass && L.glass)
        m_glass = std::make_unique<redline::Mesh>(L.glass());
    if (m_glass)
        out.push_back({m_glass.get(), glm::mat3(1.0f), glm::vec3(0.0f), glm::vec4(0, 0, 0, kGlassFlag)});
    if (flat > 160.0f)
        return;
    const glm::mat3 I(1.0f);
    for (int i = 0; i < tower.shaftCount(); ++i) {
        const CabPose p = tower.cab(i);
        // Only the cars near the viewer's height (they're inside closed shafts otherwise).
        if (std::abs(p.floor.y - viewPos.y) < 60.0f) {
            out.push_back({(p.doorSide > 0 ? m_cabSouth : m_cabNorth).get(), I, p.floor});
            const float slide = p.door * L.doorWidth * 0.5f;
            const float z = p.floor.z + p.doorSide * (L.cabDepth * 0.5f - 0.09f);
            const float y = p.floor.y + L.doorHeight * 0.5f;
            out.push_back({m_leaf.get(), I, {p.floor.x - L.doorWidth * 0.25f - slide, y, z}});
            out.push_back({m_leaf.get(), I, {p.floor.x + L.doorWidth * 0.25f + slide, y, z}});
        }
        const ElevatorBank& b = tower.bank(p.bank);
        for (int k = 0; k < int(b.stops().size()); ++k) {
            const float sy = b.stops()[size_t(k)].y;
            if (std::abs(sy - viewPos.y) > 40.0f)
                continue;
            const float open = tower.landingDoor(i, k) * L.doorWidth * 0.5f;
            const float z = p.floor.z + p.doorSide * (L.cabDepth * 0.5f + 0.12f + 0.075f);
            const float y = sy + L.doorHeight * 0.5f;
            out.push_back({m_landingLeaf.get(), I, {p.floor.x - L.doorWidth * 0.25f - open, y, z}});
            out.push_back({m_landingLeaf.get(), I, {p.floor.x + L.doorWidth * 0.25f + open, y, z}});
        }
    }
    for (const Fitting& f : L.fittings) {
        if (std::abs(f.position.y - viewPos.y) > 30.0f)
            continue;
        if (const redline::Mesh* m = m_furniture ? m_furniture(int(f.model)) : nullptr)
            out.push_back({m, yawMatrix(f.yaw), f.position});
    }
}

void TowerView::drawHud(const TowerSystem& tower, redline::Renderer& renderer, glm::ivec2 size, bool hidden)
{
    if (hidden || size.x <= 0 || !m_hudReady || (tower.prompt().empty() && tower.status().empty()))
        return;
    m_hud.begin(m_scratch);
    const float W = float(size.x), H = float(size.y), u = H / 1080.0f;
    const float baseY = H - 150.0f * u;
    if (!tower.prompt().empty()) {
        const float tw = m_hud.textWidth(tower.prompt(), 34.0f * u);
        m_hud.rect({W * 0.5f - tw * 0.5f - 22.0f * u, baseY - 40.0f * u}, {tw + 44.0f * u, 54.0f * u}, Rgba::black(0.55f));
        m_hud.text(tower.prompt(), {W * 0.5f, baseY}, 34.0f * u, Rgba::white(), redline::TextAlign::Center);
        if (tower.progress() >= 0.0f) {
            const float bw = std::max(tw, 260.0f * u);
            m_hud.rect({W * 0.5f - bw * 0.5f, baseY + 22.0f * u}, {bw, 8.0f * u}, Rgba::black(0.6f));
            m_hud.rect({W * 0.5f - bw * 0.5f, baseY + 22.0f * u}, {bw * tower.progress(), 8.0f * u}, {0.95f, 0.3f, 0.12f, 1.0f});
        }
    }
    if (!tower.status().empty()) {
        // The car's display: amber on black, top middle.
        const float tw = m_hud.textWidth(tower.status(), 32.0f * u);
        m_hud.rect({W * 0.5f - tw * 0.5f - 18.0f * u, 92.0f * u}, {tw + 36.0f * u, 50.0f * u}, Rgba::black(0.7f));
        m_hud.text(tower.status(), {W * 0.5f, 128.0f * u}, 32.0f * u, {1.0f, 0.62f, 0.2f, 1.0f}, redline::TextAlign::Center);
    }
    renderer.overlay.insert(renderer.overlay.end(), m_scratch.begin(), m_scratch.end());
}

} // namespace sandbox::buildings
