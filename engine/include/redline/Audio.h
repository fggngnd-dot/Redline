#pragma once
// Sound output. Every sound in Redline is a Voice: a little program that
// writes its samples on the fly (an engine whose pitch follows the revs, a
// tyre squeal that follows the slide), rather than a recording played back.
// Voices are mixed together and sent to the speakers by miniaudio
// (https://miniaud.io, public domain), which uses WASAPI on Windows.
//
// If there is no sound card (a server, a cloud machine), everything still
// works and simply stays silent.

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace redline::audio {

class Voice {
public:
    virtual ~Voice() = default;
    // Adds `frames` stereo frames (left, right, left, right...) into `out`.
    // Runs on the audio thread: no locks, no allocation, no waiting.
    virtual void render(float* out, int frames, float sampleRate) = 0;
    // Once true, the voice is dropped from the mix.
    virtual bool finished() const { return false; }
};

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

    // Mixes every voice into `out` (stereo frames), with the master volume and
    // a soft limiter. The audio thread calls this; tests call it directly to
    // render sound into a file.
    void mix(float* out, int frames);

private:
    struct Backend;
    std::unique_ptr<Backend> m_backend;
    std::mutex m_mutex;
    std::vector<std::shared_ptr<Voice>> m_voices;
    float m_sampleRate = 48000.0f;
    bool m_running = false;
    std::string m_deviceName;
};

// Writes stereo float samples as a 16-bit WAV file (for listening to tests).
bool writeWav(const std::string& path, const std::vector<float>& stereo, int sampleRate);

} // namespace redline::audio
