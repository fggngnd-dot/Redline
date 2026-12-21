#pragma once

// Seasons S12: a flag on a pole, as real cloth. A grid of point masses
// (200-denier nylon, ~90 g/m2: a 3x5 ft house flag weighs ~125 g) held to the
// pole along its hoist edge, kept from stretching by distance constraints
// (structural, shear and a soft bend), under gravity and the wind.
//
// The air: each mass feels pressure drag across the cloth, 0.5 rho Cd A
// (v_rel.n)|v_rel.n|, and a little skin friction along it, applied
// implicitly (it can never overshoot the wind: a light flag snaps to the
// wind's speed in a fraction of a second, as it should). Flags flap because
// vortices shed off the pole and the cloth's own edges set waves running
// down the fly: a travelling pressure wave at the shedding frequency
// (Strouhal ~0.2-0.35 for a flag), growing toward the free end, stands in for
// them. Wet cloth weighs ~2.5x as much, so a soaked flag hangs heavy.
//
// Cost: 96 masses, ~420 constraints, 6 iterations at 90 Hz, ~0.03 ms a flag.

#include <glm/glm.hpp>
#include <array>
#include <vector>

namespace sandbox::weather {

class FlagCloth {
public:
    static constexpr int kNx = 12; // masses along the fly (from the pole out)
    static constexpr int kNy = 8;  // down the hoist

    float fly = 1.52f, hoist = 0.91f; // a 3 x 5 ft house flag
    float areaDensity = 0.09f;        // kg/m2, dry

    // Hangs the flag still from its pole: `top` is where the hoist edge's top
    // grommet sits, `down` the pole's direction from there toward its foot
    // (unit), `out` roughly which way the fly lies (it drapes from there).
    void hang(const glm::vec3& top, const glm::vec3& down, const glm::vec3& out, float phase);

    // Steps `dt` seconds in `wind` (m/s at the flag), `wet` 0..1.
    void step(float dt, const glm::vec3& wind, float wet);

    const glm::vec3& at(int i, int j) const { return m_p[size_t(j * kNx + i)]; }
    // The most any link is stretched past its rest length (a share: 0.02 = 2%).
    float worstStretch() const;
    // The middle of the free (fly) end, for tests.
    glm::vec3 flyEnd() const { return 0.5f * (at(kNx - 1, kNy / 2 - 1) + at(kNx - 1, kNy / 2)); }
    glm::vec3 hoistTop() const { return m_top; }

private:
    struct Link {
        uint16_t a, b;
        float rest, stiffness;
    };
    std::array<glm::vec3, kNx * kNy> m_p{}, m_prev{};
    std::vector<Link> m_links;
    glm::vec3 m_top{0.0f}, m_down{0.0f, -1.0f, 0.0f};
    float m_time = 0.0f, m_phase = 0.0f, m_left = 0.0f;
    void substep(float h, const glm::vec3& wind, float wet);
};

} // namespace sandbox::weather
