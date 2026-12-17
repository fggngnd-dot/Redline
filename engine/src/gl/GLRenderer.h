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
    void draw() const;
    void updateVertices(const Vertex* vertices, size_t count) override;

private:
    GLuint m_vao = 0, m_vbo = 0, m_ibo = 0;
    GLsizei m_indexCount = 0;
};

class GLRenderer final : public Renderer {
public:
    explicit GLRenderer(Window& window); // the window must have an OpenGL context
    ~GLRenderer() override;

    std::unique_ptr<GpuMesh> upload(const MeshData& data, MeshUsage usage) override;
    void setTextures(const TextureSetData& textures) override;
    using Renderer::render;
    void render(const std::vector<const Mesh*>& meshes, const std::vector<MeshInstance>& instances,
                const CameraView& camera, const Environment& env, glm::ivec2 viewportSize) override;
    GraphicsApi api() const override { return GraphicsApi::OpenGL; }
    const std::string& deviceName() const override { return m_deviceName; }

    int shadowMapSize = 4096;

private:
    void createShadowMap();
    glm::mat4 computeLightViewProj(const Environment& env) const;

    std::unique_ptr<Shader> m_litShader;
    std::unique_ptr<Shader> m_depthShader;
    std::unique_ptr<Shader> m_skyShader;
    GLuint m_emptyVao = 0;
    GLuint m_shadowFbo = 0;
    GLuint m_shadowTexture = 0;
    int m_allocatedShadowSize = 0;
    GLuint m_surfaceTextures[3] = {}; // colour, normal, ARM arrays
    std::vector<glm::vec4> m_layerParams;
    std::string m_deviceName;
};

} // namespace redline
