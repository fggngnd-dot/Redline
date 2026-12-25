#include "VoiceFace.h"

#include <redline/Audio.h>
#include <redline/Log.h>
#include <redline/SoundBank.h>
#include <redline/Textures.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace sandbox {

namespace {

enum Part { Open, Lips, Wide, Raise, Purse, TongueUp, TongueOut, Parts };

struct Pose {
    const char* names;               // the sounds made this way
    std::array<float, Parts> to;     // open, lips apart, wide, upper lip up, round, tongue up, tongue out
    std::array<float, Parts> cares;  // how much it insists on each (0: whatever the neighbours do)
};

// Vowels own the jaw and the rounding; the tongue's consonants mostly borrow them.
const Pose kPoses[] = {
    {" pau ", {0.00f, 0.00f, 0.00f, 0.00f, 0.00f, 0.0f, 0.0f}, {0.5f, 0.5f, 0.5f, 0.5f, 0.4f, 0.4f, 0.4f}},
    {" aa ay ", {0.62f, 0.15f, 0.08f, 0.10f, 0.00f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.8f, 0.8f}},
    {" ae aw ", {0.54f, 0.25f, 0.26f, 0.18f, 0.00f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.8f, 0.8f}},
    {" ah ax hh ", {0.36f, 0.20f, 0.08f, 0.05f, 0.00f, 0.0f, 0.0f}, {0.8f, 0.8f, 0.6f, 0.6f, 0.6f, 0.8f, 0.8f}},
    {" eh ey ", {0.36f, 0.28f, 0.32f, 0.18f, 0.00f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.8f, 0.8f}},
    {" ih iy y ", {0.17f, 0.34f, 0.46f, 0.24f, 0.00f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.8f, 0.8f}},
    {" ao oy ", {0.48f, 0.05f, 0.00f, 0.05f, 0.50f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.8f, 0.8f}},
    {" ow ", {0.32f, 0.05f, 0.00f, 0.00f, 0.95f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 1.0f, 2.2f, 0.8f, 0.8f}},
    {" uw uh ", {0.17f, 0.12f, 0.00f, 0.00f, 1.15f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.6f, 1.0f, 2.6f, 0.8f, 0.8f}},
    {" w ", {0.09f, 0.08f, 0.00f, 0.00f, 1.25f, 0.0f, 0.0f}, {1.2f, 1.0f, 1.8f, 1.0f, 3.2f, 0.8f, 0.8f}},
    {" r er ", {0.20f, 0.22f, 0.00f, 0.10f, 0.45f, 0.2f, 0.0f}, {0.7f, 0.7f, 0.8f, 0.7f, 0.7f, 0.8f, 0.8f}},
    {" l ", {0.24f, 0.22f, 0.10f, 0.12f, 0.00f, 1.0f, 0.0f}, {0.6f, 0.6f, 0.3f, 0.4f, 0.2f, 1.6f, 0.8f}},
    {" t d n ", {0.14f, 0.30f, 0.14f, 0.12f, 0.00f, 0.8f, 0.0f}, {0.6f, 0.6f, 0.3f, 0.4f, 0.15f, 1.4f, 0.8f}},
    {" th dh ", {0.18f, 0.34f, 0.10f, 0.15f, 0.00f, 0.0f, 1.0f}, {0.9f, 0.9f, 0.3f, 0.5f, 0.2f, 0.8f, 1.8f}},
    {" s z ", {0.07f, 0.46f, 0.26f, 0.20f, 0.00f, 0.4f, 0.0f}, {1.4f, 1.2f, 0.5f, 0.6f, 0.25f, 0.8f, 0.8f}},
    {" sh zh ch jh ", {0.08f, 0.50f, 0.00f, 0.25f, 0.62f, 0.3f, 0.0f}, {1.4f, 1.2f, 0.6f, 0.7f, 0.9f, 0.8f, 0.8f}},
    {" k g ng ", {0.20f, 0.22f, 0.10f, 0.08f, 0.00f, 0.0f, 0.0f}, {0.5f, 0.5f, 0.2f, 0.3f, 0.1f, 0.6f, 0.8f}},
    {" m b p ", {0.05f, 0.00f, 0.04f, 0.00f, 0.00f, 0.0f, 0.0f}, {0.7f, 0.8f, 0.2f, 0.4f, 0.1f, 0.4f, 0.4f}},
    {" f v ", {0.10f, 0.05f, 0.08f, 0.10f, 0.00f, 0.0f, 0.0f}, {1.2f, 0.8f, 0.3f, 0.4f, 0.2f, 0.5f, 0.5f}},
};

const Pose& poseOf(const std::string& sound)
{
    const std::string key = " " + sound + " ";
    for (const Pose& p : kPoses)
        if (std::string(p.names).find(key) != std::string::npos)
            return p;
    return kPoses[0];
}

bool oneOf(const std::string& sound, const char* names) { return std::string(names).find(" " + sound + " ") != std::string::npos; }

float ease(float x)
{
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

} // namespace

bool SpeechTrack::parse(const std::string& file)
{
    sounds.clear();
    std::istringstream in(file);
    for (std::string l; std::getline(in, l);) {
        if (!l.empty() && l[0] == '#') {
            text = l.size() > 2 ? l.substr(2) : "";
            continue;
        }
        std::istringstream s(l);
        Sound q;
        if (s >> q.start >> q.end >> q.name >> q.loud && q.end > q.start)
            sounds.push_back(q);
    }
    return !sounds.empty();
}

MouthShape SpeechTrack::at(float t) const
{
    // How long before and after itself a sound shows: the lips round early.
    constexpr std::array<float, Parts> kBefore{0.050f, 0.045f, 0.060f, 0.050f, 0.085f, 0.040f, 0.040f}, kAfter{0.050f, 0.045f, 0.050f, 0.050f, 0.055f, 0.030f, 0.030f};
    std::array<float, Parts> sum{}, weight{};
    float shut = 0.0f, tuck = 0.0f, stress = 0.0f;
    int word = 0, count = 0;
    bool pause = false;
    for (const Sound& s : sounds) {
        ++count;
        pause = pause || (s.name == "pau" && s.end - s.start > 0.06f && t >= s.start && t < s.end);
        if (s.end < t - 0.4f || s.start > t + 0.4f)
            continue;
        const Pose& p = poseOf(s.name);
        // Louder is wider: a mumbled "ah" hardly opens.
        const float jaw = oneOf(s.name, " aa ae ah ao aw ax ay eh er ey ih iy ow oy uh uw ") ? 0.62f + 0.48f * s.loud : 1.0f;
        for (size_t k = 0; k < Parts; ++k) {
            const float off = t < s.start ? (s.start - t) / kBefore[k] : t > s.end ? (t - s.end) / kAfter[k] : 0.0f;
            const float w = p.cares[k] * std::exp(-off * off) + 1e-6f * std::exp(-off);
            sum[k] += w * p.to[k] * (k == Open ? jaw : 1.0f);
            weight[k] += w;
        }
        // These happen whatever is around them: fully there as the sound begins, let go as it ends.
        const float here = ease(1.0f - (s.start + 0.006f - t) / 0.055f) * ease(1.0f - (t - (s.end - 0.012f)) / 0.050f);
        if (oneOf(s.name, " m b p "))
            shut = std::max(shut, here);
        if (oneOf(s.name, " f v "))
            tuck = std::max(tuck, here);
        if (jaw != 1.0f && s.loud > 0.75f)
            if (const float now = (s.loud - 0.75f) * 4.0f * std::exp(-std::pow((t - 0.5f * (s.start + s.end)) / 0.19f, 2.0f)); now > stress) {
                stress = now;
                word = count;
            }
    }
    std::array<float, Parts> v{};
    for (size_t k = 0; k < Parts; ++k)
        v[k] = weight[k] > 0.0f ? sum[k] / weight[k] : 0.0f;
    MouthShape m;
    const float apart = 1.0f - shut;
    m.open = v[Open] * apart * (1.0f - tuck) + 0.11f * tuck * apart;
    m.part = v[Lips] * apart * (1.0f - tuck);
    m.raise = v[Raise] * apart;
    m.wide = v[Wide];
    m.purse = v[Purse] * (1.0f - 0.5f * tuck);
    m.press = 0.30f * shut;
    m.tuck = tuck * apart;
    m.tongueUp = v[TongueUp] * apart;
    m.tongueOut = v[TongueOut] * apart;
    m.stress = std::clamp(stress, 0.0f, 1.0f);
    m.word = word;
    m.pause = pause;
    return m;
}

TeoVoice::TeoVoice(redline::audio::AudioDevice* device) : m_device(device)
{
    const std::string folder = redline::assetPath("voice/teo");
    m_bank = std::make_unique<redline::audio::SoundBank>(folder, 48000.0f);
    std::error_code ec;
    for (const auto& f : std::filesystem::directory_iterator(folder, ec)) {
        if (f.path().extension() != ".mouth")
            continue;
        std::ifstream in(f.path());
        std::stringstream all;
        all << in.rdbuf();
        SpeechTrack track;
        if (track.parse(all.str()))
            m_tracks[f.path().stem().string()] = std::move(track);
        else
            redline::log::warn("No sounds in " + f.path().string());
    }
}

TeoVoice::~TeoVoice() { stop(); }

std::string TeoVoice::slotOf(const std::string& line)
{
    std::string out;
    for (const char ch : line) {
        const unsigned char c = static_cast<unsigned char>(ch);
        if (std::isalnum(c))
            out += char(std::tolower(c));
        else if (c != '\'' && c < 128 && !out.empty() && out.back() != '_') // an apostrophe closes up: "can't" -> cant
            out += '_';
    }
    out = out.substr(0, 48);
    while (!out.empty() && out.back() == '_')
        out.pop_back();
    return out;
}

bool TeoVoice::say(const std::string& line)
{
    const std::string slot = slotOf(line);
    if (!m_tracks.count(slot))
        return false;
    m_next.push_back(slot);
    return true;
}

void TeoVoice::start(const std::string& slot)
{
    m_now = &m_tracks.at(slot);
    m_t = 0.0f;
    m_began = std::chrono::steady_clock::now();
    const redline::audio::ClipPtr clip = m_device ? m_bank->get(slot) : nullptr;
    if (!clip)
        return;
    redline::audio::OneShotVoice::Params p;
    p.bus = redline::audio::Bus::Dialogue;
    auto voice = std::make_shared<redline::audio::OneShotVoice>(clip, p);
    m_device->add(voice);
    m_playing = voice.get();
    m_voice = voice;
}

void TeoVoice::stop()
{
    if (m_device && m_playing)
        m_device->remove(static_cast<const redline::audio::OneShotVoice*>(m_playing));
    m_voice.reset();
    m_playing = nullptr;
    m_now = nullptr;
    m_next.clear();
}

void TeoVoice::update(float dt, bool counted)
{
    if (m_now) {
        m_t = counted ? m_t + dt : std::chrono::duration<float>(std::chrono::steady_clock::now() - m_began).count();
        if (m_t > m_now->length() + 0.25f) { // a breath before the next line
            m_now = nullptr;
            m_voice.reset();
            m_playing = nullptr;
        }
    }
    if (!m_now && !m_next.empty()) {
        const std::string slot = m_next.front();
        m_next.erase(m_next.begin());
        start(slot);
    }
    if (m_now)
        m_shape = m_now->at(m_t + 0.028f); // drawn a frame later, and the lips are a touch ahead of the sound
}

} // namespace sandbox
