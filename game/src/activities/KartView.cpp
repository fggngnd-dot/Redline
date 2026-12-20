#include "activities/KartView.h"

#include "activities/Raceway.h"

#include <redline/Font.h>
#include <redline/MeshBuilder.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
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
// Kart local frame: +z forward, +y up, +x = up x forward. Front axle z +0.52, rear -0.53 (Karts.h wheelbase 1.05).
constexpr float kFrontZ = 0.52f, kRearZ = -0.53f, kFrontX = 0.55f, kRearX = 0.6f;

// A wheel lying on its side, its axle along x, centred on `c`.
void wheel(MeshBuilder& b, glm::vec3 c, float radius, float width, bool rear)
{
    const glm::mat3 onSide(glm::vec3(0.0f, -1.0f, 0.0f), glm::vec3(1.0f, 0.0f, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f));
    size_t first = b.vertexCount();
    b.cylinder({0.0f, 0.0f, 0.0f}, radius, width, {0.03f, 0.03f, 0.032f}, Material::Plain, 22); // the tyre: worn slick, scrubbed grey
    b.transformFrom(first, onSide, c - glm::vec3(width * 0.5f, 0.0f, 0.0f));
    first = b.vertexCount();
    b.cylinder({0.0f, 0.0f, 0.0f}, radius * 0.62f, width + 0.006f, {0.7f, 0.71f, 0.73f}, Material::Metal, 16); // the rim: cast magnesium
    b.transformFrom(first, onSide, c - glm::vec3(width * 0.5f + 0.003f, 0.0f, 0.0f));
    first = b.vertexCount();
    b.cylinder({0.0f, 0.0f, 0.0f}, radius * 0.2f, width + 0.03f, {0.35f, 0.35f, 0.37f}, Material::Metal, 10); // hub and nut
    b.transformFrom(first, onSide, c - glm::vec3(width * 0.5f + 0.015f, 0.0f, 0.0f));
    (void)rear;
}

// A round steel tube from a to b.
void tube(MeshBuilder& b, glm::vec3 a, glm::vec3 c, float r, glm::vec3 col, Material m = Material::Metal)
{
    const glm::vec3 d = glm::normalize(c - a);
    const glm::vec3 side = std::abs(d.y) < 0.9f ? glm::normalize(glm::cross(glm::vec3(0, 1, 0), d)) : glm::vec3(1, 0, 0);
    const glm::vec3 other = glm::cross(d, side);
    b.loft({{a, r, r, col}, {c, r, r, col}}, side, other, 8, m);
}

std::string clockText(float t)
{
    char buf[32];
    const int m = int(t / 60.0f);
    std::snprintf(buf, sizeof buf, "%d:%05.2f", m, t - 60.0f * float(m));
    return buf;
}
} // namespace

