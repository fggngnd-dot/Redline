#pragma once
// Brandt Bail Bonds: the bounty board (milestone J3, plan doc "Redline gig
// jobs and side activities plan").
//
// How the real job works (and what the game keeps of it): a bondsman posts
// bail for a defendant for a fee; when the defendant skips court the bond is
// forfeited unless the "skip" is brought back before the deadline, so the
// bondsman pays a recovery agent 10-20% of the bond. The agent works from a
// skip file: a photo, the charge, the bond, last known addresses, the car,
// habits and people who might talk. Kaskaw kept cash bail (real Illinois
// ended it on 18 September 2023), which Augie Brandt has opinions about.
//
// Each file is one pre-rolled run of the bail_skip mission (story::RolledRun):
// the places, the name, the face and the flags the mission reads
// (skip.where, skip.nerve, skip.danger, skip.fee, skip.dead_fee, skip.friends).
// Walking into Brandt's office opens the board (MissionSystem::openBoard);
// picking a file starts exactly that run.

#include "story/Missions.h"

#include <redline/Overlay.h>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <cstdint>
#include <random>
#include <string>
#include <vector>

namespace redline {
class Renderer;
}

namespace sandbox {
class Simulation;
}

namespace sandbox::gigs {

// What they skipped on. Bonds are in the range Cook County judges set for
// each charge before 2023 (a rough guide, the game's own spin on it).
struct Charge {
    const char* name;
    int bondLow, bondHigh; // dollars
    int danger;            // 1 a nuisance .. 3 armed and dangerous (pays double, may have friends)
    const char* note;      // Augie's line on it
};
const std::vector<Charge>& charges();

struct SkipFile {
    int id = 0;
    story::RolledRun run; // the bail_skip mission, rolled: places, names, face, flags
    std::string name;
    int age = 30;
    int look = 0;        // pedestrian look (the photo)
    bool female = false;
    int charge = 0;      // charges()
    int bond = 0;        // dollars
    int fee = 0;         // what Brandt pays for the skip alive (10-20% of the bond; double if dangerous)
    int deadFee = 0;     // ... and for a body (a fifth of that)
    int danger = 1;      // 1..3
    int nerve = 1;       // 1 gives up, 2 runs, 3 fights (the file says what the bondsman thinks)
    int where = 1;       // where they really are: 1 home, 2 work, 3 the hangout
    int friends = 0;     // armed friends with them (dangerous skips)
    std::string home, work, hangout; // the last known places (map names)
    std::string car;     // "a grey Vantage sedan, plate KSW 4471"
    std::string habit;   // a line from the file: "Drinks at {hangout} most nights"
    std::string looks;   // a written description of the photo
    int postedDay = 0;   // game day it went up
    int deadline = 0;    // game day the bond is forfeited (the file comes down)
};

class BountyBoard {
public:
    static constexpr int kFiles = 4;

    // Keeps the board full: drops files past their deadline and posts new
    // ones (rolled where Teo is now). Call when the board is opened.
    void refresh(story::MissionSystem& missions, Simulation& sim, int day);
    // Rolls one file (false if the mission isn't loaded or no places fit).
    bool roll(story::MissionSystem& missions, Simulation& sim, int day, SkipFile& out);
    const std::vector<SkipFile>& files() const { return m_files; }
    // Takes a file off the board for a run.
    bool take(int index, SkipFile& out);
    void seed(uint32_t s) { m_rng.seed(s); }

private:
    std::vector<SkipFile> m_files;
    std::mt19937 m_rng{0x5b1u};
    int m_nextId = 1;
};

// The board on screen: a corkboard of files on the left, the open file
// (mugshot, details) on the right. Arrows/D-pad pick, Enter/A takes the job,
// Backspace/Esc/B walks away.
class BountyView {
public:
    struct Input {
        bool up = false, down = false, take = false, back = false;
    };
    enum class Result { None, Take, Close };

    void load(); // fonts
    void open() { m_open = true; m_pick = 0; m_age = 0.0f; }
    void close() { m_open = false; }
    bool isOpen() const { return m_open; }
    int pick() const { return m_pick; }
    Result handle(const Input& in, const BountyBoard& board);
    void draw(redline::Renderer& renderer, glm::ivec2 size, float uiScale, const BountyBoard& board, int cash, int standing,
              float dt);

private:
    redline::OverlayCanvas m_canvas;
    bool m_ready = false, m_open = false;
    int m_pick = 0;
    float m_age = 0.0f;
};

// A colour's everyday name ("maroon", "dark blue"; sRGB 0..1).
std::string colourWord(glm::vec3 srgb);
// Words for a look's photo ("short dark hair, a green jacket over a white tee, jeans").
std::string describeLook(int look);

} // namespace sandbox::gigs
