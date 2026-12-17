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
    float fogDensity = 0.0011f;
    float exposure = 1.0f;
};

struct CameraView {
    glm::mat4 view{1.0f};
    glm::mat4 projection{1.0f};
    glm::vec3 position{0.0f};
};

struct RenderStats {
    size_t drawCalls = 0;
    size_t triangles = 0;
};

// Draws meshes with sun lighting, shadows, a sky and distance fog.
class Renderer {
public:
    Renderer();
    ~Renderer();

    bool shadowsEnabled = true;
    bool wireframe = false;
    int shadowMapSize = 4096;
    // Area the sun's shadows cover. Leave empty to cover every mesh drawn;
    // set it to skip huge flat things (like distant ground) that cast no shadow.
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
