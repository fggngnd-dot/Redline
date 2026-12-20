#include "redline/Audio.h"
#include "redline/Log.h"
#include "redline/Reverb.h"

#include "miniaudio.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>

namespace redline::audio {

struct AudioDevice::Backend {
    ma_device device{};
    bool initialised = false;
};

namespace {
void dataCallback(ma_device* device, void* output, const void*, ma_uint32 frames)
{
    auto* self = static_cast<AudioDevice*>(device->pUserData);
    float* out = static_cast<float*>(output);
    std::fill(out, out + frames * 2, 0.0f);
    self->mix(out, int(frames));
}
} // namespace

AudioDevice::AudioDevice(bool openDevice)
    : m_backend(std::make_unique<Backend>()), m_env(std::make_unique<Environment>(48000.0f))
{
    if (!openDevice)
        return;
    ma_device_config config = ma_device_config_init(ma_device_type_playback);
    config.playback.format = ma_format_f32;
    config.playback.channels = 2;
    config.sampleRate = 48000;
    config.dataCallback = dataCallback;
    config.pUserData = this;
    config.periodSizeInMilliseconds = 10; // low latency: the engine note follows the pedal
    if (ma_device_init(nullptr, &config, &m_backend->device) != MA_SUCCESS) {
        log::warn("Audio: no sound device, running silent");
        return;
    }
    m_backend->initialised = true;
    m_sampleRate = float(m_backend->device.sampleRate);
    m_deviceName = m_backend->device.playback.name;
    if (ma_device_start(&m_backend->device) != MA_SUCCESS) {
        log::warn("Audio: could not start the sound device, running silent");
        return;
    }
    m_running = true;
    log::info("Audio: " + m_deviceName + " at " + std::to_string(int(m_sampleRate)) + " Hz");
}

AudioDevice::~AudioDevice()
{
    if (m_backend->initialised)
        ma_device_uninit(&m_backend->device);
}

void AudioDevice::add(std::shared_ptr<Voice> voice)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_voices.push_back(std::move(voice));
}

void AudioDevice::remove(const Voice* voice)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_voices.erase(std::remove_if(m_voices.begin(), m_voices.end(), [voice](const auto& v) { return v.get() == voice; }),
                   m_voices.end());
}

void AudioDevice::mix(float* out, int frames)
{
    // Each voice is rendered on its own, then added in at its bus's volume.
    constexpr int kChunk = 4096;
    if (m_scratch.size() < size_t(kChunk * 2)) {
        m_scratch.resize(size_t(kChunk * 2)); // first call only
        m_send.resize(size_t(kChunk * 2));
    }
    float target[kBusCount];
    for (int b = 0; b < kBusCount; ++b)
        target[b] = std::clamp(busVolume[b].load(), 0.0f, 1.0f);
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        const bool hold = paused.load();
        const float reverb = std::clamp(reverbVolume.load(), 0.0f, 1.0f);
        double energy[kBusCount] = {};
        for (int start = 0; start < frames; start += kChunk) {
            const int n = std::min(kChunk, frames - start);
            bool sent = false;
            std::fill(m_send.begin(), m_send.begin() + n * 2, 0.0f);
            for (const auto& v : m_voices) {
                if (hold && v->bus() != Bus::Interface && v->bus() != Bus::Music)
                    continue; // frozen mid-sound until the game resumes
                std::fill(m_scratch.begin(), m_scratch.begin() + n * 2, 0.0f);
                v->render(m_scratch.data(), n, m_sampleRate);
                const int bus = std::clamp(int(v->bus()), 0, kBusCount - 1);
                const float g0 = m_busGain[bus], g1 = target[bus];
                float* o = out + start * 2;
                double e = 0.0;
                for (int i = 0; i < n; ++i) {
                    const float g = g0 + (g1 - g0) * (float(i) / float(n));
                    const float l = m_scratch[size_t(i * 2)] * g, r = m_scratch[size_t(i * 2 + 1)] * g;
                    o[i * 2] += l;
                    o[i * 2 + 1] += r;
                    e += double(l) * l + double(r) * r;
                }
                energy[bus] += e;
                // Its share of the room's reverb (the same bus volume, so turning effects down turns their echo down).
                const float send = v->reverbSend() * reverb;
                if (send > 0.0f && m_env->loaded()) {
                    sent = true;
                    for (int i = 0; i < n * 2; ++i)
                        m_send[size_t(i)] += m_scratch[size_t(i)] * send * g1;
                }
            }
            // The space answers (a frozen game keeps its echo where it was).
            if (m_env->loaded() && !hold && (sent || reverb > 0.0f))
                m_env->process(m_send.data(), out + start * 2, n);
            for (int b = 0; b < kBusCount; ++b)
                m_busGain[b] = target[b];
        }
        m_voices.erase(std::remove_if(m_voices.begin(), m_voices.end(), [](const auto& v) { return v->finished(); }),
                       m_voices.end());
        // The meters: up at once, down over ~0.3 s.
        const float fall = std::exp(-float(frames) / (0.3f * m_sampleRate));
        for (int b = 0; b < kBusCount; ++b) {
            const float rms = frames > 0 ? float(std::sqrt(energy[b] / double(frames * 2))) : 0.0f;
            m_busLevel[b].store(std::max(rms, m_busLevel[b].load() * fall));
        }
    }
    // Soft limiter: loud crashes squash instead of clipping.
    const float gain = masterVolume.load();
    const bool oneChannel = mono.load();
    for (int i = 0; i < frames; ++i) {
        float l = out[i * 2], r = out[i * 2 + 1];
        if (oneChannel)
            l = r = (l + r) * 0.5f;
        out[i * 2] = std::tanh(l * gain);
        out[i * 2 + 1] = std::tanh(r * gain);
    }
}

bool writeWav(const std::string& path, const std::vector<float>& stereo, int sampleRate)
{
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f)
        return false;
    const uint32_t dataBytes = uint32_t(stereo.size() * 2);
    auto u32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto u16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    std::fwrite("RIFF", 1, 4, f);
    u32(36 + dataBytes);
    std::fwrite("WAVEfmt ", 1, 8, f);
    u32(16);
    u16(1);
    u16(2);
    u32(uint32_t(sampleRate));
    u32(uint32_t(sampleRate) * 4);
    u16(4);
    u16(16);
    std::fwrite("data", 1, 4, f);
    u32(dataBytes);
    for (float s : stereo) {
        const auto v = int16_t(std::clamp(s, -1.0f, 1.0f) * 32767.0f);
        std::fwrite(&v, 2, 1, f);
    }
    std::fclose(f);
    return true;
}

} // namespace redline::audio