KartView::KartView()
{
    MeshBuilder k;
    const glm::vec3 frame{0.82f, 0.68f, 0.1f};   // powder-coated chromoly, rental yellow
    const glm::vec3 black{0.04f, 0.04f, 0.045f}; // bumpers, floor tray, seat
    const glm::vec3 body{1.0f, 1.0f, 1.0f};      // painted by the instance's colour
    // The frame: two main rails, the front cross-members, the rear axle bearing hangers.
    for (float s : {-1.0f, 1.0f}) {
        tube(k, {s * 0.27f, 0.07f, -0.62f}, {s * 0.27f, 0.07f, 0.25f}, 0.015f, frame);
        tube(k, {s * 0.27f, 0.07f, 0.25f}, {s * 0.16f, 0.08f, 0.62f}, 0.015f, frame);
        tube(k, {s * 0.27f, 0.07f, kFrontZ}, {s * (kFrontX - 0.08f), 0.11f, kFrontZ}, 0.013f, frame); // to the stub axle
        k.box({s * (kFrontX - 0.09f), 0.04f, kFrontZ - 0.02f}, {s * (kFrontX - 0.07f), 0.19f, kFrontZ + 0.02f}, frame, Material::Metal); // kingpin
    }
    tube(k, {-0.27f, 0.07f, -0.62f}, {0.27f, 0.07f, -0.62f}, 0.015f, frame);
    tube(k, {-0.16f, 0.08f, 0.62f}, {0.16f, 0.08f, 0.62f}, 0.015f, frame);
    tube(k, {-0.27f, 0.07f, 0.2f}, {0.27f, 0.07f, 0.2f}, 0.013f, frame);
    tube(k, {-kRearX + 0.1f, 0.14f, kRearZ}, {kRearX - 0.1f, 0.14f, kRearZ}, 0.025f, {0.55f, 0.56f, 0.58f}); // the solid rear axle
    k.box({-0.27f, 0.03f, -0.45f}, {0.27f, 0.045f, 0.5f}, black, Material::Plain);                          // floor tray
    {
        const size_t first = k.vertexCount(); // the rear brake disc, on the axle left of centre
        k.cylinder({0.0f, 0.0f, 0.0f}, 0.09f, 0.008f, {0.6f, 0.6f, 0.62f}, Material::Metal, 18);
        k.transformFrom(first, glm::mat3(glm::vec3(0, -1, 0), glm::vec3(1, 0, 0), glm::vec3(0, 0, 1)), {-0.18f, 0.14f, kRearZ});
    }
    // Bodywork: side pods between the wheels, the nose, a front fairing up to the steering column.
    for (float s : {-1.0f, 1.0f}) {
        k.box({s * 0.3f - (s > 0 ? 0.0f : 0.22f), 0.06f, -0.3f}, {s * 0.3f + (s > 0 ? 0.22f : 0.0f), 0.2f, 0.3f}, body, Material::Paint);
        k.box({s * 0.3f - (s > 0 ? 0.0f : 0.22f), 0.2f, -0.28f}, {s * 0.3f + (s > 0 ? 0.2f : 0.0f), 0.215f, 0.28f}, black, Material::Plain);
    }
    k.loft({{{0.0f, 0.12f, 0.55f}, 0.45f, 0.08f, body}, {{0.0f, 0.11f, 0.78f}, 0.42f, 0.07f, body}, {{0.0f, 0.08f, 0.9f}, 0.36f, 0.05f, body}},
           {1, 0, 0}, {0, 1, 0}, 18, Material::Paint);
    k.loft({{{0.0f, 0.06f, 0.18f}, 0.2f, 0.05f, body}, {{0.0f, 0.2f, 0.42f}, 0.17f, 0.1f, body}, {{0.0f, 0.12f, 0.58f}, 0.16f, 0.07f, body}},
           {1, 0, 0}, {0, 1, 0}, 16, Material::Paint);
    k.box({-0.13f, 0.17f, 0.5f}, {0.13f, 0.3f, 0.52f}, {0.95f, 0.95f, 0.93f}, Material::Plain); // number board
    // Rental bumpers: a wrap-around black plastic rear bumper over the rear wheels' backs, a front bar.
    k.box({-0.74f, 0.05f, -0.86f}, {0.74f, 0.24f, -0.72f}, black, Material::Plain);
    for (float s : {-1.0f, 1.0f})
        k.box({s * 0.66f - 0.06f, 0.05f, -0.86f}, {s * 0.66f + 0.06f, 0.24f, -0.66f}, black, Material::Plain);
    k.box({-0.4f, 0.04f, 0.9f}, {0.4f, 0.12f, 0.96f}, black, Material::Plain);
    // The seat: a moulded shell, laid back.
    k.box({-0.19f, 0.06f, -0.3f}, {0.19f, 0.13f, 0.05f}, black, Material::Plain);
    {
        const size_t first = k.vertexCount();
        k.box({-0.2f, 0.0f, -0.02f}, {0.2f, 0.48f, 0.02f}, black, Material::Plain);
        for (float s : {-1.0f, 1.0f})
            k.box({s * 0.2f - 0.02f, 0.0f, -0.02f}, {s * 0.2f + 0.02f, 0.4f, 0.3f}, black, Material::Plain);
        const float lean = 0.42f; // back rest about 24 degrees off upright
        const glm::mat3 r(glm::vec3(1, 0, 0), glm::vec3(0, std::cos(lean), -std::sin(lean)), glm::vec3(0, std::sin(lean), std::cos(lean)));
        k.transformFrom(first, r, {0.0f, 0.1f, -0.3f});
    }
    // The engine: a pull-start four-stroke on the right of the seat, its chain to the axle sprocket, a silencer.
    k.box({0.3f, 0.1f, -0.52f}, {0.52f, 0.4f, -0.2f}, {0.45f, 0.46f, 0.48f}, Material::Metal);
    k.box({0.31f, 0.4f, -0.5f}, {0.51f, 0.48f, -0.22f}, {0.75f, 0.12f, 0.1f}, Material::Plain); // shroud
    k.cylinder({0.41f, 0.48f, -0.36f}, 0.07f, 0.05f, {0.08f, 0.08f, 0.08f}, Material::Plain, 14);  // air box
    tube(k, {0.54f, 0.25f, -0.36f}, {0.58f, 0.25f, -0.62f}, 0.04f, {0.75f, 0.75f, 0.77f});         // silencer
    k.box({0.29f, 0.12f, -0.56f}, {0.31f, 0.2f, -0.5f}, {0.2f, 0.2f, 0.2f}, Material::Metal);       // chain guard
    // Steering: the column up from the floor, a three-spoke wheel at the driver's chest.
    tube(k, {0.0f, 0.08f, 0.45f}, {0.0f, 0.46f, 0.28f}, 0.012f, {0.6f, 0.6f, 0.62f});
    {
        const glm::vec3 c{0.0f, 0.47f, 0.27f}, n = glm::normalize(glm::vec3(0.0f, 0.45f, -1.0f));
        const glm::vec3 ax{1, 0, 0}, ay = glm::cross(n, ax);
        for (int i = 0; i < 16; ++i) {
            const float a0 = float(i) / 16.0f * 6.2832f, a1 = float(i + 1) / 16.0f * 6.2832f;
            tube(k, c + (ax * std::cos(a0) + ay * std::sin(a0)) * 0.15f, c + (ax * std::cos(a1) + ay * std::sin(a1)) * 0.15f, 0.014f,
                 {0.06f, 0.06f, 0.06f}, Material::Plain);
        }
        for (float a : {0.0f, 3.1416f, 4.712f})
            tube(k, c, c + (ax * std::cos(a) + ay * std::sin(a)) * 0.15f, 0.01f, {0.6f, 0.6f, 0.62f});
    }
    // Pedals: gas on the right, brake on the left.
    for (float s : {-1.0f, 1.0f})
        k.box({s * 0.1f - 0.03f, 0.06f, 0.6f}, {s * 0.1f + 0.03f, 0.18f, 0.62f}, {0.6f, 0.6f, 0.62f}, Material::Metal);
    // The rear wheels: wider, on the solid axle.
    for (float s : {-1.0f, 1.0f})
        wheel(k, {s * kRearX, 0.14f, kRearZ}, 0.14f, 0.2f, true);
    m_kart = std::make_unique<redline::Mesh>(k.data());

    MeshBuilder fw;
    wheel(fw, {0.0f, 0.0f, 0.0f}, 0.13f, 0.13f, false);
    m_frontWheel = std::make_unique<redline::Mesh>(fw.data());

    // A regular at the wheel: overalls, gloves, an open-face rental helmet (painted the kart's colour) and visor.
    MeshBuilder d;
    const glm::vec3 suit{0.13f, 0.14f, 0.17f}, glove{0.05f, 0.05f, 0.05f};
    d.loft({{{0.0f, 0.2f, -0.12f}, 0.17f, 0.12f, suit}, {{0.0f, 0.45f, -0.2f}, 0.18f, 0.11f, suit}, {{0.0f, 0.68f, -0.27f}, 0.2f, 0.1f, suit},
            {{0.0f, 0.76f, -0.29f}, 0.08f, 0.06f, suit}},
           {1, 0, 0}, {0, 0, 1}, 14, Material::Plain);
    d.ellipsoid({0.0f, 0.92f, -0.29f}, {0.14f, 0.15f, 0.16f}, {1.0f, 1.0f, 1.0f}, Material::Paint, 16, 12);
    d.box({-0.1f, 0.86f, -0.16f}, {0.1f, 0.95f, -0.14f}, {0.02f, 0.02f, 0.03f}, Material::Plain); // visor
    for (float s : {-1.0f, 1.0f}) {
        tube(d, {s * 0.18f, 0.66f, -0.26f}, {s * 0.2f, 0.5f, -0.02f}, 0.045f, suit, Material::Plain);  // upper arm
        tube(d, {s * 0.2f, 0.5f, -0.02f}, {s * 0.14f, 0.5f, 0.24f}, 0.04f, suit, Material::Plain);     // forearm
        d.ellipsoid({s * 0.14f, 0.5f, 0.27f}, {0.035f, 0.045f, 0.04f}, glove, Material::Plain, 8, 6); // glove on the rim
        tube(d, {s * 0.1f, 0.18f, -0.08f}, {s * 0.12f, 0.27f, 0.25f}, 0.06f, suit, Material::Plain);   // thigh up to the knee
        tube(d, {s * 0.12f, 0.27f, 0.25f}, {s * 0.1f, 0.14f, 0.58f}, 0.05f, suit, Material::Plain);    // shin down to the pedal
    }
    m_driver = std::make_unique<redline::Mesh>(d.data());

    MeshBuilder on, off;
    on.cylinder({0.0f, 0.0f, 0.0f}, 0.1f, 0.03f, {1.0f, 0.06f, 0.04f}, Material::Emissive, 16);
    off.cylinder({0.0f, 0.0f, 0.0f}, 0.1f, 0.03f, {0.12f, 0.02f, 0.02f}, Material::Plain, 16);
    for (MeshBuilder* m : {&on, &off}) // face the lamps toward the grid: the disc's axis along z
        m->transformFrom(0, glm::mat3(glm::vec3(1, 0, 0), glm::vec3(0, 0, 1), glm::vec3(0, -1, 0)), {0.0f, 0.0f, 0.0f});
    m_lampOn = std::make_unique<redline::Mesh>(on.data());
    m_lampOff = std::make_unique<redline::Mesh>(off.data());
}

