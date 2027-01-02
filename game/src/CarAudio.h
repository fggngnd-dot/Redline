#pragma once
// Car sounds, all from real recordings (see assets/sounds/CREDITS.md):
//   * the engine: grains of real engines recorded at known revs (a
//     Mercedes four on a dyno, a hot-rod V8 revving to 6000, a Chevy V8 on a
//     dyno pull, a Tesla launch...), crossfaded and retuned to follow the revs
//     exactly, with separate on-throttle and off-throttle recordings blended by
//     the load, and each car's own recorded idle underneath
//   * tyres squealing as they slide, and the road rolling under the car
//   * the horn, other drivers' honks (recorded on a Brooklyn street corner)
//   * sirens recorded on real streets, and crashes (crunching metal, glass)

#include "CarModels.h"
#include "Cars.h"
#include "Traffic.h"

#include <redline/SoundBank.h>

#include <glm/vec3.hpp>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace redline::audio {
class AudioDevice;
}

namespace sandbox {

class EngineVoice;

// An emergency vehicle on lights and siren.
struct SirenSource {
    glm::vec3 position{0.0f};
    int kind = 0; // 0 police, 1 ambulance, 2 fire engine
    uint32_t id = 0;
};

// One engine's recordings: windows of real engine sound at known RPM and load.
struct EngineTable {
    struct Point {
        double start = 0.0, length = 0.0; // seconds into `grains`
        float rpm = 1000.0f;
    };
    redline::audio::ClipPtr grains, idle;
    std::vector<Point> onLoad, offLoad; // sorted by rpm
    float idleRpm = 800.0f;
    float retune = 1.0f; // a borrowed table: look up rpm * retune
    // Weight for big engines ("body" line): the recordings are cut and levelled to one loudness, which
    // thins a big V8's or a diesel's chest out. Boost below ~170 Hz, soften the fizz above ~3 kHz, a
    // little tube-like saturation for the growl, and how loud it still is at idle (0.55 = a small four).
    float lowDb = 0.0f, highDb = 0.0f, drive = 0.0f, idleLoud = 0.55f;
    bool valid() const { return grains && (!onLoad.empty() || !offLoad.empty()); }
};
// Loads assets/sounds/engines/<name>.txt (+ .flac). Cached; never null.
std::shared_ptr<const EngineTable> engineTable(EngineSound sound);
// The same by table name (assets/sounds/engines/<name>.txt): the fleet's engines (motorbikes; later ATVs, aircraft).
std::shared_ptr<const EngineTable> engineTable(const std::string& name);

// The cars' grain engine voice for anything else with an engine: added to the device while it lives.
class EnginePlayer {
public:
    EnginePlayer(redline::audio::AudioDevice& device, const std::string& table, bool electric, float redlineRpm, uint32_t seed);
    ~EnginePlayer();
    EnginePlayer(const EnginePlayer&) = delete;
    EnginePlayer& operator=(const EnginePlayer&) = delete;
    // rpm, throttle load (0..1), volume and pan (-1 left .. 1 right); `cutoffHz` (20000 = open) for distance.
    void set(float rpm, float load, float volume, float pan, float cutoffHz = 20000.0f);

private:
    redline::audio::AudioDevice& m_device;
    std::shared_ptr<EngineVoice> m_voice;
};

class CarAudio {
public:
    explicit CarAudio(redline::audio::AudioDevice& device);
    ~CarAudio();

