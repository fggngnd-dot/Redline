#include "Services.h"

#include "Places.h"
#include "../damage/Scene.h"
#include "../Random.h"
#include "../Streets.h"
#include "../vehicles/softbody/CrashSystem.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox {

using namespace redline::physics;
using Task = EmergencyServices::CrewState::Task;

namespace {

constexpr float kPi = 3.14159265f;

glm::vec2 xz(const glm::vec3& v) { return {v.x, v.z}; }
float flatDistance(const glm::vec3& a, const glm::vec3& b) { return glm::length(xz(a) - xz(b)); }

int starsFor(const PoliceCall& c)
{
    using K = Disturbance::Kind;
    switch (c.kind) {
    case K::Gunshot: return 3;
    case K::PersonHit: return 2; // a hit-and-run
    case K::Carjacking: return 2;
    default: return 1;
    }
}

std::string seconds(float s)
{
    char b[32];
    std::snprintf(b, sizeof b, "%d s", int(std::round(s)));
    return b;
}

bool canSee(const PhysicsWorld& physics, const glm::vec3& eye, const glm::vec3& target)
{
    const RayHit hit = physics.castRay(eye, target);
    if (!hit.hit)
        return true;
    return hit.fraction * glm::length(target - eye) > glm::length(target - eye) - 1.2f;
}

} // namespace

EmergencyServices::EmergencyServices(const std::vector<CarModelData>& models, int policeModel, int ambulanceModel, int engineModel)
    : m_models(models), m_policeModel(policeModel), m_ambulanceModel(ambulanceModel), m_engineModel(engineModel)
{
    const int truck = carModelWithLivery(Livery::Army), apc = carModelWithLivery(Livery::ArmyApc);
    m_armyTruckModel = truck >= 0 && truck < int(models.size()) ? truck : policeModel;
    m_armyApcModel = apc >= 0 && apc < int(models.size()) ? apc : m_armyTruckModel;
    m_armyAir.army = true;
    for (size_t i = 0; i < carCatalogue().size() && i < models.size(); ++i)
        if (carCatalogue()[i].aerialLadder)
            m_ladderModel = int(i);
    findDetectiveModel();
}

void EmergencyServices::setCars(int policeModel, int ambulanceModel)
{
    m_policeModel = policeModel;
    m_ambulanceModel = ambulanceModel;
    findDetectiveModel();
}

void EmergencyServices::findDetectiveModel()
{
    // Detectives drive the patrol car's civilian twin: the same body, no light bar, no livery.
    m_detectiveModel = m_policeModel;
    m_policeSuvModel = -1;
    m_policeMarshalModel = -1;
    const auto& designs = carCatalogue();
    if (m_policeModel < 0 || size_t(m_policeModel) >= designs.size())
        return;
    const CarDesign& patrol = designs[size_t(m_policeModel)];
    // Today's patrol (not a period squad car) shares the beat with the Trailmaster Pursuit SUV and the Redfield
    // Marshal (a 2008 police sedan), when their packs are here.
    if (patrol.madeFrom == 0)
        for (size_t i = 0; i < designs.size() && i < m_models.size(); ++i) {
            if (designs[i].hidden)
                continue;
            if (designs[i].slug == "garland-trailmaster-pursuit")
                m_policeSuvModel = int(i);
            else if (designs[i].slug == "redfield-marshal")
                m_policeMarshalModel = int(i);
        }
    for (size_t i = 0; i < designs.size() && i < m_models.size(); ++i) {
        const CarDesign& d = designs[i];
        if (d.livery == Livery::None && d.duty == Livery::None && d.make == patrol.make && d.style == patrol.style &&
            d.madeFrom == patrol.madeFrom && d.twoDoors == patrol.twoDoors) {
            m_detectiveModel = int(i);
            break;
        }
    }
}

int EmergencyServices::modelOf(const ServiceUnit& u) const
{
    if (u.army)
        return u.id % 3 == 0 ? m_armyApcModel : m_armyTruckModel; // one armoured car to two trucks
    if (u.detective)
        return m_detectiveModel;
    if (u.kind == UnitKind::Police && m_policeSuvModel >= 0 && u.id % 3 == 1)
        return m_policeSuvModel; // one SUV to two sedans
    if (u.kind == UnitKind::Police && m_policeMarshalModel >= 0 && u.id % 3 == 2)
        return m_policeMarshalModel; // and of those, the Marshal one
    if (u.ladder && m_ladderModel >= 0)
        return m_ladderModel;
    return u.kind == UnitKind::Police ? m_policeModel : u.kind == UnitKind::Ambulance ? m_ambulanceModel : m_engineModel;
}

void EmergencyServices::clear(TrafficSystem& traffic, PedestrianSystem& people)
{
    for (const auto& u : m_units) {
        traffic.removeAgent(u->agent);
        for (uint32_t id : u->crew)
            people.remove(id);
        if (u->patient)
            people.remove(u->patient);
    }
    m_units.clear();
    m_dogs.clear();
    m_scent.clear();
    m_fires.clear();
    m_structureFires.clear();
    m_incidents.clear();
    m_crew.clear();
    m_downSince.clear();
    m_patients.clear();
    m_wanted.clear();
    m_pendingMessages.clear();
    m_pendingRadio.clear();
    m_radioEditor.clear();
    m_held.clear();
    m_phoneCalls.clear();
    m_vehicleOnAir.clear();
    m_starsOnAir = 0;
    m_detailsOnAir = 0;
    m_complyOnAir = false;
    m_stop = {};
    m_fledActive = false;
    m_plateChecked.clear();
    m_pit = {};
    m_air = {};
    m_airRequest = false;
    m_armyAir = {};
    m_armyAir.army = true;
    m_armyAirRequest = false;
    m_trapRequest = 0;
    m_block = {};
    m_strips.clear();
    m_leaks.clear();
    m_carStillFor = m_doorTimer = 0.0f;
    m_boxedOnAir = -1e9f; // a new chase gets its own "Out of the car!"
}

void EmergencyServices::standDown()
{
    m_wanted.clear();
    m_fledActive = false;
    if (m_stop.active())
        endStop(nullptr, m_time);
    m_complyTimer = m_arrestTimer = m_doorTimer = 0.0f;
    m_boxedOnAir = -1e9f;
    m_block.staged = false;
    endRoadblock(m_time);
    for (Incident& i : m_incidents)
        if (i.type == Incident::Type::Crime)
            i.closed = true;
}

Incident* EmergencyServices::incident(uint32_t id)
{
    for (Incident& i : m_incidents)
        if (i.id == id)
            return &i;
    return nullptr;
}

ServiceUnit* EmergencyServices::unitForAgent(uint32_t agentId)
{
    for (auto& u : m_units)
        if (u->agent == agentId && agentId != 0)
            return u.get();
    return nullptr;
}

const ServiceUnit* EmergencyServices::unitForAgent(uint32_t agentId) const
{
    for (const auto& u : m_units)
        if (u->agent == agentId && agentId != 0)
            return u.get();
    return nullptr;
}

void EmergencyServices::say(ServiceEvents& out, const std::string& text) { out.messages.push_back(text); }

std::string EmergencyServices::callsign(const ServiceUnit& u)
{
    switch (u.kind) {
    case UnitKind::Police: return (u.army ? "Guard " : u.k9 ? "K9 " : "Squad ") + std::to_string(10 + u.id);
    case UnitKind::Ambulance: return "Medic " + std::to_string(u.id);
    case UnitKind::FireEngine: return (u.ladder ? "Truck " : "Engine ") + std::to_string(u.id);
    }
    return "Unit " + std::to_string(u.id);
}

void EmergencyServices::dispatchSays(float when, const std::string& text, bool urgent, bool overlap)
{
    if (m_mode == DispatchMode::Down)
        return; // nobody at the consoles
    RadioLine l;
    l.voice = m_mode == DispatchMode::Backup ? RadioVoice::County : RadioVoice::Dispatcher;
    l.who = m_mode == DispatchMode::Backup ? "County" : "Dispatch";
    l.text = radio::withoutAck(text); // she relays the units herself: no "Copy, Squad 12."
    if (l.text.empty())
        return;
    l.urgent = urgent;
    l.overlap = overlap;
    m_lastRadioAt = std::max(m_lastRadioAt, when);
    m_pendingRadio.push_back({when, l});
}

void EmergencyServices::unitSays(float when, const ServiceUnit& u, const std::string& text, bool urgent, bool overlap)
{
    // vvslov's playtest: one voice on the scanner, the dispatcher's. Paramedics and
    // fire crews work their own channel; police units are retold by her.
    if (u.kind != UnitKind::Police)
        return;
    dispatchSays(when, radio::relayed(callsign(u), text), urgent, overlap);
}

void EmergencyServices::crewDispatch(float when, const ServiceUnit& u, const std::string& text, bool urgent, bool overlap)
{
    if (u.kind == UnitKind::Police)
        dispatchSays(when, text, urgent, overlap);
}

void EmergencyServices::officerRadio(const std::string& text, bool urgent)
{
    for (const auto& u : m_units)
        if (u->kind == UnitKind::Police && u->phase != ServiceUnit::Phase::Dispatched) {
            unitSays(m_time, *u, callsign(*u) + ", " + text, urgent);
            return;
        }
    dispatchSays(m_time, text, urgent);
}

void EmergencyServices::sceneReport(const World& w, const PedestrianSystem& people, const ServiceUnit& u, const Incident* inc,
                                     const PlayerStatus& player, bool manhunt, float time)
{
    const glm::vec2 scene = inc ? xz(inc->position) : manhunt ? xz(m_wanted.lastKnown()) : u.scene;
    int down = 0, critical = 0, dead = 0;
    for (const auto& pp : people.people()) {
        const Pedestrian& p = *pp;
        if (p.hidden || p.state != Pedestrian::State::Down || glm::length(xz(p.position) - scene) > 35.0f)
            continue;
        ++down;
        if (p.injury >= 0.98f)
            ++dead;
        else if (p.injury > 0.75f)
            ++critical;
    }
    const uint32_t seed = m_radioSeed++;
    const std::string me = callsign(u);
    std::string line;
    if (inc && inc->type == Incident::Type::Accident) {
        line = me + ", on scene of the collision. " +
               (down == 0 ? std::string("No injuries that I can see. I'll take the report and get the road open.")
                : down == 1 ? std::string("One pedestrian down, conscious but hurt. Start EMS, code two.")
                            : std::to_string(down) + " people hurt. Start me two ambulances, code three.");
    } else if (dead > 0 && down == dead) {
        line = me + (dead == 1 ? std::string(radio::pick(seed, {", on scene. I've got one victim down, not breathing, multiple gunshot wounds. Notify homicide.",
                                                               ", on scene. It's bad. One victim, deceased. We're going to need homicide and the coroner."}))
                               : ", on scene. " + std::to_string(dead) + " victims down, deceased. This is a mass casualty scene. Notify homicide.");
    } else if (down > 0) {
        line = me + ", on scene. " +
               (down == 1 ? (critical ? std::string("One down, gunshot wound, losing a lot of blood. Start EMS, code three, and step it up.")
                                      : std::string("One person down and hurt. Start me an ambulance."))
                          : std::to_string(down) + " people down, " + std::to_string(critical + dead) +
                                " of them critical. Start every ambulance you can.") +
               (manhunt && glm::length(xz(player.feet) - scene) > 60.0f ? " Suspect is not on scene." : "");
    } else if (inc && inc->type == Incident::Type::Hoax) {
        line = me + radio::pick(seed, {", on scene. It's quiet. No victims, nobody running. Checking around.",
                                       ", arriving. I don't see anything. No casings, no witnesses. We'll look around."});
    } else if (manhunt) {
        if (!player.car && glm::length(xz(player.feet) - scene) < 40.0f)
            return; // they're right there: the chase speaks for itself
        line = me + radio::pick(seed, {", on scene. No sign of the suspect. Starting a search of the area.",
                                       ", I'm on scene. Suspect's gone, we'll canvass the area.",
                                       ", arriving. Nothing obvious, checking the alleys and doorways."});
    } else {
        line = me + ", on scene.";
    }
    unitSays(time, u, line, dead > 0 || critical > 0);
    crewDispatch(time + 0.4f, u, "Copy, " + me + ".", false, true);
    (void)w;
}

void EmergencyServices::chatter(const World& w, const PlayerStatus& player, float time)
{
    if (time < m_nextChatter)
        return;
    // Other units' business is only on the air while the player is wanted (an
    // idle scanner is silent), and never on top of the player's own manhunt: it
    // waits for a real lull, with nothing else queued.
    if (!m_wanted.active() || time - m_lastRadioAt < 15.0f || !m_pendingRadio.empty()) {
        m_nextChatter = time + 5.0f;
        return;
    }
    const uint32_t seed = m_radioSeed++ * 2654435761u + uint32_t(time);
    m_nextChatter = time + 45.0f + float(seed % 40u);
    const int beat = 20 + int(seed % 60u); // somebody else's beat car
    const std::string unit = std::to_string(beat);
    // Somewhere else in the district.
    const float a = float(seed % 360u) * 0.01745f, r = 250.0f + float((seed >> 8) % 500u);
    const std::string place = services::radioPlace(w, player.feet + glm::vec3(std::cos(a) * r, 0.0f, std::sin(a) * r));
    // Only the dispatcher talks: other units' business is her side of it.
    if (m_mode == DispatchMode::Down)
        return; // nobody to say it
    RadioLine l;
    l.voice = m_mode == DispatchMode::Backup ? RadioVoice::County : RadioVoice::Dispatcher;
    l.who = m_mode == DispatchMode::Backup ? "County" : "Dispatch";
    l.speaker = uint32_t(beat);
    l.overlap = true;
    const std::string u = "Unit " + unit;
    switch ((seed >> 4) % 6u) {
    case 0: l.text = u + ", copy, you're out on a traffic stop, " + place + "."; break;
    case 1: {
        const std::string plate = plateOf(seed);
        l.text = u + ", your plate, " + radio::phoneticPlate(plate) + ", " +
                 radio::pick(seed, {"comes back clear, no wants.", "comes back to a rental, no wants or warrants.", "is an expired registration, no wants."});
        break;
    }
    case 2: l.text = u + " is back in service. Ten-four."; break;
    case 3: l.text = u + ", copy, out at " + place + " on a noise complaint."; break;
    case 4: l.text = u + ", copy, code six, " + place + ", disabled vehicle."; break;
    default:
        l.text = u + radio::pick(seed, {", copy, you're on a meal break.", ", copy, you're at the station for paperwork.", ", copy, you're clear."});
        break;
    }
    m_pendingRadio.push_back({time, l});
}

bool EmergencyServices::sceneSafe(glm::vec2 where, float time) const
{
    // Gunfire nearby, not long ago.
    if (time - m_lastGunfire < 35.0f && glm::length(xz(m_gunfireAt) - where) < 120.0f)
        return false;
    // The suspect is still about (and the police haven't lost them).
    if (m_wanted.active() && glm::length(xz(m_wanted.lastKnown()) - where) < 110.0f &&
        (m_wanted.hot(time) || m_wanted.stars() >= 3))
        return false;
    return true;
}

// ---- Calls and dispatch ----------------------------------------------------------

void EmergencyServices::call(const World& w, const PoliceCall& c, const SuspectDescription& described, float time)
{
    if (m_mode == DispatchMode::Down) {
        // The line rings and rings: the call waits for someone to pick up.
        if (m_held.size() < 24)
            m_held.push_back({c, described});
        return;
    }
    // One incident per thing that happened (more callers just confirm it).
    for (Incident& i : m_incidents)
        if (!i.closed && glm::length(i.position - c.position) < 25.0f && time - i.time < 60.0f &&
            (i.type == Incident::Type::Crime) == c.crime) {
            if (c.crime)
                crime(starsFor(c), c.position, time, described, false);
            return;
        }
    Incident inc;
    inc.id = m_nextIncident++;
    inc.type = c.crime ? Incident::Type::Crime : Incident::Type::Accident;
    inc.position = c.position;
    inc.what = c.what;
    inc.time = time;
    m_incidents.push_back(inc);
    if (c.crime) {
        crime(starsFor(c), c.position, time, described, false);
        m_nextPoliceAt = std::min(m_nextPoliceAt, time); // send someone now
    } else {
        // An accident: one car to take the report (no siren), and the
        // casualty scan sends an ambulance for anyone hurt.
        dispatch(w, UnitKind::Police, xz(c.position), inc.id, false, time);
    }
    char line[256];
    std::snprintf(line, sizeof line, "911: %s%s", c.what.c_str(), c.crime ? "" : " (accident)");
    m_pendingMessages.push_back({time + 0.5f, line});

    // On the radio: what, where, and everything the callers said about the suspect.
    const std::string place = services::radioPlace(w, c.position);
    const uint32_t seed = inc.id * 7919u + m_radioSeed++;
    if (c.crime && m_wanted.active() && m_starsOnAir > 0 && time - m_lastDescriptionOnAir < 120.0f) {
        // The manhunt's already on the air: another caller about the same thing is a
        // short line, not the whole call and description again.
        const radio::CallCode cc = radio::callCode(c.what);
        const std::string what = cc.plain.empty() ? c.what : cc.plain;
        dispatchSays(time + 0.5f, std::string(radio::pick(seed, {"More calls coming in. ", "Additional callers, ", "Be advised, another caller reporting ",
                                                                 "We're getting more calls, ", "Second caller now, "})) +
                                      what + ", " + place + ".");
    } else if (c.crime) {
        dispatchSays(time + 0.5f, radio::crimeCall(c.what, place, described, time, seed));
        if (described.usable(Trait::Vehicle, time) || described.usable(Trait::VehicleColour, time))
            m_vehicleOnAir = described.get(Trait::VehicleColour) + described.get(Trait::Vehicle);
        m_lastDescriptionOnAir = time;
        m_detailsOnAir = 0;
        for (int t = 0; t < kTraits; ++t)
            m_detailsOnAir += m_wanted.description().usable(Trait(t), time) ? 1 : 0;
    } else {
        dispatchSays(time + 0.5f, std::string(radio::pick(seed, {"Any unit for a report of ", "Unit to respond, report of "})) +
                                      c.what + ", " + place + ".");
    }
}

void EmergencyServices::stepDispatchDesk(const World& w, float time)
{
    if (m_desk.ok()) {
        if (m_mode != DispatchMode::Normal) {
            m_mode = DispatchMode::Normal;
            dispatchSays(time + 1.0f, radio::pick(m_radioSeed++, {"All units, Shy Town dispatch is back on the air. Thanks, County. We'll take it from here.",
                                                                  "All units, dispatch is back up. Go ahead with any traffic."}));
        }
        m_deskDownAt = -1.0f;
        m_radioCheck = 0;
    } else {
        if (m_deskDownAt < 0.0f)
            m_deskDownAt = time;
        const float dark = time - m_deskDownAt;
        // Units calling in and getting nothing back.
        auto someUnit = [&](int nth) -> const ServiceUnit* {
            int k = 0;
            for (const auto& u : m_units)
                if (u->kind == UnitKind::Police && u->phase != ServiceUnit::Phase::Dispatched && k++ == nth)
                    return u.get();
            return nullptr;
        };
        if (m_radioCheck == 0 && dark > 10.0f) {
            m_radioCheck = 1;
            if (const ServiceUnit* u = someUnit(0))
                unitSays(time, *u, "Dispatch, " + callsign(*u) + ". Dispatch, how do you copy?");
        }
        if (m_radioCheck == 1 && dark > 24.0f) {
            m_radioCheck = 2;
            if (const ServiceUnit* u = someUnit(1) ? someUnit(1) : someUnit(0))
                unitSays(time, *u, callsign(*u) + radio::pick(m_radioSeed++, {", nothing from dispatch. Anybody else raising the 1st District?",
                                                                              ", I've got nothing on the main channel. Is dispatch down?"}));
        }
        if (m_mode == DispatchMode::Normal) {
            m_mode = DispatchMode::Down;
        }
        if (m_mode == DispatchMode::Down && dark > backupAfter) {
            m_mode = DispatchMode::Backup;
            m_nextHeldAt = time + 8.0f;
            dispatchSays(time, radio::pick(m_radioSeed++, {"All Shy Town units, Crook County dispatch. We've lost contact with your 911 room. We have your traffic for now. Expect delays.",
                                                           "Crook County to all Shy Town units. Your dispatch is off the air. We're taking your calls, bear with us."}));
        }
    }
    // The calls that rang out while nobody answered: worked through one by one.
    if (m_mode != DispatchMode::Down && !m_held.empty() && time >= m_nextHeldAt) {
        const HeldCall h = m_held.front();
        m_held.erase(m_held.begin());
        call(w, h.call, h.described, time);
        m_nextHeldAt = time + (m_mode == DispatchMode::Backup ? 20.0f : 4.0f);
    }
}

