// Bay by Bay: a lot full of cars, every one in the wrong place.
//
//   BayByBay                     carry on from the last save (or begin)
//   BayByBay --new               begin again
//   BayByBay --arena             straight to the testing arena
//   BayByBay --window            in a window; --size 1600x900
//   BayByBay --script "a; b; c"  for tests and pictures: no window, no sound, runs commands
//                                (see Game::command), then quits. Also: wait N (frames), shot file.bmp
#include "Arena.h"
#include "Game.h"

#include <redline/Graphics.h>
#include <redline/Log.h>
#include <redline/Profiler.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <sstream>

#include <glm/gtc/matrix_transform.hpp>

using namespace bay;

namespace {
constexpr redline::Rgba kGold{1.0f, 0.82f, 0.30f, 1}, kWhite{1, 1, 1, 1}, kSoft{1, 1, 1, 0.62f};

// Which game: 1 the lot, 2 the arena, 0 neither.
int chooseMode(redline::Window& window, redline::Renderer& renderer, redline::OverlayCanvas& c, int bold, const redline::CameraView& view, const std::string& shot)
{
    using redline::Key;
    window.setCursorCaptured(false);
    renderer.setOverlayImage(c.imageWidth(), c.imageHeight(), c.image());
    renderer.localLights.clear();
    renderer.groundOccluders.clear();
    for (int frames = 0; window.isOpen(); ++frames) {
        const glm::vec2 size(window.framebufferSize()), mouse = window.cursorPosition();
        const float u = size.y / 900;
        const bool click = window.rawPressed(redline::input::mouse(redline::MouseButton::Left));
        int chosen = 0;
        c.begin(renderer.overlay);
        c.rect({0, 0}, size, {0.07f, 0.08f, 0.10f, 1});
        c.setFont(bold);
        c.text("BAY BY BAY", {size.x * 0.5f, 190 * u}, 84 * u, kWhite, redline::TextAlign::Center);
        const struct { const char* title; const char* a; const char* b; const char* key; redline::Rgba color; } modes[2] = {
            {"TIDY UP", "A huge lot, every vehicle in the wrong place.", "Drive them all home.", "1", {0.12f, 0.42f, 0.66f, 1}},
            {"TESTING ARENA", "Racetrack, ramps, obstacles, a work yard,", "a truck yard. Boost and trailers.", "2", {0.72f, 0.24f, 0.08f, 1}}};
        for (int k = 0; k < 2; ++k) {
            const glm::vec2 box = glm::vec2(560, 300) * u, at{size.x * 0.5f + (k ? 20 * u : -580 * u), 290 * u}, p = mouse - at;
            const bool over = p.x >= 0 && p.y >= 0 && p.x < box.x && p.y < box.y;
            c.rect(at, box, modes[k].color.withAlpha(over ? 1.0f : 0.8f));
            if (over)
                c.frame(at, box, 4 * u, kWhite);
            c.setFont(bold);
            c.text(modes[k].title, at + glm::vec2(280, 130) * u, 50 * u, kWhite, redline::TextAlign::Center);
            c.setFont(0);
            c.text(modes[k].a, at + glm::vec2(280, 186) * u, 24 * u, kWhite, redline::TextAlign::Center);
            c.text(modes[k].b, at + glm::vec2(280, 218) * u, 24 * u, kWhite, redline::TextAlign::Center);
            if ((over && click) || window.wasKeyPressed(k ? Key::Num2 : Key::Num1) || window.rawPressed(redline::input::pad(k ? redline::input::PadB : redline::input::PadA)))
                chosen = k + 1;
        }
        c.setFont(0);
        c.text("Click one, or press 1 or 2 (A or B on a gamepad).   Esc quits", {size.x * 0.5f, 670 * u}, 24 * u, kSoft, redline::TextAlign::Center);
        if (!shot.empty() && frames == 8)
            renderer.screenshotPath = shot;
        renderer.render({}, {}, view, redline::Environment{}, window.framebufferSize());
        window.endFrame();
        if (chosen)
            return chosen;
        if (window.wasKeyPressed(Key::Escape) || (!shot.empty() && frames > 12))
            return 0;
    }
    return 0;
}

bool finished(const Game& g) { return g.quitting() || g.toMenu(); }
bool finished(const Arena& g) { return g.quitting() || g.toMenu(); }

// Runs one game until it ends (true: back to the menu).
template <class G>
bool play(G& game, redline::Graphics& gfx, const Options& o, const std::string& script, int& failed);
} // namespace

