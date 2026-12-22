// Loaded Deck: one night in Tokyo, September 1964.
#include "Kit.h"
#include "Look.h"
#include "Night.h"
#include "tokyo/CityView.h"

#include "Rain.h"

#include <redline/Graphics.h>
#include <redline/Log.h>
#include <redline/physics/CharacterController.h>
#include <redline/physics/PhysicsWorld.h>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace {
struct Options {
    std::string shot;       // save a picture here and quit
    int frames = 90;        // after this many frames
    float hour = 18.2f;
    bool hourSet = false;
    glm::vec3 at{-14.0f, 0.3f, 14.0f}; // feet
    float yaw = 0.0f, pitch = 0.0f, fly = -1.0f; // degrees; fly: eye height over 0 for pictures
    int width = 1600, height = 900, textures = 2048, dlss = -1;
    bool vsync = true;
    bool street = false;    // --street: move --at to the nearest street, yaw counted from its direction
};
Options parse(int argc, char** argv)
{
    Options o;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const char* v = i + 1 < argc ? argv[i + 1] : "";
        auto is = [&](const char* name) { return a == name && ++i < argc; };
        if (is("--shot")) o.shot = v;
        else if (is("--frames")) o.frames = std::atoi(v);
        else if (is("--hour")) { o.hour = float(std::atof(v)); o.hourSet = true; }
        else if (is("--at")) std::sscanf(v, "%f,%f,%f,%f", &o.at.x, &o.at.z, &o.yaw, &o.pitch);
        else if (is("--street")) { std::sscanf(v, "%f,%f,%f,%f", &o.at.x, &o.at.z, &o.yaw, &o.pitch); o.street = true; }
        else if (is("--fly")) o.fly = float(std::atof(v));
        else if (is("--size")) std::sscanf(v, "%dx%d", &o.width, &o.height);
        else if (is("--textures")) o.textures = std::atoi(v);
        else if (is("--dlss")) o.dlss = std::atoi(v);
        else if (a == "--no-vsync") o.vsync = false;
    }
    return o;
}
glm::vec3 facing(float yaw, float pitch) // yaw 0 = north, clockwise
{
    return {std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch)};
}
} // namespace

