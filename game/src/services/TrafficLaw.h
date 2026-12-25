#pragma once
// Kaskaw's traffic law: what a patrol officer can pull you over for, what
// it costs, and the record that remembers what you've done.
//
// Modelled on Illinois (Kaskaw's real-world twin): speeding is a petty
// offence up to 25 mph over ($120 / $140) and a misdemeanour above it,
// red lights are $120, reckless driving and fleeing an officer are
// misdemeanours, and a driver who gets away from a stop is identified and
// picked up later (a warrant on the plate). Pure rules and bookkeeping: no
// simulation, no drawing. TrafficStops.cpp (EmergencyServices) runs the
// stops; Simulation reads the player's driving with DrivingWatch.
//
// Research and the numbers behind this: the "Police traffic stops and wanted
// ramp-up: research and design" doc (vvslov's project).

#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <iosfwd>
#include <string>
#include <unordered_map>
#include <vector>

namespace sandbox {

class World;

namespace law {

enum class Offence : uint8_t {
    // Moving violations: a ticket.
    Speeding,
    RedLight,
    WrongSide,    // driving on the wrong side of the road
    Sidewalk,     // driving on the sidewalk / through a park or a lot
    HitCar,       // a collision with another car (traffic or parked)
    Reckless,     // several of the above at once, or 35+ mph over
    // Equipment: a warning first.
    NoHeadlights, // at night
    Unsafe,       // a smashed-up car
    // Found at the stop: an arrest.
    StolenCar,
    Warrant,
    DUI,          // drink, Rush or Haze in the blood
    Drugs,        // Rush, Haze or Vial No. 9 in the pockets
    Weapon,       // a gun out at a traffic stop
    // Against the officer.
    FailToYield,  // floored it, or drove off from the stop
    RamPolice,    // hit the patrol car: assault on an officer
    // Moving violation added with Teo's phone (kept last so saved records keep their numbers).
    PhoneDriving, // a handheld phone at the wheel
    Count
};
constexpr int kOffences = int(Offence::Count);

struct OffenceInfo {
    const char* name;      // for the ticket: "Speeding"
    const char* radio;     // for the dispatcher: "a speeder"
    int fine;              // dollars (speeding: see fineFor)
    bool arrest;           // found at a stop: you're going in
    bool equipment;        // a fix-it ticket: warned first
    int stars;             // when it's not just a ticket (fleeing, ramming): stars at once
};
const OffenceInfo& info(Offence o);
// The fine for one offence; `mphOver` for speeding (Illinois brackets: 1-20 over
// $120, 21-25 $140, 26-34 $500, 35+ $1,000).
int fineFor(Offence o, int mphOver = 0);
// Moving violations are what a patrol officer lights you up for.
bool moving(Offence o);

// One offence a police officer saw.
struct Seen {
    Offence what = Offence::Speeding;
    float time = 0.0f;
    glm::vec3 where{0.0f};
    int mphOver = 0;       // speeding: how far over the limit
    int limitMph = 0;      // ... on a road with this limit
};

// ---- Reading the player's driving -------------------------------------------------

// What the car is doing this step (filled in by the simulation).
struct DrivingSample {
    glm::vec3 position{0.0f};
    glm::vec3 velocity{0.0f};
    glm::vec3 forward{0.0f, 0.0f, 1.0f};
    float time = 0.0f;
    float dt = 1.0f / 60.0f;
    bool night = false;      // dark enough for headlights
    bool headlights = true;
    float damage = 0.0f;     // 0 new .. 1 wrecked
    int carHits = 0;         // crashes into other cars this step (above a nudge)
    bool onPhone = false;    // the phone in his hand (phone/Phone.h), not on a hands-free call
};

// One offence as it happens (before anyone has seen it).
struct Happened {
    Offence what;
    int mphOver = 0;
    int limitMph = 0;
};

// Where a point is on the street grid.
struct RoadSpot {
    enum class Kind { Road, Junction, Block } kind = Kind::Block;
    int lx = 0, lz = 0;      // junction / grid line
    int bx = 0, bz = 0;      // block (or the segment's block index)
    bool alongX = false;     // a road strip that runs along X
    uint8_t road = 0;        // RoadKind of the strip / junction
    glm::vec2 centre{0.0f};  // the road's centre line point nearest (strips) / junction centre
};
RoadSpot roadSpot(const World& w, glm::vec2 p);
// The speed limit where you are (m/s): city streets 12.5 (28 mph), bridges
// 13.5, country roads 21 (47 mph). 0 off the road.
float limitAt(const World& w, glm::vec2 p);

// Watches the player's driving step by step and says when they break the law.
// Speeding counts once they're over the limit by more than the usual 10 mph
// cushion; a red light when they cross a live signal's stop line on red; the
// wrong side or the sidewalk after a second and a half of it.
class DrivingWatch {
public:
    std::vector<Happened> step(const World& w, const DrivingSample& s);
    void reset() { *this = DrivingWatch{}; }
    // How far over the limit right now (mph; negative under it), for the HUD and the radar.
    int mphOver() const { return m_mphOver; }
    int limitMph() const { return m_limitMph; }

