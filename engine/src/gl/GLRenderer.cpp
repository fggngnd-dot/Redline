#include "GLRenderer.h"
#include "redline/Frustum.h"
#include "redline/Log.h"
#include "redline/Window.h"

#include <cmath>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <stdexcept>
#include <string>

#include "GLShaders.inl"

namespace redline {

namespace {
constexpr const char* kVersion = "#version 330 core\n";

std::unique_ptr<Shader> makeShader(const char* vs, const char* fs, const char* name)
{
    const std::string v = std::string(kVersion) + shaders::kCommon + vs;
    const std::string f = std::string(kVersion) + shaders::kCommon + fs;
    return std::make_unique<Shader>(v.c_str(), f.c_str(), name);
}

void applyEnvironment(const Shader& s, const Environment& env)
{
    s.set("uSunDir", glm::normalize(env.sunDirection));
    s.set("uSunColor", env.sunColor);
    s.set("uSunIntensity", env.sunIntensity);
    s.set("uSkyZenith", env.skyZenith);
    s.set("uSkyHorizon", env.skyHorizon);
    s.set("uGroundBounce", env.groundBounce);
    s.set("uExposure", env.exposure);
}
} // namespace

GLMesh::GLMesh(const MeshData& data) : m_indexCount(GLsizei(data.indices.size()))
{
    glGenVertexArrays(1, &m_vao);
    glGenBuffers(1, &m_vbo);
    glGenBuffers(1, &m_ibo);
    glBindVertexArray(m_vao);

    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(data.vertices.size() * sizeof(Vertex)), data.vertices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(data.indices.size() * sizeof(uint32_t)), data.indices.data(), GL_STATIC_DRAW);

    constexpr GLsizei stride = sizeof(Vertex);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(Vertex, position)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(Vertex, normal)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(Vertex, color)));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(Vertex, material)));

    glBindVertexArray(0);
}

GLMesh::~GLMesh()
{
    glDeleteBuffers(1, &m_ibo);
    glDeleteBuffers(1, &m_vbo);
    glDeleteVertexArrays(1, &m_vao);
}

void GLMesh::draw() const
{
    glBindVertexArray(m_vao);
    glDrawElements(GL_TRIANGLES, m_indexCount, GL_UNSIGNED_INT, nullptr);
}

GLRenderer::GLRenderer(Window& window)
{
    if (!window.hasOpenGL())
        throw std::logic_error("GLRenderer needs a window made with WindowSettings::openGL = true");
    m_deviceName = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
    m_litShader = makeShader(shaders::kLitVertex, shaders::kLitFragment, "lit");
    m_depthShader = makeShader(shaders::kDepthVertex, shaders::kDepthFragment, "shadow depth");
    m_skyShader = makeShader(shaders::kSkyVertex, shaders::kSkyFragment, "sky");
    glGenVertexArrays(1, &m_emptyVao);
    createShadowMap();
    setMeshUploader(this);
}

std::unique_ptr<GpuMesh> GLRenderer::upload(const MeshData& data) { return std::make_unique<GLMesh>(data); }

GLRenderer::~GLRenderer()
{
    setMeshUploader(nullptr);
    glDeleteFramebuffers(1, &m_shadowFbo);
    glDeleteTextures(1, &m_shadowTexture);
    glDeleteVertexArrays(1, &m_emptyVao);
}

void GLRenderer::createShadowMap()
{
    if (m_shadowTexture) {
        glDeleteFramebuffers(1, &m_shadowFbo);
        glDeleteTextures(1, &m_shadowTexture);
    }
    glGenTextures(1, &m_shadowTexture);
    glBindTexture(GL_TEXTURE_2D, m_shadowTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, shadowMapSize, shadowMapSize, 0, GL_DEPTH_COMPONENT,
                 GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    const float white[] = {1.0f, 1.0f, 1.0f, 1.0f};
    glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, white);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);

    glGenFramebuffers(1, &m_shadowFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, m_shadowFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, m_shadowTexture, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        throw std::runtime_error("Shadow map framebuffer is incomplete");
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    m_allocatedShadowSize = shadowMapSize;
}

// Fits an orthographic "sun camera" around the area that gets shadows.
glm::mat4 GLRenderer::computeLightViewProj(const Environment& env) const
{
    const glm::vec3 toSun = glm::normalize(env.sunDirection);
    const glm::vec3 up = std::abs(toSun.y) > 0.99f ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0);

    if (shadowRadius > 0.0f) {
        // A sphere around the focus point. The sun "camera" only rotates, never
        // changes size, and its position is snapped to whole shadow-map pixels.
        const float r = shadowRadius;
        const glm::mat4 lightRot = glm::lookAt(glm::vec3(0.0f), -toSun, up);
        glm::vec3 c = glm::vec3(lightRot * glm::vec4(shadowCenter, 1.0f));
        const float texel = 2.0f * r / float(shadowMapSize);
        c.x = std::floor(c.x / texel) * texel;
        c.y = std::floor(c.y / texel) * texel;
        // Depth range: generous toward the sun for tall towers; anything even
        // closer is clamped (GL_DEPTH_CLAMP) so it still casts.
        const glm::mat4 lightProj = glm::ortho(c.x - r, c.x + r, c.y - r, c.y + r, -c.z - r - 600.0f, -c.z + r);
        return lightProj * lightRot;
    }

    Bounds all = shadowArea;
    if (!all.valid())
        for (const DrawEntry& d : m_draws)
            if (d.bounds.valid()) {
                all.include(d.bounds.min);
                all.include(d.bounds.max);
            }
    if (!all.valid())
        return glm::mat4(1.0f);

    const glm::vec3 center = (all.min + all.max) * 0.5f;
    const float radius = glm::length(all.max - all.min) * 0.5f;
    const glm::mat4 lightView = glm::lookAt(center + toSun * radius * 2.0f, center, up);

    Bounds ls;
    for (int i = 0; i < 8; ++i) {
        const glm::vec3 corner((i & 1) ? all.max.x : all.min.x, (i & 2) ? all.max.y : all.min.y,
                               (i & 4) ? all.max.z : all.min.z);
        ls.include(glm::vec3(lightView * glm::vec4(corner, 1.0f)));
    }
    const glm::mat4 lightProj = glm::ortho(ls.min.x, ls.max.x, ls.min.y, ls.max.y, -ls.max.z - 1.0f, -ls.min.z + 1.0f);
    return lightProj * lightView;
}

