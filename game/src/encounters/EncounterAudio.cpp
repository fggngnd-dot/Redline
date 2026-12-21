#include "encounters/EncounterAudio.h"

#include "Simulation.h"
#include "encounters/Encounters.h"

#include <redline/Audio.h>
#include <redline/Textures.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <glm/geometric.hpp>

namespace sandbox::encounters {

using redline::audio::ClipPtr;
using redline::audio::OneShotVoice;
using redline::audio::SoundBank;

EncounterAudio::EncounterAudio(redline::audio::AudioDevice& device) : m_device(device)
{
    SoundBank& bank = SoundBank::shared();
    m_scream = bank.takes("people/scream");
    m_fall = bank.takes("people/body_fall");
    m_panic = bank.takes("people/crowd_panic");
    m_grab = bank.takes("dice/grab");
    m_whoosh = bank.takes("fight/whoosh");
    m_voices = std::make_unique<SoundBank>(redline::assetPath("voice"), 48000.0f);
    // Which slots are recorded (so a missing take is silence, not a warning for each of ~100 lines).
    std::error_code ec;
    for (const auto& f : std::filesystem::directory_iterator(redline::assetPath("voice/encounters"), ec))
        if (f.path().extension() == ".flac")
            m_recorded.insert(f.path().stem().string());
}

EncounterAudio::~EncounterAudio() = default;

void EncounterAudio::play(const ClipPtr& clip, const glm::vec3& at, float gain, float pitch, float cutoff, float reach,
                          const glm::vec3& listener, const glm::vec3& right)
{
    if (!clip)
        return;
    const glm::vec3 d = at - listener;
    const float dist = glm::length(d);
    const float g = gain / (1.0f + (dist / reach) * (dist / reach) * 4.0f);
    if (dist > reach * 3.0f || g < 0.003f)
        return;
    OneShotVoice::Params p;
    p.gain = g;
    p.pan = dist > 0.5f ? glm::dot(d / dist, right) * 0.75f : 0.0f;
    p.pitch = pitch;
    p.cutoffHz = cutoff / (1.0f + dist / 80.0f);
    p.delay = dist / 343.0f;
    m_device.add(std::make_shared<OneShotVoice>(clip, p));
    ++m_played;
}

void EncounterAudio::playAny(const std::vector<ClipPtr>& takes, const glm::vec3& at, float gain, float pitch, float cutoff, float reach,
                             const glm::vec3& listener, const glm::vec3& right)
{
    if (takes.empty())
        return;
    m_seed = m_seed * 1664525u + 1013904223u;
    const float u = float(m_seed >> 8) / float(1u << 24);
    play(takes[size_t(u * float(takes.size())) % takes.size()], at, gain, pitch * (0.95f + 0.1f * u), cutoff, reach, listener, right);
}

void EncounterAudio::update(Simulation& sim, const std::vector<Spoken>& lines, const glm::vec3& listener, const glm::vec3& right, bool paused)
{
    const std::vector<Cue> cues = sim.encounters().takeCues();
    if (paused)
        return;
    const float muffle = sim.playerCar() ? 0.45f : 1.0f; // through the car's glass
    const float cut = sim.playerCar() ? 3500.0f : 16000.0f;
    for (const Cue& c : cues) {
        switch (c.kind) {
        // The screams are women's takes: a man's is the same take lower (not a new sound).
        case Cue::Kind::Scream: playAny(m_scream, c.position, 0.9f * c.strength * muffle, c.female ? 1.0f : 0.8f, cut, 45.0f, listener, right); break;
        case Cue::Kind::Gasp: playAny(m_scream, c.position, 0.25f * c.strength * muffle, c.female ? 1.05f : 0.85f, cut * 0.5f, 18.0f, listener, right); break;
        case Cue::Kind::Thud: playAny(m_fall, c.position, 0.8f * c.strength * muffle, 1.0f, cut, 25.0f, listener, right); break;
        case Cue::Kind::Grab:
            playAny(m_grab, c.position, 0.6f * c.strength * muffle, 0.9f, cut, 12.0f, listener, right);
            playAny(m_whoosh, c.position, 0.35f * c.strength * muffle, 1.1f, cut, 10.0f, listener, right);
            break;
        case Cue::Kind::Panic: playAny(m_panic, c.position, 0.55f * c.strength * muffle, 1.0f, cut, 60.0f, listener, right); break;
        }
    }
    // Recorded lines: the take for the speaker's voice (".f"/".m") if there is one, else the plain slot.
    for (const Spoken& s : lines) {
        if (s.slot.empty())
            continue;
        const std::string base = "encounters/" + s.slot;
        const std::string own = s.slot + (s.female ? ".f" : ".m");
        ClipPtr clip = m_recorded.count(own) ? m_voices->get("encounters/" + own) : nullptr;
        if (!clip && m_recorded.count(s.slot))
            clip = m_voices->get(base);
        if (!clip)
            continue;
        play(clip, s.position, (s.shout ? 1.0f : 0.7f) * muffle, 1.0f, cut, s.shout ? 40.0f : 16.0f, listener, right);
        ++m_voiced;
    }
}

} // namespace sandbox::encounters
