#include "underground/UndergroundView.h"

#include "Random.h"

#include <algorithm>
#include <cmath>
#include <redline/Textures.h>
#include <glm/geometric.hpp>

namespace sandbox::underground {

const redline::Mesh* UndergroundView::doorFor(const Door& d)
{
    const uint64_t key = hashOf(uint64_t(d.kind), uint64_t(glm::length(d.across) * 1000.0f), uint64_t(glm::length(d.up) * 1000.0f),
                                uint64_t(d.thickness * 1000.0f), uint64_t(d.colour.r * 255.0f), uint64_t(d.colour.g * 255.0f),
                                uint64_t(glm::dot(glm::cross(glm::normalize(d.across), glm::normalize(d.up)), d.inward) > 0.0f) + 2ull * d.look);
    auto& slot = m_doors[key];
    if (!slot)
        slot = std::make_unique<redline::Mesh>(doorMesh(d));
    return slot.get();
}

const redline::Mesh* UndergroundView::glowFor(const Site& s, LightKind kind)
{
    auto& slot = m_glows[hashOf(s.id, uint64_t(kind))];
    if (!slot) {
        redline::MeshData data = glowMesh(s, kind);
        if (data.indices.empty())
            return nullptr;
        slot = std::make_unique<redline::Mesh>(data);
    }
    return slot.get();
}

void UndergroundView::draw(const UndergroundSystem& system, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out)
{
    for (const UndergroundSystem::Live& l : system.live()) {
        const Site& s = *l.site;
        const redline::Bounds e = s.worldExtent();
        if (glm::length(glm::clamp(viewPos, e.min, e.max) - viewPos) > 400.0f)
            continue;
        for (size_t i = 0; i < s.doors.size(); ++i) {
            redline::MeshInstance inst;
            inst.mesh = doorFor(s.doors[i]);
            UndergroundSystem::doorTransform(s, s.doors[i], l.open[i], inst.rotation, inst.position);
            out.push_back(inst);
        }
        if (l.power > 0.5f)
            if (const redline::Mesh* m = glowFor(s, LightKind::Tube))
                out.push_back({m, glm::mat3(1.0f), glm::vec3(0.0f)});
        if (l.lantern)
            if (const redline::Mesh* m = glowFor(s, LightKind::Lantern))
                out.push_back({m, glm::mat3(1.0f), glm::vec3(0.0f)});
        // Bulbs and sconces on the mains: always on.
        for (LightKind k : {LightKind::Bulb, LightKind::Sconce})
            if (const redline::Mesh* m = glowFor(s, k))
                out.push_back({m, glm::mat3(1.0f), glm::vec3(0.0f)});
    }
}

void UndergroundView::loadHud() { m_hudReady = m_hud.loadFont(redline::assetPath("fonts/bebasneue/BebasNeue-Regular.ttf")); }

void UndergroundView::drawHud(const UndergroundSystem& system, redline::Renderer& renderer, glm::ivec2 size, bool hidden)
{
    using redline::Rgba;
    const bool message = !system.message().empty() && system.messageAge() < 5.0f;
    if (hidden || size.x <= 0 || !m_hudReady || (system.prompt().empty() && !message && system.whereText().empty()))
        return;
    m_hud.begin(m_scratch);
    const float W = float(size.x), H = float(size.y), u = H / 1080.0f;
    const float baseY = H - 150.0f * u;
    if (!system.prompt().empty()) {
        const float tw = m_hud.textWidth(system.prompt(), 34.0f * u);
        m_hud.rect({W * 0.5f - tw * 0.5f - 22.0f * u, baseY - 40.0f * u}, {tw + 44.0f * u, 54.0f * u}, Rgba::black(0.55f));
        m_hud.text(system.prompt(), {W * 0.5f, baseY}, 34.0f * u, Rgba::white(), redline::TextAlign::Center);
    }
    if (message) {
        const float a = std::clamp(5.0f - system.messageAge(), 0.0f, 1.0f);
        const float tw = m_hud.textWidth(system.message(), 30.0f * u);
        m_hud.rect({W * 0.5f - tw * 0.5f - 18.0f * u, baseY - 120.0f * u}, {tw + 36.0f * u, 48.0f * u}, Rgba::black(0.5f * a));
        m_hud.text(system.message(), {W * 0.5f, baseY - 85.0f * u}, 30.0f * u, {1.0f, 0.86f, 0.55f, a}, redline::TextAlign::Center);
    }
    if (!system.whereText().empty()) {
        // Where you are, small, bottom right (like a place name on arrival).
        m_hud.text(system.whereText(), {W - 40.0f * u, H - 60.0f * u}, 26.0f * u, {0.9f, 0.9f, 0.85f, 0.75f}, redline::TextAlign::Right);
    }
    renderer.overlay.insert(renderer.overlay.end(), m_scratch.begin(), m_scratch.end());
}

} // namespace sandbox::underground
