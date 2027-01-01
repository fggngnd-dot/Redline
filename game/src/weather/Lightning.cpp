#include "weather/Lightning.h"

#include <algorithm>
#include <cmath>

namespace sandbox::weather {

namespace {

uint32_t hash32(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

struct Dice {
    uint32_t s;
    float unit()
    {
        s = hash32(s + 0x9e3779b9u);
        return float(s >> 8) * (1.0f / 16777216.0f);
    }
    float range(float a, float b) { return a + (b - a) * unit(); }
};

// Inverse of the standard normal CDF (Acklam's rational approximation; good to ~1e-9).
float probit(float p)
{
    p = std::clamp(p, 1e-6f, 1.0f - 1e-6f);
    static const double a[] = {-3.969683028665376e+01, 2.209460984245205e+02, -2.759285104469687e+02,
                               1.383577518672690e+02, -3.066479806614716e+01, 2.506628277459239e+00};
    static const double b[] = {-5.447609879822406e+01, 1.615858368580409e+02, -1.556989798598866e+02,
                               6.680131188771972e+01, -1.328068155288572e+01};
    static const double c[] = {-7.784894002430293e-03, -3.223964580411365e-01, -2.400758277161838e+00,
                               -2.549732539343734e+00, 4.374664141464968e+00, 2.938163982698783e+00};
    static const double d[] = {7.784695709041462e-03, 3.224671290700398e-01, 2.445134137142996e+00, 3.754408661907416e+00};
    const double q = p < 0.5 ? p : 1.0 - p;
    double x;
    if (q < 0.02425) {
        const double r = std::sqrt(-2.0 * std::log(q));
        x = (((((c[0] * r + c[1]) * r + c[2]) * r + c[3]) * r + c[4]) * r + c[5]) / ((((d[0] * r + d[1]) * r + d[2]) * r + d[3]) * r + 1.0);
    } else {
        const double r = double(p) - 0.5, s = r * r;
        x = (((((a[0] * s + a[1]) * s + a[2]) * s + a[3]) * s + a[4]) * s + a[5]) * r /
            (((((b[0] * s + b[1]) * s + b[2]) * s + b[3]) * s + b[4]) * s + 1.0);
        return float(x);
    }
    return float(p < 0.5 ? x : -x);
}

} // namespace

float attractiveRadius(float heightM, float peakKA)
{
    return 0.84f * std::pow(std::max(peakKA, 1.0f), 0.74f) * std::pow(std::max(heightM, 0.5f), 0.6f);
}

float peakCurrentFor(float u)
{
    // ln I ~ N(ln 31, 0.48^2) (CIGRE first negative strokes): 5% above ~68 kA, 1% above ~95.
    return std::clamp(31.0f * std::exp(0.48f * probit(u)), 3.0f, 250.0f);
}

int strokesFor(float u)
{
    // Rakov & Uman: ~17% single-stroke; the rest 2-8+, about 3.5 on average.
    static const float cum[] = {0.17f, 0.38f, 0.58f, 0.74f, 0.85f, 0.92f, 0.97f, 1.0f};
    for (int i = 0; i < 8; ++i)
        if (u < cum[i])
            return i + 1;
    return 8;
}

int pickTarget(const std::vector<StrikeTarget>& targets, glm::vec3 p, float peakKA)
{
    int best = -1;
    float bestMargin = 0.0f;
    // The bare ground itself has a "radius" of the striking distance to flat ground (~10 I^0.65):
    // a target must reach the leader before the ground does.
    for (size_t i = 0; i < targets.size(); ++i) {
        const StrikeTarget& t = targets[i];
        const float d = glm::length(glm::vec2(t.top.x - p.x, t.top.z - p.z));
        const float margin = attractiveRadius(t.height, peakKA) - d;
        if (margin > bestMargin) {
            bestMargin = margin;
            best = int(i);
        }
    }
    return best;
}

BoltPath boltPath(glm::vec3 cloud, glm::vec3 at, uint32_t seed)
{
    BoltPath out;
    Dice dice{seed * 2654435761u + 17u};
    // The main channel: steps of ~8-14 m, each turning a random 0-30 degrees off the
    // line to the ground (real channels are tortuous at every scale; the mean angle
    // between steps is ~16 degrees), pulled back toward the target so it arrives.
    const float total = glm::length(at - cloud);
    const int steps = std::clamp(int(total / 11.0f), 12, 260);
    glm::vec3 p = cloud;
    out.points.push_back(p);
    for (int i = 1; i < steps; ++i) {
        const float left = float(steps - i);
        const glm::vec3 to = (at - p) / left; // the even step from here
        const float len = glm::length(to);
        const glm::vec3 jitter(dice.range(-1.0f, 1.0f), dice.range(-0.35f, 0.25f), dice.range(-1.0f, 1.0f));
        const float wander = len * (0.55f + 0.35f * dice.unit()) * std::min(1.0f, left / 6.0f); // straightens at the end
        p += to + jitter * wander;
        out.points.push_back(p);
    }
    out.points.push_back(at);
    const int mainCount = int(out.points.size());
    // Branches: the leader's other tips, frozen where the return stroke found them.
    // Most leave from the top half, head down and out, and stop in mid air.
    const int branches = 3 + int(dice.unit() * 5.0f);
    for (int b = 0; b < branches; ++b) {
        const int from = std::clamp(int(float(mainCount) * (0.05f + 0.6f * dice.unit())), 1, mainCount - 3);
        out.branchStart.push_back(int(out.points.size()));
        out.branchParent.push_back(from);
        glm::vec3 q = out.points[size_t(from)];
        const glm::vec3 mainDir = glm::normalize(out.points[size_t(from + 1)] - out.points[size_t(from - 1)]);
        glm::vec3 dir = glm::normalize(mainDir + glm::vec3(dice.range(-1.2f, 1.2f), 0.2f, dice.range(-1.2f, 1.2f)));
        const int n = 4 + int(dice.unit() * (b == 0 ? 26.0f : 14.0f));
        for (int i = 0; i < n; ++i) {
            dir = glm::normalize(dir + glm::vec3(dice.range(-0.5f, 0.5f), dice.range(-0.35f, 0.15f), dice.range(-0.5f, 0.5f)));
            if (dir.y > -0.15f)
                dir.y = -0.15f - 0.2f * dice.unit(); // they keep heading down
            q += dir * dice.range(7.0f, 13.0f);
            if (q.y < at.y + 20.0f)
                break;
            out.points.push_back(q);
        }
        if (int(out.points.size()) == out.branchStart.back()) { // nothing grew
            out.branchStart.pop_back();
            out.branchParent.pop_back();
        }
    }
    return out;
}

float boltBrightness(const Strike& s, float t, float window)
{
    if (t < 0.0f)
        return 0.0f;
    float b = 0.0f;
    for (int i = 0; i < s.strokes; ++i) {
        const float dt = t - s.strokeAt[i];
        if (dt < 0.0f)
            continue;
        if (dt <= window) { // it flashed during this frame
            b = 1.0f;
            continue;
        }
        // The return stroke: blinding for a millisecond or two, then the channel
        // glowing with the continuing current for some tens of milliseconds.
        const float flash = std::exp(-dt / 0.004f);
        const float glow = 0.35f * std::exp(-dt / 0.06f);
        b = std::max(b, flash + glow);
    }
    return std::clamp(b, 0.0f, 1.0f);
}

} // namespace sandbox::weather
