#pragma once
// How Kaskaw's sounds reach your ears (audio milestone A1). One per game, made
// current with makeCurrent(); every positioned sound asks it where it is heard
// from (redline/Acoustics.h does the physics):
//
//   * direction in your head (front, back, above) and Doppler, from the camera
//     and how fast it and the source are moving
//   * the air between: ISO 9613-1 absorption by the weather's temperature and
//     humidity (rain and fog carry sound brighter than a dry, cold day)
//   * what's in the way: near you (under ~150 m) three rays through the
//     static world, one straight and two around the sides. All blocked: the
//     sound comes through the wall (occluded). Only the straight one: it bends
//     round the corner (obstructed). Farther out, the hills between (island
//     heights) and the city blocks' buildings (estimated from how dense the
//     block is) do the same job.
//
// Sounds that last (a car's engine, a siren) pass a key so their blocking
// glides instead of jumping, and only a few rays are spent on each per frame.

#include <redline/Acoustics.h>
#include <redline/SoundBank.h>

#include <glm/vec3.hpp>

#include <cstdint>
#include <string>
#include <unordered_map>

namespace redline::physics {
class PhysicsWorld;
}

namespace sandbox {

class World;

class SceneAcoustics {
public:
    SceneAcoustics();
    ~SceneAcoustics();

    // The acoustics the game's sounds use (nullptr: none yet; sounds fall back to plain panning).
    static SceneAcoustics* current();
    void makeCurrent();

    // Once per frame, before the sounds: the ears (the camera), the air, and
    // what the rays can hit. physics/world may be null (then nothing blocks).
    void update(const glm::vec3& position, const glm::vec3& forward, const glm::vec3& up, float temperatureC,
                float humidity, const redline::physics::PhysicsWorld* physics, const World* world, float dt);

    const redline::audio::Listener& listener() const { return m_listener; }

    // Where a one-shot at `at` is heard from, worked out now.
    redline::audio::Placement place(const glm::vec3& at, const glm::vec3& velocity = glm::vec3(0.0f));
    // Where a lasting sound is heard from; `key` names it (any stable number:
    // car id, siren index...) so its blocking glides frame to frame.
    redline::audio::Placement placeLasting(uint64_t key, const glm::vec3& at, const glm::vec3& velocity = glm::vec3(0.0f));

    // What blocks the line from the listener to `at` right now (rays + terrain + buildings).
    redline::audio::Blocking blockingTo(const glm::vec3& at);

    // Rays cast this frame / since the start (for the checks and the dev overlay).
    int raysThisFrame() const { return m_raysFrame; }
    long long raysTotal() const { return m_raysTotal; }

private:
    redline::audio::Blocking rayBlocking(const glm::vec3& at);
    redline::audio::Blocking farBlocking(const glm::vec3& at) const;
    bool rayBlocked(const glm::vec3& from, const glm::vec3& to);

    redline::audio::Listener m_listener;
    const redline::physics::PhysicsWorld* m_physics = nullptr;
    const World* m_world = nullptr;
    glm::vec3 m_lastPos{0.0f};
    bool m_havePos = false;
    struct Lasting {
        redline::audio::Blocking now, target;
        float age = 1e9f;  // seconds since its rays were last cast
        uint32_t frame = 0; // last frame it was asked about
    };
    std::unordered_map<uint64_t, Lasting> m_lasting;
    uint32_t m_frame = 0;
    float m_dt = 1.0f / 60.0f;
    int m_raysFrame = 0;
    long long m_raysTotal = 0;
};

// The OneShotVoice params for a sound at `at` heard through the current
// acoustics, on top of the caller's own gain and pitch (the acoustics do the
// air, the blocking, the delay and the direction). Without any current
// acoustics: plain panning from `listener`/`right` with `fallbackCutoffHz`, as before A1.
redline::audio::OneShotVoice::Params placedOneShot(const glm::vec3& at, const glm::vec3& listener, const glm::vec3& right,
                                                   float gain, float pitch, float fallbackCutoffHz,
                                                   const glm::vec3& velocity = glm::vec3(0.0f));
// The same for a loop (a lasting sound, by key). `cutoffHz` is the caller's own
// dulling on top (a muffled room...); `fallbackCutoffHz` stands in for the air
// without acoustics.
void placeLoop(redline::audio::LoopVoice& voice, uint64_t key, const glm::vec3& at, const glm::vec3& listener,
               const glm::vec3& right, float gain, float pitch, float cutoffHz, float fallbackCutoffHz,
               const glm::vec3& velocity = glm::vec3(0.0f));

// Writes a listening demo (a siren driving past, footsteps circling you, the
// same pistol shot in the open, behind a wall and 400 m off) to a WAV file.
// phones: the headphone head model instead of speaker panning.
bool renderAcousticsDemo(const std::string& path, bool phones);

} // namespace sandbox
