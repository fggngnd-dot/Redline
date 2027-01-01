// Everything written on the screen: the count, the prompts, the map, the menus.
#include "Game.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace bay {

using glm::vec2;
using glm::vec3;
using redline::Rgba;
using redline::TextAlign;

namespace {
const Rgba kDark{0.05f, 0.06f, 0.075f, 0.74f}, kInk{0.05f, 0.06f, 0.075f, 1}, kWhite{1, 1, 1, 1}, kSoft{1, 1, 1, 0.66f}, kGold{1.0f, 0.82f, 0.30f, 1}, kGreen{0.36f, 0.93f, 0.45f, 1},
    kRed{1.0f, 0.42f, 0.36f, 1}, kYellow{1.0f, 0.85f, 0.25f, 1}, kBlue{0.45f, 0.72f, 1.0f, 1};
Rgba of(const vec3& c, float a = 1) { return {c.x, c.y, c.z, a}; }
} // namespace

bool Game::onScreen(const vec3& p, vec2& px) const
{
    const glm::vec4 c = m_camera.projection * m_camera.view * glm::vec4(p, 1);
    const float w = std::max(std::abs(c.w), 0.001f);
    px = vec2(0.5f + 0.5f * c.x / w, 0.5f - 0.5f * c.y / w) * m_size;
    return c.w > 0 && px.x > 0 && px.y > 0 && px.x < m_size.x && px.y < m_size.y;
}

bool Game::button(vec2 at, vec2 size, const std::string& text, Rgba color, bool enabled)
{
    const vec2 p = m_window.cursorPosition() - at;
    const bool over = enabled && !m_options.script && p.x >= 0 && p.y >= 0 && p.x < size.x && p.y < size.y;
    m_hud.rect(at, size, enabled ? color.withAlpha(over ? 1.0f : 0.82f) : Rgba{0.3f, 0.32f, 0.36f, 0.6f});
    if (over)
        m_hud.frame(at, size, 2 * m_ui, kWhite);
    m_hud.setFont(0);
    const float t = size.y * 0.5f;
    m_hud.text(text, {at.x + size.x * 0.5f, at.y + size.y * 0.5f + m_hud.capHeight(t) * 0.5f}, t, enabled ? kInk : kSoft, TextAlign::Center);
    if (over && m_click) {
        m_click = false;
        play("ui/move", 0.4f);
        return true;
    }
    return false;
}