std::string EmergencyServices::hoaxCall(const World& w, const glm::vec3& phone, float time)
{
    if (m_mode == DispatchMode::Down)
        return "It rings and rings. Nobody's picking up at 911.";
    int before = 0;
    for (const PhoneCall& c : m_phoneCalls)
        if (glm::length(c.at - xz(phone)) < 6.0f && time - c.time < 600.0f)
            ++before;
    m_phoneCalls.push_back({xz(phone), time});
    Incident inc;
    inc.id = m_nextIncident++;
    inc.type = Incident::Type::Hoax;
    inc.position = phone;
    inc.what = "shots fired";
    inc.time = time;
    const std::string place = services::radioPlace(w, phone);
    const uint32_t seed = m_radioSeed++;
    const int send = before == 0 ? 3 : before == 1 ? 1 : 0;
    if (send == 0) {
        inc.closed = true;
        m_incidents.push_back(inc);
        dispatchSays(time + 0.5f, "Another shots-fired call. Same payphone, " + place + ". That's three. Nobody's going, somebody's playing games.");
        return "Dispatch isn't biting: too many calls from this phone.";
    }
    m_incidents.push_back(inc);
    dispatchSays(time + 0.5f, before == 0 ? std::string(radio::pick(seed, {"All units. Ten seventy-one, shots fired. ", "Priority traffic. Report of a ten seventy-one, shots fired. "})) +
                                                radio::capitalisedPlace(place) +
                                                radio::pick(seed + 1, {". Caller says a man is shooting. Caller hung up. Units respond code three.",
                                                                       ". Anonymous caller, payphone. No description. Units respond."})
                                          : "Units, another shots-fired call. Same payphone, " + place + ". Could be a prank. One unit, go take a look.");
    int sent = 0;
    for (int i = 0; i < send; ++i) {
        ServiceUnit* u = dispatch(w, UnitKind::Police, xz(phone), inc.id, before == 0, time);
        if (!u)
            break;
        ++sent;
        unitSays(time + 2.0f + float(i) * 1.6f, *u,
                 callsign(*u) + ((seed + uint32_t(i)) % 2u ? ", responding from " + u->homeName + "." : std::string(", show me en route.")));
    }
    if (sent == 0) {
        dispatchSays(time + 3.0f, "No units available for the shots fired. Next unit to clear, take it.");
        return "You called in shots fired. Every police car is already busy.";
    }
    return "You called in shots fired here. " + std::to_string(sent) + (sent == 1 ? " police car is" : " police cars are") +
           " on the way: get clear before they arrive.";
}

EmergencyServices::PhoneCallAnswer EmergencyServices::phoneCall(const World& w, const glm::vec3& caller, int kind, bool someoneDown,
                                                                const SuspectDescription& description, float time)
{
    PhoneCallAnswer a;
    if (m_mode == DispatchMode::Down) {
        a.operatorLine = "...";
        a.banner = "911 rings and rings. Nobody's picking up.";
        return a;
    }
    const glm::vec2 at = xz(caller);
    const std::string place = services::radioPlace(w, caller);
    bool fire = false;
    for (const CarFire& f : m_fires)
        if (glm::length(xz(f.position) - at) < 200.0f)
            fire = true;
    auto falseReport = [&](const std::string& line) {
        m_falseReports.erase(std::remove_if(m_falseReports.begin(), m_falseReports.end(), [&](float t) { return time - t > 900.0f; }),
                             m_falseReports.end());
        m_falseReports.push_back(time);
        if (m_falseReports.size() >= 3) {
            a.operatorLine = "Sir, this number has called us three times about nothing. We know who you are. Officers are coming to talk to you.";
            a.banner = "False 911 calls from your own phone: the police are coming for you.";
            a.traced = true;
            m_falseReports.clear();
            crime(1, caller, time, description, false);
            return;
        }
        a.operatorLine = line;
    };
    if (kind == 2) {
        if (!someoneDown) {
            falseReport("I'm not showing anyone hurt there, sir. If someone's injured, call us back.");
            if (a.banner.empty())
                a.banner = "911 didn't send anyone: nobody's hurt here.";
            return a;
        }
        m_callAmbulanceAt = at;
        m_callAmbulanceTime = time;
        a.operatorLine = "Okay. Paramedics are on the way to " + place + ". Don't move them unless you have to.";
        a.banner = "You called an ambulance to " + place + ".";
        return a;
    }
    if (kind == 3) {
        if (!fire) {
            falseReport("I don't have any fire reported there, sir. I'll have the engine company drive by.");
            if (a.banner.empty())
                a.banner = "911 has no fire reported there.";
            return a;
        }
        m_callFireAt = at;
        m_callFireTime = time;
        a.operatorLine = "The fire department is on the way to " + place + ". Get away from the flames.";
        a.banner = "You called the fire department to " + place + ".";
        return a;
    }
    // Police: to the trouble that's already been reported, or to look around.
    const Incident* near = nullptr;
    for (const Incident& inc : m_incidents)
        if (!inc.closed && inc.type != Incident::Type::Hoax && time - inc.time < 600.0f && glm::length(xz(inc.position) - at) < 200.0f)
            near = &inc;
    uint32_t incident = near ? near->id : 0;
    if (!near && !m_wanted.active()) {
        falseReport("Okay, sir. I'm sending an officer to " + place + " to take a look.");
        if (a.traced)
            return a;
        Incident inc;
        inc.id = m_nextIncident++;
        inc.type = Incident::Type::Hoax; // nothing there: they look around and clear
        inc.position = caller;
        inc.what = "a caller asking for police";
        inc.time = time;
        m_incidents.push_back(inc);
        incident = inc.id;
    } else {
        a.operatorLine = "Officers are on their way to " + place + ". Stay somewhere safe.";
    }
    const uint32_t seed = m_radioSeed++;
    dispatchSays(time + 0.5f, std::string(radio::pick(seed, {"Units, caller requesting police at ", "Any unit, check on a caller at "})) +
                                  place + ". Caller is on a cell phone.");
    ServiceUnit* u = m_wanted.active() ? nullptr : dispatch(w, UnitKind::Police, at, incident, near != nullptr, time);
    if (u) {
        unitSays(time + 2.5f, *u, callsign(*u) + ", I'll take it.");
        a.banner = "You called the police. " + callsign(*u) + " is on the way.";
    } else {
        a.banner = m_wanted.active() ? "You called the police. They're already looking for someone." : "You called the police. Every car is busy.";
    }
    return a;
}

int EmergencyServices::roster(const Station& s, UnitKind kind, bool k9, bool army)
{
    const bool sheriff = s.name.find("Sheriff") != std::string::npos;
    // The National Guard: the base has a motor pool, each armory a few trucks. Nobody else has soldiers.
    if (army)
        return s.kind == StationKind::Army && kind == UnitKind::Police && !k9 ? (s.name.find("Fort") != std::string::npos ? 6 : 3) : 0;
    if (s.kind == StationKind::Army)
        return 0;
    if (k9) // one dog team at each police station
        return s.kind == StationKind::Police && kind == UnitKind::Police ? 1 : 0;
    switch (s.kind) {
    case StationKind::Police: return kind == UnitKind::Police ? (sheriff ? 2 : 3) : 0;
    case StationKind::Fire: return kind == UnitKind::FireEngine || kind == UnitKind::Ambulance ? 1 : 0;
    case StationKind::Hospital: return kind == UnitKind::Ambulance ? 2 : 0;
    case StationKind::Army: return 0;
    }
    return 0;
}

int EmergencyServices::freeUnits(const World& w, UnitKind kind) const
{
    const auto& all = services::stations(w);
    int free = 0;
    for (size_t i = 0; i < all.size(); ++i) {
        int out = 0;
        for (const auto& u : m_units)
            if (u->station == int(i) && u->kind == kind && !u->k9)
                ++out;
        free += std::max(0, roster(all[i], kind) - out);
    }
    return free;
}

ServiceUnit* EmergencyServices::dispatch(const World& w, UnitKind kind, glm::vec2 scene, uint32_t incidentId, bool siren, float time, bool k9,
                                         bool army)
{
    // Every unit drives there for real: out of a station with a vehicle free, or
    // a crew already on the road heading home from another call. Nothing appears
    // near the scene. Picked by drive time over the streets.
    auto driveTime = [&](glm::vec2 from) {
        if (m_traffic) {
            const float t = m_traffic->driveTime(w, from, scene);
            if (t < 1e29f)
                return t;
        }
        return glm::length(from - scene) * 1.35f / 12.5f; // city blocks, at city speed
    };
    // What the year has (setYear): the gaslight city's police are patrolmen on foot, with no dogs or Guard to call.
    if (kind == UnitKind::Police && ((k9 && (policeOnFoot() || !hasDogCarsInYear())) || (army && policeOnFoot())))
        return nullptr;
    const bool onFoot = kind == UnitKind::Police && policeOnFoot();
    const float prepare = army ? 6.0f : kind == UnitKind::Police ? 2.0f : 5.0f; // getting to the vehicle (soldiers mount up)
    const auto& all = services::stations(w);
    int bestStation = -1;
    float best = 1e30f;
    for (size_t i = 0; i < all.size(); ++i) {
        const int cap = roster(all[i], kind, k9, army);
        if (cap == 0)
            continue;
        // Cheap first: much further in a straight line than the best so far can't win.
        const float straight = glm::length(all[i].bay - scene) / 21.0f;
        if (straight + prepare >= best)
            continue;
        int out = 0;
        for (const auto& u : m_units)
            if (u->station == int(i) && u->kind == kind && u->k9 == k9 && u->army == army)
                ++out;
        if (out >= cap)
            continue;
        const float t = driveTime(all[i].bay) + prepare;
        if (t < best) {
            best = t;
            bestStation = int(i);
        }
    }
    // A crew on its way home from another call, if that's quicker.
    ServiceUnit* reuse = nullptr;
    if (m_traffic && !onFoot)
        for (auto& up : m_units) {
            ServiceUnit& o = *up;
            if (o.kind != kind || o.k9 != k9 || o.army != army || o.ladder != m_sendLadder || o.phase != ServiceUnit::Phase::Returning || o.crewOut || o.patient)
                continue;
            const TrafficAgent* a = m_traffic->findAgent(o.agent);
            if (!a || a->mode != TrafficAgent::Mode::Driving)
                continue;
            const float t = driveTime({a->position.x, a->position.z});
            if (t < best) {
                best = t;
                reuse = &o;
            }
        }
    if (!reuse && bestStation < 0)
        return nullptr; // everyone is out on a call

    ServiceUnit* u = reuse;
    if (!u) {
        auto fresh = std::make_unique<ServiceUnit>();
        fresh->id = m_nextUnit++;
        fresh->kind = kind;
        fresh->station = bestStation;
        fresh->k9 = k9;
        fresh->army = army;
        fresh->ladder = m_sendLadder;
        const Station& home = all[size_t(bestStation)];
        fresh->home = home.bay;
        fresh->homeName = home.name;
        fresh->spawnAt = home.bay; // straight out of the station
        fresh->spawnIn = prepare;
        // Others from the same bay still getting going: this one pulls out after them.
        for (const auto& other : m_units)
            if (other->station == bestStation && other->phase == ServiceUnit::Phase::Dispatched)
                fresh->spawnIn = std::max(fresh->spawnIn, other->spawnIn + 5.0f);
        fresh->phase = ServiceUnit::Phase::Dispatched;
        if (onFoot) {
            // The patrolman on the nearest beat hears the rattle and comes running: about half the drive's time.
            fresh->onFoot = true;
            fresh->spawnIn = std::clamp(best * 0.5f, 5.0f, 25.0f);
        }
        m_units.push_back(std::move(fresh));
        u = m_units.back().get();
    }
    u->incident = incidentId;
    u->patrol = false;
    u->scene = scene;
    u->siren = siren;
    u->lights = true;
    u->staged = false;
    u->staging = {0.0f, 0.0f};
    u->eta = best * 0.9f; // lights and siren: a bit over the limit, through red lights
    u->phaseTime = 0.0f;
    if (reuse) {
        // Turned round on the road.
        u->phase = ServiceUnit::Phase::Driving;
        if (TrafficAgent* a = m_traffic->findAgent(u->agent)) {
            a->hold = false;
            if (kind != UnitKind::Police && !sceneSafe(scene, time))
                u->staging = stagingPoint(w, scene, {a->position.x, a->position.z});
            m_traffic->setDestination(w, *a, u->staging.x != 0.0f || u->staging.y != 0.0f ? u->staging : drawUpAt(w, kind, scene));
            a->orders.siren = siren;
        }
    }
    return u;
}

void EmergencyServices::spawnVehicle(const World& w, TrafficSystem& traffic, ServiceUnit& u)
{
    const int model = modelOf(u);
    const glm::vec2 dest = u.staged || !u.staging.x ? drawUpAt(w, u.kind, u.scene) : u.staging;
    TrafficAgent* a = traffic.spawnService(w, model, u.id * 31u, u.spawnAt, dest, u.id);
    if (!a)
        return;
    u.agent = a->id;
    a->orders.siren = u.siren;
    a->orders.stopShort = u.kind == UnitKind::FireEngine ? 13.0f : u.kind == UnitKind::Ambulance ? 7.0f : 4.0f;
    a->lightsOn = u.lights;
    traffic.setDestination(w, *a, dest);
    u.phase = ServiceUnit::Phase::Driving;
    u.phaseTime = 0.0f;
}

bool EmergencyServices::vehiclePose(TrafficSystem& traffic, const ServiceUnit& u, glm::vec3& pos, glm::quat& rot) const
{
    TrafficAgent* a = traffic.findAgent(u.agent);
    if (!a)
        return false;
    if (a->car) {
        pos = a->car->current.position;
        rot = a->car->current.rotation;
    } else {
        pos = a->position;
        rot = glm::angleAxis(a->yaw, glm::vec3(0, 1, 0));
    }
    return true;
}

glm::vec2 EmergencyServices::drawUpAt(const World& w, UnitKind kind, glm::vec2 scene) const
{
    if (kind != UnitKind::FireEngine)
        return scene;
    // The nearest of the streets round the block.
    const int bx = w.blockX(scene.x), bz = w.blockZ(scene.y);
    glm::vec2 best = scene;
    float bestD = 1e9f;
    auto side = [&](int lx, int lz, Heading h) {
        if (streets::roadFrom(w, lx, lz, h) == RoadKind::None)
            return;
        const glm::vec2 from = streets::junctionCentre(w, lx, lz), d = headingDir(h);
        const glm::vec2 at = from + d * std::clamp(glm::dot(scene - from, d), 16.0f, w.pitch() - 16.0f);
        if (const float dist = glm::length(at - scene); dist < bestD) {
            bestD = dist;
            best = at;
        }
    };
    side(bx, bz, Heading::PosX);
    side(bx, bz + 1, Heading::PosX);
    side(bx, bz, Heading::PosZ);
    side(bx + 1, bz, Heading::PosZ);
    // Near enough to the road already: right there. (No street at all: as near as they can get.)
    return bestD > 14.0f && bestD < 1e8f ? best : scene;
}

glm::vec2 EmergencyServices::stagingPoint(const World& w, glm::vec2 scene, glm::vec2 from) const
{
    // About 130 m back toward where the unit comes from, on a junction (so it's on a road).
    glm::vec2 d = from - scene;
    if (glm::length(d) < 1.0f)
        d = {1.0f, 0.0f};
    const glm::vec2 p = scene + glm::normalize(d) * 130.0f;
    const float pitch = w.pitch(), rw = w.roadWidth();
    const glm::vec2 rel = p - w.origin() - glm::vec2(rw * 0.5f);
    const int lx = int(std::round(rel.x / pitch)), lz = int(std::round(rel.y / pitch));
    return streets::junctionCentre(w, lx, lz) + glm::vec2(pitch * 0.5f, 0.0f);
}

void EmergencyServices::footOut(const World& w, PedestrianSystem& people, ServiceUnit& u)
{
    // Two patrolmen off the nearest beat, coming at a run from round the corner, the way the station is.
    const glm::vec2 dir = glm::normalize(u.spawnAt - u.scene + glm::vec2(1e-3f, 0.0f));
    const float reach = std::min(85.0f, glm::length(u.spawnAt - u.scene));
    const glm::vec2 from = u.scene + dir * std::max(reach, 40.0f);
    const float yaw = std::atan2(-dir.x, -dir.y);
    for (int i = 0; i < 2; ++i) {
        const glm::vec2 side(-dir.y, dir.x);
        const glm::vec2 at = from + side * (float(i) - 0.5f) * 1.2f + dir * float(i) * 1.5f;
        const glm::vec3 feet{at.x, people.groundHeight(w, at), at.y};
        Pedestrian* p = people.spawnResponder(w, Pedestrian::Role::Officer,
                                              responderLook(i == 0 ? ResponderLook::OfficerMale : ResponderLook::OfficerMale2), feet, yaw, u.id);
        p->state = Pedestrian::State::Responding;
        p->stateTime = 0.0f;
        p->orders = {};
        p->orders.hasGoal = true;
        p->orders.goal = u.scene;
        p->orders.speed = 4.2f;
        p->orders.arriveWithin = 4.0f;
        p->previousBones = p->bones;
        u.crew.push_back(p->id);
        CrewState& cs = m_crew[p->id];
        cs = {};
        cs.slot = i;
    }
    u.crewOut = true;
    u.phase = ServiceUnit::Phase::OnScene;
    u.phaseTime = 0.0f;
    u.siren = false;
}

void EmergencyServices::crewOut(const World& w, TrafficSystem& traffic, PedestrianSystem& people, ServiceUnit& u)
{
    glm::vec3 pos;
    glm::quat rot;
    u.boardingSince = -1.0f;
    if (!vehiclePose(traffic, u, pos, rot))
        return;
    const int model = modelOf(u);
    const CarModelData& md = m_models[size_t(model)];
    const glm::vec3 fwd = rot * glm::vec3(0, 0, 1);
    const float yaw = std::atan2(fwd.x, fwd.z);
    const int count = u.army ? (modelOf(u) == m_armyApcModel ? 3 : 4) : u.kind == UnitKind::FireEngine ? 3 : u.k9 ? 1 : 2;
    if (u.crew.empty()) {
        for (int i = 0; i < count; ++i) {
            Pedestrian::Role role = Pedestrian::Role::Officer;
            int look = responderLook(ResponderLook::OfficerMale);
            if (u.army) {
                const ResponderLook l[3] = {ResponderLook::Soldier, ResponderLook::Soldier2, ResponderLook::SoldierFemale};
                look = responderLook(l[(u.id + uint32_t(i)) % 3]);
            } else if (u.detective && lookIsSculpted(responderLook(i == 1 ? ResponderLook::DetectiveFemale : ResponderLook::DetectiveMale))) {
                look = responderLook(i == 1 ? ResponderLook::DetectiveFemale : ResponderLook::DetectiveMale); // (their own sculpts)
            } else if (u.detective) {
                // Plain clothes: a jacket, no denim (one man, one woman when the looks allow).
                const auto& looks = pedLooks();
                int found = -1, n = 0;
                for (int k = 0; k < kCivilianLooks && k < int(looks.size()); ++k)
                    if (lookStyle(looks[size_t(k)]) == LookStyle::Office && looks[size_t(k)].female == (i == 1) && !looks[size_t(k)].older)
                        if (found < 0 || int((u.id * 7u + uint32_t(n++)) % 3u) == 0)
                            found = k;
                look = found >= 0 ? found : int((u.id + uint32_t(i)) % uint32_t(kCivilianLooks));
            } else if (u.kind == UnitKind::Police && u.incident == 0 && m_wanted.stars() >= 5 && u.id % 2 == 0 && !u.k9) {
                // Five stars, "tactical teams are rolling": every other car in the manhunt is SWAT.
                look = responderLook(i % 2 == 0 ? ResponderLook::SwatMale : ResponderLook::SwatMale2);
            } else if (u.kind == UnitKind::Police) {
                const ResponderLook l[3] = {ResponderLook::OfficerMale, ResponderLook::OfficerFemale, ResponderLook::OfficerMale2};
                look = responderLook(l[(u.id + uint32_t(i)) % 3]);
            } else if (u.kind == UnitKind::Ambulance) {
                role = Pedestrian::Role::Paramedic;
                look = responderLook(i == 0 ? ResponderLook::ParamedicMale : ResponderLook::ParamedicFemale);
            } else {
                role = Pedestrian::Role::Firefighter;
                // Turnout gear for a fire; a call that's no fire (a hoax) they answer in station wear.
                bool fire = true;
                for (const Incident& inc : m_incidents)
                    if (inc.id == u.incident)
                        fire = inc.type != Incident::Type::Hoax;
                look = fire ? responderLook(i % 2 == 0 ? ResponderLook::Firefighter : ResponderLook::Firefighter2)
                            : responderLook(i % 2 == 0 ? ResponderLook::FirefighterStation : ResponderLook::Firefighter2Station);
            }
            Pedestrian* p = people.spawnResponder(w, role, look, pos, yaw, u.id);
            p->hidden = true;
            u.crew.push_back(p->id);
        }
    }
    for (size_t i = 0; i < u.crew.size(); ++i) {
        Pedestrian* p = people.find(u.crew[i]);
        if (!p)
            continue;
        // Out of the front doors (and, for a third, round the back).
        glm::vec3 local = md.driverDoor;
        if (i == 1)
            local.x = -local.x;
        if (i >= 2)
            local = {0.0f, 0.0f, -md.halfExtents.z - 0.8f};
        const glm::vec3 feet = pos + rot * local;
        p->position = {feet.x, people.groundHeight(w, xz(feet)), feet.z};
        p->yaw = yaw;
        p->hidden = false;
        p->state = Pedestrian::State::Responding;
        p->stateTime = 0.0f;
        p->orders = {};
        p->velocity = {0.0f, 0.0f};
        p->previousBones = p->bones;
        CrewState& cs = m_crew[p->id];
        cs = {};
        cs.slot = int(i);
    }
    u.crewOut = true;
}

