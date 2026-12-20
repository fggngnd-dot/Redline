#include "hud/Popups.h"
#include "../Island.h"
#include "../ShyTown.h"
#include "../World.h"

#include <redline/Textures.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>

namespace sandbox::hud {

using redline::Rgba;
using redline::TextAlign;

namespace {
constexpr float kPi = 3.14159265f;

const Rgba kPanel{0.02f, 0.02f, 0.03f, 0.80f};
const Rgba kRedTick{0.93f, 0.30f, 0.36f, 1.0f};   // Redline's red, as on the location tab
const Rgba kStreet{0.30f, 0.82f, 0.52f, 1.0f};    // street pills: a green accent
const Rgba kStreetPanel{0.03f, 0.13f, 0.08f, 0.86f};
const Rgba kWater{0.36f, 0.66f, 1.0f, 1.0f};
const Rgba kWaterPanel{0.03f, 0.08f, 0.17f, 0.86f};
const Rgba kAmber{1.0f, 0.70f, 0.20f, 1.0f};
const Rgba kBad{0.96f, 0.24f, 0.22f, 1.0f};
const Rgba kLampOn{1.0f, 0.86f, 0.36f, 1.0f};

std::string upper(std::string s)
{
    for (char& c : s)
        c = char(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

float fadeAlpha(float age, float life)
{
    const float in = std::clamp(age / 0.25f, 0.0f, 1.0f);
    const float out = std::clamp((life - age) / 0.4f, 0.0f, 1.0f);
    return std::min(in, out);
}

// Distance from p to the polyline (metres), very far if it has no segments.
float polylineDistance(const std::vector<glm::vec2>& line, glm::vec2 p)
{
    float best = 1e30f;
    for (size_t i = 1; i < line.size(); ++i) {
        const glm::vec2 a = line[i - 1], ab = line[i] - a;
        const float len2 = glm::dot(ab, ab);
        const float t = len2 > 1e-6f ? std::clamp(glm::dot(p - a, ab) / len2, 0.0f, 1.0f) : 0.0f;
        best = std::min(best, glm::distance(p, a + ab * t));
    }
    return best;
}

float signedTurn(glm::vec2 a, glm::vec2 b) // radians from direction a to b, + = to the right (x east, z south)
{
    const float cross = a.x * b.y - a.y * b.x;
    return std::atan2(cross, glm::dot(a, b));
}
} // namespace

// ------------------------------------------------------------ location pills

float LocationPills::Pill::alpha() const { return fadeAlpha(age, life); }

void LocationPills::track(Track& t, PillKind kind, const std::string& now, float life, float dt)
{
    if (now == t.shown && !now.empty()) {
        t.absent = 0.0f;
        t.candidate = now;
        t.held = 0.0f;
        return;
    }
    t.absent += dt;
    if (t.absent > kForget)
        t.shown.clear();
    if (now != t.candidate) {
        t.candidate = now;
        t.held = 0.0f;
        return;
    }
    t.held += dt;
    if (now.empty() || now == t.shown || t.held < kSettle)
        return;
    t.shown = now;
    t.absent = 0.0f;
    // One pill of each kind: a new street replaces the one still showing.
    m_pills.erase(std::remove_if(m_pills.begin(), m_pills.end(), [&](const Pill& p) { return p.kind == kind; }),
                  m_pills.end());
    m_pills.push_back({kind, now, 0.0f, life});
}

void LocationPills::update(const std::string& street, const std::string& area, const std::string& water, float dt)
{
    for (Pill& p : m_pills)
        p.age += dt;
    m_pills.erase(std::remove_if(m_pills.begin(), m_pills.end(), [](const Pill& p) { return p.age >= p.life; }),
                  m_pills.end());
    track(m_area, PillKind::Area, area, kAreaLife, dt);
    track(m_street, PillKind::Street, street, kStreetLife, dt);
    track(m_water, PillKind::Water, water, kWaterLife, dt);
}

void LocationPills::again()
{
    m_street.shown.clear();
    m_area.shown.clear();
    m_water.shown.clear();
}

std::string waterNameAt(const World& world, glm::vec2 p)
{
    const Island& island = world.island();
    if (island.inLake(p))
        return "Lake Kaskaw";
    for (const Island::Tarn& t : island.tarns())
        if (glm::distance(t.centre, p) < t.radius)
            return t.name.empty() ? "Mountain lake" : t.name;
    // Rivers: Shy Town's own (the Kessick, walled downtown, and the Calder
    // through Steel Harbor) and the country reaches that carry them on to the
    // coast; the last two are the Cedar's delta channels.
    const auto& rivers = island.rivers();
    const size_t cityRivers = shytown::rivers().size();
    int best = -1;
    float bestD = 1e30f;
    for (size_t i = 0; i < rivers.size(); ++i) {
        const float d = polylineDistance(rivers[i].points, p);
        if (d < rivers[i].halfWidth + 2.0f && d < bestD) {
            bestD = d;
            best = int(i);
        }
    }
    if (best >= 0) {
        const size_t i = size_t(best);
        if (i < cityRivers)
            return rivers[i].walled ? "Kessick River" : "Calder River";
        if (i + 2 >= rivers.size() || i == cityRivers + 2)
            return "Cedar River";
        return "Kessick River";
    }
    float level = 0.0f;
    if (island.inlandWater(p, &level))
        return "Creek";
    if (island.shoreDistance(p) < 0.0f)
        return "The Big Drink"; // the open sea round Kaskaw
    return "";
}

// ------------------------------------------------------------------ GPS turns

TurnInstruction nextTurn(const std::vector<glm::vec2>& route, glm::vec2 heading)
{
    TurnInstruction out;
    if (route.size() < 2)
        return out;
    // The first leg that is long enough to have a direction.
    float along = 0.0f;
    size_t i = 1;
    while (i < route.size() && glm::distance(route[i - 1], route[i]) < 0.5f)
        ++i;
    if (i >= route.size()) {
        out.kind = TurnKind::Arrive;
        return out;
    }
    glm::vec2 dir = glm::normalize(route[i] - route[i - 1]);
    const float hl = glm::length(heading);
    if (hl > 1e-4f && glm::dot(dir, heading / hl) < -0.5f && glm::distance(route[i - 1], route[i]) > 15.0f) {
        out.kind = TurnKind::TurnAround;
        return out;
    }
    along += glm::distance(route[i - 1], route[i]);
    for (size_t k = i + 1; k < route.size(); ++k) {
        const glm::vec2 leg = route[k] - route[k - 1];
        const float len = glm::length(leg);
        if (len < 0.5f)
            continue;
        const glm::vec2 next = leg / len;
        const float a = signedTurn(dir, next);
        if (std::abs(a) > glm::radians(30.0f)) {
            out.metres = along;
            const bool sharp = std::abs(a) > glm::radians(120.0f);
            out.kind = a > 0.0f ? (sharp ? TurnKind::SharpRight : TurnKind::Right)
                                : (sharp ? TurnKind::SharpLeft : TurnKind::Left);
            return out;
        }
        dir = next;
        along += len;
    }
    out.kind = TurnKind::Arrive;
    out.metres = along;
    return out;
}

const char* turnText(TurnKind k)
{
    switch (k) {
    case TurnKind::Continue: return "Continue";
    case TurnKind::Left: return "Turn left";
    case TurnKind::Right: return "Turn right";
    case TurnKind::SharpLeft: return "Sharp left";
    case TurnKind::SharpRight: return "Sharp right";
    case TurnKind::TurnAround: return "Turn around";
    case TurnKind::Arrive: return "Destination";
    default: return "";
    }
}

std::string satnavDistance(float metres, bool metric)
{
    char buf[32];
    metres = std::max(metres, 0.0f);
    if (metric) {
        if (metres < 1000.0f) {
            const float step = metres < 100.0f ? 5.0f : metres < 300.0f ? 10.0f : 50.0f;
            std::snprintf(buf, sizeof buf, "%d m", int(std::round(metres / step) * step));
        } else {
            std::snprintf(buf, sizeof buf, "%.1f km", double(metres / 1000.0f));
        }
    } else {
        const float feet = metres * 3.28084f;
        if (feet < 1000.0f) { // a satnav reads feet up to about a fifth of a mile
            const float step = feet < 100.0f ? 5.0f : feet < 500.0f ? 10.0f : 50.0f;
            std::snprintf(buf, sizeof buf, "%d ft", int(std::round(feet / step) * step));
        } else {
            std::snprintf(buf, sizeof buf, "%.1f mi", double(metres / 1609.34f));
        }
    }
    return buf;
}

// ------------------------------------------------------------------- toasts

float ToastQueue::Toast::alpha() const { return fadeAlpha(age, life); }
float ToastQueue::Event::alpha() const { return fadeAlpha(age, life); }

void ToastQueue::toast(ToastIcon icon, const std::string& title, const std::string& line, float progress, float seconds, bool bad)
{
    for (Toast& t : m_toasts)
        if (t.title == title) {
            t.icon = icon;
            t.line = line;
            t.progress = progress;
            t.bad = bad;
            t.life = std::max(t.age + seconds, t.life);
            return;
        }
    m_toasts.push_back({icon, title, line, progress, 0.0f, seconds, bad});
    while (m_toasts.size() > kMaxToasts)
        m_toasts.erase(m_toasts.begin());
}

void ToastQueue::event(const std::string& text, float seconds)
{
    for (Event& e : m_events)
        if (e.text == text) {
            e.age = std::min(e.age, 0.25f);
            e.life = seconds;
            return;
        }
    m_events.push_back({text, 0.0f, seconds});
    while (m_events.size() > kMaxEvents)
        m_events.erase(m_events.begin());
}

void ToastQueue::step(float dt)
{
    for (Toast& t : m_toasts)
        t.age += dt;
    for (Event& e : m_events)
        e.age += dt;
    m_toasts.erase(std::remove_if(m_toasts.begin(), m_toasts.end(), [](const Toast& t) { return t.age >= t.life; }),
                   m_toasts.end());
    m_events.erase(std::remove_if(m_events.begin(), m_events.end(), [](const Event& e) { return e.age >= e.life; }),
                   m_events.end());
}

void ToastQueue::clear()
{
    m_toasts.clear();
    m_events.clear();
}

// ------------------------------------------------------------------ drawing

PopupView::PopupView() = default;

void PopupView::loadFont() { m_ready = m_canvas.loadFont(redline::assetPath("fonts/bebasneue/BebasNeue-Regular.ttf")); }

void PopupView::step(float dt)
{
    m_dt = std::clamp(dt, 0.0f, 0.25f);
    toasts.step(m_dt);
}

void PopupView::icon(ToastIcon which, glm::vec2 c, float r, Rgba col)
{
    redline::OverlayCanvas& k = m_canvas;
    switch (which) {
    case ToastIcon::Cardio: { // a heart
        k.disc(c + glm::vec2(-r * 0.36f, -r * 0.18f), r * 0.42f, col);
        k.disc(c + glm::vec2(r * 0.36f, -r * 0.18f), r * 0.42f, col);
        k.triangle(c + glm::vec2(-r * 0.76f, -r * 0.02f), c + glm::vec2(r * 0.76f, -r * 0.02f), c + glm::vec2(0.0f, r * 0.72f), col);
        break;
    }
    case ToastIcon::Strength: { // a dumbbell
        k.rect(c + glm::vec2(-r * 0.6f, -r * 0.08f), {r * 1.2f, r * 0.16f}, col);
        k.rect(c + glm::vec2(-r * 0.78f, -r * 0.42f), {r * 0.22f, r * 0.84f}, col);
        k.rect(c + glm::vec2(r * 0.56f, -r * 0.42f), {r * 0.22f, r * 0.84f}, col);
        break;
    }
    case ToastIcon::Swim: { // two waves
        for (int row = 0; row < 2; ++row)
            for (int s = 0; s < 6; ++s) {
                const float x0 = -0.75f + float(s) * 0.25f, x1 = x0 + 0.25f;
                const float y = (row ? 0.26f : -0.18f);
                const glm::vec2 a = c + glm::vec2(x0 * r, (y + 0.12f * std::sin(x0 * 8.0f)) * r);
                const glm::vec2 b = c + glm::vec2(x1 * r, (y + 0.12f * std::sin(x1 * 8.0f)) * r);
                k.line(a, b, r * 0.16f, col);
            }
        break;
    }
    case ToastIcon::Food: { // a fork and knife
        k.rect(c + glm::vec2(-r * 0.42f, -r * 0.7f), {r * 0.12f, r * 1.4f}, col);
        for (int t = 0; t < 3; ++t)
            k.rect(c + glm::vec2(-r * (0.6f - 0.18f * float(t)), -r * 0.7f), {r * 0.08f, r * 0.42f}, col);
        k.rect(c + glm::vec2(-r * 0.6f, -r * 0.32f), {r * 0.44f, r * 0.08f}, col);
        k.quad(c + glm::vec2(r * 0.3f, -r * 0.7f), c + glm::vec2(r * 0.52f, -r * 0.5f), c + glm::vec2(r * 0.46f, r * 0.7f),
               c + glm::vec2(r * 0.32f, r * 0.7f), col);
        break;
    }
    case ToastIcon::Sleep: // a crescent moon
        k.disc(c, r * 0.62f, col);
        k.disc(c + glm::vec2(r * 0.3f, -r * 0.22f), r * 0.52f, Rgba{0.05f, 0.05f, 0.07f, 1.0f});
        break;
    case ToastIcon::Health: // a cross
        k.rect(c + glm::vec2(-r * 0.18f, -r * 0.6f), {r * 0.36f, r * 1.2f}, col);
        k.rect(c + glm::vec2(-r * 0.6f, -r * 0.18f), {r * 1.2f, r * 0.36f}, col);
        break;
    case ToastIcon::Phone:
        k.frame(c + glm::vec2(-r * 0.36f, -r * 0.64f), {r * 0.72f, r * 1.28f}, r * 0.12f, col);
        k.rect(c + glm::vec2(-r * 0.1f, r * 0.44f), {r * 0.2f, r * 0.08f}, col);
        break;
    case ToastIcon::Money:
        k.text("$", c + glm::vec2(0.0f, m_canvas.capHeight(r * 1.7f) * 0.5f), r * 1.7f, col, TextAlign::Center);
        break;
    case ToastIcon::Unlock: // a star
    {
        for (int i = 0; i < 5; ++i) {
            const float a0 = -kPi * 0.5f + float(i) * 2.0f * kPi / 5.0f;
            const glm::vec2 tip = c + glm::vec2(std::cos(a0), std::sin(a0)) * r * 0.75f;
            const glm::vec2 l = c + glm::vec2(std::cos(a0 - 0.63f), std::sin(a0 - 0.63f)) * r * 0.3f;
            const glm::vec2 rr = c + glm::vec2(std::cos(a0 + 0.63f), std::sin(a0 + 0.63f)) * r * 0.3f;
            k.triangle(tip, l, rr, col);
            k.triangle(c, l, rr, col);
        }
        break;
    }
    default: // an i
        k.disc(c + glm::vec2(0.0f, -r * 0.45f), r * 0.14f, col);
        k.rect(c + glm::vec2(-r * 0.11f, -r * 0.2f), {r * 0.22f, r * 0.8f}, col);
        break;
    }
}

void PopupView::turnArrow(TurnKind k, glm::vec2 c, float r, Rgba col)
{
    // A road arrow: a shaft up from the bottom, bending toward the turn, with a head.
    const float w = r * 0.22f;
    auto head = [&](glm::vec2 tip, glm::vec2 d) {
        const glm::vec2 n(-d.y, d.x);
        m_canvas.triangle(tip, tip - d * r * 0.42f + n * r * 0.34f, tip - d * r * 0.42f - n * r * 0.34f, col);
    };
    const glm::vec2 base = c + glm::vec2(0.0f, r * 0.8f), mid = c + glm::vec2(0.0f, r * 0.05f);
    switch (k) {
    case TurnKind::Left:
    case TurnKind::Right:
    case TurnKind::SharpLeft:
    case TurnKind::SharpRight: {
        const float s = (k == TurnKind::Right || k == TurnKind::SharpRight) ? 1.0f : -1.0f;
        const bool sharp = k == TurnKind::SharpLeft || k == TurnKind::SharpRight;
        m_canvas.line(base, mid, w, col);
        const glm::vec2 d = sharp ? glm::normalize(glm::vec2(s, 0.8f)) : glm::vec2(s, 0.0f);
        const glm::vec2 tip = mid + d * r * 0.85f;
        m_canvas.line(mid, tip - d * r * 0.3f, w, col);
        m_canvas.disc(mid, w * 0.5f, col);
        head(tip, d);
        break;
    }
    case TurnKind::TurnAround: {
        const glm::vec2 top = c + glm::vec2(0.0f, -r * 0.35f);
        m_canvas.line(base + glm::vec2(r * 0.32f, 0.0f), top + glm::vec2(r * 0.32f, 0.0f), w, col);
        m_canvas.arc(top, r * 0.32f - w * 0.5f, r * 0.32f + w * 0.5f, kPi, 2.0f * kPi, col, 16);
        const glm::vec2 down(0.0f, 1.0f);
        m_canvas.line(top - glm::vec2(r * 0.32f, 0.0f), top + glm::vec2(-r * 0.32f, r * 0.45f), w, col);
        head(top + glm::vec2(-r * 0.32f, r * 0.85f), down);
        break;
    }
    case TurnKind::Arrive:
        m_canvas.disc(c + glm::vec2(0.0f, -r * 0.15f), r * 0.5f, col);
        m_canvas.disc(c + glm::vec2(0.0f, -r * 0.15f), r * 0.2f, Rgba{0.05f, 0.05f, 0.07f, 1.0f});
        m_canvas.triangle(c + glm::vec2(-r * 0.43f, r * 0.1f), c + glm::vec2(r * 0.43f, r * 0.1f), c + glm::vec2(0.0f, r * 0.85f), col);
        break;
    default: { // straight on
        const glm::vec2 tip = c + glm::vec2(0.0f, -r * 0.8f);
        m_canvas.line(base, tip + glm::vec2(0.0f, r * 0.3f), w, col);
        head(tip, {0.0f, -1.0f});
        break;
    }
    }
}

void PopupView::draw(const PopupFrame& f, redline::Renderer& renderer, glm::ivec2 size, bool hidden)
{
    const float dt = m_dt;
    m_dt = 0.0f;
    const auto ease = [&](float& v, bool on, float seconds) {
        v = on ? std::min(1.0f, v + dt / seconds) : std::max(0.0f, v - dt / seconds);
    };
    // The card fades in with the map (about 0.4 s) and goes at the first frame of getting out.
    if (f.vehicle.show)
        m_lastCard = f.vehicle;
    if (f.vehicle.show)
        ease(m_vehicleShown, true, 0.4f);
    else
        m_vehicleShown = std::max(0.0f, m_vehicleShown - dt / 0.12f);
    if (f.turn.kind != TurnKind::None)
        m_lastTurn = f.turn;
    ease(m_turnShown, f.turn.kind != TurnKind::None, 0.3f);
    if (hidden || !m_ready || size.x <= 0 || size.y <= 0)
        return;
    const float W = float(size.x), H = float(size.y), u = std::max(H / 1080.0f, 0.5f);
    m_canvas.append(renderer.overlay);

    // --- Above the minimap (its frame: x 36, top at H - 276 at 1080p) ---
    const float left = 33.0f * u;
    float y = f.minimap ? H - 276.0f * u - 12.0f * u : H - 60.0f * u; // the bottom of the next piece up

    if (m_vehicleShown > 0.001f) {
        const VehicleCard& c = m_lastCard;
        const float a = m_vehicleShown;
        const std::string make = upper(c.make), model = upper(c.model);
        const float small = 16.0f * u, big = 27.0f * u;
        const float iconsW = 3.0f * 26.0f * u;
        const float w = std::max({m_canvas.textWidth(make, small), m_canvas.textWidth(model, big)}) + iconsW + 40.0f * u;
        const float h = 56.0f * u;
        const glm::vec2 at(left, y - h);
        m_canvas.rect(at, {w, h}, kPanel.withAlpha(a));
        m_canvas.rect(at, {3.0f * u, h}, kRedTick.withAlpha(a));
        m_canvas.text(make, {at.x + 14.0f * u, at.y + 21.0f * u}, small, Rgba::white(0.62f * a));
        m_canvas.text(model, {at.x + 14.0f * u, at.y + 47.0f * u}, big, Rgba::white(0.97f * a));
        // Status icons on the right: headlights, engine health.
        const float r = 9.0f * u;
        glm::vec2 ic(at.x + w - 20.0f * u, at.y + h * 0.5f);
        { // engine block: a block with a rocker cover on top, a pulley at the front and a pipe out the back
            const Rgba col = (c.damage > 0.75f ? kBad : c.damage > 0.4f ? kAmber : Rgba::white(0.85f)).withAlpha(a);
            m_canvas.rect(ic + glm::vec2(-r * 0.55f, -r * 0.35f), {r * 1.2f, r * 0.85f}, col);       // block
            m_canvas.rect(ic + glm::vec2(-r * 0.4f, -r * 0.75f), {r * 0.85f, r * 0.28f}, col);       // cover
            m_canvas.rect(ic + glm::vec2(-r * 0.05f, -r * 0.95f), {r * 0.18f, r * 0.22f}, col);      // filler cap
            m_canvas.rect(ic + glm::vec2(-r * 0.95f, -r * 0.15f), {r * 0.4f, r * 0.12f}, col);       // to the pulley
            m_canvas.rect(ic + glm::vec2(-r * 1.0f, -r * 0.4f), {r * 0.12f, r * 0.62f}, col);        // pulley
            m_canvas.rect(ic + glm::vec2(r * 0.65f, -r * 0.05f), {r * 0.35f, r * 0.14f}, col);       // exhaust
        }
        ic.x -= 26.0f * u;
        { // headlight: a lamp with beams
            const Rgba col = (c.lights ? kLampOn : Rgba::white(0.35f)).withAlpha(a);
            m_canvas.arc(ic + glm::vec2(-r * 0.2f, 0.0f), 0.0f, r * 0.6f, kPi * 0.5f, kPi * 1.5f, col, 12);
            for (int i = -1; i <= 1; ++i)
                m_canvas.line(ic + glm::vec2(r * 0.1f, float(i) * r * 0.42f), ic + glm::vec2(r * 0.85f, float(i) * r * 0.5f),
                              r * 0.16f, col);
        }
        if (c.boat) {
            ic.x -= 26.0f * u; // an anchor-ish hook
            const Rgba col = Rgba::white(0.75f * a);
            m_canvas.rect(ic + glm::vec2(-r * 0.08f, -r * 0.7f), {r * 0.16f, r * 1.3f}, col);
            m_canvas.arc(ic, r * 0.5f, r * 0.66f, 0.0f, kPi, col, 12);
        }
        y -= h + 8.0f * u;
    }

    if (m_turnShown > 0.001f) {
        const TurnInstruction& t = m_lastTurn;
        const float a = m_turnShown;
        const std::string line = upper(turnText(t.kind));
        const std::string dist = t.kind == TurnKind::TurnAround ? "" : satnavDistance(t.metres, f.metric);
        const float big = 26.0f * u, small = 20.0f * u;
        const float tile = 50.0f * u;
        const float w = tile + 28.0f * u + std::max(m_canvas.textWidth(line, big), m_canvas.textWidth(dist, small)) + 16.0f * u;
        const float h = 62.0f * u;
        const glm::vec2 at(left, y - h);
        m_canvas.rect(at, {w, h}, kPanel.withAlpha(a));
        // The arrow tile, the route's own colour.
        const glm::vec2 tl(at.x + 6.0f * u, at.y + 6.0f * u);
        m_canvas.rect(tl, {tile, tile}, Rgba{0.98f, 0.80f, 0.22f, 0.95f * a});
        turnArrow(t.kind, tl + glm::vec2(tile * 0.5f), tile * 0.36f, Rgba{0.05f, 0.05f, 0.07f, a});
        const float tx = tl.x + tile + 14.0f * u;
        m_canvas.text(line, {tx, at.y + (dist.empty() ? 40.0f : 29.0f) * u}, big, Rgba::white(0.97f * a));
        if (!dist.empty())
            m_canvas.text(upper(dist), {tx, at.y + 52.0f * u}, small, Rgba::white(0.68f * a));
        y -= h + 8.0f * u;
    }

    // Location pills: newest on top.
    for (const LocationPills::Pill& p : location.pills()) {
        const float a = p.alpha();
        if (a <= 0.0f)
            continue;
        const std::string text = upper(p.text);
        const float px = (p.kind == PillKind::Street ? 24.0f : 22.0f) * u;
        const float h = 34.0f * u, pad = 14.0f * u;
        const float w = m_canvas.textWidth(text, px) + pad * 2.0f + 6.0f * u;
        // Slides up into place as it fades in.
        const float lift = (1.0f - std::clamp(p.age / 0.25f, 0.0f, 1.0f)) * 8.0f * u;
        const glm::vec2 at(left, y - h + lift);
        const Rgba panel = p.kind == PillKind::Street ? kStreetPanel : p.kind == PillKind::Water ? kWaterPanel : kPanel;
        const Rgba accent = p.kind == PillKind::Street ? kStreet : p.kind == PillKind::Water ? kWater : kRedTick;
        // Rounded ends: a rect with a disc each side.
        // (half discs at the ends, so nothing is drawn twice: no darker overlap)
        m_canvas.rect(at + glm::vec2(h * 0.5f, 0.0f), {w - h, h}, panel.withAlpha(a));
        m_canvas.arc(at + glm::vec2(h * 0.5f, h * 0.5f), 0.0f, h * 0.5f, kPi * 0.5f, kPi * 1.5f, panel.withAlpha(a), 16);
        m_canvas.arc(at + glm::vec2(w - h * 0.5f, h * 0.5f), 0.0f, h * 0.5f, -kPi * 0.5f, kPi * 0.5f, panel.withAlpha(a), 16);
        m_canvas.disc(at + glm::vec2(pad, h * 0.5f), 4.0f * u, accent.withAlpha(a));
        m_canvas.text(text, {at.x + pad + 10.0f * u, at.y + h * 0.5f + m_canvas.capHeight(px) * 0.5f}, px,
                      Rgba::white(0.96f * a));
        y -= h + 6.0f * u;
    }

    // --- Right side: event text ---
    {
        float ey = H * 0.40f;
        for (const ToastQueue::Event& e : toasts.events()) {
            const float a = e.alpha();
            const float px = 25.0f * u;
            const std::string text = upper(e.text);
            const float slide = (1.0f - std::clamp(e.age / 0.25f, 0.0f, 1.0f)) * 24.0f * u;
            const float tw = m_canvas.textWidth(text, px);
            const glm::vec2 at(W - 40.0f * u - tw + slide, ey);
            m_canvas.horizontalGradient({at.x - 30.0f * u, ey - px - 6.0f * u}, {tw + 70.0f * u, px + 16.0f * u},
                                        Rgba::black(0.0f), Rgba::black(0.55f * a));
            m_canvas.shadowedText(text, at, px, Rgba::white(0.95f * a));
            ey += px + 18.0f * u;
        }
    }

    // --- Bottom right: status toasts, newest at the bottom ---
    {
        float by = H - 210.0f * u; // above the bottom-right prompts
        const float w = 360.0f * u, h = 66.0f * u;
        const auto& list = toasts.toasts();
        for (auto it = list.rbegin(); it != list.rend(); ++it) {
            const ToastQueue::Toast& t = *it;
            const float a = t.alpha();
            const float slide = (1.0f - std::clamp(t.age / 0.25f, 0.0f, 1.0f)) * 30.0f * u;
            const glm::vec2 at(W - 40.0f * u - w + slide, by - h);
            m_canvas.rect(at, {w, h}, kPanel.withAlpha(a));
            const glm::vec2 ic(at.x + 34.0f * u, at.y + h * 0.5f);
            // The ring: dim all round, bright for the progress.
            if (t.bad) // gains lost: the whole ring red
                m_canvas.ring(ic, 22.0f * u, 3.0f * u, Rgba{0.9f, 0.2f, 0.2f, a});
            else
                m_canvas.ring(ic, 22.0f * u, 3.0f * u, Rgba::white(0.18f * a));
            if (t.progress >= 0.0f && !t.bad)
                m_canvas.arc(ic, 20.5f * u, 23.5f * u, -kPi * 0.5f, -kPi * 0.5f + 2.0f * kPi * std::clamp(t.progress, 0.0f, 1.0f),
                             kStreet.withAlpha(a), 40);
            icon(t.icon, ic, 13.0f * u, Rgba::white(0.95f * a));
            const float tx = at.x + 68.0f * u;
            m_canvas.text(upper(t.title), {tx, at.y + 30.0f * u}, 24.0f * u, Rgba::white(0.97f * a));
            if (!t.line.empty())
                m_canvas.text(upper(t.line), {tx, at.y + 53.0f * u}, 17.0f * u, Rgba::white(0.55f * a));
            by -= h + 8.0f * u;
        }
    }
}

} // namespace sandbox::hud
