// Excavators anyone can climb into and drive (city/CityServices.h).
//
// The machines on the building sites (ConstructionCrews.cpp) dig on their own;
// the player can climb into one (Simulation's excavator ride) and work it:
//
//   the left lever's fore-and-aft moves the arm (the boom: folded to near
//   vertical in about three seconds, 27 degrees a second at full lever, the
//   stick and bucket riding up with it as one chain), its sideways throw slews
//   the house on the tracks; the right bumper curls the bucket in, the left
//   one opens it; the tracks drive and counter-rotate.
//
// Every move ramps in and out through the spools (no jerk), and the arm slows
// itself before each end of its rams (no overshoot, no bang on the stops). The
// teeth bite into the ground: curl the bucket while it's in the dirt and it
// fills; open it and the earth drops in a heap where the bucket is.
//
// A machine the player has been in stays exactly as they left it, arm and all,
// for when they climb back in. One set down by its crew (or parked by hand)
// lowers its bucket to the ground, as operators leave them.

#include "CityServices.h"

#include "../World.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox::city {

namespace {

// The cab door's outside, at the bottom of its opening, in the house's frame (+X the
// machine's left: the cab sits front left, as on a real one).
constexpr glm::vec3 kDoorOutside{1.55f, 0.0f, 0.62f};

// How fast a lever can ask for `cmd` of `speed` given how much travel is left before a
// stop at each end: never faster than the spools can stop it in (v^2 = 2 a d).
float leverRate(float rate, float cmd, float speed, float accel, float pos, float lo, float hi, float dt)
{
    float want = std::clamp(cmd, -1.0f, 1.0f) * speed;
    want = std::min(want, std::sqrt(2.0f * accel * std::max(hi - pos, 0.0f)));
    want = std::max(want, -std::sqrt(2.0f * accel * std::max(pos - lo, 0.0f)));
    return rate + std::clamp(want - rate, -accel * dt, accel * dt);
}

float approachValue(float v, float to, float step) { return v < to ? std::min(to, v + step) : std::max(to, v - step); }

glm::vec2 flat(const glm::vec3& p) { return {p.x, p.z}; }

} // namespace

glm::quat CityServices::excavatorHouse(const Excavator& e) { return glm::angleAxis(e.yaw + e.swing, glm::vec3(0, 1, 0)); }

Excavator* CityServices::excavator(uint32_t id)
{
    for (Excavator& e : m_excavators)
        if (e.id == id)
            return &e;
    return nullptr;
}

const Excavator* CityServices::excavator(uint32_t id) const
{
    for (const Excavator& e : m_excavators)
        if (e.id == id)
            return &e;
    return nullptr;
}

uint32_t CityServices::parkExcavator(const World& w, glm::vec2 position, float yaw)
{
    Excavator e;
    e.id = m_nextExcavator++;
    e.parked = true;
    e.position = position;
    e.yaw = yaw;
    e.ground = w.groundHeight(position);
    e.dumpAt = position + glm::vec2(std::cos(yaw), -std::sin(yaw)) * 6.0f;
    m_excavators.push_back(e);
    settleExcavator(w, m_excavators.back(), 100.0f); // set down already, bucket on the ground
    return e.id;
}

void CityServices::settleExcavator(const World& w, Excavator& e, float dt)
{
    // The stick hanging a little forward of plumb, the bucket flat on its back plate,
    // and the boom wherever puts the teeth on the ground in front.
    const ExcavatorShape shape;
    const float stickAbs = -1.35f, bucketAbs = -0.1f;
    const glm::quat house = excavatorHouse(e);
    float boom = 0.2f;
    for (int it = 0; it < 3; ++it) {
        const float z = shape.footZ + shape.boomLen * std::cos(boom) + shape.stickLen * std::cos(stickAbs) + shape.bucketLen * std::cos(bucketAbs);
        const glm::vec3 teeth = glm::vec3(e.position.x, 0.0f, e.position.y) + house * glm::vec3(0.0f, 0.0f, z);
        const float rise = w.groundHeight({teeth.x, teeth.z}) - e.ground + 0.03f;
        const float s = (rise - shape.footY - shape.stickLen * std::sin(stickAbs) - shape.bucketLen * std::sin(bucketAbs)) / shape.boomLen;
        boom = std::asin(std::clamp(s, -0.6f, 0.9f));
    }
    const float step = dt * 0.35f; // (gently: an operator letting it down)
    e.boom = approachValue(e.boom, boom, step);
    e.stick = approachValue(e.stick, stickAbs, step * 1.3f);
    e.bucket = approachValue(e.bucket, bucketAbs, step * 2.0f);
    e.boomRate = e.stickRate = e.bucketRate = e.swingRate = 0.0f;
    e.speed = e.turn = 0.0f;
    e.engine = approachValue(e.engine, 0.0f, dt);
}

