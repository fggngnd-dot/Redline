#include "Bay.h"

#include "../Core.h"
#include "../tokyo/City.h"

#include "GroundMeshes.h"

#include <algorithm>

namespace deck {

namespace {
constexpr glm::vec2 kGrid{-1000.0f, 1300.0f}; // the shelter grid's low corner; also where the phases count from
constexpr float kCell = 400.0f, kSteep = 0.75f;
}

Bay::Bay() : m_patch(std::make_unique<redline::Mesh>(sandbox::buildWavePatch()))
{
    // Fixed periods and headings, so only their heights change as it blows up.
    Rng rng(1964);
    for (int i = 0; i < kWaves; ++i) {
        const float period = 1.7f * std::pow(9.5f / 1.7f, float(i) / float(kWaves - 1)) * rng.range(0.97f, 1.03f), omega = kTau / period;
        m_waves[i].k = omega * omega / kG;
        m_waves[i].dir = -kPi * 0.5f + 0.14f + rng.range(-1.0f, 1.0f) * glm::mix(0.85f, 0.30f, float(i) / float(kWaves - 1)); // from the south
        m_waves[i].phase = rng.range(0.0f, kTau);
    }
}

float Bay::open(glm::vec2 at) { return glm::mix(0.15f, 1.0f, glm::smoothstep(2350.0f, 3250.0f, at.y)); }

void Bay::update(const Weather& w, float seconds)
{
    m_time = seconds;
    m_severity = w.severity;
    m_windDir = std::atan2(w.toward.y, w.toward.x);
    // Pierson-Moskowitz shares of the height, peak period by the sea's height.
    const float peak = kTau / (3.6f * std::sqrt(std::max(w.sea, 0.2f)));
    float total = 0.0f, power[kWaves];
    for (int i = 0; i < kWaves; ++i) {
        const float r = peak / std::sqrt(kG * m_waves[i].k);
        power[i] = r * r * r * r * std::exp(-1.25f * r * r * r * r);
        total += power[i];
    }
    m_squeeze = 0.0f;
    for (int i = 0; i < kWaves; ++i) { // significant height = 4 x the root of the variance
        m_waves[i].amp = w.sea * 0.25f * std::sqrt(2.0f * power[i] / total);
        m_squeeze += m_waves[i].k * m_waves[i].amp;
    }
}

float Bay::height(glm::vec2 at, glm::vec2* slope) const
{
    const float e = open(at);
    float y = 0.0f;
    glm::vec2 s{0.0f};
    for (const Wave& w : m_waves) {
        const glm::vec2 d{std::cos(w.dir), std::sin(w.dir)};
        const float ph = w.k * glm::dot(d, at - kGrid) + w.phase - std::sqrt(kG * w.k) * m_time;
        y += w.amp * e * std::sin(ph);
        s += d * (w.k * w.amp * e * std::cos(ph));
    }
    if (slope)
        *slope = s;
    return y;
}

void Bay::draw(const glm::vec3& eye, redline::Environment& env, std::vector<redline::MeshInstance>& out) const
{
    auto& w = env.water;
    for (int i = 0; i < kWaves; ++i)
        w.waves[i] = {m_waves[i].dir, m_waves[i].k, m_waves[i].amp, m_waves[i].phase};
    const bool near = eye.z > 1500.0f;
    w.info = {float(kWaves), kSteep, m_time, near ? 1.0f : 0.0f};
    for (int z = 0; z < 10; ++z)
        for (int x = 0; x < 10; ++x) {
            const int n = z * 10 + x;
            w.grid[n / 4][n % 4] = open(kGrid + (glm::vec2(x, z) + 0.5f) * kCell);
        }
    w.gridInfo = {kGrid.x, kGrid.y, 1.0f / kCell, m_squeeze};
    w.look = {0.02f + 0.16f * m_severity, m_severity, 0.0f, m_windDir};
    if (!near)
        return;
    redline::MeshInstance i;
    i.mesh = m_patch.get();
    i.position = {std::round(eye.x / 4.0f) * 4.0f, tokyo::kSea, std::round(eye.z / 4.0f) * 4.0f};
    i.params.w = 16.0f + 512.0f;
    out.push_back(i);
}

} // namespace deck
