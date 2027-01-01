#include "hud/Hud.h"
#include "../Pedestrians.h"
#include "../Simulation.h"
#include "../Traffic.h"
#include "../services/Services.h"
#include "../stealth/Stealth.h"

#include <redline/Textures.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>

namespace sandbox::hud {

using redline::Rgba;
using redline::TextAlign;

namespace {
constexpr float kPi = 3.14159265f;
constexpr int kEdgeSamples = 96;

const Rgba kHealth{0.93f, 0.30f, 0.36f, 1.0f};
const Rgba kStamina{0.98f, 0.74f, 0.26f, 1.0f};
const Rgba kFocus{0.38f, 0.75f, 1.0f, 1.0f};
const Rgba kCash{0.56f, 0.92f, 0.60f, 1.0f};
const Rgba kCopRed{1.0f, 0.10f, 0.12f, 1.0f};
const Rgba kCopBlue{0.14f, 0.32f, 1.0f, 1.0f};
const Rgba kCaller{1.0f, 0.80f, 0.16f, 1.0f};
const Rgba kShooterRed{0.92f, 0.04f, 0.04f, 1.0f}; // gunfire: deep solid red, no blue swap
const Rgba kGunArrow{0.96f, 0.10f, 0.10f, 1.0f};
const Rgba kFistArrow{1.0f, 0.80f, 0.14f, 1.0f};

Rgba mix(Rgba a, Rgba b, float t)
{
    return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t};
}

std::string money(int dollars)
{
    std::string digits = std::to_string(std::abs(dollars));
    for (int i = int(digits.size()) - 3; i > 0; i -= 3)
        digits.insert(size_t(i), ",");
    return (dollars < 0 ? "-$" : "$") + digits;
}

std::string distanceText(float metres, bool metric)
{
    char buf[32];
    if (metric) {
        if (metres < 1000.0f)
            std::snprintf(buf, sizeof buf, "%d M", int(std::round(metres / 10.0f) * 10.0f));
        else
            std::snprintf(buf, sizeof buf, "%.1f KM", double(metres / 1000.0f));
    } else {
        const float feet = metres * 3.28084f;
        if (feet < 1000.0f)
            std::snprintf(buf, sizeof buf, "%d FT", int(std::round(feet / 10.0f) * 10.0f));
        else
            std::snprintf(buf, sizeof buf, "%.1f MI", double(metres / 1609.34f));
    }
    return buf;
}
} // namespace

// ------------------------------------------------------------------ threats

constexpr float kShotMemory = 2.5f; // seconds a shot keeps its shooter on the edge
constexpr float kAimedAtYou = 6.0f; // metres: aiming this close to you counts as shooting at you

