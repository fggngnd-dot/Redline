// Headless checks of police traffic stops and the wanted ramp-up (no window):
//
//   * Kaskaw's traffic law: fines by how far over the limit, a warning for a
//     first small offence, a ticket that costs more the second time in a day,
//     an arrest for a stolen car or the third ticket, unpaid fines becoming a
//     warrant, the record saved and read back;
//   * the record ramps the wanted level: the same crime makes more heat, and
//     an extra star, for someone the police already know;
//   * the driving watch on the real island: speeding, the wrong side of the
//     road, the sidewalk and a red light are each noticed;
//   * stops in the game's own simulation, downtown in Shy Town: pull over and
//     wait (a warning or a ticket at the window), floor it (stars, the plate
//     on the hot sheet), and a felony stop in a stolen car (out, hands up,
//     cuffed and booked).
//
// Run RedlineTrafficStopChecks; it prints what happened and returns non-zero
// if any check failed.

#include "Pedestrians.h"
#include "Simulation.h"
#include "fight/FightSystem.h"
#include "Streets.h"
#include "World.h"
#include "services/TrafficLaw.h"
#include "services/Wanted.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <glm/geometric.hpp>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace sandbox;
using law::Offence;

namespace {

int g_failures = 0;
std::vector<std::string> g_heard;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.1f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

bool heard(const std::string& part)
{
    for (const std::string& h : g_heard)
        if (h.find(part) != std::string::npos)
            return true;
    return false;
}

// Runs up to `seconds` of game time with `input`, until `done` says so. Returns the seconds it took.
float run(Simulation& sim, float seconds, const std::function<SimInput()>& input, const std::function<bool()>& done = {})
{
    const float start = sim.time();
    const int steps = int(seconds * 60.0f);
    for (int i = 0; i < steps; ++i) {
        sim.update(input(), Simulation::kStep);
        for (std::string& m : sim.takeMessages()) {
            std::printf("    %6.1f s  %s\n", double(sim.time()), m.c_str());
            g_heard.push_back(std::move(m));
        }
        for (RadioLine& m : sim.takeRadio()) {
            std::printf("    %6.1f s  [radio] %s: %s\n", double(sim.time()), m.who.c_str(), m.text.c_str());
            g_heard.push_back("[radio] " + m.who + ": " + m.text);
        }
        if (done && done())
            break;
    }
    return sim.time() - start;
}

SimInput idleInput() { return {}; }
SimInput brakeInput()
{
    SimInput in;
    in.drive.handbrake = true; // (the brake held at a stop backs the car up)
    return in;
}

law::Seen seen(Offence o, int over = 0, int limit = 28)
{
    law::Seen s;
    s.what = o;
    s.mphOver = over;
    s.limitMph = limit;
    return s;
}

// A straight city street running along X near `near`, with no junction for a block:
// the strip's first metre past the junction (x), its centre line (z), and the grid cell.
struct Street {
    float x0 = 0, z = 0;
    int cx = 0, cz = 0;
    bool found = false;
};
Street findStreet(const World& w, glm::vec2 near)
{
    Street best;
    float bestD = 1e9f;
    const float pitch = w.pitch(), rw = w.roadWidth();
    const glm::vec2 rel = near - w.origin();
    const int ncx = int(std::floor(rel.x / pitch)), ncz = int(std::floor(rel.y / pitch));
    for (int dz = -6; dz <= 6; ++dz)
        for (int dx = -6; dx <= 6; ++dx) {
            const int cx = ncx + dx, cz = ncz + dz;
            if (w.roadX(cx, cz) != RoadKind::Street || !w.intersection(cx, cz) || !w.intersection(cx + 1, cz) ||
                !w.isUrban(cx, cz) || !w.isUrban(cx, cz - 1) || !streets::hasSidewalk(w, cx, cz))
                continue;
            const glm::vec2 corner = w.origin() + glm::vec2(float(cx), float(cz)) * pitch;
            const float d = glm::length(corner - near);
            if (d < bestD) {
                bestD = d;
                best = {corner.x + rw, corner.y + rw * 0.5f, cx, cz, true};
            }
        }
    return best;
}

} // namespace

