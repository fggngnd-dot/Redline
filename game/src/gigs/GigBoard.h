#pragma once
// The gig economy on Teo's phone: DoorDosh (food), ParcelRun (parcels) and
// RideLine (rides). One board runs all three, the way the real apps work:
//
//   * Online / offline: Teo goes online in an app. While he's online and free,
//     offers ping on the phone, more of them at the busy hours (lunch, dinner,
//     bar close, the commute) and in bad weather.
//   * An offer card: where from, where to, how far, how long, and the pay
//     (guaranteed: base + peak pay + the tip the customer put in). It counts
//     down 12 seconds (Uber's window is about 10 s, piloted at 15 s); letting it
//     run out counts as a decline.
//   * Pay: base pay $2 to $10+ from time, distance and how much nobody else
//     wants the run (DoorDash's three factors). Peak pay when the city's busy,
//     streak bonuses for runs back to back, a daily challenge, and tips
//     (all of them Teo's) that grow or shrink with how the run went.
//   * Ratings: the last 100 rated runs, 1 to 5 stars. A warning under 4.2;
//     under 4.0 the app deactivates Teo for a day. Acceptance and completion
//     rates over the last 100 offers; good numbers unlock premium offers.
//   * Every run is a .mission file (assets/missions, `app "..."`), rolled
//     ahead of time so the card shows the real places: story::RolledRun.
//
// Pure rules and numbers. Sim time is real seconds; the clock (`hour`) is
// the game's. GigApps.h draws the app screens on the phone, GigRide.h scores
// the driving.

#include "story/Missions.h"

#include <glm/vec2.hpp>

#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <iosfwd>
#include <random>
#include <string>
#include <vector>

namespace sandbox::gigs {

enum class App : uint8_t { DoorDosh, ParcelRun, RideLine, Count };
constexpr int kAppCount = int(App::Count);
const char* appName(App app);   // "DoorDosh"
const char* appKey(App app);    // "doordosh" (save lines, story flags)
uint32_t appColor(App app);     // 0xRRGGBB
const char* appTagline(App app);
// The app a mission's `app "..."` names (case doesn't matter). False: none of ours.
bool appFromName(const std::string& name, App& out);

// How busy each app is at an hour of the day, 0..1 (real curves: lunch
// 11:30-13:30 and dinner 17:30-20:30 for food, the commute and bar close
// for rides, daytime blocks for parcels).
float demand(App app, float hour);

struct Offer {
    uint32_t id = 0;
    App app = App::DoorDosh;
    story::RolledRun run;     // the mission, rolled
    std::string pickup;       // "Big Bun Burgers" / "ParcelRun ORD4" / "Pat Mendez at The Merchants Mart"
    std::string drop;         // "1540 W Grand" / "6 stops" / "Sentinel Tower"
    std::string customer;     // a name (the fare, the eater) or ""
    glm::vec2 pickupAt{0.0f}, dropAt{0.0f};
    float metres = 0.0f;      // pickup to drop-off, along the streets (blocks, not a crow's line)
    float toPickup = 0.0f;    // Teo to the pickup
    float minutes = 0.0f;     // estimated, the whole run (real minutes)
    int stops = 1;
    float basePay = 0.0f;     // dollars
    float peakPay = 0.0f;
    float tip = 0.0f;         // what the customer put in up front (DoorDosh, ParcelRun); RideLine riders tip after
    float surge = 1.0f;       // RideLine: the price multiplier
    bool premium = false;     // catering / RideLine Black (only for good ratings)
    float shownAt = 0.0f, expiresAt = 0.0f;
    float guaranteed() const { return basePay + peakPay + tip; }
};

// What came of a run, for the earnings list.
struct RunRecord {
    App app = App::DoorDosh;
    std::string summary;      // "Big Bun Burgers to 1540 W Grand"
    float pay = 0.0f, tip = 0.0f, bonus = 0.0f; // bonus: streaks, challenges, cleaning fees
    int stars = 0;            // 0: not rated / failed
    bool completed = false;
    double gameHour = 0.0;    // when (game hours since the start)
};

// A daily challenge ("8 DoorDosh runs before 11 PM: $24").
struct Challenge {
    int day = -1;             // game day it belongs to
    int target = 0, done = 0;
    float byHour = 23.0f;
    float bonus = 0.0f;
    bool paid = false;
};

struct AppState {
    bool online = false;
    std::deque<uint8_t> ratings;  // last 100 ratings (1..5), newest at the back
    std::deque<uint8_t> offers;   // last 100 offers: 1 accepted, 0 declined / expired
    std::deque<uint8_t> runs;     // last 100 accepted runs: 1 completed, 0 cancelled / failed
    int lifetimeRuns = 0;
    float lifetimeEarned = 0.0f;
    float todayEarned = 0.0f;
    int todayRuns = 0;
    int today = -1;               // game day todayEarned belongs to
    int streak = 0;               // accepted and completed back to back this session
    double lockedUntil = -1.0;    // deactivated until this game hour
    bool warned = false;          // the low-rating warning has been sent
    Challenge challenge;