void gatherThreats(const Simulation& sim, glm::vec2 me, std::vector<Threat>& out)
{
    out.clear();
    using State = Pedestrian::State;
    const float reach = std::max({kPoliceRange, kCallerRange, kShooterRange}) + 10.0f;
    auto near = [&](glm::vec2 p) { return glm::distance(p, me) < reach; };

    for (const auto& pp : sim.pedestrians().people()) {
        const Pedestrian& p = *pp;
        const glm::vec2 at(p.position.x, p.position.z);
        if (!near(at))
            continue;
        if (p.state == State::Down || p.state == State::Ragdoll || p.state == State::Carried)
            continue;
        // Anyone who fired at you in the last couple of seconds: red, whoever they are.
        const float sinceShot = float(sim.time()) - p.orders.lastShot;
        if (sinceShot >= 0.0f && sinceShot < kShotMemory && p.orders.hasFace &&
            glm::distance(glm::vec2(p.orders.face.x, p.orders.face.z), me) < kAimedAtYou && glm::distance(at, me) < kShooterRange)
            out.push_back({at, ThreatKind::Shooter, 1.0f - 0.5f * sinceShot / kShotMemory});
        if (p.role == Pedestrian::Role::Officer)
            out.push_back({at, ThreatKind::Police, 1.0f});
        else if (p.role == Pedestrian::Role::Civilian && p.state == State::CallingPolice)
            out.push_back({at, ThreatKind::Caller, 1.0f});
    }
    // Patrol cars (their officers are inside, so not people yet).
    for (const auto& u : sim.services().units()) {
        if (u->kind != UnitKind::Police || u->agent == 0)
            continue;
        for (const auto& a : sim.traffic().agents())
            if (a->id == u->agent) {
                const glm::vec2 at(a->position.x, a->position.z);
                if (near(at))
                    out.push_back({at, ThreatKind::Police, 0.9f});
                break;
            }
    }
    // Anyone squaring up to Teo or swinging at him: yellow, like a witness.
    if (sim.fightEnabled) {
        std::vector<uint32_t> foes;
        sim.fight().playerFoes(foes);
        for (const uint32_t id : foes)
            if (const Pedestrian* p = sim.pedestrians().find(id)) {
                const glm::vec2 at(p->position.x, p->position.z);
                if (near(at) && p->state != State::Down && p->state != State::Ragdoll)
                    out.push_back({at, ThreatKind::Caller, 1.0f});
            }
    }
    // Anyone whose detection meter is filling for you (stealth): suspicious, so yellow.
    if (sim.stealthEnabled)
        for (const auto& [id, w] : sim.stealth().watchers()) {
            if (w.camera || w.officer || w.state == stealth::Alert::Unaware || w.meter < 0.3f)
                continue;
            for (const auto& pp : sim.pedestrians().people())
                if (pp->id == id) {
                    const glm::vec2 at(pp->position.x, pp->position.z);
                    if (near(at) && pp->state != State::Down && pp->state != State::Ragdoll)
                        out.push_back({at, ThreatKind::Caller, std::clamp(w.meter * 1.2f, 0.3f, 1.0f)});
                    break;
                }
        }
}

// ------------------------------------------------------------------ the HUD

Hud::Hud() = default;

void Hud::loadFont()
{
    m_ready = m_canvas.loadFont(redline::assetPath("fonts/bebasneue/BebasNeue-Regular.ttf"));
}

void Hud::attacked(const std::vector<Attack>& attacks, float now)
{
    for (const Attack& a : attacks)
        m_damage.add(a, now);
}

void Hud::addDemo(const HudFrame& f, float now)
{
    const glm::vec2 fw = glm::length(f.forward) > 1e-4f ? glm::normalize(f.forward) : glm::vec2(0.0f, -1.0f);
    const glm::vec2 right(-fw.y, fw.x);
    const auto at = [&](float ahead, float side) {
        const glm::vec2 p = f.me + fw * ahead + right * side;
        return glm::vec3(p.x, f.me3.y + 1.4f, p.y);
    };
    m_damage.add({at(-14.0f, 9.0f), AttackKind::Gun, 12.0f, 0x7fff0001u}, now);
    m_damage.add({at(3.0f, -6.0f), AttackKind::Melee, 5.0f, 0x7fff0002u}, now);
}

