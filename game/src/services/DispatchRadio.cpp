#include "DispatchRadio.h"

#include <redline/SoundBank.h>

#include <redline/Log.h>
#include <redline/Textures.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>

namespace sandbox {

namespace {

constexpr float kPi = 3.14159265358979f;

// A two-pole filter (RBJ cookbook).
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

} // namespace

// ---- The speech engine ---------------------------------------------------------------
//
// No synthetic voices (vvslov's rule, 12-20: assets are made by people and
// real recordings; AI generation only as a last resort). The police radio,
// the mission cast and the phone speak only through recorded takes, and none
// are recorded yet: every line is shown as a subtitle, and the radio still
// keys up, hisses and squelches with real walkie-talkie recordings.

struct SpeechEngine::Impl {
    int heard = 0, unrecorded = 0;
};

SpeechEngine::SpeechEngine() : m(std::make_unique<Impl>()) {}
SpeechEngine::~SpeechEngine() = default;

std::string SpeechEngine::backend() const
{
    if (m->heard == 0)
        return "subtitles only (no recorded voices yet)";
    return "recorded takes (" + std::to_string(m->heard) + " lines heard, " + std::to_string(m->unrecorded) + " as subtitles)";
}

std::string SpeechEngine::lineId(const std::string& text)
{
    // Trimmed and lower case, so a stray capital or space in a script doesn't lose the take.
    size_t a = 0, b = text.size();
    while (a < b && std::isspace(static_cast<unsigned char>(text[a])))
        ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(text[b - 1])))
        --b;
    uint32_t h = 2166136261u;
    for (size_t i = a; i < b; ++i) {
        h ^= uint32_t(static_cast<unsigned char>(std::tolower(static_cast<unsigned char>(text[i]))));
        h *= 16777619u;
    }
    char buf[9];
    std::snprintf(buf, sizeof buf, "%08x", h);
    return buf;
}

std::string SpeechEngine::takeName(const RadioLine& line)
{
    std::string who;
    for (char ch : line.who.empty() ? std::string("dispatch") : line.who) {
        const unsigned char c = static_cast<unsigned char>(ch);
        if (std::isalnum(c))
            who += char(std::tolower(c));
        else if (!who.empty() && who.back() != '_')
            who += '_';
    }
    while (!who.empty() && who.back() == '_')
        who.pop_back();
    return "voice/" + (who.empty() ? std::string("dispatch") : who) + "/" + lineId(line.text);
}

bool SpeechEngine::speak(const RadioLine& line, std::vector<float>& samples, float& rate)
{
    // A real recorded take of this line (assets/sounds/voice/<speaker>/<line id>.flac,
    // see assets/sounds/voice/README.md), or nothing: the caller shows the subtitle.
    samples.clear();
    auto& bank = redline::audio::SoundBank::shared();
    const std::string name = takeName(line);
    std::error_code ec;
    // Checked first: most lines have no take yet, and the bank reports every missing file.
    if (std::filesystem::exists(std::filesystem::path(bank.folder()) / (name + ".flac"), ec)) {
        if (redline::audio::ClipPtr c = bank.get(name)) {
            samples.resize(c->frames());
            for (size_t i = 0; i < samples.size(); ++i)
                samples[i] = c->mono(double(i));
            rate = c->rate;
        }
    }
    if (samples.empty()) {
        ++m->unrecorded;
        return false;
    }
    ++m->heard;
    return true;
}

static float openMicSeconds(const std::string& text)
{
    // How long the key is held when there's no voice: about as long as a short
    // burst of the line would take (radio bursts run ~1.3 s), never a long hiss.
    size_t words = 0;
    bool inWord = false;
    for (char c : text) {
        const bool letter = c != ' ' && c != '\t' && c != '\n';
        if (letter && !inWord)
            ++words;
        inWord = letter;
    }
    return std::clamp(0.35f + 0.06f * float(words), 0.45f, 1.4f);
}

// ---- The radio effect ---------------------------------------------------------------

