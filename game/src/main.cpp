// Redline Sandbox: walk, run and fall over in a streamed open world.
//
// Controls
//   Left click        grab the mouse (then move it to look around)
//   Esc               let go of the mouse
//   V                 switch between on foot and the fly camera
//
// On foot
//   W A S D           move (the camera decides which way is forward)
//   Shift             sprint          Ctrl        walk
//   Space             jump            Mouse wheel camera distance
//   R                 go limp (ragdoll); press again to get up
//   G                 drop a prop in front of you
//   B                 a blast a few metres ahead (knocks props and you flying)
//
// Fly camera
//   W A S D           fly forward / left / back / right
//   E or Space        fly up          Q or Ctrl   fly down
//   Shift             fly faster      Mouse wheel change base speed
//   V                 land the player on the ground below the camera
//
// Any time
//   F1                wireframe on/off
//   F2                shadows on/off
//   F3                build a new random world
//   F4                freeze / unfreeze streaming (fly up to see what's loaded)
//   F5                jump to the next town
//   F6                wet streets on/off (rain look, Direct3D 12)
//   F7                next time of day (noon, golden hour, dusk, night)
//   F8                reflections on/off (Direct3D 12)
//   F9                anti-aliasing on/off (Direct3D 12)

#include "CharacterMeshes.h"
#include "HumanBody.h"
#include "Props.h"
#include "Simulation.h"
#include "StreetProps.h"
#include "Surfaces.h"
#include "ThirdPersonCamera.h"
#include "World.h"
#include "WorldMeshes.h"

