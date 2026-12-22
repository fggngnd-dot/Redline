// Pictures of the street's people and animals on a bare pavement, close up, to
// look them over after a change. No window appears and nothing makes a sound.
//
//   StreetProbe <dir> [picture ...]    all of them, or the ones whose name starts so

#include "Core.h"
#include "Look.h"
#include "tokyo/Beasts.h"
#include "tokyo/Cast.h"
#include "tokyo/City.h"

#include "HumanDetail.h"

#include <redline/Graphics.h>
#include <redline/Log.h>
#include <redline/MeshBuilder.h>
#include <redline/Window.h>

#include <cstdio>
#include <functional>
#include <string>
#include <vector>

using namespace deck;
using namespace deck::tokyo;

namespace {
struct Picture {
    std::string name;
    glm::vec3 from, to;
    float fov = 30.0f;
    std::function<void(const Stage&, const glm::vec3& eye, float t)> scene;
};
Beasts::Cat cat(Beasts::Coat c, float x, float z, float yaw)
{
    Beasts::Cat k;
    k.coat = c, k.at = {x, 0, z}, k.yaw = yaw;
    return k;
}
} // namespace

int main(int argc, char** argv)
{
    if (argc < 2) {
        std::printf("StreetProbe <dir> [picture ...]\n");
        return 2;
    }
    redline::Graphics graphics = redline::createGraphics({.title = "StreetProbe", .width = 1400, .height = 900, .vsync = false, .visible = false});
    redline::Renderer& renderer = *graphics.renderer;
    renderer.shadowDistance = 30.0f;
    renderer.lensEffects = false;
    redline::TextureLibrary textures;
    registerLook(textures);
    registerFinishes(textures);
    Cast::registerTextures(textures);
    sandbox::registerHumanTextures(textures);
    Beasts beasts;
    beasts.load();
    Cast cast;
    if (!cast.load())
        return 1;
    renderer.setTextures(textures.build(2048));
    beasts.upload();
    cast.upload();
    redline::MeshBuilder ground;
    ground.texture = finishes().paving;
    ground.quadXZ(-40, -40, 40, 40, 0.0f, glm::vec3(1.0f), redline::Material::Concrete);
    const redline::Mesh floor(ground.data());

    using Coat = Beasts::Coat;
    using Pose = Beasts::Pose;
    std::vector<Picture> all;
    const Coat coats[] = {Coat::Calico, Coat::Kijitora, Coat::Chatora, Coat::Tuxedo};
    const char* names[] = {"calico", "kijitora", "chatora", "tuxedo"};
    for (int i = 0; i < 4; ++i)
        for (Pose p : {Pose::Stand, Pose::Sit, Pose::Loaf}) {
            auto scene = [&beasts, c = coats[i], p](const Stage& s, const glm::vec3& eye, float t) {
                Beasts::Cat k = cat(c, 0, 0, 0.0f);
                k.pose = p;
                for (int n = 0; n < 90; ++n)
                    k.step(1.0f / 30.0f, 0, 0);
                beasts.draw(s, k, eye, t);
            };
            const std::string n = std::string("cat-") + names[i] + (p == Pose::Stand ? "-stand" : p == Pose::Sit ? "-sit" : "-loaf");
            all.push_back({n, {0.95f, 0.42f, 0.85f}, {0, 0.15f, 0.02f}, 24.0f, scene});
            if (i < 1 || p == Pose::Sit)
                all.push_back({n + "-face", {0.10f, 0.32f, 0.85f}, {0, p == Pose::Loaf ? 0.17f : 0.27f, 0.15f}, 16.0f, scene});
        }
    for (float v : {0.7f, 2.0f, 5.0f})
        all.push_back({"cat-move-" + std::to_string(int(v)), {2.1f, 0.40f, 0.0f}, {0, 0.14f, 0}, 38.0f, [&beasts, v](const Stage& s, const glm::vec3& eye, float t) {
                           for (int n = 0; n < 4; ++n) {
                               Beasts::Cat k = cat(Beasts::Coat(n), -0.25f, (float(n) - 1.5f) * 0.62f, 0.0f);
                               k.tail = v < 3.0f && n == 0 ? 1.0f : 0.0f;
                               for (int j = 0; j < 60; ++j)
                                   k.step(0.03f, 0, v);
                               k.phase = float(n) * 0.25f + 0.1f;
                               beasts.draw(s, k, eye, t);
                           }
                       }});
    all.push_back({"cat-eat", {0.8f, 0.45f, 0.9f}, {0, 0.1f, 0.1f}, 26.0f, [&beasts](const Stage& s, const glm::vec3& eye, float t) {
                       Beasts::Cat k = cat(Beasts::Coat::Calico, 0, 0, 0.0f);
                       k.pose = Pose::Loaf;
                       k.eat = 1.0f;
                       for (int n = 0; n < 90; ++n)
                           k.step(1.0f / 30.0f, 0, 0);
                       beasts.draw(s, k, eye, t);
                   }});
    auto rats = [&beasts](float v, float up) {
        return [&beasts, v, up](const Stage& s, const glm::vec3& eye, float t) {
            for (int n = 0; n < 3; ++n) {
                Beasts::Rat r;
                r.at = {-0.06f, 0, (float(n) - 1.0f) * 0.34f};
                r.speed = v, r.phase = float(n) * 0.33f, r.up = n == 1 ? up : 0.0f, r.seed = uint32_t(n * 17);
                beasts.draw(s, r, eye, t);
            }
        };
    };
    all.push_back({"rat-still", {0.75f, 0.28f, 0.45f}, {0, 0.03f, 0.0f}, 34.0f, rats(0, 1)});
    all.push_back({"rat-run", {0.80f, 0.20f, 0.0f}, {0, 0.03f, 0.0f}, 60.0f, rats(2.4f, 0)});
    all.push_back({"rat-face", {0.16f, 0.12f, 0.40f}, {0, 0.035f, 0.02f}, 30.0f, [&beasts](const Stage& s, const glm::vec3& eye, float t) { beasts.draw(s, Beasts::Rat{}, eye, t); }});

    // The people: whole, from the front, the side and behind, and their hands.
    const char* roles[] = {"guitarist", "flowers", "clappers", "lantern", "rider", "tourist", "touristlady", "drunk1", "drunk2", "ivynavy", "ivykhaki", "ivyolive", "ivygirl", "ivyscarf", "police"};
    const char* acts[] = {"idle", "perform", "talk", "listen", "offer", "look", "point", "bow", "cower"};
    for (size_t i = 0; i < std::size(roles); ++i)
        for (size_t k = 0; k <= std::size(acts); ++k) {
            const bool walks = k == std::size(acts);
            auto scene = [&cast, i, k, walks](const Stage& s, const glm::vec3& eye, float t) {
                Actor a;
                a.role = Role(i), a.last = a.act = walks ? Act::Idle : Act(k), a.seed = 4;
                a.speed = walks || a.role == Role::NoodleRider ? 1.4f : 0.0f, a.phase = walks ? 1.2f : 0.15f, a.strike = 0.62f;
                cast.draw(s, a, eye, t, 1.0f);
            };
            const std::string n = std::string(roles[i]) + "-" + (walks ? "walk" : acts[k]);
            all.push_back({n + "-front", {0.9f, 1.35f, 3.1f}, {0, 0.93f, 0.1f}, 34.0f, scene});
            all.push_back({n + "-side", {3.0f, 1.45f, 0.9f}, {0, 0.93f, 0.1f}, 34.0f, scene});
            all.push_back({n + "-other", {-3.0f, 1.45f, 0.9f}, {0, 0.93f, 0.1f}, 34.0f, scene});
            all.push_back({n + "-back", {-1.4f, 1.55f, -2.8f}, {0, 0.93f, 0.0f}, 34.0f, scene});
            all.push_back({n + "-close", {0.35f, 1.45f, 1.7f}, {0, 1.22f, 0.15f}, 30.0f, scene});
            all.push_back({n + "-head", {0.45f, 1.55f, 0.95f}, {0, 1.48f, 0.05f}, 24.0f, scene});
        }

    redline::Environment env = redline::Environment::forSun(glm::normalize(glm::vec3(0.5f, 0.75f, 0.45f)), glm::normalize(glm::vec3(0.5f, 0.6f, 0.3f)));
    env.cloudCover = 0.3f;
    const std::vector<const redline::Mesh*> meshes{&floor};
    std::vector<redline::MeshInstance> out;
    int taken = 0;
    for (const Picture& p : all) {
        bool wanted = argc == 2;
        for (int i = 2; i < argc; ++i)
            wanted = wanted || p.name.rfind(argv[i], 0) == 0;
        if (!wanted)
            continue;
        renderer.resetExposure = true;
        for (int f = 0; f < 26; ++f) {
            renderer.beginFrame();
            out.clear();
            renderer.localLights.clear();
            Stage s;
            s.out = &out, s.lights = &renderer.localLights, s.bones = &renderer.bonePalette;
            p.scene(s, p.from, 1.0f);
            redline::CameraView camera;
            const glm::ivec2 size = graphics.window->framebufferSize();
            camera.view = glm::lookAt(p.from, p.to, glm::vec3(0, 1, 0));
            camera.projection = glm::perspective(radians(p.fov), float(size.x) / float(size.y), 0.03f, 500.0f);
            camera.position = p.from;
            env.time = float(f) / 60.0f;
            if (f == 23)
                renderer.screenshotPath = std::string(argv[1]) + "/" + p.name + ".bmp";
            renderer.render(meshes, out, camera, env, size);
            graphics.window->endFrame();
        }
        ++taken;
        if (const float miss = cast.worstMiss(); miss > 0.005f)
            std::printf("%s: a hand is %.0f mm short\n", p.name.c_str(), double(miss) * 1000.0);
    }
    std::printf("%d pictures\n", taken);
    return taken ? 0 : 1;
}
