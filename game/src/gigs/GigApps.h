#pragma once
// The three gig apps on Teo's phone (DoorDosh, Amazoom Flex, Lyfted), and the
// offer card that pops up on the HUD when one pings with the phone away.
//
// In an app (arrows + Enter + Backspace, or the pad's d-pad, A and B):
//   * the dashboard: online / offline, today's earnings, rating, acceptance
//     and completion, the streak, the daily challenge, peak pay or surge;
//   * an offer: the pay, the distance, pickup and drop-off, a 12 s countdown
//     ring; Accept or Decline;
//   * a run in progress: what to do next, the countdown, how the food or the
//     rider is holding up (smoothness), Cancel;
//   * Earnings (the last runs, newest first) and Ratings (the stars, what
//     lowers them, what a rating under 4.0 means).
//
// The phone (phone/Phone.h) owns the screen and the input; it calls these.

#include "gigs/GigBoard.h"

#include <redline/Overlay.h>

#include <glm/vec2.hpp>

#include <string>

namespace redline {
class Renderer;
}

namespace sandbox::gigs {

// The keys, as the phone reads them this frame.
struct AppKeys {
    bool up = false, down = false, left = false, right = false;
    bool select = false, back = false;
};

// What the app asks of the game this frame.
struct AppActions {
    bool startRun = false;    // the offer was accepted: start board.active()->run
    bool cancelRun = false;   // Teo cancelled the run in progress: drop the mission
};

// The run in progress, as the mission system shows it.
struct LiveRun {
    std::string objective;
    float timer = -1.0f, timerTotal = 1.0f;
    float comfort = 1.0f;
    int spills = 0;
};

class GigApps {
public:
    // Input in app `app`. True: Back should leave the app (to the home screen).
    bool handle(App app, const AppKeys& keys, GigBoard& board, const GigContext& ctx, AppActions& out);
    // Draws the app into the phone's screen rect (`at`, `size`, pixels; `s` = UI
    // scale; `alpha` = the phone's fade).
    void draw(redline::OverlayCanvas& c, glm::vec2 at, glm::vec2 size, float s, float alpha, App app, const GigBoard& board,
              const GigContext& ctx, const LiveRun& live) const;
    // Opening an app: back to its dashboard.
    void opened(App app);

    int page(App app) const { return m_page[size_t(app)]; }
    int cursor(App app) const { return m_cursor[size_t(app)]; }

private:
    enum Page { Dashboard = 0, Earnings = 1, Ratings = 2 };
    int rows(App app, const GigBoard& board) const;
    int m_page[kAppCount] = {};
    int m_cursor[kAppCount] = {};
    bool m_confirmCancel = false;
};

// The HUD with the phone in the pocket: an offer's card (with its countdown,
// "Up: open the phone"), and a slim strip during a run (pay, time, how the
// ride is going).
class GigHud {
public:
    void load(); // fonts
    void draw(redline::Renderer& renderer, glm::ivec2 size, float uiScale, bool phoneUp, const GigBoard& board,
              const GigContext& ctx, const LiveRun& live);

private:
    redline::OverlayCanvas m_hud;
    bool m_ready = false;
};

} // namespace sandbox::gigs
