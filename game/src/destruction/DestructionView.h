#pragma once
// Draws breakable buildings: what still stands (one mesh per building,
// rebuilt when it changes), the pieces falling (each its own mesh, moved by
// its body), the rubble (one mesh per building) and the dust.
//
// Dust is soft see-through puffs (the smoke look: params 32 + 256) in each
// material's colour: a puff for a crack, a burst for a chunk knocked out, a
// cloud where a falling piece lands, and for a whole collapse a ring that
// rolls out along the ground and hangs there (the collapse cloud).

#include "destruction/DestructionSystem.h"
#include "destruction/GlassView.h"

#include <redline/Mesh.h>
#include <redline/Renderer.h>

#include <map>
#include <memory>
#include <vector>

namespace sandbox::destruction {

class DestructionView {
public:
    DestructionView();
    ~DestructionView();

    // What happened this frame (from DestructionSystem::takeEvents): dust.
    void addEvents(const std::vector<DestructionEvent>& events);
    // Moves the dust on.
    void update(float dt, const glm::vec3& wind);
    // `time`: game seconds (flames flicker, smoke rises). `lights`: fire glow on
    // the street and the walls around (null: none).
    void draw(const DestructionSystem& system, float blend, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out,
              float time = 0.0f, std::vector<redline::LocalLight>* lights = nullptr);
    // Most fire lights in a frame (they're the costliest part of a fire).
    static constexpr size_t kMaxFireLights = 8;

    // Forgets the dust and the built meshes (after the world is reset).
    void clear();

    size_t puffCount() const { return m_puffs.size(); }
    static constexpr size_t kMaxPuffs = 360;

    // The geometry of a set of chunks (for tests and the view): each chunk
    // moved from its rest place by `rotation` about its centroid, then to `at`
    // + its offset. Faces painted with their element's skins.
    static redline::MeshData chunkMesh(const Structure& s, const std::vector<int>& chunks,
                                       const std::vector<glm::vec3>& offsets, const glm::quat& rotation);

private:
    struct Built {
        uint32_t version = 0;
        std::unique_ptr<redline::Mesh> standing, rubble;
        glm::vec3 origin{0.0f};
    };
    struct Puff {
        glm::vec3 position{0.0f}, velocity{0.0f};
        float size = 1.0f, growth = 0.5f;
        float age = 0.0f, life = 6.0f;
        float opacity = 0.5f;
        int colour = 0;
        glm::vec3 dust{-1.0f}; // its own colour (sRGB) instead of the material's
        float turn = 0.0f;
    };
    // Flames out of windows, smoke columns and glow for every building on fire.
    void drawFires(const DestructionSystem& system, const glm::vec3& viewPos, float time, std::vector<redline::MeshInstance>& out,
                   std::vector<redline::LocalLight>* lights);
    void puff(const glm::vec3& at, const glm::vec3& velocity, float size, float growth, float life, float opacity, StructMat mat,
              const glm::vec3& dust = glm::vec3(-1.0f));

    std::map<const Structure*, Built> m_built;
    std::map<uint32_t, std::unique_ptr<redline::Mesh>> m_pieceMeshes; // by body id
    std::vector<Puff> m_puffs;
    std::unique_ptr<redline::Mesh> m_dust[size_t(StructMat::Count)];
    std::unique_ptr<redline::Mesh> m_flame, m_flameCore, m_smokeBlack, m_smokeGrey;
    glm::vec3 m_wind{0.0f};
    uint32_t m_seed = 1;
    GlassView m_glass;
    // Blast marks: one mesh of decal cards, rebuilt when they change.
    std::unique_ptr<redline::Mesh> m_marks;
    uint32_t m_marksVersion = ~0u;
    uint32_t m_cratersVersion = ~0u;
    std::unique_ptr<redline::Mesh> m_facadeDebris; // the lumps of wall blown into the street (Facades.h)
    glm::vec3 m_facadeDebrisOrigin{0.0f};
    uint32_t m_facadeVersion = ~0u;
    glm::vec3 m_marksOrigin{0.0f};
};

} // namespace sandbox::destruction
