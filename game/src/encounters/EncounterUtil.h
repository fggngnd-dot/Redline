#pragma once
// Small helpers shared by the street events' code (Encounters.cpp,
// EncountersMore.cpp): positions on the ground, staging a pedestrian for an
// event, sending them somewhere, keeping a runner running.

#include "Pedestrians.h"

#include <glm/geometric.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <algorithm>
#include <cmath>

namespace sandbox::encounters::detail {

using S = Pedestrian::State;
using A = Pedestrian::Action;

inline float flat(const glm::vec3& a, const glm::vec3& b) { return glm::length(glm::vec2(a.x - b.x, a.z - b.z)); }
inline glm::vec2 xz(const glm::vec3& v) { return {v.x, v.z}; }
inline glm::vec2 facing(float yaw) { return {std::sin(yaw), std::cos(yaw)}; }
inline float yawOf(glm::vec2 d) { return std::atan2(d.x, d.y); }

inline bool knockedDown(const Pedestrian& p)
{
    return p.state == S::Ragdoll || p.state == S::Down || p.state == S::GettingUp || p.wounds.dead;
}
inline bool upright(const Pedestrian& p)
{
    return !knockedDown(p) && !p.hidden && p.state != S::Carried;
}
inline bool female(const Pedestrian& p) { return pedLooks()[size_t(std::clamp(p.look, 0, int(pedLooks().size()) - 1))].female; }

// Someone from the street made part of an event: they stop doing their own
// thing and do what the event tells them (state Responding, kept nearby).
inline void stage(Pedestrian& p)
{
    p.keep = true;
    p.state = S::Responding;
    p.stateTime = 0.0f;
    p.orders = {};
    p.follow = 0;
    p.scene = 0;
    p.pointKey = 0;
    p.toPoint = false;
    p.activity = motion::Activity::None;
    p.velocity = glm::vec2(0.0f);
}
inline void goTo(Pedestrian& p, glm::vec2 goal, float speed, float within = 0.6f)
{
    p.orders.hasGoal = true;
    p.orders.goal = goal;
    p.orders.speed = speed;
    p.orders.arriveWithin = within;
}
inline void stopAndFace(Pedestrian& p, const glm::vec3& at)
{
    p.orders.hasGoal = false;
    p.orders.hasFace = true;
    p.orders.face = at;
}
// Keeps a running civilian running (they'd calm down after ~15 s otherwise).
inline void keepRunning(Pedestrian& p, const glm::vec3& from)
{
    if (p.state != S::Fleeing)
        return;
    p.threat = from;
    p.fear = 1.0f;
    p.calmIn = std::max(p.calmIn, 4.0f);
    p.sinceScare = 0.0f;
}

} // namespace sandbox::encounters::detail