int main(int argc, char** argv)
{
    Options o;
    std::string script, menuShot;
    int width = 1600, height = 900;
    bool windowed = false;
    int mode = 0;
    o.savePath = (std::filesystem::absolute(argv[0]).parent_path() / "saves" / "lot.txt").string();
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const char* v = i + 1 < argc ? argv[i + 1] : "";
        if (a == "--new") o.fresh = true;
        else if (a == "--arena") mode = 2;
        else if (a == "--menu-shot") menuShot = v, ++i;
        else if (a == "--window") windowed = true;
        else if (a == "--mute") o.mute = true;
        else if (a == "--save") o.savePath = v, ++i;
        else if (a == "--script") script = v, o.script = o.mute = true, ++i;
        else if (a == "--size") std::sscanf(v, "%dx%d", &width, &height), windowed = true, ++i;
    }
    redline::Graphics gfx = redline::createGraphics({.title = "Bay by Bay", .width = width, .height = height, .vsync = !o.script, .visible = !o.script});
    redline::Renderer& renderer = *gfx.renderer;
    if (!windowed && !o.script)
        gfx.window->setWindowMode(redline::WindowMode::Borderless, 0, 0);
    redline::TextureLibrary textures;
    const SignSheet sheet = SignSheet::add(textures);
    const std::vector<int> layers = arenaTextures(textures);
    renderer.setTextures(textures.build(2048));
    renderer.shadowDistance = 260;
    if (renderer.dlssSupported)
        renderer.dlssMode = 1; // drawn at full size, with the best edges

    double last = gfx.window->time();
    redline::physics::initializePhysics(); // (the vehicles' shapes are made before there is a world)
    Fleet fleet;
    redline::OverlayCanvas c;
    c.loadFont(redline::assetPath("fonts/barlow/Barlow-SemiBold.ttf"));
    const int bold = std::max(0, c.addFont(redline::assetPath("fonts/archivoblack/ArchivoBlack-Regular.ttf"), {22, 40, 72}));
    renderer.setOverlayImage(c.imageWidth(), c.imageHeight(), c.image());
    redline::CameraView view; // (a real one: an empty one leaves rubbish in the anti-aliasing's memory for good)
    view.position = {0, 50, 0};
    view.view = glm::lookAt(view.position, glm::vec3(0, 50.2f, 1), glm::vec3(0, 1, 0));
    view.projection = glm::perspective(1.0f, 16.0f / 9.0f, 0.1f, 2500.0f);
    for (bool done = false; !done && gfx.window->isOpen();) {
        done = fleet.load();
        const glm::vec2 size(gfx.window->framebufferSize());
        const float u = size.y / 900;
        c.begin(renderer.overlay);
        c.rect({0, 0}, size, {0.07f, 0.08f, 0.10f, 1});
        c.setFont(bold);
        c.text("BAY BY BAY", {size.x * 0.5f, size.y * 0.45f}, 72 * u, {1, 1, 1, 1}, redline::TextAlign::Center);
        c.setFont(0);
        c.text(fleet.loadingName(), {size.x * 0.5f, size.y * 0.62f}, 24 * u, {1, 1, 1, 0.6f}, redline::TextAlign::Center);
        c.rect({size.x * 0.3f, size.y * 0.55f}, {size.x * 0.4f, 8 * u}, {1, 1, 1, 0.15f});
        c.rect({size.x * 0.3f, size.y * 0.55f}, {size.x * 0.4f * fleet.progress(), 8 * u}, {1.0f, 0.82f, 0.30f, 1});
        renderer.render({}, {}, view, redline::Environment{}, gfx.window->framebufferSize());
        gfx.window->endFrame();
    }
    if (!gfx.window->isOpen())
        return 0;
    char line[240];
    std::snprintf(line, sizeof line, "bay: %zu vehicles loaded in %.1f s", fleet.models().size(), gfx.window->time() - last);
    redline::log::info(line);
    if (fleet.models().empty()) {
        redline::log::error("bay: no vehicles found under assets/vehicles");
        return 1;
    }

    int failed = 0;
    if (!mode)
        mode = o.script && menuShot.empty() ? 1 : chooseMode(*gfx.window, renderer, c, bold, view, menuShot);
    while (mode) {
        bool again = false;
        renderer.resetExposure = true;
        renderer.shadowDistance = mode == 1 ? 120.0f : 260.0f; // (the lot has every vehicle in view at once)
        if (mode == 1) {
            Game game(*gfx.window, renderer, sheet, fleet, o);
            again = play(game, gfx, o, script, failed);
            o.fresh = false;
        } else {
            Arena game(*gfx.window, renderer, layers, fleet, o);
            again = play(game, gfx, o, script, failed);
        }
        mode = again ? chooseMode(*gfx.window, renderer, c, bold, view, "") : 0;
    }
    return failed ? 2 : 0;
}