#include <redline/FlyCamera.h>
#include <redline/Graphics.h>
#include <redline/Log.h>
#include <redline/Renderer.h>
#include <redline/Skinning.h>
#include <redline/Window.h>
#include <redline/WorldStreamer.h>

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <map>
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
//   --fly                      start with the fly camera instead of on foot
//   --view yaw pitch distance  on-foot camera angle (degrees) and distance
//   --walk S                   on foot: keep moving forward (S: 1 walk, 2 jog, 3 sprint)
//   --ragdoll-at N             on foot: go limp at frame N
//   --blast-at N               set off a blast at frame N
//   --noprops                  don't put props around the start
//   --fall H                   start on foot H metres up in the air (tests hard landings)
//   --pause-at N               freeze the simulation at frame N (keeps drawing; for screenshots)
//   --textures N               texture size in pixels (512, 1024, 2048; 0 = flat colours only)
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
    bool fly = false;
    bool hasView = false;
    float view[3] = {};
    int walk = 0;
    long ragdollAt = -1;
    long blastAt = -1;
    bool props = true;
    long pauseAt = -1;
    float fall = 0.0f;
    int textureSize = 2048;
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
        } else if (!std::strcmp(argv[i], "--fly")) {
            o.fly = true;
        } else if (!std::strcmp(argv[i], "--view") && i + 3 < argc) {
            for (float& v : o.view) v = std::strtof(argv[++i], nullptr);
            o.hasView = true;
        } else if (!std::strcmp(argv[i], "--walk") && i + 1 < argc) {
            o.walk = int(std::strtol(argv[++i], nullptr, 10));
        } else if (!std::strcmp(argv[i], "--ragdoll-at") && i + 1 < argc) {
            o.ragdollAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--blast-at") && i + 1 < argc) {
            o.blastAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--fall") && i + 1 < argc) {
            o.fall = std::strtof(argv[++i], nullptr);
        } else if (!std::strcmp(argv[i], "--pause-at") && i + 1 < argc) {
            o.pauseAt = std::strtol(argv[++i], nullptr, 10);
        } else if (!std::strcmp(argv[i], "--noprops")) {
            o.props = false;
        } else if (!std::strcmp(argv[i], "--textures") && i + 1 < argc) {
            o.textureSize = int(std::strtol(argv[++i], nullptr, 10));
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

    // Photo-scanned surface textures (downloaded at configure time; see
    // assets/CREDITS.md). They must be registered before any chunk is built.
    redline::TextureLibrary textureLibrary;
    sandbox::registerSurfaces(textureLibrary);
    auto streetPropData = sandbox::loadStreetPropModels(textureLibrary);
    if (opt.textureSize > 0) {
        const auto t0 = std::chrono::steady_clock::now();
        const uint32_t size = std::bit_ceil(uint32_t(std::clamp(opt.textureSize, 64, 4096)));
        renderer.setTextures(textureLibrary.build(size));
        char msg[160];
        std::snprintf(msg, sizeof msg, "Textures: %zu sets at %u px, %.0f MB on the GPU, ready in %.1f s",
                      textureLibrary.size(), size, double(renderer.textureBytes()) / (1024.0 * 1024.0),
                      std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
        redline::log::info(msg);
    }

    std::vector<std::unique_ptr<redline::Mesh>> streetPropMeshes;
    std::vector<std::unique_ptr<redline::Mesh>> streetPropFarMeshes;
    for (const redline::MeshData& d : streetPropData)
        streetPropMeshes.push_back(std::make_unique<redline::Mesh>(d));
    for (int k = 0; k < int(sandbox::StreetPropKind::Count); ++k)
        streetPropFarMeshes.push_back(std::make_unique<redline::Mesh>(sandbox::streetPropSimpleMesh(sandbox::StreetPropKind(k))));
    streetPropData = {};
    // Street furniture of the blocks near the camera, worked out once per block.
    // Also each shop's room, so whoever walks in is lit by its lights, not the sun.
    struct BlockExtras {
        std::vector<sandbox::StreetProp> props;
        std::vector<redline::Bounds> shopRooms;
    };
    std::map<std::pair<int, int>, BlockExtras> streetPropCache;

    uint64_t seed = opt.seed;
    LoadedWorld world = makeWorld(seed);
    redline::WorldStreamer streamer(streamerSettings(*world.world), chunkGenerator(world.world));

    // --- The simulation: physics, the player, props ---
    sandbox::Simulation sim(world.world);
    if (opt.props)
        sim.spawnPlayground();
    if (opt.fall > 0.0f)
        sim.spawnPlayer(sim.player().feet() + glm::vec3(0.0f, opt.fall, 0.0f), sim.player().yaw());

    // The player's body: a realistic skinned human, or (if its files are
    // missing) the simple one-shape-per-bone body.
    redline::SkinnedMeshData humanSkin;
    std::unique_ptr<redline::Mesh> humanMesh;
    {
        std::string error;
        if (sandbox::loadHumanBody(sim.rig(), sandbox::CharacterLook{}, humanSkin, &error)) {
            humanMesh = std::make_unique<redline::Mesh>(humanSkin.bindPose, redline::MeshUsage::Dynamic);
            char msg[128];
            std::snprintf(msg, sizeof msg, "Player body: %zu triangles, skinned to %d bones",
                          humanSkin.bindPose.indices.size() / 3, int(redline::physics::BoneCount));
            redline::log::info(msg);
        } else {
            redline::log::warn("Realistic body not loaded, using simple shapes: " + error);
        }
    }
    std::vector<redline::Vertex> skinnedVertices;
    std::vector<glm::mat4> boneMatrices(redline::physics::BoneCount);
    std::vector<std::unique_ptr<redline::Mesh>> bodyMeshes;
    if (!humanMesh)
        for (const redline::MeshData& part : sandbox::buildCharacterMeshes(sim.rig(), sandbox::CharacterLook{}))
            bodyMeshes.push_back(std::make_unique<redline::Mesh>(part));
    // Meshes for each kind of prop.
    std::vector<std::unique_ptr<redline::Mesh>> propMeshes;
    for (int k = 0; k < int(sandbox::PropKind::Count); ++k)
        propMeshes.push_back(std::make_unique<redline::Mesh>(sandbox::propMesh(sandbox::PropKind(k))));

    bool flying = opt.fly || opt.hasCamera;
    redline::FlyCamera camera;
    camera.farPlane = 2400.0f;
    sandbox::ThirdPersonCamera follow;
    auto faceCameraBehindPlayer = [&] {
        follow.yaw = glm::degrees(sim.player().yaw()) * -1.0f + 180.0f; // look the way the player faces
        follow.pitch = -10.0f;
        follow.snapTo(sim.player().focus());
    };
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
    faceCameraBehindPlayer();
    if (opt.hasCamera) {
        camera.position = {opt.cam[0], opt.cam[1], opt.cam[2]};
        camera.yaw = opt.cam[3];
        camera.pitch = opt.cam[4];
    }
    if (opt.hasView) {
        follow.yaw = opt.view[0];
        follow.pitch = opt.view[1];
        follow.distance = opt.view[2];
    }
    // Load what's around the camera before the first frame (only at startup
    // and when teleporting; moving around never waits).
    streamer.preload(flying ? camera.position : sim.player().focus(), 500.0f);

    redline::log::info("Click in the window to look around. WASD to move, Shift to sprint, Space to jump, R to ragdoll, "
                       "V for the fly camera, Esc to release the mouse.");

    double lastTime = window.time();
    double fpsTimer = 0.0;
    int fpsFrames = 0;
    long frame = 0;
    bool streamingFrozen = false;
    size_t nextTown = 1;
    float worstFrameMs = 0.0f;
    long slowFrames = 0;
    std::vector<const redline::Mesh*> drawList;
    std::vector<redline::MeshInstance> instances;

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
            streetPropCache.clear();
            sim.setWorld(world.world);
            if (opt.props)
                sim.spawnPlayground();
            goToSpawn();
            faceCameraBehindPlayer();
            streamer.preload(flying ? camera.position : sim.player().focus(), 500.0f);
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
            redline::log::info("Jumping to " + t.name);
            if (flying) {
                camera.position = {t.centre.x, 60.0f, t.centre.y + 160.0f};
                camera.lookAt({t.centre.x, 0.0f, t.centre.y});
                streamer.preload(camera.position, 400.0f);
            } else {
                sim.dropPlayerAt(t.centre.x + 3.0f, t.centre.y + 3.0f, sim.player().yaw());
                faceCameraBehindPlayer();
                streamer.preload(sim.player().focus(), 400.0f);
            }
        }
        if (window.wasKeyPressed(redline::Key::V)) {
            flying = !flying;
            if (flying) {
                // Start the fly camera where the on-foot camera was.
                camera.position = follow.position();
                camera.yaw = follow.yaw;
                camera.pitch = follow.pitch;
                redline::log::info("Fly camera (press V to land the player below it)");
            } else {
                // Put the player on the ground under the fly camera.
                sim.dropPlayerAt(camera.position.x, camera.position.z, glm::radians(180.0f - camera.yaw));
                follow.yaw = camera.yaw;
                follow.pitch = -10.0f;
                follow.snapTo(sim.player().focus());
                redline::log::info("On foot");
            }
        }

        // --- Simulation ---
        sandbox::SimInput in;
        if (!flying) {
            in.move.y = float(window.isKeyDown(redline::Key::W)) - float(window.isKeyDown(redline::Key::S));
            in.move.x = float(window.isKeyDown(redline::Key::D)) - float(window.isKeyDown(redline::Key::A));
            in.sprint = window.isKeyDown(redline::Key::LeftShift);
            in.walk = window.isKeyDown(redline::Key::LeftControl) || window.isKeyDown(redline::Key::LeftAlt);
            in.jump = window.wasKeyPressed(redline::Key::Space);
            in.toggleRagdoll = window.wasKeyPressed(redline::Key::R);
            in.dropProp = window.wasKeyPressed(redline::Key::G);
            if (opt.walk > 0) {
                in.move.y = 1.0f;
                in.walk = opt.walk == 1;
                in.sprint = opt.walk >= 3;
            }
            if (frame == opt.ragdollAt)
                in.toggleRagdoll = true;
        }
        in.blast = window.wasKeyPressed(redline::Key::B) || frame == opt.blastAt;
        in.cameraYaw = follow.yawRadians();
        const bool paused = opt.pauseAt >= 0 && frame >= opt.pauseAt;
        if (opt.pauseAt >= 0 && frame == opt.pauseAt)
            redline::log::info("Paused at frame " + std::to_string(frame));
        // Test runs (--frames) step exactly 1/60 s per frame, so they play
        // out the same however fast the machine is.
        if (!paused)
            sim.update(in, opt.frames >= 0 ? sandbox::Simulation::kStep : dt);

        // --- Cameras ---
        const float blend = sim.blend();
        if (flying) {
            camera.update(window, dt);
            if (opt.autopilot > 0.0f) {
                const glm::vec3 f = camera.forward();
                camera.position += glm::normalize(glm::vec3(f.x, 0.0f, f.z)) * opt.autopilot * dt;
            }
        } else {
            // Follow the drawn (smoothed) body, not the last physics step.
            const auto& bones = sim.playerBones();
            glm::vec3 focus = sim.player().focus();
            const glm::vec3 pelvisNow = bones[redline::physics::Pelvis].at(blend).position;
            focus += pelvisNow - bones[redline::physics::Pelvis].current.position;
            follow.update(window, paused ? 0.0f : dt, focus, sim.physics());
        }
        const glm::vec3 viewPos = flying ? camera.position : follow.position();
        const glm::vec3 viewFwd = flying ? camera.forward() : follow.forward();

        // --- Streaming: load what's near, drop what's far ---
        if (!streamingFrozen)
            streamer.update(viewPos, viewFwd);

        // --- Draw ---
        const glm::ivec2 size = window.framebufferSize();
        const float aspect = size.y > 0 ? float(size.x) / float(size.y) : 1.0f;
        const redline::CameraView view = flying
            ? redline::CameraView{camera.view(), camera.projection(aspect), camera.position}
            : redline::CameraView{follow.view(), follow.projection(aspect), follow.position()};
        renderer.shadowCenter = viewPos + glm::vec3(viewFwd.x, 0.0f, viewFwd.z) * 120.0f;
        renderer.shadowCenter.y = 20.0f;

        drawList.clear();
        drawList.push_back(world.outerGround.get());
        streamer.collectMeshes(viewPos, drawList);
        instances.clear();
        const auto& bones = sim.playerBones();
        if (humanMesh) {
            // Skin the body around the pelvis (small numbers keep it precise far from the origin).
            const glm::vec3 anchor = bones[redline::physics::Pelvis].at(blend).position;
            for (int b = 0; b < redline::physics::BoneCount; ++b) {
                const redline::physics::BoneTransform t = bones[size_t(b)].at(blend);
                boneMatrices[size_t(b)] = glm::translate(glm::mat4(1.0f), t.position - anchor) * glm::mat4_cast(t.rotation);
            }
            redline::Bounds bounds;
            redline::skinVertices(humanSkin, boneMatrices, skinnedVertices, bounds);
            humanMesh->updateVertices(skinnedVertices, bounds);
            instances.push_back({humanMesh.get(), glm::mat3(1.0f), anchor});
        } else {
            for (int b = 0; b < redline::physics::BoneCount; ++b) {
                const redline::physics::BoneTransform t = bones[size_t(b)].at(blend);
                instances.push_back({bodyMeshes[size_t(b)].get(), glm::mat3_cast(t.rotation), t.position});
            }
        }
        for (const sandbox::Simulation::Prop& p : sim.props()) {
            const redline::physics::BoneTransform t = p.motion.at(blend);
            instances.push_back({propMeshes[size_t(p.kind)].get(), glm::mat3_cast(t.rotation), t.position});
        }
        renderer.indoorVolumes.clear();
        {
            const sandbox::World& w = *world.world;
            const float reach = 260.0f, pitch = w.pitch();
            const int bx0 = int(std::floor((viewPos.x - reach - w.origin().x) / pitch));
            const int bx1 = int(std::floor((viewPos.x + reach - w.origin().x) / pitch));
            const int bz0 = int(std::floor((viewPos.z - reach - w.origin().y) / pitch));
            const int bz1 = int(std::floor((viewPos.z + reach - w.origin().y) / pitch));
            const int maxBlock = w.settings().chunksPerSide * w.settings().blocksPerChunk - 1;
            for (int bz = std::max(bz0, 0); bz <= std::min(bz1, maxBlock); ++bz)
                for (int bx = std::max(bx0, 0); bx <= std::min(bx1, maxBlock); ++bx) {
                    auto it = streetPropCache.find({bx, bz});
                    if (it == streetPropCache.end()) {
                        BlockExtras extras;
                        sandbox::streetPropsForBlock(w, bx, bz, extras.props);
                        const float k = w.settings().kerbHeight;
                        for (const sandbox::Lot& lot : w.planBlock(bx, bz).lots)
                            if (lot.shop != sandbox::ShopKind::None) {
                                redline::Bounds room;
                                room.min = {lot.x0 + 0.25f, k - 0.5f, lot.z0 + 0.25f};
                                room.max = {lot.x1 - 0.25f, k + 3.9f, lot.z1 - 0.25f};
                                extras.shopRooms.push_back(room);
                            }
                        it = streetPropCache.emplace(std::pair{bx, bz}, std::move(extras)).first;
                    }
                    for (const redline::Bounds& room : it->second.shopRooms) {
                        const glm::vec3 c = (room.min + room.max) * 0.5f;
                        if (glm::length(glm::vec2(c.x - viewPos.x, c.z - viewPos.z)) < 90.0f &&
                            renderer.indoorVolumes.size() < redline::Renderer::kMaxIndoorVolumes)
                            renderer.indoorVolumes.push_back({room});
                    }
                    for (const sandbox::StreetProp& p : it->second.props) {
                        const float range = sandbox::streetPropDrawDistance(p.kind);
                        const glm::vec3 d = p.position - viewPos;
                        if (glm::dot(d, d) > range * range)
                            continue;
                        const float c = std::cos(p.yaw), sn = std::sin(p.yaw);
                        const glm::mat3 rot{glm::vec3(c, 0, -sn), glm::vec3(0, 1, 0), glm::vec3(sn, 0, c)};
                        const float detail = sandbox::streetPropDetailDistance(p.kind);
                        const bool near = glm::dot(d, d) < detail * detail;
                        instances.push_back({(near ? streetPropMeshes : streetPropFarMeshes)[size_t(p.kind)].get(), rot, p.position});
                    }
                }
            if (streetPropCache.size() > 4000) // wandered far: forget the old streets
                streetPropCache.clear();
        }
        renderer.render(drawList, instances, view, environment, size);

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
            char mode[96];
            if (flying)
                std::snprintf(mode, sizeof mode, "fly camera %.0f m/s", double(camera.speed));
            else {
                const glm::vec3 v = sim.player().velocity();
                std::snprintf(mode, sizeof mode, "%s, %.1f m/s", sim.player().stateName(),
                              double(glm::length(glm::vec2(v.x, v.z))));
            }
            char title[400];
            std::snprintf(title, sizeof title,
                          "Redline Sandbox (%s)  |  %.0f FPS  |  %s  |  %s  |  %zu chunks (%.0f MB), %zu loading%s  |  "
                          "%.1fk triangles%s  |  %zu props",
                          apiName, fpsFrames / fpsTimer, placeName(*world.world, viewPos).c_str(), mode, st.chunksLoaded,
                          double(st.gpuMegabytes), st.queued + st.generating + st.readyToUpload,
                          streamingFrozen ? " (FROZEN)" : "", double(rs.triangles) / 1000.0, vram, sim.props().size());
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
                  placeName(*world.world, flying ? camera.position : sim.player().feet()).c_str());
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
