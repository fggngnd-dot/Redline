#pragma once
#include "redline/Mesh.h"
#include "redline/Shader.h"

#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <memory>
#include <vector>

namespace redline {

// Lighting and atmosphere for the whole scene. Colours are linear (not sRGB).
struct Environment {
    glm::vec3 sunDirection{-0.42f, 0.78f, 0.46f}; // points TOWARD the sun
    glm::vec3 sunColor{1.0f, 0.92f, 0.80f};
    float sunIntensity = 2.4f;
    glm::vec3 skyZenith{0.10f, 0.28f, 0.70f};
    glm::vec3 skyHorizon{0.55f, 0.66f, 0.80f};
    glm::vec3 groundBounce{0.30f, 0.27f, 0.24f};
    float ambientIntensity = 0.6f;
    float fogDensity = 0.0011f;      // haze at ground level
    float fogHeightFalloff = 0.004f; // haze thins out with height (halves every ~170 m)
    float fogEnd = 0.0f;             // if > 0: everything fades fully into the sky by this distance
    float exposure = 1.0f;
};

struct CameraView {
    glm::mat4 view{1.0f};
    glm::mat4 projection{1.0f};
    glm::vec3 position{0.0f};
};

struct RenderStats {
    size_t drawCalls = 0;
    size_t triangles = 0;     // drawn in the main (camera) pass
    size_t meshesDrawn = 0;   // main pass
    size_t meshesCulled = 0;  // skipped in the main pass because they were off screen
};

// Draws meshes with sun lighting, shadows, a sky and distance fog.
class Renderer {
public:
    Renderer();
    ~Renderer();

    bool shadowsEnabled = true;
    bool wireframe = false;
    int shadowMapSize = 4096;
    // Where the sun's shadows are sharpest. In a big world, shadows can only
    // cover the area around the camera: set shadowRadius (metres) and move
    // shadowCenter with the camera every frame. The shadow map stays locked to
    // its pixel grid as it moves, so shadow edges don't shimmer.
    glm::vec3 shadowCenter{0.0f};
    float shadowRadius = 0.0f;
    // Used only when shadowRadius is 0: a fixed area the shadows cover
    // (empty = fit every mesh drawn). Fine for small scenes.
    Bounds shadowArea;

    void render(const std::vector<const Mesh*>& meshes, const CameraView& camera, const Environment& env,
                glm::ivec2 viewportSize);

    const RenderStats& stats() const { return m_stats; }

private:
    void createShadowMap();
    glm::mat4 computeLightViewProj(const std::vector<const Mesh*>& meshes, const Environment& env) const;

    std::unique_ptr<Shader> m_litShader;
    std::unique_ptr<Shader> m_depthShader;
    std::unique_ptr<Shader> m_skyShader;
    GLuint m_emptyVao = 0;
    GLuint m_shadowFbo = 0;
    GLuint m_shadowTexture = 0;
    int m_allocatedShadowSize = 0;
    RenderStats m_stats;
};

} // namespace redline
