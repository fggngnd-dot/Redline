#include "TrafficStopView.h"

#include "../Simulation.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox {

using redline::Rgba;
using redline::TextAlign;
using SP = TrafficStop::Phase;

namespace {

const TrafficAgent* cruiser(const Simulation& sim)
{
    const TrafficStop& st = sim.services().trafficStop();
    for (const auto& u : sim.services().units())
        if (u->id == st.unit)
            for (const auto& a : sim.traffic().agents())
                if (a->id == u->agent)
                    return a.get();
    return nullptr;
}

std::string callsignOf(uint32_t unit) { return "UNIT " + std::to_string(10 + unit); }

} // namespace

void TrafficStopView::update(const Simulation& sim, bool togglePressed)
{
    const TrafficStop& st = sim.services().trafficStop();
    if (st.since != m_lastStart) {
        m_lastStart = st.since;
        m_userOff = false;
    }
    if (togglePressed && st.active())
        m_userOff = !m_userOff;
    m_showing = showing(sim);
}

bool TrafficStopView::showing(const Simulation& sim) const
{
    const TrafficStop& st = sim.services().trafficStop();
    if (!st.pulledOver() || (sim.playerCar() == nullptr && st.phase != SP::StepOut && st.phase != SP::HighRisk))
        return false;
    if (sim.busted() || sim.wasted())
        return false;
    // Auto: on once pulled over; C flips it either way.
    return (dashCamAuto != m_userOff) && cruiser(sim) != nullptr;
}

bool TrafficStopView::camera(const Simulation& sim, float blend, glm::vec3& position, glm::vec3& target) const
{
    const TrafficAgent* a = cruiser(sim);
    if (!a)
        return false;
    glm::vec3 pos;
    glm::quat rot;
    if (a->car) {
        pos = glm::mix(a->car->previous.position, a->car->current.position, blend);
        rot = glm::slerp(a->car->previous.rotation, a->car->current.rotation, blend);
    } else {
        pos = a->position;
        rot = glm::angleAxis(a->yaw, glm::vec3(0, 1, 0));
    }
    // On the dash behind the windscreen, a little right of the middle (where the mount goes).
    position = pos + rot * glm::vec3(-0.15f, 1.48f, 0.75f); // top of the windscreen
    const glm::vec3 fwd = rot * glm::vec3(0, 0, 1);
    // Fixed to the car: straight ahead, turned a touch toward the stopped car if it's off to the side.
    const TrafficStop& st = sim.services().trafficStop();
    glm::vec3 look = position + fwd * 12.0f + glm::vec3(0.0f, -0.9f, 0.0f);
    const glm::vec3 toCar = st.carAt + glm::vec3(0.0f, 0.7f, 0.0f) - position;
    if (glm::length(toCar) > 1.0f && glm::dot(glm::normalize(toCar), fwd) > 0.5f)
        look = position + glm::normalize(glm::mix(fwd, glm::normalize(toCar), 0.4f)) * 12.0f;
    target = look;
    return true;
}

void TrafficStopView::screenEffects(redline::ScreenEffects& fx, float realTime) const
{
    if (!m_showing)
        return;
    fx.desaturate = std::max(fx.desaturate, 0.35f);
    fx.vignette = std::max(fx.vignette, 0.45f);
    fx.blur = std::max(fx.blur, 0.12f);
    fx.tint = glm::vec3(0.95f, 1.0f, 1.04f);
    fx.tintAmount = std::max(fx.tintAmount, 0.5f);
    fx.time = realTime;
}

