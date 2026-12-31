// See HeliWreckView.h.

#include "HeliWreckView.h"

#include "HelicopterModel.h"
#include "../fx/FireFlipbooks.h"
#include "../fx/SmokeColumn.h"

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>

namespace sandbox::heli {

const redline::Mesh* WreckView::rotor(unsigned blades)
{
    auto& m = m_rotors[blades & 7u];
    if (!m)
        m = std::make_unique<redline::Mesh>(mainRotor(blades & 7u));
    return m.get();
}

const redline::Mesh* WreckView::tailRotor()
{
    if (!m_tail)
        m_tail = std::make_unique<redline::Mesh>(heli::tailRotor());
    return m_tail.get();
}

glm::vec4 WreckView::bodyParams(const Hurt& h, float time, const glm::vec4& tint)
{
    const bool burnt = !h.inWater && (h.wrecked || (h.down && h.airframe >= 1.0f));
    if (!burnt)
        return tint;
    const float since = time - (h.wrecked ? h.wreckedAt : h.downAt);
    const float soot = std::clamp(0.4f + 0.6f * since / 60.0f, 0.4f, 1.0f);
    // (z = -2 - snow - 2 x soot steps: the aircraft's own-frame code, no snow on it.)
    return glm::vec4(tint.x, tint.y, -2.0f - 2.0f * std::floor(soot * 20.0f + 0.5f), 0.0f);
}

void WreckView::drawDebris(const Debris& d, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out)
{
    if (d.pieces.empty())
        return;
    if (!m_blade)
        m_blade = std::make_unique<redline::Mesh>(rotorBlade());
    for (const Piece& p : d.pieces) {
        if (glm::length(p.position - viewPos) > 1500.0f)
            continue;
        out.push_back({p.tail ? tailRotor() : m_blade.get(), glm::mat3_cast(p.rotation), p.position});
    }
}

void WreckView::drawFire(const Hurt& h, const glm::vec3& pos, const glm::mat3& r, float groundY, float time, const glm::vec3& wind,
                         const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out, std::vector<redline::LocalLight>* lights)
{
    if (h.inWater || glm::length(pos - viewPos) > 2500.0f)
        return;
    const bool falling = h.down && h.airframe >= 1.0f;
    if (!falling && !h.wrecked)
        return;
    const float age = h.wrecked ? time - h.wreckedAt : 0.0f;
    const float burn = age < 150.0f ? 1.0f : std::max(0.0f, 1.0f - (age - 150.0f) / 90.0f);
    if (burn <= 0.0f)
        return;
    // A light helicopter: 11 m nose to tail rotor, 10.7 m across the blades.
    const float len = 11.0f, span = 10.7f;
    const int fires = falling ? 3 : 10;
    for (int i = 0; i < fires; ++i) {
        const float k = float(i), u = std::fmod(k * 0.618f + 0.13f, 1.0f);
        const int kind = falling ? 0 : i % 3;
        glm::vec3 local;
        if (kind == 0)
            local = glm::vec3(0.0f, 0.6f, -1.5f + 3.2f * u); // out of the engine deck and the cabin roof
        else if (kind == 1)
            local = glm::vec3((i % 2 ? 1.0f : -1.0f) * (1.6f + 0.9f * u), 0.0f, -2.5f + 4.5f * u);
        else
            local = glm::vec3((u - 0.5f) * 5.0f, 0.0f, -4.5f + 2.0f * u);
        glm::vec3 at = pos + r * local;
        if (kind != 0)
            at.y = groundY + 0.05f;
        const float h0 = std::clamp(0.4f * (len + span), 6.0f, 24.0f) * (kind == 0 ? 0.8f : 0.55f) * burn *
                         (0.7f + 0.3f * std::sin(time * (2.0f + 0.3f * k) + k));
        const fx::FireSim fs = kind == 0 || i % 2 ? fx::FireSim::Engine : fx::FireSim::Licks;
        fx::drawFireCard(fs, at, h0 / (2.0f * fx::fireSimWidth(fs)), k * 7.3f, i % 2 == 1, falling ? glm::vec3(0.0f, 0.0f, 0.0f) : glm::vec3(0.0f),
                         0.95f * burn, 2.2f, viewPos, time, out);
    }
    if (fx::smokeColumnReady()) {
        fx::SmokeColumn col;
        col.base = pos + glm::vec3(0.0f, 2.0f, 0.0f);
        col.width = falling ? 2.0f : 3.5f;
        col.glow = burn;
        col.thickness = 0.4f + 0.6f * burn;
        col.segments = 12;
        col.seed = 17.0f;
        fx::drawSmokeColumn(col, viewPos, wind, time, out);
    }
    if (lights && burn > 0.2f && glm::length(pos - viewPos) < 300.0f) {
        redline::LocalLight ll;
        ll.position = pos + glm::vec3(0.0f, 2.0f, 0.0f);
        ll.color = glm::vec3(1.0f, 0.5f, 0.18f) * (6.0f * burn);
        ll.radius = 16.0f;
        lights->push_back(ll);
    }
}

} // namespace sandbox::heli
