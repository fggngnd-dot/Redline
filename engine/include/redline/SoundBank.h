#pragma once
// Recorded sounds. Every sound Redline plays comes from a real recording
// (a car on a dyno, a pistol at a range, a siren on a Manhattan street...),
// never from a synthesiser: see assets/sounds/CREDITS.md for where each one
// came from and tools/sounds/build_sounds.py for how they were cut.
//
// A SoundBank loads the recordings in assets/sounds (FLAC, decoded once and
// kept in memory, converted to the sound card's sample rate) and hands out
// shared, read-only clips. A missing file is a quiet clip: the game still
// runs, it just says which file it couldn't find, once.
//
// The voices below play clips into an AudioDevice: one-shots (a gunshot, a
// click) and loops whose volume, pitch, pan and muffling follow the game.

#include "redline/Acoustics.h"
#include "redline/Audio.h"

#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace redline::audio {

struct Clip {
    std::vector<float> samples; // interleaved when channels == 2
    int channels = 1;
    float rate = 48000.0f;
    std::string name;
    size_t frames() const { return channels > 0 ? samples.size() / size_t(channels) : 0; }
    float seconds() const { return float(frames()) / rate; }
    // One channel's sample at a fractional frame (mono: the sample; stereo: the mix of both).
    float mono(double frame) const;
    void stereo(double frame, float& left, float& right) const;
};
using ClipPtr = std::shared_ptr<const Clip>;

class SoundBank {
public:
    // `folder` holds the .flac files (default: assets/sounds next to the game).
    SoundBank(std::string folder, float sampleRate);

    // "guns/pistol_1" -> assets/sounds/guns/pistol_1.flac. nullptr if it isn't there.
    ClipPtr get(const std::string& name);
    // Every take of a sound: name_1, name_2... (stops at the first missing number).
    std::vector<ClipPtr> takes(const std::string& name);
    float sampleRate() const { return m_rate; }
    const std::string& folder() const { return m_folder; }
    int loadedCount() const;

    // The game's bank (assets/sounds, 48 kHz), made on first use. Thread-safe.
    static SoundBank& shared();

private:
    ClipPtr load(const std::string& name);
    std::string m_folder;
    float m_rate;
    mutable std::mutex m_mutex;
    std::map<std::string, ClipPtr> m_clips;
};

// Equal-power stereo placement: pan -1 (left) .. 1 (right).
void panGains(float pan, float& left, float& right);

// A clip played once: a delay (sound takes time to travel), a volume, a pan, a
// pitch (1 = as recorded) and a low-pass (far away sounds lose their top).
class OneShotVoice final : public Voice {
public:
    struct Params {
        float gain = 1.0f, pan = 0.0f, pitch = 1.0f, cutoffHz = 20000.0f, delay = 0.0f;
        float start = 0.0f;  // seconds into the clip to start from
        float length = -1.0f; // seconds to play (< 0: to the end), with a short fade out
        Bus bus = Bus::Effects;
        // 3D: placed by direction (Acoustics.h) instead of `pan`: front/back on
        // speakers, the head model on headphones. spread: how much of a stereo
        // recording's own width stays (0 a point, 1 all of it; < 0: 0 for mono, 0.35 for stereo).
        bool spatial = false;
        float azimuth = 0.0f, elevation = 0.0f, spread = -1.0f;
        float send = 0.0f; // share sent to the space's reverb (Reverb.h)
        // Placement::* applied on top of gain/cutoff/pitch/delay (see placed()).
    };
    // Params for a sound placed in the world: direction, arrival delay, Doppler,
    // air and blocking from a Placement, on top of the caller's own gain,
    // pitch and cutoff.
    static Params placed(const Placement& where, float gain, float pitch = 1.0f, float cutoffHz = 20000.0f);
    OneShotVoice(ClipPtr clip, const Params& p);
    Bus bus() const override { return m_p.bus; }
    void render(float* out, int frames, float sampleRate) override;
    bool finished() const override { return m_done; }
    float reverbSend() const override { return m_p.send; }

private:
    ClipPtr m_clip;
    Params m_p;
    double m_pos = 0.0, m_end = 0.0;
    float m_lpL = 0.0f, m_lpR = 0.0f, m_gl = 0.7f, m_gr = 0.7f;
    SpatialPanner m_panner;
    int m_wait = 0;
    bool m_done = false;
};

// A clip looping forever (cut to loop seamlessly by the build script). Its
// controls glide, so moving them never clicks.
class LoopVoice final : public Voice {
public:
    std::atomic<float> gain{0.0f}, pitch{1.0f}, pan{0.0f}, cutoffHz{20000.0f};
    // 3D placement (Acoustics.h) instead of `pan` while `spatial` is set.
    std::atomic<bool> spatial{false};
    std::atomic<float> azimuth{0.0f}, elevation{0.0f}, spread{-1.0f};
    std::atomic<float> send{0.0f}; // share sent to the space's reverb
    // Sets gain, pitch, cutoff and direction from a Placement on top of the caller's own values.
    void place(const Placement& where, float gain, float pitch = 1.0f, float cutoffHz = 20000.0f);
    LoopVoice(ClipPtr clip, Bus bus = Bus::Effects, float startAt = 0.0f);
    Bus bus() const override { return m_bus; }
    void render(float* out, int frames, float sampleRate) override;
    float reverbSend() const override { return send.load(std::memory_order_relaxed); }

private:
    ClipPtr m_clip;
    Bus m_bus;
    double m_pos = 0.0;
    float m_gain = 0.0f, m_pitch = 1.0f, m_pan = 0.0f, m_cut = 20000.0f, m_lpL = 0.0f, m_lpR = 0.0f;
    SpatialPanner m_panner;
};

} // namespace redline::audio
