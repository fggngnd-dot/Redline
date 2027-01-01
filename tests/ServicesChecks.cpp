// Headless checks of the emergency services on the real island (no window):
// the game's own simulation, downtown in Shy Town.
//
//   * a car set on fire is reported, a fire engine comes, and the
//     firefighters put it out;
//   * someone who collapses gets an ambulance: paramedics treat them, load
//     them and drive them to a hospital (and deliver them there);
//   * a shooting called in: police are dispatched and officers get out, and
//     an ambulance for someone hurt there stages back while it isn't safe;
//   * a suspect who gets well away is lost, and the wanted level goes.
//
// Run RedlineServicesChecks; it prints what happened and returns non-zero if
// any check failed. SERVICES_VERBOSE=1 also prints every unit, its vehicle and
// crew every ten seconds (for chasing down a unit that gets stuck).

#include "Simulation.h"
#include "StreetProps.h"
#include "World.h"
#include "services/RadioEditor.h"
#include "services/ServiceView.h"
#include "services/RadioScript.h"
#include "damage/Wounds.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <glm/geometric.hpp>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

using namespace sandbox;

namespace {

int g_failures = 0;
std::vector<std::string> g_heard;
// Where each unit's vehicle was first seen, and last seen (to check they come
// from and go back to their stations).
struct UnitTrack {
    float firstFromHome = -1.0f;
    float lastFromHome = 0.0f;
    bool returning = false;
};
std::map<uint32_t, UnitTrack> g_units;
float g_worstStart = 0.0f;     // furthest a vehicle first appeared from its station
int g_wentHome = 0, g_vanished = 0;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.1f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

// Runs up to `seconds` of game time, until `done` says so. Returns the seconds it took.
float run(Simulation& sim, float seconds, const std::function<bool()>& done = {})
{
    SimInput idle;
    const float start = sim.time();
    const int steps = int(seconds * 60.0f);
    for (int i = 0; i < steps; ++i) {
        sim.update(idle, Simulation::kStep);
        // SERVICES_HASH=1: a fingerprint of the world every game second (two runs must match line for line).
        if (std::getenv("SERVICES_HASH") && int(std::lround(sim.time() * 60.0)) % 60 == 0) {
            auto mixf = [](uint64_t& h, float f) { uint32_t u; std::memcpy(&u, &f, 4); h = (h ^ u) * 1099511628211ull; };
            uint64_t hp = 1469598103934665603ull, ht = hp, hc = hp, hs = hp;
            const glm::vec3 pf = sim.player().feet();
            mixf(hp, pf.x); mixf(hp, pf.y); mixf(hp, pf.z);
            for (const auto& a : sim.traffic().agents()) { mixf(ht, a->position.x); mixf(ht, a->position.z); }
            for (const auto& c : sim.cars().cars()) { mixf(hc, c->current.position.x); mixf(hc, c->current.position.y); }
            for (const auto& u : sim.services().units()) { mixf(hs, float(u->id)); mixf(hs, float(int(u->phase))); }
            uint64_t hq = 1469598103934665603ull;
            for (const auto& q : sim.pedestrians().people()) { mixf(hq, q->position.x); mixf(hq, q->position.z); }
            std::printf("HASH %.0f p%016llx t%016llx c%016llx s%016llx q%016llx\n", double(sim.time()), (unsigned long long)hp, (unsigned long long)ht, (unsigned long long)hc, (unsigned long long)hs, (unsigned long long)hq);
        }
        for (std::string& m : sim.takeMessages()) {
            std::printf("    %6.1f s  %s\n", double(sim.time()), m.c_str());
            g_heard.push_back(std::move(m));
        }
        for (RadioLine& m : sim.takeRadio()) {
            std::printf("    %6.1f s  [radio] %s: %s\n", double(sim.time()), m.who.c_str(), m.text.c_str());
            g_heard.push_back("[radio] " + m.who + ": " + m.text);
        }
        {
            std::map<uint32_t, bool> alive;
            for (const auto& u : sim.services().units()) {
                alive[u->id] = true;
                UnitTrack& t = g_units[u->id];
                t.returning = u->phase == ServiceUnit::Phase::Returning;
                for (const auto& a : sim.traffic().agents())
                    if (a->id == u->agent) {
                        const glm::vec3 at = a->car ? a->car->current.position : a->position;
                        const float d = glm::length(glm::vec2(at.x, at.z) - u->home);
                        if (t.firstFromHome < 0.0f) {
                            t.firstFromHome = d;
                            g_worstStart = std::max(g_worstStart, d);
                            if (d > 40.0f)
                                std::printf("      (unit %u first seen %.0f m from %s, phase %d)\n", u->id, double(d), u->homeName.c_str(), int(u->phase));
                        }
                        t.lastFromHome = d;
                    }
            }
            for (auto it = g_units.begin(); it != g_units.end();) {
                if (!alive.count(it->first)) {
                    if (it->second.firstFromHome >= 0.0f)
                        (it->second.lastFromHome < 60.0f ? g_wentHome : g_vanished) += 1;
                    it = g_units.erase(it);
                } else {
                    ++it;
                }
            }
        }
        if (std::getenv("SERVICES_VERBOSE") && i % 600 == 0)
            for (const auto& u : sim.services().units()) {
                glm::vec3 at{0.0f};
                for (const auto& a : sim.traffic().agents())
                    if (a->id == u->agent)
                        at = a->car ? a->car->current.position : a->position;
                std::printf("      unit %u kind %d phase %d crewOut %d crew %zu at %.0f %.0f scene %.0f %.0f (%.0f m) patient %u\n",
                            u->id, int(u->kind), int(u->phase), int(u->crewOut), u->crew.size(), double(at.x), double(at.z),
                            double(u->scene.x), double(u->scene.y), double(glm::length(glm::vec2(at.x, at.z) - u->scene)), u->patient);
                for (const auto& a : sim.traffic().agents())
                    if (a->id == u->agent) {
                        std::printf("        agent up %.2f spd %.1f mode %d phys %d blocked %.1f swerve %.1f overtake %.1f hold %d arrived %d junction %d,%d h %d s %.1f/%.1f dest %.0f %.0f\n",
                                    a->car ? double((a->car->current.rotation * glm::vec3(0, 1, 0)).y) : 1.0, double(a->speed), int(a->mode), a->car != nullptr, double(a->blockedTime), double(a->swerve),
                                    double(a->overtake), int(a->hold), int(a->arrived), a->lx, a->lz, int(a->heading), double(a->s),
                                    a->pathS.empty() ? 0.0 : double(a->pathS.back()), double(a->orders.destination.x), double(a->orders.destination.y));
                        const glm::vec3 me = a->car ? a->car->current.position : a->position;
                        for (const auto& c : sim.cars().cars()) {
                            const glm::vec3 d = c->current.position - me;
                            if (glm::length(d) < 12.0f && glm::length(d) > 0.5f)
                                std::printf("          car %u at %.1f %.1f (%.1f m) traffic %d dmg %.2f v %.1f\n", c->id, double(c->current.position.x),
                                            double(c->current.position.z), double(glm::length(d)), int(c->traffic), double(c->damage),
                                            double(glm::length(c->vehicle->state().velocity)));
                        }
                        for (const auto& o : sim.traffic().agents())
                            if (o.get() != a.get() && glm::length(o->position - me) < 14.0f)
                                std::printf("          agent %u car %u at %.1f %.1f spd %.1f unit %u blocked %.1f swerve %.1f overtake %.1f h %d j %d,%d mode %d\n", o->id,
                                            o->car ? o->car->id : 0u, double(o->position.x), double(o->position.z), double(o->speed), o->unit,
                                            double(o->blockedTime), double(o->swerve), double(o->overtake), int(o->heading), o->lx, o->lz, int(o->mode));
                    }
                for (uint32_t id : u->crew)
                    if (const Pedestrian* p = sim.pedestrians().find(id))
                        std::printf("        crew %u state %d hidden %d at %.1f %.1f goal %.1f %.1f has %d\n", id, int(p->state),
                                    int(p->hidden), double(p->position.x), double(p->position.z), double(p->orders.goal.x),
                                    double(p->orders.goal.y), int(p->orders.hasGoal));
            }
        if (done && i % 30 == 0 && done())
            break;
    }
    return sim.time() - start;
}

bool heard(const std::string& part)
{
    for (const std::string& m : g_heard)
        if (m.find(part) != std::string::npos)
            return true;
    return false;
}

} // namespace

