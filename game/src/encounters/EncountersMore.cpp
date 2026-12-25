// More street events (E2, see Encounters.h): a shoplifter out of a shop
// door, a drunk at closing time who needs a ride home, a lost tourist, a car
// burning with its driver still in it, and a valet who hands Teo the wrong
// keys. Each has a way to help (tap E) and a way to take advantage (hold E).

#include "encounters/Encounters.h"

#include "Cars.h"
#include "Pedestrians.h"
#include "Random.h"
#include "Simulation.h"
#include "Streets.h"
#include "World.h"
#include "encounters/EncounterUtil.h"
#include "services/Services.h"
#include "timetravel/Era.h"

#include <redline/physics/Vehicle.h>

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <string>

namespace sandbox::encounters {

using namespace detail;

namespace {

// A sidewalk spot `minD`..`maxD` from `from` on a city block with lots (somebody's front door).
bool homeSpot(const World& w, glm::vec2 from, float minD, float maxD, uint64_t seed, glm::vec2& out)
{
    Random rng(seed);
    for (int tries = 0; tries < 24; ++tries) {
        const float a = rng.range(0.0f, 6.2832f), d = rng.range(minD, maxD);
        const glm::vec2 p = from + glm::vec2(std::sin(a), std::cos(a)) * d;
        const int bx = w.blockX(p.x), bz = w.blockZ(p.y);
        if (w.planBlock(bx, bz).lots.empty())
            continue;
        out = w.blockMin(bx, bz) + glm::vec2(1.5f);
        return true;
    }
    return false;
}

const Car* carById(Simulation& sim, uint32_t id)
{
    for (const auto& c : sim.cars().cars())
        if (c->id == id)
            return c.get();
    return nullptr;
}

glm::vec2 carForward(const Car& c)
{
    const glm::vec3 fw = c.current.rotation * glm::vec3(0, 0, 1);
    return glm::normalize(glm::vec2(fw.x, fw.z) + glm::vec2(1e-4f, 0.0f));
}

} // namespace

Car* EncounterSystem::pickParkedCar(Simulation& sim, const EncounterInput& in, float minD, float maxD, uint64_t seed)
{
    Car* best = nullptr;
    float bestScore = -1e9f;
    Random rng(seed);
    for (const auto& c : sim.cars().cars()) {
        if (c->traffic || c->keep || c->driven || (sim.playerCar() && c.get() == sim.playerCar()) || c->damage > 0.1f || !c->vehicle)
            continue;
        if (c->id == sim.cars().lastCarId || sim.services().burning(c->id))
            continue;
        const float d = flat(c->current.position, in.feet);
        if (d < minD || d > maxD)
            continue;
        const float score = glm::dot(glm::normalize(xz(c->current.position - in.feet)), in.cameraForward) + rng.unit() * 0.5f;
        if (score > bestScore) {
            bestScore = score;
            best = c.get();
        }
    }
    return best;
}

// ---- Shoplifter ------------------------------------------------------------------------
// Played by stepPurseSnatch from its phase 1: he's out of the door and running, arms full,
// the clerk after him. Caught, he drops it all; Teo can carry it back to the clerk or keep it.

bool EncounterSystem::startShoplifter(Simulation& sim, Encounter& e, const EncounterInput& in, uint64_t seed)
{
    Pedestrian* anchor = pickWalker(sim, in, 30.0f, 75.0f, seed);
    if (!anchor)
        return false;
    Random rng(seed ^ 0x5409);
    const glm::vec3 from = anchor->position;
    const glm::vec2 toTeo = glm::normalize(xz(in.feet - from) + glm::vec2(1e-4f, 0.0f));
    // The clerk, a few steps behind him (on the far side from Teo, so he runs Teo's way).
    const glm::vec2 back = xz(from) - toTeo * 4.0f;
    Pedestrian* clerk = sim.pedestrians().spawnResponder(sim.world(), Pedestrian::Role::Civilian, rng.range(0, kCivilianLooks - 1),
                                                         glm::vec3(back.x, from.y, back.y), yawOf(toTeo), 0);
    if (!clerk)
        return false;
    e.victim = clerk->id;
    Pedestrian* t = sim.pedestrians().spawnResponder(sim.world(), Pedestrian::Role::Civilian, rng.range(0, kCivilianLooks - 1), from,
                                                     yawOf(toTeo), 0);
    if (!t)
        return false;
    t->walkSpeed = std::min(t->walkSpeed, 1.32f); // catchable on a sprint
    e.culprit = t->id;
    Loot l;
    l.item = Loot::Item::Goods;
    l.encounter = e.id;
    l.cash = 40 + 10 * rng.range(0, 20); // what it'd fetch
    l.position = t->position + glm::vec3(0.0f, 0.9f, 0.0f);
    m_loot.push_back(l);
    e.loot = uint32_t(m_loot.size());
    e.at = from;
    e.phase = 1; // already running
    sim.pedestrians().flee(sim.world(), *t, clerk->position);
    stopAndFace(*clerk, t->position);
    clerk->orders.action = A::Talk;
    say(sim, e, clerk->id, "victim", "victim_shout", true);
    sim.pedestrians().shock(Shock::Running, t->position, t->id);
    return true;
}

// ---- A drunk who needs a ride ----------------------------------------------------------
// 0 weaving up the sidewalk, calling out; 1 riding with Teo; (out at home, or left behind).

bool EncounterSystem::startDrunkRide(Simulation& sim, Encounter& e, const EncounterInput& in, uint64_t seed)
{
    Pedestrian* d = pickWalker(sim, in, 20.0f, 70.0f, seed);
    if (!d)
        return false;
    glm::vec2 home;
    if (!homeSpot(sim.world(), xz(d->position), 350.0f, 950.0f, seed ^ 0x40e, home))
        return false;
    stage(*d);
    d->style = motion::Gait::Drunk;
    d->walkSpeed = std::min(d->walkSpeed, 0.85f);
    e.victim = d->id;
    e.victimWasWalker = true;
    e.at = d->position;
    e.goal = home;
    return true;
}

void EncounterSystem::stepDrunkRide(Simulation& sim, Encounter& e, const EncounterInput& in, float dt)
{
    PedestrianSystem& peds = sim.pedestrians();
    Pedestrian* d = e.victim ? peds.find(e.victim) : nullptr;
    if (!d || d->wounds.dead || (!d->hidden && knockedDown(*d) && e.phase == 0 && e.t > 1.0f)) {
        finish(sim, e, e.teoNear ? Outcome::Ignored : Outcome::Missed, "");
        return;
    }
    switch (e.phase) {
    case 0: {
        e.at = d->position;
        const float dist = flat(in.feet, d->position);
        // Weaving over to him once he's seen him.
        if (dist < 40.0f && dist > 3.0f)
            goTo(*d, xz(in.feet), 0.8f, 2.6f);
        else
            stopAndFace(*d, in.feet);
        if (dist < 26.0f && e.held == 0.0f) {
            e.held = 1.0f;
            say(sim, e, d->id, "drunk", "hail", true);
        }
        if (dist < 9.0f && e.held == 1.0f) {
            e.held = 2.0f;
            say(sim, e, d->id, "drunk", "ask");
        }
        if (in.driving && dist < 10.0f && in.carSpeed < 2.5f) {
            setPrompt("Drive them home", "");
            if (in.act && !m_holdUsed) {
                m_holdUsed = true;
                e.teoInvolved = true;
                d->hidden = true; // slumped in the passenger seat
                e.phase = 1;
                e.t = 0.0f;
                e.held = 0.0f;
                e.route = true;
            }
        } else if (in.onFoot && dist < 2.4f) {
            setPrompt("", "Lift their wallet");
            if (m_holdProgress >= 1.0f && !m_holdUsed) {
                m_holdUsed = true;
                Random rng(mixHash(m_seed, e.id * 19u));
                const int cash = 20 + 10 * rng.range(0, 10);
                // Mostly they don't notice. Sometimes they do, slowly.
                if (rng.chance(0.35f)) {
                    say(sim, e, d->id, "drunk", "robbed", true);
                    teoCrime(sim, e, d->position, "a man picked a drunk's pocket");
                }
                finish(sim, e, Outcome::Exploited, "Lifted a drunk's wallet ($" + std::to_string(cash) + ")", cash);
                return;
            }
        }
        if (e.held >= 2.0f && dist > 70.0f) {
            say(sim, e, d->id, "drunk", "left", true);
            finish(sim, e, Outcome::Ignored, "");
        }
        break;
    }
    case 1: { // in the car
        if (in.car) {
            d->position = in.car->current.position;
            e.at = d->position;
        }
        if (!in.driving) {
            // Out short of home: they wander off.
            d->hidden = false;
            d->position = in.feet + glm::vec3(1.0f, 0.0f, 0.0f);
            e.route = false;
            say(sim, e, d->id, "drunk", "left");
            finish(sim, e, Outcome::Ignored, "");
            return;
        }
        e.held += dt;
        if (e.held > 12.0f) {
            e.held = 0.0f;
            say(sim, e, d->id, "drunk", e.t > 20.0f && e.t < 35.0f ? "sick" : "ride");
        }
        if (glm::length(xz(e.at) - e.goal) < 22.0f && in.carSpeed < 2.0f) {
            const glm::vec2 right = rightOf(carForward(*in.car));
            const glm::vec2 out = xz(in.car->current.position) + right * 1.6f;
            d->hidden = false;
            d->position = glm::vec3(out.x, peds.groundHeight(sim.world(), out), out.y);
            stopAndFace(*d, in.car->current.position);
            e.route = false;
            Random rng(mixHash(m_seed, e.id * 23u));
            const int cash = 15 + 5 * rng.range(0, 9);
            say(sim, e, d->id, "drunk", "thanks");
            finish(sim, e, Outcome::Helped, "Got a drunk home safe: $" + std::to_string(cash), cash);
        }
        break;
    }
    default:
        break;
    }
}

// ---- A lost tourist --------------------------------------------------------------------
// 0 with the map out, asking; 1 following Teo to the landmark; (there, or given up).

bool EncounterSystem::startLostTourist(Simulation& sim, Encounter& e, const EncounterInput& in, uint64_t seed)
{
    // Where they're trying to get to: a landmark a walk away.
    const World& w = sim.world();
    const LandmarkPlacement* best = nullptr;
    float bestD = 1e30f;
    for (const LandmarkPlacement& l : w.landmarks()) {
        const float d = glm::length((l.min + l.max) * 0.5f - xz(in.feet));
        if (d > 250.0f && d < 1500.0f && d < bestD && l.id != LandmarkId::KaskawPoint) {
            bestD = d;
            best = &l;
        }
    }
    if (!best)
        return false;
    Pedestrian* t = pickWalker(sim, in, 18.0f, 60.0f, seed);
    if (!t)
        return false;
    stage(*t);
    e.victim = t->id;
    e.victimWasWalker = true;
    e.at = t->position;
    e.goal = (best->min + best->max) * 0.5f;
    e.reach = 0.5f * glm::length(best->max - best->min) + 30.0f; // how close counts as "there"
    t->activity = era::texting(sim.today / 10000) ? motion::Activity::PhoneText : motion::Activity::Listen; // the map's on the phone
    return true;
}

void EncounterSystem::stepLostTourist(Simulation& sim, Encounter& e, const EncounterInput& in, float dt)
{
    (void)dt;
    PedestrianSystem& peds = sim.pedestrians();
    Pedestrian* t = e.victim ? peds.find(e.victim) : nullptr;
    if (!t || !upright(*t)) {
        finish(sim, e, e.teoNear ? Outcome::Ignored : Outcome::Missed, "");
        return;
    }
    e.at = t->position;
    const float dist = flat(in.feet, t->position);
    switch (e.phase) {
    case 0: {
        stopAndFace(*t, dist < 30.0f ? in.feet : t->position + glm::vec3(facing(t->yaw).x, 0.0f, facing(t->yaw).y));
        if (dist < 10.0f && e.held == 0.0f) {
            e.held = 1.0f;
            t->activity = motion::Activity::None;
            t->orders.action = A::Talk;
            say(sim, e, t->id, "tourist", "ask");
        }
        if (in.onFoot && dist < 3.0f) {
            setPrompt("Show them the way", "Snatch their camera");
            if (in.act && !m_holdUsed) {
                m_holdUsed = true;
                e.teoInvolved = true;
                e.phase = 1;
                e.t = 0.0f;
                e.held = 0.0f;
                e.route = true;
                say(sim, e, t->id, "tourist", "follow");
            } else if (m_holdProgress >= 1.0f && !m_holdUsed) {
                m_holdUsed = true;
                Random rng(mixHash(m_seed, e.id * 29u));
                const int cash = 60 + 10 * rng.range(0, 14); // what a pawn shop gives for it
                say(sim, e, t->id, "tourist", "robbed", true);
                cue(Cue::Kind::Grab, t->position + glm::vec3(0, 1.2f, 0), 0.6f, false);
                teoCrime(sim, e, t->position, "a man snatched a tourist's camera");
                finish(sim, e, Outcome::Exploited, "Snatched a camera ($" + std::to_string(cash) + ")", cash);
                return;
            }
        }
        if (e.held >= 1.0f && dist > 60.0f) {
            say(sim, e, t->id, "tourist", "left");
            finish(sim, e, Outcome::Ignored, "");
        }
        break;
    }
    case 1: { // tagging along a couple of steps behind him
        if (dist > 2.6f) {
            const glm::vec2 to = glm::normalize(xz(in.feet - t->position) + glm::vec2(1e-4f, 0.0f));
            goTo(*t, xz(in.feet) - to * 1.8f, dist > 12.0f ? 3.2f : 1.7f, 1.2f);
        } else {
            stopAndFace(*t, in.feet);
        }
        e.held += dt;
        if (e.held > 16.0f && dist < 8.0f) {
            e.held = 0.0f;
            say(sim, e, t->id, "tourist", "follow");
        }
        // Lost him (or he drove off): they give up.
        if (dist > 45.0f && e.t > 4.0f) {
            e.apart += dt;
            if (e.apart > 20.0f) {
                e.route = false;
                say(sim, e, t->id, "tourist", "left");
                finish(sim, e, Outcome::Ignored, "");
            }
        } else {
            e.apart = 0.0f;
        }
        if (glm::length(xz(t->position) - e.goal) < e.reach && dist < 12.0f) {
            Random rng(mixHash(m_seed, e.id * 31u));
            const int cash = 5 + 5 * rng.range(0, 4);
            e.route = false;
            stopAndFace(*t, in.feet);
            say(sim, e, t->id, "tourist", "thanks");
            finish(sim, e, Outcome::Helped, "Showed a tourist the way: $" + std::to_string(cash), cash);
        }
        break;
    }
    default:
        break;
    }
}

// ---- A car on fire, the driver still in it ---------------------------------------------
// 0 burning, the driver stuck; 1 Teo's at the door, hauling them out.

bool EncounterSystem::startCarFire(Simulation& sim, Encounter& e, const EncounterInput& in, uint64_t seed)
{
    Car* car = pickParkedCar(sim, in, 30.0f, 100.0f, seed);
    if (!car)
        return false;
    Random rng(seed ^ 0xf1e);
    const glm::vec2 f = carForward(*car), left = -rightOf(f);
    const glm::vec2 door = xz(car->current.position) + left * 1.2f + f * 0.2f;
    Pedestrian* d = sim.pedestrians().spawnResponder(sim.world(), Pedestrian::Role::Civilian, rng.range(0, kCivilianLooks - 1),
                                                     glm::vec3(door.x, car->current.position.y, door.y), yawOf(left), 0);
    if (!d)
        return false;
    d->hidden = true; // in the driver's seat, belt jammed
    e.victim = d->id;
    e.car = car->id;
    e.goal = door;
    e.at = car->current.position;
    car->keep = true;
    sim.services().igniteCar(*car, 4.0f); // smoke first, then flames
    // Somebody on the sidewalk sees it.
    if (Pedestrian* b = pickWalker(sim, in, 0.0f, 400.0f, seed ^ 0xb7)) {
        if (flat(b->position, car->current.position) < 30.0f) {
            stage(*b);
            e.helper = b->id;
            e.victimWasWalker = false;
        }
    }
    return true;
}

void EncounterSystem::stepCarFire(Simulation& sim, Encounter& e, const EncounterInput& in, float dt)
{
    (void)dt;
    PedestrianSystem& peds = sim.pedestrians();
    Pedestrian* d = e.victim ? peds.find(e.victim) : nullptr;
    const Car* car = carById(sim, e.car);
    const CarFire* fire = nullptr;
    for (const CarFire& f : sim.services().fires())
        if (f.carId == e.car)
            fire = &f;
    if (!d || !car) {
        finish(sim, e, e.teoNear ? Outcome::Ignored : Outcome::Missed, "");
        return;
    }
    e.at = car->current.position;
    const glm::vec2 f = carForward(*car), left = -rightOf(f);
    e.goal = xz(car->current.position) + left * 1.2f + f * 0.2f;
    const float dist = glm::length(xz(in.feet) - e.goal);
    Pedestrian* b = e.helper ? peds.find(e.helper) : nullptr;
    if (b && upright(*b)) {
        stopAndFace(*b, car->current.position);
        if (flat(b->position, car->current.position) < 9.0f)
            goTo(*b, xz(b->position) + glm::normalize(xz(b->position - car->current.position) + glm::vec2(1e-4f, 0.0f)) * 4.0f, 1.6f);
        if (e.phase == 0 && e.t > 3.0f && e.t < 3.0f + dt * 1.5f)
            say(sim, e, b->id, "bystander", "call", true);
    }
    const float heat = fire ? fire->intensity : 0.0f;
    const bool gone = fire && (fire->exploded || (heat > 0.92f && fire->burning > 40.0f));
    switch (e.phase) {
    case 0: {
        if (gone) {
            // Too late: the cabin's lost. Nobody comes out.
            peds.remove(d->id);
            e.victim = 0;
            finish(sim, e, e.teoNear ? Outcome::Ignored : Outcome::Missed, "");
            return;
        }
        // Banging on the glass when he's close enough to hear it.
        if (dist < 30.0f && std::fmod(e.t, 5.0f) < dt * 1.5f && e.t > 1.0f)
            say(sim, e, d->id, "driver", "trapped", true);
        if (in.onFoot && dist < 2.2f) {
            setPrompt("Pull them out", "Take their wallet");
            if (in.act && !m_holdUsed) {
                m_holdUsed = true;
                e.teoInvolved = true;
                e.phase = 1;
                e.t = 0.0f;
            } else if (m_holdProgress >= 1.0f && !m_holdUsed) {
                m_holdUsed = true;
                Random rng(mixHash(m_seed, e.id * 37u));
                const int cash = 20 + 10 * rng.range(0, 8);
                if (b && upright(*b))
                    say(sim, e, b->id, "bystander", "disgust", true);
                teoCrime(sim, e, car->current.position, "a man robbed a driver trapped in a burning car");
                e.teoInvolved = true;
                // (They're still in there.)
                finish(sim, e, Outcome::Exploited, "Took a trapped driver's wallet ($" + std::to_string(cash) + ")", cash);
                return;
            }
        }
        break;
    }
    case 1: { // the door wrenched open, the belt cut: out they come
        if (dist > 3.5f) {
            e.phase = 0; // he backed off
            break;
        }
        if (e.t > 1.6f) {
            const glm::vec2 out = e.goal + left * 1.4f;
            d->hidden = false;
            d->position = glm::vec3(out.x, peds.groundHeight(sim.world(), out), out.y);
            d->yaw = yawOf(left);
            peds.injure(*d, glm::vec3(left.x, 0.1f, left.y) * 0.8f, 0.3f); // they fold onto the pavement, coughing
            say(sim, e, d->id, "driver", "saved");
            if (b && upright(*b))
                say(sim, e, b->id, "bystander", "hero", true);
            finish(sim, e, Outcome::Helped, "You pulled someone out of a burning car");
        }
        break;
    }
    default:
        break;
    }
}

// ---- The valet's wrong keys ------------------------------------------------------------
// 0 the valet holding the keys out by the car; 1 Teo drove off in it.

bool EncounterSystem::startValet(Simulation& sim, Encounter& e, const EncounterInput& in, uint64_t seed)
{
    Car* car = pickParkedCar(sim, in, 20.0f, 70.0f, seed);
    if (!car)
        return false;
    Random rng(seed ^ 0xa1e7);
    const glm::vec2 f = carForward(*car), right = rightOf(f);
    const glm::vec2 spot = xz(car->current.position) + right * 1.9f + f * 0.6f; // on the kerb by the passenger door
    Pedestrian* v = sim.pedestrians().spawnResponder(sim.world(), Pedestrian::Role::Civilian, rng.range(0, kCivilianLooks - 1),
                                                     glm::vec3(spot.x, car->current.position.y, spot.y), yawOf(right), 0);
    if (!v)
        return false;
    e.helper = v->id; // the valet
    e.car = car->id;
    e.at = v->position;
    car->keep = true;
    return true;
}

void EncounterSystem::stepValet(Simulation& sim, Encounter& e, const EncounterInput& in, float dt)
{
    (void)dt;
    PedestrianSystem& peds = sim.pedestrians();
    Pedestrian* v = e.helper ? peds.find(e.helper) : nullptr;
    Car* car = nullptr;
    for (const auto& c : sim.cars().cars())
        if (c->id == e.car)
            car = c.get();
    if (!v || !car || (e.phase == 0 && !upright(*v))) {
        finish(sim, e, e.teoNear ? Outcome::Ignored : Outcome::Missed, "");
        return;
    }
    const float dist = flat(in.feet, v->position);
    switch (e.phase) {
    case 0: {
        e.at = v->position;
        if (dist < 12.0f) {
            stopAndFace(*v, in.feet);
            v->orders.action = A::Talk;
        }
        if (dist < 6.0f && e.held == 0.0f) {
            e.held = 1.0f;
            say(sim, e, v->id, "valet", "keys");
        }
        if (in.onFoot && dist < 2.4f && e.held >= 1.0f) {
            setPrompt("\"Not mine\"", "Take the keys");
            if (in.act && !m_holdUsed) {
                m_holdUsed = true;
                e.teoInvolved = true;
                say(sim, e, v->id, "valet", "honest");
                finish(sim, e, Outcome::Helped, "Told the valet they had the wrong guy");
                return;
            }
            if (m_holdProgress >= 1.0f && !m_holdUsed) {
                m_holdUsed = true;
                e.teoInvolved = true;
                v->orders.action = A::None;
                sim.putPlayerInCar(*car);
                e.phase = 1;
                e.t = 0.0f;
            }
        }
        if (e.held >= 1.0f && dist > 40.0f)
            finish(sim, e, Outcome::Ignored, "");
        break;
    }
    case 1: { // he's in someone else's car
        e.at = car->current.position;
        stopAndFace(*v, car->current.position);
        const bool inIt = sim.playerCar() == car;
        if (!inIt && flat(car->current.position, v->position) < 25.0f) {
            // Got straight back out: the valet takes the keys back, a bit confused.
            say(sim, e, v->id, "valet", "honest");
            finish(sim, e, Outcome::Helped, "Gave the keys back");
            return;
        }
        if (flat(car->current.position, v->position) > 60.0f || (!inIt && e.t > 5.0f)) {
            // The owner walks out to a gap at the kerb.
            Random rng(mixHash(m_seed, e.id * 41u));
            const glm::vec3 at = v->position + glm::vec3(facing(v->yaw + 1.6f).x, 0.0f, facing(v->yaw + 1.6f).y) * 2.0f;
            if (Pedestrian* o = peds.spawnResponder(sim.world(), Pedestrian::Role::Civilian, rng.range(0, kCivilianLooks - 1), at, v->yaw, 0)) {
                e.victim = o->id;
                stopAndFace(*o, car->current.position);
                say(sim, e, o->id, "owner", "stolen", true);
            }
            say(sim, e, v->id, "valet", "stolen");
            teoCrime(sim, e, v->position, "a man drove off in a car the valet handed him");
            car->keep = false;
            finish(sim, e, Outcome::Exploited, "Drove off in someone else's car");
        }
        break;
    }
    default:
        break;
    }
}

} // namespace sandbox::encounters