bool EmergencyServices::crewAboard(TrafficSystem& traffic, PedestrianSystem& people, ServiceUnit& u, bool run)
{
    glm::vec3 pos;
    glm::quat rot;
    if (!vehiclePose(traffic, u, pos, rot))
        return true;
    const int model = modelOf(u);
    const CarModelData& md = m_models[size_t(model)];
    if (u.boardingSince < 0.0f)
        u.boardingSince = m_time;
    // Someone who can't find their way round to the door in half a minute
    // (boxed in by wrecks) gets in anyway.
    const bool hurry = m_time - u.boardingSince > 30.0f;
    bool all = true;
    for (size_t i = 0; i < u.crew.size(); ++i) {
        Pedestrian* p = people.find(u.crew[i]);
        if (!p || p->hidden)
            continue;
        if (p->state == Pedestrian::State::Down) {
            // Badly hurt: left for the ambulance (they stop being crew).
            p->unit = 0;
            p->keep = false;
            m_crew.erase(p->id);
            u.crew.erase(u.crew.begin() + std::ptrdiff_t(i));
            --i;
            continue;
        }
        if (p->state != Pedestrian::State::Responding) {
            all = false; // knocked over: wait for them
            continue;
        }
        glm::vec3 local = md.driverDoor;
        if (i == 1)
            local.x = -local.x;
        if (i >= 2)
            local = {0.0f, 0.0f, -md.halfExtents.z - 0.8f};
        const glm::vec3 door = pos + rot * local;
        p->orders.hasGoal = true;
        p->orders.goal = xz(door);
        p->orders.speed = run ? 5.0f : 1.6f;
        p->orders.arriveWithin = 0.6f;
        p->orders.action = Pedestrian::Action::None;
        p->orders.hasFace = false;
        m_crew[p->id].task = Task::ToVehicle;
        if (flatDistance(p->position, door) < 1.0f || hurry) {
            p->hidden = true;
            m_crew[p->id].task = Task::Aboard;
        } else {
            all = false;
        }
    }
    if (all) {
        u.crewOut = false;
        u.boardingSince = -1.0f;
    }
    return all;
}

// ---- Seeing the suspect ----------------------------------------------------------

void EmergencyServices::watch(const PhysicsWorld& physics, TrafficSystem& traffic, PedestrianSystem& people,
                              const PlayerStatus& player, const std::vector<Disturbance>& disturbances, float time, float dt)
{
    // Eyes: officers on foot, and the crews of police cars driving about.
    struct Eye {
        glm::vec3 at;
        glm::vec2 facing;
        uint32_t id;    // crew id (or 0x80000000 | unit id for a car)
        bool onFoot;
        const ServiceUnit* unit = nullptr;
    };
    std::vector<Eye> eyes;
    for (const auto& u : m_units) {
        if (u->kind != UnitKind::Police || u->phase == ServiceUnit::Phase::Dispatched)
            continue;
        bool anyOut = false;
        for (uint32_t id : u->crew)
            if (Pedestrian* p = people.find(id); p && !p->hidden && p->state == Pedestrian::State::Responding) {
                eyes.push_back({p->position + glm::vec3(0.0f, 1.65f, 0.0f), {std::sin(p->yaw), std::cos(p->yaw)}, id, true, u.get()});
                anyOut = true;
            }
        if (!anyOut) {
            glm::vec3 pos;
            glm::quat rot;
            if (vehiclePose(traffic, *u, pos, rot)) {
                const glm::vec3 f = rot * glm::vec3(0, 0, 1);
                eyes.push_back({pos + glm::vec3(0.0f, 1.3f, 0.0f), {f.x, f.z}, 0x80000000u | u->id, false, u.get()});
            }
        }
    }
    if (eyes.empty())
        return;

    // Crimes committed in front of an officer: no call needed.
    for (const Disturbance& d : disturbances) {
        if (!d.crime)
            continue;
        for (const Eye& e : eyes) {
            // Seen by one person only (stealth/): counts only if that person is this officer.
            if (d.onlyFor != 0 && d.onlyFor != e.id)
                continue;
            const float dist = glm::length(d.position - e.at);
            const float reach = d.kind == Disturbance::Kind::Gunshot ? 90.0f : 40.0f;
            if (dist > reach)
                continue;
            const glm::vec2 to = glm::normalize(xz(d.position - e.at) + glm::vec2(1e-4f));
            const bool heard = d.kind == Disturbance::Kind::Gunshot && dist < 60.0f;
            if (!heard && (glm::dot(to, e.facing) < -0.2f || !canSee(physics, e.at, d.position + glm::vec3(0, 0.5f, 0))))
                continue;
            const int stars = d.stars != 0 ? int(d.stars) : d.kind == Disturbance::Kind::Gunshot ? 3 : 2;
            crime(stars, player.feet, time, player.description, !heard || canSee(physics, e.at, player.chest));
            break;
        }
    }
    if (!m_wanted.active())
        return;

    // Spotting the suspect: they have to see you, and you have to match what they're looking for.
    const float match = m_wanted.match(player.description, time);
    bool seen = false;
    const bool wasHot = m_wanted.hot(time);
    const ServiceUnit* spotter = nullptr;
    for (const Eye& e : eyes) {
        CrewState& cs = m_crew[e.id];
        const float dist = glm::length(player.chest - e.at);
        // In the dark, crouched or keeping still you're much harder to pick out (stealth/).
        const float vis = player.car ? 1.0f : std::clamp(player.visibility, 0.0f, 1.3f);
        const float range = player.car ? 75.0f : 50.0f * (0.3f + 0.7f * std::min(vis, 1.0f));
        if (dist > range) {
            cs.spotted = std::max(0.0f, cs.spotted - dt);
            continue;
        }
        const glm::vec2 to = glm::normalize(xz(player.chest - e.at) + glm::vec2(1e-4f));
        const bool inView = dist < 4.0f || glm::dot(to, e.facing) > (e.onFoot ? -0.1f : -0.6f);
        if (!inView || player.hidden || !canSee(physics, e.at, player.chest)) {
            cs.spotted = std::max(0.0f, cs.spotted - dt);
            continue;
        }
        // Already on to you: they keep you in sight. Otherwise it takes a moment to be sure.
        const bool following = time - cs.lastSaw < 2.0f || m_wanted.hot(time);
        cs.spotted += dt * (following ? 4.0f * std::max(vis, 0.35f) : match * (1.6f - dist / range) * std::max(vis, 0.1f));
        if (cs.spotted > 0.8f) {
            cs.spotted = 1.0f;
            cs.lastSaw = time;
            seen = true;
            if (!spotter)
                spotter = e.unit;
        }
    }
    if (seen)
        m_wanted.sighting(player.feet, time, player.description);
    // First eyes on the suspect after losing them: the officer calls it in.
    if (seen && !wasHot && spotter && time - m_lastEyesOn > 20.0f && m_world) {
        m_lastEyesOn = time;
        const uint32_t seed = m_radioSeed++;
        const services::StreetTravel st = services::streetTravel(*m_world, player.feet, player.velocity);
        std::string where = st.street.empty() ? services::radioPlace(*m_world, player.feet) : st.street;
        const glm::vec3 v = player.velocity;
        std::string moving;
        if (glm::length(glm::vec2(v.x, v.z)) > 1.5f)
            moving = std::string(player.car ? ", " : ", on foot, ") + compassName(v.x, v.z) + "bound";
        else if (!player.car)
            moving = ", on foot";
        unitSays(time, *spotter, callsign(*spotter) + radio::pick(seed, {", I have eyes on a subject matching the description", ", I've got the suspect",
                                                                        ", possible suspect spotted"}) +
                                     moving + ", on " + where + ".", true);
        dispatchSays(time + 0.3f, "Copy, " + callsign(*spotter) + " has eyes on the suspect. Units, close in.", false, true);
    }
}

// ---- The step ------------------------------------------------------------------------

void EmergencyServices::step(const World& w, TrafficSystem& traffic, PedestrianSystem& people, CarSystem& cars,
                             const PhysicsWorld& physics, const PlayerStatus& player,
                             const std::vector<Disturbance>& disturbances, float time, float dt, ServiceEvents& out)
{
    m_time = time;
    m_world = &w;
    m_traffic = &traffic;
    stepDispatchDesk(w, time);
    for (const Disturbance& d : disturbances)
        if (d.kind == Disturbance::Kind::Gunshot) {
            m_lastGunfire = time;
            m_gunfireAt = d.position;
        }
    const bool wasActive = m_wanted.active();
    const int starsBefore = m_wanted.stars();
    watch(physics, traffic, people, player, disturbances, time, dt);
    enforceTraffic(w, traffic, people, physics, player, time, dt, out);
    stepAir(m_air, m_airRequest, w, physics, player, time, dt, out);
    stepAir(m_armyAir, m_armyAirRequest, w, physics, player, time, dt, out);
    if (m_wanted.active() && time - m_wanted.lastCrime() < 90.0f) {
        // Nobody's searching yet (still on the way): the clock waits for them, a minute and a half at most.
        bool searching = false;
        for (const auto& u : m_units) {
            if (u->kind != UnitKind::Police)
                continue;
            if (u->phase == ServiceUnit::Phase::OnScene || u->phase == ServiceUnit::Phase::Pursuit)
                searching = true;
            else if (const TrafficAgent* a = traffic.findAgent(u->agent))
                searching = searching || flatDistance(a->position, m_wanted.lastKnown()) < 120.0f;
        }
        if (!searching)
            m_wanted.holdSearch(time);
    }
    m_wanted.update(time, dt);
    if (m_wanted.stars() > starsBefore && wasActive)
        say(out, "Wanted level up: " + std::to_string(m_wanted.stars()) + (m_wanted.stars() == 1 ? " star" : " stars"));
    if (m_wanted.stars() > m_starsOnAir && m_wanted.active()) {
        const int s = std::clamp(m_wanted.stars(), 0, WantedLevel::kMaxStars);
        const uint32_t seed = m_radioSeed++;
        const char* ramp = s == 2 ? radio::pick(seed, {"All units, suspect is now wanted on multiple counts. Additional units, respond.",
                                                       "Be advised, suspect is wanted in connection with several incidents. Additional units responding."})
                         : s == 3 ? radio::pick(seed, {"All units, suspect is considered armed and dangerous. Use caution.",
                                                       "Priority traffic. Suspect is armed and dangerous. All units, use caution.",
                                                       "Be advised, suspect is armed. Approach with extreme caution.",
                                                       "All units, consider the subject armed. Do not approach alone."})
                         : s == 4 ? radio::pick(seed, {"All available units respond. Officers are requesting backup.",
                                                       "Priority traffic. All available units, officers need assistance.",
                                                       "Ten-one, officers need help. Every available car, go.",
                                                       "All units, drop what you're doing and assist. This one's not stopping."})
                         : s == 5 ? radio::pick(seed, {"All units, all units. Maximum response. Tactical teams are rolling.",
                                                       "Priority traffic, all units. Air support and tactical are en route.",
                                                       "SWAT has been activated. All units, set up a perimeter and hold it.",
                                                       "Command is mobilizing tactical. Units, contain, do not engage alone."})
                                  : radio::pick(seed, {"All units, be advised: the Governor has activated the Kaskaw National Guard. "
                                                       "Military units are rolling out of Fort Ironclad. Keep the channel clear.",
                                                       "Priority traffic. The National Guard is deploying from Fort Ironclad and the armories. "
                                                       "All units, hold the perimeter and give them room."});
        if (s >= 2 && (m_starsOnAir > 0 || s >= WantedLevel::kArmyStars))
            dispatchSays(time + 1.0f, ramp, s >= 4);
        if (s >= WantedLevel::kArmyStars)
            say(out, "SIX STARS: the National Guard is coming for you");
        m_starsOnAir = s;
    }
    if (!m_wanted.active() && wasActive) {
        if (m_fledActive) {
            // He got away from a traffic stop: the plate's on file, so it's a warrant.
            m_record.addWarrant("fleeing and eluding");
            m_fledActive = false;
            say(out, "A warrant is out for you: fleeing and eluding");
        }
        say(out, "Police lost you: the search is called off");
        dispatchSays(time, radio::pick(m_radioSeed++, {"All units, code four. Suspect not located, the search is called off. Resume patrol.",
                                                       "All units, code four. Clear from the search, resume normal patrol.",
                                                       "Units, cancel the search. Suspect's gone to ground. Back to your beats.",
                                                       "All units, we're standing down. Description stays out, keep an eye open."}));
    }
    if (!m_wanted.active()) {
        m_starsOnAir = 0;
        m_vehicleOnAir.clear();
        m_detailsOnAir = 0;
        m_complyOnAir = false;
    } else {
        const SuspectDescription& d = m_wanted.description();
        const uint32_t seed = m_radioSeed;
        // The suspect's changed cars: put the new one out.
        const std::string now = d.freshness(Trait::Vehicle, time) > 0.6f ? d.get(Trait::VehicleColour) + d.get(Trait::Vehicle) : std::string();
        if (!now.empty() && now != m_vehicleOnAir) {
            if (!m_vehicleOnAir.empty()) {
                ++m_radioSeed;
                dispatchSays(time + 0.5f, "All units, be advised, the suspect is now in a different vehicle. " + radio::describeVehicle(d, time, seed) +
                                              (radio::describeMovement(d, time, seed).empty() ? "" : " " + radio::describeMovement(d, time, seed)));
            }
            m_vehicleOnAir = now;
        }
        // More witnesses, more detail: read out the fuller description (not too often).
        int details = 0;
        for (int t = 0; t < kTraits; ++t)
            details += d.usable(Trait(t), time) && Trait(t) != Trait::Heading && Trait(t) != Trait::Street ? 1 : 0;
        if (details >= m_detailsOnAir + 2 && time - m_lastDescriptionOnAir > 60.0f) {
            ++m_radioSeed;
            dispatchSays(time + 1.0f, radio::descriptionUpdate(d, time, seed));
            m_lastDescriptionOnAir = time;
            m_detailsOnAir = details;
        }
        m_detailsOnAir = std::min(m_detailsOnAir, details + 1);
    }
    chatter(w, player, time);
    for (size_t i = 0; i < m_pendingRadio.size();) {
        if (m_pendingRadio[i].first <= time) {
            if (m_radioEditor.admit(m_pendingRadio[i].second, time))
                out.radio.push_back(std::move(m_pendingRadio[i].second));
            m_pendingRadio.erase(m_pendingRadio.begin() + std::ptrdiff_t(i));
            continue;
        }
        ++i;
    }

    for (size_t i = 0; i < m_pendingMessages.size();) {
        if (m_pendingMessages[i].first <= time) {
            say(out, m_pendingMessages[i].second);
            m_pendingMessages.erase(m_pendingMessages.begin() + std::ptrdiff_t(i));
            continue;
        }
        ++i;
    }

    updateFires(w, cars, people, player, time, dt, out);
    updateStructureFires(w, people, player, time, out);
    findCasualties(w, people, player, time);

    // Enough police for the wanted level, sent to where the suspect was last placed.
    if (m_wanted.active() && time >= m_nextPoliceAt && m_mode != DispatchMode::Down) {
        int hunting = 0;
        int soldiers = 0;
        for (const auto& u : m_units)
            if (u->kind == UnitKind::Police && !u->k9 && u->incident == 0 && u->phase != ServiceUnit::Phase::Returning)
                ++(u->army ? soldiers : hunting);
        // Six stars: the National Guard as well, a truck or armoured car at a time (on top of the police).
        if (m_wanted.stars() >= WantedLevel::kArmyStars && soldiers < kArmyUnits) {
            if (ServiceUnit* g = dispatch(w, UnitKind::Police, xz(m_wanted.lastKnown()), 0, true, time, false, true)) {
                if (time - m_armyOnAirAt > 45.0f) {
                    m_armyOnAirAt = time;
                    say(out, "The National Guard is rolling out of " + g->homeName + ", ETA " + seconds(g->eta));
                }
            }
        }
        // More stars, more cars: 1, 2, 3, 5, then everything they've got.
        static const int kUnits[WantedLevel::kMaxStars + 1] = {0, 1, 2, 3, 5, 7, 8};
        const int want = std::min(maxPolice, kUnits[std::clamp(m_wanted.stars(), 0, WantedLevel::kMaxStars)]);
        if (hunting < want) {
            ServiceUnit* u = dispatch(w, UnitKind::Police, xz(m_wanted.lastKnown()), 0, true, time);
            if (!u) {
                // Every car on the island is out on a call.
                m_nextPoliceAt = time + 10.0f;
                if (time - m_lastNoUnitsOnAir > 60.0f) {
                    m_lastNoUnitsOnAir = time;
                    dispatchSays(time + 0.5f, "All units are committed. Next available unit, respond to the manhunt.", true);
                }
            } else {
                if (hunting == 0)
                    say(out, "Dispatch: units responding from " + u->homeName + ", ETA " + seconds(u->eta));
                const uint32_t seed = m_radioSeed++;
                const bool onRoad = u->phase != ServiceUnit::Phase::Dispatched;
                // Only the first car or two are worth a line: a scanner doesn't read out every unit joining in.
                if (hunting < 2)
                    unitSays(time + 2.0f, *u, callsign(*u) + ", " +
                                              (onRoad ? std::string(radio::pick(seed, {"I'm clear, show me responding to the manhunt.",
                                                                                       "turning around, en route to assist.",
                                                                                       "breaking off, I'll come help.",
                                                                                       "I'm close, heading your way."}))
                                                      : radio::pick(seed, {"show me responding from ", "en route from ", "responding, code three, from ",
                                                                           "rolling out of ", "leaving now from "}) +
                                                            u->homeName + "."));
                // The county's people work the city's radio as well as their own: slower.
                m_nextPoliceAt = time + (m_mode == DispatchMode::Backup ? 30.0f : 4.0f);
            }
        }
    }

    // The scent the player leaves (for the dogs).
    m_scent.wind = player.wind;
    {
        const bool inCar = player.car != nullptr;
        m_scent.record(player.feet, player.onFoot || player.down, player.inWater, inCar && !m_playerWasInCar, time);
        m_playerWasInCar = inCar;
    }
    // Lost sight of a wanted suspect for a while: send a dog team to track them.
    if (k9Enabled && m_mode == DispatchMode::Normal && m_wanted.active() && m_wanted.stars() >= 2 && m_wanted.sinceSeen(time) > 20.0f && time >= m_nextK9At) {
        bool out9 = false;
        for (const auto& u : m_units)
            out9 |= u->k9 && u->phase != ServiceUnit::Phase::Returning;
        if (!out9) {
            m_nextK9At = time + 30.0f;
            if (ServiceUnit* u = dispatch(w, UnitKind::Police, xz(m_wanted.lastKnown()), 0, true, time, true)) {
                const std::string place = services::radioPlace(w, m_wanted.lastKnown());
                const uint32_t seed = m_radioSeed++;
                dispatchSays(time + 0.5f, callsign(*u) + ", " +
                                              radio::pick(seed, {"respond to assist. Suspect was last seen ", "we need a dog. Suspect was last seen "}) +
                                              place + ". Start a track from there.");
                unitSays(time + 1.0f, *u, callsign(*u) + ", copy. " +
                                              radio::pick(seed + 1, {"En route with the dog.", "Show me en route. Keep that area clear so we don't spoil the track."}));
                say(out, "Dispatch: K9 unit responding from " + u->homeName);
            }
        }
    }

    // Ending a chase: the PIT, the roadblock and its spikes.
    if (m_blockRequest > 0) {
        stageRoadblock(w, traffic, player, m_blockRequest, std::max(m_blockRequestCars, 1), time, m_blockRequestArmy);
        m_blockRequest = 0;
    }
    m_carStillFor = player.car && glm::length(xz(player.velocity)) < 1.2f ? m_carStillFor + dt : 0.0f;
    if (m_carStillFor <= 0.0f)
        m_doorTimer = 0.0f;
    stepPit(w, traffic, people, player, time, dt, out);
    stepRoadblock(w, traffic, player, time, out);
    stepSpikes(cars, player, time, out);

    // Each unit.
    for (auto& up : m_units) {
        ServiceUnit& u = *up;
        u.phaseTime += dt;
        if (u.phase == ServiceUnit::Phase::Dispatched) {
            u.spawnIn -= dt;
            if (u.kind == UnitKind::Police && u.incident == 0)
                u.scene = xz(m_wanted.lastKnown());
            if (u.spawnIn <= 0.0f) {
                if ((u.kind != UnitKind::Police) && !sceneSafe(u.scene, time)) {
                    u.staging = stagingPoint(w, u.scene, u.spawnAt);
                    u.staged = false;
                }
                if (u.onFoot)
                    footOut(w, people, u);
                else
                    spawnVehicle(w, traffic, u);
                if (u.phase == ServiceUnit::Phase::Dispatched)
                    u.spawnIn = 2.0f; // no road there: try again shortly
            }
            continue;
        }
        if (!u.onFoot && !traffic.findAgent(u.agent)) {
            // Its vehicle is gone (a ghost that drove off the island's edge, a reset): start over.
            u.phase = ServiceUnit::Phase::Returning;
            u.agent = 0;
            continue;
        }
        if (TrafficAgent* a = traffic.findAgent(u.agent)) {
            u.stoppedFor = a->speed < 0.8f ? u.stoppedFor + dt : 0.0f;
            // On the move but standing still for ages (wedged in somewhere): work out the
            // route again and ease through whatever is in the way.
            const bool travelling = u.phase == ServiceUnit::Phase::Driving || u.phase == ServiceUnit::Phase::Transport ||
                                    (u.phase == ServiceUnit::Phase::Returning && !u.crewOut);
            // An ambulance whose rig died on the way (a crash took the engine out): a second rig
            // takes the transport, and the dead one is left for the tow.
            const bool deadRig = a->car && a->car->crash && (a->car->crash->enginePower() < 0.05f || a->car->crash->exploded);
            u.deadRigFor = deadRig ? u.deadRigFor + dt : 0.0f;
            if (u.kind == UnitKind::Ambulance && u.phase == ServiceUnit::Phase::Transport && u.deadRigFor > 20.0f) {
                const glm::vec3 at = a->car->current.position;
                const glm::vec2 away = glm::normalize(u.hospitalBay - xz(at) + glm::vec2(1e-3f, 0.0f));
                if (TrafficAgent* fresh = traffic.spawnService(w, a->model, a->paint, xz(at) + away * 120.0f, u.hospitalBay, u.id)) {
                    a->unit = 0;
                    a->hold = false;
                    a->orders = {};
                    a->mode = TrafficAgent::Mode::Abandoned;
                    a->lightsOn = false;
                    a->orders.siren = false;
                    u.agent = fresh->id;
                    traffic.setDestination(w, *fresh, u.hospitalBay, true);
                    u.stoppedFor = 0.0f;
                    u.deadRigFor = 0.0f;
                    say(out, "Ambulance: the rig's dead, a second unit is taking the patient");
                    unitSays(time, u, callsign(u) + ", our rig is disabled. Second unit taking the transport.", false, true);
                    continue;
                }
            }
            if (travelling && !a->hold && !a->arrived && u.stoppedFor > 40.0f) {
                traffic.setDestination(w, *a, a->orders.destination);
                a->squeeze = 4.0f;
                a->blockedTime = 0.0f;
                u.stoppedFor = 0.0f;
            }
        }
        switch (u.kind) {
        case UnitKind::Police:
            if (u.k9)
                k9Unit(w, traffic, people, player, u, time, dt, out);
            else if (u.patrol)
                patrolUnit(w, traffic, people, player, u, time, dt, out);
            else
                police(w, traffic, people, physics, player, u, time, dt, out);
            break;
        case UnitKind::Ambulance: ambulance(w, traffic, people, player, u, time, dt, out); break;
        case UnitKind::FireEngine: fireEngine(w, traffic, people, cars, u, time, dt, out); break;
        }
        if (TrafficAgent* a = traffic.findAgent(u.agent); a && a->car && u.kind != UnitKind::Police) {
            const glm::vec3* target = nullptr;
            if (const Incident* inc = incident(u.incident); inc && inc->structureFire)
                for (const StructureFire& f : m_structureFires)
                    if (f.id == inc->structureFire && f.burning)
                        target = &f.hottest;
            workParts(u, *a, target);
        }
        if (TrafficAgent* a = traffic.findAgent(u.agent)) {
            a->orders.siren = u.siren && u.phase != ServiceUnit::Phase::OnScene && u.phase != ServiceUnit::Phase::Staging &&
                              u.phase != ServiceUnit::Phase::Returning && !(u.phase == ServiceUnit::Phase::Blocking && a->hold);
            a->lightsOn = u.lights;
        }
    }

    // Units that are done and out of the way go back into the city (removed).
    for (size_t i = 0; i < m_units.size();) {
        ServiceUnit& u = *m_units[i];
        bool remove = false;
        if (u.onFoot && u.phase == ServiceUnit::Phase::Returning) {
            // Walked off their beat: gone once nobody's near enough to see them go (or after a while anyway).
            bool near = false;
            for (uint32_t id : u.crew)
                if (const Pedestrian* p = people.find(id))
                    near |= flatDistance(p->position, player.feet) < 70.0f;
            remove = (u.phaseTime > 20.0f && !near) || u.phaseTime > 150.0f;
        } else if (u.phase == ServiceUnit::Phase::Returning && !u.crewOut) {
            // Back at the station (it pulls into the garage), its vehicle gone, or hopelessly
            // stuck somewhere nobody can see.
            TrafficAgent* a = traffic.findAgent(u.agent);
            const float far = a ? flatDistance(a->position, player.feet) : 1e9f;
            const float fromHome = a ? glm::length(xz(a->position) - u.home) : 0.0f;
            if (!a || fromHome < 25.0f || (a->arrived && fromHome < 60.0f) || (u.phaseTime > 900.0f && !a->car && far > 260.0f))
                remove = true;
        }
        if (remove) {
            traffic.removeAgent(u.agent);
            for (uint32_t id : u.crew) {
                people.remove(id);
                m_crew.erase(id);
            }
            if (u.patient)
                people.remove(u.patient);
            m_dogs.erase(std::remove_if(m_dogs.begin(), m_dogs.end(), [&](const K9Dog& d) { return d.unit == u.id; }), m_dogs.end());
            m_units.erase(m_units.begin() + std::ptrdiff_t(i));
            continue;
        }
        ++i;
    }
    // Old incidents.
    for (size_t i = 0; i < m_incidents.size();) {
        if (m_incidents[i].closed && time - m_incidents[i].time > 300.0f) {
            m_incidents.erase(m_incidents.begin() + std::ptrdiff_t(i));
            continue;
        }
        ++i;
    }
}

