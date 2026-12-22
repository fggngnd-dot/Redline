// Loaded Deck: one night in Tokyo, September 1964.
#include "Hud.h"
#include "Kit.h"
#include "Look.h"
#include "Night.h"
#include "People.h"
#include "ship/Aboard.h"
#include "tokyo/CityView.h"
#include "tokyo/Furniture.h"
#include "tokyo/Traffic.h"

#include "Rain.h"

#include <redline/Graphics.h>
#include <redline/Log.h>
#include <redline/physics/CharacterController.h>
#include <redline/physics/PhysicsWorld.h>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <ctime>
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
    bool aboard = false;    // --aboard x,z,yaw,pitch: start in the casino, standing there (ship's frame)
    glm::vec4 deckAt{0.0f, 18.6f, 0.0f, 0.0f};
    int sit = -1;           // --sit N: start at table N
    int cash = 200;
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
        else if (is("--aboard")) { std::sscanf(v, "%f,%f,%f,%f", &o.deckAt.x, &o.deckAt.y, &o.deckAt.z, &o.deckAt.w); o.aboard = true; }
        else if (is("--sit")) { o.sit = std::atoi(v); o.aboard = true; }
        else if (is("--cash")) o.cash = std::atoi(v);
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
    deck::People::registerTextures(textures);
    deck::People people;
    if (!people.load())
        return 2;
    deck::Kit kit;
    if (!kit.load(textures))
        return 2;
    deck::Kit streetKit;
    if (!streetKit.load(textures, "tokyo_street.gltf"))
        return 2;
    deck::Garage garage;
    if (!garage.load(textures))
        return 2;
    renderer.setTextures(textures.build(uint32_t(opt.textures)));
    kit.upload();
    streetKit.upload();
    garage.upload();
    people.upload();

    deck::tokyo::City city;
    if (!city.load(redline::assetPath("deck/city/tokyo.bin")))
        return 2;
    const deck::tokyo::Network network(city);
    deck::tokyo::furnish(city, network);
    const deck::tokyo::StreetThings things(city, network, streetKit);
    if (opt.street) {
        const auto r = city.nearestRoad({opt.at.x, opt.at.z}, 4);
        opt.at = {r.at.x, 0.05f, r.at.y};
        opt.yaw += deck::degrees(std::atan2(r.along.x, -r.along.y));
    }
    redline::physics::PhysicsWorld physics;
    deck::tokyo::CityView view(city, physics);
    deck::tokyo::Traffic traffic(city, network, physics, 7);
    const redline::Mesh rainDrops(sandbox::rainMesh(9000));

    view.preload(opt.at);
    deck::Hud hud(renderer);
    deck::Night night(uint64_t(opt.shot.empty() ? std::time(nullptr) : 1964));
    night.cash = opt.cash;
    deck::Aboard ship(kit, people, 1964);
    bool aboard = opt.aboard;
    if (aboard)
        ship.stand({opt.deckAt.x, 0.02f, opt.deckAt.y}, deck::radians(opt.deckAt.z), deck::radians(opt.deckAt.w));
    if (opt.sit >= 0)
        ship.sit(opt.sit);
    redline::physics::CharacterController walker(physics, {.height = 1.72f}, opt.at);
    float yaw = deck::radians(opt.yaw), pitch = deck::radians(opt.pitch), hour = opt.hour, fall = 0.0f, bob = 0.0f;

    std::vector<const redline::Mesh*> meshes;
    std::vector<redline::MeshInstance> instances;
    double last = window.time(), slowest = 0.0, gpu = 0.0, cpu = 0.0;
    int counted = 0;
    bool paused = false;
    char clock[32];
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

        night.hour = hour;
        night.noteFor -= dt;
        if (window.wasKeyPressed(Key::Escape)) {
            if (paused)
                break;
            paused = true;
        }
        if (paused && window.wasMousePressed(redline::MouseButton::Left))
            paused = false;
        const bool pointer = paused || (aboard && ship.wantsPointer());
        if (opt.shot.empty() && window.isCursorCaptured() == pointer)
            window.setCursorCaptured(!pointer);

        const deck::Weather weather = deck::weatherAt(hour, seconds);
        redline::Environment env = deck::lightAt(hour, weather, seconds);
        deck::Eye eye;
        glm::vec3 feet = aboard ? opt.at : walker.position();
        eye.at = opt.fly >= 0.0f ? opt.at : feet;
        instances.clear();
        renderer.localLights.clear();
        if (aboard) {
            if (!paused && !ship.update(dt, window, weather, night))
                aboard = false; // back on the launch
            eye = ship.draw(instances, renderer.localLights, renderer.bonePalette, seconds);
            env.wetness = 0.0f; // carpets, not streets
            env.rain = 0.0f;
            env.fogDensity = 0.0003f; // the air in here is clear, bar the smoke
        } else {
            if (window.isCursorCaptured()) {
                yaw += window.mouseDelta().x * 0.0022f;
                pitch = std::clamp(pitch - window.mouseDelta().y * 0.0022f, -1.45f, 1.45f);
            }
            const glm::vec3 ahead = facing(yaw, 0.0f), side{-ahead.z, 0, ahead.x};
            glm::vec3 go = ahead * float(int(window.isKeyDown(Key::W)) - int(window.isKeyDown(Key::S))) + side * float(int(window.isKeyDown(Key::D)) - int(window.isKeyDown(Key::A)));
            if (glm::length(go) > 0.01f)
                go = glm::normalize(go) * (window.isKeyDown(Key::LeftShift) ? 5.2f : 1.9f);
            fall = walker.onGround() ? (window.wasKeyPressed(Key::Space) ? 3.4f : -0.5f) : fall - deck::kG * dt;
            if (!paused) {
                traffic.update(dt, eye.at, hour, seconds, {{{walker.position().x, walker.position().z}, {walker.velocity().x, walker.velocity().z}, 0.35f}});
                walker.update(dt, go + glm::vec3(0, fall, 0));
                physics.step(dt);
                bob += glm::length(go) * dt;
            }
            feet = walker.position();
            eye.forward = facing(yaw, pitch);
            eye.at = opt.fly >= 0.0f ? glm::vec3(opt.at.x, opt.fly, opt.at.z) : feet + glm::vec3(0, 1.60f + 0.018f * std::sin(bob * 4.4f), 0);
        }
        view.update(eye.at, eye.forward, {feet});
        meshes.clear();
        view.draw(eye.at, hour, seconds, env.nightLights, meshes, instances, renderer.localLights);
        if (!aboard)
            traffic.draw(garage, people, eye.at, seconds, env.nightLights, instances, renderer.localLights, renderer.bonePalette);
        things.draw(eye.at, seconds, env.nightLights, instances, renderer.localLights);
        if (env.rain > 0.0f) {
            redline::MeshInstance r;
            r.mesh = &rainDrops;
            r.position = eye.at;
            r.params = {0.10f + 0.14f * env.rain, 0.0f, 0.0f, 32.0f + 256.0f};
            instances.push_back(r);
        }
        const glm::ivec2 size = window.framebufferSize();
        redline::CameraView camera;
        camera.view = glm::lookAt(eye.at, eye.at + eye.forward, eye.up);
        camera.projection = glm::perspective(deck::radians(eye.fov), float(size.x) / float(std::max(size.y, 1)), 0.08f, 9000.0f);
        camera.position = eye.at;
        // What you owe, what you have, what time it is.
        hud.begin(renderer, size);
        hud.text(deck::dollars(night.cash), {60.0f, 84.0f}, 46.0f, deck::Hud::kGold, redline::TextAlign::Left, deck::Hud::Face::Deco);
        hud.text(night.debt > 0 ? "You owe " + deck::dollars(night.debt) : "Paid in full", {60.0f, 118.0f}, 24.0f, deck::Hud::kCream);
        const int minutes = int(hour * 60.0f) % 1440;
        std::snprintf(clock, sizeof clock, "%d:%02d %s", (minutes / 60 + 11) % 12 + 1, minutes % 60, minutes < 720 ? "am" : "pm");
        hud.text(clock, {hud.width() - 60.0f, 84.0f}, 36.0f, deck::Hud::kCream, redline::TextAlign::Right, deck::Hud::Face::Deco);
        if (aboard) {
            hud.text("Heat", {60.0f, 158.0f}, 20.0f, deck::Hud::kCream);
            hud.meter({106.0f, 149.0f}, 180.0f, night.heat / 100.0f, night.heat > 70.0f ? deck::Hud::kRed : deck::Hud::kGold);
            if (!paused)
                ship.hud(hud, night);
        }
        if (night.noteFor > 0.0f)
            hud.text(night.note, {hud.width() * 0.5f, 890.0f}, 30.0f, deck::Hud::kCream.withAlpha(std::min(1.0f, night.noteFor * 2.0f)), redline::TextAlign::Center);
        if (paused) {
            hud.rect({0, 0}, {hud.width(), 1080.0f}, {0, 0, 0, 0.55f});
            hud.text("Loaded Deck", {hud.width() * 0.5f, 500.0f}, 96.0f, deck::Hud::kGold, redline::TextAlign::Center, deck::Hud::Face::Deco);
            hud.text("Click to carry on. Esc again to quit.", {hud.width() * 0.5f, 570.0f}, 30.0f, deck::Hud::kCream, redline::TextAlign::Center);
        }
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