void Game::hud()
{
    auto& d = m_hud;
    d.begin(m_renderer.overlay);
    const float u = m_ui = std::max(0.6f, m_size.y / 900.0f);
    const float W = m_size.x, H = m_size.y;
    auto big = [&](const std::string& t, vec2 p, float s, Rgba c, TextAlign a = TextAlign::Left) { d.setFont(m_bold); const float w = d.shadowedText(t, p, s * u, c, a); d.setFont(0); return w; };
    auto text = [&](const std::string& t, vec2 p, float s, Rgba c, TextAlign a = TextAlign::Left) { d.setFont(0); return d.shadowedText(t, p, s * u, c, a); };
    auto keycap = [&](const std::string& k, vec2 at, float s) { // returns the x after it
        d.setFont(0);
        const float w = std::max(s * u, d.textWidth(k, s * 0.72f * u) + 14 * u);
        d.rect(at, {w, s * u}, kWhite);
        d.text(k, {at.x + w * 0.5f, at.y + s * u * 0.73f}, s * 0.72f * u, kInk, TextAlign::Center);
        return at.x + w + 9 * u;
    };
    const Box here = m_mode == Mode::Walk ? Box{{m_eye.x, m_eye.z}, m_yaw, {}} : boxOf(m_cars[size_t(m_driving)]);

    if (m_panel != Panel::Map && m_panel != Panel::Won) {
        // How far along.
        const int done = int(std::count_if(m_lot.sections.begin(), m_lot.sections.end(), [](const Section& s) { return s.done(); }));
        d.rect({24 * u, 22 * u}, {262 * u, 104 * u}, kDark);
        const float w = big(std::to_string(m_parked), {38 * u, 70 * u}, 46, kWhite);
        text("/ " + std::to_string(parkedGoal()) + " parked", {38 * u + w + 9 * u, 69 * u}, 24, kSoft);
        d.rect({38 * u, 80 * u}, {234 * u, 7 * u}, {1, 1, 1, 0.18f});
        d.rect({38 * u, 80 * u}, {234 * u * float(m_parked) / float(std::max(1, parkedGoal())), 7 * u}, kGreen);
        text("Sections " + std::to_string(done) + " / " + std::to_string(m_lot.sections.size()), {38 * u, 113 * u}, 21, kWhite);
        text(std::to_string(m_points) + " points", {272 * u, 113 * u}, 21, kGold, TextAlign::Right);

        // The vehicle you look at or drive, and where it goes.
        const int i = m_mode == Mode::Walk ? m_looking : m_driving;
        if (i >= 0) {
            const Car& c = m_cars[size_t(i)];
            const Section& s = section(c);
            const Group& g = groups()[size_t(s.group)];
            const bool shut = c.bay < 0 && !open(c.section);
            const std::string name = shut ? "?" : model(c).name;
            d.setFont(0);
            const float wide = std::max(300 * u, d.textWidth(name, 30 * u) + 36 * u);
            d.rect({W - 24 * u - wide, 22 * u}, {wide, 104 * u}, kDark);
            d.rect({W - 24 * u - wide, 22 * u}, {wide, 36 * u}, of(g.color));
            d.setFont(m_bold);
            d.text(g.name, {W - 24 * u - wide + 14 * u, 48 * u}, 22 * u, kWhite);
            d.setFont(0);
            d.text(std::to_string(s.parked) + " / " + std::to_string(s.total), {W - 38 * u, 48 * u}, 22 * u, kWhite, TextAlign::Right);
            d.text(name, {W - 24 * u - wide + 14 * u, 88 * u}, 30 * u, kWhite);
            d.text(c.bay >= 0 ? "Parked" : shut ? "Opens at " + std::to_string(s.opensAt) + " parked" : "Needs parking", {W - 24 * u - wide + 14 * u, 114 * u}, 20 * u,
                   c.bay >= 0 ? kGreen : shut ? kRed : kYellow);
        }
    }

    if (m_panel == Panel::None) {
        // Where things are, in the world.
        auto marker = [&](const vec3& p, Rgba color, const std::string& label) {
            vec2 q;
            const bool seen = onScreen(p, q);
            const float edge = 60 * u;
            if (!seen) {
                // Off screen: an arrow at the edge, the short way round.
                const vec3 v = vec3(m_camera.view * glm::vec4(p, 1));
                vec2 dir(v.x, -v.y);
                if (glm::length(dir) < 0.01f)
                    dir = {0, 1};
                if (v.z > 0)
                    dir = {dir.x, std::abs(v.x) * 0.25f};
                dir = glm::normalize(dir);
                const vec2 half = m_size * 0.5f - edge;
                q = m_size * 0.5f + dir * std::min(half.x / std::max(0.001f, std::abs(dir.x)), half.y / std::max(0.001f, std::abs(dir.y)));
                const vec2 n(-dir.y, dir.x);
                d.triangle(q + dir * 20.0f * u, q + n * 10.0f * u, q - n * 10.0f * u, color);
            }
            d.disc(q, 8 * u, Rgba::black(0.6f));
            d.disc(q, 6 * u, color);
            if (!label.empty())
                text(label, {q.x, q.y + 28 * u}, 19, kWhite, TextAlign::Center);
        };
        if (m_mode == Mode::Drive) {
            const Car& c = m_cars[size_t(m_driving)];
            const Section& s = section(c);
            const float far = glm::distance(vec2(c.at.x, c.at.z), s.block.at);
            const vec2 q = glm::abs(s.block.local({c.at.x, c.at.z}));
            if (q.x > s.block.half.x + 2 || q.y > s.block.half.y + 2)
                marker({s.block.at.x, 8.5f, s.block.at.y}, of(groups()[size_t(s.group)].color), std::to_string(int(far)) + " m");
        }
        if (m_glowLeft > 0)
            for (const Car& c : m_cars)
                if (c.section == m_glowSection && c.bay < 0 && &c != (m_driving >= 0 ? &m_cars[size_t(m_driving)] : nullptr)) {
                    vec2 q;
                    if (onScreen(c.at + vec3(0, model(c).half.y + 0.6f, 0), q)) {
                        d.triangle(q + vec2(-8, -12) * u, q + vec2(8, -12) * u, q, kGreen);
                        text(std::to_string(int(glm::distance(c.at, m_eye))) + " m", {q.x, q.y - 17 * u}, 17, kWhite, TextAlign::Center);
                    }
                }

        const float low = H - 92 * u;
        auto prompt = [&](const std::string& key, const std::string& what, Rgba color) {
            d.setFont(0);
            const float w = d.textWidth(what, 26 * u) + (key.empty() ? 0 : 44 * u);
            float x = (W - w) * 0.5f;
            d.rect({x - 16 * u, low - 6 * u}, {w + 32 * u, 44 * u}, kDark);
            if (!key.empty())
                x = keycap(key, {x, low}, 32);
            d.text(what, {x, low + 25 * u}, 26 * u, color);
        };
        if (m_mode == Mode::Walk) {
            d.disc(m_size * 0.5f, 3.2f * u, Rgba::black(0.5f));
            d.disc(m_size * 0.5f, 2.2f * u, kWhite);
            if (m_looking >= 0) {
                const Car& c = m_cars[size_t(m_looking)];
                if (c.bay < 0 && open(c.section))
                    prompt("E", model(c).bike >= 0 ? "Ride" : "Drive", kWhite);
            }
        } else if (m_mode == Mode::Drive) {
            const Car& c = m_cars[size_t(m_driving)];
            const float v = std::abs(motion().ahead) * 3.6f;
            if (m_fit == Fit::Wrong)
                prompt("", "Wrong section. This one goes in " + std::string(groups()[size_t(section(c).group)].name), kRed);
            else if (m_fit == Fit::Outside)
                prompt("", "Get all of it between the lines", kYellow);
            else if (m_fit == Fit::Inside)
                prompt("", v > 1 ? "Stop here" : "Parking...", kGreen);
            else if (v < 1)
                prompt("E", m_bike ? "Get off" : "Get out", kSoft);
            char n[24];
            std::snprintf(n, sizeof n, "%.0f", double(v));
            d.rect({24 * u, H - 92 * u}, {168 * u, 68 * u}, kDark);
            const float w = big(n, {38 * u, H - 44 * u}, 46, kWhite);
            text("km/h", {38 * u + w + 7 * u, H - 44 * u}, 20, kSoft);
            d.rect({24 * u, H - 30 * u}, {168 * u * std::min(1.0f, v / speedLimit()), 6 * u}, v > speedLimit() - 2 ? kYellow : kBlue);
        }
        // Abilities.
        struct Ability { const char* key; const char* name; bool have; float wait, whole; };
        const Ability list[] = {{"1", "Teleport", m_jumpTo > 0, m_teleportIn, teleportWait()},
                                {"2", "Highlight", m_glowUp > 0, m_glowIn, glowWait() + glowTime()},
                                {"3", allMaxed() ? "Valet" : "???", allMaxed(), m_valetIn, 20}};
        float x = W - 24 * u - 3 * 92 * u;
        for (const Ability& a : list) {
            const vec2 at{x, H - 92 * u}, size{84 * u, 68 * u};
            d.rect(at, size, kDark);
            if (a.have && a.wait > 0)
                d.rect({at.x, at.y + size.y * (1 - a.wait / a.whole)}, {size.x, size.y * a.wait / a.whole}, {0.45f, 0.72f, 1.0f, 0.28f});
            big(a.have && a.wait > 0 ? std::to_string(int(std::ceil(a.wait))) : a.key, {at.x + size.x * 0.5f, at.y + 36 * u}, 28, a.have ? kWhite : Rgba{1, 1, 1, 0.3f}, TextAlign::Center);
            d.text(a.name, {at.x + size.x * 0.5f, at.y + 58 * u}, 17 * u, a.have ? kWhite : Rgba{1, 1, 1, 0.4f}, TextAlign::Center);
            x += 92 * u;
        }
        text("Tab upgrades   M map   H controls", {W - 24 * u, H - 102 * u}, 18, kSoft, TextAlign::Right);
    }
    float y = 176 * u;
    for (size_t k = m_notes.size(); k-- > 0;) {
        const Note& n = m_notes[k];
        const float a = std::min(1.0f, (3.5f - n.age) * 2) * std::min(1.0f, n.age * 8);
        big(n.text, {W * 0.5f, y}, k + 1 == m_notes.size() ? 32.0f : 23.0f, n.color.withAlpha(a), TextAlign::Center);
        y += 36 * u;
    }
    if (m_panel == Panel::Upgrades)
        upgradesPanel();
    else if (m_panel == Panel::Map)
        mapPanel();
    else if (m_panel != Panel::None)
        menuPanel();
    (void)here;
}

