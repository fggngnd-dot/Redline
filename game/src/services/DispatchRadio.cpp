#include "DispatchRadio.h"

#include <redline/Log.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <sapi.h>
#endif

namespace sandbox {

namespace {

constexpr float kPi = 3.14159265358979f;

// A two-pole filter (RBJ cookbook), run in place.
struct Biquad {
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    float x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    static Biquad lowPass(float hz, float rate, float q = 0.707f)
    {
        const float w = 2.0f * kPi * hz / rate, c = std::cos(w), alpha = std::sin(w) / (2.0f * q);
        const float a0 = 1.0f + alpha;
        Biquad f;
        f.b0 = (1.0f - c) * 0.5f / a0;
        f.b1 = (1.0f - c) / a0;
        f.b2 = f.b0;
        f.a1 = -2.0f * c / a0;
        f.a2 = (1.0f - alpha) / a0;
        return f;
    }
    static Biquad highPass(float hz, float rate, float q = 0.707f)
    {
        const float w = 2.0f * kPi * hz / rate, c = std::cos(w), alpha = std::sin(w) / (2.0f * q);
        const float a0 = 1.0f + alpha;
        Biquad f;
        f.b0 = (1.0f + c) * 0.5f / a0;
        f.b1 = -(1.0f + c) / a0;
        f.b2 = f.b0;
        f.a1 = -2.0f * c / a0;
        f.a2 = (1.0f - alpha) / a0;
        return f;
    }
    // A bump around `hz` (the radio speaker's honk).
    static Biquad peak(float hz, float rate, float gainDb, float q)
    {
        const float A = std::pow(10.0f, gainDb / 40.0f), w = 2.0f * kPi * hz / rate, c = std::cos(w);
        const float alpha = std::sin(w) / (2.0f * q), a0 = 1.0f + alpha / A;
        Biquad f;
        f.b0 = (1.0f + alpha * A) / a0;
        f.b1 = -2.0f * c / a0;
        f.b2 = (1.0f - alpha * A) / a0;
        f.a1 = -2.0f * c / a0;
        f.a2 = (1.0f - alpha / A) / a0;
        return f;
    }
    float operator()(float x)
    {
        const float y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
        x2 = x1;
        x1 = x;
        y2 = y1;
        y1 = y;
        return y;
    }
};

struct Noise {
    uint32_t state;
    float operator()()
    {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return float(state & 0xFFFFFF) / float(0x7FFFFF) - 1.0f;
    }
};

// Only plain words go to the speech engine.
std::string clean(const std::string& text)
{
    std::string out;
    for (char ch : text) {
        const unsigned char c = static_cast<unsigned char>(ch);
        if (std::isalnum(c) || c == ' ' || c == ',' || c == '.' || c == '-' || c == '\'' || c == '!' || c == '?')
            out += ch;
        else if (c == ';' || c == ':' || c == '(' || c == ')')
            out += ',';
        else if (c == '"')
            out += " inch ";
        else
            out += ' ';
    }
    return out;
}

#ifdef _WIN32

// SPDFID_WaveFormatEx, spelled out here so no import library has to supply it.
const GUID kWaveFormatExId = {0xC31ADBAE, 0x527F, 0x4ff5, {0xA2, 0x30, 0xF6, 0x2B, 0xB6, 0x1F, 0xF7, 0x0C}};

bool sapiSpeak(const std::string& text, std::vector<float>& samples, float& rate)
{
    struct ComScope {
        bool ok;
        ComScope() : ok(SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) {}
        ~ComScope()
        {
            if (ok)
                CoUninitialize();
        }
    } com;
    ISpVoice* voice = nullptr;
    if (FAILED(CoCreateInstance(CLSID_SpVoice, nullptr, CLSCTX_ALL, IID_ISpVoice, reinterpret_cast<void**>(&voice))) || !voice)
        return false;
    // A woman's voice if there is one (Windows ships "Zira" in US English).
    ISpObjectTokenCategory* category = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_SpObjectTokenCategory, nullptr, CLSCTX_ALL, IID_ISpObjectTokenCategory,
                                   reinterpret_cast<void**>(&category))) &&
        category) {
        if (SUCCEEDED(category->SetId(SPCAT_VOICES, FALSE))) {
            IEnumSpObjectTokens* tokens = nullptr;
            if (SUCCEEDED(category->EnumTokens(L"Gender=Female;Language=409", nullptr, &tokens)) && tokens) {
                ISpObjectToken* token = nullptr;
                ULONG got = 0;
                if (tokens->Next(1, &token, &got) == S_OK && token) {
                    voice->SetVoice(token);
                    token->Release();
                }
                tokens->Release();
            }
        }
        category->Release();
    }
    voice->SetRate(2); // dispatchers talk fast

    IStream* memory = nullptr;
    ISpStream* stream = nullptr;
    bool ok = false;
    if (SUCCEEDED(CreateStreamOnHGlobal(nullptr, TRUE, &memory)) &&
        SUCCEEDED(CoCreateInstance(CLSID_SpStream, nullptr, CLSCTX_ALL, IID_ISpStream, reinterpret_cast<void**>(&stream)))) {
        WAVEFORMATEX format{};
        format.wFormatTag = WAVE_FORMAT_PCM;
        format.nChannels = 1;
        format.nSamplesPerSec = 22050;
        format.wBitsPerSample = 16;
        format.nBlockAlign = 2;
        format.nAvgBytesPerSec = 44100;
        if (SUCCEEDED(stream->SetBaseStream(memory, kWaveFormatExId, &format)) && SUCCEEDED(voice->SetOutput(stream, TRUE))) {
            const std::string plain = clean(text);
            const int n = MultiByteToWideChar(CP_UTF8, 0, plain.c_str(), -1, nullptr, 0);
            std::wstring wide(size_t(std::max(n, 1)), L'\0');
            MultiByteToWideChar(CP_UTF8, 0, plain.c_str(), -1, wide.data(), n);
            if (SUCCEEDED(voice->Speak(wide.c_str(), SPF_DEFAULT | SPF_IS_NOT_XML, nullptr))) {
                STATSTG stat{};
                memory->Stat(&stat, STATFLAG_NONAME);
                const size_t bytes = size_t(stat.cbSize.QuadPart);
                std::vector<int16_t> pcm(bytes / 2);
                LARGE_INTEGER start{};
                memory->Seek(start, STREAM_SEEK_SET, nullptr);
                ULONG read = 0;
                if (!pcm.empty())
                    memory->Read(pcm.data(), ULONG(pcm.size() * 2), &read);
                pcm.resize(read / 2);
                samples.resize(pcm.size());
                for (size_t i = 0; i < pcm.size(); ++i)
                    samples[i] = float(pcm[i]) / 32768.0f;
                rate = 22050.0f;
                ok = !samples.empty();
            }
            voice->SetOutput(nullptr, FALSE);
        }
    }
    if (stream)
        stream->Release();
    if (memory)
        memory->Release();
    voice->Release();
    return ok;
}

