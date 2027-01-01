#include "activities/Karts.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::activities {

namespace {
using V = glm::vec2;
constexpr float kG = 9.81f;

V catmull(V p0, V p1, V p2, V p3, float t)
{
    const float t2 = t * t, t3 = t2 * t;
    return 0.5f * ((2.0f * p1) + (-p0 + p2) * t + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2 + (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t3);
}

float cross2(V a, V b) { return a.x * b.y - a.y * b.x; }
float sq(float x) { return x * x; }

// Tyre: the share of the load it can push sideways at slip angle `a`.
float tyre(float a, float mu, float muSlide, float peak)
{
    const float x = std::abs(a);
    float f;
    if (x < peak) {
        const float u = x / peak;
        f = mu * u * (2.0f - u);
    } else {
        f = mu - (mu - muSlide) * std::min(1.0f, (x - peak) / 0.15f);
    }
    return a >= 0.0f ? f : -f;
}

uint32_t hash(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}
} // namespace

void KartTrack::finish()
{
    const size_t n = centre.size();
    curvature.assign(n, 0.0f);
    along.assign(n, 0.0f);
    length = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        // Over +-2 m: the 1 m points are too close for a clean circle through three of them.
        const V a = centre[(i + n - 2) % n], b = centre[i], c = centre[(i + 2) % n];
        const V d1 = b - a, d2 = c - b;
        const float l = std::max(1e-4f, glm::length(d1) * glm::length(d2) * glm::length(c - a));
        curvature[i] = 2.0f * cross2(d1, d2) / l;
        along[i] = length;
        length += glm::length(centre[(i + 1) % n] - b);
    }
}

int KartTrack::nearest(V p, int hint, float& offset, float& s) const
{
    const int n = int(centre.size());
    int best = hint;
    float bestD = 1e30f;
    const bool global = hint < 0;
    for (int k = global ? 0 : -25; global ? k < n : k <= 25; ++k) {
        const int i = global ? k : ((hint + k) % n + n) % n;
        const float d = glm::dot(p - centre[size_t(i)], p - centre[size_t(i)]);
        if (d < bestD)
            bestD = d, best = i;
    }
    const V a = centre[size_t(best)], b = centre[size_t((best + 1) % n)];
    const V t = glm::normalize(b - a);
    offset = cross2(t, p - a); // + left of the direction of travel
    s = along[size_t(best)] + glm::dot(p - a, t);
    return best;
}

V KartTrack::at(float s) const
{
    s = std::fmod(std::fmod(s, length) + length, length);
    const auto it = std::upper_bound(along.begin(), along.end(), s);
    const size_t i = size_t(std::max<std::ptrdiff_t>(0, (it - along.begin()) - 1));
    const V a = centre[i], b = centre[(i + 1) % centre.size()];
    return a + glm::normalize(b - a) * (s - along[i]);
}

float KartTrack::curvatureAt(float s) const
{
    s = std::fmod(std::fmod(s, length) + length, length);
    const auto it = std::upper_bound(along.begin(), along.end(), s);
    return curvature[size_t(std::max<std::ptrdiff_t>(0, (it - along.begin()) - 1))];
}