// ---- Police --------------------------------------------------------------------------

void EmergencyServices::police(const World& w, TrafficSystem& traffic, PedestrianSystem& people, const PhysicsWorld& physics,
                               const PlayerStatus& player, ServiceUnit& u, float time, float dt, ServiceEvents& out)
{
    using P = ServiceUnit::Phase;
    using A = Pedestrian::Action;
    TrafficAgent* a = traffic.findAgent(u.agent);
    const bool manhunt = u.incident == 0;
    Incident* inc = manhunt ? nullptr : incident(u.incident);
    const bool hot = m_wanted.hot(time);
    // On foot (setYear): no car; "the car" is wherever the first of them stands.
    glm::vec3 carPos = u.onFoot ? glm::vec3(u.scene.x, 0.0f, u.scene.y) : a->car ? a->car->current.position : a->position;
    if (u.onFoot)
        for (uint32_t id : u.crew)
            if (const Pedestrian* p = people.find(id)) {
                carPos = p->position;
                break;
            }
    const float toPlayer = flatDistance(carPos, player.feet);

    // Officer down: a partner pulls them to cover first (and nobody leaves until that's done).
    const uint32_t rescuer = u.phase == P::OnScene && u.crewOut ? rescueOfficers(w, people, player, u, carPos, time, dt) : 0;

    // The manhunt is over (or this was a report that's done): back to the car and away.
    const bool finished = rescuer == 0 &&
                          (manhunt ? !m_wanted.active() && !(u.phase == P::Blocking && m_block.staged) : (inc == nullptr || inc->closed || (u.phaseTime > (u.detective ? u.canvassFor : 60.0f) && u.phase == P::OnScene)));
    if (finished && u.phase != P::Returning && u.onFoot) {
        // Back to the beat: they walk off the way they came.
        if (inc)
            inc->closed = true;
        u.phase = P::Returning;
        u.phaseTime = 0.0f;
        u.siren = u.lights = false;
        const glm::vec2 away = u.scene + glm::normalize(u.spawnAt - u.scene + glm::vec2(1e-3f, 0.0f)) * 150.0f;
        for (uint32_t id : u.crew)
            if (Pedestrian* p = people.find(id)) {
                p->orders = {};
                p->orders.hasGoal = true;
                p->orders.goal = away;
                p->orders.speed = 1.4f;
                p->orders.arriveWithin = 3.0f;
            }
        return;
    }
    if (u.phase == P::Returning && u.onFoot)
        return;
    if (finished && u.phase != P::Returning) {
        if (!u.crewOut || crewAboard(traffic, people, u, false)) {
            if (inc && inc->type == Incident::Type::Hoax && !inc->closed)
                unitSays(time, u, callsign(u) + radio::pick(m_radioSeed++, {", code four. Nothing here. Looks like the call was unfounded, clearing.",
                                                                             ", code four, it's a bogus call. Somebody's yanking our chain. Back in service."}));
            if (inc)
                inc->closed = true;
            u.phase = P::Returning;
            u.phaseTime = 0.0f;
            u.siren = false;
            u.lights = false;
            a->hold = false;
            a->orders.chase = false;
            a->orders.parkAcross = false;
            u.leavingBlock = false;
            u.blockSlot = -1;
            traffic.setDestination(w, *a, u.home);
        }
        return;
    }
    if (u.phase == P::Returning) {
        a->hold = false;
        return;
    }
    // A report doesn't need sirens; a manhunt uses them until on scene.
    if (manhunt)
        u.siren = true;

    switch (u.phase) {
    case P::Blocking:
        blockingUnit(w, traffic, people, physics, player, u, *a, time, dt, out);
        return;
    case P::Driving: {
        // Where to: the suspect if they're in sight, otherwise where they were last placed.
        const glm::vec2 goal = manhunt ? (hot ? xz(player.feet) : xz(m_wanted.lastKnown())) : xz(inc->position);
        if (glm::length(goal - a->orders.destination) > 25.0f || time - a->lastReplan > 3.0f) {
            traffic.setDestination(w, *a, goal);
            a->lastReplan = time;
        }
        if (manhunt && hot && player.car && toPlayer < 90.0f) {
            u.phase = P::Pursuit;
            u.phaseTime = 0.0f;
            {
                const std::string carText = m_wanted.description().vehicle(time);
                say(out, "Police: in pursuit" + (carText.empty() ? std::string() : " of a " + carText));
                const SuspectDescription& d = m_wanted.description();
                const uint32_t seed = m_radioSeed++;
                const services::StreetTravel st = services::streetTravel(w, player.feet, player.velocity);
                const glm::vec3 v = player.velocity;
                std::string where;
                if (glm::length(glm::vec2(v.x, v.z)) > 2.0f)
                    where = std::string(compassName(v.x, v.z)) + "bound";
                if (!st.street.empty())
                    where += (where.empty() ? "on " : " on ") + st.street + (st.toward.empty() ? "" : " toward " + st.toward);
                std::string car = radio::describeVehicle(d, time, seed);
                if (car.rfind("Suspect vehicle is ", 0) == 0)
                    car = car.substr(19);
                else if (car.rfind("Suspect is driving ", 0) == 0)
                    car = car.substr(19);
                else if (car.rfind("Vehicle is ", 0) == 0)
                    car = car.substr(11);
                else if (car.rfind("In ", 0) == 0) // "In a grey Hoshida Serene." ("in pursuit of In a grey...")
                    car = car.substr(3);
                const size_t dot = car.find('.');
                if (dot != std::string::npos)
                    car = car.substr(0, dot);
                std::string line = callsign(u) + radio::pick(seed, {", I'm in pursuit", ", in pursuit", ", we're in pursuit"}) +
                                   (car.empty() ? std::string() : " of " + car) + (where.empty() ? "" : ", " + where) +
                                   ". Requesting backup.";
                unitSays(time, u, line, true);
                dispatchSays(time + 0.4f, "Copy, " + callsign(u) + " in pursuit. All units, " +
                                              (where.empty() ? std::string("respond to assist.") : "suspect is " + where + ". Respond to assist."));
                u.radioAt = time;
            }
            break;
        }
        const bool closeEnough = manhunt && hot && !player.car && toPlayer < 30.0f;
        if (a->arrived || closeEnough || (u.phaseTime > 8.0f && glm::length(goal - xz(carPos)) < 14.0f && a->speed < 1.0f) ||
            (glm::length(goal - xz(carPos)) < 50.0f && u.stoppedFor > 10.0f) ||
            // Detectives aren't in a hurry or under lights: wedged in traffic or a fender-bender a
            // few blocks off, they park where they are and walk the rest.
            (u.detective && u.stoppedFor > 25.0f && glm::length(goal - xz(carPos)) < 250.0f)) {
            a->hold = true;
            u.phase = P::OnScene;
            u.phaseTime = 0.0f;
            crewOut(w, traffic, people, u);
            if (time - u.radioAt > 6.0f) {
                u.radioAt = time;
                sceneReport(w, people, u, inc, player, manhunt, time);
            }
        }
        break;
    }
    case P::Pursuit: {
        a->hold = false;
        a->orders.chase = true;
        a->orders.destination = xz(player.feet);
        a->orders.targetVelocity = xz(player.velocity);
        if (hot && time - u.radioAt > 18.0f) {
            // Calling the pursuit as it goes.
            u.radioAt = time;
            const services::StreetTravel st = services::streetTravel(w, player.feet, player.velocity);
            const glm::vec3 v = player.velocity;
            const float kmh = glm::length(glm::vec2(v.x, v.z)) * 3.6f;
            if (!st.street.empty() && kmh > 8.0f) {
                const uint32_t seed = m_radioSeed++;
                const int mph = int(kmh * 0.621f / 5.0f + 0.5f) * 5;
                unitSays(time, u, callsign(u) + radio::pick(seed, {", still in pursuit, now ", ", suspect is now ", ", we're "}) +
                                      compassName(v.x, v.z) + "bound on " + st.street +
                                      (st.toward.empty() ? "" : radio::pick(seed + 1, {" approaching ", " coming up on "}) + st.toward) +
                                      (mph >= 40 ? ", speeds about " + std::to_string(mph) + "." : "."));
            }
        }
        if (!hot) {
            // Lost them: search where they were last seen.
            unitSays(time, u, callsign(u) + (m_radioSeed++ % 2u ? std::string(", I've lost visual. Setting up a search in the area.")
                                                                 : ", we lost the suspect. Last seen near " + services::radioPlace(w, m_wanted.lastKnown()) + "."));
            a->orders.chase = false;
            traffic.setDestination(w, *a, xz(m_wanted.lastKnown()));
            u.phase = P::Driving;
            u.phaseTime = 0.0f;
        } else if (player.car && m_carStillFor > 1.5f && toPlayer < 16.0f) {
            // Stopped, with a cruiser on them: out, and up to the car.
            a->orders.chase = false;
            a->hold = true;
            u.phase = P::OnScene;
            u.phaseTime = 0.0f;
            crewOut(w, traffic, people, u);
        } else if (!player.car && toPlayer < 35.0f) {
            // Out of the car and running: after them on foot.
            a->orders.chase = false;
            a->hold = true;
            u.phase = P::OnScene;
            u.phaseTime = 0.0f;
            crewOut(w, traffic, people, u);
        }
        break;
    }
    case P::OnScene: {
        // The suspect drove off while we were out: back in and after them.
        if (!u.onFoot && manhunt && hot && player.car && (toPlayer > 25.0f || (toPlayer > 10.0f && glm::length(xz(player.velocity)) > 5.0f))) {
            if (crewAboard(traffic, people, u, true)) {
                a->hold = false;
                u.phase = P::Pursuit;
                u.phaseTime = 0.0f;
            }
            return;
        }
        if (!u.crewOut)
            crewOut(w, traffic, people, u);
        break;
    }
    default:
        break;
    }
    if (u.phase != P::OnScene || !u.crewOut)
        return;

    // The officers.
    const glm::vec3 scene = manhunt ? m_wanted.lastKnown() : inc->position;
    for (size_t i = 0; i < u.crew.size(); ++i) {
        Pedestrian* p = people.find(u.crew[i]);
        if (!p || p->hidden || p->state != Pedestrian::State::Responding || p->id == rescuer)
            continue;
        CrewState& cs = m_crew[p->id];
        Pedestrian::Orders& o = p->orders;
        cs.timer -= dt;
        const glm::vec3 eye = p->position + glm::vec3(0.0f, 1.6f, 0.0f);
        const float dist = flatDistance(p->position, player.feet);
        const bool seesSuspect = manhunt && time - cs.lastSaw < 2.5f;
        const bool dangerous = m_wanted.stars() >= 3;
        o.hasFace = false;

        if (manhunt && seesSuspect && player.car && glm::length(xz(player.velocity)) < 3.0f && dist < 30.0f) {
            if (boxedIn(people, player, u, i, time, dt, out) && out.busted)
                return; // in custody: the manhunt's over
            continue;
        }
        if (manhunt && seesSuspect && !player.car) {
            // On to the suspect, on foot.
            o.hasFace = true;
            o.face = player.chest;
            const bool armed = player.weaponOut;
            const glm::vec3 toOfficer = p->position - player.feet;
            const bool aimedAt = player.aiming && glm::length(toOfficer) > 0.1f &&
                                 glm::dot(glm::normalize(glm::vec2(toOfficer.x, toOfficer.z)),
                                          glm::normalize(glm::vec2(player.aimDirection.x, player.aimDirection.z) + glm::vec2(1e-4f))) > 0.9f;
            if (aimedAt && m_wanted.stars() < 3) {
                crime(3, player.feet, time, player.description, true);
                say(out, "Officer: \"Drop the weapon!\" (you aimed at police: 3 stars)");
            }
            if ((dangerous && (armed || m_wanted.stars() >= 4)) || aimedAt || u.army) {
                // Armed and dangerous: take cover behind distance and shoot.
                // (Unarmed, even after a shooting, they try to take you in alive. Soldiers at six
                // stars don't: they shoot, in short rifle bursts, from further off.)
                cs.task = Task::Shoot;
                o.action = A::AimPistol;
                o.hasGoal = dist > (u.army ? 35.0f : 22.0f);
                o.goal = xz(player.feet);
                o.speed = u.army ? 3.6f : 3.2f;
                o.arriveWithin = u.army ? 28.0f : 18.0f;
                cs.shootIn -= dt;
                const float reach = u.army ? 85.0f : 45.0f;
                if (cs.shootIn <= 0.0f && dist < reach && !p->disarmed && canSee(physics, eye, player.chest)) {
                    Random rng(hashOf(p->id, uint64_t(time * 100.0f)));
                    // A rifle burst: three rounds close together, then a pause to re-aim.
                    if (u.army)
                        cs.shootIn = (++cs.burst % 3 != 0) ? rng.range(0.09f, 0.13f) : rng.range(0.7f, 1.4f);
                    else
                        cs.shootIn = rng.range(0.55f, 1.3f);
                    const glm::vec3 muzzle = p->bones[ForeArmR].position +
                                             p->bones[ForeArmR].rotation * glm::vec3(0.0f, -0.42f, 0.0f);
                    if (u.army)
                        out.rifleShots.push_back({muzzle, player.chest + glm::vec3(rng.range(-0.6f, 0.6f), rng.range(-0.4f, 0.5f), rng.range(-0.6f, 0.6f))});
                    else
                        out.shots.push_back(muzzle);
                    o.lastShot = time;
                    if (time - m_lastShotsOnAir > 30.0f) {
                        m_lastShotsOnAir = time;
                        const services::StreetTravel st = services::streetTravel(w, player.feet, {});
                        const std::string where = st.street.empty() ? std::string("") : st.street;
                        const uint32_t k = m_radioSeed++;
                        std::string line;
                        switch (k % 7u) {
                        case 0: line = ", shots fired! Shots fired" + (where.empty() ? std::string("!") : ", " + where + "!") + " Suspect is shooting at officers!"; break;
                        case 1: line = ", we're taking fire" + (where.empty() ? std::string("") : " on " + where) + "! Need units now!"; break;
                        case 2: line = ", ten-thirty-three! Shots fired at police" + (where.empty() ? std::string("!") : ", " + where + "!"); break;
                        case 3: line = ", he's shooting at us! " + (where.empty() ? std::string("Get me backup!") : where + ", get me backup!"); break;
                        case 4: line = ", rounds incoming" + (where.empty() ? std::string("") : ", " + where) + "! Officers under fire!"; break;
                        case 5: line = ", shots fired, shots fired! " + std::string(radio::pick(k, {"We're pinned down!", "Suspect is firing on us!", "Send everybody!"})); break;
                        default: line = ", still taking fire" + (where.empty() ? std::string("!") : " at " + where + "!") + " Expedite!"; break;
                        }
                        unitSays(time, u, callsign(u) + line, true);
                    }
                    Disturbance g;
                    g.kind = Disturbance::Kind::Gunshot;
                    g.position = muzzle;
                    g.radius = 80.0f;
                    out.disturbances.push_back(g);
                    const float speed = glm::length(xz(player.velocity));
                    float hit = (u.army ? 0.5f : 0.62f) - dist * (u.army ? 0.005f : 0.011f) - speed * 0.045f;
                    if (player.car)
                        hit *= 0.35f;
                    if (player.down)
                        hit *= 0.6f;
                    if (rng.chance(std::clamp(hit, 0.06f, 0.7f))) {
                        const float dmg = u.army ? rng.range(14.0f, 24.0f) : rng.range(9.0f, 17.0f); // 5.56 rifle vs 9 mm
                        // Where it lands: mostly centre mass, sometimes a limb, now and then the head.
                        const float z = rng.range(0.0f, 1.0f);
                        out.playerDamage += dmg;
                        out.playerHits.push_back({dmg, z < 0.07f ? 0 : z < 0.55f ? 1 : z < 0.77f ? 2 : 3, muzzle, p->id});
                    }
                }
            } else if (armed) {
                // Gun out but not pointed at anyone: hold them at gunpoint and tell them to drop it.
                cs.task = Task::Comply;
                o.action = A::AimPistol;
                o.hasGoal = dist > 9.0f;
                o.goal = xz(player.feet);
                o.speed = 3.0f;
                o.arriveWithin = 7.0f;
                if (i == 0) {
                    m_complyTimer += dt;
                    if (m_complyTimer > 3.0f && !m_complyOnAir) {
                        m_complyOnAir = true;
                        unitSays(time, u, callsign(u) + ", I've got the suspect at gunpoint. Refusing to drop the weapon. Step it up!", true);
                    }
                    if (m_complyTimer > 7.0f) {
                        m_complyTimer = 0.0f;
                        crime(3, player.feet, time, player.description, true);
                        say(out, "Officer: \"Shots, shots!\" (you didn't drop it: 3 stars)");
                    } else if (m_complyTimer < dt * 1.5f) {
                        say(out, "Officer: \"Police! Drop the gun!\"");
                    }
                }
            } else {
                // Unarmed: run them down and cuff them.
                m_complyTimer = 0.0f;
                o.hasGoal = true;
                o.goal = xz(player.feet) + xz(player.velocity) * 0.25f;
                o.speed = 5.9f + float(p->id % 3) * 0.2f;
                o.arriveWithin = 0.9f;
                o.action = dist < 6.0f ? A::Cuff : A::None;
                cs.task = dist < 1.8f ? Task::Arrest : Task::Chase;
                if (cs.task == Task::Chase && dist > 6.0f && glm::length(xz(player.velocity)) > 3.0f && time - m_lastFootPursuit > 20.0f) {
                    m_lastFootPursuit = time;
                    const services::StreetTravel st = services::streetTravel(w, player.feet, player.velocity);
                    unitSays(time, u, callsign(u) + radio::pick(m_radioSeed++, {", foot pursuit! Suspect running ", ", I'm in foot pursuit, ",
                                                                               ", suspect is running! Foot pursuit, "}) +
                                          compassName(player.velocity.x, player.velocity.z) +
                                          (st.street.empty() ? std::string("") : " on " + st.street) + "!", true);
                }
                if (cs.task == Task::Arrest && arrests && (glm::length(xz(player.velocity)) < 2.2f || player.down)) {
                    m_arrestTimer += dt;
                    if (m_arrestTimer > 2.2f) {
                        m_arrestTimer = 0.0f;
                        out.busted = true;
                        say(out, "Busted! Taken to " + u.homeName);
                        unitSays(time, u, callsign(u) + radio::pick(m_radioSeed++, {", one in custody. Code four.", ", suspect in custody. Code four, show me transporting.",
                                                                                    ", I've got one detained. Code four."}));
                        dispatchSays(time + 0.3f, "Copy, " + callsign(u) + ", code four. All units, code four, suspect in custody.");
                        standDown(); // in custody: the manhunt's over
                        return;
                    }
                } else if (i == 0) {
                    m_arrestTimer = std::max(0.0f, m_arrestTimer - dt);
                }
            }
            continue;
        }

        // No suspect in sight.
        if (manhunt) {
            // Search around where the suspect was last placed.
            if (cs.task != Task::Search || cs.timer <= 0.0f || p->atGoal()) {
                if (cs.task == Task::Search && p->atGoal() && cs.timer > 0.0f) {
                    // Arrived: look around for a moment.
                    o.hasGoal = false;
                    o.action = (p->id + uint32_t(time)) % 4 == 0 ? A::Radio : A::None;
                    if (cs.timer > 3.0f)
                        cs.timer = 3.0f;
                    continue;
                }
                Random rng(hashOf(p->id, uint64_t(time * 3.0f), 77));
                const float r = std::min(m_wanted.searchRadius(time), 140.0f);
                const float ang = rng.range(0.0f, 2.0f * kPi);
                cs.point = xz(scene) + glm::vec2(std::cos(ang), std::sin(ang)) * rng.range(r * 0.2f, r);
                cs.task = Task::Search;
                cs.timer = 14.0f;
                o.hasGoal = true;
                o.goal = cs.point;
                o.speed = m_wanted.stars() >= 2 ? 3.4f : 2.2f;
                o.arriveWithin = 1.5f;
                o.action = m_wanted.stars() >= 3 ? A::PistolLow : A::None;
            }
            continue;
        }

        // An accident report: walk over, take notes, talk to whoever's about.
        switch (cs.task) {
        case Task::Idle:
            cs.task = Task::Investigate;
            o.hasGoal = true;
            o.goal = xz(scene) + glm::vec2(i == 0 ? 2.5f : -2.5f, 1.5f);
            o.speed = 1.5f;
            o.arriveWithin = 1.0f;
            o.action = A::None;
            cs.timer = 30.0f;
            break;
        case Task::Investigate:
            if (p->atGoal()) {
                o.action = i == 0 ? A::Notepad : A::Radio;
                o.hasFace = true;
                o.face = scene;
                if (cs.timer < 18.0f && (i == 1 || u.detective)) {
                    // Find a witness to talk to (detectives: everyone about, one after another).
                    float best = u.detective ? 45.0f : 25.0f;
                    cs.other = 0;
                    for (const auto& q : people.people())
                        if (q->role == Pedestrian::Role::Civilian && !q->hidden && q->state != Pedestrian::State::Down &&
                            q->state != Pedestrian::State::Ragdoll && q->state != Pedestrian::State::Fleeing &&
                            flatDistance(q->position, p->position) < best &&
                            std::find(u.canvassed.begin(), u.canvassed.end(), q->id) == u.canvassed.end()) {
                            best = flatDistance(q->position, p->position);
                            cs.other = q->id;
                        }
                    if (cs.other) {
                        cs.task = Task::Interview;
                        cs.timer = 30.0f;
                        if (u.detective)
                            u.canvassed.push_back(cs.other); // (the partner picks someone else)
                    } else if (u.detective) {
                        // Nobody left to ask here: walk the scene a little further out.
                        Random rng(hashOf(p->id, uint64_t(time), 41));
                        const float ang = rng.range(0.0f, 2.0f * kPi);
                        o.goal = xz(scene) + glm::vec2(std::cos(ang), std::sin(ang)) * rng.range(6.0f, 22.0f);
                        o.hasGoal = true;
                        o.action = A::None;
                        cs.timer = 26.0f;
                    }
                }
            }
            break;
        case Task::Interview:
            if (Pedestrian* q = people.find(cs.other)) {
                o.hasGoal = true;
                o.goal = xz(q->position) + glm::normalize(xz(p->position - q->position) + glm::vec2(1e-3f)) * 1.3f;
                o.speed = 1.5f;
                o.arriveWithin = 0.4f;
                o.hasFace = true;
                o.face = q->position + glm::vec3(0, 1.5f, 0);
                o.action = A::Talk;
                if (flatDistance(q->position, p->position) < 2.0f && (q->state == Pedestrian::State::Walking || q->state == Pedestrian::State::Idle)) {
                    // They stop to answer.
                    q->state = Pedestrian::State::Idle;
                    q->stateTime = std::min(q->stateTime, 0.0f);
                    if (u.detective && cs.slot == 0) {
                        cs.slot = 1; // (once per person)
                        out.interviews.push_back({q->id, u.incident});
                    }
                    if (u.detective && cs.timer > 12.0f)
                        cs.timer = 12.0f; // a few questions, a card with a number on it
                }
                // Detectives: on to the next one.
                if (u.detective && cs.timer <= 0.0f) {
                    cs.task = Task::Investigate;
                    cs.other = 0;
                    cs.slot = 0;
                    cs.timer = 17.0f;
                    o.action = A::Notepad;
                }
            } else {
                cs.task = Task::Investigate;
                cs.other = 0;
            }
            break;
        default:
            break;
        }
    }
}