KartView::~KartView() = default;

void KartView::draw(const Raceway& rw, std::vector<redline::MeshInstance>& out) const
{
    if (!rw.hasTrack())
        return;
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    static const glm::vec3 colours[Raceway::kKarts] = {{0.75f, 0.06f, 0.05f}, {0.05f, 0.25f, 0.7f}, {0.9f, 0.55f, 0.05f},
                                                      {0.08f, 0.5f, 0.2f},  {0.55f, 0.1f, 0.6f}, {0.85f, 0.85f, 0.85f}};
    auto put = [&](glm::vec3 at, glm::vec3 fwd, glm::vec3 colour, float steerAngle, bool driver) {
        fwd = glm::normalize(glm::vec3(fwd.x, 0.0f, fwd.z));
        const glm::mat3 rot(glm::cross(up, fwd), up, fwd);
        redline::MeshInstance m;
        m.mesh = m_kart.get();
        m.rotation = rot;
        m.position = at;
        m.params = glm::vec4(colour, 0.0f);
        out.push_back(m);
        for (float s : {-1.0f, 1.0f}) {
            redline::MeshInstance w;
            w.mesh = m_frontWheel.get();
            const float c = std::cos(steerAngle), sn = std::sin(steerAngle);
            const glm::vec3 wf = rot * glm::vec3(sn, 0.0f, c); // + steer: to the left (+x is up x forward = left-hand side)
            w.rotation = glm::mat3(glm::cross(up, wf), up, wf);
            w.position = at + rot * glm::vec3(s * kFrontX, 0.13f, kFrontZ);
            out.push_back(w);
        }
        if (driver) {
            redline::MeshInstance d;
            d.mesh = m_driver.get();
            d.rotation = rot;
            d.position = at;
            d.params = glm::vec4(colour * 0.9f + 0.1f, 0.0f);
            out.push_back(d);
        }
    };
    const KartRace* race = rw.race();
    if (!race) {
        int k = 0;
        for (const auto& [at, fwd] : rw.pitKarts())
            put(at, fwd, colours[(k++ + 1) % Raceway::kKarts], 0.0f, false);
    } else {
        for (int k = 0; k < Raceway::kKarts; ++k) {
            const Kart& kart = race->karts()[size_t(k)];
            // Teo is the player's own body (seated by Raceway); the regulars get a driver here.
            put(rw.toWorld(kart.pos, 0.0f), rw.worldDir(kart.forward()), colours[k], kart.steerAngle * rw.handed(), k != Raceway::kTeo);
        }
    }
    // The start lights: five on the gantry, facing the grid.
    const KartTrack& t = kartTrack();
    const glm::vec2 c = t.at(0.0f), e = glm::normalize(t.at(0.5f) - t.at(-0.5f)), l(-e.y, e.x);
    const glm::vec3 face = -rw.worldDir(e);
    for (int i = 0; i < 5; ++i) {
        redline::MeshInstance lamp;
        lamp.mesh = (i < rw.lightsOn()) ? m_lampOn.get() : m_lampOff.get();
        lamp.rotation = glm::mat3(glm::cross(up, face), up, face);
        lamp.position = rw.toWorld(c + l * (0.6f - 0.3f * float(i)), 3.3f - 0.33f) + face * 0.17f;
        out.push_back(lamp);
    }
}

