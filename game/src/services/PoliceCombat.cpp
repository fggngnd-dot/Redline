// Police (and the Guard's soldiers) in a gunfight on foot: the glue between
// EmergencyServices and the shared combat brain (ai/CombatBrain.h).
//
// Services decides *whether* an officer is in a gunfight (stars, the suspect
// armed, aiming at police); the brain decides *how*: which cover, when to
// come up and shoot, when to move up or fall back. The suspect's own fire
// pins officers it's aimed at: they stay down longer behind their cover.

#include "Services.h"
#include "RadioScript.h"

#include "../Streets.h"
#include "../World.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox {

namespace {

glm::vec2 xz(const glm::vec3& v) { return {v.x, v.z}; }

// The walkable ground at a point: the sidewalk's top inside a block, the road's surface outside.
float groundOf(const World& w, glm::vec2 p)
{
    const float pitch = w.pitch(), rw = w.roadWidth();
    const glm::vec2 rel = p - w.origin();
    const int bx = int(std::floor(rel.x / pitch)), bz = int(std::floor(rel.y / pitch));
    const float fx = rel.x - float(bx) * pitch, fz = rel.y - float(bz) * pitch;
    if (fx >= rw && fz >= rw && streets::hasSidewalk(w, bx, bz))
        return w.settings().kerbHeight;
    return streets::roadHeight(w, p);
}

float distanceToRay(glm::vec3 origin, glm::vec3 dir, glm::vec3 p)
{
    const glm::vec3 d = glm::length(dir) > 1e-4f ? glm::normalize(dir) : glm::vec3(0, 0, 1);
    const float t = std::max(0.0f, glm::dot(p - origin, d));
    return glm::length(origin + d * t - p);
}

} // namespace

void EmergencyServices::stepFighters(const World& w, CarSystem& cars, const PlayerStatus& player, float time)
{
    ++m_brainStep;
    if (!m_brain) {
        if (!m_wanted.active())
            return; // nobody to fight yet: don't even make one
        m_brainWorld = &w;
        m_brain = std::make_unique<ai::CombatBrain>([this](glm::vec2 p) { return m_brainWorld ? groundOf(*m_brainWorld, p) : 0.0f; });
    }
    m_brainWorld = &w;
    // Cars near the suspect are the cover this step.
    std::vector<ai::CoverCar> near;
    if (!m_brain->fighters().empty() || m_wanted.stars() >= 3) {
        for (const auto& cp : cars.cars()) {
            const Car& c = *cp;
            if (&c == player.car || !c.vehicle)
                continue;
            const glm::vec3 pos = c.current.position;
            if (glm::length(xz(pos) - xz(player.feet)) > 75.0f)
                continue;
            const CarModelData& md = m_models[size_t(std::clamp(c.model, 0, int(m_models.size()) - 1))];
            ai::CoverCar cc;
            cc.id = c.id;
            const glm::vec3 body = pos + c.current.rotation * md.center; // the body box's centre
            cc.centre = xz(body);
            const glm::vec3 fw = c.current.rotation * glm::vec3(0.0f, 0.0f, 1.0f);
            if (std::abs(fw.y) > 0.7f)
                continue; // on its end or its roof at a silly angle: no use as cover
            cc.forward = glm::length(xz(fw)) > 1e-3f ? glm::normalize(xz(fw)) : glm::vec2(0.0f, 1.0f);
            cc.halfLength = md.halfExtents.z;
            cc.halfWidth = md.halfExtents.x;
            cc.ground = groundOf(w, cc.centre);
            cc.height = std::clamp(body.y + md.halfExtents.y - cc.ground, 0.9f, 3.5f);
            near.push_back(cc);
        }
    }
    m_brain->beginStep(m_brainStep, player.feet, std::move(near));

    // The suspect firing: whoever it's aimed at keeps their head down.
    if (player.fired) {
        const glm::vec3 muzzle = player.chest;
        for (const auto& [id, f] : m_brain->fighters()) {
            const glm::vec3 at{f.goal.x, player.feet.y + 1.2f, f.goal.y};
            if (distanceToRay(muzzle, player.aimDirection, at) < 2.5f)
                m_brain->suppress(id, time + 1.6f);
        }
    }
}

ai::FightOrders EmergencyServices::fightFromCover(const World& w, const redline::physics::PhysicsWorld& physics, const PlayerStatus& player,
                                                  const ServiceUnit& u, const Pedestrian& p, bool seesSuspect, float time, float dt)
{
    if (!m_brain) {
        m_brainWorld = &w;
        m_brain = std::make_unique<ai::CombatBrain>([this](glm::vec2 q) { return m_brainWorld ? groundOf(*m_brainWorld, q) : 0.0f; });
    }
    ai::FighterView v;
    v.id = p.id;
    v.feet = p.position;
    v.seesThreat = seesSuspect;
    v.threatFeet = player.feet;
    v.threatVelocity = player.velocity;
    v.hurt = std::max(p.injury, p.wounds.severity());
    v.squad = u.army ? 1 : 0; // soldiers bound and overwatch; police flank and suppress
    for (const auto& [id, f] : m_brain->fighters())
        if (id != p.id)
            v.mates.push_back(f.goal);
    if (seesSuspect)
        m_sideKnows.see(player.feet, player.velocity, time);
    return m_brain->think(w, physics, v, u.army ? ai::soldierStyle() : ai::policeStyle(), m_sideKnows, time, dt);
}

void EmergencyServices::squadChatter(ServiceEvents& out, float time)
{
    // What the squads' coordinators decided, shouted across the street: the
    // player hears the flank coming if they're listening (F.E.A.R.'s squad
    // dialogue did the same job: it tells you the AI is thinking).
    if (!m_pendingShout.empty() && time - m_lastSquadShout > 3.0f) {
        m_lastSquadShout = time;
        say(out, "Officer: \"" + m_pendingShout + "\"");
        m_pendingShout.clear();
    }
    if (!m_brain)
        return;
    for (const auto& [squad, e] : m_brain->takeSquadEvents()) {
        if (time - m_lastSquadShout < 4.0f)
            continue;
        const uint32_t seed = m_radioSeed++;
        const char* line = nullptr;
        const bool army = squad == 1;
        switch (e.kind) {
        case ai::SquadEvent::Kind::FlankStarted:
            line = army ? radio::pick(seed, {"Moving to flank! Keep him pinned!", "Flanking! Cover me!", "Going wide, keep fire on him!"})
                        : radio::pick(seed, {"I'm going round! Cover me!", "Cover me, I'm moving up the side!", "Keep him busy, I'm flanking!"});
            break;
        case ai::SquadEvent::Kind::FlankMade:
            line = army ? radio::pick(seed, {"In position on the flank!", "Set! I've got the angle!"})
                        : radio::pick(seed, {"I'm on his side! I've got him!", "In position!"});
            break;
        case ai::SquadEvent::Kind::Suppressing:
            line = army ? radio::pick(seed, {"Suppressing fire!", "Keep his head down!", "Laying down fire!"})
                        : radio::pick(seed, {"Covering! Go!", "Keep his head down!", "I've got you covered!"});
            break;
        case ai::SquadEvent::Kind::Bounding:
            line = radio::pick(seed, {"Moving!", "Bounding! Cover us!", "Set! Your move!", "Move up, move up!"});
            break;
        case ai::SquadEvent::Kind::FlankCalledOff:
            break;
        }
        if (!line)
            continue;
        m_lastSquadShout = time;
        say(out, std::string(army ? "Soldier: \"" : "Officer: \"") + line + "\"");
    }
}

} // namespace sandbox