const KartTrack& kartTrack()
{
    static const KartTrack t = [] {
        KartTrack k;
        // Counter-clockwise from the start line on the bottom straight: the long right-hand climb, the
        // hairpin back into the infield, the uphill esses, the top sweeper, the double-apex back down
        // and the long left-side run home. About 225 m: it fills a city block (55 m square) wall to wall.
        const std::vector<V> pts = {{13, 4},  {25, 4},  {37, 4},  {45, 7},  {49, 14}, {47, 21}, {40, 23}, {31, 22}, {24, 18},
                                    {18, 17}, {14, 22}, {16, 29}, {24, 33}, {33, 34}, {41, 35}, {47, 39}, {48, 46}, {42, 50},
                                    {33, 49}, {25, 45}, {18, 44}, {11, 46}, {6, 42},  {4, 34},  {4, 21},  {4, 11},  {7, 5}};
        const size_t n = pts.size();
        std::vector<V> dense;
        for (size_t i = 0; i < n; ++i)
            for (int s = 0; s < 40; ++s)
                dense.push_back(catmull(pts[(i + n - 1) % n], pts[i], pts[(i + 1) % n], pts[(i + 2) % n], float(s) / 40.0f));
        // Resample at 1 m.
        k.centre.push_back(dense[0]);
        float carry = 0.0f;
        for (size_t i = 1; i <= dense.size(); ++i) {
            V a = dense[i - 1];
            const V b = dense[i % dense.size()];
            float seg = glm::length(b - a);
            while (carry + seg >= 1.0f) {
                const float need = 1.0f - carry;
                a = a + (b - a) * (need / seg);
                seg -= need;
                carry = 0.0f;
                k.centre.push_back(a);
            }
            carry += seg;
        }
        if (glm::length(k.centre.back() - k.centre.front()) < 0.5f)
            k.centre.pop_back();
        k.finish();
        return k;
    }();
    return t;
}

V Kart::forward() const { return {-std::sin(heading), std::cos(heading)}; }
V Kart::velocity() const
{
    const V f = forward(), left(-f.y, f.x);
    return f * speed + left * lateral;
}

KartRace::KartRace(int karts, KartSpec spec) : m_spec(spec)
{
    const KartTrack& t = kartTrack();
    // The grid: two by two behind the line, pole on the inside.
    for (int k = 0; k < karts; ++k) {
        Kart kart;
        const float s = -4.0f - float(k / 2) * 3.5f;
        const V p = t.at(s), ahead = t.at(s + 1.0f), dir = glm::normalize(ahead - p), left(-dir.y, dir.x);
        kart.pos = p + left * (k % 2 ? -1.3f : 1.3f);
        kart.heading = std::atan2(-dir.x, dir.y);
        float off;
        kart.hint = t.nearest(kart.pos, -1, off, kart.progress);
        kart.progress -= t.length; // behind the line: lap 0 starts when it's crossed
        kart.lapStart = 0.0f;
        m_karts.push_back(kart);
    }
}

KartControls KartRace::drive(int index, float skill, uint32_t seed) const
{
    const KartTrack& t = track();
    const Kart& k = m_karts[size_t(index)];
    const KartSpec& sp = m_spec;
    KartControls c;
    float off, s;
    t.nearest(k.pos, k.hint, off, s);
    const float v = std::max(0.0f, k.speed);
    // The line: a little toward the inside of what's coming, from the outside on the way in.
    const float look = 3.0f + v * 0.35f;
    const float kAhead = t.curvatureAt(s + look + 3.0f);
    const float lineOff = std::clamp(kAhead * 8.0f, -0.9f, 0.9f);
    const V target = t.at(s + look);
    const V tdir = glm::normalize(t.at(s + look + 1.0f) - target);
    const V aim = target + V(-tdir.y, tdir.x) * lineOff;
    const V to = aim - k.pos;
    const V f = k.forward();
    const float alpha = std::atan2(cross2(f, to), glm::dot(f, to)); // + to the left
    // Pure pursuit: the arc through the aim point, and the front-wheel angle that drives it.
    const float arc = 2.0f * std::sin(alpha) / std::max(1.0f, glm::length(to));
    float wheel = std::atan(arc * sp.wheelbase) * 1.15f; // a touch more: the solid axle pushes
    // Catching a slide: steer into it (the tail's going right, the wheel goes right), quicker the better they are.
    const float beta = std::atan2(k.lateral, std::max(v, 1.0f));
    wheel += beta * (0.6f + 0.5f * skill);
    // Wobble: a weaker driver saws at the wheel.
    wheel += (1.0f - skill) * 0.05f * std::sin(m_time * (1.3f + float(seed % 7) * 0.2f) + float(seed % 13));
    c.steer = std::clamp(-wheel / sp.maxSteer, -1.0f, 1.0f);
    // Speed: every bend in the next 25 m sets a limit, and so does stopping for it in time.
    const float grip = sp.muSlide * kG * (0.66f + 0.28f * skill);
    const float decel = 2.4f + 1.4f * skill; // m/s^2: a rear-brake kart stops at ~0.4 g before it locks
    float allowed = sp.topSpeed;
    for (float d = 0.0f; d < 25.0f; d += 1.0f) {
        const float kk = std::max(std::abs(t.curvatureAt(s + d)), 1e-3f);
        const float vb = std::sqrt(grip / kk);
        allowed = std::min(allowed, std::sqrt(vb * vb + 2.0f * decel * std::max(0.0f, d - 1.5f)));
    }
    if (std::abs(k.lateral) > 1.2f)
        allowed = std::min(allowed, v - 0.5f); // sideways: lift
    if (v > allowed + 0.3f) {
        // Brake, but only as hard as the rear tyres can take while they're also holding the corner:
        // braking into a turn on a rear-brake kart is how you spin it.
        const float nr = sp.mass * kG * sp.cgFront / sp.wheelbase;
        const float side = sp.mass * v * std::abs(k.yawRate) * sp.cgFront / sp.wheelbase;
        const float room = std::sqrt(std::max(0.0f, sq(0.8f * sp.mu * nr) - side * side));
        const float want = sp.mass * std::min(decel, (v - allowed) * 3.0f);
        c.brake = std::clamp(std::min(want, room) / sp.brakeForce, 0.0f, 1.0f);
    } else {
        c.throttle = v < allowed - 0.4f ? 1.0f : 0.35f;
        if (std::abs(beta) > 0.12f)
            c.throttle *= 0.4f; // gentle on the gas while the tail's out
    }
    return c;
}

