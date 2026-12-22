#include "body/BodyView.h"

#include "GroundMeshes.h"
#include "Signs.h"
#include "Simulation.h"
#include "body/Body.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <glm/glm.hpp>
#include <redline/MeshBuilder.h>
#include <redline/Textures.h>
#include <redline/Window.h>

namespace sandbox::body {

using redline::Material;
using redline::MeshBuilder;
using redline::Rgba;
using redline::TextAlign;

namespace {

constexpr float kPi = 3.14159265f;

glm::mat3 yawMatrix(float yaw)
{
    const float c = std::cos(yaw), s = std::sin(yaw);
    return {glm::vec3(c, 0, -s), glm::vec3(0, 1, 0), glm::vec3(s, 0, c)};
}

glm::vec3 rgb(uint32_t hex)
{
    auto ch = [&](int shift) {
        const float c = float((hex >> shift) & 0xFF) / 255.0f;
        return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); // vertex colours are linear-ish
    };
    return {ch(16), ch(8), ch(0)};
}

// A double-sided quad (both windings).
void twoSided(MeshBuilder& mb, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec3 col, Material m)
{
    mb.quad(a, b, c, d, col, m);
    mb.quad(d, c, b, a, col * 0.8f, m);
}

struct FrontStyle {
    glm::vec3 frame, awning, awningStripe;
};
FrontStyle styleFor(VendorId id)
{
    switch (id) {
    case VendorId::DryHeave: return {rgb(0x1E3A2A), rgb(0x7A1C14), rgb(0xE8D8A0)};
    case VendorId::IronLung: return {rgb(0x1A1A1A), rgb(0x2A2A2A), rgb(0xC62828)};
    case VendorId::InkClippers: return {rgb(0x2B2118), rgb(0x8E1B1B), rgb(0xF2F2F2)};
    case VendorId::SecondWind: return {rgb(0xDDE6E3), rgb(0x1D6FA3), rgb(0xFFFFFF)};
    case VendorId::CatCafe: return {rgb(0x6B4C8A), rgb(0xF4B6C2), rgb(0xFFFFFF)};
    case VendorId::SkinDeep: return {rgb(0x161616), rgb(0x161616), rgb(0xB3121B)};
    case VendorId::LuckyNeedle: return {rgb(0x0E3B3A), rgb(0x0E3B3A), rgb(0xE9C46A)};
    case VendorId::JewelersThrow: return {rgb(0x0B0B0B), rgb(0x0B0B0B), rgb(0xD4AF37)};
    case VendorId::HairForceOne: return {rgb(0x0D1B3E), rgb(0xC1121F), rgb(0xF5F5F5)};
    case VendorId::FadeRunner: return {rgb(0x0A0A12), rgb(0x1B1B2F), rgb(0xFF2BD6)};
    default: return {rgb(0x333333), rgb(0x555555), rgb(0xAAAAAA)};
    }
}

// A shopfront set into a building's wall. Local space: x along the wall,
// +z out to the street, y up, origin at the foot of the wall.
void buildStorefront(MeshBuilder& mb, const Vendor& v)
{
    const float W = v.width, hw = W * 0.5f;
    const FrontStyle st = styleFor(v.id);
    // Frame panel over the old wall, a stone sill, pilasters either side.
    mb.box({-hw, 0.0f, 0.0f}, {hw, 3.75f, 0.16f}, st.frame, Material::Plain);
    mb.box({-hw - 0.12f, 0.0f, 0.0f}, {-hw + 0.18f, 3.9f, 0.26f}, st.frame * 0.75f, Material::Plain);
    mb.box({hw - 0.18f, 0.0f, 0.0f}, {hw + 0.12f, 3.9f, 0.26f}, st.frame * 0.75f, Material::Plain);
    mb.box({-hw, 0.0f, 0.0f}, {hw, 0.55f, 0.24f}, glm::vec3(0.55f, 0.53f, 0.5f), Material::Concrete);
    // The big window (dark, reflective glass) with mullions.
    const float wx0 = -hw + 1.75f, wx1 = hw - 0.35f;
    mb.quad({wx0, 0.6f, 0.17f}, {wx1, 0.6f, 0.17f}, {wx1, 2.75f, 0.17f}, {wx0, 2.75f, 0.17f}, glm::vec3(0.55f), Material::CarGlass);
    for (float x = wx0; x <= wx1 + 0.01f; x += (wx1 - wx0) / 2.0f)
        mb.box({x - 0.04f, 0.55f, 0.15f}, {x + 0.04f, 2.8f, 0.22f}, st.frame * 0.6f, Material::Plain);
    mb.box({wx0 - 0.04f, 2.75f, 0.15f}, {wx1 + 0.04f, 2.82f, 0.22f}, st.frame * 0.6f, Material::Plain);
    // The door: glass in a dark frame, a push bar, a step.
    const float dx0 = -hw + 0.3f, dx1 = -hw + 1.45f;
    mb.box({dx0 - 0.06f, 0.0f, 0.12f}, {dx1 + 0.06f, 2.48f, 0.2f}, st.frame * 0.45f, Material::Plain);
    mb.quad({dx0 + 0.08f, 0.12f, 0.205f}, {dx1 - 0.08f, 0.12f, 0.205f}, {dx1 - 0.08f, 2.32f, 0.205f}, {dx0 + 0.08f, 2.32f, 0.205f},
            glm::vec3(0.5f), Material::CarGlass);
    mb.box({dx0 + 0.15f, 1.0f, 0.21f}, {dx1 - 0.15f, 1.05f, 0.27f}, glm::vec3(0.8f), Material::Metal);
    mb.box({dx0 - 0.1f, 0.0f, 0.2f}, {dx1 + 0.1f, 0.12f, 0.55f}, glm::vec3(0.5f, 0.49f, 0.47f), Material::Concrete);
    // The sign band, lit at night.
    if (const SignRef* sign = signNamed(v.sign))
        wallSign(mb, {0.0f, 3.25f, 0.17f}, {0.0f, 0.0f, 1.0f}, 0.62f, *sign, W - 0.5f);
    // Two little lamps over the sign.
    for (float x : {-hw * 0.6f, hw * 0.6f}) {
        mb.box({x - 0.03f, 3.62f, 0.16f}, {x + 0.03f, 3.66f, 0.45f}, glm::vec3(0.1f), Material::Metal);
        mb.ellipsoid({x, 3.6f, 0.47f}, {0.09f, 0.05f, 0.09f}, glm::vec3(1.0f, 0.86f, 0.6f), Material::Emissive, 10, 6);
    }
    // A striped awning over the window, sloping out.
    const int stripes = std::max(4, int(W / 0.45f));
    for (int i = 0; i < stripes; ++i) {
        const float x0 = -hw + 0.05f + (W - 0.1f) * float(i) / float(stripes);
        const float x1 = -hw + 0.05f + (W - 0.1f) * float(i + 1) / float(stripes);
        const glm::vec3 c = (i % 2) ? st.awningStripe : st.awning;
        twoSided(mb, {x1, 2.92f, 0.18f}, {x0, 2.92f, 0.18f}, {x0, 2.5f, 1.35f}, {x1, 2.5f, 1.35f}, c, Material::Plain);
        twoSided(mb, {x1, 2.5f, 1.35f}, {x0, 2.5f, 1.35f}, {x0, 2.3f, 1.37f}, {x1, 2.3f, 1.37f}, c * 0.9f, Material::Plain);
    }
    for (float x : {-hw + 0.05f, hw - 0.05f})
        twoSided(mb, {x, 2.92f, 0.18f}, {x, 2.5f, 1.35f}, {x, 2.3f, 1.37f}, {x, 2.3f, 0.18f}, st.awning * 0.8f, Material::Plain);
    // A barbershop's pole brackets (the pole itself turns: drawn on its own).
    if (v.id == VendorId::InkClippers || v.id == VendorId::HairForceOne || v.id == VendorId::FadeRunner)
        for (float y : {1.44f, 2.3f})
            mb.box({-hw + 1.6f, y, 0.16f}, {-hw + 1.64f, y + 0.03f, 0.3f}, glm::vec3(0.85f), Material::Metal);
    // Details: a menu board / A-frame by the door, a planter.
    mb.box({hw - 1.2f, 0.0f, 0.75f}, {hw - 0.6f, 0.95f, 0.85f}, glm::vec3(0.12f), Material::Plain);
    mb.box({hw - 1.15f, 0.25f, 0.851f}, {hw - 0.65f, 0.9f, 0.86f}, glm::vec3(0.85f, 0.83f, 0.78f), Material::Plain);
    mb.box({-hw + 1.65f, 0.0f, 0.3f}, {-hw + 2.25f, 0.5f, 0.8f}, glm::vec3(0.32f, 0.2f, 0.12f), Material::Plain);
    mb.ellipsoid({-hw + 1.95f, 0.75f, 0.55f}, {0.38f, 0.38f, 0.32f}, glm::vec3(0.14f, 0.32f, 0.1f), Material::Foliage, 10, 8);
}

// A barber's pole: red, white and blue stripes spiralling round a glass
// cylinder that turns (drawn on its own and spun about its axis), chrome caps,
// a lit globe on top, on a bracket off the wall. Local: axis up y from the
// bottom cap; the bracket reaches back toward -z.
void buildBarberPole(MeshBuilder& mb)
{
    const glm::vec3 red = rgb(0xC1121F) * 1.6f, white(1.6f), blue = rgb(0x1D3FA3) * 1.6f, chrome(0.9f);
    const int around = 20, rows = 30;
    const float r = 0.07f, h = 0.62f, turns = 2.5f;
    for (int j = 0; j < rows; ++j)
        for (int i = 0; i < around; ++i) {
            const float a0 = 2.0f * kPi * float(i) / float(around), a1 = 2.0f * kPi * float(i + 1) / float(around);
            const float y0 = h * float(j) / float(rows), y1 = h * float(j + 1) / float(rows);
            // Which stripe this cell is in: the spiral's phase at its middle (three stripes a turn).
            const float phase = (0.5f * (a0 + a1)) / (2.0f * kPi) + turns * (0.5f * (y0 + y1)) / h;
            const int stripe = int(std::floor(phase * 4.0f)) & 3;
            const glm::vec3 c = stripe == 0 ? red : stripe == 2 ? blue : white;
            const glm::vec3 p00(std::cos(a0) * r, y0, std::sin(a0) * r), p10(std::cos(a1) * r, y0, std::sin(a1) * r);
            const glm::vec3 p01(std::cos(a0) * r, y1, std::sin(a0) * r), p11(std::cos(a1) * r, y1, std::sin(a1) * r);
            twoSided(mb, p00, p10, p11, p01, c, Material::Emissive);
        }
    mb.cylinder({0.0f, -0.06f, 0.0f}, r + 0.012f, 0.06f, chrome, Material::Metal, 20);
    mb.cylinder({0.0f, h, 0.0f}, r + 0.012f, 0.05f, chrome, Material::Metal, 20);
    mb.ellipsoid({0.0f, h + 0.11f, 0.0f}, {0.075f, 0.075f, 0.075f}, glm::vec3(1.4f, 1.35f, 1.25f), Material::Emissive, 14, 10);
    mb.ellipsoid({0.0f, -0.1f, 0.0f}, {0.03f, 0.04f, 0.03f}, chrome, Material::Metal, 10, 8);
}

// A steel side door with a bare red bulb and a hand-painted sign.
void buildDoorway(MeshBuilder& mb, const Vendor& v)
{
    mb.box({-0.75f, 0.0f, 0.0f}, {0.75f, 2.45f, 0.12f}, glm::vec3(0.12f, 0.12f, 0.13f), Material::Plain);
    mb.box({-0.55f, 0.02f, 0.12f}, {0.55f, 2.25f, 0.17f}, glm::vec3(0.32f, 0.33f, 0.34f), Material::Metal);
    mb.box({0.35f, 1.0f, 0.17f}, {0.45f, 1.12f, 0.22f}, glm::vec3(0.6f), Material::Metal);
    mb.box({-0.2f, 1.6f, 0.171f}, {0.2f, 1.68f, 0.18f}, glm::vec3(0.05f), Material::Plain); // peephole slot
    mb.box({-0.06f, 2.48f, 0.0f}, {0.06f, 2.56f, 0.24f}, glm::vec3(0.1f), Material::Metal);
    mb.ellipsoid({0.0f, 2.46f, 0.26f}, {0.07f, 0.09f, 0.07f}, glm::vec3(1.0f, 0.08f, 0.05f), Material::Emissive, 10, 8);
    if (const SignRef* sign = signNamed(v.sign))
        wallSign(mb, {0.0f, 2.85f, 0.02f}, {0.0f, 0.0f, 1.0f}, 0.24f, *sign, 1.8f);
    // A dumpster and a couple of crates.
    mb.box({1.0f, 0.0f, 0.1f}, {2.7f, 1.25f, 1.15f}, glm::vec3(0.12f, 0.28f, 0.16f), Material::Metal);
    mb.box({0.95f, 1.25f, 0.05f}, {2.75f, 1.32f, 1.2f}, glm::vec3(0.08f, 0.08f, 0.08f), Material::Plain);
    mb.box({-1.6f, 0.0f, 0.15f}, {-1.0f, 0.45f, 0.65f}, glm::vec3(0.45f, 0.33f, 0.2f), Material::Plain);
    mb.box({-1.55f, 0.45f, 0.2f}, {-1.1f, 0.85f, 0.6f}, glm::vec3(0.5f, 0.38f, 0.24f), Material::Plain);
}

// A hot-dog cart with a striped umbrella. Local: x along the kerb, +z to the street.
void buildCart(MeshBuilder& mb, const Vendor& v)
{
    const glm::vec3 steel(0.78f, 0.79f, 0.8f), red = rgb(0xB3121B), yellow = rgb(0xF6C21A);
    mb.box({-1.0f, 0.32f, -0.45f}, {1.0f, 1.0f, 0.45f}, steel, Material::Metal);
    mb.box({-1.05f, 1.0f, -0.5f}, {1.05f, 1.04f, 0.5f}, steel * 0.9f, Material::Metal);
    mb.box({-0.95f, 0.34f, 0.451f}, {0.95f, 0.96f, 0.46f}, yellow, Material::Plain);
    if (const SignRef* sign = signNamed(v.sign))
        wallSign(mb, {0.0f, 0.66f, 0.462f}, {0.0f, 0.0f, 1.0f}, 0.34f, *sign, 1.75f);
    // The steam table: lids, a row of buns, mustard and ketchup.
    for (int i = 0; i < 3; ++i) {
        const float x = -0.7f + float(i) * 0.45f;
        mb.box({x - 0.18f, 1.04f, -0.25f}, {x + 0.18f, 1.12f, 0.15f}, steel * 1.05f, Material::Metal);
    }
    for (int i = 0; i < 4; ++i)
        mb.ellipsoid({0.45f + float(i) * 0.13f, 1.1f, -0.1f}, {0.055f, 0.035f, 0.11f}, glm::vec3(0.85f, 0.6f, 0.3f), Material::Plain, 8, 6);
    mb.cylinder({0.88f, 1.04f, 0.25f}, 0.03f, 0.18f, yellow, Material::Plain, 10);
    mb.cylinder({0.8f, 1.04f, 0.25f}, 0.03f, 0.18f, red, Material::Plain, 10);
    // Wheels and a handle.
    for (float x : {-0.75f, 0.75f})
        for (float z : {-0.47f, 0.47f})
            mb.ellipsoid({x, 0.24f, z}, {0.22f, 0.22f, 0.05f}, glm::vec3(0.08f), Material::Plain, 14, 8);
    mb.box({-1.35f, 0.85f, -0.3f}, {-1.0f, 0.89f, -0.26f}, steel, Material::Metal);
    mb.box({-1.35f, 0.85f, 0.26f}, {-1.0f, 0.89f, 0.3f}, steel, Material::Metal);
    mb.box({-1.37f, 0.85f, -0.3f}, {-1.33f, 0.89f, 0.3f}, steel, Material::Metal);
    // The umbrella.
    mb.cylinder({0.0f, 1.04f, 0.0f}, 0.025f, 1.45f, glm::vec3(0.85f), Material::Metal, 8);
    const int segs = 12;
    const glm::vec3 top(0.0f, 2.62f, 0.0f);
    for (int i = 0; i < segs; ++i) {
        const float a0 = 2.0f * kPi * float(i) / float(segs), a1 = 2.0f * kPi * float(i + 1) / float(segs);
        const glm::vec3 p0(std::cos(a0) * 1.25f, 2.2f, std::sin(a0) * 1.25f), p1(std::cos(a1) * 1.25f, 2.2f, std::sin(a1) * 1.25f);
        const glm::vec3 c = (i % 2) ? red : yellow;
        mb.triangle(top, p1, p0, c, Material::Plain);
        mb.triangle(top, p0, p1, c * 0.7f, Material::Plain);
    }
}

std::string money(int dollars)
{
    std::string d = std::to_string(std::abs(dollars));
    for (int i = int(d.size()) - 3; i > 0; i -= 3)
        d.insert(size_t(i), ",");
    return (dollars < 0 ? "-$" : "$") + d;
}

Rgba severityColour(int s)
{
    switch (s) {
    case 0: return {0.6f, 0.95f, 0.7f, 1.0f};
    case 1: return {1.0f, 0.92f, 0.6f, 1.0f};
    case 2: return {1.0f, 0.62f, 0.3f, 1.0f};
    default: return {1.0f, 0.33f, 0.3f, 1.0f};
    }
}

} // namespace

