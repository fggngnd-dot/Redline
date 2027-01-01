#include "fire/FireHeat.h"

#include <algorithm>
#include <cmath>

namespace sandbox::fire {

namespace {
constexpr float kFourPi = 12.566371f;

float fromOne(const HeatSource& s, const glm::vec3& p)
{
    const glm::vec3 d = p - s.at;
    const float d2 = glm::dot(d, d);
    if (d2 > FireHeat::kReach * FireHeat::kReach)
        return 0.0f;
    const float r = std::max(s.flameRadius, 0.05f);
    // (Seen from closer than its flame's size a source is a wall of flame, not a point: capped.)
    return std::min(FireHeat::kInFlame, s.kw / (kFourPi * std::max(d2, r * r)));
}
} // namespace

float FireHeat::at(const glm::vec3& p, uint32_t skipCar) const
{
    float q = 0.0f;
    for (const HeatSource& s : m_sources)
        if (skipCar == 0 || s.carId != skipCar)
            q += fromOne(s, p);
    return std::min(q, kInFlame * 1.5f);
}

glm::vec3 FireHeat::from(const glm::vec3& p, uint32_t skipCar) const
{
    glm::vec3 w(0.0f);
    for (const HeatSource& s : m_sources) {
        if (skipCar != 0 && s.carId == skipCar)
            continue;
        const float q = fromOne(s, p);
        const glm::vec3 d = s.at - p;
        const float l = glm::length(d);
        if (q > 0.0f && l > 1e-3f)
            w += d / l * q;
    }
    const float l = glm::length(w);
    return l > 1e-4f ? w / l : glm::vec3(0.0f);
}

const glm::vec3 HeatExposure::kFaceAt[kFaces] = {
    {1.0f, 0.9f, 0.0f}, {-1.0f, 0.9f, 0.0f}, {0.0f, 0.9f, 1.0f}, {0.0f, 0.9f, -1.0f}, {0.0f, 1.9f, -0.1f}};
const glm::vec3 HeatExposure::kFaceOut[kFaces] = {
    {1.0f, 0.0f, 0.0f}, {-1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, -1.0f}, {0.0f, 1.0f, 0.0f}};

bool HeatExposure::soak(uint32_t carId, const float q[kFaces], float dt, float now, bool& changed, int& popped)
{
    changed = false;
    popped = 0;
    float hottest = 0.0f;
    for (int f = 0; f < kFaces; ++f)
        hottest = std::max(hottest, q[f]);
    auto it = m_cars.find(carId);
    if (it == m_cars.end()) {
        if (hottest < kChar * 0.5f)
            return false;
        it = m_cars.emplace(carId, CarSoak{}).first;
    }
    CarSoak& c = it->second;
    c.lastSeen = now;
    for (int f = 0; f < kFaces; ++f) {
        // The paint takes heat above what it sheds (~kChar): the charred patch spreads with the dose.
        // ~250 kJ/m² blisters it (about 20 s at 25 kW/m²), each ~600 more widens the patch ~0.25 m, to 1.3 m.
        c.dose[f] += std::max(0.0f, q[f] - kChar) * dt;
        const float r = c.dose[f] < 250.0f ? 0.0f : std::min(1.3f, 0.35f + (c.dose[f] - 250.0f) / 600.0f * 0.25f);
        if (r > c.scorch[f] + 0.05f || (r > 0.0f && c.scorch[f] == 0.0f)) {
            c.scorch[f] = r;
            changed = true;
        }
        // Lamp lenses and bulbs there crack and pop (~500 kJ/m²: polycarbonate softens, hot glass meets cold).
        if (!c.lampsGone[f] && c.dose[f] > 500.0f && (f == 2 || f == 3)) {
            c.lampsGone[f] = true;
            changed = true;
            popped |= 1 << f;
        }
    }
    c.hot = hottest > kIgnite ? c.hot + dt : std::max(0.0f, c.hot - dt * 0.5f);
    return c.hot >= kIgniteAfter;
}

const HeatExposure::CarSoak* HeatExposure::find(uint32_t carId) const
{
    const auto it = m_cars.find(carId);
    return it == m_cars.end() ? nullptr : &it->second;
}

void HeatExposure::prune(float now)
{
    for (auto it = m_cars.begin(); it != m_cars.end();)
        it = now - it->second.lastSeen > 120.0f ? m_cars.erase(it) : std::next(it);
}

} // namespace sandbox::fire
