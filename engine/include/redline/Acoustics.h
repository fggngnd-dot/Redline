#pragma once
// Where a sound is heard from: the physics of sound between a source and the
// listener's ears. Nothing here makes a sound; it only decides how a real
// recording reaches you (see SoundBank.h for the voices that play them).
//
//   * Air absorption (ISO 9613-1): air soaks up the high end of a sound over
//     distance, more in dry, cold air. A gunshot 600 m away arrives as a dull
//     thud; on a humid summer night it carries brighter.
//   * The speed of sound by temperature (331.3 m/s at 0 C, 343 m/s at 20 C):
//     how late a far sound arrives.
//   * Doppler: a siren or a car passing pitches down as it goes by.
//   * Direction: azimuth and elevation in the listener's head, for speakers
//     (pan with a darker tone behind you) or headphones (a spherical-head
//     model: the time and level differences between your ears, after Brown and
//     Duda's "A structural model for binaural sound synthesis", 1998).
//   * Occlusion and obstruction: the game decides how much is in the way
//     (walls, a hill, a building) and placement turns that into a quieter,
//     duller sound.

#include <glm/vec3.hpp>

#include <array>
#include <cstdint>

namespace redline::audio {

// The air sound travels through.
struct AirConditions {
    float temperatureC = 15.0f;
    float humidity = 60.0f;      // relative humidity, %
    float pressureKPa = 101.325f;
};

// Metres per second.
float speedOfSound(float temperatureC);

// ISO 9613-1:1993 pure-tone atmospheric absorption, in dB per metre.
float airAbsorptionDbPerMetre(float frequencyHz, const AirConditions& air);

// Headphones (true) or speakers (false), for every spatial voice. Thread-safe.
void setHeadphones(bool on);
bool headphones();

// The ears: where they are, which way they face, how they move.
struct Listener {
    glm::vec3 position{0.0f};
    glm::vec3 forward{0.0f, 0.0f, -1.0f};
    glm::vec3 right{1.0f, 0.0f, 0.0f};
    glm::vec3 up{0.0f, 1.0f, 0.0f};
    glm::vec3 velocity{0.0f};
    AirConditions air;

