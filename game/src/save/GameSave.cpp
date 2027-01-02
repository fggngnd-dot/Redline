#include "save/GameSave.h"

#include "Simulation.h"
#include "city/CityServices.h"
#include "investigation/Cases.h"
#include "memory/Memory.h"
#include "phone/Phone.h"
#include "places/PlaceSystem.h"
#include "save/Stats.h"
#include "story/StoryState.h"
#include "weather/Seasons.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <ctime>
#include <memory>
#include <iomanip>
#include <sstream>

#ifndef REDLINE_BUILD_COMMIT
#define REDLINE_BUILD_COMMIT "unknown"
#endif

namespace sandbox::save {

std::string buildName() { return std::string("redline ") + REDLINE_BUILD_COMMIT; }

std::vector<std::pair<std::string, std::string>> makeMeta(const std::string& place, const std::string& progress,
                                                          const SessionState& session, int cash)
{
    const auto now = std::chrono::system_clock::now();
    const std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm local{};
#if defined(_WIN32)
    localtime_s(&local, &t);
#else
    localtime_r(&t, &local);
#endif
    char when[32];
    std::strftime(when, sizeof when, "%Y-%m-%d %H:%M", &local);
    std::ostringstream play;
    play << session.playSeconds;
    return {
        {"place", place},
        {"when", when},
        {"stamp", std::to_string((long long)t)},
        {"playtime", play.str()},
        {"progress", progress},
        {"cash", std::to_string(cash)},
        {"saves", std::to_string(session.saveCount)},
        {"build", buildName()},
    };
}

namespace {

// What the player block read, applied once every block is in (the world
// has to be back before Teo is dropped into it).
struct PendingPlayer {
    bool have = false;
    glm::vec3 at{0.0f};
    float yaw = 0.0f, health = 100.0f;
    int holding = 0;
    // The car Teo was in, or left on the street: it's waiting where it was.
    bool haveCar = false;
    int carModel = 0;
    uint32_t carPaint = 0;
    glm::vec3 carAt{0.0f};
    float carYaw = 0.0f, carDamage = 0.0f;
    double carMiles = -1.0; // (saves before the odometer: none)
};

} // namespace

void registerGameSections(SaveRegistry& reg, const GameRefs& refs)
{
    Simulation& sim = *refs.sim;
    story::StoryState& story = *refs.story;
    SessionState* session = refs.session;
    auto places = refs.places;

    // --- clock ------------------------------------------------------------
    {
        SectionHooks h;
        h.key = "clock";
        h.version = 1;
        h.order = order::Clock;
        h.write = [&sim, session](std::ostream& f) {
            f << "clock " << (session ? session->timeOfDay : 0) << " " << sim.time() << "\n";
            if (session)
                f << "played " << session->playSeconds << " " << session->saveCount << "\n";
        };
        h.read = [&sim, session](const std::string& line, int) {
            std::istringstream s(line);
            std::string what;
            s >> what;
            if (what == "clock") {
                int tod = 0;
                float t = 0.0f;
                if (s >> tod >> t) {
                    sim.setTime(t);
                    if (session)
                        session->timeOfDay = std::clamp(tod, 0, 3);
                }
                return true;
            }
            if (what == "played") {
                if (session)
                    s >> session->playSeconds >> session->saveCount;
                return true;
            }
            if (what == "meta") { // an old flat save's play time
                std::string key;
                s >> key;
                if (key == "playtime" && session)
                    s >> session->playSeconds;
                return key == "playtime";
            }
            return false;
        };
        h.reset = [session] {
            if (session) {
                session->playSeconds = 0.0f;
                session->saveCount = 0;
            }
        };
        reg.add(std::move(h));
    }

    // --- the world ----------------------------------------------------------
    // Load order inside the world follows the old flat file's, which every
    // system's loader was written against: grid, destruction (+ glass),
    // construction, heroes, spans, weather. Construction's rebuild lots are
    // put back on the map after everything is in.
    reg.addLines(
        "grid", 1, 1, [&sim](std::ostream& f) { sim.grid().save(f); },
        [&sim](const std::string& l, int) { return sim.grid().loadLine(l); }, {}, order::World + 10);
    reg.addLines(
        "destruction", 1, 1, [&sim](std::ostream& f) { sim.destruction().save(f); },
        [&sim](const std::string& l, int) { return sim.destruction().loadLine(l); },
        [&sim] { sim.destruction().clear(true); }, order::World + 20);
    reg.addLines(
        "fuel", 1, 1, [&sim](std::ostream& f) { sim.fuel().save(f); },
        [&sim](const std::string& l, int) { return sim.fuel().loadLine(l); }, [&sim] { sim.fuel().clear(); },
        order::World + 30);
    reg.addLines(
        "reactor", 1, 1, [&sim](std::ostream& f) { sim.reactor().save(f); },
        [&sim](const std::string& l, int) { return sim.reactor().loadLine(l); }, [&sim] { sim.reactor().clear(); },
        order::World + 40);
    {
        SectionHooks h;
        h.key = "construction";
        h.order = order::World + 50;
        h.write = [&sim](std::ostream& f) { sim.construction().save(f); };
        h.read = [&sim](const std::string& l, int) { return sim.construction().loadLine(l); };
        h.reset = [&sim] { sim.construction().clear(); };
        h.finish = [&sim] { sim.applyConstructionLots(); }; // lots mid-rebuild come off the map again
        reg.add(std::move(h));
    }
    reg.addLines(
        "heroes", 1, 1, [&sim](std::ostream& f) { sim.heroes().save(f); },
        [&sim](const std::string& l, int) { return sim.heroes().loadLine(l); }, [&sim] { sim.heroes().clear(); },
        order::World + 60);
    reg.addLines(
        "spans", 1, 1, [&sim](std::ostream& f) { sim.spans().save(f); },
        [&sim](const std::string& l, int) { return sim.spans().loadLine(l); }, [&sim] { sim.spans().clear(); },
        order::World + 70);
    reg.addLines(
        "weather", 1, 1, [&sim](std::ostream& f) { sim.weather().save(f); },
        [&sim](const std::string& l, int) { return sim.weather().loadLine(l); }, {}, order::World + 80);

    // --- the economy -------------------------------------------------------
    reg.addLines(
        "places", 1, 1,
        [places](std::ostream& f) {
            if (PlaceSystem* p = places())
                p->writeLines(f);
        },
        [places](const std::string& l, int) {
            PlaceSystem* p = places();
            return p && p->readLine(l);
        },
        [places] {
            if (PlaceSystem* p = places()) {
                p->beginLoad();
                p->spend(p->cash());
                p->addCash(PlaceSystem::kStartingCash);
            }
        },
        order::Economy + 10);
    reg.addLines(
        "record", 1, 1, [&sim](std::ostream& f) { sim.services().record().save(f); },
        [&sim](const std::string& l, int) { return sim.services().record().loadLine(l); },
        [&sim] { sim.services().record().clear(); }, order::Economy + 20);

    // --- people ------------------------------------------------------------
    if (phone::Phone* ph = refs.phone)
        reg.addLines(
            "phone", 1, 1, [ph](std::ostream& f) { ph->save(f); },
            [ph](const std::string& l, int) { return ph->loadLine(l); }, {}, order::People + 10);
    reg.addLines(
        "story", 1, 1, [&story](std::ostream& f) { story.save(f); },
        [&story](const std::string& l, int) { return story.loadLine(l); }, [&story] { story.clear(); },
        order::People + 20);
    // What the residents remember of Teo, and the detectives' case files
    // (Living city, PR 165). Reputation is rebuilt from memory; crime-scene
    // tape is never saved. Cases load before their evidence (same block, in order).
    reg.addLines(
        "residents", 1, 1, [&sim](std::ostream& f) { sim.memory().save(f); },
        [&sim](const std::string& l, int) { return sim.memory().loadLine(l); }, [&sim] { sim.memory().clear(); },
        order::People + 40);
    reg.addLines(
        "cases", 1, 1, [&sim](std::ostream& f) { sim.cases().save(f); },
        [&sim](const std::string& l, int) { return sim.cases().loadLine(l); }, [&sim] { sim.cases().clear(); },
        order::People + 45);
    reg.addLines(
        "body", 1, 1, [&sim](std::ostream& f) { sim.body().save(f); },
        [&sim](const std::string& l, int) { return sim.body().loadLine(l); }, [&sim] { sim.body() = body::Body(); },
        order::People + 30);

    // Pelts carried, kills by species, legendary animals (hunting/Hunting.h).
    reg.addLines(
        "hunting", 1, 1, [&sim](std::ostream& f) { sim.hunting().save(f); },
        [&sim](const std::string& l, int) { return sim.hunting().loadLine(l); }, [&sim] { sim.hunting().clearProgress(); },
        order::People + 60);
    // Street events: how each has gone (encounters/Encounters.h).
    reg.addLines(
        "encounters", 1, 1, [&sim](std::ostream& f) { sim.encounters().save(f); },
        [&sim](const std::string& l, int) { return sim.encounters().loadLine(l); },
        [&sim] {
            sim.encounters().clear(&sim);
            sim.encounters().clearTally();
        },
        order::People + 45);
    // Cars of Teo's in the city impound (city/CityServices.h).
    reg.addLines(
        "impound", 1, 1, [&sim](std::ostream& f) { sim.city().saveImpound(f); },
        [&sim](const std::string& l, int) { return sim.city().loadImpoundLine(l); }, [&sim] { sim.city().clearImpound(); },
        order::Economy + 20);
    // The season clock in Fast mode: the day of the year this game started on
    // (otherwise a load would jump to today's real date).
    if (weather::SeasonClock* seasons = refs.seasons)
        reg.addLines(
            "seasons", 1, 1,
            [seasons](std::ostream& f) {
                if (seasons->startDay >= 0.0f)
                    f << "season start " << seasons->startDay << "\n";
            },
            [seasons](const std::string& l, int) {
                if (l.rfind("season start ", 0) != 0)
                    return false;
                try {
                    seasons->startDay = std::clamp(std::stof(l.substr(13)), 0.0f, 365.0f);
                } catch (...) {
                }
                return true;
            },
            [seasons] { seasons->startDay = -1.0f; }, order::Clock + 10);
    // The stats screen's numbers (save/Stats.h).
    reg.addLines(
        "stats", 1, 1, [](std::ostream& f) { stats().save(f); },
        [](const std::string& l, int) { return stats().loadLine(l); }, [] { stats().clear(); }, order::People + 70);

    // Teo's boats: where he left each one (tied up, at anchor), after the player so he can be put
    // back at the helm if he saved there (Simulation::saveBoats).
    {
        SectionHooks h;
        h.key = "boats";
        h.order = order::Player + 10;
        h.write = [&sim](std::ostream& f) { sim.saveBoats(f); };
        h.read = [&sim](const std::string& l, int) { return sim.loadBoatLine(l); };
        h.reset = [&sim] { sim.clearOwnedBoats(); };
        h.finish = [&sim] { sim.finishBoatLoad(); };
        h.readsLegacy = false;
        reg.add(std::move(h));
    }

    // --- the player ----------------------------------------------------------
    {
        auto pending = std::make_shared<PendingPlayer>();
        SectionHooks h;
        h.key = "player";
        h.version = 1;
        h.order = order::Player;
        h.write = [&sim, places](std::ostream& f) {
            // Where Teo stands (in a car: beside it, the way a load always starts on foot).
            const Car* car = sim.playerCar();
            glm::vec3 at = car ? car->current.position : sim.player().feet();
            float yaw = sim.player().yaw();
            if (car) {
                const glm::vec3 fwd = car->current.rotation * glm::vec3(0, 0, 1);
                const glm::vec3 side = car->current.rotation * glm::vec3(1, 0, 0);
                at += side * 2.2f;
                yaw = std::atan2(fwd.x, fwd.z);
            }
            f << "player " << at.x << " " << at.y << " " << at.z << " " << yaw << " " << sim.health() << "\n";
            const combat::Combat& c = sim.combat();
            for (int w = 1; w < combat::kWeaponCount; ++w)
                if (c.owned(combat::WeaponId(w)))
                    f << "weapon " << w << " " << c.magazine(combat::WeaponId(w)) << " " << c.spare(combat::WeaponId(w)) << "\n";
            f << "holding " << int(c.current()) << "\n";
            if (sim.hunting().licence())
                f << "licence 1\n";
            // His car: the one he's in, else the last one he drove if it's still
            // about (not one kept in a garage: the home brings that back).
            const Car* keep = car;
            if (!keep && sim.city().playerCarId() != 0) {
                const PlaceSystem* ps = places ? places() : nullptr;
                for (const auto& c2 : sim.cars().cars())
                    if (c2->id == sim.city().playerCarId() && !c2->traffic && !(ps && ps->keeps(c2->id)) &&
                        glm::length(c2->current.position - sim.player().feet()) < 400.0f)
                        keep = c2.get();
            }
            if (keep && keep->damage < 0.98f) {
                const glm::vec3 fwd = keep->current.rotation * glm::vec3(0, 0, 1);
                f << "car " << keep->model << " " << keep->paintPick << " " << keep->current.position.x << " "
                  << keep->current.position.y << " " << keep->current.position.z << " " << std::atan2(fwd.x, fwd.z) << " "
                  << keep->damage << " " << std::fixed << std::setprecision(1) << keep->miles << std::defaultfloat << std::setprecision(6) << "\n";
            }
        };
        h.read = [&sim, pending](const std::string& line, int) {
            std::istringstream s(line);
            std::string what;
            s >> what;
            if (what == "player") {
                PendingPlayer& p = *pending;
                p.have = bool(s >> p.at.x >> p.at.y >> p.at.z >> p.yaw >> p.health);
                return true;
            }
            if (what == "weapon") {
                int id = 0, mag = 0, spare = 0;
                if ((s >> id >> mag >> spare) && id > 0 && id < combat::kWeaponCount)
                    sim.combat().give(combat::WeaponId(id), mag + spare);
                return true;
            }
            if (what == "holding") {
                s >> pending->holding;
                return true;
            }
            if (what == "licence") {
                sim.hunting().giveLicence();
                return true;
            }
            if (what == "car") {
                PendingPlayer& p = *pending;
                p.haveCar = bool(s >> p.carModel >> p.carPaint >> p.carAt.x >> p.carAt.y >> p.carAt.z >> p.carYaw >> p.carDamage) &&
                            p.carModel >= 0;
                if (!(s >> p.carMiles))
                    p.carMiles = -1.0;
                return true;
            }
            return false;
        };
        h.reset = [&sim, pending] {
            *pending = PendingPlayer{};
            combat::Combat& c = sim.combat();
            for (int w = 1; w < combat::kWeaponCount; ++w)
                c.take(combat::WeaponId(w));
            sim.hunting().takeLicence();
        };
        h.finish = [&sim, pending] {
            combat::Combat& c = sim.combat();
            const int holding = pending->holding;
            if (holding > 0 && holding < combat::kWeaponCount && c.owned(combat::WeaponId(holding)))
                c.select(combat::WeaponId(holding));
            else
                c.select(combat::WeaponId::Fists);
            // No police waiting for you after a load (saving is refused while wanted).
            sim.services().clear(sim.traffic(), sim.pedestrians());
            if (pending->have) {
                sim.dropPlayerAt(pending->at.x, pending->at.z, pending->yaw, pending->at.y + 2.5f);
                sim.changeHealth(std::clamp(pending->health, 10.0f, 100.0f) - sim.health());
            }
            if (pending->haveCar) {
                if (Car* car = sim.cars().spawn(pending->carModel, pending->carPaint, pending->carAt + glm::vec3(0, 0.3f, 0),
                                                pending->carYaw)) {
                    car->damage = std::clamp(pending->carDamage, 0.0f, 1.0f);
                    if (pending->carMiles >= 0.0)
                        car->miles = pending->carMiles;
                    sim.city().setPlayerCar(car->id);
                }
            }
        };
        reg.add(std::move(h));
    }
}

} // namespace sandbox::save
