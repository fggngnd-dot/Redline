#include "CityAudio.h"

#include "CityServices.h"
#include "../CarModels.h"
#include "../Simulation.h"

#include <redline/Audio.h>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox::city {

using redline::audio::ClipPtr;
using redline::audio::LoopVoice;
using redline::audio::OneShotVoice;
using redline::audio::SoundBank;

namespace {

float unit(uint32_t& s)
{
    s = s * 1664525u + 1013904223u;
    return float(s >> 8) / float(1u << 24);
}

// How loud a sound `reach` metres across is at `dist` (the same law as WorldAudio's).
float falloff(float dist, float reach)
{
    const float ref = std::max(2.0f, reach * 0.12f);
    return dist > reach ? 0.0f : 1.0f / (1.0f + (dist / ref) * (dist / ref) * 0.5f);
}

} // namespace

CityAudio::CityAudio(redline::audio::AudioDevice& device) : m_device(device)
{
    SoundBank& bank = SoundBank::shared();
    m_tip = bank.takes("city/cart_tip");
    m_brake = bank.takes("city/air_brake");
    m_bed = bank.takes("city/tow_bed");
    m_pothole = bank.takes("city/pothole");
    m_shovel = bank.takes("city/shovel");
    m_rat = bank.takes("city/rat");
    m_rubble = bank.takes("city/rubble_dump");
    m_shutter = bank.takes("city/camera_shutter");
    m_zip = bank.takes("city/body_bag_zip");
    m_lid = bank.takes("city/mailbox_lid");
    m_busDoor = bank.takes("city/bus_door");
    m_doorOpen = bank.takes("city/cab_door_open");
    m_doorShut = bank.takes("city/cab_door_shut");
    m_bells = bank.takes("city/paletero_bells");
    m_manholeLid = bank.takes("city/manhole_lid");
    m_logDrop = bank.takes("city/log_drop");
    auto make = [&](Loop& l, const char* name) {
        if (ClipPtr clip = bank.get(name)) {
            l.voice = std::make_shared<LoopVoice>(clip);
            l.voice->gain = 0.0f;
            m_device.add(l.voice);
        }
    };
    make(m_packer, "city/packer");
    make(m_brooms, "city/brooms");
    make(m_winch, "city/winch");
    make(m_beeper, "city/beeper");
    make(m_rake, "city/rake");
    make(m_hydraulic, "city/hydraulic");
    make(m_mixer, "city/mixer");
    make(m_mower, "city/mower");
    make(m_trimmer, "city/trimmer");
    make(m_blower, "city/blower");
    make(m_tune, "city/ice_cream_tune");
    make(m_wheels, "city/cart_wheels");
    make(m_generator, "city/generator");
    make(m_compressor, "city/compressor");
    make(m_newsRotor, "cars/helicopter");
    make(m_exEngine, "city/excavator_engine");
    make(m_exDig, "city/excavator_dig");
    make(m_exTracks, "city/excavator_tracks");
    make(m_chainsaw, "city/chainsaw");
    make(m_chainsaw2, "city/chainsaw");
    make(m_chipper, "city/chipper");
    make(m_pump, "city/trash_pump");
    if (m_chainsaw2.voice)
        m_chainsaw2.voice->pitch = 1.07f; // (the other saw, a little different)
}

float CityAudio::packerGain() const { return m_packer.level; }
float CityAudio::broomGain() const { return m_brooms.level; }
float CityAudio::winchGain() const { return m_winch.level; }
float CityAudio::beeperGain() const { return m_beeper.level; }
float CityAudio::rakeGain() const { return m_rake.level; }
float CityAudio::hydraulicGain() const { return m_hydraulic.level; }
float CityAudio::mixerGain() const { return m_mixer.level; }
float CityAudio::mowerGain() const { return m_mower.level; }
float CityAudio::trimmerGain() const { return m_trimmer.level; }
float CityAudio::blowerGain() const { return m_blower.level; }
float CityAudio::iceCreamTuneGain() const { return m_tune.level; }
float CityAudio::cartWheelsGain() const { return m_wheels.level; }
float CityAudio::generatorGain() const { return m_generator.level; }
float CityAudio::compressorGain() const { return m_compressor.level; }
float CityAudio::newsRotorGain() const { return m_newsRotor.level; }

