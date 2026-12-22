#include "Sounds.h"

namespace farwake {

using namespace redline::audio;

Sounds::Sounds(bool speakers) : m_device(std::make_unique<AudioDevice>(speakers)) {}

const std::vector<ClipPtr>& Sounds::takes(const std::string& name)
{
    const auto [it, fresh] = m_takes.try_emplace(name);
    if (fresh) {
        it->second = SoundBank::shared().takes(name);
        if (it->second.empty())
            if (ClipPtr c = SoundBank::shared().get(name))
                it->second.push_back(c);
    }
    return it->second;
}

void Sounds::listen(const glm::vec3& at, const glm::vec3& ahead, const glm::vec3& up, float temperature)
{
    m_ears.position = at;
    m_ears.forward = ahead;
    m_ears.up = up;
    m_ears.right = glm::normalize(glm::cross(ahead, up) + glm::vec3(1e-5f, 0, 0));
    if (std::abs(m_ears.air.temperatureC - temperature) > 3.0f) {
        m_ears.air.temperatureC = std::clamp(temperature, -60.0f, 60.0f);
        m_ears.updateAir();
    }
}

void Sounds::play(const std::string& name, const glm::vec3& at, float gain, float pitch, float air)
{
    const auto& t = takes(name);
    if (t.empty() || gain * air < 0.004f)
        return;
    const Placement p = place(m_ears, at, glm::vec3(0));
    // No air, no sound but what comes up through your boots: low and faint.
    OneShotVoice::Params q = OneShotVoice::placed(p, gain * lerp(0.18f, 1.0f, air), pitch * m_rng.range(0.96f, 1.04f), lerp(260.0f, 20000.0f, air * air));
    const float fall = 1.0f / (1.0f + p.distance / 14.0f);
    q.gain *= fall;
    q.delay = std::min(q.delay, 2.5f);
    m_device->add(std::make_shared<OneShotVoice>(t[size_t(m_rng.pick(int(t.size())))], q));
}

void Sounds::flat(const std::string& name, float gain, float pitch)
{
    const auto& t = takes(name);
    if (t.empty())
        return;
    OneShotVoice::Params q;
    q.gain = gain;
    q.pitch = pitch;
    q.bus = Bus::Interface;
    m_device->add(std::make_shared<OneShotVoice>(t[size_t(m_rng.pick(int(t.size())))], q));
}

void Sounds::loop(const std::string& name, float gain, float pitch, float cutoff)
{
    Loop& l = m_loops[name];
    if (!l.voice) {
        const auto& t = takes(name);
        if (t.empty())
            return;
        l.voice = std::make_shared<LoopVoice>(t[0], Bus::Effects, m_rng.range(0.0f, t[0]->seconds()));
        m_device->add(l.voice);
    }
    l.want = gain;
    l.voice->pitch = pitch;
    l.voice->cutoffHz = cutoff;
}

void Sounds::update(float dt, float volume)
{
    m_device->masterVolume = volume;
    for (auto& [name, l] : m_loops) {
        l.gain += (l.want - l.gain) * std::min(1.0f, dt * 3.0f);
        if (l.voice)
            l.voice->gain = l.gain;
        l.want = 0;
    }
}

} // namespace farwake