void Game::upgradesPanel()
{
    auto& d = m_hud;
    const float u = m_ui;
    const vec2 size{820 * u, 560 * u}, at = (m_size - size) * 0.5f;
    d.rect({0, 0}, m_size, Rgba::black(0.35f));
    d.rect(at, size, {0.07f, 0.08f, 0.10f, 0.95f});
    d.setFont(m_bold);
    d.text("UPGRADES", at + vec2(32, 58) * u, 40 * u, kWhite);
    d.text(std::to_string(m_points) + " points", at + vec2(788, 56) * u, 30 * u, kGold, TextAlign::Right);
    char a[5][120];
    std::snprintf(a[0], 120, "Lot limit %.0f km/h", double(speedLimit()));
    std::snprintf(a[1], 120, m_jumpTo ? "Jump to the nearest one of the same kind. Every %.0f s" : "Jump to the nearest one of the same kind", double(teleportWait()));
    std::snprintf(a[2], 120, m_glowUp ? "Light up every one of a kind for %.0f s" : "Light up every one of a kind", double(glowTime()));
    std::snprintf(a[3], 120, "Hold Shift to run");
    std::snprintf(a[4], 120, "Space to hop, high enough for a car's roof");
    const char* names[] = {"Speed limit", "Teleport", "Highlight", "Sprint", "Jump"};
    const int level[] = {m_speed, m_jumpTo, m_glowUp, m_sprint ? 1 : 0, m_jump ? 1 : 0}, top[] = {10, 10, 10, 1, 1};
    for (int i = 0; i < 5; ++i) {
        const vec2 p = at + vec2(32, 88 + 76 * i) * u;
        d.rect(p, {756 * u, 66 * u}, {1, 1, 1, 0.06f});
        d.setFont(0);
        d.text(names[i], p + vec2(16, 29) * u, 27 * u, kWhite);
        d.text(a[i], p + vec2(16, 54) * u, 19 * u, kSoft);
        for (int k = 0; k < top[i]; ++k)
            d.rect(p + vec2(590 - (top[i] - k) * 15, 17) * u, vec2(11, 13) * u, k < level[i] ? kGreen : Rgba{1, 1, 1, 0.16f});
        const int cost = price(i);
        if (button(p + vec2(610, 12) * u, vec2(130, 42) * u, cost ? "Buy  " + std::to_string(cost) : "Max", kGold, cost && cost <= m_points))
            buy(i);
    }
    d.setFont(0);
    d.text(allMaxed() ? "Valet: press 3 while driving and the car flies itself home." : "Something special opens when Speed, Teleport and Highlight are all full.", at + vec2(32, 498) * u, 21 * u, allMaxed() ? kGold : kSoft);
    d.text("Parked +1     Dead straight +1     Section finished +3          Tab closes this", at + vec2(32, 532) * u, 19 * u, kSoft);
}