uint32_t CityServices::excavatorAtDoor(glm::vec3 feet, float reach) const
{
    uint32_t best = 0;
    float bestD = reach;
    for (const Excavator& e : m_excavators) {
        if (e.operated)
            continue;
        const glm::vec3 door = excavatorBase(e) + excavatorHouse(e) * kDoorOutside;
        const float d = glm::length(flat(door) - flat(feet));
        if (d < bestD && std::abs(feet.y - e.ground) < 2.5f) {
            bestD = d;
            best = e.id;
        }
    }
    return best;
}

void CityServices::takeExcavator(uint32_t id)
{
    Excavator* e = excavator(id);
    if (!e)
        return;
    // Off the site's books: the site waits (the five-minute timer marks its dig done if it must).
    if (e->site) {
        e->from = e->site;
        e->site = 0;
    }
    e->truck = 0;
    e->phase = Excavator::Phase::Idle;
    e->operated = true;
    e->kept = true;
    e->parked = false;
}

void CityServices::leaveExcavator(uint32_t id)
{
    Excavator* e = excavator(id);
    if (!e)
        return;
    e->operated = false;
    // Levers let go: everything stops where it is (the spools close, the brakes hold).
    e->boomRate = e->stickRate = e->bucketRate = e->swingRate = 0.0f;
    e->speed = e->turn = 0.0f;
}