// ---- Officer down ---------------------------------------------------------------------

uint32_t EmergencyServices::rescueOfficers(const World& w, PedestrianSystem& people, const PlayerStatus& player, ServiceUnit& u,
                                           const glm::vec3& carPos, float time, float dt)
{
    using A = Pedestrian::Action;
    using T = CrewState::Task;
    // Already on it?
    Pedestrian* helper = nullptr;
    Pedestrian* hurt = nullptr;
    for (uint32_t id : u.crew) {
        Pedestrian* p = people.find(id);
        if (!p || p->hidden)
            continue;
        const T t = m_crew[id].task;
        if (p->state == Pedestrian::State::Responding && (t == T::Rescue || t == T::Drag || t == T::FirstAid)) {
            helper = p;
            hurt = people.find(m_crew[id].other);
        }
    }
    if (helper && (!hurt || hurt->hidden || hurt->wounds.dead ||
                   (hurt->state != Pedestrian::State::Down && hurt->state != Pedestrian::State::Carried))) {
        if (hurt && hurt->state == Pedestrian::State::Carried)
            hurt->state = Pedestrian::State::Down;
        m_crew[helper->id].task = T::Idle; // nothing more to do for them
        helper->orders.action = A::None;
        return 0;
    }
    if (!helper) {
        // Someone of ours on the ground, alive, out in the open?
        for (uint32_t id : u.crew) {
            Pedestrian* p = people.find(id);
            if (p && !p->hidden && p->state == Pedestrian::State::Down && !p->wounds.dead && !m_crew[id].inCover &&
                flatDistance(p->position, carPos) < 35.0f) {
                hurt = p;
                break;
            }
        }
        if (!hurt)
            return 0;
        float best = 60.0f; // a partner off chasing someone runs back for them
        for (uint32_t id : u.crew) {
            Pedestrian* p = people.find(id);
            if (p && !p->hidden && p->state == Pedestrian::State::Responding && p->id != hurt->id) {
                const float d = flatDistance(p->position, hurt->position);
                if (d < best)
                    best = d, helper = p;
            }
        }
        if (!helper)
            return 0;
        CrewState& cs = m_crew[helper->id];
        cs.task = T::Rescue;
        cs.other = hurt->id;
        cs.timer = 0.0f;
        unitSays(time, u, callsign(u) + radio::pick(m_radioSeed++, {", officer down! Officer down! I'm going to get my partner!",
                                                                      ", my partner's hit! Officer down, I'm pulling them out!"}),
                 true);
    }
    CrewState& cs = m_crew[helper->id];
    Pedestrian::Orders& o = helper->orders;
    cs.timer += dt;
    // Cover: the far side of the patrol car from the shooter.
    glm::vec2 away = xz(carPos) - xz(player.feet);
    away = glm::length(away) > 0.1f ? glm::normalize(away) : glm::vec2(0.0f, 1.0f);
    const glm::vec2 cover = xz(carPos) + away * 3.4f; // clear of the bodywork
    const glm::vec3 pelvis = hurt->bones[Pelvis].position;
    const glm::vec3 head = hurt->bones[Head].position;
    switch (cs.task) {
    case T::Rescue: {
        // Run to their head and grab them by the collar.
        o.hasGoal = true;
        o.goal = xz(head) + glm::normalize(xz(head - pelvis) + glm::vec2(1e-3f, 0.0f)) * 0.55f;
        o.speed = 5.0f;
        o.arriveWithin = 0.4f;
        o.action = A::None;
        o.hasFace = true;
        o.face = pelvis;
        // (Or close enough and not getting any closer: a car door, a bystander or the body itself in the way.)
        if (helper->atGoal() || flatDistance(helper->position, head) < 0.8f ||
            (cs.timer > 6.0f && flatDistance(helper->position, head) < 1.6f)) {
            if (glm::length(xz(pelvis) - cover) < 1.2f) {
                cs.task = T::FirstAid; // already as safe as it gets
                m_crew[hurt->id].inCover = true;
            } else {
                cs.task = T::Drag;
                hurt->state = Pedestrian::State::Carried; // moved by hand from here (see below)
                hurt->stateTime = 0.0f;
            }
            cs.timer = 0.0f;
        } else if (cs.timer > 25.0f) {
            cs.task = T::Idle; // can't get to them
            m_crew[hurt->id].inCover = true;
        }
        break;
    }
    case T::Drag: {
        // Backwards to cover, bent over, hauling them along the ground: the rescuer
        // backs up past the cover spot so it's the wounded officer who ends up in it.
        o.hasGoal = true;
        bool towardCover = true;
        {
            // Round the car, not through it: when the straight way to cover runs past the
            // bodywork, haul them to its end first (backing into the car, the rescuer stuck
            // there and the 20 s ran out with them still out in the open).
            glm::vec2 target = cover;
            const glm::vec2 car = xz(carPos), from = xz(pelvis), seg = cover - from;
            const float len2 = glm::dot(seg, seg);
            const float t = len2 > 1e-4f ? std::clamp(glm::dot(car - from, seg) / len2, 0.0f, 1.0f) : 0.0f;
            constexpr float kCarClear = 2.6f; // half a patrol car's length, and a little
            if (t > 0.05f && t < 0.95f && glm::length(from + seg * t - car) < kCarClear) {
                const glm::vec2 along = seg / std::sqrt(len2);
                glm::vec2 side{-along.y, along.x};
                if (glm::dot(from - car, side) < 0.0f)
                    side = -side; // the end of the car on their side
                target = car + side * 3.2f;
                towardCover = glm::length(from - target) < 1.0f;
                if (towardCover)
                    target = cover; // round it: on to cover
            }
            const glm::vec2 toTarget = target - from;
            const float gap = glm::length(toTarget);
            o.goal = gap > 0.05f ? target + toTarget / gap * 1.5f : target;
        }
        o.speed = 1.3f;
        o.arriveWithin = 0.4f;
        o.action = A::Drag;
        o.hasFace = true;
        o.face = pelvis;
        // Their body follows, head first, about an arm's length in front of the hands.
        glm::vec2 toBody = xz(pelvis) - xz(helper->position);
        toBody = glm::length(toBody) > 0.05f ? glm::normalize(toBody) : glm::vec2(0.0f, 1.0f);
        const glm::vec2 wantHead = xz(helper->position) + toBody * 0.75f;
        const glm::vec2 shift = wantHead - xz(head);
        if (glm::length(shift) > 0.01f) {
            const float dy = people.groundHeight(w, xz(pelvis) + shift) - people.groundHeight(w, xz(pelvis));
            const glm::vec3 d{shift.x, dy, shift.y};
            for (auto& b : hurt->bones)
                b.position += d;
            hurt->position += glm::vec3(d.x, 0.0f, d.z);
        }
        if (glm::length(xz(pelvis) - cover) < 0.8f || (helper->atGoal() && towardCover) || cs.timer > 30.0f) {
            hurt->state = Pedestrian::State::Down;
            hurt->stateTime = 0.0f;
            m_crew[hurt->id].inCover = true;
            cs.task = T::FirstAid;
            cs.timer = 0.0f;
            unitSays(time, u, callsign(u) + radio::pick(m_radioSeed++, {", I've got my partner behind the car. Need EMS forthwith!",
                                                                          ", partner's in cover, I'm putting pressure on it. Get me a medic!"}),
                     true);
            dispatchSays(time + 2.5f, "EMS is rolling to " + callsign(u) + ", code three.", true);
        }
        break;
    }
    case T::FirstAid: {
        // Kneeling over them, pressing on the wound: it slows the bleeding, it doesn't stop it.
        o.hasGoal = true;
        const glm::vec2 axis = glm::length(xz(head - pelvis)) > 0.05f ? glm::normalize(xz(head - pelvis)) : glm::vec2(0, 1);
        o.goal = xz(pelvis) + glm::vec2(-axis.y, axis.x) * 0.7f + axis * 0.2f;
        o.speed = 2.0f;
        o.arriveWithin = 0.5f;
        o.hasFace = true;
        o.face = pelvis;
        if (helper->atGoal() || flatDistance(helper->position, pelvis) < 1.3f) {
            o.action = A::Kneel;
            hurt->wounds.treat(dt * 0.25f);
        }
        // Once it's under control (or the suspect is right on top of them), back to the fight.
        if (cs.timer > 15.0f || (m_wanted.hot(time) && flatDistance(helper->position, player.feet) < 12.0f)) {
            cs.task = T::Idle;
            o.action = A::None;
            return 0;
        }
        break;
    }
    default: break;
    }
    return helper->id;
}

// ---- Ambulances ----------------------------------------------------------------------

