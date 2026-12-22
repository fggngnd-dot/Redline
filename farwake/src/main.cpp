// Farwake: find a ship, leave the planet, keep going.
#include "Fauna.h"
#include "Flora.h"
#include "Look.h"
#include "Ships.h"

#include <redline/Graphics.h>
#include <redline/Log.h>

#include <glm/gtc/matrix_transform.hpp>

#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace farwake;

int main(int argc, char** argv)
{
    std::string shot;
    int frames = 240, width = 1600, height = 900, planet = -1, biome = -1;
    double lat = 10, lon = 20, alt = 3, yaw = 0, pitch = 0, hour = 0.15;
    for (int i = 1; i + 1 < argc; ++i) {
        const std::string a = argv[i];
        const char* v = argv[i + 1];
        if (a == "--shot") shot = v;
        else if (a == "--frames") frames = std::atoi(v);
        else if (a == "--size") std::sscanf(v, "%dx%d", &width, &height);
        else if (a == "--planet") planet = std::atoi(v);
        else if (a == "--biome") biome = std::atoi(v);
        else if (a == "--view") std::sscanf(v, "%lf,%lf,%lf,%lf,%lf,%lf", &lat, &lon, &alt, &yaw, &pitch, &hour);
    }
    redline::Graphics gfx = redline::createGraphics({.title = "Farwake", .width = width, .height = height, .vsync = shot.empty()});
    redline::Renderer& renderer = *gfx.renderer;
    redline::TextureLibrary textures;
    const Look look = Look::add(textures);
    renderer.setTextures(textures.build(1024));
    renderer.volumetricClouds = false;
    renderer.volumetricSun = renderer.volumetricLamps = 0;
    renderer.shadowDistance = 500;
    if (renderer.dlssSupported)
        renderer.dlssMode = 0;

    const std::vector<ShipType> ships = makeShips(look);
    int showShip = -1, inside = -1;
    glm::vec3 feet(0);
    for (int i = 1; i + 1 < argc; ++i) {
        if (!std::strcmp(argv[i], "--ship")) showShip = std::atoi(argv[i + 1]);
        if (!std::strcmp(argv[i], "--inside")) std::sscanf(argv[i + 1], "%d,%f,%f,%f", &inside, &feet.x, &feet.y, &feet.z);
    }
    int start = 0;
    SystemAddress at = startingSystem(firstUniverse(), &start);
    if (biome >= 0) // look for one
        for (bool found = false; !found; ++at.x) {
            const StarSystem s = systemOf(at);
            for (size_t i = 0; i < s.planets.size() && !found; ++i)
                if (s.planets[i].biome == biome) {
                    start = int(i);
                    found = true;
                }
            if (found)
                break;
        }
    const StarSystem system = systemOf(at);
    const Universe universe = universeOf(at.universe);
    const Galaxy galaxy = galaxyOf(at.universe, at.galaxy);
    if (planet < 0)
        planet = start;
    Workers workers(12);
    std::vector<std::unique_ptr<Globe>> globes;
    for (const Planet& p : system.planets) {
        globes.push_back(std::make_unique<Globe>(p, workers, look.ground));
        redline::log::info(p.name + ": " + biomeName(Biome(p.biome)) + ", " + distanceText(p.radius));
    }
    const Planet& home = system.planets[size_t(planet)];
    Flora flora(*globes[size_t(planet)], workers, look.ground);
    Fauna fauna(*globes[size_t(planet)], universe);
    for (const Beast& b : fauna.kinds())
        redline::log::info("  " + b.name + ", legs " + std::to_string(b.legs) + ", hip " + std::to_string(b.size) + " m, temper " + std::to_string(int(b.temper)));
    bool zoo = false;
    for (int i = 1; i < argc; ++i)
        zoo |= !std::strcmp(argv[i], "--zoo");
    const std::unordered_set<uint64_t> gone;
    // hour: 0 = the star overhead at this spot, 0.5 = midnight.
    const glm::dvec3 up = glm::normalize(glm::dvec3(std::cos(lat / 57.3) * std::cos(lon / 57.3), std::sin(lat / 57.3), std::cos(lat / 57.3) * std::sin(lon / 57.3)));
    double time = 0, best = -2;
    for (double t = 0; t < kDaySeconds; t += 5)
        if (const double c = glm::dot(system.toStar(t), up); c > best) {
            best = c;
            time = t;
        }
    time += hour * kDaySeconds + kDaySeconds;
    Frame frame;
    frame.axes = axesFor(up, glm::dvec3(0, 1, 0.01));
    const float ground = std::max(globes[size_t(planet)]->terrain().height(up), home.sea ? 0.0f : -1e9f);
    frame.origin = home.center + up * (home.radius + ground);
    glm::vec3 eye(0, float(alt), 0);
    std::vector<redline::MeshInstance> instances;
    double last = gfx.window->time();
    float gpu = 0;
    for (int n = 0; gfx.window->isOpen(); ++n) {
        renderer.beginFrame();
        const double now = gfx.window->time();
        time += shot.empty() ? now - last : 1.0 / 60.0;
        last = now;
        instances.clear();
        const glm::dvec3 world = frame.toWorld(eye);
        for (auto& g : globes)
            g->draw(world, frame, instances);
        flora.draw(world, frame, {3.0f, 1.5f}, gone, instances);
        if (zoo && n == 1) { // one of each, in a row before the camera
            fauna.animals().clear();
            const glm::vec3 look0(std::sin(float(yaw / 57.3)), 0, -std::cos(float(yaw / 57.3))), side(-look0.z, 0, look0.x);
            float x = -9;
            for (size_t k = 0; k < fauna.kinds().size(); ++k) {
                const Beast& b = fauna.kinds()[k];
                Animal a;
                a.kind = int(k);
                a.id = k * 7 + 1;
                a.at = globes[size_t(planet)]->onGround(frame.toWorld(look0 * (9.0f + b.size * 2.5f) + side * x)) - home.center;
                a.goal = a.at;
                a.ahead = frame.dirToWorld(glm::normalize(side * 1.0f - look0 * 0.4f));
                a.up = up;
                a.health = 1e6f;
                a.think = 1e6f;
                a.high = b.body == Body::Flyer ? 3.0f : 0.0f;
                fauna.animals().push_back(a);
                x += 2.0f + b.size * (b.length + 1.2f) + b.wing * b.size * 0.4f;
            }
        }
        if (zoo)
            for (Animal& a : fauna.animals()) {
                a.pace = fauna.kinds()[size_t(a.kind)].speed;
                a.stride += 1.0f / 90.0f;
                a.up = up;
            }
        else
            fauna.update(1.0f / 60.0f, world, true, 0.0f);
        fauna.draw(world, frame, instances, renderer.bonePalette);
        if (showShip >= 0) {
            const ShipType& t = ships[size_t(showShip)];
            const glm::vec3 at = inside >= 0 ? eye - feet : frame.toLocal(globes[size_t(planet)]->onGround(frame.toWorld({0, 0, -t.length * 0.85f - 4.0f}))) + glm::vec3(0, t.legs, 0);
            const glm::mat3 turn = inside >= 0 ? glm::mat3(1.0f) : glm::mat3(glm::rotate(glm::mat4(1.0f), 2.45f, glm::vec3(0, 1, 0)));
            redline::MeshInstance i;
            i.rotation = turn;
            i.position = at;
            i.mesh = t.hullMesh.get();
            i.params = glm::vec4(toLinear(t.paint), 0.0f);
            instances.push_back(i);
            i.mesh = t.gearMesh.get();
            instances.push_back(i);
            if (inside >= 0) {
                i.mesh = t.inside.mesh.get();
                i.params = glm::vec4(0.9f, 0.88f, 0.84f, 0.0f);
                instances.push_back(i);
            }
        }
        const float y = float(yaw / 57.3), p = float(pitch / 57.3);
        const glm::vec3 fwd(std::sin(y) * std::cos(p), std::sin(p), -std::cos(y) * std::cos(p));
        const glm::ivec2 size = gfx.window->framebufferSize();
        redline::CameraView cam;
        cam.position = eye;
        cam.view = glm::lookAt(eye, eye + fwd, std::abs(fwd.y) > 0.99f ? glm::vec3(0, 0, -1) : glm::vec3(0, 1, 0));
        cam.projection = glm::perspective(1.15f, float(size.x) / float(std::max(size.y, 1)), 0.1f, 1.0e9f);
        const redline::Environment env = lightAt(system, universe, galaxy, planet, world, frame, time, {}, look);
        if (!shot.empty() && n == frames)
            renderer.screenshotPath = shot;
        renderer.render({}, instances, cam, env, size);
        gfx.window->endFrame();
        gpu = renderer.stats().gpuFrameMs;
        if (!shot.empty() && n > frames + 1)
            break;
    }
    char line[160];
    std::snprintf(line, sizeof line, "graphics card %.1f ms, %zu instances, %zu triangles", gpu, instances.size(), renderer.stats().triangles);
    redline::log::info(line);
    for (const auto& pass : renderer.stats().gpuPasses) {
        std::snprintf(line, sizeof line, "  %s %.2f", pass.name, pass.ms);
        redline::log::info(line);
    }
    return 0;
}
