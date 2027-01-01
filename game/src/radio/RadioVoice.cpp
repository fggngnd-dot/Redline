#include "radio/RadioVoice.h"

#include <algorithm>
#include <cmath>

namespace sandbox::radio {

namespace {
constexpr float kTwoPi = 6.28318531f;

float coef(float hz, float sr)
{
    if (hz >= sr * 0.45f)
        return 1.0f;
    return 1.0f - std::exp(-kTwoPi * std::max(hz, 1.0f) / sr);
}

float follow(float sr, float seconds) { return 1.0f - std::exp(-1.0f / (seconds * sr)); }
} // namespace

RadioVoice::RadioVoice(Speaker sp) : speaker(int(sp))
{
    m_retired.reserve(32);
    m_a.assign(4096 * 2, 0.0f);
    m_b.assign(4096 * 2, 0.0f);
    // Real recorded radio static (assets/sounds/radio, see CREDITS.md): the tuning burst and AM's hiss.
    m_staticClip = redline::audio::SoundBank::shared().get("radio/static");
}

void RadioVoice::play(std::shared_ptr<redline::audio::AudioStream> main,
                      std::shared_ptr<redline::audio::AudioStream> overlay, double overlayDelay, uint64_t serial, bool am)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_pending) { // never picked up: hand the old request straight back
        if (m_wantMain)
            m_retired.push_back(std::move(m_wantMain));
        if (m_wantOverlay)
            m_retired.push_back(std::move(m_wantOverlay));
    }
    m_wantMain = std::move(main);
    m_wantOverlay = std::move(overlay);
    m_wantDelay = std::max(0.0, overlayDelay);
    m_wantAm = am;
    m_wantStop = false;
    m_pending = true;
    m_serial = serial;
}

void RadioVoice::stop()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_pending) {
        if (m_wantMain)
            m_retired.push_back(std::move(m_wantMain));
        if (m_wantOverlay)
            m_retired.push_back(std::move(m_wantOverlay));
        m_pending = false;
    }
    m_wantStop = true;
    m_serial = 0;
}

void RadioVoice::tuneStatic(float seconds)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_wantStatic = std::max(m_wantStatic, seconds);
}

void RadioVoice::collect()
{
    std::vector<std::shared_ptr<redline::audio::AudioStream>> drop;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        drop.swap(m_retired);
        m_retired.reserve(32);
    }
    // `drop` goes out of scope here, on the game thread: files close here.
}