void Hud::draw(const HudFrame& frame, redline::Renderer& renderer, glm::ivec2 size, float realTime, float gameTime,
               bool hidden)
{
    const float dt = m_lastTime < 0.0f ? 0.0f : std::clamp(realTime - m_lastTime, 0.0f, 0.25f);
    m_lastTime = realTime;
    m_now = gameTime;
    m_damage.prune(gameTime);
    if (hidden || !m_ready || size.x <= 0 || size.y <= 0) {
        m_edgeShown.clear();
        return;
    }
    const float W = float(size.x), H = float(size.y), u = H / 1080.0f;

    HudFrame f = frame; // (the demo adds to the threats)
    if (demo) {
        const glm::vec2 fw = glm::length(f.forward) > 1e-4f ? glm::normalize(f.forward) : glm::vec2(0.0f, -1.0f);
        const glm::vec2 right(-fw.y, fw.x);
        f.threats.push_back({f.me - fw * 18.0f - right * 9.0f, ThreatKind::Police, 1.0f});
        f.threats.push_back({f.me - fw * 4.0f + right * 16.0f, ThreatKind::Caller, 1.0f});
        f.threats.push_back({f.me - fw * 25.0f + right * 3.0f, ThreatKind::Shooter, 1.0f});
    }

    // Health: a hit holds the lost part up pale for a moment, then drains it.
    if (f.health < m_lastHealth - 0.002f) {
        m_healthHold = 0.6f;
        m_hitFlash = 1.0f;
    }
    m_lastHealth = f.health;
    if (f.health > m_shownHealth)
        m_shownHealth = f.health;
    else if ((m_healthHold -= dt) <= 0.0f)
        m_shownHealth = std::max(f.health, m_shownHealth - dt * 0.6f);
    m_hitFlash = std::max(0.0f, m_hitFlash - dt * 3.0f);
    if (f.stars > m_lastStars)
        m_starPop = 1.0f;
    m_lastStars = f.stars;
    m_starPop = std::max(0.0f, m_starPop - dt * 2.5f);

    m_frameDt = dt;
    m_canvas.append(renderer.overlay);
    if (blastFlash > 0.01f) // a blast close by: the light of its flash, warm white, for a blink (not a red-pink wash)
        m_canvas.rect({0.0f, 0.0f}, {W, H}, Rgba{1.0f, 0.88f, 0.7f, 0.3f * std::min(blastFlash, 1.0f)});
    drawEdgeGlow(f, W, H, u, realTime);
    drawDamage(f, W, H, u, gameTime);
    // Quiet: the bars come up while something's down (or going down) and slip away once he's well.
    const bool wanting = f.health < 0.97f || (f.bodyBars && (f.stamina < 0.8f || (f.healthCore >= 0.0f && f.healthCore < 0.3f)));
    m_barsHold = wanting ? 3.0f : std::max(0.0f, m_barsHold - dt);
    m_barsUp = !f.quiet ? 1.0f : std::clamp(m_barsUp + (m_barsHold > 0.0f ? dt : -dt) * 3.0f, 0.0f, 1.0f);
    if (m_barsUp > 0.5f)
        drawBars(f, u, realTime);
    drawTopRight(f, W, u, realTime);
    drawCompass(f, W, u);
    if (f.dosimeter)
        drawDosimeter(f, u, realTime);
}

namespace {
std::string svText(float sv, bool perHour)
{
    char buf[48];
    const char* unit = perHour ? "/h" : "";
    if (sv >= 1.0f)
        std::snprintf(buf, sizeof buf, "%.2f Sv%s", sv, unit);
    else if (sv >= 1e-3f)
        std::snprintf(buf, sizeof buf, "%.1f mSv%s", sv * 1e3f, unit);
    else
        std::snprintf(buf, sizeof buf, "%.2f uSv%s", sv * 1e6f, unit);
    return buf;
}
} // namespace

void Hud::drawDosimeter(const HudFrame& f, float u, float t)
{
    // Under the bars: the rate (yellow, orange past 1 mSv/h, red flashing past 100 mSv/h) and the dose so far.
    const glm::vec2 at{42.0f * u, kBarsBottom * u + 26.0f * u};
    const bool high = f.doseRate > 0.1f;
    const Rgba col = f.doseRate > 0.1f ? Rgba{0.95f, 0.2f, 0.15f, (std::fmod(t, 0.6f) < 0.3f) ? 1.0f : 0.55f}
                   : f.doseRate > 1e-3f ? Rgba{1.0f, 0.55f, 0.12f, 1.0f}
                                        : Rgba{0.98f, 0.86f, 0.25f, 0.95f};
    m_canvas.rect(at - glm::vec2(6.0f * u, 22.0f * u), {300.0f * u, 54.0f * u}, Rgba::black(high ? 0.55f : 0.38f));
    m_canvas.shadowedText("RADIATION  " + svText(f.doseRate, true), at, 22.0f * u, col, TextAlign::Left);
    m_canvas.shadowedText("dose " + svText(f.dose, false), at + glm::vec2(0.0f, 24.0f * u), 18.0f * u, Rgba::white(0.85f), TextAlign::Left);
}

