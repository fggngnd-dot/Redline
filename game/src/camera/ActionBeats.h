#pragma once
// Action beats: when something big happens near the player (a building
// coming down, a propane tank or tanker going up, a hard hit on another car),
// the camera cuts to one angle on it for 1-3 seconds, sometimes slowing time
// for a moment, then hands back, the way GTA and the films it borrows from
// show the moment without taking the game away (research doc, "Action
// sequences in play"). The player keeps control the whole time.
//
// Rules: at most one beat every 20 s (60 s on "rare"), none while a mission
// timer is short, while being shot at or in a cutscene; anything pressed
// (look, fire, Space) ends it.

#include "camera/Shot.h"

#include <glm/vec3.hpp>

#include <cstdint>

namespace sandbox {

class ActionBeats {
public:
    enum class Mode { Off, Rare, On };
    Mode mode = Mode::On;

    enum class Kind { Collapse, Bleve, Blast, Ram };
    // Something happened. `size`: metres (a building's height, a blast's radius).
    void event(Kind kind, const glm::vec3& at, float size);

    struct Context {
        glm::vec3 cameraPosition{0.0f}, cameraForward{0.0f, 0.0f, -1.0f};
        glm::vec3 player{0.0f};      // feet or the car
        glm::vec3 playerVelocity{0.0f};
        bool blocked = false;        // a short timer, gunfire close by, a cutscene, a menu
        bool skip = false;           // the player pressed something
    };
    void update(float dt, const Context& c);
    void reset();

    // The beat on screen (or null).
    const cam::ShotFrame* shot() const { return m_active ? &m_frame : nullptr; }
    // Game speed during the beat (1 = normal).
    float timeScale() const;
    bool active() const { return m_active; }
    int beatsShown() const { return m_count; }

private:
    struct Candidate {
        bool set = false;
        Kind kind = Kind::Blast;
        glm::vec3 at{0.0f};
        float size = 0.0f;
    };
    Candidate m_next;
    bool m_active = false;
    Kind m_kind = Kind::Blast;
    float m_age = 0.0f, m_length = 0.0f;
    float m_slowFor = 0.0f, m_slow = 1.0f;
    float m_cooldown = 0.0f;
    uint32_t m_serial = 0;
    int m_count = 0;
    cam::ShotFrame m_frame;
};

} // namespace sandbox
