#include "Driving.h"

#include <algorithm>
#include <cmath>

namespace sandbox::ai {

IdmParams idmCity(float speedLimit)
{
    IdmParams p;
    p.desiredSpeed = speedLimit;
    p.timeGap = 1.2f;
    p.minGap = 2.0f;
    p.accel = 1.6f;
    p.comfortBrake = 2.2f;
    return p;
}

IdmParams idmFreeway(float speedLimit)
{
    IdmParams p;
    p.desiredSpeed = speedLimit;
    p.timeGap = 1.4f;
    p.minGap = 2.5f;
    p.accel = 1.2f;
    p.comfortBrake = 2.0f;
    return p;
}

IdmParams idmTruck(float speedLimit)
{
    IdmParams p;
    p.desiredSpeed = std::min(speedLimit, 25.0f);
    p.timeGap = 1.9f;
    p.minGap = 3.5f;
    p.accel = 0.7f;
    p.comfortBrake = 1.5f;
    return p;
}

float idmDesiredGap(const IdmParams& p, float speed, float closing)
{
    const float v = std::max(speed, 0.0f);
    return p.minGap + std::max(0.0f, v * p.timeGap + v * closing / (2.0f * std::sqrt(p.accel * p.comfortBrake)));
}

float idmFree(const IdmParams& p, float speed)
{
    const float v0 = std::max(p.desiredSpeed, 0.1f);
    const float ratio = std::max(speed, 0.0f) / v0;
    if (ratio > 1.0f)
        return -p.comfortBrake * (1.0f - std::pow(1.0f / ratio, p.delta)); // over the limit: ease off gently
    return p.accel * (1.0f - std::pow(ratio, p.delta));
}

float idmAccel(const IdmParams& p, float speed, float gap, float leadSpeed)
{
    const float free = idmFree(p, speed);
    if (gap > 1e5f)
        return free;
    const float s = std::max(gap, 0.05f);
    const float sStar = idmDesiredGap(p, speed, speed - leadSpeed);
    const float interaction = -p.accel * (sStar / s) * (sStar / s);
    // Never more than an emergency stop (a car's tyres can do ~9 m/s^2).
    return std::max(free + interaction, -9.0f);
}

float mobilIncentive(const MobilParams& p, const LaneChangeView& v)
{
    // Safety: the new follower mustn't have to brake harder than b_safe.
    if (v.newFollowerAfter < -p.safeBrake)
        return -1e9f;
    const float mine = v.meAfter - v.meNow;
    const float others = (v.newFollowerAfter - v.newFollowerNow) + (v.oldFollowerAfter - v.oldFollowerNow);
    const float bias = v.toRight ? p.keepRightBias : -p.keepRightBias;
    return mine + p.politeness * others - p.threshold + bias;
}

float purePursuit(float alpha, float wheelbase, float lookAhead)
{
    return std::atan(2.0f * wheelbase * std::sin(alpha) / std::max(lookAhead, 0.5f));
}

float lookAheadFor(float speed, float k, float minimum, float maximum)
{
    return std::clamp(k * std::abs(speed) + minimum, minimum, maximum);
}

} // namespace sandbox::ai
