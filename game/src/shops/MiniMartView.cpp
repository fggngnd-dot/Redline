#include "shops/MiniMartView.h"

#include "Simulation.h"
#include "World.h"
#include "fuel/Refuel.h"

#include <algorithm>
#include <cstdio>
#include <redline/Textures.h>

using redline::Rgba;
using redline::TextAlign;

namespace sandbox::shops {

void MiniMartView::loadHud() { m_ready = m_hud.loadFont(redline::assetPath("fonts/bebasneue/BebasNeue-Regular.ttf")); }

void MiniMartView::drawHud(const MiniMart& mart, const Simulation& sim, redline::Renderer& renderer, glm::ivec2 size, bool hidden,
                           const KioskClerks* clerks)
{
    if (hidden || size.x <= 0 || !m_ready)
        return;
    const bool receipt = mart.receiptAge() < 7.0f && !mart.lastReceipt().lines.empty();
    const bool clerkShows = clerks && (!clerks->prompt().empty() || (!clerks->toast().empty() && clerks->toastAge() < 6.0f));
    if (!mart.open() && mart.prompt().empty() && mart.toastAge() > 6.0f && !receipt && !clerkShows)
        return;
    m_hud.append(renderer.overlay);
    const float W = float(size.x), H = float(size.y), u = H / 1080.0f;
    const auto& sites = sim.world().fuelSites();

    if (mart.open() && mart.site() >= 0 && mart.site() < int(sites.size())) {
        const fuel::BrandInfo brand = fuel::brandInfo(sites[size_t(mart.site())].name);
        const Rgba main{brand.main.r, brand.main.g, brand.main.b, 1.0f}, accent{brand.accent.r, brand.accent.g, brand.accent.b, 1.0f};
        const auto& rows = mart.rows();
        // A window of rows round the pick (the list is longer than the screen).
        const int visible = 13;
        const int first = std::clamp(mart.selected() - visible / 2, 0, std::max(0, int(rows.size()) - visible));
        const int shown = std::min(visible, int(rows.size()));
        const float pw = 520.0f * u, x = W - pw - 60.0f * u, y = 180.0f * u;
        const float rowH = 40.0f * u, ph = 96.0f * u + float(shown) * rowH + 70.0f * u;
        m_hud.rect({x, y}, {pw, ph}, Rgba{0.97f, 0.96f, 0.93f, 0.96f});
        m_hud.rect({x, y}, {pw, 62.0f * u}, main);
        m_hud.rect({x, y + 62.0f * u}, {pw, 5.0f * u}, accent);
        m_hud.text(std::string(brand.name) + " FOOD MART", {x + 20.0f * u, y + 46.0f * u}, 38.0f * u, accent);
        if (mart.till().coins() > 0) {
            char coins[48];
            std::snprintf(coins, sizeof coins, "%d\xC2\xA2 IN YOUR POCKET", mart.till().coins());
            m_hud.text(coins, {x + pw - 20.0f * u, y + 40.0f * u}, 18.0f * u, Rgba::white(0.85f), TextAlign::Right);
        }
        float ry = y + 84.0f * u;
        for (int i = first; i < first + shown; ++i) {
            const ShelfRow& r = rows[size_t(i)];
            if (r.header) {
                m_hud.text(r.label, {x + 20.0f * u, ry + 30.0f * u}, 22.0f * u, Rgba{0.45f, 0.42f, 0.38f, 1.0f});
                m_hud.rect({x + 20.0f * u, ry + 35.0f * u}, {pw - 40.0f * u, 1.5f * u}, Rgba{0.7f, 0.68f, 0.64f, 1.0f});
            } else {
                const bool on = i == mart.selected();
                if (on)
                    m_hud.rect({x + 10.0f * u, ry + 2.0f * u}, {pw - 20.0f * u, rowH - 4.0f * u}, main);
                const Rgba ink = on ? Rgba::white() : Rgba{0.12f, 0.12f, 0.12f, 1.0f};
                m_hud.text(r.label, {x + 26.0f * u, ry + 30.0f * u}, 26.0f * u, ink);
                std::string price = r.kind == RowKind::Prepay && r.cents == 0 ? "$100.00" : cents(r.cents);
                if (r.tax == TaxClass::General)
                    price += " +TAX";
                m_hud.text(price, {x + pw - 24.0f * u, ry + 30.0f * u}, 26.0f * u, ink, TextAlign::Right);
            }
            ry += rowH;
        }
        if (first > 0)
            m_hud.text("\xE2\x96\xB2", {x + pw * 0.5f, y + 82.0f * u}, 16.0f * u, Rgba{0.4f, 0.4f, 0.4f, 1.0f}, TextAlign::Center);
        if (first + shown < int(rows.size()))
            m_hud.text("MORE BELOW", {x + pw * 0.5f, ry + 18.0f * u}, 16.0f * u, Rgba{0.4f, 0.4f, 0.4f, 1.0f}, TextAlign::Center);
        m_hud.text("Prices before tax: 10.25% on most, 1% on groceries", {x + 20.0f * u, y + ph - 18.0f * u}, 18.0f * u,
                   Rgba{0.35f, 0.33f, 0.3f, 1.0f});
    }

    // The receipt: a narrow paper slip, left of the list, for a few seconds after a sale.
    if (receipt) {
        const Receipt& r = mart.lastReceipt();
        const float a = std::clamp(7.0f - mart.receiptAge(), 0.0f, 1.0f);
        const float rw = 280.0f * u, rx = W - 520.0f * u - 60.0f * u - rw - 24.0f * u, top = 180.0f * u;
        const float lh = 26.0f * u;
        const float rh = (6.0f + float(r.lines.size())) * lh + 40.0f * u;
        m_hud.rect({rx, top}, {rw, rh}, Rgba{1.0f, 1.0f, 0.98f, 0.97f * a});
        const Rgba ink{0.1f, 0.1f, 0.1f, a};
        float ly = top + 30.0f * u;
        m_hud.text("THANK YOU", {rx + rw * 0.5f, ly}, 22.0f * u, ink, TextAlign::Center);
        ly += lh;
        for (const TillLine& l : r.lines) {
            std::string label = l.label.size() > 22 ? l.label.substr(0, 21) + "." : l.label;
            m_hud.text(label, {rx + 14.0f * u, ly}, 20.0f * u, ink);
            m_hud.text(cents(l.cents * l.qty), {rx + rw - 14.0f * u, ly}, 20.0f * u, ink, TextAlign::Right);
            ly += lh;
        }
        auto row = [&](const char* k, int c) {
            m_hud.text(k, {rx + 14.0f * u, ly}, 20.0f * u, ink);
            m_hud.text(cents(c), {rx + rw - 14.0f * u, ly}, 20.0f * u, ink, TextAlign::Right);
            ly += lh;
        };
        m_hud.rect({rx + 12.0f * u, ly - 18.0f * u}, {rw - 24.0f * u, 1.0f * u}, ink);
        row("SUBTOTAL", r.subtotal);
        row("TAX", r.tax);
        row("TOTAL", r.total);
        row("CASH", r.paidDollars * 100 + r.coinsUsed);
        row("CHANGE", r.changeCents);
    }

    if (!mart.prompt().empty()) {
        const float baseY = H - 150.0f * u;
        const float tw = m_hud.textWidth(mart.prompt(), 32.0f * u);
        m_hud.rect({W * 0.5f - tw * 0.5f - 22.0f * u, baseY - 38.0f * u}, {tw + 44.0f * u, 52.0f * u}, Rgba::black(0.55f));
        m_hud.text(mart.prompt(), {W * 0.5f, baseY}, 32.0f * u, Rgba::white(), TextAlign::Center);
    }
    if (!mart.toast().empty() && mart.toastAge() < 6.0f) {
        const float a = std::clamp(6.0f - mart.toastAge(), 0.0f, 1.0f);
        m_hud.shadowedText(mart.toast(), {W * 0.5f, H - 232.0f * u}, 30.0f * u, Rgba::white(a), TextAlign::Center);
    }
    if (clerks && !clerks->prompt().empty() && mart.prompt().empty()) {
        const float baseY = H - 150.0f * u;
        const std::string& p = clerks->prompt();
        const float tw = m_hud.textWidth(p, 32.0f * u);
        m_hud.rect({W * 0.5f - tw * 0.5f - 22.0f * u, baseY - 38.0f * u}, {tw + 44.0f * u, 52.0f * u}, Rgba::black(0.55f));
        m_hud.text(p, {W * 0.5f, baseY}, 32.0f * u, Rgba::white(), TextAlign::Center);
        if (clerks->progress() >= 0.0f) { // the hold-E bar under it
            const float bw = tw + 44.0f * u;
            m_hud.rect({W * 0.5f - bw * 0.5f, baseY + 16.0f * u}, {bw, 6.0f * u}, Rgba::black(0.5f));
            m_hud.rect({W * 0.5f - bw * 0.5f, baseY + 16.0f * u}, {bw * clerks->progress(), 6.0f * u}, Rgba{0.95f, 0.8f, 0.2f, 1.0f});
        }
    }
    if (clerks && !clerks->toast().empty() && clerks->toastAge() < 6.0f && !(mart.toastAge() < clerks->toastAge())) {
        const float a = std::clamp(6.0f - clerks->toastAge(), 0.0f, 1.0f);
        m_hud.shadowedText(clerks->toast(), {W * 0.5f, H - 232.0f * u}, 30.0f * u, Rgba::white(a), TextAlign::Center);
    }
}

} // namespace sandbox::shops
