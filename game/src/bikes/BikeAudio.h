#pragma once
// What bikes sound like (fleet F1), all cut from real recordings (assets/sounds/CREDITS.md):
//   * the player's bike: the freewheel ticking while coasting, the chain and hub under the pedals,
//     tyres and wind on the road, all retuned to the wheel's speed and the rider's cadence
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
}

namespace sandbox::bikes {

struct Bike;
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

    // For the checks.
    float freewheelGain() const { return m_freewheelGain; }
    float chainGain() const { return m_chainGain; }
    float rollGain() const { return m_rollGain; }
    int oneShotsPlayed() const { return m_oneShots; }

private:
    void oneShot(const std::vector<redline::audio::ClipPtr>& takes, const glm::vec3& at, float gain, const glm::vec3& listener,
                 const glm::vec3& right, float pitch = 1.0f);
    redline::audio::AudioDevice& m_device;
    std::shared_ptr<redline::audio::LoopVoice> m_freewheel, m_chain, m_roll;
    std::vector<redline::audio::ClipPtr> m_skid, m_bell, m_standDown, m_standUp, m_crash;
    uint64_t m_lastEvent = 0;
    uint32_t m_seed = 0xb1cec0deu;
    float m_freewheelGain = 0.0f, m_chainGain = 0.0f, m_rollGain = 0.0f;
    int m_oneShots = 0;
};

} // namespace sandbox::bikes
