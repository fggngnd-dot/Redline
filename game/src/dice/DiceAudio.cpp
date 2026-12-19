#include "dice/DiceAudio.h"

#include "Simulation.h"
#include "dice/DiceSystem.h"

#include <redline/Audio.h>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::dice {

using redline::audio::ClipPtr;
using redline::audio::OneShotVoice;
using redline::audio::SoundBank;

DiceAudio::DiceAudio(redline::audio::AudioDevice& device) : m_device(device)
{
    SoundBank& bank = SoundBank::shared();
    m_clack = bank.takes("dice/clack");
    m_shake = bank.takes("dice/shake");
    m_grab = bank.takes("dice/grab");
    m_bills = bank.takes("dice/bills");
}

void DiceAudio::play(const std::vector<ClipPtr>& takes, const glm::vec3& at, float gain, float pitch, float cutoff,
                     const glm::vec3& listener, const glm::vec3& right)
{
    if (takes.empty())
        return;
    auto unit = [&] {
        m_seed = m_seed * 1664525u + 1013904223u;
        return float(m_seed >> 8) / float(1u << 24);
    };
    const glm::vec3 d = at - listener;
    const float dist = glm::length(d);
    const float g = gain / (1.0f + dist * dist * 0.11f); // small, close sounds
    if (dist > 28.0f || g < 0.004f)
        return;
    OneShotVoice::Params p;
    p.gain = g;
    p.pan = dist > 0.5f ? glm::dot(d / dist, right) * 0.75f : 0.0f;
    p.pitch = pitch * (0.94f + 0.12f * unit());
    p.cutoffHz = cutoff / (1.0f + dist / 60.0f);
    p.delay = dist / 343.0f;
    m_device.add(std::make_shared<OneShotVoice>(takes[size_t(unit() * float(takes.size())) % takes.size()], p));
    ++m_played;
}

void DiceAudio::update(Simulation& sim, const glm::vec3& listener, const glm::vec3& right, bool paused)
{
    const std::vector<DiceCue> cues = sim.dice().takeCues();
    if (paused)
        return;
    const float muffle = sim.playerCar() ? 0.35f : 1.0f;
    for (const DiceCue& c : cues) {
        using K = DiceCue::Kind;
        const float hit = (0.10f + 0.9f * c.strength * c.strength) * muffle;
        switch (c.kind) {
        case K::Ground: play(m_clack, c.position, 0.75f * hit, 1.0f, 15000.0f, listener, right); break;
        case K::Wall: play(m_clack, c.position, 0.85f * hit, 0.93f, 12000.0f, listener, right); break;
        case K::Die: play(m_clack, c.position, 0.70f * hit, 1.12f, 18000.0f, listener, right); break;
        case K::Shoe: play(m_clack, c.position, 0.30f * hit, 0.80f, 2500.0f, listener, right); break;
        case K::Shake: play(m_shake, c.position, 0.6f * c.strength * muffle, 1.0f, 12000.0f, listener, right); break;
        case K::Grab: play(m_grab, c.position, 0.55f * c.strength * muffle, 1.0f, 14000.0f, listener, right); break;
        case K::Bills: play(m_bills, c.position, 0.50f * c.strength * muffle, 0.9f, 11000.0f, listener, right); break;
        }
    }
}

} // namespace sandbox::dice
