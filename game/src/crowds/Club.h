#pragma once
// Inside the clubs (crowds C2b): the dance floor, the bar, the booths and the
// VIP rail of a hand-built club (places/PlaceDesign.cpp: Prism), filled to
// how full the night (Nightlife) makes it, and the DJ's set they move to.
//
// The set is a run of house tracks at 120-128 BPM, each laid out the way a
// club track is: an intro the DJ mixes in on, a build (claps, rising), the
// drop, a breakdown (the floor drops out to pads and a vocal), a second
// build and drop, an outro to mix out on. Everything in the room keeps to
// its beat: the dancers' loops are timed to the tempo and start on a beat,
// hands go up on the drop, the floor claps through the end of a build; the
// lights (ClubView) are the same clock's.
//
// The people are the mass crowd's (CrowdView): spots and cheap fans drawn
// from shared baked poses, not pedestrians, so a full floor of three hundred
// costs about what a section of the ballpark does. Teo walks through them:
// the ones in his way step aside and drift back once he's passed.

#include "crowds/Crowds.h"
#include "places/PlaceDesign.h"

#include <cstdint>
#include <vector>

namespace sandbox::crowds {

enum class SetPart : uint8_t { Intro, Build, Drop, Breakdown, Outro };
const char* setPartName(SetPart p);

// Where each kind of spot is (ClubFloor::kinds).
enum class ClubSpot : uint8_t { Floor, Bar, Booth, Rail };

struct ClubFloor {
    std::string name;
    int night = -1;       // Nightlife::venues() index
    PlaceId place = PlaceId::None;
    ClubLayout layout;
    Venue crowd;          // the spots (seats) and the people in them (fans); CrowdView draws it
    std::vector<ClubSpot> kinds;   // per seat
    std::vector<glm::vec3> home;   // per seat: where it goes back to after a shove
    std::vector<uint32_t> order[4]; // per kind: the spots in the order they fill
    uint32_t spots[4] = {0, 0, 0, 0};
    float fill = 0.0f;    // 0..1 how full the room is now (follows the night's crowd)
    bool live = false;    // Teo close enough for it to be filled
    bool inside = false;  // Teo in the hall
    bool primed = false;  // filled once already (the first time it's seen it's as full as the night is)
    float followedAt = -100.0f; // the last time the radio told us what's playing (Clubs::follow)
    float trackBars = 80.0f;    // this song's length in bars

    // The set.
    int song = 0, lastSong = 0;
    bool started = false;
    float bpm = 126.0f;
    float songStart = 0.0f; // CrowdSystem time the song's first beat fell on
    SetPart part = SetPart::Intro, lastPart = SetPart::Outro;
    float partFrom = 0.0f, partTo = 1.0f; // bars into the song the part runs over
    float beats = 0.0f;     // beats into the song
    float energy = 0.0f;    // 0 the breakdown's hush .. 1 the drop (smoothed)
    int palette = 0;        // the lights' colours for this song
    int dropCount = 0;      // drops so far tonight (the lights get bigger as the night goes)
};

// The beat clock: how far into the bar, beat and part.
inline float beatPhase(const ClubFloor& c) { return c.beats - std::floor(c.beats); }
inline float barsIn(const ClubFloor& c) { return c.beats * 0.25f; }
inline float partProgress(const ClubFloor& c)
{
    return std::clamp((barsIn(c) - c.partFrom) / std::max(0.01f, c.partTo - c.partFrom), 0.0f, 1.0f);
}

class Clubs {
public:
    void build(const World& world, const Nightlife& night);
    void step(const Nightlife& night, float time, float dt, const glm::vec3& viewer);
    const std::vector<ClubFloor>& floors() const { return m_floors; }
    std::vector<ClubFloor>& floors() { return m_floors; }
    const ClubFloor* inside(const glm::vec3& at) const;
    // Dev menu / screenshots: every club's DJ jumps to the start of this part of the track.
    void cue(SetPart part);
    // The music really playing in the room (the radio's venue music, GameRadio::venueRadios): the set
    // clock follows it. `secondsIn` into a song of `bpm` that runs `songSeconds`. Call every frame it
    // plays; if nobody calls it for a couple of seconds the club keeps its own set.
    void follow(const std::string& venue, float bpm, float secondsIn, float songSeconds);

    float liveDistance = 140.0f; // filled when Teo is within this of the hall
    float danceDensity = 2.4f;   // people a square metre on a packed floor (big clubs: 2-3)
    float shoveRadius = 0.95f;   // the ones closer than this to Teo step aside

    struct Stats {
        int people = 0, dancing = 0, armsUp = 0;
    };
    Stats stats() const;

private:
    std::vector<ClubFloor> m_floors;
    float m_time = 0.0f;
    void spots(const World& world, ClubFloor& c);
    void stepSet(ClubFloor& c, float time, float dt);
    void stepPeople(ClubFloor& c, float time, float dt);
    void shove(ClubFloor& c, const glm::vec3& viewer, float dt);
};

} // namespace sandbox::crowds
