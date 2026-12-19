#include "buildings/Elevator.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace sandbox::buildings {

namespace {

constexpr float kArrive = 0.004f;    // metres from the landing that count as level
constexpr float kCreep = 0.06f;      // m/s: the last few centimetres

} // namespace

ElevatorBank::ElevatorBank(std::string name, std::vector<ElevatorStop> stops, int cars, const ElevatorMotion& motion)
    : m_name(std::move(name)), m_stops(std::move(stops)), m_motion(motion)
{
    m_cars.resize(size_t(std::max(cars, 1)));
    for (size_t i = 0; i < m_cars.size(); ++i) {
        ElevatorCar& c = m_cars[i];
        // Cars start spread over the stops: one at the bottom, the next at the top...
        c.at = (i % 2 == 0 || m_stops.size() < 2) ? 0 : int(m_stops.size()) - 1;
        c.y = m_stops.empty() ? 0.0f : m_stops[size_t(c.at)].y;
        c.calls.assign(m_stops.size(), 0);
    }
}

int ElevatorBank::stopNear(float y) const
{
    int best = 0;
    float bd = std::numeric_limits<float>::max();
    for (size_t i = 0; i < m_stops.size(); ++i) {
        const float d = std::abs(m_stops[i].y - y);
        if (d < bd) {
            bd = d;
            best = int(i);
        }
    }
    return best;
}

bool ElevatorBank::levelAt(int c, int stop) const
{
    const ElevatorCar& car = m_cars[size_t(c)];
    return car.state != CarState::Moving && std::abs(car.y - m_stops[size_t(stop)].y) < 0.02f;
}

int ElevatorBank::callAt(int stop)
{
    if (stop < 0 || stop >= int(m_stops.size()))
        return 0;
    // A car already standing there opens (or keeps open) its doors.
    for (size_t i = 0; i < m_cars.size(); ++i) {
        ElevatorCar& c = m_cars[i];
        if (c.state != CarState::Moving && c.at == stop && levelAt(int(i), stop)) {
            if (c.state == CarState::Idle || c.state == CarState::Closing)
                c.state = CarState::Opening;
            c.openFor = 0.0f;
            return int(i);
        }
    }
    // One already on its way there.
    for (size_t i = 0; i < m_cars.size(); ++i)
        if (m_cars[i].calls[size_t(stop)])
            return int(i);
    // Else the nearest free car, then the nearest of any.
    int best = -1;
    float bd = std::numeric_limits<float>::max();
    for (int pass = 0; pass < 2 && best < 0; ++pass)
        for (size_t i = 0; i < m_cars.size(); ++i) {
            const ElevatorCar& c = m_cars[i];
            const bool free = c.state == CarState::Idle && std::none_of(c.calls.begin(), c.calls.end(), [](uint8_t x) { return x != 0; });
            if (pass == 0 && !free)
                continue;
            const float d = std::abs(c.y - m_stops[size_t(stop)].y);
            if (d < bd) {
                bd = d;
                best = int(i);
            }
        }
    if (best < 0)
        best = 0;
    m_cars[size_t(best)].calls[size_t(stop)] = 1;
    return best;
}

void ElevatorBank::press(int ci, int stop, bool wait)
{
    if (stop < 0 || stop >= int(m_stops.size()))
        return;
    ElevatorCar& c = m_cars[size_t(ci)];
    if (c.state != CarState::Moving && c.at == stop && levelAt(ci, stop)) {
        // Already here: open up.
        if (c.state != CarState::Open)
            c.state = CarState::Opening;
        c.openFor = 0.0f;
        return;
    }
    c.calls[size_t(stop)] = 1;
    if (!wait && (c.state == CarState::Open || c.state == CarState::Opening) && !c.hold)
        c.openFor = m_motion.dwell; // the rider chose: shut the doors now
}

void ElevatorBank::arriveNow(int ci)
{
    ElevatorCar& c = m_cars[size_t(ci)];
    if (c.state != CarState::Moving || c.target < 0)
        return;
    const float to = m_stops[size_t(c.target)].y;
    c.travelled += std::abs(to - c.y);
    c.y = to;
    c.v = c.a = 0.0f;
    c.at = c.target;
    c.calls[size_t(c.at)] = 0;
    c.target = -1;
    c.state = CarState::Opening;
}

int ElevatorBank::nextTarget(const ElevatorCar& c) const
{
    // Keep going the way it was going if there's a call ahead; else the nearest call.
    const float dir = c.v > 0.01f ? 1.0f : c.v < -0.01f ? -1.0f : 0.0f;
    int best = -1;
    float bd = std::numeric_limits<float>::max();
    for (int pass = 0; pass < 2 && best < 0; ++pass)
        for (size_t i = 0; i < m_stops.size(); ++i) {
            if (!c.calls[i])
                continue;
            const float d = m_stops[i].y - c.y;
            if (pass == 0 && dir != 0.0f && d * dir < 0.0f)
                continue;
            if (std::abs(d) < bd) {
                bd = std::abs(d);
                best = int(i);
            }
        }
    return best;
}