void EmergencyServices::findCasualties(const World& w, PedestrianSystem& people, const PlayerStatus& player, float time)
{
    // Triage: the living first, the worst bleeding first; the dead last (a
    // crew sent to someone already gone is a crew not saving someone else).
    std::vector<Pedestrian*> order;
    for (const auto& pp : people.people())
        if (pp->state == Pedestrian::State::Down && !pp->hidden)
            order.push_back(pp.get());
    std::stable_sort(order.begin(), order.end(), [](const Pedestrian* a, const Pedestrian* b) {
        if (a->wounds.dead != b->wounds.dead)
            return !a->wounds.dead;
        return a->wounds.bleedRate() > b->wounds.bleedRate();
    });
    // Someone shot is still going down (reeling, or a ragdoll for a few seconds before they lie still): they
    // count as living casualties waiting for a crew, so the dead beside them don't take the ambulances first.
    // (The dead go down at once, the living 2-16 s later: the first calls went to the bodies and the
    // wounded bled out waiting.)
    std::vector<const Pedestrian*> stillGoingDown;
    for (const auto& pp : people.people())
        if (!pp->hidden && !pp->wounds.dead && pp->wounds.hurt() &&
            (pp->state == Pedestrian::State::Ragdoll || pp->state == Pedestrian::State::Down) &&
            std::find(m_patients.begin(), m_patients.end(), pp->id) == m_patients.end())
            stillGoingDown.push_back(pp.get());
    for (Pedestrian* pp : order) {
        const Pedestrian& p = *pp;
        if (std::find(m_patients.begin(), m_patients.end(), p.id) != m_patients.end())
            continue;
        if (p.wounds.dead) {
            bool living = false;
            for (const Pedestrian* q : stillGoingDown)
                living |= flatDistance(q->position, p.position) < 30.0f;
            if (living)
                continue; // (their turn comes once the living have crews)
        }
        auto it = m_downSince.find(p.id);
        if (it == m_downSince.end()) {
            m_downSince[p.id] = time;
            continue;
        }
        // Teo phoned it in: no waiting for someone else to call.
        const bool phoned = time - m_callAmbulanceTime < 90.0f && glm::length(xz(p.position) - m_callAmbulanceAt) < 150.0f;
        if (time - it->second < 8.0f && !phoned)
            continue;
        // Somebody calls an ambulance (if anyone's around to see).
        bool witness = phoned || flatDistance(player.feet, p.position) < 60.0f;
        for (const auto& q : people.people())
            if (!witness && q->id != p.id && q->state != Pedestrian::State::Down && flatDistance(q->position, p.position) < 60.0f)
                witness = true;
        if (!witness)
            continue;
        int active = 0;
        for (const auto& u : m_units)
            if (u->kind == UnitKind::Ambulance && u->phase != ServiceUnit::Phase::Returning)
                ++active;
        if (active >= maxAmbulances)
            break;
        // The nearest free ambulance (none anywhere: the call waits).
        ServiceUnit* u = dispatch(w, UnitKind::Ambulance, xz(p.bones[Pelvis].position), m_nextIncident, true, time);
        if (!u)
            break;
        Incident inc;
        inc.id = m_nextIncident++;
        inc.type = Incident::Type::Medical;
        inc.position = p.bones[Pelvis].position;
        {
            const damage::SceneSeverity sev = damage::assessScene(people, p.bones[Pelvis].position, 15.0f);
            inc.what = p.wounds.hurt() ? sev.summary() : "someone hurt and lying in the street";
        }
        inc.time = time;
        inc.patient = p.id;
        m_incidents.push_back(inc);
        m_patients.push_back(p.id);
        pp->keep = true;
        u->patient = p.id;
        m_pendingMessages.push_back({time, "911: " + inc.what + ". Ambulance from " + u->homeName + ", ETA " + seconds(u->eta)});
        if (p.wounds.hurt()) {
            const damage::SceneSeverity sev = damage::assessScene(people, p.bones[Pelvis].position, 15.0f);
            crewDispatch(time + 1.0f, *u, callsign(*u) + ", respond to " + (sev.gunshot > 0 ? "a shooting, " : "an injured person, ") +
                                          services::radioPlace(w, inc.position) + ". Caller reports " + sev.summary() + ". Code three.");
        } else {
            crewDispatch(time + 1.0f, *u, callsign(*u) + ", respond to a person down, " + services::radioPlace(w, inc.position) +
                                          ". Caller reports they're not moving. Code three.");
        }
        unitSays(time + 1.3f, *u, callsign(*u) + ", copy, en route.", false, true);
    }
}

void EmergencyServices::ambulance(const World& w, TrafficSystem& traffic, PedestrianSystem& people, const PlayerStatus& player,
                                  ServiceUnit& u, float time, float dt, ServiceEvents& out)
{
    (void)player;
    using P = ServiceUnit::Phase;
    using A = Pedestrian::Action;
    TrafficAgent* a = traffic.findAgent(u.agent);
    Pedestrian* patient = people.find(u.patient);
    const glm::vec3 carPos = a->car ? a->car->current.position : a->position;
    glm::vec3 vpos;
    glm::quat vrot;
    vehiclePose(traffic, u, vpos, vrot);
    const glm::vec3 rear = vpos + vrot * glm::vec3(0.0f, 0.0f, -m_models[size_t(m_ambulanceModel)].halfExtents.z - 1.2f);

    if (!patient && u.phase != P::Transport && u.phase != P::Returning) {
        // The patient is gone (got up and left, tidied away): nothing to do here.
        if (!u.crewOut || crewAboard(traffic, people, u, false)) {
            u.phase = P::Returning;
            u.phaseTime = 0.0f;
            a->hold = false;
            traffic.setDestination(w, *a, u.home);
        }
        return;
    }

    switch (u.phase) {
    case P::Driving: {
        const bool safe = sceneSafe(u.scene, time);
        const float toScene = glm::length(xz(carPos) - u.scene);
        if (!safe && !u.staged && toScene < 170.0f) {
            // Not going in yet: wait a block or two back.
            if (glm::length(u.staging) < 1.0f)
                u.staging = stagingPoint(w, u.scene, xz(carPos));
            u.staged = true;
            traffic.setDestination(w, *a, u.staging);
            say(out, "Ambulance staging back: the scene isn't safe yet");
            unitSays(time, u, callsign(u) + ", we're staging a block back. Advise when the scene is secure.");
            crewDispatch(time + 0.3f, u, "Copy, " + callsign(u) + ", hold your position. Police are still on scene.", false, true);
        }
        if (u.staged && a->arrived) {
            a->hold = true;
            u.phase = P::Staging;
            u.phaseTime = 0.0f;
            u.safeFor = 0.0f;
        } else if (!u.staged && (a->arrived || (toScene < 16.0f && a->speed < 0.8f && u.phaseTime > 5.0f) ||
                                 (toScene < 50.0f && u.stoppedFor > 10.0f))) {
            a->hold = true;
            u.phase = P::OnScene;
            u.phaseTime = 0.0f;
            crewOut(w, traffic, people, u);
            for (size_t i = 0; i < u.crew.size(); ++i)
                m_crew[u.crew[i]].task = Task::ToPatient;
            if (const Pedestrian* patient = people.find(u.patient)) {
                const float hurt = patient->injury;
                unitSays(time, u, callsign(u) + ", on scene. " +
                                      (hurt > 0.9f ? std::string("Patient is unresponsive, heavy bleeding. We're working on them.")
                                       : hurt > 0.6f ? std::string("Patient is conscious, serious injuries. Packaging for transport.")
                                                     : std::string("Patient is alert and talking. Minor injuries.")));
            }
        }
        break;
    }
    case P::Staging:
        u.safeFor = sceneSafe(u.scene, time) ? u.safeFor + dt : 0.0f;
        if (u.safeFor > 4.0f) {
            say(out, "Ambulance: scene's safe, going in");
            crewDispatch(time, u, callsign(u) + ", police advise the scene is secure. You're clear to go in.");
            a->hold = false;
            u.staged = false;
            u.staging = {0.0f, 0.0f};
            traffic.setDestination(w, *a, xz(patient->bones[Pelvis].position));
            u.phase = P::Driving;
            u.phaseTime = 0.0f;
        }
        break;
    case P::OnScene: {
        if (u.loaded) {
            // The patient's aboard: off to the hospital once the crew are.
            if (crewAboard(traffic, people, u, false)) {
                const Station* h = services::nearest(w, StationKind::Hospital, xz(carPos));
                u.hospital = h ? h->name : "the hospital";
                u.hospitalBay = h ? h->bay : u.home;
                a->hold = false;
                u.siren = patient->injury > 0.75f;
                a->orders.stopShort = 0.0f;
                traffic.setDestination(w, *a, u.hospitalBay);
                u.phase = P::Transport;
                u.phaseTime = 0.0f;
                for (Incident& i : m_incidents)
                    if (i.id == u.incident)
                        i.closed = true;
                say(out, "Ambulance: transporting to " + u.hospital + (u.siren ? " (lights and siren)" : ""));
                unitSays(time, u, callsign(u) + ", transporting one to " + u.hospital + (u.siren ? ", code three. Patient is critical." : ", code two. Patient is stable."));
            }
            break;
        }
        // Pull back out if it turns ugly before the patient's aboard.
        if (!sceneSafe(u.scene, time) && !u.stretcherOut) {
            for (uint32_t id : u.crew)
                if (Pedestrian* m = people.find(id))
                    m->orders.action = A::None;
        }
        const glm::vec3 pelvis = patient->bones[Pelvis].position;
        const glm::vec3 head = patient->bones[Head].position;
        glm::vec2 axis = xz(head - pelvis);
        axis = glm::length(axis) > 0.05f ? glm::normalize(axis) : glm::vec2(0, 1);
        const glm::vec2 side{-axis.y, axis.x};
        bool allTreating = true, allCarrying = true;
        for (size_t i = 0; i < u.crew.size(); ++i) {
            Pedestrian* m = people.find(u.crew[i]);
            if (!m || m->hidden || m->state != Pedestrian::State::Responding)
                continue;
            CrewState& cs = m_crew[m->id];
            Pedestrian::Orders& o = m->orders;
            const float s = i == 0 ? 1.0f : -1.0f;
            switch (cs.task) {
            case Task::ToPatient:
            case Task::Treat: {
                // Kneel either side of them, working on their chest.
                o.hasGoal = true;
                o.goal = xz(pelvis) + side * (0.75f * s) + axis * 0.25f;
                o.speed = 2.6f;
                o.arriveWithin = 0.3f;
                o.hasFace = true;
                o.face = pelvis + glm::vec3(axis.x, 0.0f, axis.y) * 0.3f;
                if (m->atGoal() && sceneSafe(u.scene, time)) {
                    if (cs.task == Task::ToPatient) {
                        cs.task = Task::Treat;
                        cs.timer = 0.0f;
                    }
                    o.action = A::Kneel;
                    cs.timer += dt;
                    patient->wounds.treat(dt); // pressure, packing, a tourniquet: the bleeding slows
                } else {
                    o.action = A::None;
                }
                if (cs.task != Task::Treat || cs.timer < 12.0f)
                    allTreating = false;
                allCarrying = false;
                break;
            }
            case Task::Carry:
                break;
            default:
                cs.task = Task::ToPatient;
                allTreating = allCarrying = false;
                break;
            }
        }
        if (allTreating && !u.stretcherOut && patient->wounds.dead) {
            // Nothing to be done: they call it, cover the body and leave it for the coroner.
            patient->wounds.covered = true;
            patient->keep = false;
            const damage::SceneSeverity sev = damage::assessScene(people, pelvis, 20.0f);
            say(out, "Paramedics: no pulse, calling it. Body covered for the coroner");
            unitSays(m_time, u, callsign(u) + ", we've got a DOA, " + sev.summary() + ". Requesting the coroner.");
            crewDispatch(m_time + 4.0f, u, "Copy, " + callsign(u) + ". Coroner is notified.");
            u.patient = 0;
            for (uint32_t id : u.crew)
                if (Pedestrian* m = people.find(id))
                    m->orders.action = A::None;
            return;
        }
        if (allTreating && !u.stretcherOut) {
            // Treated: onto the stretcher (it comes off the back of the rig) and lifted.
            u.stretcherOut = true;
            u.stretcher = pelvis + glm::vec3(0.0f, 0.85f, 0.0f);
            u.stretcherYaw = std::atan2(axis.x, axis.y);
            patient->state = Pedestrian::State::Carried;
            patient->stateTime = 0.0f;
            for (uint32_t id : u.crew)
                m_crew[id].task = Task::Carry;
            say(out, "Paramedics: patient stable, loading up");
        }
        if (u.stretcherOut) {
            (void)allCarrying;
            // Walk the stretcher to the back doors: one medic at the head, one at the feet.
            const glm::vec2 to = xz(rear) - xz(u.stretcher);
            const float len = glm::length(to);
            bool bothClose = true;
            const glm::vec2 dir{std::sin(u.stretcherYaw), std::cos(u.stretcherYaw)};
            for (size_t i = 0; i < u.crew.size(); ++i) {
                Pedestrian* m = people.find(u.crew[i]);
                if (!m || m->hidden)
                    continue;
                const glm::vec2 end = xz(u.stretcher) + dir * (i == 0 ? 1.25f : -1.25f);
                if (glm::length(xz(m->position) - end) > 0.6f)
                    bothClose = false;
                m->orders.hasGoal = true;
                m->orders.goal = end;
                m->orders.speed = 2.5f;
                m->orders.arriveWithin = 0.15f;
                m->orders.action = A::Carry;
                m->orders.hasFace = true;
                m->orders.face = u.stretcher;
            }
            if (bothClose && len > 0.3f) {
                const glm::vec2 step = to / len * std::min(len, 1.0f * dt);
                u.stretcher += glm::vec3(step.x, 0.0f, step.y);
                // Turn the stretcher to line up with the rig as it goes.
                const float want = std::atan2(to.x, to.y);
                float d = want - u.stretcherYaw;
                while (d > kPi) d -= 2.0f * kPi;
                while (d < -kPi) d += 2.0f * kPi;
                u.stretcherYaw += std::clamp(d, -dt * 0.8f, dt * 0.8f);
            }
            u.stretcher.y = people.groundHeight(w, xz(u.stretcher)) + 0.85f;
            people.poseLying(*patient, u.stretcher + glm::vec3(0.0f, 0.12f, 0.0f), u.stretcherYaw);
            if (len < 0.8f) {
                // In the back, doors shut; the crew climb in.
                patient->hidden = true;
                u.stretcherOut = false;
                u.loaded = true;
            }
        }
        break;
    }
    case P::Transport:
        if (a->arrived || (glm::length(xz(carPos) - u.hospitalBay) < 12.0f && a->speed < 1.0f) ||
            (glm::length(xz(carPos) - u.hospitalBay) < 60.0f && u.stoppedFor > 10.0f)) {
            say(out, "Patient delivered to " + u.hospital);
            unitSays(time, u, callsign(u) + ", on scene at " + u.hospital + ". Patient handed over to staff.", false, true);
            if (patient)
                people.remove(patient->id);
            u.patient = 0;
            u.siren = false;
            u.lights = false;
            u.phase = P::Returning;
            u.phaseTime = 0.0f;
            a->hold = false;
            traffic.setDestination(w, *a, u.home);
        }
        break;
    default:
        break;
    }
}

// ---- Fires ---------------------------------------------------------------------------

void EmergencyServices::igniteCar(Car& car, float smoulder)
{
    for (CarFire& f : m_fires)
        if (f.carId == car.id && !f.out)
            return;
    CarFire f;
    f.carId = car.id;
    f.position = car.current.position;
    f.smoulder = smoulder;
    m_fires.push_back(f);
    car.traffic = true; // nobody tidies a burning car away
}

void EmergencyServices::ageCarFires(float seconds, bool putOut)
{
    for (CarFire& f : m_fires)
        if (!f.out) {
            f.smoulder = 0.0f;
            f.intensity = 1.0f;
            f.burning = std::max(f.burning, seconds - 2.1f); // the next scorch update (every 2 s) catches up
            f.exploded = f.exploded || seconds > 100.0f;    // the shell, not a blast
            f.outAt = putOut ? seconds : -1.0f;
        }
}

void EmergencyServices::hurryExplosion(uint32_t carId, float seconds)
{
    for (CarFire& f : m_fires)
        if (f.carId == carId && !f.out && !f.exploded) {
            f.smoulder = std::min(f.smoulder, 1.0f);
            f.burning = std::max(f.burning, 75.0f - seconds);
        }
}

void EmergencyServices::cookOff(Car& car, float seconds)
{
    bool found = false;
    for (const CarFire& f : m_fires)
        found = found || (f.carId == car.id && !f.out);
    if (!found)
        igniteCar(car, 0.0f);
    for (CarFire& f : m_fires)
        if (f.carId == car.id && !f.out && !f.exploded) {
            f.smoulder = 0.0f;
            f.intensity = 1.0f;
            f.burning = std::max(f.burning, 110.0f - std::max(seconds, 0.0f));
        }
}

bool EmergencyServices::burning(uint32_t carId) const
{
    for (const CarFire& f : m_fires)
        if (f.carId == carId && !f.out && f.smoulder <= 0.0f)
            return true;
    return false;
}

bool EmergencyServices::hasFire(uint32_t carId) const
{
    for (const CarFire& f : m_fires)
        if (f.carId == carId && !f.out)
            return true;
    return false;
}

const std::vector<CarFireSpot>& carFireSpots()
{
    static const std::vector<CarFireSpot> spots = {
        {{0.0f, 1.15f, 0.55f}, {0.0f, 1.0f, 0.0f}, 0.0f, 0.06f, 1.7f, 1.0f},    // the engine bay, up through the hood
        {{0.0f, 0.75f, 0.98f}, {0.0f, 0.2f, 1.0f}, 4.0f, 0.05f, 1.0f, 0.6f},    // out of the grille
        {{1.0f, 0.55f, 0.62f}, {1.0f, 0.0f, 0.0f}, 12.0f, 0.045f, 1.0f, 0.55f}, // the front wheel arches (tyre and liner)
        {{-1.0f, 0.55f, 0.62f}, {-1.0f, 0.0f, 0.0f}, 15.0f, 0.045f, 1.0f, 0.55f},
        {{0.0f, 1.5f, 0.2f}, {0.0f, 0.6f, 0.8f}, 20.0f, 0.05f, 1.2f, 0.7f},     // through the windscreen
        {{1.0f, 1.45f, -0.15f}, {1.0f, 0.2f, 0.0f}, 32.0f, 0.05f, 1.3f, 0.8f},  // the cabin, out of the side windows
        {{-1.0f, 1.45f, -0.15f}, {-1.0f, 0.2f, 0.0f}, 36.0f, 0.05f, 1.3f, 0.8f},
        {{0.0f, 1.95f, -0.2f}, {0.0f, 1.0f, 0.0f}, 45.0f, 0.05f, 1.6f, 0.5f},   // over the roof
        {{1.0f, 0.55f, -0.62f}, {1.0f, 0.0f, 0.0f}, 60.0f, 0.045f, 1.0f, 0.5f}, // the back arches
        {{-1.0f, 0.55f, -0.62f}, {-1.0f, 0.0f, 0.0f}, 64.0f, 0.045f, 1.0f, 0.5f},
        {{0.0f, 1.2f, -0.82f}, {0.0f, 1.0f, -0.3f}, 75.0f, 0.05f, 1.3f, 0.6f},  // the trunk
    };
    return spots;
}

