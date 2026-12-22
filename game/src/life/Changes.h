#pragma once
// Living city L12: lives that move on. The census (life/Census.h) is the city as it was the
// day the game began, worked out the same every run. Over the game's weeks people's lives
// change, and this layers those changes on top:
//   * The city's own turnover, the same every run for a given date (so nothing to save):
//     every fortnight a few people move house to another block nearby, start a new job
//     or lose one, have a baby (it goes in the neighbourhood news) or retire.
//   * What Teo did, which is saved: the people he killed stay dead, with a funeral at
//     the nearest church some days later; people too frightened to stay (victims, the
//     families of the dead) leave town; a clerk robbed at the till quits the job.
// Census::resident() applies all of it, so everything that asks who someone is (the
// spawner, routines, memory, revenge) sees the changed life.
#include <glm/vec2.hpp>

#include <cstdint>
#include <iosfwd>
#include <string>
#include <unordered_map>
#include <vector>

namespace sandbox::life {

class Census;
struct Resident;
using ResidentId = uint32_t;

enum class LifeEventKind : uint8_t { Moved, NewJob, LostJob, Retired, Baby, Died, Funeral, LeftTown, QuitJob, Count };
const char* lifeEventName(LifeEventKind k);

// One change in someone's life (for the neighbourhood news, the dev menu and the phone).
struct LifeEvent {
    LifeEventKind kind = LifeEventKind::Moved;
    ResidentId who = 0;
    double when = 0.0;    // game hours
    int bx = -1, bz = -1; // where it touches (their new block, the church...)
};

class LifeChanges {
public:
    // A fortnight of game time: how often the city's own turnover moves on.
    static constexpr double kEpochHours = 24.0 * 14.0;
    // Game hours from a death to the funeral (5 to 8 days, a weekday morning).
    static constexpr double kFuneralAfterMin = 24.0 * 5.0;

    void setClock(double hours) { m_clock = hours; }
    double clock() const { return m_clock; }

    // Applies everything that has changed for r by now (called by Census::resident).
    void apply(const Census& census, Resident& r) const;

    // What Teo did.
    void died(ResidentId id, double when);
    // Leave town on `when` (a while after: packing up, a sister's in another state).
    void leaveTown(ResidentId id, double when);
    void quitJob(ResidentId id, double when);
    bool dead(ResidentId id) const;
    bool leftTown(ResidentId id, double now) const;
    bool gone(ResidentId id, double now) const { return dead(id) || leftTown(id, now); }
    int deaths() const;
    int leavers(double now) const;

    // Funerals: the one due at `hour` on game day `day` (10:00 to 12:30 at the church), or null.
    struct Funeral {
        ResidentId who = 0;
        double day = 0.0;      // the game day (hours at midnight)
        int churchBx = -1, churchBz = -1;
        glm::vec2 door{0.0f};
        bool held = false;
    };
    Funeral* funeralAt(double now);
    const Funeral* funeralFor(ResidentId id) const;
    std::vector<Funeral>& funerals() { return m_funerals; }

    // The city's turnover round block (bx0, bz0): who moved, got a job, had a baby... in the
    // fortnight `epoch` (deterministic).
    std::vector<LifeEvent> turnover(const Census& census, int epoch, int bx0, int bz0, int radius) const;
    // Everything that happened between `from` and `to` round block (bx, bz) (turnover and
    // Teo's doings), newest first: the neighbourhood news.
    std::vector<LifeEvent> news(const Census& census, double from, double to, int bx, int bz, int radius) const;

    void save(std::ostream& f) const;
    bool loadLine(const std::string& line);
    void clear();

private:
    struct Record {
        double died = -1.0;  // game hours (<0: alive)
        double leaves = -1.0;
        double quit = -1.0;
    };
    std::unordered_map<ResidentId, Record> m_records;
    std::vector<Funeral> m_funerals;
    double m_clock = 0.0;
    void scheduleFuneral(const Census* census, ResidentId id, double when);
    friend class LifeSystem;
    const Census* m_census = nullptr; // (for funerals: the nearest church)
};

// The city's own turnover for one person in one fortnight (none, or what happened).
// Exposed for tests.
bool turnoverOf(const Census& census, ResidentId id, int epoch, LifeEventKind& kind, int& bx, int& bz);
// The same, given who they were when the game began (saves looking them up).
bool turnoverOf(const Census& census, ResidentId id, const Resident* base, int epoch, LifeEventKind& kind, int& bx, int& bz);

} // namespace sandbox::life