BodyView::BodyView() = default;
BodyView::~BodyView() = default;

void BodyView::loadHud()
{
    // The same font, baked the same way, as the other HUDs: the overlay's one image works for all.
    m_hudReady = m_hud.loadFont(redline::assetPath("fonts/bebasneue/BebasNeue-Regular.ttf"));
}

PocketInput BodyView::readInput(redline::Window& window, bool onFoot, bool shopOpen) const
{
    PocketInput in;
    in.togglePanel = window.wasKeyPressed(redline::Key::I);
    in.use = onFoot && window.wasKeyPressed(redline::Key::U);
    if (m_panel && !shopOpen)
        in.browse = int(window.wasKeyPressed(redline::Key::M)) - int(window.wasKeyPressed(redline::Key::N));
    return in;
}

void BodyView::toast(const std::string& s, float time)
{
    if (s.empty())
        return;
    m_toasts.push_back({s, time});
    if (m_toasts.size() > 4)
        m_toasts.erase(m_toasts.begin());
}

void BodyView::update(Simulation& sim, const PocketInput& in, float dt)
{
    m_time += dt;
    Body& body = sim.body();
    if (in.togglePanel)
        m_panel = !m_panel;
    const std::vector<ItemId> pocket = body.pocketItems();
    if (!pocket.empty())
        m_pocketSel = (m_pocketSel + in.browse + int(pocket.size())) % int(pocket.size());
    else
        m_pocketSel = 0;
    if (in.use) {
        if (pocket.empty())
            toast("Your pockets are empty. (Shops sell smokes, bandages, medicine...)", m_time);
        else
            toast(body.usePocket(pocket[size_t(std::min(m_pocketSel, int(pocket.size()) - 1))]), m_time);
    }
    for (const std::string& m : body.takeMessages())
        toast(m, m_time);
    // Time jumped (sleep, a workout, rehab): fade back in.
    if (m_lastClock >= 0.0 && body.clock() - m_lastClock > 0.4)
        m_fade = 1.0f;
    m_lastClock = body.clock();
    m_fade = std::max(0.0f, m_fade - dt / 1.8f);
}