void Hud::icon(int which, glm::vec2 c, float r, Rgba col)
{
    m_canvas.disc(c, r * 1.55f, Rgba::black(0.45f));
    m_canvas.ring(c, r * 1.55f, r * 0.14f, col.withAlpha(0.55f));
    switch (which) {
    case 0: { // a heart
        const float k = r * 0.42f;
        m_canvas.disc(c + glm::vec2(-k, -k * 0.35f), k * 1.05f, col);
        m_canvas.disc(c + glm::vec2(k, -k * 0.35f), k * 1.05f, col);
        m_canvas.triangle(c + glm::vec2(-k * 2.0f, -k * 0.05f), c + glm::vec2(k * 2.0f, -k * 0.05f), c + glm::vec2(0.0f, k * 2.1f), col);
        break;
    }
    case 1: { // a lightning bolt
        const float k = r * 0.95f;
        m_canvas.triangle(c + glm::vec2(0.25f, -1.0f) * k, c + glm::vec2(-0.45f, 0.12f) * k, c + glm::vec2(0.12f, 0.12f) * k, col);
        m_canvas.triangle(c + glm::vec2(-0.12f, -0.12f) * k, c + glm::vec2(0.45f, -0.12f) * k, c + glm::vec2(-0.25f, 1.0f) * k, col);
        break;
    }
    default: { // focus: an eye
        const int seg = 12;
        const float ew = r * 0.95f, eh = r * 0.55f;
        for (int i = 0; i < seg; ++i) {
            const float t0 = float(i) / float(seg), t1 = float(i + 1) / float(seg);
            auto pt = [&](float t, float s) {
                const float x = (t * 2.0f - 1.0f) * ew;
                return c + glm::vec2(x, s * eh * (1.0f - (x / ew) * (x / ew)));
            };
            m_canvas.quad(pt(t0, -1.0f), pt(t1, -1.0f), pt(t1, 1.0f), pt(t0, 1.0f), col);
        }
        m_canvas.disc(c, eh * 0.62f, Rgba::black(0.85f));
        m_canvas.disc(c, eh * 0.28f, col);
        break;
    }
    }
}