bool KartView::camera(const Raceway& rw, float dt, glm::vec3& position, glm::vec3& lookAt, float& fovY)
{
    const KartRace* race = rw.race();
    if (!race) {
        m_camInit = false;
        return false;
    }
    const Kart& k = race->karts()[Raceway::kTeo];
    const glm::vec3 at = rw.toWorld(k.pos, 0.0f), fwd = glm::normalize(rw.worldDir(k.forward()));
    // Low and close behind, like a kart cam on a pole: it trails the heading, so a slide shows.
    const glm::vec3 wantAt = at - fwd * 2.5f + glm::vec3(0.0f, 1.55f, 0.0f); // high enough to see over a kart right behind
    const glm::vec3 wantLook = at + fwd * 4.0f + glm::vec3(0.0f, 0.35f, 0.0f);
    if (!m_camInit || dt <= 0.0f) {
        m_camAt = wantAt;
        m_camLook = wantLook;
        m_camInit = true;
    } else {
        const float a = 1.0f - std::exp(-dt * 6.0f), b = 1.0f - std::exp(-dt * 10.0f);
        m_camAt += (wantAt - m_camAt) * a;
        m_camLook += (wantLook - m_camLook) * b;
    }
    position = m_camAt;
    lookAt = m_camLook;
    fovY = 62.0f + std::clamp(k.speed, 0.0f, 14.0f) * 0.5f;
    return true;
}

