#include "customs/CustomsView.h"

#include "Simulation.h"
#include "World.h"
#include "places/PlaceSystem.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <redline/Textures.h>

using redline::Rgba;
using redline::TextAlign;

namespace sandbox::customs {

CustomsView::CustomsView()
{
    m_curtain = std::make_unique<redline::Mesh>(buildDoorCurtain());
    m_arms = std::make_unique<redline::Mesh>(buildLiftArms());
}

CustomsView::~CustomsView() = default;

void CustomsView::draw(const Simulation& sim, const RedlineCustoms& shop, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out,
                       std::vector<redline::LocalLight>* lights)
{
    const World& world = sim.world();
    const auto& sites = world.modShops();
    if (m_sites.size() < sites.size())
        m_sites.resize(sites.size());
    for (size_t si = 0; si < sites.size() && si < shop.layouts().size(); ++si) {
        const ModShopSite& site = sites[si];
        const glm::vec3 origin = garageToWorld(world, site, glm::vec3(0.0f));
        const float dist = glm::length(origin - viewPos);
        if (dist > 900.0f)
            continue;
        const GarageLayout& L = shop.layouts()[si];
        SiteMeshes& m = m_sites[si];
        if (!m.shell) {
            m.shell = std::make_unique<redline::Mesh>(buildGarage(site, L, GaragePart::Shell));
            m.lights = std::make_unique<redline::Mesh>(buildGarage(site, L, GaragePart::Lights));
        }
        const glm::mat3 R = garageRotation(site);
        out.push_back({m.shell.get(), R, origin});
        const bool powered = sim.grid().powered(site.centre);
        if (powered)
            out.push_back({m.lights.get(), R, origin});
        if (dist > 300.0f)
            continue;
        for (size_t b = 0; b < L.bays.size(); ++b) {
            const GarageBay& bay = L.bays[b];
            const BayState& bs = shop.bayState(si, b);
            // The curtain: what's not rolled up into the coil, hanging from the header.
            const float open = bs.door * GarageLayout::kDoorH;
            const float hang = GarageLayout::kDoorH - open;
            if (hang > 0.02f) {
                const glm::mat3 S(glm::vec3(1.0f, 0.0f, 0.0f), glm::vec3(0.0f, hang, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f));
                out.push_back({m_curtain.get(), R * S, origin + R * glm::vec3(bay.doorX, open, L.shellMax.z - 0.3f - 0.06f)});
            }
            // The lift's arms, at the carriage's height.
            out.push_back({m_arms.get(), R, origin + R * glm::vec3(bay.doorX, 0.05f + bs.lift * GarageLayout::kLiftRise, bay.car.z)});
        }
        // The apron lights after dark: a spot over each door.
        if (lights && powered && dist < 160.0f)
            for (const GarageBay& bay : L.bays) {
                redline::LocalLight l;
                l.position = origin + R * glm::vec3(bay.doorX, GarageLayout::kDoorH + 0.5f, L.shellMax.z + 0.3f);
                l.radius = 14.0f;
                l.color = glm::vec3(1.0f, 0.93f, 0.8f) * 2.2f;
                l.direction = glm::normalize(R * glm::vec3(0.0f, -1.0f, 0.7f));
                l.cosOuter = 0.25f;
                l.cosInner = 0.65f;
                lights->push_back(l);
            }
    }
}

void CustomsView::litRooms(const Simulation& sim, const RedlineCustoms& shop, const glm::vec3& viewPos, float reach,
                           std::vector<redline::IndoorVolume>& out, size_t max) const
{
    const World& world = sim.world();
    const auto& sites = world.modShops();
    for (size_t si = 0; si < sites.size() && si < shop.layouts().size() && out.size() < max; ++si) {
        const ModShopSite& site = sites[si];
        const glm::vec3 origin = garageToWorld(world, site, glm::vec3(0.0f));
        if (glm::length(origin - viewPos) > reach)
            continue;
        const GarageLayout& L = shop.layouts()[si];
        const glm::mat3 R = garageRotation(site);
        redline::Bounds b;
        for (int i = 0; i < 8; ++i) {
            const glm::vec3 c{(i & 1) ? L.shellMax.x - 0.3f : L.shellMin.x + 0.3f, (i & 2) ? GarageLayout::kHeight - 0.4f : 0.0f,
                              (i & 4) ? L.shellMax.z - 0.3f : L.shellMin.z + 0.3f};
            b.include(origin + R * c);
        }
        // 5000 K LED strips over epoxy and white walls: a bright, cool shop.
        const float power = std::max(sim.grid().power(site.centre), 0.04f);
        out.push_back({b, glm::vec3(0.95f, 0.97f, 1.0f) * 0.6f * power});
    }
}

void CustomsView::loadHud() { m_ready = m_hud.loadFont(redline::assetPath("fonts/bebasneue/BebasNeue-Regular.ttf")); }

void CustomsView::drawHud(const RedlineCustoms& shop, const PlaceSystem& places, redline::Renderer& renderer, glm::ivec2 size, bool hidden)
{
    if (hidden || size.x <= 0 || !m_ready)
        return;
    const bool toast = !shop.toast().empty() && shop.toastTime() > 0.0f;
    if (shop.prompt().empty() && shop.rows().empty() && !toast && shop.stage() != CustomsStage::Working)
        return;
    m_hud.append(renderer.overlay);
    const float W = float(size.x), H = float(size.y), u = H / 1080.0f;
    const Rgba red{0.82f, 0.07f, 0.06f, 1.0f}, ink{0.1f, 0.1f, 0.11f, 1.0f};

    if (!shop.rows().empty() && (shop.stage() == CustomsStage::Menu)) {
        const auto& rows = shop.rows();
        const int visible = 9;
        const int first = std::clamp(shop.pick() - visible / 2, 0, std::max(0, int(rows.size()) - visible));
        const int shown = std::min(visible, int(rows.size()));
        const float pw = 500.0f * u, x = 70.0f * u, y = 170.0f * u;
        const float rowH = 42.0f * u, ph = 92.0f * u + float(shown) * rowH + 64.0f * u;
        m_hud.rect({x, y}, {pw, ph}, Rgba{0.06f, 0.06f, 0.07f, 0.9f});
        m_hud.rect({x, y}, {pw, 64.0f * u}, red);
        m_hud.rect({x, y + 64.0f * u}, {pw, 4.0f * u}, Rgba{0.02f, 0.02f, 0.02f, 1.0f});
        m_hud.text(shop.title(), {x + 22.0f * u, y + 48.0f * u}, 42.0f * u, Rgba::white());
        std::string cash = std::to_string(std::max(0, places.cash()));
        for (int k = int(cash.size()) - 3; k > 0; k -= 3)
            cash.insert(size_t(k), ",");
        cash = "$" + cash;
        m_hud.text(cash, {x + pw - 22.0f * u, y + 44.0f * u}, 26.0f * u, Rgba::white(0.9f), TextAlign::Right);
        float ry = y + 82.0f * u;
        for (int i = first; i < first + shown; ++i) {
            const RedlineCustoms::Row& r = rows[size_t(i)];
            const bool on = i == shop.pick();
            if (on)
                m_hud.rect({x + 10.0f * u, ry + 2.0f * u}, {pw - 20.0f * u, rowH - 4.0f * u}, Rgba{0.93f, 0.93f, 0.9f, 1.0f});
            const Rgba text = on ? ink : (r.enabled ? Rgba::white(0.92f) : Rgba::white(0.4f));
            m_hud.text(r.label, {x + 26.0f * u, ry + 31.0f * u}, 28.0f * u, text);
            if (!r.price.empty())
                m_hud.text(r.price, {x + pw - 26.0f * u, ry + 31.0f * u}, 26.0f * u, on && !r.enabled ? Rgba{0.6f, 0.1f, 0.08f, 1.0f} : text,
                           TextAlign::Right);
            ry += rowH;
        }
        m_hud.text("N / M  browse     E  pick     BACKSPACE  back", {x + 22.0f * u, y + ph - 22.0f * u}, 19.0f * u, Rgba::white(0.6f));
    }
    if (shop.stage() == CustomsStage::Working) {
        const float bw = 420.0f * u, x = W * 0.5f - bw * 0.5f, y = H - 170.0f * u;
        m_hud.text(shop.title() == "RESPRAY" ? "In the booth..." : "On the lift...", {W * 0.5f, y - 14.0f * u}, 30.0f * u, Rgba::white(),
                   TextAlign::Center);
        m_hud.rect({x, y}, {bw, 8.0f * u}, Rgba::black(0.5f));
        m_hud.rect({x, y}, {bw * shop.workProgress(), 8.0f * u}, red);
    }
    if (!shop.prompt().empty()) {
        const float baseY = H - 150.0f * u;
        const float tw = m_hud.textWidth(shop.prompt(), 32.0f * u);
        m_hud.rect({W * 0.5f - tw * 0.5f - 22.0f * u, baseY - 38.0f * u}, {tw + 44.0f * u, 52.0f * u}, Rgba::black(0.55f));
        m_hud.text(shop.prompt(), {W * 0.5f, baseY}, 32.0f * u, Rgba::white(), TextAlign::Center);
    }
    if (toast) {
        const float a = std::clamp(shop.toastTime(), 0.0f, 1.0f);
        m_hud.shadowedText(shop.toast(), {W * 0.5f, H - 232.0f * u}, 30.0f * u, Rgba::white(a), TextAlign::Center);
    }
}

} // namespace sandbox::customs
