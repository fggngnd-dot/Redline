#include "GLRenderer.h"
#include "redline/Frustum.h"
#include "redline/Log.h"
#include "redline/Window.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <stdexcept>
#include <string>

#include <chrono>

#include "redline/DiskCache.h"
#include "GLShaders.inl"
#include "GLCloudShaders.inl"
#include "GLSmokeShaders.inl"

namespace redline {

namespace {
GLuint makeTexture(GLenum internalFormat, GLenum format, GLenum type, int w, int h, GLenum filter);
constexpr const char* kVersion = "#version 330 core\n";

std::unique_ptr<Shader> makeShader(const char* vs, const char* fs, const char* name, const char* defines = "")
{
    const std::string v = std::string(kVersion) + defines + shaders::kCommon + vs;
    const std::string f = std::string(kVersion) + defines + shaders::kCommon + fs;
    return std::make_unique<Shader>(v.c_str(), f.c_str(), name);
}

// The cloud shadow map's place this frame (GLRenderer::drawCloudShadow; z = 0: none).
// Every shader gets it, with the map on texture unit 15 (cloudShadow / cloudDensity in kCommon).
glm::vec4 g_cloudShadowInfo{0.0f};
constexpr int kCloudShadowUnit = 15;
// The close shadow cascade's map and place this frame (GLRenderer::render; x = 0: none): every lit shader may read it
// (closeShadow in the lit shader), with the map on texture unit 14. y: its reach (m from the camera), z: one pixel
// in map units, w: how far to look up off the surface (m).
constexpr int kCloseShadowUnit = 14;
constexpr int kCloseShadowSize = 2048;
glm::vec4 g_closeShadowInfo{0.0f};
glm::mat4 g_closeShadowViewProj{1.0f};
constexpr int kCloudShadowSize = 512;
constexpr float kCloudShadowArea = 24000.0f; // m: 12 km round the camera

void applyEnvironment(const Shader& s, const Environment& env)
{
    s.set("uCloudShadow", kCloudShadowUnit);
    s.set("uCloudShadowInfo", g_cloudShadowInfo);
    s.set("uCloseShadow", kCloseShadowUnit);
    s.set("uCloseShadowInfo", g_closeShadowInfo);
    s.set("uCloseShadowViewProj", g_closeShadowViewProj);
    s.set("uSunDir", glm::normalize(env.sunDirection));
    s.set("uSunColor", env.sunColor);
    s.set("uSunIntensity", env.sunIntensity);
    s.set("uSkyZenith", env.skyZenith);
    s.set("uTwilight", env.twilight);
    s.set("uSkyHorizon", env.skyHorizon);
    s.set("uGroundBounce", env.groundBounce);
    s.set("uExposure", env.exposure);
    s.set("uCloudCover", env.cloudCover);
    s.set("uCloudDensity", env.cloudDensity);
    s.set("uAurora", env.aurora);
    s.set("uStorm", env.storm);
    s.set("uRainFx", env.rainFx);
    s.set("uSnow", env.snow);
    s.set("uWinter", env.winter);
    s.set("uWetFx", env.wetFx);
    s.set("uSeason", env.season);
    s.set("uSummer", env.summer);
    s.set("uAutumn", env.autumn);
    s.set("uGreenRiver", env.greenRiver);
    s.set("uGreenSeg", env.greenSeg);
    s.set("uCityGrid", env.cityGrid);
    const ColorGrade& g = env.grade;
    s.set("uGradeCurve", g.curve());
    s.set("uGradeBalance", glm::vec4(g.whiteBalance, g.saturation));
    s.set("uGradeShadows", glm::vec4(g.shadows, g.sCurve));
    s.set("uGradeHighlights", glm::vec4(g.highlights, 0.0f));
}
} // namespace

GLMesh::GLMesh(const MeshData& data, MeshUsage usage) : m_indexCount(GLsizei(data.indices.size()))
{
    glGenVertexArrays(1, &m_vao);
    glGenBuffers(1, &m_vbo);
    glGenBuffers(1, &m_ibo);
    glBindVertexArray(m_vao);

    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    {
        std::vector<GpuVertex> packed(data.vertices.size());
        packVertices(data.vertices.data(), data.vertices.size(), packed.data());
        glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(packed.size() * sizeof(GpuVertex)), packed.data(),
                     usage == MeshUsage::Dynamic ? GL_DYNAMIC_DRAW : GL_STATIC_DRAW);
    }
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(data.indices.size() * sizeof(uint32_t)), data.indices.data(), GL_STATIC_DRAW);

    // GpuVertex: packed, unpacked to floats for the shaders.
    constexpr GLsizei stride = sizeof(GpuVertex);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(GpuVertex, position)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_SHORT, GL_TRUE, stride, reinterpret_cast<void*>(offsetof(GpuVertex, normal))); // w: own wetness
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_HALF_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(GpuVertex, color)));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 1, GL_HALF_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(GpuVertex, material)));
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 2, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(GpuVertex, uv)));
    glEnableVertexAttribArray(5);
    glVertexAttribPointer(5, 1, GL_HALF_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(GpuVertex, layer)));
    for (GLuint k = 6; k <= 10; ++k) { // per instance (pointed at the frame's records when drawn)
        glEnableVertexAttribArray(k);
        glVertexAttribDivisor(k, 1);
    }
    glEnableVertexAttribArray(13); // per instance: motion since last frame
    glVertexAttribDivisor(13, 1);
    if (!data.skin.empty() && data.skin.size() == data.vertices.size()) {
        // Skinned: which bones bend each vertex (11) and how much (12).
        glGenBuffers(1, &m_skinVbo);
        glBindBuffer(GL_ARRAY_BUFFER, m_skinVbo);
        glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(data.skin.size() * sizeof(SkinVertex)), data.skin.data(), GL_STATIC_DRAW);
        glEnableVertexAttribArray(11);
        glVertexAttribIPointer(11, 4, GL_UNSIGNED_BYTE, GLsizei(sizeof(SkinVertex)), reinterpret_cast<void*>(offsetof(SkinVertex, bone)));
        glEnableVertexAttribArray(12);
        glVertexAttribPointer(12, 4, GL_UNSIGNED_BYTE, GL_TRUE, GLsizei(sizeof(SkinVertex)), reinterpret_cast<void*>(offsetof(SkinVertex, weight)));
    }

    glBindVertexArray(0);
}

GLMesh::~GLMesh()
{
    glDeleteBuffers(1, &m_ibo);
    glDeleteBuffers(1, &m_vbo);
    if (m_skinVbo)
        glDeleteBuffers(1, &m_skinVbo);
    glDeleteVertexArrays(1, &m_vao);
}