void EmergencyServices::updateFires(const World& w, CarSystem& cars, PedestrianSystem& people, const PlayerStatus& player,
                                    float time, float dt, ServiceEvents& out)
{
    for (size_t i = 0; i < m_fires.size();) {
        CarFire& f = m_fires[i];
        const Car* car = nullptr;
        for (const auto& c : cars.cars())
            if (c->id == f.carId)
                car = c.get();
        f.sinceStart += dt;
        if (!car || (f.out && f.smoulder <= 0.0f)) {
            if (car)
                const_cast<Car*>(car)->traffic = false;
            m_fires.erase(m_fires.begin() + std::ptrdiff_t(i));
            continue;
        }
        const CarModelData& md = m_models[size_t(car->model)];
        // Fire comes out of the engine bay (the front of the car).
        f.position = car->current.position + car->current.rotation * glm::vec3(0.0f, md.halfExtents.y * 1.2f, md.halfExtents.z * 0.55f);
        f.carPosition = car->current.position;
        f.rotation = car->current.rotation;
        f.halfExtents = md.halfExtents;
        if (f.out) {
            f.smoulder -= dt;
        } else if (f.smoulder > 0.0f) {
            f.smoulder -= dt;
        } else {
            f.burning += dt;
            f.intensity = std::min(1.0f, f.intensity + dt * 0.06f);
            // The car itself burns: every couple of seconds the scorched patches round each
            // spot that has caught grow (the paint blisters and chars, glass crazes: applyDents),
            // and the tyres sag and melt down to the rims.
            if (std::fmod(f.burning, 2.0f) < dt) {
                Car& burner = *const_cast<Car*>(car);
                burner.dents.erase(std::remove_if(burner.dents.begin(), burner.dents.end(),
                                                  [](const Dent& d) { return d.scorch > 0.0f && d.depth <= 0.0f && d.shatter <= 0.0f; }),
                                   burner.dents.end());
                for (const CarFireSpot& sp : carFireSpots()) {
                    const float r = std::min(sp.maxRadius, (f.burning - sp.start) * sp.grow);
                    if (r <= 0.05f || burner.dents.size() >= 60)
                        continue;
                    Dent d;
                    d.point = sp.at * md.halfExtents;
                    d.direction = -sp.out;
                    d.scorch = r;
                    burner.dents.push_back(d);
                }
                if (f.burning > 85.0f) { // the whole car has gone up
                    Dent d;
                    d.gutted = std::clamp((f.burning - 85.0f) / 40.0f, 0.0f, 1.0f);
                    d.scorch = 0.01f;
                    burner.dents.push_back(d);
                }
                ++burner.damageVersion;
                if (burner.vehicle) {
                    using TC = redline::physics::TyreCondition;
                    for (int w = 0; w < 4; ++w) {
                        const bool front = w < 2;
                        const float sags = front ? 28.0f : 50.0f, melts = front ? 70.0f : 95.0f;
                        const TC now = burner.vehicle->tyre(w).condition;
                        if (f.burning > melts && now != TC::Rim)
                            burner.vehicle->setTyreCondition(w, TC::Rim);
                        else if (f.burning > sags && now == TC::Inflated)
                            burner.vehicle->deflate(w);
                    }
                } else {
                    // Parked, with no physics of its own: the drawn wheels go the same way.
                    using TC = redline::physics::TyreCondition;
                    for (int w = 0; w < 4; ++w) {
                        auto& tyre = burner.wheels[size_t(w)].tyre;
                        const bool front = w < 2;
                        if (f.burning > (front ? 70.0f : 95.0f))
                            tyre.condition = TC::Rim;
                        else if (f.burning > (front ? 28.0f : 50.0f) && tyre.condition == TC::Inflated)
                            tyre.condition = TC::Flat;
                    }
                }
            }
            if (f.outAt > 0.0f && f.burning >= f.outAt) {
                f.out = true; // (ageCarFires) burnt out: the shell smokes a while
                f.smoulder = 90.0f;
            }
            // Left to burn, it goes up.
            // (Firefighters on it with hoses keep the tank cool. Help drives in from the
            // firehouse now, so give them a fair chance to get there.)
            if (!f.exploded && f.burning > 110.0f && time - f.hosedAt > 5.0f) {
                f.exploded = true;
                out.explosions.push_back(car->current.position + glm::vec3(0.0f, 0.5f, 0.0f));
                say(out, "A burning car exploded");
            }
            // People keep their distance from it.
            if (std::fmod(f.burning, 1.0f) < dt) {
                Disturbance d;
                d.kind = Disturbance::Kind::Crash;
                d.position = f.position;
                d.radius = 8.0f + 8.0f * f.intensity;
                out.disturbances.push_back(d);
            }
            // Someone calls it in.
            const bool phoned = time - m_callFireTime < 90.0f && glm::length(xz(f.position) - m_callFireAt) < 200.0f;
            if (!f.reported && (f.burning > 6.0f || phoned)) {
                bool witness = phoned || flatDistance(player.feet, f.position) < 120.0f;
                for (const auto& q : people.people())
                    if (!witness && q->role == Pedestrian::Role::Civilian && flatDistance(q->position, f.position) < 80.0f)
                        witness = true;
                int engines = 0;
                for (const auto& u : m_units)
                    if (u->kind == UnitKind::FireEngine && u->phase != ServiceUnit::Phase::Returning)
                        ++engines;
                ServiceUnit* u = witness && engines < maxEngines
                                     ? dispatch(w, UnitKind::FireEngine, xz(f.position), m_nextIncident, true, time) : nullptr;
                if (u) {
                    f.reported = true;
                    Incident inc;
                    inc.id = m_nextIncident++;
                    inc.type = Incident::Type::Fire;
                    inc.position = f.position;
                    inc.what = "a car on fire";
                    inc.time = time;
                    inc.fireCar = f.carId;
                    m_incidents.push_back(inc);
                    m_pendingMessages.push_back({time, "911: a car on fire. Engine from " + u->homeName + ", ETA " + seconds(u->eta)});
                    crewDispatch(time + 1.0f, *u, callsign(*u) + ", respond to a vehicle fire, " + services::radioPlace(w, f.position) +
                                                  ". Callers report heavy smoke.");
                    unitSays(time + 1.4f, *u, callsign(*u) + ", copy, responding.", false, true);
                }
            }
        }
        ++i;
    }
}

// ---- Building fires ----------------------------------------------------------------------
//
// Chicago-style alarms: a still alarm (the nearest engine) for smoke, a
// "still and box" once fire is showing, then 2-11 and 3-11 as it spreads.
// Each step up sends more engines (capped: the city has more, the frame doesn't).

namespace {
const char* alarmName(int alarm)
{
    switch (alarm) {
    case 1: return "Still alarm";
    case 2: return "Still and box alarm";
    case 3: return "2-11 alarm";
    default: return "3-11 alarm";
    }
}
} // namespace

void EmergencyServices::updateStructureFires(const World& w, PedestrianSystem& people, const PlayerStatus& player, float time,
                                             ServiceEvents& out)
{
    for (const StructureFire& f : m_structureFires) {
        if (!f.burning || f.alarm <= 0)
            continue;
        Incident* inc = nullptr;
        for (Incident& i : m_incidents)
            if (!i.closed && i.structureFire == f.id)
                inc = &i;
        if (!inc) {
            // Somebody has to notice: the alarms going, heard next door; or
            // smoke and flames, seen down the street.
            const float range = f.alarm >= 2 ? 220.0f : f.smokeAlarm ? 60.0f : 0.0f;
            bool witness = range > 0.0f && flatDistance(player.feet, f.position) < range;
            for (const auto& q : people.people())
                if (!witness && q->role == Pedestrian::Role::Civilian && !q->hidden && flatDistance(q->position, f.position) < range)
                    witness = true;
            if (!witness && f.alarm < 3)
                continue;
            Incident n;
            n.id = m_nextIncident++;
            n.type = Incident::Type::Fire;
            n.position = f.position;
            n.what = !f.place.empty() ? f.place + " on fire" : f.house ? "a house on fire" : "a building on fire";
            n.time = time;
            n.structureFire = f.id;
            m_incidents.push_back(n);
            inc = &m_incidents.back();
            m_pendingMessages.push_back({time, !f.place.empty() ? "911: fire at " + f.place + ", " + services::radioPlace(w, f.position)
                                                                : std::string("911: ") + (f.alarm >= 2 ? "flames showing from " : "smoke alarms going off in ") +
                                                                      (f.house ? "a house, " : "an apartment building, ") + services::radioPlace(w, f.position)});
        }
        if (f.alarm <= inc->alarm)
            continue;
        // Struck up: more engines.
        inc->alarm = f.alarm;
        int engines = 0;
        for (const auto& u : m_units)
            if (u->kind == UnitKind::FireEngine && u->incident == inc->id && u->phase != ServiceUnit::Phase::Returning)
                ++engines;
        const int want = std::min(maxStructureEngines, f.alarm);
        std::string sent;
        bool ladderOut = false;
        for (const auto& u : m_units)
            ladderOut |= u->ladder && u->incident == inc->id && u->phase != ServiceUnit::Phase::Returning;
        for (int k = engines; k < want; ++k) {
            // A building (not a house): the second company sent is the truck company with its aerial.
            m_sendLadder = m_ladderModel >= 0 && !f.house && !ladderOut && k >= 1;
            ServiceUnit* u = dispatch(w, UnitKind::FireEngine, xz(f.position), inc->id, true, time);
            m_sendLadder = false;
            if (!u && !ladderOut && k >= 1 && !f.house)
                u = dispatch(w, UnitKind::FireEngine, xz(f.position), inc->id, true, time); // (no truck free: an engine)
            ladderOut |= u && u->ladder;
            if (!u)
                break;
            sent += (sent.empty() ? "" : ", ") + callsign(*u) + " from " + u->homeName;
        }
        say(out, std::string(alarmName(f.alarm)) + (!f.place.empty() ? ", fire at " + f.place : f.house ? std::string(", house fire") : std::string(", building fire")) +
                     (sent.empty() ? std::string(": no more engines free") : ": " + sent));
    }
}

void EmergencyServices::fireEngine(const World& w, TrafficSystem& traffic, PedestrianSystem& people, CarSystem& cars,
                                   ServiceUnit& u, float time, float dt, ServiceEvents& out)
{
    (void)cars;
    using P = ServiceUnit::Phase;
    using A = Pedestrian::Action;
    TrafficAgent* a = traffic.findAgent(u.agent);
    Incident* inc = incident(u.incident);
    CarFire* fire = nullptr;
    for (CarFire& f : m_fires)
        if (inc && f.carId == inc->fireCar)
            fire = &f;
    const glm::vec3 carPos = a->car ? a->car->current.position : a->position;
    const StructureFire* building = nullptr;
    if (inc && inc->structureFire)
        for (const StructureFire& f : m_structureFires)
            if (f.id == inc->structureFire)
                building = &f;
    const bool forBuilding = inc && inc->structureFire;

    const bool done = forBuilding ? (!building || !building->burning) : (!fire || fire->out);
    if (forBuilding && done && inc && !inc->closed && u.phase == P::OnScene)
        say(out, "Firefighters: the building fire is out");
    if (done && u.phase != P::Returning && (u.phase != P::OnScene || u.phaseTime > 6.0f)) {
        if (!u.crewOut || crewAboard(traffic, people, u, false)) {
            if (inc)
                inc->closed = true;
            u.phase = P::Returning;
            u.phaseTime = 0.0f;
            u.siren = false;
            u.lights = false;
            a->hold = false;
            traffic.setDestination(w, *a, u.home);
        }
        return;
    }
    if (u.phase == P::Returning)
        return;
    if (fire && !fire->out)
        u.scene = xz(fire->position);

    switch (u.phase) {
    case P::Driving: {
        const bool safe = sceneSafe(u.scene, time);
        // A building: the engine stops in the street out front, not at its middle.
        const float reach = building ? std::max(building->halfSize.x, building->halfSize.y) : 0.0f;
        const float toScene = std::max(0.0f, glm::length(xz(carPos) - u.scene) - reach);
        if (!safe && !u.staged && toScene < 170.0f) {
            if (glm::length(u.staging) < 1.0f)
                u.staging = stagingPoint(w, u.scene, xz(carPos));
            u.staged = true;
            traffic.setDestination(w, *a, u.staging);
            say(out, "Fire engine staging back: the scene isn't safe yet");
            unitSays(time, u, callsign(u) + ", staging back. Advise when the scene is secure.");
        }
        if (u.staged && a->arrived) {
            a->hold = true;
            u.phase = P::Staging;
            u.phaseTime = 0.0f;
        } else if (!u.staged && (a->arrived || (toScene < 22.0f && a->speed < 0.8f && u.phaseTime > 5.0f) ||
                                 (toScene < 50.0f && u.stoppedFor > 10.0f))) {
            a->hold = true;
            u.phase = P::OnScene;
            u.phaseTime = 0.0f;
            crewOut(w, traffic, people, u);
            say(out, building ? std::string("Fire engine on scene: ") + (building->alarm >= 2 ? "fire showing" : "smoke showing") +
                                    (!building->place.empty() ? " at " + building->place
                                     : building->house        ? std::string(" from a house")
                                                              : std::string(" from an apartment building"))
                              : std::string("Fire engine on scene"));
            if (!building)
                unitSays(time, u, callsign(u) + ", on scene. We have a working vehicle fire, one car fully involved.");
        }
        break;
    }
    case P::Staging:
        u.safeFor = sceneSafe(u.scene, time) ? u.safeFor + dt : 0.0f;
        if (u.safeFor > 4.0f) {
            a->hold = false;
            u.staged = false;
            u.staging = {0.0f, 0.0f};
            traffic.setDestination(w, *a, drawUpAt(w, u.kind, u.scene));
            u.phase = P::Driving;
            u.phaseTime = 0.0f;
        }
        break;
    case P::OnScene: {
        if (building) {
            // Hose lines from the engine's side of the building, aimed at the
            // worst room's windows (an offensive attack from outside).
            const glm::vec2 centre = xz(building->position);
            const glm::vec2 from = glm::normalize(xz(carPos) - centre + glm::vec2(1e-3f));
            const float stand = std::max(building->halfSize.x, building->halfSize.y) + 3.5f;
            for (size_t i = 0; i < u.crew.size(); ++i) {
                Pedestrian* m = people.find(u.crew[i]);
                if (!m || m->hidden || m->state != Pedestrian::State::Responding)
                    continue;
                const float ang = (float(i) - 1.0f) * 0.35f;
                const glm::vec2 dir{from.x * std::cos(ang) - from.y * std::sin(ang), from.x * std::sin(ang) + from.y * std::cos(ang)};
                Pedestrian::Orders& o = m->orders;
                o.hasGoal = true;
                o.goal = centre + dir * (stand + 0.5f * float(i));
                o.speed = 3.0f;
                o.arriveWithin = 0.6f;
                o.hasFace = true;
                o.face = building->hottest;
                const bool there = m->atGoal();
                o.action = there ? A::Hose : A::None;
                m_crew[m->id].task = there ? Task::Hose : Task::ToScene;
                if (there)
                    out.hoses.push_back({building->id, building->hottest, dt});
            }
            break;
        }
        if (!fire || fire->out) {
            for (uint32_t id : u.crew)
                if (Pedestrian* m = people.find(id)) {
                    m->orders.action = A::Radio;
                    m->orders.hasGoal = false;
                }
            break;
        }
        // Spread round the burning car on the engine's side, hoses on it.
        const glm::vec2 from = glm::normalize(xz(carPos) - u.scene + glm::vec2(1e-3f));
        for (size_t i = 0; i < u.crew.size(); ++i) {
            Pedestrian* m = people.find(u.crew[i]);
            if (!m || m->hidden || m->state != Pedestrian::State::Responding)
                continue;
            const float ang = (float(i) - 1.0f) * 0.6f;
            const glm::vec2 dir{from.x * std::cos(ang) - from.y * std::sin(ang), from.x * std::sin(ang) + from.y * std::cos(ang)};
            Pedestrian::Orders& o = m->orders;
            o.hasGoal = true;
            o.goal = u.scene + dir * (4.8f + 0.4f * float(i));
            o.speed = 3.0f;
            o.arriveWithin = 0.4f;
            o.hasFace = true;
            o.face = fire->position - glm::vec3(0.0f, 0.4f, 0.0f);
            const bool there = m->atGoal();
            o.action = there ? A::Hose : A::None;
            m_crew[m->id].task = there ? Task::Hose : Task::ToScene;
            if (there && fire->smoulder <= 0.0f) {
                fire->intensity -= dt * 0.055f;
                fire->hosedAt = time;
            }
        }
        if (fire->intensity <= 0.0f && fire->smoulder <= 0.0f && fire->burning > 0.0f) {
            fire->intensity = 0.0f;
            fire->out = true;
            fire->smoulder = 40.0f; // smoke for a while yet
            u.phaseTime = 0.0f;
            say(out, "Firefighters: fire's out");
            unitSays(time, u, callsign(u) + ", fire is knocked down. We'll be on scene a while for overhaul.");
        }
        break;
    }
    default:
        break;
    }
}

// ---- What the screen says --------------------------------------------------------------

std::string EmergencyServices::status(float time) const
{
    std::string s;
    if (m_wanted.active()) {
        s = "WANTED ";
        for (int i = 0; i < 5; ++i)
            s += i < m_wanted.stars() ? "*" : ".";
        if (m_wanted.hot(time))
            s += " (they see you)";
        else
            s += " (searching, " + seconds(m_wanted.searchLeft(time)) + " left)";
        if (!m_wanted.description().text(time).empty()) {
            const int sure = int(std::round(m_wanted.confidence(time) * 100.0f));
            s += ", looking for: " + m_wanted.description().text(time) + " (" + std::to_string(sure) + "% sure)";
        }
    }
    int police = 0, onWay = 0, ambulances = 0, staged = 0, engines = 0;
    float eta = 1e9f;
    for (const auto& u : m_units) {
        if (u->phase == ServiceUnit::Phase::Returning)
            continue;
        if (u->kind == UnitKind::Police) {
            ++police;
            if (u->phase == ServiceUnit::Phase::Dispatched || (u->phase == ServiceUnit::Phase::Driving && u->phaseTime < u->eta)) {
                ++onWay;
                eta = std::min(eta, u->eta - u->phaseTime);
            }
        } else if (u->kind == UnitKind::Ambulance) {
            ++ambulances;
            staged += u->phase == ServiceUnit::Phase::Staging ? 1 : 0;
        } else {
            ++engines;
            staged += u->phase == ServiceUnit::Phase::Staging ? 1 : 0;
        }
    }
    auto add = [&](const std::string& t) { s += (s.empty() ? "" : "  |  ") + t; };
    if (police)
        add(std::to_string(police) + " police unit" + (police > 1 ? "s" : "") +
            (onWay ? ", first car in " + seconds(eta) : ""));
    if (ambulances)
        add(std::to_string(ambulances) + " ambulance" + (ambulances > 1 ? "s" : ""));
    if (engines)
        add(std::to_string(engines) + " fire engine" + (engines > 1 ? "s" : ""));
    if (staged)
        add(std::to_string(staged) + " staging back");
    return s;
}

} // namespace sandbox

// ---- K9 ------------------------------------------------------------------------------

