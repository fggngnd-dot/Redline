#pragma once
// The police helicopter, Air One. Shy Town P.D. has exactly one: it lives on
// the pad behind the 1st District station, takes a while to spool up, flies
// the whole way, and goes home for fuel.
//
// From three stars dispatch asks for it. Overhead it circles the suspect,
// and as long as its crew can see them the whole city knows where they are:
// street corners don't shake it. What does: anything with a roof (the El's
// tracks, a parking garage, a shop), and changing cars or clothes under that
// roof, so that what comes out isn't what they were following. At night it
// hunts with a searchlight, and outside the beam it's half blind. High wind
// keeps it on the ground.
//
// At six stars the National Guard puts up its own: Guard Six, an olive
// gunship off the pad at Fort Ironclad. It hunts the same way (it shares
// the code), flies higher and wider round the police machine, and the door
// gunner fires rifle bursts whenever the crew has the suspect in sight.
//
// And when the story's big enough, KSHY-7 Eyewitless News sends Sky 7 from
// O'Scare Airport: once Air One is up on a chase from three stars, or a
// building fire has gone to a second alarm. It circles higher and wider
// than the police, keeps out of their way, has no searchlight and tells
// nobody anything: it's just there, the way a news chopper is.
// Pure simulation: ServiceView draws it.

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

namespace sandbox {

struct AirUnit {
    enum class Phase { Parked, SpoolUp, Enroute, OnStation, Returning };
    Phase phase = Phase::Parked;
    float phaseTime = 0.0f;
    glm::vec3 position{0.0f}, previousPosition{0.0f};
    glm::vec3 velocity{0.0f};
    float yaw = 0.0f, previousYaw = 0.0f; // 0 = +Z, as everyone's
    float pitch = 0.0f, roll = 0.0f;      // nose down, right side down (radians)
    float rotor = 0.0f;                   // how fast it's turning: 0 stopped .. 1 flying
    float orbit = 0.0f;                   // where round its circle
    float orbitRadius = 65.0f;            // and how wide
    float repositionIn = 0.0f;            // until the crew looks for a better spot
    glm::vec2 lastHeading{0.0f};          // how the suspect was moving when last seen
    float top = 0.0f;                     // the tallest thing near its path lately
    float probeIn = 0.0f;
    glm::vec3 pad{0.0f};
    bool based = false;                   // the pad is known

    bool lightOn = false;
    glm::vec3 lightAim{0.0f}, previousLightAim{0.0f}; // where the beam lands
    bool eyesOn = false;                  // the crew has the suspect right now
    float spotted = 0.0f;                 // building up to being sure
    float lastSaw = -1e9f, saidAt = -1e9f;
    float fuel = 0.0f;                    // seconds left on station
    float nextAt = 0.0f;                  // can't go up again before this
    int sorties = 0;

    bool army = false;                    // Guard Six, the National Guard's gunship (six stars)
    bool news = false;                    // Sky 7, KSHY-7's news helicopter (city/NewsCrews.cpp has the van)
    float shootIn = 0.0f;                 // the door gunner: until the next round
    int burst = 0, shotsFired = 0;

    static constexpr float kLightRadius = 7.0f; // the pool on the ground
    static constexpr float kFuel = 420.0f, kRefuel = 150.0f;
    static constexpr float kTooWindy = 17.0f;   // m/s
};

} // namespace sandbox