    // Once per frame. `car` is the car the player drives (or nullptr).
    // listenerRight: the camera's right, for left/right panning.
    void update(const Car* car, const std::vector<CrashEvent>& crashes, const glm::vec3& listener,
                const glm::vec3& listenerRight, bool horn, float dt);
    // How a gunshot rings where it's fired (see GunAudio::tailAt); nullptr = out in the open.
    std::function<const char*(const glm::vec3&)> tailAt;
    // Other drivers' horns and gunshots, placed around the listener.
    void events(const std::vector<HornEvent>& horns, const std::vector<glm::vec3>& shots, const glm::vec3& listener,
                const glm::vec3& listenerRight);
    // The sirens wailing around the listener (the nearest two are heard).
    void sirens(const std::vector<SirenSource>& sources, const glm::vec3& listener, const glm::vec3& listenerRight);
    // The police helicopter. `rotor`: 0 stopped .. 1 flying; `closing`: how fast it's coming at the listener (m/s).
    void helicopter(const glm::vec3& position, float rotor, float closing, bool paused, const glm::vec3& listener,
                    const glm::vec3& listenerRight);
    // The traffic going by: the nearest few cars' engines (each its own model's
    // recordings) and their tyres on the road. `own`: the player's car (CarAudio::update has it).
    void traffic(const TrafficSystem& traffic, const Car* own, const glm::vec3& listener, const glm::vec3& listenerRight,
                 float dt);
    int trafficVoices() const;
    // How wet the roads are, 0..1 (the weather's wetness; set each frame): the
    // traffic's tyres hiss and throw spray going by (audio A3).
    float roadWet = 0.0f;
    // Wet pass-bys heard since the start (for the checks).
    int wetPasses() const { return m_wetPasses; }
    // Tyres: bursts and kerb trips anywhere nearby, and the player's own car
    // flapping along on a flat or grinding on a bare rim.
    void tyres(const std::vector<CarTyreEvent>& events, const Car* own, const glm::vec3& listener,
               const glm::vec3& listenerRight);

private:
    // A one-shot heard from a place (direction, walls, air, delay: SceneAcoustics).
    void playAt(const std::vector<redline::audio::ClipPtr>& takes, const glm::vec3& at, const glm::vec3& listener,
                const glm::vec3& listenerRight, float gain, float pitch, float fallbackCutoff, float extraDelay = 0.0f);
    void playOneShot(const std::vector<redline::audio::ClipPtr>& takes, float gain, float pan, float pitch, float cutoff,
                     float delay = 0.0f);

    redline::audio::AudioDevice& m_device;
    redline::audio::SoundBank& m_bank;
    std::shared_ptr<EngineVoice> m_engine;
    std::shared_ptr<redline::audio::LoopVoice> m_road, m_roadWet, m_roadSnow, m_squeal, m_horn, m_whistle, m_helicopter;
    std::vector<redline::audio::ClipPtr> m_wetPass; // cars going by on a wet road (audio A3)
    std::vector<float> m_wetPassPeak;               // where each is loudest, seconds
    int m_wetPasses = 0;
    std::shared_ptr<redline::audio::LoopVoice> m_flap, m_rim; // a flat flapping, a rim grinding (the player's car)
    std::vector<redline::audio::ClipPtr> m_tyrePops;
    std::vector<redline::audio::ClipPtr> m_airBrakes; // a semi's brake valve letting go at a stop
    bool m_airArmed = false;
    std::shared_ptr<redline::audio::LoopVoice> m_sirens[2][3];
    std::vector<redline::audio::ClipPtr> m_crashHeavy, m_crashLight, m_crashGlass, m_honks, m_shotsNear, m_shotsFar;
    struct TrafficVoice {
        std::shared_ptr<EngineVoice> engine;
        std::shared_ptr<redline::audio::LoopVoice> road, roadWet;
        uint32_t agent = 0; // 0 = free
        float rpm = 800.0f;
        float lastDistance = 0.0f; // metres, last frame
        bool sprayed = false;      // its wet pass-by is already playing
    };
    static constexpr int kTrafficVoices = 5;
    TrafficVoice m_traffic[kTrafficVoices];
    uint32_t m_engineCar = 0;
    float m_engineLevel = 1.0f; // 0 engine off .. 1 running
    std::unordered_map<uint32_t, glm::vec3> m_sirenLast; // where each siren was last frame
    float m_sirenDt = 1.0f / 60.0f;
    uint32_t m_seed = 1;
    bool m_hornWasOn = false;
    float m_whistleHeld = 0.0f; // seconds the whistle has been held
};

// Renders a short demo of every engine, tyre squeal, a crash and the horn into
// a WAV file (for hearing the sounds without running the game).
bool renderCarAudioDemo(const std::string& path);

} // namespace sandbox
