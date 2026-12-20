#pragma once
// The space you're standing in (audio milestone A2): a live reverb made from
// real recorded spaces. Every reverb here is a convolution with an impulse
// response recorded on location (a balloon pop or a clap in a real tunnel,
// parking hall, church, alley...; see assets/sounds/reverb and CREDITS.md),
// so a gunshot in a tunnel rings with a real tunnel's reflections. Nothing is
// synthesised: convolution only replays how a real space answered a pop.
//
// Two parts, both fed by each voice's reverb send (Voice::reverbSend):
//   * early reflections: up to 16 taps the game places from what its probe rays
//     hit (the wall 4 m to your left answers 23 ms later, from the left;
//     parallel alley walls flutter back and forth);
//   * the late reverb: a blend of up to three recorded spaces at once,
//     crossfaded as you walk from a street into an alley into a garage.
//
// It runs on the audio thread in 256-sample ticks (5.3 ms latency on the wet
// sound only; the dry sound is not delayed). Convolution is partitioned: the
// first 4096 samples of each response in 256-sample pieces, the rest in
// 4096-sample pieces, so a 3 s response costs ~2% of a core.

#include <array>
#include <complex>
#include <memory>
#include <string>
#include <vector>

namespace redline::audio {

class SoundBank;

// The recorded spaces, in the order of the files in assets/sounds/reverb.
enum class Space : int { Street, Alley, Room, Stairwell, Underpass, Tunnel, Garage, Hall, Woods, Car, Count };
constexpr int kSpaces = int(Space::Count);
const char* spaceName(Space s);       // "street"...
const char* spaceRecording(Space s);  // "reverb/street"...

// One early reflection: arrives `delay` seconds after the sound, at `gain`
// (of the send), from `pan` (-1 left .. 1 right).
struct Reflection {
    float delay = 0.0f, gain = 0.0f, pan = 0.0f;
};
constexpr int kMaxReflections = 16;

// What the listener's space sounds like right now (set by the game each frame).
struct EnvironmentParams {
    std::array<float, kSpaces> weight{}; // how much of each recorded space (any scale; normalised)
    float wet = 0.0f;                    // overall late reverb level (0 dry .. ~1)
    float early = 0.0f;                  // overall early reflections level
    std::array<Reflection, kMaxReflections> reflections{};
    int reflectionCount = 0;
};

// Radix-2 complex FFT of a fixed power-of-two size.
class Fft {
public:
    explicit Fft(int size);
    int size() const { return m_n; }
    void forward(std::complex<float>* data) const;
    void inverse(std::complex<float>* data) const; // scaled by 1/n

private:
    void run(std::complex<float>* data, bool inverse) const;
    int m_n;
    std::vector<int> m_rev;
    std::vector<std::complex<float>> m_tw;
};

// Uniformly partitioned overlap-save convolution of a stereo signal with a
// stereo response segment, block size B (FFT 2B). Both channels share one
// complex FFT (left real, right imaginary) and keep half spectra.
class PartitionedConvolver {
public:
    PartitionedConvolver(const float* irL, const float* irR, int length, int block, std::shared_ptr<const Fft> fft);
    int block() const { return m_block; }
    // Takes the next B input samples of each channel and writes the next B output samples.
    void process(const float* inL, const float* inR, float* outL, float* outR);
    void reset();

private:
    // Splits the FFT of (l + i r) into the two channels' half spectra.
    void split(const std::complex<float>* z, float* lr, float* li, float* rr, float* ri) const;
    int m_block, m_bins, m_parts;
    std::shared_ptr<const Fft> m_fft;
    std::vector<float> m_h;   // parts x [Lre, Lim, Rre, Rim] x bins
    std::vector<float> m_fdl; // the same layout: past input spectra (ring)
    std::vector<float> m_prevL, m_prevR, m_acc;
    std::vector<std::complex<float>> m_work;
    int m_head = 0;
};

// One recorded space as a stereo convolution reverb (two-stage: 256 head, 4096 tail).
class SpaceReverb {
public:
    static constexpr int kTick = 256, kTailBlock = 4096;
    // ir: interleaved stereo (or mono) at the engine's rate; energy is levelled here.
    SpaceReverb(const std::vector<float>& ir, int channels);
    // One tick: kTick stereo frames of send in (interleaved), adds the wet sound times `gain` to out.
    void process(const float* in, float* out, float gain);
    void reset();
    float seconds(float rate) const { return float(m_length) / rate; }

private:
    int m_length = 0;
    std::unique_ptr<PartitionedConvolver> m_head, m_tail;
    std::vector<float> m_tailIn[2], m_tailOut[2];
    int m_tailFill = 0; // samples gathered toward the next tail block
    int m_tailRead = 0; // where the tail's current output block is being read
    bool m_hasTail = false;
};

// The reverb bus: early reflections + the blend of recorded spaces.
class Environment {
public:
    Environment(float sampleRate);
    ~Environment();
    // Loads every recorded space from the bank (call once, off the audio thread).
    void load(SoundBank& bank);
    bool loaded() const { return m_loaded; }
    // The game's target for the space (glides over ~0.4 s). Thread-safe (call from the game thread).
    void set(const EnvironmentParams& p);
    // Audio thread: reads `frames` stereo frames of send from `send`, adds the reverb into `out`.
    void process(const float* send, float* out, int frames);
    // The weights actually playing (for the checks and the dev overlay).
    std::array<float, kSpaces> playing() const;

private:
    void tick(const float* in, float* out);
    struct State;
    std::unique_ptr<State> m;
    bool m_loaded = false;
};

} // namespace redline::audio
