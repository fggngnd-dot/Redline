#include "vehicles/VehicleAudio.h"

#include <redline/Audio.h>

#include <glm/geometric.hpp>
#include <algorithm>
#include <cmath>

namespace sandbox::vehicles {

using redline::audio::ClipPtr;
using redline::audio::LoopVoice;
using redline::audio::OneShotVoice;
using redline::audio::SoundBank;

namespace {

// Every take of a sound: name_1, name_2... or just name.
std::vector<ClipPtr> clips(SoundBank& bank, const char* name)
{
    std::vector<ClipPtr> out = bank.takes(name);
    if (out.empty())
        if (ClipPtr c = bank.get(name))
            out.push_back(std::move(c));
    return out;
}

uint32_t nextRandom(uint32_t& s)
{
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
}

float glide(float v, float target, float rate, float dt)
{
    const float step = rate * dt;
    return v < target ? std::min(target, v + step) : std::max(target, v - step);
}

} // namespace

VehicleAudio::VehicleAudio(redline::audio::AudioDevice& device) : m_device(device), m_bank(SoundBank::shared())
{
    m_relayOn = clips(m_bank, "vehicle/relay_on");
    m_relayOff = clips(m_bank, "vehicle/relay_off");
    m_switch = clips(m_bank, "vehicle/switch");
    m_hazard = clips(m_bank, "vehicle/hazard_button");
    m_lock = clips(m_bank, "vehicle/lock");
    m_unlock = clips(m_bank, "vehicle/unlock");
    m_chirp = clips(m_bank, "vehicle/fob_chirp");
    m_windowStop = clips(m_bank, "vehicle/window_stop");
    m_trunkOpen = clips(m_bank, "vehicle/trunk_open");
    m_trunkClose = clips(m_bank, "vehicle/trunk_close");
    m_hoodOpen = clips(m_bank, "vehicle/hood_open");
    m_hoodClose = clips(m_bank, "vehicle/hood_close");
    m_key = clips(m_bank, "vehicle/key");
    m_catch = clips(m_bank, "vehicle/catch");
    m_fail = clips(m_bank, "vehicle/crank_fail");
    m_off = clips(m_bank, "vehicle/engine_off");
    const auto motor = clips(m_bank, "vehicle/window_motor");
    const auto crank = clips(m_bank, "vehicle/crank");
    if (!motor.empty()) {
        m_windowLoop = std::make_shared<LoopVoice>(motor[0]);
        m_device.add(m_windowLoop);
    }
    if (!crank.empty()) {
        m_crankLoop = std::make_shared<LoopVoice>(crank[0]);
        m_device.add(m_crankLoop);
    }
}

VehicleAudio::~VehicleAudio()
{
    if (m_windowLoop)
        m_device.remove(m_windowLoop.get());
    if (m_crankLoop)
        m_device.remove(m_crankLoop.get());
}

VehicleAudio::Heard VehicleAudio::heard(const glm::vec3& at, bool inside, const glm::vec3& listener,
                                        const glm::vec3& listenerRight)
{
    Heard h;
    if (inside) {
        // From the driver's seat: right there, full band, a touch to the side of the head.
        h.gain = 1.0f;
        h.cutoff = 20000.0f;
        h.pan = 0.0f;
        return h;
    }
    const glm::vec3 d = at - listener;
    const float dist = glm::length(d);
    // Outside: through the body and the glass (a switch you hear from the
    // kerb is a dull click), falling off with distance like any small source.
    h.gain = 0.42f / (1.0f + (dist / 4.0f) * (dist / 4.0f));
    h.cutoff = 2600.0f / (1.0f + dist / 25.0f);
    h.pan = dist > 0.3f ? std::clamp(glm::dot(d / dist, listenerRight) * 0.7f, -0.7f, 0.7f) : 0.0f;
    return h;
}

void VehicleAudio::play(const std::vector<ClipPtr>& takes, float gain, float pitchJitter)
{
    if (takes.empty() || m_heard.gain * gain < 0.002f)
        return;
    OneShotVoice::Params p;
    p.gain = gain * m_heard.gain;
    p.pan = m_heard.pan;
    p.cutoffHz = m_heard.cutoff;
    const uint32_t r = nextRandom(m_seed);
    p.pitch = 1.0f + pitchJitter * (float(r & 1023) / 511.5f - 1.0f);
    m_device.add(std::make_shared<OneShotVoice>(takes[(r >> 10) % takes.size()], p));
    ++m_played;
}

void VehicleAudio::update(const std::vector<ControlEvent>& events, const VehicleControls* controls, const glm::vec3& at,
                          bool inside, const glm::vec3& listener, const glm::vec3& listenerRight, bool paused, float dt)
{
    m_heard = heard(at, inside, listener, listenerRight);
    for (const ControlEvent& e : events) {
        switch (e.kind) {
        case EventKind::RelayOn: play(m_relayOn, 0.55f, 0.01f); break;
        case EventKind::RelayOff: play(m_relayOff, 0.45f, 0.01f); break;
        case EventKind::StalkClick: play(m_switch, 0.6f); break;
        case EventKind::StalkCancel: play(m_switch, 0.4f, 0.06f); break;
        case EventKind::SwitchClick:
            // value 1: the hazard button (a bigger, deeper press).
            play(e.value == 1 ? m_hazard : m_switch, 0.55f);
            break;
        case EventKind::StarterStart: play(m_key, 0.7f); break;
        case EventKind::StarterCatch: play(m_catch, 0.85f, 0.0f); break;
        case EventKind::StarterFail: play(m_fail, 0.8f, 0.0f); break;
        case EventKind::EngineOff: play(m_off, 0.8f, 0.0f); break;
        case EventKind::ElectricReady: play(m_switch, 0.5f); break; // the ready chime is the HUD's: a button press here
        case EventKind::WindowStop: play(m_windowStop, 0.6f); break;
        case EventKind::LatchOpen: play(e.value == 1 ? m_hoodOpen : m_trunkOpen, 0.75f); break;
        case EventKind::LatchClose: play(e.value % 10 == 1 ? m_hoodClose : m_trunkClose, e.value >= 10 ? 1.0f : 0.75f); break;
        case EventKind::RoofLatched: play(m_trunkClose, 0.6f); break; // the roof's latches pull it down onto the header
        case EventKind::LockClunk: play(m_lock, 0.8f); break;
        case EventKind::UnlockClunk: play(m_unlock, 0.8f); break;
        case EventKind::AlarmChirp: play(m_chirp, inside ? 0.25f : 1.6f, 0.0f); break; // a horn chirp is meant for outside
        default: break;
        }
    }
    // The loops: window motors (more than one at once whirr a little louder
    // and higher) and the starter, gliding so they never click.
    const int motors = controls ? controls->windowMotorsRunning() + (controls->roofMotorRunning() ? 2 : 0) : 0;
    m_motors = motors;
    m_cranking = controls && controls->engine() == EngineState::Cranking;
    const float windowTarget = paused || motors == 0 ? 0.0f : 0.5f * std::sqrt(float(motors)) * m_heard.gain;
    const float crankTarget = paused || !m_cranking ? 0.0f : 0.8f * m_heard.gain;
    m_windowGain = glide(m_windowGain, windowTarget, 12.0f, dt);
    m_crankGain = glide(m_crankGain, crankTarget, m_cranking ? 14.0f : 30.0f, dt);
    if (m_windowLoop) {
        m_windowLoop->gain = m_windowGain;
        m_windowLoop->pitch = 1.0f + 0.03f * float(std::max(0, motors - 1));
        m_windowLoop->pan = m_heard.pan;
        m_windowLoop->cutoffHz = m_heard.cutoff;
    }
    if (m_crankLoop) {
        m_crankLoop->gain = m_crankGain;
        m_crankLoop->pan = m_heard.pan;
        m_crankLoop->cutoffHz = m_heard.cutoff;
    }
}

} // namespace sandbox::vehicles
