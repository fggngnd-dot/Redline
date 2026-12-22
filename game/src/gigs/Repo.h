#pragma once
// Hook & Crook Recovery: repo orders (milestone J4, plan doc "Redline gig
// jobs and side activities plan").
//
// How the real job works (and what the game keeps of it): a lender assigns
// a defaulted car loan to a recovery agency with the borrower's home and
// work addresses; agents are paid per car (about $150-$400), more for a
// hard one. They go at night when they can, because the rule that binds
// them is "breach of the peace": if the owner comes out and objects, the
// agent has to stop and leave (or break the law carrying on). Personal
// property in the car is logged and given back; the car goes to the yard.
//
// Each order is a rolled run of the `repo` mission (story::RolledRun) with
// the car's model and paint, the lender, what's owed and where the car
// sleeps. Walking into the yard's office opens the clipboard of orders
// (MissionSystem::openBoard); picking one starts that run.

#include "story/Missions.h"

#include <redline/Overlay.h>

#include <glm/vec2.hpp>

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

struct RepoOrder {
    int id = 0;
    story::RolledRun run; // the repo mission, rolled: places, the owner, flags
    std::string owner;
    std::string lender;
    int model = 0;        // carCatalogue() index (a civilian car)
    uint32_t paint = 0;
    std::string car;      // "a white Hoshida Camrly"
    int monthsBehind = 3;
    int owed = 0;         // past due, dollars
    int pay = 0;          // what Hook & Crook pays Teo for it
    int temper = 1;       // 1 lets it go .. 3 comes out swinging
    int where = 1;        // where the car is: 1 at home, 2 at work
    std::string home, work;
    std::string items;    // what's inside (logged and returned)
    std::string note;     // the dispatcher's line on it
};

class RepoBoard {
public:
    static constexpr int kOrders = 4;
    void refresh(story::MissionSystem& missions, Simulation& sim);
    bool roll(story::MissionSystem& missions, Simulation& sim, RepoOrder& out);
    const std::vector<RepoOrder>& orders() const { return m_orders; }
    bool take(int index, RepoOrder& out);
    void seed(uint32_t s) { m_rng.seed(s); }

private:
    std::vector<RepoOrder> m_orders;
    std::mt19937 m_rng{0x7e90u};
    int m_nextId = 1;
};

// The orders on a clipboard at the yard: arrows pick, Enter takes, Backspace leaves.
class RepoView {
public:
    struct Input {
        bool up = false, down = false, take = false, back = false;
    };
    enum class Result { None, Take, Close };
    void load();
    void open() { m_open = true; m_pick = 0; m_age = 0.0f; }
    bool isOpen() const { return m_open; }
    int pick() const { return m_pick; }
    Result handle(const Input& in, const RepoBoard& board);
    void draw(redline::Renderer& renderer, glm::ivec2 size, float uiScale, const RepoBoard& board, int repos, float dt);

private:
    redline::OverlayCanvas m_canvas;
    bool m_ready = false, m_open = false;
    int m_pick = 0;
    float m_age = 0.0f;
};

} // namespace sandbox::gigs
