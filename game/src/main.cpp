// Redline Sandbox: fly around a streamed open world.
//
// Controls
//   Left click        grab the mouse (then move it to look around)
//   Esc               let go of the mouse
//   W A S D           fly forward / left / back / right
//   E or Space        fly up          Q or Ctrl   fly down
//   Shift             fly faster      Mouse wheel change base speed
//   F1                wireframe on/off
//   F2                shadows on/off
//   F3                build a new random world
//   F4                freeze / unfreeze streaming (fly up to see what's loaded)
//   F5                jump to the next town
//   F6                wet streets on/off (rain look, Direct3D 12)
//   F7                next time of day (noon, golden hour, dusk, night)
//   F8                reflections on/off (Direct3D 12)
//   F9                anti-aliasing on/off (Direct3D 12)

#include "World.h"
#include "WorldMeshes.h"

#include <redline/FlyCamera.h>
#include <redline/Graphics.h>
#include <redline/Log.h>
#include <redline/Renderer.h>
#include <redline/Window.h>
#include <redline/WorldStreamer.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <glm/glm.hpp>
#include <memory>
#include <string>

namespace {

// Optional command-line flags, handy for screenshots and testing:
//   --camera x y z yaw pitch   start the camera here
//   --frames N                 quit after N frames
//   --seed N                   world seed
//   --autopilot S              fly straight ahead at S metres per second
//   --opengl / --d3d12         pick the renderer (default: Direct3D 12 on Windows)
//   --time N                   time of day: 0 noon, 1 golden hour, 2 dusk, 3 night
//   --wet                      start with rain-wet streets
//   --novsync                  don't wait for the monitor (shows the real FPS)
struct Options {
    bool hasCamera = false;
    float cam[5] = {};
    long frames = -1;
    uint64_t seed = 1987;
    float autopilot = 0.0f;
    redline::GraphicsApi api = redline::GraphicsApi::Auto;
    int timeOfDay = 0;
    bool wet = false;
    bool vsync = true;
};

Options parseOptions(int argc, char** argv)
{
    Options o;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--camera") && i + 5 < argc) {
            for (float& v : o.cam) v = std::strtof(argv[++i], nullptr);
            o.hasCamera = true;
        } else if (!std::strcmp(argv[i], "--frames") && i + 1 < argc) {
            o.frames = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--seed") && i + 1 < argc) {
            o.seed = std::strtoull(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--autopilot") && i + 1 < argc) {
            o.autopilot = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--opengl")) {
            o.api = redline::GraphicsApi::OpenGL;
        } else if (!std::strcmp(argv[i], "--d3d12")) {
            o.api = redline::GraphicsApi::Direct3D12;
        } else if (!std::strcmp(argv[i], "--time") && i + 1 < argc) {
            o.timeOfDay = int(std::strtol(argv[++i], nullptr, 10));
        } else if (!std::strcmp(argv[i], "--wet")) {
            o.wet = true;
        } else if (!std::strcmp(argv[i], "--novsync")) {
            o.vsync = false;
        }
    }
    return o;
}

// Everything that changes when you press F3 for a new world.
struct LoadedWorld {
    std::shared_ptr<const sandbox::World> world;
    std::unique_ptr<redline::Mesh> outerGround;
};

LoadedWorld makeWorld(uint64_t seed)
{
    sandbox::WorldSettings settings;
    settings.seed = seed;
    LoadedWorld w;
    w.world = std::make_shared<const sandbox::World>(settings);
    w.outerGround = std::make_unique<redline::Mesh>(sandbox::buildOuterGround(*w.world));

    const auto& wd = *w.world;
    std::string summary = "World seed " + std::to_string(seed) + ": " + std::to_string(int(wd.sizeMetres())) +
                          " m across (" + std::to_string(int(wd.sizeMetres() * wd.sizeMetres() / 1e6f)) + " km²), " +
                          std::to_string(wd.counties().size()) + " counties";
    redline::log::info(summary);
    for (const sandbox::Settlement& s : wd.settlements())
        redline::log::info("  " + s.name + (s.isCity ? " (city)" : "") + ", " + wd.counties()[size_t(s.county)].name);
    return w;
}

redline::ChunkGenerator chunkGenerator(std::shared_ptr<const sandbox::World> world)
{
    // Runs on background threads. The world layout is read-only, so sharing it is safe.
    return [world](redline::ChunkCoord c, int layer) { return sandbox::buildChunk(*world, c.x, c.z, layer); };
}