void CityAudio::oneShot(const std::vector<ClipPtr>& takes, const glm::vec3& at, float gain, const glm::vec3& listener,
                        const glm::vec3& right, float reach)
{
    if (takes.empty())
        return;
    const glm::vec3 d = at - listener;
    const float dist = glm::length(d);
    const float g = gain * falloff(dist, reach);
    if (g < 0.004f)
        return;
    OneShotVoice::Params p;
    p.gain = g;
    p.pan = dist > 0.5f ? glm::dot(d / dist, right) * 0.75f : 0.0f;
    p.pitch = 0.95f + 0.1f * unit(m_seed);
    p.cutoffHz = 18000.0f / (1.0f + dist / 180.0f);
    p.delay = dist / 343.0f;
    m_device.add(std::make_shared<OneShotVoice>(takes[size_t(unit(m_seed) * float(takes.size())) % takes.size()], p));
}

void CityAudio::loop(Loop& l, float target, const glm::vec3& at, const glm::vec3& listener, const glm::vec3& right, float reach,
                     float dt)
{
    // Machinery spins up and down over a second or so.
    l.level += (target - l.level) * std::min(1.0f, dt * 2.5f);
    if (!l.voice)
        return;
    const glm::vec3 d = at - listener;
    const float dist = glm::length(d);
    l.voice->gain = l.level * falloff(dist, reach);
    l.voice->pan = dist > 0.5f ? glm::dot(d / dist, right) * 0.75f : 0.0f;
    l.voice->cutoffHz = 18000.0f / (1.0f + dist / 180.0f);
}

