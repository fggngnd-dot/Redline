#pragma once
// The police radio: the dispatcher's calls, heard on the air.
//
// No synthetic voices (vvslov, 12-20: assets come from people and real
// recordings, AI generation only as a last resort). Until her lines are
// recorded, each call is a subtitle while the radio keys up, hisses and lets
// go with real walkie-talkie recordings (assets/sounds/radio). SpeechEngine
// is where recorded takes plug in, line by line.
//
// The radio effect is light (a band-limited speaker, a touch of compression,
// faint static, the squelch at each end). Transmissions are made on a worker
// thread and played in order, one voice on the air at a time.

#include "RadioScript.h"

#include <redline/Audio.h>

#include <atomic>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace sandbox {

// Turns radio lines into speech from recorded takes. Blocking: use it off the main thread.
class SpeechEngine {
public:
    SpeechEngine();
    ~SpeechEngine();
    SpeechEngine(const SpeechEngine&) = delete;
    SpeechEngine& operator=(const SpeechEngine&) = delete;

    // Mono samples of `line` in its speaker's voice. False if there's no speech engine at all.
    bool speak(const RadioLine& line, std::vector<float>& samples, float& sampleRate);
    // What's speaking: for now "subtitles only (no recorded voices yet)".
    std::string backend() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m;
};

// Speech through the radio: light band-limiting and compression, faint
// static, the squelch and a short chirp. Field units sound a touch rougher
// than the dispatcher's console. Result at `sampleRate`, mono.
std::vector<float> radioTransmission(const std::vector<float>& speech, float sampleRate, uint32_t seed, RadioVoice voice);

class DispatchRadio {
public:
    explicit DispatchRadio(redline::audio::AudioDevice* device);
    ~DispatchRadio();
    DispatchRadio(const DispatchRadio&) = delete;
    DispatchRadio& operator=(const DispatchRadio&) = delete;

    void say(const RadioLine& line);
    // Once a frame: starts the next transmission when the channel's free.
    void update(float dt);
    std::atomic<float> volume{0.9f};
    bool enabled = true;
    std::string backend() const;

private:
    struct Clip {
        std::vector<float> samples;
        float rate = 22050.0f;
        bool overlap = false;
    };
    class ClipVoice;
    void worker();

    redline::audio::AudioDevice* m_device;
    std::unique_ptr<SpeechEngine> m_engine;
    std::thread m_thread;
    mutable std::mutex m_mutex;
    std::condition_variable m_wake;
    std::deque<RadioLine> m_todo;
    std::deque<Clip> m_ready, m_readyOverlap;
    bool m_quit = false;
    std::shared_ptr<ClipVoice> m_playing, m_playingOverlap;
    float m_gap = 0.0f;
    uint32_t m_seed = 1;
};

} // namespace sandbox
