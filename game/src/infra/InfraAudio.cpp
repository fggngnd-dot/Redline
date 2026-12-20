#include "infra/InfraAudio.h"

#include <redline/Audio.h>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::infra {

using redline::audio::ClipPtr;
using redline::audio::LoopVoice;
using redline::audio::OneShotVoice;
using redline::audio::SoundBank;

namespace {

uint32_t hashStep(uint32_t& s)
{
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
}
float unit(uint32_t& s) { return float(hashStep(s) >> 8) * (1.0f / 16777216.0f); }

float distanceGain(float d, float ref) { return 1.0f / (1.0f + d / ref); }
float distanceCutoff(float d) { return std::clamp(20000.0f / (1.0f + d / 90.0f), 700.0f, 20000.0f); }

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

std::vector<ClipPtr> takes(const char* base, int max)
{
    // max 0: one clip called `base`; otherwise base_1 .. base_max.
    std::vector<ClipPtr> out;
    if (max == 0) {
        if (ClipPtr c = SoundBank::shared().get(base))
            out.push_back(c);
        return out;
    }
    for (int i = 1; i <= max; ++i)
        if (ClipPtr c = SoundBank::shared().get(std::string(base) + "_" + std::to_string(i)))
            out.push_back(c);
    return out;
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

} // namespace

InfraAudio::InfraAudio(redline::audio::AudioDevice& device) : m_device(device)
{
    m_hornLong = takes("infra/horn_long", 0);
    m_hornShort = takes("infra/horn_short", 0);
    m_clank = takes("infra/bridge_clank", 5);
}

InfraAudio::~InfraAudio()
{
    for (auto& [i, s] : m_slots)
        dropSlot(s);
}

void InfraAudio::dropSlot(Slot& s)
{
    if (s.bell)
        m_device.remove(s.bell.get());
    if (s.motor)
        m_device.remove(s.motor.get());
    s.bell.reset();
    s.motor.reset();
}

int InfraAudio::bellsRinging() const
{
    int n = 0;
    for (const auto& [i, s] : m_slots)
        n += s.bell && s.bell->gain > 0.01f ? 1 : 0;
    return n;
}

void InfraAudio::oneShot(const std::vector<ClipPtr>& clips, const glm::vec3& at, float gain, float ref, const glm::vec3& listener,
                         const glm::vec3& right, float pitch, float delay, float length)
{
    if (clips.empty())
        return;
    const Placed pl = place(at, listener, right);
    OneShotVoice::Params p;
    p.gain = std::clamp(gain * distanceGain(pl.distance, ref), 0.0f, 1.3f);
    if (p.gain < 0.015f)
        return;
    p.pan = pl.pan;
    p.pitch = pitch;
    p.cutoffHz = distanceCutoff(pl.distance);
    p.delay = delay + pl.distance / 343.0f;
    p.length = length;
    m_device.add(std::make_shared<OneShotVoice>(clips[hashStep(m_seed) % clips.size()], p));
}

void InfraAudio::horn(const glm::vec3& at, float pitch, bool prolonged, float delay, const glm::vec3& listener, const glm::vec3& right)
{
    // A prolonged blast is 4 to 6 seconds, a short one about a second (33 CFR 117.15 / COLREGS).
    if (prolonged)
        oneShot(m_hornLong.empty() ? m_hornShort : m_hornLong, at, 1.1f, 60.0f, listener, right, pitch, delay, 5.0f);
    else
        oneShot(m_hornShort, at, 1.0f, 60.0f, listener, right, pitch, delay, 1.1f);
    ++m_horns;
}

void InfraAudio::playerHorn(const glm::vec3& at, const glm::vec3& listener, const glm::vec3& right)
{
    horn(at, 1.0f, true, 0.0f, listener, right);
    horn(at, 1.0f, false, 5.6f, listener, right);
    m_refuseDelay = 7.0f; // a refusal this frame answers it once it's done
}

void InfraAudio::update(const BridgeSystem& bridges, const std::vector<BridgeEvent>& events, const glm::vec3& listener,
                        const glm::vec3& right, bool paused)
{
    if (paused) {
        for (auto& [i, s] : m_slots) {
            if (s.bell)
                s.bell->gain = 0.0f;
            if (s.motor)
                s.motor->gain = 0.0f;
        }
        return;
    }
    // The bridge house's horn is smaller than a ship's: the same recording, higher.
    constexpr float kHousePitch = 1.3f;
    // A refusal heard in the same frame as the boat's request waits for the request to finish.
    std::vector<int> asked;
    for (const BridgeEvent& e : events) {
        switch (e.kind) {
        case BridgeEvent::Kind::HornRequest:
            asked.push_back(e.bridge);
            horn(e.at, 0.9f + 0.15f * unit(m_seed), true, 0.0f, listener, right);
            horn(e.at, 0.95f, false, 5.6f, listener, right);
            break;
        case BridgeEvent::Kind::HornAnswer:
            horn(e.at, kHousePitch, true, 0.0f, listener, right);
            horn(e.at, kHousePitch, false, 5.6f, listener, right);
            break;
        case BridgeEvent::Kind::HornRefuse: {
            const bool after = std::find(asked.begin(), asked.end(), e.bridge) != asked.end();
            for (int k = 0; k < 5; ++k)
                oneShot(m_hornShort, e.at, 1.0f, 60.0f, listener, right, kHousePitch, (after ? 7.0f : m_refuseDelay) + 0.9f * float(k), 0.55f);
            m_horns += 5;
            break;
        }
        case BridgeEvent::Kind::Unlock:
        case BridgeEvent::Kind::Lock:
        case BridgeEvent::Kind::Seated:
            oneShot(m_clank, e.at, e.kind == BridgeEvent::Kind::Seated ? 1.2f : 0.8f, 25.0f, listener, right,
                    0.85f + 0.2f * unit(m_seed));
            ++m_clanks;
            break;
        default: break;
        }
    }
    m_refuseDelay = 0.0f;
    // Bells and machinery: the bridges within earshot.
    for (auto& [i, s] : m_slots)
        s.seen = false;
    const glm::vec2 ear{listener.x, listener.z};
    for (int i = 0; i < bridges.count(); ++i) {
        const MovableBridge& b = bridges.spec(i);
        const float flat = glm::length(b.centre() - ear);
        if (flat > kHearRange)
            continue;
        const BridgeState& st = bridges.state(i);
        const bool gates = st.phase >= BridgePhase::Gates && st.phase <= BridgePhase::ExitGates;
        const bool closing = st.phase == BridgePhase::GatesUp;
        const bool moving = std::abs(st.rate) > 1e-4f;
        if (!st.bell && !moving && !gates && !closing) {
            auto it = m_slots.find(i);
            if (it != m_slots.end()) {
                dropSlot(it->second);
                m_slots.erase(it);
            }
            continue;
        }
        Slot& s = m_slots[i];
        s.seen = true;
        if (!s.bell)
            s.bell = makeLoop(m_device, "infra/bridge_bell", unit(m_seed) * 3.0f);
        if (!s.motor)
            s.motor = makeLoop(m_device, "infra/bridge_motor", unit(m_seed) * 10.0f);
        // The bells hang on the gate posts at both ends; the machinery is in the pits.
        const glm::vec3 bellAt = b.at(b.a0 - 2.0f, b.deck + 3.0f, 0.0f);
        const Placed pb = place(bellAt, listener, right);
        if (s.bell) {
            s.bell->gain = st.bell ? std::min(0.9f * distanceGain(pb.distance, 30.0f), 0.9f) : 0.0f;
            s.bell->pan = pb.pan;
            s.bell->cutoffHz = distanceCutoff(pb.distance);
        }
        const Placed pm = place(b.at((b.a0 + b.a1) * 0.5f, b.deck - 3.0f, 0.0f), listener, right);
        if (s.motor) {
            const float speed = std::clamp(std::abs(st.rate) / 0.0175f, 0.0f, 1.0f);
            const float gateWhine = (gates || closing) ? 0.25f : 0.0f;
            const float g = moving ? 0.35f + 0.65f * speed : gateWhine;
            s.motor->gain = std::min(1.0f * g * distanceGain(pm.distance, 35.0f), 1.0f);
            s.motor->pitch = moving ? 0.8f + 0.3f * speed : 1.35f;
            s.motor->pan = pm.pan;
            s.motor->cutoffHz = distanceCutoff(pm.distance);
        }
    }
    for (auto it = m_slots.begin(); it != m_slots.end();) {
        if (!it->second.seen) {
            dropSlot(it->second);
            it = m_slots.erase(it);
        } else
            ++it;
    }
}

} // namespace sandbox::infra
