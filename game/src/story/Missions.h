#pragma once
// Running missions: story missions, side jobs, strangers and oddballs,
// bounties, all from the .mission files (story/MissionScript.h).
//
//   * Free roam: every mission whose conditions hold shows a blip on the map
//     at its start; walk (or pull up) into the marker there to start it.
//   * On a mission: the steps run in order. Objectives at the bottom of the
//     screen, a marker and a GPS route to where you're going, dialogue
//     (voiced, with subtitles), timed choices, the cast getting in and out of
//     the car, the police after you, checkpoints, and the ways it can fail.
//   * Failed: "MISSION FAILED" and why; Enter retries from the last
//     checkpoint, Backspace gives up (the story's flags go back to how they
//     were when it started).
//   * Passed: done.<mission> is set, the reward paid, the game autosaves.
//
// Nothing here draws: story/MissionView.h does, from what this exposes.

#include "story/MissionScript.h"
#include "story/StoryState.h"

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <random>
#include <set>
#include <string>
#include <vector>

namespace sandbox {
class Simulation;
struct Car;
class World;
} // namespace sandbox

namespace sandbox::story {

struct MissionInput {
    int choose = 0;       // a choice's option picked this frame (1, 2, 3...; 0 none)
    bool retry = false;   // failed: retry from the checkpoint (Enter)
    bool giveUp = false;  // failed: back to free roam (Backspace)
    bool skipLine = false; // cut the current line short (Space in a cutscene)
    glm::vec3 look{0.0f};  // where the camera looks (a tail car is spotted by looking at it)
};

// Something on the map and compass for the mission.
struct MissionBlip {
    enum class Kind { Start, Destination, Car, Person };
    Kind kind = Kind::Destination;
    glm::vec2 at{0.0f};
    glm::vec3 at3{0.0f};
    std::string label;
    float radius = 0.0f; // a marker on the ground there (0: none)
    bool route = false;  // the GPS route goes here
    char letter = 0;     // a start blip's letter (the giver's initial)
};

// A line being said right now.
struct SpokenLine {
    std::string who;   // subtitle name
    std::string cast;  // who says it (cast id; the camera cuts to them)
    std::string text;
    int voice = 0;
    bool phone = false;
    float duration = 3.0f;
    uint32_t serial = 0; // new line = new serial
};

struct ChoiceView {
    bool open = false;
    std::string prompt;
    std::vector<std::string> options;
    float timeLeft = 0.0f, timeTotal = 1.0f;
    int defaultOption = 0; // 1.. (0: none)
};

// One run of a mission rolled ahead of time: where its random markers landed,
// the strangers' names and voices. The phone's gig offers show a run before
// Teo takes it (gigs/GigBoard.h), then start exactly that run.
struct RolledRun {
    std::string mission;
    std::vector<Marker> markers; // every marker, resolved
    std::map<std::string, std::string> names;
    std::map<std::string, int> voices;
    std::map<std::string, int> looks; // cast -> pedestrian look (a skip file's photo); absent: random
    std::map<std::string, int> flags; // story flags set when the run starts (skip.fee, skip.where...)
    std::map<std::string, std::string> words; // extra {words} for the text ({charge}, {bond}...)
    const Marker* marker(const std::string& id) const
    {
        for (const Marker& m : markers)
            if (m.id == id)
                return &m;
        return nullptr;
    }
    std::string name(const std::string& castId) const
    {
        const auto it = names.find(castId);
        return it == names.end() ? std::string() : it->second;
    }
};

class MissionSystem {
public:
    explicit MissionSystem(const World& world);
    ~MissionSystem();

    // Reads every .mission in the folder (again: missions in progress are dropped).
    void load(const std::string& folder);
    void loadText(const std::string& text, const std::string& name); // one mission from text (tests)
    const std::vector<Mission>& missions() const { return m_missions; }
    const std::vector<std::string>& errors() const { return m_errors; }
    int find(const std::string& id) const;

