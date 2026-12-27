// Random street events (see Encounters.h): the director, and how each event
// plays out step by step.

#include "encounters/Encounters.h"

#include "Cars.h"
#include "Pedestrians.h"
#include "Population.h"
#include "Random.h"
#include "Simulation.h"
#include "Streets.h"
#include "Traffic.h"
#include "World.h"
#include "combat/Weapons.h"
#include "encounters/EncounterLines.h"
#include "encounters/EncounterUtil.h"
#include "body/Body.h"
#include "fight/FightSystem.h"
#include "memory/Memory.h"
#include "services/Services.h"
#include "timetravel/Era.h"

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <ostream>
#include <sstream>

namespace sandbox::encounters {

using namespace detail;

namespace {

const KindInfo kKindTable[kKinds] = {
    {"purse_snatch", "Purse snatch", 300.0f, 150.0f},
    {"mugging", "Mugging", 420.0f, 120.0f},
    {"carjack", "Carjacking", 480.0f, 150.0f},
    {"collapse", "Someone collapsed", 600.0f, 180.0f},
    {"breakdown", "Broken-down car", 600.0f, 420.0f},
    {"foot_chase", "Foot chase", 480.0f, 90.0f},
    {"shoplifter", "Shoplifter", 300.0f, 120.0f},
    {"drunk_ride", "A drunk who needs a ride", 900.0f, 600.0f},
    {"lost_tourist", "A lost tourist", 900.0f, 600.0f},
    {"car_fire", "Car fire, driver trapped", 900.0f, 150.0f},
    {"valet", "The valet's wrong keys", 900.0f, 240.0f},
};

const char* kOutcomes[int(Outcome::Count)] = {"none", "helped", "exploited", "ignored", "missed"};

} // namespace

const KindInfo& kindInfo(Kind k) { return kKindTable[std::clamp(int(k), 0, kKinds - 1)]; }
const char* outcomeName(Outcome o) { return kOutcomes[std::clamp(int(o), 0, int(Outcome::Count) - 1)]; }
const char* lootName(Loot::Item item)
{
    switch (item) {
    case Loot::Item::Handbag: return "handbag";
    case Loot::Item::Wallet: return "wallet";
    case Loot::Item::Phone: return "phone";
    case Loot::Item::Goods: return "bag of goods";
    case Loot::Item::Camera: return "camera";
    }
    return "bag";
}

Kind kindFromName(const std::string& name)
{
    auto lower = [](std::string s) {
        for (char& c : s)
            c = char(std::tolower(static_cast<unsigned char>(c)));
        return s;
    };
    const std::string n = lower(name);
    for (int k = 0; k < kKinds; ++k)
        if (n == kKindTable[k].id || n == lower(kKindTable[k].name))
            return Kind(k);
    return Kind::Count;
}

float kindWeight(Kind k, int district, float hour, float rain, bool driving)
{
    using D = PopDistrict;
    const D d = D(std::clamp(district, 0, int(D::Count) - 1));
    const bool night = hour >= 21.0f || hour < 5.0f, late = hour >= 23.0f || hour < 4.0f;
    const bool day = hour >= 8.0f && hour < 20.0f;
    const float wet = rain > 4.0f ? 0.35f : rain > 0.5f ? 0.7f : 1.0f; // fewer people out in the rain
    auto pick = [d](float downtown, float midrise, float neighbour, float bungalow, float industrial, float park, float town, float country) {
        const float v[] = {downtown, midrise, neighbour, bungalow, industrial, park, town, country};
        return v[size_t(d)];
    };
    switch (k) {
    case Kind::PurseSnatch:
        if (driving) return 0.15f;
        return pick(1.0f, 0.9f, 0.6f, 0.25f, 0.2f, 0.5f, 0.3f, 0.0f) * (day ? 1.0f : hour < 23.0f && hour >= 5.0f ? 0.6f : 0.2f) * wet;
    case Kind::Mugging:
        if (driving) return 0.1f;
        return pick(0.4f, 0.8f, 1.0f, 0.4f, 0.9f, 0.6f, 0.2f, 0.0f) * (late ? 1.0f : night ? 0.8f : hour >= 18.0f ? 0.25f : 0.0f) * wet;
    case Kind::Carjack:
        return pick(0.7f, 0.9f, 0.8f, 0.4f, 0.6f, 0.2f, 0.3f, 0.1f) * (night ? 1.0f : 0.5f) * (driving ? 1.2f : 0.8f);
    case Kind::Collapse:
        return pick(1.0f, 0.8f, 0.6f, 0.4f, 0.3f, 0.6f, 0.4f, 0.0f) * (day ? 1.0f : 0.4f) * (driving ? 0.3f : 1.0f) * wet;
    case Kind::Breakdown:
        return pick(0.3f, 0.6f, 0.7f, 0.8f, 0.8f, 0.4f, 0.9f, 1.0f) * (hour >= 6.0f && hour < 23.0f ? 1.0f : 0.4f) *
               (driving ? 1.4f : 0.4f);
    case Kind::FootChase:
        return pick(0.9f, 1.0f, 0.9f, 0.4f, 0.5f, 0.5f, 0.3f, 0.0f) * (night ? 1.0f : 0.7f) * (driving ? 0.4f : 1.0f) * wet;
    case Kind::Shoplifter:
        if (driving) return 0.1f;
        return pick(1.0f, 0.9f, 0.6f, 0.2f, 0.1f, 0.1f, 0.6f, 0.0f) * (hour >= 9.0f && hour < 22.0f ? 1.0f : 0.15f) * wet;
    case Kind::DrunkRide: // closing time and after (bars shut at 2, 3 on Sundays; late licences to 4)
        return pick(0.8f, 1.0f, 0.8f, 0.3f, 0.2f, 0.2f, 0.5f, 0.0f) * (late ? 1.0f : hour >= 22.0f ? 0.3f : 0.0f) * (driving ? 1.3f : 0.8f);
    case Kind::LostTourist:
        if (driving) return 0.0f;
        return pick(1.0f, 0.5f, 0.1f, 0.0f, 0.0f, 0.8f, 0.1f, 0.0f) * (hour >= 9.0f && hour < 19.0f ? 1.0f : 0.0f) * wet;
    case Kind::CarFire:
        return 0.35f * pick(0.5f, 0.6f, 0.6f, 0.5f, 0.7f, 0.3f, 0.6f, 0.5f) * (driving ? 1.0f : 0.8f);
    case Kind::Valet:
        if (driving) return 0.0f;
        return pick(1.0f, 0.6f, 0.15f, 0.0f, 0.0f, 0.0f, 0.3f, 0.0f) * (hour >= 17.0f || hour < 1.0f ? 1.0f : hour >= 11.5f && hour < 14.0f ? 0.4f : 0.0f);
    default:
        return 0.0f;
    }
}

EncounterSystem::EncounterSystem()
{
    m_lastEnded.fill(-1e9f);
}

Encounter* EncounterSystem::find(uint32_t id)
{
    for (Encounter& e : m_live)
        if (e.id == id)
            return &e;
    return nullptr;
}

std::string EncounterSystem::carrying() const
{
    for (const Loot& l : m_loot)
        if (l.held && !l.gone)
            switch (l.item) {
            case Loot::Item::Handbag: return "a woman's handbag";
            case Loot::Item::Wallet: return "a stranger's wallet";
            case Loot::Item::Phone: return "a stranger's phone";
            case Loot::Item::Goods: return "an armful of shop goods";
            case Loot::Item::Camera: return "a tourist's camera";
            }
    return {};
}

float EncounterSystem::cooldownLeft(Kind k, float now) const
{
    return std::max(0.0f, m_lastEnded[size_t(k)] + kindInfo(k).cooldown - now);
}
float EncounterSystem::quietLeft(float now) const { return std::max(0.0f, m_quietUntil - now); }

void EncounterSystem::resetCooldowns()
{
    m_lastEnded.fill(-1e9f);
    m_quietUntil = 0.0f;
    m_lastKind = Kind::Count;
}

void EncounterSystem::setPrompt(const std::string& tap, const std::string& hold)
{
    if (m_prompt.empty() && m_holdPrompt.empty()) {
        m_prompt = tap;
        m_holdPrompt = hold;
    }
}

void EncounterSystem::cue(Cue::Kind kind, const glm::vec3& at, float strength, bool fem)
{
    if (m_cues.size() < 32)
        m_cues.push_back({kind, at, strength, fem});
}

void EncounterSystem::say(Simulation& sim, Encounter& e, uint32_t who, const char* role, const char* cueName, bool shout)
{
    int number = 0;
    const LineDef* l = pickLine(e.kind, cueName, mixHash(m_seed, mixHash(e.id, uint64_t(m_now * 3.0f) + uint64_t(who))), &number);
    if (!l)
        return;
    Spoken s;
    s.who = who;
    s.text = era::said(l->text, sim.today / 10000);
    if (s.text == l->text)
        s.slot = slotId(e.kind, cueName, number); // (the recording is of today's words)
    s.time = m_now;
    s.shout = shout;
    s.position = e.at;
    const Pedestrian* p = who ? sim.pedestrians().find(who) : nullptr;
    if (p) {
        s.position = p->position + glm::vec3(0.0f, 1.6f, 0.0f);
        s.female = female(*p);
    }
    const std::string r = role;
    if (r == "victim" && e.kind == Kind::Shoplifter)
        s.name = "Clerk";
    else if (r == "victim" || r == "driver")
        s.name = r == "driver" && (e.kind == Kind::Breakdown || e.kind == Kind::CarFire) ? "Driver" : (s.female ? "Woman" : "Man");
    else if (r == "thief") s.name = "Thief";
    else if (r == "mugger") s.name = "Mugger";
    else if (r == "jacker") s.name = "Carjacker";
    else if (r == "bystander") s.name = "Passer-by";
    else if (r == "officer") s.name = "Officer";
    else if (r == "runner") s.name = "Runner";
    else if (r == "drunk") s.name = "Drunk";
    else if (r == "tourist") s.name = "Tourist";
    else if (r == "valet") s.name = "Valet";
    else if (r == "owner") s.name = "Owner";
    else s.name = r;
    if (m_lines.size() < 32)
        m_lines.push_back(std::move(s));
}

uint32_t EncounterSystem::teoCrime(Simulation& sim, Encounter& e, const glm::vec3& where, const std::string& what)
{
    if (!e.incident)
        e.incident = sim.openIncident();
    sim.reportCrime(e.incident, where, what);
    return e.incident;
}

Pedestrian* EncounterSystem::pickWalker(Simulation& sim, const EncounterInput& in, float minD, float maxD, uint64_t seed, bool wantFemale)
{
    PedestrianSystem& peds = sim.pedestrians();
    Random rng(seed);
    Pedestrian* best = nullptr;
    float bestScore = -1e9f;
    for (auto& up : peds.people()) {
        Pedestrian& p = *up;
        if (p.role != Pedestrian::Role::Civilian || p.keep || p.stationed || p.hidden || p.dog || p.inFight || p.riding)
            continue;
        if (!(p.state == S::Walking || p.state == S::WaitingToCross || p.state == S::Idle))
            continue;
        if (p.follow != 0 || p.scene != 0 || p.seatHeight >= 0.0f || p.wounds.hurt())
            continue;
        if (wantFemale && !female(p))
            continue;
        bool followed = false;
        for (auto& other : peds.people())
            followed = followed || other->follow == p.id;
        if (followed)
            continue;
        const float d = flat(p.position, in.feet);
        if (d < minD || d > maxD)
            continue;
        // Somewhere ahead of the camera is better (Teo is heading that way); a little randomness.
        const glm::vec2 to = glm::normalize(xz(p.position - in.feet));
        const float ahead = glm::dot(to, in.cameraForward);
        const float score = ahead * 0.8f + rng.unit() * 0.6f - std::abs(d - (minD + maxD) * 0.5f) / maxD;
        if (score > bestScore) {
            bestScore = score;
            best = &p;
        }
    }
    return best;
}

// ---- The director ----------------------------------------------------------------------

void EncounterSystem::step(Simulation& sim, const EncounterInput& raw, float dt, float now)
{
    // E: a tap is a press let go before the hold option fills (so holding never does the tap's thing
    // first); a press with no hold behind it (a script's, a check's) is a tap at once.
    EncounterInput in = raw;
    in.act = (raw.act && !raw.actHeld) || (m_wasHeld && !raw.actHeld && !m_holdUsed);
    m_wasHeld = raw.actHeld;
    m_now = now;
    if (!m_started) {
        m_started = true;
        m_quietUntil = std::max(m_quietUntil, now + settle);
    }
    // E: the prompt from last step is what the key acted on; this step's is worked out fresh.
    const bool hadHold = !m_holdPrompt.empty();
    m_prompt.clear();
    m_holdPrompt.clear();
    if (!in.actHeld) {
        m_holdUsed = false;
        if (!hadHold)
            m_holdProgress = 0.0f;
    }

    for (Encounter& e : m_live) {
        e.age += dt;
        e.t += dt;
        const float d = flat(in.feet, e.at);
        e.teoClose = d < 25.0f;
        e.teoNear = e.teoNear || d < 45.0f;
        e.sinceSeen = d > 160.0f ? e.sinceSeen + dt : 0.0f;
        if (e.ending) {
            e.endIn -= dt;
            if (e.endIn <= 0.0f)
                release(sim, e);
            continue;
        }
        switch (e.kind) {
        case Kind::PurseSnatch: stepPurseSnatch(sim, e, in, dt); break;
        case Kind::Mugging: stepMugging(sim, e, in, dt); break;
        case Kind::Carjack: stepCarjack(sim, e, in, dt); break;
        case Kind::Collapse: stepCollapse(sim, e, in, dt); break;
        case Kind::Breakdown: stepBreakdown(sim, e, in, dt); break;
        case Kind::FootChase: stepFootChase(sim, e, in, dt); break;
        case Kind::Shoplifter: stepPurseSnatch(sim, e, in, dt); break; // the same chase, a clerk instead of a woman with a bag
        case Kind::DrunkRide: stepDrunkRide(sim, e, in, dt); break;
        case Kind::LostTourist: stepLostTourist(sim, e, in, dt); break;
        case Kind::CarFire: stepCarFire(sim, e, in, dt); break;
        case Kind::Valet: stepValet(sim, e, in, dt); break;
        default: break;
        }
        if (!e.ending && (e.age > kindInfo(e.kind).timeout || e.sinceSeen > 20.0f))
            finish(sim, e, e.teoNear ? Outcome::Ignored : Outcome::Missed, "");
    }
    // The hold option fills while E is held; let go early and it was a tap.
    if (!m_holdPrompt.empty() && in.actHeld && !m_holdUsed)
        m_holdProgress = std::min(1.0f, m_holdProgress + dt / 0.9f);
    else if (!in.actHeld)
        m_holdProgress = 0.0f;
    m_live.erase(std::remove_if(m_live.begin(), m_live.end(), [](const Encounter& e) { return e.ending && e.endIn <= 0.0f && e.phase < 0; }),
                 m_live.end());
    m_loot.erase(std::remove_if(m_loot.begin(), m_loot.end(), [this](const Loot& l) { return l.gone && !find(l.encounter); }), m_loot.end());

    // Something new?
    if (!enabled || in.paused || in.down || in.stars >= 3 || !m_live.empty() || now < m_quietUntil || now < m_nextLook)
        return;
    m_nextLook = now + 2.0f;
    const int district = int(popDistrict(sim.world(), xz(in.feet)));
    std::array<float, kKinds> w{};
    float sum = 0.0f;
    for (int k = 0; k < kKinds; ++k) {
        const Kind kind = Kind(k);
        if (forceKind != Kind::Count && kind != forceKind)
            continue;
        if (cooldownLeft(kind, now) > 0.0f || (kind == m_lastKind && forceKind == Kind::Count))
            continue;
        if ((kind == Kind::FootChase || kind == Kind::CarFire) && !sim.servicesEnabled)
            continue;
        w[size_t(k)] = kindWeight(kind, district, in.hour, in.rain, in.driving);
        sum += w[size_t(k)];
    }
    if (sum <= 0.0f)
        return;
    Random rng(mixHash(m_seed, uint64_t(now * 10.0f)));
    if (!rng.chance(std::min(1.0f, rate * 2.0f * std::min(1.0f, sum))) && forceKind == Kind::Count)
        return;
    float r = rng.unit() * sum;
    for (int k = 0; k < kKinds; ++k) {
        r -= w[size_t(k)];
        if (r <= 0.0f && w[size_t(k)] > 0.0f) {
            start(sim, Kind(k), in, now, rng.next());
            return;
        }
    }
}

uint32_t EncounterSystem::start(Simulation& sim, Kind kind, const EncounterInput& in, float now, uint64_t seed)
{
    if (kind == Kind::Count)
        return 0;
    m_now = now;
    Encounter e;
    e.id = m_nextId++;
    e.kind = kind;
    if (!seed)
        seed = mixHash(m_seed, mixHash(e.id, uint64_t(now * 60.0f)));
    // A different variant from last time.
    Random rng(seed);
    e.variant = rng.range(0, 3);
    if (e.variant == m_lastVariant[size_t(kind)])
        e.variant = (e.variant + 1) % 4;
    bool ok = false;
    switch (kind) {
    case Kind::PurseSnatch: ok = startPurseSnatch(sim, e, in, seed); break;
    case Kind::Mugging: ok = startMugging(sim, e, in, seed); break;
    case Kind::Carjack: ok = startCarjack(sim, e, in, seed); break;
    case Kind::Collapse: ok = startCollapse(sim, e, in, seed); break;
    case Kind::Breakdown: ok = startBreakdown(sim, e, in, seed); break;
    case Kind::FootChase: ok = startFootChase(sim, e, in, seed); break;
    case Kind::Shoplifter: ok = startShoplifter(sim, e, in, seed); break;
    case Kind::DrunkRide: ok = startDrunkRide(sim, e, in, seed); break;
    case Kind::LostTourist: ok = startLostTourist(sim, e, in, seed); break;
    case Kind::CarFire: ok = startCarFire(sim, e, in, seed); break;
    case Kind::Valet: ok = startValet(sim, e, in, seed); break;
    default: break;
    }
    if (!ok) {
        release(sim, e);
        --m_nextId;
        return 0;
    }
    m_lastVariant[size_t(kind)] = e.variant;
    m_lastKind = kind;
    ++m_tally.started;
    m_live.push_back(std::move(e));
    return m_live.back().id;
}

void EncounterSystem::finish(Simulation& sim, Encounter& e, Outcome o, const std::string& notice, int cash)
{
    if (e.ending)
        return;
    // The city remembers: the person it happened to (helped, or robbed by him), and a witness who saw him do it.
    if (o == Outcome::Helped || o == Outcome::Exploited) {
        const double clock = sim.body().clock();
        if (const Pedestrian* v = e.victim ? sim.pedestrians().find(e.victim) : nullptr; v && v->resident)
            sim.memory().note(v->resident, o == Outcome::Helped ? memory::Deed::Helped : memory::Deed::Robbed, clock, xz(e.at), e.incident);
        if (const Pedestrian* w = e.helper ? sim.pedestrians().find(e.helper) : nullptr; w && w->resident && o == Outcome::Exploited)
            sim.memory().note(w->resident, memory::Deed::SawCrime, clock, xz(e.at), e.incident);
    }
    e.ending = true;
    e.outcome = o;
    e.endIn = 6.0f; // the thanks or the curse plays out before they go back to the street
    m_lastEnded[size_t(e.kind)] = m_now;
    m_quietUntil = std::max(m_quietUntil, m_now + gap);
    ++m_tally.outcomes[size_t(e.kind)][size_t(o)];
    if (o == Outcome::Helped)
        m_tally.goodwill += 1;
    else if (o == Outcome::Exploited)
        m_tally.goodwill -= 1;
    if (o != Outcome::Missed) {
        EncounterEvent ev;
        ev.kind = e.kind;
        ev.outcome = o;
        ev.cash = cash;
        ev.text = notice;
        ev.position = e.at;
        ev.victim = e.victim;
        ev.incident = e.incident;
        m_events.push_back(std::move(ev));
    }
}

// Hands everyone back to the street (or to the tidy-up, for the ones made for it).
void EncounterSystem::release(Simulation& sim, Encounter& e)
{
    PedestrianSystem& peds = sim.pedestrians();
    auto letGo = [&](uint32_t id, bool runOff) {
        Pedestrian* p = id ? peds.find(id) : nullptr;
        if (!p)
            return;
        p->keep = false;
        p->orders = {};
        p->carried = 0;
        if (p->hidden) {
            p->hidden = false;
        }
        if (p->role == Pedestrian::Role::Civilian && (p->state == S::Responding || p->state == S::HandsUp || p->state == S::Cowering)) {
            if (runOff) {
                peds.flee(sim.world(), *p, e.at);
            } else {
                p->state = S::Walking;
                p->stateTime = 0.0f;
            }
        }
    };
    letGo(e.victim, false);
    letGo(e.culprit, true);
    letGo(e.helper, false);
    if (e.kind == Kind::FootChase)
        if (Pedestrian* cop = e.helper ? peds.find(e.helper) : nullptr) {
            // A lone officer with no car of his own: he walks off and is tidied away out of sight.
            cop->keep = false;
            goTo(*cop, xz(cop->position) + facing(cop->yaw) * 200.0f, 1.4f);
        }
    if (e.agent)
        if (TrafficAgent* a = sim.traffic().findAgent(e.agent)) {
            a->hold = false;
            a->orders = {};
            a->speedFactor = std::min(a->speedFactor, 1.1f);
        }
    for (Loot& l : m_loot)
        if (l.encounter == e.id && !l.held)
            l.gone = true;
    e.victim = e.culprit = e.helper = 0;
    e.agent = 0;
    e.phase = -1;
    e.ending = true;
    e.endIn = 0.0f;
}

void EncounterSystem::clear(Simulation* sim)
{
    if (sim)
        for (Encounter& e : m_live)
            release(*sim, e);
    m_live.clear();
    m_loot.clear();
    m_events.clear();
    m_lines.clear();
    m_cues.clear();
    m_prompt.clear();
    m_holdPrompt.clear();
    m_holdProgress = 0.0f;
    m_started = false;
    m_nextLook = 0.0f;
}

// ---- The bag or wallet, shared by the snatch and the mugging ------------------------

bool EncounterSystem::stepLoot(Simulation& sim, Encounter& e, const EncounterInput& in, float dt)
{
    (void)dt;
    if (!e.loot || e.loot > m_loot.size())
        return false;
    Loot& l = m_loot[e.loot - 1];
    if (l.gone)
        return false;
    Pedestrian* victim = e.victim ? sim.pedestrians().find(e.victim) : nullptr;
    const std::string item = lootName(l.item);
    if (!l.held) {
        // On the ground: Teo can pick it up. The victim walks over to it herself after a while.
        if (in.onFoot && flat(in.feet, l.position) < 1.4f) {
            setPrompt("Pick up the " + item, "");
            if (in.act) {
                l.held = true;
                e.teoInvolved = true;
                cue(Cue::Kind::Grab, l.position, 0.7f, false);
            }
        }
        if (victim && upright(*victim) && !l.held) {
            if (e.t > 14.0f) {
                goTo(*victim, xz(l.position), 1.6f, 0.5f);
                if (flat(victim->position, l.position) < 0.8f) {
                    l.gone = true;
                    say(sim, e, victim->id, "victim", e.teoInvolved ? "thanks" : "lost");
                    finish(sim, e, e.teoInvolved ? Outcome::Helped : Outcome::Missed, e.teoInvolved ? std::string("You stopped the thief") : "");
                    return true;
                }
            } else {
                stopAndFace(*victim, l.position);
            }
        }
        return true;
    }
    // In Teo's hands: give it back, or keep it.
    l.position = in.feet + glm::vec3(0.0f, 0.9f, 0.0f);
    if (victim && !victim->wounds.dead && !upright(*victim))
        return true; // knocked over in the scramble: up again in a moment
    if (victim && victim->state != Pedestrian::State::Responding && !victim->wounds.dead)
        stage(*victim); // back on her feet (getting up, people run): she stays for her bag
    if (!victim || victim->wounds.dead) {
        // Nobody to give it back to: it's his now (quietly).
        l.gone = true;
        finish(sim, e, Outcome::Exploited, "Kept the " + item + " ($" + std::to_string(l.cash) + ")", l.cash);
        return true;
    }
    const float d = flat(in.feet, victim->position);
    if (d > 2.0f && d < 30.0f) {
        goTo(*victim, xz(in.feet), 1.5f, 1.4f); // she comes to him
    } else {
        stopAndFace(*victim, in.feet);
    }
    if (in.onFoot && d < 3.2f) { // (a little room: people shuffle while he holds E)
        setPrompt("Give the " + item + " back", "Keep it");
        if (m_holdProgress >= 1.0f && !m_holdUsed) {
            m_holdUsed = true;
            l.gone = true;
            say(sim, e, victim->id, "victim", "kept", true);
            teoCrime(sim, e, victim->position, std::string("a man stole a ") + item);
            finish(sim, e, Outcome::Exploited, "Kept the " + item + " ($" + std::to_string(l.cash) + ")", l.cash);
            return true;
        }
        if (in.act && !m_holdUsed) {
            m_holdUsed = true;
            l.gone = true;
            Random rng(mixHash(m_seed, e.id * 31u));
            const bool reward = rng.chance(0.35f);
            say(sim, e, victim->id, "victim", reward ? "reward" : "thanks");
            const int cash = reward ? 20 + 10 * rng.range(0, 8) : 0;
            finish(sim, e, Outcome::Helped, reward ? "Returned the " + item + ": a $" + std::to_string(cash) + " thank-you"
                                                   : "Returned the " + item,
                   cash);
            return true;
        }
    }
    if (d > 45.0f) {
        // Walked off with it.
        l.gone = true;
        say(sim, e, victim->id, "victim", "kept", true);
        teoCrime(sim, e, victim->position, std::string("a man ran off with a stolen ") + item);
        finish(sim, e, Outcome::Exploited, "Kept the " + item + " ($" + std::to_string(l.cash) + ")", l.cash);
    }
    return true;
}

// ---- Purse snatch ----------------------------------------------------------------------
// 0 the thief walks up behind her; 1 grab and run; 2 the bag's loose (dropped, or in Teo's hands).

bool EncounterSystem::startPurseSnatch(Simulation& sim, Encounter& e, const EncounterInput& in, uint64_t seed)
{
    Pedestrian* v = pickWalker(sim, in, 35.0f, 100.0f, seed, true);
    if (!v)
        v = pickWalker(sim, in, 35.0f, 100.0f, seed, false);
    if (!v)
        return false;
    stage(*v);
    e.victim = v->id;
    e.victimWasWalker = true;
    e.at = v->position;
    // The thief, a few steps behind her on the same sidewalk.
    Random rng(seed ^ 0x5a7c);
    const glm::vec2 back = -facing(v->yaw);
    const glm::vec2 spot = xz(v->position) + back * (7.0f + rng.range(0.0f, 3.0f));
    const int look = rng.range(0, kCivilianLooks - 1);
    Pedestrian* t = sim.pedestrians().spawnResponder(sim.world(), Pedestrian::Role::Civilian, look,
                                                     glm::vec3(spot.x, v->position.y, spot.y), v->yaw, 0);
    if (!t)
        return false;
    t->walkSpeed = std::min(t->walkSpeed, 1.32f); // runs at ~4.8 m/s: Teo can catch him sprinting
    e.culprit = t->id;
    // Her bag (drawn on his hand once he has it).
    Loot l;
    l.item = Loot::Item::Handbag;
    l.encounter = e.id;
    l.cash = 30 + 10 * rng.range(0, 25);
    l.position = v->position;
    m_loot.push_back(l);
    e.loot = uint32_t(m_loot.size());
    // She keeps walking (slowly) while he closes in.
    goTo(*v, xz(v->position) + facing(v->yaw) * 30.0f, 1.1f);
    return true;
}

void EncounterSystem::stepPurseSnatch(Simulation& sim, Encounter& e, const EncounterInput& in, float dt)
{
    (void)dt;
    PedestrianSystem& peds = sim.pedestrians();
    Pedestrian* v = e.victim ? peds.find(e.victim) : nullptr;
    Pedestrian* t = e.culprit ? peds.find(e.culprit) : nullptr;
    Loot* l = e.loot ? &m_loot[e.loot - 1] : nullptr;
    if (!v || !l) {
        finish(sim, e, Outcome::Missed, "");
        return;
    }
    switch (e.phase) {
    case 0: { // closing in
        if (!t || !upright(*t) || e.t > 25.0f) {
            finish(sim, e, Outcome::Missed, "");
            return;
        }
        e.at = v->position;
        goTo(*t, xz(v->position), 2.1f, 0.5f);
        if (flat(t->position, v->position) < 1.1f) {
            // The grab.
            e.phase = 1;
            e.t = 0.0f;
            peds.flee(sim.world(), *t, v->position);
            stopAndFace(*v, t->position);
            v->orders.action = A::Talk;
            cue(Cue::Kind::Scream, v->position + glm::vec3(0, 1.6f, 0), 1.0f, female(*v));
            say(sim, e, v->id, "victim", "victim_shout", true);
            peds.shock(Shock::Running, t->position, t->id);
        }
        break;
    }
    case 1: { // he's running with it
        if (!t) {
            finish(sim, e, e.teoNear ? Outcome::Ignored : Outcome::Missed, "");
            return;
        }
        e.at = t->position;
        l->position = t->position + glm::vec3(0.0f, 0.9f, 0.0f);
        keepRunning(*t, in.feet.y > -1e6f && e.teoClose ? in.feet : v->position);
        stopAndFace(*v, t->position);
        if (flat(in.feet, v->position) < 14.0f && e.t > 1.5f && e.t < 1.5f + dt * 1.5f)
            say(sim, e, v->id, "victim", "victim_plead", true);
        if (e.t > 0.6f && e.t < 0.6f + dt * 1.5f)
            say(sim, e, t->id, "thief", "thief_run", true);
        // Stopped: knocked down (a tackle, a punch, a car door), hands up at gunpoint, or cornered in a fist fight.
        const bool caught = knockedDown(*t) || t->state == S::HandsUp || t->state == S::Cowering ||
                            (t->state == S::Fighting && flat(t->position, in.feet) < 2.5f);
        if (caught) {
            e.teoInvolved = true;
            e.phase = 2;
            e.t = 0.0f;
            l->position = glm::vec3(t->position.x, sim.pedestrians().groundHeight(sim.world(), xz(t->position)) + 0.06f, t->position.z);
            l->yaw = t->yaw + 1.3f;
            cue(Cue::Kind::Thud, l->position, 0.5f, false);
            if (!t->wounds.dead)
                say(sim, e, t->id, "thief", "thief_caught", true);
            // Up again, he runs (without it).
            t->keep = false;
            e.culprit = 0;
            if (t->state == S::HandsUp || t->state == S::Cowering || t->state == S::Fighting) {
                t->inFight = false;
                peds.flee(sim.world(), *t, in.feet);
            }
            return;
        }
        // Away: far from her and from Teo.
        if (flat(t->position, v->position) > 140.0f || (e.t > 25.0f && flat(t->position, in.feet) > 70.0f)) {
            if (e.teoNear)
                say(sim, e, v->id, "victim", "lost");
            l->gone = true;
            finish(sim, e, e.teoNear ? Outcome::Ignored : Outcome::Missed, "");
        }
        break;
    }
    case 2:
        stepLoot(sim, e, in, dt);
        if (Pedestrian* vv = peds.find(e.victim))
            e.at = vv->position;
        break;
    default:
        break;
    }
}

// ---- Mugging ---------------------------------------------------------------------------
// 0 knife out, hands up; 1 Teo stepped in: the mugger runs or fights; 2 over (thanks).

bool EncounterSystem::startMugging(Simulation& sim, Encounter& e, const EncounterInput& in, uint64_t seed)
{
    Pedestrian* v = pickWalker(sim, in, 30.0f, 90.0f, seed);
    if (!v)
        return false;
    stage(*v);
    e.victim = v->id;
    e.victimWasWalker = true;
    e.at = v->position;
    Random rng(seed ^ 0x3b1e);
    // The mugger steps out in front of them.
    const glm::vec2 ahead = facing(v->yaw);
    const glm::vec2 spot = xz(v->position) + ahead * 1.25f;
    Pedestrian* m = sim.pedestrians().spawnResponder(sim.world(), Pedestrian::Role::Civilian, rng.range(0, kCivilianLooks - 1),
                                                     glm::vec3(spot.x, v->position.y, spot.y), v->yaw + 3.14159f, 0);
    if (!m)
        return false;
    m->carried = uint8_t(combat::WeaponId::Knife);
    stopAndFace(*m, v->position);
    e.culprit = m->id;
    v->state = S::HandsUp;
    v->threat = m->position;
    v->fear = 1.0f;
    v->orders = {};
    say(sim, e, m->id, "mugger", "demand");
    return true;
}

void EncounterSystem::stepMugging(Simulation& sim, Encounter& e, const EncounterInput& in, float dt)
{
    PedestrianSystem& peds = sim.pedestrians();
    Pedestrian* v = e.victim ? peds.find(e.victim) : nullptr;
    Pedestrian* m = e.culprit ? peds.find(e.culprit) : nullptr;
    if (!v) {
        finish(sim, e, Outcome::Missed, "");
        return;
    }
    e.at = v->position;
    auto holdHandsUp = [&] {
        if (upright(*v) && (v->state == S::HandsUp || v->state == S::Responding)) {
            v->state = S::HandsUp;
            v->stateTime = std::min(v->stateTime, 2.0f); // stays put while the knife's out
            if (m)
                v->threat = m->position;
        }
    };
    switch (e.phase) {
    case 0: {
        if (!m || !upright(*m)) {
            e.phase = 2;
            e.t = 0.0f;
            break;
        }
        holdHandsUp();
        stopAndFace(*m, v->position);
        if (e.t > 1.8f && e.t < 1.8f + dt * 1.5f)
            say(sim, e, v->id, "victim", "beg");
        if (e.t > 5.0f && e.t < 5.0f + dt * 1.5f) {
            say(sim, e, v->id, "victim", "help", true);
            cue(Cue::Kind::Scream, v->position + glm::vec3(0, 1.6f, 0), 0.8f, female(*v));
        }
        const float d = flat(in.feet, m->position);
        // Close enough to choose: step in (E), or rob them too (E held).
        bool stepIn = false;
        if (in.onFoot && d < 7.0f) {
            setPrompt("Step in", "Rob them too");
            stepIn = in.act;
            if (m_holdProgress >= 1.0f && !m_holdUsed) {
                m_holdUsed = true;
                Random rng(mixHash(m_seed, e.id * 77u));
                const int cash = 20 + 10 * rng.range(0, 14);
                say(sim, e, v->id, "victim", "robbed", true);
                say(sim, e, m->id, "mugger", "flee");
                peds.flee(sim.world(), *m, in.feet);
                e.culprit = 0;
                m->keep = false;
                teoCrime(sim, e, v->position, "a man robbed someone at knifepoint");
                finish(sim, e, Outcome::Exploited, "Robbed them ($" + std::to_string(cash) + ")", cash);
                return;
            }
        }
        // Teo steps in: close, a gun on him, or a blow already landed.
        const bool gun = in.aiming && sim.noise().aimingAt(m->position + glm::vec3(0, 1.2f, 0), 1.6f) && d < 30.0f;
        // ... or walks right up to him without stopping to choose.
        if (stepIn || (in.onFoot && d < 2.8f && !in.actHeld) || gun || m->hurtByPlayer) {
            e.teoInvolved = true;
            e.phase = 1;
            e.t = 0.0f;
            Random rng(mixHash(m_seed, e.id * 13u));
            if (gun || m->hurtByPlayer || rng.chance(0.55f)) {
                say(sim, e, m->id, "mugger", "flee", true);
                m->carried = 0;
                peds.flee(sim.world(), *m, in.feet);
            } else {
                say(sim, e, m->id, "mugger", rng.chance(0.5f) ? "warn" : "fight", true);
                sim.fight().engage(*m, 0, true, false);
            }
            break;
        }
        // Done: they hand it over and he walks off with it.
        if (e.t > 14.0f) {
            peds.flee(sim.world(), *m, v->position);
            m->keep = false;
            e.culprit = 0;
            if (e.teoClose)
                say(sim, e, v->id, "victim", "walked_on");
            finish(sim, e, e.teoNear ? Outcome::Ignored : Outcome::Missed, "");
        }
        break;
    }
    case 1: { // the mugger's running or fighting Teo
        holdHandsUp();
        const bool gone = !m || !upright(*m) || m->state == S::Fleeing || flat(m->position, v->position) > 25.0f;
        if (in.down && m && upright(*m) && m->state != S::Fleeing) {
            // He won: off with it.
            m->inFight = false;
            peds.flee(sim.world(), *m, v->position);
            m->keep = false;
            e.culprit = 0;
            finish(sim, e, Outcome::Ignored, "");
            break;
        }
        if (gone && e.t > 0.5f) {
            if (m) {
                m->keep = false;
                keepRunning(*m, in.feet);
            }
            e.culprit = 0;
            e.phase = 2;
            e.t = 0.0f;
        }
        break;
    }
    case 2: { // thanks
        if (upright(*v)) {
            v->state = S::Responding;
            stopAndFace(*v, in.feet);
        }
        if (e.t > 1.0f) {
            say(sim, e, v->id, "victim", "thanks");
            finish(sim, e, e.teoInvolved ? Outcome::Helped : Outcome::Missed, e.teoInvolved ? std::string("You stopped a mugging") : "");
        }
        break;
    }
    default:
        break;
    }
}

// ---- Carjacking ------------------------------------------------------------------------
// 0 the jacker runs up to the driver's door; 1 he's driving off; 2 the car's stopped (he bailed): the
// owner runs back to it; 3 Teo's at the wheel of it.

bool EncounterSystem::startCarjack(Simulation& sim, Encounter& e, const EncounterInput& in, uint64_t seed)
{
    TrafficAgent* best = nullptr;
    float bestScore = -1e9f;
    Random rng(seed);
    for (const auto& a : sim.traffic().agents()) {
        if (!a->car || a->unit || a->mode != TrafficAgent::Mode::Driving || a->hold || a->orders.active)
            continue;
        if (sim.playerCar() && a->car == sim.playerCar())
            continue;
        const float d = flat(a->position, in.feet);
        if (d < 30.0f || d > 110.0f || std::abs(a->speed) > 0.6f)
            continue;
        const float score = glm::dot(glm::normalize(xz(a->position - in.feet)), in.cameraForward) + rng.unit() * 0.5f;
        if (score > bestScore) {
            bestScore = score;
            best = a.get();
        }
    }
    if (!best)
        return false;
    e.agent = best->id;
    e.car = best->car->id;
    e.at = best->position;
    best->hold = true; // he's not going anywhere: there's a man at his window
    const glm::vec2 f = facing(best->yaw), left = -rightOf(f);
    const glm::vec2 spot = xz(best->position) + left * 2.0f - f * 3.5f;
    Pedestrian* j = sim.pedestrians().spawnResponder(sim.world(), Pedestrian::Role::Civilian, rng.range(0, kCivilianLooks - 1),
                                                     glm::vec3(spot.x, best->position.y, spot.y), best->yaw, 0);
    if (!j)
        return false;
    if (rng.chance(0.5f))
        j->carried = uint8_t(combat::WeaponId::Pistol);
    e.culprit = j->id;
    e.goal = xz(best->position) + left * 1.15f + f * 0.25f; // the driver's door
    goTo(*j, e.goal, 4.2f, 0.4f);
    return true;
}

void EncounterSystem::stepCarjack(Simulation& sim, Encounter& e, const EncounterInput& in, float dt)
{
    (void)dt;
    PedestrianSystem& peds = sim.pedestrians();
    TrafficAgent* a = e.agent ? sim.traffic().findAgent(e.agent) : nullptr;
    const Car* car = nullptr;
    for (const auto& c : sim.cars().cars())
        if (c->id == e.car)
            car = c.get();
    const bool teoInIt = car && sim.playerCar() == car;
    if (teoInIt && e.phase != 3) {
        // Teo took it (from the jacker, or from where he left it).
        e.teoInvolved = true;
        e.phase = 3;
        e.t = 0.0f;
        e.agent = 0;
        if (Pedestrian* j = e.culprit ? peds.find(e.culprit) : nullptr) {
            j->keep = false;
            if (upright(*j))
                peds.flee(sim.world(), *j, in.feet);
        }
        e.culprit = 0;
    }
    Pedestrian* owner = e.victim ? peds.find(e.victim) : nullptr;
    switch (e.phase) {
    case 0: {
        Pedestrian* j = e.culprit ? peds.find(e.culprit) : nullptr;
        if (!a || !car) {
            finish(sim, e, Outcome::Missed, "");
            return;
        }
        e.at = a->position;
        if (!j || !upright(*j) || j->hurtByPlayer) {
            // Stopped before he got in.
            if (j && j->hurtByPlayer)
                e.teoInvolved = true;
            if (j) {
                j->keep = false;
                if (upright(*j))
                    peds.flee(sim.world(), *j, in.feet);
            }
            e.culprit = 0;
            a->hold = false;
            finish(sim, e, e.teoInvolved ? Outcome::Helped : Outcome::Missed, e.teoInvolved ? std::string("You stopped a carjacking") : "");
            return;
        }
        const glm::vec2 f = facing(a->yaw), left = -rightOf(f);
        e.goal = xz(a->position) + left * 1.15f + f * 0.25f;
        goTo(*j, e.goal, 4.2f, 0.4f);
        if (e.t > 0.3f && e.t < 0.3f + dt * 1.5f)
            say(sim, e, j->id, "jacker", "order", true);
        if (glm::length(xz(j->position) - e.goal) < 0.7f || e.t > 7.0f) {
            // The driver comes out, the jacker goes in.
            Random rng(mixHash(m_seed, e.id * 5u));
            const int look = int(a->driverSeed % uint32_t(kCivilianLooks));
            const glm::vec2 out = e.goal + left * 0.9f;
            Pedestrian* d = peds.spawnResponder(sim.world(), Pedestrian::Role::Civilian, look, glm::vec3(out.x, a->position.y, out.y),
                                                yawOf(left), 0);
            if (d) {
                e.victim = d->id;
                peds.injure(*d, glm::vec3(left.x, 0.4f, left.y) * 2.6f, 0.2f); // thrown to the street
                cue(Cue::Kind::Scream, d->position + glm::vec3(0, 1.2f, 0), 1.0f, female(*d));
                say(sim, e, d->id, "driver", "dragged", true);
            }
            e.culprit = 0;
            peds.remove(j->id);
            // Off he goes, fast.
            a->hold = false;
            const glm::vec2 away = xz(a->position) + glm::normalize(xz(a->position - in.feet) + f * 0.5f) * 700.0f;
            a->speedFactor = 1.45f;
            sim.traffic().setDestination(sim.world(), *a, away);
            peds.shock(Shock::Running, a->position, a->id);
            e.phase = 1;
            e.t = 0.0f;
            e.goal = xz(a->position);
        }
        break;
    }
    case 1: { // he's driving it away
        if (owner && upright(*owner)) {
            if (owner->state != S::Responding) // up off the road
                stage(*owner);
            stopAndFace(*owner, car ? car->current.position : e.at);
            if (e.t > 2.5f && e.t < 2.5f + dt * 1.5f)
                say(sim, e, owner->id, "driver", "plead", true);
        }
        if (!a || !car) {
            // Gone (out of range, or taken off the road).
            finish(sim, e, e.teoNear ? Outcome::Ignored : Outcome::Missed, "");
            return;
        }
        e.at = a->position;
        const float moved = glm::length(xz(a->position) - e.goal);
        // Rammed, boxed in or shot up: he bails.
        const bool stuck = moved > 8.0f && std::abs(a->speed) < 0.8f && flat(in.feet, a->position) < 30.0f;
        if (stuck)
            e.held += dt;
        else
            e.held = 0.0f;
        if (car->damage > 0.22f || a->mode != TrafficAgent::Mode::Driving || e.held > 2.5f) {
            e.teoInvolved = e.teoInvolved || flat(in.feet, a->position) < 40.0f;
            const glm::vec2 f = facing(a->yaw), left = -rightOf(f);
            const glm::vec2 out = xz(a->position) + left * 2.0f;
            Random rng(mixHash(m_seed, e.id * 9u));
            if (Pedestrian* j = peds.spawnResponder(sim.world(), Pedestrian::Role::Civilian, rng.range(0, kCivilianLooks - 1),
                                                    glm::vec3(out.x, a->position.y, out.y), yawOf(left), 0)) {
                say(sim, e, j->id, "jacker", "bail", true);
                peds.flee(sim.world(), *j, in.feet);
            }
            a->orders = {};
            a->hold = true;
            a->speedFactor = 1.0f;
            e.phase = 2;
            e.t = 0.0f;
            break;
        }
        if (moved > 240.0f && flat(in.feet, a->position) > 120.0f)
            finish(sim, e, e.teoNear ? Outcome::Ignored : Outcome::Missed, "");
        break;
    }
    case 2: { // stopped, abandoned: the owner runs back for it
        if (!a || !car) {
            finish(sim, e, Outcome::Missed, "");
            return;
        }
        e.at = a->position;
        if (!owner || !upright(*owner)) {
            if (owner && knockedDown(*owner))
                break; // still picking himself up
            finish(sim, e, e.teoInvolved ? Outcome::Helped : Outcome::Missed, e.teoInvolved ? std::string("You stopped a carjacking") : "");
            return;
        }
        if (owner->state != S::Responding)
            stage(*owner);
        const glm::vec2 f = facing(a->yaw), left = -rightOf(f);
        goTo(*owner, xz(a->position) + left * 1.3f, 3.2f, 0.6f);
        if (owner->atGoal()) {
            say(sim, e, owner->id, "driver", e.teoInvolved ? "thanks" : "thanks");
            peds.remove(owner->id);
            e.victim = 0;
            a->hold = false;
            finish(sim, e, e.teoInvolved ? Outcome::Helped : Outcome::Missed, e.teoInvolved ? std::string("Got the car back to its owner") : "");
        }
        break;
    }
    case 3: { // Teo has it
        if (!car) {
            finish(sim, e, Outcome::Exploited, "");
            return;
        }
        e.at = car->current.position;
        if (owner && upright(*owner)) {
            if (owner->state != S::Responding)
                stage(*owner);
            stopAndFace(*owner, car->current.position);
            const float d = flat(car->current.position, owner->position);
            if (!teoInIt && d < 14.0f) {
                // Brought back and left for him.
                goTo(*owner, xz(car->current.position), 2.6f, 2.2f);
                if (owner->atGoal() || flat(owner->position, car->current.position) < 2.6f) {
                    Random rng(mixHash(m_seed, e.id * 21u));
                    const bool reward = rng.chance(0.5f);
                    const int cash = reward ? 40 + 10 * rng.range(0, 10) : 0;
                    say(sim, e, owner->id, "driver", reward ? "reward" : "thanks");
                    finish(sim, e, Outcome::Helped, reward ? "Returned the car: a $" + std::to_string(cash) + " thank-you" : "Returned the car", cash);
                }
                break;
            }
            if (teoInIt && d > 200.0f) {
                say(sim, e, owner->id, "driver", "kept", true);
                teoCrime(sim, e, owner->position, "a man drove off in a car that was just carjacked");
                finish(sim, e, Outcome::Exploited, "Kept the car");
            }
        } else if (teoInIt && e.t > 20.0f) {
            finish(sim, e, Outcome::Exploited, "Kept the car");
        }
        break;
    }
    default:
        break;
    }
}

// ---- Someone collapsed -----------------------------------------------------------------
// 0 down, a passer-by calls for help (and 911); 1 Teo is helping; 2 back on their feet.

bool EncounterSystem::startCollapse(Simulation& sim, Encounter& e, const EncounterInput& in, uint64_t seed)
{
    Pedestrian* v = pickWalker(sim, in, 25.0f, 80.0f, seed);
    if (!v)
        return false;
    e.victim = v->id;
    e.victimWasWalker = true;
    v->keep = true;
    e.at = v->position;
    const glm::vec2 f = facing(v->yaw);
    sim.pedestrians().injure(*v, glm::vec3(f.x * -0.8f, 0.3f, f.y * -0.8f), 0.75f); // stays down
    cue(Cue::Kind::Thud, v->position, 0.7f, false);
    // A passer-by: someone close, or a new one walking past.
    EncounterInput near = in;
    near.feet = v->position;
    Pedestrian* b = nullptr;
    for (auto& up : sim.pedestrians().people()) {
        Pedestrian& p = *up;
        if (p.id == v->id || p.role != Pedestrian::Role::Civilian || p.keep || p.stationed || p.hidden || p.dog || p.follow ||
            !(p.state == S::Walking || p.state == S::Idle || p.state == S::Startled))
            continue;
        if (flat(p.position, v->position) < 18.0f) {
            b = &p;
            break;
        }
    }
    if (!b) {
        Random rng(seed ^ 0xc011);
        const glm::vec2 spot = xz(v->position) + f * 9.0f;
        b = sim.pedestrians().spawnResponder(sim.world(), Pedestrian::Role::Civilian, rng.range(0, kCivilianLooks - 1),
                                             glm::vec3(spot.x, v->position.y, spot.y), v->yaw + 3.14159f, 0);
    } else {
        stage(*b);
    }
    if (b) {
        e.helper = b->id;
        stage(*b);
        const glm::vec2 to = glm::normalize(xz(b->position - v->position) + glm::vec2(0.01f, 0.0f));
        goTo(*b, xz(v->position) + to * 1.1f, 3.0f, 0.3f);
    }
    return true;
}

void EncounterSystem::stepCollapse(Simulation& sim, Encounter& e, const EncounterInput& in, float dt)
{
    PedestrianSystem& peds = sim.pedestrians();
    Pedestrian* v = e.victim ? peds.find(e.victim) : nullptr;
    Pedestrian* b = e.helper ? peds.find(e.helper) : nullptr;
    if (!v || v->state == S::Carried || v->hidden || v->wounds.dead) {
        // The paramedics have them (or worse).
        finish(sim, e, e.teoInvolved ? Outcome::Helped : e.teoNear ? Outcome::Ignored : Outcome::Missed,
               e.teoInvolved ? std::string("You stayed with them until the paramedics came") : "");
        return;
    }
    e.at = v->position;
    const glm::vec3 pelvis = v->bones[0].position;
    if (b && upright(*b)) {
        if (b->atGoal())
            stopAndFace(*b, pelvis);
        if (e.phase == 0 && e.t > 2.0f && e.t < 2.0f + dt * 1.5f)
            say(sim, e, b->id, "bystander", "call", true);
        if (e.phase == 0 && e.t > 6.0f && e.t < 6.0f + dt * 1.5f) {
            say(sim, e, b->id, "bystander", "dial");
            b->orders.action = A::Talk;
            // The call: an ambulance (an accident, nobody to arrest).
            PoliceCall call;
            call.incident = sim.openIncident();
            call.time = m_now;
            call.position = v->position;
            call.what = "someone collapsed on the sidewalk";
            call.crime = false;
            call.kind = Disturbance::Kind::PersonHit;
            sim.services().call(sim.world(), call, sim.describePlayer(), m_now);
        }
        if (e.phase == 0 && e.t > 9.0f && flat(in.feet, v->position) < 12.0f && !e.teoInvolved && e.held >= 0.0f) {
            say(sim, e, b->id, "bystander", "ask");
            e.held = -1.0f; // (asked once)
        }
    }
    const float d = flat(in.feet, pelvis);
    switch (e.phase) {
    case 0:
    case 1: {
        if (v->state != S::Down && v->state != S::Ragdoll)
            break;
        if (in.onFoot && d < 1.8f) {
            setPrompt(e.phase == 0 ? "Help them" : "", "Go through their pockets");
            if (m_holdProgress >= 1.0f && !m_holdUsed) {
                m_holdUsed = true;
                Random rng(mixHash(m_seed, e.id * 3u));
                const int cash = 15 + 5 * rng.range(0, 20);
                if (b && upright(*b))
                    say(sim, e, b->id, "bystander", "disgust", true);
                teoCrime(sim, e, v->position, "a man robbed someone lying hurt on the sidewalk");
                finish(sim, e, Outcome::Exploited, "Went through their pockets ($" + std::to_string(cash) + ")", cash);
                return;
            }
            if (in.act && !m_holdUsed && e.phase == 0) {
                m_holdUsed = true;
                e.phase = 1;
                e.t = 0.0f;
                e.teoInvolved = true;
            }
        }
        if (e.phase == 1) {
            // Teo by their side: on their feet in about a quarter of a minute.
            if (d > 3.0f) {
                e.phase = 0; // walked off: it stops
                break;
            }
            if (e.t > 15.0f) {
                v->injury = 0.15f;
                peds.injure(*v, glm::vec3(0.0f, 0.05f, 0.0f), 0.0f); // stirs; with only a bump now, they get up
                e.phase = 2;
                e.t = 0.0f;
            }
        }
        break;
    }
    case 2: {
        if (upright(*v) && v->state != S::GettingUp) {
            if (v->state != S::Responding)
                stage(*v);
            stopAndFace(*v, in.feet);
            if (e.held != -2.0f) {
                e.held = -2.0f;
                say(sim, e, v->id, "victim", "wake");
            } else if (e.t > 4.0f) {
                say(sim, e, v->id, "victim", "thanks");
                finish(sim, e, Outcome::Helped, "You helped someone who collapsed");
            }
        }
        break;
    }
    default:
        break;
    }
}

// ---- Broken-down car -------------------------------------------------------------------
// 0 the driver by the dead car, waving; 1 riding with Teo to a gas station; 2 there.

bool EncounterSystem::startBreakdown(Simulation& sim, Encounter& e, const EncounterInput& in, uint64_t seed)
{
    // A parked car at the kerb is the dead one (it's already where a dead car would be).
    const Car* best = nullptr;
    float bestScore = -1e9f;
    Random rng(seed);
    for (const auto& c : sim.cars().cars()) {
        if (c->traffic || c->keep || c->driven || (sim.playerCar() && c.get() == sim.playerCar()) || c->damage > 0.1f || !c->vehicle)
            continue;
        if (c->id == sim.cars().lastCarId)
            continue;
        const float d = flat(c->current.position, in.feet);
        if (d < 40.0f || d > 110.0f)
            continue;
        const float score = glm::dot(glm::normalize(xz(c->current.position - in.feet)), in.cameraForward) + rng.unit() * 0.5f;
        if (score > bestScore) {
            bestScore = score;
            best = c.get();
        }
    }
    if (!best || sim.world().fuelSites().empty())
        return false;
    e.car = best->id;
    e.at = best->current.position;
    const glm::vec3 fw = best->current.rotation * glm::vec3(0, 0, 1);
    const glm::vec2 f = glm::normalize(glm::vec2(fw.x, fw.z) + glm::vec2(1e-4f, 0.0f));
    // The driver stands on the sidewalk side, by the back of the car.
    const glm::vec2 right = rightOf(f);
    const glm::vec2 spot = xz(best->current.position) + right * 1.9f - f * 1.2f;
    Pedestrian* d = sim.pedestrians().spawnResponder(sim.world(), Pedestrian::Role::Civilian, rng.range(0, kCivilianLooks - 1),
                                                     glm::vec3(spot.x, best->current.position.y, spot.y), yawOf(-right), 0);
    if (!d)
        return false;
    e.victim = d->id;
    // The nearest gas station.
    float bestD = 1e30f;
    for (const FuelSite& s : sim.world().fuelSites()) {
        const float dd = glm::length(s.centre - xz(best->current.position));
        if (dd < bestD) {
            bestD = dd;
            e.goal = s.centre;
        }
    }
    return true;
}

void EncounterSystem::stepBreakdown(Simulation& sim, Encounter& e, const EncounterInput& in, float dt)
{
    PedestrianSystem& peds = sim.pedestrians();
    Pedestrian* d = e.victim ? peds.find(e.victim) : nullptr;
    if (!d || d->wounds.dead || (!d->hidden && knockedDown(*d))) {
        finish(sim, e, e.teoNear ? Outcome::Ignored : Outcome::Missed, "");
        return;
    }
    switch (e.phase) {
    case 0: {
        e.at = d->position;
        const float dist = flat(in.feet, d->position);
        stopAndFace(*d, in.feet);
        d->orders.action = dist < 35.0f ? A::Talk : A::None;
        if (dist < 30.0f && e.held == 0.0f) {
            e.held = 1.0f;
            say(sim, e, d->id, "driver", "wave", true);
        }
        if (dist < 9.0f && e.held == 1.0f) {
            e.held = 2.0f;
            say(sim, e, d->id, "driver", "ask");
        }
        if (in.driving && dist < 10.0f && in.carSpeed < 2.5f) {
            setPrompt("Give them a lift to a gas station", "");
            if (in.act && !m_holdUsed) {
                m_holdUsed = true;
                e.teoInvolved = true;
                d->hidden = true; // in Teo's passenger seat
                e.route = true;
                e.phase = 1;
                e.t = 0.0f;
                e.held = 0.0f;
            }
        } else if (in.onFoot && dist < 2.4f) {
            const bool phone = era::mobileCalls(sim.today / 10000);
            setPrompt("", phone ? "Take their phone" : "Take their billfold");
            if (m_holdProgress >= 1.0f && !m_holdUsed) {
                m_holdUsed = true;
                Random rng(mixHash(m_seed, e.id * 7u));
                say(sim, e, d->id, "driver", "robbed", true);
                teoCrime(sim, e, d->position, phone ? "a man stole a stranded driver's phone" : "a man robbed a stranded driver");
                finish(sim, e, Outcome::Exploited, phone ? "Took their phone" : "Took their billfold", 60 + 10 * rng.range(0, 8));
                return;
            }
        }
        if (e.held >= 2.0f && dist > 60.0f) {
            say(sim, e, d->id, "driver", "left", true);
            finish(sim, e, Outcome::Ignored, "");
        }
        break;
    }
    case 1: { // riding along
        if (in.car) {
            d->position = in.car->current.position;
            e.at = d->position;
        }
        if (!in.driving) {
            // Teo got out short of the station: they get out too.
            d->hidden = false;
            d->position = in.feet + glm::vec3(1.0f, 0.0f, 0.0f);
            say(sim, e, d->id, "driver", "left");
            finish(sim, e, Outcome::Ignored, "");
            return;
        }
        e.held += dt;
        if (e.held > 14.0f) {
            e.held = 0.0f;
            say(sim, e, d->id, "driver", "ride");
        }
        if (glm::length(xz(e.at) - e.goal) < 22.0f && in.carSpeed < 2.0f) {
            // There: out the passenger side.
            const glm::vec3 fw = in.car->current.rotation * glm::vec3(0, 0, 1);
            const glm::vec2 right = rightOf(glm::normalize(glm::vec2(fw.x, fw.z) + glm::vec2(1e-4f, 0.0f)));
            d->hidden = false;
            const glm::vec2 out = xz(in.car->current.position) + right * 1.6f;
            d->position = glm::vec3(out.x, peds.groundHeight(sim.world(), out), out.y);
            stopAndFace(*d, in.car->current.position);
            Random rng(mixHash(m_seed, e.id * 11u));
            const int cash = 20 + 10 * rng.range(0, 6);
            say(sim, e, d->id, "driver", "thanks");
            finish(sim, e, Outcome::Helped, "Gave a stranded driver a lift: $" + std::to_string(cash), cash);
        }
        break;
    }
    default:
        break;
    }
}

// ---- Foot chase ------------------------------------------------------------------------
// 0 the runner comes past Teo with an officer behind; 1 he's down: the officer cuffs him; 2 the officer's down (Teo).

bool EncounterSystem::startFootChase(Simulation& sim, Encounter& e, const EncounterInput& in, uint64_t seed)
{
    // Where they come from: down a sidewalk somebody's walking on, 60-100 m off.
    Pedestrian* anchor = pickWalker(sim, in, 55.0f, 100.0f, seed);
    if (!anchor)
        return false;
    Random rng(seed ^ 0xf007);
    const glm::vec3 from = anchor->position;
    const glm::vec2 toTeo = glm::normalize(xz(in.feet - from));
    Pedestrian* r = sim.pedestrians().spawnResponder(sim.world(), Pedestrian::Role::Civilian, rng.range(0, kCivilianLooks - 1), from,
                                                     yawOf(toTeo), 0);
    if (!r)
        return false;
    e.culprit = r->id;
    const glm::vec2 back = xz(from) - toTeo * 11.0f;
    Pedestrian* cop = sim.pedestrians().spawnResponder(sim.world(), Pedestrian::Role::Officer,
                                                       responderLook(rng.chance(0.7f) ? ResponderLook::OfficerMale : ResponderLook::OfficerFemale),
                                                       glm::vec3(back.x, from.y, back.y), yawOf(toTeo), 0);
    if (!cop)
        return false;
    e.helper = cop->id;
    // Past Teo, a little to one side, and on.
    e.goal = xz(in.feet) + toTeo * 45.0f + rightOf(toTeo) * (rng.chance(0.5f) ? 2.5f : -2.5f);
    goTo(*r, e.goal, 5.3f, 1.0f);
    goTo(*cop, xz(r->position), 5.0f, 1.0f);
    e.at = from;
    return true;
}

void EncounterSystem::stepFootChase(Simulation& sim, Encounter& e, const EncounterInput& in, float dt)
{
    PedestrianSystem& peds = sim.pedestrians();
    Pedestrian* r = e.culprit ? peds.find(e.culprit) : nullptr;
    Pedestrian* cop = e.helper ? peds.find(e.helper) : nullptr;
    if (!r || !cop) {
        finish(sim, e, Outcome::Missed, "");
        return;
    }
    e.at = r->position;
    switch (e.phase) {
    case 0: {
        if (cop->hurtByPlayer || (knockedDown(*cop) && flat(cop->position, in.feet) < 4.0f)) {
            // Teo took the cop down: the runner's away.
            e.teoInvolved = true;
            e.phase = 2;
            e.t = 0.0f;
            if (upright(*r)) {
                say(sim, e, r->id, "runner", "free", true);
                if (r->state == S::Responding)
                    peds.flee(sim.world(), *r, cop->position);
            }
            break;
        }
        if (knockedDown(*r)) {
            e.teoInvolved = e.teoInvolved || flat(r->position, in.feet) < 8.0f || r->hurtByPlayer;
            e.phase = 1;
            e.t = 0.0f;
            if (!r->wounds.dead)
                say(sim, e, r->id, "runner", "caught");
            break;
        }
        // The runner: to the point past Teo, then away from the officer, sidewalk by sidewalk.
        if (r->state == S::Responding && r->atGoal())
            peds.flee(sim.world(), *r, cop->position);
        if (r->state != S::Responding)
            keepRunning(*r, cop->position);
        if (upright(*cop))
            goTo(*cop, xz(r->position), 5.0f, 1.0f);
        if ((e.t > 0.4f && e.t < 0.4f + dt * 1.5f) || (e.t > 7.0f && e.t < 7.0f + dt * 1.5f))
            say(sim, e, cop->id, "officer", "shout", true);
        if (e.t > 2.5f && e.t < 2.5f + dt * 1.5f)
            say(sim, e, r->id, "runner", "run", true);
        if (flat(r->position, cop->position) > 70.0f || e.t > 55.0f) {
            say(sim, e, cop->id, "officer", "lost");
            stopAndFace(*cop, r->position);
            cop->orders.action = A::Radio;
            finish(sim, e, e.teoNear ? Outcome::Ignored : Outcome::Missed, "");
        }
        break;
    }
    case 1: { // the runner's down: the officer arrives and cuffs him
        if (upright(*cop)) {
            goTo(*cop, xz(r->bones[0].position), 3.5f, 0.9f);
            if (cop->atGoal()) {
                stopAndFace(*cop, r->bones[0].position);
                cop->orders.action = A::Cuff;
                e.held += dt;
            }
        }
        // Keep the runner down while he's cuffed (back up, he'd only run again).
        if (r->state == S::GettingUp || r->state == S::Fleeing || r->state == S::Startled) {
            stage(*r);
            stopAndFace(*r, cop->position);
            r->orders.action = A::None;
        }
        if (e.held > 3.0f) {
            say(sim, e, cop->id, "officer", "thanks");
            cop->orders.action = A::None;
            // The pair walk off together, out of the story.
            if (r->state == S::Responding || r->state == S::Down) {
                stage(*r);
                goTo(*r, xz(cop->position) + facing(cop->yaw) * 120.0f, 1.2f);
            }
            finish(sim, e, e.teoInvolved ? Outcome::Helped : Outcome::Missed, e.teoInvolved ? std::string("You helped the police stop a runner") : "");
        }
        if (e.t > 25.0f)
            finish(sim, e, e.teoInvolved ? Outcome::Helped : Outcome::Missed, "");
        break;
    }
    case 2: { // Teo dropped the officer
        if (r->state != S::Responding)
            keepRunning(*r, cop->position);
        if (upright(*cop) && e.t > 1.0f) {
            say(sim, e, cop->id, "officer", "hindered", true);
            finish(sim, e, Outcome::Exploited, "Let the runner get away");
        }
        if (e.t > 12.0f)
            finish(sim, e, Outcome::Exploited, "Let the runner get away");
        break;
    }
    default:
        break;
    }
}

// ---- Saving ----------------------------------------------------------------------------

void EncounterSystem::save(std::ostream& out) const
{
    out << "encounters " << m_tally.started << " " << m_tally.goodwill << "\n";
    for (int k = 0; k < kKinds; ++k) {
        out << "encounter " << kindInfo(Kind(k)).id;
        for (int o = 0; o < int(Outcome::Count); ++o)
            out << " " << m_tally.outcomes[size_t(k)][size_t(o)];
        out << "\n";
    }
}

bool EncounterSystem::loadLine(const std::string& line)
{
    std::istringstream s(line);
    std::string what;
    s >> what;
    if (what == "encounters") {
        s >> m_tally.started >> m_tally.goodwill;
        return true;
    }
    if (what == "encounter") {
        std::string id;
        s >> id;
        const Kind k = kindFromName(id);
        if (k == Kind::Count)
            return true;
        for (int o = 0; o < int(Outcome::Count); ++o)
            s >> m_tally.outcomes[size_t(k)][size_t(o)];
        return true;
    }
    return false;
}

} // namespace sandbox::encounters
