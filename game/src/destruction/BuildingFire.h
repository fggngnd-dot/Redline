#pragma once
// A building on fire, room by room (research doc milestone M3).
//
// Not a fluid simulation: a zone model in the spirit of fire engineering's
// two-zone models (CFAST), tuned to what UL's and NIST's full-scale house
// burns measured:
//
//   * A room goes incipient (smoke, a smoke alarm) -> growth (a hot smoke
//     layer, heat release growing as t^2) -> flashover -> fully developed
//     (flames out of the windows, ~2-9 MW, limited by the air the openings
//     let in) -> decay once most of the fuel has burnt -> out.
//   * Time to flashover depends on the contents: today's synthetic furniture
//     takes a room to flashover in ~3-5 minutes, the old natural-fibre
//     "legacy" rooms of UL's tests took ~29. An accelerant (a petrol bomb, a
//     blast, a burning car against the wall) skips most of the growth.
//   * Fire spreads through doorways to the next room, up through the floor
//     and the stairs, and out of one window and in at the one above.
//   * What burns weakens: an engineered floor (I-joists, trusses) over a
//     fully involved room gives way in ~6 minutes, old sawn joists in ~19
//     (UL's "Structural Stability of Engineered Lumber in Fire Conditions").
//     Roofs and wood-frame walls follow; brick walls stand, blackened.
//     Weakening goes through Structure::weaken, so a floor that burns
//     through creaks and falls like any other.
//   * Firefighters' hoses on a room cool it: growth stops, a fully developed
//     room is knocked down in a minute or two of water.
//
// Rooms are the floors of the building, split in two by the partition (a
// house) or in four (a walk-up), plus the attic. Pure simulation; the
// DestructionSystem owns one per burning building and DestructionView draws it.

#include "destruction/Structure.h"

#include <glm/vec3.hpp>
#include <string>
#include <vector>

namespace sandbox::destruction {

enum class FireStage : uint8_t { None, Incipient, Growth, FullyDeveloped, Decay, Out };

struct FireRoom {
    glm::vec3 lo{0.0f}, hi{0.0f};    // the room's air (floor to ceiling)
    int floor = 0;                   // 0 ground; attic = top
    bool attic = false;
    FireStage stage = FireStage::None;
    float stageTime = 0.0f;          // seconds in this stage
    float growTime = 240.0f;         // seconds of growth before flashover (contents)
    float fuel = 0.0f;               // MJ left to burn
    float fuelStart = 0.0f;
    float heat = 0.0f;               // heat release now (MW)
    float exposure = 0.0f;           // seconds at full-fire heat its structure has taken
    float hosed = 0.0f;              // seconds of water on it lately (decays)
    float spreadTimer = 0.0f;
    bool windowsOut = false;         // the glass failed: flames and smoke pour out
    std::vector<int> neighbours;     // rooms on the same floor (through the doorway)
    std::vector<int> above;          // rooms over it
    std::vector<int> walls;          // chunks of its walls (inside its outline)
    std::vector<int> ceiling;        // chunks of the floor or roof over it
    std::vector<int> openings;       // spec openings (windows) on its outside walls
};

struct FireEvent {
    enum class Kind : uint8_t { Ignite, SmokeAlarm, Flashover, WindowOut, Spread, KnockedDown, Out };
    Kind kind;
    int room;
    glm::vec3 position;
};

class BuildingFire {
public:
    explicit BuildingFire(const Structure& s);

    // Sets the room around `point` alight. accelerant: petrol, a blast, a car
    // fire against it (straight to late growth). False if `point` isn't in a room.
    bool ignite(const glm::vec3& point, bool accelerant);
    // Lights a given room (saves, tests).
    void igniteRoom(int room, bool accelerant);
    // Advances the fire and weakens what burns. The structure's attached
    // chunks may then fail and fall (it re-runs its load pass itself).
    void step(float dt, Structure& s);
    // Water from a hose reaching `point` (a firefighter for `dt` seconds).
    void hose(const glm::vec3& point, float dt);
    std::vector<FireEvent> takeEvents();

    const std::vector<FireRoom>& rooms() const { return m_rooms; }
    // Is anything still burning (not decayed out)?
    bool burning() const;
    // Rooms at full fire / alight at all.
    int roomsInvolved() const;
    int roomsAlight() const;
    // Heat release of the whole building now (MW).
    float heat() const;
    // Where to aim a hose from outside: the worst room's middle (none: false).
    bool hottest(glm::vec3& at) const;
    // The fire department's alarm for it now: 0 none, 1 still alarm (one
    // room), 2 still & box (a working fire: flashover), 3 2-11 (several rooms
    // or a floor failing), 4 3-11 (most of the building).
    int alarm() const;

    // Saves: per room "stage fuel% exposure" so a burnt-out shell stays one.
    std::string save() const;
    bool load(const std::string& text, Structure& s);

    // Time-to-flashover scale for everything (tests, a gameplay setting). 1 = real.
    float timeScale = 1.0f;

private:
    void setStage(int room, FireStage stage);
    void applyDamage(Structure& s, int room, float dt);

    std::vector<FireRoom> m_rooms;
    std::vector<FireEvent> m_events;
    bool m_engineered = false;
    bool m_house = false;
    uint64_t m_seed = 0;
};

} // namespace sandbox::destruction
