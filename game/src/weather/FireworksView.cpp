#include "FireworksView.h"

#include <redline/MeshBuilder.h>

#include <algorithm>
#include <cmath>

namespace sandbox::weather {

using redline::Material;
using redline::MeshBuilder;

namespace {
// The star colours (as Fireworks.cpp: red, green, blue, gold, white, violet, orange),
// toned for the emissive shader (which multiplies them up at night).
const glm::vec3 kColour[7] = {{0.7f, 0.07f, 0.035f}, {0.14f, 0.7f, 0.21f}, {0.21f, 0.31f, 0.7f}, {0.7f, 0.43f, 0.14f},
                              {0.7f, 0.68f, 0.64f}, {0.52f, 0.21f, 0.7f}, {0.7f, 0.29f, 0.06f}};
constexpr float kSmokeFlags = 32.0f + 256.0f; // see-through smoke (Renderer.h)

glm::mat3 along(glm::vec3 z)
{
    const float n = glm::length(z);
    z = n > 1e-5f ? z / n : glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::vec3 helper = std::abs(z.y) < 0.95f ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
    const glm::vec3 x = glm::normalize(glm::cross(helper, z));
    return glm::mat3(x, glm::cross(z, x), z);
}

uint32_t hashOf(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    return x ^ (x >> 16);
}
} // namespace

FireworksView::FireworksView()
{
    for (int c = 0; c < 7; ++c) {
        MeshBuilder mb;
        mb.ellipsoid({0.0f, 0.0f, -0.5f}, {1.0f, 1.0f, 0.5f}, kColour[c], Material::Emissive, 6, 4);
        m_streak[c] = std::make_unique<redline::Mesh>(mb.data());
    }
    {
        MeshBuilder mb; // a shell's tail: dim orange sparks from its burning fuse and lift
        mb.ellipsoid({0.0f, 0.0f, -0.5f}, {1.0f, 1.0f, 0.5f}, {0.55f, 0.28f, 0.08f}, Material::Emissive, 6, 4);
        m_shell = std::make_unique<redline::Mesh>(mb.data());
    }
    {
        MeshBuilder mb; // black-powder smoke: pale grey
        mb.ellipsoid({0.0f, 0.0f, 0.0f}, {1.0f, 0.8f, 1.0f}, {0.62f, 0.61f, 0.6f}, Material::Plain, 12, 8);
        m_smoke = std::make_unique<redline::Mesh>(mb.data());
    }
}

void FireworksView::draw(const Fireworks& fw, const glm::vec3& viewPos, float time, std::vector<redline::MeshInstance>& out,
                         std::vector<redline::LocalLight>* lights) const
{
    uint32_t i = 0;
    for (const Fireworks::Star& s : fw.stars()) {
        ++i;
        const float d = glm::length(s.position - viewPos);
        if (d > 3000.0f)
            continue;
        // Burning down: full until the last fifth, then it dims and shrinks out.
        const float left = 1.0f - s.age / s.life;
        float glow = std::clamp(left * 5.0f, 0.0f, 1.0f);
        if (s.glitter) {
            // Crackle and glitter stars: strobing flecks.
            const uint32_t h = hashOf(i * 977u + uint32_t(time * 24.0f));
            glow *= (h & 3u) == 0u ? 1.0f : 0.15f;
        }
        if (glow < 0.05f)
            continue;
        // A star is a few cm across, but its glow and the smear make a bright
        // point: never smaller than about 1.5 pixels.
        const float r = std::max(0.05f, d * 0.0011f) * (0.5f + 0.5f * glow);
        const float len = std::max(r * 3.0f, glm::length(s.velocity) * 0.05f); // ~1/20 s of smear
        const glm::mat3 m = along(s.velocity);
        out.push_back({m_streak[std::clamp(s.colour, 0, 6)].get(), glm::mat3(m[0] * r, m[1] * r, m[2] * len), s.position});
    }
    for (const Fireworks::Shell& s : fw.shells()) {
        if (glm::length(s.velocity) < 1.0f)
            continue; // cakes and candles sitting on the ground
        const float d = glm::length(s.position - viewPos);
        const float r = std::max(0.08f, d * 0.0009f);
        const glm::mat3 m = along(s.velocity);
        out.push_back({m_shell.get(), glm::mat3(m[0] * r, m[1] * r, m[2] * std::max(1.0f, glm::length(s.velocity) * 0.12f)), s.position});
    }
    for (const Fireworks::Puff& p : fw.smoke()) {
        const float fade = std::min(1.0f, p.age / 2.0f) * (1.0f - p.age / p.life);
        out.push_back({m_smoke.get(), glm::mat3(p.size), p.position, glm::vec4(0.12f * fade, 0.0f, 0.0f, kSmokeFlags)});
    }
    if (lights) {
        // The newest few flashes (each lights a wide circle: water, roofs, faces).
        auto flashes = fw.flashes();
        int n = 0;
        for (auto it = flashes.rbegin(); it != flashes.rend() && n < 6; ++it, ++n) {
            redline::LocalLight l;
            l.position = it->position;
            l.radius = it->radius * 1.6f;
            l.color = it->colour * 6.0f;
            lights->push_back(l);
        }
    }
}

} // namespace sandbox::weather
