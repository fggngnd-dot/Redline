#pragma once
// The adaptive score (audio A4). A cue is a loop of bars at one tempo, split into
// stems that all play in lock-step; the game sets an intensity (0 calm .. 4 heat)
// and each stem glides to its level for it, changes landing on the beat (going
// up) or the bar line (coming down), the way a composer would cut it. Stingers
// (a star gained, the police shaken off, wasted) land on the next beat over the
// stems. The score ducks under dialogue and the police radio by itself, and
// sinks back while the game is paused.
//
// The stems are real recordings of real instruments (tools/music: Claude's
// notes played by the CC0 libraries VSCO 2 CE and VCSL), loaded from
// assets/sounds/score/<cue>/: cue.txt, one .flac per stem, stinger_<name>.flac.

#include <redline/Audio.h>
#include <redline/SoundBank.h>

#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace redline::audio {

constexpr int kIntensityLevels = 5; // 0 calm, 1 tension, 2 action, 3 chase, 4 heat

struct ScoreCue {
    std::string name;
    float bpm = 120.0f;
    int beatsPerBar = 4;
    int bars = 16;
    struct Stem {
        std::string name;
        ClipPtr clip;
        std::array<float, kIntensityLevels> level{}; // gain at each intensity
    };
    std::vector<Stem> stems;
    std::vector<std::pair<std::string, ClipPtr>> stingers;

    double framesPerBeat(float sampleRate) const { return 60.0 / double(bpm) * double(sampleRate); }
    double loopFrames(float sampleRate) const { return framesPerBeat(sampleRate) * beatsPerBar * bars; }
    ClipPtr stinger(const std::string& name) const;
    // assets/sounds/score/<name>/cue.txt and its recordings; nullptr if it isn't there.
    static std::shared_ptr<const ScoreCue> load(SoundBank& bank, const std::string& name);
};

class ScoreVoice final : public Voice {
public:
    // device: whose Dialogue and Radio buses the score ducks under (nullptr: no ducking).
    explicit ScoreVoice(const AudioDevice* device = nullptr) : m_device(device) {}
    Bus bus() const override { return Bus::Music; }
    void render(float* out, int frames, float sampleRate) override;

    // Game thread. Starts the cue (from the top if nothing is playing, else on the next bar line).
    void play(std::shared_ptr<const ScoreCue> cue);
    // 0..4; -1: out (every stem fades over two bars, then the score stops).
    void setIntensity(int level);
    enum class Quantize { Now, Beat, Bar };
    void stinger(const std::string& name, Quantize when = Quantize::Beat);
    // The pause menu sinks the score (1 normal .. 0 silent).
    std::atomic<float> dim{1.0f};

    // For the HUD's dev overlay and the checks.
    int intensity() const { return m_shownLevel.load(); }
    bool playing() const { return m_playing.load(); }
    double beat() const { return m_beatNow.load(); }   // beats since the cue started
    float stemGain(size_t i) const { return i < m_stemShown.size() ? m_stemShown[i].load() : 0.0f; }
    float duck() const { return m_duckShown.load(); }  // 1 = none
    int stingersStarted() const { return m_stingersStarted.load(); }

private:
    struct Stinger {
        ClipPtr clip;
        double at = 0.0;   // frames until it starts
        double pos = 0.0;
    };
    const AudioDevice* m_device;
    std::mutex m_mutex; // guards the requests below (the audio thread only try-locks it)
    std::shared_ptr<const ScoreCue> m_wantCue;
    int m_wantLevel = 0;
    bool m_levelDirty = false, m_cueDirty = false;
    std::vector<std::pair<std::string, Quantize>> m_wantStingers;

    // Audio thread.
    std::shared_ptr<const ScoreCue> m_cue, m_nextCue;
    double m_frame = 0.0; // playhead in the loop
    double m_totalBeats = 0.0;
    int m_level = 0, m_pendingLevel = 0;
    bool m_levelPending = false, m_stopping = false;
    std::array<float, 16> m_gain{}, m_target{}, m_rate{};
    std::vector<Stinger> m_stingers;
    float m_stingerDuck = 1.0f, m_duck = 1.0f, m_dim = 1.0f;
    float m_lpL = 0.0f, m_lpR = 0.0f;

    std::atomic<int> m_shownLevel{0};
    std::atomic<bool> m_playing{false};
    std::atomic<double> m_beatNow{0.0};
    std::array<std::atomic<float>, 16> m_stemShown{};
    std::atomic<float> m_duckShown{1.0f};
    std::atomic<int> m_stingersStarted{0};
};

} // namespace redline::audio
