#include "redline/SoundBank.h"

#include "redline/Acoustics.h"

#include "redline/Log.h"
#include "redline/Textures.h"

#include "miniaudio.h"

#include <algorithm>
#include <cmath>
#include <filesystem>

namespace redline::audio {

namespace {
constexpr float kTwoPi = 6.28318531f;

float lowPassCoefficient(float cutoffHz, float sampleRate)
{
    if (cutoffHz >= sampleRate * 0.45f)
        return 1.0f;
    return 1.0f - std::exp(-kTwoPi * cutoffHz / sampleRate);
}
} // namespace

float Clip::mono(double frame) const
{
    const size_t n = frames();
    if (n == 0)
        return 0.0f;
    const size_t i = size_t(frame);
    if (i + 1 >= n)
        return channels == 2 ? 0.5f * (samples[(n - 1) * 2] + samples[(n - 1) * 2 + 1]) : samples[n - 1];
    const float t = float(frame - double(i));
    if (channels == 2) {
        const float a = 0.5f * (samples[i * 2] + samples[i * 2 + 1]);
        const float b = 0.5f * (samples[i * 2 + 2] + samples[i * 2 + 3]);
        return a + (b - a) * t;
    }
    return samples[i] + (samples[i + 1] - samples[i]) * t;
}

void Clip::stereo(double frame, float& left, float& right) const
{
    if (channels != 2) {
        left = right = mono(frame);
        return;
    }
    const size_t n = frames();
    if (n == 0) {
        left = right = 0.0f;
        return;
    }
    size_t i = size_t(frame);
    if (i + 1 >= n) {
        left = samples[(n - 1) * 2];
        right = samples[(n - 1) * 2 + 1];
        return;
    }
    const float t = float(frame - double(i));
    left = samples[i * 2] + (samples[i * 2 + 2] - samples[i * 2]) * t;
    right = samples[i * 2 + 1] + (samples[i * 2 + 3] - samples[i * 2 + 1]) * t;
}

SoundBank::SoundBank(std::string folder, float sampleRate) : m_folder(std::move(folder)), m_rate(sampleRate) {}

SoundBank& SoundBank::shared()
{
    static SoundBank bank(assetPath("sounds"), 48000.0f);
    // The measured head for headphones (audio A6) lives with the sounds.
    static const bool head = [] {
        const bool ok = loadHrtf((assetPath("sounds") + "/hrtf/kemar.hrtf").c_str());
        if (!ok)
            log::warn("No measured head (sounds/hrtf/kemar.hrtf): headphones use the head model");
        return ok;
    }();
    (void)head;
    return bank;
}

int SoundBank::loadedCount() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    int n = 0;
    for (const auto& [name, clip] : m_clips)
        n += clip ? 1 : 0;
    return n;
}

ClipPtr SoundBank::get(const std::string& name)
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        auto it = m_clips.find(name);
        if (it != m_clips.end())
            return it->second;
    }
    ClipPtr clip = load(name);
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_clips.emplace(name, clip).first->second;
}

std::vector<ClipPtr> SoundBank::takes(const std::string& name)
{
    std::vector<ClipPtr> out;
    for (int i = 1; i < 64; ++i) {
        const std::string file = m_folder + "/" + name + "_" + std::to_string(i) + ".flac";
        std::error_code ec;
        if (!std::filesystem::exists(std::filesystem::path(file), ec))
            break;
        if (ClipPtr c = get(name + "_" + std::to_string(i)))
            out.push_back(c);
    }
    if (out.empty()) {
        if (ClipPtr c = get(name))
            out.push_back(c);
    }
    return out;
}