#else

// espeak-ng, if installed, as a separate program writing a WAV to its output.
bool espeakSpeak(const std::string& text, std::vector<float>& samples, float& rate)
{
    const std::string command = "espeak-ng -v en-us+f3 -s 172 -p 45 --stdout '" + clean(text) + "' 2>/dev/null";
    FILE* pipe = popen(command.c_str(), "r");
    if (!pipe)
        return false;
    std::vector<unsigned char> wav;
    unsigned char buffer[8192];
    size_t got = 0;
    while ((got = fread(buffer, 1, sizeof buffer, pipe)) > 0)
        wav.insert(wav.end(), buffer, buffer + got);
    pclose(pipe);
    if (wav.size() < 44 || std::memcmp(wav.data(), "RIFF", 4) != 0)
        return false;
    // Walk the chunks to "fmt " and "data" (espeak streams with a 0 or bogus data size: use what's there).
    uint32_t sr = 22050;
    size_t pos = 12, dataAt = 0;
    while (pos + 8 <= wav.size()) {
        uint32_t size = 0;
        std::memcpy(&size, &wav[pos + 4], 4);
        if (std::memcmp(&wav[pos], "fmt ", 4) == 0 && pos + 16 <= wav.size())
            std::memcpy(&sr, &wav[pos + 12], 4);
        if (std::memcmp(&wav[pos], "data", 4) == 0) {
            dataAt = pos + 8;
            break;
        }
        pos += 8 + size;
    }
    if (!dataAt)
        return false;
    const size_t count = (wav.size() - dataAt) / 2;
    samples.resize(count);
    for (size_t i = 0; i < count; ++i) {
        int16_t s = 0;
        std::memcpy(&s, &wav[dataAt + i * 2], 2);
        samples[i] = float(s) / 32768.0f;
    }
    rate = float(sr);
    return !samples.empty();
}

