#include "Traffic.h"
#include "tokyo/Drivers.h"

#include <cstdio>
#include <Jolt/Jolt.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>

#include <algorithm>

namespace deck::tokyo {

namespace {
constexpr float kRange = 280.0f;
const float kSpeed[] = {13.5f, 12.5f, 11.5f, 9.5f, 7.0f, 4.8f, 3.0f}; // m/s by class of road, in the wet

glm::mat3 heading(glm::vec2 d) // +z along d
{
    const glm::vec3 z{d.x, 0, d.y};
    return {glm::cross(glm::vec3(0, 1, 0), z), glm::vec3(0, 1, 0), z};
}
bool wide(Model m) { return m == Model::Lorry || m == Model::Bus; }
// How many are out at an hour of the night, 0..1.
float busy(float hour)
{
    return hour < 20 ? 1.0f : hour < 23 ? 0.9f : hour < 25 ? glm::mix(0.9f, 0.45f, (hour - 23) / 2) : hour < 28 ? glm::mix(0.45f, 0.2f, (hour - 25) / 3) : glm::mix(0.2f, 0.5f, (hour - 28) / 2);
}
JPH::BodyID box(redline::physics::PhysicsWorld& w, Model m, const glm::vec3& at, const glm::quat& q)
{
    const glm::vec3 h = Garage::spec(m).size * 0.5f;
    return w.addKinematic(new JPH::BoxShape(JPH::Vec3(h.x, h.y - 0.12f, h.z)), at + glm::vec3(0, h.y + 0.12f, 0), q);
}
} // namespace

Traffic::Traffic(const City& city, const Network& net, redline::physics::PhysicsWorld& physics, uint64_t seed) : m_city(city), m_net(net), m_physics(physics), m_rng(seed + 99)
{
    // Parked along the quieter streets, on the left, half asleep.
    Rng rng(1964);
    for (const Arc& a : net.arcs) {
        if (!a.parks())
            continue;
        for (float s = 14.0f + rng.range(0.0f, 30.0f); s < a.length - 14.0f; s += rng.range(16.0f, 70.0f)) {
            if (city.districtAt(a.at(s)) == District::Elsewhere && rng.below(2))
                continue;
            glm::vec2 t;
            const glm::vec2 on = a.at(s, &t), left{t.y, -t.x};
            const uint32_t k = rng.below(10);
            Parked p;
            p.model = k < 4 ? Model::Sedan : k < 7 ? Model::KeiVan : k < 9 ? Model::ThreeWheeler : Model::Scooter;
            p.scheme = int(rng.below(uint32_t(Garage::spec(p.model).schemes)));
            const glm::vec2 at = on + left * (a.width * 0.5f - Garage::spec(p.model).size.x * 0.5f - 0.12f);
            p.at = {at.x, 0.0f, at.y};
            p.turn = glm::angleAxis(std::atan2(t.x, t.y) + rng.range(-0.02f, 0.02f), glm::vec3(0, 1, 0));
            m_parked.push_back(p);
        }
    }
    m_parkedBody.resize(m_parked.size());
}

Traffic::~Traffic()
{
    for (Car& c : m_cars)
        if (!c.body.IsInvalid())
            m_physics.removeAndDestroy(c.body);
    for (JPH::BodyID b : m_parkedBody)
        if (!b.IsInvalid())
            m_physics.removeAndDestroy(b);
}

float Traffic::side(const Car& c, int arc) const
{
    const Arc& a = m_net.arcs[size_t(arc)];
    if (c.tram())
        return a.track();
    // A wide one-way avenue has more than one lane; each driver has a favourite.
    if (a.oneWay && !a.tram && a.width > 6.5f && c.id % 3 == 0 && !wide(c.model))
        return a.width * 0.25f;
    return a.lane() - c.aside;
}

int Traffic::follow(const Car& c, Rng& rng) const
{
    const Arc& a = m_net.arcs[size_t(c.arc)];
    const size_t n = a.points.size();
    const glm::vec2 in = glm::normalize(a.points[n - 1] - a.points[n - 2]);
    float total = 0.0f, best[16];
    int which[16], k = 0;
    for (int o : m_net.nodes[size_t(a.to)].out) {
        const Arc& b = m_net.arcs[size_t(o)];
        if (o == a.back || k == 16)
            continue;
        const float turn = glm::dot(in, glm::normalize(b.points[1] - b.points[0]));
        if (turn < -0.6f || (c.tram() && (!b.tram || turn < 0.5f)) || (wide(c.model) && b.cls > 3))
            continue;
        float w = turn > 0.8f ? 5.0f : 1.6f;
        if (!b.passes() && c.model != Model::Scooter)
            w *= 0.01f; // only those who live there
        w *= b.cls <= a.cls ? 1.6f : b.cls >= 4 ? 0.35f : 0.8f;
        which[k] = o;
        best[k++] = w;
        total += w;
    }
    float at = rng.unit() * total;
    for (int i = 0; i < k; ++i)
        if ((at -= best[i]) <= 0.0f || i + 1 == k)
            return which[i];
    return c.tram() ? -1 : a.back; // a dead end: turn round
}

glm::vec2 Traffic::path(const Car& c, float d) const
{
    auto lane = [&](int arc, float s, glm::vec2* dir) {
        const Arc& a = m_net.arcs[size_t(arc)];
        glm::vec2 t;
        const glm::vec2 on = a.at(s, &t);
        if (dir)
            *dir = t;
        // Off either end, straight on.
        const glm::vec2 over = t * (s < 0 ? s : s > a.length ? s - a.length : 0.0f);
        return on + over + glm::vec2(-t.y, t.x) * side(c, arc);
    };
    const Arc& a = m_net.arcs[size_t(c.arc)];
    float s = c.s + d;
    int from = -1, to = -1;
    float past = 0.0f; // metres beyond the join
    const float reach = c.tram() ? 12.0f : c.length > 6.0f ? 9.0f : 6.0f;
    auto room = [&](int x, int y) { return std::min({reach, m_net.arcs[size_t(x)].length * 0.48f, m_net.arcs[size_t(y)].length * 0.48f}); };
    if (c.after >= 0 && s > a.length - room(c.arc, c.after)) {
        from = c.arc;
        to = c.after;
        past = s - a.length;
    } else if (c.before >= 0 && s < room(c.before, c.arc)) {
        from = c.before;
        to = c.arc;
        past = s;
    }
    if (from < 0)
        return lane(c.arc, s, nullptr);
    const float r = room(from, to), la = m_net.arcs[size_t(from)].length;
    if (past > r)
        return lane(to, past, nullptr);
    if (past < -r)
        return lane(from, la + past, nullptr);
    glm::vec2 d0, d1;
    const glm::vec2 p0 = lane(from, la - r, &d0), p2 = lane(to, r, &d1);
    const float cross = d0.x * d1.y - d0.y * d1.x;
    glm::vec2 p1 = (p0 + p2) * 0.5f;
    if (std::abs(cross) > 0.08f) { // the corner the two lanes would make
        const float u = ((p2.x - p0.x) * d1.y - (p2.y - p0.y) * d1.x) / cross;
        if (u > 0.0f && u < 4.0f * r)
            p1 = p0 + d0 * u;
    }
    const float t = (past + r) / (2.0f * r);
    return glm::mix(glm::mix(p0, p1, t), glm::mix(p1, p2, t), t);
}

void Traffic::place(Car& c) const
{
    const float half = c.length * 0.30f;
    const glm::vec2 f = path(c, half), b = path(c, -half), m = (f + b) * 0.5f;
    glm::vec2 d = f - b;
    d = glm::length(d) > 0.05f ? glm::normalize(d) : c.dir;
    const glm::vec2 ahead = path(c, half + 1.5f) - f;
    if (glm::length(ahead) > 0.05f) {
        const glm::vec2 n = glm::normalize(ahead);
        c.steer = glm::mix(c.steer, std::clamp(std::asin(std::clamp(d.y * n.x - d.x * n.y, -1.0f, 1.0f)) * 1.4f, -0.6f, 0.6f), 0.2f);
    }
    c.dir = d;
    c.at = {m.x, 0.0f, m.y};
    c.turn = heading(d);
    // Leaning on their springs: back when they pull away, forward when they brake, over in a bend.
    if (!c.tram()) {
        const glm::quat lean = glm::angleAxis(std::clamp(-c.push * 0.008f, -0.02f, 0.03f), glm::vec3(1, 0, 0)) *
                               glm::angleAxis(std::clamp(c.steer * c.speed * (c.model == Model::Scooter ? -0.09f : 0.012f), -0.5f, 0.5f), glm::vec3(0, 0, 1));
        c.turn = c.turn * glm::mat3_cast(lean);
    }
}

void Traffic::populate(const glm::vec3& eye, float hour, bool first)
{
    const glm::vec2 here{eye.x, eye.z};
    std::erase_if(m_cars, [&](Car& c) {
        const bool gone = glm::distance(glm::vec2(c.at.x, c.at.z), here) > kRange + 30.0f || (c.after < 0 && c.s > m_net.arcs[size_t(c.arc)].length);
        if (gone && !c.body.IsInvalid())
            m_physics.removeAndDestroy(c.body);
        return gone;
    });
    const size_t trams = hour < 24.5f || hour > 29.0f ? 7 : 0; // the last cars went at about half past midnight
    if (glm::distance(m_counted, here) > 40.0f) {
        m_counted = here;
        m_room = 0.0f;
        for (int i : m_net.near(here, kRange))
            m_room += m_net.arcs[size_t(i)].passes() ? m_net.arcs[size_t(i)].length : 0.0f;
    }
    const size_t want = size_t(std::min(105.0f, m_room / 55.0f) * busy(hour));
    size_t running = 0;
    for (const Car& c : m_cars)
        running += c.tram();
    if (m_cars.size() >= want + trams)
        return;
    std::vector<int> near = m_net.near(here, kRange);
    std::erase_if(near, [&](int i) { return m_net.arcs[size_t(i)].length < 14.0f; });
    float total = 0.0f;
    auto weight = [&](const Arc& a) { return a.length * (a.passes() ? 1.0f : 0.02f) * (a.cls <= 1 ? 3.0f : a.cls == 2 ? 2.2f : a.cls == 3 ? 1.0f : a.cls == 4 ? 0.22f : 0.05f); };
    for (int i : near)
        total += weight(m_net.arcs[size_t(i)]);
    for (int tries = first ? 900 : 5; tries > 0 && total > 0.0f && m_cars.size() < want + trams; --tries) {
        float at = m_rng.unit() * total;
        int arc = near.back();
        for (int i : near)
            if ((at -= weight(m_net.arcs[size_t(i)])) <= 0.0f) {
                arc = i;
                break;
            }
        const Arc& a = m_net.arcs[size_t(arc)];
        Car c;
        c.id = m_next++;
        const uint32_t k = m_rng.below(100);
        const bool tram = a.tram && running < trams && m_rng.below(3) == 0;
        c.model = tram                    ? Model::Tram
                  : k < 44                ? Model::Taxi
                  : k < 62                ? Model::Sedan
                  : k < 72                ? Model::KeiVan
                  : k < 81                ? Model::ThreeWheeler
                  : k < 88 && a.cls <= 3  ? Model::Lorry
                  : k < 92 && a.cls <= 2  ? Model::Bus
                                          : Model::Scooter;
        if (!tram && m_cars.size() - running >= want)
            continue;
        const Garage::Spec& sp = Garage::spec(c.model);
        c.scheme = int(m_rng.below(uint32_t(sp.schemes)));
        c.length = sp.size.z;
        c.width = sp.size.x;
        c.arc = arc;
        c.s = m_rng.range(c.length, a.length - 2.0f);
        c.want = m_rng.range(0.85f, 1.12f);
        c.speed = kSpeed[a.cls] * 0.7f;
        c.driver = c.model == Model::Sedan ? Dress::Salaryman : c.model == Model::Taxi || c.model == Model::Bus || c.model == Model::Tram ? Dress::Officer : Dress::Labourer;
        c.after = follow(c, m_rng);
        place(c);
        const float far = glm::distance(glm::vec2(c.at.x, c.at.z), here);
        if (far > kRange || far < (first ? 12.0f : 170.0f))
            continue;
        if (std::any_of(m_cars.begin(), m_cars.end(), [&](const Car& o) { return glm::distance(o.at, c.at) < (o.length + c.length) * 0.5f + 4.0f; }))
            continue;
        running += tram;
        m_cars.push_back(c);
    }
}

void Traffic::update(float dt, const glm::vec3& eye, float hour, float seconds, const std::vector<Obstacle>& obstacles)
{
    populate(eye, hour, !m_started);
    m_started = true;
    // Who is on each arc, so everyone can find the one in front.
    std::map<int, std::vector<int>> on;
    for (size_t i = 0; i < m_cars.size(); ++i)
        on[m_cars[i].arc].push_back(int(i));
    for (size_t i = 0; i < m_cars.size(); ++i) {
        Car& c = m_cars[i];
        const Arc& a = m_net.arcs[size_t(c.arc)];
        const float v0 = kSpeed[a.cls] * c.want * (c.tram() ? 0.75f : wide(c.model) ? 0.85f : 1.0f);
        float target = v0, gap = 1e9f, ahead = 0.0f; // gap to the thing in front and its speed
        c.why = "";
        auto infront = [&](float g, float v, const char* why, glm::vec2 whom = glm::vec2(0.0f)) {
            if (g < gap) {
                gap = g;
                ahead = v;
                c.why = why;
                c.whom = whom;
            }
        };
        const float left = a.length - c.s, half = c.length * 0.5f;
        auto leaders = [&](int arc, float offset) {
            const auto it = on.find(arc);
            if (it == on.end())
                return;
            for (int o : it->second)
                if (const Car& q = m_cars[size_t(o)]; o != int(i) && std::abs(side(q, arc) - side(c, arc)) < 1.5f)
                    if (const float g = q.s + offset - c.s; g > 0.0f || (g == 0.0f && o < int(i)))
                        infront(g - half - q.length * 0.5f, q.speed, "the one in front", {q.at.x, q.at.z});
        };
        leaders(c.arc, 0.0f);
        if (c.after >= 0) {
            leaders(c.after, a.length);
            // Slow for the bend.
            const Arc& b = m_net.arcs[size_t(c.after)];
            const glm::vec2 d0 = a.points.back() - a.points[a.points.size() - 2], d1 = b.points[1] - b.points[0];
            const float turn = std::acos(std::clamp(glm::dot(glm::normalize(d0), glm::normalize(d1)), -1.0f, 1.0f));
            const float corner = turn > 0.35f ? (c.tram() ? 2.6f : wide(c.model) ? 3.2f : 4.6f) : 99.0f;
            if (corner < target)
                target = std::min(target, std::sqrt(corner * corner + 2.0f * 1.6f * std::max(0.0f, left - 6.0f)));
        }
        // The signals, or whoever has the right of way.
        const float line = left - m_net.stopLine(a) - half;
        if (line > -1.5f) {
            const Signal sig = m_net.ahead(a, seconds);
            if (sig == Signal::Red || (sig == Signal::Amber && line > c.speed * c.speed / 5.0f))
                infront(line, 0.0f, "the signal");
            else if (!m_net.signalled(a) && m_net.nodes[size_t(a.to)].in.size() > 2 && !c.tram()) {
                int best = 9;
                for (int o : m_net.nodes[size_t(a.to)].in)
                    best = std::min(best, m_net.arcs[size_t(o)].cls);
                bool coming = false;
                if (best < a.cls)
                    for (int o : m_net.nodes[size_t(a.to)].in)
                        if (const auto it = on.find(o); o != c.arc && it != on.end() && m_net.arcs[size_t(o)].cls < a.cls)
                            for (int q : it->second)
                                coming = coming || (m_net.arcs[size_t(o)].length - m_cars[size_t(q)].s < 9.0f + m_cars[size_t(q)].speed * 3.5f && m_cars[size_t(q)].speed > 1.0f);
                if (coming && c.waited < 9.0f)
                    infront(line, 0.0f, "giving way");
                else if (best < a.cls)
                    target = std::min(target, 2.5f + std::max(0.0f, line) * 0.5f);
            }
        }
        // Anyone else in the way: across a junction, or on foot.
        const float look = half + 3.0f + c.speed * 1.6f;
        auto blocks = [&](glm::vec2 p, glm::vec2 vel, float radius, const char* why) {
            const glm::vec2 to = p - glm::vec2(c.at.x, c.at.z);
            const float f = glm::dot(to, c.dir);
            if (f < half * 0.6f || f > look + radius)
                return;
            const glm::vec2 near = path(c, f);
            if (glm::distance(near, p) < radius + c.width * 0.5f + 0.25f)
                infront(f - half - radius - 0.4f, std::max(0.0f, glm::dot(vel, c.dir)), why, p);
        };
        // In a narrow street, pull in to the left for you to get by.
        bool meets = false;
        if (!a.oneWay && !c.tram() && a.width < 7.0f)
            for (const Obstacle& o : obstacles) {
                const glm::vec2 to = o.at - glm::vec2(c.at.x, c.at.z);
                const float f = glm::dot(to, c.dir);
                meets = meets || (glm::dot(o.nose, c.dir) < -0.5f && f > -half && f < 28.0f && std::abs(to.x * c.dir.y - to.y * c.dir.x) < 4.0f);
            }
        const float easy = std::clamp(c.speed * 0.25f, 0.25f, 0.8f) * dt;
        c.aside += std::clamp((meets ? 0.55f : 0.0f) - c.aside, -easy, easy);
        for (const Obstacle& o : obstacles)
            blocks(o.at, o.velocity, o.radius, "someone in the road");
        for (size_t o = 0; o < m_cars.size(); ++o) {
            const Car& q = m_cars[o];
            if (o == i || q.arc == c.arc || glm::distance(q.at, c.at) > look + q.length)
                continue;
            if (glm::dot(q.dir, c.dir) < -0.7f && c.waited > 4.0f)
                continue; // stuck nose to nose: one of them squeezes by
            if (glm::dot(q.dir, c.dir) < 0.5f && (o > i || c.waited > 12.0f) && q.speed < 1.0f)
                continue; // the first come goes first
            // Side by side where lanes merge, each in the other's way: one of them goes.
            if (q.speed < 0.2f && ((o > i && c.waited > 3.0f) || c.waited > 20.0f))
                continue;
            for (float along : {-0.3f, 0.0f, 0.3f})
                blocks(glm::vec2(q.at.x, q.at.z) + q.dir * (q.length * along), q.dir * q.speed, q.width * 0.5f, "a car across");
        }
        // Trams stop where the refuges are; buses pull up now and then.
        if (c.halt > 0.0f) {
            c.halt -= dt;
            infront(0.0f, 0.0f, "a stop");
        } else if ((c.tram() || c.model == Model::Bus) && line > 0.2f && line < 3.0f && c.speed < 2.0f && c.waited < 0.2f && m_net.signalled(a) && m_rng.below(3) == 0)
            c.halt = m_rng.range(8.0f, 15.0f);

        // The intelligent driver model (Treiber, Hennecke and Helbing 2000).
        const float accel = c.tram() ? 0.9f : wide(c.model) ? 0.9f : 1.6f, brake = 2.2f, still = 1.6f, headway = 1.3f;
        const float dv = c.speed - ahead, room = still + c.speed * headway + c.speed * dv / (2.0f * std::sqrt(accel * brake));
        const float want = std::max(target, 0.5f);
        c.push = accel * (1.0f - std::pow(c.speed / want, 4.0f) - (gap < 1e8f ? std::pow(std::max(room, still) / std::max(gap, 0.1f), 2.0f) : 0.0f));
        c.push = std::clamp(c.push, -6.5f, accel);
        c.speed = std::max(0.0f, c.speed + c.push * dt);
        if (gap < 0.3f && ahead < 0.1f)
            c.speed = 0.0f;
        c.waited = c.speed < 0.3f ? c.waited + dt : std::max(0.0f, c.waited - dt * 3.0f);
        c.s += c.speed * dt;
        c.spin += c.speed * dt / 0.3f;
        if (c.s > a.length && c.after >= 0) {
            c.before = c.arc;
            c.s -= a.length;
            c.arc = c.after;
            c.after = follow(c, m_rng);
        }
        place(c);
    }
    solid(dt, eye);
}

std::string Traffic::stuck(float seconds, const glm::vec3& near, float within) const
{
    std::string s;
    for (const Car& c : m_cars)
        if (c.waited > seconds && glm::distance(c.at, near) < within) {
            char line[160];
            std::snprintf(line, sizeof line, " %s at %.1f,%.1f facing %.1f,%.1f for %.0f s: %s at %.1f,%.1f;", Garage::spec(c.model).title, double(c.at.x), double(c.at.z), double(c.dir.x), double(c.dir.y), double(c.waited), c.why, double(c.whom.x), double(c.whom.y));
            s += line;
        }
    return s;
}

// Only what's near enough to touch is in the physics.
void Traffic::solid(float dt, const glm::vec3& eye)
{
    for (Car& c : m_cars) {
        const bool near = glm::distance(c.at, eye) < 70.0f;
        const glm::quat q = glm::quat_cast(heading(c.dir));
        if (near && c.body.IsInvalid())
            c.body = box(m_physics, c.model, c.at, q);
        else if (!near && !c.body.IsInvalid()) {
            m_physics.removeAndDestroy(c.body);
            c.body = {};
        } else if (near && dt > 0.0f)
            m_physics.moveKinematic(c.body, c.at + glm::vec3(0, Garage::spec(c.model).size.y * 0.5f + 0.12f, 0), q, dt);
    }
    for (size_t i = 0; i < m_parked.size(); ++i) {
        const bool near = glm::distance(m_parked[i].at, eye) < 60.0f;
        if (near == !m_parkedBody[i].IsInvalid())
            continue;
        if (near)
            m_parkedBody[i] = box(m_physics, m_parked[i].model, m_parked[i].at, m_parked[i].turn);
        else {
            m_physics.removeAndDestroy(m_parkedBody[i]);
            m_parkedBody[i] = {};
        }
    }
}

void Traffic::draw(const Garage& garage, const People& people, const glm::vec3& eye, float seconds, float nightLights, std::vector<redline::MeshInstance>& out,
                   std::vector<redline::LocalLight>& lights, std::vector<glm::vec4>& bones) const
{
    for (const Car& c : m_cars) {
        Motion m;
        m.at = c.at;
        m.turn = c.turn;
        if (wind) {
            const glm::vec2 blown = wind(c.id, c.model, c.at, c.turn, c.speed);
            m.at += c.turn[0] * blown.y;
            m.turn = c.turn * glm::mat3_cast(glm::angleAxis(blown.x, glm::vec3(0, 0, 1)));
        }
        m.steer = c.steer;
        m.spin = c.spin;
        m.lamps = nightLights > 0.05f;
        m.braking = c.push < -0.5f || c.speed < 0.2f;
        m.scheme = c.scheme;
        if (c.after >= 0 && !c.tram()) {
            const Arc &a = m_net.arcs[size_t(c.arc)], &b = m_net.arcs[size_t(c.after)];
            if (a.length - c.s < 32.0f) {
                const glm::vec2 d0 = glm::normalize(a.points.back() - a.points[a.points.size() - 2]), d1 = glm::normalize(b.points[1] - b.points[0]);
                const float cross = d0.x * d1.y - d0.y * d1.x; // + turns right
                m.signal = cross > 0.4f ? 1 : cross < -0.4f ? -1 : 0;
            }
        }
        garage.draw(c.model, m, eye, seconds, nightLights, out, lights);
        const bool open = c.model == Model::Scooter;
        if (glm::distance(c.at, eye) < (open ? 60.0f : 24.0f)) { // someone at the wheel
            const Stage inside{c.turn, c.at, &out, &lights, &bones};
            const glm::vec3 hip = Garage::spec(c.model).driver;
            Person p;
            p.dress = c.driver;
            p.stance = c.tram() ? Stance::Serve : Stance::Sit;
            p.seat = c.tram() ? 0.0f : hip.y - 0.09f;
            p.at = {hip.x, c.tram() ? 0.85f : 0.0f, hip.z};
            p.seed = c.id;
            p.hold = atTheWheel(c.model, m.steer);
            people.draw(inside, p, eye, seconds);
        }
    }
    for (const Parked& p : m_parked) {
        if (glm::distance(p.at, eye) > 170.0f)
            continue;
        Motion m;
        m.at = p.at;
        m.turn = glm::mat3_cast(p.turn);
        m.scheme = p.scheme;
        garage.draw(p.model, m, eye, seconds, nightLights, out, lights);
    }
}

int Traffic::parkedNear(const glm::vec3& p, float reach) const
{
    int best = -1;
    for (size_t i = 0; i < m_parked.size(); ++i) {
        const glm::vec3 q = glm::inverse(m_parked[i].turn) * (p - m_parked[i].at), h = Garage::spec(m_parked[i].model).size * 0.5f;
        const float d = glm::length(glm::max(glm::abs(glm::vec2(q.x, q.z)) - glm::vec2(h.x, h.z), glm::vec2(0.0f)));
        if (d < reach && std::abs(q.y) < 2.0f) {
            reach = d;
            best = int(i);
        }
    }
    return best;
}

Parked Traffic::take(int i)
{
    const Parked p = m_parked[size_t(i)];
    if (!m_parkedBody[size_t(i)].IsInvalid())
        m_physics.removeAndDestroy(m_parkedBody[size_t(i)]);
    m_parked.erase(m_parked.begin() + i);
    m_parkedBody.erase(m_parkedBody.begin() + i);
    return p;
}

void Traffic::leave(const Parked& p)
{
    m_parked.push_back(p);
    m_parkedBody.emplace_back();
}

const Parked* Traffic::van() const
{
    for (const Parked& p : m_parked)
        if (p.yours)
            return &p;
    return nullptr;
}

glm::vec3 Traffic::yourVan(const glm::vec3& near)
{
    for (int i = int(m_parked.size()) - 1; i >= 0; --i)
        if (m_parked[size_t(i)].yours)
            take(i); // last night's
    // Two wheels up on the nearest pavement, clear of the traffic: the back streets
    // are too narrow to leave it any other way.
    const glm::vec2 here{near.x, near.z}, size{Garage::spec(Model::KeiVan).size.x, Garage::spec(Model::KeiVan).size.z};
    Parked p;
    p.model = Model::KeiVan;
    p.scheme = 1;
    p.yours = true;
    p.at = near;
    float best = 1e9f;
    for (const Arc& a : m_net.arcs) {
        if (a.cls > 4)
            continue;
        const float passing = std::abs(a.lane()) + 0.95f; // the side of a car going by
        for (float s = 16.0f; s < a.length - 16.0f; s += 4.0f) {
            glm::vec2 t;
            const glm::vec2 on = a.at(s, &t), left{t.y, -t.x};
            if (glm::distance(on, here) > best + 20.0f)
                continue;
            float kerb = std::abs(a.lane()); // the road's drawn edge isn't always at half its width
            while (kerb < 14.0f && m_city.groundAt(on + left * kerb) == 0)
                kerb += 0.1f;
            const glm::vec2 at = on + left * (kerb + 0.05f), end = t * size.y * 0.5f, outside = at + left * (size.x * 0.5f + 0.1f);
            const float d = glm::distance(at, here);
            if (kerb + 0.05f - size.x * 0.5f < passing || d >= best || d < 9.0f || !m_city.pavement(outside + end) || !m_city.pavement(outside - end))
                continue;
            bool free = true;
            for (const Parked& q : m_parked)
                free = free && glm::distance(glm::vec2(q.at.x, q.at.z), at + t * 6.0f) > 11.0f;
            for (int x = -3; x <= 3 && free; ++x) // lamps, poles and whatever else stands there
                for (int z = -3; z <= 3 && free; ++z)
                    if (const City::Cell* c = m_city.cellFor(at + glm::vec2(float(x), float(z)) * 6.0f)) {
                        auto hits = [&](glm::vec2 q, float wide) {
                            const glm::vec2 r = q - at;
                            const float on = glm::dot(r, t), room = size.y * 0.5f + wide;
                            return std::abs(glm::dot(r, left)) < size.x * 0.5f + wide && on > -room - 0.4f && on < room + 12.0f; // and a clear run ahead
                        };
                        for (int i : c->posts)
                            free = free && !hits(m_city.posts[size_t(i)].at, 0.35f);
                        for (const City::Block& b : c->blocks)
                            free = free && !hits(b.at, glm::length(b.half) + 0.2f);
                    }
            if (!free)
                continue;
            best = d;
            p.at = {at.x, kPave * 0.5f, at.y};
            p.turn = glm::angleAxis(std::atan2(t.x, t.y), glm::vec3(0, 1, 0)) * glm::angleAxis(std::atan(kPave / size.x), glm::vec3(0, 0, 1));
        }
    }
    leave(p);
    return p.at;
}

std::vector<Traffic::Passing> Traffic::passing(const glm::vec3& ear, float within) const
{
    std::vector<Passing> out;
    for (const Car& c : m_cars)
        if (glm::distance(c.at, ear) < within)
            out.push_back({c.model, c.at, glm::vec3(c.dir.x, 0, c.dir.y) * c.speed, c.speed, std::clamp(0.25f + c.push * 0.5f, 0.05f, 1.0f), c.id});
    std::sort(out.begin(), out.end(), [&](const Passing& a, const Passing& b) { return glm::distance(a.at, ear) < glm::distance(b.at, ear); });
    return out;
}

} // namespace deck::tokyo