void KartRace::stepKart(Kart& k, const KartControls& c, float h, int index, std::vector<KartEvent>& ev)
{
    const KartSpec& sp = m_spec;
    const float L = sp.wheelbase, a = sp.cgFront, b = L - a;
    // Steering: a rack that takes a moment to turn.
    const float want = -std::clamp(c.steer, -1.0f, 1.0f) * sp.maxSteer * (1.0f - std::min(0.5f, std::abs(k.speed) / 30.0f));
    k.steerAngle += std::clamp(want - k.steerAngle, -3.0f * h, 3.0f * h);
    const float d = k.steerAngle;
    const float v = std::abs(k.speed);
    // Longitudinal force at the rear axle.
    float fx = 0.0f;
    if (c.throttle > 0.0f && k.speed < sp.topSpeed)
        fx += c.throttle * std::min(sp.power / std::max(2.0f, k.speed), sp.mu * sp.mass * kG * a / L * 1.1f);
    if (c.brake > 0.0f && v > 0.05f) {
        // Rear brake only: past what the rear tyres hold it locks them, sliding at muSlide on the rear's load.
        const float rearStatic = sp.mass * kG * a / L;
        fx -= (k.speed > 0.0f ? 1.0f : -1.0f) * std::min(c.brake * sp.brakeForce, sp.muSlide * rearStatic);
    }
    fx -= (k.speed >= 0.0f ? 1.0f : -1.0f) * (sp.drag * k.speed * k.speed + sp.rolling * sp.mass * kG);
    if (v < 0.05f && c.throttle <= 0.0f)
        fx = 0.0f;
    // Loads, with weight transfer.
    const float ax = fx / sp.mass;
    const float nf = std::max(0.0f, sp.mass * kG * b / L - sp.mass * ax * sp.cgHeight / L);
    const float nr = std::max(0.0f, sp.mass * kG * a / L + sp.mass * ax * sp.cgHeight / L);
    if (v < 1.0f) {
        // Parking speed: rolls where the wheels point.
        k.speed += fx / sp.mass * h;
        if (k.speed < 0.0f && c.throttle >= 0.0f && c.brake > 0.0f)
            k.speed = 0.0f;
        k.lateral *= 0.8f;
        k.yawRate = k.speed * std::tan(d) / L;
    } else {
        const float af = std::atan2(k.lateral + a * k.yawRate, v) - d;
        const float ar = std::atan2(k.lateral - b * k.yawRate, v);
        const float ff = -tyre(af, sp.mu * 0.94f, sp.muSlide, sp.peakSlip) * nf; // the solid axle pushes the front wide a little
        // The rear's sideways grip is what's left of its friction circle after drive/brake.
        const float rearMax = std::sqrt(std::max(0.0f, sp.mu * sp.mu * nr * nr - fx * fx));
        float fr = -tyre(ar, sp.mu, sp.muSlide, sp.peakSlip) * nr;
        fr = std::clamp(fr, -rearMax, rearMax);
        const float iz = sp.mass * 0.3f;
        // The solid rear axle: both rear wheels turn at one speed, so in a turn the inside one
        // scrubs forward and the outside one back, a moment against the yaw. As cornering load
        // builds the chassis flexes and the inside rear lifts (what kart setups are tuned for),
        // and the moment fades: the kart pushes at a crawl and rotates at speed.
        const float slipAxle = k.yawRate * sp.rearTrack / (2.0f * std::max(v, 1.0f));
        const float ay = std::abs(k.speed * k.yawRate);
        const float lift = std::clamp(1.0f - ay / (0.6f * kG), 0.15f, 1.0f);
        const float wheelPull = std::clamp(12.0f * slipAxle, -sp.mu, sp.mu) * nr * 0.5f * lift;
        const float axleMoment = -wheelPull * sp.rearTrack;
        const float dvx = (fx - ff * std::sin(d)) / sp.mass + k.lateral * k.yawRate;
        const float dvy = (fr + ff * std::cos(d)) / sp.mass - k.speed * k.yawRate;
        const float dr = (a * ff * std::cos(d) - b * fr + axleMoment) / iz;
        k.speed += dvx * h;
        k.lateral += dvy * h;
        k.yawRate += dr * h;
        if (std::abs(ar) > sp.peakSlip * 1.6f && v > 6.0f && std::fmod(m_time, 0.25f) < h)
            ev.push_back({KartEvent::Skid, index, k.pos, std::min(1.0f, std::abs(ar))});
    }
    k.heading += k.yawRate * h;
    k.pos += k.velocity() * h;
    // The tyre walls.
    const KartTrack& t = track();
    float off, s;
    k.hint = t.nearest(k.pos, k.hint, off, s);
    const float edge = t.width * 0.5f - 0.5f;
    k.onWall = std::abs(off) > edge;
    if (k.onWall) {
        const V a0 = t.centre[size_t(k.hint)], a1 = t.centre[size_t((k.hint + 1) % t.centre.size())];
        const V tan = glm::normalize(a1 - a0), left(-tan.y, tan.x);
        const V n = left * (off > 0.0f ? 1.0f : -1.0f); // outward
        k.pos -= n * (std::abs(off) - edge);
        V vel = k.velocity();
        const float vn = glm::dot(vel, n);
        if (vn > 0.0f) {
            // An impulse: the tyres give back a quarter of the hit, and rubbing along them costs speed
            // by Coulomb friction on that impulse (so a graze barely slows you, a hit scrubs a lot).
            const float jn = vn * 1.25f;
            vel -= n * jn;
            const V vt = vel - n * glm::dot(vel, n);
            const float vtl = glm::length(vt);
            if (vtl > 1e-4f)
                vel -= vt / vtl * std::min(vtl, 0.6f * jn);
            const V f = k.forward(), l(-f.y, f.x);
            k.speed = glm::dot(vel, f);
            k.lateral = glm::dot(vel, l);
            k.yawRate *= std::max(0.0f, 1.0f - 0.15f * jn);
            if (vn > 1.0f)
                ev.push_back({KartEvent::Wall, index, k.pos, std::min(1.0f, vn / 8.0f)});
        }
    }
    // Stuck nose-in with no reverse: after a moment a marshal swings the kart back onto the line.
    if (std::abs(k.speed) < 0.4f && std::abs(off) > edge - 0.4f)
        k.stuck += h;
    else
        k.stuck = 0.0f;
    if (k.stuck > 2.5f) {
        const int n = int(t.centre.size());
        const V p0 = t.centre[size_t(k.hint)], p1 = t.centre[size_t((k.hint + 1) % n)];
        const V dir = glm::normalize(p1 - p0);
        k.pos = p0 + V(-dir.y, dir.x) * std::clamp(off, -1.0f, 1.0f);
        k.heading = std::atan2(-dir.x, dir.y);
        k.speed = k.lateral = k.yawRate = k.steerAngle = 0.0f;
        k.stuck = 0.0f;
        k.onWall = false;
        ev.push_back({KartEvent::Marshal, index, k.pos, 0.0f});
    }
    // Laps: progress, and a lap each time the line's crossed going forward.
    const float lapS = std::floor(k.progress / t.length);
    float total = lapS * t.length + s;
    if (total - k.progress < -t.length * 0.5f)
        total += t.length;
    else if (total - k.progress > t.length * 0.5f)
        total -= t.length;
    if (std::floor(total / t.length) > std::floor(k.progress / t.length) && total > 0.0f) {
        if (k.laps > 0 || k.progress > -t.length * 0.5f) {
            const float lap = m_time - k.lapStart;
            if (k.laps > 0) {
                k.lastLap = lap;
                k.bestLap = k.bestLap > 0.0f ? std::min(k.bestLap, lap) : lap;
            }
            ++k.laps;
            k.lapStart = m_time;
            ev.push_back({KartEvent::Lap, index, k.pos, lap});
        }
    }
    k.progress = total;
}

