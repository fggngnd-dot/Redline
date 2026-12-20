#pragma once
// What happened in the city, for everyone who talks about it: the news
// (Tribulation, WGUN Channel 9), Squawk and Flexagram on Teo's phone, and the
// detectives who work the cases afterwards (investigation/).
//
// One log, kept by the Simulation. A crime goes in when somebody calls it in
// (no call, no story: the city only knows what people saw), a manhunt when the
// police start one, and its end when Teo gets away, is cuffed or is killed.
// Calls about the same incident fold into one event (more callers, more stars).
// Saved with the game ("cityevent ..." lines), the newest kEventsKept.

#include <cstdint>
#include <glm/vec3.hpp>
#include <iosfwd>
#include <string>
#include <vector>

namespace sandbox::events {

enum class Kind : uint8_t {
    Shooting,   // shots fired
    Gunpoint,   // somebody waving a gun or a knife about
    Fight,      // a fight, an assault
    Carjacking,
    HitAndRun,  // somebody knocked down by a car
    Crash,      // a bad smash
    Robbery,    // a hold-up or a vault (places/)
    Manhunt,    // the police are after someone (2 stars and up)
    Shootout,   // officers hit
    Arrest,     // the manhunt ended in cuffs
    Escape,     // the manhunt was called off: they got away
    Killed,     // the suspect was killed (Teo wasted while wanted)
    Explosion,  // a car going up, a blast
    Army,       // the National Guard called out (six stars)
    Sighting,   // the suspect seen again (a post, a photo, a tip)
    Fire,       // a building or a car on fire
    Count
};
const char* kindName(Kind k);           // "shooting"
Kind kindFromName(const std::string& s); // Count if unknown
// A crime someone could be wanted for (not a crash, not an ending).
bool isCrime(Kind k);

struct CityEvent {
    uint32_t id = 0;
    uint32_t incident = 0;   // the police incident it's about (0: none); calls about it fold in
    Kind kind = Kind::Shooting;
    glm::vec3 position{0.0f};
    float time = 0.0f;       // game seconds (Simulation::time) when it happened
    float updated = 0.0f;    // game seconds it last changed (more callers, more stars)
    int day = 0;             // day of the year (hunting::GameDate)
    float hour = 12.0f;      // time of day
    std::string place;       // "Halsted Street near Madcap Street, Pilsner"
    std::string what;        // as the callers said it: "shots fired"
    std::string suspect;     // the description as the police have it ("" = nobody saw)
    std::string look;        // the short version, for headlines: "man in a red bomber jacket" (services::shortLook)
    uint32_t outfitHash = 0; // the suspect's clothes (memory::outfitHash, the same hash the detectives match)
    int severity = 1;        // 1 minor .. 5 front page
    int stars = 0;           // the most stars it brought (manhunts)
    int callers = 1;
    bool player = false;     // Teo did it (or it was about him)
    bool closed = false;     // manhunts: over (an Arrest/Escape/Killed follows)
};

class CityEventLog {
public:
    // Adds an event, or folds it into the open one for the same incident and
    // kind (callers add up, stars and severity keep the highest). Returns its id.
    uint32_t record(CityEvent e);
    CityEvent* find(uint32_t id);
    const CityEvent* find(uint32_t id) const;
    // The open manhunt (or null).
    CityEvent* openManhunt();
    const std::vector<CityEvent>& events() const { return m_events; } // oldest first
    // Goes up whenever something is added or changes (readers catch up from it).
    uint32_t version() const { return m_version; }
    // Events after game time `since` (newest last).
    std::vector<const CityEvent*> since(float time) const;
    // The newest event of these kinds within `radius` metres and `seconds` of
    // game time before `now` that Teo was behind (null: none).
    const CityEvent* playerCrimeNear(const glm::vec3& at, float radius, float now, float seconds) const;
    void clear();

    void save(std::ostream& out) const;
    bool loadLine(const std::string& line);

    static constexpr size_t kEventsKept = 400;

private:
    std::vector<CityEvent> m_events;
    uint32_t m_nextId = 1;
    uint32_t m_version = 1;
};

} // namespace sandbox::events