namespace {
template <class G>
bool play(G& game, redline::Graphics& gfx, const Options& o, const std::string& script, int& failed)
{
    redline::Renderer& renderer = *gfx.renderer;
    char line[240];
    std::vector<std::string> steps;
    std::istringstream s(script);
    for (std::string w; std::getline(s, w, ';');) {
        const size_t a = w.find_first_not_of(" \n\r\t"), b = w.find_last_not_of(" \n\r\t");
        if (a != std::string::npos)
            steps.push_back(w.substr(a, b - a + 1));
    }
    size_t step = 0;
    int wait = o.script ? 5 : 0;
    double total = 0, slowest = 0;
    int frames = 0;
    double last = gfx.window->time();
    while (gfx.window->isOpen() && !finished(game)) {
        redline::profile::beginFrame();
        const double now = gfx.window->time();
        const float dt = o.script ? 1.0f / 60.0f : float(now - last);
        if (++frames > 120) {
            total += now - last;
            slowest = std::max(slowest, now - last);
        }
        last = now;
        if (o.script) {
            while (wait == 0 && step < steps.size()) {
                const std::string& w = steps[step++];
                if (w.rfind("wait ", 0) == 0)
                    wait = std::atoi(w.c_str() + 5);
                else if (w.rfind("shot ", 0) == 0) {
                    renderer.screenshotPath = w.substr(5);
                    wait = 2;
                } else if (w.rfind("dlss ", 0) == 0) {
                    renderer.dlssMode = std::atoi(w.c_str() + 5);
                } else if (w == "stats") {
                    const auto& r = renderer.stats();
                    std::snprintf(line, sizeof line, "bay: graphics card %.1f ms, %zu triangles, %zu draws, %.0f MB video memory", double(r.gpuFrameMs), size_t(r.triangles), size_t(r.drawCalls), double(r.gpuMemoryMB));
                    redline::log::info(line);
                } else if (!game.command(w)) {
                    redline::log::error("bay: no such command, or nothing to do it to: " + w);
                    ++failed;
                }
            }
            if (wait == 0 && step >= steps.size())
                break;
            wait = std::max(0, wait - 1);
        }
        {
            redline::profile::Scope t("game");
            game.frame(dt);
        }
        redline::profile::Scope t("present");
        gfx.window->endFrame();
    }
    if (!o.script)
        game.save();
    std::snprintf(line, sizeof line, "bay: %d frames, %.1f ms each on average, slowest %.1f", frames, frames > 120 ? total * 1000 / (frames - 120) : 0.0, slowest * 1000);
    redline::log::info(line);
    return game.toMenu() && gfx.window->isOpen();
}
} // namespace