    float rating() const;          // 0 if nothing rated yet
    float acceptance() const;      // 0..1 (1 if no offers yet)
    float completion() const;      // 0..1
};

// What the game tells the board each frame.
struct GigContext {
    float time = 0.0f;            // sim seconds
    double clock = 8.0;           // game hours since the start (day = clock / 24)
    float rain = 0.0f;            // mm/h at Teo
    float snow = 0.0f;
    glm::vec2 teo{0.0f};
    bool free = true;             // no mission on, not wanted, not in a menu: offers may ping
    int wanted = 0;
};

// How the run went, from the mission and the driving (GigRide.h).
struct RunQuality {
    float timeLeft = -1.0f;       // the countdown when it was stopped (-1: no timer)
    float timeTotal = 1.0f;
    float comfort = 1.0f;         // 0..1 (GigRide)
    int spills = 0;               // drinks over, packages thrown about
    int crashes = 0;
    int mood = 0;                 // the mission's own say: story flag gig.mood (-2 .. +2)
    float fee = 0.0f;             // a cleaning fee the rider is charged, passed to Teo (story flag gig.fee, dollars)
    float extraTip = 0.0f;        // cash pressed into Teo's hand on top (story flag gig.cash_tip)
};

class GigBoard {
public:
    GigBoard();

    // ---- The game hooks these in ----
    // Rolls a run for an app (the mission system's preview, from where Teo is):
    // fills offer.run and the place names. False: nothing to offer right now.
    std::function<bool(App, Offer&)> roll;
    // A banner on the phone: title, text.
    std::function<void(const std::string&, const std::string&)> notify;
    // Whether Teo is signed up yet (the app has a job open for him). Null: always.
    std::function<bool(App)> signedUp;
    // Pays Teo (dollars, rounded to whole dollars by the wallet).
    std::function<void(int)> pay;

    void seed(uint32_t s) { m_rng.seed(s); }

    // ---- Each frame ----
    void step(const GigContext& ctx, float dt);

    // ---- The player ----
    void setOnline(App app, bool online, const GigContext& ctx);
    bool online(App app) const { return m_apps[size_t(app)].online; }
    bool anyOnline() const;
    bool locked(App app, double clock) const { return m_apps[size_t(app)].lockedUntil > clock; }
    // The offer showing now (null: none).
    const Offer* offer() const { return m_offer.id ? &m_offer : nullptr; }
    float offerLeft(float time) const { return m_offer.id ? std::max(0.0f, m_offer.expiresAt - time) : 0.0f; }
    // Takes the offer: the run to start (MissionSystem::start(sim, story, run)).
    // Null if there's no offer.
    const Offer* accept(const GigContext& ctx);
    void decline(const GigContext& ctx);
    // A gig job started some other way (pause menu > JOBS): treated as an
    // offer taken straight away, priced the same way.
    void startedDirectly(App app, const story::RolledRun& run, const GigContext& ctx);
    // The run in progress (null: none).
    const Offer* active() const { return m_active.id ? &m_active : nullptr; }
    // The mission ended (MissionSystem::finished). Pays, rates, records.
    void finish(bool passed, const RunQuality& q, const GigContext& ctx);

    // ---- What the apps show ----
    const AppState& state(App app) const { return m_apps[size_t(app)]; }
    const std::vector<RunRecord>& history() const { return m_history; } // newest last, at most 60
    // Peak pay right now in an app (dollars per run; 0: none) and why ("Dinner rush", "Rain").
    float peakNow(App app, const GigContext& ctx, std::string* why = nullptr) const;
    float surgeNow(const GigContext& ctx) const; // RideLine
    // The last run's result, for the app's "Run complete" card.
    const RunRecord* lastRun() const { return m_history.empty() ? nullptr : &m_history.back(); }

    // ---- Pricing (also used by tests) ----
    void price(Offer& o, const GigContext& ctx) const;
    // Stars and tip for a finished run.
    int starsFor(const RunQuality& q, uint32_t dice) const;
    float tipFor(const Offer& o, const RunQuality& q, int stars) const;

    // ---- Saving ----
    void save(std::ostream& out) const;
    bool loadLine(const std::string& line);

    // Tests: an offer right away for an online app.
    void forceOfferSoon() { m_nextOffer = 0.0f; }

private:
    void newDay(AppState& a, int day, App app);
    void expire(const GigContext& ctx);
    void record(AppState& a, std::deque<uint8_t> AppState::*list, uint8_t v);

    std::array<AppState, kAppCount> m_apps{};
    Offer m_offer, m_active;
    uint32_t m_nextId = 1;
    float m_nextOffer = 8.0f;   // sim seconds until the next ping
    int m_lastApp = 0;          // offers take turns between the apps that are online
    std::vector<RunRecord> m_history;
    std::mt19937 m_rng{0x61675u};
};

} // namespace sandbox::gigs
