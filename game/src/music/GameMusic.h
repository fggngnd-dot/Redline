#pragma once
// The score in play (audio A4; many cues since A7): MusicDirector decides
// the cue and its intensity, ScoreVoice plays and hands cues over on the bar.

#include "music/MusicDirector.h"

#include <redline/Music.h>

#include <memory>
#include <string>
#include <vector>

namespace redline::audio {
class AudioDevice;
}

namespace sandbox {

class Simulation;

// The cues the score knows (assets/sounds/score/<name>), loaded once, and how
// the director's choice reaches the ScoreVoice: a cue that isn't there falls
// back to "heat" for the action moods and to silence for the rest.
class ScoreCues {
public:
    explicit ScoreCues(redline::audio::SoundBank& bank);
    std::shared_ptr<const redline::audio::ScoreCue> find(const std::string& name) const;
    std::shared_ptr<const redline::audio::ScoreCue> stings() const { return m_stings; }
    int count() const { return int(m_cues.size()); }
    // Sends the director's cue/intensity/stingers to the voice (only what changed).
    void apply(const music::MusicDirector& director, const std::vector<std::string>& stingers, redline::audio::ScoreVoice& voice,
               bool enabled);

private:
    std::vector<std::shared_ptr<const redline::audio::ScoreCue>> m_cues;
    std::shared_ptr<const redline::audio::ScoreCue> m_stings;
    std::string m_sentCue;
    music::Intensity m_sent = music::Intensity::Out;
};

class GameMusic {
public:
    explicit GameMusic(redline::audio::AudioDevice& device);
    ~GameMusic();

    // Once per frame. dt: game seconds (0 while paused: the score sinks back, quieter and darker).
    void update(const Simulation& sim, bool paused, float dt);
    // Back to no mood at all (the title screen): nothing carries over into play.
    void reset() { m_director = music::MusicDirector{}; m_storyStingers.clear(); }
    // The settings' "Score during play" switch.
    bool enabled = true;
    // Pieces while just exploring (settings "audio.explore_music", off by default).
    bool explorePieces = false;
    // The car radio is playing (it carries calm driving; the score takes over from three stars).
    bool radioOn = false;
    // A mission's music: a cue at an intensity ("" none: the director decides), and its stingers.
    std::string storyCue;
    int storyLevel = 1;
    void storyStinger(const std::string& name) { m_storyStingers.push_back(name); }

    const music::MusicDirector& director() const { return m_director; }
    const redline::audio::ScoreVoice& voice() const { return *m_voice; }
    bool loaded() const { return m_cues.count() > 0; }

private:
    redline::audio::AudioDevice& m_device;
    std::shared_ptr<redline::audio::ScoreVoice> m_voice;
    ScoreCues m_cues;
    music::MusicDirector m_director;
    std::vector<std::string> m_storyStingers;
};

// Writes a listening demo of the score reacting to a scripted run of play
// (exploring by day, sneaking, a fist fight, a star, a car chase, more stars,
// losing them, a gunfight, wasted; exploring at night and in a storm) with the
// dispatcher's lines ducking it, to a WAV file.
bool renderMusicDemo(const std::string& path);

} // namespace sandbox
