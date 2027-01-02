#pragma once
// The one school bus Teo can have (vvslov 12-26: "there should be one school bus the player can have
// of course, put it with the uniques and have it spawn at a school, only at times that school would be
// starting and ending like 8:00 am to 8:15 or 3:45 pm to 4 pm").
//
// Redline's schools are shut (schools/ShutSchools.h), but the main one, Steinhaus High, still has its
// bus lane with a bay kept clear. On a school day (Monday to Friday) from 8:00 to 8:15 in the morning
// and from 3:45 to 4:00 in the afternoon, a yellow Type C bus stands there, parked and empty, keys in
// it: the hours the school's day would have started and ended.
//
//   * It's only put there while Teo is near enough to see it (kSpawnRange), during those minutes.
//   * Once it's there it stays while Teo is near it or in it, whatever the time; walk or drive away
//     and leave it, and it's gone (back at the lane at the next start or end of a school day).
//   * Drive it into Marina Towers' big-vehicle garage (buildings/MarinaGarage.h) and it's yours: a
//     story flag (kKeptFlag) keeps it in the save, it never turns up at the school again, and from
//     then on it stands in its own yellow bay in the garage whenever you come by. Take it out for a
//     drive: it's back in its bay the next time you visit (as the Collection's cars are).
//
// Untested on Windows until vvslov plays it.
#include <cstdint>
#include <glm/vec3.hpp>
#include <string>
#include <vector>

namespace sandbox {
class World;
class Simulation;
namespace story { class StoryState; }
} // namespace sandbox

namespace sandbox::vehicles {

// Story flag set (1) once the bus is kept.
inline constexpr const char* kSchoolBusKeptFlag = "unique.school-bus";

// The minutes it waits at the school: a school day (Monday 0 to Friday 4, as city::weekday counts)
// from 8:00 to 8:15 or from 15:45 to 16:00. clock: game hours since the start (day 1 = Monday, 8 AM = 8).
bool schoolBusWaits(double clock);

// Where it waits at the main school (the middle of its bay on the lane, on the ground) and its yaw
// (nose out to the street). False if the world has no main school with a bus lane.
bool schoolBusSpot(const World& world, glm::vec3& at, float& yaw);

class SchoolBusUnique {
public:
    explicit SchoolBusUnique(const World& world) : m_world(world) {}

    // Each frame (or step). clock: game hours (as schoolBusWaits). `messages` gets what Teo should be
    // told. Returns true when the bus was just kept (worth an autosave).
    bool update(Simulation& sim, story::StoryState& story, double clock, std::vector<std::string>& messages);
    // The cars were cleared (a load, a teleport): forget the ones it spawned.
    void reset();

    uint32_t atSchool() const { return m_wild; } // waiting at the school (or being driven off): 0 none
    uint32_t inBay() const { return m_bay; }     // standing in its garage bay: 0 none

    static constexpr float kSpawnRange = 150.0f; // put at the school inside this (during its minutes)
    static constexpr float kStayRange = 220.0f;  // left behind farther than this (not in it): gone
    static constexpr float kBayRange = 130.0f;   // kept: stands in its bay inside this (the garage keeper's range)

private:
    const World& m_world;
    uint32_t m_wild = 0; // at the school / driven off from it, not kept yet
    uint32_t m_bay = 0;  // in its bay
    uint32_t m_out = 0;  // taken out of its bay (an ordinary car until it's gone)
    bool m_toldHow = false;
};

} // namespace sandbox::vehicles