    float cushionMph = 10.0f;

private:
    RoadSpot m_last;
    bool m_haveLast = false;
    float m_lastLimit = 12.5f;
    float m_wrongFor = 0.0f, m_sidewalkFor = 0.0f, m_speedingFor = 0.0f, m_phoneFor = 0.0f, m_nextPhone = 0.0f;
    float m_nextSpeeding = 0.0f, m_nextWrong = 0.0f, m_nextSidewalk = 0.0f, m_nextLights = 0.0f, m_nextUnsafe = 0.0f;
    std::vector<float> m_recent; // times of recent moving offences (for reckless driving)
    int m_mphOver = -99, m_limitMph = 0;
};

// ---- The record ------------------------------------------------------------------

// What the police have on Teo: recent crimes (how bad, when), tickets he
// hasn't paid, warrants, and cars reported stolen or wanted. It outlives any
// one chase (a game day's half-life), so repeat offenders ramp faster.
class Record {
public:
    static constexpr float kGameDay = 24.0f * 120.0f; // 120 s per game hour (body/Body.h)

    // A crime worth stars (1-5), or a ticket (0), at `time`.
    void crime(int stars, float time);
    // How much the record weighs on new crimes: 0 clean .. 1 (heat x2).
    float notoriety(float time) const;
    // Serious crimes (2+ stars) on file, faded by age (for the radio: "known to us").
    float priors(float time) const;
    // Tickets written inside the last game day.
    int recentTickets(float time) const;

    // A ticket written: `fine` added to what's owed (paid() takes it off).
    void ticket(int fine, float time);
    void paid(int dollars);
    int owed() const { return m_owed; }
    int unpaidTickets() const { return m_unpaid; }

    // Warrants: for fleeing a stop and getting away, or unpaid fines.
    bool warrant() const { return !m_warrant.empty() || m_owed > 1500 || m_unpaid >= 3; }
    std::string warrantFor() const; // "failure to yield", "unpaid fines"
    void addWarrant(const std::string& why);

    // Cars: reported stolen (from `from`, e.g. once the owner notices it's
    // gone), or seen fleeing (a plate on the hot sheet).
    void reportStolen(uint32_t carId, float from);
    bool stolen(uint32_t carId, float time) const;
    void wantCar(uint32_t carId) { m_wantedCars[carId] = true; }
    bool carWanted(uint32_t carId) const { return m_wantedCars.count(carId) != 0; }
    // Stops he drove off from.
    int fledStops() const { return m_fled; }
    void fled(float time);

    // Arrested and booked: warrants served, fines folded into the bail.
    // Returns the bail (dollars) on top of what was owed; `base` is what a judge
    // asks before any charges.
    int booked(int charges, int base = 500);
    void clear() { *this = Record{}; }

    // Save lines ("record ...") and reading one back (false: not ours).
    void save(std::ostream& out) const;
    bool loadLine(const std::string& line);

private:
    struct Entry {
        int stars;
        float time;
    };
    std::vector<Entry> m_crimes;
    std::vector<float> m_tickets;
    int m_owed = 0, m_unpaid = 0, m_fled = 0;
    std::string m_warrant;
    std::unordered_map<uint32_t, float> m_stolen;  // car id -> when it's reported
    std::unordered_map<uint32_t, bool> m_wantedCars;
};

// What happens at the window, given what the officer found.
struct Verdict {
    enum class Kind { Warning, Ticket, Arrest } kind = Kind::Warning;
    int fine = 0;                  // a ticket's total
    std::vector<std::string> lines; // the ticket / charges, one per offence: "Speeding, 23 mph over a 28 limit ... $140"
    std::string reason;            // an arrest's main charge
};
// `seen`: what the officer stopped you for; `found`: what they found at the
// window (stolen car, warrant, DUI, drugs, weapon).
Verdict decide(const std::vector<Seen>& seen, const std::vector<Offence>& found, const Record& record, float time);

} // namespace law
} // namespace sandbox