int main()
{
    {
        std::printf("The wanted level and the description:\n");
        // The truth: a man on foot with a pistol out, running north.
        SuspectDescription truth;
        truth.set(Trait::Sex, "male", 1, 0);
        truth.set(Trait::Build, "medium build", 1, 0);
        truth.set(Trait::Hair, "short dark hair", 1, 0);
        truth.set(Trait::Top, "black bomber jacket over a white tee", 1, 0);
        truth.set(Trait::Bottoms, "blue jeans", 1, 0);
        truth.set(Trait::Shoes, "white trainers", 1, 0);
        truth.set(Trait::Weapon, "a handgun", 1, 0);
        truth.set(Trait::Heading, "last seen running north", 1, 0);
        auto count = [](const SuspectDescription& d) {
            int n = 0;
            for (int t = 0; t < kTraits; ++t)
                n += d.knows(Trait(t)) ? 1 : 0;
            return n;
        };
        int nearTotal = 0, farTotal = 0;
        for (uint32_t seed = 1; seed <= 40; ++seed) {
            nearTotal += count(witnessed(truth, 4.0f, true, 1, seed, 0));
            farTotal += count(witnessed(truth, 35.0f, true, 1, seed, 0));
        }
        check(nearTotal > farTotal * 2, "a witness up close describes far more than one across the street",
              double(nearTotal) / std::max(farTotal, 1));
        check(count(witnessed(truth, 10.0f, false, 3, 7, 0)) <= 1, "someone who only heard shots can't describe you", 0);

        WantedLevel w;
        float t = 0.0f;
        for (int i = 0; i < 6; ++i, t += 20.0f)
            w.crime(1, {0, 0, 0}, t, witnessed(truth, 6.0f, true, 2, 100u + uint32_t(i), t), false);
        check(w.stars() >= 3, "six small crimes in a row ramp the wanted level up", w.stars());
        check(w.crimes() == 6, "every crime counted", w.crimes());
        WantedLevel one;
        one.crime(3, {0, 0, 0}, 0, truth, false);
        check(one.stars() == 3, "a shooting is three stars at once", one.stars());
        for (int i = 0; i < 4; ++i)
            one.crime(3, {0, 0, 0}, 10.0f + 10.0f * float(i), truth, i % 2 == 0);
        check(one.stars() == 5, "a shooting spree goes all the way to five stars", one.stars());

        WantedLevel m;
        m.crime(2, {0, 0, 0}, 0, truth, true);
        SuspectDescription same = truth, holstered = truth, otherGuy = truth;
        holstered.set(Trait::Weapon, "", 0, 0);
        otherGuy.set(Trait::Top, "red hoodie", 1, 0);
        otherGuy.set(Trait::Bottoms, "black trousers", 1, 0);
        otherGuy.set(Trait::Hair, "long blond hair", 1, 0);
        otherGuy.set(Trait::Weapon, "", 0, 0);
        const float mSame = m.match(same, 5.0f), mHolstered = m.match(holstered, 5.0f), mOther = m.match(otherGuy, 5.0f);
        check(mSame > 0.8f, "the suspect matches the description", mSame);
        check(mHolstered > 0.6f && mHolstered <= mSame, "gun put away: still matches on clothes", mHolstered);
        check(mOther < 0.35f, "someone dressed differently doesn't", mOther);
        check(m.match(same, 600.0f) < mSame, "the description fades with time", m.match(same, 600.0f));
        std::printf("    HUD: %s\n", m.description().text(5.0f).c_str());
    }

    {
        std::printf("The police radio's words:\n");
        {
            // The scanner's editor (12-20 playtest: she talked too much, the same lines over and over).
            radio::RadioEditor ed;
            auto line = [](const std::string& t, bool urgent = false) { RadioLine l; l.text = t; l.urgent = urgent; return l; };
            check(radio::gist("Squad 12 advises, shots fired! Thirty-Fifth-ish Street!") == radio::gist("Squad 13 advises, shots fired! Thirty-Fifth-ish Street!"),
                  "callsigns don't make two lines different", 0);
            check(ed.admit(line("Squad 12 advises, shots fired! Send everybody!", true), 0.0f), "an urgent line goes out", 0);
            check(!ed.admit(line("Squad 13 advises, shots fired! Send everybody!", true), 30.0f), "the same urgent words 30 s later don't", 0);
            check(ed.admit(line("Squad 13 advises, shots fired! Send everybody!", true), 70.0f), "... but can after a minute", 0);
            int responding = 0;
            for (int i = 0; i < 6; ++i)
                responding += ed.admit(line("Squad " + std::to_string(15 + i) + ", responding, code three, from District " + std::to_string(i + 1) + "."),
                                       100.0f + 7.0f * float(i)) ? 1 : 0;
            check(responding == 1, "six units responding within 40 s: one line, not six", responding);
            check(radio::classify(line("Ring units. We have a ten seventy-one, shots fired.")) == radio::LineKind::Call, "a new call is a call", 0);
            check(ed.admit(line("Ring units. We have a two-eleven, armed robbery, Madcap Street."), 101.0f), "a new call gets out even right after another line", 0);
            check(ed.dropped() >= 6, "dropped lines are counted", ed.dropped());
        }
        check(radio::phoneticPlate("7KX") == "seven, King, X-ray", "a partial plate in the phonetic alphabet", 0);
        check(radio::spokenHeight("5'10\"") == "five foot ten", "heights read out in words", 0);
        SuspectDescription d;
        d.set(Trait::Sex, "male", 0.95f, 0);
        d.set(Trait::Age, "twenties", 0.9f, 0);
        d.set(Trait::Build, "medium build", 0.9f, 0);
        d.set(Trait::Height, "5'10\"", 0.9f, 0);
        d.set(Trait::Hair, "short dark brown hair", 0.9f, 0);
        d.set(Trait::Top, "black bomber jacket", 0.9f, 0);
        d.set(Trait::Shirt, "white T-shirt", 0.9f, 0);
        d.set(Trait::Bottoms, "blue jeans", 0.9f, 0);
        d.set(Trait::Shoes, "white sneakers", 0.3f, 0);
        d.set(Trait::Carrying, "black duffel bag", 0.9f, 0);
        d.set(Trait::Weapon, "handgun", 0.9f, 0);
        const std::string said = radio::crimeCall("silent alarm: armed robbery at Union Lake Bank", "Michigain Avenue and Madcap Street", d, 0, 1);
        std::printf("    \"%s\"\n", said.c_str());
        std::string lower = said;
        for (char& c : lower)
            c = char(std::tolower(static_cast<unsigned char>(c)));
        auto has = [&](const char* part) { return lower.find(part) != std::string::npos; };
        check(has("in his twenties") && has("about five foot ten") && has("short dark brown hair"), "who: age, height, hair", 0);
        check(has("a black bomber jacket over a white t-shirt, blue jeans") && has("possibly white sneakers"),
              "every piece of clothing, with the shaky one marked possibly", 0);
        check(has("carrying a black duffel bag") && has("a handgun"), "the bag and the gun", 0);
        check(has("two-eleven, armed robbery in progress, union lake bank"), "the call goes out with its code and in plain words", 0);
        check(has("code three") || has("caution"), "and how to roll: an armed suspect means code three", 0);
        // Short clipped sentences, the way a scanner reads: no sentence runs on.
        size_t longest = 0, from = 0;
        for (size_t i = 0; i <= said.size(); ++i)
            if (i == said.size() || said[i] == '.') {
                size_t words = 0;
                bool in = false;
                for (size_t j = from; j < i; ++j) {
                    const bool letter = !std::isspace(static_cast<unsigned char>(said[j]));
                    words += letter && !in;
                    in = letter;
                }
                longest = std::max(longest, words);
                from = i + 1;
            }
        check(longest <= 16, "every sentence is short (a beat each, easy to take down)", double(longest));
        // Plates: witnesses read what they can; partial reads agree with the whole.
        SuspectDescription car;
        car.inCar = true;
        car.set(Trait::Vehicle, "Hoshida Serene", 1, 0);
        car.set(Trait::Plate, "7KXD418", 1, 0);
        check(witnessed(car, 4.0f, true, 1, 3, 0).get(Trait::Plate).size() <= 7 &&
                  witnessed(car, 15.0f, true, 4, 3, 0).get(Trait::Plate).size() <= 3,
              "close witnesses read more of the plate", 0);
        WantedLevel p;
        SuspectDescription partial = car;
        partial.set(Trait::Plate, "7KX", 0.8f, 0);
        p.crime(2, {0, 0, 0}, 0, partial, false);
        check(p.match(car, 1.0f) > 0.8f, "a partial plate matches the car it came from", p.match(car, 1.0f));
        SuspectDescription otherCar = car;
        otherCar.carId = 99;
        otherCar.set(Trait::Plate, "3ABC111", 1, 0);
        check(p.match(otherCar, 1.0f) < p.match(car, 1.0f) - 0.2f, "a different plate on the same model doesn't", p.match(otherCar, 1.0f));
        const std::string chase = radio::describeVehicle(partial, 1.0f, 2);
        std::printf("    \"%s\"\n", chase.c_str());
        check(chase.find("artial plate seven, King, X-ray") != std::string::npos, "the partial plate goes out on the radio", 0);
    }

    WorldSettings settings;
    auto world = std::make_shared<const World>(settings);
    Simulation::deterministic = true; // same game every run
    Simulation sim(world);
    sim.city().newsCrews = false; // (no TV trucks in the police checks: a story would put them in the scenes)
    const glm::vec3 home = sim.player().feet(); // (fixed places to send the player, whatever happened before)
    const auto t0 = std::chrono::steady_clock::now();
    run(sim, 8.0f);

    std::printf("A car fire downtown:\n");
    check(sim.igniteNearestCar(sim.player().feet(), 120.0f), "a car near the player caught fire", 1.0);
    float took = run(sim, 300.0f, [] { return heard("fire's out"); });
    check(heard("Fire engine on scene"), "a fire engine came", took);
    check(heard("fire's out"), "the firefighters put it out", took);
    run(sim, 20.0f);

    std::printf("Somebody collapses:\n");
    g_heard.clear();
    check(sim.injureNearestPerson(sim.player().feet(), 120.0f), "someone near the player collapsed", 1.0);
    // (A trace of the ambulance every 20 s, printed if it never delivers: where it got to.)
    std::string trace;
    const float traceFrom = sim.time();
    float nextTrace = 0.0f, traced = 0.0f;
    took = run(sim, 600.0f, [&] { // help drives in from the station (asked every half second)
        traced = sim.time() - traceFrom;
        if (traced >= nextTrace) {
            nextTrace += traced < 60.0f ? 4.0f : 20.0f;
            bool any = false;
            for (const auto& u : sim.services().units())
                any |= u->kind == UnitKind::Ambulance;
            if (!any) {
                char line[80];
                std::snprintf(line, sizeof line, "    %5.0f s  no ambulance out\n", traced);
                trace += line;
            }
            for (const auto& u : sim.services().units()) {
                if (u->kind != UnitKind::Ambulance)
                    continue;
                char line[400];
                const TrafficAgent* a = sim.traffic().findAgent(u->agent);
                std::snprintf(line, sizeof line, "    %5.0f s  ambulance %u phase %d (%.0f s) at %.1f %.1f %.1f%s, scene %.1f %.1f, stopped %.1f s, crew out %d, loaded %d\n",
                              traced, u->id, int(u->phase), u->phaseTime, a ? a->position.x : 0.0f, a ? a->position.y : 0.0f,
                              a ? a->position.z : 0.0f, a ? (a->car ? "" : " (ghost)") : " (no vehicle)", u->scene.x, u->scene.y,
                              u->stoppedFor, int(u->crewOut), int(u->loaded));
                trace += line;
                for (uint32_t id : u->crew)
                    if (const Pedestrian* q = sim.pedestrians().find(id)) {
                        std::snprintf(line, sizeof line, "             medic %u at %.1f %.1f %.1f\n", id, q->position.x, q->position.y, q->position.z);
                        trace += line;
                    }
            }
        }
        return heard("Patient delivered");
    });
    if (!heard("Patient delivered"))
        std::printf("%s", trace.c_str());
    check(heard("Paramedics: patient stable"), "paramedics treated and loaded the patient", took);
    check(heard("Ambulance: transporting"), "the ambulance drove them to a hospital", took);
    check(heard("Patient delivered"), "the patient was delivered", took);
    check(!heard("[radio] Medic") && !heard("[radio] Engine") && !heard("transporting one to"), "paramedics and firefighters stay off the police scanner", took);

    std::printf("Shots fired, someone hurt, the shooter still there:\n");
    g_heard.clear();
    sim.reportPlayer(3);
    check(sim.services().wanted().stars() >= 3, "the call raised the wanted level", sim.services().wanted().stars());
    sim.injureNearestPerson(sim.player().feet(), 120.0f);
    int officersOut = 0;
    took = run(sim, 150.0f, [&] {
        for (const auto& u : sim.services().units())
            if (u->kind == UnitKind::Police && u->crewOut)
                officersOut = std::max(officersOut, int(u->crew.size()));
        return officersOut > 0 && heard("Ambulance staging back") && (sim.busted() || sim.wasted() || heard("Busted"));
    });
    check(heard("Dispatch: units responding"), "police were dispatched", took);
    check(heard("seventy-one, shots fired") || heard("four-seventeen, person with a gun"), "the dispatcher put the call out on the radio", took);
    check(heard("Suspect is") || heard("Suspect, ") || heard("Looking for") || heard("No suspect description") || heard("No further description"),
          "the callout gave a description", took);
    check(heard("Dispatch: Squad") && !heard("[radio] Squad"), "the dispatcher relayed a unit's call (hers is the only voice)", took);
    check(officersOut > 0, "officers got out at the scene", officersOut);
    // Police now drive all the way from their station, so sometimes the suspect is in
    // custody before the ambulance gets there: then there's nothing to stage back from.
    const bool securedFirst = heard("Busted") && !heard("Ambulance staging back");
    check(heard("Ambulance staging back") || securedFirst, "the ambulance staged back while it wasn't safe (or the scene was secured before it came)", took);
    std::printf("    (busted %d, wasted %d)\n", int(sim.busted() || heard("Busted")), int(sim.wasted() || heard("Wasted")));
    run(sim, 12.0f);

    std::printf("Every unit comes from a station with a car free:\n");
    g_heard.clear();
    sim.services().standDown();
    {
        // Somewhere quiet, away from any station (so it takes a while for anyone to get there).
        const glm::vec3 here = sim.player().feet();
        sim.dropPlayerAt(here.x - 900.0f, here.z + 700.0f, 0.0f);
        run(sim, 3.0f);
    }
    sim.reportPlayer(5);
    int most = 0, stationsUsed = 0;
    bool withinRoster = true, freeAddsUp = true;
    int roster = 0;
    for (const Station& st : services::stations(*world))
        roster += EmergencyServices::roster(st, UnitKind::Police);
    took = run(sim, 40.0f, [&] {
        std::map<int, int> fromStation;
        int units = 0, out = 0;
        for (const auto& u : sim.services().units()) {
            if (u->kind != UnitKind::Police || u->k9) // dog units have their own vehicles
                continue;
            ++out;
            if (u->phase != ServiceUnit::Phase::Returning) {
                ++units;
                ++fromStation[u->station];
            }
        }
        for (const auto& [st, n] : fromStation)
            if (st < 0 || n > EmergencyServices::roster(services::stations(*world)[size_t(st)], UnitKind::Police))
                withinRoster = false;
        if (sim.services().freeUnits(*world, UnitKind::Police) != roster - out)
            freeAddsUp = false;
        most = std::max(most, units);
        stationsUsed = std::max(stationsUsed, int(fromStation.size()));
        return false;
    });
    check(most >= 5, "a five-star manhunt sent several cars", most);
    check(stationsUsed >= 2, "they came from more than one station (each has only a few cars)", stationsUsed);
    check(withinRoster, "no station sent more cars than it has", stationsUsed);
    check(freeAddsUp, "cars out on calls (or driving back) aren't free for other calls", roster);
    check(g_worstStart < 40.0f, "every vehicle so far pulled out of its own station (none appeared near the scene)", g_worstStart);
    sim.services().standDown();
    took = run(sim, 240.0f, [&] {
        for (const auto& u : sim.services().units())
            if (u->kind == UnitKind::Police)
                return false;
        return true;
    });
    check(g_wentHome > 0, "units drove back to their stations when done", double(g_wentHome));
    std::printf("    (%d units went home, %d were taken off the road elsewhere)\n", g_wentHome, g_vanished);

    std::printf("A quiet scanner:\n");
    {
        sim.services().standDown();
        run(sim, 20.0f);
        g_heard.clear();
        run(sim, 240.0f);
        // (a real 911 call in the city is fine: "Dispatch: Unit to respond, report of ...";
        // what mustn't be there is other units' business, "Dispatch: Unit 31, copy, ...")
        bool chatter = false;
        for (const std::string& m : g_heard)
            chatter = chatter || (m.find(": Unit ") != std::string::npos && m.find(": Unit to respond") == std::string::npos);
        check(!chatter, "nobody else's business on the radio while the player isn't wanted", 240.0);
    }

    std::printf("Officer down:\n");
    {
        g_heard.clear();
        sim.services().standDown();
        run(sim, 5.0f);
        sim.reportPlayer(3);
        uint32_t shot = 0;
        took = run(sim, 150.0f, [&] {
            for (const auto& u : sim.services().units())
                if (u->kind == UnitKind::Police && u->crewOut && u->crew.size() >= 2)
                    shot = u->crew[0];
            return shot != 0;
        });
        Pedestrian* officer = shot ? sim.pedestrians().find(shot) : nullptr;
        check(officer != nullptr, "two officers got out at the scene", took);
        if (officer) {
            // A round through the thigh: down, bleeding, alive.
            sim.pedestrians().wound(*officer, redline::physics::ThighR, sandbox::damage::Cause::Bullet, 1.0f, glm::vec3(0.0f), officer->bones[redline::physics::ThighR].position,
                                    sandbox::damage::Organ::Femoral, 3);
            sim.services().arrests = false; // an arrest now would send the player (and the scene) away mid-drag
            glm::vec3 from{0.0f};
            bool down = false;
            float coverGap = 1e9f;
            took = run(sim, 60.0f, [&] {
                const Pedestrian* o = sim.pedestrians().find(shot);
                if (o && !down && o->state == Pedestrian::State::Down) {
                    down = true;
                    from = o->bones[redline::physics::Pelvis].position;
                    // Where cover is (the far side of their car from the player, as the rescue works it
                    // out): an officer who fell right there needs no pulling.
                    for (const auto& u : sim.services().units())
                        if (std::find(u->crew.begin(), u->crew.end(), shot) != u->crew.end())
                            for (const auto& a : sim.traffic().agents())
                                if (a->id == u->agent) {
                                    const glm::vec3 car = a->car ? a->car->current.position : a->position;
                                    glm::vec2 away = glm::vec2(car.x, car.z) - glm::vec2(sim.player().feet().x, sim.player().feet().z);
                                    away = glm::length(away) > 0.1f ? glm::normalize(away) : glm::vec2(0.0f, 1.0f);
                                    coverGap = glm::length(glm::vec2(car.x, car.z) + away * 3.4f - glm::vec2(from.x, from.z));
                                }
                }
                return heard("behind the car") || heard("partner's in cover");
            });
            const Pedestrian* o = sim.pedestrians().find(shot);
            const float moved = o && down ? glm::length(glm::vec2(o->bones[redline::physics::Pelvis].position.x - from.x, o->bones[redline::physics::Pelvis].position.z - from.z)) : 0.0f;
            check(heard("Officer down") || heard("officer down"), "the partner called officer down", took);
            std::printf("    (fell %.1f m from cover, pulled %.1f m)\n", double(coverGap), double(moved));
            check(heard("behind the car") || heard("partner's in cover") || coverGap < 1.2f, "and dragged them to cover behind the car (unless they fell in cover)", moved);
            check(moved > 1.0f || coverGap < 1.2f || moved > coverGap - 1.0f, "the wounded officer was pulled across the ground (as far as cover was)", moved);
            run(sim, 10.0f);
            o = sim.pedestrians().find(shot);
            bool treated = false;
            if (o)
                for (const auto& wd : o->wounds.wounds)
                    treated |= wd.treated;
            check(treated, "their partner put pressure on the wound", o ? o->wounds.bleedRate() : 0.0);
            sim.services().arrests = true;
        }
        run(sim, 10.0f);
    }

    std::printf("Scent:\n");
    {
        ScentTrail t;
        ScentPoint p;
        p.time = 0.0f;
        t.wind = {0.0f, 0.0f};
        const float calm = t.strength(p, 600.0f);
        t.wet = true;
        const float rain = t.strength(p, 600.0f);
        t.wet = false;
        t.wind = {8.0f, 0.0f};
        const float windy = t.strength(p, 600.0f);
        check(calm > 0.45f && calm < 0.55f, "scent halves in about ten minutes on a calm dry day", calm);
        check(rain < calm * 0.4f, "rain washes it out faster", rain);
        check(windy < calm * 0.8f, "wind thins it", windy);
        check(t.smellAt(p, 100.0f).x > 10.0f, "and blows it downwind of where they walked", t.smellAt(p, 100.0f).x);
    }

    // A police dog: the suspect walked off from where they were last seen and
    // is hiding a block away. No patrol cars this time, so only the dog can find them.
    auto layTrail = [&](glm::vec3 from, const std::vector<glm::vec2>& legs, float minutesAgo, bool water, bool car) {
        ScentTrail& trail = sim.services().scent();
        const float now = sim.time();
        glm::vec2 at{from.x, from.z};
        std::vector<glm::vec2> pts;
        for (const glm::vec2& leg : legs) {
            const int n = int(glm::length(leg) / 1.0f);
            for (int i = 1; i <= n; ++i)
                pts.push_back(at + leg * (float(i) / float(n)));
            at += leg;
        }
        for (size_t i = 0; i < pts.size(); ++i) {
            const float when = now - minutesAgo * 60.0f * (1.0f - float(i) / float(pts.size()));
            const bool wet = water && i > pts.size() / 2 && i < pts.size() / 2 + 6;
            trail.record({pts[i].x, world->groundHeight(pts[i]), pts[i].y}, !wet, wet, car && i + 1 == pts.size(), when);
        }
        return at;
    };
    auto dogReport = [&]() { // what each dog was up to, for a failed check
        for (const K9Dog& d : sim.services().dogs())
            std::printf("    dog of unit %u: %s (%s) %.0f m tracked, at %.0f,%.0f, trail point %llu of %llu..%llu\n", d.unit,
                        k9StateName(d.state), d.lostWhy.c_str(), d.trackedMetres, d.position.x, d.position.z,
                        (unsigned long long)d.trailAt, (unsigned long long)sim.services().scent().firstIndex(),
                        (unsigned long long)sim.services().scent().endIndex());
        for (const auto& u : sim.services().units())
            if (u->k9)
                std::printf("    K9 unit %u: phase %d for %.0f s, crew out %d, scene %.0f,%.0f, last known %.0f,%.0f, seen %.0f s ago\n", u->id,
                            int(u->phase), u->phaseTime, int(u->crewOut), u->scene.x, u->scene.y, sim.services().wanted().lastKnown().x,
                            sim.services().wanted().lastKnown().z, sim.services().wanted().sinceSeen(sim.time()));
    };
    auto dogState = [&]() {
        for (const auto& u : sim.services().units())
            if (u->k9 && u->phase != ServiceUnit::Phase::Returning)
                for (const K9Dog& d : sim.services().dogs())
                    if (d.unit == u->id)
                        return d.state;
        return K9Dog::State::InCar;
    };
    std::printf("A police dog tracks a hiding suspect:\n");
    {
        g_heard.clear();
        sim.services().standDown();
        // The officer-down scene's leftovers (a dropped gun, people still shooting or calling it in)
        // would report a fresh last-known place mid-track: start from a quiet street.
        sim.resetAfterStressTest();
        run(sim, 2.0f);
        sim.services().standDown();
        g_heard.clear();
        run(sim, 30.0f, [&] {
            for (const auto& u : sim.services().units())
                if (u->kind == UnitKind::Police && u->phase != ServiceUnit::Phase::Returning)
                    return false;
            return true;
        });
        const int keepPolice = sim.services().maxPolice;
        sim.services().maxPolice = 0;
        const glm::vec3 start = sim.player().feet();
        sim.reportPlayer(2);
        const glm::vec2 hide = layTrail(start, {{60.0f, 0.0f}, {0.0f, 45.0f}}, 3.0f, false, false);
        sim.dropPlayerAt(hide.x, hide.y, 0.0f);
        bool tracked = false;
        float metres = 0.0f;
        took = run(sim, 300.0f, [&] {
            for (const K9Dog& d : sim.services().dogs()) {
                tracked |= d.state == K9Dog::State::Tracking;
                metres = std::max(metres, d.trackedMetres);
            }
            return dogState() == K9Dog::State::Indicating || dogState() == K9Dog::State::Holding;
        });

        // A unit can drive past and spot them first; then the dog's simply put on them from there.
        const bool resighted = heard("new last known");
        if (resighted)
            std::printf("    (the suspect was spotted again first, so the dog started from the new sighting)\n");
        check(heard("Dispatch: K9 unit responding") || resighted, "a K9 unit was sent once the police lost sight of them", took);
        // The dog can catch the scent so close to the hiding place that it
        // finds them in the same moment (no Tracking frame to see): the
        // handler's call still proves it picked the track up.
        const bool calledTrack = heard("got a track") || heard("has a track") || heard("picked up the scent");
        const bool foundAtOnce = !tracked && calledTrack && metres <= 0.0f &&
                                 (dogState() == K9Dog::State::Indicating || dogState() == K9Dog::State::Holding);
        if (foundAtOnce)
            std::printf("    (the dog caught the scent right at the hiding place and found them at once)\n");
        check(tracked || calledTrack || resighted, "the dog picked up the track", metres);
        check(metres > 40.0f || foundAtOnce || resighted, "and followed it", metres);
        check(dogState() == K9Dog::State::Indicating || dogState() == K9Dog::State::Holding, "and found the suspect where they were hiding", took);
        run(sim, 10.0f); // let the handler finish talking
        // The handler's words, or the dispatcher retelling them ("K9 28 has a track").
        check(heard("got a track") || heard("has a track") || heard("picked up the scent"), "the handler called the track in on the radio",
              took);
        check(heard("located") || heard("found the suspect") || heard("got him"), "and the find", took);
        sim.services().maxPolice = keepPolice;
        sim.services().standDown();
        run(sim, 20.0f);
    }

    std::printf("A police dog loses the trail at the water and at a car:\n");
    {
        g_heard.clear();
        sim.services().scent().clear();
        const int keepPolice = sim.services().maxPolice;
        sim.services().maxPolice = 0;
        const glm::vec3 start = sim.player().feet();
        sim.reportPlayer(2);
        layTrail(start, {{0.0f, -50.0f}, {40.0f, 0.0f}}, 2.0f, false, true); // ends where they got into a car
        sim.dropPlayerAt(start.x - 400.0f, start.z + 300.0f, 0.0f);   // long gone
        took = run(sim, 300.0f, [&] { return heard("got into a vehicle") || dogState() == K9Dog::State::Lost; });
        run(sim, 12.0f); // the handler's call can be queued behind other radio traffic
        check(heard("may have got into a vehicle"), "the dog followed the trail to where it ended at a car", took);
        if (!heard("may have got into a vehicle"))
            dogReport();
        sim.services().standDown();
        run(sim, 20.0f);

        g_heard.clear();
        sim.services().scent().clear();
        const glm::vec3 bank = sim.player().feet();
        sim.reportPlayer(2);
        layTrail(bank, {{0.0f, 40.0f}, {35.0f, 0.0f}}, 2.0f, true, false); // waded through water halfway
        sim.dropPlayerAt(bank.x + 500.0f, bank.z - 350.0f, 0.0f);
        took = run(sim, 300.0f, [&] { return heard("water's edge"); });
        check(heard("water's edge"), "and lost it where the suspect went into the water", took);
        if (!heard("water's edge"))
            dogReport();
        sim.services().maxPolice = keepPolice;
        sim.services().standDown();
        run(sim, 20.0f);
    }

    std::printf("A fake 911 call pulls cars away from the real job:\n");
    {
        g_heard.clear();
        sim.services().standDown();
        auto allHome = [&] {
            for (const auto& u : sim.services().units())
                if (u->kind == UnitKind::Police)
                    return false;
            return true;
        };
        run(sim, 400.0f, allHome);
        // Payphones stand on the corners.
        int phones = 0;
        std::vector<glm::vec3> phoneAt;
        {
            const glm::vec3 f = sim.player().feet();
            std::vector<StreetProp> props;
            for (int dz = -3; dz <= 3; ++dz)
                for (int dx = -3; dx <= 3; ++dx)
                    streetPropsForBlock(*world, world->blockX(f.x) + dx, world->blockZ(f.z) + dz, props);
            for (const StreetProp& p : props)
                if (p.kind == StreetPropKind::Payphone) {
                    ++phones;
                    const float d = glm::length(glm::vec2(p.position.x - f.x, p.position.z - f.z));
                    if (d > 120.0f && d < 400.0f)
                        phoneAt.push_back(p.position);
                }
        }
        check(phones >= 3, "there are payphones on the corners around", float(phones));
        auto firstEta = [&]() {
            float eta = -1.0f;
            for (const auto& u : sim.services().units())
                if (u->kind == UnitKind::Police && !u->k9 && u->incident == 0 && u->phase != ServiceUnit::Phase::Returning)
                    eta = eta < 0.0f ? u->eta : std::min(eta, u->eta);
            return eta;
        };
        const glm::vec3 job = sim.player().feet();
        // How quickly the police get to a job here normally.
        sim.reportPlayer(2);
        run(sim, 1.0f);
        const float usual = firstEta();
        sim.services().standDown();
        run(sim, 400.0f, allHome);
        // Now three calls from payphones a few blocks off first.
        const int freeBefore = sim.services().freeUnits(*world, UnitKind::Police);
        while (phoneAt.size() < 3) // (not enough phones near: any corner will do)
            phoneAt.push_back(job + glm::vec3(180.0f + 40.0f * float(phoneAt.size()), 0.0f, -150.0f));
        for (int k = 0; k < 3; ++k)
            sim.services().hoaxCall(*world, phoneAt[size_t(k)], sim.time());
        run(sim, 5.0f);
        check(heard("shots fired"), "dispatch put the fake shots-fired call out", 0);
        const int tied = freeBefore - sim.services().freeUnits(*world, UnitKind::Police);
        check(tied >= 6, "and sent cars to it", float(tied));
        sim.reportPlayer(2);
        run(sim, 1.0f);
        const float slower = firstEta();
        // (usual is -1 when no car took the job; 0 is a real answer: a car on another job was already beside
        // him. On Linux CI one was, out at a collision there, since PR 395's fight change shifted the street.)
        check(usual >= 0.0f && slower > usual + 5.0f, "the real job then waited longer for a car (seconds, usual vs now)", slower - usual);
        std::printf("    first car's ETA: %.0f s usually, %.0f s with the decoys out\n", usual, slower);
        sim.services().standDown();
        took = run(sim, 240.0f, [&] { return heard("unfounded") || heard("bogus"); });
        check(heard("unfounded") || heard("bogus"), "the cars found nothing and cleared the fake call", took);
        if (!heard("unfounded") && !heard("bogus"))
            for (const auto& u : sim.services().units())
                std::printf("    %s: phase %d for %.0f s, incident %u, crew out %d\n", EmergencyServices::callsign(*u).c_str(), int(u->phase),
                            u->phaseTime, u->incident, int(u->crewOut));
        // The same phone again: dispatch smells a rat.
        g_heard.clear();
        const glm::vec3 phone = phoneAt[0];
        sim.services().hoaxCall(*world, phone, sim.time());
        const std::string third = sim.services().hoaxCall(*world, phone, sim.time());
        run(sim, 3.0f);
        check(third.find("isn't biting") != std::string::npos, "the third call from one phone gets nobody", 0);
        sim.services().standDown();
        run(sim, 20.0f);
    }

    std::printf("The 911 room goes off the air:\n");
    {
        g_heard.clear();
        sim.services().standDown();
        run(sim, 20.0f);
        auto hunting = [&]() {
            int n = 0;
            for (const auto& u : sim.services().units())
                n += u->kind == UnitKind::Police && !u->k9 && u->incident == 0 && u->phase != ServiceUnit::Phase::Returning ? 1 : 0;
            return n;
        };
        const float keepBackup = sim.services().backupAfter;
        sim.services().backupAfter = 60.0f;
        DispatchDesk dark;
        dark.known = true;
        dark.dispatchers = 0; // choked out, both of them
        sim.services().setDispatchDesk(dark);
        run(sim, 1.0f);
        check(sim.services().dispatchMode() == DispatchMode::Down, "with nobody at the consoles, dispatch is down", 0);
        const int before = hunting();
        const glm::vec3 f = sim.player().feet();
        sim.reportPlayer(2);
        sim.dropPlayerAt(f.x - 700.0f, f.z + 500.0f, 0.0f); // somewhere nobody's looking
        run(sim, 40.0f);
        check(sim.services().heldCalls() >= 1, "the 911 call rang out (held, nobody answering)", float(sim.services().heldCalls()));
        check(hunting() <= before, "and nobody new was sent", float(hunting()));
        check(sim.services().wanted().stars() == 0, "so no wanted level yet", float(sim.services().wanted().stars()));
        took = run(sim, 60.0f, [&] { return sim.services().dispatchMode() == DispatchMode::Backup; });
        check(sim.services().dispatchMode() == DispatchMode::Backup, "the county took over the radio", took);
        took = run(sim, 60.0f, [&] { return sim.services().wanted().active(); });
        check(sim.services().wanted().active(), "and worked through the held call", took);
        check(heard("County:"), "in the county dispatcher's voice", took);
        sim.services().setDispatchDesk(DispatchDesk{});
        run(sim, 20.0f, [&] { return heard("back on the air") || heard("back up"); });
        check(sim.services().dispatchMode() == DispatchMode::Normal && (heard("back on the air") || heard("dispatch is back up")), "a relief shift brought Shy Town dispatch back", 0);
        sim.services().backupAfter = keepBackup;
        sim.services().standDown();
        run(sim, 20.0f);
    }

    std::printf("A cruiser someone else drives flashes its own bar:\n");
    {
        int model = -1;
        for (size_t i = 0; i < carCatalogue().size() && model < 0; ++i)
            if (carCatalogue()[i].livery == Livery::Police && !carCatalogue()[i].hidden && sim.carModels()[i].hasLightBar)
                model = int(i);
        check(model >= 0, "a police car with a light bar in the catalogue", model);
        const glm::vec3 me = sim.player().feet();
        Car* cruiser = model >= 0 ? sim.cars().spawn(model, 0, me + glm::vec3(6.0f, 0.5f, 0.0f), 0.0f) : nullptr;
        auto shows = [&](bool& on) {
            for (const BarredVehicle& b : barredVehicles(sim))
                if (b.car == cruiser) {
                    on = b.on;
                    return true;
                }
            return false;
        };
        bool on = false;
        check(cruiser && !shows(on), "parked with its lights off, no bar flashes", 0);
        if (cruiser) {
            cruiser->controls.command(vehicles::Command::SirenLightsOnly);
            const bool lit = shows(on) && on;
            check(lit, "lights on: its own bar flashes", lit);
            cruiser->controls.command(vehicles::Command::SirenLightsOnly);
            check(!cruiser->controls.emergencyLights() && !shows(on), "and off again", 0);
            sim.cars().remove(cruiser);
        }
        uint32_t beats = 0, units = 0;
        std::vector<uint32_t> seen;
        for (const BarredVehicle& b : barredVehicles(sim))
            if (b.agent) {
                ++units;
                if (std::find(seen.begin(), seen.end(), b.beat) == seen.end())
                    seen.push_back(b.beat), ++beats;
            }
        check(beats == units, "every unit out flashes on its own beat", units);
    }

    std::printf("A suspect who gets away:\n");
    g_heard.clear();
    sim.services().standDown();
    sim.reportPlayer(2);
    const int startStars = sim.services().wanted().stars();
    // Somewhere quiet, a long way off, the same spot every run (not relative
    // to wherever the earlier scenes left the player, which shifts with any
    // change to how fights and chases play out).
    std::printf("    (last seen at %.0f %.0f)\n", double(sim.player().feet().x), double(sim.player().feet().z));
    sim.dropPlayerAt(home.x + 1400.0f, home.z - 900.0f, 0.0f);
    took = run(sim, 360.0f, [&] { return sim.services().wanted().stars() == 0; });
    check(startStars >= 2, "the call raised the wanted level", startStars);
    check(sim.services().wanted().stars() == 0, "the police lost them and the stars went", took);

    const double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("%s (%.0f s game time in %.0f s)\n", g_failures ? "SOME CHECKS FAILED" : "All checks passed",
                double(sim.time()), wall);
    return g_failures ? 1 : 0;
}
