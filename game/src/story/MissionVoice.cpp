#include "story/MissionVoice.h"

#include "services/DispatchRadio.h"

#include <redline/Log.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <cmath>

namespace sandbox::story {

namespace {

// A made line's key is "<voice>|<text>" (or "<voice>p|<text>" on a phone): the words.
std::string textOf(const std::string& key)
{
    const size_t bar = key.find('|');
    return bar == std::string::npos ? key : key.substr(bar + 1);
}

// The cast's voices (MissionScript's "voice N") as the speech engine's.
RadioLine asRadioLine(const SpokenLine& l)
{
    RadioLine r;
    r.text = l.text;
    r.who = l.who;
    switch (l.voice) {
    case 0: r.voice = RadioVoice::Officer; r.speaker = 0; break; // older man
    case 1: r.voice = RadioVoice::Officer; r.speaker = 1; break; // younger man (Teo)
    case 2: r.voice = RadioVoice::Officer; r.speaker = 2; break; // woman (Roz)
    // More of the cast: the same voices played a little lower or higher (see voicePitch).
    case 4: r.voice = RadioVoice::Officer; r.speaker = 1; break; // a deeper young man (Chuy)
    case 5: r.voice = RadioVoice::Officer; r.speaker = 0; break; // an old man (Pop)
    case 6: r.voice = RadioVoice::Officer; r.speaker = 2; break; // a lighter woman (the teller)
    default: r.voice = RadioVoice::Dispatcher; r.speaker = 0; break; // another woman
    }
    return r;
}

// How much higher (>1) or lower (<1) a voice is played than its speaker.
float voicePitch(int voice)
{
    switch (voice) {
    case 4: return 0.88f;
    case 5: return 0.92f;
    case 6: return 1.08f;
    default: return 1.0f;
    }
}

struct Biquad {
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    static Biquad highPass(float f, float rate)
    {
        const float w = 2.0f * 3.14159265f * f / rate, c = std::cos(w), s = std::sin(w), alpha = s / (2.0f * 0.7071f);
        const float a0 = 1.0f + alpha;
        Biquad q;
        q.b0 = (1.0f + c) * 0.5f / a0;
        q.b1 = -(1.0f + c) / a0;
        q.b2 = (1.0f + c) * 0.5f / a0;
        q.a1 = -2.0f * c / a0;
        q.a2 = (1.0f - alpha) / a0;
        return q;
    }
    static Biquad lowPass(float f, float rate)
    {
        const float w = 2.0f * 3.14159265f * f / rate, c = std::cos(w), s = std::sin(w), alpha = s / (2.0f * 0.7071f);
        const float a0 = 1.0f + alpha;
        Biquad q;
        q.b0 = (1.0f - c) * 0.5f / a0;
        q.b1 = (1.0f - c) / a0;
        q.b2 = (1.0f - c) * 0.5f / a0;
        q.a1 = -2.0f * c / a0;
        q.a2 = (1.0f - alpha) / a0;
        return q;
    }
    float run(float x)
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};

} // namespace

std::vector<float> phoneLine(const std::vector<float>& speech, float rate)
{
    std::vector<float> out(speech.size());
    Biquad hp1 = Biquad::highPass(300.0f, rate), hp2 = Biquad::highPass(300.0f, rate);
    Biquad lp1 = Biquad::lowPass(std::min(3400.0f, rate * 0.45f), rate), lp2 = Biquad::lowPass(std::min(3400.0f, rate * 0.45f), rate);
    for (size_t i = 0; i < speech.size(); ++i) {
        float x = lp2.run(lp1.run(hp2.run(hp1.run(speech[i]))));
        x = std::tanh(x * 1.8f) * 0.75f; // a touch of squash, like a phone's
        out[i] = x;
    }
    return out;
}

class MissionVoice::ClipVoice final : public redline::audio::Voice {
public:
    ClipVoice(std::vector<float> samples, float rate, float volume) : m_samples(std::move(samples)), m_rate(rate), m_volume(volume) {}
    redline::audio::Bus bus() const override { return redline::audio::Bus::Dialogue; }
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
        m_seconds = float(m_pos / double(m_rate));
    }
    float seconds() const { return m_seconds; } // how far into the line the listener is
    bool finished() const override { return m_done; }

private:
    std::vector<float> m_samples;
    float m_rate;
    float m_volume;
    double m_pos = 0.0;
    std::atomic<bool> m_done{false};
    std::atomic<float> m_seconds{0.0f};
};

MissionVoice::MissionVoice(redline::audio::AudioDevice* device) : m_device(device) {}

MissionVoice::~MissionVoice()
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_quit = true;
    }
    m_wake.notify_all();
    if (m_thread.joinable())
        m_thread.join();
    if (m_device && m_playing)
        m_device->remove(m_playing.get());
}

