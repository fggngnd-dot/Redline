#pragma once
// What the score should be doing (audio A4, many cues since A7). Pure: tested on its own.
//
// The score picks a cue for the moment and an intensity inside it:
//   heat          the police on you on foot, or a gunfight
//   wheelman      a car chase (stars, the police on you, you at the wheel)
//   knuckles      a fist fight (nobody shooting)
//   low_profile   sneaking: crouched or hidden while someone grows suspicious
//   lake_effect / sodium_lights / squall
//                 exploring by day / by night / in a storm: now and then, a
//                 piece of a couple of minutes, then the city again for a while
//   (a mission)   whatever its step asks for
// Intensity inside a cue:
//   0 calm  1 tension  2 action  3 chase  4 heat
// It goes up at once (on the next beat) but only comes down after the action
// has really eased (8 s lower), so a chase doesn't stutter every time a car
// drops out of sight for a moment. Losing the police (stars, not seen) keeps the
// chase cue at tension: the escape. Stingers mark the big moments: a star
// gained, the police shaken off, wasted.

#include <cstdint>
#include <string>
#include <vector>

namespace sandbox::music {

struct MusicInput {
    int stars = 0;              // wanted level 0..6
    bool seen = false;          // an officer saw you a moment ago (the police are on you)
    float sinceCombat = 1e9f;   // seconds since you fired, swung or got hurt
    float sinceShot = 1e9f;     // seconds since you (or someone at you) fired: a gunfight, not fists
    bool fighting = false;      // squared up / striking / holding someone right now
    bool wasted = false;
    bool busted = false;
    // Since A7:
    bool inCar = false;         // at the wheel
    bool radioOn = false;       // the car radio is playing (it carries calm driving, not the score)
    bool sneaking = false;      // crouched or hidden
    float detection = 0.0f;     // the highest suspicion meter on you (0..1)
    float daylight = 1.0f;      // 1 noon .. 0 night
    float storm = 0.0f;         // 0 fair .. 1 a real storm (heavy rain, thunder, blizzard)
    std::string storyCue;       // a mission asks for this cue ("" none)
    int storyLevel = 1;         // ... at this intensity
};

enum class Intensity : int { Out = -1, Calm = 0, Tension = 1, Action = 2, Chase = 3, Heat = 4 };
const char* intensityName(Intensity i);

enum class Mood : int { None, Explore, Stealth, Fight, Gunfight, Chase, CarChase, Story };
const char* moodName(Mood m);

class MusicDirector {
public:
    // Seconds lower before the score steps down, and how long a fight keeps the action going.
    float holdDown = 8.0f;
    float combatWindow = 12.0f;
    // Exploring: quiet before the first piece, the gaps between pieces, how long a piece lasts.
    float firstQuiet = 45.0f;
    float gapMin = 120.0f, gapMax = 300.0f;
    float pieceSeconds = 150.0f;
    // Pieces while just exploring (lake_effect / sodium_lights / squall). Off in
    // the game by default (vvslov, 12-20 playtest: no background music in normal
    // play; the city, the radio and Teo's headphones carry it). The action cues
    // (fights, chases, heat, sneaking) and stingers are not affected.
    bool explorePieces = true;
    // Seconds in a new state (out of the car mid-chase, standing up) before the cue follows.
    float switchHold = 5.0f;

    // Once per frame (game seconds; 0 while paused). The stingers to play this frame come back.
    std::vector<std::string> update(const MusicInput& in, float dt);
    Intensity intensity() const { return m_out; }
    // The cue to play ("" none) and whether it should cut in on the next beat rather than the bar.
    const std::string& cue() const { return m_cue; }
    bool urgent() const { return m_urgent; }
    Mood mood() const { return m_mood; }
    // What the moment alone would ask for (before the hold).
    static Intensity wanted(const MusicInput& in, float combatWindow);
    // Exploring: seconds of the piece left (0: between pieces) and of quiet so far.
    float pieceLeft() const { return m_pieceLeft; }
    float quiet() const { return m_quiet; }
    void seed(uint32_t s) { m_rng = s ? s : 1u; }

private:
    float random01();
    std::string exploreCue(const MusicInput& in) const;

    Intensity m_level = Intensity::Out; // the action's intensity (heat/chase rules)
    Intensity m_out = Intensity::Out;   // what goes to the cue
    float m_lowerFor = 0.0f;
    int m_stars = 0;
    bool m_wasted = false, m_busted = false;
    Mood m_mood = Mood::None;
    std::string m_cue;
    bool m_urgent = false;
    // Car/foot and stealth changes wait a moment before the cue follows.
    bool m_carChase = false;
    float m_carFor = 0.0f, m_sneakFor = 0.0f, m_stealthHold = 0.0f;
    Intensity m_stealthLevel = Intensity::Calm;
    // Exploring.
    float m_pieceLeft = 0.0f, m_quiet = 0.0f, m_gap = -1.0f;
    std::string m_exploreCue;
    uint32_t m_rng = 0x9e3779b9u;
};

} // namespace sandbox::music
