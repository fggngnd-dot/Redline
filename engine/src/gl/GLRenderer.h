#pragma once
// The OpenGL 3.3 renderer: Redline's original renderer, kept as a fallback
// for machines without Direct3D 12 and for Linux / macOS.
#include "redline/Renderer.h"
#include "GL.h"
#include "Shader.h"

#include <memory>
#include <vector>
#include <glm/vec4.hpp>
#include <string>

namespace redline {

class Window;

class GLMesh final : public GpuMesh {
public:
    GLMesh(const MeshData& data, MeshUsage usage);
    ~GLMesh() override;
    // `count` copies, their records starting at `first` in the instance buffer.
    // With `ranges` (clusters, one copy): only those runs of the index buffer.
    void draw(GLuint instanceBuffer, uint32_t first, uint32_t count, const IndexRange* ranges = nullptr,
              uint32_t rangeCount = 0) const;
    void updateVertices(const Vertex* vertices, size_t count) override;
    void updatePacked(const GpuVertex* vertices, size_t count) override;

private:
    GLuint m_vao = 0, m_vbo = 0, m_ibo = 0, m_skinVbo = 0;
    std::vector<GpuVertex> m_packed; // scratch for updateVertices
    GLsizei m_indexCount = 0;
};

class GLRenderer final : public Renderer {
public:
    explicit GLRenderer(Window& window); // the window must have an OpenGL context
    ~GLRenderer() override;

    std::unique_ptr<GpuMesh> upload(const MeshData& data, MeshUsage usage) override;
    void setTextures(const TextureSetData& textures) override;
    bool updateTextureLayer(uint32_t layer, const TextureSetData& one) override;
    void setOverlayImage(uint32_t width, uint32_t height, const std::vector<uint8_t>& rgba) override;
    void setOverlayPictures(uint32_t width, uint32_t height, const std::vector<uint8_t>& rgba) override;
    using Renderer::render;
    void render(const std::vector<const Mesh*>& meshes, const std::vector<MeshInstance>& instances,
                const CameraView& camera, const Environment& env, glm::ivec2 viewportSize) override;
    GraphicsApi api() const override { return GraphicsApi::OpenGL; }
    const std::string& deviceName() const override { return m_deviceName; }

    int shadowMapSize = 4096;

private:
    void createShadowMap();
    void createTargets(glm::ivec2 size);
    void releaseTargets();
    void drawFullscreen();
    glm::mat4 computeLightViewProj(const Environment& env) const;
    void drawOverlay(glm::ivec2 viewportSize);
    void createProbe();
    // Volumetric clouds (clouds C1): the noise textures, the weather map and the half-size targets.
    void createCloudTextures();
    void uploadCloudMap(const clouds::CloudMap& map);
    void createCloudTargets(glm::ivec2 fullSize);
    void releaseCloudTargets();
    void drawClouds(const Environment& env, const CameraView& camera, const glm::mat4& viewProj, glm::ivec2 viewportSize);
    // The cloud shadow map (clouds C2): before the shadow pass, every frame.
    void drawCloudShadow(const Environment& env, const CameraView& camera);
    void uploadFrameCloudMap(const Environment& env, clouds::CloudMap const*& map, glm::vec3& range);
    std::unique_ptr<Shader> m_cloudShadowShader;
    GLuint m_cloudShadowTex = 0, m_cloudShadowFbo = 0;
    std::unique_ptr<Shader> m_cloudShader;
    GLuint m_cloudPlace = 0, m_cloudShape = 0, m_cloudDetail = 0, m_cloudWeather = 0;
    uint32_t m_cloudWeatherVersion = ~0u;
    glm::vec2 m_cloudFrameRange{0.0f};
    glm::vec4 m_cloudMapInfo{0.0f};
    struct SmokeTarget {
        GLuint fbo = 0, light = 0, depth = 0;
        int width = 0, height = 0;
    } m_smokeTarget;
    std::unique_ptr<Shader> m_smokeShader;
    bool m_smokeDrawn = false;      // the smoke pass ran this frame (the resolve lays it over the scene)
    uint32_t m_smokeFrame = 0;
    void drawSmoke(const Environment& env, const CameraView& camera, const glm::mat4& viewProj, glm::ivec2 viewportSize);
    void releaseSmokeTarget();
    struct CloudTarget {
        GLuint fbo = 0, light = 0, depth = 0;
        int width = 0, height = 0;
    } m_cloudTargets[2];
    int m_cloudCurrent = 0;          // which target this frame wrote (the composite reads it)
    bool m_cloudHistoryValid = false;
    bool m_cloudsDrawn = false;      // the cloud pass ran this frame
    uint32_t m_cloudFrame = 0;
    glm::vec3 m_cloudLastCamera{0.0f};

