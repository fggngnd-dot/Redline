#include "stealth/StealthView.h"

#include "Simulation.h"
#include "power/PowerGrid.h"
#include "stealth/Stealth.h"

#include <redline/Graphics.h>
#include <redline/MeshBuilder.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/gtc/quaternion.hpp>
#include <glm/vec4.hpp>

namespace sandbox::stealth {

using redline::Material;
using redline::MeshBuilder;
using redline::Rgba;

namespace {

constexpr float kPi = 3.14159265f;
glm::mat3 yawMat(float yaw) { return glm::mat3_cast(glm::angleAxis(yaw, glm::vec3(0, 1, 0))); }

// A commercial dumpster, front (where the lids open) toward +Z, standing on y = 0.
redline::MeshData buildDumpster(const glm::vec3& paint, bool open)
{
    MeshBuilder mb;
    const float w = 0.93f, d = 0.52f, h = 1.12f, back = 1.28f;
    const glm::vec3 steel = paint, dark = paint * 0.55f, black{0.03f}, grime{0.18f, 0.16f, 0.13f};
    // The bin: a sloped top (higher at the back), slightly flared, on a base frame.
    const float base = 0.14f;
    const glm::vec3 fl{-w, base, d}, fr{w, base, d}, bl{-w, base, -d}, br{w, base, -d};
    const glm::vec3 flt{-w - 0.03f, h, d + 0.04f}, frt{w + 0.03f, h, d + 0.04f}, blt{-w - 0.03f, back, -d - 0.02f},
        brt{w + 0.03f, back, -d - 0.02f};
    mb.quad(fl, fr, frt, flt, steel, Material::Plain);      // front
    mb.quad(br, bl, blt, brt, steel, Material::Plain);      // back
    mb.quad(bl, fl, flt, blt, steel * 0.95f, Material::Plain); // left
    mb.quad(fr, br, brt, frt, steel * 0.95f, Material::Plain); // right
    mb.quad(bl, br, fr, fl, black, Material::Plain);        // underside
    // Grime and rust streaks down the front.
    for (int i = 0; i < 5; ++i) {
        const float x = -0.75f + 0.37f * float(i);
        const float t = 0.25f + 0.18f * float(i % 3);
        mb.quad({x, base + 0.02f, d + 0.006f}, {x + 0.07f, base + 0.02f, d + 0.006f}, {x + 0.05f, base + t, d + 0.006f},
                {x + 0.01f, base + t, d + 0.006f}, grime, Material::Plain);
    }
    // Ribs round the bin, and the top rim.
    for (float y : {0.42f, 0.78f}) {
        mb.box({-w - 0.05f, y, d - 0.02f}, {w + 0.05f, y + 0.07f, d + 0.06f}, dark, Material::Plain);
        mb.box({-w - 0.05f, y, -d - 0.04f}, {-w + 0.02f, y + 0.07f, d + 0.04f}, dark, Material::Plain);
        mb.box({w - 0.02f, y, -d - 0.04f}, {w + 0.05f, y + 0.07f, d + 0.04f}, dark, Material::Plain);
    }
    // Fork pockets on the sides, and the base channel.
    for (float s : {-1.0f, 1.0f}) {
        mb.box({s * w - 0.06f, 0.62f, -0.36f}, {s * w + 0.06f, 0.74f, -0.06f}, dark, Material::Plain);
        mb.box({s * w - 0.06f, 0.62f, 0.06f}, {s * w + 0.06f, 0.74f, 0.36f}, dark, Material::Plain);
    }
    mb.box({-w, 0.06f, -d}, {w, base, d}, dark * 0.8f, Material::Plain);
    // Casters.
    for (float x : {-w + 0.15f, w - 0.15f})
        for (float z : {-d + 0.12f, d - 0.12f}) {
            mb.box({x - 0.03f, 0.04f, z - 0.03f}, {x + 0.03f, 0.08f, z + 0.03f}, glm::vec3(0.3f), Material::Plain);
            mb.cylinder({x, 0.0f, z}, 0.045f, 0.06f, black, Material::Plain, 10);
        }
    // Two black plastic lids, hinged at the back.
    for (int k = 0; k < 2; ++k) {
        const float x0 = k == 0 ? -w - 0.04f : 0.01f, x1 = k == 0 ? -0.01f : w + 0.04f;
        const size_t first = mb.vertexCount();
        const glm::vec3 lidColour{0.05f, 0.06f, 0.05f};
        // Built flat along the slope from hinge (z = 0) forward to the front edge.
        const float len = std::sqrt((back - h) * (back - h) + (2.0f * d + 0.06f) * (2.0f * d + 0.06f));
        mb.box({x0, 0.0f, 0.0f}, {x1, 0.045f, len}, lidColour, Material::Plain, false);
        for (float x = x0 + 0.12f; x < x1 - 0.05f; x += 0.22f)
            mb.box({x, 0.045f, 0.05f}, {x + 0.03f, 0.07f, len - 0.05f}, lidColour * 1.3f, Material::Plain);
        mb.box({x0 + 0.2f, -0.05f, len - 0.02f}, {x1 - 0.2f, 0.06f, len + 0.04f}, lidColour * 1.2f, Material::Plain); // grip
        const float slope = std::atan2(back - h, 2.0f * d + 0.06f);
        const float swing = open ? (k == 0 ? -2.0f : -1.75f) : 0.0f;
        const glm::mat3 R = glm::mat3_cast(glm::angleAxis(slope + swing, glm::vec3(1, 0, 0)));
        mb.transformFrom(first, R, {0.0f, back + 0.01f, -d - 0.04f});
    }
    // A stencilled number, and a "NO PARKING" decal suggested by a white panel.
    mb.box({-0.45f, 0.48f, d + 0.045f}, {0.45f, 0.72f, d + 0.05f}, glm::vec3(0.85f), Material::Plain);
    for (int i = 0; i < 3; ++i)
        mb.box({-0.38f + 0.26f * float(i), 0.55f, d + 0.05f}, {-0.2f + 0.26f * float(i), 0.65f, d + 0.055f}, glm::vec3(0.1f),
               Material::Plain);
    if (open) {
        // Inside: bags of rubbish.
        for (int i = 0; i < 6; ++i) {
            const float x = -0.65f + 0.26f * float(i);
            mb.ellipsoid({x, 0.85f + 0.05f * float(i % 2), -0.1f + 0.15f * float(i % 3)}, {0.24f, 0.18f, 0.22f}, {0.04f, 0.04f, 0.05f},
                         Material::Plain, 10, 6);
        }
    }
    return std::move(mb.data());
}

// A wall-mounted security camera looking along +Z, its bracket going back to the wall at -Z.
redline::MeshData buildCamera(bool led)
{
    MeshBuilder mb;
    if (led) {
        mb.box({0.035f, -0.03f, 0.12f}, {0.05f, -0.015f, 0.135f}, {1.0f, 0.08f, 0.05f}, Material::Emissive);
        return std::move(mb.data());
    }
    const glm::vec3 white{0.86f, 0.86f, 0.84f}, grey{0.3f}, black{0.02f};
    mb.box({-0.08f, -0.1f, -0.42f}, {0.08f, 0.1f, -0.4f}, white * 0.9f, Material::Plain); // wall plate
    mb.box({-0.025f, -0.025f, -0.4f}, {0.025f, 0.025f, -0.15f}, white, Material::Plain);  // arm
    mb.ellipsoid({0.0f, 0.0f, -0.15f}, glm::vec3(0.04f), grey, Material::Plain, 8, 6);       // joint
    mb.box({-0.065f, -0.06f, -0.17f}, {0.065f, 0.06f, 0.12f}, white, Material::Plain);   // housing
    mb.box({-0.08f, 0.06f, -0.19f}, {0.08f, 0.075f, 0.17f}, white * 0.95f, Material::Plain); // sun shield
    const size_t first = mb.vertexCount();
    mb.cylinder({0.0f, 0.0f, 0.0f}, 0.045f, 0.02f, black, Material::Plain, 14);
    mb.cylinder({0.0f, 0.0f, 0.0f}, 0.03f, 0.025f, {0.05f, 0.08f, 0.15f}, Material::Plain, 14);
    mb.transformFrom(first, glm::mat3(glm::vec3(1, 0, 0), glm::vec3(0, 0, 1), glm::vec3(0, -1, 0)), {0.0f, 0.0f, 0.12f});
    return std::move(mb.data());
}

Rgba alertColour(Alert a, float meter)
{
    switch (a) {
    case Alert::Unaware: return {0.92f, 0.92f, 0.92f, 0.85f};
    case Alert::Suspicious: return {1.0f, 0.86f, 0.32f, 0.95f};
    case Alert::Investigating: return {1.0f, 0.56f, 0.12f, 1.0f};
    case Alert::Alerted: return {0.95f, 0.16f, 0.12f, 1.0f};
    }
    (void)meter;
    return Rgba::white();
}

} // namespace

StealthView::StealthView()
{
    const glm::vec3 paints[3] = {{0.09f, 0.22f, 0.13f}, {0.08f, 0.16f, 0.32f}, {0.30f, 0.17f, 0.08f}};
    for (const glm::vec3& p : paints) {
        m_dumpsterPaints.push_back(std::make_unique<redline::Mesh>(buildDumpster(p, false)));
        m_dumpsterPaints.push_back(std::make_unique<redline::Mesh>(buildDumpster(p, true)));
    }
    m_camera = std::make_unique<redline::Mesh>(buildCamera(false));
    m_cameraLed = std::make_unique<redline::Mesh>(buildCamera(true));
}

StealthView::~StealthView() = default;

void StealthView::loadHud()
{
    m_hudReady = m_hud.loadFont(redline::assetPath("fonts/bebasneue/BebasNeue-Regular.ttf"));
}

void StealthView::draw(const Simulation& sim, const glm::vec3& viewPos, float time, std::vector<redline::MeshInstance>& out)
{
    const Stealth& st = sim.stealth();
    for (const Dumpster& d : st.dumpsters()) {
        if (glm::length(d.position - viewPos) > 260.0f)
            continue;
        const bool open = float(sim.time()) - d.lidTime < 1.2f;
        const size_t paint = size_t(d.key % 3);
        out.push_back({m_dumpsterPaints[paint * 2 + (open ? 1 : 0)].get(), yawMat(d.yaw), d.position});
    }
    for (const Camera& c : st.cameras()) {
        if (glm::length(c.position - viewPos) > 220.0f)
            continue;
        // The arm points back at the wall; the housing turns with the sweep.
        const glm::mat3 R = yawMat(c.powered ? c.current : c.yaw);
        const glm::vec3 wall = c.position - yawMat(c.yaw) * glm::vec3(0.0f, 0.0f, 0.4f);
        out.push_back({m_camera.get(), R, wall + R * glm::vec3(0.0f, 0.0f, 0.4f)});
        if (c.powered && std::fmod(time, 1.6f) < 1.1f)
            out.push_back({m_cameraLed.get(), R, wall + R * glm::vec3(0.0f, 0.0f, 0.4f)});
    }
}

void StealthView::drawHud(const Simulation& sim, redline::Renderer& renderer, glm::ivec2 size, const glm::mat4& viewProj,
                          const glm::vec3& viewPos, bool hidden)
{
    if (hidden || size.x <= 0 || !m_hudReady)
        return;
    const Stealth& st = sim.stealth();
    m_hud.append(renderer.overlay);
    const float W = float(size.x), H = float(size.y), u = H / 1080.0f;
    const glm::vec2 centre{W * 0.5f, H * 0.5f};

    // --- Detection meters over heads (and arrows round the edge for anyone off screen).
    for (const auto& [id, w] : st.watchers()) {
        if (w.meter < 0.02f && w.state == Alert::Unaware)
            continue;
        glm::vec3 head;
        if (w.camera) {
            const auto& cams = st.cameras();
            const size_t i = size_t(id & ~kCameraId);
            if (i >= cams.size())
                continue;
            head = cams[i].position + glm::vec3(0.0f, 0.35f, 0.0f);
        } else {
            const Pedestrian* p = nullptr;
            for (const auto& pp : sim.pedestrians().people())
                if (pp->id == id)
                    p = pp.get();
            if (!p)
                continue;
            head = p->bones[redline::physics::Head].position + glm::vec3(0.0f, 0.42f, 0.0f);
        }
        const float dist = glm::length(head - viewPos);
        if (dist > 90.0f)
            continue;
        const Rgba col = alertColour(w.state, w.meter);
        const glm::vec4 clip = viewProj * glm::vec4(head, 1.0f);
        const bool front = clip.w > 0.1f;
        glm::vec2 s{0.0f};
        if (front)
            s = {(clip.x / clip.w * 0.5f + 0.5f) * W, (1.0f - (clip.y / clip.w * 0.5f + 0.5f)) * H};
        const bool onScreen = front && s.x > 20.0f && s.x < W - 20.0f && s.y > 20.0f && s.y < H - 20.0f;
        if (onScreen) {
            const float r = std::clamp(26.0f * u * (12.0f / std::max(dist, 6.0f)), 11.0f * u, 24.0f * u);
            // A filling arc (bottom up, both sides), a dark backing, and the glyph.
            m_hud.disc(s, r + 3.0f * u, Rgba::black(0.35f));
            m_hud.ring(s, r, 3.2f * u, Rgba::white(0.16f));
            const float fill = std::clamp(w.meter, 0.0f, 1.0f);
            if (fill > 0.001f) {
                const float a0 = kPi * 0.5f, span = kPi * fill;
                m_hud.arc(s, r - 1.6f * u, r + 1.6f * u, a0 - span, a0 + span, col);
            }
            const char* glyph = w.state == Alert::Alerted ? "!" : w.state == Alert::Unaware ? "" : "?";
            if (*glyph) {
                const float th = r * 1.25f;
                m_hud.shadowedText(glyph, {s.x, s.y + th * 0.36f}, th, col, redline::TextAlign::Center);
            }
            if (w.camera && w.meter > 0.05f)
                m_hud.shadowedText("CAMERA", {s.x, s.y - r - 6.0f * u}, 14.0f * u, col.withAlpha(0.9f), redline::TextAlign::Center);
        } else if (w.meter > 0.08f) {
            // Off screen: a wedge on a ring round the middle of the screen, pointing toward them.
            glm::vec2 dir = front ? s - centre : centre - s;
            if (!front) {
                const glm::vec2 flat{clip.x, -clip.y};
                dir = glm::length(flat) > 1e-3f ? -flat : glm::vec2(0.0f, 1.0f);
            }
            if (glm::length(dir) < 1e-3f)
                dir = {0.0f, 1.0f};
            dir = glm::normalize(dir);
            const float R = std::min(W, H) * 0.36f;
            const glm::vec2 tip = centre + dir * (R + 18.0f * u), side{-dir.y, dir.x};
            const glm::vec2 b0 = centre + dir * R + side * (13.0f * u), b1 = centre + dir * R - side * (13.0f * u);
            m_hud.triangle(b0, b1, tip, Rgba::black(0.4f));
            const float f = std::clamp(w.meter, 0.15f, 1.0f);
            m_hud.triangle(centre + dir * R + side * (11.0f * u * f), centre + dir * R - side * (11.0f * u * f),
                           centre + dir * (R + 16.0f * u * f), col);
        }
    }

    // --- How visible you are: the eye (bottom left, above the cores).
    const float vis = st.hidden() ? 0.0f : std::clamp(st.visibility(), 0.0f, 1.3f);
    m_shownVisibility += (vis - m_shownVisibility) * 0.15f;
    const glm::vec2 eye{(ringsX + 6.0f) * u, H - 150.0f * u}; // just right of the minimap
    const float ew = 26.0f * u, eh = 13.0f * u;
    const Rgba eyeCol = st.highestAlert() == Alert::Alerted ? Rgba{0.95f, 0.2f, 0.15f, 1.0f}
                      : st.highestMeter() > 0.2f ? Rgba{1.0f, 0.7f, 0.2f, 1.0f} : Rgba{0.9f, 0.92f, 0.95f, 1.0f};
    m_hud.disc(eye, ew + 8.0f * u, Rgba::black(0.4f));
    // Almond outline: two arcs of a big circle above and below.
    const int seg = 18;
    for (int i = 0; i < seg; ++i) {
        const float t0 = float(i) / float(seg), t1 = float(i + 1) / float(seg);
        auto pt = [&](float t, float sign) {
            const float x = (t * 2.0f - 1.0f) * ew;
            const float y = sign * eh * (1.0f - (x / ew) * (x / ew));
            return eye + glm::vec2(x, y);
        };
        m_hud.line(pt(t0, 1.0f), pt(t1, 1.0f), 2.2f * u, eyeCol.withAlpha(0.9f));
        m_hud.line(pt(t0, -1.0f), pt(t1, -1.0f), 2.2f * u, eyeCol.withAlpha(0.9f));
    }
    const float open = std::clamp(m_shownVisibility, 0.0f, 1.0f);
    m_hud.disc(eye, eh * (0.25f + 0.6f * open), eyeCol.withAlpha(0.25f + 0.75f * open));
    if (st.hidden())
        m_hud.line(eye + glm::vec2(-ew, eh), eye + glm::vec2(ew, -eh), 2.5f * u, eyeCol);
    const char* label = st.hidden() ? "HIDDEN" : vis < 0.22f ? "IN SHADOW" : vis < 0.55f ? "HARD TO SEE" : vis < 0.95f ? "VISIBLE" : "EXPOSED";
    m_hud.shadowedText(label, {eye.x + ew + 14.0f * u, eye.y + 7.0f * u}, 20.0f * u, eyeCol.withAlpha(0.95f));
    if (sim.player().crouched())
        m_hud.shadowedText("CROUCHED", {eye.x + ew + 14.0f * u, eye.y + 26.0f * u}, 15.0f * u, Rgba::white(0.75f));
    // Light on you: a small bar under the eye.
    {
        const glm::vec2 b{eye.x - ew, eye.y + eh + 10.0f * u};
        m_hud.rect(b, {ew * 2.0f, 4.0f * u}, Rgba::white(0.15f));
        m_hud.rect(b, {ew * 2.0f * std::clamp(st.light(), 0.0f, 1.0f), 4.0f * u}, Rgba{1.0f, 0.9f, 0.6f, 0.8f});
    }

    // --- Prompts: stealth (F) or the substation (E), with a hold bar.
    std::string prompt = st.prompt().text;
    float progress = -1.0f;
    if (prompt.empty()) {
        prompt = sim.grid().prompt().text;
        progress = sim.grid().prompt().progress;
    }
    if (prompt.empty())
        prompt = sim.payphonePrompt();
    if (prompt.empty())
        prompt = sim.reactorPrompt();
    if (prompt.empty())
        prompt = sim.city().prompt(); // the impound gate (city/)
    if (prompt.empty())
        prompt = sim.boatPrompt();    // a boat alongside (water/)
    if (prompt.empty())
        prompt = sim.bikePrompt();    // a bike within reach (bikes/)
    if (prompt.empty())
        prompt = sim.excavatorPrompt(); // an excavator's cab door (city/Excavators.cpp)
    if (prompt.empty())
        prompt = extraPrompt;         // something to pocket in a home (interiors/)
    if (!prompt.empty()) {
        const float th = 26.0f * u;
        const float tw = m_hud.textWidth(prompt, th);
        const glm::vec2 at{W * 0.5f, H * 0.74f};
        m_hud.rect({at.x - tw * 0.5f - 18.0f * u, at.y - th - 8.0f * u}, {tw + 36.0f * u, th + 22.0f * u}, Rgba::black(0.5f));
        m_hud.shadowedText(prompt, {at.x, at.y}, th, Rgba::white(), redline::TextAlign::Center);
        if (progress >= 0.0f) {
            m_hud.rect({at.x - tw * 0.5f, at.y + 6.0f * u}, {tw, 4.0f * u}, Rgba::white(0.2f));
            m_hud.rect({at.x - tw * 0.5f, at.y + 6.0f * u}, {tw * progress, 4.0f * u}, Rgba{1.0f, 0.8f, 0.25f, 1.0f});
        }
    }

    // --- A blackout where you are.
    const glm::vec3 me = sim.player().feet();
    if (sim.grid().power({me.x, me.z}) < 0.5f) {
        const int feeder = sim.grid().feederOf({me.x, me.z});
        std::string text = "BLACKOUT";
        if (feeder >= 0)
            text += std::string("  ·  ") + sim.grid().substations()[size_t(feeder)].def->district;
        const float th = 22.0f * u;
        m_hud.shadowedText(text, {W * 0.5f, 132.0f * u}, th, Rgba{1.0f, 0.82f, 0.3f, 0.95f}, redline::TextAlign::Center);
        m_hud.shadowedText("Lights, signals and cameras are out", {W * 0.5f, 154.0f * u}, 15.0f * u, Rgba::white(0.7f),
                           redline::TextAlign::Center);
    }
}

} // namespace sandbox::stealth
