#include "redline/Audio.h"
#include "redline/Log.h"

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

AudioDevice::AudioDevice(bool openDevice) : m_backend(std::make_unique<Backend>())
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
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        for (const auto& v : m_voices)
            v->render(out, frames, m_sampleRate);
        m_voices.erase(std::remove_if(m_voices.begin(), m_voices.end(), [](const auto& v) { return v->finished(); }),
                       m_voices.end());
    }
    // Soft limiter: loud crashes squash instead of clipping.
    const float gain = masterVolume.load();
    for (int i = 0; i < frames * 2; ++i)
        out[i] = std::tanh(out[i] * gain);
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