void GLRenderer::render(const std::vector<const Mesh*>& meshes, const std::vector<MeshInstance>& instances,
                        const CameraView& camera, const Environment& env, glm::ivec2 viewportSize)
{
    m_stats = {};
    if (viewportSize.x <= 0 || viewportSize.y <= 0)
        return; // minimised
    gatherDraws(meshes, instances);

    if (m_allocatedShadowSize != shadowMapSize)
        createShadowMap();

    const glm::mat4 lightViewProj = computeLightViewProj(env);
    const Frustum lightFrustum(lightViewProj);

    // 1) Shadow pass: render depth as seen from the sun.
    if (shadowsEnabled) {
        glBindFramebuffer(GL_FRAMEBUFFER, m_shadowFbo);
        glViewport(0, 0, shadowMapSize, shadowMapSize);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glDepthMask(GL_TRUE);
        glDisable(GL_CULL_FACE);
        glClear(GL_DEPTH_BUFFER_BIT);
        glEnable(GL_POLYGON_OFFSET_FILL);
        glEnable(GL_DEPTH_CLAMP);
        glPolygonOffset(2.0f, 4.0f);
        m_depthShader->bind();
        m_depthShader->set("uLightViewProj", lightViewProj);
        const GLint originLoc = m_depthShader->location("uMeshOrigin");
        const GLint rotationLoc = m_depthShader->location("uMeshRotation");
        for (const DrawEntry& d : m_draws) {
            if (!lightFrustum.intersects(d.bounds, true))
                continue;
            Shader::set(originLoc, d.origin);
            Shader::set(rotationLoc, d.rotation);
            static_cast<const GLMesh*>(d.mesh->gpu())->draw();
            ++m_stats.drawCalls;
        }
        glDisable(GL_DEPTH_CLAMP);
        glDisable(GL_POLYGON_OFFSET_FILL);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    // 2) Main pass.
    glViewport(0, 0, viewportSize.x, viewportSize.y);
    glEnable(GL_MULTISAMPLE);
    glClear(GL_DEPTH_BUFFER_BIT | GL_COLOR_BUFFER_BIT);

    const glm::mat4 viewProj = camera.projection * camera.view;

    // Sky first, with depth writes off, so the scene draws over it.
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    m_skyShader->bind();
    applyEnvironment(*m_skyShader, env);
    m_skyShader->set("uInvViewProj", glm::inverse(viewProj));
    m_skyShader->set("uCameraPos", camera.position);
    glBindVertexArray(m_emptyVao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    ++m_stats.drawCalls;

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LESS);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    if (wireframe)
        glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);

    m_litShader->bind();
    applyEnvironment(*m_litShader, env);
    m_litShader->set("uViewProj", viewProj);
    m_litShader->set("uLightViewProj", lightViewProj);
    m_litShader->set("uCameraPos", camera.position);
    m_litShader->set("uAmbientIntensity", env.ambientIntensity);
    m_litShader->set("uFogDensity", env.fogDensity);
    m_litShader->set("uFogFalloff", env.fogHeightFalloff);
    m_litShader->set("uFogEnd", env.fogEnd);
    m_litShader->set("uShadowsEnabled", shadowsEnabled ? 1 : 0);
    m_litShader->set("uShadowTexel", 1.0f / float(shadowMapSize));
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_shadowTexture);
    m_litShader->set("uShadowMap", 0);

    const Frustum cameraFrustum(viewProj);
    const GLint originLoc = m_litShader->location("uMeshOrigin");
    const GLint rotationLoc = m_litShader->location("uMeshRotation");
    for (const DrawEntry& d : m_draws) {
        if (!cameraFrustum.intersects(d.bounds)) {
            ++m_stats.meshesCulled;
            continue;
        }
        Shader::set(originLoc, d.origin);
        Shader::set(rotationLoc, d.rotation);
        static_cast<const GLMesh*>(d.mesh->gpu())->draw();
        ++m_stats.drawCalls;
        ++m_stats.meshesDrawn;
        m_stats.triangles += d.mesh->triangleCount();
    }

    if (wireframe)
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    glBindVertexArray(0);
}

} // namespace redline
