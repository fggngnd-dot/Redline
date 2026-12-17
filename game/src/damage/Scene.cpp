#include "damage/Scene.h"

#include "Pedestrians.h"

#include <algorithm>
#include <cstdio>
#include <glm/geometric.hpp>

namespace sandbox::damage {

namespace {

std::string count(int n, const char* one, const char* many)
{
    static const char* words[] = {"no", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine"};
    std::string s = n < 10 ? words[n] : std::to_string(n);
    return s + " " + (n == 1 ? one : many);
}

} // namespace

SceneSeverity assessScene(const PedestrianSystem& people, const glm::vec3& centre, float radius)
{
    SceneSeverity s;
    for (const auto& pp : people.people()) {
        const Pedestrian& p = *pp;
        if (!p.wounds.hurt() || p.hidden)
            continue;
        if (glm::length(p.bones[redline::physics::Pelvis].position - centre) > radius)
            continue;
        const BodyDamage& b = p.wounds;
        ++s.victims;
        const bool lying = p.state == Pedestrian::State::Down || p.state == Pedestrian::State::Ragdoll;
        s.down += lying ? 1 : 0;
        s.dead += b.dead ? 1 : 0;
        if (!b.dead && (b.bleedRate() > 15.0f || !b.conscious() || b.bloodLost() > 1200.0f))
            ++s.critical;
        s.dismembered += b.severed ? 1 : 0;
        bool head = b.headCrushed, gun = false;
        for (const Wound& w : b.wounds) {
            if (w.bone == redline::physics::Head && w.kind != WoundKind::Bruise && w.kind != WoundKind::Cut)
                head = true;
            if (w.cause == Cause::Bullet || w.cause == Cause::Pellet)
                gun = true;
        }
        s.headTrauma += head ? 1 : 0;
        s.gunshot += gun ? 1 : 0;
        s.exposedBone += b.exposedBone() ? 1 : 0;
        s.bloodLitres += b.bloodLost() / 1000.0f * (lying ? 0.8f : 0.3f);
        s.officersDown += (lying && p.role == Pedestrian::Role::Officer) ? 1 : 0;
    }
    if (s.victims == 0)
        s.level = SceneLevel::Clear;
    else if (s.dead >= 2 || s.dismembered > 0 || (s.headTrauma > 0 && s.dead > 0 && s.exposedBone > 0) ||
             s.bloodLitres > 4.0f)
        s.level = SceneLevel::Gruesome;
    else if (s.dead > 0 || s.critical > 0)
        s.level = SceneLevel::Critical;
    else if (s.down > 0)
        s.level = SceneLevel::Serious;
    else
        s.level = SceneLevel::Minor;
    return s;
}

const char* SceneSeverity::levelName() const
{
    switch (level) {
    case SceneLevel::Clear: return "clear";
    case SceneLevel::Minor: return "minor";
    case SceneLevel::Serious: return "serious";
    case SceneLevel::Critical: return "critical";
    case SceneLevel::Gruesome: return "gruesome";
    }
    return "clear";
}

std::string SceneSeverity::summary() const
{
    if (victims == 0)
        return "no visible injuries";
    std::string s = count(victims, "victim", "victims");
    if (down > 0)
        s += down == victims ? " down" : ", " + count(down, "down", "down");
    if (dead > 0)
        s += ", " + count(dead, "deceased", "deceased");
    if (critical > 0)
        s += ", " + count(critical, "critical", "critical");
    if (gunshot > 0)
        s += gunshot > 1 ? ", multiple gunshot wounds" : ", gunshot wound";
    if (bloodLitres > 2.5f)
        s += ", heavy blood loss on scene";
    else if (bloodLitres > 0.6f)
        s += ", significant blood on scene";
    if (dismembered > 0)
        s += dismembered > 1 ? ", traumatic amputations" : ", a traumatic amputation";
    if (headTrauma > 0)
        s += ", severe head trauma";
    else if (exposedBone > 0)
        s += ", open fractures";
    if (officersDown > 0)
        s += officersDown > 1 ? ", officers down" : ", officer down";
    return s;
}

} // namespace sandbox::damage
