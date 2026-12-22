#pragma once
// Being seen, or not. Everyone with eyes (people in the street, police
// officers, security cameras) has a detection meter for the player that
// fills gradually while they can see you doing something worth noticing,
// and drains once they can't. Nobody knows the instant you step into view:
//
//   * how fast it fills: how close you are, whether you're in front of them
//     or off to the side (nobody sees behind them), how much light is on
//     you (daylight, street lights, a blacked-out district: power/), how
//     you're moving (sprinting stands out, a slow crouch hardly shows),
//     whether anything is in the way (a line of sight is cast), and what you
//     are doing: a gun in your hand is alarming, creeping about only odd.
//   * what they do as it fills: a look (Suspicious), then they come over to
//     where they last saw you and look around (Investigating), and once it's
//     full (Alerted) the old reactions take over: they flee, put their hands
//     up, call the police; officers come after you.
//   * they also hear: running feet, gunshots, a scuffle; they turn to look.
//   * bodies: someone lying out cold or dead is noticed the same way, and
//     reported ("there's a guy lying in the alley").
//
// What you can do about it: crouch (Ctrl) to sneak, stay in the dark, keep
// things between you and them, take people down from behind (F, unseen),
// hide in a dumpster (F), dump a body in one (F) before someone finds it.
//
// Pure simulation (no drawing: StealthView). Simulation owns one.

#include "Pedestrians.h"
#include "World.h"
#include "combat/CombatEvents.h"

#include <cstdint>
#include <glm/vec3.hpp>
#include <redline/physics/PhysicsWorld.h>
#include <string>
#include <unordered_map>
#include <vector>

namespace sandbox {
class Player;
class EmergencyServices;
namespace power {
class PowerGrid;
}
} // namespace sandbox

namespace sandbox::stealth {

enum class Alert : uint8_t {
    Unaware,
    Suspicious,    // something caught their eye: they stop and look
    Investigating, // coming over to where they last saw you
    Alerted,       // they know: the usual reactions (flee, call it in, chase)
};
const char* alertName(Alert a);

// One pair of eyes on the player.
struct Watcher {
    uint32_t id = 0;            // the person (or kCameraId | camera index)
    float meter = 0.0f;         // 0..1
    Alert state = Alert::Unaware;
    glm::vec3 lastKnown{0.0f};  // where they last saw (or heard) you
    float lastSaw = -100.0f;    // game time
    float seeing = 0.0f;        // how well they see you right now (0..1), for the HUD
    float losAt = -100.0f;      // when the line of sight was last cast (it's cached a moment)
    bool los = false;
    float investigateUntil = 0.0f;
    float cap = 1.0f;           // how far the meter may go for what they've seen so far
    bool fired = false;         // the alert was sent (until it drains again)
    bool officer = false;
    bool camera = false;
    bool weapon = false;        // what they saw was a weapon (they keep their distance: no walking over)
    uint32_t bodySeen = 0;      // a body they found (no second report)
    float bodyMeter = 0.0f;
    float touched = 0.0f;       // game time last updated (stale entries are dropped)
};
inline constexpr uint32_t kCameraId = 0x20000000u;

// A security camera on a wall: sweeps side to side; needs power.
struct Camera {
    glm::vec3 position{0.0f};
    float yaw = 0.0f;       // the middle of its sweep (0 = +Z)
    float sweep = 0.7f;     // radians either side
    float period = 9.0f;    // seconds for a full sweep there and back
    float range = 24.0f;
    std::string where;      // "outside Union Lake Bank HQ"
    float current = 0.0f;   // where it's pointing now (yaw)
    bool powered = true;
};

// A dumpster against a wall: hide in it, or put a body in it.
struct Dumpster {
    uint64_t key = 0;       // block and slot (the same dumpster every time the block comes near)
    glm::vec3 position{0.0f}; // middle of its footprint, on the ground
    float yaw = 0.0f;       // its front (lid side) faces this way
    int bodies = 0;
    JPH::BodyID body;
    bool lidOpen = false;   // (drawn open a moment after use)
    float lidTime = -100.0f;
};

// Something the simulation should act on.
struct StealthAlert {
    enum class Kind {
        SawWeapon,   // filled their meter with a weapon in view: the old "man with a gun" reaction
        SawProwler,  // somewhere they shouldn't be (inside a substation's fence...): they call it in
        FoundBody,   // a body: they call it in (without a description of anyone)
        Camera,      // a camera caught the player at it: an exact description goes to the police
        FoundHiding, // someone opened the dumpster you're in
    };
    Kind kind = Kind::SawWeapon;
    uint32_t person = 0;
    glm::vec3 where{0.0f};
    std::string what;
    bool officer = false;
};

// What the player is up to this step (gathered by Simulation).
struct StealthInputs {
    glm::vec3 feet{0.0f}, chest{0.0f}, velocity{0.0f};
    float yaw = 0.0f;
    bool onFoot = true;
    bool inCar = false;
    bool crouched = false;
    bool hidden = false;
    bool inTakedown = false;
    combat::WeaponClass drawn = combat::WeaponClass::None;
    bool aiming = false;
    int trespassing = -1;  // inside this substation's fence (-1: nowhere they shouldn't be)
    float daylight = 1.0f; // 1 day .. 0 night (from the sky)
    bool act = false;      // F pressed (takedown, hide, dump a body)
};

struct StealthPrompt {
    std::string text; // "F: take down", "F: hide in the dumpster"...
};

class Stealth {
public:
    Stealth();
    ~Stealth();