#endif

} // namespace

bool synthesizeSpeech(const std::string& text, std::vector<float>& samples, float& sampleRate)
{
    samples.clear();
#ifdef _WIN32
    return sapiSpeak(text, samples, sampleRate);
#else
    return espeakSpeak(text, samples, sampleRate);
#endif
}

std::vector<float> radioTransmission(const std::vector<float>& speech, float rate, uint32_t seed)
{
    Noise noise{seed * 747796405u + 2891336453u};
    std::vector<float> out;
    auto at = [&](float seconds) { return size_t(seconds * rate); };

    // Squelch opening: a burst of hiss, then the two-tone chirp of the unit keying up.
    for (size_t i = 0; i < at(0.06f); ++i)
        out.push_back(noise() * 0.30f * (1.0f - float(i) / float(at(0.06f))));
    const float tones[2] = {1760.0f, 2240.0f};
    for (float hz : tones)
        for (size_t i = 0; i < at(0.045f); ++i) {
            const float t = float(i) / rate, env = std::min(1.0f, std::min(t, 0.045f - t) * 300.0f);
            out.push_back(std::sin(2.0f * kPi * hz * t) * 0.32f * env);
        }
    for (size_t i = 0; i < at(0.07f); ++i)
        out.push_back(0.0f);

    // The voice, normalised.
    float peak = 1e-4f;
    for (float s : speech)
        peak = std::max(peak, std::abs(s));
    const size_t voiceStart = out.size();
    for (float s : speech)
        out.push_back(s * 0.85f / peak);
    for (size_t i = 0; i < at(0.12f); ++i)
        out.push_back(0.0f);
    const size_t voiceEnd = out.size();
    // Squelch tail: the carrier drops with a short hiss.
    for (size_t i = 0; i < at(0.09f); ++i)
        out.push_back(noise() * 0.38f * (1.0f - float(i) / float(at(0.09f))));

    // The radio: narrow band, a honky little speaker, driven hard, a carrier hiss, the odd crackle.
    Biquad hp1 = Biquad::highPass(380.0f, rate), hp2 = Biquad::highPass(380.0f, rate);
    Biquad lp1 = Biquad::lowPass(3000.0f, rate), lp2 = Biquad::lowPass(3000.0f, rate);
    Biquad honk = Biquad::peak(1500.0f, rate, 5.0f, 1.2f);
    Biquad hissBand = Biquad::highPass(1200.0f, rate);
    const float drive = 3.2f, norm = std::tanh(drive);
    float crackle = 0.0f;
    for (size_t i = 0; i < out.size(); ++i) {
        float s = out[i];
        if (i >= voiceStart && i < voiceEnd) {
            s = std::tanh(s * drive) / norm * 0.8f;
            s += hissBand(noise()) * 0.035f;
            if (noise() > 0.9993f)
                crackle = 0.25f;
            s += crackle * noise();
            crackle *= 0.97f;
        }
        s = honk(lp2(lp1(hp2(hp1(s))))) * 0.7f;
        s = std::round(s * 96.0f) / 96.0f; // a little grit
        out[i] = std::clamp(s, -1.0f, 1.0f);
    }
    return out;
}

