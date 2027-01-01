#pragma once
// One radio playing a station (radio R1): your car's, the corner shop's, a
// boombox on a stoop. It plays the station's current piece from disk
// (AudioStream) with the DJ talking over the intro, and sounds like a radio:
//
//   * the station's own processing: a broadcast compressor, FM's 15 kHz top
//     or AM's narrow 4.5 kHz band with a little hiss;
//   * the DJ ducks the record while talking (side-chain, as on air);
//   * the speaker it comes out of: a car cabin, a boombox, a shop's ceiling
//     speaker, a club rig;
//   * a burst of real recorded static between stations while tuning.
//
// Game thread: play() a piece, set the controls. Audio thread: render().
// Streams the voice lets go of are handed back with collect(), so files are
// always closed on the game thread, never in the middle of the mix.

#include <redline/Acoustics.h>
#include <redline/Audio.h>
#include <redline/AudioStream.h>
#include <redline/SoundBank.h>

#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include <vector>

namespace sandbox::radio {

enum class Speaker { CarCabin, Boombox, Shop, Club, Bare };

class RadioVoice final : public redline::audio::Voice {
public:
    explicit RadioVoice(Speaker speaker = Speaker::CarCabin);
    redline::audio::Bus bus() const override { return redline::audio::Bus::Stations; }
    void render(float* out, int frames, float sampleRate) override;
    float reverbSend() const override { return send.load(std::memory_order_relaxed); }

    // Game thread. A new piece: `main` from its start position, `overlay` (a
    // DJ, may be null) after `overlayDelay` seconds. `serial`: the station's
    // segment number, so the game knows what is loaded.
    void play(std::shared_ptr<redline::audio::AudioStream> main, std::shared_ptr<redline::audio::AudioStream> overlay,
              double overlayDelay, uint64_t serial, bool am);
    // Silence (the radio switched off); the streams go back through collect().
    void stop();
    // Streams the audio thread has let go of (game thread; call every frame).
    void collect();
    uint64_t serial() const { return m_serial; }

    // The tuning burst (seconds of static, fading out).
    void tuneStatic(float seconds);

    std::atomic<float> gain{1.0f};          // the radio's own volume knob
    std::atomic<float> cutoffHz{20000.0f};  // muffling on top (a wall, a closed car)
    std::atomic<int> speaker{int(Speaker::CarCabin)};
    // 3D (a radio in the world): direction from the listener; else plain stereo.
    std::atomic<bool> spatial{false};
    std::atomic<float> azimuth{0.0f}, elevation{0.0f};
    std::atomic<float> send{0.0f};          // share for the room's reverb

    // For the checks and the dev overlay.
    float duckNow() const { return m_duckShown.load(); }
    float staticNow() const { return m_staticShown.load(); }

private:
    struct OnePole {
        float y = 0.0f;
        float lp(float x, float a) { return y += (x - y) * a; }
    };
    struct Chain { // per channel
        OnePole hp1, lp1, lp2, shelf, spk1, spk2, cut;
    };

    std::mutex m_mutex; // the game thread's requests below; the audio thread only try-locks
    std::shared_ptr<redline::audio::AudioStream> m_wantMain, m_wantOverlay;
    double m_wantDelay = 0.0;
    bool m_wantAm = false, m_pending = false, m_wantStop = false;
    float m_wantStatic = 0.0f;
    std::vector<std::shared_ptr<redline::audio::AudioStream>> m_retired; // reserved; game thread empties it
    uint64_t m_serial = 0;

    // Audio thread.
    std::shared_ptr<redline::audio::AudioStream> m_main, m_overlay;
    double m_delayFrames = 0.0;
    bool m_am = false;
    float m_fadeIn = 1.0f;
    float m_env = 0.0f, m_duck = 1.0f, m_comp = 1.0f, m_compEnv = 0.0f;
    float m_static = 0.0f, m_staticRate = 0.0f;
    double m_staticPos = 0.0;
    std::array<Chain, 2> m_chain{};
    redline::audio::ClipPtr m_staticClip;
    redline::audio::SpatialPanner m_panner;
    std::vector<float> m_a, m_b;
    std::atomic<float> m_duckShown{1.0f}, m_staticShown{0.0f};
};

} // namespace sandbox::radio
