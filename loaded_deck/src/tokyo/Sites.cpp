#include "Sites.h"

#include <algorithm>
#include <vector>

namespace deck::tokyo {
namespace {
// Near enough a bell curve.
float bell(Rng& r) { return (r.unit() + r.unit() + r.unit() + r.unit() - 2.0f) * 1.73f; }
} // namespace

Ground Ground::night(Rng& rng)
{
    Ground g;
    g.mud = std::clamp(3.4f + 0.45f * bell(rng), 1.8f, 4.8f);
    g.skin = std::clamp(14.0f + 1.4f * bell(rng), 9.0f, 20.0f);
    g.firm = std::clamp(190.0f + 16.0f * bell(rng), 130.0f, 260.0f);
    return g;
}

Ground Ground::here(Rng& rng) const
{
    Ground g = *this;
    g.mud = std::clamp(g.mud + 0.62f * bell(rng), 1.0f, 5.2f);
    g.skin *= 1.0f + 0.12f * bell(rng);
    g.firm *= 1.0f + 0.16f * bell(rng);
    return g;
}

float Pile::blow()
{
    // A 1.3 tonne ram falling 2.2 m, half of it reaching the pile; the rest is
    // heat, noise and the pile springing back (Hiley's sum, simplified).
    constexpr float kWork = 1.3f * 9.81f * 2.2f * 0.5f; // kJ
    const float into = std::max(0.0f, m_depth - m_ground.mud);
    const float toe = 55.0f + m_ground.firm * std::min(into / 0.6f, 1.0f) + 34.0f * into;
    const float hold = toe + m_ground.skin * m_depth;
    const float down = std::clamp(kWork / hold - 0.004f, 0.006f, 0.16f);
    m_depth += down;
    ++m_blows;
    return down;
}

int Pile::count(const Ground& g)
{
    Pile p(g);
    while (!p.home() && p.blows() < 600)
        p.blow();
    return p.blows();
}

PileBook PileBook::chalk(uint64_t seed)
{
    Rng rng(seed);
    std::vector<int> n(4000);
    for (int& c : n) {
        const Ground g = Ground::night(rng);
        c = Pile::count(g.here(rng));
    }
    std::sort(n.begin(), n.end());
    PileBook b;
    for (int k = 0; k < 4; ++k)
        b.upTo[size_t(k)] = n[n.size() * size_t(k + 1) / 5];
    for (int c : n)
        b.chance[size_t(b.line(c))] += 1.0f / float(n.size());
    for (int k = 0; k < kLines; ++k) // what a dollar brings back, in tenths, his share out of it
        b.odds[size_t(k)] = std::floor((1.0f - kShare) / std::max(b.chance[size_t(k)], 0.02f) * 10.0f) / 10.0f;
    return b;
}

int PileBook::line(int blows) const
{
    int k = 0;
    while (k < 4 && blows > upTo[size_t(k)])
        ++k;
    return k;
}

std::string PileBook::name(int k) const
{
    if (k == 0)
        return std::to_string(upTo[0]) + " or fewer";
    if (k == 4)
        return "More than " + std::to_string(upTo[3]);
    return std::to_string(upTo[size_t(k - 1)] + 1) + " to " + std::to_string(upTo[size_t(k)]);
}

void Rivet::step(float dt, const glm::vec3& wind)
{
    // Side on, tumbling: 0.5 rho Cd A / m = 0.5 * 1.2 * 1.1 * 0.0020 / 0.33.
    const glm::vec3 air = v - wind;
    v += (glm::vec3(0, -kG, 0) - air * glm::length(air) * 0.0040f) * dt;
    at += v * dt;
    hot = std::max(0.0f, hot - dt * 0.035f); // cherry to black takes about half a minute
}

glm::vec3 Rivet::toss(const glm::vec3& from, const glm::vec3& to, float seconds)
{
    return (to - from) / seconds + glm::vec3(0, 0.5f * kG * seconds, 0);
}

float Load::shift(float dt, float sideways, float along, float up, float wet)
{
    if (left <= 0.0f)
        return 0.0f;
    // Heaped earth lies at about 35 degrees; the boards hold it a little past that, less as it empties, less when it runs with water.
    const float hold = (0.46f - 0.12f * wet) + 0.45f * (1.0f - left), pull = std::sqrt(sideways * sideways + 0.5f * along * along) / std::max(2.0f, kG + up);
    const float jolt = std::max(0.0f, std::abs(up) - 7.0f) * 0.02f;
    const float gone = std::min(left, dt * (1.1f * std::max(0.0f, pull - hold) + jolt * left));
    left -= gone;
    return gone;
}

} // namespace deck::tokyo
