#include "destruction/Blast.h"

#include <algorithm>
#include <cmath>

namespace sandbox::destruction {

float overpressureKpa(float tntKg, float distance)
{
    if (tntKg <= 0.0f)
        return 0.0f;
    // (Inside ~0.3 m/kg^1/3 the fit runs away: hold it there, it's a contact charge.)
    const float z = std::max(0.3f, std::max(distance, 0.05f) / std::cbrt(tntKg));
    return std::max(0.0f, 1772.0f / (z * z * z) - 114.0f / (z * z) + 108.0f / z);
}

float rangeForKpa(float tntKg, float kpa)
{
    if (tntKg <= 0.0f || kpa <= 0.0f)
        return 0.0f;
    // Monotonic past the near field: bisect on distance.
    float lo = 0.05f, hi = 2000.0f;
    if (overpressureKpa(tntKg, hi) >= kpa)
        return hi;
    for (int i = 0; i < 48; ++i) {
        const float mid = 0.5f * (lo + hi);
        (overpressureKpa(tntKg, mid) > kpa ? lo : hi) = mid;
    }
    return 0.5f * (lo + hi);
}

float chargeForRadius(float radius)
{
    // 20 kPa at Z ~ 6.58 (solved from the fit once): W = (R / 6.58)^3.
    const float w = radius / 6.58f;
    return std::max(0.01f, w * w * w);
}

float blastRadius(float tntKg) { return rangeForKpa(tntKg, 20.0f); }

float blastStrength(float tntKg)
{
    // A burning car (9 m, 16) has been the yardstick for impulses on cars,
    // props and people: scale with the charge's cube root, like the reach.
    return 16.0f * std::cbrt(std::max(tntKg, 0.01f) / chargeForRadius(9.0f));
}

} // namespace sandbox::destruction