redline::StreamerSettings streamerSettings(const sandbox::World& w)
{
    redline::StreamerSettings s;
    s.chunkSize = w.chunkSize();
    s.origin = w.origin();
    s.minChunk = {0, 0};
    s.maxChunk = {w.settings().chunksPerSide - 1, w.settings().chunksPerSide - 1};
    s.lodRanges = {450.0f, 1900.0f}; // full detail up close; simple shapes out to the horizon
    s.extraLayerRanges = {150.0f};   // shop interiors
    s.unloadMargin = 80.0f;
    s.uploadBudgetMs = 2.0f;
    return s;
}

std::string placeName(const sandbox::World& w, glm::vec3 p)
{
    const glm::vec2 xz{p.x, p.z};
    std::string name = w.counties()[size_t(w.countyAt(xz))].name;
    if (const sandbox::Settlement* s = w.settlementAt(xz))
        name += " - " + s->name;
    else
        name += " - countryside";
    return name;
}

int run(int argc, char** argv)
{
    const Options opt = parseOptions(argc, argv);

    // The window and renderer come first and go last: every mesh lives on
    // the graphics card, so they must all be gone before the renderer is.
    redline::Graphics graphics = redline::createGraphics({.title = "Redline Sandbox", .vsync = opt.vsync}, opt.api);
    redline::Window& window = *graphics.window;
    redline::Renderer& renderer = *graphics.renderer;
    const char* apiName = redline::graphicsApiName(renderer.api());

    using TimeOfDay = redline::Environment::TimeOfDay;
    int timeOfDay = std::clamp(opt.timeOfDay, 0, int(TimeOfDay::Count) - 1);
    bool wet = opt.wet;
    redline::Environment environment;
    auto applyEnvironment = [&] {
        environment = redline::Environment::preset(TimeOfDay(timeOfDay));
        environment.fogDensity = 0.0007f;
        environment.fogEnd = 1850.0f; // just inside the far detail range below
        environment.wetness = wet ? 1.0f : 0.0f;
    };
    applyEnvironment();
    renderer.shadowRadius = 260.0f; // OpenGL's single shadow map
    renderer.shadowDistance = 900.0f; // Direct3D 12's cascades

    uint64_t seed = opt.seed;
    LoadedWorld world = makeWorld(seed);
    redline::WorldStreamer streamer(streamerSettings(*world.world), chunkGenerator(world.world));

    redline::FlyCamera camera;
    camera.farPlane = 2400.0f;
    auto goToSpawn = [&] {
        glm::vec3 pos, target;
        world.world->findSpawn(pos, target);
        camera.position = pos;
        camera.lookAt(target);
        char where[160];
        std::snprintf(where, sizeof where, "Start: outside a shop at %.1f %.1f %.1f (yaw %.0f)", pos.x, pos.y, pos.z,
                      camera.yaw);
        redline::log::info(where);
    };
    goToSpawn();
    if (opt.hasCamera) {
        camera.position = {opt.cam[0], opt.cam[1], opt.cam[2]};
        camera.yaw = opt.cam[3];
        camera.pitch = opt.cam[4];
    }
    // Load what's around the camera before the first frame (only at startup
    // and when teleporting; flying around never waits).
    streamer.preload(camera.position, 500.0f);

    redline::log::info("Click in the window to look around. WASD to fly, Shift for speed, Esc to release the mouse.");

    double lastTime = window.time();
    double fpsTimer = 0.0;
    int fpsFrames = 0;
    long frame = 0;
    bool streamingFrozen = false;
    size_t nextTown = 1;
    float worstFrameMs = 0.0f;
    long slowFrames = 0;
    std::vector<const redline::Mesh*> drawList;

    while (window.isOpen()) {
        const double now = window.time();
        const float rawDt = float(now - lastTime);
        const float dt = std::min(rawDt, 0.1f);
        lastTime = now;
        if (frame > 2) {
            worstFrameMs = std::max(worstFrameMs, rawDt * 1000.0f);
            if (rawDt > 1.0f / 30.0f) ++slowFrames;
        }

        // --- Input ---
        if (!window.isCursorCaptured() && window.wasMousePressed(redline::MouseButton::Left))
            window.setCursorCaptured(true);
        if (window.isCursorCaptured() && window.wasKeyPressed(redline::Key::Escape))
            window.setCursorCaptured(false);
        if (window.wasKeyPressed(redline::Key::F1))
            renderer.wireframe = !renderer.wireframe;
        if (window.wasKeyPressed(redline::Key::F2))
            renderer.shadowsEnabled = !renderer.shadowsEnabled;
        if (window.wasKeyPressed(redline::Key::F3)) {
            world = makeWorld(++seed);
            streamer.reset(chunkGenerator(world.world));
            goToSpawn();
            streamer.preload(camera.position, 500.0f);
            nextTown = 1;
        }
        if (window.wasKeyPressed(redline::Key::F4)) {
            streamingFrozen = !streamingFrozen;
            redline::log::info(streamingFrozen ? "Streaming frozen" : "Streaming running");
        }
        if (window.wasKeyPressed(redline::Key::F6)) {
            wet = !wet;
            applyEnvironment();
            redline::log::info(wet ? "Wet streets" : "Dry streets");
        }
        if (window.wasKeyPressed(redline::Key::F7)) {
            timeOfDay = (timeOfDay + 1) % int(TimeOfDay::Count);
            applyEnvironment();
            redline::log::info(std::string("Time of day: ") + redline::Environment::timeOfDayName(TimeOfDay(timeOfDay)));
        }
        if (window.wasKeyPressed(redline::Key::F8)) {
            renderer.reflectionsEnabled = !renderer.reflectionsEnabled;
            redline::log::info(renderer.reflectionsEnabled ? "Reflections on" : "Reflections off");
        }
        if (window.wasKeyPressed(redline::Key::F9)) {
            renderer.antiAliasing = !renderer.antiAliasing;
            redline::log::info(renderer.antiAliasing ? "Anti-aliasing on" : "Anti-aliasing off");
        }
        if (window.wasKeyPressed(redline::Key::F5)) {
            const auto& towns = world.world->settlements();
            const sandbox::Settlement& t = towns[nextTown++ % towns.size()];
            camera.position = {t.centre.x, 60.0f, t.centre.y + 160.0f};
            camera.lookAt({t.centre.x, 0.0f, t.centre.y});
            redline::log::info("Jumping to " + t.name);
            streamer.preload(camera.position, 400.0f);
        }

        camera.update(window, dt);
        if (opt.autopilot > 0.0f) {
            const glm::vec3 f = camera.forward();
            camera.position += glm::normalize(glm::vec3(f.x, 0.0f, f.z)) * opt.autopilot * dt;
        }

        // --- Streaming: load what's near, drop what's far ---
        if (!streamingFrozen)
            streamer.update(camera.position, camera.forward());

        // --- Draw ---
        const glm::ivec2 size = window.framebufferSize();
        const float aspect = size.y > 0 ? float(size.x) / float(size.y) : 1.0f;
        const redline::CameraView view{camera.view(), camera.projection(aspect), camera.position};
        const glm::vec3 fwd = camera.forward();
        renderer.shadowCenter = camera.position + glm::vec3(fwd.x, 0.0f, fwd.z) * 120.0f;
        renderer.shadowCenter.y = 20.0f;

        drawList.clear();
        drawList.push_back(world.outerGround.get());
        streamer.collectMeshes(camera.position, drawList);
        renderer.render(drawList, view, environment, size);

        window.endFrame();

        // --- Status in the title bar ---
        fpsTimer += dt;
        ++fpsFrames;
        if (fpsTimer >= 0.5) {
            const redline::StreamerStats st = streamer.stats();
            const redline::RenderStats& rs = renderer.stats();
            char vram[64] = "";
            if (rs.gpuBudgetMB > 0.0f)
                std::snprintf(vram, sizeof vram, "  |  VRAM %.0f / %.0f MB", double(rs.gpuMemoryMB), double(rs.gpuBudgetMB));
            char title[400];
            std::snprintf(title, sizeof title,
                          "Redline Sandbox (%s)  |  %.0f FPS  |  %s  |  %zu chunks (%.0f MB), %zu loading%s  |  %.1fk "
                          "triangles%s  |  speed %.0f m/s",
                          apiName, fpsFrames / fpsTimer, placeName(*world.world, camera.position).c_str(), st.chunksLoaded,
                          double(st.gpuMegabytes), st.queued + st.generating + st.readyToUpload, streamingFrozen ? " (FROZEN)" : "",
                          double(rs.triangles) / 1000.0, vram, camera.speed);
            window.setTitle(title);
            fpsTimer = 0.0;
            fpsFrames = 0;
        }

        if (opt.frames >= 0 && ++frame >= opt.frames)
            window.close();
        else if (opt.frames < 0)
            ++frame;
    }

    const redline::StreamerStats st = streamer.stats();
    char report[256];
    std::snprintf(report, sizeof report,
                  "Frames: %ld, slowest %.1f ms, %ld slower than 30 FPS. Streaming: slowest update %.2f ms, %zu chunks "
                  "(%.0f MB) loaded at exit. Last place: %s",
                  frame, worstFrameMs, slowFrames, double(st.worstUpdateMs), st.chunksLoaded, double(st.gpuMegabytes),
                  placeName(*world.world, camera.position).c_str());
    redline::log::info(report);
    return 0;
}

} // namespace

int main(int argc, char** argv)
{
    try {
        return run(argc, argv);
    } catch (const std::exception& e) {
        redline::log::error(e.what());
        std::fprintf(stderr, "\nPress Enter to close...");
        std::getchar();
        return 1;
    }
}
