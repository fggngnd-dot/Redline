#pragma once
// Workouts (HUD milestone H4), timed from the reference footage: training
// happens by doing, a little at a time, and fades if you stop.
//
//   Cardio: running, swimming (and riding a bike, once there are bikes).
//   Every 20 s of running (30 s of swimming) earns a chunk, +2% (+4%
//   swimming), and a toast says so with a ring for how far the session is.
//   Strength: landing blows in a fight (+1% each) and the gym (a whole
//   session at once).
//
// A session starts with the first chunk and has to reach 10% inside its
// window (1.5 game hours, 3 real minutes): "Workout window closing" when 3/4
// of it is gone, "Workout incomplete - Gains lost" if it runs out. A finished
// session banks its 10% toward the next level (ten sessions a level, up to
// level 10), and at most three count each game day. Leave a stat alone for
// two game days and it drops a level ("You lost a level"), again every two
// days after that.
//
// Pure: Body owns one and steps it; notes come out for the HUD's toasts.

#include <iosfwd>
#include <string>
#include <vector>

namespace sandbox::body {

enum class WorkoutKind { Cardio, Strength };
constexpr int kWorkoutKinds = 2;

// One toast's worth.
struct WorkoutNote {
    WorkoutKind kind = WorkoutKind::Cardio;
    std::string title, line;
    float progress = -1.0f; // the ring, 0..1 (-1: none)
    bool bad = false;       // gains lost, a level lost
};

class Workouts {
public:
    static constexpr float kSessionGoal = 0.10f;   // of a level
    static constexpr float kWindowHours = 1.5f;
    static constexpr float kNeglectHours = 48.0f;
    static constexpr int kMaxLevel = 10;
    static constexpr int kSessionsPerDay = 3;
    static constexpr float kRunChunkSeconds = 20.0f;
    static constexpr float kSwimChunkSeconds = 30.0f;

    struct Doing {
        bool running = false;   // on foot, moving at a jog or faster
        bool swimming = false;  // swimming along
        bool cycling = false;   // pedalling a bike
        int blowsLanded = 0;    // fight hits landed this step
    };

    // `realDt` seconds of doing; `hours` of game time passed with it.
    void step(const Doing& d, float realDt, float hours);
    // Time passing without activity (sleeping, a meeting, rehab).
    void passHours(float hours);
    // An hour at the gym: a whole strength session at once (respects the daily cap).
    void gymSession();

    int level(WorkoutKind k) const { return m_s[int(k)].level; }
    float levelProgress(WorkoutKind k) const { return m_s[int(k)].progress; } // 0..1 toward the next
    bool inSession(WorkoutKind k) const { return m_s[int(k)].session > 0.0f || m_s[int(k)].windowLeft > 0.0f; }
    float sessionProgress(WorkoutKind k) const { return m_s[int(k)].session / kSessionGoal; }
    int sessionsToday(WorkoutKind k) const { return m_s[int(k)].today; }
    float hoursSinceTrained(WorkoutKind k) const { return m_s[int(k)].idle; }

    // Fitness Body should add (finished sessions, level-ups) or take away (levels lost) since the last call.
    float takeFitness();
    std::vector<WorkoutNote> takeNotes();

    // Saving: one "body workout ..." line per kind.
    void save(std::ostream& out) const;
    bool loadLine(const std::string& rest); // the words after "body workout"
    // Dev menu: sets a level outright.
    void setLevel(WorkoutKind k, int level);

private:
    struct Stat {
        int level = 1;
        float progress = 0.0f;   // toward the next level
        float session = 0.0f;    // banked this session, 0..kSessionGoal
        float windowLeft = 0.0f; // game hours left to finish it
        bool warned = false;     // "window closing" said
        float chunk = 0.0f;      // seconds of doing toward the next chunk
        float idle = 0.0f;       // game hours since a finished session (or a level lost)
        int today = 0;           // sessions finished this game day
        float dayClock = 0.0f;   // game hours into the current day's count
        bool cappedSaid = false;
    };
    void gain(WorkoutKind k, float amount);
    void finish(WorkoutKind k);
    void hours(WorkoutKind k, float h);
    static const char* name(WorkoutKind k) { return k == WorkoutKind::Cardio ? "Cardio Workout" : "Strength Workout"; }

    Stat m_s[kWorkoutKinds];
    float m_fitness = 0.0f;
    std::vector<WorkoutNote> m_notes;
};

// The body's needs as toasts: what a status change says (Hungry: "Health
// recovery is affected until fed."). `before` / `now`: Body::statuses() names.
struct NeedNote {
    std::string title, line;
    int icon = 0; // 0 food, 1 sleep
};
std::vector<NeedNote> needNotes(const std::vector<std::string>& before, const std::vector<std::string>& now);

} // namespace sandbox::body