void MissionVoice::ensureStarted()
{
    // The voices load the first time a mission talks (not at start-up).
    if (m_thread.joinable() || !m_device || !m_device->running())
        return;
    m_engine = std::make_unique<SpeechEngine>();
    redline::log::info("Mission voices: " + m_engine->backend());
    m_thread = std::thread([this] { worker(); });
}

std::string MissionVoice::key(const SpokenLine& l)
{
    return std::to_string(l.voice) + (l.phone ? "p|" : "|") + l.text;
}

void MissionVoice::say(const SpokenLine& line)
{
    ensureStarted();
    if (!m_thread.joinable())
        return;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        const std::string k = key(line);
        m_queue.push_back(k);
        m_queueCast.push_back(line.cast);
        const bool known = m_made.count(k) || m_making == k ||
                           std::any_of(m_todo.begin(), m_todo.end(), [&](const SpokenLine& t) { return key(t) == k; });
        if (!known)
            m_todo.push_front(line); // needed now: ahead of the prefetching
    }
    m_wake.notify_one();
}

void MissionVoice::prefetch(const std::vector<SpokenLine>& lines)
{
    ensureStarted();
    if (!m_thread.joinable())
        return;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        for (const SpokenLine& l : lines)
            if (!m_made.count(key(l)))
                m_todo.push_back(l);
    }
    m_wake.notify_one();
}

bool MissionVoice::speaking() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return (m_playing && !m_playing->finished()) || !m_queue.empty();
}

void MissionVoice::stop()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_queue.clear();
    m_queueCast.clear();
    m_playingCast.clear();
    if (m_device && m_playing) {
        m_device->remove(m_playing.get());
        m_playing.reset();
    }
}

void MissionVoice::update(float)
{
    if (!m_device)
        return;
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_playing && m_playing->finished()) {
        m_device->remove(m_playing.get());
        m_playing.reset();
        m_playingCast.clear();
    }
    if (m_playing || m_queue.empty())
        return;
    const auto it = m_made.find(m_queue.front());
    if (it == m_made.end())
        return; // still being made
    m_queue.pop_front();
    m_playingCast = m_queueCast.empty() ? std::string() : m_queueCast.front();
    if (!m_queueCast.empty())
        m_queueCast.pop_front();
    m_playingLips = it->second.lips;
    if (!m_playingCast.empty()) {
        // A recorded take run through Rhubarb beats the sound-based guess.
        const std::string path = "assets/voice/" + m_playingCast + "/" + lipName(textOf(it->first)) + ".lip";
        voice::LipTrack fromFile = voice::loadLipFile(path);
        if (!fromFile.empty())
            m_playingLips = std::move(fromFile);
    }
    m_playing = std::make_shared<ClipVoice>(it->second.samples, it->second.rate, volume);
    m_device->add(m_playing);
}

bool MissionVoice::lips(const std::string& cast, voice::VisemeWeights& out) const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_playing || m_playing->finished() || m_playingCast.empty() || m_playingCast != cast)
        return false;
    out = voice::sampleLips(m_playingLips, m_playing->seconds());
    return true;
}

std::string MissionVoice::speakingCast() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_playing && !m_playing->finished() ? m_playingCast : std::string();
}

std::string MissionVoice::lipName(const std::string& text)
{
    // FNV-1a over the words, lower-cased, spaces and punctuation dropped
    // (so a changed comma doesn't need a new take).
    uint64_t h = 1469598103934665603ull;
    for (const char c : text) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (!std::isalnum(u))
            continue;
        h ^= uint64_t(std::tolower(u));
        h *= 1099511628211ull;
    }
    char buf[17];
    std::snprintf(buf, sizeof buf, "%016llx", static_cast<unsigned long long>(h));
    return buf;
}

void MissionVoice::worker()
{
    for (;;) {
        SpokenLine line;
        {
            std::unique_lock<std::mutex> lock(m_mutex);
            m_wake.wait(lock, [this] { return m_quit || !m_todo.empty(); });
            if (m_quit)
                return;
            line = std::move(m_todo.front());
            m_todo.pop_front();
            if (m_made.count(key(line)))
                continue;
            m_making = key(line);
        }
        std::vector<float> speech;
        float rate = 22050.0f;
        if (!m_engine->speak(asRadioLine(line), speech, rate))
            speech.assign(size_t(rate * 0.2f), 0.0f); // no voice at all: silence (the subtitles still show)
        Clip clip;
        clip.rate = rate * voicePitch(line.voice); // played at another rate: the pitch moves with it
        clip.samples = line.phone ? phoneLine(speech, rate) : std::move(speech);
        // The mouth shapes, timed as it will play (at clip.rate).
        clip.lips = voice::analyseSpeech(clip.samples.data(), clip.samples.size(), clip.rate);
        std::lock_guard<std::mutex> lock(m_mutex);
        m_made[key(line)] = std::move(clip);
        m_making.clear();
        if (m_made.size() > 400)
            m_made.erase(m_made.begin());
    }
}

} // namespace sandbox::story