void CityServices::operateExcavator(const World& w, uint32_t id, const ExcavatorControls& in, float dt)
{
    Excavator* ep = excavator(id);
    if (!ep || dt <= 0.0f)
        return;
    Excavator& e = *ep;
    const ExcavatorLimits& L = m_exLimits;
    const ExcavatorShape shape;

    // The ground: the teeth bite in (a bite at most), the bucket's pivot and the arm don't go under.
    auto depths = [&](const Excavator& x, float& teethDepth, float& pivotDepth, glm::vec3& teethWorld) {
        glm::vec3 foot, boomTip, stickTip, teeth;
        excavatorJoints(shape, x, foot, boomTip, stickTip, teeth);
        const glm::vec3 base = excavatorBase(x);
        const glm::quat tracks = glm::angleAxis(x.yaw, glm::vec3(0, 1, 0));
        teethWorld = base + tracks * teeth;
        const glm::vec3 pivot = base + tracks * stickTip;
        teethDepth = w.groundHeight(flat(teethWorld)) - teethWorld.y;
        pivotDepth = w.groundHeight(flat(pivot)) - pivot.y;
    };
    float tNow, pNow;
    glm::vec3 teethNow;
    depths(e, tNow, pNow, teethNow);
    // Each ram in turn: a move that would drive the teeth deeper than a bite (or the bucket's pivot
    // into the ground) stalls there, the relief valve blowing; the others carry on. The boom pushes
    // the teeth in a bite at most; dragging the stick and curling the bucket through the dirt dig deeper.
    auto stalls = [&](float& rate, float biteLimit) {
        float t, p;
        glm::vec3 tw;
        depths(e, t, p, tw);
        if ((t > biteLimit && t > tNow + 1e-4f) || (p > 0.45f && p > pNow + 1e-4f)) {
            rate *= 0.2f;
            return true;
        }
        tNow = t;
        pNow = p;
        teethNow = tw;
        return false;
    };

    // The arm: the boom carries the stick and bucket with it, the stick carries the bucket.
    e.boomRate = leverRate(e.boomRate, in.boom, L.boomSpeed, L.accel, e.boom, L.boomMin, L.boomMax, dt);
    float db = e.boomRate * dt;
    if (e.boom + db > L.boomMax || e.boom + db < L.boomMin) {
        db = std::clamp(e.boom + db, L.boomMin, L.boomMax) - e.boom;
        e.boomRate = 0.0f;
    }
    e.boom += db;
    e.stick += db;
    e.bucket += db;
    if (stalls(e.boomRate, 0.8f)) {
        e.boom -= db;
        e.stick -= db;
        e.bucket -= db;
    }
    const float stickRel = e.stick - e.boom;
    e.stickRate = leverRate(e.stickRate, in.stick, L.stickSpeed, L.accel, stickRel, L.stickMin, L.stickMax, dt);
    float ds = e.stickRate * dt;
    if (stickRel + ds > L.stickMax || stickRel + ds < L.stickMin) {
        ds = std::clamp(stickRel + ds, L.stickMin, L.stickMax) - stickRel;
        e.stickRate = 0.0f;
    }
    e.stick += ds;
    e.bucket += ds;
    if (stalls(e.stickRate, 1.1f)) { // (dragging the stick in through the dirt digs a little deeper)
        e.stick -= ds;
        e.bucket -= ds;
    }
    const float bucketRel = e.bucket - e.stick;
    e.bucketRate = leverRate(e.bucketRate, in.bucket, L.bucketSpeed, L.accel * 1.4f, bucketRel, L.bucketMin, L.bucketMax, dt);
    float dk = e.bucketRate * dt;
    if (bucketRel + dk > L.bucketMax || bucketRel + dk < L.bucketMin) {
        dk = std::clamp(bucketRel + dk, L.bucketMin, L.bucketMax) - bucketRel;
        e.bucketRate = 0.0f;
    }
    const float depthBeforeCurl = tNow;
    e.bucket += dk;
    if (stalls(e.bucketRate, 1.2f)) { // (and so does curling the bucket through it)
        e.bucket -= dk;
        dk = 0.0f;
    }
    // The house: round and round as long as you hold it (a slewing ring has no stops).
    e.swingRate = leverRate(e.swingRate, in.slew, L.slewSpeed, L.accel * 0.6f, 0.0f, -1e9f, 1e9f, dt);
    e.swing += e.swingRate * dt;
    if (e.swing > 3.14159265f)
        e.swing -= 6.2831853f;
    if (e.swing < -3.14159265f)
        e.swing += 6.2831853f;
    depths(e, tNow, pNow, teethNow);

    // Digging: curling the bucket while its teeth are in the dirt fills it.
    const float bite = std::max(depthBeforeCurl, tNow);
    e.bite = tNow;
    e.digging = bite > 0.04f && (std::abs(dk) > 1e-4f || std::abs(ds) > 1e-4f || std::abs(db) > 1e-4f);
    if (bite > 0.04f && dk > 0.0f)
        e.load = std::min(1.0f, e.load + dk * std::min(1.0f, bite / 0.2f) / 1.0f);
    // Dumping: opened past about half way with earth in it, it pours out under the bucket.
    if (e.load > 0.0f && dk < 0.0f && (e.bucket - e.stick) < 1.1f) {
        const float spill = std::min(e.load, -dk / 0.7f);
        e.load -= spill;
        const glm::vec2 at = flat(teethNow);
        SpoilHeap* heap = nullptr;
        for (SpoilHeap& h : m_spoil)
            if (glm::length(h.position - at) < 2.2f)
                heap = &h;
        if (!heap) {
            if (m_spoil.size() >= 40)
                m_spoil.erase(m_spoil.begin());
            m_spoil.push_back({at, 0.0f});
            heap = &m_spoil.back();
        }
        heap->position = glm::mix(heap->position, at, spill / std::max(heap->size + spill, 0.01f));
        heap->size += spill;
    }

    // The tracks: they drive and counter-rotate; something solid in the way stops them.
    float want = std::clamp(in.tracks, -1.0f, 1.0f) * L.trackSpeed;
    if ((in.blockedAhead && want > 0.0f) || (in.blockedBehind && want < 0.0f))
        want = 0.0f;
    e.speed = approachValue(e.speed, want, dt * 1.3f);
    if ((in.blockedAhead && e.speed > 0.0f) || (in.blockedBehind && e.speed < 0.0f))
        e.speed = 0.0f;
    e.turn = approachValue(e.turn, std::clamp(in.turn, -1.0f, 1.0f) * L.turnSpeed, dt * 0.9f);
    e.yaw += e.turn * dt;
    const glm::vec2 fwd(std::sin(e.yaw), std::cos(e.yaw));
    e.position += fwd * (e.speed * dt);
    e.ground = w.groundHeight(e.position);
    const float half = 1.19f; // half the track gauge
    e.trackL += (e.speed - e.turn * half) * dt;
    e.trackR += (e.speed + e.turn * half) * dt;

    // The governor: idling, it loafs; working the levers or the tracks, it pulls.
    const float work = std::abs(e.boomRate) / L.boomSpeed + std::abs(e.stickRate) / L.stickSpeed + std::abs(e.bucketRate) / L.bucketSpeed +
                       std::abs(e.swingRate) / L.slewSpeed + std::abs(e.speed) / L.trackSpeed + std::abs(e.turn) / L.turnSpeed;
    e.engine = approachValue(e.engine, std::clamp(0.15f + work * 0.45f, 0.0f, 1.0f), dt * 1.5f);
}

} // namespace sandbox::city
