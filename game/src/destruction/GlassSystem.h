#pragma once
// Windows that blasts break, on every building in the city (not only the
// breakable houses): each lot's panes come from the same code that draws
// them (WorldMeshes::windowPanes), so a broken pane sits exactly over the
// window it replaces.
//
// The model is the overpressure one in Blast.h: annealed window glass fails
// at roughly 2-7 kPa (big panes sooner), a face looking at the blast takes
// the reflected pressure (up to about double), panes facing away are
// shielded by their own building. The shock front moves at about the speed
// of sound, so a car bomb breaks windows a block away a third of a second
// after the ones next to it. The work is spread over frames the same way.
//
// Afterwards the city patches it up: plywood over the holes a few minutes
// later, new glass after about twenty, both only while nobody's watching.
// Saved as "glass bx bz lot seconds runs".

#include "WorldMeshes.h"

#include <glm/vec3.hpp>

#include <cstdint>
#include <deque>
#include <iosfwd>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace sandbox {
class World;
struct Lot;
}

namespace sandbox::destruction {

// Gone: its whole bay was blown out of the building (Facades.h): no plywood,
// no new glass, until the bay itself is rebuilt.
enum class PaneState : uint8_t { Intact = 0, Broken = 1, Boarded = 2, Gone = 3 };

struct LotGlass {
    int bx = 0, bz = 0, lot = 0;
    uint64_t seed = 0;
    float ground = 0.0f;               // the kerb: where falling glass lands
    std::vector<WindowPane> panes;
    std::vector<PaneState> state;      // per pane
    float brokenFor = 0.0f;            // seconds since the last pane went
    uint32_t version = 0;              // bumped whenever a pane changes
    int broken = 0;                    // panes not intact
    glm::vec3 centre{0.0f};
    float lastUsed = 0.0f;             // (cache upkeep)
};

// One lot's windows giving way at once (for the sound and the view).
struct GlassBreak {
    glm::vec3 position{0.0f};          // the middle of the panes that broke
    glm::vec3 from{0.0f};              // the blast
    int panes = 0;
    float area = 0.0f;                 // m² of glass
};

struct PanePrefetch;

class GlassSystem {
public:
    explicit GlassSystem(std::shared_ptr<const World> world);
    ~GlassSystem();

    // A charge (kg TNT) went off at `centre`: windows out to where the
    // pressure drops below what any pane survives start breaking as the
    // shock reaches them. `maxReach` (> 0) stops the front there: wind
    // loading is not a point blast, it is strong all across the path and
    // nothing past it, so storms pass the path width instead.
    void blast(const glm::vec3& centre, float tntKg, float maxReach = 0.0f);
    // Something solid going through the glass right here: a bullet (radius
    // ~0), a bat, a car or a body through a shop window (a metre or two).
    // Breaks every intact pane within `radius` of `point` (and no further than
    // ~0.4 m off its plane), at once. `from` is where it came from (for the
    // shards and the sound). Returns the panes broken.
    int strike(const glm::vec3& point, float radius, const glm::vec3& from);
    // Every pane windowPanes() gives has a painted room behind it (interior
    // mapping), not a real one: broken, it just vanishes and shows nothing.
    // So these panes don't break, from bullets, cars or blasts (vvslov, Sunday
    // night playtest 12-21). Windows with real rooms behind them (hand-built
    // places) are glass of their own and still break. Blown-out bays
    // (setGone, Facades.h) still go: they rebuild the bay as a real hole.
    // On for the destruction checks that test the glass model itself.
    static inline bool fakeRoomsBreak = false;
    // Moves shock fronts on (within a time budget), and patches things up
    // out of sight of `viewer`.
    void step(float dt, const glm::vec3& viewer);
    void clear();
    // A bay blown out (gone) or rebuilt with new glass (!gone). `inside` is any
    // point in the building (finds its block).
    void setGone(uint64_t lotSeed, const glm::vec3& inside, int pane, bool gone);

    const std::map<uint64_t, std::unique_ptr<LotGlass>>& lots() const { return m_lots; }
    std::vector<GlassBreak> takeBreaks();
    int brokenPanes() const;
    bool busy() const { return !m_fronts.empty(); }
    // The game turns this on: a blast's panes are built on a worker ahead of
    // the shock front, so the frame never waits on a tower's mesh. Off (tests,
    // headless runs), they are built in the step, the same every run.
    void buildInBackground(bool on) { m_background = on; }

    void save(std::ostream& f) const;
    bool loadLine(const std::string& line);

    // Seconds until plywood goes up, and until new glass is in.
    static constexpr float kBoardAfter = 180.0f;
    static constexpr float kGlazeAfter = 1200.0f;
    // Patch-ups only happen this far from the player (metres).
    static constexpr float kOutOfSight = 90.0f;

    // The pressure (kPa) one pane fails at: 2-7 kPa by pane, lower for big ones.
    static float strengthOf(const WindowPane& p, uint64_t lotSeed, size_t index);
    // The pressure a pane feels from a charge (reflected on faces toward it, shielded behind).
    static float loadOn(const WindowPane& p, const glm::vec3& centre, float tntKg);

private:
    struct Front {
        glm::vec3 centre{0.0f};
        float tntKg = 0.0f;
        float elapsed = 0.0f;
        struct Target {
            float distance;
            int bx, bz, lot;
            uint64_t seed;
        };
        std::vector<Target> targets; // nearest first
        size_t next = 0;
        // Building a lot's panes means building its whole near-city mesh
        // (~0.5 ms, up to ~9 ms for a tall tower; several times that on a busy
        // machine), so a worker builds them ahead of the front, nearest first,
        // and the step only breaks glass that is ready.
        std::shared_ptr<PanePrefetch> prefetch;
    };
    LotGlass* lotGlass(int bx, int bz, int lot);
    LotGlass* addLot(int bx, int bz, int lot, const Lot& l, std::vector<WindowPane> panes);
    static void cancel(std::deque<Front>& fronts);
    void breakLot(LotGlass& g, const glm::vec3& centre, float tntKg);
    void evict();

    std::shared_ptr<const World> m_world;
    std::map<uint64_t, std::unique_ptr<LotGlass>> m_lots; // by lot seed
    std::deque<Front> m_fronts;
    std::vector<GlassBreak> m_breaks;
    float m_clock = 0.0f;
    bool m_background = false;
};

} // namespace sandbox::destruction
