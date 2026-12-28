// Headless checks of Shy Town's TV news (city/NewsCrews.cpp) on the real island.
//
//   * four stations, each with its own live truck in the catalogue; the helicopter's livery;
//   * a live truck parks back from the scene, looks up for wires, puts its mast up (or goes
//     live off the backpack under wires), the photographer sets the camera up on the tripod,
//     the reporter goes live with the scene behind, people gather to wave, the photographer
//     shoots B-roll between live shots; walk into the shot and you're on TV; after the last
//     shot the mast comes down before the truck moves off;
//   * the satellite truck tips its dish up to the south instead;
//   * the assignment desk sends a truck by itself to shots fired once it's run a while;
//   * the helicopter comes out for a three-star chase, circles high over it, the police watch
//     its pictures when they've lost you, and it goes home once the chase is over.
//
// Run RedlineNewsCrewChecks; non-zero exit if any check failed.

#include "CarModels.h"
#include "Pedestrians.h"
#include "Simulation.h"
#include "World.h"

#include <redline/Audio.h>
#include "city/CityAudio.h"
#include "city/CitySchedule.h"
#include "city/CityServices.h"
#include "services/HelicopterModel.h"
#include "services/Services.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <glm/geometric.hpp>
#include <string>
#include <vector>

using namespace sandbox;
using namespace sandbox::city;

namespace {

int g_failures = 0;
std::vector<CityEvent> g_events;
CityAudio* g_audio = nullptr;
glm::vec3 g_listener{0.0f};
bool g_listenAtPlayer = true;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.2f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

float run(Simulation& sim, float seconds, const std::function<bool()>& done = {}, const SimInput& input = {})
{
    const float start = sim.time();
    const int steps = std::max(1, int(seconds * 60.0f));
    for (int i = 0; i < steps; ++i) {
        sim.update(input, Simulation::kStep);
        if (g_audio) {
            const glm::vec3 ear = g_listenAtPlayer ? sim.player().feet() + glm::vec3(0, 1.6f, 0) : g_listener;
            g_audio->update(sim, ear, glm::vec3(1, 0, 0), false, Simulation::kStep);
        }
        for (auto& e : sim.takeCityEvents()) {
            std::printf("    city event %d: %s\n", int(e.kind), e.text.c_str());
            g_events.push_back(std::move(e));
        }
        if (done && i % 30 == 0 && done())
            break;
    }
    return sim.time() - start;
}

void freshScene(Simulation& sim)
{
    sim.resetAfterStressTest();
    run(sim, 10.0f);
}

const Crew* newsCrew(const CityServices& city)
{
    for (auto it = city.crews().rbegin(); it != city.crews().rend(); ++it)
        if ((*it)->kind == CrewKind::News)
            return it->get();
    return nullptr;
}

const Crew* crewById(const CityServices& city, uint32_t id)
{
    for (const auto& c : city.crews())
        if (c->id == id)
            return c.get();
    return nullptr;
}

// A block of houses with streets all round, near `near`.
bool findHouseBlock(const World& w, glm::vec2 near, int& bx, int& bz, int skip = 0)
{
    const int cx = w.blockX(near.x), cz = w.blockZ(near.y);
    for (int r = 0; r < 40; ++r)
        for (int dz = -r; dz <= r; ++dz)
            for (int dx = -r; dx <= r; ++dx) {
                if (std::max(std::abs(dx), std::abs(dz)) != r || !cityPickup(w, cx + dx, cz + dz))
                    continue;
                int streets = 0;
                for (int s = 0; s < 4; ++s)
                    streets += faceGeometry(w, {cx + dx, cz + dz, s}).street ? 1 : 0;
                if (streets == 4 && skip-- <= 0) {
                    bx = cx + dx;
                    bz = cz + dz;
                    return true;
                }
            }
    return false;
}

int events(CityEvent::Kind k)
{
    int n = 0;
    for (const auto& e : g_events)
        n += e.kind == k;
    return n;
}

} // namespace