void KartView::drawHud(redline::OverlayCanvas& hud, glm::ivec2 size, const Raceway& rw, float now, bool hidden) const
{
    if (hidden || size.y <= 0)
        return;
    const float s = float(size.y) / 1080.0f, mid = float(size.x) * 0.5f;
    const Rgba yellow{0.96f, 0.76f, 0.05f, 1.0f};
    if (!rw.line().empty() && now - rw.lineTime() < 4.0f && now >= rw.lineTime()) {
        const float a = std::clamp((rw.lineTime() + 4.0f - now) * 2.0f, 0.0f, 1.0f);
        hud.shadowedText(rw.line(), {mid, float(size.y) - 300.0f * s}, 30.0f * s, Rgba::white(a), TextAlign::Center);
    }
    if (!rw.prompt().empty()) {
        const float px = 26.0f * s, w = hud.textWidth(rw.prompt(), px) + 40.0f * s, y = float(size.y) - 160.0f * s;
        hud.rect({mid - w * 0.5f, y - 31.0f * s}, {w, 44.0f * s}, Rgba::black(0.5f));
        hud.shadowedText(rw.prompt(), {mid, y}, px, Rgba::white(), TextAlign::Center);
    }
    const KartRace* race = rw.race();
    if (!race)
        return;
    const Kart& k = race->karts()[Raceway::kTeo];
    // The strip across the top: place, lap, race clock, last and best laps.
    const float y = 110.0f * s;
    hud.rect({mid - 460.0f * s, y - 44.0f * s}, {920.0f * s, 64.0f * s}, Rgba{0.03f, 0.03f, 0.03f, 0.85f});
    hud.rect({mid - 460.0f * s, y + 20.0f * s}, {920.0f * s, 4.0f * s}, yellow);
    hud.shadowedText("P" + std::to_string(rw.position()) + "/" + std::to_string(Raceway::kKarts), {mid - 440.0f * s, y}, 34.0f * s, yellow,
                     TextAlign::Left);
    hud.shadowedText("LAP " + std::to_string(rw.lap()) + "/" + std::to_string(Raceway::kLaps), {mid - 250.0f * s, y}, 30.0f * s, Rgba::white(),
                     TextAlign::Left);
    hud.shadowedText(clockText(rw.lightsOut() ? rw.raceTime() : 0.0f), {mid, y}, 30.0f * s, Rgba::white(), TextAlign::Center);
    hud.shadowedText("LAST " + (k.lastLap > 0.0f ? clockText(k.lastLap) : std::string("-")), {mid + 200.0f * s, y}, 24.0f * s, Rgba::white(0.85f),
                     TextAlign::Left);
    hud.shadowedText("BEST " + (rw.bestLap() > 0.0f ? clockText(rw.bestLap()) : std::string("-")), {mid + 440.0f * s, y}, 24.0f * s, yellow,
                     TextAlign::Right);
    if (rw.penalty() > 0.0f)
        hud.shadowedText("+" + std::to_string(int(rw.penalty())) + " S JUMP START", {mid, y + 52.0f * s}, 22.0f * s, Rgba{1.0f, 0.3f, 0.2f, 1.0f},
                         TextAlign::Center);
    // The start lights, big, while they count: five red, then out.
    if (rw.phase() == Raceway::Phase::Grid) {
        const float ly = float(size.y) * 0.32f;
        hud.rect({mid - 210.0f * s, ly - 50.0f * s}, {420.0f * s, 100.0f * s}, Rgba{0.02f, 0.02f, 0.02f, 0.85f});
        for (int i = 0; i < 5; ++i) {
            const Rgba c = i < rw.lightsOn() ? Rgba{1.0f, 0.08f, 0.05f, 1.0f} : Rgba{0.18f, 0.03f, 0.03f, 1.0f};
            hud.rect({mid - 190.0f * s + float(i) * 80.0f * s, ly - 30.0f * s}, {60.0f * s, 60.0f * s}, c);
        }
    }
    if (rw.flagOut() && rw.phase() == Raceway::Phase::Racing)
        hud.shadowedText("CHEQUERED FLAG - LAST TIME ROUND", {mid, y + 52.0f * s}, 24.0f * s, Rgba::white(), TextAlign::Center);
    // The results board.
    if (rw.phase() == Raceway::Phase::Results) {
        const float bx = mid - 260.0f * s, by = float(size.y) * 0.3f, row = 44.0f * s;
        hud.rect({bx, by - 60.0f * s}, {520.0f * s, row * float(Raceway::kKarts) + 90.0f * s}, Rgba{0.02f, 0.02f, 0.02f, 0.88f});
        hud.shadowedText("RESULTS", {mid, by - 20.0f * s}, 30.0f * s, yellow, TextAlign::Center);
        std::vector<int> order = rw.results();
        for (int idx : race->order())
            if (std::find(order.begin(), order.end(), idx) == order.end())
                order.push_back(idx);
        for (size_t i = 0; i < order.size(); ++i) {
            const int kart = order[i];
            const float ry = by + 30.0f * s + float(i) * row;
            const Rgba c = kart == Raceway::kTeo ? yellow : Rgba::white();
            hud.shadowedText(std::to_string(i + 1) + ".  " + rw.name(kart), {bx + 24.0f * s, ry}, 26.0f * s, c, TextAlign::Left);
            const std::string tm = rw.finished(kart) ? clockText(rw.finishTime(kart)) : std::string("on track");
            hud.shadowedText(tm, {bx + 496.0f * s, ry}, 26.0f * s, c, TextAlign::Right);
        }
        hud.shadowedText("Track record " + clockText(Raceway::kRecord) + " (Dee M.)", {mid, by + 40.0f * s + row * float(Raceway::kKarts)}, 20.0f * s,
                         Rgba::white(0.7f), TextAlign::Center);
    }
}

} // namespace sandbox::activities
