#pragma once
// The gig apps wired into the game: the board (GigBoard.h) fed from the
// simulation every frame, offers rolled from the mission files, runs started
// and settled through the mission system, the driving scored (GigRide.h),
// and the apps' screens and HUD card (GigApps.h).
//
// main.cpp owns one, hooks it to the missions, the wallet and the phone, and
// calls frame() once a frame.

#include "gigs/GigApps.h"
#include "gigs/GigBoard.h"
#include "gigs/GigRide.h"

#include <functional>
#include <random>
#include <string>

namespace sandbox {
class Simulation;
}
namespace sandbox::story {
class MissionSystem;
class StoryState;
struct Mission;
} // namespace sandbox::story

namespace sandbox::gigs {

class GigSession {
public:
    GigBoard board;
    GigRide ride;
    GigApps apps;
    GigHud hud;

    // The game's hooks: pays Teo, shows a phone banner.
    std::function<void(int)> pay;
    std::function<void(const std::string&, const std::string&)> notify;

    // (Again whenever the mission system is made anew.) Sets missions.finished.
    void hook(story::MissionSystem& missions, story::StoryState& story, Simulation& sim);

    // `free`: Teo can take an offer now (playing, no menu or cutscene).
    void frame(Simulation& sim, story::MissionSystem& missions, story::StoryState& story, bool free, float dt);

    // The app's keys (from the phone). True: Back leaves the app.
    bool handleApp(App app, const AppKeys& keys, Simulation& sim, story::MissionSystem& missions, story::StoryState& story);

    GigContext context() const { return m_ctx; }
    const LiveRun& live() const { return m_live; }

    // Dev menu and test flags.
    void goOnline(App app) { board.setOnline(app, true, m_ctx); }
    bool acceptOffer(Simulation& sim, story::MissionSystem& missions, story::StoryState& story);

private:
    void started(const story::Mission& m, story::MissionSystem& missions);
    void finished(const story::Mission& m, bool passed, story::StoryState& story);
    GigContext m_ctx;
    LiveRun m_live;
    float m_lastTimer = -1.0f, m_timerTotal = 1.0f;
    std::mt19937 m_rng{0x6f66u};
    std::string m_runMission; // the gig mission the board knows is running
    uint32_t m_rideCar = 0;   // the car GigRide is measuring
};

} // namespace sandbox::gigs
