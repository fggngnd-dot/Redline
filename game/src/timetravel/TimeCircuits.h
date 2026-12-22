#pragma once
// The time machine's rules, with no drawing, sound or physics in them, so the
// headless checks can run them (tests/TimeTravelChecks.cpp):
//
//   * a date is typed on the dash keypad: MMDDYYYY, then HHMM if you like;
//   * the car jumps when it is primed and holds 100 mph long enough for the coils to charge,
//     with fuel for the jump aboard. Setting a date
//     primes it; after a jump the way back is set but not primed;
//   * what it burns depends on the year it is LEAVING: trash before the
//     nuclear age, nuclear cores from then on. Land in the past with an empty
//     hopper and you are looking through bins.
//
// The nuclear age starts the day Kaskaw Point opens. Its real model is
// Dresden 1 near Chicago, the first privately financed nuclear power plant
// in the United States (1960).

#include <array>
#include <cstdint>
#include <string>

namespace sandbox::timetravel {

constexpr float kMetresPerSecondPerMph = 0.44704f;
constexpr float kJumpMph = 100.0f;
constexpr float kChargeSeconds = 1.6f; // held at speed before it goes
constexpr int kNuclearAge = 1960;
constexpr int kFirstYear = 1900, kLastYear = 2099; // what the world can stand in for so far

struct Date {
    int year = 2026, month = 1, day = 1, hour = 8, minute = 0;
    bool valid() const;                 // a real calendar date the car can go to
    void addDays(int n);
    float dayOfYear() const;            // 0 = 1 January, as weather/Seasons.h counts it
    std::string text() const;           // "NOV 05 1955 06:15"
    bool operator==(const Date&) const = default;
};
int daysInMonth(int year, int month);
Date dateFromDayOfYear(int year, float dayOfYear, float hour);

// Which version of the city a year gets: the year of the last opening
// (shytown::landmarkYear) or building rule before it, 0 for today's. For
// WorldSettings::year. Two years with the same one look the same, so going
// from one to the other changes the date and nothing else.
int worldEpoch(int year);

enum class Fuel : uint8_t { Trash, Core };
Fuel fuelFor(int year);

class FuelBay {
public:
    static constexpr float kHopperKg = 80.0f;
    static constexpr float kJumpKg = 40.0f;  // trash one jump burns
    static constexpr int kJumpsPerCore = 3;  // and what a core is good for
    static constexpr int kMaxCoreJumps = 6;  // the one in the reactor and a spare

    float trashKg() const { return m_trashKg; }
    int coreJumps() const { return m_coreJumps; }
    float loadTrash(float kg);               // returns what went in (the hopper only holds so much)
    bool loadCore();                         // false: no room for another
    int jumpsLeft(int year) const;
    bool burn(int year);                     // one jump's worth; false (and nothing burnt) if there isn't enough
    void set(float trashKg, int coreJumps);  // a saved game

private:
    float m_trashKg = 0.0f;
    int m_coreJumps = kJumpsPerCore;
};

enum class Entry : uint8_t { None, Typing, Set, Bad };
enum class Phase : uint8_t {
    Idle,     // no date set
    Safe,     // a date set, but not primed: it goes as fast as you like
    Primed,   // waiting for speed
    NoFuel,   // primed, nothing to burn
    Charging, // at speed, the coils filling
};

class TimeCircuits {
public:
    Date present, destination, departed;
    bool hasDestination = false, hasDeparted = false;
    bool primed = false;
    FuelBay fuel;

    // The keypad.
    void digit(int d);
    void backspace();
    void clearTyped() { m_typed.clear(); }
    const std::string& typed() const { return m_typed; }
    Entry enter();                 // reads what was typed: Set, Bad, or None. Nothing typed: primes the date that's there, or takes it off
    bool setDestination(const Date& d);

    // The game clock moved on: hours since the game started (body::Body::clock).
    // The first call only takes a mark.
    void followClock(double hours);

    // One frame. `mps` along the car's nose, `inCar` at the wheel of the time
    // car. True on the frame it jumps: move the world, then call arrive().
    bool update(float dt, float mps, bool inCar);
    Phase phase() const { return m_phase; }
    float charge() const { return m_charge; } // 0..1
    void setCharge(float c) { m_charge = c; }  // screenshots, tests
    // Burns the fuel and swaps the dates. False if it can't go.
    bool arrive();

private:
    std::string m_typed;
    double m_clock = -1.0;
    float m_charge = 0.0f;
    bool m_mustSlow = false; // just jumped: has to drop below speed before it can go again
    Phase m_phase = Phase::Idle;
};

} // namespace sandbox::timetravel