    void update(Simulation& sim, StoryState& story, const MissionInput& in, float dt);

    // Starts a mission now (the dev menu, "new story"). False if there's no such mission.
    bool start(Simulation& sim, StoryState& story, const std::string& id);
    // Starts a run rolled ahead of time by preview() (a gig offer Teo took): the
    // same places, names and voices.
    bool start(Simulation& sim, StoryState& story, const RolledRun& run);
    // Rolls a run of a mission without starting it (random places from where Teo
    // is now, names, voices). False if there's no such mission.
    bool preview(Simulation& sim, const std::string& id, RolledRun& out);
    // Dev menu, --mission: puts Teo at a mission's start marker first (if it has one).
    void goToStart(Simulation& sim, const std::string& id) const;
    // Drops the mission in progress (everything it spawned goes, the story's flags go back).
    void abandon(Simulation& sim, StoryState& story);
    // Dev menu, screenshots and tests: plays the step in progress like a very
    // fast player (puts the car where the objective is, gets in, answers the
    // choice with `answer`, calls the police off after a few seconds).
    void autopilot(Simulation& sim, MissionInput& in, int answer);
    // Missions offered right now (their start blips, and the phone's gig jobs).
    std::vector<int> available(const StoryState& story) const;
    // Gig jobs on the phone (missions with an `app`) that can start right now.
    std::vector<int> phoneJobs(const StoryState& story) const;
    // Seeds the dice (random places, names, rolls): tests use a fixed seed.
    void seed(uint32_t s) { m_rng.seed(s); }

    // --- What the game hooks in ---
    std::function<void(int)> setTimeOfDay;  // "time" steps
    std::function<void(int)> giveCash;      // rewards (negative: costs)
    std::function<void()> autosave;         // after a mission is passed
    // True while the voice is still saying the current line (dialogue waits for it).
    std::function<bool()> speaking;
    // A mission ended: passed, or given up / dropped (`passed` false). Gig jobs
    // settle their pay and rating here (gigs/GigBoard.h).
    std::function<void(const Mission&, bool passed)> finished;
    // A mission with a `board` (gigs/Bounty.h): Teo walked up to it. The board shows its runs; a
    // pick calls start(sim, story, run). Without this hook a board mission never starts by itself.
    std::function<void(const Mission&)> openBoard;

    // --- State, for the HUD ---
    bool active() const { return m_mission >= 0; }
    const Mission* current() const { return m_mission >= 0 ? &m_missions[size_t(m_mission)] : nullptr; }
    bool failed() const { return m_failed; }
    const std::string& failReason() const { return m_failReason; }
    const std::string& objective() const { return m_objective; }
    float objectiveAge() const { return m_objectiveAge; }
    const SpokenLine* line() const { return m_lineActive ? &m_line : nullptr; }
    // The camera shot this frame (`shot` steps, or cutscenes covered
    // automatically), or null: the playable camera. camera/CinematicCamera.h.
    const sandbox::cam::ShotFrame* shot() const { return m_haveShot ? &m_shotFrame : nullptr; }
    const ChoiceView& choice() const { return m_choice; }
    const std::vector<MissionBlip>& blips() const { return m_blips; }
    // 0..1 each: the screen going black; the cutscene bars.
    float fade() const { return m_fade; }
    float letterbox() const { return m_letterbox; }
    const std::string& cutsceneTitle() const { return m_cutsceneTitle; }
    float cutsceneAge() const { return m_cutsceneAge; }
    // A big banner ("MISSION PASSED", "MISSION FAILED", the mission's title as it starts).
    const std::string& banner() const { return m_banner; }
    const std::string& bannerSub() const { return m_bannerSub; }
    float bannerAge() const { return m_bannerAge; }
    bool bannerGood() const { return m_bannerGood; }
    // A short status line ("Roz is getting in", "Lose the cops: 2 stars").
    const std::string& hint() const { return m_hint; }
    // A countdown ("Deliver it  1:42"); timerLeft() < 0: none.
    float timerLeft() const { return m_timerOn ? m_timerLeft : -1.0f; }
    float timerTotal() const { return m_timerTotal; } // what the countdown started at
    const std::string& timerLabel() const { return m_timerLabel; }
    // A cast member's name this run (strangers get a new one each time).
    std::string castName(const std::string& id) const;
    // Text with {marker} and {cast} filled in.
    std::string fill(const std::string& text) const;
    // Saving isn't allowed mid-mission (the pause menu's Save says why).
    bool canSave() const { return m_mission < 0; }
    // The car the mission cares about most right now (for "far" fails, the HUD).
    uint32_t carId(const std::string& name) const;
    // Pedestrian id of a cast member standing in the world (0: none / in a car).
    uint32_t actorId(const std::string& name) const;
    bool actorInCar(const std::string& name) const;
    // For tests: which step is running, and the line of the file it's on.
    int step() const { return m_pc; }
    int stepLine() const;
    // Lines said since the last call (for the voice and the log).
    std::vector<SpokenLine> takeLines();
    // Every line a mission can say (to make the voices ahead of time).
    std::vector<SpokenLine> allLines(const std::string& id) const;

