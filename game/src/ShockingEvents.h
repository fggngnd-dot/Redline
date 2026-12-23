#pragma once
// Shocking events (perf/feel step 10): the things on a street that make
// people stop and look, below the level of a gunfight. A crash, a fist
// fight, someone lying in the road, a car on fire, a siren going by, a car
// mounting the sidewalk, someone sprinting through the crowd, a fancy car
// cruising past. Anything can post one (PedestrianSystem::shock); each has a
// priority, a reach and a lifetime, and the people who notice it each react
// in their own way: a glance, a stare, a phone held up to film it, a remark,
// walking over to help, backing off, pointing, fainting or running. A bigger event takes over
// from a smaller one; the same thing isn't reacted to twice.
//
// (Gunfire, a gun pointed at people, explosions and carjackings still go
// through Disturbance in Pedestrians.h: those send people running.)

#include <cstdint>
#include <glm/vec3.hpp>

namespace sandbox {

enum class Shock : uint8_t {
    NiceCar,       // a fancy car rolling by slowly
    Horn,          // someone leaning on the horn
    Siren,         // lights and siren going past
    Running,       // someone sprinting through the crowd
    Strange,       // someone lying in the street for no reason (the player gone limp)
    CarOnSidewalk, // a car driving on the sidewalk
    Fight,         // a fist fight
    Crash,         // cars colliding
    Injured,       // someone hurt on the ground
    DeadBody,
    CarFire,
    Tornado,       // a tornado in sight (most run for cover; some film it)
    Lightning,     // lightning striking close by: a flash and a crack at once (people flinch, run for cover)
    Hail,          // big hail coming down (people cover their heads and run for shelter)
    // The time car (timetravel/): what people make of each depends on the year (timetravel/Era.h).
    OddCar,        // standing there, like nothing on the road
    OutOfNowhere,  // a flash and a thunderclap, and it's there
    FlyingCar,     // up on its thrusters, or going over
    Count
};

enum class ShockReaction : uint8_t { Ignore, Glance, Watch, Film, Comment, Approach, BackAway, Flee, Point, Faint, Count };

struct ShockInfo {
    const char* name;
    uint8_t priority;   // a higher one takes over
    float radius;       // metres
    float life;         // seconds it stays news
    float weights[size_t(ShockReaction::Count)]; // how likely each reaction is
    const char* lines[4];                        // what people say about it (null-terminated)
    bool keeps = false;                          // stays worth looking at: people look again for as long as it's there
    float standOff = 1.6f;                       // how close someone who walks over comes
    float reach = 14.0f;                         // and from how far away they'd walk over
};
// `year` (0 = today): the same thing to people of another time (nobody films it before phones could,
// and in 1955 a car in the air is a reason to run).
const ShockInfo& shockInfo(Shock s, int year = 0);
const char* shockReactionName(ShockReaction r);

struct ShockingEvent {
    uint32_t id = 0;
    Shock kind = Shock::Fight;
    glm::vec3 position{0.0f};
    float born = 0.0f, until = 0.0f;
    uint32_t source = 0;   // who or what (a person's or car's id; posts with the same source refresh it)
    bool byPlayer = false; // the player caused it (people remember)
};

} // namespace sandbox