ClipPtr SoundBank::load(const std::string& name)
{
    const std::string path = m_folder + "/" + name + ".flac";
    ma_decoder_config config = ma_decoder_config_init(ma_format_f32, 0, ma_uint32(m_rate));
    ma_decoder decoder;
    if (ma_decoder_init_file(path.c_str(), &config, &decoder) != MA_SUCCESS) {
        log::warn("Sound: missing " + path + " (re-run CMake configure to copy assets/sounds)");
        return nullptr;
    }
    auto clip = std::make_shared<Clip>();
    clip->name = name;
    clip->channels = int(std::min<ma_uint32>(decoder.outputChannels, 2));
    clip->rate = float(decoder.outputSampleRate);
    const int fileChannels = int(decoder.outputChannels);
    std::vector<float> block(size_t(4096 * fileChannels));
    for (;;) {
        ma_uint64 got = 0;
        if (ma_decoder_read_pcm_frames(&decoder, block.data(), 4096, &got) != MA_SUCCESS && got == 0)
            break;
        if (got == 0)
            break;
        for (ma_uint64 f = 0; f < got; ++f)
            for (int c = 0; c < clip->channels; ++c)
                clip->samples.push_back(block[size_t(f) * size_t(fileChannels) + size_t(c)]);
    }
    ma_decoder_uninit(&decoder);
    if (clip->samples.empty()) {
        log::warn("Sound: " + path + " is empty");
        return nullptr;
    }
    return clip;
}

void panGains(float pan, float& left, float& right)
{
    const float a = (std::clamp(pan, -1.0f, 1.0f) + 1.0f) * 0.25f * 3.14159265f;
    left = std::cos(a);
    right = std::sin(a);
}

// ---- One-shots ----------------------------------------------------------------

OneShotVoice::OneShotVoice(ClipPtr clip, const Params& p) : m_clip(std::move(clip)), m_p(p)
{
    if (!m_clip) {
        m_done = true;
        return;
    }
    panGains(p.pan, m_gl, m_gr);
    m_pos = double(std::max(p.start, 0.0f)) * m_clip->rate;
    m_end = double(m_clip->frames());
    if (p.length > 0.0f)
        m_end = std::min(m_end, m_pos + double(p.length) * m_clip->rate);
    m_wait = int(std::max(p.delay, 0.0f) * 48000.0f);
}

void OneShotVoice::render(float* out, int frames, float sampleRate)
{
    if (m_done)
        return;
    const double step = double(m_clip->rate) / double(sampleRate) * double(std::max(m_p.pitch, 0.05f));
    const float a = lowPassCoefficient(m_p.cutoffHz, sampleRate);
    const double fade = 0.02 * m_clip->rate; // a short fade at a cut end, so it never clicks
    const float spread = m_p.spread >= 0.0f ? std::min(m_p.spread, 1.0f) : (m_clip->channels == 2 ? 0.35f : 0.0f);
    if (m_p.spatial)
        m_panner.begin(m_p.azimuth, m_p.elevation, sampleRate, frames);
    for (int n = 0; n < frames; ++n) {
        if (m_wait > 0) {
            --m_wait;
            continue;
        }
        if (m_pos >= m_end - 1.0) {
            m_done = true;
            return;
        }
        float l, r;
        m_clip->stereo(m_pos, l, r);
        if (m_p.length > 0.0f && m_end - m_pos < fade)
            l *= float((m_end - m_pos) / fade), r *= float((m_end - m_pos) / fade);
        m_lpL += (l - m_lpL) * a;
        m_lpR += (r - m_lpR) * a;
        if (m_p.spatial) {
            float sl, sr;
            m_panner.process(0.5f * (m_lpL + m_lpR), sl, sr);
            out[n * 2] += (sl * (1.0f - spread) + m_lpL * 0.7f * spread) * m_p.gain;
            out[n * 2 + 1] += (sr * (1.0f - spread) + m_lpR * 0.7f * spread) * m_p.gain;
        } else if (m_clip->channels == 2) {
            // A stereo recording keeps its width, leaning toward the pan side.
            out[n * 2] += m_lpL * m_p.gain * std::min(1.0f, m_gl * 1.41f);
            out[n * 2 + 1] += m_lpR * m_p.gain * std::min(1.0f, m_gr * 1.41f);
        } else {
            out[n * 2] += m_lpL * m_p.gain * m_gl;
            out[n * 2 + 1] += m_lpR * m_p.gain * m_gr;
        }
        m_pos += step;
    }
}

OneShotVoice::Params OneShotVoice::placed(const Placement& where, float gain, float pitch, float cutoffHz)
{
    Params p;
    p.gain = gain * where.gainScale;
    p.pitch = pitch * where.doppler;
    p.cutoffHz = std::min(cutoffHz, where.cutoffHz);
    p.delay = where.delay;
    p.pan = where.pan;
    p.spatial = true;
    p.azimuth = where.azimuth;
    p.elevation = where.elevation;
    p.send = where.send;
    return p;
}

