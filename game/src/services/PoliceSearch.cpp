// Police searching for a suspect they've lost: the glue between
// EmergencyServices and the search map (ai/SearchMap.h).
//
// When the wanted level goes cold (nobody has eyes on you), a search map
// starts at the last sighting. Officers on foot each take a different
// high-probability spot, walk there with the gun low (a flashlight up at
// night), stop and look round toward where you're most likely to be, and
// move on. What each one sees is a fan of rays across their view cone: it
// clears those cells of the map, and it is also the vision cone drawn on the
// minimap and the flashlight's beam, so the three always agree.

#include "Services.h"
#include "RadioScript.h"

#include "../World.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <redline/physics/PhysicsWorld.h>

namespace sandbox {

namespace {

glm::vec2 xz(const glm::vec3& v) { return {v.x, v.z}; }

constexpr int kFanRays = 9;
constexpr float kLookEvery = 0.3f;   // seconds between one officer's looks
constexpr float kSweepSeconds = 4.0f; // stopped, looking round, at each spot

} // namespace

const EmergencyServices::SearchEye* EmergencyServices::searchEyeOf(uint32_t id) const
{
    for (const SearchEye& e : m_searchEyes)
        if (e.id == id)
            return &e;
    return nullptr;
}

void EmergencyServices::stepSearch(const World& w, const PedestrianSystem& people, const redline::physics::PhysicsWorld& physics,
                                   const PlayerStatus& player, float time, ServiceEvents& out)
{
    m_searchPeople = &people;
    const bool lost = searchAi && m_wanted.active() && !m_wanted.hot(time);
    if (!lost) {
        if (m_search.active()) {
            m_search.stop();
            m_searchers.clear();
        }
        m_searchEyes.clear();
        return;
    }
    if (!m_search.active() || glm::length(xz(m_wanted.lastKnown()) - m_search.lastKnown()) > 1.0f) {
        // Gone cold just now (or a new sighting came in by phone): start over from there.
        ai::CoverField buildings([](glm::vec2) { return 0.0f; });
        std::vector<ai::CoverField::Box> boxes;
        const float half = float(m_search.settings().size) * m_search.settings().cell * 0.5f;
        buildings.buildingsNear(w, xz(m_wanted.lastKnown()), half * 1.42f, boxes);
        const glm::vec3 v = m_sideKnows.known() ? m_sideKnows.velocity : glm::vec3(0.0f);
        m_search.setSpeed(player.car ? 11.0f : 3.4f);
        m_search.start(xz(m_wanted.lastKnown()), xz(v), time, [&](glm::vec2 p) {
            for (const ai::CoverField::Box& b : boxes)
                if (p.x > b.min.x + 0.5f && p.x < b.max.x - 0.5f && p.y > b.min.y + 0.5f && p.y < b.max.y - 0.5f)
                    return true;
            return false;
        });
        m_searchers.clear();
    }
    m_search.step(time);

    // Everyone out looking casts their fan (a few times a second each).
    const bool dark = player.daylight < 0.3f;
    std::vector<SearchEye> eyes;
    for (const auto& up : m_units) {
        const ServiceUnit& u = *up;
        if (u.kind != UnitKind::Police)
            continue;
        for (uint32_t id : u.crew) {
            const Pedestrian* p = people.find(id);
            if (!p || p->hidden || p->state != Pedestrian::State::Responding)
                continue;
            auto cs = m_crew.find(id);
            if (cs == m_crew.end() || cs->second.task != CrewState::Task::Search)
                continue;
            Searcher& s = m_searchers[id];
            SearchEye e;
            e.id = id;
            e.eye = p->position + glm::vec3(0.0f, 1.6f, 0.0f);
            e.torch = dark;
            e.sweeping = s.arrivedAt >= 0.0f;
            e.fan.eye = xz(p->position);
            e.fan.dir = {std::sin(p->yaw), std::cos(p->yaw)};
            // Daylight: a wide, long look. At night they see what the flashlight
            // shows (a narrow beam) and not much else.
            e.fan.halfAngle = dark ? 0.42f : 0.95f;
            e.fan.range = dark ? 30.0f : 40.0f;
            if (const SearchEye* last = searchEyeOf(id); last && time - s.lastLook < kLookEvery) {
                e.fan.reach = last->fan.reach; // between looks: keep drawing the last one
            } else {
                s.lastLook = time;
                for (glm::vec2 d : ai::SearchMap::fanDirections(e.fan.dir, e.fan.halfAngle, kFanRays)) {
                    const glm::vec3 from = p->position + glm::vec3(0.0f, 1.2f, 0.0f);
                    const glm::vec3 to = from + glm::vec3(d.x, 0.0f, d.y) * e.fan.range;
                    const auto hit = physics.castRay(from, to, true);
                    e.fan.reach.push_back(hit.hit ? hit.fraction * e.fan.range : e.fan.range);
                }
                m_search.observe(e.fan);
            }
            eyes.push_back(std::move(e));
        }
    }
    m_searchEyes = std::move(eyes);
    for (auto it = m_searchers.begin(); it != m_searchers.end();) {
        if (!searchEyeOf(it->first)) {
            m_search.release(it->first);
            it = m_searchers.erase(it);
        } else {
            ++it;
        }
    }
    (void)out;
}

bool EmergencyServices::searchOrders(const Pedestrian& p, CrewState& cs, const PlayerStatus& player, float time, Pedestrian::Orders& o)
{
    if (!m_search.active())
        return false;
    using A = Pedestrian::Action;
    Searcher& s = m_searchers[p.id];
    const glm::vec2 me = xz(p.position);
    cs.task = CrewState::Task::Search;
    cs.timer = 30.0f; // the map decides; keep the old random search off

    // Partners search together: the second officer out of a car sticks with the
    // first, a few metres off their shoulder, and watches the other way (their
    // back) when they stop to look. Close enough to help if one goes down.
    const Pedestrian* lead = nullptr;
    for (const auto& up : m_units) {
        if (up->id != p.unit)
            continue;
        for (uint32_t id : up->crew) {
            if (id == p.id)
                break; // we're first: we lead
            auto c = m_crew.find(id);
            if (c != m_crew.end() && c->second.task == CrewState::Task::Search && m_searchers.count(id))
                if (const Pedestrian* q = m_searchPeople ? m_searchPeople->find(id) : nullptr; q && !q->hidden && q->state == Pedestrian::State::Responding) {
                    lead = q;
                    break;
                }
        }
        break;
    }
    if (lead) {
        m_search.release(p.id);
        s.hasTarget = false;
        const Searcher& ls = m_searchers[lead->id];
        const glm::vec2 lf{std::sin(lead->yaw), std::cos(lead->yaw)};
        const glm::vec2 side{lf.y, -lf.x};
        const glm::vec2 spot = xz(lead->position) - lf * 2.5f + side * 2.0f;
        s.arrivedAt = ls.arrivedAt;
        if (glm::length(spot - me) > 1.5f) {
            o.hasGoal = true;
            o.goal = spot;
            o.speed = glm::length(spot - me) > 8.0f ? 3.6f : glm::length(lead->velocity) + 0.4f;
            o.arriveWithin = 1.0f;
        } else {
            o.hasGoal = false;
        }
        if (ls.arrivedAt >= 0.0f) {
            // Watching their back while they look.
            const float t = time - ls.arrivedAt;
            const float a = std::atan2(-ls.lookDir.x, -ls.lookDir.y) + std::sin(t / kSweepSeconds * 6.2831853f + 1.6f) * 1.0f;
            o.hasFace = true;
            o.face = p.position + glm::vec3(std::sin(a) * 10.0f, 1.3f, std::cos(a) * 10.0f);
        }
        o.action = m_wanted.stars() >= 3 ? A::PistolLow : A::None;
        return true;
    }

    // Looking round where we stopped: sweep across the likeliest way, then move on.
    if (s.arrivedAt >= 0.0f) {
        const float t = time - s.arrivedAt;
        if (t < kSweepSeconds) {
            const float base = std::atan2(s.lookDir.x, s.lookDir.y);
            const float swing = std::sin(t / kSweepSeconds * 6.2831853f) * 1.1f; // there, across, and back
            const float a = base + swing;
            o.hasGoal = false;
            o.hasFace = true;
            o.face = p.position + glm::vec3(std::sin(a) * 10.0f, 1.3f, std::cos(a) * 10.0f);
            o.action = m_wanted.stars() >= 3 ? A::PistolLow : A::None;
            return true;
        }
        if (time - m_lastClear > 7.0f && m_search.probabilityAt(s.target) < 0.002f) {
            m_lastClear = time;
            m_pendingShout = radio::pick(m_radioSeed++, {"Clear!", "Nothing here. Clear!", "Clear over here!", "Alley's clear!"});
        }
        s.arrivedAt = -1.0f;
        s.hasTarget = false;
    }
    // (Seen clear from afar on the way: pick another, unless nearly there: then go and look
    // round the spot anyway, the corners a look from the street doesn't reach.)
    if (!s.hasTarget || time - s.pickedAt > 40.0f || (m_search.probabilityAt(s.target) <= 0.0f && glm::length(s.target - me) > 12.0f)) {
        glm::vec2 t;
        if (!m_search.pick(p.id, me, t))
            return false; // nothing left to look at: the old search takes over
        s.target = t;
        s.hasTarget = true;
        s.pickedAt = time;
    }
    if (glm::length(s.target - me) < 2.5f || p.atGoal()) {
        s.arrivedAt = time;
        s.lookDir = m_search.likelyDirection(s.target);
        if (glm::length(s.lookDir) < 0.5f)
            s.lookDir = glm::normalize(s.target - xz(m_wanted.lastKnown()) + glm::vec2(1e-3f, 0.0f));
        o.hasGoal = false;
        return true;
    }
    o.hasGoal = true;
    o.goal = s.target;
    // Hurrying while it's fresh, careful once it's been a while.
    const float since = m_wanted.sinceSeen(time);
    o.speed = since < 25.0f && m_wanted.stars() >= 2 ? 3.4f : 2.0f;
    o.arriveWithin = 1.5f;
    o.action = m_wanted.stars() >= 3 ? A::PistolLow : A::None;
    (void)player;
    return true;
}

} // namespace sandbox
