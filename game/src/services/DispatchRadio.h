#pragma once
// The police radio: the dispatcher and the units talking, out loud.
//
// Voices, best first:
//  1. Piper neural voices (natural, human-sounding). Piper (MIT licence) and
//     the voices (public domain recordings) are downloaded into
//     bin/assets/voices when CMake configures, and run offline as a separate
//     program. The dispatcher has her own voice; each unit gets one of the
//     officers' voices.
//  2. The speech engine built into Windows (SAPI): a woman's voice for
//     dispatch, men's and women's voices for the units where installed.
//  3. espeak-ng, if it's installed (Linux).
// With none of them the radio still keys up and the subtitles show.
//
// Clarity first: the radio effect is light (a band-limited speaker, a touch
// of compression, faint static, the squelch at each end) and never covers
// the words. Speech is made on a worker thread and played in order. The
// main channel carries the call and the units answering, one at a time with
// a short gap; background traffic from other units plays quieter on a
// second channel and can talk over it, like a real radio.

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

// Turns radio lines into speech. Blocking: use it off the main thread.
class SpeechEngine {
public:
    SpeechEngine();
    ~SpeechEngine();
    SpeechEngine(const SpeechEngine&) = delete;
    SpeechEngine& operator=(const SpeechEngine&) = delete;

    // Mono samples of `line` in its speaker's voice. False if there's no speech engine at all.
    bool speak(const RadioLine& line, std::vector<float>& samples, float& sampleRate);
    // "Piper neural voices", "Windows speech", "espeak-ng" or "no speech engine".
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
