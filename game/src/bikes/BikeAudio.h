#pragma once
// What bikes sound like (fleet F1), all cut from real recordings (assets/sounds/CREDITS.md):
//   * the player's bike: the freewheel ticking while coasting, the chain and hub under the pedals,
//     tyres and wind on the road, all retuned to the wheel's speed and the rider's cadence
//   * scooters and e-bikes (F2): the hub motor's whine following the wheel, the e-bike motor's hum, a foot
//     kicking off the road, a rental's power-on chirp as it unlocks
//   * motorbikes (F3): the engine itself (the cars' grain engine on real motorbike recordings, one table per
//     layout: inline four, twins, V-twin, singles, two-stroke, scooter), the starter, the engine dying, the horn,
//     pops on the overrun, the limiter's stutter, the police bike's siren
//   * any bike: a skid, the bell, the kickstand going down and coming up, a crash (a rider thrown,
//     a parked bike knocked flying, a hard landing)

#include <redline/SoundBank.h>

#include <glm/vec3.hpp>
#include <cstdint>
#include <memory>
#include <vector>

namespace redline::audio {
class AudioDevice;
class LoopVoice;
}

namespace sandbox {
class Simulation;
class EnginePlayer;
}

namespace sandbox::bikes {

struct Bike;
struct BikeDesign;
struct BikeEvent;
class BikeSystem;

class BikeAudio {
public:
    explicit BikeAudio(redline::audio::AudioDevice& device);
    ~BikeAudio();

    // Once a frame, after the simulation step. `listener` is the camera, `right` its right.
    void update(const Simulation& sim, const glm::vec3& listener, const glm::vec3& right, bool paused);
    // The same from its parts (the checks drive this): `mine` is the bike the player rides; `events` are new
    // since the last call.
    void update(const BikeSystem& bikes, const Bike* mine, const std::vector<BikeEvent>& events, const glm::vec3& listener,
                const glm::vec3& right, bool paused);

    // The recordings' pitch: the freewheel for a wheel turning `wheelRevs` per second, the chain for `cadence` rpm.
    static float freewheelPitch(float wheelRevs);
    static float chainPitch(float cadence);
    // The scooter motor recording for a wheel turning `wheelRevs` a second; the e-bike motor's for a speed (m/s).
    static float scooterMotorPitch(float wheelRevs);
    static float ebikeMotorPitch(float speed);

    // For the checks.
    float freewheelGain() const { return m_freewheelGain; }
    float chainGain() const { return m_chainGain; }
    float rollGain() const { return m_rollGain; }
    float motorGain() const { return m_motorGain; }
    int oneShotsPlayed() const { return m_oneShots; }
    float engineGain() const { return m_engineGain; }
    // The engine recording table a motorbike plays (assets/sounds/engines/<name>.txt).
    static const char* engineTableFor(const BikeDesign& d);

private:
    void oneShot(const std::vector<redline::audio::ClipPtr>& takes, const glm::vec3& at, float gain, const glm::vec3& listener,
                 const glm::vec3& right, float pitch = 1.0f);
    redline::audio::AudioDevice& m_device;
    std::shared_ptr<redline::audio::LoopVoice> m_freewheel, m_chain, m_roll, m_scooterMotor, m_ebikeMotor;
    std::vector<redline::audio::ClipPtr> m_skid, m_bell, m_standDown, m_standUp, m_crash, m_kick, m_unlock;
    std::vector<redline::audio::ClipPtr> m_start, m_stop, m_horn, m_backfire;
    std::shared_ptr<redline::audio::LoopVoice> m_siren;
    std::unique_ptr<EnginePlayer> m_engine;
    uint32_t m_engineBike = 0;
    float m_engineGain = 0.0f, m_cut = 0.0f; // m_cut: s left of a limiter stutter
    uint64_t m_lastEvent = 0;
    uint32_t m_seed = 0xb1cec0deu;
    float m_freewheelGain = 0.0f, m_chainGain = 0.0f, m_rollGain = 0.0f, m_motorGain = 0.0f;
    int m_oneShots = 0;
};

} // namespace sandbox::bikes
