#pragma once
// Sound output. Every sound playing is a Voice; Redline's voices only play
// real recordings (see SoundBank.h and assets/sounds/CREDITS.md): no
// synthesiser, no generated tones. A voice can still follow the game live
// (an engine's grains follow the revs, a squeal follows the slide).
// Voices are mixed together and sent to the speakers by miniaudio
// (https://miniaud.io, public domain), which uses WASAPI on Windows.
//
// If there is no sound card (a server, a cloud machine), everything still
// works and simply stays silent.

#include <algorithm>
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace redline::audio {

// Which volume slider a voice listens to. Radio is the police scanner and
// dispatcher; Stations is the music radio (car radios, shops, boomboxes).
enum class Bus { Effects, Music, Dialogue, Radio, Interface, Stations, Count };
constexpr int kBusCount = int(Bus::Count);

class Voice {
public:
    virtual ~Voice() = default;
    // Which volume slider turns this voice up and down (default: sound effects).
    virtual Bus bus() const { return Bus::Effects; }
    // Adds `frames` stereo frames (left, right, left, right...) into `out`.
    // Runs on the audio thread: no locks, no allocation, no waiting.
    virtual void render(float* out, int frames, float sampleRate) = 0;
    // Once true, the voice is dropped from the mix.
    virtual bool finished() const { return false; }
    // How much of this voice goes to the space's reverb (Reverb.h): 0 dry.
    virtual float reverbSend() const { return 0.0f; }
};

class Environment;

class AudioDevice {
public:
    // openDevice = false: no speakers, only mix() (for rendering sound to a file).
    explicit AudioDevice(bool openDevice = true);
    ~AudioDevice();
    AudioDevice(const AudioDevice&) = delete;
    AudioDevice& operator=(const AudioDevice&) = delete;

    bool running() const { return m_running; }
    float sampleRate() const { return m_sampleRate; }
    const std::string& deviceName() const { return m_deviceName; }

    void add(std::shared_ptr<Voice> voice);
    void remove(const Voice* voice);
    std::atomic<float> masterVolume{0.8f};
    // Each bus's volume (0..1, on top of the master volume). Changes glide
    // over one audio block, so moving a slider never clicks.
    std::atomic<float> busVolume[kBusCount] = {1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f};
    // The game is paused: every voice but the menus' (Interface and Music buses) holds where
    // it is, silent, and carries on from the same spot when play resumes.
    std::atomic<bool> paused{false};
    // Both speakers play the same mix (for one ear / one speaker).
    std::atomic<bool> mono{false};

    // Mixes every voice into `out` (stereo frames), with the master volume and
    // a soft limiter. The audio thread calls this; tests call it directly to
    // render sound into a file.
    void mix(float* out, int frames);

    // The reverb of the space the listener is in (Reverb.h): load it once, set it every frame.
    Environment& environment() { return *m_env; }
    // The reverb's overall level (the settings' slider), 0..1.
    std::atomic<float> reverbVolume{1.0f};

    // How loud each bus is playing right now (RMS of its last block, after its
    // volume; falls back over ~0.3 s). The score ducks under dialogue and the radio by it.
    float busLevel(Bus bus) const { return m_busLevel[std::clamp(int(bus), 0, kBusCount - 1)].load(); }

private:
    struct Backend;
    std::unique_ptr<Backend> m_backend;
    std::mutex m_mutex;
    std::vector<std::shared_ptr<Voice>> m_voices;
    std::vector<float> m_scratch, m_send;
    std::unique_ptr<Environment> m_env;
    float m_busGain[kBusCount] = {1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f};
    std::atomic<float> m_busLevel[kBusCount] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    float m_sampleRate = 48000.0f;
    bool m_running = false;
    std::string m_deviceName;
};

// Writes stereo float samples as a 16-bit WAV file (for listening to tests).
bool writeWav(const std::string& path, const std::vector<float>& stereo, int sampleRate);

} // namespace redline::audio