redline::ScreenEffects BodyView::screenEffects(const Simulation& sim, float dt)
{
    redline::ScreenEffects target;
    const Effects e = sim.bodyEnabled ? sim.body().effects() : Effects{};
    target.blur = e.blur;
    target.doubleVision = e.doubleVision;
    target.wobble = e.wobble;
    target.vignette = e.vignette;
    target.desaturate = e.desaturate;
    target.hueShift = e.hueShift;
    target.pulse = e.pulse;
    target.blackout = e.blackout;
    target.tint = e.tint;
    target.tintAmount = e.tintAmount;
    // Badly hurt: the colour drains, the edges close in, the heart pounds.
    const float hurt = std::clamp((35.0f - sim.health()) / 35.0f, 0.0f, 1.0f);
    target.desaturate = std::max(target.desaturate, 0.7f * hurt);
    target.vignette = std::max(target.vignette, 0.5f * hurt);
    target.pulse = std::max(target.pulse, 0.6f * hurt);
    if (sim.wasted())
        target.desaturate = 0.85f;
    target.blackout = std::max(target.blackout, m_fade);
    // Ease toward it (a few tenths of a second), except the fade, which is immediate.
    const float k = 1.0f - std::exp(-dt * 3.0f);
    auto ease = [k](float& a, float b) { a += (b - a) * k; };
    ease(m_fx.blur, target.blur);
    ease(m_fx.doubleVision, target.doubleVision);
    ease(m_fx.wobble, target.wobble);
    ease(m_fx.vignette, target.vignette);
    ease(m_fx.desaturate, target.desaturate);
    ease(m_fx.hueShift, target.hueShift);
    ease(m_fx.pulse, target.pulse);
    ease(m_fx.tintAmount, target.tintAmount);
    m_fx.tint += (target.tint - m_fx.tint) * k;
    m_fx.blackout = std::max(target.blackout, m_fx.blackout - dt * 1.5f);
    m_fx.time = m_time;
    redline::ScreenEffects out = m_fx;
    auto tiny = [](float& v) {
        if (std::abs(v) < 0.004f)
            v = 0.0f;
    };
    tiny(out.blur), tiny(out.doubleVision), tiny(out.wobble), tiny(out.vignette), tiny(out.desaturate);
    tiny(out.hueShift), tiny(out.pulse), tiny(out.blackout), tiny(out.tintAmount);
    return out;
}

