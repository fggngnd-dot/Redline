#include "bikes/BikeAudio.h"

#include "CarAudio.h"
#include "Simulation.h"
#include "bikes/Bikes.h"

#include <redline/Audio.h>

#include <glm/geometric.hpp>
#include <algorithm>
#include <cmath>

namespace sandbox::bikes {

using redline::audio::ClipPtr;
using redline::audio::LoopVoice;
using redline::audio::OneShotVoice;
using redline::audio::SoundBank;

namespace {

constexpr float kTwoPi = 6.2831853f;

float smooth(float a, float b, float x)
{
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

uint32_t hashStep(uint32_t& s)
{
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
}

float unit(uint32_t& s) { return float(hashStep(s) >> 8) * (1.0f / 16777216.0f); }

float distanceGain(float d, float ref) { return 1.0f / (1.0f + d / ref); }
float distanceCutoff(float d) { return std::clamp(20000.0f / (1.0f + d / 80.0f), 900.0f, 20000.0f); }

std::shared_ptr<LoopVoice> makeLoop(redline::audio::AudioDevice& device, const char* name, float offset)
{
    const ClipPtr clip = SoundBank::shared().get(name);
    if (!clip)
        return nullptr;
    auto v = std::make_shared<LoopVoice>(clip, redline::audio::Bus::Effects, offset);
    v->gain = 0.0f;
    device.add(v);
    return v;
}

void set(const std::shared_ptr<LoopVoice>& v, float gain, float pitch = 1.0f, float pan = 0.0f)
{
    if (!v)
        return;
    v->gain = std::clamp(gain, 0.0f, 1.5f);
    v->pitch = pitch;
    v->pan = pan;
}

} // namespace

// The freewheel recording is a wheel spun up by hand and left to run: its pawls tick 52.6 times a second,
// a hub with 24 engagement points turning about 2.2 times a second.
float BikeAudio::freewheelPitch(float wheelRevs) { return std::clamp(wheelRevs / 2.2f, 0.35f, 2.4f); }
// The chain recording: an old mountain bike's cranks turned by hand at an easy ~50 rpm.
float BikeAudio::chainPitch(float cadence) { return std::clamp(cadence / 50.0f, 0.5f, 2.3f); }
// The scooter recording: a hub-motor wheel run free on its stand. Its whine sits at 74 Hz, the electrical
// frequency of a 15-pole-pair hub turning ~4.9 times a second (a 10 in wheel at ~14 km/h).
float BikeAudio::scooterMotorPitch(float wheelRevs) { return std::clamp(wheelRevs / 4.9f, 0.3f, 3.0f); }
// The e-bike recording: a cargo e-bike's hub at a steady ~20 km/h.
float BikeAudio::ebikeMotorPitch(float speed) { return std::clamp(speed / 5.5f, 0.4f, 1.8f); }

BikeAudio::BikeAudio(redline::audio::AudioDevice& device) : m_device(device)
{
    SoundBank& bank = SoundBank::shared();
    m_freewheel = makeLoop(device, "bikes/freewheel", 0.0f);
    m_chain = makeLoop(device, "bikes/chain", 3.0f);
    m_roll = makeLoop(device, "bikes/roll", 1.5f);
    m_scooterMotor = makeLoop(device, "scooters/motor", 0.4f);
    m_ebikeMotor = makeLoop(device, "bikes/ebike_motor", 1.0f);
    m_kick = bank.takes("scooters/kick");
    m_unlock = bank.takes("scooters/unlock");
    m_skid = bank.takes("bikes/skid");
    m_bell = bank.takes("bikes/bell");
    m_standDown = bank.takes("bikes/kickstand");
    m_standUp = bank.takes("bikes/kickstand_up");
    m_crash = bank.takes("bikes/crash");
    m_start = bank.takes("motos/start");
    m_stop = bank.takes("motos/stop");
    m_horn = bank.takes("motos/horn");
    m_backfire = bank.takes("motos/backfire");
    m_siren = makeLoop(device, "cars/siren_police", 0.0f);
}

const char* BikeAudio::engineTableFor(const BikeDesign& d)
{
    switch (d.engine) {
    case EngineLayout::InlineFour: return "moto_inline4";
    case EngineLayout::ParallelTwin: return "moto_twin";
    case EngineLayout::Boxer: return "moto_twin"; // a flat twin fires evenly, once a turn, like a 360 degree twin
    case EngineLayout::VTwin: return d.frame == FrameStyle::Cruiser ? "moto_vtwin" : "moto_ltwin";
    case EngineLayout::TwoStroke: return "moto_twostroke";
    case EngineLayout::Electric: return "electric";
    case EngineLayout::Single:
        return d.frame == FrameStyle::StepThrough ? "moto_scooter" : d.frame == FrameStyle::MiniBike ? "moto_mini" : "moto_single";
    default: return "moto_single";
    }
}

BikeAudio::~BikeAudio()
{
    for (auto* v : {&m_freewheel, &m_chain, &m_roll, &m_scooterMotor, &m_ebikeMotor, &m_siren})
        if (*v)
            m_device.remove(v->get());
}

void BikeAudio::oneShot(const std::vector<ClipPtr>& takes, const glm::vec3& at, float gain, const glm::vec3& listener,
                        const glm::vec3& right, float pitch)
{
    if (takes.empty())
        return;
    const glm::vec3 to = at - listener;
    const float d = glm::length(to);
    OneShotVoice::Params p;
    p.gain = std::clamp(gain * distanceGain(d, 6.0f), 0.0f, 1.3f);
    if (p.gain < 0.02f)
        return;
    p.pan = d > 0.5f ? std::clamp(glm::dot(to / d, right), -1.0f, 1.0f) * 0.85f : 0.0f;
    p.pitch = pitch * (0.95f + 0.1f * unit(m_seed));
    p.cutoffHz = distanceCutoff(d);
    p.delay = d / 343.0f;
    m_device.add(std::make_shared<OneShotVoice>(takes[hashStep(m_seed) % takes.size()], p));
    ++m_oneShots;
}

void BikeAudio::update(const Simulation& sim, const glm::vec3& listener, const glm::vec3& right, bool paused)
{
    std::vector<BikeEvent> fresh;
    for (const Simulation::NumberedBikeEvent& e : sim.bikeEvents())
        if (e.number > m_lastEvent) {
            fresh.push_back(e.event);
            m_lastEvent = e.number;
        }
    update(sim.bikes(), sim.playerBike(), fresh, listener, right, paused);
}

void BikeAudio::update(const BikeSystem& bikes, const Bike* mine, const std::vector<BikeEvent>& events, const glm::vec3& listener,
                       const glm::vec3& right, bool paused)
{
    if (paused) {
        for (auto* v : {&m_freewheel, &m_chain, &m_roll, &m_scooterMotor, &m_ebikeMotor, &m_siren})
            set(*v, 0.0f);
        if (m_engine)
            m_engine->set(0.0f, 0.0f, 0.0f, 0.0f);
        return;
    }
    // A motorbike's engine (the player's): the grain voice follows the crank, the throttle as its load. A gear
    // change cuts the load for the shift, the limiter stutters it.
    m_engineGain = 0.0f;
    if (mine && hasEngine(bikes.design(*mine))) {
        const BikeDesign& d = bikes.design(*mine);
        if (!m_engine || m_engineBike != mine->id) {
            m_engine = std::make_unique<EnginePlayer>(m_device, engineTableFor(d), d.engine == EngineLayout::Electric, d.redlineRpm, ++m_seed);
            m_engineBike = mine->id;
        }
        for (const BikeEvent& e : events)
            if (e.bike == mine->id && e.kind == BikeEventKind::Limiter)
                m_cut = 0.045f;
        const bool cut = m_cut > 0.0f || mine->shifting > 0.0f;
        m_cut = std::max(m_cut - 1.0f / 60.0f, 0.0f);
        const float load = cut ? 0.0f : std::clamp(0.25f * mine->throttle + 0.75f * mine->engineLoad, 0.0f, 1.0f);
        const glm::vec3 at = mine->current.position + mine->current.rotation * glm::vec3(-0.15f, 0.35f, -0.3f);
        const glm::vec3 to = at - listener;
        const float dist = glm::length(to);
        const float pan = dist > 0.5f ? std::clamp(glm::dot(to / dist, right), -1.0f, 1.0f) * 0.6f : 0.0f;
        const float size = d.engine == EngineLayout::Electric ? 0.5f : d.frame == FrameStyle::StepThrough || d.frame == FrameStyle::MiniBike ? 0.7f : 1.0f;
        m_engineGain = mine->engineOn ? size * (0.55f + 0.3f * load) * distanceGain(dist, 8.0f) * 1.4f : 0.0f;
        m_engine->set(mine->engineOn ? mine->rpm : 0.0f, load, m_engineGain, pan, distanceCutoff(dist));
        set(m_siren, mine->siren ? 0.75f * distanceGain(dist, 10.0f) : 0.0f, 1.0f, pan);
    } else {
        if (m_engine)
            m_engine.reset();
        set(m_siren, 0.0f);
    }
    // The player's bike: the drivetrain and the road. (Other riders are too quiet to hear over the city.)
    m_freewheelGain = m_chainGain = m_rollGain = 0.0f;
    if (mine) {
        const BikeDesign& d = bikes.design(*mine);
        const float speed = std::abs(bikes.speed(*mine));
        const bool down = mine->wheels[0].onGround || mine->wheels[1].onGround;
        const float wheelRevs = speed / (kTwoPi * d.rearRadius);
        // Pedalling engages the freewheel (silent); coasting lets the pawls tick. A share bike's hub
        // gears are sealed: quieter all round.
        const float pedalling = smooth(8.0f, 25.0f, mine->cadence) * (mine->controls.pedal > 0.05f ? 1.0f : 0.0f);
        const float sealed = d.frame == FrameStyle::DockBike || d.frame == FrameStyle::CargoBox ? 0.45f : 1.0f;
        const bool scooter = isScooter(d) || hasEngine(d); // (a motorbike has no freewheel or pedal chain to hear)
        const bool urethane = d.frame == FrameStyle::KickScooter;
        m_freewheelGain = scooter ? 0.0f : (1.0f - pedalling) * smooth(0.3f, 1.2f, speed) * 0.55f * sealed;
        m_chainGain = scooter ? 0.0f : pedalling * (0.25f + 0.35f * smooth(40.0f, 110.0f, mine->cadence)) * (d.frame == FrameStyle::DockBike ? 0.4f : 1.0f);
        // Small hard tyres hum higher and rattle more over the paving; urethane most of all.
        m_rollGain = down ? smooth(0.3f, 9.0f, speed) * (urethane ? 1.15f : scooter ? 0.95f : 0.8f) : 0.0f;
        const float rollPitch = std::clamp(0.75f + speed * 0.03f, 0.75f, 1.35f) * (urethane ? 1.45f : scooter ? 1.2f : 1.0f);
        set(m_freewheel, m_freewheelGain, freewheelPitch(wheelRevs));
        set(m_chain, m_chainGain, chainPitch(mine->cadence));
        set(m_roll, m_rollGain, rollPitch);
        // Motors: a hub motor whines with the wheel, loudest pulling hard; an e-bike's hums under the assist.
        m_motorGain = 0.0f;
        float ebikeGain = 0.0f;
        if (scooter && d.motorPower > 0.0f) {
            const float load = std::clamp(mine->motor / std::max(d.motorPower, 1.0f), 0.0f, 2.0f);
            m_motorGain = smooth(0.2f, 1.5f, speed) * (0.12f + 0.4f * std::min(load, 1.0f) + 0.15f * std::max(load - 1.0f, 0.0f));
        } else if (d.kind == BikeKind::EBike && d.assistPower > 0.0f) {
            ebikeGain = smooth(0.3f, 2.0f, speed) * 0.55f * std::clamp(mine->assist / std::max(d.assistPower * 0.6f, 1.0f), 0.0f, 1.0f);
        }
        set(m_scooterMotor, m_motorGain, scooterMotorPitch(wheelRevs));
        set(m_ebikeMotor, ebikeGain, ebikeMotorPitch(speed));
    } else {
        for (auto* v : {&m_freewheel, &m_chain, &m_roll, &m_scooterMotor, &m_ebikeMotor})
            set(*v, 0.0f);
    }
    for (const BikeEvent& e : events) {
        switch (e.kind) {
        case BikeEventKind::Skid: oneShot(m_skid, e.position, std::min(0.5f + e.strength * 0.6f, 1.0f), listener, right); break;
        case BikeEventKind::Bell: {
            const bool motor = [&]() {
                for (const auto& bp : bikes.bikes())
                    if (bp->id == e.bike)
                        return hasEngine(bikes.design(*bp));
                return false;
            }();
            oneShot(motor ? m_horn : m_bell, e.position, motor ? 1.0f : 0.8f, listener, right);
            break;
        }
        case BikeEventKind::EngineStart: oneShot(m_start, e.position, 0.9f, listener, right); break;
        case BikeEventKind::EngineStop: oneShot(m_stop, e.position, 0.7f, listener, right); break;
        case BikeEventKind::Backfire: oneShot(m_backfire, e.position, 0.8f, listener, right); break;
        case BikeEventKind::Shift:
        case BikeEventKind::Limiter: break;
        case BikeEventKind::StandDown: oneShot(m_standDown, e.position, 0.7f, listener, right); break;
        case BikeEventKind::StandUp:
            // A rental scooter chirps as it powers up and unlocks; anything else just has its stand flicked up.
            if (const Bike* b = [&]() -> const Bike* {
                    for (const auto& bp : bikes.bikes())
                        if (bp->id == e.bike)
                            return bp.get();
                    return nullptr;
                }();
                b && isScooter(bikes.design(*b)) && bikes.design(*b).share)
                oneShot(m_unlock, e.position, 0.7f, listener, right);
            else
                oneShot(m_standUp, e.position, 0.6f, listener, right);
            break;
        case BikeEventKind::Kick: oneShot(m_kick, e.position, 0.55f, listener, right, 1.0f); break;
        case BikeEventKind::Thrown: oneShot(m_crash, e.position, std::min(0.6f + e.strength * 0.06f, 1.2f), listener, right); break;
        case BikeEventKind::Knocked: oneShot(m_crash, e.position, std::min(0.4f + e.strength * 0.05f, 1.0f), listener, right, 1.05f); break;
        case BikeEventKind::Landed:
            if (e.strength > 2.5f)
                oneShot(m_crash, e.position, std::min((e.strength - 2.5f) * 0.15f, 0.5f), listener, right, 1.2f);
            break;
        }
    }
}

} // namespace sandbox::bikes
