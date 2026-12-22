// Pictures of the signs, in the engine's own light: to look a sign over after a change.
//   LoadedDeckSigns --out <folder> [--ids a,b,c | --shape rooftop] [--seed n] [--day] [--yaw degrees]
//                   [--close metres] [--times 0,0.5] [--size 1600x900]
#include "tokyo/Signs.h"

#include <redline/Graphics.h>
#include <redline/Log.h>
#include <redline/Mesh.h>
#include <redline/MeshBuilder.h>
#include <redline/Textures.h>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <sstream>
#include <string>

using namespace deck::tokyo;

int main(int argc, char** argv)
{
    std::string out = ".", ids, shape;
    std::vector<float> times{0.0f};
    uint32_t seed = 0;
    bool day = false;
    float yaw = 0.0f, close = 0.0f;
    int width = 1600, height = 900;
    auto split = [](const std::string& s) {
        std::vector<std::string> v;
        std::istringstream in(s);
        for (std::string w; std::getline(in, w, ',');)
            v.push_back(w);
        return v;
    };
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const std::string v = i + 1 < argc ? argv[i + 1] : "";
        if (a == "--day") {
            day = true;
            continue;
        }
        ++i;
        if (a == "--out") out = v;
        else if (a == "--ids") ids = v;
        else if (a == "--shape") shape = v;
        else if (a == "--seed") seed = uint32_t(std::atoi(v.c_str()));
        else if (a == "--yaw") yaw = float(std::atof(v.c_str()));
        else if (a == "--close") close = float(std::atof(v.c_str()));
        else if (a == "--size") std::sscanf(v.c_str(), "%dx%d", &width, &height);
        else if (a == "--times") {
            times.clear();
            for (const std::string& t : split(v))
                times.push_back(float(std::atof(t.c_str())));
        }
    }

    // Which signs, in pages of rows.
    std::vector<const SignEntry*> chosen;
    if (!ids.empty()) {
        for (const std::string& id : split(ids))
            if (const SignEntry* e = findSign(id))
                chosen.push_back(e);
    } else {
        for (const SignEntry& e : signCatalogue()) {
            const char* name = e.shape == SignShape::Rooftop ? "rooftop" : e.shape == SignShape::Blade ? "blade" : e.shape == SignShape::Window ? "window" : "fascia";
            if (shape.empty() || shape == name)
                chosen.push_back(&e);
        }
        std::stable_sort(chosen.begin(), chosen.end(), [](auto* a, auto* b) { return int(a->shape) < int(b->shape); });
    }
    struct Spot { const SignEntry* sign; glm::vec2 at; };
    struct Page { std::vector<Spot> spots; glm::vec2 lo{1e9f}, hi{-1e9f}; };
    std::vector<Page> pages;
    for (size_t i = 0; i < chosen.size();) {
        const SignShape kind = chosen[i]->shape;
        const float wide = kind == SignShape::Rooftop ? 30.0f : kind == SignShape::Blade ? 15.0f : kind == SignShape::Window ? 5.0f : 16.0f;
        const float tall = wide * 0.56f;
        Page page;
        float y = 0.0f;
        while (i < chosen.size() && chosen[i]->shape == kind) {
            float x = 0.0f, row = 0.0f;
            const float gap = kind == SignShape::Rooftop ? 1.0f : kind == SignShape::Window ? 0.25f : 0.5f;
            std::vector<Spot> line;
            size_t j = i;
            for (; j < chosen.size() && chosen[j]->shape == kind && (line.empty() || x + chosen[j]->size.x < wide); ++j) {
                line.push_back({chosen[j], {x + chosen[j]->size.x * 0.5f, 0.0f}});
                x += chosen[j]->size.x + gap;
                row = std::max(row, chosen[j]->size.y);
            }
            if (!page.spots.empty() && y + row > tall)
                break;
            for (Spot& s : line) {
                s.at.y = -y - row * 0.5f;
                page.lo = glm::min(page.lo, s.at - s.sign->size * 0.5f);
                page.hi = glm::max(page.hi, s.at + s.sign->size * 0.5f);
                page.spots.push_back(s);
            }
            y += row + gap;
            i = j;
        }
        pages.push_back(page);
    }

    redline::Graphics graphics = redline::createGraphics({.title = "Signs", .width = width, .height = height, .vsync = false});
    redline::Renderer& renderer = *graphics.renderer;
    renderer.resetExposure = true;
    renderer.autoExposure = false; // the signs' own colours, page to page
    redline::TextureLibrary textures;
    renderer.setTextures(textures.build(64));

    redline::Environment env = redline::Environment::preset(day ? redline::Environment::TimeOfDay::Noon : redline::Environment::TimeOfDay::Night);
    if (!day)
        env.exposure *= 0.6f;
    for (size_t n = 0; n < pages.size(); ++n) {
        const Page& page = pages[n];
        const glm::vec2 mid = (page.lo + page.hi) * 0.5f, half = (page.hi - page.lo) * 0.5f + 0.4f;
        redline::MeshBuilder b;
        const bool roof = page.spots[0].sign->shape == SignShape::Rooftop, blade = page.spots[0].sign->shape == SignShape::Blade;
        const float wall = roof ? -4.0f : blade ? -1.2f : 0.0f;
        if (!roof || day)
            b.quad({mid.x - 60, mid.y - 40, wall}, {mid.x + 60, mid.y - 40, wall}, {mid.x + 60, mid.y + 40, wall}, {mid.x - 60, mid.y + 40, wall}, {0.13f, 0.125f, 0.12f}, redline::Material::Concrete);
        redline::neon::SignSet lit;
        for (const Spot& s : page.spots) {
            const glm::mat4 place = glm::translate(glm::mat4(1.0f), glm::vec3(s.at, 0.0f)) * glm::rotate(glm::mat4(1.0f), glm::radians(yaw), glm::vec3(0, 1, 0));
            addSignBody(b, *s.sign, place);
            for (auto& sign : placeSign(*s.sign, seed, place)) {
                sign.onHour = sign.offHour = 0.0f;
                lit.add(sign);
            }
        }
        const redline::Mesh bodies(b.data());
        const float aspect = float(width) / float(height), lens = glm::radians(30.0f);
        const float distance = close > 0.0f ? close : std::max(half.y, half.x / aspect) / std::tan(lens * 0.5f) + (roof ? 1.5f : 0.3f);
        const glm::vec3 eye(mid, distance);
        for (size_t t = 0; t < times.size(); ++t) {
            char name[64];
            std::snprintf(name, sizeof name, "/page%02d_%d.bmp", int(n), int(t));
            for (int frame = 0; frame < 45; ++frame) {
                renderer.beginFrame();
                env.time = 100.0f + times[t];
                std::vector<redline::MeshInstance> instances;
                renderer.localLights.clear();
                redline::neon::DrawContext ctx;
                ctx.viewPos = eye;
                ctx.time = env.time;
                ctx.darkness = day ? 0.0f : 1.0f;
                lit.draw(ctx, instances, renderer.localLights);
                redline::CameraView camera;
                camera.view = glm::lookAt(eye, glm::vec3(mid, 0.0f), glm::vec3(0, 1, 0));
                camera.projection = glm::perspective(lens, aspect, 0.1f, 3000.0f);
                camera.position = eye;
                if (frame == 40)
                    renderer.screenshotPath = out + name;
                renderer.render({&bodies}, instances, camera, env, graphics.window->framebufferSize());
                graphics.window->endFrame();
            }
        }
        std::string list;
        for (const Spot& s : page.spots)
            list += " " + s.sign->id;
        redline::log::info("page " + std::to_string(n) + ":" + list);
    }
    return 0;
}