void GLMesh::updateVertices(const Vertex* vertices, size_t count)
{
    m_packed.resize(count);
    packVerticesParallel(vertices, count, m_packed.data());
    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    // Orphan the old store first: the GPU may still be drawing last frame's vertices from it, and writing into it
    // in place makes the driver wait for that (or copy it). A fresh store of the same size is handed out at once.
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(count * sizeof(GpuVertex)), m_packed.data(), GL_STREAM_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void GLMesh::updatePacked(const GpuVertex* vertices, size_t count)
{
    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(count * sizeof(GpuVertex)), vertices, GL_STREAM_DRAW); // (orphaned, as above)
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void GLMesh::draw(GLuint instanceBuffer, uint32_t first, uint32_t count, const IndexRange* ranges, uint32_t rangeCount) const
{
    glBindVertexArray(m_vao);
    // Point the per-instance attributes (6-9) at this batch's records (OpenGL 3.3 has no base instance).
    glBindBuffer(GL_ARRAY_BUFFER, instanceBuffer);
    for (GLuint k = 0; k < 6; ++k)
        glVertexAttribPointer(k < 5 ? 6 + k : 13, 4, GL_FLOAT, GL_FALSE, GLsizei(sizeof(Renderer::InstanceRecord)),
                              reinterpret_cast<void*>(size_t(first) * sizeof(Renderer::InstanceRecord) + k * 16));
    if (!ranges || rangeCount == 0) {
        glDrawElementsInstanced(GL_TRIANGLES, m_indexCount, GL_UNSIGNED_INT, nullptr, GLsizei(count));
        return;
    }
    for (uint32_t r = 0; r < rangeCount; ++r) // clusters: the runs that show
        glDrawElementsInstanced(GL_TRIANGLES, GLsizei(ranges[r].count), GL_UNSIGNED_INT,
                                reinterpret_cast<const void*>(size_t(ranges[r].first) * sizeof(uint32_t)), 1);
}

GLRenderer::GLRenderer(Window& window)
{
    if (!window.hasOpenGL())
        throw std::logic_error("GLRenderer needs a window made with WindowSettings::openGL = true");
    dlssStatus = "needs the Direct3D 12 renderer";
    frameGenStatus = "needs the Direct3D 12 renderer";
    m_deviceName = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
    const auto shaderStart = std::chrono::steady_clock::now();
    m_litShader = makeShader(shaders::kLitVertex, shaders::kLitFragment, "lit");
    m_probeShader = makeShader(shaders::kLitVertex, shaders::kLitFragment, "scene probe", "#define PROBE 1\n");
    m_depthShader = makeShader(shaders::kDepthVertex, shaders::kDepthFragment, "shadow depth");
    m_skyShader = makeShader(shaders::kSkyVertex, shaders::kSkyFragment, "sky");
    m_ssaoShader = makeShader(shaders::kPostVertex, shaders::kSsaoFragment, "ambient occlusion");
    m_ssaoBlurShader = makeShader(shaders::kPostVertex, shaders::kSsaoBlurFragment, "ambient occlusion blur");
    m_resolveShader = makeShader(shaders::kPostVertex, shaders::kResolveFragment, "resolve");
    m_bloomDownShader = makeShader(shaders::kPostVertex, shaders::kBloomDownFragment, "bloom down");
    m_bloomUpShader = makeShader(shaders::kPostVertex, shaders::kBloomUpFragment, "bloom up");
    m_tonemapShader = makeShader(shaders::kPostVertex, shaders::kTonemapFragment, "tone mapping");
    m_fxaaShader = makeShader(shaders::kPostVertex, shaders::kFxaaFragment, "FXAA");
    m_upscaleShader = makeShader(shaders::kPostVertex, shaders::kUpscaleFragment, "upscale");
    m_taaShader = makeShader(shaders::kPostVertex, shaders::kTaaFragment, "temporal AA");
    m_luminanceShader = makeShader(shaders::kPostVertex, shaders::kLuminanceFragment, "auto exposure");
    m_exposureShader = makeShader(shaders::kPostVertex, shaders::kExposureFragment, "auto exposure");
    m_localLumShader = makeShader(shaders::kPostVertex, shaders::kLocalLumFragment, "local exposure");
    m_localBlurShader = makeShader(shaders::kPostVertex, shaders::kLocalBlurFragment, "local exposure");
    m_dofShader = makeShader(shaders::kPostVertex, shaders::kDofFragment, "depth of field");
    m_motionBlurShader = makeShader(shaders::kPostVertex, shaders::kMotionBlurFragment, "motion blur");
    m_cloudShader = makeShader(shaders::kPostVertex, shaders::kCloudFragment, "volumetric clouds");
    m_cloudShadowShader = makeShader(shaders::kPostVertex, shaders::kCloudFragment, "cloud shadows", "#define CLOUD_SHADOW 1\n");
    m_smokeShader = makeShader(shaders::kPostVertex, shaders::kSmokeFragment, "smoke volumes");
    m_cloudShadowTex = makeTexture(GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, kCloudShadowSize, kCloudShadowSize, GL_LINEAR);
    glGenFramebuffers(1, &m_cloudShadowFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, m_cloudShadowFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_cloudShadowTex, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glGenVertexArrays(1, &m_emptyVao);
    m_overlayShader = makeShader(shaders::kOverlayVertex, shaders::kOverlayFragment, "overlay");
    {
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - shaderStart).count();
        log::info("Shaders ready in " + std::to_string(int(ms)) + " ms; " + cache::summary());
    }
    glGenVertexArrays(1, &m_overlayVao);
    glGenBuffers(1, &m_overlayVbo);
    glBindVertexArray(m_overlayVao);
    glBindBuffer(GL_ARRAY_BUFFER, m_overlayVbo);
    constexpr GLsizei stride = sizeof(OverlayVertex);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(OverlayVertex, position)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(offsetof(OverlayVertex, uv)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, stride, reinterpret_cast<void*>(offsetof(OverlayVertex, color)));
    glBindVertexArray(0);
    createShadowMap();
    createProbe();
    createCloudTextures();
    setMeshUploader(this);
}

// ---- Volumetric clouds (clouds C1) ----

void GLRenderer::createCloudTextures()
{
    auto upload = [](GLuint& tex, const clouds::NoiseVolume& v) {
        const bool volume = v.depth > 1;
        const GLenum target = volume ? GL_TEXTURE_3D : GL_TEXTURE_2D;
        glGenTextures(1, &tex);
        glBindTexture(target, tex);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        for (int m = 0; m < v.mips; ++m) {
            const uint8_t* data = v.data.data() + v.mipOffset(m);
            if (volume)
                glTexImage3D(GL_TEXTURE_3D, m, GL_RGBA8, v.mipSize(m), v.mipSize(m), v.mipDepth(m), 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
            else
                glTexImage2D(GL_TEXTURE_2D, m, GL_RGBA8, v.mipSize(m), v.mipSize(m), 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
        }
        glTexParameteri(target, GL_TEXTURE_BASE_LEVEL, 0);
        glTexParameteri(target, GL_TEXTURE_MAX_LEVEL, v.mips - 1);
        glTexParameteri(target, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(target, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(target, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(target, GL_TEXTURE_WRAP_T, GL_REPEAT);
        if (volume)
            glTexParameteri(target, GL_TEXTURE_WRAP_R, GL_REPEAT);
        glBindTexture(target, 0);
    };
    upload(m_cloudPlace, clouds::placementNoise());
    upload(m_cloudShape, clouds::shapeNoise());
    upload(m_cloudDetail, clouds::detailNoise());
    glGenTextures(1, &m_cloudWeather);
    glBindTexture(GL_TEXTURE_2D, m_cloudWeather);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void GLRenderer::uploadCloudMap(const clouds::CloudMap& map)
{
    glBindTexture(GL_TEXTURE_2D, m_cloudWeather);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, map.size, map.size, 0, GL_RGBA, GL_UNSIGNED_BYTE, map.rgba.data());
    glBindTexture(GL_TEXTURE_2D, 0);
}

void GLRenderer::createCloudTargets(glm::ivec2 fullSize)
{
    releaseCloudTargets();
    const int w = std::max((fullSize.x + 1) / 2, 1), h = std::max((fullSize.y + 1) / 2, 1);
    for (CloudTarget& t : m_cloudTargets) {
        t.width = w;
        t.height = h;
        t.light = makeTexture(GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, w, h, GL_LINEAR);
        t.depth = makeTexture(GL_RG16F, GL_RG, GL_HALF_FLOAT, w, h, GL_LINEAR);
        glGenFramebuffers(1, &t.fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, t.fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t.light, 0);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0 + 1, GL_TEXTURE_2D, t.depth, 0);
        const GLenum bufs[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT0 + 1};
        glDrawBuffers(2, bufs);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            throw std::runtime_error("Cloud framebuffer is incomplete");
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    m_cloudHistoryValid = false;
}

void GLRenderer::releaseCloudTargets()
{
    for (CloudTarget& t : m_cloudTargets) {
        if (t.fbo) {
            glDeleteFramebuffers(1, &t.fbo);
            const GLuint tex[2] = {t.light, t.depth};
            glDeleteTextures(2, tex);
        }
        t = {};
    }
    m_cloudHistoryValid = false;
}

void GLRenderer::uploadFrameCloudMap(const Environment& env, clouds::CloudMap const*& map, glm::vec3& range)
{
    map = &frameCloudMap(env, range);
    if (!m_cloudMap.valid() || m_cloudWeatherVersion != m_cloudMapVersion) {
        uploadCloudMap(*map);
        m_cloudWeatherVersion = m_cloudMap.valid() ? m_cloudMapVersion : ~0u;
    }
}

void GLRenderer::drawCloudShadow(const Environment& env, const CameraView& camera)
{
    g_cloudShadowInfo = glm::vec4(0.0f);
    if (!volumetricClouds || !m_cloudShadowShader || !m_cloudShadowFbo)
        return;
    const clouds::CloudMap* map = nullptr;
    glm::vec3 range{0.0f};
    uploadFrameCloudMap(env, map, range);
    // Snapped to whole texels so the shadows don't crawl as the camera moves.
    const float texel = kCloudShadowArea / float(kCloudShadowSize);
    const glm::vec2 corner = glm::floor((glm::vec2(camera.position.x, camera.position.z) - kCloudShadowArea * 0.5f) / texel) * texel;
    GLint viewport[4];
    glGetIntegerv(GL_VIEWPORT, viewport);
    glBindFramebuffer(GL_FRAMEBUFFER, m_cloudShadowFbo);
    glViewport(0, 0, kCloudShadowSize, kCloudShadowSize);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    const Shader& sh = *m_cloudShadowShader;
    sh.bind();
    applyEnvironment(sh, env);
    auto bind = [](int unit, GLenum target, GLuint tex) {
        glActiveTexture(GL_TEXTURE0 + GLenum(unit));
        glBindTexture(target, tex);
    };
    bind(1, GL_TEXTURE_2D, m_cloudWeather);
    bind(2, GL_TEXTURE_2D, m_cloudPlace);
    bind(3, GL_TEXTURE_3D, m_cloudShape);
    bind(4, GL_TEXTURE_3D, m_cloudDetail);
    sh.set("uCloudWeather", 1);
    sh.set("uCloudPlace", 2);
    sh.set("uCloudShape", 3);
    sh.set("uCloudDetail", 4);
    sh.set("uTime", env.time);
    sh.set("uCloudMapInfo", glm::vec4(map->origin, map->extent, 0.0f));
    const float cloudSun = env.cloudSun >= 0.0f ? env.cloudSun : env.sunIntensity;
    sh.set("uCloudSky", glm::vec4(env.cloudDrift, cloudSun, 0.0f));
    sh.set("uCloudMarch", glm::vec4(range.x, range.y, 0.0f, 0.0f));
    sh.set("uShadowArea", glm::vec4(corner, kCloudShadowArea, 0.0f));
    for (int i = 0; i < 4; ++i)
        sh.set(("uCloudStorms[" + std::to_string(i) + "]").c_str(), env.cloudStorms[i]); // thunderheads shade the ground too
    sh.set("uCloudAloft", glm::vec4(env.cloudAloft, 0.0f, 0.0f));
    drawFullscreen();
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
    bind(kCloudShadowUnit, GL_TEXTURE_2D, m_cloudShadowTex);
    glActiveTexture(GL_TEXTURE0);
    g_cloudShadowInfo = glm::vec4(corner, kCloudShadowArea, range.x);
}

void GLRenderer::drawClouds(const Environment& env, const CameraView& camera, const glm::mat4& viewProj, glm::ivec2 viewportSize)
{
    m_cloudsDrawn = false;
    if (!volumetricClouds || !m_cloudShader)
        return;
    if (m_cloudTargets[0].width != std::max((viewportSize.x + 1) / 2, 1) || m_cloudTargets[0].height != std::max((viewportSize.y + 1) / 2, 1))
        createCloudTargets(viewportSize);
    glm::vec3 range{0.0f};
    const clouds::CloudMap* mapPtr = nullptr;
    uploadFrameCloudMap(env, mapPtr, range);
    const clouds::CloudMap& map = *mapPtr;
    const int prev = m_cloudCurrent;
    m_cloudCurrent ^= 1;
    const CloudTarget& out = m_cloudTargets[m_cloudCurrent];
    const bool cut = glm::length(camera.position - m_cloudLastCamera) > 400.0f || !m_taa.havePrev;
    m_cloudLastCamera = camera.position;

    glBindFramebuffer(GL_FRAMEBUFFER, out.fbo);
    glViewport(0, 0, out.width, out.height);
    m_cloudShader->bind();
    applyEnvironment(*m_cloudShader, env);
    auto bind = [](int unit, GLenum target, GLuint tex) {
        glActiveTexture(GL_TEXTURE0 + GLenum(unit));
        glBindTexture(target, tex);
    };
    bind(0, GL_TEXTURE_2D, m_sceneSurface);
    bind(1, GL_TEXTURE_2D, m_cloudWeather);
    bind(2, GL_TEXTURE_2D, m_cloudPlace);
    bind(3, GL_TEXTURE_3D, m_cloudShape);
    bind(4, GL_TEXTURE_3D, m_cloudDetail);
    bind(5, GL_TEXTURE_2D, m_cloudTargets[prev].light);
    m_cloudShader->set("uSurface", 0);
    m_cloudShader->set("uCloudWeather", 1);
    m_cloudShader->set("uCloudPlace", 2);
    m_cloudShader->set("uCloudShape", 3);
    m_cloudShader->set("uCloudDetail", 4);
    m_cloudShader->set("uCloudHistory", 5);
    m_cloudShader->set("uInvViewProj", glm::inverse(viewProj));
    m_cloudShader->set("uPrevViewProj", m_taa.prevViewProj);
    m_cloudShader->set("uCameraPos", camera.position);
    m_cloudShader->set("uTime", env.time);
    m_cloudShader->set("uCloudMapInfo", glm::vec4(map.origin, map.extent, 1.0f / float(out.width)));
    const float cloudSun = env.cloudSun >= 0.0f ? env.cloudSun : env.sunIntensity;
    m_cloudShader->set("uCloudSky", glm::vec4(env.cloudDrift, cloudSun, float(m_cloudFrame++ % 1024u)));
    m_cloudShader->set("uCloudGlow", glm::vec4(env.cloudCityGlow, env.cloudCirrus));
    for (int i = 0; i < 4; ++i)
        m_cloudShader->set(("uCloudStorms[" + std::to_string(i) + "]").c_str(), env.cloudStorms[i]);
    m_cloudShader->set("uCloudAloft", glm::vec4(env.cloudAloft, 0.0f, 0.0f));
    static const float kSteps[4] = {48.0f, 72.0f, 110.0f, 160.0f};
    m_cloudShader->set("uCloudMarch", glm::vec4(range.z, range.y, kSteps[std::clamp(cloudQuality, 0, 3)],
                                                (m_cloudHistoryValid && !cut) ? 1.0f : 0.0f));
    m_cloudShader->set("uFullSize", glm::vec2(viewportSize));
    m_cloudShader->set("uCloudPass", glm::vec4(1.0f, 0.0f, cloudQuality >= 2 ? 1.0f : 0.0f, 0.0f)); // z: gap scraps (high quality)
    drawFullscreen();
    glActiveTexture(GL_TEXTURE0);
    glViewport(0, 0, viewportSize.x, viewportSize.y);
    m_cloudHistoryValid = true;
    m_cloudsDrawn = true;
}

void GLRenderer::releaseSmokeTarget()
{
    if (m_smokeTarget.fbo) {
        glDeleteFramebuffers(1, &m_smokeTarget.fbo);
        const GLuint tex[2] = {m_smokeTarget.light, m_smokeTarget.depth};
        glDeleteTextures(2, tex);
    }
    m_smokeTarget = {};
}

void GLRenderer::drawSmoke(const Environment& env, const CameraView& camera, const glm::mat4& viewProj, glm::ivec2 viewportSize)
{
    m_smokeDrawn = false;
    if (!volumetricSmoke || !m_smokeShader || smokeVolumes.empty()) {
        smokeVolumes.clear();
        return;
    }
    const int w = std::max((viewportSize.x + 1) / 2, 1), h = std::max((viewportSize.y + 1) / 2, 1);
    if (m_smokeTarget.width != w || m_smokeTarget.height != h) {
        releaseSmokeTarget();
        m_smokeTarget.width = w;
        m_smokeTarget.height = h;
        m_smokeTarget.light = makeTexture(GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, w, h, GL_LINEAR);
        m_smokeTarget.depth = makeTexture(GL_RG16F, GL_RG, GL_HALF_FLOAT, w, h, GL_NEAREST);
        glGenFramebuffers(1, &m_smokeTarget.fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, m_smokeTarget.fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_smokeTarget.light, 0);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0 + 1, GL_TEXTURE_2D, m_smokeTarget.depth, 0);
        const GLenum bufs[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT0 + 1};
        glDrawBuffers(2, bufs);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            log::warn("Smoke framebuffer is incomplete: no smoke volumes");
            volumetricSmoke = false;
            smokeVolumes.clear();
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            return;
        }
    }
    // The kMaxSmokeVolumes that look biggest (see below).
    std::vector<SmokeVolume>& vols = smokeVolumes;
    if (vols.size() > kMaxSmokeVolumes) {
        // By how big each looks (its distance in its own radii, from its edge): by plain distance a few
        // small dust puffs at the camera's feet pushed a blast's whole cloud down the street off the list.
        auto look = [&](const SmokeVolume& v) {
            const float r = std::max(v.radius * std::max(v.stretch, 1.0f), 0.05f);
            return (glm::length(v.centre - camera.position) - r) / r;
        };
        std::partial_sort(vols.begin(), vols.begin() + kMaxSmokeVolumes, vols.end(),
                          [&](const SmokeVolume& a, const SmokeVolume& b) { return look(a) < look(b); });
        vols.resize(kMaxSmokeVolumes);
    }
    glm::vec4 A[kMaxSmokeVolumes], B[kMaxSmokeVolumes], C[kMaxSmokeVolumes], D[kMaxSmokeVolumes];
    for (size_t i = 0; i < vols.size(); ++i) {
        A[i] = glm::vec4(vols[i].centre, std::max(vols[i].radius, 0.05f));
        B[i] = glm::vec4(vols[i].albedo, std::max(vols[i].density, 0.0f));
        C[i] = glm::vec4(vols[i].heat, std::max(vols[i].stretch, 0.3f), vols[i].seed, vols[i].glow);
        D[i] = glm::vec4(std::clamp(vols[i].edge, -1.0f, 1.0f), 0.0f, 0.0f, 0.0f);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, m_smokeTarget.fbo);
    glViewport(0, 0, w, h);
    const Shader& sh = *m_smokeShader;
    sh.bind();
    applyEnvironment(sh, env);
    auto bind = [](int unit, GLenum target, GLuint tex) {
        glActiveTexture(GL_TEXTURE0 + GLenum(unit));
        glBindTexture(target, tex);
    };
    bind(0, GL_TEXTURE_2D, m_sceneSurface);
    bind(3, GL_TEXTURE_3D, m_cloudShape);
    bind(4, GL_TEXTURE_3D, m_cloudDetail);
    sh.set("uSurface", 0);
    sh.set("uCloudShape", 3);
    sh.set("uCloudDetail", 4);
    sh.set("uInvViewProj", glm::inverse(viewProj));
    sh.set("uCameraPos", camera.position);
    sh.set("uTime", env.time);
    sh.set("uAmbientIntensity", env.ambientIntensity);
    sh.set("uFullSize", glm::vec2(viewportSize));
    static const float kSteps[4] = {16.0f, 24.0f, 32.0f, 48.0f};
    sh.set("uSmokeInfo", glm::vec4(float(vols.size()), kSteps[std::clamp(smokeQuality, 0, 3)], float(m_smokeFrame++ % 1024u), 1.0f));
    glUniform4fv(sh.location("uSmokeA"), GLsizei(vols.size()), &A[0].x);
    glUniform4fv(sh.location("uSmokeB"), GLsizei(vols.size()), &B[0].x);
    glUniform4fv(sh.location("uSmokeC"), GLsizei(vols.size()), &C[0].x);
    glUniform4fv(sh.location("uSmokeD"), GLsizei(vols.size()), &D[0].x);
    drawFullscreen();
    glActiveTexture(GL_TEXTURE0);
    glViewport(0, 0, viewportSize.x, viewportSize.y);
    smokeVolumes.clear();
    m_smokeDrawn = true;
}

void GLRenderer::createProbe()
{
    glGenTextures(1, &m_probeTexture);
    glBindTexture(GL_TEXTURE_2D_ARRAY, m_probeTexture);
    for (int mip = 0; mip < kProbeMips; ++mip) {
        const int s = kProbeSize >> mip;
        glTexImage3D(GL_TEXTURE_2D_ARRAY, mip, GL_RGBA16F, s, s, 6, 0, GL_RGBA, GL_HALF_FLOAT, nullptr);
    }
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_BASE_LEVEL, 0);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAX_LEVEL, kProbeMips - 1);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    glGenTextures(1, &m_probeDepth);
    glBindTexture(GL_TEXTURE_2D, m_probeDepth);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, kProbeSize, kProbeSize, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, 0);
    glGenFramebuffers(1, &m_probeFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, m_probeFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, m_probeDepth, 0);
    glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, m_probeTexture, 0, 0);
    const GLenum first = GL_COLOR_ATTACHMENT0;
    glDrawBuffers(1, &first);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        log::warn("Scene probe framebuffer is incomplete: reflections show only the sky");
        sceneProbe = false;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

std::unique_ptr<GpuMesh> GLRenderer::upload(const MeshData& data, MeshUsage usage)
{
    return std::make_unique<GLMesh>(data, usage);
}

void GLRenderer::setTextures(const TextureSetData& tex)
{
    glDeleteTextures(3, m_surfaceTextures);
    for (GLuint& t : m_surfaceTextures)
        t = 0;
    m_layerParams.clear();
    m_textureBytes = 0;
    if (tex.empty())
        return;
    const GLenum formats[3] = {GL_COMPRESSED_SRGB_S3TC_DXT1_EXT, GL_COMPRESSED_RG_RGTC2, GL_COMPRESSED_RGB_S3TC_DXT1_EXT};
    const std::vector<uint8_t>* sources[3] = {&tex.albedo, &tex.normal, &tex.arm};
    const uint32_t blockBytes[3] = {8, 16, 8};
    glGenTextures(3, m_surfaceTextures);
    for (int i = 0; i < 3; ++i) {
        glBindTexture(GL_TEXTURE_2D_ARRAY, m_surfaceTextures[i]);
        const size_t layerBytes = tex.layerBytes(blockBytes[i]);
        size_t mipOffset = 0;
        for (uint32_t mip = 0; mip < tex.mipCount; ++mip) {
            const GLsizei s = GLsizei(std::max(tex.size >> mip, 1u));
            const size_t bytes = TextureSetData::mipBytes(tex.size, mip, blockBytes[i]);
            glCompressedTexImage3D(GL_TEXTURE_2D_ARRAY, GLint(mip), formats[i], s, s, GLsizei(tex.layerCount + tex.spareLayers), 0,
                                   GLsizei(bytes * (tex.layerCount + tex.spareLayers)), nullptr);
            for (uint32_t layer = 0; layer < tex.layerCount; ++layer)
                glCompressedTexSubImage3D(GL_TEXTURE_2D_ARRAY, GLint(mip), 0, 0, GLint(layer), s, s, 1, formats[i],
                                          GLsizei(bytes), sources[i]->data() + layerBytes * layer + mipOffset);
            mipOffset += bytes;
        }
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_BASE_LEVEL, 0);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAX_LEVEL, GLint(tex.mipCount - 1));
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexParameterf(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAX_ANISOTROPY, 8.0f);
        glGetError(); // anisotropy is an extension on some drivers: ignore if it's missing
        m_textureBytes += layerBytes * (tex.layerCount + tex.spareLayers);
    }
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    for (const TextureLayerParams& p : tex.params)
        m_layerParams.emplace_back(p.uvScale, p.normalStrength, p.roughness, p.metalness);
    m_layerParams.resize(tex.layerCount + tex.spareLayers, glm::vec4(1.0f));
    m_layerSize = tex.size;
    m_layerMips = tex.mipCount;
    char msg[128];
    std::snprintf(msg, sizeof msg, "Textures: %u sets at %ux%u, %.0f MB of video memory", tex.layerCount, tex.size,
                  tex.size, double(m_textureBytes) / (1024.0 * 1024.0));
    log::info(msg);
}

