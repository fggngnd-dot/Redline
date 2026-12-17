// Redline Sandbox: fly around a procedurally built city block.
//
// Controls
//   Left click        grab the mouse (then move it to look around)
//   Esc               let go of the mouse
//   W A S D           fly forward / left / back / right
//   E or Space        fly up          Q or Ctrl   fly down
//   Shift             fly faster      Mouse wheel change base speed
//   F1                wireframe on/off
//   F2                shadows on/off
//   F3                build a new random city

#include "CityGenerator.h"

#include <redline/FlyCamera.h>
#include <redline/Log.h>
#include <redline/Renderer.h>
#include <redline/Window.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <memory>
#include <string>

namespace {

struct LoadedCity {
    std::unique_ptr<redline::Mesh> streets;
    std::unique_ptr<redline::Mesh> ground;
    sandbox::City info;
};

LoadedCity buildCity(uint64_t seed)
{
    sandbox::CitySettings settings;
    settings.seed = seed;
    LoadedCity c;
    c.info = sandbox::generateCity(settings);
    c.streets = std::make_unique<redline::Mesh>(c.info.streets);
    c.ground = std::make_unique<redline::Mesh>(c.info.ground);
    redline::log::info("City seed " + std::to_string(seed) + ": " + std::to_string(c.streets->triangleCount()) +
                       " triangles");
    return c;
}

// Optional command-line flags, handy for screenshots and testing:
//   --camera x y z yaw pitch   start the camera here
//   --frames N                 quit after N frames
//   --seed N                   city seed
struct Options {
    bool hasCamera = false;
    float cam[5] = {};
    long frames = -1;
    uint64_t seed = 1987;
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
        }
    }
    return o;
}

int run(int argc, char** argv)
{
    const Options opt = parseOptions(argc, argv);

    redline::Window window({.title = "Redline Sandbox"});
    redline::Renderer renderer;
    redline::Environment environment;

    uint64_t seed = opt.seed;
    LoadedCity city = buildCity(seed);
    renderer.shadowArea = city.info.cityBounds;

    redline::FlyCamera camera;
    camera.position = city.info.spawnPosition;
    camera.lookAt(city.info.spawnLookAt);
    if (opt.hasCamera) {
        camera.position = {opt.cam[0], opt.cam[1], opt.cam[2]};
        camera.yaw = opt.cam[3];
        camera.pitch = opt.cam[4];
    }

    redline::log::info("Click in the window to look around. WASD to fly, Shift for speed, Esc to release the mouse.");

    double lastTime = window.time();
    double fpsTimer = 0.0;
    int fpsFrames = 0;
    long frame = 0;

    while (window.isOpen()) {
        const double now = window.time();
        const float dt = float(std::min(now - lastTime, 0.1));
        lastTime = now;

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
            city = buildCity(++seed);
            renderer.shadowArea = city.info.cityBounds;
        }

        camera.update(window, dt);

        // --- Draw ---
        const glm::ivec2 size = window.framebufferSize();
        const float aspect = size.y > 0 ? float(size.x) / float(size.y) : 1.0f;
        const redline::CameraView view{camera.view(), camera.projection(aspect), camera.position};
        renderer.render({city.ground.get(), city.streets.get()}, view, environment, size);

        window.endFrame();

        // --- Frame rate in the title bar ---
        fpsTimer += dt;
        ++fpsFrames;
        if (fpsTimer >= 0.5) {
            char title[160];
            std::snprintf(title, sizeof title, "Redline Sandbox  |  %.0f FPS  |  %zu triangles  |  speed %.0f m/s",
                          fpsFrames / fpsTimer, renderer.stats().triangles, camera.speed);
            window.setTitle(title);
            fpsTimer = 0.0;
            fpsFrames = 0;
        }

        if (opt.frames >= 0 && ++frame >= opt.frames)
            window.close();
    }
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