std::vector<float> radioTransmission(const std::vector<float>& speech, float rate, uint32_t seed, RadioVoice voice)
{
    // The radio's own noises are real recordings (a walkie-talkie keying up,
    // its squelch tail, static between stations).
    auto& bank = redline::audio::SoundBank::shared();
    const auto tails = bank.takes("radio/squelch_tail");
    const redline::audio::ClipPtr keyUp = bank.get("radio/key_up"), hissClip = bank.get("radio/static");
    const bool field = voice != RadioVoice::Dispatcher; // a car radio or a shoulder mic: a touch rougher
    std::vector<float> out;
    auto at = [&](float seconds) { return size_t(seconds * rate); };
    auto append = [&](const redline::audio::ClipPtr& clip, float gain) {
        if (!clip)
            return;
        const double step = double(clip->rate) / double(rate);
        for (double f = 0.0; f < double(clip->frames()); f += step)
            out.push_back(clip->mono(f) * gain);
    };

    // Keying up.
    append(keyUp, field ? 0.22f : 0.15f);
    for (size_t i = 0; i < at(0.06f); ++i)
        out.push_back(0.0f);

    // The voice, levelled by its loudness (not its loudest peak), so every speaker sits at the same volume.
    double energy = 0.0;
    size_t voiced = 0;
    for (float s : speech)
        if (std::abs(s) > 0.01f) {
            energy += double(s) * s;
            ++voiced;
        }
    const float rms = voiced ? float(std::sqrt(energy / double(voiced))) : 0.1f;
    const float gain = std::min(0.2f / std::max(rms, 1e-4f), 12.0f);
    const size_t voiceStart = out.size();
    for (float s : speech)
        out.push_back(s * gain);
    for (size_t i = 0; i < at(0.08f); ++i)
        out.push_back(0.0f);
    const size_t voiceEnd = out.size();
    // Letting go: the squelch tail.
    if (!tails.empty())
        append(tails[seed % tails.size()], field ? 0.3f : 0.2f);

    // The radio: the band speech is understood in, opened up to where consonants
    // live (s, t, k, f sit at 3-7 kHz; dispatch's console line is cleaner than a car
    // radio), the boxy low-mids cut so vowels don't smear, a lift for presence,
    // gentle compression, and faint recorded static under the voice. Nothing that covers words.
    const float low = field ? 260.0f : 190.0f, high = std::min(field ? 4400.0f : 6000.0f, rate * 0.45f);
    Biquad hp1 = Biquad::highPass(low, rate), hp2 = Biquad::highPass(low, rate);
    Biquad lp1 = Biquad::lowPass(high, rate), lp2 = Biquad::lowPass(high, rate);
    Biquad mud = Biquad::peak(380.0f, rate, field ? -4.0f : -5.0f, 0.8f);
    Biquad presence = Biquad::peak(2900.0f, rate, field ? 4.0f : 4.5f, 0.8f);
    Biquad air = Biquad::peak(field ? 3900.0f : 5200.0f, rate, field ? 1.5f : 2.0f, 1.0f);
    const float drive = field ? 1.5f : 1.15f, norm = std::tanh(drive);
    double hissPos = hissClip ? double(seed % 9973u) / 9973.0 * double(hissClip->frames()) : 0.0;
    const double hissStep = hissClip ? double(hissClip->rate) / double(rate) : 0.0;
    for (size_t i = 0; i < out.size(); ++i) {
        float s = out[i];
        if (i >= voiceStart && i < voiceEnd) {
            s = std::tanh(s * drive) / norm * 0.75f; // quiet syllables come up, peaks stay put
            if (hissClip) {
                s += hissClip->mono(hissPos) * (field ? 0.06f : 0.03f);
                hissPos += hissStep;
                if (hissPos >= double(hissClip->frames() - 1))
                    hissPos = 0.0;
            }
        }
        s = air(presence(mud(lp2(lp1(hp2(hp1(s)))))));
        out[i] = std::clamp(s, -0.98f, 0.98f);
    }
    return out;
}

