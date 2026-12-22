#include "CombatBrain.h"

#include "../Random.h"
#include "../World.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <glm/geometric.hpp>

namespace sandbox::ai {

FighterStyle policeStyle()
{
    return {};
}

FighterStyle soldierStyle()
{
    FighterStyle s;
    s.minRange = 10.0f;
    s.maxRange = 85.0f;
    s.preferredMin = 25.0f;
    s.preferredMax = 50.0f;
    s.searchRadius = 34.0f;
    s.runSpeed = 4.9f;
    s.hideMin = 0.9f;
    s.hideMax = 2.0f;
    s.peekMin = 1.8f;
    s.peekMax = 3.4f;
    s.aggression = 0.65f;
    s.magazine = 30;
    s.reload = 2.6f;
    return s;
}

const char* toString(FightPhase p)
{
    switch (p) {
    case FightPhase::Seek: return "seek";
    case FightPhase::Move: return "move";
    case FightPhase::Hide: return "hide";
    case FightPhase::Peek: return "peek";
    case FightPhase::Exposed: return "exposed";
    }
    return "?";
}

void CombatBrain::beginStep(uint64_t step, const glm::vec3& viewer, std::vector<CoverCar> cars)
{
    m_scheduler.beginStep(step);
    m_viewer = viewer;
    m_cover.setCars(std::move(cars));
    if (step % 600 == 0)
        m_cover.forgetFar(flat(viewer));
}

void CombatBrain::fired(uint32_t id)
{
    auto it = m_fighters.find(id);
    if (it == m_fighters.end())
        return;
    if (it->second.rounds > 0)
        --it->second.rounds;
    if (it->second.role == Role::Flank && it->second.flankCover && it->second.phase == FightPhase::Move)
        ++it->second.shotsWhileFlanking;
}

void CombatBrain::suppress(uint32_t id, float until)
{
    float& u = m_suppressed[id];
    u = std::max(u, until);
}

void CombatBrain::release(uint32_t id)
{
    m_fighters.erase(id);
    m_suppressed.erase(id);
}

void CombatBrain::clear()
{
    m_fighters.clear();
    m_suppressed.clear();
    m_squads.clear();
    m_squadEvents.clear();
    m_stats = {};
}

const SquadCoordinator* CombatBrain::squad(uint8_t id) const
{
    auto it = m_squads.find(id);
    return it == m_squads.end() ? nullptr : &it->second;
}

std::vector<std::pair<uint8_t, SquadEvent>> CombatBrain::takeSquadEvents()
{
    return std::move(m_squadEvents);
}

void CombatBrain::coordinate(uint8_t squadId, float time)
{
    auto [it, fresh] = m_squads.try_emplace(squadId, SquadCoordinator(squadId == 1));
    (void)fresh;
    SquadCoordinator& sq = it->second;
    // What the squad believes: the freshest belief anyone has.
    const Belief* best = nullptr;
    bool seen = false;
    std::vector<SquadMember> members;
    for (const auto& [id, f] : m_fighters) {
        if (f.squad != squadId)
            continue;
        if (f.belief.known() && (!best || f.belief.at > best->at))
            best = &f.belief;
        seen = seen || f.seesNow;
        SquadMember m;
        m.id = id;
        m.at = flat(f.feet);
        m.inCover = f.hasCover && (f.phase == FightPhase::Hide || f.phase == FightPhase::Peek);
        m.moving = f.phase == FightPhase::Move;
        m.hasLineOfFire = f.lineOfFire;
        m.hurt = f.hurt;
        m.role = f.role;
        members.push_back(m);
    }
    if (!best)
        return;
    if (!sq.update(members, flat(best->estimate(time)), seen, time))
        return;
    for (const SquadMember& m : members)
        m_fighters[m.id].role = m.role;
    for (const SquadEvent& e : sq.takeEvents()) {
        m_squadEvents.emplace_back(squadId, e);
        if (m_squadEvents.size() > 32)
            m_squadEvents.erase(m_squadEvents.begin());
    }
}

const Fighter* CombatBrain::find(uint32_t id) const
{
    auto it = m_fighters.find(id);
    return it == m_fighters.end() ? nullptr : &it->second;
}

bool CombatBrain::pickCover(const World& world, const redline::physics::PhysicsWorld& physics, Fighter& f, const FighterView& v,
                            const FighterStyle& style, CoverQuery::Intent intent, bool urgent, float time)
{
    CoverQuery q;
    q.agent = flat(v.feet);
    q.threat = f.belief.estimate(time);
    q.searchRadius = style.searchRadius * (intent == CoverQuery::Intent::FallBack ? 1.3f : 1.0f) * (1.0f + 0.35f * float(std::min(f.misses, 3)));
    if (intent == CoverQuery::Intent::Flank) {
        auto sq = m_squads.find(f.squad);
        q.flankDir = sq != m_squads.end() ? sq->second.flankDirection() : glm::vec2(0.0f);
        if (glm::length(q.flankDir) < 0.5f)
            return false;
        q.searchRadius = style.searchRadius * 1.8f; // going round is a longer run
    }
    if (f.misses >= 2)
        q.maxRange = std::max(q.maxRange, style.maxRange * 1.4f); // further back is better than nowhere
    q.minRange = style.minRange;
    q.maxRange = style.maxRange;
    q.preferredMin = style.preferredMin;
    q.preferredMax = style.preferredMax;
    q.intent = intent;
    q.currentRange = glm::length(flat(v.feet) - flat(q.threat));
    q.urgent = urgent;
    q.mates = v.mates;
    for (const auto& [id, o] : m_fighters)
        if (id != f.id && o.hasCover)
            q.taken.push_back(o.cover.at);
    f.lastQuery = time;
    ++m_stats.queries;
    const CoverChoice c = findCover(world, physics, m_cover, m_scheduler, q);
    if (std::getenv("REDLINE_AI_QUERY_LOG"))
        std::printf("ai query %u: %d candidates, %d passed, %d ray-tested, %s%s (range %.0f m, %zu cars)\n", f.id, c.candidates, c.passed,
                    c.rayTested, c.found ? "found" : "none", c.deferred ? " (deferred)" : "", double(q.currentRange), m_cover.cars().size());
    if (c.deferred)
        return false;
    if (!c.found) {
        ++f.misses;
        f.queryAfter = time + (f.phase == FightPhase::Exposed ? 1.0f : 2.0f);
        return false;
    }
    f.misses = 0;
    ++m_stats.found;
    f.hasCover = true;
    f.flankCover = intent == CoverQuery::Intent::Flank;
    f.cover = c.point;
    f.lineOfFire = c.lineOfFire;
    f.peeks = 0;
    f.covers += 1;
    f.phase = FightPhase::Move;
    f.phaseTime = 0.0f;
    return true;
}

glm::vec2 CombatBrain::routeTo(const World& world, const Fighter& f, glm::vec2 from, glm::vec2 to)
{
    // The nearest thing in the straight line (a car, a building) and the way round it.
    const float len = glm::length(to - from);
    if (len < 0.5f)
        return to;
    float bestDist = 1e30f;
    glm::vec2 best = to;
    auto consider = [&](glm::vec2 centre, glm::vec2 axisX, glm::vec2 half, float margin) {
        glm::vec2 via;
        if (!detour(from, to, centre, axisX, half, margin, via))
            return;
        const float d = glm::length(centre - from);
        if (d < bestDist) {
            bestDist = d;
            best = via;
        }
    };
    for (const CoverCar& c : m_cover.cars()) {
        if (glm::length(c.centre - from) > len + 6.0f)
            continue;
        const glm::vec2 fw = glm::normalize(c.forward);
        // The car we're taking cover by: the spot itself is just outside it, so a
        // smaller margin (or we'd never be allowed to reach it).
        const float margin = (f.hasCover && f.cover.car == c.id) ? 0.3f : 0.45f;
        consider(c.centre, glm::vec2(fw.y, -fw.x), glm::vec2(c.halfWidth, c.halfLength), margin);
    }
    std::vector<CoverField::Box> boxes;
    m_cover.buildingsNear(world, (from + to) * 0.5f, len * 0.5f + 4.0f, boxes);
    for (const CoverField::Box& b : boxes)
        consider((b.min + b.max) * 0.5f, glm::vec2(1.0f, 0.0f), (b.max - b.min) * 0.5f, 0.45f);
    return best;
}

FightOrders CombatBrain::think(const World& world, const redline::physics::PhysicsWorld& physics, const FighterView& v,
                               const FighterStyle& style, const Belief& shared, float time, float dt)
{
    FightOrders o;
    auto [it, fresh] = m_fighters.try_emplace(v.id);
    Fighter& f = it->second;
    if (fresh) {
        f.id = v.id;
        f.rounds = style.magazine;
    }
    f.squad = v.squad;
    f.feet = v.feet;
    f.seesNow = v.seesThreat;
    f.hurt = v.hurt;
    coordinate(v.squad, time);
    if (f.role != Role::Flank)
        f.flankCover = false; // made it (or called off): it's just cover now
    o.role = f.role;
    f.phaseTime += dt;
    if (f.reloading > 0.0f)
        f.reloading = std::max(0.0f, f.reloading - dt);

    if (v.seesThreat)
        f.belief.see(v.threatFeet, v.threatVelocity, time);
    else
        f.belief.told(shared, time);
    if (!f.belief.known())
        return o;

    const glm::vec3 threat = f.belief.estimate(time);
    const glm::vec2 me = flat(v.feet), them = flat(threat);
    const float range = glm::length(me - them);
    o.face = threat + glm::vec3(0.0f, 1.3f, 0.0f);
    const Tier tier = m_scheduler.tierOf(v.feet, m_viewer, true);
    const bool due = m_scheduler.due(v.id, tier);
    const bool pinned = m_suppressed.count(v.id) && m_suppressed[v.id] > time;
    Random rng(mixHash(uint64_t(v.id) * 7919u, uint64_t(f.covers) * 131u + uint64_t(f.peeks)));

    // Has the threat got round our cover (or right on top of it)? Drop it at once.
    if (f.hasCover && (f.phase == FightPhase::Move || f.phase == FightPhase::Hide || f.phase == FightPhase::Peek)) {
        const glm::vec2 to = them - f.cover.at;
        const float r = glm::length(to);
        if (r < style.minRange * 0.6f || glm::dot(f.cover.shield, to / std::max(r, 1e-3f)) < 0.1f) {
            ++m_stats.flanked;
            f.hasCover = false;
            f.phase = FightPhase::Seek;
            f.phaseTime = 0.0f;
            pickCover(world, physics, f, v, style, CoverQuery::Intent::Any, true, time);
        }
    }

    int advanceAfter = std::max(1, int(std::round(4.0f - 3.0f * style.aggression)));
    if (f.role == Role::Bound)
        advanceAfter = 1;     // this half moves up now
    else if (f.role == Role::Overwatch || f.role == Role::Suppress)
        advanceAfter = 1000;  // hold and cover the others
    switch (f.phase) {
    case FightPhase::Seek:
    case FightPhase::Exposed: {
        if ((due || f.phase == FightPhase::Seek) && time >= f.queryAfter) {
            const auto intent = (v.hurt > 0.4f && !f.fallenBack) ? CoverQuery::Intent::FallBack : CoverQuery::Intent::Any;
            if (pickCover(world, physics, f, v, style, intent, false, time)) {
                if (intent == CoverQuery::Intent::FallBack) {
                    f.fallenBack = true;
                    ++m_stats.fellBack;
                }
                break;
            }
            if (f.queryAfter > time && f.phase == FightPhase::Seek) {
                f.phase = FightPhase::Exposed; // nothing near: fight from the open
                f.phaseTime = 0.0f;
            }
        }
        // The old way, in the open: close to fighting range, gun up.
        if (f.rounds <= 0 && f.reloading <= 0.0f) {
            f.reloading = style.reload;
            f.rounds = style.magazine;
        }
        o.reloading = f.reloading > 0.0f;
        o.gunUp = true;
        o.mayFire = f.reloading <= 0.0f;
        if (range > style.preferredMax) {
            o.move = true;
            o.goal = them;
            o.speed = 3.2f;
            o.arriveWithin = style.preferredMax - 2.0f;
        }
        if (f.phase == FightPhase::Exposed && v.seesThreat)
            f.exposedTime += dt;
        break;
    }
    case FightPhase::Move: {
        const float left = glm::length(f.cover.at - me);
        if (left < 0.7f) {
            f.phase = FightPhase::Hide;
            f.phaseTime = 0.0f;
            f.phaseLength = rng.range(style.hideMin, style.hideMax) * 0.6f; // settle in, then up
            break;
        }
        if (f.phaseTime > 4.0f + left / style.runSpeed * 2.5f) {
            // Not getting there (blocked, or a car moved into the way): look again.
            f.hasCover = false;
            f.phase = FightPhase::Seek;
            f.phaseTime = 0.0f;
            f.queryAfter = time + 0.5f;
            break;
        }
        o.move = true;
        o.goal = routeTo(world, f, me, f.cover.at);
        o.speed = left < 2.5f ? 2.0f : style.runSpeed;
        o.arriveWithin = 0.35f;
        o.crouch = left < 2.5f && f.cover.low();
        // A snap shot on the way, if they're right there. Not a flanker: it keeps
        // quiet till it's round the side, or the whole point is lost.
        o.gunUp = v.seesThreat && range < 22.0f;
        o.mayFire = o.gunUp && f.phaseTime > 0.4f && f.reloading <= 0.0f;
        if (f.flankCover && f.role == Role::Flank) {
            o.gunUp = false;
            o.mayFire = false;
            o.speed = std::max(o.speed, left < 2.5f ? 2.0f : style.runSpeed * 1.05f);
        }
        break;
    }
    case FightPhase::Hide: {
        o.move = true;
        o.goal = f.cover.at;
        o.speed = 1.6f;
        o.arriveWithin = 0.35f;
        o.crouch = f.cover.low();
        o.gunUp = false;
        if (f.rounds <= 0 && f.reloading <= 0.0f) {
            f.reloading = style.reload;
            f.rounds = style.magazine;
        }
        o.reloading = f.reloading > 0.0f;
        // Picked to go round the side: look for cover out there as soon as we're
        // settled (the coordinator calls it off if there isn't any).
        if (f.role == Role::Flank && !f.flankCover && f.phaseTime > 0.4f && time >= f.queryAfter && !pinned && f.reloading <= 0.0f &&
            pickCover(world, physics, f, v, style, CoverQuery::Intent::Flank, false, time)) {
            ++m_stats.flanks;
            break;
        }
        if (f.phaseTime < f.phaseLength || f.reloading > 0.0f || pinned)
            break;
        // Time to come up. First: move up, or fall back?
        if (v.hurt > 0.4f && !f.fallenBack) {
            if (pickCover(world, physics, f, v, style, CoverQuery::Intent::FallBack, false, time)) {
                f.fallenBack = true;
                ++m_stats.fellBack;
                break;
            }
        } else if (f.peeks >= advanceAfter && range > style.preferredMin + 3.0f && v.hurt < 0.4f && (due || f.peeks > advanceAfter)) {
            if (pickCover(world, physics, f, v, style, CoverQuery::Intent::Advance, false, time)) {
                ++m_stats.advanced;
                break;
            }
            f.peeks = 0; // nowhere better: keep at it from here
        }
        f.phase = FightPhase::Peek;
        f.phaseTime = 0.0f;
        f.phaseLength = rng.range(style.peekMin, style.peekMax) *
                        (f.role == Role::Suppress ? 1.7f : f.role == Role::Overwatch ? 1.3f : 1.0f);
        break;
    }
    case FightPhase::Peek: {
        o.move = true;
        o.goal = f.cover.low() ? f.cover.at : peekSpot(f.cover);
        o.speed = 1.8f;
        o.arriveWithin = 0.25f;
        o.crouch = false;
        o.gunUp = true;
        o.mayFire = f.rounds > 0 && f.reloading <= 0.0f && f.phaseTime > 0.3f;
        // Suppressing: fire at where they were even with nothing in sight, to keep
        // their head down while the others move.
        const bool suppressing = f.role == Role::Suppress && f.belief.confidenceAt(time) > 0.3f;
        o.blindFire = suppressing && !v.seesThreat;
        // Nothing to shoot at from here: don't hang about in the open.
        const bool pointless = !v.seesThreat && !suppressing && f.phaseTime > 1.2f;
        if (f.phaseTime > f.phaseLength || pointless || pinned || f.rounds <= 0) {
            f.phase = FightPhase::Hide;
            f.phaseTime = 0.0f;
            f.phaseLength = rng.range(style.hideMin, style.hideMax) * (pinned ? 1.8f : 1.0f) * (f.role == Role::Suppress ? 0.6f : 1.0f);
            ++f.peeks;
        }
        break;
    }
    }
    f.goal = o.goal;
    return o;
}

} // namespace sandbox::ai