    void clear(redline::physics::PhysicsWorld& physics);
    // One step. Moves curious civilians about, fills meters, places
    // dumpsters and cameras near the player, and handles F.
    void step(const World& world, const power::PowerGrid* grid, PedestrianSystem& people, Player& player,
              const EmergencyServices* services, redline::physics::PhysicsWorld& physics, const StealthInputs& in,
              float time, float dt);
    std::vector<StealthAlert> takeAlerts();
    // Short lines for the screen ("Taken down quietly", "Body hidden").
    std::vector<std::string> takeMessages();

    const std::unordered_map<uint32_t, Watcher>& watchers() const { return m_watchers; }
    const std::vector<Camera>& cameras() const { return m_cameras; }
    const std::vector<Dumpster>& dumpsters() const { return m_dumpsters; }
    const StealthPrompt& prompt() const { return m_prompt; }
    // F belongs to stealth this step (not "get in the car").
    bool keysTaken() const { return !m_prompt.text.empty(); }

    // The player, as anyone would see them right now.
    float light() const { return m_light; }           // 0 pitch dark .. 1 broad daylight
    float visibility() const { return m_visibility; } // 0 invisible .. ~1.3 standing out
    float noise() const { return m_noise; }           // metres people can hear you moving
    float highestMeter() const { return m_highest; }
    Alert highestAlert() const { return m_highestAlert; }
    bool hidden() const { return m_hiddenIn >= 0; }

    // How lit a point is (0..1): the sky, plus street and window light where there's power.
    static float lightAt(const World& world, const power::PowerGrid* grid, const glm::vec3& p, float daylight);

    // Tuning.
    float fillRate = 1.35f;   // meter per second at full sight of a full-alarm act
    float drainRate = 0.16f;
    float civilianRange = 42.0f, officerRange = 60.0f;

private:
    float sightOf(const World& world, const glm::vec3& eye, float yaw, const glm::vec3& target, float range, float cone,
                  float light, Watcher& w, redline::physics::PhysicsWorld& physics, float time) const;
    void placeAround(const World& world, const glm::vec3& player, redline::physics::PhysicsWorld& physics);
    void handleAct(const World& world, PedestrianSystem& people, Player& player, const StealthInputs& in, float time);
    void stepWatchers(const World& world, const power::PowerGrid* grid, PedestrianSystem& people,
                      const EmergencyServices* services, redline::physics::PhysicsWorld& physics, const StealthInputs& in,
                      float time, float dt);
    void stepTakedown(PedestrianSystem& people, Player& player, float time, float dt);

    std::unordered_map<uint32_t, Watcher> m_watchers;
    std::vector<Camera> m_cameras;
    bool m_camerasPlaced = false;
    std::vector<Dumpster> m_dumpsters;
    glm::vec3 m_placedAround{1e9f};
    std::vector<StealthAlert> m_alerts;
    std::vector<std::string> m_messages;
    StealthPrompt m_prompt;
    float m_light = 1.0f, m_visibility = 1.0f, m_noise = 0.0f, m_highest = 0.0f;
    Alert m_highestAlert = Alert::Unaware;
    int m_hiddenIn = -1;        // dumpster index the player is in
    float m_hiddenSince = 0.0f;
    float m_hiddenSeen = 0.0f;  // the highest meter of anyone watching when you climbed in
    // A takedown in progress.
    uint32_t m_victim = 0;
    float m_takedownLeft = 0.0f;
    bool m_takedownArmed = false;
    glm::vec3 m_victimSpot{0.0f};
    float m_victimYaw = 0.0f;
    uint64_t m_lastCast = 0; // round-robin over watchers for line-of-sight casts
};

} // namespace sandbox::stealth