bool GLRenderer::updateTextureLayer(uint32_t layer, const TextureSetData& one)
{
    if (!m_surfaceTextures[0] || one.layerCount != 1 || one.size != m_layerSize || one.mipCount != m_layerMips ||
        layer >= m_layerParams.size())
        return false;
    const GLenum formats[3] = {GL_COMPRESSED_SRGB_S3TC_DXT1_EXT, GL_COMPRESSED_RG_RGTC2, GL_COMPRESSED_RGB_S3TC_DXT1_EXT};
    const std::vector<uint8_t>* sources[3] = {&one.albedo, &one.normal, &one.arm};
    const uint32_t blockBytes[3] = {8, 16, 8};
    for (int i = 0; i < 3; ++i) {
        glBindTexture(GL_TEXTURE_2D_ARRAY, m_surfaceTextures[i]);
        size_t offset = 0;
        for (uint32_t mip = 0; mip < one.mipCount; ++mip) {
            const GLsizei s = GLsizei(std::max(one.size >> mip, 1u));
            const size_t bytes = TextureSetData::mipBytes(one.size, mip, blockBytes[i]);
            glCompressedTexSubImage3D(GL_TEXTURE_2D_ARRAY, GLint(mip), 0, 0, GLint(layer), s, s, 1, formats[i],
                                      GLsizei(bytes), sources[i]->data() + offset);
            offset += bytes;
        }
    }
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    const TextureLayerParams& p = one.params[0];
    m_layerParams[layer] = {p.uvScale, p.normalStrength, p.roughness, p.metalness};
    return true;
}

