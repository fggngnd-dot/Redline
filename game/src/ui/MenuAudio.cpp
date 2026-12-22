#include "ui/MenuAudio.h"

#include <redline/SoundBank.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace sandbox::ui {

using redline::audio::Bus;
using redline::audio::OneShotVoice;
using redline::audio::SoundBank;

// --- The menu theme -----------------------------------------------------------
// A recorded hip-hop loop, faded in and out, and muffled behind the pause menu
// (as if heard through a wall).
class MenuMusic final : public redline::audio::Voice {
public:
    std::atomic<float> level{0.0f};
    std::atomic<bool> muffled{false};
    MenuMusic() : m_clip(SoundBank::shared().get("music/menu_theme")) {}
    redline::audio::Bus bus() const override { return Bus::Music; }

    void render(float* out, int frames, float sr) override
    {
        if (!m_clip || m_clip->frames() < 2)
            return;
        const float target = level.load();
        const float muffle = muffled.load() ? 1.0f : 0.0f;
        const double step = double(m_clip->rate) / double(sr), length = double(m_clip->frames());
        for (int i = 0; i < frames; ++i) {
            m_gain += (target - m_gain) * (1.0f / (sr * 0.8f)); // ~1 s fades
            m_muffle += (muffle - m_muffle) * (1.0f / (sr * 0.3f));
            if (m_gain < 1e-4f && target <= 0.0f)
                continue; // silent: hold the song where it is
            float l, r;
            m_clip->stereo(m_pos, l, r);
            m_pos += step;
            if (m_pos >= length - 1.0)
                m_pos -= length - 1.0;
            const float cutoff = 18000.0f * (1.0f - m_muffle) + 700.0f * m_muffle;
            const float a = 1.0f - std::exp(-6.2831853f * cutoff / sr);
            m_lpL += (l - m_lpL) * a;
            m_lpR += (r - m_lpR) * a;
            const float g = m_gain * 0.8f * (1.0f - 0.35f * m_muffle);
            out[i * 2] += m_lpL * g;
            out[i * 2 + 1] += m_lpR * g;
        }
    }

private:
    redline::audio::ClipPtr m_clip;
    double m_pos = 0.0;
    float m_gain = 0.0f, m_muffle = 0.0f, m_lpL = 0.0f, m_lpR = 0.0f;
};

namespace {
// The sting: the recording starts with the engine cranking; starting here puts
// its big rev on the hit, kStingHit seconds in.
constexpr float kRevFrom = 0.65f;
} // namespace

MenuAudio::MenuAudio(redline::audio::AudioDevice& device) : m_device(device), m_music(std::make_shared<MenuMusic>())
{
    m_device.add(m_music);
}

MenuAudio::~MenuAudio() { m_device.remove(m_music.get()); }

void MenuAudio::playSting()
{
    SoundBank& bank = SoundBank::shared();
    OneShotVoice::Params rev;
    rev.bus = Bus::Music;
    rev.gain = 0.75f;
    rev.start = kRevFrom;
    rev.length = kStingHit + 0.12f;
    m_device.add(std::make_shared<OneShotVoice>(bank.get("ui/sting_rev"), rev));
    OneShotVoice::Params hit;
    hit.bus = Bus::Music;
    hit.gain = 0.9f;
    hit.delay = kStingHit;
    m_device.add(std::make_shared<OneShotVoice>(bank.get("ui/sting_hit"), hit));
}

void MenuAudio::setMusic(float level, bool muffled)
{
    m_music->level = level;
    m_music->muffled = muffled;
}

void MenuAudio::play(UiSound sound)
{
    const char* name = "ui/move";
    float gain = 0.5f, pitch = 1.0f;
    switch (sound) {
    case UiSound::Move: name = "ui/move"; gain = 0.35f; break;
    case UiSound::Confirm: name = "ui/confirm"; gain = 0.55f; break;
    case UiSound::Back: name = "ui/back"; gain = 0.45f; break;
    case UiSound::Slider: name = "ui/slider"; gain = 0.3f; pitch = 1.15f; break;
    case UiSound::Error: name = "ui/error"; gain = 0.5f; break;
    }
    OneShotVoice::Params p;
    p.bus = Bus::Interface;
    p.gain = gain;
    p.pitch = pitch;
    m_device.add(std::make_shared<OneShotVoice>(SoundBank::shared().get(name), p));
}

bool renderMenuAudioDemo(const std::string& path)
{
    redline::audio::AudioDevice mixer(false);
    const int sr = int(mixer.sampleRate());
    MenuAudio menu(mixer);
    menu.playSting();
    std::vector<float> all, block(size_t(512 * 2));
    auto run = [&](float seconds) {
        for (int b = 0; b < int(seconds * float(sr) / 512.0f); ++b) {
            std::fill(block.begin(), block.end(), 0.0f);
            mixer.mix(block.data(), 512);
            all.insert(all.end(), block.begin(), block.end());
        }
    };
    run(4.0f);
    for (UiSound s : {UiSound::Move, UiSound::Move, UiSound::Confirm, UiSound::Slider, UiSound::Back, UiSound::Error}) {
        menu.play(s);
        run(0.5f);
    }
    menu.setMusic(1.0f, false);
    run(60.0f);
    return redline::audio::writeWav(path, all, sr);
}

} // namespace sandbox::ui
