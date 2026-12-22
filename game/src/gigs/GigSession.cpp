#include "gigs/GigSession.h"

#include "Simulation.h"
#include "gigs/GigJobs.h"
#include "story/Missions.h"
#include "story/StoryState.h"
#include "weather/WeatherSystem.h"

#include <redline/Log.h>

#include <cmath>
#include <cstdlib>

namespace sandbox::gigs {

void GigSession::hook(story::MissionSystem& missions, story::StoryState& story, Simulation& sim)
{
    board.roll = [this, &missions, &story, &sim](App app, Offer& o) { return rollOffer(missions, sim, story, app, o, m_rng); };
    board.signedUp = [&missions, &story](App app) { return !jobsFor(missions, story, app).empty(); };
    board.notify = [this](const std::string& title, const std::string& text) {
        redline::log::info("[gigs] " + title + ": " + text);
        if (notify)
            notify(title, text);
    };
    board.pay = [this](int dollars) {
        if (pay)
            pay(dollars);
    };
    missions.finished = [this, &story](const story::Mission& m, bool passed) { finished(m, passed, story); };
}

void GigSession::started(const story::Mission& m, story::MissionSystem& missions)
{
    App app;
    if (!appFromName(m.app, app))
        return;
    m_runMission = m.id;
    ride.reset();
    m_lastTimer = -1.0f;
    m_timerTotal = 1.0f;
    if (board.active() && board.active()->run.mission == m.id)
        return; // the board started it (an offer Teo took)
    // Started from the pause menu's JOBS: the board prices it from the run as rolled.
    story::RolledRun run;
    run.mission = m.id;
    run.markers = m.markers;
    for (const story::CastMember& c : m.cast)
        if (c.randomName)
            run.names[c.id] = missions.castName(c.id);
    board.startedDirectly(app, run, m_ctx);
}

void GigSession::finished(const story::Mission& m, bool passed, story::StoryState& story)
{
    if (m.id != m_runMission)
        return;
    m_runMission.clear();
    RunQuality q;
    q.timeLeft = m_lastTimer;
    q.timeTotal = m_timerTotal;
    q.comfort = ride.comfort();
    q.spills = ride.spills();
    q.crashes = ride.crashes();
    q.mood = story.get("gig.mood");
    q.fee = float(story.get("gig.fee"));
    q.extraTip = float(story.get("gig.cash_tip"));
    story.erase("gig.fee");
    story.erase("gig.cash_tip");
    if (std::getenv("GIG_DEBUG"))
        redline::log::info("[gigs] run quality: timer " + std::to_string(q.timeLeft) + "/" + std::to_string(q.timeTotal) + ", comfort " +
                           std::to_string(q.comfort) + ", spills " + std::to_string(q.spills) + ", crashes " +
                           std::to_string(q.crashes) + ", mood " + std::to_string(q.mood));
    story.erase("gig.mood");
    board.finish(passed, q, m_ctx);
}

void GigSession::frame(Simulation& sim, story::MissionSystem& missions, story::StoryState& story, bool free, float dt)
{
    const Car* car = sim.playerCar();
    const glm::vec3 me = car ? car->current.position : sim.player().feet();
    m_ctx.time = sim.time();
    m_ctx.clock = sim.body().clock();
    {
        const weather::WeatherHere w = sim.weather().at(me);
        m_ctx.rain = w.rainRate;
        m_ctx.snow = w.snowRate;
        story.set("gig.hot", w.temperature >= 20.0f && w.rainRate < 0.2f ? 1 : 0); // ice cream weather (68 F, dry)
    }
    m_ctx.teo = {me.x, me.z};
    m_ctx.wanted = sim.services().wanted().stars();
    m_ctx.free = free && !missions.active() && m_ctx.wanted == 0;

    // A gig mission that started (from an offer or the pause menu).
    if (const story::Mission* m = missions.current(); m && !m->app.empty() && m->id != m_runMission)
        started(*m, missions);
    if (!missions.active() && !m_runMission.empty() && board.active()) {
        // The mission went without telling us (a load, a new story): call it off.
        RunQuality q;
        board.finish(false, q, m_ctx);
        m_runMission.clear();
    }
    // What the job files can ask about (`requires gig.night == 1`, `if gig.comfort < 50`).
    {
        const int hour = int(std::fmod(m_ctx.clock, 24.0));
        story.set("gig.hour", hour);
        story.set("gig.night", hour >= 21 || hour < 5 ? 1 : 0);
        story.set("gig.rain", m_ctx.rain > 0.5f || m_ctx.snow > 0.3f ? 1 : 0);
        story.set("gig.comfort", int(std::lround(ride.comfort() * 100.0f)));
        story.set("gig.spills", ride.spills());
        // Snow lying on the streets (tenths of a mm of water; ~25 = an inch of snow): the snow route job.
        story.set("gig.road_snow", int(std::lround(sim.weather().groundAt(me).roadSnow * 10.0f)));
    }
    board.step(m_ctx, dt);

    // The run in progress: the countdown as it last stood, the driving.
    m_live = LiveRun{};
    if (board.active() && !m_runMission.empty()) {
        if (missions.timerLeft() >= 0.0f) {
            m_lastTimer = missions.timerLeft();
            m_timerTotal = missions.timerTotal();
        }
        // Carrying: after the pickup (the objective no longer says to go to it).
        const bool carrying = car != nullptr;
        if (!car || car->id != m_rideCar) {
            ride.rebase();
            m_rideCar = car ? car->id : 0;
        }
        if (car && car->vehicle)
            ride.sample(car->vehicle->state().position, car->vehicle->state().velocity, dt, carrying);
        m_live.objective = missions.objective();
        m_live.timer = missions.timerLeft();
        m_live.timerTotal = missions.timerTotal();
        m_live.comfort = ride.comfort();
        m_live.spills = ride.spills();
        if (ride.justSpilled() && notify)
            notify(appName(board.active()->app), board.active()->app == App::DoorDosh ? "A drink tipped over in the bag."
                                                 : board.active()->app == App::RideLine ? "Your rider grabbed the handle. Easy."
                                                                                      : "Something in the back went thump.");
    }
}

bool GigSession::acceptOffer(Simulation& sim, story::MissionSystem& missions, story::StoryState& story)
{
    const Offer* o = board.accept(m_ctx);
    if (!o)
        return false;
    const story::RolledRun run = o->run; // (start() may call finished(): keep a copy)
    if (!missions.start(sim, story, run)) {
        board.finish(false, RunQuality{}, m_ctx);
        return false;
    }
    return true;
}

bool GigSession::handleApp(App app, const AppKeys& keys, Simulation& sim, story::MissionSystem& missions, story::StoryState& story)
{
    AppActions act;
    const bool leave = apps.handle(app, keys, board, m_ctx, act);
    if (act.startRun && board.active()) {
        const story::RolledRun run = board.active()->run;
        if (!missions.start(sim, story, run))
            board.finish(false, RunQuality{}, m_ctx);
    }
    if (act.cancelRun && missions.active())
        missions.abandon(sim, story); // finished(passed = false) settles it
    return leave;
}

} // namespace sandbox::gigs