    std::unique_ptr<Shader> m_litShader;
    std::unique_ptr<Shader> m_probeShader; // the lit shader built with PROBE (draws the scene probe)
    GLuint m_probeFbo = 0, m_probeTexture = 0, m_probeDepth = 0; // Renderer::sceneProbe: 6 layers + mips
    std::unique_ptr<Shader> m_depthShader;
    std::unique_ptr<Shader> m_skyShader;
    // After the scene: ambient occlusion, bloom, tone mapping, anti-aliasing.
    std::unique_ptr<Shader> m_ssaoShader, m_ssaoBlurShader, m_resolveShader, m_bloomDownShader, m_bloomUpShader,
        m_tonemapShader, m_fxaaShader, m_upscaleShader, m_luminanceShader, m_exposureShader, m_localLumShader, m_localBlurShader, m_taaShader,
        m_dofShader, m_motionBlurShader;
    struct Target {
        GLuint fbo = 0, texture = 0;
        int width = 0, height = 0;
    };
    GLuint m_sceneFbo = 0, m_sceneColor = 0, m_sceneSurface = 0, m_sceneAmbient = 0, m_sceneDepth = 0, m_sceneMotion = 0;
    GLuint m_softDepth = 0, m_softFbo = 0, m_softColor = 0, m_softColorFbo = 0; // a copy of m_sceneSurface the see-through pass reads (soft fire against the scene)
    Target m_ao, m_aoBlur, m_hdr, m_ldr;
    Target m_taaTargets[2]; // temporal AA: this frame's result and last frame's (Renderer::m_taa.history)
    Target m_cameraFx[2]; // depth of field / motion blur results (ping-pong)
    Target m_luminance, m_exposure; // auto exposure: 32x16 patch brightness, 1x1 eased exposure
    Target m_localLum[2];           // local exposure: log2 brightness at 1/16 size (r edge-aware, g plain blur)
    float m_exposureClock = 0.0f;   // Environment::time at the last exposure update
    static constexpr int kBloomLevels = 6;
    Target m_bloom[kBloomLevels];
    int m_bloomCount = 0;
    glm::ivec2 m_targetSize{0, 0};
    GLuint m_emptyVao = 0;
    GLuint m_shadowFbo = 0;
    GLuint m_shadowTexture = 0;
    // The close shadow cascade (Renderer::kCloseShadowReach): a small sharp map round the camera, beside the big one.
    GLuint m_closeShadowFbo = 0;
    GLuint m_closeShadowTexture = 0;
    int m_allocatedShadowSize = 0;
    GLuint m_surfaceTextures[3] = {}; // colour, normal, ARM arrays
    std::vector<glm::vec4> m_layerParams;
    uint32_t m_layerSize = 0, m_layerMips = 0; // the arrays' size
    std::string m_deviceName;
    // The 2D overlay.
    std::unique_ptr<Shader> m_overlayShader;
    GLuint m_overlayVao = 0, m_overlayVbo = 0, m_overlayTexture = 0;
    GLuint m_pictureTexture = 0; // setOverlayPictures (a 1x1 white until set)
    // Per-instance data for this frame's draws (Renderer::InstanceRecord), refilled every frame.
    GLuint m_instanceVbo = 0;
    GLuint m_boneBuffer = 0, m_boneTexture = 0; // this frame's bone palette, read as a buffer texture
    size_t m_boneCapacity = 0;
    GLuint m_lightGridBuffer = 0, m_lightGridTexture = 0; // this frame's clustered lights (uvec4 rows)
    size_t m_lightGridCapacity = 0;
    size_t m_instanceCapacity = 0;
    std::vector<InstanceRecord> m_records;
    std::vector<DrawBatch> m_batches;
    std::vector<uint32_t> m_picked;
};

} // namespace redline
