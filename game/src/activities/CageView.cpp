#include "activities/CageView.h"

#include "activities/BattingCage.h"

#include <redline/Font.h>
#include <redline/MeshBuilder.h>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/mat3x3.hpp>
#include <string>

namespace sandbox::activities {

using redline::LoftRing;
using redline::Material;
using redline::MeshBuilder;
using redline::Rgba;
using redline::TextAlign;

namespace {
constexpr float kDeg = 3.14159265f / 180.0f;
}

CageView::CageView()
{
    MeshBuilder b; // a cage ball: dimpled yellow pitching-machine ball
    b.ellipsoid({0.0f, 0.0f, 0.0f}, glm::vec3(0.0366f), {0.92f, 0.85f, 0.25f}, Material::Interior, 14, 10);
    m_ball = std::make_unique<redline::Mesh>(b.data());
    // An aluminium bat along local +z from the knob: knob, grip tape, the taper, the barrel, the end cap.
    MeshBuilder t;
    std::vector<LoftRing> r;
    const glm::vec3 alu{0.55f, 0.58f, 0.62f}, grip{0.08f, 0.08f, 0.09f};
    auto ring = [&](float z, float radius, glm::vec3 c) { r.push_back({{0.0f, 0.0f, z}, radius, radius, c}); };
    ring(0.0f, 0.021f, grip);
    ring(0.012f, 0.021f, grip);
    ring(0.02f, 0.0125f, grip);
    ring(0.28f, 0.0125f, grip);
    ring(0.3f, 0.0135f, alu);
    ring(0.52f, 0.03f, alu);
    ring(0.58f, 0.033f, alu);
    ring(0.83f, 0.033f, alu);
    ring(0.84f, 0.03f, {0.1f, 0.1f, 0.1f});
    t.loft(r, {1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, 14, Material::Metal);
    m_bat = std::make_unique<redline::Mesh>(t.data());
    MeshBuilder on, off;
    on.box({-0.06f, -0.06f, -0.02f}, {0.06f, 0.06f, 0.02f}, {0.2f, 1.0f, 0.3f}, Material::Emissive);
    off.box({-0.06f, -0.06f, -0.02f}, {0.06f, 0.06f, 0.02f}, {0.9f, 0.1f, 0.08f}, Material::Emissive);
    m_lightOn = std::make_unique<redline::Mesh>(on.data());
    m_lightOff = std::make_unique<redline::Mesh>(off.data());
}

CageView::~CageView() = default;

void CageView::draw(const BattingCage& cage, std::vector<redline::MeshInstance>& out) const
{
    if (!cage.hasCage() || !cage.inCage())
        return;
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    if (cage.ballLive()) {
        redline::MeshInstance b;
        b.mesh = m_ball.get();
        b.position = cage.ballWorld();
        out.push_back(b);
    }
    // The ready light on the machine: green the second before it feeds a ball, red otherwise.
    redline::MeshInstance light;
    light.mesh = (cage.phase() == BattingCage::Phase::Batting && !cage.ballLive() && cage.untilPitch() < 1.2f) ? m_lightOn.get() : m_lightOff.get();
    light.position = cage.toWorld({0.0f, 2.0f, cage.physics().spec().machineDistance + 0.1f});
    out.push_back(light);
    // The bat: hands at the top of the zone by Teo's back shoulder, the barrel swinging round flat through
    // the contact point (angle 0: pointing across the plate) and wrapping round after.
    float a = -115.0f, tilt = 55.0f; // cocked: back toward the catcher and up
    if (cage.swingT() >= 0.0f) {
        const float s = cage.swingT() / cage.physics().spec().swingTime;
        if (s < 1.0f) {
            a = -115.0f + 115.0f * s * s; // speeding up through the zone
            tilt = 55.0f - 65.0f * s;
        } else {
            const float f = std::min(1.0f, (s - 1.0f) * 1.2f);
            a = 150.0f * f;
            tilt = -10.0f + 70.0f * f;
        }
    }
    const float aim = cage.aimHeight();
    const glm::vec3 hands = cage.toWorld({0.55f, aim + 0.12f, cage.physics().spec().contactAhead - 0.05f});
    // Direction in the cage frame: angle round the vertical from -x (across the plate) toward +z (out to the machine).
    const glm::vec3 across = -cage.frameX(), out2 = cage.frameZ();
    glm::vec3 dir = across * std::cos(a * kDeg) + out2 * std::sin(a * kDeg);
    dir = glm::normalize(dir * std::cos(tilt * kDeg) + up * std::sin(tilt * kDeg));
    const glm::vec3 side = glm::normalize(glm::cross(up, dir) + glm::vec3(1e-5f, 0.0f, 0.0f));
    redline::MeshInstance bat;
    bat.mesh = m_bat.get();
    bat.rotation = glm::mat3(side, glm::cross(dir, side), dir);
    bat.position = hands - dir * 0.05f;
    out.push_back(bat);
}

bool CageView::camera(const BattingCage& cage, glm::vec3& position, glm::vec3& lookAt, float& fovY) const
{
    if (!cage.hasCage() || !cage.inCage())
        return false;
    // The catcher's view, a little up and over the plate: the machine, the pitch coming, the bat.
    position = cage.toWorld({-0.25f, 1.45f, -1.9f});
    lookAt = cage.toWorld({0.15f, 1.05f, 6.0f});
    fovY = 48.0f;
    return true;
}

void CageView::drawHud(redline::OverlayCanvas& hud, glm::ivec2 size, const BattingCage& cage, float now, bool hidden) const
{
    if (hidden || size.y <= 0)
        return;
    const float s = float(size.y) / 1080.0f, mid = float(size.x) * 0.5f;
    const Rgba gold{1.0f, 0.78f, 0.30f, 1.0f};
    if (!cage.line().empty() && now - cage.lineTime() < 3.5f && now >= cage.lineTime()) {
        const float a = std::clamp((cage.lineTime() + 3.5f - now) * 2.0f, 0.0f, 1.0f);
        hud.shadowedText(cage.line(), {mid, float(size.y) - 300.0f * s}, 30.0f * s, Rgba::white(a), TextAlign::Center);
    }
    if (!cage.prompt().empty()) {
        const float px = 26.0f * s, w = hud.textWidth(cage.prompt(), px) + 40.0f * s, y = float(size.y) - 160.0f * s;
        hud.rect({mid - w * 0.5f, y - 31.0f * s}, {w, 44.0f * s}, Rgba::black(0.5f));
        hud.shadowedText(cage.prompt(), {mid, y}, px, Rgba::white(), TextAlign::Center);
    }
    if (!cage.inCage())
        return;
    // The board: an old LED scoreboard, red digits.
    const Rgba led{1.0f, 0.25f, 0.15f, 1.0f};
    const float y = 110.0f * s;
    hud.rect({mid - 380.0f * s, y - 44.0f * s}, {760.0f * s, 64.0f * s}, Rgba{0.03f, 0.03f, 0.03f, 0.85f});
    hud.shadowedText(std::to_string(int(cage.speed())) + " MPH", {mid - 360.0f * s, y}, 30.0f * s, led, TextAlign::Left);
    hud.shadowedText("PITCHES " + std::to_string(cage.pitchesLeft()), {mid, y}, 30.0f * s, led, TextAlign::Center);
    hud.shadowedText("HITS " + std::to_string(cage.hits()) + "  LINERS " + std::to_string(cage.lineDrives()), {mid + 360.0f * s, y}, 30.0f * s, led,
                     TextAlign::Right);
    // Where Teo's looking in the zone: a little three-box strike zone at the right.
    const float zx = mid + 470.0f * s, zy = float(size.y) * 0.5f, bw = 60.0f * s, bh = 40.0f * s;
    for (int k = -1; k <= 1; ++k) {
        const float yy = zy - float(k) * bh;
        hud.frame({zx, yy - bh * 0.5f}, {bw, bh}, 2.0f * s, Rgba::white(0.6f));
        if (k == cage.aimNotch())
            hud.rect({zx + 3.0f * s, yy - bh * 0.5f + 3.0f * s}, {bw - 6.0f * s, bh - 6.0f * s}, gold);
    }
}

} // namespace sandbox::activities