// ---- Playing it ---------------------------------------------------------------------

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
    if (m_device && m_device->running()) {
        m_engine = std::make_unique<SpeechEngine>();
        redline::log::info("Police radio voice: " + m_engine->backend());
        m_thread = std::thread([this] { worker(); });
    }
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
    if (m_device) {
        if (m_playing)
            m_device->remove(m_playing.get());
        if (m_playingOverlap)
            m_device->remove(m_playingOverlap.get());
    }
}

std::string DispatchRadio::backend() const { return m_engine ? m_engine->backend() : "off"; }

void DispatchRadio::say(const RadioLine& line)
{
    if (!enabled || !m_thread.joinable() || line.text.empty())
        return;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (line.urgent)
            m_todo.push_front(line);
        else
            m_todo.push_back(line);
        // Backed up: background chatter goes first, then the oldest news.
        while (m_todo.size() + m_ready.size() > 8 && !m_todo.empty()) {
            auto chatter = std::find_if(m_todo.begin(), m_todo.end(), [](const RadioLine& l) { return l.overlap; });
            if (chatter != m_todo.end())
                m_todo.erase(chatter);
            else
                m_todo.pop_front();
        }
    }
    m_wake.notify_one();
}

void DispatchRadio::worker()
{
    for (;;) {
        RadioLine line;
        {
            std::unique_lock<std::mutex> lock(m_mutex);
            m_wake.wait(lock, [this] { return m_quit || !m_todo.empty(); });
            if (m_quit)
                return;
            line = std::move(m_todo.front());
            m_todo.pop_front();
        }
        std::vector<float> speech;
        float rate = 22050.0f;
        if (!m_engine->speak(line, speech, rate))
            speech.assign(size_t(rate * openMicSeconds(line.text)), 0.0f); // no voice: the key-up, a little static, the squelch
        Clip clip;
        clip.rate = rate;
        clip.overlap = line.overlap;
        clip.samples = radioTransmission(speech, rate, uint32_t(line.text.size()) * 2654435761u ^ m_seed++, line.voice);
        std::lock_guard<std::mutex> lock(m_mutex);
        (line.overlap ? m_readyOverlap : m_ready).push_back(std::move(clip));
    }
}

void DispatchRadio::update(float dt)
{
    if (!m_device)
        return;
    if (m_playing && m_playing->finished()) {
        m_device->remove(m_playing.get());
        m_playing.reset();
        m_gap = 0.35f; // a breath between transmissions
    }
    if (m_playingOverlap && m_playingOverlap->finished()) {
        m_device->remove(m_playingOverlap.get());
        m_playingOverlap.reset();
        m_gap = 0.5f;
    }
    m_gap = std::max(0.0f, m_gap - dt);
    Clip main, side;
    bool startMain = false, startSide = false;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        // One voice on the air at a time: the main traffic first, background traffic
        // only in the quiet between (it never talks over a call).
        if (!m_playing && !m_playingOverlap && m_gap <= 0.0f && !m_ready.empty()) {
            main = std::move(m_ready.front());
            m_ready.pop_front();
            startMain = true;
        } else if (!m_playing && !m_playingOverlap && m_gap <= 0.0f && m_ready.empty() && !m_readyOverlap.empty() &&
                   std::none_of(m_todo.begin(), m_todo.end(), [](const RadioLine& l) { return !l.overlap; })) {
            side = std::move(m_readyOverlap.front());
            m_readyOverlap.pop_front();
            startSide = true;
        }
    }
    if (!enabled)
        return;
    if (startMain) {
        m_playing = std::make_shared<ClipVoice>(std::move(main.samples), main.rate, volume.load());
        m_device->add(m_playing);
    }
    if (startSide) {
        m_playingOverlap = std::make_shared<ClipVoice>(std::move(side.samples), side.rate, volume.load() * 0.7f);
        m_device->add(m_playingOverlap);
    }
}

} // namespace sandbox
