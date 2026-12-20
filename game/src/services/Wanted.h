#pragma once
// How badly the police want you, and what they know about you.
//
// No magic awareness: the police only know what callers told them and what
// officers saw for themselves.
//
// The heat keeps ramping. Every crime the police hear about adds to it (a
// shooting far more than a gun waved about, hurting an officer most of all),
// and the stars follow the heat: one crime is a patrol car, a spree is the
// whole district. Each crime also raises the level to at least that crime's
// own (shots fired: three stars at once). Heat only comes down when the
// search is over: get away, stay out of sight, and it drops a star at a time.
//
// The description is built up from what people actually saw. Each witness
// adds what they could make out from where they stood: someone across the
// street gives "a man in a dark jacket"; someone right there gives build,
// hair, jacket over a white tee, jeans, white trainers, the pistol in his
// hand, and which way he ran. Callers who agree make a detail surer; a
// detail nobody confirms fades (where you were heading in seconds, the gun
// in a minute or two, your car in a few minutes, your clothes later, your
// build last). Officers who see you refresh all of it. Officers on the
// lookout compare everyone they see with it: swap cars, put the gun away,
// get out of the car, and you stop matching.

#include <array>
#include <glm/vec3.hpp>
#include <string>

namespace sandbox {

// One thing a witness can report about the suspect. Values are plain
// phrases ("grey bomber jacket", "blue jeans"); RadioScript turns them into
// what a dispatcher says.
enum class Trait {
    Sex,          // "male"
    Age,          // "in his twenties"
    Build,        // "medium build"
    Height,       // "5'10\""
    Hair,         // "short dark brown hair"
    FacialHair,   // "stubble"
    Top,          // the outer layer: "grey bomber jacket"
    Shirt,        // under it: "white T-shirt"
    Bottoms,      // "blue jeans"
    Shoes,        // "white sneakers"
    Carrying,     // "a black duffel bag"
    Weapon,       // "a handgun"
    Vehicle,      // make and model
    VehicleColour,
    VehicleState, // "dented", "a flat tire"
    Plate,        // as much of the plate as was read: "7KX" (the truth holds all of it)
    Heading,      // compass word: "north"
    Street,       // the street they were on, and toward which cross street: "Michigain Avenue|Madcap Street"
    Count
};
constexpr int kTraits = int(Trait::Count);

struct SuspectDescription {
    bool inCar = false;
    uint32_t carId = 0;   // the car they were seen in (0: on foot)
    int carModel = -1;
    std::array<std::string, kTraits> value{}; // "" = not known
    std::array<float, kTraits> sure{};        // 0..1, how sure when last reported
    std::array<float, kTraits> when{};        // game time it was last reported

    void set(Trait t, const std::string& v, float sureness, float time);
    const std::string& get(Trait t) const { return value[size_t(t)]; }
    bool knows(Trait t) const { return !value[size_t(t)].empty(); }
    // How sure the police are of one detail now (it fades unless confirmed).
    float freshness(Trait t, float time) const;
    // The radio description: the person, and the vehicle (details they're
    // not sure of get a question mark; faded ones are left out).
    std::string person(float time) const;
    std::string vehicle(float time) const;
    std::string text(float time) const; // both, for one line
    // A detail worth saying on the radio (known and not faded away), and whether it's shaky.
    bool usable(Trait t, float time) const { return freshness(t, time) >= 0.15f; }
    bool shaky(Trait t, float time) const { return freshness(t, time) < 0.4f || sure[size_t(t)] < 0.5f; }
    bool empty() const;
};

// The suspect's look as one number: top, shirt, bottoms, shoes, hair and what
// they carry (0 when none of it is known). Teo in the same clothes later gives
// the same hash, so a post or a photo can be tied back to a crime
// (events::CityEvent::outfitHash, investigation::Cases::reportSighting).
uint32_t outfitHash(const SuspectDescription& d);
// The few words a headline uses: "man in a red bomber jacket" ("" when nothing's known).
std::string shortLook(const SuspectDescription& d);

// What one witness standing `distance` metres away could make out (`saw`:
// false if they only heard it). `seed` varies who notices what.
SuspectDescription witnessed(const SuspectDescription& truth, float distance, bool saw, int callers, uint32_t seed,
                             float time);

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
    // The heat behind the stars, and how many crimes this manhunt is for.
    float heat() const { return m_heat; }
    int crimes() const { return m_crimes; }
    // Heat needed for each star (1..kMaxStars).
    static float heatFor(int stars);
    // Six stars: the army is called out (Fort Ironclad), on top of every police car there is.
    static constexpr int kMaxStars = 6;
    static constexpr int kArmyStars = 6;
    // Police know roughly where you are right now (an officer saw you a moment ago).
    bool hot(float time) const { return active() && time - m_lastSeen < 6.0f; }
    // Lost sight: searching around the last known position.
    bool searching(float time) const { return active() && !hot(time); }
    float sinceSeen(float time) const { return time - m_lastSeen; }
    glm::vec3 lastKnown() const { return m_lastKnown; }
    float lastCrime() const { return m_lastCrime; }
    // The search clock doesn't start until the police get there to search.
    void holdSearch(float time) { m_searchFrom = time; }
    // How far from the last known position they look (grows while you're gone).
    float searchRadius(float time) const;
    // How good the description is: 1 just seen .. 0 forgotten.
    float confidence(float time) const;
    const SuspectDescription& description() const { return m_description; }
    // Seconds of search left before the heat starts coming down.
    float searchLeft(float time) const;
    // Officers recognise someone: how well this person matches what they're looking for (0..1).
    float match(const SuspectDescription& now, float time) const;
    // The record behind the suspect (law::Record::notoriety, 0..1): every crime's heat
    // counts up to twice as much, and a known offender's manhunt starts a star higher.
    float notoriety = 0.0f;

private:
    void absorb(const SuspectDescription& report, float time);

    int m_stars = 0;
    float m_heat = 0.0f;
    int m_crimes = 0;
    glm::vec3 m_lastKnown{0.0f};
    float m_lastSeen = -1e9f;   // game time an officer (or a caller) last placed the suspect
    float m_lastCrime = -1e9f;
    float m_searchFrom = -1e9f; // the police arrived (or were still on the way) at this time
    float m_coolStep = 0.0f;    // time until the next star goes
    SuspectDescription m_description;
};

// A colour as a word, for descriptions ("red", "dark blue", "silver").
const char* colourName(const glm::vec3& linearColour);
// Which way something is going, as a compass word ("north", "southwest").
const char* compassName(float dx, float dz);

} // namespace sandbox
