#include "Crowd.h"

#include <algorithm>

namespace deck::tokyo {

namespace {
constexpr float kFar = 105.0f;

// Who is out in a district, and how many of them, by the hour.
float lively(District d, float hour)
{
    const float late = hour < 21 ? 1.0f : hour < 24 ? glm::mix(1.0f, 0.55f, (hour - 21) / 3) : hour < 26 ? glm::mix(0.55f, 0.12f, (hour - 24) / 2) : hour < 28.5f ? 0.07f : 0.25f;
    switch (d) {
    case District::Ginza: return 1.0f * late;
    case District::Shimbashi: return (hour > 19 && hour < 25 ? 1.0f : 0.8f) * std::max(late, 0.12f);
    case District::Offices: return hour < 20 ? 0.7f : 0.25f * late;
    case District::Tsukiji: return hour > 26 ? 0.75f : 0.35f * late; // the market wakes at two
    case District::Shiba: return 0.28f * late;
    case District::Docks: return 0.08f;
    default: return 0.32f * late;
    }
}
Dress dressed(District d, float hour, Rng& rng)
{
    const uint32_t k = rng.below(100);
    if (d == District::Tsukiji && hour > 25)
        return k < 80 ? Dress::Labourer : Dress::OldMan;
    if (d == District::Docks)
        return k < 70 ? Dress::Labourer : Dress::SalarymanCoat;
    return k < 28   ? Dress::Salaryman
           : k < 48 ? Dress::SalarymanCoat
           : k < 62 ? Dress::OfficeLady
           : k < 76 ? Dress::LadyCoat
           : k < 83 ? (hour < 22 ? Dress::Student : Dress::Salaryman)
           : k < 90 ? Dress::Labourer
           : k < 95 ? Dress::OldMan
           : k < 97 ? Dress::SuitBrown
           : k < 99 ? Dress::SuitNavy
                    : Dress::Officer;
}
} // namespace

float Crowd::ends(const Way& w) const
{
    const Arc& a = m_net.arcs[size_t(w.arc)];
    return std::min(4.5f + a.width * 0.35f, a.length * 0.4f);
}

glm::vec2 Crowd::spot(const Way& w, float s, float drift, glm::vec2* dir) const
{
    const Arc& a = m_net.arcs[size_t(w.arc)];
    glm::vec2 t;
    const glm::vec2 on = a.at(w.against ? a.length - s : s, &t);
    if (dir)
        *dir = w.against ? -t : t;
    // On the pavement behind the lamps; in a lane with none, by the wall.
    const float edge = a.cls <= 3 || a.width > 7.0f ? a.width * 0.5f + 1.55f + drift : std::max(a.width * 0.5f - 0.55f + drift * 0.3f, 0.8f);
    return on + glm::vec2(-t.y, t.x) * (w.side * edge);
}

// Round the corner without leaving the pavement, or over the road when the
// lights along it let you.
bool Crowd::next(Walker& w, float seconds)
{
    const Arc& a = m_net.arcs[size_t(w.way.arc)];
    const int node = w.way.against ? a.from : a.to;
    glm::vec2 in;
    spot(w.way, a.length, 0.0f, &in);
    const float mine = w.way.against ? -w.way.side : w.way.side; // the kerb is on my left if +
    struct Choice { Way way; float turn; };
    std::vector<Choice> all;
    auto offer = [&](int arc, bool against) {
        const Arc& b = m_net.arcs[size_t(arc)];
        if (arc == w.way.arc || arc == a.back || (b.back >= 0 && b.back < arc && !against) || b.length < 9.0f)
            return;
        Way n{arc, against, against ? -mine : mine};
        glm::vec2 d;
        spot(n, 0.0f, 0.0f, &d);
        all.push_back({n, std::atan2(in.x * d.y - in.y * d.x, glm::dot(in, d))}); // + = to my right
    };
    for (int o : m_net.nodes[size_t(node)].out)
        offer(o, false);
    for (int o : m_net.nodes[size_t(node)].in)
        if (m_net.arcs[size_t(o)].back < 0)
            offer(o, true);
    if (all.empty()) { // nowhere on: back the way you came
        w.way.against = !w.way.against;
        w.s = ends(w.way);
        return true;
    }
    const int crossing = m_net.nodes[size_t(node)].crossing;
    Choice* go = nullptr;
    if (m_rng.unit() < 0.35f) // straight on, over the side street
        for (Choice& c : all)
            if (std::abs(c.turn) < 0.5f)
                go = &c;
    if (go && crossing >= 0 && m_net.signal(crossing, in, seconds) != Signal::Green) {
        w.wait = m_rng.range(0.8f, 1.6f); // look again in a moment
        return false;
    }
    if (!go)
        for (Choice& c : all)
            if (!go || c.turn * mine > go->turn * mine)
                go = &c;
    glm::vec2 d;
    const glm::vec2 mid = spot(go->way, m_net.arcs[size_t(go->way.arc)].length * 0.5f, 0.0f, &d);
    if (m_net.arcs[size_t(go->way.arc)].cls <= 3 && !m_city.pavement(mid)) // the middle of a split avenue is no place to walk
        go->way.side = -go->way.side;
    w.way = go->way;
    w.s = ends(w.way);
    w.crossing = true;
    return true;
}

void Crowd::populate(const glm::vec3& eye, float hour, bool first)
{
    const glm::vec2 here{eye.x, eye.z};
    std::erase_if(m_walkers, [&](const Walker& w) { return glm::distance(glm::vec2(w.who.at.x, w.who.at.z), here) > kFar + 15.0f; });
    const size_t want = size_t(110.0f * lively(m_city.districtAt(here), hour));
    if (m_walkers.size() >= want)
        return;
    std::vector<int> near = m_net.near(here, kFar);
    std::erase_if(near, [&](int i) { const Arc& a = m_net.arcs[size_t(i)]; return a.length < 20.0f || (a.back >= 0 && a.back < i); });
    if (near.empty())
        return;
    for (int tries = first ? 500 : 3; tries > 0 && m_walkers.size() < want; --tries) {
        Walker w;
        w.way.arc = near[m_rng.below(uint32_t(near.size()))];
        const Arc& a = m_net.arcs[size_t(w.way.arc)];
        if (m_rng.unit() > (a.cls <= 3 ? 1.0f : 0.5f) * std::min(1.0f, a.length / 60.0f))
            continue;
        w.way.against = m_rng.below(2);
        w.way.side = m_rng.below(2) ? 1.0f : -1.0f;
        w.s = m_rng.range(ends(w.way), a.length - ends(w.way));
        w.drift = m_rng.range(-0.35f, 0.75f);
        glm::vec2 d;
        const glm::vec2 at = spot(w.way, w.s, w.drift, &d);
        const float far = glm::distance(at, here);
        if (far > kFar || far < (first ? 3.0f : 70.0f) || m_city.groundAt(at) < 0 || (a.cls <= 3 && !m_city.pavement(at)))
            continue;
        w.who.seed = m_rng.next();
        w.who.dress = dressed(m_city.districtAt(at), hour, m_rng);
        w.pace = w.who.dress == Dress::OldMan ? m_rng.range(0.7f, 0.95f) : m_rng.range(1.1f, 1.6f);
        w.who.at = {at.x, m_city.groundAt(at) == 0 ? 0.0f : kPave, at.y};
        w.who.yaw = std::atan2(d.x, d.y);
        w.who.phase = m_rng.unit();
        m_walkers.push_back(w);
        // Friends and couples.
        if (m_rng.below(5) == 0 && m_walkers.size() < want) {
            Walker f = w;
            f.who.seed = m_rng.next();
            f.who.dress = dressed(m_city.districtAt(at), hour, m_rng);
            f.drift = w.drift + (w.drift > 0.2f ? -0.75f : 0.75f);
            const glm::vec2 by = spot(f.way, f.s, f.drift);
            f.who.at = {by.x, w.who.at.y, by.y};
            m_walkers.push_back(f);
        }
    }
}

void Crowd::update(float dt, const glm::vec3& eye, float hour, float seconds, float rain)
{
    m_rain = rain;
    populate(eye, hour, !m_started);
    m_started = true;
    m_inRoad.clear();
    for (Walker& w : m_walkers) {
        Person& p = w.who;
        const Arc& a = m_net.arcs[size_t(w.way.arc)];
        p.umbrella = rain > 0.03f && p.seed % 9 != 0;
        const Blown blown = wind ? wind(p, dt) : Blown{};
        if (blown.shove != glm::vec2(0.0f))
            if (const glm::vec2 to = glm::vec2(p.at.x, p.at.z) + blown.shove * dt; m_city.groundAt(to) >= 0) { // never into the water
                p.at.x = to.x;
                p.at.z = to.y;
            }
        float pace = blown.pace * w.pace * (rain > 0.03f && !p.umbrella ? 1.6f : 1.0f + 0.15f * std::min(rain, 1.0f));
        if (w.wait > 0.0f) {
            w.wait -= dt;
            p.speed = std::max(0.0f, p.speed - dt * 3.5f);
            if (w.wait <= 0.0f)
                next(w, seconds);
            continue;
        }
        if (w.s >= a.length - ends(w.way) && !next(w, seconds))
            continue;
        glm::vec2 dir;
        const glm::vec2 now{p.at.x, p.at.z}, aim = spot(w.way, w.s + 0.9f, w.drift, &dir);
        glm::vec2 to = aim - now;
        const float off = glm::length(to);
        if (off < 1.6f) {
            w.s += pace * dt;
            w.crossing = false;
        }
        to = off > 0.01f ? to / off : dir;
        // Round you, and round each other.
        auto avoid = [&](glm::vec2 o, float room) {
            const glm::vec2 d = o - now;
            const float ahead = glm::dot(d, to), aside = to.x * d.y - to.y * d.x;
            if (ahead > -0.1f && ahead < 2.2f && std::abs(aside) < room)
                to += glm::vec2(-to.y, to.x) * ((aside > 0.0f ? -1.0f : 1.0f) * (room - std::abs(aside)) * (1.2f - ahead * 0.4f) * 1.6f);
        };
        avoid({eye.x, eye.z}, 0.75f);
        for (const Walker& o : m_walkers)
            if (&o != &w && std::abs(o.who.at.x - now.x) < 2.3f && std::abs(o.who.at.z - now.y) < 2.3f && o.who.speed + 0.3f < pace + 1.0f)
                avoid({o.who.at.x, o.who.at.z}, 0.6f);
        to = glm::normalize(to);
        const float want = std::atan2(to.x, to.y), turn = std::remainder(want - p.yaw, kTau);
        p.yaw += std::clamp(turn, -dt * 4.5f, dt * 4.5f);
        pace *= std::max(0.15f, std::cos(std::min(std::abs(turn), 1.4f)));
        p.speed += std::clamp(pace - p.speed, -dt * 3.0f, dt * 2.0f);
        const float step = p.speed * dt;
        p.at.x += std::sin(p.yaw) * step;
        p.at.z += std::cos(p.yaw) * step;
        p.walk(step, p.speed);
        const int ground = (p.seed + uint32_t(seconds * 12.0f)) % 4 == 0 || w.crossing ? m_city.groundAt({p.at.x, p.at.z}) : -2;
        if (ground != -2)
            w.stuck = ground == 0 ? 0.0f : kPave;                       // how high the ground is here
        p.at.y += std::clamp(w.stuck - p.at.y, -dt * 1.2f, dt * 1.2f); // a step up or down the kerb
        if (w.stuck == 0.0f && a.cls <= 4)
            m_inRoad.push_back({p.at.x, p.at.z});
    }
}

void Crowd::draw(const People& people, const glm::vec3& eye, const glm::vec3& ahead, float seconds, std::vector<redline::MeshInstance>& out,
                 std::vector<redline::LocalLight>& lights, std::vector<glm::vec4>& bones) const
{
    const Stage world{glm::mat3(1.0f), glm::vec3(0.0f), &out, &lights, &bones};
    for (const Walker& w : m_walkers) {
        const glm::vec3 d = w.who.at + glm::vec3(0, 1, 0) - eye;
        const float far = glm::length(d);
        if (far > kFar || (far > 5.0f && glm::dot(d, ahead) < 0.0f))
            continue;
        people.draw(world, w.who, eye, seconds);
    }
}

} // namespace deck::tokyo