int main()
{
#ifdef _WIN32
    _putenv("REDLINE_HIT_LOG=1");
#else
    setenv("REDLINE_HIT_LOG", "1", 1);
#endif
    std::printf("Traffic law:\n");
    {
        check(law::fineFor(Offence::Speeding, 12) == 120, "12 over is $120", law::fineFor(Offence::Speeding, 12));
        check(law::fineFor(Offence::Speeding, 23) == 140, "23 over is $140", law::fineFor(Offence::Speeding, 23));
        check(law::fineFor(Offence::Speeding, 30) == 500, "30 over is $500 (a misdemeanour)", law::fineFor(Offence::Speeding, 30));
        check(law::fineFor(Offence::Speeding, 40) == 1000, "40 over is $1,000", law::fineFor(Offence::Speeding, 40));

        law::Record clean;
        const law::Verdict small = law::decide({seen(Offence::Speeding, 12)}, {}, clean, 100.0f);
        check(small.kind == law::Verdict::Kind::Warning, "a first small speeding stop on a clean record: a warning", int(small.kind));

        law::Record r;
        r.crime(1, 10.0f); // not quite clean
        const law::Verdict first = law::decide({seen(Offence::Speeding, 23), seen(Offence::RedLight)}, {}, r, 100.0f);
        check(first.kind == law::Verdict::Kind::Ticket && first.fine == 140 + law::fineFor(Offence::RedLight),
              "speeding and a red light: one ticket with both", first.fine);
        check(first.lines.size() == 2, "the ticket lists both", double(first.lines.size()));
        r.ticket(first.fine, 100.0f);
        const law::Verdict second = law::decide({seen(Offence::Speeding, 23)}, {}, r, 200.0f);
        check(second.kind == law::Verdict::Kind::Ticket && second.fine > 140, "the second ticket that day costs more", second.fine);
        r.ticket(second.fine, 200.0f);
        const law::Verdict third = law::decide({seen(Offence::Speeding, 23)}, {}, r, 300.0f);
        check(third.kind == law::Verdict::Kind::Arrest, "the third stop in a day: arrested (licence suspended)", int(third.kind));
        r.ticket(140, 300.0f);
        check(r.warrant(), "three unpaid tickets: a warrant", r.unpaidTickets());
        const law::Verdict stolen = law::decide({seen(Offence::Speeding, 12)}, {Offence::StolenCar}, clean, 100.0f);
        check(stolen.kind == law::Verdict::Kind::Arrest, "a stolen car found at the window: arrested", int(stolen.kind));
        const law::Verdict lights = law::decide({seen(Offence::NoHeadlights)}, {}, r, 400.0f);
        check(lights.kind != law::Verdict::Kind::Arrest || r.recentTickets(400.0f) >= 2, "no headlights alone isn't an arrest on its own", int(lights.kind));

        law::Record unpaid;
        unpaid.ticket(1000, 0.0f);
        check(!unpaid.warrant(), "one unpaid $1,000 ticket: no warrant yet", unpaid.owed());
        unpaid.ticket(1000, 10.0f);
        check(unpaid.warrant(), "over $1,500 owed: a warrant", unpaid.owed());
        unpaid.paid(2000);
        check(!unpaid.warrant() && unpaid.owed() == 0, "paid off: the warrant's gone", unpaid.owed());

        law::Record car;
        car.reportStolen(7, 240.0f);
        check(!car.stolen(7, 100.0f) && car.stolen(7, 300.0f), "a parked car is reported stolen once the owner notices", 0);
        car.fled(50.0f);
        car.wantCar(7);
        car.addWarrant("failure to yield");
        car.ticket(140, 60.0f);
        std::ostringstream out;
        car.save(out);
        law::Record back;
        std::istringstream in(out.str());
        std::string line;
        while (std::getline(in, line))
            back.loadLine(line);
        check(back.owed() == 140 && back.fledStops() == 1 && back.warrant(), "the record is saved and read back", back.owed());
        const int bail = back.booked(1);
        check(bail >= 500 + 140 && !back.warrant() && back.owed() == 0, "booked: fines folded into the bail, warrants served", bail);
    }

    std::printf("The record ramps the wanted level:\n");
    {
        SuspectDescription none;
        WantedLevel fresh, known;
        known.notoriety = 1.0f;
        fresh.crime(2, {0, 0, 0}, 0.0f, none, true);
        known.crime(2, {0, 0, 0}, 0.0f, none, true);
        check(known.heat() > fresh.heat() * 1.5f, "a known offender's crime makes more heat", known.heat() / std::max(fresh.heat(), 0.01f));
        check(known.stars() > fresh.stars(), "... and an extra star", known.stars());

        law::Record r;
        check(r.notoriety(0.0f) == 0.0f, "a clean record weighs nothing", 0);
        r.crime(3, 0.0f);
        r.crime(2, 200.0f);
        r.fled(300.0f);
        const float now = r.notoriety(400.0f);
        const float later = r.notoriety(400.0f + law::Record::kGameDay);
        check(now > 0.5f, "two serious crimes: well known", now);
        check(later < now * 0.6f && later > 0.0f, "a game day later it has faded by half", later);
    }

    WorldSettings settings;
    auto world = std::make_shared<const World>(settings);

    Simulation::deterministic = true; // same game every run
    Simulation sim(world);
    // Strangers squaring up on the street would pull the officers off the
    // stop to break it up: not what these scenes check.
    sim.fight().ambient = false;
    run(sim, 6.0f, idleInput);
    const glm::vec3 home = sim.player().feet();

    std::printf("The driving watch on the island:\n");
    Street street;
    {
        street = findStreet(*world, {home.x, home.z});
        check(street.found, "a city street with a junction at each end", street.found ? 1 : 0);
        if (street.found) {
            const float rw = world->roadWidth();
            const float lane = world->roadWidth() * 0.25f;
            auto drive = [&](law::DrivingWatch& watch, glm::vec2 from, glm::vec2 vel, float seconds, float t0) {
                std::vector<law::Happened> all;
                law::DrivingSample s;
                for (float t = 0.0f; t < seconds; t += s.dt) {
                    const glm::vec2 p = from + vel * t;
                    s.position = {p.x, 0.0f, p.y};
                    s.velocity = {vel.x, 0.0f, vel.y};
                    s.time = t0 + t;
                    for (const auto& h : watch.step(*world, s))
                        all.push_back(h);
                }
                return all;
            };
            auto has = [](const std::vector<law::Happened>& v, Offence o) {
                for (const auto& h : v)
                    if (h.what == o)
                        return true;
                return false;
            };
            // Our lane going +X is on the +Z side of the centre line (we drive on the right).
            const glm::vec2 right = rightOf({1.0f, 0.0f});
            const glm::vec2 lanePt = glm::vec2(street.x0 + 2.0f, street.z) + right * (lane * 1.5f);
            {
                law::DrivingWatch w;
                const auto h = drive(w, lanePt, {12.0f, 0.0f}, 3.0f, 0.0f);
                check(!has(h, Offence::Speeding) && !has(h, Offence::WrongSide), "27 mph in a 28: nothing", w.mphOver());
            }
            {
                law::DrivingWatch w;
                const auto h = drive(w, lanePt, {22.0f, 0.0f}, 2.5f, 0.0f);
                check(has(h, Offence::Speeding), "49 mph in a 28: speeding", w.mphOver());
            }
            {
                law::DrivingWatch w;
                const auto h = drive(w, lanePt - right * (lane * 3.0f), {10.0f, 0.0f}, 3.0f, 0.0f);
                check(has(h, Offence::WrongSide), "in the oncoming lanes: wrong side", 0);
            }
            {
                law::DrivingWatch w;
                const glm::vec2 walk = glm::vec2(street.x0 + 6.0f, street.z) + right * (rw * 0.5f + 3.0f);
                const auto h = drive(w, walk, {6.0f, 0.0f}, 3.0f, 0.0f);
                check(has(h, Offence::Sidewalk), "up on the sidewalk: noticed", 0);
            }
            {
                // Arrive at the next junction (cx+1) while its light is red for us.
                float red = -1.0f;
                for (float t = 10.0f; t < 400.0f && red < 0.0f; t += 0.5f)
                    if (streets::signalFor(*world, street.cx + 1, street.cz, true, t) == Signal::Red &&
                        streets::signalFor(*world, street.cx + 1, street.cz, true, t + 2.0f) == Signal::Red)
                        red = t;
                if (red < 0.0f) {
                    std::printf("    (no signal at that junction: skipped)\n");
                } else {
                    const float junctionX = street.x0 + world->pitch() - world->roadWidth();
                    law::DrivingWatch w;
                    const auto h = drive(w, glm::vec2(junctionX - 10.0f, lanePt.y), {10.0f, 0.0f}, 2.0f, red - 1.0f);
                    check(has(h, Offence::RedLight), "through the junction on red: a red light", red);
                }
            }
        }
    }

    std::printf("Traffic stops downtown:\n");
    if (!street.found) {
        check(false, "a street near the start", 0);
        return 1;
    }
    const float lane = world->roadWidth() * 0.25f;
    auto startAt = [&](float along) {
        const float x = street.x0 + along;
        const float z = street.z + lane * 1.5f; // our lane going +X
        sim.spawnPlayerInCar(0, {x, world->groundHeight({x, z}) + 0.6f, z}, 1.5707963f);
        run(sim, 1.0f, brakeInput);
    };
    auto& services = sim.services();

    std::printf(" Pull over and wait:\n");
    {
        g_heard.clear();
        startAt(8.0f);
        const float asked = sim.time();
        services.record().crime(1, sim.time() - 500.0f); // seen before: a ticket, not a warning
        services.requestTrafficStop(false);
        run(sim, 2.0f, brakeInput);
        check(services.trafficStop().active(), "a patrol car lights Teo up", int(services.trafficStop().phase));
        check(heard("traffic stop"), "the dispatcher puts the stop out on the radio", 0);
        const float took = run(sim, 150.0f, brakeInput, [&] { return services.lastVerdictAt() > asked; });
        check(services.lastVerdictAt() > asked, "an officer came to the window and decided", took);
        const auto& v = services.lastVerdict();
        std::printf("    verdict %d, fine $%d\n", int(v.kind), v.fine);
        for (const auto& l : v.lines)
            std::printf("      %s\n", l.c_str());
        check(v.kind != law::Verdict::Kind::Arrest, "a clean car and a known face: not arrested", int(v.kind));
        const int due = sim.takeTickets();
        check(v.kind != law::Verdict::Kind::Ticket || due == v.fine, "the ticket's fine is due", due);
        run(sim, 30.0f, brakeInput, [&] { return !services.trafficStop().active(); });
        check(!services.trafficStop().active(), "the stop ended", int(services.trafficStop().phase));
        check(services.wanted().stars() == 0, "no stars for taking the ticket", services.wanted().stars());
    }

    std::printf(" Floor it:\n");
    {
        g_heard.clear();
        services.record().clear();
        services.standDown();
        run(sim, 2.0f, brakeInput);
        startAt(4.0f);
        services.requestTrafficStop(false);
        run(sim, 2.5f, brakeInput);
        check(services.trafficStop().active(), "lit up again", int(services.trafficStop().phase));
        // Pull out round the car parked ahead (wheel hard over, then straighten), off down the
        // street, then hard left/right at whatever is ahead: just keep going.
        // (Nosed into something ahead anyway, a parked car or the queue the stop held up: back off
        // and steer round it, as anyone would.)
        int steerTick = 0, stuckTicks = 0, reverseTicks = 0;
        const float took = run(
            sim, 40.0f,
            [&] {
                SimInput in;
                ++steerTick;
                const float speed = sim.playerCar() && sim.playerCar()->vehicle ? std::abs(sim.playerCar()->vehicle->state().forwardSpeed) : 0.0f;
                stuckTicks = speed < 1.0f ? stuckTicks + 1 : 0;
                if (reverseTicks == 0 && stuckTicks > 120)
                    reverseTicks = 90, stuckTicks = 0;
                if (reverseTicks > 0) {
                    --reverseTicks;
                    in.drive.brake = 1.0f; // (brake held when stopped: reverse)
                    in.drive.steer = (steerTick / 240) % 2 ? -0.6f : 0.6f;
                    return in;
                }
                in.drive.throttle = 1.0f;
                in.drive.steer = steerTick < 100 ? -0.6f : steerTick < 140 ? 0.3f : steerTick < 240 ? 0.0f : (steerTick / 240) % 2 ? 0.25f : -0.25f;
                return in;
            },
            [&] { return services.wanted().stars() > 0; });
        if (const auto* car = sim.playerCar())
            std::printf("    (after %.1f s: %.1f km/h, gear %d, at %.0f %.0f)\n", double(took),
                        double(car->vehicle->state().forwardSpeed * 3.6f), car->vehicle->state().gear,
                        double(car->current.position.x), double(car->current.position.z));
        check(services.wanted().stars() > 0, "fleeing the stop: wanted", took);
        check(services.record().fledStops() == 1, "it's on the record", services.record().fledStops());
        check(sim.playerCar() && services.record().carWanted(sim.playerCar()->id), "the car's plate goes on the hot sheet", 0);
        check(heard("ursuit") || heard("fail") || heard("fleeing"), "the dispatcher calls the pursuit", 0);
        check(!services.trafficStop().active() || services.trafficStop().phase == TrafficStop::Phase::Done,
              "the stop became a chase", int(services.trafficStop().phase));
    }

    // When an arrest doesn't happen: who was there and what they were doing
    // (the stop's phase, every officer near Teo), so a CI log says why.
    auto explainNoCuffs = [&]() {
        const auto& st = services.trafficStop();
        const glm::vec3 me = sim.player().feet();
        std::printf("    no cuffs: phase %d for %.1f s, cuffing %.1f, Teo at %.1f %.1f %s\n", int(st.phase), double(st.phaseTime),
                    double(st.cuffing), double(me.x), double(me.z), sim.playerCar() ? "in a car" : "on foot");
        for (const auto& c : sim.cars().cars()) {
            const glm::vec3 cp = c->current.position;
            const glm::vec3 f = c->current.rotation * glm::vec3(0, 0, 1);
            if (glm::length(glm::vec2(cp.x - me.x, cp.z - me.z)) < 20.0f)
                std::printf("      car %u model %d at %.1f %.1f fwd %.2f %.2f driven %d\n", c->id, c->model, double(cp.x), double(cp.z), double(f.x), double(f.z), c->driven ? 1 : 0);
        }
        for (const auto& p : sim.pedestrians().people()) {
            const float d = glm::length(glm::vec2(p->position.x - me.x, p->position.z - me.z));
            if (d > 40.0f || (p->role != Pedestrian::Role::Officer && d > 6.0f))
                continue;
            std::printf("      %s %.1f m: state %d at %.1f %.1f goal %d %.1f %.1f action %d\n",
                        p->role == Pedestrian::Role::Officer ? "officer" : "person", double(d), int(p->state),
                        double(p->position.x), double(p->position.z), p->orders.hasGoal ? 1 : 0, double(p->orders.goal.x),
                        double(p->orders.goal.y), int(p->orders.action));
        }
    };

    std::printf(" A felony stop in a stolen car:\n");
    {
        g_heard.clear();
        services.standDown();
        services.wanted().clear();
        services.record().clear();
        // (A fresh street: the last scene's chase, wrecks and crowd would bleed into this one.)
        sim.resetAfterStressTest();
        run(sim, 2.0f, idleInput);
        sim.dropPlayerAt(home.x, home.z, 0.0f);
        run(sim, 2.0f, idleInput);
        startAt(6.0f);
        services.requestTrafficStop(true);
        run(sim, 30.0f, brakeInput, [&] { return services.trafficStop().highRisk; });
        check(services.trafficStop().highRisk, "the plate comes back stolen: a high-risk stop", 0);
        // Do as told: out of the car, stand still.
        run(sim, 30.0f, brakeInput, [&] { return services.trafficStop().phase == TrafficStop::Phase::HighRisk && !services.trafficStop().command.empty(); });
        SimInput out;
        out.enterExit = true;
        sim.update(out, Simulation::kStep);
        const float took = run(sim, 120.0f, idleInput, [&] { return sim.busted(); });
        check(sim.busted(), "cuffed and taken in", took);
        if (!sim.busted())
            explainNoCuffs();
        run(sim, 2.0f, idleInput);
        const int bail = sim.takeBail();
        check(bail >= 500, "booked with bail to pay", bail);
        check(heard("custody"), "the dispatcher hears one in custody", 0);
    }

    std::printf(" Drunk at the wheel (an ordinary stop that ends in an arrest):\n");
    {
        g_heard.clear();
        run(sim, 12.0f, idleInput, [&] { return !sim.busted(); });
        services.standDown();
        services.wanted().clear();
        services.record().clear();
        sim.resetAfterStressTest(); // (a fresh street, as above)
        sim.dropPlayerAt(home.x, home.z, 0.0f);
        run(sim, 2.0f, idleInput);
        sim.body().devCommand("drunk 6");
        startAt(10.0f);
        const float asked = sim.time();
        services.requestTrafficStop(false);
        run(sim, 90.0f, brakeInput, [&] { return services.trafficStop().phase == TrafficStop::Phase::StepOut; });
        check(services.trafficStop().phase == TrafficStop::Phase::StepOut, "the officer smells it: step out of the car", int(services.trafficStop().phase));
        SimInput out;
        out.enterExit = true;
        sim.update(out, Simulation::kStep);
        const float took = run(sim, 60.0f, idleInput, [&] { return sim.busted(); });
        check(sim.busted(), "out of the car: cuffed and taken in", took);
        if (!sim.busted())
            explainNoCuffs();
        check(services.lastVerdictAt() > asked && services.lastVerdict().kind == law::Verdict::Kind::Arrest, "arrested for driving under the influence",
              int(services.lastVerdict().kind));
        std::printf("    charge: %s\n", services.lastVerdict().reason.c_str());
    }

    std::printf(" Drunk again, and the officer at the window gets knocked down (his partner takes over):\n");
    {
        g_heard.clear();
        run(sim, 12.0f, idleInput, [&] { return !sim.busted(); });
        services.standDown();
        services.wanted().clear();
        services.record().clear();
        sim.dropPlayerAt(home.x, home.z, 0.0f);
        run(sim, 2.0f, idleInput);
        sim.body().devCommand("drunk 6");
        startAt(10.0f);
        const float asked = sim.time();
        services.requestTrafficStop(false);
        run(sim, 90.0f, brakeInput, [&] { return services.trafficStop().phase == TrafficStop::Phase::StepOut; });
        check(services.trafficStop().phase == TrafficStop::Phase::StepOut, "step out of the car", int(services.trafficStop().phase));
        SimInput out;
        out.enterExit = true;
        sim.update(out, Simulation::kStep);
        run(sim, 1.0f, idleInput);
        // Something knocks the contact officer flat (in CI: a car rolling into him).
        bool knocked = false;
        for (const auto& u : services.units())
            if (u->id == services.trafficStop().unit && !u->crew.empty())
                if (Pedestrian* o = const_cast<PedestrianSystem&>(sim.pedestrians()).find(u->crew[0])) {
                    const_cast<PedestrianSystem&>(sim.pedestrians()).injure(*o, glm::vec3(0.0f, 0.0f, 3.0f), 1.0f);
                    knocked = true;
                }
        check(knocked, "the officer at the window is knocked down", knocked);
        const float took = run(sim, 60.0f, idleInput, [&] { return sim.busted(); });
        check(sim.busted(), "his partner (or he, back on his feet) still cuffs him", took);
        if (!sim.busted())
            explainNoCuffs();
        check(services.lastVerdictAt() > asked && services.lastVerdict().kind == law::Verdict::Kind::Arrest, "arrested for driving under the influence",
              int(services.lastVerdict().kind));
    }

    std::printf("\n%s (%d failed)\n", g_failures ? "SOME CHECKS FAILED" : "all traffic stop checks passed", g_failures);
    return g_failures ? 1 : 0;
}