void Hud::drawBars(const HudFrame& f, float u, float t)
{
    struct Row {
        int icon;
        float value, core, lost;
        Rgba colour;
        float height;
    };
    std::vector<Row> rows;
    rows.push_back({0, f.health, f.healthCore, m_shownHealth, kHealth, 11.0f});
    if (f.bodyBars) {
        rows.push_back({1, f.stamina, f.staminaCore, -1.0f, kStamina, 8.0f});
        rows.push_back({2, f.focus, f.focusCore, -1.0f, kFocus, 8.0f});
    }
    const float x0 = 40.0f * u, barX = x0 + 34.0f * u, barW = 300.0f * u;
    float y = 46.0f * u;
    for (const Row& r : rows) {
        const float h = r.height * u;
        const glm::vec2 at(barX, y - h * 0.5f);
        const float v = std::clamp(r.value, 0.0f, 1.0f);
        const bool low = v < 0.25f;
        const float pulse = low ? 0.6f + 0.4f * std::sin(t * 7.0f) : 1.0f;
        icon(r.icon, {x0 + 10.0f * u, y}, 8.5f * u, low ? kHealth.withAlpha(pulse) : r.colour);
        // Track: a soft dark backing, then the empty bar.
        m_canvas.rect(at - glm::vec2(3.0f * u), {barW + 6.0f * u, h + 6.0f * u}, Rgba::black(0.38f));
        m_canvas.rect(at, {barW, h}, Rgba::white(0.13f));
        // What was just lost, pale, draining away.
        if (r.lost > v + 0.001f)
            m_canvas.rect({at.x + barW * v, at.y}, {barW * (std::clamp(r.lost, 0.0f, 1.0f) - v), h}, Rgba::white(0.75f));
        if (v > 0.0f) {
            const Rgba c = r.colour.withAlpha(low ? pulse : 1.0f);
            const Rgba bright = mix(c, Rgba::white(c.a), 0.25f);
            m_canvas.horizontalGradient(at, {barW * v, h}, c, bright);
            m_canvas.rect(at, {barW * v, std::max(1.0f, h * 0.28f)}, Rgba::white(0.22f)); // a glint along the top
        }
        // Quarter marks.
        for (int k = 1; k < 4; ++k)
            m_canvas.rect({at.x + barW * float(k) * 0.25f - 0.75f * u, at.y}, {1.5f * u, h}, Rgba::black(0.35f));
        if (r.icon == 0 && m_hitFlash > 0.0f)
            m_canvas.frame(at - glm::vec2(2.0f * u), {barW + 4.0f * u, h + 4.0f * u}, 2.0f * u, Rgba::white(0.8f * m_hitFlash));
        // The core: a thin strip just under the bar.
        if (r.core >= 0.0f) {
            const float core = std::clamp(r.core, 0.0f, 1.0f);
            const glm::vec2 cAt(at.x, at.y + h + 3.0f * u);
            m_canvas.rect(cAt, {barW, 3.0f * u}, Rgba::white(0.1f));
            const bool coreLow = core < 0.15f && std::fmod(t, 1.0f) < 0.5f;
            m_canvas.rect(cAt, {barW * core, 3.0f * u}, coreLow ? kHealth : mix(r.colour, Rgba::white(), 0.45f).withAlpha(0.8f));
        }
        y += (r.height + 19.0f) * u;
    }
}

void Hud::star(glm::vec2 c, float r, Rgba fill, Rgba outline, float outlineWidth)
{
    glm::vec2 outer[10], inner[10];
    for (int k = 0; k < 10; ++k) {
        const float a = -kPi * 0.5f + float(k) * kPi / 5.0f;
        const float rr = (k % 2 == 0) ? r : r * 0.45f;
        const glm::vec2 d(std::cos(a), std::sin(a));
        outer[k] = c + d * (rr + outlineWidth);
        inner[k] = c + d * rr;
    }
    for (int k = 0; k < 10; ++k)
        m_canvas.triangle(c, outer[k], outer[(k + 1) % 10], outline);
    for (int k = 0; k < 10; ++k)
        m_canvas.triangle(c, inner[k], inner[(k + 1) % 10], fill);
}