int main(int argc, char** argv)
{
    using redline::Key;
    Options opt = parse(argc, argv);
    redline::Graphics graphics = redline::createGraphics({.title = "Loaded Deck", .width = opt.width, .height = opt.height, .vsync = opt.vsync && opt.shot.empty()});
    redline::Window& window = *graphics.window;
    redline::Renderer& renderer = *graphics.renderer;
    renderer.resetExposure = true;
    renderer.shadowDistance = 260.0f;
    if (renderer.dlssSupported)
        renderer.dlssMode = opt.dlss >= 0 ? opt.dlss : 2;

    redline::TextureLibrary textures;
    deck::registerLook(textures);
    deck::tokyo::registerFinishes(textures);
    deck::Kit kit;
    kit.load(textures);
    renderer.setTextures(textures.build(uint32_t(opt.textures)));
    kit.upload();

    deck::tokyo::City city;
    if (!city.load(redline::assetPath("deck/city/tokyo.bin")))
        return 2;
    if (opt.street) {
        const auto r = city.nearestRoad({opt.at.x, opt.at.z}, 4);
        opt.at = {r.at.x, 0.05f, r.at.y};
        opt.yaw += deck::degrees(std::atan2(r.along.x, -r.along.y));
    }
    redline::physics::PhysicsWorld physics;
    deck::tokyo::CityView view(city, physics);
    const redline::Mesh rainDrops(sandbox::rainMesh(9000));

    view.preload(opt.at);
    redline::physics::CharacterController walker(physics, {.height = 1.72f}, opt.at);
    float yaw = deck::radians(opt.yaw), pitch = deck::radians(opt.pitch), hour = opt.hour, fall = 0.0f, bob = 0.0f;
    if (opt.shot.empty())
        window.setCursorCaptured(true);

    std::vector<const redline::Mesh*> meshes;
    std::vector<redline::MeshInstance> instances;
    double last = window.time(), slowest = 0.0, gpu = 0.0, cpu = 0.0;
    int counted = 0;
    for (int frame = 0; window.isOpen(); ++frame) {
        renderer.beginFrame();
        const double now = window.time();
        const float dt = opt.shot.empty() ? float(std::min(now - last, 0.05)) : 1.0f / 60.0f;
        if (frame > 60) {
            slowest = std::max(slowest, now - last);
            cpu += now - last;
            gpu += double(renderer.stats().gpuFrameMs);
            ++counted;
        }
        last = now;
        const float seconds = float(frame ? now : 0.0);
        if (opt.shot.empty())
            hour = std::min(deck::kNightTo, hour + dt / 300.0f); // five minutes to the hour

        if (window.wasKeyPressed(Key::Escape)) {
            if (!window.isCursorCaptured())
                break;
            window.setCursorCaptured(false);
        }
        if (window.wasMousePressed(redline::MouseButton::Left))
            window.setCursorCaptured(true);
        if (window.isCursorCaptured()) {
            yaw += window.mouseDelta().x * 0.0022f;
            pitch = std::clamp(pitch - window.mouseDelta().y * 0.0022f, -1.45f, 1.45f);
        }
        // Walking.
        const glm::vec3 ahead = facing(yaw, 0.0f), side{-ahead.z, 0, ahead.x};
        glm::vec3 go = ahead * float(int(window.isKeyDown(Key::W)) - int(window.isKeyDown(Key::S))) + side * float(int(window.isKeyDown(Key::D)) - int(window.isKeyDown(Key::A)));
        if (glm::length(go) > 0.01f)
            go = glm::normalize(go) * (window.isKeyDown(Key::LeftShift) ? 5.2f : 1.9f);
        fall = walker.onGround() ? (window.wasKeyPressed(Key::Space) ? 3.4f : -0.5f) : fall - deck::kG * dt;
        walker.update(dt, go + glm::vec3(0, fall, 0));
        physics.step(dt);
        bob += glm::length(go) * dt;
        const glm::vec3 feet = walker.position(), forward = facing(yaw, pitch);
        glm::vec3 eye = feet + glm::vec3(0, 1.60f + 0.018f * std::sin(bob * 4.4f), 0);
        if (opt.fly >= 0.0f)
            eye = {opt.at.x, opt.fly, opt.at.z};

        const deck::Weather weather = deck::weatherAt(hour, seconds);
        const redline::Environment env = deck::lightAt(hour, weather, seconds);
        view.update(eye, forward, {feet});
        meshes.clear();
        instances.clear();
        renderer.localLights.clear();
        view.draw(eye, env.nightLights, meshes, instances, renderer.localLights);
        if (env.rain > 0.0f) {
            redline::MeshInstance r;
            r.mesh = &rainDrops;
            r.position = eye;
            r.params = {0.10f + 0.14f * env.rain, 0.0f, 0.0f, 32.0f + 256.0f};
            instances.push_back(r);
        }
        const glm::ivec2 size = window.framebufferSize();
        redline::CameraView camera;
        camera.view = glm::lookAt(eye, eye + forward, glm::vec3(0, 1, 0));
        camera.projection = glm::perspective(deck::radians(62.0f), float(size.x) / float(std::max(size.y, 1)), 0.08f, 9000.0f);
        camera.position = eye;
        if (!opt.shot.empty() && frame == opt.frames)
            renderer.screenshotPath = opt.shot;
        renderer.render(meshes, instances, camera, env, size);
        window.endFrame();
        if (!opt.shot.empty() && frame > opt.frames + 1)
            break;
        if (window.wasKeyPressed(Key::F12))
            renderer.screenshotPath = "loaded_deck.bmp";
    }
    if (counted > 0) {
        char line[200];
        const auto s = view.stats();
        std::snprintf(line, sizeof line, "%.1f ms a frame (graphics card %.1f ms), slowest %.1f ms; %zu chunks, %.0f MB of buildings", cpu / counted * 1000.0,
                      gpu / counted, slowest * 1000.0, s.chunksLoaded, double(s.gpuMegabytes));
        redline::log::info(line);
    }
    return 0;
}