void TrafficStopView::drawHud(redline::OverlayCanvas& hud, glm::ivec2 size, const Simulation& sim, float realTime, float hours,
                              int day, bool hidden)
{
    if (hidden || size.y <= 0)
        return;
    const float s = float(size.y) / 1080.0f;
    const float W = float(size.x), H = float(size.y);
    const TrafficStop& st = sim.services().trafficStop();
    const float now = sim.time();
    char buf[160];

    // ---- The dash cam's overlay ----
    if (m_showing) {
        // Letterbox bars, as the camera's 16:9 sensor sits in the frame.
        hud.rect({0.0f, 0.0f}, {W, 46.0f * s}, Rgba::black(0.85f));
        hud.rect({0.0f, H - 64.0f * s}, {W, 64.0f * s}, Rgba::black(0.85f));
        const Rgba ink{0.92f, 0.95f, 0.9f, 0.95f};
        const float px = 22.0f * s;
        const int h = int(std::floor(hours)) % 24, m = int(std::fmod(hours * 60.0f, 60.0f)), sec = int(std::fmod(now, 60.0f));
        std::snprintf(buf, sizeof buf, "12/%02d/2026  %02d:%02d:%02d", std::clamp(18 + day, 1, 31), h, m, sec);
        hud.text("SHY TOWN P.D.   " + callsignOf(st.unit), {28.0f * s, 31.0f * s}, px, ink);
        hud.text(buf, {W - 28.0f * s, 31.0f * s}, px, ink, TextAlign::Right);
        // REC, blinking.
        if (std::fmod(realTime, 1.0f) < 0.6f) {
            hud.disc({W * 0.5f - 34.0f * s, 23.0f * s}, 7.0f * s, Rgba{0.95f, 0.1f, 0.1f, 1.0f});
            hud.text("REC", {W * 0.5f - 20.0f * s, 31.0f * s}, px, Rgba{0.95f, 0.2f, 0.2f, 1.0f});
        }
        float speed = 0.0f;
        for (const auto& u : sim.services().units())
            if (u->id == st.unit)
                for (const auto& a : sim.traffic().agents())
                    if (a->id == u->agent)
                        speed = std::abs(a->speed);
        std::snprintf(buf, sizeof buf, "SPD %3d MPH    LTS ON    SRN %s    MIC 1    BRK %s", int(std::lround(speed * 2.237f)),
                      st.phase == SP::Lights ? "ON " : "OFF", speed < 0.5f ? "ON" : "OFF");
        hud.text(buf, {28.0f * s, H - 26.0f * s}, px, ink);
        // The plate the camera's reading, bottom right.
        hud.text("PLATE " + st.plate, {W - 28.0f * s, H - 26.0f * s}, px, ink, TextAlign::Right);
        hud.text("C: normal camera", {W - 28.0f * s, H - 76.0f * s}, 18.0f * s, Rgba::white(0.55f), TextAlign::Right);
    }

    // ---- The prompt ----
    if (st.active() && !st.prompt.empty()) {
        if (st.phase == SP::Lights) {
            // Red and blue, like the light bar.
            const bool red = std::fmod(realTime * 2.4f, 1.0f) < 0.5f;
            const Rgba c = red ? Rgba{1.0f, 0.22f, 0.2f, 1.0f} : Rgba{0.3f, 0.5f, 1.0f, 1.0f};
            hud.shadowedText(st.prompt, {W * 0.5f, 214.0f * s}, 44.0f * s, c, TextAlign::Center);
            const float left = std::max(0.0f, 25.0f - st.phaseTime);
            if (sim.limitMph() > 0)
                std::snprintf(buf, sizeof buf, "Stop the car (%.0f s)   or floor it      %d mph in a %d", double(left),
                              std::max(0, sim.limitMph() + sim.mphOver()), sim.limitMph());
            else
                std::snprintf(buf, sizeof buf, "Stop the car (%.0f s)   or floor it", double(left));
            hud.shadowedText(buf, {W * 0.5f, 248.0f * s}, 22.0f * s, Rgba::white(0.9f), TextAlign::Center);
        } else {
            const float y = m_showing ? 96.0f * s : 152.0f * s;
            hud.shadowedText(st.prompt, {W - 42.0f * s, y}, 24.0f * s,
                             st.highRisk ? Rgba{1.0f, 0.35f, 0.3f, 1.0f} : Rgba{0.55f, 0.75f, 1.0f, 1.0f}, TextAlign::Right);
        }
    }
    // What the officer said (no radio for this: it's to your face, or over the PA).
    if (st.active() && now - st.commandAt < 4.0f && !st.command.empty()) {
        const float y = m_showing ? H - 96.0f * s : H - 250.0f * s;
        hud.shadowedText("\"" + st.command + "\"", {W * 0.5f, y}, 28.0f * s, Rgba{1.0f, 0.96f, 0.8f, 1.0f}, TextAlign::Center);
    }

    // ---- The citation card ----
    const law::Verdict& v = sim.services().lastVerdict();
    const float age = now - sim.services().lastVerdictAt();
    if (age >= 0.0f && age < 8.0f && v.kind != law::Verdict::Kind::Arrest) {
        const float a = std::clamp(std::min(age * 4.0f, (8.0f - age) * 2.0f), 0.0f, 1.0f);
        const float cw = 520.0f * s, lineH = 28.0f * s;
        const float ch = (110.0f + 28.0f * float(v.lines.size())) * s;
        const glm::vec2 at{W * 0.5f - cw * 0.5f, H * 0.30f};
        hud.rect(at, {cw, ch}, Rgba{0.97f, 0.95f, 0.88f, 0.94f * a});
        hud.rect(at, {cw, 40.0f * s}, Rgba{0.12f, 0.2f, 0.42f, 0.96f * a});
        hud.text(v.kind == law::Verdict::Kind::Ticket ? "UNIFORM CITATION  -  SHY TOWN P.D." : "WRITTEN WARNING  -  SHY TOWN P.D.",
                 at + glm::vec2(16.0f * s, 28.0f * s), 21.0f * s, Rgba::white(a));
        float y = at.y + 74.0f * s;
        for (const std::string& l : v.lines) {
            hud.text(l, {at.x + 18.0f * s, y}, 20.0f * s, Rgba{0.1f, 0.1f, 0.12f, a});
            y += lineH;
        }
        if (v.kind == law::Verdict::Kind::Ticket) {
            std::snprintf(buf, sizeof buf, "TOTAL  $%d", v.fine);
            hud.text(buf, {at.x + 18.0f * s, y + 8.0f * s}, 24.0f * s, Rgba{0.6f, 0.05f, 0.05f, a});
            const int owed = sim.services().record().owed();
            if (owed > 0) {
                std::snprintf(buf, sizeof buf, "Owed: $%d", owed);
                hud.text(buf, {at.x + cw - 18.0f * s, y + 8.0f * s}, 20.0f * s, Rgba{0.3f, 0.1f, 0.1f, a}, TextAlign::Right);
            } else {
                hud.text("Paid", {at.x + cw - 18.0f * s, y + 8.0f * s}, 20.0f * s, Rgba{0.1f, 0.35f, 0.1f, a}, TextAlign::Right);
            }
        } else {
            hud.text("No fine. Next time it's a ticket.", {at.x + 18.0f * s, y + 8.0f * s}, 20.0f * s, Rgba{0.1f, 0.3f, 0.1f, a});
        }
    }

    // ---- The record, beside the stars (only when nobody's after you) ----
    const law::Record& r = sim.services().record();
    if (!sim.services().wanted().active() && !st.active()) {
        if (r.warrant()) {
            hud.shadowedText("WARRANT: " + r.warrantFor(), {W - 42.0f * s, 152.0f * s}, 21.0f * s, Rgba{1.0f, 0.62f, 0.2f, 0.95f},
                             TextAlign::Right);
        } else if (r.owed() > 0) {
            std::snprintf(buf, sizeof buf, "Unpaid fines $%d", r.owed());
            hud.shadowedText(buf, {W - 42.0f * s, 152.0f * s}, 19.0f * s, Rgba::white(0.7f), TextAlign::Right);
        }
    }
}

} // namespace sandbox