GLRenderer::~GLRenderer()
{
    setMeshUploader(nullptr);
    releaseTargets();
    releaseCloudTargets();
    releaseSmokeTarget();
    {
        const GLuint tex[5] = {m_cloudPlace, m_cloudShape, m_cloudDetail, m_cloudWeather, m_cloudShadowTex};
        glDeleteTextures(5, tex);
        glDeleteFramebuffers(1, &m_cloudShadowFbo);
    }
    glDeleteFramebuffers(1, &m_shadowFbo);
    glDeleteTextures(1, &m_shadowTexture);
    glDeleteFramebuffers(1, &m_closeShadowFbo);
    glDeleteTextures(1, &m_closeShadowTexture);
    glDeleteFramebuffers(1, &m_probeFbo);
    glDeleteTextures(1, &m_probeTexture);
    glDeleteTextures(1, &m_probeDepth);
    glDeleteVertexArrays(1, &m_emptyVao);
    glDeleteTextures(3, m_surfaceTextures);
    glDeleteTextures(1, &m_overlayTexture);
    glDeleteTextures(1, &m_pictureTexture);
    glDeleteBuffers(1, &m_overlayVbo);
    glDeleteVertexArrays(1, &m_overlayVao);
    glDeleteBuffers(1, &m_instanceVbo);
    glDeleteTextures(1, &m_boneTexture);
    glDeleteTextures(1, &m_lightGridTexture);
    glDeleteBuffers(1, &m_lightGridBuffer);
    glDeleteBuffers(1, &m_boneBuffer);
}

void GLRenderer::setOverlayImage(uint32_t width, uint32_t height, const std::vector<uint8_t>& rgba)
{
    if (rgba.size() < size_t(width) * size_t(height) * 4)
        return;
    if (!m_overlayTexture)
        glGenTextures(1, &m_overlayTexture);
    glBindTexture(GL_TEXTURE_2D, m_overlayTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GLint(GL_RGBA8), GLsizei(width), GLsizei(height), 0, GL_RGBA, GL_UNSIGNED_BYTE,
                 rgba.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void GLRenderer::setOverlayPictures(uint32_t width, uint32_t height, const std::vector<uint8_t>& rgba)
{
    if (width == 0 || height == 0 || rgba.size() < size_t(width) * size_t(height) * 4)
        return;
    if (!m_pictureTexture)
        glGenTextures(1, &m_pictureTexture);
    glBindTexture(GL_TEXTURE_2D, m_pictureTexture);
    // Stored as seen on screen (sRGB bytes), sampled raw like the HUD's own colours.
    glTexImage2D(GL_TEXTURE_2D, 0, GLint(GL_RGBA8), GLsizei(width), GLsizei(height), 0, GL_RGBA, GL_UNSIGNED_BYTE,
                 rgba.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void GLRenderer::drawOverlay(glm::ivec2 viewportSize)
{
    if (!m_pictureTexture)
        setOverlayPictures(1, 1, {255, 255, 255, 255});
    if (overlay.empty() || !m_overlayTexture)
        return;
    glViewport(0, 0, viewportSize.x, viewportSize.y);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    m_overlayShader->bind();
    const float screen[4] = {2.0f / float(viewportSize.x), 2.0f / float(viewportSize.y), 0.0f, 0.0f};
    glUniform4fv(m_overlayShader->location("uOverlayScreen"), 1, screen);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_overlayTexture);
    m_overlayShader->set("uOverlayImage", 0);
    glActiveTexture(GL_TEXTURE0 + 1);
    glBindTexture(GL_TEXTURE_2D, m_pictureTexture);
    m_overlayShader->set("uOverlayPictures", 1);
    glActiveTexture(GL_TEXTURE0);
    glBindVertexArray(m_overlayVao);
    glBindBuffer(GL_ARRAY_BUFFER, m_overlayVbo);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(overlay.size() * sizeof(OverlayVertex)), overlay.data(), GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, GLsizei(overlay.size()));
    ++m_stats.drawCalls;
    glBindVertexArray(0);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
}

namespace {
GLuint makeTexture(GLenum internalFormat, GLenum format, GLenum type, int w, int h, GLenum filter)
{
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, GLint(internalFormat), w, h, 0, format, type, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GLint(filter));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GLint(filter));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return t;
}
} // namespace

