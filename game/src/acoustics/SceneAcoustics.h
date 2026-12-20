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
#include <redline/Reverb.h>
#include <redline/SoundBank.h>

#include <glm/vec3.hpp>

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace redline::physics {
class PhysicsWorld;
}

namespace sandbox {

class World;
class PlaceSystem;

// A doorway sound can pass through (audio A6 portals): the places' doors.
struct SoundPortal {
    glm::vec3 centre{0.0f}; // the middle of the opening
    float open = 1.0f;      // 0 shut .. 1 wide open
    float radius = 1.0f;    // about half the opening's width
};

// The doors of the places near `near` (within `range`) as sound portals.
std::vector<SoundPortal> placePortals(const PlaceSystem& places, const glm::vec3& near, float range = 70.0f);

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

    // ---- Doorways (audio A6) ----
    // The doors sound can come through this frame. A street heard from inside
    // a shop comes in through its door, from the door; a shut door muffles it
    // (no wall to go round). Set before update().
    void setPortals(std::vector<SoundPortal> portals) { m_portals = std::move(portals); }
    const std::vector<SoundPortal>& portals() const { return m_portals; }

    // ---- The listener's space (audio A2) ----
    // A probe of 32 rays round the listener (16 level, 8 at 35 degrees, 6 at 65,
    // 2 straight up; 8 cast a frame) measures the space: how much sky, how far
    // the walls are each way, a ceiling. From that: the early reflections (each
    // wall's echo from its own direction and distance, an alley's walls
    // fluttering) and the blend of real recorded spaces for the late reverb.
    // insideCar: the camera is in the car (dash cam): the cabin's own reverb.
    void setInsideCar(bool insideCar) { m_insideCar = insideCar; }
    const redline::audio::EnvironmentParams& environment() const { return m_env; }
    // What the probe found (for the checks and the dev overlay).
    struct Probe {
        float sky = 0.0f;       // 0 under a roof .. 1 open sky
        float enclosure = 0.0f; // share of level rays that hit a wall within 60 m
        float narrow = 1e9f;    // m: the narrowest wall-to-wall width round you
        float length = 1e9f;    // m: the longest (1e9: open at both ends)
        float ceiling = 1e9f;   // m above you (1e9: none)
        float meanWall = 1e9f;  // m: mean distance to the walls that were hit
        bool indoors = false;   // inside one of the places (shops, houses...)
    };
    const Probe& probe() const { return m_probe; }
    static constexpr int kProbeRays = 32;
    static glm::vec3 probeDirection(int i); // unit, world space (yaw-independent)

    // Rays cast this frame / since the start (for the checks and the dev overlay).
    int raysThisFrame() const { return m_raysFrame; }
    long long raysTotal() const { return m_raysTotal; }

private:
    redline::audio::Blocking rayBlocking(const glm::vec3& at);
    redline::audio::Blocking farBlocking(const glm::vec3& at) const;
    void updateProbe();
    void updateEnvironment();
    bool rayBlocked(const glm::vec3& from, const glm::vec3& to);

    redline::audio::Listener m_listener;
    const redline::physics::PhysicsWorld* m_physics = nullptr;
    const World* m_world = nullptr;
    glm::vec3 m_lastPos{0.0f};
    bool m_havePos = false;
    struct Lasting {
        redline::audio::Blocking now, target;
        glm::vec3 via{0.0f}; // A6: the bend point (as an offset from the source), gliding
        float bendWeight = 0.0f; // 0 heard from the source .. 1 from the bend point
        float age = 1e9f;  // seconds since its rays were last cast
        uint32_t frame = 0; // last frame it was asked about
    };
    std::unordered_map<uint64_t, Lasting> m_lasting;
    uint32_t m_frame = 0;
    float m_dt = 1.0f / 60.0f;
    int m_raysFrame = 0;
    float m_probeDist[kProbeRays];
    glm::vec3 m_probeNormal[kProbeRays]; // the hit surface's normal (y: -1 a ceiling, 0 a wall, 1 the ground)
    int m_probeNext = 0;
    bool m_probeReady = false;
    bool m_insideCar = false;
    Probe m_probe;
    std::vector<SoundPortal> m_portals;
    redline::audio::EnvironmentParams m_env;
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
// same pistol shot in the open, behind a wall and 400 m off; then steps and a
// shot in an open field, an alley, a tunnel and a parking garage) to a WAV file.
// phones: the headphone head model instead of speaker panning.
bool renderAcousticsDemo(const std::string& path, bool phones);
// Audio A6: walking past a corner with a car idling behind it, a siren heard
// through a shop's door as it shuts and opens, a helicopter circling overhead.
bool renderPathingDemo(const std::string& path, bool phones);

} // namespace sandbox
