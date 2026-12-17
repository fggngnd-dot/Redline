#pragma once
// How badly the police want you, and what they know about you.
//
// No magic awareness: the police only know what callers told them and what
// officers saw for themselves. Every crime that's reported (or seen by an
// officer) raises the heat to at least that crime's level, 1 to 5 stars, and
// leaves a last known position and a description ("on foot: dark bomber
// jacket, jeans" or "driving a red Dodgy Chargeback"). While officers can see
// you, they keep the description fresh. Out of sight they search around where
// you were last seen, in a circle that grows the longer you're gone, and the
// description fades: get far enough away, change cars, and wait it out, and
// the heat comes down a star at a time until it's gone.

#include <glm/vec3.hpp>
#include <string>

namespace sandbox {

struct SuspectDescription {
    bool inCar = false;
    uint32_t carId = 0;   // the car they were seen in (0: on foot)
    int carModel = -1;
    std::string text;     // what the radio says
};

class WantedLevel {
public:
    // A crime the police now know about (a call, or seen by an officer).
    void crime(int stars, const glm::vec3& where, float time, const SuspectDescription& description, bool seenByOfficer);
    // An officer sees the suspect (and recognised them).
    void sighting(const glm::vec3& where, float time, const SuspectDescription& description);
    void update(float time, float dt);
    void clear();

    int stars() const { return m_stars; }
    bool active() const { return m_stars > 0; }
    // Police know roughly where you are right now (an officer saw you a moment ago).
    bool hot(float time) const { return active() && time - m_lastSeen < 6.0f; }
    // Lost sight: searching around the last known position.
    bool searching(float time) const { return active() && !hot(time); }
    float sinceSeen(float time) const { return time - m_lastSeen; }
    glm::vec3 lastKnown() const { return m_lastKnown; }
    // How far from the last known position they look (grows while you're gone).
    float searchRadius(float time) const;
    // How sure they are of the description: 1 just seen .. 0 forgotten.
    float confidence(float time) const;
    const SuspectDescription& description() const { return m_description; }
    // Seconds of search left before the heat starts coming down.
    float searchLeft(float time) const;
    // Officers recognise someone: how well this person matches what they're looking for (0..1).
    float match(const SuspectDescription& now, float time) const;

private:
    int m_stars = 0;
    glm::vec3 m_lastKnown{0.0f};
    float m_lastSeen = -1e9f;   // game time an officer (or a caller) last placed the suspect
    float m_lastCrime = -1e9f;
    float m_coolStep = 0.0f;    // time until the next star goes
    SuspectDescription m_description;
};

// A colour as a word, for descriptions ("red", "dark blue", "silver").
const char* colourName(const glm::vec3& linearColour);

} // namespace sandbox
