#pragma once
// Car sounds, synthesised live (no recordings): the engine (a train of
// exhaust pulses timed to the crankshaft, so it follows the revs, the load
// and the gear changes exactly, with the uneven burble of a V8 or the buzz
// of a four-cylinder), tyres squealing as they slide, road and wind roar
// that build with speed, the horn, and crashes (a thump, ringing metal and
// breaking glass).

#include "CarModels.h"
#include "Cars.h"
#include "Traffic.h"

#include <glm/vec3.hpp>
#include <memory>
#include <string>
#include <vector>

namespace redline::audio {
class AudioDevice;
}

namespace sandbox {

class EngineVoice;
class TyreVoice;
class HornVoice;
class SirenVoice;

// An emergency vehicle on lights and siren.
struct SirenSource {
    glm::vec3 position{0.0f};
    int kind = 0; // 0 police (wail), 1 ambulance (hi-lo), 2 fire engine (slow mechanical wail)
    uint32_t id = 0;
};

class CarAudio {
public:
    explicit CarAudio(redline::audio::AudioDevice& device);
    ~CarAudio();

    // Once per frame. `car` is the car the player drives (or nullptr).
    // listenerRight: the camera's right, for left/right panning.
    void update(const Car* car, const std::vector<CrashEvent>& crashes, const glm::vec3& listener,
                const glm::vec3& listenerRight, bool horn, float dt);
    // Other drivers' horns and gunshots, placed around the listener.
    void events(const std::vector<HornEvent>& horns, const std::vector<glm::vec3>& shots, const glm::vec3& listener,
                const glm::vec3& listenerRight);
    // The sirens wailing around the listener (the nearest two are heard).
    void sirens(const std::vector<SirenSource>& sources, const glm::vec3& listener, const glm::vec3& listenerRight);

private:
    redline::audio::AudioDevice& m_device;
    std::shared_ptr<EngineVoice> m_engine;
    std::shared_ptr<TyreVoice> m_tyres;
    std::shared_ptr<HornVoice> m_horn;
    std::shared_ptr<SirenVoice> m_sirens[2];
    uint32_t m_engineCar = 0;
    uint32_t m_seed = 1;
};

// Renders a short demo of every engine, tyre squeal and a crash into a WAV
// file (for hearing the synthesis without running the game).
bool renderCarAudioDemo(const std::string& path);

} // namespace sandbox
