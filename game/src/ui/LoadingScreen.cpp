#include "ui/LoadingScreen.h"

#include "ui/Logo.h"

#include <redline/Log.h>
#include <redline/Mesh.h>
#include <redline/ProcessMemory.h>
#include <redline/Renderer.h>
#include <redline/Textures.h>
#include <redline/Window.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <glm/gtc/matrix_transform.hpp>

namespace sandbox::ui {

using Clock = std::chrono::steady_clock;

LoadingScreen::LoadingScreen(redline::Window& window, redline::Renderer& renderer, bool shown)
    : m_window(window), m_renderer(renderer), m_shownOnScreen(shown), m_start(Clock::now()),
      m_lastDraw(Clock::now() - std::chrono::seconds(1))
{
    if (!m_shownOnScreen)
        return;
    // Font 0 only: it sits in the same place in every HUD canvas's image, so
    // the image the HUD sets later still has it where this canvas expects.
    m_fontReady = m_canvas.loadFont(redline::assetPath("fonts/bebasneue/BebasNeue-Regular.ttf"));
    m_renderer.setOverlayImage(m_canvas.imageWidth(), m_canvas.imageHeight(), m_canvas.image());
}

double LoadingScreen::seconds() const { return std::chrono::duration<double>(Clock::now() - m_start).count(); }

void LoadingScreen::stage(const std::string& what, float progress)
{
    // Meshes made in this stage count under it in the video memory breakdown, unless tagged (redline::MeshKind).
    std::string kind = "loading: " + what;
    for (char& c : kind)
        c = char(std::tolower(static_cast<unsigned char>(c)));
    redline::setDefaultMeshKind(what == "Ready" ? "other" : redline::internKind(kind));
    if (!m_active)
        return;
    m_what = what;
    m_progress = std::clamp(progress, m_progress, 1.0f);
    // RAM now and at its highest so far: which stage of the start-up makes the peak.
    const redline::ProcessMemory pm = redline::processMemory();
    char note[160];
    std::snprintf(note, sizeof(note), " (%d%%, %.1f s in, RAM %.0f MB, peak %.0f)", int(m_progress * 100.0f + 0.5f), seconds(),
                  pm.ramMB, pm.peakRamMB);
    redline::log::info("Loading: " + what + note);
    draw();
}

void LoadingScreen::during(float fraction, float upTo)
{
    if (!m_active)
        return;
    const auto now = Clock::now();
    // ~30 a second, but never more than a tenth of the time on drawing it.
    const double gapMs = std::max(33.0, m_drawMs * 10.0);
    if (std::chrono::duration<double, std::milli>(now - m_lastDraw).count() < gapMs)
        return;
    const float base = m_progress;
    const float shown = base + (std::max(upTo, base) - base) * std::clamp(fraction, 0.0f, 1.0f);
    const float keep = m_progress;
    m_progress = shown;
    draw();
    m_progress = keep;
}

void LoadingScreen::finish()
{
    if (!m_active)
        return;
    m_active = false;
    // DLSS sets itself up on its first frame (seconds, the first launch after an update: NGX getting its kernels
    // ready). A shown loading screen has drawn DLSS frames since the settings came in; a hidden one (test runs)
    // draws one now, so a test run's first game frame is like a player's.
    if (!m_shownOnScreen && m_renderer.dlssMode > 0 && m_renderer.dlssSupported && m_window.isOpen()) {
        const glm::ivec2 size = m_window.framebufferSize();
        if (size.x > 0 && size.y > 0) {
            const auto t0 = Clock::now();
            redline::CameraView view;
            view.projection = glm::perspective(glm::radians(60.0f), float(size.x) / float(size.y), 0.1f, 1000.0f);
            const bool gameFrames = m_renderer.gameFrames;
            m_renderer.gameFrames = false;
            m_renderer.render({}, {}, view, redline::Environment{}, size);
            m_renderer.gameFrames = gameFrames;
            m_window.endFrame();
            m_slowestDrawMs = std::max(m_slowestDrawMs, std::chrono::duration<double, std::milli>(Clock::now() - t0).count());
        }
    }
    if (m_slowestDrawMs > 500.0) {
        char line[128];
        std::snprintf(line, sizeof line, "Loading: the slowest loading frame took %.0f ms (DLSS or the driver getting ready)", m_slowestDrawMs);
        redline::log::info(line);
    }
    // The game's first few frames still show this screen (cover()): the first one can take seconds after an
    // update, while the graphics driver gets its new shaders ready, and a frozen picture of the street reads as
    // a hang where a loading screen at 100% doesn't.
    m_coverFrames = m_shownOnScreen ? kCoverFrames : 0;
    if (m_shownOnScreen)
        m_renderer.overlay.clear();
    const redline::ProcessMemory pm = redline::processMemory();
    char ram[96];
    std::snprintf(ram, sizeof(ram), " (RAM %.0f MB, peak %.0f)", pm.ramMB, pm.peakRamMB);
    redline::log::info("Loading: done in " + std::to_string(int(seconds() + 0.5)) + " s" + ram);
}

void LoadingScreen::cover()
{
    if (m_coverFrames <= 0)
        return;
    const glm::ivec2 size = m_window.framebufferSize();
    if (size.x <= 0 || size.y <= 0)
        return;
    m_what = "Getting the graphics card ready";
    m_shown = 1.0f;
    m_coverStart = Clock::now();
    paint(size);
}

void LoadingScreen::covered()
{
    if (m_coverFrames <= 0)
        return;
    const double ms = std::chrono::duration<double, std::milli>(Clock::now() - m_coverStart).count();
    m_coverMs += ms;
    if (--m_coverFrames == 0 || ms < 100.0) {
        m_coverFrames = 0; // a quick one: the card is ready, the game shows from the next frame
        char line[128];
        std::snprintf(line, sizeof line, "Loading: first frames drawn behind the loading screen in %.0f ms", m_coverMs);
        redline::log::info(line);
    }
}

void LoadingScreen::draw()
{
    m_lastDraw = Clock::now();
    if (!m_shownOnScreen || !m_window.isOpen())
        return;
    const glm::ivec2 size = m_window.framebufferSize();
    if (size.x <= 0 || size.y <= 0) {
        m_window.endFrame(); // minimised: still answer Windows
        return;
    }
    m_shown = m_progress;
    paint(size);
    // An empty world behind it: just the overlay on a cleared frame.
    redline::CameraView view;
    const glm::vec2 s(size);
    view.projection = glm::perspective(glm::radians(60.0f), s.x / s.y, 0.1f, 1000.0f);
    redline::Environment env;
    const bool gameFrames = m_renderer.gameFrames;
    m_renderer.gameFrames = false; // no frame generation while loading
    m_renderer.render({}, {}, view, env, size);
    m_renderer.gameFrames = gameFrames;
    m_window.endFrame();
    m_drawMs = std::chrono::duration<double, std::milli>(Clock::now() - m_lastDraw).count();
    m_slowestDrawMs = std::max(m_slowestDrawMs, m_drawMs);
}

void LoadingScreen::paint(glm::ivec2 size)
{
    using redline::Rgba;
    const glm::vec2 s(size);
    const float u = s.y / 1080.0f; // design at 1080p, scale to the window
    m_canvas.begin(m_renderer.overlay);
    m_canvas.verticalGradient({0.0f, 0.0f}, s, Rgba{0.05f, 0.05f, 0.06f, 1.0f}, Rgba{0.01f, 0.01f, 0.012f, 1.0f});
    const float logoH = 120.0f * u;
    LogoStyle logo;
    logo.height = logoH;
    logo.position = {(s.x - logoWidth(logoH)) * 0.5f, s.y * 0.36f - logoH};
    drawLogo(m_canvas, logo);
    drawTachometer(m_canvas, {s.x * 0.5f, s.y * 0.62f}, 70.0f * u, m_shown, 1.0f);
    if (m_fontReady) {
        m_canvas.text(m_what, {s.x * 0.5f, s.y * 0.62f + 130.0f * u}, 34.0f * u, Rgba{0.85f, 0.85f, 0.88f, 1.0f},
                      redline::TextAlign::Center);
        m_canvas.text(std::to_string(int(m_shown * 100.0f + 0.5f)) + "%", {s.x * 0.5f, s.y * 0.62f + 175.0f * u}, 26.0f * u,
                      Rgba{0.55f, 0.55f, 0.6f, 1.0f}, redline::TextAlign::Center);
    }
}

} // namespace sandbox::ui