void Game::mapPanel()
{
    auto& d = m_hud;
    const float u = m_ui;
    d.rect({0, 0}, m_size, {0.05f, 0.06f, 0.075f, 0.93f});
    const float k = std::min((m_size.x - 80 * u) / (m_lot.half.x * 2), (m_size.y - 150 * u) / (m_lot.half.y * 2));
    const vec2 mid{m_size.x * 0.5f, m_size.y * 0.5f + 28 * u};
    auto to = [&](const vec2& p) { return mid + vec2(-p.x, -p.y) * k; }; // (+x is on your left when you face +z)
    auto box = [&](const Box& b, Rgba c) {
        const vec2 a = b.across() * b.half.x, l = b.along() * b.half.y;
        d.quad(to(b.at - a - l), to(b.at + a - l), to(b.at + a + l), to(b.at - a + l), c);
    };
    d.rect(to(m_lot.half), m_lot.half * 2.0f * k, {0.17f, 0.18f, 0.20f, 1});
    for (const Bay& b : m_lot.bays) {
        Box y = b.box;
        y.half -= 0.15f;
        box(y, of(groups()[size_t(m_lot.sections[size_t(b.section)].group)].color, b.car >= 0 ? 0.35f : 0.55f));
    }
    for (const Car& c : m_cars)
        box(boxOf(c), c.bay >= 0 ? kGreen : !open(c.section) ? Rgba{0, 0, 0, 1} : of(glm::mix(groups()[size_t(section(c).group)].color, vec3(1), 0.35f)));
    d.setFont(0);
    for (size_t i = 0; i < m_lot.sections.size(); ++i) {
        const Section& s = m_lot.sections[i];
        const vec2 p = to({s.block.at.x, s.block.at.y + s.block.half.y});
        d.shadowedText(std::string(groups()[size_t(s.group)].name) + "  " + (open(int(i)) ? std::to_string(s.parked) + "/" + std::to_string(s.total) : "at " + std::to_string(s.opensAt)),
                       p - vec2(0, 5 * u), 17 * u, s.done() ? kGreen : open(int(i)) ? kWhite : kSoft, TextAlign::Center);
    }
    const vec2 me = m_mode == Mode::Walk ? vec2(m_eye.x, m_eye.z) : vec2(m_cars[size_t(m_driving)].at.x, m_cars[size_t(m_driving)].at.z);
    const vec2 f{-std::sin(m_yaw), -std::cos(m_yaw)}, n{-f.y, f.x}, q = to(me);
    d.triangle(q + f * 17.0f * u, q - f * 9.0f * u + n * 10.0f * u, q - f * 9.0f * u - n * 10.0f * u, kYellow);
    d.setFont(m_bold);
    d.text("THE LOT", {40 * u, 56 * u}, 40 * u, kWhite);
    d.setFont(0);
    d.text("Green is parked, black is locked (\"at 50\": opens when 50 are parked), the yellow arrow is you.   M closes this", {m_size.x - 40 * u, 52 * u}, 21 * u, kSoft, TextAlign::Right);
}