std::vector<KartEvent> KartRace::step(const std::vector<KartControls>& controls, float dt)
{
    std::vector<KartEvent> ev;
    const float h = 1.0f / 240.0f;
    for (float t = 0.0f; t < dt - 1e-6f; t += h) {
        const float hh = std::min(h, dt - t);
        m_time += hh;
        for (size_t i = 0; i < m_karts.size(); ++i)
            stepKart(m_karts[i], i < controls.size() ? controls[i] : KartControls{}, hh, int(i), ev);
        // Bumps: discs, a soft exchange along the line between them.
        for (size_t i = 0; i < m_karts.size(); ++i)
            for (size_t j = i + 1; j < m_karts.size(); ++j) {
                Kart &p = m_karts[i], &q = m_karts[j];
                const V d = q.pos - p.pos;
                const float dist = glm::length(d), min = m_spec.radius * 2.0f;
                if (dist >= min || dist < 1e-4f)
                    continue;
                const V n = d / dist;
                p.pos -= n * (min - dist) * 0.5f;
                q.pos += n * (min - dist) * 0.5f;
                const V vp = p.velocity(), vq = q.velocity();
                const float rel = glm::dot(vq - vp, n);
                if (rel < 0.0f) {
                    const V imp = n * rel * 0.5f * 1.3f;
                    auto set = [](Kart& k, V vel) {
                        const V f = k.forward(), l(-f.y, f.x);
                        k.speed = glm::dot(vel, f);
                        k.lateral = glm::dot(vel, l);
                    };
                    set(p, vp + imp);
                    set(q, vq - imp);
                    p.yawRate += 0.6f * cross2(p.forward(), n) * rel;
                    q.yawRate -= 0.6f * cross2(q.forward(), n) * rel;
                    if (-rel > 0.8f)
                        ev.push_back({KartEvent::Bump, int(i), (p.pos + q.pos) * 0.5f, std::min(1.0f, -rel / 5.0f)});
                }
            }
    }
    return ev;
}

std::vector<int> KartRace::order() const
{
    std::vector<int> o(m_karts.size());
    for (size_t i = 0; i < o.size(); ++i)
        o[i] = int(i);
    std::stable_sort(o.begin(), o.end(), [&](int a, int b) { return m_karts[size_t(a)].progress > m_karts[size_t(b)].progress; });
    return o;
}

} // namespace sandbox::activities
