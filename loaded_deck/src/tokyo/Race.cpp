#include "Race.h"

#include <redline/Log.h>

#include <algorithm>
#include <functional>
#include <queue>

namespace deck::tokyo {

namespace {
constexpr float kNode = 2.0f; // metres between the course's points
glm::vec2 rightOf(glm::vec2 t) { return {-t.y, t.x}; }
float headingOf(const glm::quat& q)
{
    const glm::vec3 f = q * glm::vec3(0, 0, 1);
    return std::atan2(f.x, f.z);
}
// Evenly spaced, with the corners of the survey eased by a few metres.
std::vector<glm::vec2> even(const Way& w, float from, float to, int ease)
{
    std::vector<glm::vec2> p;
    const int n = std::max(2, int((to - from) / kNode + 0.5f));
    for (int i = 0; i <= n; ++i)
        p.push_back(w.at(glm::mix(from, to, float(i) / float(n))));
    for (int k = 0; k < ease; ++k) {
        std::vector<glm::vec2> q = p;
        for (size_t i = 1; i + 1 < p.size(); ++i)
            q[i] = (p[i - 1] + p[i] * 2.0f + p[i + 1]) * 0.25f;
        p = q;
    }
    return p;
}
} // namespace

size_t Course::index(float s) const
{
    const auto i = std::lower_bound(mid.along.begin(), mid.along.end(), s) - mid.along.begin();
    return std::min(size_t(i), mid.points.size() - 1);
}
float Course::room(float s, float side) const { return (side < 0.0f ? left : right)[index(s)]; }

glm::vec2 Course::at(float s, float off, glm::vec2* dir) const
{
    glm::vec2 t;
    const glm::vec2 p = mid.at(s, &t);
    if (dir)
        *dir = t;
    return p + rightOf(t) * off;
}

float Course::locate(glm::vec2 p, float s0, float* off, float behind, float ahead) const
{
    const size_t hi = std::max<size_t>(index(s0 + ahead), 1), lo = std::min(index(s0 - behind), hi - 1);
    float best = 1e18f, s = s0, o = 0.0f;
    for (size_t i = lo; i < hi; ++i) {
        const glm::vec2 a = mid.points[i], d = mid.points[i + 1] - a;
        const float u = std::clamp(glm::dot(p - a, d) / glm::dot(d, d), 0.0f, 1.0f);
        const glm::vec2 r = p - (a + d * u);
        if (const float q = glm::dot(r, r); q < best) {
            best = q;
            s = mid.along[i] + u * (mid.along[i + 1] - mid.along[i]);
            o = std::sqrt(q) * (glm::dot(r, rightOf(d)) < 0.0f ? -1.0f : 1.0f);
        }
    }
    if (off)
        *off = o;
    return s;
}

float Course::find(glm::vec2 p, float* off) const { return locate(p, 0.0f, off, 0.0f, mid.length()); }

void Course::prepare()
{
    const int n = int(mid.points.size());
    line.assign(size_t(n), 0.0f);
    bend.assign(size_t(n), 0.0f);
    std::vector<glm::vec2> side(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) {
        glm::vec2 t;
        mid.at(mid.along[size_t(i)], &t);
        side[size_t(i)] = rightOf(t);
    }
    // The line that bends least inside the kerbs, found coarse to fine: every point is
    // pulled to where its neighbours would have a bent spring lie.
    constexpr float kSide = 1.15f; // half a car and a hand's breadth
    auto held = [&](int i, float o) {
        const float l = -std::max(0.0f, left[size_t(i)] - kSide), r = std::max(0.0f, right[size_t(i)] - kSide);
        return std::clamp(o, l, r);
    };
    auto point = [&](int i) { return mid.points[size_t(i)] + side[size_t(i)] * line[size_t(i)]; };
    for (int step : {16, 8, 4, 2, 1}) {
        for (int round = 0; round < 400; ++round)
            for (int i = 2 * step; i + 2 * step < n; i += step) {
                const glm::vec2 to = (4.0f * (point(i - step) + point(i + step)) - point(i - 2 * step) - point(i + 2 * step)) / 6.0f;
                line[size_t(i)] = held(i, glm::mix(line[size_t(i)], glm::dot(to - mid.points[size_t(i)], side[size_t(i)]), 1.3f));
            }
        for (int i = 0; i < n; ++i)
            if (const int a = i / step * step, b = std::min(a + step, n - 1); i != a && b > a)
                line[size_t(i)] = held(i, glm::mix(line[size_t(a)], line[size_t(b)], float(i - a) / float(b - a)));
    }
    for (int i = 3; i + 3 < n; ++i) {
        const glm::vec2 a = point(i) - point(i - 3), b = point(i + 3) - point(i);
        const float turn = std::atan2(a.x * b.y - a.y * b.x, glm::dot(a, b));
        bend[size_t(i)] = turn / std::max(0.5f * (glm::length(a) + glm::length(b)), 0.1f);
    }
}

glm::vec3 Course::grid(int place, float* yaw) const
{
    glm::vec2 t;
    const float s = start - 5.0f - 7.5f * float(place / 2) - (place % 2 ? 2.0f : 0.0f);
    const float half = std::min(2.1f, 0.5f * std::min(room(s, -1.0f), room(s, 1.0f)));
    const glm::vec2 p = at(s, place % 2 ? half : -half, &t);
    if (yaw)
        *yaw = std::atan2(t.x, t.y);
    return {p.x, ground, p.y};
}

Course shibaCourse(const Expressway& road)
{
    Course c;
    c.id = "shiba";
    c.bikes = true;
    c.ground = kDeck[0];
    auto put = [&](glm::vec2 q, float l, float r) {
        if (c.mid.points.empty() || glm::distance(c.mid.points.back(), q) > 0.5f) {
            c.mid.add(q);
            c.left.push_back(l);
            c.right.push_back(r);
        }
    };
    const float in = road.merge() + 24.0f, tip = road.turn();
    for (const glm::vec2& q : even(road.out(), in, tip, 0))
        put(q, Expressway::kClear, Expressway::kClear);
    // Round the end of the barrier: a half circle from one deck to the other.
    glm::vec2 t;
    const glm::vec2 a = road.out().at(tip, &t);
    const float home = road.back().nearest(a);
    const glm::vec2 b = road.back().at(home), m = (a + b) * 0.5f, r = (b - a) * 0.5f;
    const float wide = glm::length(r);
    for (int k = 1; k < 12; ++k) {
        const float u = float(k) / 12.0f * kPi;
        put(m - r * std::cos(u) + t * wide * std::sin(u), Expressway::kClear, std::max(1.2f, wide - 1.0f));
    }
    const float flag = road.back().nearest(road.out().at(in + 46.0f)), last = std::min(road.back().length() - 30.0f, flag + 330.0f);
    for (const glm::vec2& q : even(road.back(), home, last, 0))
        put(q, Expressway::kClear, Expressway::kClear);
    c.start = 46.0f;
    c.finish = c.mid.length() - (last - flag);
    c.prepare();
    return c;
}

Course ginzaCourse(const City& city, const Network& net, int laps)
{
    Course c;
    c.id = "ginza";
    // The avenues as the traffic runs them, from corner to corner.
    const glm::vec2 corners[] = {{2, 29}, {195, 220}, {-78, 492}, {-202, 560}, {-408, 548}, {-347, 435}, {-6, 39}, {2, 29}};
    auto node = [&](glm::vec2 p) {
        int best = 0;
        float d = 1e9f;
        for (int i = 0; i < int(net.nodes.size()); ++i)
            if (const float q = glm::distance(net.nodes[size_t(i)].at, p); !net.nodes[size_t(i)].out.empty() && q < d) {
                d = q;
                best = i;
            }
        return best;
    };
    Way loop;
    for (size_t k = 0; k + 1 < std::size(corners); ++k) {
        const int a = node(corners[k]), b = node(corners[k + 1]);
        std::vector<float> cost(net.nodes.size(), 1e9f);
        std::vector<int> by(net.nodes.size(), -1);
        std::priority_queue<std::pair<float, int>, std::vector<std::pair<float, int>>, std::greater<>> q;
        cost[size_t(a)] = 0.0f;
        q.push({0.0f, a});
        while (!q.empty()) {
            const auto [d, n] = q.top();
            q.pop();
            if (n == b)
                break;
            if (d > cost[size_t(n)])
                continue;
            for (int i : net.nodes[size_t(n)].out) {
                const Arc& w = net.arcs[size_t(i)];
                if (w.cls > 2)
                    continue;
                if (const float to = d + w.length; to < cost[size_t(w.to)]) {
                    cost[size_t(w.to)] = to;
                    by[size_t(w.to)] = i;
                    q.push({to, w.to});
                }
            }
        }
        std::vector<int> way;
        for (int n = b; n != a && by[size_t(n)] >= 0; n = net.arcs[size_t(by[size_t(n)])].from)
            way.push_back(by[size_t(n)]);
        if (way.empty() && a != b)
            redline::log::error("The Ginza course is broken after corner " + std::to_string(k));
        for (auto i = way.rbegin(); i != way.rend(); ++i)
            for (const glm::vec2& p : net.arcs[size_t(*i)].points)
                loop.add(p);
    }
    // Begun half way up the main street, so that the join is nowhere near a corner; and laid end to end.
    const float lap = loop.length(), from = loop.nearest({-150.0f, 212.0f}), before = 60.0f, after = 260.0f;
    Way all;
    for (float s = from - before; s < from + lap * float(laps) + after; s += kNode)
        all.add(loop.at(std::fmod(s + lap, lap)));
    for (const glm::vec2& p : even(all, 0.0f, all.length(), 5))
        c.mid.add(p);
    // Room: out to the kerb, or whatever stands in the road.
    auto open = [&](glm::vec2 p) {
        if (city.groundAt(p) != 0)
            return false;
        for (float x : {-1.0f, 1.0f})
            for (float z : {-1.0f, 1.0f})
                if (const City::Cell* cell = city.cellFor(p + glm::vec2(x, z) * 3.0f))
                    for (const City::Block& b : cell->blocks)
                        if (b.low < 1.4f) {
                            const glm::vec2 d = p - b.at, x2(std::cos(b.yaw), -std::sin(b.yaw)), z2(std::sin(b.yaw), std::cos(b.yaw));
                            if (std::abs(glm::dot(d, x2)) < b.half.x + 0.35f && std::abs(glm::dot(d, z2)) < b.half.y + 0.35f)
                                return false;
                        }
        return true;
    };
    for (size_t i = 0; i < c.mid.points.size(); ++i)
        for (float side : {-1.0f, 1.0f}) {
            float r = 0.0f;
            while (r < 5.4f && open(c.at(c.mid.along[i], side * (r + 0.3f))))
                r += 0.3f;
            (side < 0.0f ? c.left : c.right).push_back(r);
        }
    // Narrow places are seen coming, and a gap between two obstacles isn't a way through.
    for (auto* room : {&c.left, &c.right}) {
        const std::vector<float> was = *room;
        for (size_t i = 0; i < was.size(); ++i)
            for (size_t k = i > 4 ? i - 4 : 0; k < std::min(was.size(), i + 5); ++k)
                (*room)[i] = std::min((*room)[i], was[k]);
    }
    c.start = before;
    c.lap = lap;
    c.finish = before + lap * float(laps);
    c.prepare();
    return c;
}

const std::vector<Racer>& racers()
{
    using M = Model;
    static const std::vector<Racer> all = {
        // On twins, up at Shiba.
        {"Hanai", "the clinic director's son. A new machine every spring", true, M::Scooter, 1, 1.16f, 1.03f, 0.88f, 0.050f, 5, 0.273f},
        {"Tobe", "a garage hand. Built his from two wrecks", true, M::Scooter, 0, 1.08f, 1.05f, 0.94f, 0.035f, 13, 0.517f},
        {"Reiko", "pours coffee at the Blue Door until ten", true, M::Scooter, 2, 1.00f, 1.02f, 0.96f, 0.040f, 17, 0.067f},
        {"Telegram Goro", "brings your bad news by day, and faster", true, M::Scooter, 0, 1.02f, 1.00f, 0.92f, 0.060f, 15, 0.030f},
        {"Big Sugi", "hauls fish. Doesn't lift, and doesn't bounce", true, M::Scooter, 1, 1.12f, 0.98f, 0.97f, 0.105f, 13, 0.113f},
        // In cars, round Ginza.
        {"Johnny Kano", "sings on the wireless, and drives like it", false, M::Sedan, 2, 1.40f, 1.02f, 0.86f, 0.080f, 6, 0.2f},
        {"Matsui", "drives a cab. This is how he drives it", false, M::Taxi, 2, 1.95f, 1.03f, 0.92f, 0.045f, 13, 0.2f},
        {"Section Chief Ono", "the company's car. The company is asleep", false, M::Sedan, 1, 1.30f, 1.03f, 0.90f, 0.040f, 7, 0.2f},
        {"Shimada", "turns cars over for the pictures", false, M::Sedan, 0, 1.25f, 1.00f, 0.95f, 0.095f, 4, 0.2f},
        {"Tofu Kenji", "the beancurd round, with something odd under the floor", false, M::KeiVan, 0, 3.40f, 1.06f, 0.93f, 0.060f, 15, 0.2f},
    };
    return all;
}

Race::Race(redline::physics::PhysicsWorld& physics, const Garage& garage, const Course& course, const std::vector<int>& field, bool you, uint64_t seed, float wet)
    : m_physics(physics), m_course(course), m_rng(seed), m_you(you)
{
    for (size_t i = 0; i < field.size() + (you ? 1 : 0); ++i) {
        Runner r;
        float yaw = 0.0f;
        const glm::vec3 at = course.grid(int(i), &yaw);
        r.at = at;
        r.turn = glm::angleAxis(yaw, glm::vec3(0, 1, 0));
        r.s = course.locate({at.x, at.z}, course.start, &r.off, course.start, 5.0f);
        r.want = r.off;
        r.place = int(i) + 1;
        if (i < field.size()) {
            r.racer = field[i];
            const Racer& who = racers()[size_t(field[i])];
            float grip = 0.0f;
            if (who.rides) {
                Motorbike::Tune tune;
                tune.power = who.power;
                tune.grip = who.grip;
                grip = 0.98f * who.grip;
                r.length = 2.0f;
                r.width = 0.62f;
                r.bike = std::make_unique<Motorbike>(physics, at + glm::vec3(0, 0.03f, 0), yaw, tune);
            } else {
            redline::physics::VehicleSettings v = garage.driving(who.model);
            // What a back-street garage does to it: more engine, harder springs, better tyres.
            v.engineTorque *= who.power;
            v.redlineRpm *= 1.18f;
            v.shiftUpRpm *= 1.20f;
            v.shiftTime *= 0.7f;
            v.finalDrive *= who.model == Model::KeiVan ? 0.70f : 0.92f; // (a van's is for hills and beancurd)
            v.frontGrip *= who.grip * 1.04f;
            v.rearGrip *= who.grip * 1.07f;
            v.brakeTorque *= 1.25f;
            v.frontSpringHz *= 1.22f;
            v.rearSpringHz *= 1.22f;
            v.antiRollStiffness *= 1.8f;
            v.centerOfMassHeight *= 0.86f;
            const Garage::Spec& sp = Garage::spec(who.model);
            r.length = sp.size.z;
            r.width = sp.size.x;
            r.car = std::make_unique<redline::physics::Vehicle>(physics, v, at + glm::vec3(0, 0.05f, 0), r.turn);
            r.car->afterPhysics();
            grip = (v.frontGrip + v.rearGrip) * 0.5f;
            }
            // How they feel tonight.
            const float mood = (m_rng.unit() + m_rng.unit() + m_rng.unit() - 1.5f) * 1.4f;
            r.dare = who.skill * (1.0f + who.wild * mood);
            r.asleep = m_rng.range(0.12f, 0.45f) * (1.0f + 4.0f * who.wild);
            // How fast they mean to be at every point: the corner, and the braking before it.
            const float mu = (r.bike ? 0.70f : 0.84f) * grip * (1.0f - 0.26f * wet);
            r.limit.resize(course.bend.size());
            float noise = 0.0f;
            for (size_t k = 0; k < r.limit.size(); ++k) {
                if (k % 40 == 0) // each corner is taken a little differently
                    noise = (m_rng.unit() + m_rng.unit() - 1.0f) * who.wild;
                const float hold = mu * r.dare * (1.0f + noise);
                r.limit[k] = std::min(70.0f, std::sqrt(hold * kG / std::max(std::abs(course.bend[k]), 1e-4f)));
            }
            const float brake = 0.62f * mu * r.dare * kG;
            for (size_t k = r.limit.size() - 1; k-- > 0;)
                r.limit[k] = std::min(r.limit[k], std::sqrt(r.limit[k + 1] * r.limit[k + 1] + 2.0f * brake * (course.mid.along[k + 1] - course.mid.along[k])));
        }
        m_runners.push_back(std::move(r));
    }
}

Race::~Race() = default;

void Race::go()
{
    if (m_phase == Phase::Grid)
        m_phase = Phase::Running;
}

void Race::giveUp()
{
    if (m_you)
        m_runners.back().out = true;
}

void Race::think(size_t me, float dt, float wet, const std::vector<Other>& others)
{
    Runner& r = m_runners[me];
    redline::physics::DriverInput in;
    const float v = r.state().forwardSpeed;
    if (r.car)
        for (int k = 0; k < 4; ++k)
            r.car->setWheelSurface(k, {1.0f - 0.26f * wet, 0.0f});
    auto put = [&] {
        if (r.car)
            r.car->drive(in, dt);
        else
            r.bike->drive(in, dt, wet);
    };
    if (r.bike && r.bike->fallen()) {
        // Up again, if they and it are fit to; the second time they sit on the wall and watch.
        put();
        if (r.falls == 0) {
            ++r.falls;
            if (r.time < 0.0f && m_rng.unit() < 0.3f)
                r.out = true;
        } else if (!r.out && r.bike->down() > 3.4f && glm::length(r.velocity) < 1.0f) {
            if (r.falls > 1) {
                r.out = true;
                return;
            }
            ++r.falls;
            float yaw = 0.0f;
            glm::vec2 t;
            const glm::vec2 p = m_course.at(r.s, std::clamp(r.off, -m_course.room(r.s, -1.0f) + 0.7f, m_course.room(r.s, 1.0f) - 0.7f), &t);
            yaw = std::atan2(t.x, t.y);
            r.bike->lift({p.x, m_course.ground + 0.03f, p.y}, yaw);
            r.want = r.off;
        }
        return;
    }
    const bool home = r.time >= 0.0f;
    if (m_phase == Phase::Grid || r.out || m_clock < r.asleep) {
        in.handbrake = true;
        if (r.bike && !r.out && m_phase == Phase::Grid) // they can't keep their wrists still
            in.throttle = std::max(0.0f, std::sin(m_grid * (2.0f + 0.4f * float(me)) + float(me) * 1.7f)) * 0.7f;
        put();
        return;
    }
    // Where to be, across the road: the line, unless somebody has it.
    const float look = r.bike ? 2.5f + std::max(v, 0.0f) * glm::mix(0.40f, 0.85f, glm::smoothstep(5.0f, 18.0f, v)) : 4.0f + std::max(v, 0.0f) * 0.42f;
    const float half = r.width * 0.5f + (r.bike ? 0.45f : 0.18f);
    auto held = [&](float s, float o) { return std::clamp(o, -std::max(0.0f, m_course.room(s, -1.0f) - half), std::max(0.0f, m_course.room(s, 1.0f) - half)); };
    float want = held(r.s + look, m_course.line[m_course.index(r.s + look)]);
    float limit = r.limit[m_course.index(r.s + std::max(v, 0.0f) * (r.bike ? 0.35f : 0.12f))];
    if (home) { // run on, and pull up one behind another
        const float stop = m_course.mid.length() - 16.0f - 9.0f * float(r.place);
        limit = std::min(std::min(limit, 24.0f), std::sqrt(std::max(0.0f, 2.0f * 2.6f * (stop - r.s))));
        want = held(r.s + look, -1.6f);
    }
    struct Near { float ds, off, v, half, len; };
    std::vector<Near> near;
    for (size_t i = 0; i < m_runners.size(); ++i)
        if (const Runner& o = m_runners[i]; i != me && std::abs(o.s - r.s) < 75.0f && glm::distance(o.at, r.at) < 90.0f)
            near.push_back({o.s - r.s, o.off, o.speed, o.width * 0.5f, o.length * 0.5f});
    for (const Other& o : others) {
        if (glm::distance(o.at, glm::vec2(r.at.x, r.at.z)) > 85.0f)
            continue;
        float off = 0.0f;
        const float s = m_course.locate(o.at, r.s, &off, 12.0f, 85.0f);
        glm::vec2 t;
        const glm::vec2 on = m_course.at(s, off, &t);
        if (std::abs(off) < 9.0f && glm::distance(on, o.at) < 2.0f)
            near.push_back({s - r.s, off + glm::dot(o.velocity, rightOf(t)) * 0.6f, glm::dot(o.velocity, t), std::min(o.radius, 1.3f), o.radius});
    }
    std::sort(near.begin(), near.end(), [](const Near& a, const Near& b) { return a.ds < b.ds; });
    for (const Near& o : near) {
        const float closing = v - o.v, gap = o.ds - o.len - r.length * 0.5f, side = o.half + half + 0.32f;
        if (gap < 0.0f && o.ds > -(o.len + r.length * 0.5f + 0.6f)) { // alongside: leave them their half
            want = r.off < o.off ? std::min(want, o.off - side) : std::max(want, o.off + side);
            continue;
        }
        if (o.ds < 0.0f || gap > std::max(9.0f, closing * 2.6f) || std::abs(o.off - want) > side)
            continue;
        // Past on one side or the other, where there is room and nobody is; or wait behind.
        float best = 1e9f, to = want;
        for (float dir : {-1.0f, 1.0f}) {
            const float p = o.off + dir * side;
            if (std::abs(held(r.s + std::max(gap, look), p) - p) > 0.05f)
                continue;
            float cost = std::abs(p - want) + 0.7f * std::abs(p - r.off);
            for (const Near& q : near)
                if (&q != &o && q.ds > -5.0f && q.ds < o.ds + 9.0f && std::abs(q.off - p) < q.half + half + 0.2f)
                    cost += 50.0f;
            if (cost < best) {
                best = cost;
                to = p;
            }
        }
        const bool through = best < 40.0f;
        if (through)
            want = to;
        if (std::abs(o.off - r.off) < o.half + half && closing > 0.0f) // no closer than they could stop
            limit = std::min(limit, std::sqrt(std::max(0.0f, o.v * std::abs(o.v) + 2.0f * 5.0f * (through ? 0.7f : 0.55f) * std::max(0.0f, gap - 0.6f))) + (through ? 2.5f : 0.0f));
    }
    want = held(r.s + look, want);
    const float across = dt * (r.bike ? 1.4f + 0.05f * std::max(v, 0.0f) : 1.6f + 0.11f * std::max(v, 0.0f));
    r.want += std::clamp(want - r.want, -across, across);
    // Pure pursuit: the wheel that would carry the car round to a point up the road.
    const glm::vec2 goal = m_course.at(r.s + look, r.want), here{r.at.x, r.at.z};
    const float yaw = headingOf(r.turn), bearing = std::atan2(goal.x - here.x, goal.y - here.y), off = std::remainder(bearing - yaw, kTau); // + = to the left
    const float base = r.car ? r.car->settings().wheelbase : Motorbike::kWheelbase;
    float wheel = std::atan(2.0f * base * std::sin(off) / std::max(glm::distance(goal, here), 2.0f));
    // Catch a slide: steer the way it is going.
    const glm::vec2 vel{r.velocity.x, r.velocity.z};
    const float slide = glm::length(vel) > 4.0f ? std::remainder(std::atan2(vel.x, vel.y) - yaw, kTau) : 0.0f;
    r.slip = slide;
    if (r.car && std::abs(slide) > 0.10f && std::abs(slide) < 1.5f)
        wheel += 0.8f * (slide - std::copysign(0.10f, slide));
    const float lock = r.car ? radians(r.car->settings().maxSteerDegrees) / (1.0f + std::abs(v) / 28.0f) : Motorbike::kLock;
    in.steer = std::clamp(-wheel / lock, -1.0f, 1.0f);
    if (std::abs(slide) > 0.30f)
        limit = std::min(limit, v * 0.97f);
    if (v < limit - 0.2f)
        in.throttle = std::clamp((limit - v) * 0.8f, 0.0f, 1.0f) * (std::abs(slide) > 0.16f ? 0.35f : 1.0f);
    else if (v > limit + 0.5f)
        in.brake = std::clamp((v - limit) * 0.30f, 0.0f, 0.85f);
    if (home && limit < 0.6f) {
        in.throttle = in.brake = 0.0f;
        in.handbrake = true;
    }
    // Nose in the wall: back off it, the wheel the other way.
    if (!home) {
        r.stuck = std::abs(v) < 1.0f && m_clock > r.asleep + 2.0f ? r.stuck + dt : std::max(0.0f, r.stuck - dt * 2.0f);
        if (r.stuck > 1.6f) {
            r.stuck = 0.0f;
            r.backing = 1.5f;
        }
        if (r.backing > 0.0f) {
            r.backing -= dt;
            in.throttle = 0.0f;
            in.brake = 0.8f;
            in.steer = -in.steer;
        }
    }
    put();
}

void Race::drive(float dt, float wet, const std::vector<Other>& others)
{
    (m_phase == Phase::Grid ? m_grid : m_clock) += dt;
    for (size_t i = 0; i < m_runners.size(); ++i)
        if (m_runners[i].racer >= 0)
            think(i, dt, wet, others);
}

void Race::settle(float dt, const redline::physics::VehicleState* you)
{
    for (size_t i = 0; i < m_runners.size(); ++i) {
        Runner& r = m_runners[i];
        const redline::physics::VehicleState* st = you;
        if (r.car) {
            r.car->afterPhysics();
            st = &r.car->state();
        } else if (r.bike) {
            r.bike->settle(dt);
            st = &r.bike->state();
        }
        if (!st)
            continue;
        r.at = st->position;
        r.turn = st->rotation;
        r.velocity = st->velocity;
        r.speed = st->forwardSpeed;
        r.spin += st->forwardSpeed * dt / 0.3f;
        r.braking = st->braking;
        if (r.car)
            r.steer = r.car->wheels()[0].steerAngle;
        else if (r.bike)
            r.steer = r.bike->steer();
        const float was = r.s;
        r.s = m_course.locate({r.at.x, r.at.z}, r.s, &r.off, 25.0f, 40.0f);
        glm::vec2 t;
        m_course.mid.at(r.s, &t);
        if (r.racer < 0)
            m_wrong = glm::dot(glm::vec2(r.velocity.x, r.velocity.z), t) < -2.0f && r.time < 0.0f ? m_wrong + dt : 0.0f;
        if (m_phase != Phase::Running || r.out || r.time >= 0.0f)
            continue;
        if (r.s >= m_course.finish) { // to the hundredth, between two steps
            r.time = m_clock - (r.s - was > 0.01f ? dt * std::clamp((r.s - m_course.finish) / (r.s - was), 0.0f, 1.0f) : 0.0f);
            if (m_winner < 0 || r.time < m_runners[size_t(m_winner)].time)
                m_winner = int(i);
        }
        // Upside down, or off the road: that's their race run.
        const bool over = (r.turn * glm::vec3(0, 1, 0)).y < 0.35f || r.at.y < m_course.ground - 2.5f;
        if (r.car && over && r.time < 0.0f && glm::length(r.velocity) < 3.0f)
            r.out = true;
    }
    rank();
    if (m_phase == Phase::Running && (m_clock > 900.0f || std::all_of(m_runners.begin(), m_runners.end(), [](const Runner& r) { return r.out || r.time >= 0.0f; })))
        m_phase = Phase::Over;
}

void Race::rank()
{
    std::vector<size_t> by(m_runners.size());
    for (size_t i = 0; i < by.size(); ++i)
        by[i] = i;
    auto score = [](const Runner& r) { return r.time >= 0.0f ? 1e6f - r.time : r.out ? -1e6f + r.s : r.s; };
    std::stable_sort(by.begin(), by.end(), [&](size_t a, size_t b) { return score(m_runners[a]) > score(m_runners[b]); });
    for (size_t i = 0; i < by.size(); ++i)
        m_runners[by[i]].place = int(i) + 1;
}

} // namespace deck::tokyo