    // Where a marker is (resolved against the map; kerb markers moved to the kerb).
    glm::vec2 markerPosition(const Mission& m, const std::string& id) const;
    float markerYaw(const Mission& m, const std::string& id) const;

private:
    struct Actor;
    struct Snapshot;
    // A car following Teo (`tail`): a traffic agent sent after him that hangs back.
    struct Tail {
        uint32_t agent = 0;
        int model = 0;
        uint32_t paint = 0;
        float replan = 0.0f;  // seconds to the next new destination
        float seen = 0.0f;    // seconds Teo has looked straight at it
        bool spotted = false, rammed = false;
    };
    std::map<std::string, Tail> m_tails;
    void stepTails(Simulation& sim, StoryState& story, const MissionInput& in, float dt);
    void dropTails(Simulation& sim);
    struct Failure {
        FailKind kind;
        std::string a, text;
        float x = 0.0f;
    };

    void resolveMarkers(Mission& m);
    void rollRandom(Simulation& sim, Mission& m); // random markers, names and voices for this run
    void rollRandom(Simulation& sim, Mission& m, std::map<std::string, std::string>& names, std::map<std::string, int>& voices);
    const RolledRun* m_pinned = nullptr; // begin(): use this run instead of rolling one
    Car* jobCar(Simulation& sim, const std::string& name); // a mission car, or "any": the car Teo drives
    void begin(Simulation& sim, StoryState& story, int index);
    void run(Simulation& sim, StoryState& story, const MissionInput& in, float dt);
    bool stepOnce(Simulation& sim, StoryState& story, const MissionInput& in, float dt); // true: go on to the next step now
    void stepDialogue(const MissionInput& in, float dt);
    void stepActors(Simulation& sim, float dt);
    bool checkFailures(Simulation& sim);
    void failNow(const std::string& why);
    void passNow(Simulation& sim, StoryState& story);
    void cleanup(Simulation& sim);
    void takeSnapshot(Simulation& sim, const StoryState& story, int pc);
    void restore(Simulation& sim, StoryState& story, const Snapshot& s);
    void say(const std::string& who, const std::string& text, bool phone);
    void setBanner(const std::string& big, const std::string& small, bool good);
    void freeRoam(Simulation& sim, StoryState& story);
    glm::vec3 playerAt(const Simulation& sim) const;
    uint32_t spawnCar(Simulation& sim, int model, uint32_t paint, glm::vec2 at, float yaw);
    void putIn(Simulation& sim, uint32_t carId);

