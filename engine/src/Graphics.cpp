#include "redline/Graphics.h"
#include "redline/Log.h"

#include "gl/GLRenderer.h"
#if defined(REDLINE_HAS_D3D12)
#include "d3d12/D3D12Renderer.h"
#endif

#include <exception>
#include <glm/geometric.hpp>
#include <string>

namespace redline {

const char* graphicsApiName(GraphicsApi api)
{
    switch (api) {
    case GraphicsApi::Direct3D12: return "Direct3D 12";
    case GraphicsApi::OpenGL: return "OpenGL";
    default: return "Auto";
    }
}

Bounds MeshInstance::worldBounds() const
{
    Bounds out;
    if (!mesh || !mesh->bounds().valid())
        return out;
    const Bounds& b = mesh->bounds();
    for (int i = 0; i < 8; ++i) {
        const glm::vec3 corner((i & 1) ? b.max.x : b.min.x, (i & 2) ? b.max.y : b.min.y, (i & 4) ? b.max.z : b.min.z);
        out.include(rotation * corner + position);
    }
    return out;
}

void Renderer::gatherDraws(const std::vector<const Mesh*>& meshes, const std::vector<MeshInstance>& instances)
{
    m_draws.clear();
    m_draws.reserve(meshes.size() + instances.size());
    for (const Mesh* m : meshes)
        if (m && m->gpu())
            m_draws.push_back({m, glm::mat3(1.0f), m->origin(), m->bounds(), glm::vec4(0.0f, 0.0f, 0.0f, 64.0f)});
    for (const MeshInstance& i : instances)
        if (i.mesh && i.mesh->gpu())
            m_draws.push_back({i.mesh, i.rotation, i.rotation * i.mesh->origin() + i.position, i.worldBounds(), i.params});
}

Environment Environment::preset(TimeOfDay time)
{
    Environment e; // Noon is the default
    switch (time) {
    case TimeOfDay::GoldenHour:
        e.sunDirection = glm::normalize(glm::vec3(-0.70f, 0.20f, 0.55f));
        e.sunColor = {1.0f, 0.64f, 0.36f};
        e.sunIntensity = 2.3f;
        e.skyZenith = {0.11f, 0.20f, 0.46f};
        e.skyHorizon = {0.86f, 0.62f, 0.44f};
        e.groundBounce = {0.30f, 0.22f, 0.16f};
        e.ambientIntensity = 0.5f;
        e.exposure = 1.15f;
        e.nightLights = 0.15f;
        break;
    case TimeOfDay::Dusk:
        e.sunDirection = glm::normalize(glm::vec3(-0.75f, 0.035f, 0.60f));
        e.sunColor = {1.0f, 0.42f, 0.22f};
        e.sunIntensity = 1.1f;
        e.skyZenith = {0.045f, 0.07f, 0.20f};
        e.skyHorizon = {0.55f, 0.32f, 0.30f};
        e.groundBounce = {0.12f, 0.09f, 0.08f};
        e.ambientIntensity = 0.45f;
        e.exposure = 1.7f;
        e.nightLights = 0.65f;
        break;
    case TimeOfDay::Night:
        // The "sun" is the moon: dim and blue.
        e.sunDirection = glm::normalize(glm::vec3(0.30f, 0.60f, -0.40f));
        e.sunColor = {0.55f, 0.65f, 1.0f};
        e.sunIntensity = 0.10f;
        e.skyZenith = {0.006f, 0.010f, 0.026f};
        e.skyHorizon = {0.060f, 0.048f, 0.045f}; // orange glow of city lights on the haze
        e.groundBounce = {0.035f, 0.028f, 0.022f};
        e.ambientIntensity = 0.55f;
        e.exposure = 3.2f;
        e.nightLights = 1.0f;
        break;
    default:
        break;
    }
    return e;
}

const char* Environment::timeOfDayName(TimeOfDay time)
{
    switch (time) {
    case TimeOfDay::GoldenHour: return "golden hour";
    case TimeOfDay::Dusk: return "dusk";
    case TimeOfDay::Night: return "night";
    default: return "noon";
    }
}

namespace {
Graphics openGLGraphics(WindowSettings settings)
{
    settings.openGL = true;
    Graphics g;
    g.window = std::make_unique<Window>(settings);
    g.renderer = std::make_unique<GLRenderer>(*g.window);
    return g;
}
} // namespace

Graphics createGraphics(const WindowSettings& settings, GraphicsApi api)
{
#if defined(REDLINE_HAS_D3D12)
    if (api != GraphicsApi::OpenGL) {
        try {
            WindowSettings s = settings;
            s.openGL = false;
            Graphics g;
            g.window = std::make_unique<Window>(s);
            g.renderer = std::make_unique<D3D12Renderer>(*g.window);
            log::info(std::string("Renderer: Direct3D 12 on ") + g.renderer->deviceName());
            return g;
        } catch (const std::exception& e) {
            log::error(std::string("Direct3D 12 could not start: ") + e.what());
            log::info("Falling back to OpenGL.");
        }
    }
#else
    if (api == GraphicsApi::Direct3D12)
        log::info("Direct3D 12 is only available on Windows. Using OpenGL.");
#endif
    Graphics g = openGLGraphics(settings);
    log::info(std::string("Renderer: OpenGL on ") + g.renderer->deviceName());
    return g;
}

} // namespace redline