glm::vec2 BodyView::aimSway(const Simulation& sim, bool aiming, float dt)
{
    (void)dt;
    glm::vec2 now(0.0f);
    if (aiming && sim.bodyEnabled) {
        const Effects e = sim.body().effects();
        const float t = m_time;
        // Slow drift (focus, drink) and a fast tremor (withdrawal, nerves).
        now.x = e.swayDegrees * (0.6f * std::sin(t * 1.1f) + 0.4f * std::sin(t * 2.3f + 1.3f)) * 0.5f;
        now.y = e.swayDegrees * (0.6f * std::sin(t * 0.8f + 0.7f) + 0.4f * std::sin(t * 1.9f + 2.1f)) * 0.6f;
        now.x += e.shake * 0.25f * std::sin(t * 41.0f) * std::sin(t * 3.1f);
        now.y += e.shake * 0.25f * std::sin(t * 37.0f + 1.0f) * std::sin(t * 2.7f + 0.4f);
    }
    const glm::vec2 delta = now - m_swayLast;
    m_swayLast = now;
    return delta;
}

void BodyView::draw(const BodyShops& shops, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out)
{
    {
        // The poles turn at about one stripe a second, by the wall clock.
        const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        if (m_poleClock >= 0.0)
            m_poleSpin = std::fmod(m_poleSpin + float(now - m_poleClock) * 1.6f, 2.0f * kPi);
        m_poleClock = now;
    }
    const auto& vendors = shops.vendors();
    if (m_vendorMeshes.size() < vendors.size())
        m_vendorMeshes.resize(vendors.size());
    for (size_t i = 0; i < vendors.size(); ++i) {
        const Vendor& v = vendors[i];
        if (!v.placed || (v.look != VendorLook::Cart && v.look != VendorLook::Storefront && v.look != VendorLook::Doorway))
            continue;
        if (glm::length(v.front - viewPos) > 400.0f)
            continue;
        if (!m_vendorMeshes[i]) {
            MeshBuilder mb;
            if (v.look == VendorLook::Cart)
                buildCart(mb, v);
            else if (v.look == VendorLook::Storefront)
                buildStorefront(mb, v);
            else
                buildDoorway(mb, v);
            m_vendorMeshes[i] = std::make_unique<redline::Mesh>(mb.data());
        }
        const glm::mat3 turn = yawMatrix(std::atan2(v.out.x, v.out.z));
        out.push_back({m_vendorMeshes[i].get(), turn, v.front});
        if (v.look == VendorLook::Storefront &&
            (v.id == VendorId::InkClippers || v.id == VendorId::HairForceOne || v.id == VendorId::FadeRunner)) {
            // The barber's pole, turning by the door (on the door's side of the window).
            if (!m_barberPole) {
                MeshBuilder mb;
                buildBarberPole(mb);
                m_barberPole = std::make_unique<redline::Mesh>(mb.data());
            }
            if (!m_vendorMeshes[i])
                continue;
            const glm::vec3 at = v.front + turn * glm::vec3(-v.width * 0.5f + 1.62f, 1.55f, 0.36f);
            out.push_back({m_barberPole.get(), turn * yawMatrix(m_poleSpin), at});
        }
    }
}