void Hud::drawTopRight(const HudFrame& f, float W, float u, float t)
{
    // Six stars, right-aligned: hollow until earned. The sixth (the army) is drawn red.
    const float r = 15.0f * u, gap = 37.0f * u;
    const float y = 48.0f * u;
    const float last = W - 42.0f * u - r;
    const bool blinkOff = f.searching && std::fmod(t, 0.8f) < 0.36f;
    constexpr int kSlots = 6;
    for (int i = 0; i < kSlots; ++i) {
        const glm::vec2 c(last - gap * float(kSlots - 1 - i), y);
        const bool lit = i < f.stars;
        if (lit && i == kSlots - 1) {
            const float scale = f.stars - 1 == i ? 1.0f + 0.6f * m_starPop * m_starPop : 1.0f;
            star(c, r * scale, blinkOff ? Rgba{1.0f, 0.3f, 0.25f, 0.35f} : Rgba{0.95f, 0.16f, 0.12f, 1.0f}, Rgba::black(0.7f), 2.2f * u);
            continue;
        }
        if (!lit && f.quiet)
            continue;
        if (!lit) {
            star(c, r, Rgba::black(0.3f), Rgba::white(0.78f), 1.8f * u);
            continue;
        }
        const bool newest = i == f.stars - 1;
        const float scale = newest ? 1.0f + 0.6f * m_starPop * m_starPop : 1.0f;
        const Rgba fill = blinkOff ? Rgba{1.0f, 1.0f, 1.0f, 0.35f} : f.hot ? Rgba{1.0f, 0.93f, 0.9f, 1.0f} : Rgba{1.0f, 0.97f, 0.9f, 1.0f};
        star(c, r * scale, fill, f.hot && !blinkOff ? Rgba{0.9f, 0.15f, 0.15f, 0.9f} : Rgba::black(0.6f), 2.2f * u);
    }
    // Cash under them.
    const float cashY = f.quiet && f.stars == 0 ? 62.0f : 104.0f; // (up where the stars would be)
    m_canvas.shadowedText(money(f.cash), {W - 42.0f * u, cashY * u}, 40.0f * u, kCash, TextAlign::Right);
    if (!f.cashNote.empty())
        m_canvas.shadowedText(f.cashNote, {W - 42.0f * u, (cashY + 24.0f) * u}, 19.0f * u, Rgba::white(0.8f), TextAlign::Right);
}

void Hud::drawCompass(const HudFrame& f, float W, float u)
{
    const glm::vec2 fw = glm::length(f.forward) > 1e-4f ? glm::normalize(f.forward) : glm::vec2(0.0f, -1.0f);
    const float heading = std::atan2(fw.x, -fw.y); // 0 north, clockwise
    const float cx = W * 0.5f, half = 250.0f * u, y = 30.0f * u;
    const float span = kPi * 0.55f; // either side of the middle
    auto toX = [&](float rel) { return cx + rel / span * half; };
    auto fade = [&](float rel) { return std::clamp((1.0f - std::abs(rel) / span) * 4.0f, 0.0f, 1.0f); };

    // Backing: dark in the middle, fading out at both ends.
    const float bh = 30.0f * u, by = y - 14.0f * u;
    m_canvas.horizontalGradient({cx - half - 30.0f * u, by}, {half + 30.0f * u, bh}, Rgba::black(0.0f), Rgba::black(0.38f));
    m_canvas.horizontalGradient({cx, by}, {half + 30.0f * u, bh}, Rgba::black(0.38f), Rgba::black(0.0f));

    for (int deg = 0; deg < 360; deg += 15) {
        const float a = float(deg) * kPi / 180.0f;
        const float rel = wrapPi(a - heading);
        if (std::abs(rel) > span)
            continue;
        const float x = toX(rel), al = fade(rel);
        if (deg % 90 == 0) {
            static const char* names[4] = {"N", "E", "S", "W"};
            const Rgba col = deg == 0 ? Rgba{0.95f, 0.32f, 0.36f, al} : Rgba::white(0.95f * al);
            m_canvas.shadowedText(names[deg / 90], {x, y + 9.0f * u}, 25.0f * u, col, TextAlign::Center);
        } else if (deg % 45 == 0) {
            static const char* names[4] = {"NE", "SE", "SW", "NW"};
            m_canvas.text(names[deg / 90], {x, y + 6.0f * u}, 16.0f * u, Rgba::white(0.7f * al), TextAlign::Center);
        } else {
            m_canvas.rect({x - 0.75f * u, y - 5.0f * u}, {1.5f * u, 8.0f * u}, Rgba::white(0.5f * al));
        }
    }

    // Marks: waypoint and the rest, at the edge when outside the strip.
    for (const CompassMark& m : f.marks) {
        const float d = glm::distance(f.me, m.position);
        if (d > m.showWithin || d < 8.0f)
            continue;
        const float a = std::atan2(m.position.x - f.me.x, -(m.position.y - f.me.y));
        float rel = wrapPi(a - heading);
        const bool clamped = std::abs(rel) > span * 0.97f;
        rel = std::clamp(rel, -span * 0.97f, span * 0.97f);
        const float x = toX(rel);
        const Rgba col = m.colour.withAlpha(clamped ? 0.55f : 1.0f);
        const float ty = by + bh + 3.0f * u;
        m_canvas.triangle({x, ty}, {x - 6.5f * u, ty + 10.0f * u}, {x + 6.5f * u, ty + 10.0f * u}, col);
        if (!clamped) {
            const std::string text = (m.label.empty() ? "" : m.label + "  ") + distanceText(d, f.metric);
            m_canvas.shadowedText(text, {x, ty + 27.0f * u}, 15.0f * u, col, TextAlign::Center);
        }
    }

    // Your heading: a notch over the middle and the degrees under it.
    m_canvas.triangle({cx, by + 5.0f * u}, {cx - 5.0f * u, by - 2.0f * u}, {cx + 5.0f * u, by - 2.0f * u}, Rgba::white(0.95f));
    int deg = int(std::round(heading * 180.0f / kPi));
    deg = ((deg % 360) + 360) % 360;
    char buf[8];
    std::snprintf(buf, sizeof buf, "%03d", deg);
    if (f.marks.empty())
        m_canvas.shadowedText(buf, {cx, by + bh + 17.0f * u}, 15.0f * u, Rgba::white(0.6f), TextAlign::Center);
}