void RadioVoice::render(float* out, int frames, float sr)
{
    // Pick up the game's requests without ever waiting for it.
    if (m_mutex.try_lock()) {
        auto retire = [&](std::shared_ptr<redline::audio::AudioStream>& s) {
            if (s && m_retired.size() < m_retired.capacity())
                m_retired.push_back(std::move(s));
            s.reset(); // capacity full (the game stopped collecting): let it go here
        };
        if (m_wantStop) {
            retire(m_main);
            retire(m_overlay);
            m_wantStop = false;
        }
        if (m_pending) {
            retire(m_main);
            retire(m_overlay);
            m_main = std::move(m_wantMain);
            m_overlay = std::move(m_wantOverlay);
            m_delayFrames = m_wantDelay * double(sr);
            m_am = m_wantAm;
            m_pending = false;
            m_fadeIn = 0.0f;
        }
        if (m_wantStatic > 0.0f) {
            m_static = 1.0f;
            m_staticRate = 1.0f / (m_wantStatic * sr);
            m_wantStatic = 0.0f;
        }
        m_mutex.unlock();
    }
    const bool haveStatic = m_staticClip && m_staticClip->frames() > 1;
    if (!m_main && !m_overlay && m_static <= 0.0f)
        return;

    const Speaker sp = Speaker(speaker.load(std::memory_order_relaxed));
    const float g = std::max(0.0f, gain.load(std::memory_order_relaxed));
    const float cut = cutoffHz.load(std::memory_order_relaxed);
    const bool spatialNow = spatial.load(std::memory_order_relaxed);
    if (spatialNow)
        m_panner.begin(azimuth.load(std::memory_order_relaxed), elevation.load(std::memory_order_relaxed), sr, frames);

    // The station's band, the speaker it comes out of, the muffling.
    const float hpBand = m_am ? coef(250.0f, sr) : coef(30.0f, sr);
    const float lpBand = m_am ? coef(4500.0f, sr) : coef(15000.0f, sr);
    float spkHp = 0.0f, spkLp = 20000.0f, lowShelf = 0.0f, shelfHz = 150.0f, drive = 0.0f;
    switch (sp) {
    case Speaker::CarCabin: lowShelf = 0.45f; shelfHz = 140.0f; spkLp = 11000.0f; break;  // door woofers, cabin gain
    case Speaker::Boombox: spkHp = 140.0f; spkLp = 7000.0f; drive = 1.4f; break;          // small cones pushed hard
    case Speaker::Shop: spkHp = 220.0f; spkLp = 6000.0f; break;                            // a ceiling speaker
    case Speaker::Club: lowShelf = 0.8f; shelfHz = 100.0f; break;                          // a PA with subs
    case Speaker::Bare: break;
    }
    const float aSpkHp = spkHp > 0.0f ? coef(spkHp, sr) : 0.0f, aSpkLp = coef(spkLp, sr), aShelf = coef(shelfHz, sr);
    const float aCut = coef(std::max(cut, 200.0f), sr);
    const float att = follow(sr, 0.01f), rel = follow(sr, 0.3f), duckGlide = follow(sr, 0.06f);
    const float cAtt = follow(sr, 0.005f), cRel = follow(sr, 0.25f), compGlide = follow(sr, 0.003f);
    const float fadeStep = 1.0f / (0.02f * sr);

    for (int start = 0; start < frames; start += 4096) {
        const int n = std::min(4096, frames - start);
        float* a = m_a.data();
        float* b = m_b.data();
        if (m_main)
            m_main->read(a, n);
        else
            std::fill(a, a + n * 2, 0.0f);
        std::fill(b, b + n * 2, 0.0f);
        if (m_overlay) {
            const int wait = int(std::min(double(n), std::max(0.0, m_delayFrames)));
            if (wait < n)
                m_overlay->read(b + wait * 2, n - wait);
            m_delayFrames = std::max(0.0, m_delayFrames - double(n));
        }
        float* o = out + start * 2;
        for (int i = 0; i < n; ++i) {
            // The DJ ducks the record (side-chain on the voice).
            const float v = 0.5f * (std::fabs(b[i * 2]) + std::fabs(b[i * 2 + 1]));
            m_env += (v - m_env) * (v > m_env ? att : rel);
            const float duckTo = 1.0f - 0.55f * std::min(1.0f, m_env * 8.0f);
            m_duck += (duckTo - m_duck) * duckGlide;
            m_fadeIn = std::min(1.0f, m_fadeIn + fadeStep);
            float x[2];
            for (int c = 0; c < 2; ++c)
                x[c] = a[i * 2 + c] * m_duck * m_fadeIn + b[i * 2 + c] * 1.1f;
            // The station's broadcast compressor (a gentle 3:1 over -12 dBFS, a little make-up).
            const float peak = std::max(std::fabs(x[0]), std::fabs(x[1]));
            m_compEnv += (peak - m_compEnv) * (peak > m_compEnv ? cAtt : cRel);
            const float thr = 0.25f;
            const float want = m_compEnv > thr ? std::pow(thr / m_compEnv, 0.667f) : 1.0f;
            m_comp += (want - m_comp) * compGlide;
            // Tuning static, and AM's constant faint hiss.
            float sl = 0.0f, sr2 = 0.0f;
            const float hiss = m_am ? 0.02f : 0.0f;
            if (haveStatic && (m_static > 0.0f || hiss > 0.0f)) {
                m_staticClip->stereo(m_staticPos, sl, sr2);
                m_staticPos += double(m_staticClip->rate) / double(sr);
                if (m_staticPos >= double(m_staticClip->frames()))
                    m_staticPos = 0.0;
            }
            const float st = m_static;
            m_static = std::max(0.0f, m_static - m_staticRate);
            for (int c = 0; c < 2; ++c) {
                Chain& ch = m_chain[size_t(c)];
                float y = x[c] * m_comp * 1.35f;
                y = y - ch.hp1.lp(y, hpBand);      // band bottom
                y = ch.lp1.lp(y, lpBand);           // band top (two poles)
                y = ch.lp2.lp(y, lpBand);
                if (m_am)
                    y = std::tanh(1.6f * y) / 1.6f; // AM's crunch
                const float s = (c == 0 ? sl : sr2);
                y = y * (1.0f - 0.85f * st) + s * (0.55f * st + hiss);
                // The speaker.
                if (lowShelf > 0.0f)
                    y += lowShelf * ch.shelf.lp(y, aShelf);
                if (aSpkHp > 0.0f)
                    y = y - ch.spk1.lp(y, aSpkHp);
                y = ch.spk2.lp(y, aSpkLp);
                if (drive > 0.0f)
                    y = std::tanh(drive * y) / drive;
                y = ch.cut.lp(y, aCut);
                x[c] = y * g;
            }
            if (spatialNow) {
                float l, r;
                m_panner.process(0.5f * (x[0] + x[1]), l, r);
                o[i * 2] += l;
                o[i * 2 + 1] += r;
            } else {
                o[i * 2] += x[0];
                o[i * 2 + 1] += x[1];
            }
        }
    }
    m_duckShown.store(m_duck, std::memory_order_relaxed);
    m_staticShown.store(m_static, std::memory_order_relaxed);
}

} // namespace sandbox::radio