void LoopVoice::place(const Placement& where, float g, float p, float cut)
{
    gain = g * where.gainScale;
    pitch = p * where.doppler;
    cutoffHz = std::min(cut, where.cutoffHz);
    pan = where.pan;
    azimuth = where.azimuth;
    elevation = where.elevation;
    send = where.send;
    spatial = true;
}

// ---- Loops --------------------------------------------------------------------

LoopVoice::LoopVoice(ClipPtr clip, Bus bus, float startAt) : m_clip(std::move(clip)), m_bus(bus)
{
    if (m_clip && m_clip->frames() > 0)
        m_pos = std::fmod(double(startAt) * m_clip->rate, double(m_clip->frames()));
}

void LoopVoice::render(float* out, int frames, float sampleRate)
{
    if (!m_clip || m_clip->frames() < 2)
        return;
    const float glide = 1.0f - std::exp(-1.0f / (0.03f * sampleRate));
    const float g = gain.load(std::memory_order_relaxed), p = pitch.load(std::memory_order_relaxed);
    const float pn = pan.load(std::memory_order_relaxed), cut = cutoffHz.load(std::memory_order_relaxed);
    if (g <= 0.0f && m_gain < 1e-4f) {
        // Silent: keep the loop moving so it comes back in a natural place.
        m_pos = std::fmod(m_pos + double(frames) * m_clip->rate / sampleRate * m_pitch, double(m_clip->frames()));
        return;
    }
    const double length = double(m_clip->frames());
    const bool spatialNow = spatial.load(std::memory_order_relaxed);
    const float sp = spread.load(std::memory_order_relaxed);
    const float spr = sp >= 0.0f ? std::min(sp, 1.0f) : (m_clip->channels == 2 ? 0.35f : 0.0f);
    if (spatialNow)
        m_panner.begin(azimuth.load(std::memory_order_relaxed), elevation.load(std::memory_order_relaxed), sampleRate, frames);
    for (int n = 0; n < frames; ++n) {
        m_gain += (g - m_gain) * glide;
        m_pitch += (p - m_pitch) * glide;
        m_pan += (pn - m_pan) * glide;
        m_cut += (cut - m_cut) * glide;
        float l, r;
        m_clip->stereo(m_pos, l, r);
        if (m_pos + 1.0 >= length) { // wrap: blend the last sample into the first
            float l0, r0;
            m_clip->stereo(0.0, l0, r0);
            const float t = float(m_pos - std::floor(m_pos));
            l += (l0 - l) * t;
            r += (r0 - r) * t;
        }
        const float a = lowPassCoefficient(m_cut, sampleRate);
        m_lpL += (l - m_lpL) * a;
        m_lpR += (r - m_lpR) * a;
        if (spatialNow) {
            float sl, sr;
            m_panner.process(0.5f * (m_lpL + m_lpR), sl, sr);
            out[n * 2] += (sl * (1.0f - spr) + m_lpL * 0.7f * spr) * m_gain;
            out[n * 2 + 1] += (sr * (1.0f - spr) + m_lpR * 0.7f * spr) * m_gain;
            m_pos += double(m_clip->rate) / double(sampleRate) * double(std::max(m_pitch, 0.05f));
            if (m_pos >= length)
                m_pos -= length;
            continue;
        }
        float gl, gr;
        panGains(m_pan, gl, gr);
        if (m_clip->channels == 2) {
            out[n * 2] += m_lpL * m_gain * std::min(1.0f, gl * 1.41f);
            out[n * 2 + 1] += m_lpR * m_gain * std::min(1.0f, gr * 1.41f);
        } else {
            out[n * 2] += m_lpL * m_gain * gl;
            out[n * 2 + 1] += m_lpR * m_gain * gr;
        }
        m_pos += double(m_clip->rate) / double(sampleRate) * double(std::max(m_pitch, 0.05f));
        if (m_pos >= length)
            m_pos -= length;
    }
}

} // namespace redline::audio