namespace sandbox {

K9Dog* EmergencyServices::dogFor(uint32_t unit)
{
    for (K9Dog& d : m_dogs)
        if (d.unit == unit)
            return &d;
    return nullptr;
}

void EmergencyServices::k9Unit(const World& w, TrafficSystem& traffic, PedestrianSystem& people, const PlayerStatus& player,
                               ServiceUnit& u, float time, float dt, ServiceEvents& out)
{
    using P = ServiceUnit::Phase;
    TrafficAgent* a = traffic.findAgent(u.agent);
    if (!a)
        return; // not on the road yet
    K9Dog* dog = dogFor(u.id);
    if (!dog) {
        K9Dog d;
        d.unit = u.id;
        m_dogs.push_back(d);
        dog = &m_dogs.back();
    }
    glm::vec3 carPos = dog->position;
    glm::quat carRot(1.0f, 0.0f, 0.0f, 0.0f);
    if (!vehiclePose(traffic, u, carPos, carRot)) {
        carPos = a ? a->position : dog->position;
        carRot = glm::angleAxis(a ? a->yaw : 0.0f, glm::vec3(0, 1, 0));
    }
    const CarModelData& md = m_models[size_t(m_policeModel)];
    const glm::vec3 tailgate = carPos + carRot * glm::vec3(0.0f, 0.0f, -md.halfExtents.z - 1.0f);

    // Done: the manhunt is over, or the dog has nothing more to give. Dog in, crew in, home.
    const bool finished = !m_wanted.active() || (dog->state == K9Dog::State::Lost && dog->stateTime > 20.0f);
    if (finished && u.phase != P::Returning) {
        if (dog->state != K9Dog::State::InCar && dog->state != K9Dog::State::Heel && dog->state != K9Dog::State::Lost) {
            dog->state = K9Dog::State::Heel;
            dog->stateTime = 0.0f;
        }
        const bool dogIn = dog->state == K9Dog::State::InCar;
        if (dogIn && (!u.crewOut || crewAboard(traffic, people, u, false))) {
            u.phase = P::Returning;
            u.phaseTime = 0.0f;
            u.siren = false;
            u.lights = false;
            a->hold = false;
            traffic.setDestination(w, *a, u.home);
            return;
        }
    }
    if (u.phase == P::Returning) {
        a->hold = false;
        dog->position = dog->previousPosition = tailgate;
        dog->state = K9Dog::State::InCar;
        return;
    }

    switch (u.phase) {
    case P::Driving: {
        const glm::vec2 goal = xz(m_wanted.lastKnown());
        if (glm::length(goal - a->orders.destination) > 25.0f || time - a->lastReplan > 3.0f) {
            traffic.setDestination(w, *a, goal);
            a->lastReplan = time;
        }
        dog->position = dog->previousPosition = tailgate;
        m_wanted.holdSearch(time); // the search waits for the dog
        const float left = flatDistance(carPos, m_wanted.lastKnown());
        if (a->arrived || (left < 30.0f && a->speed < 1.0f) || (left < 70.0f && u.phaseTime > 20.0f) ||
            (left < 120.0f && a->speed < 0.5f && u.phaseTime > 20.0f)) {
            u.phase = P::OnScene;
            u.phaseTime = 0.0f;
            u.siren = false;
            a->hold = true;
            crewOut(w, traffic, people, u);
            dog->state = K9Dog::State::Casting;
            dog->stateTime = 0.0f;
            dog->checkCentre = xz(m_wanted.lastKnown());
            dog->reportAt = time - m_wanted.sinceSeen(time);
            dog->position = dog->previousPosition = {tailgate.x, people.groundHeight(w, xz(tailgate)), tailgate.z};
            m_wanted.holdSearch(time); // the dog buys the search more time
            unitSays(time + 1.0f, u, callsign(u) + radio::pick(m_radioSeed++, {", on scene. Deploying the dog at the last known.",
                                                                               ", out at the last known, starting the dog on a track."}));
        }
        break;
    }
    case P::OnScene:
        // A fresh report since the dog was put down: work from the new last known.
        // Within a couple of blocks they walk the dog over; further off, dog back in and drive.
        // (Only once they've lost sight again: while officers can see the suspect the dog waits.)
        if (m_wanted.active() && time - m_wanted.sinceSeen(time) > dog->reportAt + 1.0f && m_wanted.sinceSeen(time) > 8.0f &&
            dog->state != K9Dog::State::Indicating &&
            dog->state != K9Dog::State::Holding && dog->state != K9Dog::State::Tracking) {
            const glm::vec2 fresh = xz(m_wanted.lastKnown());
            const float moved = glm::length(fresh - dog->checkCentre);
            if (moved > 150.0f) {
                if (dog->state != K9Dog::State::InCar && dog->state != K9Dog::State::Heel) {
                    dog->state = K9Dog::State::Heel;
                    dog->stateTime = 0.0f;
                }
                if (dog->state == K9Dog::State::InCar && (!u.crewOut || crewAboard(traffic, people, u, false))) {
                    u.phase = P::Driving;
                    u.phaseTime = 0.0f;
                    u.siren = true;
                    a->hold = false;
                    traffic.setDestination(w, *a, fresh);
                    break;
                }
            } else {
                if (dog->state == K9Dog::State::InCar) {
                    dog->position = dog->previousPosition = {tailgate.x, people.groundHeight(w, xz(tailgate)), tailgate.z};
                    if (!u.crewOut)
                        crewOut(w, traffic, people, u);
                }
                dog->state = K9Dog::State::Casting;
                dog->stateTime = 0.0f;
                dog->castRadius = 2.0f;
                dog->checkCentre = fresh;
                dog->reportAt = time - m_wanted.sinceSeen(time);
                m_wanted.holdSearch(time);
                if (time - dog->lastCall > 20.0f) {
                    dog->lastCall = time;
                    unitSays(time + 1.0f, u, callsign(u) + ", copy the new last known. Putting the dog back on it.");
                }
            }
        }
        if (dog->state == K9Dog::State::InCar)
            break;
        stepDog(w, people, player, u, *dog, time, dt, out);
        // The handler, on the long line behind the dog.
        if (!u.crew.empty())
            if (Pedestrian* h = people.find(u.crew[0]); h && !h->hidden && h->state == Pedestrian::State::Responding) {
                const glm::vec2 hd = xz(h->position), dd = xz(dog->position);
                glm::vec2 back = hd - dd;
                const float len = glm::length(back);
                back = len > 0.1f ? back / len : glm::vec2(0.0f, -1.0f);
                Pedestrian::Orders& o = h->orders;
                const bool heel = dog->state == K9Dog::State::Heel || dog->state == K9Dog::State::Lost;
                o.hasGoal = true;
                o.goal = heel ? xz(tailgate) : dd + back * 3.0f;
                o.speed = std::clamp(dog->speed + (len > 5.0f ? 1.5f : 0.0f), 1.4f, 6.0f);
                o.arriveWithin = 0.6f;
                o.hasFace = true;
                o.face = dog->position;
                o.action = dog->state == K9Dog::State::Indicating || dog->state == K9Dog::State::Holding ? Pedestrian::Action::AimPistol
                                                                                                         : Pedestrian::Action::None;
                m_crew[h->id].task = CrewState::Task::Search;
            }
        break;
    default:
        break;
    }
}

void EmergencyServices::stepDog(const World& w, PedestrianSystem& people, const PlayerStatus& player, ServiceUnit& u, K9Dog& dog,
                                float time, float dt, ServiceEvents& out)
{
    using S = K9Dog::State;
    constexpr float kFaint = 0.12f; // weakest scent a dog can still work
    dog.previousPosition = dog.position;
    dog.previousYaw = dog.yaw;
    dog.stateTime += dt;
    dog.bark = std::max(0.0f, dog.bark - dt);
    const ScentTrail& trail = m_scent;
    const glm::vec2 at = xz(dog.position);
    const Pedestrian* handler = u.crew.empty() ? nullptr : people.find(u.crew[0]);
    const glm::vec2 handlerAt = handler ? xz(handler->position) : at;
    auto setState = [&](S s) {
        dog.state = s;
        dog.stateTime = 0.0f;
        dog.castRadius = 2.0f;
    };
    auto place = [&](glm::vec3 p) { return services::radioPlace(w, p); };
    auto say9 = [&](const std::string& text, bool urgent = false) {
        unitSays(time, u, callsign(u) + ", " + text, urgent);
        dog.lastCall = time;
    };
    const float toPlayer = glm::length(xz(player.feet) - at);
    const bool playerOnFoot = player.car == nullptr;

    glm::vec2 target = at;
    float speed = 0.0f;
    dog.nose = 0.0f;

    // Found them, nose to the hiding place.
    auto foundThem = [&]() {
        setState(S::Indicating);
        m_wanted.sighting(player.feet, time, player.description);
        say9(std::string(radio::pick(m_radioSeed++, {"positive alert! Dog's found the suspect, ", "my dog's got him! Suspect located, "})) +
                 place(player.feet) + ". Units, close in.",
             true);
        dispatchSays(time + 0.6f, "All units, K9 has the suspect located, " + place(player.feet) + ". Close in.", true, true);
    };

    switch (dog.state) {
    case S::InCar:
        return; // loaded up (k9Unit decides where next)
    case S::Casting: {
        // Circles out from the last known position, nose down, until it hits a scent it can work.
        dog.nose = 0.9f;
        // A widening spiral at a steady trot: about 3 m further out each time round.
        speed = 2.6f;
        dog.castRadius = std::min(dog.castRadius + 3.0f * speed / (2.0f * kPi * dog.castRadius) * dt, 40.0f);
        const float r = dog.castRadius;
        dog.castAngle += speed / r * dt;
        target = dog.checkCentre + glm::vec2(std::cos(dog.castAngle), std::sin(dog.castAngle)) * r;
        // The freshest scent within a few metres of its nose.
        float best = 0.0f;
        uint64_t bestIndex = 0;
        for (uint64_t i = trail.endIndex(); i-- > trail.firstIndex();) {
            const ScentPoint& p = *trail.at(i);
            const float st = trail.strength(p, time);
            if (st < kFaint)
                break; // older points are only weaker
            if (glm::length(trail.smellAt(p, time) - at) < 5.0f && st > best) {
                best = st;
                bestIndex = i;
            }
        }
        if (best > 0.0f) {
            dog.trailAt = bestIndex;
            dog.onTrail = true;
            dog.bestStrength = best;
            setState(S::Tracking);
            const ScentPoint* ahead = trail.at(std::min(bestIndex + 12, trail.endIndex() - 1));
            std::string way;
            if (ahead) {
                const glm::vec2 d = trail.smellAt(*ahead, time) - at;
                if (glm::length(d) > 2.0f)
                    way = std::string(", heading ") + compassName(d.x, d.y);
            }
            say9(std::string(radio::pick(m_radioSeed++, {"dog's got a track", "we've got a track", "dog's picked up the scent"})) + way + ".");
        } else if (dog.stateTime > 60.0f) {
            dog.lostWhy = "cold";
            setState(S::Lost);
            say9("dog can't pick anything up here. Trail's cold.");
        }
        break;
    }
    case S::Tracking: {
        dog.nose = 0.75f;
        // Work forward: the furthest point ahead (a few steps at most) that still smells and is close by.
        const uint64_t end = trail.endIndex();
        uint64_t next = 0;
        for (uint64_t i = dog.trailAt + 1; i < std::min(end, dog.trailAt + 10); ++i) {
            const ScentPoint& p = *trail.at(i);
            const ScentPoint& before = *trail.at(i - 1);
            if (p.waterBefore || before.vehicle || glm::length(p.position - before.position) > 8.0f)
                break; // the trail goes into the water, into a car, or simply stops here
            if (trail.strength(p, time) >= kFaint)
                next = i;
        }
        const ScentPoint* here = trail.at(dog.trailAt);
        if (!here) {
            setState(S::Checking);
            dog.checkCentre = at;
            break;
        }
        dog.bestStrength = trail.strength(*here, time);
        if (next) {
            const ScentPoint& p = *trail.at(std::min(next, dog.trailAt + 3));
            target = trail.smellAt(p, time);
            speed = 2.2f + 2.3f * dog.bestStrength;
            // Moved on along the trail?
            for (uint64_t i = next; i > dog.trailAt; --i)
                if (glm::length(trail.smellAt(*trail.at(i), time) - at) < 1.6f) {
                    dog.trackedMetres += float(i - dog.trailAt) * trail.spacing;
                    dog.trailAt = i;
                    break;
                }
        } else if (here->vehicle) {
            dog.lostWhy = "vehicle";
            setState(S::Lost);
            say9("track ends at the curb, " + place(dog.position) + ". Suspect may have got into a vehicle.");
        } else if (dog.trailAt + 1 < end && trail.at(dog.trailAt + 1)->waterBefore) {
            dog.lostWhy = "water";
            dog.checkCentre = at;
            setState(S::Checking);
            say9("dog lost it at the water's edge. Suspect may have gone into the water. Working the bank.");
        } else if (dog.trailAt + 1 >= end) {
            // The freshest scent there is: they're right here, or they've only just moved on.
            target = xz(player.feet);
            speed = 2.0f;
        } else {
            dog.lostWhy = "cold";
            dog.checkCentre = at;
            setState(S::Checking);
            if (time - dog.lastCall > 15.0f)
                say9("dog's lost it for a second. Working it.");
        }
        // Updates on the way.
        if (dog.state == S::Tracking && time - dog.lastCall > 30.0f && dog.trackedMetres > 40.0f) {
            const ScentPoint* ahead = trail.at(std::min(dog.trailAt + 15, end - 1));
            if (ahead) {
                const glm::vec2 d = trail.smellAt(*ahead, time) - at;
                const services::StreetTravel st = services::streetTravel(w, dog.position, glm::vec3(d.x, 0.0f, d.y));
                say9(std::string(radio::pick(m_radioSeed++, {"still on the track, ", "dog's still working, ", "track's good, "})) +
                     (glm::length(d) > 2.0f ? std::string("heading ") + compassName(d.x, d.y) : std::string("slowing up")) +
                     (st.street.empty() ? "" : " on " + st.street) + ".");
            }
        }
        // Close and the scent's hot: it's them.
        if (playerOnFoot && toPlayer < 12.0f && (dog.bestStrength > 0.5f || toPlayer < 5.0f))
            foundThem();
        // While the dog's on a good track the search isn't over.
        if (dog.bestStrength > 0.3f)
            m_wanted.holdSearch(time);
        break;
    }
    case S::Checking: {
        // Lost the line: small circles round the last good spot, looking for it further on.
        dog.nose = 1.0f;
        speed = 2.2f;
        dog.castRadius = std::min(dog.castRadius + 2.5f * speed / (2.0f * kPi * dog.castRadius) * dt, 15.0f);
        const float r = dog.castRadius;
        dog.castAngle += speed / r * dt;
        target = dog.checkCentre + glm::vec2(std::cos(dog.castAngle), std::sin(dog.castAngle)) * r;
        for (uint64_t i = dog.trailAt + 1; i < std::min(trail.endIndex(), dog.trailAt + 400); ++i) {
            const ScentPoint& p = *trail.at(i);
            if (trail.strength(p, time) >= kFaint && glm::length(trail.smellAt(p, time) - at) < 3.0f) {
                dog.trailAt = i;
                setState(S::Tracking);
                if (time - dog.lastCall > 10.0f)
                    say9(dog.lostWhy == "water" ? "dog's picked it up again across the water." : "back on the track.");
                break;
            }
        }
        if (dog.state == S::Checking && dog.stateTime > 30.0f) {
            setState(S::Lost);
            say9(dog.lostWhy == "water" ? "nothing on the far bank. We've lost the track at the water."
                                        : "we've lost the track. Scent's too weak.");
        }
        if (playerOnFoot && toPlayer < 6.0f)
            foundThem();
        break;
    }
    case S::Indicating: {
        // Barking at them from a couple of metres, the handler covering.
        const glm::vec2 d = xz(player.feet) - at;
        target = toPlayer > 2.5f ? xz(player.feet) - d / std::max(toPlayer, 0.1f) * 2.2f : at;
        speed = toPlayer > 2.5f ? 4.0f : 0.0f;
        if (dog.bark <= 0.0f)
            dog.bark = 0.6f;
        if (std::fmod(dog.stateTime, 2.0f) < dt)
            m_wanted.sighting(player.feet, time, player.description);
        // They run: the dog goes after them.
        const float runSpeed = glm::length(glm::vec2(player.velocity.x, player.velocity.z));
        if (!playerOnFoot) {
            dog.lostWhy = "vehicle";
            setState(S::Lost);
            say9("suspect's in a vehicle! Dog's off.", true);
        } else if (runSpeed > 3.0f && toPlayer < 25.0f && dog.stateTime > 1.5f) {
            setState(S::Holding);
            say9("suspect's running! Sending the dog!", true);
        } else if (toPlayer > 30.0f) {
            dog.trailAt = trail.endIndex() > 0 ? trail.endIndex() - 1 : 0;
            setState(S::Tracking);
        }
        break;
    }
    case S::Holding: {
        // Runs them down and hangs on.
        target = xz(player.feet);
        speed = toPlayer > 1.2f ? 9.0f : 0.0f;
        if (!playerOnFoot) {
            dog.lostWhy = "vehicle";
            setState(S::Lost);
        } else if (toPlayer < 1.3f) {
            out.playerDamage += 7.0f * dt;
            if (dog.bark <= 0.0f)
                dog.bark = 0.4f;
            if (std::fmod(dog.stateTime, 3.0f) < dt) {
                m_wanted.sighting(player.feet, time, player.description);
                if (time - dog.lastCall > 8.0f)
                    say9("dog's got hold of him! " + place(player.feet) + "! Get here!", true);
            }
        }
        break;
    }
    case S::Lost:
    case S::Heel: {
        // Back to the handler, then into the car.
        glm::vec3 carPos;
        glm::quat carRot;
        target = handlerAt;
        speed = glm::length(handlerAt - at) > 2.0f ? 3.0f : 0.0f;
        if (m_traffic && vehiclePose(*m_traffic, u, carPos, carRot) && dog.state == S::Heel &&
            glm::length(xz(carPos) - at) < 4.0f) {
            dog.state = S::InCar;
            break;
        }
        if (dog.state == S::Heel && m_traffic && vehiclePose(*m_traffic, u, carPos, carRot)) {
            target = xz(carPos);
            speed = glm::length(target - at) > 1.0f ? 3.0f : 0.0f;
            if (dog.stateTime > 45.0f) { // can't get round to the tailgate: lifted in
                dog.state = S::InCar;
                break;
            }
        }
        if (dog.state == S::Lost && dog.stateTime > 20.0f)
            setState(S::Heel);
        break;
    }
    }
    if (dog.state == S::InCar)
        return;

    // Move: turn toward the target and go.
    glm::vec2 d = target - at;
    const float len = glm::length(d);
    if (len < 0.3f)
        speed = 0.0f;
    // Not too far ahead of the handler on the line (except running someone down).
    if (dog.state != S::Holding && handler && glm::length(handlerAt - at) > 9.0f)
        speed = std::min(speed, 0.8f);
    dog.speed += (speed - dog.speed) * std::min(1.0f, dt * 3.0f);
    if (len > 0.05f) {
        const float want = std::atan2(d.x, d.y);
        float dy = want - dog.yaw;
        while (dy > kPi) dy -= 2.0f * kPi;
        while (dy < -kPi) dy += 2.0f * kPi;
        dog.yaw += std::clamp(dy, -dt * 5.0f, dt * 5.0f);
    }
    const glm::vec2 step = glm::vec2(std::sin(dog.yaw), std::cos(dog.yaw)) * dog.speed * dt;
    const glm::vec2 now = at + (len > 0.05f ? step : glm::vec2(0.0f));
    dog.position = {now.x, people.groundHeight(w, now), now.y};
    const float stride = dog.speed < 2.5f ? 0.9f : dog.speed < 5.0f ? 1.3f : 2.2f;
    dog.phase += dog.speed / stride * dt;
    dog.phase -= std::floor(dog.phase);
}


ServiceUnit* EmergencyServices::sendDetectives(const World& w, const glm::vec3& scene, const std::string& what, float time, float canvass)
{
    Incident inc;
    inc.id = m_nextIncident++;
    inc.type = Incident::Type::Crime;
    inc.position = scene;
    inc.what = what;
    inc.time = time;
    m_incidents.push_back(inc);
    ServiceUnit* u = dispatch(w, UnitKind::Police, xz(scene), inc.id, false, time);
    if (!u || u->phase != ServiceUnit::Phase::Dispatched || !u->crew.empty()) {
        // (only a fresh car from a station: not a patrol car on its way home in uniform)
        if (u)
            u->incident = 0, u->phase = ServiceUnit::Phase::Returning;
        if (Incident* i = incident(inc.id))
            i->closed = true;
        return nullptr;
    }
    u->detective = true;
    u->canvassFor = canvass;
    u->siren = false;
    u->lights = false;
    return u;
}

} // namespace sandbox

namespace sandbox {

// A unit's vehicle with working parts of its own (vvslov's handed-over models, tools/cars/newset/service.py): its job
// controls follow what the crew is doing. (Cars.cpp moves each at its own pace and in a safe order: the outriggers
// down before the ladder leaves its bed, the ladder in before they come up; an old drawn truck has no controls.)
void EmergencyServices::workParts(const ServiceUnit& u, TrafficAgent& a, const glm::vec3* target)
{
    auto& jobs = a.car->jobs;
    const bool onScene = u.phase == ServiceUnit::Phase::OnScene;
    if (u.kind == UnitKind::Ambulance) {
        // The cot out of the back while the crew are out with it.
        jobs["cot"] = onScene && u.stretcherOut ? 1.0f : 0.0f;
        return;
    }
    // The engine: the pump panel open and the pump in gear while it's working a fire, the hose lines off the bed.
    jobs["pump"] = onScene ? 1.0f : 0.0f;
    jobs["hoses"] = onScene && u.crewOut ? 1.0f : 0.0f;
    jobs["spin_siren"] = u.siren && u.phase == ServiceUnit::Phase::Driving ? 1800.0f : 0.0f; // (a mechanical siren winds up to ~2,000 rpm)
    if (!u.ladder)
        return;
    // The aerial at a building fire: outriggers set, then the turntable turned to the worst room's windows, the
    // ladder raised to them and run out to reach, the waterway's monitor on the fire (a ladder pipe attack).
    const bool set = onScene && target;
    jobs["outriggers"] = set ? 1.0f : 0.0f;
    if (!set) {
        jobs["reach"] = 0.0f;
        jobs["monitor"] = 0.0f;
        jobs["monitor_tip"] = 0.0f;
        jobs["boom"] = 0.0f;
        jobs["slew"] = 0.0f;
        return;
    }
    const glm::vec2 f{std::sin(a.yaw), std::cos(a.yaw)}, left{f.y, -f.x}; // (+X is a vehicle's left)
    // The turntable sits 4 m behind the middle, its ladder's heel about 3 m up.
    const glm::vec3 table = a.car->current.position + glm::vec3(-f.x * 4.0f, 3.0f, -f.y * 4.0f);
    const glm::vec3 to = *target - table;
    const glm::vec2 flatTo{to.x, to.z};
    const float across = std::max(glm::length(flatTo), 1.0f);
    const float turn = std::atan2(glm::dot(flatTo, left), glm::dot(flatTo, f));
    jobs["slew"] = std::clamp(turn / 3.14159265f, -1.0f, 1.0f);
    // Raised (0-77 degrees) to look at the windows from a few metres short of them; its three fly sections out for
    // the rest (the bed section is about 10.7 m, 7.35 m more for each fly).
    const float stand = std::max(across - 3.0f, 1.0f);
    const float angle = std::atan2(to.y, stand);
    jobs["boom"] = std::clamp(angle / glm::radians(77.0f), 0.0f, 1.0f);
    const float length = std::sqrt(stand * stand + to.y * to.y);
    jobs["reach"] = std::clamp((length - 10.7f) / (3.0f * 7.35f), 0.0f, 1.0f);
    // The nozzle brought back down to level (it tips with the ladder), a little down at the window.
    jobs["monitor_tip"] = std::clamp(-(angle + glm::radians(10.0f)) / glm::radians(45.0f), -1.0f, 1.0f);
    jobs["monitor"] = 0.0f;
}

} // namespace sandbox
