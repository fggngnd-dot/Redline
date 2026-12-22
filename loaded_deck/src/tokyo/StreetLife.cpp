#include "StreetLife.h"

#include "../Sound.h"

#include "../ship/Games.h"

#include <redline/Log.h>
#include <redline/Renderer.h>

#include <algorithm>
#include <fstream>
#include <queue>

namespace deck::tokyo {
namespace {
constexpr float kSeen = 85.0f, kHour = 300.0f; // metres; real seconds in an hour of the night
constexpr float kPace[] = {1.15f, 1.0f, 1.2f, 4.6f, 0.95f, 0.75f, 1.3f}; // by Kind, m/s
float turnTo(float from, float to, float most) { return from + std::clamp(std::remainder(to - from, kTau), -most, most); }
glm::vec2 flat(const glm::vec3& p) { return {p.x, p.z}; }
float yawOf(const glm::vec2& d) { return std::atan2(d.x, d.y); }
glm::vec2 ahead(float yaw) { return {std::sin(yaw), std::cos(yaw)}; }
glm::vec2 right(const glm::vec2& t) { return {-t.y, t.x}; }
std::string clean(const std::string& s)
{
    const auto a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
} // namespace

StreetLife::StreetLife(const City& city, const Network& net, uint64_t seed) : m_city(city), m_net(net), m_rng(seed * 31 + 7)
{
    // The calico lives in a back lane behind Miyuki Street.
    const glm::vec2 by{-173.0f, 159.0f};
    float best = 1e9f;
    for (int i : net.near(by, 140.0f)) {
        const Arc& a = net.arcs[size_t(i)];
        if (a.cls < 4 || a.length < 18.0f)
            continue;
        glm::vec2 d;
        const glm::vec2 on = a.at(a.length * 0.5f, &d), p = on + right(d) * (a.width * 0.5f + 0.45f);
        const float off = std::abs(glm::distance(p, by) - 45.0f);
        if (off < best && city.pavement(p) && city.pavement(p + right(d) * 0.3f) && city.pavement(p - right(d) * 0.3f)) {
            best = off;
            m_home = p;
            m_calico.yaw = yawOf(-right(d));
        }
    }
    m_calico.coat = Beasts::Coat::Calico;
    m_calico.pose = Beasts::Pose::Sit;
    m_calico.at = {m_home.x, groundY(m_home), m_home.y};
    for (int k = 0; k < 60; ++k) // already sitting when you first see her
        m_calico.step(0.05f, 0.0f, 0.0f);
}

void StreetLife::registerTextures(redline::TextureLibrary& lib) { Cast::registerTextures(lib); }

bool StreetLife::load()
{
    std::ifstream in(redline::assetPath("deck/data/street_lines.txt"));
    for (std::string line; std::getline(in, line);) {
        const size_t a = line.find('|'), b = a == std::string::npos ? a : line.find('|', a + 1);
        if (line.empty() || line[0] == '#' || b == std::string::npos)
            continue;
        m_lines[clean(line.substr(0, a))].push_back({clean(line.substr(a + 1, b - a - 1)), clean(line.substr(b + 1))});
    }
    if (m_lines.empty())
        redline::log::error("No street lines: assets/data/street_lines.txt");
    m_beasts.load();
    return m_cast.load() && !m_lines.empty();
}
void StreetLife::upload()
{
    m_beasts.upload();
    m_cast.upload();
}

float StreetLife::groundY(const glm::vec2& p) const { return m_city.groundAt(p) == 0 ? 0.0f : kPave; }

bool StreetLife::speak(Night& night, const std::string& key, const glm::vec3& at, bool answer, const std::string& news)
{
    const auto it = m_lines.find(key);
    if (it == m_lines.end() || (!answer && (m_hush > 0.0f || night.noteFor > 0.0f)))
        return false;
    const Line& l = it->second[m_said[key]++ % it->second.size()];
    std::string shown = l.shown;
    if (const size_t w = shown.find("{w}"); w != std::string::npos) {
        shown = shown.substr(0, w) + news + shown.substr(w + 3);
        if (news.empty() && w > 0)
            shown.erase(w - 1, 1); // the space before it
    }
    const float lasts = std::clamp(1.8f + float(shown.size()) * 0.055f, 3.0f, 9.0f);
    night.say(shown, lasts);
    cues.push_back({StreetCue::Kind::Voice, at, l.spoken.empty() ? shown : l.spoken});
    m_hush = lasts + 5.0f;
    return true;
}

std::string StreetLife::gossip(const Tonight& tonight, const std::string& teller)
{
    static const char* everyone[] = {"ivy_kids", "flowers", "guitar_round", "noodle_rider", "fire_watch"}; // you can see these for yourself
    for (const std::string& who : {teller, std::string()})
        for (int i : tonight.talk(who)) {
            const Tonight::Entry& e = tonight.entries()[size_t(i)];
            const Event& what = tonight.eventOf(e);
            if (what.route.empty() || what.id.starts_with("launch") || std::find(m_told.begin(), m_told.end(), what.id) != m_told.end() || std::find(std::begin(everyone), std::end(everyone), what.id) != std::end(everyone))
                continue;
            m_told.push_back(what.id);
            const std::string& at = tonight.table().places()[size_t(what.route[0])].name;
            // The title is a headline, "The docks go dark"; then when and where.
            return what.title + (e.stage == Tonight::Stage::On ? ", right now. " : ", about " + clockText(std::round(e.start * 6.0f) / 6.0f) + ". ") + at + ".";
        }
    return "";
}

void StreetLife::sound(Sound& s)
{
    // A recording is read from disk the first time it's asked for, and that first time is missed:
    // so ask for each, unheard, once whoever makes it is near.
    auto ready = [&](const char* name) { s.once(name, glm::vec3(0.0f), 0.0f, 1.0f); };
    for (const Party& p : m_parties) {
        const bool near = glm::distance(flat(p.who[0].a.at), m_here) < 90.0f;
        if (near && p.kind == Kind::Watch)
            ready("street/clappers"), ready("street/watch_call");
        else if (near && p.kind == Kind::Rider)
            ready("street/bicycle_bell"), ready("street/crockery");
    }
    if (glm::distance(flat(m_calico.at), m_here) < 25.0f)
        ready("street/meow");
    for (const StreetCue& c : cues)
        switch (c.kind) {
        case StreetCue::Kind::Clappers: s.once("street/clappers", c.at, 0.75f, 9.0f); break;
        case StreetCue::Kind::Call: s.once("street/watch_call", c.at, 0.70f, 8.0f); break;
        case StreetCue::Kind::Bell: s.once("street/bicycle_bell", c.at + glm::vec3(0, 1.0f, 0), 0.65f, 7.0f); break;
        case StreetCue::Kind::Trays: s.once("street/crockery", c.at, 0.85f, 8.0f); break;
        case StreetCue::Kind::Meow: s.once("street/meow", c.at + glm::vec3(0, 0.25f, 0), 0.35f, 2.5f, 1.0f, 5000.0f); break;
        default: break; // the rats and the voices: no recordings yet
        }
    cues.clear();
    if (m_playing) // an old disc: kept low and dull, so it is the guitar you hear and not the needle
        s.from("street/guitar_1", 0, m_music, 0.55f, 4.0f, 1.0f, glm::vec3(0.0f), 4500.0f);
}

void StreetLife::again()
{
    m_parties.clear();
    m_begun.clear();
    m_told.clear();
    m_police.clear();
    m_spills.clear();
    m_strays.clear();
    m_rats.clear();
    m_trail.clear();
    m_offer.clear();
    m_flowers = m_sushi = m_tourists = m_drunks = m_fed = false;
    m_eating = m_hush = m_look = 0.0f;
    m_calico.at = {m_home.x, groundY(m_home), m_home.y};
}

// --- The ways they go ---------------------------------------------------------
glm::vec2 StreetLife::Way::at(float s, glm::vec2* dir) const
{
    if (points.size() < 2) {
        if (dir)
            *dir = {0, 1};
        return points.empty() ? glm::vec2(0.0f) : points[0];
    }
    s = std::clamp(s, 0.0f, along.back());
    const size_t i = std::clamp<size_t>(size_t(std::upper_bound(along.begin(), along.end(), s) - along.begin()), 1, points.size() - 1);
    const glm::vec2 d = points[i] - points[i - 1];
    if (dir)
        *dir = glm::normalize(d);
    return points[i - 1] + d * ((s - along[i - 1]) / std::max(along[i] - along[i - 1], 1e-4f));
}

StreetLife::Way StreetLife::route(const std::vector<glm::vec2>& places, bool wheels) const
{
    auto nearest = [&](const glm::vec2& p) {
        int best = 0;
        float least = 1e18f;
        for (size_t i = 0; i < m_net.nodes.size(); ++i)
            if (const float d = glm::distance(m_net.nodes[i].at, p); d < least && !m_net.nodes[i].out.empty())
                least = d, best = int(i);
        return best;
    };
    struct Step {
        int arc = -1;
        bool against = false;
    };
    std::vector<Step> steps;
    for (size_t leg = 0; leg + 1 < places.size(); ++leg) {
        const int from = nearest(places[leg]), to = nearest(places[leg + 1]);
        std::vector<float> cost(m_net.nodes.size(), 1e18f);
        std::vector<std::pair<int, Step>> via(m_net.nodes.size(), {-1, {}});
        using Open = std::pair<float, int>;
        std::priority_queue<Open, std::vector<Open>, std::greater<>> open;
        cost[size_t(from)] = 0.0f;
        open.push({0.0f, from});
        while (!open.empty()) {
            const auto [c, n] = open.top();
            open.pop();
            if (n == to)
                break;
            if (c > cost[size_t(n)])
                continue;
            auto go = [&, c = c, n = n](int arc, bool against) {
                const Arc& a = m_net.arcs[size_t(arc)];
                const int next = against ? a.from : a.to;
                const float d = c + a.length * (a.cls <= 1 ? 1.25f : 1.0f);
                if (d < cost[size_t(next)]) {
                    cost[size_t(next)] = d;
                    via[size_t(next)] = {n, {arc, against}};
                    open.push({d, next});
                }
            };
            for (int o : m_net.nodes[size_t(n)].out)
                go(o, false);
            for (int o : m_net.nodes[size_t(n)].in) // the wrong way up a one-way street
                if (m_net.arcs[size_t(o)].back < 0)
                    go(o, true);
        }
        std::vector<Step> part;
        for (int n = to; n != from && via[size_t(n)].first >= 0; n = via[size_t(n)].first)
            part.push_back(via[size_t(n)].second);
        steps.insert(steps.end(), part.rbegin(), part.rend());
    }
    std::vector<glm::vec2> line;
    for (const Step& st : steps) {
        const Arc& a = m_net.arcs[size_t(st.arc)];
        const float ends = std::min(wheels ? 3.5f : 4.5f + a.width * 0.35f, a.length * 0.4f);
        // By the left kerb: on the pavement behind the lamps, or in the lane beside it.
        float edge = wheels ? std::max(a.width * 0.5f - (a.parks() ? 2.9f : 1.0f), 0.4f) : a.cls <= 3 || a.width > 7.0f ? a.width * 0.5f + 1.75f : std::max(a.width * 0.5f - 0.7f, 0.8f);
        auto spot = [&](float s) {
            glm::vec2 t;
            const glm::vec2 on = a.at(st.against ? a.length - s : s, &t);
            return on - right(st.against ? -t : t) * edge;
        };
        if (!wheels && a.cls <= 3 && !m_city.pavement(spot(a.length * 0.5f)))
            edge = -edge; // one half of a split avenue
        const int n = std::max(1, int((a.length - 2.0f * ends) / 5.0f));
        for (int i = 0; i <= n; ++i)
            line.push_back(spot(glm::mix(ends, a.length - ends, float(i) / float(n))));
    }
    for (int pass = 0; pass < 2 && line.size() > 2; ++pass) { // corners taken in a curve
        std::vector<glm::vec2> soft{line.front()};
        for (size_t i = 0; i + 1 < line.size(); ++i) {
            soft.push_back(glm::mix(line[i], line[i + 1], 0.25f));
            soft.push_back(glm::mix(line[i], line[i + 1], 0.75f));
        }
        soft.push_back(line.back());
        line = std::move(soft);
    }
    Way w;
    for (const glm::vec2& p : line) {
        const float d = w.points.empty() ? 1.0f : glm::distance(p, w.points.back());
        if (d < 0.05f)
            continue;
        w.along.push_back(w.points.empty() ? 0.0f : w.along.back() + d);
        w.points.push_back(p);
    }
    return w;
}

void StreetLife::begin(Kind kind, int entry, const std::vector<glm::vec2>& places, float late)
{
    Party p;
    p.kind = kind;
    p.entry = entry;
    static const std::vector<Role> roles[] = {{Role::Guitarist}, {Role::FlowerSeller}, {Role::WatchClappers, Role::WatchLantern}, {Role::NoodleRider}, {Role::TouristMan, Role::TouristLady}, {Role::DrunkOne, Role::DrunkTwo},
                                              {Role::IvyNavy, Role::IvyGirl, Role::IvyKhaki, Role::IvyOlive, Role::IvyScarf}};
    for (Role r : roles[size_t(kind)]) {
        One o;
        o.a.role = r;
        o.a.seed = m_rng.next();
        p.who.push_back(o);
    }
    if (kind == Kind::Kids) {
        // Two knots of them by the shop fronts, bags in hand, where the pavement has
        // room; along a narrow one, in a row with their backs to the glass.
        auto clear = [&](const glm::vec2& at) { // of lamp posts and what else stands about
            const City::Cell* c = m_city.cellFor(at);
            return c && std::none_of(c->posts.begin(), c->posts.end(), [&](int i) { return glm::distance(m_city.posts[size_t(i)].at, at) < 0.75f; })
                && std::none_of(c->sets.begin(), c->sets.end(), [&](const City::Set& q) { return glm::distance(flat(q.at), at) < 1.0f; });
        };
        float least = 1e9f, mid = 0.0f, edge = 0.0f;
        const Arc* on = nullptr;
        for (const bool row : {false, true}) {
            if (on)
                break;
            for (int i : m_net.near(places[0], 60.0f)) {
                const Arc& a = m_net.arcs[size_t(i)];
                const bool narrow = a.cls > 3 && a.width <= 7.0f; // where people walk in the road; else behind their line
                for (float s = 10.0f; s < a.length - 10.0f; s += 2.0f)
                    for (float e : {a.width * 0.5f + (narrow ? 1.7f : 5.2f), a.width * 0.5f + (narrow ? 1.0f : 4.4f), a.width * 0.5f + (narrow ? 0.6f : 3.6f), a.width * 0.5f + (narrow ? 0.4f : 2.9f)}) {
                        const float d = glm::distance(a.at(s), places[0]);
                        if (d > std::min(least, 75.0f))
                            continue;
                        std::array<glm::vec2, 5> posts;
                        std::array<float, 5> faces;
                        bool room = true;
                        for (size_t k = 0; k < 5; ++k) {
                            glm::vec2 t;
                            const bool first = k < 3;
                            if (row) {
                                const glm::vec2 c = a.at(s + (float(k) - 2.0f) * 0.74f + (first ? -0.4f : 0.4f), &t);
                                posts[k] = c - right(t) * e;
                                faces[k] = yawOf(right(t) + t * (k % 2 ? -0.7f : 0.7f));
                            } else {
                                const glm::vec2 c = a.at(s + (first ? -1.9f : 1.7f), &t), hub = c - right(t) * e;
                                const float an = kTau * (float(first ? k : k - 3) + 0.2f) / (first ? 3.0f : 2.0f);
                                const glm::vec2 out = (t * std::cos(an) + right(t) * std::sin(an)) * (first ? 0.78f : 0.7f);
                                posts[k] = hub + out;
                                faces[k] = yawOf(-out);
                            }
                            room = room && clear(posts[k]) && m_city.pavement(posts[k]) && m_city.pavement(posts[k] - right(t) * 0.42f); // clear of the wall
                        }
                        if (!room)
                            continue;
                        least = d, on = &a, mid = s, edge = e;
                        for (size_t k = 0; k < 5; ++k)
                            p.who[k].post = posts[k], p.who[k].face = faces[k];
                    }
            }
        }
        if (!on)
            return;
        // Their way out is along the street, round the corner and well off; the police come the other way.
        const glm::vec2 hub = on->at(mid);
        auto leave = [&](bool back) {
            std::vector<glm::vec2> line;
            const float end = back ? 5.0f : on->length - 5.0f;
            const int n = std::max(1, int(std::abs(end - mid) / 4.0f));
            for (int k = 0; k <= n; ++k) {
                glm::vec2 t;
                const glm::vec2 c = on->at(glm::mix(mid, end, float(k) / float(n)), &t);
                line.push_back(c - right(t) * edge);
            }
            Way best;
            for (size_t k = 1; k < places.size(); ++k) {
                Way w = route({m_net.nodes[size_t(back ? on->from : on->to)].at, places[k]}, false);
                const bool past = std::any_of(w.points.begin(), w.points.end(), [&](const glm::vec2& q) { return glm::distance(q, hub) < on->width + 6.0f; });
                if (!past && w.length() > 60.0f && (best.points.empty() || w.length() < best.length()))
                    best = std::move(w);
            }
            line.insert(line.end(), best.points.begin(), best.points.end());
            Way w;
            for (const glm::vec2& q : line) {
                const float d = w.points.empty() ? 1.0f : glm::distance(q, w.points.back());
                if (d < 0.05f)
                    continue;
                w.along.push_back(w.points.empty() ? 0.0f : w.along.back() + d);
                w.points.push_back(q);
            }
            return w;
        };
        p.way = leave(true);
        m_beat = leave(false);
        if (p.way.length() < m_beat.length() && p.way.length() < 90.0f)
            std::swap(p.way, m_beat);
    } else {
        p.way = route(places, kind == Kind::Rider);
        if (p.way.points.size() < 2)
            return;
        p.stop = m_rng.range(15.0f, 45.0f);
        for (float t = 0.0f; t < std::min(late, 3000.0f) && !p.over; t += 0.5f) // whatever of it you've missed
            stroll(p, 0.5f, 1.0f);
    }
    place(p, 0.0f, true);
    m_parties.push_back(std::move(p));
}

void StreetLife::stroll(Party& p, float dt, float haste) const
{
    if (p.stay > 0.0f) {
        p.stay -= dt;
        return;
    }
    const float step = kPace[size_t(p.kind)] * haste * dt;
    p.s += p.dir * step;
    if (p.kind != Kind::Rider && p.kind != Kind::Watch && (p.stop -= step) < 0.0f) {
        p.stay = p.kind == Kind::Guitar ? 32.0f : p.kind == Kind::Flowers ? 18.0f : p.kind == Kind::Tourists ? 22.0f : 14.0f;
        p.stop = p.kind == Kind::Drunks ? 34.0f : p.kind == Kind::Tourists ? 48.0f : 62.0f;
    }
    if (p.s > p.way.length() || p.s < 0.0f) { // the end of the round: back the way they came
        p.s = std::clamp(p.s, 0.0f, p.way.length());
        p.dir = -p.dir;
        p.over = true;
    }
}

// --- Moving about ---------------------------------------------------------------
void StreetLife::walk(One& o, const glm::vec2& to, float face, float most, float dt, bool snap)
{
    glm::vec2 at = flat(o.a.at);
    if (snap || glm::distance(at, to) > 60.0f) {
        o.ground = groundY(to);
        o.a.at = {to.x, o.ground, to.y};
        o.a.yaw = face;
        o.a.speed = 0.0f;
        return;
    }
    const glm::vec2 d = to - at;
    const float off = glm::length(d), pace = off < 0.06f ? 0.0f : std::min(off * 2.2f, most);
    o.a.yaw = turnTo(o.a.yaw, off > 0.25f ? yawOf(d) : face, dt * (most > 2.5f ? 7.0f : 3.6f));
    const float along = off > 1e-4f ? std::max(0.2f, glm::dot(d / off, ahead(o.a.yaw))) : 0.0f; // nobody walks sideways
    const float step = std::min(pace * along * dt, off);
    if (step > 0.0f) {
        at += d / off * step;
        o.ground = groundY(at);
    }
    o.a.at = {at.x, o.a.at.y + std::clamp(o.ground - o.a.at.y, -dt * 1.2f, dt * 1.2f), at.y};
    o.a.step(dt, step, pace * along);
    if (o.ground == 0.0f)
        m_inRoad.push_back(at);
}

// Smooth on his wheels: on the line, turning with it, leaning into the turn.
void StreetLife::ride(Party& p, float dt, bool snap)
{
    Actor& a = p.who[0].a;
    glm::vec2 dir;
    auto line = [&](float s) {
        const glm::vec2 q = p.way.at(s, &dir);
        return p.dir < 0.0f ? q + right(dir) * 2.4f : q; // coming back, the other side of the lane
    };
    const glm::vec2 before = flat(a.at), now = line(p.s), next = line(p.s + p.dir * 2.2f);
    const float want = glm::distance(next, now) > 0.1f ? yawOf(next - now) : a.yaw, step = glm::distance(before, now);
    if (snap || step > 12.0f || dt <= 0.0f) {
        a.at = {now.x, groundY(now), now.y};
        a.yaw = want;
        return;
    }
    const float was = a.yaw;
    a.yaw = turnTo(a.yaw, want, dt * 2.6f);
    const float rate = std::remainder(a.yaw - was, kTau) / dt;
    a.lean += (std::clamp(rate * a.speed / 9.8f, -0.35f, 0.35f) - a.lean) * std::min(1.0f, dt * 5.0f);
    a.steer += (std::clamp(rate * 1.15f / std::max(a.speed, 1.0f), -0.6f, 0.6f) - a.steer) * std::min(1.0f, dt * 6.0f);
    a.at = {now.x, a.at.y + std::clamp(groundY(now) - a.at.y, -dt * 1.5f, dt * 1.5f), now.y};
    a.step(dt, step, step / dt);
    m_inRoad.push_back(now);
}

void StreetLife::place(Party& p, float dt, bool snap)
{
    if (p.kind == Kind::Rider)
        return ride(p, dt, snap);
    if (p.kind == Kind::Kids) {
        for (One& o : p.who)
            walk(o, o.post, o.face, 1.3f, dt, snap);
        return;
    }
    glm::vec2 dir;
    const glm::vec2 at = p.way.at(p.s, &dir), on = dir * p.dir, road = right(dir); // the road is to the right of the way out
    for (size_t i = 0; i < p.who.size(); ++i) {
        glm::vec2 to = at;
        float face = yawOf(p.stay > 0.0f ? road : on);
        if (i == 1) { // the other one: beside, or a step behind with the lantern
            to += p.kind == Kind::Watch ? -on * 1.25f + road * 0.45f : p.stay > 0.0f ? dir * 0.95f : road * 0.85f - on * 0.15f;
            if (p.kind == Kind::Tourists && p.stay > 0.0f)
                face = yawOf(road * 0.7f - dir * 0.8f);
        }
        if (p.stay > 0.0f)
            to -= road * 0.35f; // back from the kerb
        if (p.block > 1.2f)
            to -= road * 0.7f * std::min(p.block - 1.2f, 1.0f); // round you
        walk(p.who[i], to, face, kPace[size_t(p.kind)] * (p.fright > 0.0f ? 2.6f : 1.55f), dt, snap);
    }
}

// --- The Ivy kids ---------------------------------------------------------------
void StreetLife::kids(Party& p, float dt, const You& you, float rain, float hour, const Tonight& tonight, Night& night)
{
    const glm::vec2 here = flat(you.feet), mid = (p.who[0].post + p.who[3].post) * 0.5f;
    const float far = glm::distance(here, mid);
    const int raid = tonight.find("kids_moved_on");
    const bool police = raid >= 0 && tonight.entries()[size_t(raid)].stage == Tonight::Stage::On;
    if (police && m_police.empty() && !p.gone) // two of them, from up the street
        for (float side : {-0.5f, 0.5f}) {
            Officer o;
            o.who.role = Role::Policeman;
            o.who.seed = m_rng.next();
            o.side = side;
            o.s = std::min(48.0f, m_beat.length());
            m_police.push_back(o);
        }
    for (Officer& o : m_police) {
        const float want = police || p.spilled ? 1.3f : m_beat.length(); // job done, back up the street
        const float v = std::min(std::abs(want - o.s) * 1.5f, 1.55f), step = v * dt;
        const bool in = want < o.s;
        o.s += in ? -step : step;
        glm::vec2 d;
        const glm::vec2 on = m_beat.at(o.s, &d), now = on + right(d) * o.side;
        if (v > 0.1f)
            o.who.yaw = o.who.at == glm::vec3(0.0f) ? yawOf(in ? -d : d) : turnTo(o.who.yaw, yawOf(in ? -d : d), dt * 3.0f);
        o.who.at = {now.x, groundY(now), now.y};
        o.who.step(dt, step, v);
    }
    if (!m_police.empty() && !p.gone && glm::distance(flat(m_police[0].who.at), mid) < 14.0f) {
        p.gone = true;
        if (far < 60.0f)
            speak(night, "kid_police", p.who[0].a.at, true);
        const Tonight::Entry& e = tonight.entries()[size_t(raid)]; // one is slower than the rest, some nights
        p.spilled = e.outcome >= 0 && tonight.eventOf(e).outcomes[size_t(e.outcome)].id == "one_caught";
    }
    if (!police && hour > tonight.entries()[size_t(p.entry)].end)
        p.gone = true;
    // Someone running at them, or a car coming close, is enough.
    if (far < 9.0f && glm::length(you.velocity) > (you.onFoot ? 4.0f : 7.0f) && glm::dot(you.velocity, mid - here) > 0.0f && p.fright <= 0.0f && !p.gone) {
        p.fright = 32.0f;
        speak(night, "kid_police", p.who[0].a.at, true);
    }
    p.fright = std::max(0.0f, p.fright - dt);
    const bool away = p.gone || p.fright > 6.0f;
    p.beat += dt;
    // Off along the pavement in a string; after a scare only to the corner, and back again.
    const float bolt = p.gone ? p.way.length() : std::min(45.0f, p.way.length());
    p.s = away ? std::min(p.s + 4.6f * dt, std::max(bolt, p.s)) : std::max(0.0f, p.s - 1.35f * dt);
    for (size_t i = 0; i < p.who.size(); ++i) {
        One& o = p.who[i];
        if (p.spilled && i == 3) {
            o.a.become(Act::Cower);
            walk(o, o.post, o.face, 1.0f, dt, false);
            if (far < 12.0f && p.quiet <= 0.0f && speak(night, "kid_caught", o.a.at))
                p.quiet = 30.0f;
            continue;
        }
        if (away) {
            o.a.become(Act::Idle);
            o.a.lookYaw = 0.0f;
            o.a.umbrella = false;
glm::vec2 d;
            const glm::vec2 on = p.way.at(p.s - float(i) * 1.15f, &d), to = on + right(d) * (float(i % 2) * 0.7f - 0.35f);
            walk(o, to, yawOf(d), 5.0f - 0.1f * float(i), dt, false);
            continue;
        }
        if (p.s > 0.0f) { // strolling back as if nothing had happened
            glm::vec2 d;
            const glm::vec2 on = p.way.at(p.s - float(i) * 1.15f, &d), to = on + right(d) * (float(i % 2) * 0.7f - 0.35f);
            walk(o, to, yawOf(-d), 1.7f, dt, false);
            o.a.become(Act::Idle);
            o.a.umbrella = rain > 0.12f && i != 2;
            if (wind)
                wind(o.a, dt);
            continue;
        }
        walk(o, o.post, o.face, 1.4f, dt, false);
        o.a.umbrella = rain > 0.12f && i != 2;
        if (wind)
            wind(o.a, dt);
        o.a.soaked = std::min(1.0f, rain * (o.a.umbrella ? 0.3f : 1.0f));
        // One talks, the others listen; now and then somebody looks up the street.
        const auto turn = size_t(p.beat / 5.0f);
        const size_t knot = i < 3 ? 0 : 3, n = i < 3 ? 3 : 2;
        o.a.become(knot + (turn + knot) % n == i ? Act::Talk : (turn + i) % 4 == 0 ? Act::Idle : Act::Listen);
        float look = far < 5.5f ? std::remainder(yawOf(here - flat(o.a.at)) - o.a.yaw, kTau) : (turn * 7 + i * 3) % 5 == 0 ? ((turn + i) % 2 ? 1.0f : -1.0f) : 0.0f;
        look = std::abs(look) < 1.5f ? std::clamp(look, -1.0f, 1.0f) : 0.0f;
        o.a.lookYaw += (look - o.a.lookYaw) * std::min(1.0f, dt * 4.0f);
    }
    if (!away && far < 7.0f && p.quiet <= 0.0f && speak(night, rain > 0.4f ? "kid_rain" : p.met ? "kid_idle" : "kid_ask", p.who[0].a.at)) {
        p.met = true;
        p.quiet = 16.0f;
    }
}

// --- Noodles, coming through ------------------------------------------------------
void StreetLife::delivery(Party& p, float dt, const You& you, float rain, const Tonight& tonight, Night& night)
{
    Actor& a = p.who[0].a;
    glm::vec2 dir;
    p.way.at(p.s, &dir);
    const glm::vec2 to = flat(you.feet) - flat(a.at);
    const float far = glm::length(to), front = glm::dot(to, dir * p.dir), aside = std::abs(glm::dot(to, right(dir)));
    const bool blocked = front > 0.0f && front < 6.0f && aside < 1.0f;
    p.block = std::clamp(p.block + (blocked ? dt : -dt), 0.0f, 0.65f);
    if (front > 1.0f && front < 13.0f && aside < 1.6f && p.quiet <= 0.0f && !a.empty) {
        cues.push_back({StreetCue::Kind::Bell, a.at, ""});
        speak(night, rain > 0.35f ? "rider_rain" : "rider_shout", a.at, true);
        p.quiet = 7.0f;
    }
    const Tonight::Entry& e = tonight.entries()[size_t(p.entry)];
    const bool fated = e.outcome >= 0 && tonight.eventOf(e).outcomes[size_t(e.outcome)].id == "trays_down" && tonight.hour() > glm::mix(e.start, e.end, 0.6f) && p.dir > 0.0f;
    const bool hit = far < (you.onFoot ? 0.95f : 2.4f) && a.speed > 1.5f;
    if (!a.empty && (hit || fated)) {
        p.spilled = a.empty = true;
        p.stay = 6.0f;
        const float down = a.yaw - 0.5f; // off his right shoulder
        const glm::vec2 on = flat(a.at) + ahead(down) * 1.1f;
        m_spills.push_back({{on.x, groundY(on) + 0.002f, on.y}, down});
        cues.push_back({StreetCue::Kind::Trays, a.at, ""});
        if (far < 40.0f)
            speak(night, "rider_crash", a.at, true);
    }
    if (p.stay > 0.0f) { // nobody balances standing still: he rolls on slowly, looking back at it
        p.stay -= dt;
        p.s = std::clamp(p.s + p.dir * 0.9f * dt, 0.0f, p.way.length());
    } else
        stroll(p, dt, (1.0f - p.block) * (rain > 0.35f ? 1.15f : 1.0f));
    if (p.dir < 0.0f)
        a.empty = true; // delivered
    a.lookYaw += ((p.stay > 0.0f ? -1.0f : 0.0f) - a.lookYaw) * std::min(1.0f, dt * 3.0f);
    ride(p, dt, false);
}

// --- Everyone on foot --------------------------------------------------------------
void StreetLife::strollers(Party& p, float dt, const You& you, float seconds, float rain, Night& night)
{
    const glm::vec2 here = flat(you.feet);
    Actor& lead = p.who[0].a;
    const glm::vec2 to = here - flat(lead.at);
    const float far = glm::length(to), speed = glm::length(you.velocity);
    const bool wet = rain > 0.10f, pouring = rain > 0.45f, facing = far < 4.5f && you.onFoot;
    // A car or somebody running straight at them.
    if (far < 6.0f && speed > (you.onFoot ? 4.6f : 5.0f) && glm::dot(you.velocity, -to) > 0.5f * speed * far)
        p.fright = 2.5f;
    p.fright = std::max(0.0f, p.fright - dt);
    // In the way? They wait a moment, then go round.
    glm::vec2 dir;
    p.way.at(p.s, &dir);
    const float front = glm::dot(to, dir * p.dir), aside = std::abs(glm::dot(to, right(dir)));
    const bool blocked = front > 0.0f && front < 1.6f && aside < 0.7f && p.stay <= 0.0f;
    p.block = std::clamp(p.block + (blocked ? dt : -dt * 0.4f), 0.0f, 2.4f);
    if (p.kind == Kind::Guitar && pouring && p.song <= 0.0f)
        p.stay = 0.0f; // no playing in this
    if (!(blocked && p.block < 1.2f) && p.song <= 0.0f)
        stroll(p, dt, pouring && p.kind != Kind::Drunks ? 1.45f : 1.0f);
    p.song = std::max(0.0f, p.song - dt);
    place(p, dt, false);

    for (size_t k = 0; k < p.who.size(); ++k) {
        Actor& a = p.who[k].a;
        a.umbrella = wet && (p.kind == Kind::Flowers || p.kind == Kind::Tourists || (p.kind == Kind::Watch && k == 1));
        if (wind)
            wind(a, dt);
        a.soaked = p.kind == Kind::Drunks ? 0.0f : std::min(1.0f, rain * (a.umbrella ? 0.35f : 1.0f));
        const glm::vec2 d = here - flat(a.at);
        const float look = std::remainder(yawOf(d) - a.yaw, kTau);
        a.lookYaw += ((glm::length(d) < 5.0f && std::abs(look) < 1.6f ? std::clamp(look, -1.05f, 1.05f) : 0.0f) - a.lookYaw) * std::min(1.0f, dt * 4.0f);
        const bool still = a.speed < 0.25f;
        if (facing && still && p.kind != Kind::Watch && std::abs(look) > 0.4f) // stopped, and you're here: round to you
            a.yaw = turnTo(a.yaw, a.yaw + look, dt * 5.0f);
        Act act = Act::Idle;
        if (p.fright > 0.0f)
            act = Act::Cower;
        else if (p.kind == Kind::Guitar)
            act = p.stay > 0.0f && still ? Act::Perform : Act::Idle;
        else if (p.kind == Kind::Flowers)
            act = still && !a.umbrella ? Act::Offer : Act::Idle;
        else if (p.kind == Kind::Watch)
            act = k == 0 ? Act::Perform : Act::Idle;
        else if (p.kind == Kind::Tourists)
            act = !still ? Act::Idle : k == 0 ? (facing && !p.paid ? Act::Talk : Act::Look) : std::fmod(seconds, 14.0f) < 5.0f ? Act::Point : Act::Talk;
        else
            act = p.stay > 0.0f ? Act::Perform : Act::Idle;
        a.become(act);
    }
    if (p.kind == Kind::Guitar && lead.act == Act::Perform) {
        m_playing = true;
        m_music = lead.at + glm::vec3(0, 1.1f, 0);
    }
    if (p.kind == Kind::Watch) { // struck twice, and the call
        const float was = p.beat;
        p.beat += dt;
        auto past = [&](float t) { return was < t && p.beat >= t; };
        if (past(kStrikes[0]) || past(kStrikes[1]))
            cues.push_back({StreetCue::Kind::Clappers, lead.at + glm::vec3(0, 1.2f, 0), ""});
        if (past(2.3f)) {
            cues.push_back({StreetCue::Kind::Call, lead.at + glm::vec3(0, 1.5f, 0), ""});
            if (far < 26.0f && p.quiet <= 0.0f && speak(night, "watch_call", lead.at))
                p.quiet = 24.0f;
        }
        if (p.beat > 9.0f) {
            p.beat = 0.0f;
            lead.strike = 0.0f;
        }
    }
    // What they say as you come by.
    if (far < 7.0f && p.quiet <= 0.0f && p.song <= 0.0f) {
        const char* key = p.kind == Kind::Guitar     ? (pouring ? "guitar_rain" : "guitar_hello")
                          : p.kind == Kind::Flowers  ? (pouring ? "flower_rain" : "flower_hello")
                          : p.kind == Kind::Watch    ? "watch_hello"
                          : p.kind == Kind::Tourists ? (pouring ? "tourist_rain" : p.met || p.paid ? "tourist_lost" : "tourist_ask")
                                                     : (pouring ? "drunk_rain" : p.stay > 0.0f ? "drunk_sing" : "drunk_talk");
        if (speak(night, key, lead.at)) {
            p.met = true;
            p.quiet = m_rng.range(18.0f, 30.0f);
        }
    }
}

// --- Cats and rats ----------------------------------------------------------------
void StreetLife::watchYou(Beasts::Cat& c, const glm::vec2& here, float reach) const
{
    const glm::vec2 to = here - flat(c.at);
    const float look = std::remainder(yawOf(to) - c.yaw, kTau);
    const bool sees = glm::length(to) < reach && std::abs(look) < 1.7f;
    c.lookYaw = sees ? std::clamp(look, -1.1f, 1.1f) : 0.0f;
    c.lookPitch = sees ? std::clamp(std::atan2(1.3f, glm::length(to) + 0.4f), 0.0f, 0.7f) : 0.0f;
}

void StreetLife::strays(float dt, const You& you, float rain)
{
    const glm::vec2 here = flat(you.feet);
    // Some lanes have one, always the same.
    if (m_look <= 0.0f) {
        std::erase_if(m_strays, [&](const Stray& s) { return glm::distance(flat(s.cat.at), here) > 95.0f; });
        for (int i : m_net.near(here, 80.0f)) {
            const Arc& a = m_net.arcs[size_t(i)];
            Rng r(uint64_t(i) * 77 + 5);
            if (a.cls < 4 || a.length < 16.0f || (a.back >= 0 && a.back < i) || r.below(5) != 0 || m_strays.size() > 5 || std::any_of(m_strays.begin(), m_strays.end(), [&](const Stray& s) { return s.arc == i; }))
                continue;
            const float at = a.length * r.range(0.3f, 0.7f), side = r.below(2) ? 1.0f : -1.0f;
            glm::vec2 d;
            const glm::vec2 on = a.at(at, &d), p = on + right(d) * (side * std::max(a.width * 0.5f - 0.4f, 0.6f));
            if (m_city.groundAt(p) < 0 || glm::distance(p, m_home) < 12.0f || glm::distance(p, here) > 80.0f)
                continue;
            Stray s;
            s.arc = i;
            s.run = d;
            s.cat.seed = r.next();
            s.cat.coat = Beasts::Coat(1 + r.below(3));
            s.cat.pose = r.below(3) ? Beasts::Pose::Sit : Beasts::Pose::Loaf;
            s.cat.at = {p.x, groundY(p), p.y};
            s.cat.yaw = yawOf(-right(d) * side) + r.range(-0.7f, 0.7f);
            for (int k = 0; k < 60; ++k)
                s.cat.step(0.05f, 0.0f, 0.0f);
            m_strays.push_back(s);
        }
    }
    for (Stray& s : m_strays) {
        const glm::vec2 at = flat(s.cat.at), to = here - at;
        if (s.fled <= 0.0f && glm::length(to) < (glm::length(you.velocity) > 3.0f ? 7.0f : 1.9f)) {
            s.fled = 0.01f;
            if (glm::dot(s.run, to) > 0.0f)
                s.run = -s.run;
        }
        if (s.fled <= 0.0f) {
            if (rain > 0.5f)
                s.cat.pose = Beasts::Pose::Loaf;
            watchYou(s.cat, here, 9.0f);
            s.cat.step(dt, 0.0f, 0.0f);
        } else if (s.fled < 40.0f) { // off down the lane, close to the wall
            s.cat.pose = Beasts::Pose::Stand;
            s.cat.fear = 1.0f;
            s.cat.lookYaw = s.cat.lookPitch = 0.0f;
            s.cat.yaw = turnTo(s.cat.yaw, yawOf(s.run), dt * 9.0f);
            const float v = std::min(6.0f, s.cat.speed + 2.4f), step = v * dt;
            const glm::vec2 now = at + ahead(s.cat.yaw) * step;
            s.fled += step;
            s.cat.at = {now.x, groundY(now), now.y};
            s.cat.step(dt, step, v);
        }
    }
}

void StreetLife::calico(float dt, const You& you)
{
    Beasts::Cat& c = m_calico;
    const glm::vec2 here = flat(you.feet), cat = flat(c.at);
    const float gap = glm::distance(cat, here);
    if (!you.onFoot || (!m_trail.empty() && glm::distance(m_trail.back(), here) > 8.0f))
        m_trail.clear(); // you came some other way
    if (you.onFoot && (m_trail.empty() || glm::distance(m_trail.back(), here) > 0.6f))
        m_trail.push_back(here);
    if (m_trail.size() > 90)
        m_trail.pop_front();
    m_eating = std::max(0.0f, m_eating - dt);
    float v = 0.0f;
    glm::vec2 way(0.0f);
    if (m_eating > 0.0f) {
        c.pose = Beasts::Pose::Stand;
        c.lookYaw = c.lookPitch = 0.0f;
        way = flat(m_dish) - cat;
        c.yaw = turnTo(c.yaw, yawOf(way), dt * 4.0f);
        v = glm::length(way) > 0.29f ? 0.45f : 0.0f;
    } else if (m_fed && !m_trail.empty()) {
        if (gap > 45.0f && m_trail.size() > 24) // she finds you again; she never says how
            c.at = {m_trail.front().x, groundY(m_trail.front()), m_trail.front().y};
        else if (gap > 1.9f && gap <= 45.0f) {
            // Along your own steps, so never through a wall.
            size_t near = 0;
            for (size_t i = 0; i < m_trail.size(); ++i)
                if (glm::distance(m_trail[i], cat) < glm::distance(m_trail[near], cat))
                    near = i;
            way = m_trail[std::min(near + 2, m_trail.size() - 1)] - cat;
            v = std::clamp((gap - 1.5f) * 1.1f, 0.0f, 6.2f);
        }
    }
    const bool moves = v > 0.12f && glm::length(way) > 0.05f;
    c.eat += ((m_eating > 0.0f && !moves ? 1.0f : 0.0f) - c.eat) * std::min(1.0f, dt * 3.0f);
    c.tail += ((m_fed && moves ? 1.0f : 0.0f) - c.tail) * std::min(1.0f, dt * 2.0f);
    if (moves) {
        c.pose = Beasts::Pose::Stand;
        m_sat = 0.0f;
        c.lookYaw = c.lookPitch = 0.0f;
        c.yaw = turnTo(c.yaw, yawOf(way), dt * 7.0f);
        const float step = v * dt;
        const glm::vec2 now = cat + ahead(c.yaw) * step;
        c.at = {now.x, groundY(now), now.y};
        c.step(dt, step, v);
        return;
    }
    m_sat += dt;
    if (m_eating <= 0.0f) {
        if (m_fed && gap > 0.8f && c.pose == Beasts::Pose::Stand)
            c.yaw = turnTo(c.yaw, yawOf(here - cat), dt * 2.5f); // sits down facing you
        watchYou(c, here, 12.0f);
        if (m_sat > 1.5f)
            c.pose = Beasts::Pose::Sit;
    }
    c.step(dt, 0.0f, 0.0f);
}

// When the drains fill they come up all together and look for a dry one.
void StreetLife::rats(float dt, const glm::vec2& here, bool many, bool few)
{
    m_drain -= dt;
    if (m_drain <= 0.0f && (many || few) && m_rats.empty()) {
        m_drain = many ? m_rng.range(8.0f, 18.0f) : m_rng.range(25.0f, 60.0f);
        const std::vector<int> near = m_net.near(here, 40.0f);
        for (int tries = 0; tries < 40 && !near.empty() && m_rats.empty(); ++tries) {
            const Arc& a = m_net.arcs[size_t(near[m_rng.below(uint32_t(near.size()))])];
            if (a.length < 24.0f)
                continue;
            const float s0 = m_rng.range(3.0f, a.length - 20.0f), side = m_rng.below(2) ? 1.0f : -1.0f, run = std::min(a.length - s0 - 3.0f, m_rng.range(14.0f, 26.0f));
            glm::vec2 d;
            const glm::vec2 on = a.at(s0, &d), p = on + right(d) * (side * (a.width * 0.5f - 0.24f));
            const float far = glm::distance(p, here);
            if (far < 6.0f || far > 22.0f || m_city.groundAt(p) != 0 || m_city.groundAt(p + d * run * 0.5f) != 0 || m_city.groundAt(p + d * run) != 0)
                continue;
            const uint32_t n = many ? 9 + m_rng.below(8) : 1 + m_rng.below(2);
            float back = 0.0f;
            for (uint32_t i = 0; i < n; ++i) {
                Scurry r;
                r.from = p + right(d) * (side * m_rng.range(-0.18f, 0.04f));
                r.dir = d;
                r.s = -back;
                r.far = run;
                r.rat.seed = m_rng.next();
                back += m_rng.range(0.28f, 0.55f);
                m_rats.push_back(r);
            }
            if (many)
                cues.push_back({StreetCue::Kind::Rats, {p.x, 0.0f, p.y}, ""});
        }
        if (m_rats.empty())
            m_drain = 1.5f; // nowhere fit: look again soon
    }
    for (Scurry& r : m_rats) {
        const float odd = float(r.rat.seed % 5), v = 2.9f + 0.6f * std::sin(odd * 2.0f + r.s * 0.7f), step = v * dt;
        r.s += step;
        const glm::vec2 at = r.from + r.dir * r.s + right(r.dir) * (0.05f * std::sin(r.s * 2.1f + odd));
        // Up through a grating, and down through another.
        const float shown = std::min(glm::smoothstep(0.0f, 0.45f, r.s), 1.0f - glm::smoothstep(r.far - 0.45f, r.far, r.s));
        r.rat.at = {at.x, -0.13f * (1.0f - shown), at.y};
        r.rat.yaw = yawOf(r.dir + right(r.dir) * (0.105f * std::cos(r.s * 2.1f + odd)));
        r.rat.step(step, v);
    }
    std::erase_if(m_rats, [](const Scurry& r) { return r.s > r.far; });
}

// --- A moment of it all ---------------------------------------------------------------
void StreetLife::update(float dt, const You& you, float hour, float seconds, float rain, const Tonight& tonight, Night& night)
{
    cues.clear();
    m_inRoad.clear();
    m_offer.clear();
    m_with = -1;
    m_playing = false;
    m_hush = std::max(0.0f, m_hush - dt);
    const glm::vec2 here = m_here = flat(you.feet);
    m_look -= dt;
    if (m_look <= 0.0f) { // who's out now?
        static const std::pair<const char*, Kind> mine[] = {{"guitar_round", Kind::Guitar}, {"flowers", Kind::Flowers}, {"fire_watch", Kind::Watch}, {"noodle_rider", Kind::Rider}, {"ivy_kids", Kind::Kids}};
        const std::vector<Place>& places = tonight.table().places();
        for (size_t i = 0; i < tonight.entries().size(); ++i) {
            const Tonight::Entry& e = tonight.entries()[i];
            if (e.stage != Tonight::Stage::On || std::find(m_begun.begin(), m_begun.end(), int(i)) != m_begun.end())
                continue;
            m_begun.push_back(int(i));
            for (const auto& [id, kind] : mine)
                if (tonight.eventOf(e).id == id && std::none_of(m_parties.begin(), m_parties.end(), [k = kind](const Party& p) { return p.kind == k; })) {
                    std::vector<glm::vec2> by;
                    for (int p : tonight.eventOf(e).route)
                        by.push_back(places[size_t(p)].at);
                    if (kind == Kind::Kids) // ways off
                        for (const char* off : {"sukiya", "ginza_south", "crossing", "arches"})
                            if (const int p = tonight.table().place(off); p >= 0)
                                by.push_back(places[size_t(p)].at);
                    begin(kind, int(i), by, (hour - e.start) * kHour);
                }
        }
        auto at = [&](const char* id) { const int p = tonight.table().place(id); return p < 0 ? glm::vec2(0.0f) : places[size_t(p)].at; };
        if (!m_tourists && hour < 23.0f) {
            begin(Kind::Tourists, -1, {at("crossing"), at("ginza_north"), at("gaslight"), at("sukiya"), at("miyuki"), at("crossing")}, (hour - 18.0f) * kHour);
            m_tourists = true;
        }
        if (!m_drunks && hour > 20.0f && hour < 25.5f) {
            begin(Kind::Drunks, -1, {at("ginza_end"), at("ginza_south"), at("miyuki"), at("sukiya"), at("arches")}, (hour - 20.0f) * kHour);
            m_drunks = true;
        }
    }
    bool flood = false;
    for (int i : tonight.onNear(here, 160.0f))
        for (const Effect& e : tonight.eventOf(tonight.entries()[size_t(i)]).effects)
            flood = flood || e.key == "flood";

    float nearest = 2.7f;
    for (size_t i = 0; i < m_parties.size(); ++i) {
        Party& p = m_parties[i];
        p.quiet -= dt;
        if (p.kind == Kind::Kids)
            kids(p, dt, you, rain, hour, tonight, night);
        else if (p.kind == Kind::Rider)
            delivery(p, dt, you, rain, tonight, night);
        else
            strollers(p, dt, you, seconds, rain, night);
        if (p.kind == Kind::Rider || p.gone || p.fright > 0.0f)
            continue;
        std::string offer;
        switch (p.kind) {
        case Kind::Guitar: offer = p.song > 0.0f || rain > 0.45f ? "" : "Ask for a song, $1"; break;
        case Kind::Flowers: offer = m_flowers ? "" : "Buy a bunch of flowers, $1"; break;
        case Kind::Watch: offer = "Ask the fire watch what they've seen"; break;
        case Kind::Tourists: offer = p.paid ? "" : "Show them the way to their hotel"; break;
        case Kind::Drunks: offer = p.paid ? "" : "Point them toward the station"; break;
        default: {
            const int raid = tonight.find("kids_moved_on");
            const Tonight::Entry* e = raid < 0 ? nullptr : &tonight.entries()[size_t(raid)];
            const bool coming = e && (!m_police.empty() || (e->stage <= Tonight::Stage::Known && e->start - hour < 0.2f)); // you've seen them round the corner
            offer = coming ? "Warn them the police are coming" : m_flowers ? "Give the girl your flowers" : "Pay $2 for what they've seen";
        }
        }
        for (const One& o : p.who)
            if (const float d = glm::distance(flat(o.a.at), here); d < nearest && !offer.empty()) {
                nearest = d;
                m_with = int(i);
                m_offer = offer;
            }
    }
    // Off home, once nobody is looking.
    std::erase_if(m_parties, [&](const Party& p) {
        const float ends = p.entry >= 0 ? tonight.entries()[size_t(p.entry)].end : p.kind == Kind::Tourists ? 23.5f : 26.0f;
        if (p.kind == Kind::Kids && std::any_of(m_police.begin(), m_police.end(), [&](const Officer& o) { return glm::distance(flat(o.who.at), here) < 70.0f; }))
            return false;
        return (hour > ends || (p.gone && p.kind == Kind::Kids)) && std::all_of(p.who.begin(), p.who.end(), [&](const One& o) { return glm::distance(flat(o.a.at), here) > 70.0f; });
    });
    if (std::none_of(m_parties.begin(), m_parties.end(), [](const Party& p) { return p.kind == Kind::Kids; }))
        m_police.clear();

    strays(dt, you, rain);
    calico(dt, you);
    rats(dt, here, rain > 0.55f || flood, hour > 25.5f);
    if (!m_fed && glm::distance(flat(m_calico.at), here) < nearest) {
        m_with = -2;
        m_offer = m_sushi ? "Give the cat the sushi" : "Feed the cat a dried sardine, $1";
    }
    if (!you.onFoot)
        m_offer.clear();
    if (m_look <= 0.0f)
        m_look = 1.0f;
}

void StreetLife::act(Tonight& tonight, Night& night)
{
    if (m_offer.empty())
        return;
    if (m_with == -2) {
        if (!m_sushi && !night.pay(1))
            return;
        m_sushi = false;
        m_fed = true;
        m_eating = 9.0f;
        const glm::vec2 d = ahead(m_calico.yaw) * 0.36f;
        m_dish = m_calico.at + glm::vec3(d.x, 0.0f, d.y);
        cues.push_back({StreetCue::Kind::Meow, m_calico.at, ""});
        night.say("She eats all of it, then looks at you as if you'd made a promise.", 6.0f);
        return;
    }
    if (m_with < 0 || size_t(m_with) >= m_parties.size())
        return;
    Party& p = m_parties[size_t(m_with)];
    const glm::vec3 at = p.who[0].a.at;
    p.quiet = 14.0f;
    auto tell = [&](const char* with, const char* without, const std::string& news) { speak(night, news.empty() ? without : with, at, true, news); };
    switch (p.kind) {
    case Kind::Guitar:
        if (!night.pay(1)) {
            speak(night, "guitar_poor", at, true);
            return;
        }
        tell("guitar_gossip", "guitar_play", p.paid ? gossip(tonight, "guitarist") : ""); // a second song buys the news too
        p.paid = true;
        p.song = 38.0f;
        p.stay = std::max(p.stay, 40.0f);
        p.quiet = 40.0f;
        break;
    case Kind::Flowers:
        if (!night.pay(1)) {
            speak(night, "flower_poor", at, true);
            return;
        }
        m_flowers = true;
        tell("flower_gossip", "flower_sold", gossip(tonight, "flower_seller"));
        break;
    case Kind::Watch: tell("watch_gossip", "watch_hello", gossip(tonight, "labourer")); break;
    case Kind::Tourists:
        p.paid = true;
        night.cash += 5;
        speak(night, "tourist_thanks", at, true);
        break;
    case Kind::Drunks:
        p.paid = m_sushi = p.who[0].a.empty = true;
        speak(night, "drunk_gift", at, true);
        break;
    case Kind::Kids:
        if (m_offer.starts_with("Warn")) {
            const int raid = tonight.find("kids_moved_on");
            p.gone = true;
            tonight.settle(raid, "scattered");
            tonight.callOff(raid); // (too late if they're already here)
            speak(night, "kid_warned", at, true);
        } else if (m_flowers) {
            m_flowers = false;
            speak(night, "kid_flowers", p.who[1].a.at, true, gossip(tonight, "ivy_kid"));
        } else if (night.cash < 2)
            speak(night, "kid_poor", at, true);
        else {
            const std::string news = gossip(tonight, "ivy_kid");
            if (!news.empty())
                night.pay(2);
            tell("kid_gossip", "kid_nothing", news);
        }
        break;
    default: break;
    }
}

void StreetLife::draw(const glm::vec3& eye, const glm::vec3& forward, float seconds, float nightLights, std::vector<redline::MeshInstance>& out,
                      std::vector<redline::LocalLight>& lights, std::vector<glm::vec4>& bones) const
{
    const Stage world{glm::mat3(1.0f), glm::vec3(0.0f), &out, &lights, &bones};
    auto seen = [&](const glm::vec3& at, float reach) {
        const glm::vec3 d = at + glm::vec3(0, 1, 0) - eye;
        const float far = glm::length(d);
        return far < reach && (far < 6.0f || glm::dot(d, forward) > 0.0f);
    };
    for (const Party& p : m_parties)
        for (const One& o : p.who)
            if (seen(o.a.at, kSeen))
                m_cast.draw(world, o.a, eye, seconds, nightLights);
    for (const Officer& o : m_police)
        if (seen(o.who.at, kSeen))
            m_cast.draw(world, o.who, eye, seconds, nightLights);
    for (const auto& [at, yaw] : m_spills)
        if (seen(at, 45.0f))
            m_cast.spill(world, at, yaw);
    for (const Stray& s : m_strays)
        if (s.fled < 40.0f && seen(s.cat.at, 35.0f))
            m_beasts.draw(world, s.cat, eye, seconds);
    if (seen(m_calico.at, 40.0f))
        m_beasts.draw(world, m_calico, eye, seconds);
    if (m_fed && seen(m_dish, 25.0f))
        m_cast.dish(world, m_dish);
    for (const Scurry& r : m_rats)
        if (r.s > 0.0f && seen(r.rat.at, 30.0f))
            m_beasts.draw(world, r.rat, eye, seconds);
}

void StreetLife::drawCalico(const Stage& s, const glm::vec3& at, float yaw, const glm::vec3& eye, float seconds) const
{
    Beasts::Cat c;
    c.coat = Beasts::Coat::Calico;
    c.pose = Beasts::Pose::Sit;
    c.at = at;
    c.yaw = yaw;
    c.lookYaw = 0.4f * std::sin(seconds * 0.5f);
    for (int k = 0; k < 40; ++k)
        c.step(0.05f, 0.0f, 0.0f);
    m_beasts.draw(s, c, eye, seconds);
}

std::string StreetLife::roll() const
{
    static const char* names[] = {"guitarist", "flower seller", "fire watch", "noodle rider", "tourists", "drunks", "Ivy kids"};
    std::string s = "On the street:";
    char part[64];
    auto add = [&](const char* name, const glm::vec3& at) {
        std::snprintf(part, sizeof part, " %s %.0f,%.0f;", name, double(at.x), double(at.z));
        s += part;
    };
    for (const Party& p : m_parties)
        add(names[size_t(p.kind)], p.who[0].a.at);
    for (const Stray& c : m_strays)
        add("cat", c.cat.at);
    add("calico", m_calico.at);
    if (!m_spills.empty())
        add("dropped trays", m_spills[0].first);
    if (!m_police.empty())
        add("police", m_police[0].who.at);
    if (!m_rats.empty())
        add("rats", m_rats[0].rat.at);
    return s;
}

} // namespace deck::tokyo
