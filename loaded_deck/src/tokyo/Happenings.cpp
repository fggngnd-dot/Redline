#include "Happenings.h"

#include "../ship/Gestures.h"
#include "Landmarks.h"

#include <redline/Log.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <queue>

namespace deck::tokyo {

namespace {
constexpr float kNear = 170.0f, kFar = 240.0f, kDrawn = 115.0f;

// The four districts on their own feeders, in the order they fail.
struct Feeder {
    const char* event;
    glm::vec2 lo, hi;
};
constexpr Feeder kGrid[4] = {
    {"dark_docks", {560.0f, 1240.0f}, {2600.0f, 2800.0f}},
    {"dark_tsukiji", {430.0f, -60.0f}, {1200.0f, 1240.0f}},
    {"dark_shimbashi", {-1250.0f, 330.0f}, {-370.0f, 1150.0f}},
    {"dark_ginza", {-370.0f, -620.0f}, {430.0f, 560.0f}},
};

// Failing: it drops, catches, drops again and is gone.
float failing(float l)
{
    return l <= 0.0f ? 0.0f : l >= 1.0f ? 1.0f : std::clamp(l * 1.25f - 0.1f + 0.45f * std::sin(l * 47.0f) * std::sin(l * 19.0f), 0.0f, 0.97f);
}
} // namespace

const std::map<std::string, Happenings::Look>& Happenings::looks()
{
    using D = Dress;
    using namespace gesture;
    static const std::vector<Dress> town{D::Salaryman, D::SalarymanCoat, D::OfficeLady, D::LadyCoat, D::SuitNavy, D::SuitBrown}, work{D::Labourer},
        late{D::SuitGrey, D::SuitNavy, D::SalarymanCoat, D::LadyCoat};
    static const std::map<std::string, Look> all{
        {"neon_on", {Mode::Stand, town, nullptr, "The neon comes on, one sign after another.", ""}},
        {"rush_home", {Mode::Cross, town, nullptr, "The offices are out. Everyone in Shimbashi wants the same train.", ""}},
        {"ivy_kids", {Mode::Stand, {}, nullptr, "", "Ivy kids"}}, // StreetLife plays them; this is their name on the map
        {"first_rain", {Mode::Stand, town, cheer, "Rain! Real rain, after a summer of dry taps. The whole street cheers.", ""}},
        {"works_ginza", {Mode::Stand, work, watch, "Night work on Gaslight Street. Two weeks to finish the road.", "Night work"}},
        {"works_shiba", {Mode::Stand, work, watch, "They are piling through the night at Shiba.", "Night work"}},
        {"boarding_up", {Mode::Spread, {D::OldMan, D::Salaryman, D::Labourer}, watch, "The shopkeepers are boarding up their windows.", ""}},
        {"pachinko_fight", {Mode::Ring, {D::Labourer, D::Salaryman, D::Student, D::SuitNavy}, nullptr, "Two men are at it outside the pachinko parlour.", ""}},
        {"theatre_out", {Mode::Cross, late, nullptr, "The old theatre is letting out.", "Theatre lets out"}},
        {"den_raid", {Mode::Ring, {D::Officer, D::Labourer, D::Labourer}, nullptr, "Police, under the arches. Somebody's game is over.", ""}},
        {"smugglers", {Mode::Ring, {D::SuitNavy, D::Labourer}, behind, "Men who don't look up stand round something under a tarpaulin.", ""}},
        {"bars_close", {Mode::Stand, late, nullptr, "The bars are out, and there isn't a taxi to be had.", "Bars emptying"}},
        {"race_meet", {Mode::Stand, {D::Student, D::SuitNavy, D::Labourer}, nullptr, "Riders are gathering below the tower.", "Riders"}},
        {"last_train", {Mode::Cross, town, nullptr, "The last train. People run for it.", "Last train"}},
        {"stranded", {Mode::Stand, town, nullptr, "They missed the last train, and they are waiting out the storm under the arches.", ""}},
        {"sandbags", {Mode::Spread, work, watch, "They are laying sandbags along the river.", ""}},
        {"pole_down", {Mode::Ring, work, nullptr, "The road crew stands round a pole that came down across the tramlines.", ""}},
        {"temple_tiles", {Mode::Stand, {D::OldMan}, nullptr, "Tiles are coming off the temple roof.", ""}},
        {"dark_docks", {Mode::Stand, {}, nullptr, "The docks go dark.", ""}},
        {"dark_tsukiji", {Mode::Stand, {}, nullptr, "The lights go out all over Tsukiji.", ""}},
        {"dark_shimbashi", {Mode::Stand, {}, nullptr, "Shimbashi goes dark.", ""}},
        {"dark_ginza", {Mode::Stand, late, nullptr, "Ginza goes dark.", ""}},
        {"looting", {Mode::Ring, work, watch, "Somebody is working at a jeweller's shutter in the dark.", ""}},
        {"fish_market", {Mode::Cross, work, nullptr, "The fish market is at full tilt, storm or no storm.", "Fish market"}},
        {"market_breakfast", {Mode::Stand, {D::Labourer, D::OldMan}, nullptr, "The market is having its breakfast.", "Breakfast"}},
        {"lights_back", {Mode::Stand, work, nullptr, "The power crews have Ginza lit again.", ""}},
        {"street_sweep", {Mode::Spread, {D::OldMan, D::Labourer, D::Salaryman}, watch, "The shopkeepers are out, sweeping up the glass.", ""}},
        {"first_monorail", {Mode::Stand, town, nullptr, "They are waiting for the first monorail.", "First monorail"}},
        {"collectors_out", {Mode::Stand, {D::SuitNavy}, behind, "The lender's men have taken their places.", ""}},
    };
    return all;
}

bool Happenings::load(const std::string& file)
{
    if (m_table.load(file))
        return true;
    redline::log::error(m_table.error());
    return false;
}

void Happenings::begin(uint64_t seed, float hour)
{
    m_tonight = std::make_unique<Tonight>(m_table, seed);
    m_tonight->advance(hour);
    m_scenes.clear();
    m_told.clear();
    m_news.clear();
    for (int i = 0; i < 4; ++i)
        m_level[i] = m_tonight->on(kGrid[i].event) ? 1.0f : 0.0f;
}

float Happenings::lastBoat() const
{
    const int last = m_tonight ? m_tonight->last("launch_out") : -1;
    return last >= 0 ? m_tonight->entries()[size_t(last)].start : 0.0f;
}

size_t Happenings::people() const
{
    size_t n = 0;
    for (const Scene& s : m_scenes)
        n += s.actors.size();
    return n;
}

// The ground plan doesn't know the landmarks' walls; the solid world does.
bool Happenings::covered(glm::vec2 p) const
{
    return Landmarks::grounds(p) && m_physics.sphereCast({p.x, 45.0f, p.y}, {p.x, 1.0f, p.y}, 0.3f, true) < 0.98f;
}
bool Happenings::paved(glm::vec2 p) const { return m_city.pavement(p) && !covered(p); }
bool Happenings::open(glm::vec2 p) const { return (m_city.groundAt(p) == 0 && !covered(p)) || paved(p); }

bool Happenings::clear(glm::vec2 a, glm::vec2 b) const
{
    const float d = glm::distance(a, b);
    for (float s = 0.0f; s <= d; s += 0.8f)
        if (!open(glm::mix(a, b, s / std::max(d, 0.01f))))
            return false;
    return true;
}

glm::vec2 Happenings::pavementNear(glm::vec2 p, float room) const
{
    auto roomy = [&](glm::vec2 q) {
        for (int k = 0; k < 8 && room > 0.0f; ++k)
            if (!open(q + room * glm::vec2(std::cos(float(k) * kTau / 8.0f), std::sin(float(k) * kTau / 8.0f))))
                return false;
        return true;
    };
    for (float r = 0.0f; r < 30.0f; r += 1.0f)
        for (int k = 0; k < 16; ++k) {
            const float a = float(k) * kTau / 16.0f;
            const glm::vec2 q = p + r * glm::vec2(std::cos(a), std::sin(a));
            if (paved(q) && roomy(q))
                return q;
        }
    return room > 0.6f ? pavementNear(p, room * 0.6f) : room > 0.0f ? pavementNear(p) : p;
}

glm::vec2 Happenings::Path::at(float s, glm::vec2* dir) const
{
    if (points.size() < 2)
        return points.empty() ? glm::vec2(0.0f) : points[0];
    s = std::clamp(s, 0.0f, length());
    const size_t i = std::clamp<size_t>(size_t(std::upper_bound(along.begin(), along.end(), s) - along.begin()), 1, points.size() - 1);
    const float l = std::max(along[i] - along[i - 1], 1e-4f);
    if (dir)
        *dir = (points[i] - points[i - 1]) / l;
    return glm::mix(points[i - 1], points[i], (s - along[i - 1]) / l);
}

// The way round by the pavements: the shortest streets between the event's places.
const Happenings::Path& Happenings::path(int event)
{
    if (const auto it = m_paths.find(event); it != m_paths.end())
        return it->second;
    Path& out = m_paths[event];
    const Event& e = m_table.events()[size_t(event)];
    auto nodeAt = [&](glm::vec2 p) {
        int best = -1;
        for (int i = 0; i < int(m_net.nodes.size()); ++i)
            if (const Node& n = m_net.nodes[size_t(i)]; (!n.out.empty() || !n.in.empty()) && (best < 0 || glm::distance(n.at, p) < glm::distance(m_net.nodes[size_t(best)].at, p)))
                best = i;
        return best;
    };
    for (size_t k = 0; k + 1 < e.route.size(); ++k) {
        const int a = nodeAt(m_table.places()[size_t(e.route[k])].at), b = nodeAt(m_table.places()[size_t(e.route[k + 1])].at);
        if (a < 0 || b < 0)
            break;
        std::vector<float> cost(m_net.nodes.size(), 1e9f);
        std::vector<std::pair<int, bool>> by(m_net.nodes.size(), {-1, false}); // the arc in, and whether walked backwards
        std::priority_queue<std::pair<float, int>, std::vector<std::pair<float, int>>, std::greater<>> next;
        cost[size_t(a)] = 0.0f;
        next.push({0.0f, a});
        while (!next.empty()) {
            const float c = next.top().first;
            const int n = next.top().second;
            next.pop();
            if (n == b)
                break;
            if (c > cost[size_t(n)])
                continue;
            auto go = [&](int arc, bool back) { // on foot, one-way streets don't matter
                const Arc& w = m_net.arcs[size_t(arc)];
                const int to = back ? w.from : w.to;
                if (c + w.length < cost[size_t(to)]) {
                    cost[size_t(to)] = c + w.length;
                    by[size_t(to)] = {arc, back};
                    next.push({cost[size_t(to)], to});
                }
            };
            for (int i : m_net.nodes[size_t(n)].out)
                go(i, false);
            for (int i : m_net.nodes[size_t(n)].in)
                go(i, true);
        }
        std::vector<std::pair<int, bool>> way;
        for (int n = b; n != a && by[size_t(n)].first >= 0;) {
            way.push_back(by[size_t(n)]);
            const Arc& w = m_net.arcs[size_t(way.back().first)];
            n = way.back().second ? w.to : w.from;
        }
        std::reverse(way.begin(), way.end());
        for (const auto& [arc, back] : way) {
            const Arc& w = m_net.arcs[size_t(arc)];
            const float gap = std::min(3.0f, w.length * 0.3f), edge = std::max(w.width * 0.5f + (w.cls <= 3 || w.width > 7.0f ? 1.9f : -0.5f), 0.8f);
            const int steps = std::max(1, int((w.length - 2.0f * gap) / 6.0f));
            for (int i = 0; i <= steps; ++i) {
                const float s = glm::mix(gap, w.length - gap, float(i) / float(steps));
                glm::vec2 t;
                const glm::vec2 on = w.at(back ? w.length - s : s, &t);
                if (back)
                    t = -t;
                out.points.push_back(on + glm::vec2(t.y, -t.x) * edge); // by the left-hand wall
            }
        }
    }
    if (out.points.empty())
        out.points.push_back(pavementNear(m_table.places()[size_t(e.route[0])].at));
    out.along.push_back(0.0f);
    for (size_t i = 1; i < out.points.size(); ++i)
        out.along.push_back(out.along.back() + glm::distance(out.points[i - 1], out.points[i]));
    return out;
}

glm::vec2 Happenings::whereabouts(int entry, float hour)
{
    const Tonight::Entry& x = m_tonight->entries()[size_t(entry)];
    const Event& e = m_tonight->eventOf(x);
    if (e.route.size() < 2)
        return m_table.places()[size_t(e.route[0])].at;
    const Path& p = path(x.event);
    return p.at(p.length() * std::clamp((hour - x.start) / std::max(x.end - x.start, 1e-3f), 0.0f, 1.0f));
}

// How much clear ground a crowd wants round its middle.
float Happenings::roomFor(Mode m) { return m == Mode::Ring ? 2.4f : m == Mode::Cross ? 5.0f : 0.9f; }

void Happenings::stage(int entry, float hour, bool arriving)
{
    const Tonight::Entry& x = m_tonight->entries()[size_t(entry)];
    const Event& e = m_tonight->eventOf(x);
    const auto look = looks().find(e.id);
    if (look == looks().end())
        return;
    Scene s;
    s.entry = entry;
    s.look = &look->second;
    const Mode mode = s.look->mode;
    s.at = mode == Mode::Spread ? whereabouts(entry, hour) : pavementNear(whereabouts(entry, hour), roomFor(mode));
    Rng rng(uint64_t(e.route[0]) * 7919u + uint64_t(entry) * 104729u + m_tonight->seed());
    const int n = s.look->who.empty() ? 0 : std::min(e.crowd, 26);
    const float reach = mode == Mode::Ring ? 1.9f + float(n) * 0.13f : 3.0f + std::sqrt(float(n)) * 2.1f;
    const glm::vec2 toRoad = m_city.nearestRoad(s.at).at - s.at;
    const float gap = std::atan2(toRoad.y, toRoad.x);
    auto apart = [&](glm::vec2 p, float room) {
        return std::none_of(s.actors.begin(), s.actors.end(), [&](const Actor& a) { return glm::distance(a.home, p) < room; });
    };
    for (int i = 0; i < n; ++i) {
        Actor a;
        a.who.seed = rng.next();
        a.who.dress = s.look->who[rng.below(uint32_t(s.look->who.size()))];
        a.pace = rng.range(1.15f, 1.6f) * (e.id == "last_train" ? 2.0f : 1.0f);
        bool placed = false;
        if (mode == Mode::Spread) {
            const Path& p = path(x.event);
            glm::vec2 dir{1.0f, 0.0f};
            a.home = p.at(p.length() * (float(i) + rng.range(0.2f, 0.8f)) / float(n), &dir);
            a.face = std::atan2(dir.y, -dir.x); // to the shop window on the left
            placed = open(a.home);
        } else {
            for (int k = 0; k < 40 && !placed; ++k) {
                const bool middle = mode == Mode::Ring && i < 2;
                const float turn = mode == Mode::Ring && n > 2 && !middle ? gap + 0.75f + (float(i - 2) + rng.range(0.2f, 0.8f)) * (kTau - 1.5f) / float(n - 2) : middle ? gap + kPi * 0.5f + float(i) * kPi : rng.range(0.0f, kTau);
                const float r = middle ? 0.5f : mode == Mode::Ring ? reach * rng.range(0.9f, 1.35f) : reach * std::sqrt(rng.range(0.02f, 1.0f + float(k) * 0.03f));
                a.home = s.at + r * glm::vec2(std::cos(turn), std::sin(turn));
                placed = (middle ? open(a.home) : paved(a.home)) && apart(a.home, middle ? 0.7f : 0.85f);
            }
            const glm::vec2 in = s.at - a.home;
            a.face = mode == Mode::Ring ? std::atan2(in.x, in.y) : rng.range(0.0f, kTau);
            if (mode == Mode::Stand && i % 3 && !s.actors.empty()) // in twos and threes, facing one another
                for (int k = 0; k < 8; ++k) {
                    const float turn = rng.range(0.0f, kTau);
                    const glm::vec2 by = s.actors.back().home + 1.05f * glm::vec2(std::sin(turn), std::cos(turn));
                    if (paved(by) && apart(by, 0.8f)) {
                        a.home = by;
                        a.face = turn + kPi;
                        placed = true;
                        break;
                    }
                }
        }
        if (!placed)
            continue;
        // Where they come from, and go to afterwards: as far off as there is a clear way.
        a.from = a.home;
        for (int k = 0; k < 48 && a.from == a.home; ++k) {
            const float turn = rng.range(0.0f, kTau), far = rng.range(30.0f, 62.0f) * (1.0f - float(k) / 60.0f);
            const glm::vec2 p = a.home + far * glm::vec2(std::cos(turn), std::sin(turn));
            if (clear(a.home, p))
                a.from = p;
        }
        a.out = rng.below(2) == 0;
        const glm::vec2 now = mode == Mode::Cross ? glm::mix(a.from, a.home, rng.range(0.0f, 1.0f)) : arriving ? a.from : a.home;
        a.who.at = {now.x, m_city.groundAt(now) == 0 ? 0.0f : kPave, now.y};
        a.who.yaw = a.face;
        s.actors.push_back(a);
    }
    m_scenes.push_back(std::move(s));
}

void Happenings::walk(Actor& a, glm::vec2 to, float dt, float pace)
{
    const glm::vec2 d = to - glm::vec2(a.who.at.x, a.who.at.z);
    const float off = glm::length(d);
    const bool there = off < 0.12f;
    const float want = there ? a.face : std::atan2(d.x, d.y), turn = std::remainder(want - a.who.yaw, kTau);
    a.who.yaw += std::clamp(turn, -dt * 4.0f, dt * 4.0f);
    const float mps = there ? 0.0f : std::min(pace, off * 2.0f + 0.15f) * std::max(0.1f, std::cos(std::min(std::abs(turn), 1.4f)));
    a.who.speed = std::max(0.0f, a.who.speed + std::clamp(mps - a.who.speed, -dt * 3.5f, dt * 2.5f));
    if (there)
        return;
    const float step = std::min(a.who.speed * dt, off);
    a.who.at.x += d.x / off * step;
    a.who.at.z += d.y / off * step;
    a.who.walk(step, a.who.speed);
    const float ground = m_city.groundAt({a.who.at.x, a.who.at.z}) == 0 ? 0.0f : kPave;
    a.who.at.y += std::clamp(ground - a.who.at.y, -dt * 1.2f, dt * 1.2f);
    if (ground == 0.0f)
        m_inRoad.push_back({a.who.at.x, a.who.at.z});
}

void Happenings::update(float dt, const glm::vec3& eye, float hour, float seconds, float rain)
{
    if (!m_tonight)
        return;
    m_inRoad.clear();
    const glm::vec2 you{eye.x, eye.z};
    std::vector<int> fresh;
    for (const Tonight::Change& c : m_tonight->advance(hour)) {
        if (c.to == Tonight::Stage::On && hour - c.hour < 0.02f)
            fresh.push_back(c.entry);
        if (c.to == Tonight::Stage::Over || c.to == Tonight::Stage::Off)
            for (Scene& s : m_scenes)
                s.leaving = s.leaving || s.entry == c.entry;
    }
    for (int i : m_tonight->onNow()) {
        if (m_tonight->kindOf(i) != Place::Where::Street)
            continue;
        const Tonight::Entry& x = m_tonight->entries()[size_t(i)];
        const Event& e = m_tonight->eventOf(x);
        const auto look = looks().find(e.id);
        if (look == looks().end() || m_table.places()[size_t(e.route[0])].room)
            continue;
        float d = glm::distance(whereabouts(i, hour), you);
        if (look->second.mode == Mode::Spread) // all along the street at once
            for (const glm::vec2& p : path(x.event).points)
                d = std::min(d, glm::distance(p, you));
        const bool justNow = std::find(fresh.begin(), fresh.end(), i) != fresh.end();
        if (d < kNear && std::none_of(m_scenes.begin(), m_scenes.end(), [&](const Scene& s) { return s.entry == i; }))
            stage(i, hour, justNow);
        bool notice = d < std::clamp(e.heard, 25.0f, 90.0f);
        for (int g = 0; g < 4; ++g)
            if (e.id == kGrid[g].event) // you notice when the lights are yours
                notice = m_level[g] < 0.5f && you.x > kGrid[g].lo.x && you.y > kGrid[g].lo.y && you.x < kGrid[g].hi.x && you.y < kGrid[g].hi.y;
        if (notice && m_news.empty() && std::find(m_told.begin(), m_told.end(), i) == m_told.end()) {
            m_told.push_back(i);
            m_news = look->second.news;
        }
    }
    for (Scene& s : m_scenes) {
        const Mode mode = s.look->mode;
        int k = 0;
        for (Actor& a : s.actors) {
            const glm::vec2 now{a.who.at.x, a.who.at.z};
            a.who.umbrella = rain > 0.03f && a.who.seed % 9 != 0 && !s.look->act && !(mode == Mode::Ring && k < 2);
            if (mode == Mode::Cross && !s.leaving) {
                const glm::vec2 to = a.out ? a.from : a.home;
                a.wait -= dt;
                if (a.wait <= 0.0f && glm::distance(now, to) < 0.3f) {
                    a.out = !a.out;
                    a.wait = 2.0f + float(a.who.seed % 7);
                }
                walk(a, a.wait > 0.0f ? now : to, dt, a.pace);
            } else
                walk(a, s.leaving ? a.from : a.home, dt, a.pace);
            a.who.act = mode == Mode::Ring && k < 2 && !s.look->act ? gesture::brawl
                        : s.look->act == gesture::watch && k % 3 == 2 ? nullptr      // somebody always stands and looks on
                                                                      : s.look->act;
            const bool lull = s.look->act == gesture::cheer && std::sin(seconds * 0.9f + float(a.who.seed % 628) * 0.01f) < 0.1f; // nobody cheers without a breath
            const bool busy = a.who.act && !lull && !s.leaving && a.who.speed < 0.2f;
            a.who.how = std::clamp(a.who.how + (busy ? dt : -dt) * 2.0f, 0.0f, 1.0f);
            ++k;
        }
        if (s.leaving)
            std::erase_if(s.actors, [&](const Actor& a) {
                const glm::vec2 p{a.who.at.x, a.who.at.z};
                return glm::distance(p, a.from) < 0.4f || glm::distance(p, you) > kDrawn;
            });
    }
    std::erase_if(m_scenes, [&](const Scene& s) {
        return (s.leaving && s.actors.empty()) || (s.look->mode != Mode::Spread && glm::distance(s.at, you) > kFar);
    });
    for (int i = 0; i < 4; ++i) // slow to fail, quick to come back
        m_level[i] = std::clamp(m_level[i] + dt * (m_tonight->on(kGrid[i].event) ? 0.16f : -0.45f), 0.0f, 1.0f);
}

std::vector<redline::BlackoutArea> Happenings::dark() const
{
    std::vector<redline::BlackoutArea> out;
    for (int i = 0; i < 4; ++i)
        if (const float l = failing(m_level[i]); l > 0.0f)
            out.push_back({kGrid[i].lo, kGrid[i].hi, l});
    return out;
}

float Happenings::power(const glm::vec3& at) const
{
    float p = 1.0f;
    for (int i = 0; i < 4; ++i)
        if (at.x > kGrid[i].lo.x && at.z > kGrid[i].lo.y && at.x < kGrid[i].hi.x && at.z < kGrid[i].hi.y)
            p = std::min(p, 1.0f - failing(m_level[i]));
    return p;
}

float Happenings::sign(const glm::vec3& at) const
{
    float p = 1.0f;
    for (int i = 0; i < 4; ++i)
        if (at.x > kGrid[i].lo.x && at.z > kGrid[i].lo.y && at.x < kGrid[i].hi.x && at.z < kGrid[i].hi.y) {
            const float h = std::sin(at.x * 12.9898f + at.z * 78.233f) * 43758.547f, goes = 0.12f + 0.8f * (h - std::floor(h)), l = m_level[i];
            p = std::min(p, l >= goes ? 0.0f : l > goes - 0.07f ? 0.55f + 0.45f * std::sin(l * 900.0f) : 1.0f);
        }
    return p;
}

bool Happenings::view(const std::string& id, glm::vec3& at, float& yaw, float& hour)
{
    const int i = m_tonight ? m_tonight->find(id) : -1;
    if (i < 0)
        return false;
    const Tonight::Entry& x = m_tonight->entries()[size_t(i)];
    hour = glm::mix(x.start, x.end, 0.35f);
    glm::vec2 on = whereabouts(i, hour);
    if (m_tonight->eventOf(x).route.size() < 2)
        if (const auto look = looks().find(id); look != looks().end())
            on = pavementNear(on, roomFor(look->second.mode));
    for (float r = 11.0f; r > 3.0f; r -= 1.0f)
        for (int k = 0; k < 24; ++k) {
            const glm::vec2 out{std::cos(float(k) * kTau / 24.0f), std::sin(float(k) * kTau / 24.0f)}, p = on + r * out;
            if (!clear(on, p))
                continue;
            at = {p.x, 0.3f, p.y};
            yaw = std::atan2(-out.x, out.y);
            return true;
        }
    return false;
}

std::vector<Happenings::Mark> Happenings::marks(float hour) const
{
    std::vector<Mark> out;
    if (!m_tonight)
        return out;
    for (int i : m_tonight->onNow()) {
        const auto look = looks().find(m_tonight->eventOf(m_tonight->entries()[size_t(i)]).id);
        if (look != looks().end() && look->second.label[0])
            out.push_back({look->second.label, m_tonight->where(i, hour)});
    }
    return out;
}

void Happenings::draw(const People& people, const glm::vec3& eye, const glm::vec3& ahead, float seconds, std::vector<redline::MeshInstance>& out,
                      std::vector<redline::LocalLight>& lights, std::vector<glm::vec4>& bones) const
{
    Stage world;
    world.out = &out;
    world.lights = &lights;
    world.bones = &bones;
    for (const Scene& s : m_scenes)
        for (const Actor& a : s.actors) {
            const glm::vec3 d = a.who.at + glm::vec3(0, 1, 0) - eye;
            const float far = glm::length(d);
            if (far > kDrawn || (far > 5.0f && glm::dot(d, ahead) < 0.0f))
                continue;
            people.draw(world, a.who, eye, seconds);
        }
}

} // namespace deck::tokyo