void CityAudio::update(const Simulation& sim, const glm::vec3& listener, const glm::vec3& right, bool paused, float dt)
{
    if (paused) {
        for (Loop* l : {&m_packer, &m_brooms, &m_winch, &m_beeper, &m_rake, &m_hydraulic, &m_mixer, &m_mower, &m_trimmer, &m_blower, &m_tune, &m_wheels, &m_generator, &m_compressor, &m_newsRotor, &m_exEngine, &m_exDig, &m_exTracks, &m_chainsaw, &m_chainsaw2, &m_chipper, &m_pump})
            if (l->voice)
                l->voice->gain = 0.0f;
        return;
    }
    const float muffle = sim.playerCar() ? 0.6f : 1.0f; // heard through the car's body
    const TrafficSystem& traffic = sim.traffic();
    const PedestrianSystem& people = sim.pedestrians();

    // Each loop follows the loudest crew making that sound.
    struct Best {
        float gain = 0.0f, heard = 0.0f;
        glm::vec3 at{0.0f};
    };
    Best packer, brooms, winch, beeper, rake, hydraulic, mixer, mower, trimmer, blower, tune, wheels, generator, compressor;

    // A rat squeaking as it bolts (the simulation counts them).
    // Several can squeak between two audio updates: each one near enough is heard (at most 3 at once).
    if (sim.city().ratSqueaks() != m_ratCount) {
        const int total = sim.city().ratSqueaks();
        if (m_ratCount >= 0) {
            int played = 0;
            for (int n = std::max(m_ratCount, total - CityServices::kSqueakRing); n < total && played < 3; ++n) {
                const glm::vec2 q = sim.city().squeakAt(n);
                const glm::vec3 at(q.x, sim.world().groundHeight(q) + 0.1f, q.y);
                // Judged flat: the rat runs along whatever it's on, which can sit off the terrain height.
                const float away = glm::length(glm::vec2(at.x - listener.x, at.z - listener.z));
                m_nearestSqueak = std::min(m_nearestSqueak, away);
                if (away < 25.0f) {
                    oneShot(m_rat, at, 0.35f * muffle, listener, right, 25.0f);
                    ++m_squeaks;
                    ++played;
                }
            }
        }
        m_ratCount = total;
    }

    // Your wheels dropping into a pothole: a thump up through the car (not muffled: you're in it).
    if (sim.potholeHits() != m_potholeHits) {
        if (m_potholeHits >= 0) {
            const auto& t = sim.lastPotholeThump();
            oneShot(m_pothole, listener + right * (glm::dot(t.position - listener, right) > 0.0f ? 0.4f : -0.4f),
                    0.45f + 0.5f * t.strength, listener, right, 40.0f);
            ++m_thumps;
        }
        m_potholeHits = sim.potholeHits();
    }
    auto consider = [&](Best& b, float gain, const glm::vec3& at, float reach) {
        const float heard = gain * falloff(glm::length(at - listener), reach);
        if (gain > 0.0f && heard >= b.heard) {
            b.gain = gain;
            b.heard = heard;
            b.at = at;
        }
    };

    std::unordered_map<uint32_t, Seen> seen;
    for (const auto& cp : sim.city().crews()) {
        const Crew& c = *cp;
        Seen was = m_seen.count(c.id) ? m_seen[c.id] : Seen{};
        Seen now = was;
        now.atStop = c.atStop;
        now.phase = int(c.phase);
        const TrafficAgent* a = c.agent ? traffic.findAgent(c.agent) : nullptr;
        const glm::vec3 truck = a ? (a->car ? a->car->current.position : a->position) : glm::vec3(0.0f);
        const bool near = a && glm::length(truck - listener) < 160.0f;

        switch (c.kind) {
        case CrewKind::News:
            // A live truck on the scene: its generator running behind the louvred door (kerb side),
            // the mast's air compressor while the mast goes up or comes down.
            if (a && c.phase != Crew::Phase::Driving) {
                const glm::vec2 f{std::sin(a->yaw), std::cos(a->yaw)}, left{f.y, -f.x};
                const glm::vec2 door = glm::vec2(truck.x, truck.z) + f * (a->halfLength - 3.6f) - left * a->halfWidth;
                if (c.phase == Crew::Phase::Working)
                    consider(generator, 0.32f, glm::vec3(door.x, truck.y + 0.8f, door.y), 70.0f);
                if (std::abs(c.mast - was.lift) > 1e-5f && c.mast > 0.0f && c.mast < 1.0f)
                    consider(compressor, 0.45f, truck + glm::vec3(0.0f, 2.2f, 0.0f), 80.0f);
            }
            now.lift = c.mast;
            break;
        case CrewKind::Garbage: {
            if (near && now.atStop && !was.atStop) {
                oneShot(m_brake, truck + glm::vec3(0, 1.0f, 0), 0.7f * muffle, listener, right, 120.0f);
                ++m_brakes;
            }
            now.steps.resize(c.jobs.size(), 0);
            for (size_t k = 0; k < c.jobs.size(); ++k) {
                const int step = int(c.jobs[k].step);
                const bool tipping = c.jobs[k].step == Crew::Job::Step::Tip;
                const bool wasTipping = k < was.steps.size() && was.steps[k] == int(Crew::Job::Step::Tip);
                if (tipping && !wasTipping && near) {
                    glm::vec3 at = truck;
                    if (k < c.people.size())
                        if (const Pedestrian* p = people.find(c.people[k]))
                            at = p->position;
                    oneShot(m_tip, at + glm::vec3(0, 1.0f, 0), 0.8f * muffle, listener, right, 90.0f);
                    ++m_tips;
                    now.packing = 7.0f; // the blade cycles the load in after the cart
                }
                now.steps[k] = step;
            }
            now.packing = std::max(0.0f, now.packing - dt);
            if (a && now.packing > 0.0f)
                consider(packer, std::min(1.0f, now.packing * 0.8f) * 0.55f, truck, 110.0f);
            break;
        }
        case CrewKind::Sweeper:
            if (a && c.phase == Crew::Phase::Working)
                consider(brooms, 0.6f, truck, 110.0f);
            break;
        case CrewKind::Tow: {
            const bool working = c.phase == Crew::Phase::Working;
            now.hooking = working && c.hook > 0.0f && !c.loaded;
            now.loaded = c.loaded;
            if (near && working && was.phase == int(Crew::Phase::Driving)) {
                oneShot(m_brake, truck + glm::vec3(0, 1.0f, 0), 0.6f * muffle, listener, right, 120.0f);
                ++m_brakes;
            }
            // The bed tilts down as the hook-up starts, and back up once the car's on.
            if (near && ((now.hooking && !was.hooking) || (now.loaded && !was.loaded))) {
                oneShot(m_bed, truck + glm::vec3(0, 1.0f, 0), 0.6f * muffle, listener, right, 90.0f);
                ++m_bedMoves;
            }
            if (a && working && !c.loaded && c.phaseTime < 6.0f)
                consider(beeper, 0.45f, truck, 140.0f); // backing up to the car
            if (a && now.hooking)
                consider(winch, 0.5f, truck, 80.0f);
            break;
        }
        case CrewKind::Pothole: {
            const bool working = c.phase == Crew::Phase::Working;
            if (near && working && was.phase == int(Crew::Phase::Driving)) {
                oneShot(m_brake, truck + glm::vec3(0, 1.0f, 0), 0.6f * muffle, listener, right, 120.0f);
                ++m_brakes;
            }
            // (Stages from RoadCrews.cpp: 12 shovelling at the hot box, 14 raking, 15 sweeping it down.)
            now.steps.resize(c.jobs.size(), 0);
            for (size_t k = 0; k < c.jobs.size() && k < c.people.size(); ++k) {
                const int stage = c.jobs[k].stage;
                const Pedestrian* p = people.find(c.people[k]);
                if (p && stage == 12 && (k >= was.steps.size() || was.steps[k] != 12)) {
                    oneShot(m_shovel, p->position + glm::vec3(0, 0.5f, 0), 0.7f * muffle, listener, right, 60.0f);
                    ++m_shovels;
                }
                if (p && (stage == 14 || stage == 15))
                    consider(rake, stage == 14 ? 0.55f : 0.35f, p->position, 60.0f);
                now.steps[k] = stage;
            }
            break;
        }
        case CrewKind::LineCrew: {
            const bool working = c.phase == Crew::Phase::Working;
            if (near && working && was.phase == int(Crew::Phase::Driving)) {
                oneShot(m_brake, truck + glm::vec3(0, 1.0f, 0), 0.6f * muffle, listener, right, 120.0f);
                ++m_brakes;
            }
            // The pump runs while the boom or the outriggers move.
            now.lift = c.lift;
            now.outriggers = c.outriggers;
            const bool moving = std::abs(now.lift - was.lift) > 1e-5f || std::abs(now.outriggers - was.outriggers) > 1e-5f;
            if (a && working && moving)
                consider(hydraulic, 0.5f, truck + glm::vec3(0, 2.5f, 0), 90.0f);
            break;
        }
        case CrewKind::Construction: {
            const bool working = c.phase == Crew::Phase::Working;
            if (near && working && was.phase == int(Crew::Phase::Driving) && c.agent) {
                oneShot(m_brake, truck + glm::vec3(0, 1.0f, 0), 0.6f * muffle, listener, right, 120.0f);
                ++m_brakes;
            }
            // The boom truck's crane and legs, a dump body tipping: the hydraulics.
            now.lift = c.rise + c.tip + std::abs(c.slew) * 0.1f;
            now.outriggers = c.outriggers;
            const bool moving = std::abs(now.lift - was.lift) > 1e-5f || std::abs(now.outriggers - was.outriggers) > 1e-5f;
            if (a && working && moving && was.phase == int(Crew::Phase::Working))
                consider(hydraulic, 0.45f, truck + glm::vec3(0, 2.5f, 0), 90.0f);
            // A load of fill sliding out of a tipped body.
            now.loaded = c.loads > 0;
            if (near && was.loaded && !now.loaded && c.tip > 0.5f) {
                oneShot(m_rubble, truck + glm::vec3(0, 1.0f, 0), 0.8f * muffle, listener, right, 120.0f);
                ++m_rubbleDumps;
            }
            break;
        }
        case CrewKind::ParkingAide:
        case CrewKind::AnimalControl:
        default: break;
        }
        seen[c.id] = std::move(now);
    }
    m_seen = std::move(seen);

    // Ready-mix drums turning (on the road too); louder and busier while one discharges.
    for (const auto& ag : traffic.agents()) {
        if (ag->model < 0 || carCatalogue()[size_t(ag->model)].livery != Livery::Mixer)
            continue;
        const glm::vec3 at = (ag->car ? ag->car->current.position : ag->position) + glm::vec3(0.0f, 2.0f, 0.0f);
        float g = 0.4f;
        for (const auto& cp : sim.city().crews())
            if (cp->agent == ag->id && cp->chute > 0.9f && !cp->marked)
                g = 0.7f;
        consider(mixer, g, at, 90.0f);
    }
    // Excavators: the hydraulics while the arm moves, the diesel working, the tracks clanking round,
    // the bucket in the dirt, the cab door; a bucket of debris crashing into a dump body.
    Best exEngine, exTracks, exDig;
    const ExcavatorLimits& exL = sim.city().excavatorLimits();
    for (const Excavator& e : sim.city().excavators()) {
        const glm::vec3 at(e.position.x, e.ground + 2.5f, e.position.y);
        if (e.phase != Excavator::Phase::Idle)
            consider(hydraulic, 0.35f, at, 90.0f);
        if (e.operated) {
            // The one he's working: everything by how hard each lever is pushed.
            const float levers = std::max({std::abs(e.boomRate) / exL.boomSpeed, std::abs(e.stickRate) / exL.stickSpeed,
                                           std::abs(e.bucketRate) / exL.bucketSpeed, std::abs(e.swingRate) / exL.slewSpeed});
            consider(hydraulic, 0.5f * std::min(1.0f, levers), at, 90.0f);
            consider(exEngine, 0.32f + 0.45f * e.engine, at, 170.0f);
            const float travel = std::max(std::abs(e.speed) / exL.trackSpeed, std::abs(e.turn) / exL.turnSpeed);
            consider(exTracks, 0.7f * std::min(1.0f, travel), glm::vec3(e.position.x, e.ground + 0.5f, e.position.y), 120.0f);
            if (e.digging) {
                glm::vec3 foot, boomTip, stickTip, teeth;
                excavatorJoints(ExcavatorShape{}, e, foot, boomTip, stickTip, teeth);
                consider(exDig, 0.75f, glm::vec3(e.position.x, e.ground, e.position.y) + glm::angleAxis(e.yaw, glm::vec3(0, 1, 0)) * teeth, 80.0f);
            }
        } else if (e.phase != Excavator::Phase::Idle) {
            consider(exEngine, 0.45f, at, 170.0f); // a site's machine digging
        }
        // The cab door: the latch going as it opens, the bang as it's pulled shut.
        float& was = m_exDoors[e.id];
        const glm::vec3 doorAt = CityServices::excavatorBase(e) + CityServices::excavatorHouse(e) * glm::vec3(1.15f, 2.4f, 0.6f);
        if (was < 0.02f && e.door >= 0.02f) {
            oneShot(m_doorOpen, doorAt, 0.7f * muffle, listener, right, 45.0f);
            ++m_cabDoorsHeard;
        } else if (was > 0.05f && e.door <= 0.02f) {
            oneShot(m_doorShut, doorAt, 0.85f * muffle, listener, right, 60.0f);
            ++m_cabDoorsHeard;
        }
        was = e.door;
    }
    if (sim.city().bucketsDumped() != m_bucketCount) {
        if (m_bucketCount >= 0) {
            // (The nearest excavator to you that's loading a truck.)
            const Excavator* best = nullptr;
            float bestD = 1e9f;
            for (const Excavator& e : sim.city().excavators()) {
                const float d = glm::length(glm::vec2(e.position.x - listener.x, e.position.y - listener.z));
                if (e.truck && d < bestD)
                    bestD = d, best = &e;
            }
            if (best && bestD < 150.0f) {
                oneShot(m_rubble, glm::vec3(best->position.x, 2.5f, best->position.y), 0.85f * muffle, listener, right, 150.0f);
                ++m_rubbleDumps;
            }
        }
        m_bucketCount = sim.city().bucketsDumped();
    }

    // The medical examiner's camera and the body bag's zip; the mail carrier's mailbox lids.
    // (Each heard from the nearest of that crew's people, if near enough.)
    auto nearestOf = [&](CrewKind kind, glm::vec3& at) {
        float best = 1e9f;
        for (const auto& c : sim.city().crews()) {
            if (c->kind != kind)
                continue;
            for (uint32_t id : c->people)
                if (const Pedestrian* p = people.find(id); p && !p->hidden) {
                    const float d = glm::length(p->position - listener);
                    if (d < best) {
                        best = d;
                        at = p->position + glm::vec3(0.0f, 1.3f, 0.0f);
                    }
                }
        }
        return best;
    };
    auto counted = [&](int now, int& last, CrewKind kind, const std::vector<ClipPtr>& clips, float gain, float reach, int& heard) {
        if (now != last) {
            glm::vec3 at{0.0f};
            if (last >= 0 && !clips.empty() && nearestOf(kind, at) < reach) {
                oneShot(clips, at, gain * muffle, listener, right, reach);
                ++heard;
            }
            last = now;
        }
    };
    counted(sim.city().photosTaken(), m_photoCount, CrewKind::Coroner, m_shutter, 0.55f, 40.0f, m_shutters);
    counted(sim.city().bagsZipped(), m_zipCount, CrewKind::Coroner, m_zip, 0.7f, 35.0f, m_zips);
    counted(sim.city().mailboxesShut(), m_lidCount, CrewKind::Mail, m_lid, 0.6f, 45.0f, m_lids);

    // A school bus at a stop: the air brakes and the doors folding open (from the nearest bus).
    if (sim.city().busDoors() != m_busDoorCount) {
        if (m_busDoorCount >= 0) {
            float best = 1e9f;
            glm::vec3 at{0.0f};
            for (const auto& c : sim.city().crews())
                if (c->kind == CrewKind::SchoolBus)
                    if (const TrafficAgent* a = traffic.findAgent(c->agent)) {
                        const glm::vec3 p = a->car ? a->car->current.position : a->position;
                        if (glm::length(p - listener) < best) {
                            best = glm::length(p - listener);
                            at = p + glm::vec3(0.0f, 1.2f, 0.0f);
                        }
                    }
            if (best < 120.0f) {
                oneShot(m_brake, at, 0.6f * muffle, listener, right, 120.0f);
                if (!m_busDoor.empty()) {
                    oneShot(m_busDoor, at, 0.65f * muffle, listener, right, 50.0f);
                    ++m_busDoorsHeard;
                }
            }
        }
        m_busDoorCount = sim.city().busDoors();
    }
    // Landscapers: the mower while it's cutting, the trimmer and the blower while they're running.
    for (const auto& c : sim.city().crews()) {
        if (c->kind != CrewKind::Landscaper)
            continue;
        if (c->mowing)
            consider(mower, 0.55f, glm::vec3(c->mowerAt.x, sim.world().groundHeight(c->mowerAt) + 0.4f, c->mowerAt.y), 130.0f);
        for (size_t i = 0; i < c->people.size(); ++i) {
            bool running = false;
            const int tool = CityServices::landscaperTool(*c, i, &running);
            const Pedestrian* p = running ? people.find(c->people[i]) : nullptr;
            if (!p || p->hidden)
                continue;
            if (tool == 1)
                consider(trimmer, 0.5f, p->position + glm::vec3(0.0f, 0.4f, 0.0f), 110.0f);
            else if (tool == 2)
                consider(blower, 0.6f, p->position + glm::vec3(0.0f, 1.0f, 0.0f), 160.0f);
        }
    }

    // Street vendors: the ice cream truck's tune from its rooftop speaker (a long way off: that's
    // what it's for), a cart's wheels on the sidewalk while it's pushed, the paletero's bells.
    for (const auto& c : sim.city().crews()) {
        if (c->kind != CrewKind::Vendor)
            continue;
        if (c->vendor == VendorKind::IceCream && c->tune)
            if (const TrafficAgent* a = traffic.findAgent(c->agent)) {
                const glm::vec3 p = a->car ? a->car->current.position : a->position;
                consider(tune, 0.6f, p + glm::vec3(0.0f, 2.6f, 0.0f), 260.0f);
            }
        if (c->vendor != VendorKind::IceCream && c->vendor != VendorKind::StreetWiser && c->vendor != VendorKind::TamaleMan &&
            !c->selling && !c->people.empty())
            if (const Pedestrian* p = people.find(c->people.front()); p && glm::length(p->velocity) > 0.3f)
                consider(wheels, 0.35f, glm::vec3(c->cartAt.x, p->position.y + 0.2f, c->cartAt.y), 35.0f);
    }
    if (sim.city().bellRings() != m_bellCount) {
        if (m_bellCount >= 0 && !m_bells.empty()) {
            float best = 1e9f;
            glm::vec3 at{0.0f};
            for (const auto& c : sim.city().crews())
                if (c->kind == CrewKind::Vendor && c->vendor == VendorKind::Paletero)
                    if (const Pedestrian* p = c->people.empty() ? nullptr : people.find(c->people.front())) {
                        const glm::vec3 handle = p->position + glm::vec3(0.0f, 1.0f, 0.0f);
                        if (glm::length(handle - listener) < best) {
                            best = glm::length(handle - listener);
                            at = handle;
                        }
                    }
            if (best < 90.0f) {
                oneShot(m_bells, at, 0.6f * muffle, listener, right, 90.0f);
                ++m_bellsHeard;
            }
        }
        m_bellCount = sim.city().bellRings();
    }
    // After a storm: the two nearest running saws, the chipper (much louder with brush in it:
    // it bogs, then screams as it clears), the pump truck's trash pump; lids and rounds dropped.
    {
        Best saw1, saw2, chipper, pump;
        for (const auto& c : sim.city().crews()) {
            if (c->kind == CrewKind::Forestry) {
                for (size_t i = 0; i < c->people.size(); ++i) {
                    bool running = false;
                    const Pedestrian* p = CityServices::forestryTool(*c, i, &running) == 1 && running ? people.find(c->people[i]) : nullptr;
                    if (!p || p->hidden)
                        continue;
                    const glm::vec3 at = p->position + glm::vec3(0.0f, 0.6f, 0.0f);
                    const float heard = falloff(glm::length(at - listener), 170.0f);
                    if (heard >= saw1.heard) {
                        saw2 = saw1;
                        consider(saw1, 0.7f, at, 170.0f);
                    } else {
                        consider(saw2, 0.7f, at, 170.0f);
                    }
                }
                if (c->chipperOn)
                    if (const TrafficAgent* a = traffic.findAgent(c->agent)) {
                        const glm::vec3 pos = a->car ? a->car->current.position : a->position;
                        const glm::quat rot = a->car ? a->car->current.rotation : glm::angleAxis(a->yaw, glm::vec3(0, 1, 0));
                        consider(chipper, 0.45f + 0.45f * c->infeed, CityServices::chipperInfeed(pos, rot, a->halfLength), 220.0f);
                    }
            }
            if (c->kind == CrewKind::WaterPump && c->pumping)
                if (const TrafficAgent* a = traffic.findAgent(c->agent)) {
                    const glm::vec3 pos = a->car ? a->car->current.position : a->position;
                    consider(pump, 0.6f, pos + glm::vec3(0.0f, 1.8f, 0.0f), 150.0f);
                }
        }
        loop(m_chainsaw, saw1.gain * muffle, saw1.at, listener, right, 170.0f, dt);
        loop(m_chainsaw2, saw2.gain * muffle, saw2.at, listener, right, 170.0f, dt);
        loop(m_chipper, chipper.gain * muffle, chipper.at, listener, right, 220.0f, dt);
        if (m_chipper.voice)
            m_chipper.voice->pitch = chipper.gain > 0.6f ? 0.93f : 1.0f; // (loaded, the drum drags)
        loop(m_pump, pump.gain * muffle, pump.at, listener, right, 150.0f, dt);
        counted(sim.city().lidClanks(), m_clankCount, CrewKind::Sewer, m_manholeLid, 0.8f, 90.0f, m_clanks);
        counted(sim.city().logDrops(), m_logCount, CrewKind::Forestry, m_logDrop, 0.7f, 70.0f, m_logThuds);
    }
    loop(m_tune, tune.gain * muffle, tune.at, listener, right, 260.0f, dt);
    loop(m_generator, generator.gain * muffle, generator.at, listener, right, 70.0f, dt);
    loop(m_exEngine, exEngine.gain * muffle, exEngine.at, listener, right, 170.0f, dt);
    loop(m_exTracks, exTracks.gain * muffle, exTracks.at, listener, right, 120.0f, dt);
    loop(m_exDig, exDig.gain * muffle, exDig.at, listener, right, 80.0f, dt);
    if (m_exEngine.voice) // (the governor: it pulls harder working than idling)
        for (const Excavator& e : sim.city().excavators())
            if (e.operated)
                m_exEngine.voice->pitch = 0.9f + 0.18f * e.engine;
    loop(m_compressor, compressor.gain * muffle, compressor.at, listener, right, 80.0f, dt);
    {
        // The news helicopter, circling high: its blades a long way off.
        const NewsChopper& h = sim.city().newsChopper();
        const bool up = h.phase != NewsChopper::Phase::Away;
        loop(m_newsRotor, up ? 0.85f * muffle : 0.0f, h.position, listener, right, 2200.0f, dt);
    }
    loop(m_wheels, wheels.gain * muffle, wheels.at, listener, right, 35.0f, dt);
    loop(m_mower, mower.gain * muffle, mower.at, listener, right, 130.0f, dt);
    loop(m_trimmer, trimmer.gain * muffle, trimmer.at, listener, right, 110.0f, dt);
    loop(m_blower, blower.gain * muffle, blower.at, listener, right, 160.0f, dt);
    loop(m_packer, packer.gain * muffle, packer.at, listener, right, 110.0f, dt);
    loop(m_brooms, brooms.gain * muffle, brooms.at, listener, right, 110.0f, dt);
    loop(m_winch, winch.gain * muffle, winch.at, listener, right, 80.0f, dt);
    loop(m_beeper, beeper.gain * muffle, beeper.at, listener, right, 140.0f, dt);
    loop(m_rake, rake.gain * muffle, rake.at, listener, right, 60.0f, dt);
    loop(m_hydraulic, hydraulic.gain * muffle, hydraulic.at, listener, right, 90.0f, dt);
    loop(m_mixer, mixer.gain * muffle, mixer.at, listener, right, 90.0f, dt);
}

} // namespace sandbox::city
