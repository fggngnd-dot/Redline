// Close-up pictures of the hands of people holding things: umbrellas, the
// whisky tray, and the wheel of every vehicle. No window, no sound.
//
//   HoldProbe <dir> [picture ...]    all of them, or the ones whose name starts so

#include "Core.h"
#include "Geo.h"
#include "Look.h"
#include "People.h"
#include "ship/Gestures.h"
#include "tokyo/City.h"
#include "tokyo/Drivers.h"

#include "HumanDetail.h"

#include <redline/Graphics.h>
#include <redline/MeshBuilder.h>
#include <redline/Window.h>

#include <cstdio>
#include <functional>
#include <string>
#include <vector>

using namespace deck;
using namespace deck::tokyo;

int main(int argc, char** argv)
{
    if (argc < 2) {
        std::printf("HoldProbe <dir> [picture ...]\n");
        return 2;
    }
    redline::Graphics graphics = redline::createGraphics({.title = "HoldProbe", .width = 1200, .height = 900, .vsync = false, .visible = false});
    redline::Renderer& renderer = *graphics.renderer;
    renderer.shadowDistance = 30.0f;
    renderer.lensEffects = false;
    redline::TextureLibrary textures;
    registerLook(textures);
    registerFinishes(textures);
    People::registerTextures(textures);
    Garage garage;
    People people;
    if (!garage.load(textures) || !people.load())
        return 1;
    renderer.setTextures(textures.build(2048));
    garage.upload();
    people.upload();
    redline::MeshBuilder ground;
    ground.texture = finishes().paving;
    ground.quadXZ(-40, -40, 40, 40, 0.0f, glm::vec3(1.0f), redline::Material::Concrete);
    const redline::Mesh floor(ground.data());

    struct Picture { std::string name; glm::vec3 from, to; float fov; std::function<void(const Stage&, const glm::vec3&, float)> scene; };
    std::vector<Picture> all;
    const std::pair<const char*, Dress> walkers[] = {{"suit", Dress::SuitGrey}, {"oldman", Dress::OldMan}, {"office", Dress::OfficeLady}, {"labourer", Dress::Labourer}};
    for (const auto& [name, dress] : walkers) {
        auto scene = [&people, d = dress](const Stage& s, const glm::vec3& eye, float t) {
            Person p;
            p.dress = d, p.umbrella = true, p.seed = 3, p.speed = 1.2f, p.phase = 1.0f;
            people.draw(s, p, eye, t);
        };
        all.push_back({std::string("umbrella-") + name + "-front", {-0.45f, 1.45f, 1.5f}, {-0.12f, 1.25f, 0.25f}, 30.0f, scene});
        all.push_back({std::string("umbrella-") + name + "-side", {-1.5f, 1.45f, 0.75f}, {-0.12f, 1.25f, 0.25f}, 30.0f, scene});
    }
    Geo salver;
    salver.turned({0, 0, 0}, {{0.0f, 0.0f}, {0.095f, 0.0f}, {0.122f, 0.012f}, {0.130f, 0.014f}, {0.130f, 0.017f}, {0.120f, 0.016f}, {0.095f, 0.005f}, {0.0f, 0.005f}}, metal({0.90f, 0.89f, 0.86f}, 0.42f), 40);
    const redline::Mesh tray(salver.data());
    for (const auto& [name, act] : {std::pair{"carry", &gesture::carry}, std::pair{"offer", &gesture::offer}})
        for (const auto& [view, from] : {std::pair{"-front", glm::vec3(-0.35f, 1.15f, 1.25f)}, std::pair{"-side", glm::vec3(-1.25f, 1.05f, 0.35f)}, std::pair{"-above", glm::vec3(-0.35f, 1.75f, 0.95f)}})
            all.push_back({std::string("tray-") + name + view, from, {-0.2f, 1.05f, 0.30f}, 28.0f, [&people, &tray, a = act](const Stage& s, const glm::vec3& eye, float t) {
                               Person p;
                               p.dress = Dress::CroupierLady, p.act = a, p.how = 1.0f;
                               p.hands.right.from = p.hands.right.to = redline::anim::Grip::Open;
                               people.draw(s, p, eye, t);
                               s.put(&tray, p.hand + glm::vec3(0.015f, 0.038f, 0.085f)); // as Company::draw has it
                           }});
    for (int m = 0; m < 9; ++m) { // as Traffic and Wheel seat them, without the bodywork
        const Garage::Spec& sp = Garage::spec(Model(m));
        if (sp.steering == glm::vec3(0.0f))
            continue;
        for (float turn : {0.0f, 0.12f})
            for (float side : {1.0f, -1.0f}) {
                const glm::vec3 to = glm::mix(sp.steering, sp.driver, 0.25f) + glm::vec3(0, 0.05f, 0);
                all.push_back({std::string(sp.name) + (turn > 0.0f ? "-turn" : "-ahead") + (side > 0.0f ? "-left" : "-right"), to + glm::vec3(side * 1.15f, 0.65f, 0.35f), to, 42.0f,
                               [&, sp, m, turn](const Stage& s, const glm::vec3& eye, float t) {
                                   Motion motion;
                                   motion.steer = turn;
                                   std::vector<redline::MeshInstance> car;
                                   garage.draw(Model(m), motion, eye, t, 0.0f, car, *s.lights);
                                   for (const auto& i : car) // the wheel turns about its own middle: nothing else sits there
                                       if (glm::distance(glm::vec3(i.position), sp.steering) < 0.01f || Model(m) == Model::Scooter || Model(m) == Model::Launch)
                                           s.out->push_back(i);
                                   Person p;
                                   p.dress = Dress::SuitOld, p.stance = Stance::Sit, p.seat = sp.driver.y - 0.09f, p.at = {sp.driver.x, 0.0f, sp.driver.z + (Model(m) == Model::Launch ? 0.07f : 0.0f)}, p.seed = 11;
                                   p.hold = atTheWheel(Model(m), turn);
                                   people.draw(s, p, eye, t);
                               }});
            }
    }

    redline::Environment env = redline::Environment::forSun(glm::normalize(glm::vec3(0.3f, 0.75f, 0.6f)), glm::normalize(glm::vec3(0.3f, 0.6f, 0.5f)));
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
    }
    std::printf("%d pictures\n", taken);
    return taken ? 0 : 1;
}
