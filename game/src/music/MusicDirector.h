#pragma once
// What the score should be doing (audio A4). Pure: tested on its own.
//
// Free roam has no score, only the city (and later the car radio). The score
// comes in when something happens and follows it:
//   1 tension  a star, the police looking for you but not seeing you
//   2 action   a fight or a gunfight; one star with a cop on you
//   3 chase    two or three stars with the police on you
//   4 heat     four stars and up with the police on you
// It goes up at once (on the next beat) but only comes down after the action
// has really eased (8 s lower), so a chase doesn't stutter every time a car
// drops out of sight for a moment. Stingers mark the big moments: a star
// gained, the police shaken off, wasted.

#include <string>
#include <vector>

namespace sandbox::music {

struct MusicInput {
    int stars = 0;              // wanted level 0..6
    bool seen = false;          // an officer saw you a moment ago (the police are on you)
    float sinceCombat = 1e9f;   // seconds since you fired, swung or got hurt
    bool fighting = false;      // squared up / striking / holding someone right now
    bool wasted = false;
    bool busted = false;
};

enum class Intensity : int { Out = -1, Calm = 0, Tension = 1, Action = 2, Chase = 3, Heat = 4 };
const char* intensityName(Intensity i);

class MusicDirector {
public:
    // Seconds lower before the score steps down, and how long a fight keeps the action going.
    float holdDown = 8.0f;
    float combatWindow = 12.0f;

    // Once per frame (game seconds; 0 while paused). The stingers to play this frame come back.
    std::vector<std::string> update(const MusicInput& in, float dt);
    Intensity intensity() const { return m_level; }
    // What the moment alone would ask for (before the hold).
    static Intensity wanted(const MusicInput& in, float combatWindow);

private:
    Intensity m_level = Intensity::Out;
    float m_lowerFor = 0.0f;
    int m_stars = 0;
    bool m_wasted = false, m_busted = false;
};

} // namespace sandbox::music
