// Farwake: find a ship, leave the planet, keep going.
//
//   Farwake                     carry on from the last save (or begin)
//   Farwake --new               begin again (the old save is kept beside it, as save.txt.before)
//   Farwake --save file         use this save file
//   Farwake --window            in a window; --size 1600x900
//   Farwake --script "a; b; c"  for tests and pictures: runs commands (see Game::command) and quits.
//                               Also: wait N (frames), settle, shot file.bmp
#include "Game.h"

#include <redline/Graphics.h>
#include <redline/Log.h>

#include <cstdio>
#include <cstdlib>
#include <sstream>

using namespace farwake;

int main(int argc, char** argv)
{
    Options o;
    int width = 1600, height = 900;
    bool windowed = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const char* v = i + 1 < argc ? argv[i + 1] : "";
        if (a == "--new") o.fresh = true;
        else if (a == "--window") windowed = true;
        else if (a == "--mute") o.mute = true;
        else if (a == "--save") o.savePath = v, ++i;
        else if (a == "--script") o.script = v, ++i;
        else if (a == "--size") std::sscanf(v, "%dx%d", &width, &height), windowed = true, ++i;
    }
    const bool script = !o.script.empty();
    redline::Graphics gfx = redline::createGraphics({.title = "Farwake", .width = width, .height = height, .vsync = !script});
    redline::Renderer& renderer = *gfx.renderer;
    if (!windowed && !script)
        gfx.window->setWindowMode(redline::WindowMode::Borderless, 0, 0);
    redline::TextureLibrary textures;
    const Look look = Look::add(textures);
    renderer.setTextures(textures.build(1024));
    renderer.volumetricClouds = false;
    renderer.volumetricSun = renderer.volumetricLamps = 0;
    renderer.lensEffects = false; // rings and streaks off every lamp: too much, with this many things that glow
    renderer.shadowDistance = 500;
    if (renderer.dlssSupported)
        renderer.dlssMode = 0;

    Game game(*gfx.window, renderer, look, o);
    std::vector<std::string> steps;
    {
        std::istringstream s(o.script);
        for (std::string w; std::getline(s, w, ';');) {
            const size_t a = w.find_first_not_of(" \n\r\t"), b = w.find_last_not_of(" \n\r\t");
            if (a != std::string::npos)
                steps.push_back(w.substr(a, b - a + 1));
        }
    }
    size_t step = 0;
    int wait = script ? 5 : 0;
    double last = gfx.window->time(), slowest = 0, total = 0;
    int frames = 0;
    while (gfx.window->isOpen() && !game.quitting()) {
        const double now = gfx.window->time();
        const float dt = script ? 1.0f / 60.0f : float(now - last);
        if (frames++ > 200) { // past loading
            slowest = std::max(slowest, now - last);
            total += now - last;
        }
        last = now;
        if (script) {
            while (wait == 0 && step < steps.size()) {
                const std::string& w = steps[step++];
                if (w.rfind("wait ", 0) == 0)
                    wait = std::atoi(w.c_str() + 5);
                else if (w == "settle") {
                    if (!game.settled()) {
                        --step;
                        wait = 2;
                    }
                } else if (w.rfind("shot ", 0) == 0) {
                    renderer.screenshotPath = w.substr(5);
                    wait = 2;
                } else if (!game.command(w))
                    redline::log::error("farwake: no such command, or nothing to do it to: " + w);
            }
            if (wait == 0 && step >= steps.size())
                break;
            wait = std::max(0, wait - 1);
        }
        game.frame(dt);
        gfx.window->endFrame();
    }
    if (!script)
        game.saveNow();
    char line[240];
    const auto& s = renderer.stats();
    std::snprintf(line, sizeof line, "farwake: graphics card %.1f ms, whole frame %.1f ms on average, slowest %.1f, %zu triangles", double(s.gpuFrameMs), frames > 201 ? total * 1000 / (frames - 201) : 0.0, slowest * 1000, size_t(s.triangles));
    redline::log::info(line);
    return 0;
}
