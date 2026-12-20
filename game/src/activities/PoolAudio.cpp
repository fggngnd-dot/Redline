#include "activities/PoolAudio.h"

#include "activities/BarDarts.h"
#include "activities/Pool.h"

#include <redline/Audio.h>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::activities {

using redline::audio::ClipPtr;
using redline::audio::OneShotVoice;
using redline::audio::SoundBank;

PoolAudio::PoolAudio(redline::audio::AudioDevice& device) : m_device(device)
{
    SoundBank& bank = SoundBank::shared();
    m_click = bank.takes("pool/click");
    m_cue = bank.takes("pool/cue");
    m_cushion = bank.takes("pool/cushion");
    m_pocket = bank.takes("pool/pocket");
    m_break = bank.takes("pool/break");
    m_dart = bank.takes("pool/dart");
}

void PoolAudio::play(const std::vector<ClipPtr>& takes, const glm::vec3& at, float gain, float pitch, const glm::vec3& listener,
                     const glm::vec3& right)
{
    if (takes.empty())
        return;
    auto unit = [&] {
        m_seed = m_seed * 1664525u + 1013904223u;
        return float(m_seed >> 8) / float(1u << 24);
    };
    const glm::vec3 d = at - listener;
    const float dist = glm::length(d);
    const float g = gain / (1.0f + dist * dist * 0.08f);
    if (dist > 30.0f || g < 0.003f)
        return;
    OneShotVoice::Params p;
    p.gain = g;
    p.pan = dist > 0.4f ? glm::dot(d / dist, right) * 0.7f : 0.0f;
    p.pitch = pitch * (0.96f + 0.08f * unit());
    p.cutoffHz = 16000.0f / (1.0f + dist / 40.0f);
    p.delay = dist / 343.0f;
    m_device.add(std::make_shared<OneShotVoice>(takes[size_t(unit() * float(takes.size())) % takes.size()], p));
}

void PoolAudio::update(BarPool& pool, const glm::vec3& listener, const glm::vec3& right, bool paused)
{
    const std::vector<PoolSound> sounds = pool.takeSounds();
    if (paused)
        return;
    int clicks = 0;
    for (const PoolSound& s : sounds) {
        using K = PoolSound::Kind;
        const float hit = 0.12f + 0.88f * s.strength;
        switch (s.kind) {
        case K::Cue:
            play(m_cue, s.position, 0.6f * hit, 1.0f, listener, right);
            if (pool.game().breaking() || s.strength > 0.85f) // (the rack going: the break recording)
                play(m_break, s.position, 0.7f * s.strength, 1.0f, listener, right);
            break;
        case K::Balls:
            if (++clicks <= 6 && !(pool.game().breaking() && clicks > 1)) // a break's dozen knocks are in its recording
                play(m_click, s.position, 0.75f * hit, 0.9f + 0.25f * s.strength, listener, right);
            break;
        case K::Cushion: play(m_cushion, s.position, 0.45f * hit, 1.0f, listener, right); break;
        case K::Pocket: play(m_pocket, s.position, 0.6f, 1.0f, listener, right); break;
        case K::Rack: play(m_click, s.position, 0.4f, 0.8f, listener, right); break;
        }
    }
}

void PoolAudio::update(BarDarts& darts, const glm::vec3& listener, const glm::vec3& right, bool paused)
{
    const std::vector<glm::vec3> thuds = darts.takeThuds();
    if (paused)
        return;
    for (const glm::vec3& at : thuds)
        play(m_dart, at, 0.7f, 1.0f, listener, right);
}

} // namespace sandbox::activities
