#include "hud/ScreenMoments.h"

#include <algorithm>
#include <cmath>

namespace sandbox::hud {

float LandingDetector::feed(float vy, float dt)
{
    float hit = 0.0f;
    if (m_have && dt > 0.0f) {
        // Falling at least `threshold` last frame, and most of that speed gone now.
        const float falling = -m_prev;
        if (falling >= threshold && vy - m_prev > falling * 0.6f)
            hit = falling;
    }
    if (dt > 0.0f) {
        m_prev = vy;
        m_have = true;
    }
    return hit;
}

void ScreenMoments::landing(float speed, float threshold)
{
    if (speed <= 0.0f)
        return;
    // Just over the line: a light one. Twice the threshold: the full flash.
    const float s = std::clamp((speed - threshold) / std::max(threshold, 1.0f) + 0.4f, 0.4f, 1.0f);
    // A second landing while one plays keeps the stronger.
    if (m_landingLeft <= 0.0f || s >= landingStrength() * (m_landingLeft / kLandingSeconds)) {
        m_landingStrength = s;
        m_landingLeft = kLandingSeconds;
    }
}

void ScreenMoments::step(float dt) { m_landingLeft = std::max(0.0f, m_landingLeft - std::max(dt, 0.0f)); }

void ScreenMoments::apply(redline::ScreenEffects& fx, bool reduceMotion) const
{
    if (m_landingLeft <= 0.0f)
        return;
    const float age = kLandingSeconds - m_landingLeft;
    const float s = m_landingStrength;
    const float settle = 1.0f - age / kLandingSeconds;
    const float tail = settle * settle;               // fringe and tint fade out over the 1.2 s
    const float frame = std::exp(-age / 0.045f);      // the one blown-out frame (gone in ~0.15 s)
    const float flash = s * (reduceMotion ? 0.35f : 0.9f) * frame + s * 0.08f * tail;
    fx.flash = std::max(fx.flash, flash);
    if (!reduceMotion)
        fx.fringe = std::max(fx.fringe, s * (0.25f + 0.75f * frame) * tail);
    // Teal: the blown frame leans cyan, then settles back.
    const float t = s * 0.45f * tail;
    if (t > fx.tintAmount) {
        fx.tint = {0.82f, 1.04f, 1.08f};
        fx.tintAmount = t;
    }
}

} // namespace sandbox::hud
