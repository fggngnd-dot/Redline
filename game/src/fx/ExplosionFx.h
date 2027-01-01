#pragma once
// What an explosion looks like (playtest 2, modelled on the GTA 6 reference
// clips studied frame by frame): a white-hot flash that lights the street
// with a star of spark streaks (0-0.2 s), a rolling orange fireball two or
// three car widths across (0.2-0.6 s) that rises into a mushroom whose edges
// go red then black (0.6-1.6 s), burning debris arcing out on smoke trails,
// a column of black smoke, and a scorch mark left on the ground for minutes.
//
// Fire itself is drawn with the renderer's fire flag (params.w 32 + 512):
// see-through, glowing, soft at the edges and licking upward, instead of
// solid yellow shapes. flame() builds one such instance for anyone else
// drawing fire (burning cars, pool fires).
//
// Pure looks: the blast's damage, sound and screen shake live elsewhere.

#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <memory>
#include <redline/Mesh.h>
#include <redline/Renderer.h>
#include <vector>

namespace sandbox::fx {

// Renderer flags for a fire instance (see redline::MeshInstance::params).
inline constexpr float kFireFlags = 32.0f + 512.0f;
inline constexpr float kSmokeFlags = 32.0f + 256.0f;
// params for fire: opacity, heat (1 white-yellow .. 0 dull red), brightness.
inline glm::vec4 fireParams(float opacity, float heat, float brightness) { return {opacity, heat, brightness, kFireFlags}; }

class ExplosionFx {
public:
    ExplosionFx();
    ~ExplosionFx();

    // A blast at `centre` (radius and strength as Simulation::Explosion), the ground under it at `groundY`.
    // `vehicle`: a car or truck going up. Its own torn panels, wheels, glass and trim fly from the car damage
    // (softbody/CrashSystem), so no stand-in pieces are thrown here (they read as plain black boxes round every
    // wreck: vvslov's 12-26 dev room blasts).
    void add(const glm::vec3& centre, float radius, float strength, float groundY, float time, bool vehicle = false);
    // Ages everything (game time).
    void step(float time);
    // 0 broad day .. 1 night: the blast's light is on the night scale of the local lights, so by day it is cut
    // to a small share or it out-lights the sun and washes the whole street orange-pink (12-31 PC check).
    float darkness = 1.0f;
    void draw(const glm::vec3& viewPos, float time, std::vector<redline::MeshInstance>& out, std::vector<redline::LocalLight>* lights) const;
    // 0..1: how much a blast near `viewPos` should flash the screen (warm white) right now.
    float screenFlash(const glm::vec3& viewPos, float time) const;
    void clear();

    // A soft fire puff (unit sphere: scale with the matrix), for other views.
    const redline::Mesh* puff() const { return m_puff.get(); }
    const redline::Mesh* smokePuff() const { return m_smoke.get(); }

    size_t active() const { return m_blasts.size(); }
    size_t scorches() const { return m_scorches.size(); }

    static constexpr size_t kMaxBlasts = 40; // a pile-up's chain of 20-30 blasts keeps all its pieces
    static constexpr size_t kMaxScorches = 24;
    // The wind its clouds drift on (m/s, set each frame by the game): calm air leaves a light drift.
    glm::vec3 wind{0.0f};
    // Seconds every new blast's look starts already aged by (--blast-age, to see its cloud late on
    // without rendering minutes of frames). Only the look: the blast itself still goes off now.
    static inline float testAge = 0.0f;
    static constexpr float kLife = 122.0f;      // seconds a blast is drawn (its cloud last: up to two minutes)
    static constexpr float kScorchLife = 240.0f;

    struct Debris {
        glm::vec3 velocity{0.0f};
        float spin = 0.0f, size = 0.3f;
        bool burning = true;
    };
    struct Blast {
        glm::vec3 centre{0.0f};
        float radius = 5.0f, strength = 1.0f, groundY = 0.0f, born = 0.0f;
        uint32_t seed = 0;
        std::vector<glm::vec3> sparks; // directions
        std::vector<Debris> debris;
    };
    struct Scorch {
        glm::vec3 at{0.0f};
        float radius = 3.0f, born = 0.0f, yaw = 0.0f;
    };
    // A blast's piece that has landed, left lying once the blast's smoke has gone (a wreck stays a wreck).
    struct Lying {
        glm::vec3 at{0.0f};
        glm::mat3 shape{1.0f};
        float born = 0.0f;
    };
    static constexpr size_t kMaxLying = 400;
    size_t lying() const { return m_lying.size(); }
    const std::vector<Blast>& blasts() const { return m_blasts; }
    // Where a piece of debris is `t` seconds after its blast (it lands and stops on the ground).
    static glm::vec3 debrisAt(const Blast& b, const Debris& d, float t);

private:
    std::unique_ptr<redline::Mesh> m_puff, m_smoke, m_spark, m_chunk, m_scorch;
    std::unique_ptr<redline::Mesh> m_ember; // a burning piece's streak: deeper orange than a spark
    std::vector<Blast> m_blasts;
    std::vector<Scorch> m_scorches;
    std::vector<Lying> m_lying;
    uint32_t m_count = 0;
    void layDown(const Blast& b); // its landed pieces into m_lying
};

} // namespace sandbox::fx
