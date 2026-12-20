#pragma once
// The score in play (audio A4): MusicDirector decides, ScoreVoice plays.
// One cue so far ("heat", tools/music/heat.py); more cues can be picked by
// place or mission later on the same stems model.

#include "music/MusicDirector.h"

#include <redline/Music.h>

#include <memory>

namespace redline::audio {
class AudioDevice;
}

namespace sandbox {

class Simulation;

class GameMusic {
public:
    explicit GameMusic(redline::audio::AudioDevice& device);
    ~GameMusic();

    // Once per frame. dt: game seconds (0 while paused: the score sinks back, quieter and darker).
    void update(const Simulation& sim, bool paused, float dt);
    // The settings' "Score during play" switch.
    bool enabled = true;

    const music::MusicDirector& director() const { return m_director; }
    const redline::audio::ScoreVoice& voice() const { return *m_voice; }
    bool loaded() const { return m_cue != nullptr; }

private:
    redline::audio::AudioDevice& m_device;
    std::shared_ptr<redline::audio::ScoreVoice> m_voice;
    std::shared_ptr<const redline::audio::ScoreCue> m_cue;
    music::MusicDirector m_director;
    music::Intensity m_sent = music::Intensity::Out;
    bool m_started = false;
};

// Writes a listening demo of the score reacting to a scripted run of play
// (calm, a star, the police on you, more stars, a gunfight, losing them,
// wasted) with the dispatcher's lines ducking it, to a WAV file.
bool renderMusicDemo(const std::string& path);

} // namespace sandbox