// The off-screen images the frame is drawn through (resized with the window).
void GLRenderer::createTargets(glm::ivec2 size)
{
    releaseTargets();
    m_targetSize = size;
    const int w = size.x, h = size.y;
    m_sceneColor = makeTexture(GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, w, h, GL_LINEAR);
    // Normal + distance: 32-bit floats (in half floats the distance moves in 1-2 mm steps at
    // arm's length, which ambient occlusion drew as contour rings across a close-up face).
    m_sceneSurface = makeTexture(GL_RGBA32F, GL_RGBA, GL_FLOAT, w, h, GL_NEAREST);
    m_softDepth = makeTexture(GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, w, h, GL_NEAREST);
    glGenFramebuffers(1, &m_softFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, m_softFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_softDepth, 0);
    m_softColor = makeTexture(GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, w, h, GL_LINEAR);
    glGenFramebuffers(1, &m_softColorFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, m_softColorFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_softColor, 0);
    const bool softColorOk = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, m_softFbo);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE || !softColorOk) {
        glDeleteFramebuffers(1, &m_softFbo);
        m_softFbo = 0; // no soft fire edges or shimmer then
    }
    m_sceneAmbient = makeTexture(GL_R11F_G11F_B10F, GL_RGB, GL_HALF_FLOAT, w, h, GL_NEAREST);
    m_sceneMotion = makeTexture(GL_RG16F, GL_RG, GL_HALF_FLOAT, w, h, GL_NEAREST);
    m_sceneDepth = makeTexture(GL_DEPTH_COMPONENT32F, GL_DEPTH_COMPONENT, GL_FLOAT, w, h, GL_NEAREST);
    glGenFramebuffers(1, &m_sceneFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, m_sceneFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_sceneColor, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0 + 1, GL_TEXTURE_2D, m_sceneSurface, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0 + 2, GL_TEXTURE_2D, m_sceneAmbient, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0 + 3, GL_TEXTURE_2D, m_sceneMotion, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, m_sceneDepth, 0);
    const GLenum bufs[4] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT0 + 1, GL_COLOR_ATTACHMENT0 + 2, GL_COLOR_ATTACHMENT0 + 3};
    glDrawBuffers(4, bufs);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        throw std::runtime_error("Scene framebuffer is incomplete");

    auto target = [](Target& t, GLenum internalFormat, GLenum format, GLenum type, int tw, int th) {
        t.width = tw;
        t.height = th;
        t.texture = makeTexture(internalFormat, format, type, tw, th, GL_LINEAR);
        glGenFramebuffers(1, &t.fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, t.fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t.texture, 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            throw std::runtime_error("Post-processing framebuffer is incomplete");
    };
    target(m_ao, GL_R8, GL_RED, GL_UNSIGNED_BYTE, w, h);
    target(m_aoBlur, GL_R8, GL_RED, GL_UNSIGNED_BYTE, w, h);
    target(m_hdr, GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, w, h);
    target(m_ldr, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, w, h);
    target(m_taaTargets[0], GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, w, h);
    target(m_taaTargets[1], GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, w, h);
    target(m_luminance, GL_R16F, GL_RED, GL_HALF_FLOAT, 32, 16);
    target(m_cameraFx[0], GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, w, h);
    target(m_cameraFx[1], GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, w, h);
    target(m_exposure, GL_RG32F, GL_RG, GL_FLOAT, 1, 1);
    for (Target& t : m_localLum)
        target(t, GL_RG16F, GL_RG, GL_HALF_FLOAT, std::max((w + 15) / 16, 1), std::max((h + 15) / 16, 1));
    resetExposure = true;
    m_bloomCount = 0;
    for (int i = 0; i < kBloomLevels; ++i) {
        const int bw = w >> (i + 1), bh = h >> (i + 1);
        if (bw < 4 || bh < 4)
            break;
        target(m_bloom[i], GL_R11F_G11F_B10F, GL_RGB, GL_HALF_FLOAT, bw, bh);
        ++m_bloomCount;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void GLRenderer::releaseTargets()
{
    if (m_sceneFbo) {
        glDeleteFramebuffers(1, &m_sceneFbo);
        const GLuint textures[7] = {m_sceneColor, m_sceneSurface, m_sceneAmbient, m_sceneDepth, m_sceneMotion, m_softDepth, m_softColor};
        glDeleteTextures(7, textures);
    }
    if (m_softFbo)
        glDeleteFramebuffers(1, &m_softFbo);
    if (m_softColorFbo)
        glDeleteFramebuffers(1, &m_softColorFbo);
    m_softFbo = m_softColorFbo = m_softColor = 0;
    m_sceneFbo = m_sceneColor = m_sceneSurface = m_sceneAmbient = m_sceneDepth = m_sceneMotion = m_softDepth = 0;
    auto drop = [](Target& t) {
        if (t.fbo) {
            glDeleteFramebuffers(1, &t.fbo);
            glDeleteTextures(1, &t.texture);
        }
        t = {};
    };
    drop(m_ao);
    drop(m_aoBlur);
    drop(m_hdr);
    drop(m_ldr);
    drop(m_taaTargets[0]);
    drop(m_taaTargets[1]);
    drop(m_luminance);
    drop(m_cameraFx[0]);
    drop(m_cameraFx[1]);
    drop(m_exposure);
    drop(m_localLum[0]);
    drop(m_localLum[1]);
    for (Target& b : m_bloom)
        drop(b);
    m_bloomCount = 0;
    m_targetSize = {0, 0};
}

void GLRenderer::drawFullscreen()
{
    glBindVertexArray(m_emptyVao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    ++m_stats.drawCalls;
}

namespace {
// A depth map the lit shaders compare against (sampler2DShadow), with the framebuffer that draws it.
void makeShadowTarget(GLuint& tex, GLuint& fbo, int size)
{
    if (tex) {
        glDeleteFramebuffers(1, &fbo);
        glDeleteTextures(1, &tex);
    }
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, size, size, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    const float white[] = {1.0f, 1.0f, 1.0f, 1.0f};
    glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, white);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);

    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, tex, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        throw std::runtime_error("Shadow map framebuffer is incomplete");
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}
} // namespace

void GLRenderer::createShadowMap()
{
    makeShadowTarget(m_shadowTexture, m_shadowFbo, shadowMapSize);
    if (!m_closeShadowTexture)
        makeShadowTarget(m_closeShadowTexture, m_closeShadowFbo, kCloseShadowSize);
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
                        const CameraView& unjittered, const Environment& env, glm::ivec2 viewportSize)
{
    m_stats = {};
    const DebugViewPause debugPause(*this);
    // Upscaling: everything up to tone mapping is drawn at the render size, then upscaled to the window.
    const glm::ivec2 displaySize = viewportSize;
    const float scale = std::clamp(renderScale, 0.5f, 1.0f);
    if (scale < 0.999f)
        viewportSize = glm::max(glm::ivec2(glm::vec2(displaySize) * scale + 0.5f), glm::ivec2(1));
    const bool upscale = viewportSize != displaySize;
    const CameraView camera = jitterCamera(unjittered, viewportSize); // temporal AA's sub-pixel shift
    m_stats.upscaler = upscale ? "TAA + upscale" : m_taa.active ? "TAA" : antiAliasing ? "FXAA" : "none";
    m_stats.renderWidth = viewportSize.x;
    m_stats.renderHeight = viewportSize.y;
    m_stats.outputWidth = displaySize.x;
    m_stats.outputHeight = displaySize.y;
    if (viewportSize.x <= 0 || viewportSize.y <= 0) {
        bonePalette.clear();
        occluders.clear();
        coarseMeshes.clear();
        coarseReplaced.clear();
        return; // minimised
    }
    stepClock(env.time);
    gatherDraws(meshes, instances);
    // The cascades Direct3D 12 would draw here: OpenGL keeps one big map plus the close cascade (fitted for its own size).
    const glm::mat4& unjProj = unjittered.projection;
    const float unjNear = unjProj[3][2] / (unjProj[2][2] - 1.0f);
    const glm::vec3 unjFwd = -glm::vec3(unjittered.view[0][2], unjittered.view[1][2], unjittered.view[2][2]);
    if (static const bool cascadeLog = std::getenv("REDLINE_CASCADE_LOG") != nullptr; cascadeLog)
        logCascadeCasters(fitCascades(unjittered.position, unjFwd, unjProj, unjNear, shadowDistance, uint32_t(shadowMapSize),
                                      env.sunDirection));
    // REDLINE_NO_CLOSE_SHADOWS=1: the big map only (before/after pictures, cost checks).
    static const bool noCloseShadows = std::getenv("REDLINE_NO_CLOSE_SHADOWS") != nullptr;
    const bool closeShadows = shadowsEnabled && !noCloseShadows;
    const CascadeFit closeFit = fitCascades(unjittered.position, unjFwd, unjProj, unjNear, shadowDistance,
                                            uint32_t(kCloseShadowSize), env.sunDirection);
    g_closeShadowViewProj = closeFit.lightViewProj[0];
    g_closeShadowInfo = closeShadows ? glm::vec4(1.0f, closeFit.splits[0], 1.0f / float(kCloseShadowSize), closeFit.texel[0] * 1.5f)
                                     : glm::vec4(0.0f);
    const Frustum closeFrustum(closeFit.lightViewProj[0]);

    if (m_allocatedShadowSize != shadowMapSize)
        createShadowMap();

    const glm::mat4 lightViewProj = computeLightViewProj(env);
    const Frustum lightFrustum(lightViewProj);

    // What to draw: per pass, the visible draws grouped into instanced batches,
    // all of the frame's per-instance records uploaded in one go.
    m_records.clear();
    m_batches.clear();
    if (shadowsEnabled) {
        m_picked.clear();
        for (uint32_t i = 0; i < uint32_t(m_draws.size()); ++i) {
            const DrawEntry& d = m_draws[i];
            // Horizon meshes are far beyond the shadows' reach; glass is see-through.
            if (!d.coarseOnly && (d.proxyEverywhere ? !d.hasProxy : !d.shadowProxy) && !isHorizonDraw(d.params) && !isGlassDraw(d.params) && !isFurShellDraw(d.params) && !isFadingIn(d) && shadowCasterAllowed(d.bounds) && lightFrustum.intersects(d.bounds, true))
                m_picked.push_back(i);
        }
        // Clusters: only the pieces inside the shadow map's box cast.
        ClusterPass shadowClusters;
        shadowClusters.view.frustum = lightFrustum;
        shadowClusters.view.ignoreNear = true;
        m_clusterPass = &shadowClusters;
        batchDraws(m_picked, camera.position, glm::vec3(0.0f), m_records, m_batches);
        m_clusterPass = nullptr;
    }
    const size_t closeBegin = m_batches.size();
    if (closeShadows) {
        // The close cascade's casters: the same kinds, inside its own (small) box.
        m_picked.clear();
        for (uint32_t i = 0; i < uint32_t(m_draws.size()); ++i) {
            const DrawEntry& d = m_draws[i];
            if (!d.coarseOnly && (d.proxyEverywhere ? !d.hasProxy : !d.shadowProxy) && !isHorizonDraw(d.params) && !isGlassDraw(d.params) && !isFurShellDraw(d.params) && !isFadingIn(d) && shadowCasterAllowed(d.bounds) && closeFrustum.intersects(d.bounds, true))
                m_picked.push_back(i);
        }
        ClusterPass closeClusters;
        closeClusters.view.frustum = closeFrustum;
        closeClusters.view.ignoreNear = true;
        m_clusterPass = &closeClusters;
        batchDraws(m_picked, camera.position, glm::vec3(0.0f), m_records, m_batches);
        m_clusterPass = nullptr;
    }
    const size_t sceneBegin = m_batches.size();
    for (size_t b = 0; b < sceneBegin; ++b)
        m_stats.shadowTriangles += batchTriangles(m_batches[b]);
    for (size_t b = closeBegin; b < sceneBegin; ++b)
        m_stats.cascadeTriangles[0] += batchTriangles(m_batches[b]);
    std::vector<std::pair<float, uint32_t>> glass;
    {
        const Frustum cameraFrustum(camera.projection * camera.view);
        const bool occlusion = prepareOcclusion(camera);
        m_picked.clear();
        for (uint32_t i = 0; i < uint32_t(m_draws.size()); ++i) {
            const DrawEntry& d = m_draws[i];
            if (d.coarseOnly || d.shadowProxy)
                continue;
            if (!cameraFrustum.intersects(d.bounds)) {
                ++m_stats.meshesCulled;
                continue;
            }
            if (occlusion && hiddenByOccluders(d))
                continue;
            ++m_stats.meshesDrawn;
            m_stats.triangles += d.mesh->triangleCount();
            if (isGlassDraw(d.params)) {
                const glm::vec3 c = (d.bounds.min + d.bounds.max) * 0.5f - camera.position;
                glass.push_back({isShimmerDraw(d.params) ? 3.0e38f : glm::dot(c, c), i}); // (shimmer first: isShimmerDraw)
                continue;
            }
            m_picked.push_back(i);
        }
        if (!screenshotPath.empty() && std::getenv("REDLINE_TRI_REPORT"))
            logHeaviestDraws(m_picked, camera.position);
        // Clusters: skip the pieces off screen, facing away or behind the occluders.
        ClusterPass mainClusters;
        mainClusters.view.frustum = cameraFrustum;
        mainClusters.view.cones = !wireframe;
        mainClusters.view.camera = camera.position;
        mainClusters.view.occlusion = occlusion ? &m_occlusion : nullptr;
        mainClusters.main = true;
        m_clusterPass = &mainClusters;
        batchDraws(m_picked, camera.position, glm::vec3(0.0f), m_records, m_batches);
        m_clusterPass = nullptr;
    }
    const size_t glassBegin = m_batches.size();
    // See-through glass: farthest first, one at a time (blending needs the order).
    std::sort(glass.begin(), glass.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    for (const auto& g : glass) {
        m_batches.push_back({m_draws[g.second].mesh, uint32_t(m_records.size()), 1});
        m_records.push_back(instanceRecord(m_draws[g.second], glm::vec3(0.0f)));
        ++m_stats.drawCalls;
    }
    // Scene probe faces (reflections): each face's draws, batched like the main pass.
    const size_t probeBegin = m_batches.size();
    std::vector<int> probeFaces;
    planProbeFaces(camera.position, probeFaces);
    // Debugging (env REDLINE_PROBE_DUMP=1, on screenshot frames): draw every face and save them next to the screenshot.
    const bool dumpProbe = !screenshotPath.empty() && std::getenv("REDLINE_PROBE_DUMP") && !probeFaces.empty();
    if (dumpProbe)
        probeFaces = {0, 1, 2, 3, 4, 5};
    if (wireframe)
        probeFaces.clear();
    std::vector<size_t> probeEnds;
    for (int f : probeFaces) {
        m_picked.clear();
        pickProbeDraws(f, camera.position, m_picked);
        // Clusters: only the pieces of a mesh inside this face's 90-degree view (as Direct3D 12).
        static const bool probeClusterCulling = std::getenv("REDLINE_NO_PROBE_CLUSTERS") == nullptr;
        ClusterPass probeClusters;
        probeClusters.view.frustum = Frustum(probeProjection() * glm::translate(probeView(f), -camera.position));
        probeClusters.probe = true;
        m_clusterPass = probeClusterCulling ? &probeClusters : nullptr;
        batchDraws(m_picked, camera.position, glm::vec3(0.0f), m_records, m_batches);
        m_clusterPass = nullptr;
        probeEnds.push_back(m_batches.size());
    }
    if (!m_instanceVbo)
        glGenBuffers(1, &m_instanceVbo);
    glBindBuffer(GL_ARRAY_BUFFER, m_instanceVbo);
    const size_t recordBytes = std::max<size_t>(m_records.size(), 1) * sizeof(InstanceRecord);
    if (recordBytes > m_instanceCapacity)
        m_instanceCapacity = std::max<size_t>(recordBytes * 3 / 2, 512 * 1024);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(m_instanceCapacity), nullptr, GL_STREAM_DRAW); // a fresh buffer each frame
    if (!m_records.empty())
        glBufferSubData(GL_ARRAY_BUFFER, 0, GLsizeiptr(m_records.size() * sizeof(InstanceRecord)), m_records.data());
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    // The bone palette (GPU skinning), as a buffer texture on unit 8.
    if (!m_boneBuffer) {
        glGenBuffers(1, &m_boneBuffer);
        glGenTextures(1, &m_boneTexture);
    }
    glBindBuffer(GL_TEXTURE_BUFFER, m_boneBuffer);
    const size_t paletteBytes = std::max<size_t>(bonePalette.size(), 4) * sizeof(glm::vec4);
    if (paletteBytes > m_boneCapacity)
        m_boneCapacity = std::max<size_t>(paletteBytes * 3 / 2, 256 * 1024);
    glBufferData(GL_TEXTURE_BUFFER, GLsizeiptr(m_boneCapacity), nullptr, GL_STREAM_DRAW);
    if (!bonePalette.empty())
        glBufferSubData(GL_TEXTURE_BUFFER, 0, GLsizeiptr(bonePalette.size() * sizeof(glm::vec4)), bonePalette.data());
    glBindBuffer(GL_TEXTURE_BUFFER, 0);
    bonePalette.clear();
    glActiveTexture(GL_TEXTURE0 + 8);
    glBindTexture(GL_TEXTURE_BUFFER, m_boneTexture);
    glTexBuffer(GL_TEXTURE_BUFFER, GL_RGBA32F, m_boneBuffer);
    glActiveTexture(GL_TEXTURE0);
    // Draws batches [begin, end) with `shader` (bound); the skinned ones come last.
    auto drawBatches = [&](size_t begin, size_t end, const Shader& shader) {
        bool skinning = false;
        shader.set("uBones", 8);
        shader.set("uSkinned", 0);
        for (size_t b = begin; b < end; ++b) {
            if (m_batches[b].skinned != skinning) {
                skinning = m_batches[b].skinned;
                shader.set("uSkinned", skinning ? 1 : 0);
            }
            const DrawBatch& batch = m_batches[b];
            static_cast<const GLMesh*>(batch.mesh->gpu())
                ->draw(m_instanceVbo, batch.first, batch.count, batch.rangeCount ? &m_ranges[batch.firstRange] : nullptr,
                       batch.rangeCount);
        }
        if (skinning)
            shader.set("uSkinned", 0);
    };

    // 0) Cloud shadows (clouds C2): every sunlit shader below reads them.
    drawCloudShadow(env, camera);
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
        m_depthShader->set("uTime", env.time);
        m_depthShader->set("uWind", glm::vec4(env.wind, std::clamp(env.rain, 0.0f, 1.0f), float(grassLayer)));
        glActiveTexture(GL_TEXTURE0 + 3);
        glBindTexture(GL_TEXTURE_2D_ARRAY, m_surfaceTextures[2]);
        m_depthShader->set("uArmMaps", 3);
        m_depthShader->set("uTexturesLoaded", m_surfaceTextures[2] ? 1 : 0);
        if (!m_layerParams.empty())
            glUniform4fv(m_depthShader->location("uLayers"), GLsizei(m_layerParams.size()), &m_layerParams[0].x);
        glActiveTexture(GL_TEXTURE0);
        drawBatches(0, closeBegin, *m_depthShader);
        if (closeShadows) {
            // 1b) The close cascade: the same casters near the camera, into its own sharp map.
            glBindFramebuffer(GL_FRAMEBUFFER, m_closeShadowFbo);
            glViewport(0, 0, kCloseShadowSize, kCloseShadowSize);
            glClear(GL_DEPTH_BUFFER_BIT);
            m_depthShader->set("uLightViewProj", closeFit.lightViewProj[0]);
            drawBatches(closeBegin, sceneBegin, *m_depthShader);
        }
        glDisable(GL_DEPTH_CLAMP);
        glDisable(GL_POLYGON_OFFSET_FILL);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
    glActiveTexture(GL_TEXTURE0 + kCloseShadowUnit);
    glBindTexture(GL_TEXTURE_2D, m_closeShadowTexture);
    glActiveTexture(GL_TEXTURE0);

    // The lit shader's uniforms (main pass, or a probe face with its own view-projection).
    bool lightGridBuilt = false;
    auto setupLit = [&](const Shader& sh, const glm::mat4& vp) {
        sh.bind();
        applyEnvironment(sh, env);
        sh.set("uViewProj", vp);
        sh.set("uDebugView", 0); // probe faces keep real colours; the main pass sets it below
        sh.set("uViewProjNoJitter", m_taa.viewProj);
        sh.set("uPrevViewProj", m_taa.havePrev ? m_taa.prevViewProj : m_taa.viewProj);
        sh.set("uLightViewProj", lightViewProj);
        sh.set("uCameraPos", camera.position);
        sh.set("uSpriteCamera", camera.position);
        sh.set("uAmbientIntensity", env.ambientIntensity);
        sh.set("uFogDensity", env.fogDensity);
        sh.set("uFogFalloff", env.fogHeightFalloff);
        sh.set("uFogEnd", env.fogEnd);
        sh.set("uShadowsEnabled", shadowsEnabled ? 1 : 0);
        sh.set("uShadowTexel", 1.0f / float(shadowMapSize));
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, m_shadowTexture);
        sh.set("uShadowMap", 0);
        sh.set("uWetness", env.wetness);
        sh.set("uWind", glm::vec4(env.wind, std::clamp(env.rain, 0.0f, 1.0f), float(grassLayer)));
        // The lake and sea's waves (water milestone 1), shared with the game's physics.
        glUniform4fv(sh.location("uWaves"), 16, &env.water.waves[0].x);
        sh.set("uWaveInfo", env.water.info);
        glUniform4fv(sh.location("uWaveGrid"), 25, &env.water.grid[0].x);
        sh.set("uWaveGridInfo", env.water.gridInfo);
        sh.set("uWaveLook", env.water.look);
        glUniform4fv(sh.location("uWakes"), 120, &env.water.wakes[0].x);
        sh.set("uWakeInfo", env.water.wakeInfo);
        sh.set("uGrime", glm::vec4(grimeLayer >= 0 && grime > 0.0f ? float(grimeLayer) : -1.0f, grime, 0.0f, 0.0f));
        sh.set("uNightLights", env.nightLights);
        sh.set("uTime", env.time);
        const char* texNames[3] = {"uAlbedoMaps", "uNormalMaps", "uArmMaps"};
        for (int i = 0; i < 3; ++i) {
            glActiveTexture(GL_TEXTURE0 + 1 + GLenum(i));
            glBindTexture(GL_TEXTURE_2D_ARRAY, m_surfaceTextures[i]);
            sh.set(texNames[i], 1 + i);
        }
        glActiveTexture(GL_TEXTURE0);
        sh.set("uTexturesLoaded", m_surfaceTextures[0] ? 1 : 0);
        if (!m_layerParams.empty())
            glUniform4fv(sh.location("uLayers"), GLsizei(m_layerParams.size()), &m_layerParams[0].x);
        {
            const size_t n = std::min(indoorVolumes.size(), kMaxIndoorVolumes);
            std::vector<glm::vec4> mins(n), maxs(n), lights(n);
            for (size_t v = 0; v < n; ++v) {
                mins[v] = glm::vec4(indoorVolumes[v].box.min, 0.0f);
                maxs[v] = glm::vec4(indoorVolumes[v].box.max, 0.0f);
                lights[v] = glm::vec4(indoorVolumes[v].light, 0.0f);
            }
            sh.set("uIndoorCount", int(n));
            const size_t no = std::min(groundOccluders.size(), kMaxGroundOccluders);
            std::vector<glm::vec4> oa(no), ob(no);
            for (size_t o = 0; o < no; ++o) {
                oa[o] = glm::vec4(groundOccluders[o].center, groundOccluders[o].yaw);
                ob[o] = glm::vec4(groundOccluders[o].halfSize, groundOccluders[o].strength, 0.0f);
            }
            {
                // Clustered lights: a buffer texture of uvec4 rows on unit 9, built
                // once a frame for the main camera. A probe face sees none (the
                // grid's cells are the main camera's screen tiles).
                if (!lightGridBuilt) {
                    lightGridBuilt = true;
                    buildLightGrid(localLights, unjittered, viewportSize, glm::vec3(0.0f), m_lightGrid);
                    if (!m_lightGridBuffer) {
                        glGenBuffers(1, &m_lightGridBuffer);
                        glGenTextures(1, &m_lightGridTexture);
                    }
                    glBindBuffer(GL_TEXTURE_BUFFER, m_lightGridBuffer);
                    const size_t gridBytes = std::max<size_t>(m_lightGrid.rows.size(), 4) * sizeof(glm::uvec4);
                    if (gridBytes > m_lightGridCapacity)
                        m_lightGridCapacity = std::max<size_t>(gridBytes * 3 / 2, 256 * 1024);
                    glBufferData(GL_TEXTURE_BUFFER, GLsizeiptr(m_lightGridCapacity), nullptr, GL_STREAM_DRAW);
                    if (!m_lightGrid.rows.empty())
                        glBufferSubData(GL_TEXTURE_BUFFER, 0, GLsizeiptr(m_lightGrid.rows.size() * sizeof(glm::uvec4)),
                                        m_lightGrid.rows.data());
                    glBindBuffer(GL_TEXTURE_BUFFER, 0);
                }
                const bool probeFace = &sh == m_probeShader.get();
                glActiveTexture(GL_TEXTURE0 + 9);
                glBindTexture(GL_TEXTURE_BUFFER, m_lightGridTexture);
                glTexBuffer(GL_TEXTURE_BUFFER, GL_RGBA32UI, m_lightGridBuffer);
                glActiveTexture(GL_TEXTURE0);
                sh.set("uLightGrid", 9);
                sh.set("uLightGridInfo", glm::vec4(float(m_lightGrid.headerRow), float(m_lightGrid.indexRow),
                                                   LightGrid::sliceScale(),
                                                   m_lightGrid.lights > 0 && !probeFace ? 1.0f : 0.0f));
                sh.set("uViewForward", -glm::vec3(glm::transpose(unjittered.view)[2]));
                sh.set("uScreenSize", glm::vec2(viewportSize));
            }
            {
                glm::vec4 bz[kMaxBlackouts], bl[kMaxBlackouts / 4];
                packBlackouts(bz, &bl[0].x);
                glUniform4fv(sh.location("uBlackout"), GLsizei(kMaxBlackouts), &bz[0].x);
                glUniform4fv(sh.location("uBlackoutLevel"), GLsizei(kMaxBlackouts / 4), &bl[0].x);
            }
            sh.set("uOccluderCount", int(no));
            if (no > 0) {
                glUniform4fv(sh.location("uOccluderA"), GLsizei(no), &oa[0].x);
                glUniform4fv(sh.location("uOccluderB"), GLsizei(no), &ob[0].x);
            }
            if (n > 0) {
                glUniform4fv(sh.location("uIndoorMin"), GLsizei(n), &mins[0].x);
                glUniform4fv(sh.location("uIndoorMax"), GLsizei(n), &maxs[0].x);
                glUniform4fv(sh.location("uIndoorLight"), GLsizei(n), &lights[0].x);
            }
        }

        glActiveTexture(GL_TEXTURE0 + 10);
        glBindTexture(GL_TEXTURE_2D_ARRAY, &sh == m_probeShader.get() ? 0 : m_probeTexture); // not while drawing into it
        glActiveTexture(GL_TEXTURE0);
        sh.set("uProbe", 10);
        sh.set("uSoftDepth", 11); // see-through fire: a copy of the scene's distances (bound before the glass)
        sh.set("uSoftColor", 12); // ...and of its colour (heat shimmer)
        sh.set("uProbeOn", m_probe.valid ? 1 : 0);
        sh.set("uReflect", std::clamp(reflectionStrength, 0.0f, 2.0f));
        glActiveTexture(GL_TEXTURE0);
    };

    // 1b) Scene probe faces (reflections): sky, then the scene, from the camera's position.
    if (!probeFaces.empty()) {
        glBindFramebuffer(GL_FRAMEBUFFER, m_probeFbo);
        glViewport(0, 0, kProbeSize, kProbeSize);
        glDisable(GL_MULTISAMPLE);
        for (size_t k = 0; k < probeFaces.size(); ++k) {
            const int f = probeFaces[k];
            glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, m_probeTexture, 0, f);
            glClear(GL_DEPTH_BUFFER_BIT);
            const glm::mat4 faceViewProj = probeProjection() * glm::translate(probeView(f), -camera.position);
            glDisable(GL_DEPTH_TEST);
            glDepthMask(GL_FALSE);
            m_skyShader->bind();
            applyEnvironment(*m_skyShader, env);
            m_skyShader->set("uInvViewProj", glm::inverse(faceViewProj));
            m_skyShader->set("uCameraPos", camera.position);
            m_skyShader->set("uTime", env.time);
            m_skyShader->set("uFogDensity", env.fogDensity);
            m_skyShader->set("uFogFalloff", env.fogHeightFalloff);
            m_skyShader->set("uCloudPass", glm::vec4(0.0f)); // reflections keep the sky's own clouds
            glBindVertexArray(m_emptyVao);
            glDrawArrays(GL_TRIANGLES, 0, 3);
            glEnable(GL_DEPTH_TEST);
            glDepthMask(GL_TRUE);
            glDepthFunc(GL_LESS);
            glEnable(GL_CULL_FACE);
            glCullFace(GL_BACK);
            setupLit(*m_probeShader, faceViewProj);
            drawBatches(k == 0 ? probeBegin : probeEnds[k - 1], probeEnds[k], *m_probeShader);
            if (dumpProbe) {
                std::vector<float> px(size_t(kProbeSize) * kProbeSize * 4);
                glReadPixels(0, 0, kProbeSize, kProbeSize, GL_RGBA, GL_FLOAT, px.data());
                if (std::FILE* out = std::fopen((screenshotPath + ".probe" + std::to_string(f) + ".ppm").c_str(), "wb")) {
                    std::fprintf(out, "P6 %d %d 255\n", kProbeSize, kProbeSize);
                    for (int y = kProbeSize - 1; y >= 0; --y) // top row first
                        for (int x = 0; x < kProbeSize; ++x)
                            for (int c = 0; c < 3; ++c) {
                                const float v = px[(size_t(y) * kProbeSize + x) * 4 + c] * env.exposure;
                                std::fputc(int(std::clamp(std::pow(v / (1.0f + v), 1.0f / 2.2f), 0.0f, 1.0f) * 255.0f), out);
                            }
                    std::fclose(out);
                }
            }
        }
        glBindTexture(GL_TEXTURE_2D_ARRAY, m_probeTexture);
        glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
        glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    // 2) Main pass, into the off-screen HDR images.
    if (m_targetSize != viewportSize)
        createTargets(viewportSize);
    glBindFramebuffer(GL_FRAMEBUFFER, m_sceneFbo);
    glViewport(0, 0, viewportSize.x, viewportSize.y);
    glDisable(GL_MULTISAMPLE);
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_DEPTH_BUFFER_BIT | GL_COLOR_BUFFER_BIT);

    const glm::mat4 viewProj = camera.projection * camera.view;

    // Sky first, with depth writes off, so the scene draws over it.
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    m_skyShader->bind();
    applyEnvironment(*m_skyShader, env);
    m_skyShader->set("uInvViewProj", glm::inverse(viewProj));
    m_skyShader->set("uCameraPos", camera.position);
    m_skyShader->set("uTime", env.time);
    m_skyShader->set("uFogDensity", env.fogDensity);
    m_skyShader->set("uFogFalloff", env.fogHeightFalloff);
    m_skyShader->set("uCloudPass", glm::vec4(volumetricClouds ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f));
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

    setupLit(*m_litShader, viewProj);
    m_litShader->set("uDebugView", debugView);
    drawBatches(sceneBegin, glassBegin, *m_litShader);
    // See-through glass last, farthest first, blended over the scene.
    if (glassBegin < probeBegin) { // (the probe faces' solid draws come after it)
        glEnable(GL_BLEND);
        // Colour over, and the colour target's alpha (1 from every solid surface) multiplied down to what still
        // shows through: the resolve's contact shadow and bounce light read the solid surface behind, and must
        // not mark its edges on top of smoke or fire in front of it (window frames drawn as dark lines through a blast).
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        // Colour and ambient: the surface target keeps what's behind the glass; its sky light is dimmed with its
        // colour (the lit shader writes a pane's ambient as black at the pane's alpha).
        const GLenum colourOnly[4] = {GL_COLOR_ATTACHMENT0, GL_NONE, GL_COLOR_ATTACHMENT0 + 2, GL_NONE};
        glDrawBuffers(4, colourOnly);
        // Fire from baked flipbooks fades out where it meets the car or the road
        // (soft particles): it reads the solid scene's distances, copied here
        // because the surface target is still bound to the framebuffer.
        if (m_softFbo) {
            glBindFramebuffer(GL_READ_FRAMEBUFFER, m_sceneFbo);
            glReadBuffer(GL_COLOR_ATTACHMENT0 + 1);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_softFbo);
            glBlitFramebuffer(0, 0, m_targetSize.x, m_targetSize.y, 0, 0, m_targetSize.x, m_targetSize.y, GL_COLOR_BUFFER_BIT, GL_NEAREST);
            glReadBuffer(GL_COLOR_ATTACHMENT0); // and the colour, which the heat shimmer over a fire bends
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_softColorFbo);
            glBlitFramebuffer(0, 0, m_targetSize.x, m_targetSize.y, 0, 0, m_targetSize.x, m_targetSize.y, GL_COLOR_BUFFER_BIT, GL_NEAREST);
            glBindFramebuffer(GL_FRAMEBUFFER, m_sceneFbo);
            glReadBuffer(GL_COLOR_ATTACHMENT0);
            glDrawBuffers(4, colourOnly);
            glActiveTexture(GL_TEXTURE0 + 11);
            glBindTexture(GL_TEXTURE_2D, m_softDepth);
            glActiveTexture(GL_TEXTURE0 + 12);
            glBindTexture(GL_TEXTURE_2D, m_softColor);
            glActiveTexture(GL_TEXTURE0);
        }
        drawBatches(glassBegin, probeBegin, *m_litShader);
        const GLenum all[4] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT0 + 1, GL_COLOR_ATTACHMENT0 + 2, GL_COLOR_ATTACHMENT0 + 3};
        glDrawBuffers(4, all);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
    }

    if (wireframe)
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);

    // 3) Ambient occlusion, then take the occluded sky light back out.
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    auto bindTexture = [](int unit, GLuint texture) {
        glActiveTexture(GL_TEXTURE0 + GLenum(unit));
        glBindTexture(GL_TEXTURE_2D, texture);
    };
    const glm::vec2 texel(1.0f / float(viewportSize.x), 1.0f / float(viewportSize.y));
    if (ambientOcclusion) {
        glBindFramebuffer(GL_FRAMEBUFFER, m_ao.fbo);
        m_ssaoShader->bind();
        bindTexture(0, m_sceneSurface);
        m_ssaoShader->set("uSurface", 0);
        m_ssaoShader->set("uViewProj", viewProj);
        m_ssaoShader->set("uInvViewProj", glm::inverse(viewProj));
        m_ssaoShader->set("uCameraPos", camera.position);
        m_ssaoShader->set("uTime", env.time);
        drawFullscreen();
        glBindFramebuffer(GL_FRAMEBUFFER, m_aoBlur.fbo);
        m_ssaoBlurShader->bind();
        bindTexture(0, m_ao.texture);
        bindTexture(1, m_sceneSurface);
        m_ssaoBlurShader->set("uAo", 0);
        m_ssaoBlurShader->set("uSurface", 1);
        m_ssaoBlurShader->set("uTexel", texel);
        drawFullscreen();
    }
    // 3a) Volumetric clouds (half size), for the resolve to lay over the scene.
    drawClouds(env, camera, viewProj, viewportSize);
    // 3a') Smoke volumes (half size), laid over the scene and clouds by the resolve.
    drawSmoke(env, camera, viewProj, viewportSize);
    glBindFramebuffer(GL_FRAMEBUFFER, m_hdr.fbo);
    m_resolveShader->bind();
    bindTexture(0, m_sceneColor);
    bindTexture(1, m_sceneAmbient);
    bindTexture(2, m_aoBlur.texture);
    m_resolveShader->set("uScene", 0);
    m_resolveShader->set("uAmbient", 1);
    m_resolveShader->set("uAo", 2);
    static const bool showAo = std::getenv("REDLINE_SHOW_AO") != nullptr; // debugging: draw only the occlusion
    m_resolveShader->set("uAoEnabled", ambientOcclusion ? (showAo ? 2 : 1) : 0);
    // Volumetric light: the haze, the sun's shadow map and the light grid.
    applyEnvironment(*m_resolveShader, env);
    bindTexture(3, m_sceneSurface);
    m_resolveShader->set("uSurface", 3);
    {
        const size_t n = std::min(indoorVolumes.size(), kMaxIndoorVolumes);
        std::vector<glm::vec4> mins(n), maxs(n);
        for (size_t v = 0; v < n; ++v) {
            mins[v] = glm::vec4(indoorVolumes[v].box.min, 0.0f);
            maxs[v] = glm::vec4(indoorVolumes[v].box.max, 0.0f);
        }
        m_resolveShader->set("uResolveIndoorCount", int(n));
        if (n > 0) {
            glUniform4fv(m_resolveShader->location("uResolveIndoorMin"), GLsizei(n), &mins[0].x);
            glUniform4fv(m_resolveShader->location("uResolveIndoorMax"), GLsizei(n), &maxs[0].x);
        }
    }
    glActiveTexture(GL_TEXTURE0 + 4);
    glBindTexture(GL_TEXTURE_2D, m_shadowTexture);
    m_resolveShader->set("uShadowMap", 4);
    m_resolveShader->set("uShadowsEnabled", shadowsEnabled ? 1 : 0);
    m_resolveShader->set("uLightViewProj", lightViewProj);
    m_resolveShader->set("uInvViewProj", glm::inverse(viewProj));
    m_resolveShader->set("uViewProj", viewProj);
    m_resolveShader->set("uAmbientIntensity", env.ambientIntensity);
    m_resolveShader->set("uBounce", std::max(bounceLight, 0.0f));
    m_resolveShader->set("uCameraPos", camera.position);
    m_resolveShader->set("uFogDensity", env.fogDensity);
    m_resolveShader->set("uFogFalloff", env.fogHeightFalloff);
    m_resolveShader->set("uTime", env.time);
    m_resolveShader->set("uVolume", glm::vec4(std::max(volumetricSun, 0.0f), std::max(volumetricLamps * env.lampHaloStrength, 0.0f),
                                              volumetricReach, volumetricForward));
    m_resolveShader->set("uLightGrid", 9);
    m_resolveShader->set("uLightGridInfo", glm::vec4(float(m_lightGrid.headerRow), float(m_lightGrid.indexRow),
                                                     LightGrid::sliceScale(), m_lightGrid.lights > 0 ? 1.0f : 0.0f));
    m_resolveShader->set("uViewForward", -glm::vec3(glm::transpose(unjittered.view)[2]));
    m_resolveShader->set("uScreenSize", glm::vec2(viewportSize));
    m_resolveShader->set("uCloudPass", glm::vec4(m_cloudsDrawn ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f));
    m_resolveShader->set("uHaloReach", std::clamp(env.lampHaloReach, 0.05f, 1.0f));
    if (m_cloudsDrawn) {
        glActiveTexture(GL_TEXTURE0 + 10);
        glBindTexture(GL_TEXTURE_2D, m_cloudTargets[m_cloudCurrent].light);
        glActiveTexture(GL_TEXTURE0 + 11);
        glBindTexture(GL_TEXTURE_2D, m_cloudTargets[m_cloudCurrent].depth);
        glActiveTexture(GL_TEXTURE0);
    }
    m_resolveShader->set("uCloudLight", 10);
    m_resolveShader->set("uCloudDepth", 11);
    m_resolveShader->set("uSmokePass", m_smokeDrawn ? 1.0f : 0.0f);
    if (m_smokeDrawn) {
        glActiveTexture(GL_TEXTURE0 + 5);
        glBindTexture(GL_TEXTURE_2D, m_smokeTarget.light);
        glActiveTexture(GL_TEXTURE0 + 6);
        glBindTexture(GL_TEXTURE_2D, m_smokeTarget.depth);
        glActiveTexture(GL_TEXTURE0);
    }
    m_resolveShader->set("uSmokeLight", 5);
    m_resolveShader->set("uSmokeDepth", 6);
    drawFullscreen();

    // 3b) Temporal AA: blend with last frame's result, moved to where it is now.
    const Target* scene = &m_hdr;
    if (m_taa.active) {
        const Target& out = m_taaTargets[m_taa.history ^ 1];
        glBindFramebuffer(GL_FRAMEBUFFER, out.fbo);
        m_taaShader->bind();
        bindTexture(0, m_hdr.texture);
        bindTexture(1, m_taaTargets[m_taa.history].texture);
        bindTexture(2, m_sceneSurface);
        m_taaShader->set("uCurrent", 0);
        m_taaShader->set("uHistory", 1);
        m_taaShader->set("uSurface", 2);
        m_taaShader->set("uInvViewProj", glm::inverse(viewProj));
        m_taaShader->set("uPrevViewProj", m_taa.prevViewProj);
        m_taaShader->set("uCameraPos", camera.position);
        m_taaShader->set("uTexel", texel);
        m_taaShader->set("uHistoryValid", m_taa.historyValid ? 1.0f : 0.0f);
        drawFullscreen();
        scene = &out;
    }

    // 3c) The camera: depth of field, then motion blur.
    if (depthOfField.enabled && depthOfField.aperture > 0.0f) {
        const Target& out = m_cameraFx[0];
        glBindFramebuffer(GL_FRAMEBUFFER, out.fbo);
        m_dofShader->bind();
        bindTexture(0, scene->texture);
        bindTexture(1, m_sceneSurface);
        m_dofShader->set("uScene", 0);
        m_dofShader->set("uSurface", 1);
        m_dofShader->set("uFocus", glm::vec4(std::max(depthOfField.focusDistance, 0.1f), depthOfField.aperture,
                                             depthOfField.nearScale, 1.0f));
        m_dofShader->set("uTexel", texel);
        drawFullscreen();
        scene = &out;
    }
    if (motionBlur && motionBlurStrength > 0.0f && m_taa.motionValid) {
        const Target& out = m_cameraFx[scene == &m_cameraFx[0] ? 1 : 0];
        glBindFramebuffer(GL_FRAMEBUFFER, out.fbo);
        m_motionBlurShader->bind();
        bindTexture(0, scene->texture);
        bindTexture(1, m_sceneSurface);
        bindTexture(2, m_sceneMotion);
        m_motionBlurShader->set("uScene", 0);
        m_motionBlurShader->set("uSurface", 1);
        m_motionBlurShader->set("uMotion", 2);
        m_motionBlurShader->set("uInvViewProj", glm::inverse(viewProj));
        m_motionBlurShader->set("uViewProjNoJitter", m_taa.viewProj);
        m_motionBlurShader->set("uPrevViewProj", m_taa.prevViewProj);
        m_motionBlurShader->set("uCameraPos", camera.position);
        m_motionBlurShader->set("uTexel", texel);
        const float perFrame = m_frameDt > 0.0f ? (1.0f / 60.0f) / m_frameDt : 1.0f;
        m_motionBlurShader->set("uParams", glm::vec2(motionBlurStrength * std::min(perFrame, 2.0f),
                                                      48.0f * float(viewportSize.y) / 1080.0f));
        m_motionBlurShader->set("uTime", env.time);
        drawFullscreen();
        scene = &out;
    }

    // 4) Bloom: shrink step by step, then grow back adding each level.
    const bool bloom = bloomEnabled && m_bloomCount > 0;
    if (bloom) {
        m_bloomDownShader->bind();
        m_bloomDownShader->set("uSource", 0);
        for (int i = 0; i < m_bloomCount; ++i) {
            const Target& src = i == 0 ? *scene : m_bloom[i - 1];
            glBindFramebuffer(GL_FRAMEBUFFER, m_bloom[i].fbo);
            glViewport(0, 0, m_bloom[i].width, m_bloom[i].height);
            bindTexture(0, src.texture);
            m_bloomDownShader->set("uTexel", glm::vec2(1.0f / float(src.width), 1.0f / float(src.height)));
            m_bloomDownShader->set("uFirst", i == 0 ? 1 : 0);
            drawFullscreen();
        }
        m_bloomUpShader->bind();
        m_bloomUpShader->set("uSource", 0);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        for (int i = m_bloomCount - 2; i >= 0; --i) {
            const Target& src = m_bloom[i + 1];
            glBindFramebuffer(GL_FRAMEBUFFER, m_bloom[i].fbo);
            glViewport(0, 0, m_bloom[i].width, m_bloom[i].height);
            bindTexture(0, src.texture);
            m_bloomUpShader->set("uTexel", glm::vec2(1.0f / float(src.width), 1.0f / float(src.height)));
            drawFullscreen();
        }
        glDisable(GL_BLEND);
        glViewport(0, 0, viewportSize.x, viewportSize.y);
    }

    // Auto exposure: measure the scene, then ease last frame's exposure toward what it asks for.
    if (autoExposure) {
        const float dt = env.time - m_exposureClock;
        m_exposureClock = env.time;
        float k = (dt > 0.0f && dt < 0.5f) ? 1.0f - std::exp(-dt / std::max(exposureAdaptSeconds, 0.01f)) : 0.0f;
        if (resetExposure)
            k = 1.0f;
        resetExposure = false;
        glBindFramebuffer(GL_FRAMEBUFFER, m_luminance.fbo);
        glViewport(0, 0, m_luminance.width, m_luminance.height);
        m_luminanceShader->bind();
        bindTexture(0, scene->texture);
        m_luminanceShader->set("uScene", 0);
        drawFullscreen();
        glBindFramebuffer(GL_FRAMEBUFFER, m_exposure.fbo);
        glViewport(0, 0, 1, 1);
        m_exposureShader->bind();
        bindTexture(0, m_luminance.texture);
        m_exposureShader->set("uLuminance", 0);
        m_exposureShader->set("uParams", glm::vec4(env.exposureKey * display.brightness, autoExposureStrength,
                                                    autoExposureRange, env.exposure * display.brightness));
        glEnable(GL_BLEND);
        glBlendColor(k, k, k, k);
        glBlendFunc(GL_CONSTANT_COLOR, GL_ONE_MINUS_CONSTANT_COLOR);
        drawFullscreen();
        glDisable(GL_BLEND);
        glViewport(0, 0, viewportSize.x, viewportSize.y);
        static const bool logExposure = std::getenv("REDLINE_EXPOSURE_LOG") != nullptr; // tuning: print the measurement
        if (logExposure) {
            float px[2] = {0.0f, 0.0f};
            glReadPixels(0, 0, 1, 1, GL_RG, GL_FLOAT, px);
            log::info("Auto exposure: " + std::to_string(px[0]) + " (time of day's " + std::to_string(env.exposure) +
                      "), scene average 2^" + std::to_string(px[1]) + " = " + std::to_string(std::exp2(px[1])));
        }
    } else {
        resetExposure = true;
    }

    // Local exposure: the scene's brightness at 1/16 size, blurred across then
    // down (edge-aware in r, plain in g); the tone mapping reads it.
    const bool local = localExposure || showLocalExposure;
    if (local) {
        const Target& a = m_localLum[0];
        const Target& b = m_localLum[1];
        glBindFramebuffer(GL_FRAMEBUFFER, a.fbo);
        glViewport(0, 0, a.width, a.height);
        m_localLumShader->bind();
        bindTexture(0, scene->texture);
        m_localLumShader->set("uScene", 0);
        m_localLumShader->set("uTexel", texel);
        drawFullscreen();
        m_localBlurShader->bind();
        m_localBlurShader->set("uSource", 0);
        glBindFramebuffer(GL_FRAMEBUFFER, b.fbo);
        bindTexture(0, a.texture);
        m_localBlurShader->set("uStep", glm::vec2(1.0f / float(a.width), 0.0f));
        drawFullscreen();
        glBindFramebuffer(GL_FRAMEBUFFER, a.fbo);
        bindTexture(0, b.texture);
        m_localBlurShader->set("uStep", glm::vec2(0.0f, 1.0f / float(a.height)));
        drawFullscreen();
        glViewport(0, 0, viewportSize.x, viewportSize.y);
    }

    // 5) Tone mapping, 6) anti-aliasing, into the window.
    const bool fxaa = antiAliasing && !m_taa.active && !upscale; // TAA replaces FXAA (and upscaling wants TAA)
    glBindFramebuffer(GL_FRAMEBUFFER, (fxaa || upscale) ? m_ldr.fbo : 0);
    glViewport(0, 0, viewportSize.x, viewportSize.y);
    m_tonemapShader->bind();
    applyEnvironment(*m_tonemapShader, env);
    bindTexture(0, scene->texture);
    bindTexture(1, bloom ? m_bloom[0].texture : scene->texture);
    m_tonemapShader->set("uScene", 0);
    m_tonemapShader->set("uBloom", 1);
    m_tonemapShader->set("uBloomStrength", bloom ? 0.06f : 0.0f);
    m_tonemapShader->set("uExposure", env.exposure * display.brightness);
    m_tonemapShader->set("uFilm", std::clamp(filmLook, 0.0f, 1.0f));
    bindTexture(2, m_exposure.texture);
    m_tonemapShader->set("uExposureTex", 2);
    m_tonemapShader->set("uAutoExposure", autoExposure ? 1 : 0);
    bindTexture(3, m_localLum[0].texture);
    m_tonemapShader->set("uLocalLum", 3);
    m_tonemapShader->set("uLocal", glm::vec4(localHighlightContrast, localShadowContrast, localBlurredBlend, localDetailStrength));
    m_tonemapShader->set("uLocalInfo", glm::vec4(local ? 1.0f : 0.0f,
                                                 std::log2(std::max(env.exposureKey, 1e-4f) / std::max(env.exposure * display.brightness, 1e-4f)),
                                                 showLocalExposure ? 1.0f : 0.0f, 0.0f));
    m_tonemapShader->set("uLens", lensEffects ? 1 : 0);
    m_tonemapShader->set("uAspect", glm::vec2(float(viewportSize.x) / float(std::max(viewportSize.y, 1)), 1.0f));
    m_tonemapShader->set("uDisplay", glm::vec4(display.gamma, display.filmGrain, float(display.colorblind), display.colorblindStrength));
    m_tonemapShader->set("uGrainSeed", env.time);
    {
        const ScreenEffects& fx = screenEffects;
        m_tonemapShader->set("uFxA", glm::vec4(fx.blur, fx.doubleVision, fx.wobble, fx.vignette));
        m_tonemapShader->set("uFxB", glm::vec4(fx.desaturate, fx.hueShift, fx.pulse, fx.blackout));
        m_tonemapShader->set("uFxC", glm::vec4(fx.tint, fx.tintAmount));
        m_tonemapShader->set("uFxD", glm::vec4(fx.time, fx.fringe, fx.flash, fx.backdrop));
        m_tonemapShader->set("uFxE", glm::vec4(std::clamp(fx.lensWater, 0.0f, 1.0f), std::clamp(fx.lensStreak, 0.0f, 1.0f), 0.0f, 0.0f));
    }
    drawFullscreen();
    if (fxaa) {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        m_fxaaShader->bind();
        bindTexture(0, m_ldr.texture);
        m_fxaaShader->set("uImage", 0);
        m_fxaaShader->set("uTexel", texel);
        drawFullscreen();
    }
    if (upscale) {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, displaySize.x, displaySize.y);
        m_upscaleShader->bind();
        bindTexture(0, m_ldr.texture);
        m_upscaleShader->set("uImage", 0);
        m_upscaleShader->set("uSourceSize", glm::vec2(viewportSize));
        m_upscaleShader->set("uSharpness", upscaleSharpness);
        drawFullscreen();
        viewportSize = displaySize; // the HUD and screenshots are at the window's size
    }
    glActiveTexture(GL_TEXTURE0);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glBindVertexArray(0);
    if (captureFrame && viewportSize.x > 0 && viewportSize.y > 0) {
        // A photo: the world as tone mapped, before the HUD goes on.
        std::vector<uint8_t> pixels(size_t(viewportSize.x) * size_t(viewportSize.y) * 4);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glReadBuffer(GL_BACK);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, viewportSize.x, viewportSize.y, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        storeCapture(pixels.data(), uint32_t(viewportSize.x), uint32_t(viewportSize.y), size_t(viewportSize.x) * 4, true);
    }
    drawOverlay(viewportSize);

    if (!screenshotPath.empty() && viewportSize.x > 0 && viewportSize.y > 0) {
        std::vector<uint8_t> pixels(size_t(viewportSize.x) * size_t(viewportSize.y) * 4);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glReadBuffer(GL_BACK);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, viewportSize.x, viewportSize.y, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        saveScreenshot(pixels.data(), uint32_t(viewportSize.x), uint32_t(viewportSize.y), size_t(viewportSize.x) * 4,
                       true); // OpenGL reads the bottom row first
    }
    finishTaaFrame();
}

} // namespace redline
