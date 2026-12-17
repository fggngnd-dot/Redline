#pragma once
// The police radio: a dispatcher reading out calls, descriptions and unit
// traffic in a text-to-speech voice, squeezed through a radio (narrow band,
// a bit of crunch, static, the squelch opening and closing with a chirp).
//
// The voice comes from what the computer already has, so nothing is
// downloaded and nothing needs a licence: on Windows the speech engine
// built into Windows (SAPI, the voices you hear in Narrator); elsewhere the
// espeak-ng program if it's installed (run as a separate program). With
// neither, the radio still chirps and hisses and the words show on screen.
//
// Speech is made on a worker thread (it takes a moment), then played one
// transmission at a time, in order.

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

// Text to mono speech samples. Returns false if there's no speech engine.
bool synthesizeSpeech(const std::string& text, std::vector<float>& samples, float& sampleRate);
// Puts speech through the radio: band-limited, driven, with static, squelch and the chirps.
// `seed` varies the static. The result is at `sampleRate`.
std::vector<float> radioTransmission(const std::vector<float>& speech, float sampleRate, uint32_t seed);

class DispatchRadio {
public:
    explicit DispatchRadio(redline::audio::AudioDevice* device);
    ~DispatchRadio();
    DispatchRadio(const DispatchRadio&) = delete;
    DispatchRadio& operator=(const DispatchRadio&) = delete;

    // Something the dispatcher (or a unit) says. Old lines are dropped if the queue backs up.
    void say(const std::string& text);
    // Once a frame: starts the next transmission when the last one's done.
    void update(float dt);
    std::atomic<float> volume{0.7f};
    bool enabled = true;
    // False if no speech engine was found (only static and chirps).
    bool hasVoice() const { return m_hasVoice; }

private:
    struct Clip {
        std::vector<float> samples;
        float rate = 22050.0f;
    };
    class ClipVoice;
    void worker();

    redline::audio::AudioDevice* m_device;
    std::thread m_thread;
    std::mutex m_mutex;
    std::condition_variable m_wake;
    std::deque<std::string> m_todo;
    std::deque<Clip> m_ready;
    bool m_quit = false;
    std::atomic<bool> m_hasVoice{true};
    std::shared_ptr<ClipVoice> m_playing;
    float m_gap = 0.0f;
    uint32_t m_seed = 1;
};

} // namespace sandbox