void Hud::drawEdgeGlow(const HudFrame& f, float W, float H, float u, float t)
{
    // Whoever shot you lately (the red damage arrows) is a shooter too, even
    // if the sim no longer has them aiming at you.
    std::vector<Threat> threats = f.threats;
    for (const DamageIndicators::Arrow& ar : m_damage.arrows())
        if (ar.attack.kind == AttackKind::Gun) {
            const float left = 1.0f - std::clamp((m_now - ar.time) / DamageIndicators::kLife, 0.0f, 1.0f);
            if (left > 0.0f)
                threats.push_back({{ar.attack.from.x, ar.attack.from.z}, ThreatKind::Shooter, left});
        }
    edgeGlow(threats, f.me, f.forward, kEdgeSamples, m_edge);
    if (m_edgeShown.size() != m_edge.size())
        m_edgeShown.assign(m_edge.size(), EdgeSample{});
    const float k = 1.0f - std::exp(-6.0f * std::max(m_frameDt, 1.0f / 240.0f));
    bool any = false;
    for (size_t i = 0; i < m_edge.size(); ++i) {
        m_edgeShown[i].police += (m_edge[i].police - m_edgeShown[i].police) * k;
        m_edgeShown[i].caller += (m_edge[i].caller - m_edgeShown[i].caller) * k;
        // Gunfire snaps on (no easing in), then eases out like the rest.
        m_edgeShown[i].shooter = m_edge[i].shooter > m_edgeShown[i].shooter
                                     ? m_edge[i].shooter
                                     : m_edgeShown[i].shooter + (m_edge[i].shooter - m_edgeShown[i].shooter) * k;
        any = any || m_edgeShown[i].police > 0.01f || m_edgeShown[i].caller > 0.01f || m_edgeShown[i].shooter > 0.01f;
    }
    if (!any)
        return;
    const glm::vec2 screen(W, H), centre = screen * 0.5f;
    // Police who aren't after you yet: a calm, steady blue. Once you're wanted the
    // glow swaps red and blue like a light bar. The caller's yellow breathes.
    const float s = 0.5f + 0.5f * std::sin(t * 2.0f * kPi * 1.7f);
    const float swap = std::clamp((s - 0.5f) * 9.0f + 0.5f, 0.0f, 1.0f); // a quick swap, little purple in between
    const Rgba cop = f.stars > 0 ? mix(kCopRed, kCopBlue, swap) : kCopBlue;
    const float breathe = 0.8f + 0.2f * std::sin(t * 4.0f);
    const float depthCop = 120.0f * u, depthCaller = 95.0f * u;

    const int n = int(m_edgeShown.size());
    std::vector<glm::vec2> edge(static_cast<size_t>(n)), inward(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) {
        const float a = 2.0f * kPi * float(i) / float(n);
        edge[size_t(i)] = edgePoint(screen, screenDirection(a));
        inward[size_t(i)] = glm::normalize(centre - edge[size_t(i)]);
    }
    const float throb = 0.85f + 0.15f * std::sin(t * 2.0f * kPi * 3.0f);
    const float depthShooter = 135.0f * u;
    auto value = [&](int pass, int i) {
        const EdgeSample& e = m_edgeShown[size_t(i)];
        return pass == 0 ? e.caller : pass == 1 ? e.police : e.shooter;
    };
    for (int pass = 0; pass < 3; ++pass) {
        for (int i = 0; i < n; ++i) {
            const int j = (i + 1) % n;
            const float vi = value(pass, i);
            const float vj = value(pass, j);
            if (vi < 0.01f && vj < 0.01f)
                continue;
            const Rgba base = pass == 0 ? kCaller : pass == 1 ? cop : kShooterRed;
            const float strength = pass == 0 ? 0.62f * breathe : pass == 1 ? 0.78f : 0.9f * throb;
            const float depth = pass == 0 ? depthCaller : pass == 1 ? depthCop : depthShooter;
            const glm::vec2 a = edge[size_t(i)], b = edge[size_t(j)];
            const glm::vec2 ai = a + inward[size_t(i)] * depth * (0.4f + 0.6f * vi);
            const glm::vec2 bi = b + inward[size_t(j)] * depth * (0.4f + 0.6f * vj);
            m_canvas.quad(a, b, bi, ai, base.withAlpha(vi * strength), base.withAlpha(vj * strength), base.withAlpha(0.0f),
                          base.withAlpha(0.0f));
        }
    }
}

