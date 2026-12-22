// Instruments and menus.
#include "Game.h"

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace farwake {

using glm::dvec3;
using glm::vec2;
using glm::vec3;
using redline::Rgba;
using redline::TextAlign;

namespace {
constexpr Rgba kInk{0.93f, 0.95f, 0.96f, 1.0f}, kDim{0.66f, 0.71f, 0.75f, 1.0f}, kAmber{1.0f, 0.7f, 0.28f, 1.0f}, kTeal{0.36f, 0.86f, 0.88f, 1.0f}, kRed{1.0f, 0.36f, 0.3f, 1.0f}, kGreen{0.5f, 0.92f, 0.55f, 1.0f};
constexpr Rgba kPanel{0.035f, 0.05f, 0.065f, 0.92f}, kRow{1, 1, 1, 0.05f}, kHover{0.36f, 0.86f, 0.88f, 0.2f};

// Draws in units of a 1080-line screen, whatever the window is.
struct Ui {
    redline::OverlayCanvas& c;
    float k;
    vec2 mouse;
    bool click;
    void rect(vec2 a, vec2 s, Rgba q) { c.rect(a * k, s * k, q); }
    float text(const std::string& t, vec2 at, float h, Rgba q, TextAlign a = TextAlign::Left) { return c.text(t, at * k, h * k, q, a) / k; }
    float shade(const std::string& t, vec2 at, float h, Rgba q, TextAlign a = TextAlign::Left) { return c.shadowedText(t, at * k, h * k, q, a) / k; }
    float width(const std::string& t, float h) { return c.textWidth(t, h * k) / k; }
    void bar(vec2 a, vec2 s, float f, Rgba q)
    {
        rect(a - vec2(1), s + vec2(2), Rgba::black(0.4f));
        rect(a, {s.x * clamp01(f), s.y}, q);
    }
    bool over(vec2 a, vec2 s) const { return mouse.x >= a.x && mouse.y >= a.y && mouse.x < a.x + s.x && mouse.y < a.y + s.y; }
    bool button(vec2 a, vec2 s, const std::string& t, bool on = true, Rgba ink = kInk, float h = 21)
    {
        const bool hot = on && over(a, s);
        rect(a, s, hot ? kHover : Rgba{1, 1, 1, on ? 0.09f : 0.03f});
        text(t, {a.x + s.x * 0.5f, a.y + s.y * 0.5f + h * 0.34f}, h, on ? ink : kDim.withAlpha(0.5f), TextAlign::Center);
        return hot && click;
    }
    // Words in a column; returns how far down it got.
    float paragraph(const std::string& t, vec2 at, float wide, float h, Rgba q)
    {
        float y = at.y;
        size_t i = 0;
        std::string line;
        auto put = [&] {
            text(line, {at.x, y}, h, q);
            y += h * 1.42f;
            line.clear();
        };
        while (i < t.size()) {
            if (t[i] == '\n') {
                put();
                ++i;
                continue;
            }
            size_t e = i;
            while (e < t.size() && t[e] != ' ' && t[e] != '\n')
                ++e;
            const std::string w = t.substr(i, e - i);
            if (!line.empty() && width(line + " " + w, h) > wide)
                put();
            line += (line.empty() ? "" : " ") + w;
            i = e + (e < t.size() && t[e] == ' ' ? 1 : 0);
        }
        put();
        return y;
    }
};
std::string num(float v) { return std::to_string(int(std::lround(v))); }
std::string cost(const std::array<std::pair<Item, int>, 3>& needs)
{
    std::string s;
    for (const auto& [i, n] : needs)
        if (n > 0)
            s += (s.empty() ? "" : ",  ") + std::to_string(n) + " " + itemName(i);
    return s;
}
} // namespace

std::vector<Game::Mark> Game::marks() const
{
    std::vector<Mark> m;
    for (const Planet& p : m_system.planets)
        m.push_back({p.name, p.center, {0.75f, 0.85f, 0.95f}});
    m.push_back({m_system.stationName, m_system.station, {0.4f, 0.9f, 0.9f}});
    for (size_t i = 0; i < m_system.belts.size(); ++i)
        m.push_back({"Rock belt " + std::to_string(i + 1), m_system.belts[i].center, {0.8f, 0.7f, 0.55f}});
    for (const auto& [key, r] : m_records)
        if (key.first == m_system.at.key())
            for (const BaseRecord& b : r.bases)
                m.push_back({b.name, r.planet.center + b.at, {0.5f, 1.0f, 0.6f}});
    for (Mark& k : m)
        k.target = k.name == m_targetName;
    return m;
}

std::string Game::objective() const
{
    const Item part = Item::PartThruster;
    if (m_ship.thruster == 0) {
        if (have(part) > 0 || m_bag[size_t(part)] > 0)
            return shipClose() ? "Fit the thruster: press Tab, open Ship, then Fit" : "Bring the thruster back to your ship";
        return "Find a thruster. A ship came down nearby: press C to sound for it";
    }
    if (m_ship.fuel < 8 && m_landing == Landing::Landed)
        return "Gather fuel: nectar pods, lumen crystals or carbon. Then board and use the refiner";
    if (m_landing == Landing::Landed && m_visited.size() < 2 && m_ship.jump == 0 && m_records.size() < 2)
        return "Board, sit at the controls and press G to take off";
    if (m_ship.jump == 0)
        return "Find or buy a jump drive: search wrecks, or dock at " + m_system.stationName;
    if (m_visited.size() < 2)
        return have(Item::JumpCell) > 0 ? "Leave the planet, press M and jump to another star" : "Make a jump cell: 25 lumen, 8 copper";
    return "";
}

void Game::hud(float dt)
{
    (void)dt;
    m_canvas.begin(m_renderer.overlay);
    if (m_mode == Mode::Dead)
        return;
    Ui u{m_canvas, m_ui, m_window.cursorPosition() / m_ui, m_click};
    const vec2 S = m_screen;
    const bool foot = m_mode == Mode::OnFoot || m_mode == Mode::Eva, fly = m_mode == Mode::Flying;
    const glm::mat4 vp = m_camera.projection * m_camera.view;
    // Where a place shows on the screen; false if behind.
    auto shown = [&](const dvec3& at, vec2& out) {
        const glm::vec4 p = vp * glm::vec4(m_frame.toLocal(at), 1.0f);
        if (p.w <= 0.01f)
            return false;
        out = {(p.x / p.w * 0.5f + 0.5f) * S.x, (0.5f - p.y / p.w * 0.5f) * S.y};
        return out.x > -50 && out.x < S.x + 50 && out.y > -50 && out.y < S.y + 50;
    };
    // ---- Markers ----
    std::vector<Mark> all;
    if (fly)
        all = marks();
    else if (foot) {
        for (Mark& m : marks())
            if (m.color.g > 0.99f || m_mode == Mode::Eva)
                all.push_back(m);
        all.push_back({m_ship.name, m_shipAt + m_shipAxes[1] * double(type().height), {1.0f, 0.75f, 0.35f}});
    }
    if (foot || fly)
        for (const Mark& m : m_pinged)
            all.push_back(m);
    // The one you look at gets its name first; names never pile up.
    const auto centred = [&](const Mark& m) {
        vec2 p(1e6f);
        return m.target ? -1.0f : (shown(m.at, p) ? glm::distance(p, S * 0.5f) : 1e9f);
    };
    std::sort(all.begin(), all.end(), [&](const Mark& a, const Mark& b) { return centred(a) < centred(b); });
    std::vector<vec2> named;
    for (const Mark& m : all) {
        vec2 p;
        const double d = glm::distance(m.at, m_eye);
        if (!shown(m.at, p) || d < 6)
            continue;
        if (fly && m_near >= 0 && m.name == world().name && !m.target)
            continue;
        const Rgba q{m.color.r, m.color.g, m.color.b, m.target ? 1.0f : 0.8f};
        const float r = m.target ? 9.0f : 5.0f;
        m_canvas.quad((p + vec2(0, -r)) * m_ui, (p + vec2(r, 0)) * m_ui, (p + vec2(0, r)) * m_ui, (p + vec2(-r, 0)) * m_ui, q);
        const float middle = glm::length(p - S * 0.5f);
        if ((middle < 330 || m.target || foot) && std::none_of(named.begin(), named.end(), [&](const vec2& q) { return std::abs(q.x - p.x) < 130 && std::abs(q.y - p.y) < 58; })) {
            named.push_back(p);
            u.shade(m.name, p + vec2(0, -r - 8), 18, q, TextAlign::Center);
            u.shade(distanceText(d), p + vec2(0, r + 18), 16, kDim, TextAlign::Center);
        }
    }
    for (const Craft& c : m_crafts) {
        vec2 p;
        if (fly && shown(c.at, p)) {
            const Rgba q = c.hostile ? kRed : kGreen;
            m_canvas.frame((p - vec2(16)) * m_ui, vec2(32) * m_ui, 2 * m_ui, q);
            u.shade(c.name + "  " + distanceText(glm::distance(c.at, m_shipAt)), p + vec2(0, 34), 16, q, TextAlign::Center);
            if (c.hostile) { // where to aim
                const double t = glm::distance(c.at, m_shipAt) / 1500.0;
                vec2 a;
                if (shown(c.at + (c.velocity - m_shipVelocity) * t, a))
                    m_canvas.ring(a * m_ui, 7 * m_ui, 2 * m_ui, kRed);
            }
        }
    }
    // ---- Middle ----
    const vec2 mid = S * 0.5f;
    if (m_panel == Panel::None) {
        if (foot) {
            m_canvas.disc(mid * m_ui, 2.2f * m_ui, Rgba::white(0.9f));
            if (m_tool == Tool::Cutter && m_heat > 0.02f && !m_buildMode)
                m_canvas.arc(mid * m_ui, 15 * m_ui, 18 * m_ui, -1.57f, -1.57f + 6.283f * m_heat, m_heat > 0.8f ? kRed : kAmber);
            if (m_scan > 0 && m_scan < 1)
                m_canvas.arc(mid * m_ui, 26 * m_ui, 30 * m_ui, -1.57f, -1.57f + 6.283f * m_scan, kTeal);
        } else if (fly) {
            m_canvas.ring(mid * m_ui, 13 * m_ui, 1.6f * m_ui, Rgba::white(0.75f));
            m_canvas.disc((mid + m_stick * 90.0f) * m_ui, 4 * m_ui, kTeal);
        } else
            m_canvas.disc(mid * m_ui, 1.8f * m_ui, Rgba::white(0.6f));
        if (!m_prompt.empty())
            u.shade(m_prompt, {mid.x, S.y * 0.66f}, 24, kInk, TextAlign::Center);
        if (!m_scanName.empty() && m_window.isKeyDown(redline::Key::F)) {
            const vec2 at(mid.x + 60, mid.y - 60);
            u.rect(at, {430, 92}, kPanel);
            u.rect(at, {4, 92}, m_scanKnown ? kGreen : kTeal);
            u.text(m_scanName, at + vec2(18, 32), 26, kInk);
            u.paragraph(m_scanKnown ? m_scanAbout : "Scanning", at + vec2(18, 58), 395, 17, kDim);
        }
        if (const std::string o = m_guide ? objective() : ""; !o.empty())
            u.shade(o, {mid.x, 78}, 21, kAmber, TextAlign::Center);
    }
    // ---- Compass ----
    if (m_mode == Mode::OnFoot && m_near >= 0) {
        const glm::dmat3 a = axesFor(world().up(m_at), dvec3(0, 1, 0.001));
        const dvec3 f = m_frame.dirToWorld(m_ahead);
        const double me = std::atan2(glm::dot(f, a[0]), -glm::dot(f, a[2]));
        u.rect({mid.x - 260, 30}, {520, 2}, Rgba::white(0.4f));
        static const char* names[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
        auto at = [&](double bearing) { return std::remainder(bearing - me, 2 * kPi) / 1.1 * 260.0; };
        for (int i = 0; i < 8; ++i)
            if (const double x = at(i * kPi / 4); std::abs(x) < 255)
                u.shade(names[i], {mid.x + float(x), 24}, i % 2 ? 15.0f : 20.0f, i % 2 ? kDim : kInk, TextAlign::Center);
        for (const Mark& m : all) {
            const dvec3 d = m.at - m_at;
            if (const double x = at(std::atan2(glm::dot(d, a[0]), -glm::dot(d, a[2]))); std::abs(x) < 255)
                m_canvas.disc(vec2(mid.x + float(x), 38) * m_ui, 4 * m_ui, {m.color.r, m.color.g, m.color.b, 1});
        }
    }
    // ---- Bottom left: you ----
    {
        const vec2 at(36, S.y - 104);
        u.bar(at, {250, 9}, m_shield / 100, kTeal);
        u.bar(at + vec2(0, 16), {250, 13}, m_health / 100, m_health < 30 ? kRed : kInk);
        if (foot) {
            u.bar(at + vec2(0, 37), {170, 6}, m_guard / 100, m_guard < 25 ? kRed : kAmber);
            u.shade("Suit", at + vec2(180, 44), 15, kDim);
            u.bar(at + vec2(0, 52), {170, 6}, m_jet, kGreen);
            u.shade("Jetpack", at + vec2(180, 59), 15, kDim);
        }
        u.shade(withCommas(m_credits) + " credits", at + vec2(0, -14), 19, kInk);
    }
    // ---- Bottom right: what is in your hand, or the ship ----
    if (foot) {
        const vec2 at(S.x - 36, S.y - 60);
        if (m_buildMode) {
            const PieceInfo& i = pieceInfo(m_piece);
            u.shade(i.name, at + vec2(0, -30), 30, kAmber, TextAlign::Right);
            u.shade(i.about, at + vec2(0, -4), 17, kDim, TextAlign::Right);
            bool can = true;
            for (const auto& [it, n] : i.cost)
                can &= n <= 0 || have(it) >= n;
            u.shade(cost(i.cost), at + vec2(0, 22), 19, can ? kInk : kRed, TextAlign::Right);
        } else {
            const ToolInfo& t = toolInfo(m_tool);
            u.shade(t.name, at, 28, kInk, TextAlign::Right);
            u.shade(t.item >= 0 ? std::to_string(have(Item(t.item))) + " charges" + (m_charges.empty() ? "" : ", " + std::to_string(m_charges.size()) + " set") : t.about, at + vec2(0, 25), 17, kDim, TextAlign::Right);
            float x = at.x;
            for (int i = int(Tool::Count) - 1; i >= 0; --i) {
                u.shade(std::to_string(i + 1), {x, at.y - 34}, 17, int(m_tool) == i ? kAmber : (m_owned[i] ? kInk : kDim.withAlpha(0.35f)), TextAlign::Right);
                x -= 24;
            }
        }
    }
    if (fly || m_mode == Mode::Aboard || m_mode == Mode::Eva) {
        const vec2 at(S.x - 300, S.y - 150);
        u.shade(m_ship.name + ", " + type().name, at + vec2(0, -14), 19, kInk);
        u.bar(at, {264, 9}, m_ship.shieldPart ? m_ship.shield / (40.0f * float(m_ship.shieldPart) * type().hull / 200.0f) : 0, kTeal);
        u.bar(at + vec2(0, 16), {264, 13}, m_ship.hull / type().hull, m_ship.hull < type().hull * 0.3f ? kRed : kInk);
        u.bar(at + vec2(0, 38), {264, 9}, m_ship.fuel / type().tank, m_ship.fuel < type().tank * 0.15f ? kRed : kAmber);
        u.shade("Fuel " + num(m_ship.fuel) + " / " + num(type().tank), at + vec2(0, 68), 17, kDim);
        std::string bad;
        if (!m_ship.fires.empty())
            bad += std::to_string(m_ship.fires.size()) + (m_ship.fires.size() > 1 ? " fires  " : " fire  ");
        if (!m_ship.breaches.empty())
            bad += std::to_string(m_ship.breaches.size()) + (m_ship.breaches.size() > 1 ? " breaches  " : " breach  ");
        if (m_ship.engineHurt > 0.02f)
            bad += "engine " + num(100 - m_ship.engineHurt * 100) + "%";
        if (!bad.empty())
            u.shade(bad, at + vec2(0, 92), 19, kRed);
    }
    if (fly) {
        const double v = glm::length(m_shipVelocity);
        const vec2 at(mid.x, S.y - 70);
        u.shade(v > 3000 ? num(float(v / 1000)) + " km/s" : num(float(v)) + " m/s", at, 34, m_pulse ? kTeal : kInk, TextAlign::Center);
        u.bar(at + vec2(-110, 14), {220, 6}, m_throttle, kInk);
        if (m_near >= 0) {
            const double over = world().altitude(m_shipAt) - std::max(double(m_globes[size_t(m_near)]->heightAt(m_shipAt)), world().sea ? 0.0 : -1e9);
            u.shade(distanceText(std::max(0.0, over)) + " above " + world().name, at + vec2(0, 44), 18, kDim, TextAlign::Center);
        } else
            u.shade(m_auto ? "Autopilot: " + m_targetName : m_system.name, at + vec2(0, 44), 18, kDim, TextAlign::Center);
        if (m_landing == Landing::Air && m_panel == Panel::None && m_targetName.empty())
            u.shade("X  target     R  autopilot     Space  pulse     G  land     E  leave the seat     M  map", {mid.x, S.y - 8}, 15, kDim, TextAlign::Center);
    }
    // ---- News ----
    float y = 130;
    for (const auto& [t, s] : m_messages) {
        u.shade(t, {36, y}, 20, kInk.withAlpha(clamp01(s * 1.5f)));
        y += 28;
    }
    if (m_near >= 0 && m_sky.stormAmount > 0.35f && (foot || fly))
        u.shade(stormName(m_sky.storm), {S.x - 36, 60}, 22, kAmber, TextAlign::Right);
    if (m_warp >= 0) {
        // Star lines past the glass
        Rng r(uint64_t(m_warp * 30));
        const float g = std::min(1.0f, m_warp / 2.4f) * (m_warp > 2.7f ? std::max(0.0f, 1 - (m_warp - 2.7f) / 1.2f) : 1.0f);
        for (int i = 0; i < 150; ++i) {
            const float a = r.range(0, 6.2832f), d = r.range(60, 900), l = d * 0.5f * g;
            const vec2 q(std::cos(a), std::sin(a));
            m_canvas.line((mid + q * d) * m_ui, (mid + q * (d + l)) * m_ui, (1 + d * 0.003f) * m_ui, m_warpKind == 2 ? Rgba{0.8f, 0.5f, 1.0f, 0.5f * g} : Rgba{0.7f, 0.85f, 1.0f, 0.5f * g});
        }
    }
}

void Game::menus()
{
    if (m_panel == Panel::None || m_mode == Mode::Dead)
        return;
    Ui u{m_canvas, m_ui, m_window.cursorPosition() / m_ui, m_click};
    const vec2 S = m_screen, size(1240, 760), at = (S - size) * 0.5f;
    auto beep = [&](const char* s = "ui/confirm") { m_sounds->flat(s, 0.35f); };
    if (m_panel == Panel::Read) {
        const vec2 a((S.x - 760) * 0.5f, S.y * 0.28f);
        u.rect(a, {760, 430}, kPanel);
        u.rect(a, {760, 3}, kAmber);
        u.text(m_readTitle, a + vec2(36, 54), 30, kInk);
        u.paragraph(m_readText, a + vec2(36, 104), 690, 22, kInk.withAlpha(0.9f));
        if (u.button(a + vec2(600, 372), {130, 38}, "Close") || m_window.wasKeyPressed(redline::Key::Enter)) {
            m_panel = Panel::None;
            beep("ui/back");
        }
        return;
    }
    if (m_panel == Panel::Pause || m_panel == Panel::Help) {
        u.rect({0, 0}, S, Rgba::black(0.55f));
        if (m_panel == Panel::Pause) {
            u.text("Farwake", {S.x * 0.5f, S.y * 0.26f}, 84, kInk, TextAlign::Center);
            u.text(m_universe.name + "  /  " + m_galaxy.name + "  /  " + m_system.name, {S.x * 0.5f, S.y * 0.26f + 38}, 21, kDim, TextAlign::Center);
            const vec2 b(S.x * 0.5f - 160, S.y * 0.38f);
            if (u.button(b, {320, 48}, "Resume"))
                m_panel = Panel::None;
            if (u.button(b + vec2(0, 60), {320, 48}, "Controls"))
                m_panel = Panel::Help;
            if (u.button(b + vec2(0, 120), {320, 48}, m_guide ? "Hints: on" : "Hints: off"))
                m_guide = !m_guide;
            if (u.button(b + vec2(0, 180), {154, 48}, "Quieter"))
                m_volume = std::max(0.0f, m_volume - 0.1f), beep();
            if (u.button(b + vec2(166, 180), {154, 48}, "Louder"))
                m_volume = std::min(1.0f, m_volume + 0.1f), beep();
            if (u.button(b + vec2(0, 240), {320, 48}, "Save"))
                saveNow(), say("Saved."), m_panel = Panel::None;
            if (u.button(b + vec2(0, 300), {320, 48}, "Save and quit")) {
                saveNow();
                m_quit = true;
            }
            return;
        }
        static const char* rows[][2] = {{"W A S D", "Walk"}, {"Shift", "Run, or boost in a ship"}, {"Space", "Jump; hold in the air for the jetpack; pulse drive in a ship"}, {"Mouse", "Look, or steer"},
                                        {"1 to 5, wheel", "Tools: cutter, bolt rifle, scattergun, thumper, charges"}, {"Left / right button", "Use the tool / its second use (dig, set off charges)"}, {"E", "Use, board, pick up, talk, leave the seat"},
                                        {"F (hold)", "Scan a plant or animal; dock at a station"}, {"C", "Sounder: find wrecks, vaults, caves and ore"}, {"B", "Build. R turns, wheel chooses, X removes"}, {"T  /  H", "Torch  /  medkit"},
                                        {"G", "Take off or land"}, {"X  /  R", "Target what you look at  /  autopilot there"}, {"A D", "Roll, in a ship"}, {"V", "See your ship from outside"}, {"Tab", "Pack, crafting and ship parts"}, {"J  /  M", "Catalogue  /  star map"}};
        const vec2 a(S.x * 0.5f - 430, S.y * 0.5f - 380);
        u.rect(a, {860, 760}, kPanel);
        u.text("Controls", a + vec2(40, 58), 34, kInk);
        float y = 108;
        for (const auto& r : rows) {
            u.text(r[0], a + vec2(40, y), 20, kAmber);
            u.text(r[1], a + vec2(270, y), 20, kInk);
            y += 34;
        }
        if (u.button(a + vec2(690, 700), {130, 40}, "Close"))
            m_panel = Panel::None;
        return;
    }
    if (m_panel == Panel::Build)
        return;
    u.rect(at, size, kPanel);
    u.rect(at, {size.x, 3}, kTeal);
    // Tabs
    const bool shop = m_panel == Panel::Trade || m_panel == Panel::Yard;
    if (!shop) {
        static const std::pair<const char*, Panel> tabs[] = {{"Pack", Panel::Bag}, {"Make", Panel::Craft}, {"Ship", Panel::Ship}, {"Map", Panel::Map}, {"Catalogue", Panel::Catalogue}};
        float x = at.x + 30;
        for (const auto& [t, p] : tabs) {
            if (u.button({x, at.y + 22}, {130, 40}, t, true, m_panel == p ? kAmber : kInk)) {
                m_panel = p;
                m_page = 0;
                beep("ui/move");
                return;
            }
            x += 140;
        }
    } else
        u.text(m_panel == Panel::Trade ? (m_page == 0 ? "Trade goods" : "Fuel, parts and gear") : "Shipyard", at + vec2(30, 54), 32, kInk);
    u.text(withCommas(m_credits) + " credits", at + vec2(size.x - 40, 50), 23, kAmber, TextAlign::Right);
    const vec2 in = at + vec2(30, 92);
    const bool ship = shipClose();

    if (m_panel == Panel::Bag) {
        const int hold = holdSpace();
        u.text("On you   " + std::to_string(held(m_bag)) + " / 600", in + vec2(0, 14), 21, kDim);
        u.text(ship ? "Aboard the " + m_ship.name + "   " + std::to_string(held(m_hold)) + " / " + std::to_string(hold) : "Your ship is too far away", in + vec2(610, 14), 21, kDim);
        for (int side = 0; side < 2; ++side) {
            if (side == 1 && !ship)
                break;
            Bag &from = side ? m_hold : m_bag, &to = side ? m_bag : m_hold;
            float y = 32;
            int col = 0;
            for (int i = 0; i < kItems; ++i) {
                if (from[size_t(i)] <= 0)
                    continue;
                const vec2 a = in + vec2(float(side) * 610 + float(col) * 288, y);
                const bool hot = u.over(a, {280, 36});
                u.rect(a, {280, 36}, hot ? kHover : kRow);
                u.text(itemName(Item(i)), a + vec2(12, 25), 20, kInk);
                u.text(std::to_string(from[size_t(i)]), a + vec2(268, 25), 20, kAmber, TextAlign::Right);
                if (hot && u.click && ship) {
                    const int n = std::min(from[size_t(i)], std::max(0, (side ? 600 : hold) - held(to)));
                    from[size_t(i)] -= n;
                    to[size_t(i)] += n;
                    beep("ui/move");
                }
                y += 42;
                if (y > 560)
                    y = 32, ++col;
            }
        }
        u.text(ship ? "Click a stack to move it across." : "Come back to your ship to load it.", at + vec2(30, size.y - 28), 18, kDim);
        if (ship && u.button(at + vec2(size.x - 210, size.y - 62), {180, 42}, "Refuel ship"))
            refuel();
        if (ship && u.button(at + vec2(size.x - 420, size.y - 62), {196, 42}, "Load everything")) {
            for (int i = 0; i < kItems; ++i) {
                if (i == int(Item::Charge) || i == int(Item::Medkit))
                    continue;
                const int n = std::min(m_bag[size_t(i)], std::max(0, hold - held(m_hold)));
                m_bag[size_t(i)] -= n;
                m_hold[size_t(i)] += n;
            }
            beep();
        }
    } else if (m_panel == Panel::Craft) {
        float y = 6;
        for (const Recipe& r : recipes()) {
            const vec2 a = in + vec2(0, y);
            bool can = true;
            for (const auto& [i, n] : r.needs)
                can &= n <= 0 || have(i) >= n;
            u.rect(a, {1180, 62}, kRow);
            u.text(std::string(itemName(r.makes)) + (r.count > 1 ? " x" + std::to_string(r.count) : ""), a + vec2(16, 28), 23, kInk);
            u.text(r.about, a + vec2(16, 50), 16, kDim);
            u.text(cost(r.needs), a + vec2(420, 38), 20, can ? kInk : kRed);
            u.text("have " + std::to_string(have(r.makes)), a + vec2(1010, 38), 18, kDim, TextAlign::Right);
            if (u.button(a + vec2(1040, 10), {126, 42}, "Make", can))
                craft(r);
            y += 70;
        }
    } else if (m_panel == Panel::Ship) {
        const ShipType& t = type();
        u.text(m_ship.name + ", " + t.name, in + vec2(0, 24), 30, kInk);
        u.text(t.role + ".  Hull " + num(m_ship.hull) + " / " + num(t.hull) + ".  Fuel " + num(m_ship.fuel) + " / " + num(t.tank) + ".  Crew " + std::to_string(m_crew.size() + 1) + " / " + std::to_string(std::max(2, t.crew)) + ".", in + vec2(0, 54), 19, kDim);
        struct Slot { const char* name; int level; Item part; const char* about; };
        const Slot slots[] = {{"Thruster", m_ship.thruster, Item::PartThruster, "Lifts off, flies in air"}, {"Pulse drive", m_ship.pulse, Item::PartPulse, "Between planets"}, {"Jump drive", m_ship.jump, Item::PartJump, "Between stars. Burns jump cells"},
                              {"Gulf drive", m_ship.gulf, Item::PartGulf, "Between galaxies. Burns gulf cores"}, {"Veil drive", m_ship.veil, Item::PartVeil, "Between universes. Burns veil keys"}, {"Shield", m_ship.shieldPart, Item::PartShield, "Takes hits before the hull does"},
                              {"Guns", m_ship.gun, Item::PartGun, "Left button"}, {"Scanner", m_ship.scanner, Item::PartScanner, "The sounder reaches farther"}};
        float y = 80;
        for (const Slot& s : slots) {
            const vec2 a = in + vec2(0, y);
            u.rect(a, {860, 52}, kRow);
            u.text(s.name, a + vec2(16, 33), 22, s.level ? kInk : kDim);
            u.text(s.level ? "Mark " + std::to_string(s.level) : "Missing", a + vec2(200, 33), 20, s.level ? kTeal : kRed);
            u.text(s.about, a + vec2(330, 33), 18, kDim);
            const int n = have(s.part);
            if (u.button(a + vec2(712, 7), {136, 38}, n ? (s.level ? "Improve" : "Fit") : "No part", n > 0 && ship && s.level < 3))
                install(s.part);
            y += 58;
        }
        const vec2 r = in + vec2(900, 80);
        if (u.button(r, {280, 46}, "Refuel", ship))
            refuel();
        if (u.button(r + vec2(0, 56), {280, 46}, "Patch hull (1 plate)", ship && have(Item::Plate) > 0 && m_ship.hull < t.hull)) {
            take(Item::Plate, 1);
            m_ship.hull = std::min(t.hull, m_ship.hull + 60);
            beep("guns/slide_rack");
        }
        u.paragraph("Fires and breaches are mended where they are: walk up to them and hold E.", r + vec2(0, 136), 280, 17, kDim);
    } else if (m_panel == Panel::Map) {
        if (u.button(in + vec2(0, 0), {150, 36}, "This system", true, m_page == 0 ? kAmber : kInk, 18))
            m_page = 0;
        if (u.button(in + vec2(158, 0), {150, 36}, "Stars", true, m_page == 1 ? kAmber : kInk, 18))
            m_page = 1;
        if (u.button(in + vec2(316, 0), {150, 36}, "Farther", true, m_page == 2 ? kAmber : kInk, 18))
            m_page = 2;
        if (m_page == 0) {
            u.text(m_system.name, in + vec2(0, 82), 30, kInk);
            u.text("Trade " + num(m_system.trade * 100) + "%.  Piracy " + num(m_system.piracy * 100) + "%.", in + vec2(0, 110), 18, kDim);
            float y = 128;
            const dvec3 here = m_mode == Mode::OnFoot || m_mode == Mode::Eva ? m_at : m_shipAt;
            for (const Mark& m : marks()) {
                if (y > 590)
                    break;
                const vec2 a = in + vec2(0, y);
                const bool hot = u.over(a, {1180, 36});
                u.rect(a, {1180, 36}, hot ? kHover : kRow);
                u.text(m.name, a + vec2(14, 25), 20, m.target ? kAmber : kInk);
                std::string about;
                for (size_t i = 0; i < m_system.planets.size(); ++i) {
                    const Planet& p = m_system.planets[i];
                    if (p.name != m.name)
                        continue;
                    const auto it = m_records.find({m_system.at.key(), int(i)});
                    about = it == m_records.end() ? "Undiscovered" + std::string(p.parent >= 0 ? " moon" : "") : std::string(biomeName(Biome(p.biome))) + (p.parent >= 0 ? " moon" : "") + ".  " + num(p.temperature) + " C.  Gravity " + num(p.gravity / 9.81f * 100) + "%" + (p.storm ? ".  " + std::string(stormName(Storm(p.storm))) : "");
                }
                u.text(about, a + vec2(360, 25), 18, kDim);
                u.text(distanceText(glm::distance(m.at, here)), a + vec2(1166, 25), 19, kDim, TextAlign::Right);
                if (hot && u.click) {
                    m_targetName = m.name;
                    beep("ui/move");
                }
                y += 41;
            }
            u.text("Click to choose a target, then R in the pilot's seat to fly there.", at + vec2(30, size.y - 28), 18, kDim);
        } else if (m_page == 1) {
            const float range = type().jump * (0.7f + 0.3f * float(std::max(1, m_ship.jump)));
            if (!(m_pinsFor == m_system.at) || m_pins.empty()) {
                m_pins = starsNear(m_system.at, 95);
                m_pinsFor = m_system.at;
                m_mapPick = -1;
            }
            const vec2 mid = at + vec2(size.x * 0.4f, size.y * 0.54f);
            if (m_window.isMouseDown(redline::MouseButton::Right))
                m_mapTurn += m_window.mouseDelta() * 0.005f;
            else
                m_mapTurn.x += 0.0006f;
            m_mapZoom = std::clamp(m_mapZoom * (1 + m_window.scrollDelta() * 0.1f), 0.5f, 3.5f);
            const vec3 here = starPlace(m_system.at);
            const float scale = 4.2f * m_mapZoom, cx = std::cos(m_mapTurn.x), sx = std::sin(m_mapTurn.x), ct = std::cos(m_mapTurn.y), st = std::sin(m_mapTurn.y);
            m_canvas.ring(mid * m_ui, range * scale * m_ui, 1.5f * m_ui, kTeal.withAlpha(0.4f));
            int hot = -1;
            float close = 16;
            for (size_t i = 0; i < m_pins.size(); ++i) {
                const vec3 d = m_pins[i].place - here;
                const float x = d.x * cx - d.z * sx, z = d.x * sx + d.z * cx, y = d.y * ct - z * st, depth = d.y * st + z * ct;
                const vec2 p = mid + vec2(x, -y) * scale;
                if (p.x < at.x + 10 || p.x > at.x + 830 || p.y < at.y + 140 || p.y > at.y + size.y - 20)
                    continue;
                const bool home = m_pins[i].at == m_system.at, reach = glm::length(d) <= range, seen = m_visited.count(m_pins[i].at.key()) > 0;
                const vec3 c = m_pins[i].color;
                m_canvas.disc(p * m_ui, (home ? 7.0f : 2.6f + depth * 0.012f) * m_ui, {c.r, c.g, c.b, reach ? 1.0f : 0.35f});
                if (seen)
                    m_canvas.ring(p * m_ui, 7 * m_ui, 1.2f * m_ui, kGreen.withAlpha(0.7f));
                if (int(i) == m_mapPick)
                    m_canvas.ring(p * m_ui, 12 * m_ui, 2 * m_ui, kAmber);
                if (home)
                    u.shade("You are here", p + vec2(0, -14), 16, kInk, TextAlign::Center);
                if (const float q = glm::distance(p, u.mouse); q < close && !home) {
                    close = q;
                    hot = int(i);
                }
            }
            if (hot >= 0) {
                const vec3 d = m_pins[size_t(hot)].place - here;
                u.shade(m_pins[size_t(hot)].name + "  " + num(glm::length(d)) + " ly", u.mouse + vec2(16, -10), 18, kInk);
                if (u.click) {
                    m_mapPick = hot;
                    beep("ui/move");
                }
            }
            const vec2 r = at + vec2(870, 150);
            u.text("Jump range " + num(range) + " light years", r, 19, kDim);
            u.text("Jump cells: " + std::to_string(have(Item::JumpCell)), r + vec2(0, 28), 19, kDim);
            if (m_mapPick >= 0 && size_t(m_mapPick) < m_pins.size()) {
                const StarPin& p = m_pins[size_t(m_mapPick)];
                const float d = glm::distance(p.place, here);
                const StarSystem s = systemOf(p.at);
                u.text(p.name, r + vec2(0, 90), 30, kAmber);
                u.text(num(d) + " light years", r + vec2(0, 120), 19, kInk);
                u.text(std::to_string(s.planets.size()) + " worlds.  Piracy " + num(s.piracy * 100) + "%", r + vec2(0, 148), 19, kInk);
                float y = 182;
                for (const Planet& w : s.planets) {
                    u.text(w.name + (m_visited.count(p.at.key()) ? std::string(", ") + biomeName(Biome(w.biome)) : ""), r + vec2(0, y), 17, kDim);
                    y += 23;
                }
                if (u.button(at + vec2(870, 620), {330, 52}, d > range ? "Out of range" : (m_ship.jump ? "Jump" : "No jump drive"), d <= range && m_ship.jump > 0, kAmber, 24))
                    jump(p.at, 0);
            }
            u.text("Right button turns, wheel zooms.", at + vec2(30, size.y - 28), 17, kDim);
        } else {
            u.text(m_universe.name, in + vec2(0, 90), 34, kInk);
            u.text(m_universe.rule, in + vec2(0, 120), 20, kDim);
            u.text("Galaxy: " + m_galaxy.name, in + vec2(0, 152), 22, kInk);
            u.text("Across the gulf.  Gulf cores: " + std::to_string(have(Item::GulfCore)) + (m_ship.gulf ? "" : ".  No gulf drive"), in + vec2(0, 214), 21, kTeal);
            for (int i = 0; i < 3; ++i) {
                const uint64_t g = nextGalaxy(m_system.at.universe, m_system.at.galaxy, i);
                if (u.button(in + vec2(float(i) * 395, 232), {380, 66}, galaxyOf(m_system.at.universe, g).name, m_ship.gulf > 0 && have(Item::GulfCore) > 0)) {
                    SystemAddress a = m_system.at;
                    a.galaxy = g;
                    a.x = a.y = a.z = a.star = 0;
                    while (starsNear(a, 14).empty())
                        ++a.x;
                    jump(starsNear(a, 14).front().at, 1);
                }
            }
            u.text("Through the veil.  Veil keys: " + std::to_string(have(Item::VeilKey)) + (m_ship.veil ? "" : ".  No veil drive"), in + vec2(0, 364), 21, Rgba{0.8f, 0.6f, 1.0f, 1.0f});
            for (int i = 0; i < 3; ++i) {
                const uint64_t n = nextUniverse(m_system.at.universe, i);
                const Universe w = universeOf(n);
                const vec2 a = in + vec2(float(i) * 395, 382);
                if (u.button(a, {380, 66}, w.name, m_ship.veil > 0 && have(Item::VeilKey) > 0)) {
                    int planet = 0;
                    jump(startingSystem(n, &planet), 2);
                }
                u.paragraph(w.rule, a + vec2(4, 92), 370, 17, kDim);
            }
        }
    } else if (m_panel == Panel::Catalogue) {
        float y = 10;
        if (m_near >= 0 && m_flora) {
            const PlanetRecord& r = m_records.at({m_system.at.key(), m_near});
            u.text(r.planet.name, in + vec2(0, 24), 28, kInk);
            u.text(std::string(biomeName(Biome(r.planet.biome))) + ".  Found by " + r.finder + ".  Plants " + std::to_string(r.flora.size()) + ".  Animals " + std::to_string(r.fauna.size()) + " of " + std::to_string(m_fauna->kinds().size()) + ".", in + vec2(0, 52), 19, kDim);
            y = 72;
            for (size_t i = 0; i < m_fauna->kinds().size() && y < 340; ++i) {
                const Beast& b = m_fauna->kinds()[i];
                const bool known = r.fauna.count(int(i)) > 0;
                u.rect(in + vec2(0, y), {585, 30}, kRow);
                u.text(known ? b.name : "Unknown animal", in + vec2(12, y + 21), 18, known ? kAmber : kDim);
                if (known)
                    u.text(b.temper == Temper::Fierce ? "Fierce" : (b.temper == Temper::Shy ? "Shy" : "Calm"), in + vec2(570, y + 21), 17, kDim, TextAlign::Right);
                y += 34;
            }
            float z = 72;
            for (const int i : r.flora) {
                if (z > 330 || size_t(i) >= m_flora->species().size())
                    break;
                const Species& s = m_flora->species()[size_t(i)];
                u.rect(in + vec2(595, z), {585, 30}, kRow);
                u.text(s.name, in + vec2(607, z + 21), 18, kGreen);
                if (s.item >= 0)
                    u.text(itemName(Item(s.item)), in + vec2(1165, z + 21), 17, kDim, TextAlign::Right);
                z += 34;
            }
            y = std::max(y, z) + 14;
        }
        u.text("Worlds found: " + std::to_string(m_records.size()) + ".  Systems charted: " + std::to_string(m_visited.size()) + ".", in + vec2(0, y + 16), 21, kInk);
        y += 32;
        const float top = y;
        int col = 0;
        for (const auto& [key, r] : m_records) {
            const vec2 a = in + vec2(float(col) * 395, y);
            u.rect(a, {385, 46}, kRow);
            u.text(r.planet.name, a + vec2(10, 21), 18, key.first == m_system.at.key() ? kAmber : kInk);
            u.text(std::string(biomeName(Biome(r.planet.biome))) + ", " + std::to_string(r.fauna.size() + r.flora.size()) + " kinds, " + std::to_string(r.bases.size()) + " bases", a + vec2(10, 39), 15, kDim);
            y += 51;
            if (y > 600)
                y = top, ++col;
            if (col > 2)
                break;
        }
        const char* mood[] = {"Traders", "Pirates", "Settlers"};
        for (int i = 0; i < 3; ++i) {
            const vec2 a = at + vec2(30 + float(i) * 395, size.y - 46);
            u.text(mood[i], a + vec2(0, 16), 18, kDim);
            u.rect(a + vec2(100, 6), {240, 6}, Rgba::white(0.12f));
            u.rect(a + vec2(100 + 120 + std::min(0.0f, m_reach[i]) * 120, 6), {std::abs(m_reach[i]) * 120 + 2, 6}, m_reach[i] < 0 ? kRed : kGreen);
        }
    } else if (m_panel == Panel::Trade) {
        const bool goods = m_page == 0;
        Rng r(hashOf(m_system.at.key(), 31));
        std::vector<int> list;
        if (goods)
            for (int i = 0; i <= int(Item::Plate); ++i)
                list.push_back(i);
        else {
            list = {int(Item::Lumen), int(Item::Nectar), int(Item::JumpCell), int(Item::GulfCore), int(Item::Charge), int(Item::Medkit), int(Item::PartThruster), int(Item::PartPulse), int(Item::PartJump), int(Item::PartShield), int(Item::PartGun), int(Item::PartScanner)};
        }
        const float mood = 1.0f - 0.15f * m_reach[m_mode == Mode::Station ? 0 : 2];
        float y = 0;
        for (const int i : list) {
            const float local = Rng(hashOf(m_system.at.key(), 40, i)).range(0.7f, 1.4f);
            const int buy = std::max(1, int(float(priceOf(Item(i))) * local * 1.25f * mood)), sell = std::max(1, int(float(priceOf(Item(i))) * local * 0.8f / mood));
            const vec2 a = in + vec2(0, y);
            const bool bulk = i < int(Item::Relic);
            u.rect(a, {1180, 44}, kRow);
            u.text(itemName(Item(i)), a + vec2(14, 30), 21, kInk);
            u.text("have " + std::to_string(have(Item(i))), a + vec2(330, 30), 18, kDim);
            const int n = bulk ? 10 : 1;
            if (u.button(a + vec2(560, 5), {290, 34}, "Buy " + std::to_string(n) + " for " + withCommas(int64_t(buy) * n), m_credits >= int64_t(buy) * n, kInk, 18)) {
                m_credits -= int64_t(buy) * n;
                give(Item(i), n, true);
                beep("shop/receipt");
            }
            const int s = std::min(n, have(Item(i)));
            if (u.button(a + vec2(870, 5), {290, 34}, "Sell " + std::to_string(std::max(s, 1)) + " for " + withCommas(int64_t(sell) * std::max(s, 1)), s > 0, kInk, 18)) {
                take(Item(i), s);
                m_credits += int64_t(sell) * s;
                m_reach[0] = std::min(1.0f, m_reach[0] + 0.004f);
                beep("shop/till_open");
            }
            y += 49;
        }
        static const std::pair<Tool, int> guns[] = {{Tool::Scatter, 1800}, {Tool::Thumper, 3200}};
        float x = 0;
        for (const auto& [t, price] : guns) {
            if (!m_owned[int(t)] && u.button(at + vec2(30 + x, size.y - 62), {330, 42}, std::string(toolInfo(t).name) + "  " + withCommas(price), m_credits >= price)) {
                m_credits -= price;
                m_owned[int(t)] = true;
                beep("guns/slide_rack");
            }
            x += 345;
        }
        if (u.button(at + vec2(size.x - 330, size.y - 62), {300, 42}, goods ? "Fuel, parts and gear" : "Trade goods")) {
            m_page = 1 - m_page;
            beep("ui/move");
        }
    } else if (m_panel == Panel::Yard) {
        float y = 0;
        const int trade = type().price / 2;
        for (int i = 0; i < kShipCount; ++i) {
            const ShipType& t = m_types[size_t(i)];
            const vec2 a = in + vec2(0, y);
            u.rect(a, {1180, 92}, i == m_ship.type ? Rgba{0.36f, 0.86f, 0.88f, 0.12f} : kRow);
            u.text(t.name, a + vec2(16, 32), 27, kInk);
            u.text(t.role + ".  " + num(t.length) + " m.  Hull " + num(t.hull) + ".  Hold " + std::to_string(t.slots * 25) + ".  Range " + num(t.jump) + " ly", a + vec2(200, 31), 18, kTeal);
            u.paragraph(t.about, a + vec2(16, 58), 860, 17, kDim);
            const int64_t price = int64_t(t.price) - trade;
            const bool fits = held(m_hold) <= t.slots * 25 && int(m_crew.size()) + 1 <= std::max(2, t.crew);
            if (i == m_ship.type)
                u.text("Yours", a + vec2(1080, 55), 22, kAmber, TextAlign::Center);
            else if (u.button(a + vec2(985, 22), {180, 48}, !fits ? "Too small" : (price >= 0 ? withCommas(price) : "+" + withCommas(-price)), fits && m_credits >= price)) {
                m_credits -= price;
                m_ship.type = i;
                m_ship.hull = t.hull;
                m_ship.fuel = std::max(m_ship.fuel, t.tank * 0.5f);
                m_ship.fires.clear();
                m_ship.breaches.clear();
                m_ship.engineHurt = 0;
                m_ship.thruster = std::max(m_ship.thruster, 1);
                m_ship.pulse = std::max(m_ship.pulse, 1);
                if (i >= 2)
                    m_ship.jump = std::max(m_ship.jump, 1);
                m_ship.name = makeName(hashOf(m_system.at.key(), i, int64_t(m_time)), 1);
                m_ship.paint = vec3(0);
                for (Person& c : m_crew)
                    c.at = c.home = dvec3(t.inside.entry);
                say("The " + m_ship.name + " is yours. Half the old one's price came off the bill.", 8);
                beep("ui/sting_rev");
            }
            y += 100;
        }
        const int fix = int((type().hull - m_ship.hull) * 2.0f + float(m_ship.fires.size() + m_ship.breaches.size()) * 60 + m_ship.engineHurt * 200);
        if (u.button(at + vec2(30, size.y - 66), {330, 44}, fix > 0 ? "Full repair  " + withCommas(fix) : "Nothing to repair", fix > 0 && m_credits >= fix)) {
            m_credits -= fix;
            m_ship.hull = type().hull;
            m_ship.fires.clear();
            m_ship.breaches.clear();
            m_ship.engineHurt = 0;
            beep("guns/slide_rack");
        }
        u.text("Paint, 200", at + vec2(400, size.y - 38), 19, kDim);
        for (int i = 0; i < 9; ++i) {
            const vec3 c = i == 8 ? vec3(0.08f) : (i == 7 ? vec3(0.85f) : hsv(float(i) / 7.0f, 0.62f, 0.7f));
            const vec2 a = at + vec2(510 + float(i) * 48, size.y - 64);
            u.rect(a, {40, 40}, {c.r, c.g, c.b, 1});
            if (u.over(a, {40, 40}) && u.click && m_credits >= 200) {
                m_credits -= 200;
                m_ship.paint = c;
                beep();
            }
        }
    }
}

} // namespace farwake
