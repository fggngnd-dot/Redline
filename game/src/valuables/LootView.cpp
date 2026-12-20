#include "valuables/LootView.h"

#include <redline/Textures.h>

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace sandbox::valuables {

using redline::Rgba;

LootView::LootView(Catalogue& catalogue) : m_catalogue(catalogue) {}
LootView::~LootView() = default;

void LootView::loadHud()
{
    m_hud.loadFont(redline::assetPath("fonts/bebasneue/BebasNeue-Regular.ttf"));
}

float LootView::drawDistance(Family f)
{
    switch (f) {
    case Family::Gem: case Family::Coin: case Family::Jewelry: return 22.0f;
    case Family::Cash: case Family::Paper: case Family::Gadget: return 35.0f;
    case Family::Metal: return 50.0f;
    case Family::Bag: return 90.0f;
    }
    return 40.0f;
}

const redline::Mesh* LootView::mesh(int kind)
{
    if (kind < 0 || kind >= m_catalogue.count())
        return nullptr;
    if (m_meshes.size() < size_t(m_catalogue.count())) {
        m_meshes.resize(size_t(m_catalogue.count()));
        m_tried.resize(size_t(m_catalogue.count()), 0);
    }
    if (!m_tried[size_t(kind)]) {
        m_tried[size_t(kind)] = 1;
        const redline::MeshData data = m_catalogue.meshFor(kind);
        if (!data.empty())
            m_meshes[size_t(kind)] = std::make_unique<redline::Mesh>(data);
    }
    return m_meshes[size_t(kind)].get();
}

void LootView::draw(const LootSystem& loot, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out)
{
    for (const LootItem& it : loot.items()) {
        if (!it.alive)
            continue;
        const Kind& k = m_catalogue.kind(it.kind);
        if (glm::length(it.pose.position - viewPos) > drawDistance(k.family))
            continue;
        const redline::Mesh* m = mesh(it.kind);
        if (!m)
            continue;
        if (k.shape == Shape::Chain && it.links.size() > 1) {
            // Each physics link carries a few real links (or pearls) along its length.
            const float seg = k.size.z / float(it.links.size());
            const float pitch = std::max(k.size.x, 0.002f);
            const int per = std::max(1, int(std::lround(seg / pitch)));
            int n = 0;
            for (const Pose& l : it.links) {
                const glm::mat3 r = glm::mat3_cast(l.rotation);
                for (int j = 0; j < per; ++j, ++n) {
                    redline::MeshInstance inst;
                    inst.mesh = m;
                    // Curb links are twisted to lie flat, each the other way up from the
                    // last so they nest (a quarter turn would be a cable chain).
                    inst.rotation = n % 2 ? r * glm::mat3_cast(glm::angleAxis(3.14159265f, glm::vec3(0, 0, 1))) : r;
                    inst.position = l.position + r * glm::vec3(0.0f, 0.0f, (float(j) + 0.5f) * seg / float(per) - seg * 0.5f);
                    out.push_back(inst);
                }
            }
            continue;
        }
        redline::MeshInstance inst;
        inst.mesh = m;
        inst.rotation = glm::mat3_cast(it.pose.rotation);
        inst.position = it.pose.position;
        out.push_back(inst);
    }
}

void LootView::drawHud(const LootSystem& loot, redline::Renderer& renderer, glm::ivec2 size, bool hidden, bool otherPrompt)
{
    if (hidden || size.x <= 0)
        return;
    m_hud.begin(m_scratch);
    const float W = float(size.x), H = float(size.y);
    const float u = H / 1080.0f;
    const Rgba gold{0.95f, 0.78f, 0.25f, 1.0f};
    if (!loot.prompt().empty() && !otherPrompt) {
        const float baseY = H - 150.0f * u;
        const float tw = std::max(m_hud.textWidth(loot.prompt(), 34.0f * u), m_hud.textWidth(loot.detail(), 24.0f * u));
        m_hud.rect({W * 0.5f - tw * 0.5f - 22.0f * u, baseY - 40.0f * u}, {tw + 44.0f * u, 84.0f * u}, Rgba::black(0.55f));
        m_hud.text(loot.prompt(), {W * 0.5f, baseY}, 34.0f * u, Rgba::white(), redline::TextAlign::Center);
        m_hud.text(loot.detail(), {W * 0.5f, baseY + 32.0f * u}, 24.0f * u, gold, redline::TextAlign::Center);
    }
    if (loot.prompt().empty() && !extraPrompt.empty() && !otherPrompt) {
        const float baseY = H - 150.0f * u;
        const float tw = std::max(m_hud.textWidth(extraPrompt, 34.0f * u), m_hud.textWidth(extraDetail, 24.0f * u));
        m_hud.rect({W * 0.5f - tw * 0.5f - 22.0f * u, baseY - 40.0f * u}, {tw + 44.0f * u, 84.0f * u}, Rgba::black(0.55f));
        m_hud.text(extraPrompt, {W * 0.5f, baseY}, 34.0f * u, Rgba::white(), redline::TextAlign::Center);
        m_hud.text(extraDetail, {W * 0.5f, baseY + 32.0f * u}, 24.0f * u, gold, redline::TextAlign::Center);
    }
    if (!extraMessage.empty() && (loot.message().empty() || loot.messageAge() >= 4.0f))
        m_hud.shadowedText(extraMessage, {W * 0.5f, H - 270.0f * u}, 30.0f * u, Rgba::white(), redline::TextAlign::Center);
    if (!loot.message().empty() && loot.messageAge() < 4.0f) {
        const float a = std::clamp(4.0f - loot.messageAge(), 0.0f, 1.0f);
        m_hud.shadowedText(loot.message(), {W * 0.5f, H - 270.0f * u}, 30.0f * u, Rgba::white(a), redline::TextAlign::Center);
    }
    // What you've got on you, bottom right, while you've got anything.
    if (!loot.haul().empty() || loot.hasBag()) {
        char line[128];
        std::snprintf(line, sizeof line, "HAUL  %s  (a fence: %s)", money(loot.haulValue()).c_str(), money(loot.fenceValue()).c_str());
        char line2[128];
        std::snprintf(line2, sizeof line2, "%zu things  -  %.1f kg%s", loot.haul().size(), double(loot.carriedKg()),
                      loot.hasBag() ? "  -  in a duffel" : "  -  in your pockets");
        const float x = W - 40.0f * u, y = H - 120.0f * u;
        m_hud.shadowedText(line, {x, y}, 28.0f * u, gold, redline::TextAlign::Right);
        m_hud.shadowedText(line2, {x, y + 30.0f * u}, 22.0f * u, Rgba::white(0.85f), redline::TextAlign::Right);
    }
    renderer.overlay.insert(renderer.overlay.end(), m_scratch.begin(), m_scratch.end());
}

} // namespace sandbox::valuables