void Game::menuPanel()
{
    auto& d = m_hud;
    const float u = m_ui;
    const bool help = m_panel == Panel::Help, won = m_panel == Panel::Won;
    const vec2 size{(help ? 720.0f : 460.0f) * u, (help ? 560.0f : 470.0f) * u}, at = (m_size - size) * 0.5f;
    d.rect({0, 0}, m_size, Rgba::black(0.35f));
    d.rect(at, size, {0.07f, 0.08f, 0.10f, 0.95f});
    d.setFont(m_bold);
    d.text(help ? "BAY BY BAY" : won ? "SPOTLESS" : "PAUSED", at + vec2(32, 60) * u, 42 * u, kWhite);
    d.setFont(0);
    if (help) {
        d.text("Every car is in the wrong place. Find one, drive it to its own section,", at + vec2(32, 98) * u, 22 * u, kSoft);
        d.text("stop between the lines. Parking earns points, points buy upgrades.", at + vec2(32, 124) * u, 22 * u, kSoft);
        const char* rows[][2] = {{"W A S D", "Walk, drive"}, {"Mouse", "Look around, wheel zooms while driving"}, {"E", "Get in, get out"}, {"Space", "Handbrake (on foot: jump, once bought)"},
                                 {"V", "View from above while driving"}, {"R", "Put the car back on its wheels"}, {"1 2 3", "Abilities"}, {"Tab", "Upgrades"}, {"M", "Map"}, {"T", "Time of day"}, {"G", "Horn"}};
        for (int i = 0; i < 11; ++i) {
            d.text(rows[i][0], at + vec2(32, 164 + 29 * i) * u, 22 * u, kGold);
            d.text(rows[i][1], at + vec2(180, 164 + 29 * i) * u, 22 * u, kWhite);
        }
        if (button(at + vec2(32, 490) * u, vec2(656, 48) * u, "Start parking", kGold))
            setPanel(Panel::None);
        return;
    }
    const int minutes = int(m_played / 60);
    d.text((won ? "Every one of them is home. " : "") + std::to_string(m_parked) + " parked in " + std::to_string(minutes / 60) + " h " + std::to_string(minutes % 60) + " min", at + vec2(32, 96) * u, 22 * u, kSoft);
    float y = 122;
    auto item = [&](const std::string& t, Rgba c) {
        const bool hit = button(at + vec2(32, y) * u, vec2(396, 52) * u, t, c);
        y += 64;
        return hit;
    };
    const Rgba plain{0.82f, 0.85f, 0.90f, 1};
    if (item(won ? "Walk around" : "Resume", kGold))
        return setPanel(Panel::None);
    if (item("Controls", plain))
        return setPanel(Panel::Help);
    if (item(std::string("Time of day: ") + redline::Environment::timeOfDayName(redline::Environment::TimeOfDay(m_clock)), plain)) {
        m_clock = (m_clock + 1) % int(redline::Environment::TimeOfDay::Count);
        m_renderer.resetExposure = true;
    }
    if (item(m_asked ? "Really? This lot is lost" : "New mess", m_asked ? kRed : plain)) {
        if (!m_asked) {
            m_asked = true;
            return;
        }
        m_engine.reset();
        endRide();
        m_driving = -1;
        m_mode = Mode::Walk;
        newLot();
        m_feet->teleport({m_lot.start.x, 0.05f, m_lot.start.y});
        m_yaw = m_pitch = 0;
        save();
        return setPanel(Panel::None);
    }
    if (item("Save and quit", plain))
        m_quit = true;
}

} // namespace bay