void BodyView::drawHud(const Simulation& sim, const BodyShops& shops, int cash, redline::Renderer& renderer,
                       glm::ivec2 size, bool hidden)
{
    if (hidden || size.x <= 0 || !m_hudReady)
        return;
    const Body& body = sim.body();
    m_hud.append(renderer.overlay);
    const float W = float(size.x), H = float(size.y), u = H / 1080.0f;

    // --- The cores are bars on the main HUD (hud/Hud.h, top left). Under them:
    // status lines ("Drunk", "Broken leg"), worst first, and the clock.
    if (sim.bodyEnabled && shops.openVendor() < 0) {
        const std::vector<Status> statuses = body.statuses();
        const float x = 44.0f * u;
        float y = statusTop * u;
        int shown = 0;
        for (const Status& s : statuses) {
            if (shown++ >= 5)
                break;
            m_hud.shadowedText(s.text, {x, y}, 22.0f * u, severityColour(s.severity));
            y += 25.0f * u;
        }
        m_hud.shadowedText(body.clockText(), {x, y + 2.0f * u}, 19.0f * u, Rgba::white(0.7f));
    }

    // --- Toasts: what just happened to your body (bottom middle, above the prompts).
    {
        float y = H - 230.0f * u;
        for (auto it = m_toasts.rbegin(); it != m_toasts.rend(); ++it) {
            const float age = m_time - it->time;
            if (age > 7.0f)
                continue;
            const float a = std::clamp(7.0f - age, 0.0f, 1.0f) * std::clamp(age * 4.0f, 0.0f, 1.0f);
            const float tw = m_hud.textWidth(it->text, 28.0f * u);
            m_hud.rect({W * 0.5f - tw * 0.5f - 16.0f * u, y - 30.0f * u}, {tw + 32.0f * u, 40.0f * u}, Rgba::black(0.45f * a));
            m_hud.text(it->text, {W * 0.5f, y}, 28.0f * u, Rgba{1.0f, 0.95f, 0.85f, a}, TextAlign::Center);
            y -= 46.0f * u;
        }
    }

    // --- A shop's menu (left middle).
    if (shops.openVendor() >= 0) {
        const Vendor& v = shops.vendors()[size_t(shops.openVendor())];
        const auto& menu = shops.menu();
        const float x = 60.0f * u, w = 560.0f * u, rowH = 38.0f * u;
        const int rows = std::min(int(menu.size()), 8);
        const int first = std::clamp(shops.selected() - rows / 2, 0, std::max(0, int(menu.size()) - rows));
        float y = (statusTop + 20.0f) * u;
        const float panelH = 70.0f * u + rowH * float(rows) + 80.0f * u;
        m_hud.rect({x, y}, {w, panelH}, Rgba::black(0.62f));
        m_hud.rect({x, y}, {w, 6.0f * u}, {0.95f, 0.78f, 0.25f, 1.0f});
        m_hud.text(v.name, {x + 22.0f * u, y + 50.0f * u}, 36.0f * u, Rgba::white());
        y += 70.0f * u;
        for (int i = first; i < first + rows; ++i) {
            const MenuEntry& m = menu[size_t(i)];
            const bool sel = i == shops.selected();
            if (sel)
                m_hud.rect({x + 10.0f * u, y + 4.0f * u}, {w - 20.0f * u, rowH - 4.0f * u}, Rgba{0.95f, 0.78f, 0.25f, 0.9f});
            const Rgba col = sel ? Rgba::black(0.95f) : Rgba::white(0.92f);
            m_hud.text(m.label, {x + 24.0f * u, y + rowH - 9.0f * u}, 25.0f * u, col);
            m_hud.text(m.price > 0 ? money(m.price) : "free", {x + w - 24.0f * u, y + rowH - 9.0f * u}, 25.0f * u,
                       sel ? Rgba::black(0.95f) : Rgba{0.5f, 0.9f, 0.55f, 1.0f}, TextAlign::Right);
            y += rowH;
        }
        if (int(menu.size()) > rows)
            m_hud.text(std::to_string(shops.selected() + 1) + " / " + std::to_string(menu.size()), {x + w - 24.0f * u, y + 22.0f * u},
                       20.0f * u, Rgba::white(0.6f), TextAlign::Right);
        const std::string help = shops.note().empty() ? "N / M choose    E buy" : shops.note();
        m_hud.text(help, {x + 24.0f * u, y + 30.0f * u}, 24.0f * u,
                   shops.note().empty() ? Rgba::white(0.75f) : Rgba{1.0f, 0.55f, 0.4f, 1.0f});
        m_hud.text("Cash " + money(cash), {x + 24.0f * u, y + 62.0f * u}, 22.0f * u, {0.5f, 0.9f, 0.55f, 1.0f});
        if (v.id == VendorId::SevenElevated)
            m_hud.text("(Aim a gun at the cashier to rob the register)", {x + w - 24.0f * u, y + 62.0f * u}, 18.0f * u,
                       Rgba::white(0.5f), TextAlign::Right);
    }
    if (!shops.message().empty() && shops.messageAge() < 6.0f) {
        const float a = std::clamp(6.0f - shops.messageAge(), 0.0f, 1.0f);
        const float tw = m_hud.textWidth(shops.message(), 28.0f * u);
        const float y = H - 280.0f * u - 46.0f * u * float(m_toasts.size());
        m_hud.rect({W * 0.5f - tw * 0.5f - 16.0f * u, y - 30.0f * u}, {tw + 32.0f * u, 40.0f * u}, Rgba::black(0.5f * a));
        m_hud.text(shops.message(), {W * 0.5f, y}, 28.0f * u, Rgba{0.95f, 0.95f, 1.0f, a}, TextAlign::Center);
    }

    // --- The body panel (I): pocket, habits, build, grooming.
    if (m_panel) {
        const float w = 520.0f * u, x = W - w - 50.0f * u;
        float y = 170.0f * u;
        const float top = y;
        m_hud.rect({x, y}, {w, 780.0f * u}, Rgba::black(0.62f));
        m_hud.rect({x, y}, {w, 6.0f * u}, {0.4f, 0.75f, 1.0f, 1.0f});
        y += 48.0f * u;
        m_hud.text("BODY", {x + 22.0f * u, y}, 38.0f * u, Rgba::white());
        m_hud.text(body.clockText(), {x + w - 22.0f * u, y}, 24.0f * u, Rgba::white(0.7f), TextAlign::Right);
        y += 40.0f * u;
        char line[160];
        std::snprintf(line, sizeof line, "%.0f kg   fitness %d%%   %s (stress %d)", double(body.weightKg()),
                      int(body.fitness() * 100.0f), body.mood(), int(body.stress()));
        m_hud.text(line, {x + 22.0f * u, y}, 24.0f * u, Rgba::white(0.9f));
        y += 30.0f * u;
        std::snprintf(line, sizeof line, "Awake %.0f h   age %.0f   top speed x%.2f", double(body.hoursAwake()),
                      double(body.profile.age), double(body.effects().moveSpeed));
        m_hud.text(line, {x + 22.0f * u, y}, 22.0f * u, Rgba::white(0.7f));
        y += 40.0f * u;
        // Habits: a bar per substance you've touched.
        m_hud.text("HABITS", {x + 22.0f * u, y}, 24.0f * u, {0.95f, 0.78f, 0.25f, 1.0f});
        y += 8.0f * u;
        bool any = false;
        for (int i = 0; i < kSubstanceCount; ++i) {
            const Substance s = Substance(i);
            const float dep = body.dependence(s), lvl = body.level(s);
            if (dep < 0.02f && lvl < 0.05f)
                continue;
            any = true;
            y += 30.0f * u;
            m_hud.text(substanceName(s), {x + 22.0f * u, y}, 22.0f * u, Rgba::white(0.9f));
            const glm::vec2 bar(x + 190.0f * u, y - 14.0f * u), bs(200.0f * u, 10.0f * u);
            m_hud.rect(bar, bs, Rgba::white(0.15f));
            m_hud.rect(bar, {bs.x * dep, bs.y}, dep > 0.4f ? Rgba{1.0f, 0.4f, 0.3f, 1.0f} : Rgba{1.0f, 0.8f, 0.4f, 1.0f});
            const float w2 = body.withdrawal(s);
            m_hud.text(w2 > 0.1f ? "withdrawal" : lvl > 0.2f ? "in you now" : "", {x + w - 22.0f * u, y}, 20.0f * u,
                       w2 > 0.1f ? Rgba{1.0f, 0.45f, 0.35f, 1.0f} : Rgba::white(0.6f), TextAlign::Right);
        }
        if (!any) {
            y += 30.0f * u;
            m_hud.text("Clean", {x + 22.0f * u, y}, 22.0f * u, Rgba::white(0.6f));
        }
        y += 44.0f * u;
        // Pocket.
        m_hud.text("POCKET   (N / M choose, U use)", {x + 22.0f * u, y}, 24.0f * u, {0.95f, 0.78f, 0.25f, 1.0f});
        const std::vector<ItemId> pocket = body.pocketItems();
        if (pocket.empty()) {
            y += 30.0f * u;
            m_hud.text("Empty", {x + 22.0f * u, y}, 22.0f * u, Rgba::white(0.6f));
        }
        for (size_t i = 0; i < pocket.size(); ++i) {
            y += 30.0f * u;
            const bool sel = int(i) == m_pocketSel;
            if (sel)
                m_hud.rect({x + 12.0f * u, y - 24.0f * u}, {w - 24.0f * u, 30.0f * u}, Rgba{0.4f, 0.75f, 1.0f, 0.85f});
            std::string name = itemInfo(pocket[i]).name;
            if (const size_t paren = name.find(" ("); paren != std::string::npos)
                name.resize(paren);
            m_hud.text(name, {x + 22.0f * u, y}, 22.0f * u, sel ? Rgba::black(0.95f) : Rgba::white(0.9f));
            m_hud.text("x" + std::to_string(body.pocketCount(pocket[i])), {x + w - 22.0f * u, y}, 22.0f * u,
                       sel ? Rgba::black(0.95f) : Rgba::white(0.7f), TextAlign::Right);
        }
        y += 44.0f * u;
        // Grooming.
        const Grooming& g = body.grooming();
        m_hud.text("LOOKS", {x + 22.0f * u, y}, 24.0f * u, {0.95f, 0.78f, 0.25f, 1.0f});
        y += 30.0f * u;
        std::snprintf(line, sizeof line, "Hair: %s (%s, %.0f cm on top)   Beard: %s (%.0f mm)",
                      hairStyles()[size_t(std::clamp(g.hairStyle, 0, int(hairStyles().size()) - 1))],
                      hairWords(g.hair, g.hairStyle).c_str(), double(g.topCm()),
                      beardStyles()[size_t(std::clamp(g.beardStyle, 0, int(beardStyles().size()) - 1))], double(g.beardMm()));
        m_hud.text(line, {x + 22.0f * u, y}, 21.0f * u, Rgba::white(0.85f));
        y += 28.0f * u;
        std::snprintf(line, sizeof line, "%d tattoo%s, %d scar%s", int(g.tattoos.size()), g.tattoos.size() == 1 ? "" : "s",
                      int(g.scars.size()), g.scars.size() == 1 ? "" : "s");
        std::string marks = line;
        for (const Scar& s : g.scars) {
            marks += std::string(marks.size() < 60 ? (s.kind == ScarKind::Bullet ? "  bullet: " : s.kind == ScarKind::Surgery ? "  surgery: " : "  scar: ") : "");
            if (marks.size() < 70)
                marks += bodySpotName(s.spot);
        }
        m_hud.text(marks, {x + 22.0f * u, y}, 21.0f * u, Rgba::white(0.7f));
        (void)top;
    }
}

} // namespace sandbox::body
