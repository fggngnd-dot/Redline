#include "music/GameMusic.h"

#include "Simulation.h"
#include "fight/FightSystem.h"
#include "services/Services.h"

#include <redline/Audio.h>
#include <redline/SoundBank.h>

#include <algorithm>
#include <cmath>

namespace sandbox {

using redline::audio::ScoreVoice;

GameMusic::GameMusic(redline::audio::AudioDevice& device) : m_device(device)
{
    m_voice = std::make_shared<ScoreVoice>(&device);
    m_cue = redline::audio::ScoreCue::load(redline::audio::SoundBank::shared(), "heat");
    m_device.add(m_voice);
}

GameMusic::~GameMusic()
{
    m_device.remove(m_voice.get());
}

void GameMusic::update(const Simulation& sim, bool paused, float dt)
{
    m_voice->dim = paused ? 0.3f : 1.0f;
    if (!m_cue)
        return;
    music::MusicInput in;
    const WantedLevel& wanted = sim.services().wanted();
    in.stars = wanted.stars();
    in.seen = wanted.hot(sim.time());
    in.sinceCombat = std::min(sim.sincePlayerShot(), sim.sinceHurt());
    in.fighting = sim.fight().playerFighting();
    in.wasted = sim.wasted();
    in.busted = sim.busted();
    std::vector<std::string> stingers = m_director.update(in, paused ? 0.0f : dt);
    if (!enabled) {
        if (m_sent != music::Intensity::Out) {
            m_voice->setIntensity(-1);
            m_sent = music::Intensity::Out;
        }
        return;
    }
    const music::Intensity level = m_director.intensity();
    if (level != m_sent) {
        if (level != music::Intensity::Out && (!m_started || !m_voice->playing())) {
            m_voice->play(m_cue); // from the top
            m_started = true;
        }
        m_voice->setIntensity(int(level));
        m_sent = level;
    }
    for (const std::string& s : stingers) {
        // A star or a wasted lands on the next beat of a playing score (or at once without one).
        m_voice->stinger(s, s == "wasted" ? ScoreVoice::Quantize::Now : ScoreVoice::Quantize::Beat);
    }
}

bool renderMusicDemo(const std::string& path)
{
    redline::audio::AudioDevice mixer(false);
    const int sr = int(mixer.sampleRate());
    auto cue = redline::audio::ScoreCue::load(redline::audio::SoundBank::shared(), "heat");
    if (!cue)
        return false;
    auto voice = std::make_shared<ScoreVoice>(&mixer);
    mixer.add(voice);
    music::MusicDirector director;
    std::vector<float> all, block(size_t(512 * 2));
    music::MusicInput in;
    music::Intensity sent = music::Intensity::Out;
    // A stand-in for the dispatcher talking (a real recording on the radio bus), to hear the ducking.
    redline::audio::ClipPtr talk = redline::audio::SoundBank::shared().get("radio/static");
    auto step = [&](float seconds) {
        const float dt = 512.0f / float(sr);
        for (int b = 0; b < int(seconds * float(sr) / 512.0f); ++b) {
            in.sinceCombat += dt;
            for (const std::string& s : director.update(in, dt))
                voice->stinger(s, s == "wasted" ? ScoreVoice::Quantize::Now : ScoreVoice::Quantize::Beat);
            const music::Intensity level = director.intensity();
            if (level != sent) {
                if (level != music::Intensity::Out && !voice->playing())
                    voice->play(cue);
                voice->setIntensity(int(level));
                sent = level;
            }
            std::fill(block.begin(), block.end(), 0.0f);
            mixer.mix(block.data(), 512);
            all.insert(all.end(), block.begin(), block.end());
        }
    };
    step(2.0f);                       // calm: no score
    in.stars = 1;                     // a witness called it in: tension
    step(16.0f);
    in.seen = true;                   // a cop spots you
    in.stars = 2;                     // and it's a chase
    step(18.0f);
    if (talk) {                       // the dispatcher (here: radio static on the radio bus) ducks the score
        redline::audio::OneShotVoice::Params p;
        p.gain = 0.5f;
        p.bus = redline::audio::Bus::Radio;
        mixer.add(std::make_shared<redline::audio::OneShotVoice>(talk, p));
    }
    step(8.0f);
    in.stars = 4;                     // heat
    step(22.0f);
    in.seen = false;                  // you lose them: searching
    step(20.0f);
    in.stars = 0;                     // evaded
    step(14.0f);
    in.sinceCombat = 0.0f;            // a gunfight
    step(14.0f);
    in.wasted = true;                 // wasted
    step(8.0f);
    return redline::audio::writeWav(path, all, sr);
}

} // namespace sandbox