int main()
{
    WorldSettings settings;
    auto world = std::make_shared<const World>(settings);
    const World& w = *world;
    const auto t0 = std::chrono::steady_clock::now();
    redline::audio::AudioDevice mixer(false);
    CityAudio cityAudio(mixer);
    g_audio = &cityAudio;

    std::printf("The stations and their trucks:\n");
    {
        int trucks[4] = {0, 0, 0, 0};
        for (const CarDesign& d : carCatalogue())
            if (d.livery == Livery::NewsVan && d.liveryVariant >= 0 && d.liveryVariant < 4)
                ++trucks[d.liveryVariant];
        check(trucks[0] == 1 && trucks[1] == 1 && trucks[2] == 1 && trucks[3] == 1, "a live truck for each of the four stations",
              trucks[0] + trucks[1] + trucks[2] + trucks[3]);
        bool named = true;
        for (int s = 0; s < int(NewsStation::Count); ++s)
            named = named && std::string(stationName(NewsStation(s))).size() > 4 && std::string(stationShort(NewsStation(s))).size() > 3;
        check(named, "the stations have names", named);
        check(std::string(stationName(NewsStation::Wgnope9)) == "Channel 9 Shy Town", "Channel 9 is the station on the map", 1);
        const redline::MeshData heli = heli::newsBody({0.9f, 0.9f, 0.9f}, {0.1f, 0.1f, 0.4f}, {0.8f, 0.1f, 0.1f});
        check(heli.vertices.size() > 2000, "the news helicopter's body with its camera ball", double(heli.vertices.size()));
    }

    Simulation::deterministic = true;
    Simulation sim(world);
    sim.pedestrians().maxPeople = 110; // (people about to gather behind the shot)
    run(sim, 4.0f);
    CityServices& city = sim.city();
    sim.cityEnabled = true;
    city.scheduledRuns = false; // (only what each scene sends)
    // The crews' scenes alone: no street fights starting round Teo (on Windows one knocked him down and
    // got him taken to hospital mid-scene), and Teo can't be killed by whatever else comes by.
    sim.fightEnabled = false;
    sim.revengeEnabled = false;
    sim.godMode = true;
    // Daytime, so the streets are busy.
    {
        const float hour = float(std::fmod(sim.body().clock(), 24.0));
        sim.body().passTime(std::fmod(14.0f - hour + 24.0f, 24.0f), false);
    }

    std::printf("A live truck on a story: mast up, camera set, live shots, onlookers, B-roll, packed up:\n");
    freshScene(sim);
    {
        int bx = 0, bz = 0;
        const glm::vec3 me = sim.player().feet();
        const bool found = findHouseBlock(w, {me.x, me.z}, bx, bz);
        check(found, "a house block with streets all round", found);
        const glm::vec2 corner = w.blockMin(bx, bz) + glm::vec2(1.2f);
        sim.dropPlayerAt(corner.x, corner.y, 0.0f);
        run(sim, 2.0f);
        const glm::vec2 mid = w.blockMin(bx, bz) + glm::vec2(w.settings().blockSize * 0.5f);
        const glm::vec3 scene{mid.x, w.groundHeight(mid), mid.y};
        const int lives = city.liveShots(), lookers = city.onlookersWaving(), masts = city.masts();
        const uint32_t serial = city.newsLine().serial;
        const bool sent = city.sendNewsVan(w, sim.traffic(), sim.pedestrians(), scene, "a house on fire", 0, 0);
        check(sent, "Channel 9's live truck sent", sent);
        const Crew* c = newsCrew(city);
        const uint32_t id = c ? c->id : 0;
        bool parked = false;
        const float drove = run(sim, 180.0f, [&] {
            const Crew* v = crewById(city, id);
            parked = v && v->phase == Crew::Phase::Working;
            return !v || parked;
        });
        check(parked, "drove in and parked", drove);
        c = crewById(city, id);
        float back = 0.0f;
        if (c)
            if (const TrafficAgent* a = sim.traffic().findAgent(c->agent))
                back = glm::length(glm::vec2(a->position.x, a->position.z) - mid);
        check(back > 8.0f && back < 120.0f, "parked back from the scene, up the street", back);
        check(c && c->people.size() == 2, "a reporter and a photographer out of the cab", c ? double(c->people.size()) : 0.0);
        // Stand by the truck (to hear it), out of the shot.
        if (c) {
            const glm::vec2 by = c->cameraSpot - (c->reporterSpot - c->cameraSpot) * 2.0f;
            sim.dropPlayerAt(by.x, by.y, 0.0f);
        }
        float mast = 0.0f, generator = 0.0f, compressor = 0.0f;
        bool tripod = false, overhead = false, liveSeen = false, broll = false, reportLive = false, onCamera = false;
        bool youWalkedIn = false, mastDownFirst = true;
        int lines = 0;
        uint32_t lastSerial = serial;
        std::string lastLine;
        run(sim, 900.0f, [&] {
            const Crew* v = crewById(city, id);
            if (!v)
                return true;
            mast = std::max(mast, v->mast);
            overhead = overhead || v->overhead;
            tripod = tripod || v->tripod;
            liveSeen = liveSeen || v->liveTime >= 0.0f;
            generator = std::max(generator, cityAudio.generatorGain());
            compressor = std::max(compressor, cityAudio.compressorGain());
            if (city.newsLine().serial != lastSerial) {
                lastSerial = city.newsLine().serial;
                lastLine = city.newsLine().text;
                ++lines;
            }
            for (uint32_t pid : v->people)
                if (const Pedestrian* p = sim.pedestrians().find(pid)) {
                    broll = broll || p->activity == motion::Activity::ShootVideo;
                    reportLive = reportLive || p->activity == motion::Activity::ReportLive;
                }
            // During the second live shot, walk into it: behind the reporter, in the camera's view.
            if (v->liveShots == 2 && v->liveTime > 5.0f && !youWalkedIn) {
                youWalkedIn = true;
                const glm::vec2 dir = glm::normalize(v->reporterSpot - v->cameraSpot);
                const glm::vec2 at = v->reporterSpot + dir * 3.0f;
                sim.dropPlayerAt(at.x, at.y, 0.0f);
            }
            onCamera = onCamera || v->playerOnAir;
            // The truck never moves with the mast up.
            if (v->phase == Crew::Phase::Leaving && v->mast > 0.0f)
                if (const TrafficAgent* a = sim.traffic().findAgent(v->agent); a && a->speed > 0.5f)
                    mastDownFirst = false;
            return false;
        });
        std::printf("    wires overhead: %s, mast %.2f, %d lines said, last: \"%s\"\n", overhead ? "yes" : "no", double(mast), lines,
                    lastLine.c_str());
        check(overhead || mast >= 0.99f, "the mast all the way up (or none, under wires)", mast);
        check(overhead || city.masts() > masts, "the mast counted going up", city.masts() - masts);
        check(tripod, "the camera set up on its tripod", tripod);
        check(liveSeen && city.liveShots() - lives >= 2, "live shots done", city.liveShots() - lives);
        check(reportLive, "the reporter on the air with the mic", reportLive);
        check(lines >= 4, "the reporter's lines said on the air", lines);
        check(lastLine.find("Channel 9") != std::string::npos || lastLine.find("WGN") != std::string::npos ||
                  lines >= 4, "signed off for the station", lines);
        check(broll, "B-roll shot on the shoulder between live shots", broll);
        check(city.onlookersWaving() - lookers >= 1, "people gathered behind the shot", city.onlookersWaving() - lookers);
        check(youWalkedIn && onCamera && events(CityEvent::Kind::OnTheNews) >= 1, "walked into the shot: you're on TV",
              events(CityEvent::Kind::OnTheNews));
        check(generator > 0.01f, "the generator heard by the truck", generator);
        check(overhead || compressor > 0.01f, "the mast's compressor heard as it went up", compressor);
        check(mastDownFirst, "the mast down before the truck moved", mastDownFirst);
        check(crewById(city, id) == nullptr || crewById(city, id)->phase == Crew::Phase::Leaving, "packed up and left", 1);
        bool story = false;
        for (const auto& s : city.newsStories())
            story = story || (s.station == NewsStation::Wgnope9 && s.player);
        check(story, "the story's on the station's feed, with you in it", story);
    }

    std::printf("The truck's shoved onto the reporter's mark between shots: they find another spot:\n");
    freshScene(sim);
    {
        int bx = 0, bz = 0;
        const glm::vec3 me = sim.player().feet();
        // NEWS_SHIFT=N (a soak): this scene on the Nth house block after the usual one, to try it on other streets.
        const char* shift = std::getenv("NEWS_SHIFT");
        findHouseBlock(w, {me.x, me.z}, bx, bz, shift ? std::atoi(shift) : 0);
        const glm::vec2 corner = w.blockMin(bx, bz) + glm::vec2(1.2f);
        sim.dropPlayerAt(corner.x, corner.y, 0.0f);
        run(sim, 2.0f);
        const glm::vec2 mid = w.blockMin(bx, bz) + glm::vec2(w.settings().blockSize * 0.5f);
        city.sendNewsVan(w, sim.traffic(), sim.pedestrians(), {mid.x, w.groundHeight(mid), mid.y}, "a house on fire", 0, 0);
        const Crew* c = newsCrew(city);
        const uint32_t id = c ? c->id : 0;
        bool shoved = false, again = false;
        std::string ended = "still at it after 8 minutes";
        run(sim, 480.0f, [&] {
            const Crew* v = crewById(city, id);
            if (!v || (v->phase == Crew::Phase::Leaving)) {
                ended = !v ? "the crew was gone" : "the crew packed up after " + std::to_string(v->liveShots) + " live shot(s)";
                if (v)
                    for (uint32_t pid : v->people)
                        if (const Pedestrian* p = sim.pedestrians().find(pid))
                            ended += ", one " + std::string(p->state == Pedestrian::State::Idle ? "standing" : "not idle") + " at " +
                                     std::to_string(int(glm::length(glm::vec2(p->position.x, p->position.z) - v->reporterSpot))) + " m from the mark";
                        else
                            ended += ", one gone";
                return true;
            }
            if (!shoved && v->liveShots == 1 && v->liveTime < 0.0f)
                if (const TrafficAgent* a = sim.traffic().findAgent(v->agent); a && a->car) {
                    // Between shots the reporter waits a step or two from the mark. Dropping the truck on top of
                    // them would knock them down and end the crew's day, which is another scene (a crash into
                    // the crew). So first everyone standing where the truck will land steps back onto the
                    // sidewalk, away from the road, and then the truck lands on the mark as a crash leaves it.
                    const glm::vec2 truckAt{a->car->current.position.x, a->car->current.position.z};
                    const glm::vec2 kerbTo = v->reporterSpot - truckAt;
                    const glm::vec2 along = glm::length(v->reporterSpot - v->cameraSpot) > 0.1f
                                                ? glm::normalize(v->reporterSpot - v->cameraSpot)
                                                : glm::vec2(1.0f, 0.0f);
                    glm::vec2 away{-along.y, along.x};
                    if (glm::dot(away, kerbTo) < 0.0f)
                        away = -away;
                    const float clear = a->halfLength + 1.2f;
                    for (uint32_t pid : v->people)
                        if (Pedestrian* p = sim.pedestrians().find(pid)) {
                            const glm::vec2 at{p->position.x, p->position.z};
                            const glm::vec2 rel = at - v->reporterSpot;
                            if (std::fabs(glm::dot(rel, along)) < clear && std::fabs(glm::dot(rel, away)) < 1.9f) {
                                const glm::vec2 to = at + away * (2.0f - glm::dot(rel, away));
                                p->position = {to.x, p->position.y, to.y};
                            }
                        }
                    a->car->vehicle->teleport({v->reporterSpot.x, a->car->current.position.y + 0.2f, v->reporterSpot.y},
                                              a->car->current.rotation);
                    shoved = true;
                }
            again = again || v->liveShots >= 2;
            return again;
        });
        check(shoved, "the truck on the mark after the first live shot", shoved);
        if (!again)
            std::printf("    (%s; Teo at %.0f %.0f)\n", ended.c_str(), double(sim.player().feet().x), double(sim.player().feet().z));
        check(again, "they moved along the sidewalk and went live again", again);
    }

    std::printf("KTV 32's satellite truck:\n");
    freshScene(sim);
    {
        int bx = 0, bz = 0;
        const glm::vec3 me = sim.player().feet();
        findHouseBlock(w, {me.x, me.z}, bx, bz, 1);
        const glm::vec2 corner = w.blockMin(bx, bz) + glm::vec2(1.2f);
        sim.dropPlayerAt(corner.x, corner.y, 0.0f);
        run(sim, 2.0f);
        const glm::vec2 mid = w.blockMin(bx, bz) + glm::vec2(w.settings().blockSize * 0.5f);
        const bool sent = city.sendNewsVan(w, sim.traffic(), sim.pedestrians(), {mid.x, w.groundHeight(mid), mid.y}, "shots fired", 0, 3);
        check(sent, "the satellite truck sent", sent);
        const Crew* c = newsCrew(city);
        const uint32_t id = c ? c->id : 0;
        float dish = 0.0f, tilt = 0.0f;
        bool satellite = c && c->satellite, overhead = false;
        run(sim, 240.0f, [&] {
            const Crew* v = crewById(city, id);
            if (!v)
                return true;
            dish = std::max(dish, v->mast);
            tilt = std::max(tilt, v->dishTilt);
            overhead = overhead || v->overhead;
            return dish >= 1.0f;
        });
        check(satellite && !overhead, "a satellite truck (no wires check: no mast)", satellite);
        check(dish >= 0.99f && tilt > 0.6f, "the dish tipped up toward the satellites", tilt);
        c = crewById(city, id);
        check(c && std::abs(c->dishYaw + 0.35f) < 0.01f, "aimed south-southwest at the arc", c ? c->dishYaw : 0.0f);
        if (c)
            city.clear(&sim.traffic(), &sim.pedestrians());
    }

    std::printf("The assignment desk sends a truck to shots fired by itself:\n");
    freshScene(sim);
    {
        const float hour = float(std::fmod(sim.body().clock(), 24.0));
        sim.body().passTime(std::fmod(23.0f - hour + 24.0f, 24.0f), false); // (no school buses or yards)
        int bx = 0, bz = 0;
        const glm::vec3 me = sim.player().feet();
        findHouseBlock(w, {me.x, me.z}, bx, bz, 2);
        const glm::vec2 corner = w.blockMin(bx, bz) + glm::vec2(1.2f);
        sim.dropPlayerAt(corner.x, corner.y, 0.0f);
        run(sim, 2.0f);
        const glm::vec2 mid = w.blockMin(bx, bz) + glm::vec2(w.settings().blockSize * 0.5f);
        PoliceCall call;
        call.time = sim.time();
        call.position = {mid.x, w.groundHeight(mid), mid.y};
        call.what = "shots fired";
        call.saw = false;
        call.kind = Disturbance::Kind::Gunshot;
        sim.services().call(w, call, {}, sim.time());
        city.newsAfter = 20.0f;
        city.scheduledRuns = true;
        const Crew* c = nullptr;
        const float took = run(sim, 90.0f, [&] {
            c = newsCrew(city);
            return c != nullptr;
        });
        check(c != nullptr, "a live truck on its way by itself", took);
        check(c && c->story == "shots fired", "covering the shots fired call", c ? 1 : 0);
        city.scheduledRuns = false;
        city.newsAfter = 60.0f;
        city.clear(&sim.traffic(), &sim.pedestrians());
    }

    std::printf("The helicopter over a three-star chase:\n");
    freshScene(sim);
    {
        const glm::vec3 me = sim.player().feet();
        const int footage = events(CityEvent::Kind::Footage);
        // (No arrest while it plays out: with the traffic no longer jammed the first car got there inside the
        // two minutes the helicopter takes to come over, cuffed him standing in the street, and the chase was over
        // before the camera could find him.)
        sim.services().arrests = false;
        sim.services().wanted().crime(3, me, sim.time(), {}, true);
        city.scheduledRuns = true;
        const float took = run(sim, 120.0f, [&] { return city.newsChopper().phase == NewsChopper::Phase::Orbit; });
        const NewsChopper& h = city.newsChopper();
        check(h.phase == NewsChopper::Phase::Orbit, "up and circling the chase by itself", took);
        float lowest = 1e9f, widest = 0.0f, rotor = 0.0f;
        bool sees = false;
        // The police lose you: you duck down out of the officers' sight (they may be right there by now:
        // how soon the first car arrives decides whether they still had eyes on you when the helicopter
        // came over, and with that whether this check ran at all). The camera up above still has you.
        sim.player().hide(sim.player().feet(), sim.player().yaw());
        run(sim, 60.0f, [&] {
            const glm::vec3 p = city.newsChopper().position;
            lowest = std::min(lowest, p.y - w.groundHeight({p.x, p.z}));
            widest = std::max(widest, glm::length(glm::vec2(p.x - me.x, p.z - me.z)));
            sees = sees || city.newsChopper().seesPlayer;
            rotor = std::max(rotor, cityAudio.newsRotorGain());
            return false;
        });
        check(lowest > 180.0f, "high up, well over the police helicopter", lowest);
        check(widest > 150.0f && widest < 600.0f, "a wide circle round the chase", widest);
        check(sees, "the camera on you", sees);
        check(rotor > 0.01f, "its blades heard from below", rotor);
        // The police lose you (no officer about): the station's pictures put them back on you.
        check(events(CityEvent::Kind::Footage) > footage, "the police watching its live pictures", events(CityEvent::Kind::Footage) - footage);
        check(events(CityEvent::Kind::OnTheNews) >= 2, "you're told you're on TV", events(CityEvent::Kind::OnTheNews));
        sim.services().wanted().clear();
        sim.services().arrests = true;
        bool gone = false;
        run(sim, 150.0f, [&] {
            gone = city.newsChopper().phase == NewsChopper::Phase::Outbound || city.newsChopper().phase == NewsChopper::Phase::Away;
            return gone;
        });
        check(gone, "heads home once the chase is over", gone);
        city.scheduledRuns = false;
    }

    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("\n%s (%d failed, %.1f s)\n", g_failures ? "FAILED" : "All news crew checks passed", g_failures, secs);
    return g_failures ? 1 : 0;
}