void ElevatorBank::stepMotion(ElevatorCar& c, float dt) const
{
    const float to = m_stops[size_t(c.target)].y;
    const float d = to - c.y;
    const float dir = d >= 0.0f ? 1.0f : -1.0f;
    const float A = m_motion.accel, J = m_motion.jerk;
    // The fastest it may go this far from the landing and still stop smoothly:
    // braking distance with a jerk-limited ramp into the deceleration is
    // v^2 / 2A + v A / 2J; solve that for v.
    const float dist = std::abs(d);
    const float b = A / (2.0f * J);
    auto allowedAt = [&](float x) {
        x = std::max(x, 0.0f);
        float v = A * (-b + std::sqrt(b * b + 2.0f * x / A));
        return std::min(v * 0.97f, m_motion.maxSpeed);
    };
    float allowed = allowedAt(dist);
    if (dist > kArrive)
        allowed = std::max(allowed, kCreep);
    const float vWant = dir * allowed;
    // Feed forward how the allowed speed itself changes as the car closes in
    // (so the braking eases off to nothing at the landing), plus a correction.
    const float ahead = std::abs(c.v) * dt;
    const float aFeed = dir * (allowedAt(dist - ahead) - allowedAt(dist)) / dt * (c.v * dir > 0.0f ? 1.0f : 0.0f);
    const float aWant = std::clamp(aFeed + (vWant - c.v) * (J / A) * 1.6f, -A, A);
    const float da = std::clamp(aWant - c.a, -J * dt, J * dt);
    c.a += da;
    float nv = c.v + c.a * dt;
    // Don't overshoot the speed wanted on the way down to it (avoids hunting at cruise).
    if ((vWant - c.v) * (vWant - nv) < 0.0f && std::abs(vWant) >= m_motion.maxSpeed * 0.999f) {
        nv = vWant;
        c.a = 0.0f;
    }
    float ny = c.y + 0.5f * (c.v + nv) * dt;
    // Level with the landing.
    if ((to - ny) * dir <= kArrive && std::abs(nv) <= kCreep * 2.0f + 0.05f) {
        ny = to;
        nv = 0.0f;
        c.a = 0.0f;
    } else if ((to - ny) * dir < 0.0f) {
        ny = to; // never past the landing
        nv = 0.0f;
        c.a = 0.0f;
    }
    c.travelled += std::abs(ny - c.y);
    c.y = ny;
    c.v = nv;
}

void ElevatorBank::update(float dt)
{
    if (dt <= 0.0f)
        return;
    for (ElevatorCar& c : m_cars) {
        switch (c.state) {
        case CarState::Idle: {
            const int t = nextTarget(c);
            if (t < 0)
                break;
            if (t == c.at && std::abs(c.y - m_stops[size_t(t)].y) < 0.02f) {
                c.calls[size_t(t)] = 0;
                c.state = CarState::Opening;
                c.openFor = 0.0f;
            } else {
                c.target = t;
                c.state = CarState::Moving;
            }
            break;
        }
        case CarState::Moving:
            if (c.target < 0) {
                c.state = CarState::Idle;
                break;
            }
            stepMotion(c, dt);
            if (c.y == m_stops[size_t(c.target)].y && c.v == 0.0f) {
                c.at = c.target;
                c.calls[size_t(c.at)] = 0;
                c.target = -1;
                c.state = CarState::Opening;
                c.openFor = 0.0f;
            }
            break;
        case CarState::Opening:
            c.door = std::min(1.0f, c.door + dt / m_motion.doorTime);
            if (c.door >= 1.0f) {
                c.state = CarState::Open;
                c.openFor = std::min(c.openFor, m_motion.dwell); // a choice made while opening still counts
            }
            break;
        case CarState::Open:
            c.openFor += dt;
            if (c.hold)
                c.openFor = std::min(c.openFor, m_motion.dwell - 1.0f);
            if (c.openFor >= m_motion.dwell)
                c.state = CarState::Closing;
            break;
        case CarState::Closing:
            c.door = std::max(0.0f, c.door - dt / m_motion.doorTime);
            if (c.hold)
                c.state = CarState::Opening;
            else if (c.door <= 0.0f)
                c.state = CarState::Idle;
            break;
        }
    }
}

float ElevatorBank::rideTime(int from, int to) const
{
    ElevatorBank copy(m_name, m_stops, 1, m_motion);
    ElevatorCar& c = copy.m_cars[0];
    c.at = from;
    c.y = m_stops[size_t(from)].y;
    c.target = to;
    c.state = CarState::Moving;
    const float dt = 1.0f / 120.0f;
    float t = 0.0f;
    while (c.state == CarState::Moving && t < 600.0f) {
        copy.stepMotion(c, dt);
        t += dt;
        if (c.y == m_stops[size_t(to)].y && c.v == 0.0f)
            break;
    }
    return t;
}

} // namespace sandbox::buildings