// ---------------------------------------------------------------------------

class DispatchRadio::ClipVoice final : public redline::audio::Voice {
public:
    ClipVoice(std::vector<float> samples, float rate, float volume) : m_samples(std::move(samples)), m_rate(rate), m_volume(volume) {}
    void render(float* out, int frames, float sampleRate) override
    {
        const double step = double(m_rate) / double(sampleRate);
        for (int f = 0; f < frames; ++f) {
            const size_t i = size_t(m_pos);
            if (i + 1 >= m_samples.size()) {
                m_done = true;
                return;
            }
            const float t = float(m_pos - double(i));
            const float s = (m_samples[i] * (1.0f - t) + m_samples[i + 1] * t) * m_volume;
            out[f * 2] += s;
            out[f * 2 + 1] += s;
            m_pos += step;
        }
    }
    bool finished() const override { return m_done; }

private:
    std::vector<float> m_samples;
    float m_rate;
    float m_volume;
    double m_pos = 0.0;
    std::atomic<bool> m_done{false};
};

DispatchRadio::DispatchRadio(redline::audio::AudioDevice* device) : m_device(device)
{
    if (m_device && m_device->running())
        m_thread = std::thread([this] { worker(); });
}

DispatchRadio::~DispatchRadio()
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_quit = true;
    }
    m_wake.notify_all();
    if (m_thread.joinable())
        m_thread.join();
    if (m_playing && m_device)
        m_device->remove(m_playing.get());
}

void DispatchRadio::say(const std::string& text)
{
    if (!enabled || !m_thread.joinable() || text.empty())
        return;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_todo.push_back(text);
        while (m_todo.size() + m_ready.size() > 6 && !m_todo.empty())
            m_todo.pop_front(); // backed up: the oldest news goes
    }
    m_wake.notify_one();
}

void DispatchRadio::worker()
{
    bool warned = false;
    for (;;) {
        std::string text;
        {
            std::unique_lock<std::mutex> lock(m_mutex);
            m_wake.wait(lock, [this] { return m_quit || !m_todo.empty(); });
            if (m_quit)
                return;
            text = std::move(m_todo.front());
            m_todo.pop_front();
        }
        std::vector<float> speech;
        float rate = 22050.0f;
        if (!synthesizeSpeech(text, speech, rate)) {
            m_hasVoice = false;
            if (!warned)
                redline::log::info("Police radio: no speech engine found (static and chirps only)");
            warned = true;
            speech.assign(size_t(rate * 0.35f), 0.0f); // just the carrier
        }
        Clip clip;
        clip.rate = rate;
        clip.samples = radioTransmission(speech, rate, uint32_t(text.size()) * 2654435761u ^ m_seed++);
        std::lock_guard<std::mutex> lock(m_mutex);
        m_ready.push_back(std::move(clip));
    }
}

void DispatchRadio::update(float dt)
{
    if (!m_device)
        return;
    if (m_playing && m_playing->finished()) {
        m_device->remove(m_playing.get());
        m_playing.reset();
        m_gap = 0.55f; // a breath between transmissions
    }
    m_gap = std::max(0.0f, m_gap - dt);
    if (m_playing || m_gap > 0.0f)
        return;
    Clip clip;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_ready.empty())
            return;
        clip = std::move(m_ready.front());
        m_ready.pop_front();
    }
    if (!enabled)
        return;
    m_playing = std::make_shared<ClipVoice>(std::move(clip.samples), clip.rate, volume.load());
    m_device->add(m_playing);
}

} // namespace sandbox