    // Call after changing `air`: caches the absorption curve (32 bands).
    void updateAir();
    // The low-pass cutoff (Hz) that matches what the air takes off a sound over
    // `metres`: the frequency where the air's loss reaches 3 dB.
    float airCutoffHz(float metres) const;

private:
    std::array<float, 32> m_alpha{}; // dB/m per band
    bool m_ready = false;
};

// What stands between a sound and the listener (0 nothing .. 1 fully).
struct Blocking {
    float occlusion = 0.0f;   // through solid matter: a wall, a hill, a building
    float obstruction = 0.0f; // the direct line is blocked but the sound bends around the edge
    // Audio A6 pathing: where the sound bends (the corner, the end of a wall,
    // a doorway). Set: you hear it from there, after the longer way round
    // (direction, delay and distance follow the path, not the straight line).
    bool bends = false;
    glm::vec3 via{0.0f};
    bool doorway = false; // the bend is an opening (a door): half the edge loss, it's mostly straight through
};

// How a sound reaches the listener: multiply your own gain and cutoff by these.
struct Placement {
    float distance = 0.0f;
    float azimuth = 0.0f;    // radians: 0 straight ahead, +pi/2 right, -pi/2 left, pi behind
    float elevation = 0.0f;  // radians: + above
    float pan = 0.0f;        // -1..1 for code that only pans
    float delay = 0.0f;      // seconds for the sound to arrive
    float doppler = 1.0f;    // pitch factor
    float gainScale = 1.0f;  // occlusion / obstruction loss (1 = clear)
    float cutoffHz = 20000.0f; // air + occlusion low-pass
    float send = 0.0f;       // share for the space's reverb: more the farther (and the more hidden) it is
};

// The direction, delay, Doppler, air and blocking for a sound at `at` moving at `velocity`.
Placement place(const Listener& listener, const glm::vec3& at, const glm::vec3& velocity, const Blocking& blocking = {});

// Doppler pitch factor for a source and listener (clamped 0.5..2).
float dopplerFactor(const glm::vec3& source, const glm::vec3& sourceVelocity, const glm::vec3& listener,
                    const glm::vec3& listenerVelocity, float speedOfSound);

// ---- Measured head (audio A6) ----
// Head-related impulse responses measured on a KEMAR dummy head (MIT Media Lab,
// Gardner and Martin 1994; baked by tools/sounds/make_hrtf.py): 710 directions,
// short minimum-phase filters per ear plus the time difference between the
// ears. With one loaded, headphones get the real outer ear's colouring (above,
// below, behind) instead of the spherical-head model.
class Hrtf {
public:
    static constexpr int kMaxTaps = 64;
    static constexpr int kMaxDirections = 1024;
    bool loadFile(const char* path);
    bool loaded() const { return m_count > 0; }
    int taps() const { return m_taps; }
    int directions() const { return m_count; }
    // The response for a direction (radians, as Placement): the three nearest
    // measured directions blended by closeness. itd: seconds, right ear minus left.
    void lookup(float azimuth, float elevation, float* left, float* right, float& itd) const;

private:
    int m_count = 0, m_taps = 0;
    float m_rate = 48000.0f;
    std::array<glm::vec3, kMaxDirections> m_dir{};
    std::array<float, kMaxDirections> m_itd{};
    std::array<float, kMaxDirections * kMaxTaps * 2> m_ir{};
};
// The head every SpatialPanner uses on headphones. Load once at start-up
// (later calls return the first result); false: no file, the head model stays.
bool loadHrtf(const char* path);
const Hrtf* hrtf(); // nullptr until loaded (or while switched off)
// Switch the measured head off and on (the spherical-head model stands in); on by default.
void useMeasuredHead(bool on);

// Turns a mono signal into two ears from a direction, sample by sample. Used by
// the voices in SoundBank.h; runs on the audio thread (no locks, no allocation).
// Speakers: equal-power pan; headphones: interaural time difference (up to
// ~0.66 ms) and head shadow on each ear. Both darken sounds behind you a little
// (the outer ear shades them), which is how you tell front from back.
class SpatialPanner {
public:
    // Set once per block (the direction glides across the block, so a passing
    // car never clicks).
    void begin(float azimuth, float elevation, float sampleRate, int frames);
    void process(float mono, float& left, float& right);

private:
    struct Shelf { // first-order head-shadow filter
        float b0 = 1.0f, b1 = 0.0f, a1 = 0.0f, x1 = 0.0f, y1 = 0.0f;
        float run(float x)
        {
            const float y = b0 * x + b1 * x1 - a1 * y1;
            x1 = x;
            y1 = y;
            return y;
        }
    };
    static constexpr int kDelay = 128;
    float m_line[kDelay] = {};
    int m_write = 0;
    Shelf m_shadowL, m_shadowR;
    float m_back = 0.0f, m_backA = 1.0f, m_lpBack = 0.0f;
    float m_az = 0.0f, m_el = 0.0f;
    float m_gl = 0.707f, m_gr = 0.707f, m_tgl = 0.707f, m_tgr = 0.707f;
    float m_dl = 0.0f, m_dr = 0.0f, m_tdl = 0.0f, m_tdr = 0.0f; // delays in samples
    float m_step = 0.0f;
    bool m_phones = false, m_started = false;
    // Measured head (A6): this block's filters and the last block's, crossfaded.
    static constexpr int kTaps = Hrtf::kMaxTaps;
    float m_firL[kTaps] = {}, m_firR[kTaps] = {}, m_oldL[kTaps] = {}, m_oldR[kTaps] = {};
    float m_histL[kTaps * 2 + 8] = {}, m_histR[kTaps * 2 + 8] = {}; // doubled so a window never wraps
    int m_hist = 0, m_taps = 0;
    float m_fade = 1.0f, m_fadeStep = 0.0f;
    float m_hrtfAz = 1e9f, m_hrtfEl = 1e9f;
    bool m_useHrtf = false;
};

// Head-shadow gain at high frequencies for an ear `angle` radians off the ear's
// axis (0 facing the source, pi facing away): Brown and Duda's alpha(theta),
// 2.0 (+6 dB) on the near side down to 0.1 (-20 dB) in the shadow.
float headShadowAlpha(float angle);
// Interaural time difference (seconds, positive = right ear later) for a direction.
float interauralDelay(float azimuth, float elevation);

} // namespace redline::audio
