#include "water/BoatAudio.h"

#include "Player.h"
#include "Simulation.h"
#include "water/Boats.h"
#include "water/Swimmer.h"

#include <redline/Audio.h>

#include <glm/geometric.hpp>
#include <algorithm>
#include <cmath>

namespace sandbox::water {

using redline::audio::ClipPtr;
using redline::audio::LoopVoice;
using redline::audio::OneShotVoice;
using redline::audio::SoundBank;

namespace {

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

const char* clipName(BoatEngineSound s)
{
    switch (s) {
    case BoatEngineSound::Outboard: return "boats/outboard";
    case BoatEngineSound::OutboardAboard: return "boats/outboard_onboard";
    case BoatEngineSound::Diesel: return "boats/diesel";
    case BoatEngineSound::JetSki: return "boats/jetski";
    default: return nullptr;
    }
}

// How loud a source `d` metres away is, and how much of its top end is left.
float distanceGain(float d, float ref) { return 1.0f / (1.0f + d / ref); }
float distanceCutoff(float d) { return std::clamp(20000.0f / (1.0f + d / 80.0f), 900.0f, 20000.0f); }

struct Placed {
    float distance = 0.0f, pan = 0.0f;
};
Placed place(const glm::vec3& at, const glm::vec3& listener, const glm::vec3& right)
{
    Placed p;
    const glm::vec3 to = at - listener;
    p.distance = glm::length(to);
    p.pan = p.distance > 0.5f ? std::clamp(glm::dot(to / p.distance, right), -1.0f, 1.0f) * 0.85f : 0.0f;
    return p;
}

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

constexpr float kHearEngines = 260.0f; // m: past this an engine is lost in the city and the wind
constexpr int kMaxEngines = 5;

} // namespace

BoatEngineSound BoatAudio::engineSound(int model, bool aboard)
{
    const BoatModel m = BoatModel(model);
    if (m == BoatModel::PaddleDuck)
        return BoatEngineSound::None;
    if (m == BoatModel::WaveWeasel || m == BoatModel::WaveRunaround3 || m == BoatModel::StandUp)
        return BoatEngineSound::JetSki;
    if (boatCatalogue()[size_t(model)].inboard)
        return BoatEngineSound::Diesel;
    return aboard ? BoatEngineSound::OutboardAboard : BoatEngineSound::Outboard;
}

float BoatAudio::enginePitch(BoatEngineSound s, float rpm, float maxRpm)
{
    // The revs each recording was made at, as a share of full revs: the river boat cruising,
    // the one heard from aboard near flat out, the diesel at a working load, the jet ski pulling away.
    float share = 0.7f;
    switch (s) {
    case BoatEngineSound::Outboard: share = 0.75f; break;
    case BoatEngineSound::OutboardAboard: share = 0.85f; break;
    case BoatEngineSound::Diesel: share = 0.7f; break;
    case BoatEngineSound::JetSki: share = 0.8f; break;
    default: break;
    }
    return std::clamp(rpm / std::max(share * maxRpm, 1.0f), 0.45f, 1.45f);
}

BoatAudio::BoatAudio(redline::audio::AudioDevice& device) : m_device(device)
{
    SoundBank& bank = SoundBank::shared();
    m_hullSlap = makeLoop(device, "boats/hull_slap", 0.0f);
    m_bowRush = makeLoop(device, "boats/bow_rush", 4.0f);
    m_swim = makeLoop(device, "water/swim", 0.0f);
    m_underwater = makeLoop(device, "water/underwater", 6.0f);
    m_bubbles = makeLoop(device, "water/bubbles", 0.0f);
    m_splashBig = bank.takes("water/splash_big");
    m_splashSmall = bank.takes("water/splash_small");
    m_gulp = bank.takes("water/sink_gulp");
}

BoatAudio::~BoatAudio()
{
    for (auto& [id, s] : m_slots)
        dropSlot(s);
    for (auto* v : {&m_hullSlap, &m_bowRush, &m_swim, &m_underwater, &m_bubbles})
        if (*v)
            m_device.remove(v->get());
}

void BoatAudio::dropSlot(Slot& s)
{
    if (s.engine)
        m_device.remove(s.engine.get());
    if (s.idle)
        m_device.remove(s.idle.get());
    s.engine.reset();
    s.idle.reset();
}

int BoatAudio::enginesPlaying() const
{
    int n = 0;
    for (const auto& [id, s] : m_slots)
        if ((s.engine && s.engine->gain.load() > 0.01f) || (s.idle && s.idle->gain.load() > 0.01f))
            ++n;
    return n;
}

void BoatAudio::oneShot(const std::vector<ClipPtr>& takes, const glm::vec3& at, float gain, const glm::vec3& listener,
                        const glm::vec3& right, float pitch)
{
    if (takes.empty())
        return;
    const Placed pl = place(at, listener, right);
    OneShotVoice::Params p;
    p.gain = std::clamp(gain * distanceGain(pl.distance, 12.0f), 0.0f, 1.3f);
    if (p.gain < 0.02f)
        return;
    p.pan = pl.pan;
    p.pitch = pitch * (0.94f + 0.12f * unit(m_seed));
    p.cutoffHz = distanceCutoff(pl.distance);
    p.delay = pl.distance / 343.0f;
    m_device.add(std::make_shared<OneShotVoice>(takes[hashStep(m_seed) % takes.size()], p));
}

void BoatAudio::update(const Simulation& sim, const glm::vec3& listener, const glm::vec3& right, bool paused, float dt)
{
    (void)dt;
    const Player& p = sim.player();
    InWater w;
    w.swimming = p.swimming();
    w.under = w.swimming && p.swimmer().under;
    w.pace = w.swimming ? p.swimmer().pace : 0.0f;
    w.feet = p.feet();
    update(sim.boats(), sim.playerBoat(), w, listener, right, paused);
}

void BoatAudio::update(const BoatSystem& boats, const Boat* mine, const InWater& player, const glm::vec3& listener,
                       const glm::vec3& right, bool paused)
{
    auto set = [](const std::shared_ptr<LoopVoice>& v, float gain, float pitch = 1.0f, float pan = 0.0f,
                  float cut = 20000.0f) {
        if (!v)
            return;
        v->gain = std::clamp(gain, 0.0f, 1.5f);
        v->pitch = pitch;
        v->pan = pan;
        v->cutoffHz = cut;
    };
    if (paused) {
        for (auto& [id, s] : m_slots) {
            set(s.engine, 0.0f);
            set(s.idle, 0.0f);
        }
        for (auto* v : {&m_hullSlap, &m_bowRush, &m_swim, &m_underwater, &m_bubbles})
            set(*v, 0.0f);
        return;
    }
    const bool swimming = player.swimming;
    const bool under = player.under;
    // Under the surface the world above goes dull and far away.
    const float muffle = under ? 0.25f : 1.0f;
    const float muffleCut = under ? 700.0f : 20000.0f;

    // Engines: the nearest few that are running.
    struct Running {
        const Boat* b;
        float d;
    };
    std::vector<Running> running;
    for (const auto& bp : boats.boats()) {
        const Boat& b = *bp;
        if (b.sunk || b.engineDrowned || b.asleep)
            continue;
        if (!b.driven && std::abs(b.engine) < 0.01f && &b != mine)
            continue;
        const float d = glm::length(b.current.position - listener);
        if (d < kHearEngines)
            running.push_back({&b, d});
    }
    std::sort(running.begin(), running.end(), [](const Running& a, const Running& b) { return a.d < b.d; });
    if (running.size() > size_t(kMaxEngines))
        running.resize(size_t(kMaxEngines));
    for (auto& [id, s] : m_slots)
        s.seen = false;
    for (const Running& r : running) {
        const Boat& b = *r.b;
        const BoatDesign& d = boats.design(b);
        const BoatEngineSound kind = engineSound(b.model, &b == mine);
        if (kind == BoatEngineSound::None)
            continue;
        Slot& s = m_slots[b.id];
        s.seen = true;
        if (s.sound != kind || !s.engine) {
            dropSlot(s);
            s.boat = b.id;
            s.sound = kind;
            const float offset = 7.0f * unit(m_seed);
            s.engine = makeLoop(m_device, clipName(kind), offset);
            if (kind != BoatEngineSound::JetSki)
                s.idle = makeLoop(m_device, "boats/idle", offset);
        }
        const Placed pl = place(b.current.position, listener, right);
        // Aboard you are on top of it; others carry across the water.
        const float near = &b == mine ? 1.0f : distanceGain(pl.distance, 18.0f);
        const float cut = std::min(distanceCutoff(pl.distance), muffleCut);
        const float rpm = std::max(b.rpm, 600.0f);
        // The idle recording below ~2000 rpm, the running one above; a propeller out of the
        // water (jumping a wave) lets the engine scream.
        const float running01 = smooth(1100.0f, 2400.0f, rpm);
        const float load = 0.75f + 0.25f * std::min(std::abs(b.throttle), 1.0f);
        const float size = kind == BoatEngineSound::JetSki ? 0.8f : (kind == BoatEngineSound::Diesel ? 1.1f : 1.0f);
        set(s.engine, running01 * load * near * size * muffle * 0.9f, enginePitch(kind, rpm, d.maxRpm), pl.pan, cut);
        if (s.idle) {
            const float idlePitch = std::clamp(rpm / 800.0f, 0.7f, 2.2f) * (kind == BoatEngineSound::Diesel ? 0.8f : 1.0f);
            set(s.idle, (1.0f - running01) * near * size * muffle * 0.8f, idlePitch, pl.pan, cut);
        }
    }
    for (auto it = m_slots.begin(); it != m_slots.end();) {
        if (!it->second.seen) {
            dropSlot(it->second);
            it = m_slots.erase(it);
        } else {
            ++it;
        }
    }

    // The water against a hull: the one you're aboard, or the nearest one at the dock.
    const Boat* slapper = mine;
    float slapDist = 0.0f;
    if (!slapper) {
        float best = 30.0f;
        for (const auto& bp : boats.boats()) {
            if (bp->sunk)
                continue;
            const float d = glm::length(bp->current.position - listener);
            if (d < best) {
                best = d;
                slapper = bp.get();
            }
        }
        slapDist = best;
    }
    if (slapper) {
        const float speed = boats.speed(*slapper);
        const Placed pl = place(slapper->current.position, listener, right);
        const float near = slapper == mine ? 1.0f : distanceGain(slapDist, 4.0f);
        // Laps and knocks while she sits or idles; the rush past the bow once she makes way.
        const float slap = (1.0f - smooth(3.0f, 9.0f, speed)) * (0.5f + 0.5f * std::min(slapper->slamShake * 4.0f, 1.0f));
        set(m_hullSlap, slap * near * muffle * 0.9f, 1.0f, pl.pan * 0.5f, muffleCut);
        m_bowRushGain = smooth(1.5f, 12.0f, speed) * near * muffle;
        set(m_bowRush, m_bowRushGain * 1.1f, std::clamp(0.85f + speed * 0.018f, 0.85f, 1.35f), pl.pan * 0.5f, muffleCut);
    } else {
        set(m_hullSlap, 0.0f);
        m_bowRushGain = 0.0f;
        set(m_bowRush, 0.0f);
    }

    // Water pouring in through holes: the loudest leak near you.
    float pour = 0.0f, pourPan = 0.0f, pourCut = 20000.0f;
    for (const auto& bp : boats.boats()) {
        const Boat& b = *bp;
        if (b.sunk || b.inflow <= 0.0005f)
            continue;
        const Placed pl = place(b.current.position, listener, right);
        const float g = std::min(b.inflow * 60.0f, 1.0f) * distanceGain(pl.distance, 6.0f);
        if (g > pour) {
            pour = g;
            pourPan = pl.pan;
            pourCut = distanceCutoff(pl.distance);
        }
    }
    set(m_bubbles, pour * muffle * 0.9f, 1.0f, pourPan, std::min(pourCut, muffleCut));

    // One-shots: a boat going under, a hull slamming down off a wave.
    for (const auto& bp : boats.boats()) {
        const Boat& b = *bp;
        bool& was = m_wasSunk[b.id];
        if (b.sunk && !was) {
            oneShot(m_gulp, b.current.position, 1.0f, listener, right, 0.9f);
            ++m_gulps;
        }
        was = b.sunk;
        float& last = m_lastSlam[b.id];
        if (b.slamShake > last + 0.25f) {
            const float g = std::min(0.35f + (b.slamShake - last) * 0.6f, 1.2f);
            oneShot(b.slamShake > 1.2f ? m_splashBig : m_splashSmall, b.current.position, g * muffle, listener, right);
            ++m_splashes;
        }
        last = b.slamShake;
    }

    // Going into the water, swimming, and the lake from under its surface.
    if (swimming && !m_wasSwimming) {
        oneShot(m_splashBig, player.feet, 1.0f, listener, right);
        ++m_splashes;
    }
    m_wasSwimming = swimming;
    const float pace = player.pace;
    set(m_swim, swimming && !under ? 0.35f + 0.75f * pace : 0.0f, 0.95f + 0.1f * pace);
    m_underGain = under ? 1.0f : 0.0f;
    set(m_underwater, m_underGain * 0.9f);
}

} // namespace sandbox::water
