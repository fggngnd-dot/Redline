#include "empire/EmpireView.h"

#include "hud/Hud.h"

#include <algorithm>
#include <cmath>
#include <redline/Textures.h>

namespace sandbox::empire {

namespace {

using redline::Rgba;

glm::mat3 yawOf(float yaw)
{
    const float c = std::cos(yaw), s = std::sin(yaw);
    return glm::mat3(glm::vec3(c, 0.0f, -s), glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(s, 0.0f, c));
}

} // namespace

void EmpireView::loadHud()
{
    // The same font, baked the same way, as the other HUDs: the overlay's one image works for all.
    m_ready = m_hud.loadFont(redline::assetPath("fonts/bebasneue/BebasNeue-Regular.ttf"));
}

void EmpireView::draw(const Empire& empire, const glm::vec3& viewPos, const redline::Mesh* forSale, const redline::Mesh* sold,
                      std::vector<redline::MeshInstance>& out)
{
    if (!forSale || !sold)
        return;
    m_signs.clear();
    empire.signsNear(viewPos, 140.0f, m_signs);
    for (const Empire::Sign& s : m_signs)
        out.push_back({s.sold ? sold : forSale, yawOf(s.yaw), s.position});
}

void EmpireView::drawHud(const Empire& empire, redline::Renderer& renderer, glm::ivec2 size, bool hidden)
{
    if (hidden || !m_ready || size.x <= 0)
        return;
    m_hud.begin(m_scratch);
    const float W = float(size.x), H = float(size.y);
    const float u = H / 1080.0f;

    // Under the cash, top right: the bank and the stash, once there's anything in them.
    const Holdings& h = empire.holdings();
    float y = (hud::Hud::kTopRightBottom + 26.0f) * u;
    if (h.bank() > 0) {
        m_hud.shadowedText("BANK " + money(h.bank()), {W - 42.0f * u, y}, 26.0f * u, Rgba{0.62f, 0.78f, 1.0f, 0.95f},
                           redline::TextAlign::Right);
        y += 28.0f * u;
    }
    if (h.dirty() > 0)
        m_hud.shadowedText("DIRTY " + money(h.dirty()), {W - 42.0f * u, y}, 26.0f * u, Rgba{1.0f, 0.55f, 0.42f, 0.95f},
                           redline::TextAlign::Right);

    // The prompt at a property's door, bottom middle (where the places put theirs).
    const float baseY = H - 150.0f * u;
    if (!empire.prompt().empty()) {
        const float tw = m_hud.textWidth(empire.prompt(), 34.0f * u);
        m_hud.rect({W * 0.5f - tw * 0.5f - 22.0f * u, baseY - 40.0f * u}, {tw + 44.0f * u, 54.0f * u}, Rgba::black(0.55f));
        m_hud.text(empire.prompt(), {W * 0.5f, baseY}, 34.0f * u, Rgba::white(), redline::TextAlign::Center);
    }
    if (!empire.message().empty() && empire.messageAge() < 6.0f) {
        const float a = std::clamp(6.0f - empire.messageAge(), 0.0f, 1.0f);
        m_hud.shadowedText(empire.message(), {W * 0.5f, H - 230.0f * u}, 32.0f * u, Rgba::white(a), redline::TextAlign::Center);
    }
    renderer.overlay.insert(renderer.overlay.end(), m_scratch.begin(), m_scratch.end());
}

} // namespace sandbox::empire
