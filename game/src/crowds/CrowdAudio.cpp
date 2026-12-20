#include "crowds/CrowdAudio.h"

#include "acoustics/SceneAcoustics.h"

#include <redline/Audio.h>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::crowds {

using redline::audio::LoopVoice;
using redline::audio::OneShotVoice;
using redline::audio::SoundBank;

namespace {

uint32_t step(uint32_t& s)
{
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
}
float unit(uint32_t& s) { return float(step(s) & 0xFFFFFFu) / float(0x1000000); }

// Metres from the listener to the venue's ground (0 inside it).
float outside(const Venue& v, const glm::vec3& at)
{
    const glm::vec2 p{at.x, at.z};
    return glm::length(glm::max(glm::max(v.min - p, p - v.max), glm::vec2(0.0f)));
}

} // namespace

CrowdAudio::CrowdAudio(redline::audio::AudioDevice& device) : m_device(device)
{
    SoundBank& bank = SoundBank::shared();
    auto loop = [&](const char* name, float offset) -> std::shared_ptr<LoopVoice> {
        const auto t = bank.takes(name);
        if (t.empty())
            return nullptr;
        auto v = std::make_shared<LoopVoice>(t[0], redline::audio::Bus::Effects, offset);
        v->gain = 0.0f;
        m_device.add(v);
        return v;
    };
    m_ballparkBed = loop("crowd/ballpark_bed", 0.0f);
    m_stadiumBed = loop("crowd/stadium_bed", 3.0f);
    m_booLoop = loop("crowd/boo_loop", 1.0f);
    m_cheer = bank.takes("crowd/cheer");
    m_roar = bank.takes("crowd/roar");
    m_groan = bank.takes("crowd/groan");
    m_boo = bank.takes("crowd/boo");
    m_clap = bank.takes("crowd/clap");
    m_organ = bank.takes("crowd/organ");
    m_stretch = bank.takes("crowd/stretch_song");
    m_vendor = bank.takes("crowd/vendor");
}

void CrowdAudio::play(const std::vector<ClipPtr>& takes, const glm::vec3& at, float gain, const glm::vec3& listener,
                      const glm::vec3& right, float cutoff)
{
    if (takes.empty() || gain < 0.004f)
        return;
    OneShotVoice::Params p = placedOneShot(at, listener, right, gain, 0.96f + 0.08f * unit(m_seed), cutoff);
    p.spread = 0.8f; // a crowd is all round you, not a point
    m_device.add(std::make_shared<OneShotVoice>(takes[step(m_seed) % takes.size()], p));
}

void CrowdAudio::update(const CrowdSystem& crowds, const std::vector<CrowdMoment>& moments, const glm::vec3& listener,
                        const glm::vec3& right, float dt)
{
    float ballpark = 0.0f, stadium = 0.0f, booTarget = 0.0f;
    float bpCut = 20000.0f, stCut = 20000.0f;
    const Venue* nearest = nullptr;
    float nearestD = 1e9f;
    for (const Venue& v : crowds.venues()) {
        if (v.order.empty() || v.fans.empty())
            continue;
        const float d = outside(v, listener);
        if (d < nearestD)
            nearestD = d, nearest = &v;
        const float full = float(v.fans.size()) / float(v.order.size());
        // Inside the bowl the murmur is all round you; outside it falls off
        // and the walls take the top off it.
        const float reach = 1.0f / (1.0f + (d / 70.0f) * (d / 70.0f));
        const float g = (0.25f + 0.55f * full) * (0.75f + 0.5f * v.excitement) * reach;
        const float cut = d <= 0.0f ? 18000.0f : 9000.0f / (1.0f + d / 40.0f);
        if (v.football) {
            stadium = std::max(stadium, g);
            stCut = cut;
        } else {
            ballpark = std::max(ballpark, g);
            bpCut = cut;
        }
    }
    if (m_ballparkBed) {
        m_ballparkBed->gain = ballpark;
        m_ballparkBed->cutoffHz = bpCut;
    }
    if (m_stadiumBed) {
        m_stadiumBed->gain = stadium;
        m_stadiumBed->cutoffHz = stCut;
    }
    for (const CrowdMoment& m : moments) {
        const std::vector<Venue>& vs = crowds.venues();
        if (m.venue < 0 || m.venue >= int(vs.size()))
            continue;
        const Venue& v = vs[size_t(m.venue)];
        const float d = outside(v, listener);
        if (d > 800.0f)
            continue;
        const float reach = 1.0f / (1.0f + (d / 90.0f) * (d / 90.0f));
        const float cut = d <= 0.0f ? 18000.0f : 9000.0f / (1.0f + d / 40.0f);
        // From the stands round the listener: the venue's middle (inside, the reverb and spread do the rest).
        const glm::vec3 at = d <= 0.0f ? listener + glm::vec3(0.0f, 6.0f, 0.0f) + (v.focus - listener) * 0.3f : v.focus + glm::vec3(0, 10, 0);
        const float full = v.order.empty() ? 0.0f : float(v.fans.size()) / float(v.order.size());
        const float g = reach * (0.35f + 0.65f * full);
        using K = CrowdMoment::Kind;
        switch (m.kind) {
        case K::Roar: play(m_roar.empty() ? m_cheer : m_roar, at, g * (0.75f + 0.35f * m.strength), listener, right, cut); break;
        case K::Cheer: play(m_cheer, at, g * (0.35f + 0.5f * m.strength), listener, right, cut); break;
        case K::Clap: play(m_clap, at, g * 0.45f, listener, right, cut); break;
        case K::Groan: play(m_groan, at, g * (0.3f + 0.5f * m.strength), listener, right, cut); break;
        case K::Boo:
            play(m_boo, at, g * (0.35f + 0.45f * m.strength), listener, right, cut);
            m_booLevel = std::max(m_booLevel, 0.6f * m.strength);
            break;
        case K::Organ:
            if (!v.football)
                play(m_organ, v.focus + glm::vec3(0, 18, 0), reach * 0.5f, listener, right, cut);
            break;
        case K::Stretch:
            play(m_stretch.empty() ? m_cheer : m_stretch, at, g * 0.95f, listener, right, cut);
            break;
        case K::Final: play(m.strength > 0.6f ? m_roar : m_groan, at, g * 0.8f, listener, right, cut); break;
        case K::WaveStart: play(m_cheer, at, g * 0.4f, listener, right, cut); break;
        default: break;
        }
    }
    // The boos die away.
    m_booLevel = std::max(0.0f, m_booLevel - 0.25f * dt);
    booTarget = m_booLevel * (nearest ? 1.0f / (1.0f + (nearestD / 80.0f) * (nearestD / 80.0f)) : 0.0f);
    if (m_booLoop)
        m_booLoop->gain = booTarget;
    // The beer vendor up the aisle, if you're in the stands.
    m_vendorWait -= dt;
    if (nearest && nearestD <= 0.0f && m_vendorWait <= 0.0f && !nearest->fans.empty()) {
        const float a = unit(m_seed) * 6.2832f;
        play(m_vendor, listener + glm::vec3(std::cos(a) * 9.0f, 1.5f, std::sin(a) * 9.0f), 0.35f, listener, right, 16000.0f);
        m_vendorWait = 35.0f + 40.0f * unit(m_seed);
    }
}

} // namespace sandbox::crowds
