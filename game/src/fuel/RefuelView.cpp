#include "fuel/RefuelView.h"

#include "CarModels.h"
#include "Cars.h"
#include "Simulation.h"
#include "fuel/Forecourt.h"
#include "fuel/FuelSystem.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <redline/Textures.h>
#include <redline/MeshBuilder.h>

namespace sandbox::fuel {

using redline::Material;
using redline::Rgba;
using redline::TextAlign;

namespace {

// A frame whose +Z points along `dir` (and +Y as near to up as it can).
glm::mat3 along(glm::vec3 dir)
{
    const float len = glm::length(dir);
    dir = len > 1e-5f ? dir / len : glm::vec3(0.0f, 0.0f, 1.0f);
    glm::vec3 up(0.0f, 1.0f, 0.0f);
    if (std::abs(glm::dot(up, dir)) > 0.97f)
        up = glm::vec3(1.0f, 0.0f, 0.0f);
    const glm::vec3 x = glm::normalize(glm::cross(up, dir));
    const glm::vec3 y = glm::cross(dir, x);
    return glm::mat3(x, y, dir);
}

// A real automatic nozzle (OPW 11B-style, made up from photos on the reference
// board): cast aluminium body, a hand guard looping under the trigger, the
// trigger with its latch clip, a scuff guard on the grip in the grade's colour,
// and the 21 mm (0.84 in, the federal limit) spout bent down at the tip.
redline::MeshData buildNozzle()
{
    redline::MeshBuilder mb;
    const glm::vec3 alu{0.62f, 0.63f, 0.64f}, dark{0.08f, 0.08f, 0.09f}, guard{0.07f, 0.07f, 0.075f};
    auto metal = [&](size_t first, float rough) {
        auto& v = mb.data().vertices;
        for (size_t i = first; i < v.size(); ++i)
            v[i].uv = {rough, 0.0f};
    };
    // Body: from the swivel at the back (-Z, where the hose screws on) to the spout's root.
    size_t f = mb.vertexCount();
    mb.loft({{{0.0f, 0.0f, -0.20f}, 0.022f, 0.022f, alu},
             {{0.0f, 0.0f, -0.16f}, 0.026f, 0.026f, alu},
             {{0.0f, 0.005f, -0.10f}, 0.030f, 0.036f, alu},
             {{0.0f, 0.012f, -0.02f}, 0.030f, 0.040f, alu},
             {{0.0f, 0.010f, 0.03f}, 0.024f, 0.030f, alu},
             {{0.0f, 0.004f, 0.06f}, 0.016f, 0.016f, alu}},
            {1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, 14, Material::Metal);
    metal(f, 0.35f);
    // The grip's rubber scuff guard (black) over the top of the body.
    mb.loft({{{0.0f, 0.03f, -0.17f}, 0.024f, 0.012f, dark},
             {{0.0f, 0.034f, -0.10f}, 0.030f, 0.014f, dark},
             {{0.0f, 0.036f, -0.04f}, 0.030f, 0.014f, dark}},
            {1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, 10, Material::Plain);
    // Hand guard: a flat loop from the swivel down under the trigger and back up to the body.
    f = mb.vertexCount();
    mb.box({-0.006f, -0.075f, -0.17f}, {0.006f, -0.064f, -0.02f}, alu, Material::Metal);
    mb.box({-0.006f, -0.075f, -0.03f}, {0.006f, -0.02f, -0.018f}, alu, Material::Metal);
    mb.box({-0.006f, -0.07f, -0.185f}, {0.006f, -0.02f, -0.17f}, alu, Material::Metal);
    metal(f, 0.4f);
    // The trigger (lever) and its latch clip.
    mb.box({-0.008f, -0.055f, -0.14f}, {0.008f, -0.03f, -0.045f}, {0.15f, 0.15f, 0.16f}, Material::Plain);
    mb.box({-0.004f, -0.064f, -0.12f}, {0.004f, -0.056f, -0.09f}, alu * 0.8f, Material::Plain);
    // The spout: straight, then bent down at the tip, with its retaining spring 7.6 cm back.
    f = mb.vertexCount();
    std::vector<redline::LoftRing> spout;
    for (int i = 0; i <= 8; ++i) {
        const float t = float(i) / 8.0f;
        const float z = 0.06f + 0.19f * t;
        const float y = -0.004f - 0.05f * t * t;
        spout.push_back({{0.0f, y, z}, 0.0105f, 0.0105f, alu * 1.05f});
    }
    mb.loft(spout, {1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, 10, Material::Metal);
    metal(f, 0.25f);
    for (int k = 0; k < 6; ++k) {
        const float z = 0.075f + 0.012f * float(k);
        mb.loft({{{0.0f, -0.0045f, z}, 0.0135f, 0.0135f, guard}, {{0.0f, -0.0045f, z + 0.006f}, 0.0135f, 0.0135f, guard}},
                {1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, 8, Material::Plain);
    }
    return mb.data();
}

// One length of hose (25 mm, black rubber with a faint ridge), 1 m long along +Z: stretched per segment.
redline::MeshData buildHoseSegment()
{
    redline::MeshBuilder mb;
    const glm::vec3 rubber{0.045f, 0.045f, 0.05f};
    mb.loft({{{0.0f, 0.0f, 0.0f}, 0.0135f, 0.0135f, rubber}, {{0.0f, 0.0f, 1.0f}, 0.0135f, 0.0135f, rubber}},
            {1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, 10, Material::Plain, false, false);
    return mb.data();
}

Rgba rgb(glm::vec3 c, float a = 1.0f) { return {c.r, c.g, c.b, a}; }

// The grade buttons' colours on US pumps: regular white/black, plus blue, premium red, diesel green.
Rgba gradeColour(Grade g)
{
    switch (g) {
    case Grade::Regular: return {0.92f, 0.92f, 0.90f, 1.0f};
    case Grade::Midgrade: return {0.20f, 0.42f, 0.86f, 1.0f};
    case Grade::Premium: return {0.86f, 0.18f, 0.16f, 1.0f};
    case Grade::Diesel: return {0.18f, 0.62f, 0.26f, 1.0f};
    default: return Rgba::white();
    }
}

} // namespace

RefuelView::RefuelView() = default;
RefuelView::~RefuelView() = default;

void RefuelView::loadHud()
{
    m_ready = m_hud.loadFont(redline::assetPath("fonts/bebasneue/BebasNeue-Regular.ttf"));
}

void RefuelView::holster(const Refuel& refuel, int& site, int& pump, int& side) const
{
    site = pump = -1;
    side = 0;
    if (!refuel.hoseOut())
        return;
    site = refuel.session().site;
    pump = refuel.session().pump;
    side = refuel.session().side;
}

void RefuelView::draw(const Refuel& refuel, const Simulation& sim, std::vector<redline::MeshInstance>& out)
{
    (void)sim;
    if (!refuel.hoseOut())
        return;
    if (!m_hoseSegment) {
        m_hoseSegment = std::make_unique<redline::Mesh>(buildHoseSegment());
        m_nozzle = std::make_unique<redline::Mesh>(buildNozzle());
    }
    const glm::vec3 a = refuel.hosePost();
    const glm::vec3 dir = refuel.nozzleDir();
    const glm::mat3 nozzleR = along(dir);
    // The nozzle's swivel (where the hose goes in) is 20 cm behind its spout's root.
    const glm::vec3 nozzlePos = refuel.nozzle() - nozzleR * glm::vec3(0.0f, 0.0f, 0.22f);
    out.push_back({m_nozzle.get(), nozzleR, nozzlePos});
    const glm::vec3 b = nozzlePos + nozzleR * glm::vec3(0.0f, 0.0f, -0.2f);
    // The hose: 4 m of it between its post and the nozzle, hanging in a sag (a
    // parabola standing in for the catenary), so the slack shows when the car is close.
    constexpr float kHoseLength = 4.0f;
    const float span = glm::length(b - a);
    const float sag = span < kHoseLength ? 0.5f * std::sqrt(std::max(0.0f, kHoseLength * kHoseLength - span * span)) * 0.6f : 0.02f;
    const glm::vec3 mid = 0.5f * (a + b) + glm::vec3(0.0f, -sag, 0.0f);
    const glm::vec3 c1 = a + glm::vec3(0.0f, -0.3f, 0.0f); // it leaves the post heading down
    constexpr int kSegs = 18;
    glm::vec3 prev = a;
    for (int i = 1; i <= kSegs; ++i) {
        const float t = float(i) / float(kSegs);
        // A cubic through the post, its downward lead, the sag and the nozzle.
        const float u = 1.0f - t;
        glm::vec3 p = u * u * u * a + 3.0f * u * u * t * c1 + 3.0f * u * t * t * mid + t * t * t * b;
        // Never below the concrete.
        p.y = std::max(p.y, a.y - 1.55f + 0.02f);
        const glm::vec3 d = p - prev;
        const float len = glm::length(d);
        if (len > 1e-4f) {
            glm::mat3 R = along(d);
            R[2] *= len; // stretch the 1 m segment to this length
            out.push_back({m_hoseSegment.get(), R, prev});
        }
        prev = p;
    }
}

void RefuelView::drawHud(const Refuel& refuel, const Simulation& sim, redline::Renderer& renderer, glm::ivec2 size,
                         float realTime, bool hidden)
{
    if (hidden || size.x <= 0 || !m_ready)
        return;
    m_hud.append(renderer.overlay);
    const float W = float(size.x), H = float(size.y), u = H / 1080.0f;

    // The gauge: while driving it shows for 8 s after getting in, and whenever below a quarter.
    uint32_t id = 0;
    const Tank* tank = refuel.carTank(sim, &id);
    const Car* car = sim.playerCar();
    if (car && car->id != m_gaugeCar) {
        m_gaugeCar = car->id;
        m_gaugeSince = realTime;
    }
    if (!car)
        m_gaugeCar = 0;
    const bool pumping = refuel.session().stage == PumpStage::Pumping;
    if (tank && tank->capacity > 0.0f && (car || pumping)) {
        const CarDesign& d = carCatalogue()[size_t(car ? car->model : 0)];
        const TankSpec spec = tankSpecFor(d);
        const float since = realTime - m_gaugeSince;
        float alpha = since < 8.0f ? 1.0f : std::clamp(1.0f - (since - 8.0f) / 0.8f, 0.0f, 1.0f);
        if (tank->fraction() < 0.25f || pumping)
            alpha = 1.0f;
        if (alpha > 0.0f)
            drawGauge(*tank, spec, W, H, u, realTime, alpha);
    }
    if (refuel.counterOpen())
        drawCounter(refuel, sim, W, H, u);
    else if (refuel.session().stage != PumpStage::None && refuel.session().stage != PumpStage::SeeCashier)
        drawScreen(refuel, sim, W, H, u, realTime);

    // The prompt, bottom middle (the places' style).
    if (!refuel.prompt().empty()) {
        const float baseY = H - 150.0f * u;
        const float tw = m_hud.textWidth(refuel.prompt(), 32.0f * u);
        m_hud.rect({W * 0.5f - tw * 0.5f - 22.0f * u, baseY - 38.0f * u}, {tw + 44.0f * u, 52.0f * u}, Rgba::black(0.55f));
        m_hud.text(refuel.prompt(), {W * 0.5f, baseY}, 32.0f * u, Rgba::white(), TextAlign::Center);
    }
    if (!refuel.toast().empty() && refuel.toastAge() < 6.0f) {
        const float a = std::clamp(6.0f - refuel.toastAge(), 0.0f, 1.0f);
        m_hud.shadowedText(refuel.toast(), {W * 0.5f, H - 232.0f * u}, 30.0f * u, Rgba::white(a), TextAlign::Center);
    }
}

void RefuelView::drawGauge(const Tank& tank, const TankSpec& spec, float W, float H, float u, float t, float alpha)
{
    (void)W;
    // Beside the minimap (it ends 366 px from the left at 1080p), on its bottom line.
    const float x = 388.0f * u, y = H - 74.0f * u;
    const float w = 168.0f * u, h = 10.0f * u;
    const float f = std::clamp(tank.fraction(), 0.0f, 1.0f);
    const bool low = f <= 0.125f;
    const Rgba amber{1.0f, 0.68f, 0.12f, alpha}, red{0.95f, 0.18f, 0.12f, alpha};
    const Rgba fill = low ? red : f < 0.25f ? amber : Rgba::white(0.92f * alpha);
    m_hud.rect({x - 10.0f * u, y - 40.0f * u}, {w + 64.0f * u, 64.0f * u}, Rgba::black(0.45f * alpha));
    // The pump icon (the lamp): a body, a window, the hose and nozzle hook; lit red and blinking when low.
    const bool lit = low && std::fmod(t, 1.0f) < 0.6f;
    const Rgba icon = lit ? red : Rgba::white(0.8f * alpha);
    const glm::vec2 ip{x, y - 28.0f * u};
    m_hud.rect(ip, {14.0f * u, 22.0f * u}, icon);
    m_hud.rect(ip + glm::vec2(3.0f * u, 3.0f * u), {8.0f * u, 6.0f * u}, Rgba::black(0.8f * alpha));
    m_hud.line(ip + glm::vec2(14.0f * u, 6.0f * u), ip + glm::vec2(20.0f * u, 10.0f * u), 2.0f * u, icon);
    m_hud.line(ip + glm::vec2(20.0f * u, 10.0f * u), ip + glm::vec2(20.0f * u, 19.0f * u), 2.0f * u, icon);
    // Which side the filler is on: the little arrow every real gauge has.
    const float ax = ip.x + 28.0f * u, ay = ip.y + 11.0f * u;
    if (spec.fillerSide > 0) // car frame +X is the car's left
        m_hud.triangle({ax, ay}, {ax + 7.0f * u, ay - 5.0f * u}, {ax + 7.0f * u, ay + 5.0f * u}, Rgba::white(0.8f * alpha));
    else
        m_hud.triangle({ax + 7.0f * u, ay}, {ax, ay - 5.0f * u}, {ax, ay + 5.0f * u}, Rgba::white(0.8f * alpha));
    // The bar with its E . 1/2 . F marks.
    const float bx = x + 44.0f * u;
    m_hud.rect({bx, y - 22.0f * u}, {w, h}, Rgba::black(0.55f * alpha));
    m_hud.rect({bx, y - 22.0f * u}, {w * f, h}, fill);
    for (int i = 0; i <= 4; ++i) {
        const float mx = bx + w * float(i) / 4.0f;
        m_hud.rect({mx - 1.0f * u, y - 26.0f * u}, {2.0f * u, i % 2 == 0 ? 18.0f * u : 12.0f * u}, Rgba::white(0.75f * alpha));
    }
    m_hud.text("E", {bx, y + 14.0f * u}, 20.0f * u, Rgba::white(0.85f * alpha), TextAlign::Center);
    m_hud.text("F", {bx + w, y + 14.0f * u}, 20.0f * u, Rgba::white(0.85f * alpha), TextAlign::Center);
    char g[24];
    std::snprintf(g, sizeof g, "%.1f GAL", double(tank.gallons));
    m_hud.text(g, {bx + w * 0.5f, y + 14.0f * u}, 20.0f * u, Rgba::white(0.7f * alpha), TextAlign::Center);
    if (tank.knock > 0.05f)
        m_hud.text("ENGINE ROUGH", {bx, y - 32.0f * u}, 18.0f * u, amber);
}

void RefuelView::drawScreen(const Refuel& refuel, const Simulation& sim, float W, float H, float u, float t)
{
    (void)H;
    const PumpSession& s = refuel.session();
    const auto& sites = sim.fuel().world().fuelSites();
    if (s.site < 0 || s.site >= int(sites.size()))
        return;
    const FuelSite& site = sites[size_t(s.site)];
    const BrandInfo b = brandInfo(site.name);
    // A real dispenser's head: the brand's band on top, a dark LCD with SALE / GALLONS / PRICE,
    // the grade buttons under it each with its price, and the message line.
    const float pw = 430.0f * u, x = W - pw - 60.0f * u, y = 250.0f * u;
    const float ph = 470.0f * u;
    m_hud.rect({x - 6.0f * u, y - 6.0f * u}, {pw + 12.0f * u, ph + 12.0f * u}, Rgba::black(0.5f));
    m_hud.rect({x, y}, {pw, ph}, {0.86f, 0.86f, 0.84f, 0.96f});
    m_hud.rect({x, y}, {pw, 54.0f * u}, rgb(b.main, 0.98f));
    m_hud.rect({x, y + 54.0f * u}, {pw, 6.0f * u}, rgb(b.accent, 0.98f));
    m_hud.text(b.name, {x + 20.0f * u, y + 42.0f * u}, 40.0f * u, rgb(b.accent));
    m_hud.text("PUMP " + std::to_string(s.pump + 1), {x + pw - 20.0f * u, y + 42.0f * u}, 30.0f * u, rgb(b.accent),
               TextAlign::Right);
    // The LCD.
    const float lx = x + 18.0f * u, ly = y + 76.0f * u, lw = pw - 36.0f * u, lh = 150.0f * u;
    m_hud.rect({lx, ly}, {lw, lh}, {0.05f, 0.09f, 0.07f, 1.0f});
    const Rgba seg{0.55f, 0.98f, 0.62f, 1.0f};
    char sale[32], gal[32], ppg[32];
    std::snprintf(sale, sizeof sale, "%.2f", double(s.sale));
    std::snprintf(gal, sizeof gal, "%.3f", double(s.gallons));
    const float price = s.price > 0.0f ? s.price : pricePerGallon(site.name, Grade(std::clamp(s.pick, 0, 3)), refuel.day());
    std::snprintf(ppg, sizeof ppg, "%.3f", double(price));
    m_hud.text("SALE $", {lx + 12.0f * u, ly + 44.0f * u}, 22.0f * u, seg.withAlpha(0.7f));
    m_hud.text(sale, {lx + lw - 12.0f * u, ly + 48.0f * u}, 50.0f * u, seg, TextAlign::Right);
    m_hud.text("GALLONS", {lx + 12.0f * u, ly + 92.0f * u}, 22.0f * u, seg.withAlpha(0.7f));
    m_hud.text(gal, {lx + lw - 12.0f * u, ly + 94.0f * u}, 40.0f * u, seg, TextAlign::Right);
    m_hud.text("PRICE / GAL", {lx + 12.0f * u, ly + 134.0f * u}, 20.0f * u, seg.withAlpha(0.7f));
    m_hud.text(ppg, {lx + lw - 12.0f * u, ly + 136.0f * u}, 30.0f * u, seg, TextAlign::Right);
    if (refuel.flowGpm() > 0.1f && std::fmod(t, 0.5f) < 0.3f)
        m_hud.disc({lx + lw * 0.5f, ly + 128.0f * u}, 4.0f * u, seg);

    // Under it: the payment choice, or the grade buttons with their prices.
    float ry = ly + lh + 30.0f * u;
    if (s.stage == PumpStage::Payment) {
        const char* opts[2] = {"PAY AT PUMP (CARD)", "SEE CASHIER (PREPAY)"};
        for (int i = 0; i < 2; ++i) {
            const bool on = s.pick == i;
            m_hud.rect({lx, ry}, {lw, 48.0f * u}, on ? Rgba{0.12f, 0.12f, 0.13f, 1.0f} : Rgba{0.72f, 0.72f, 0.70f, 1.0f});
            m_hud.text(opts[i], {lx + lw * 0.5f, ry + 34.0f * u}, 28.0f * u, on ? Rgba::white() : Rgba{0.1f, 0.1f, 0.1f, 1.0f},
                       TextAlign::Center);
            ry += 58.0f * u;
        }
    } else {
        for (int g = 0; g < int(Grade::Count); ++g) {
            const Grade gr = Grade(g);
            const bool picked = s.stage == PumpStage::Grade ? s.pick == g : s.grade == gr;
            const float bw = (lw - 3.0f * 8.0f * u) / 4.0f, bx = lx + float(g) * (bw + 8.0f * u);
            const Rgba c = gradeColour(gr);
            m_hud.rect({bx, ry}, {bw, 70.0f * u}, picked ? c : c.withAlpha(0.35f));
            if (picked)
                m_hud.frame({bx - 3.0f * u, ry - 3.0f * u}, {bw + 6.0f * u, 76.0f * u}, 3.0f * u, Rgba{0.05f, 0.05f, 0.05f, 1.0f});
            const Rgba ink = gr == Grade::Regular ? Rgba{0.1f, 0.1f, 0.1f, 1.0f} : Rgba::white();
            m_hud.text(gradeOctane(gr), {bx + bw * 0.5f, ry + 34.0f * u}, 32.0f * u, ink, TextAlign::Center);
            m_hud.text(priceText(pricePerGallon(site.name, gr, refuel.day())), {bx + bw * 0.5f, ry + 60.0f * u}, 20.0f * u, ink,
                       TextAlign::Center);
        }
        ry += 92.0f * u;
    }
    // The message line: what the pump says now.
    std::string msg = s.message;
    if (s.stage == PumpStage::Receipt)
        msg += s.pick == 1 ? "   Receipt? YES" : "   Receipt? NO";
    m_hud.text(msg, {lx + lw * 0.5f, std::min(ry + 26.0f * u, y + ph - 18.0f * u)}, 24.0f * u, {0.08f, 0.08f, 0.09f, 1.0f},
               TextAlign::Center);
    if (s.pay == PayKind::Prepaid && s.limit > 0.0f) {
        char pre[48];
        std::snprintf(pre, sizeof pre, "PREPAID $%.2f", double(s.limit));
        m_hud.text(pre, {lx, ly - 6.0f * u}, 18.0f * u, {0.1f, 0.1f, 0.1f, 1.0f});
    }
}

void RefuelView::drawCounter(const Refuel& refuel, const Simulation& sim, float W, float H, float u)
{
    (void)sim;
    (void)H;
    const float pw = 380.0f * u, x = W - pw - 60.0f * u, y = 300.0f * u;
    m_hud.rect({x, y}, {pw, 360.0f * u}, Rgba::black(0.7f));
    m_hud.text("PREPAY FOR PUMP " + std::to_string(refuel.session().pump + 1), {x + 20.0f * u, y + 44.0f * u}, 30.0f * u,
               {0.95f, 0.78f, 0.25f, 1.0f});
    for (int i = 0; i < Refuel::kPrepayChoices; ++i) {
        const float a = Refuel::prepayAmount(i);
        char line[48];
        if (a > 0.0f)
            std::snprintf(line, sizeof line, "$%.0f", double(a));
        else
            std::snprintf(line, sizeof line, "FILL IT UP ($100 HOLD)");
        const bool on = refuel.counterPick() == i;
        const float ry = y + 70.0f * u + float(i) * 54.0f * u;
        if (on)
            m_hud.rect({x + 12.0f * u, ry}, {pw - 24.0f * u, 46.0f * u}, Rgba::white(0.16f));
        m_hud.text(line, {x + 28.0f * u, ry + 34.0f * u}, 30.0f * u, Rgba::white(on ? 1.0f : 0.7f));
    }
}

} // namespace sandbox::fuel