void Hud::drawDamage(const HudFrame& f, float W, float H, float u, float now)
{
    if (m_damage.arrows().empty())
        return;
    const glm::vec2 centre(W * 0.5f, H * 0.5f);
    const float R = std::min(W, H) * 0.17f;
    for (const DamageIndicators::Arrow& ar : m_damage.arrows()) {
        const float alpha = DamageIndicators::alpha(ar, now);
        if (alpha <= 0.0f)
            continue;
        const glm::vec2 from(ar.attack.from.x, ar.attack.from.z);
        const float a = relativeAngle(f.me, f.forward, from);
        const glm::vec2 dir = screenDirection(a), side(-dir.y, dir.x);
        const float phi = a - kPi * 0.5f; // the canvas's angles start at +x
        const Rgba col = (ar.attack.kind == AttackKind::Gun ? kGunArrow : kFistArrow).withAlpha(alpha);
        const float thick = (5.0f + 1.5f * (ar.hits - 1.0f)) * u;
        const float spread = 0.2f + 0.03f * ar.hits;
        // A dark stroke under it so it reads on a bright sky, then the arc and its point.
        m_canvas.arc(centre, R - thick * 0.5f - 2.0f * u, R + thick * 0.5f + 2.0f * u, phi - spread - 0.02f,
                     phi + spread + 0.02f, Rgba::black(0.35f * alpha), 20);
        m_canvas.arc(centre, R - thick * 0.5f, R + thick * 0.5f, phi - spread, phi + spread, col, 20);
        const glm::vec2 base = centre + dir * (R + thick * 0.5f);
        const float w = 13.0f * u, len = 20.0f * u;
        m_canvas.triangle(base + side * (w + 2.0f * u) - dir * 1.0f * u, base - side * (w + 2.0f * u) - dir * 1.0f * u,
                          base + dir * (len + 3.0f * u), Rgba::black(0.35f * alpha));
        m_canvas.triangle(base + side * w, base - side * w, base + dir * len, col);
    }
}

} // namespace sandbox::hud
