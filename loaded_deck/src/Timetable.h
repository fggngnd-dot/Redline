#pragma once
// What's on tonight: the night's events, when they happen and where, with or
// without the player there. The events are data (assets/data/timetable.txt);
// here are the rules that turn them into one particular night.
//
//   * A night is planned once from its seed. Each event draws from its own
//     random stream (seed + its id), so adding one leaves the others alone.
//   * The storm has a say: "stops" ends an event when the mean wind gets that
//     high, "grounded" only keeps the next one from starting, "needs" holds
//     one back until it blows that hard.
//   * One event can follow another ("after") or cut it short ("ends").
//   * The game changes the plan as the night runs: callOff, endNow, bring.
//     Whatever hangs on the changed event moves or falls away with it.
//
// Nothing here draws, plays sounds or knows about the player. Hours are
// Night.h's: 18 = 6 pm, 24 = midnight, 30 = 6 am.
#include "Core.h"

#include <functional>
#include <string>
#include <vector>

namespace deck {

struct Place {
    enum class Where : uint8_t { Street, Expressway, Water, Ship };
    std::string id;
    Where where = Where::Street;
    glm::vec2 at{0.0f};      // city metres (+x east, +z south); Ship: the ship's frame
    std::string name;
    bool room = false;       // indoors, in a room of its own (see docs/TIMETABLE.md)
};

struct Span { float lo = 0.0f, hi = 0.0f; };
struct Effect {
    std::string key, value;  // "power_out ginza": the game decides what it looks like
};

struct Event {
    std::string id, title;
    std::vector<int> route;  // places in order; one = it stays put
    Span start{18.0f, 18.0f}, lasts{0.25f, 0.25f};
    float chance = 1.0f;
    float every = 0.0f, until = 30.0f; // hours between repeats (0 = once), last start
    int after = -1;          // hangs on this event...
    bool afterEnd = true;    // ...from its end (or its start)
    Span gap;                // ...this much later; replaces start
    int ends = -1;           // starting cuts that one short
    Span stops{1e9f, 1e9f};  // m/s: over when the wind reaches this...
    bool finishes = false;   // ...or no more start, but one under way runs its length
    float needs = 0.0f;      // m/s: waits for this much wind, within the start window
    int crowd = 0;           // people it brings
    float heard = 0.0f;      // metres it carries
    float lead = 0.0f;       // hours beforehand that people know
    std::vector<std::string> tellers; // who knows
    float aftermath = 0.0f;  // hours its traces stay
    std::vector<Effect> effects;      // while it is on
    struct Outcome { float weight; std::string id; };
    std::vector<Outcome> outcomes;    // how it comes out if the player keeps away
};

class Timetable {
public:
    bool load(const std::string& file);
    // False with the line and the reason in error().
    bool parse(const std::string& text);
    const std::string& error() const { return m_error; }
    const std::vector<Place>& places() const { return m_places; }
    const std::vector<Event>& events() const { return m_events; } // an event only ever hangs on earlier ones
    int place(const std::string& id) const; // -1 = none
    int event(const std::string& id) const;

private:
    std::vector<Place> m_places;
    std::vector<Event> m_events;
    std::string m_error;
};

// Mean wind (m/s) by the hour. The default is Night.h's typhoon.
using Storm = std::function<float(float hour)>;
Storm typhoon();

// Keep the Timetable alive as long as this.
class Tonight {
public:
    enum class Stage : uint8_t { Unknown, Known, On, Over, Cleared, Off };
    struct Entry {
        int event = 0, turn = 0;       // turn: which repeat
        float start = 0.0f, end = 0.0f;
        int outcome = -1;              // into Event::outcomes
        Stage stage = Stage::Unknown;
    };
    struct Change {
        float hour = 0.0f;
        int entry = 0;
        Stage to = Stage::Known;       // Off: word is it won't happen after all
    };

    Tonight(const Timetable& table, uint64_t seed, const Storm& storm = typhoon());

    // Runs the clock on; everything that came about since, in order. A jump
    // (the launch trip, a sleep) gives all of it. Never runs backwards.
    std::vector<Change> advance(float hour);
    float hour() const { return m_hour; }
    uint64_t seed() const { return m_seed; }

    const Timetable& table() const { return *m_table; }
    const Event& eventOf(const Entry& e) const { return m_table->events()[size_t(e.event)]; }
    const std::vector<Entry>& entries() const { return m_entries; } // indices stay put all night
    int find(const std::string& id, int turn = 0) const;  // entry index; -1 = not tonight
    int last(const std::string& id) const;                // the last turn (the last launch); -1 = none
    bool on(const std::string& id) const;

    // Entries on now, everywhere or within reach of a spot. Shore and ship keep apart.
    std::vector<int> onNow() const;
    std::vector<int> onNear(glm::vec2 at, float reach, bool ship = false) const;
    // What this sort of person could tell you now: known or on, soonest first. "" = anyone.
    std::vector<int> talk(const std::string& teller) const;
    std::vector<Effect> effects() const;
    // Where it is: moves along the route from start to end, straight between places.
    glm::vec2 where(int entry, float hour) const;
    Place::Where kindOf(int entry) const;

    // The player's doing. Each is false if it is too late for that.
    bool callOff(int entry);                   // before it starts
    bool endNow(int entry);                    // while it is on
    bool bring(int entry, float hour);         // before it starts: moves it (not into the past)
    bool settle(int entry, const std::string& outcome); // until it is over

    std::string save() const;
    bool restore(const std::string& text);     // onto a Tonight of the same seed; false changes nothing

private:
    void shiftFollowers(int entry, bool fromEnd, float by);
    void dropFollowers(int entry);
    const Timetable* m_table;
    uint64_t m_seed;
    float m_hour;
    std::vector<Entry> m_entries;
    std::vector<Change> m_pending; // called off since the last advance
};

std::string clockText(float hour); // "12:30 am"

} // namespace deck
