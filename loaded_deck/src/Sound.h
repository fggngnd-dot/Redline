#pragma once
// Everything you hear, all of it recorded (assets/sounds/CREDITS.md). The game
// says each frame what is sounding and where; what nobody mentions fades out.
#include "Core.h"

#include <redline/Reverb.h>
#include <redline/SoundBank.h>

#include <condition_variable>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace deck {

class Sound {
public:
    // speakers: false mixes in memory only, for listening to with a program (hear()).
    explicit Sound(bool speakers);
    ~Sound();
    Sound(const Sound&) = delete;
    Sound& operator=(const Sound&) = delete;

    void begin(float dt, const glm::vec3& ear, const glm::vec3& forward, const glm::vec3& up, bool cut); // cut: you've jumped somewhere else
    void end();

    // A loop all round you. name: "weather/rain_street_2".
    void bed(const std::string& name, float gain, float cutoff = 20000.0f, float pitch = 1.0f);
    // A loop from a place. id tells apart several of the same; near: metres at which it's at full gain.
    void from(const std::string& name, uint32_t id, const glm::vec3& at, float gain, float near, float pitch = 1.0f, const glm::vec3& velocity = glm::vec3(0.0f), float cutoff = 20000.0f);
    // Once, any take of "chips/single".
    void once(const std::string& name, const glm::vec3& at, float gain, float near, float pitch = 1.0f, float cutoff = 20000.0f);
    void onceHere(const std::string& name, float gain, float pitch = 1.0f, float cutoff = 20000.0f);
    // One long record after another, from a place.
    void music(const std::vector<std::string>& records, const glm::vec3& at, float gain, float near, float cutoff = 20000.0f);
    // Which recorded space answers: 0..1 of each.
    void space(redline::audio::Space s, float weight, float wet);
    // True about once every `seconds`, at random.
    bool chance(float seconds) { return m_rng.unit() < m_dt / seconds; }

    void hush(bool on) { m_device.paused = on; }
    // Mixes the next `seconds` and returns how loud they came out (RMS); keeps them for save().
    float hear(float seconds);
    bool save(const std::string& wav) const;
    bool speakers() const { return m_device.running(); }

private:
    using Clips = std::vector<redline::audio::ClipPtr>;
    struct Load { Clips clips; bool ready = false; float unused = 0.0f; bool keep = false; };
    // The recordings, or nothing yet: they're read on another thread the first time.
    const Clips* want(const std::string& name, bool takes);
    static Clips read(const std::string& name, bool takes, float rate);
    void loader();

    struct Loop {
        std::shared_ptr<redline::audio::LoopVoice> voice;
        bool said = false;
        float quiet = 0.0f;
    };
    Loop* loop(const std::string& name, uint32_t id);

    redline::audio::AudioDevice m_device;
    redline::audio::Listener m_ear;
    redline::audio::EnvironmentParams m_space;
    std::map<std::pair<std::string, uint32_t>, Loop> m_loops;
    std::map<std::string, Load> m_loads;
    std::deque<std::pair<std::string, bool>> m_todo;
    std::mutex m_mutex;
    std::condition_variable m_wake;
    bool m_stop = false;
    std::thread m_loader;
    std::string m_record, m_lastTake;
    float m_recordLeft = 0.0f, m_dt = 0.0f;
    size_t m_turn = 0;
    glm::vec3 m_was{0.0f};
    std::vector<float> m_heard;
    Rng m_rng{777};
};

} // namespace deck