    const World& m_world;
    std::vector<Mission> m_missions;
    std::vector<std::string> m_errors;
    struct PlaceRef {
        std::string name, type;
        int category = 0;
        glm::vec2 at{0.0f};
    };
    std::map<std::string, PlaceRef> m_mapPlaces; // lower-case map place name -> the place
    std::vector<PlaceRef> m_placeList;           // every map place (random markers pick from these)
    std::mt19937 m_rng{0x5eed1e5u};
    std::map<std::string, std::string> m_castNames; // this run's names (random cast)
    std::map<std::string, int> m_castVoices;
    std::map<std::string, int> m_castLooks;          // pinned looks (a skip file's photo)
    std::map<std::string, std::string> m_words;      // a pinned run's extra {words}
    std::vector<std::string> m_pinnedFlags;          // flags the last pinned run set (cleared when the next run starts)
    std::set<std::string> m_borrowed; // "cars" that are really Teo's own (pickup ... any): never removed
    uint32_t m_lastCar = 0;           // the car Teo drove last
    bool m_timerOn = false;
    float m_timerLeft = 0.0f;
    float m_timerTotal = 1.0f;
    std::string m_timerLabel;

    int m_mission = -1;
    int m_pc = 0;
    float m_stepTime = 0.0f; // seconds on this step
    float m_winch = 0.0f;
    int m_plowBase = -1;     // (and a `sell`'s: sold when it started)
    int m_takingsBase = 0;
    float m_autoMoved = -1e9f;
    std::set<uint64_t> m_autoFaces; // the autopilot's plowed faces (or blocks sold on)     // a `plow` under way: Teo's plowed faces when it started    // a `winch` under way: seconds of winching so far
    int m_phase = 0;         // a waiting step's own progress
    bool m_failed = false, m_passed = false;
    float m_endTime = 0.0f;
    std::string m_failReason;
    std::string m_objective, m_hint;
    float m_objectiveAge = 0.0f;
    std::map<std::string, uint32_t> m_cars;
    std::map<std::string, std::unique_ptr<Actor>> m_actors;
    std::vector<Failure> m_failures;
    std::unique_ptr<Snapshot> m_checkpoint, m_startState;
    std::deque<SpokenLine> m_talk;
    SpokenLine m_line;
    bool m_lineActive = false;
    float m_lineTime = 0.0f;
    uint32_t m_lineSerial = 0;
    std::vector<SpokenLine> m_said;
    ChoiceView m_choice;
    std::vector<MissionBlip> m_blips;
    float m_fade = 0.0f, m_fadeTarget = 0.0f;
    float m_letterbox = 0.0f, m_letterboxTarget = 0.0f;
    std::string m_cutsceneTitle;
    float m_cutsceneAge = 0.0f;
    std::string m_banner, m_bannerSub;
    float m_bannerAge = 100.0f;
    bool m_bannerGood = true;
    // Camera shots (camera/Shot.h).
    void endShots();
    void buildShot(const Simulation& sim, float dt);
    sandbox::cam::Subject subjectFor(const Simulation& sim, const std::string& name) const;
    int m_shotStep = -1;          // the `shot` step on screen (-1: none)
    bool m_autoShots = false;     // this cutscene has no `shot` steps (yet): cover it automatically
    bool m_inCutscene = false;
    bool m_playPending = false;   // `shot play`: the next frame hands the camera back
    float m_playBlend = 0.0f;
    uint32_t m_shotSerial = 0, m_scene = 0, m_autoLine = 0;
    int m_autoCount = 0;
    std::string m_autoA, m_autoB; // the automatic shot's people
    sandbox::cam::ShotSpec m_autoSpec;
    float m_shotAge = 0.0f;
    sandbox::cam::ShotFrame m_shotFrame;
    bool m_haveShot = false;
    std::map<int, bool> m_armed; // free roam: a start marker is armed once you've been away from it
    float m_runTime = 0.0f;
};

} // namespace sandbox::story
