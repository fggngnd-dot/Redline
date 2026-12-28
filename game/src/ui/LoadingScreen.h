#pragma once
// The loading screen: shown from the moment the window opens until the world
// is ready, so starting the game never looks frozen. Each stage of the start
// (textures, the world, the people, the cars, the area around Teo...) calls
// show(), which draws one frame (the REDLINE logo, a tachometer whose needle
// climbs with the progress, what is loading) and lets Windows know the window
// is alive (its messages are handled, so it never reads "not responding").
//
// Long waits that loop (the streamer's area preload) call show() as they go;
// it draws at most ~30 times a second, so calling it often costs nothing.

#include <redline/Overlay.h>

#include <glm/vec2.hpp>

#include <chrono>
#include <string>

namespace redline {
class Window;
class Renderer;
} // namespace redline

namespace sandbox::ui {

class LoadingScreen {
public:
    // shown = false: says what's loading in the log only (test runs).
    LoadingScreen(redline::Window& window, redline::Renderer& renderer, bool shown = true);
    LoadingScreen(const LoadingScreen&) = delete;
    LoadingScreen& operator=(const LoadingScreen&) = delete;

    // A new stage: `what` is shown under the logo; `progress` 0..1 overall.
    // Always draws (a stage starting is worth a frame).
    void stage(const std::string& what, float progress);
    // Within a stage: `fraction` 0..1 of it, moving the needle between this
    // stage's progress and `upTo`. Draws only if ~33 ms have passed.
    void during(float fraction, float upTo);
    // Startup is over: the game's own frames take over (the HUD sets its own overlay image).
    void finish();
    bool active() const { return m_active; }
    // After finish(), the game's first frames (up to kCoverFrames, until one draws in under 100 ms): cover() puts
    // this screen over the frame about to be drawn (call it after the HUD, before the renderer draws), covered()
    // after it's drawn. The first frame after a game update can take seconds while the driver readies new shaders.
    bool covering() const { return m_coverFrames > 0; }
    void cover();
    void covered();
    static constexpr int kCoverFrames = 3;
    // Seconds since the loading screen first showed.
    double seconds() const;

private:
    void draw();
    void paint(glm::ivec2 size); // the picture, into the renderer's overlay

    redline::Window& m_window;
    redline::Renderer& m_renderer;
    redline::OverlayCanvas m_canvas;
    bool m_fontReady = false;
    bool m_active = true;
    bool m_shownOnScreen = true;
    double m_drawMs = 0.0; // what the last frame took to draw (a slow renderer draws less often)
    std::string m_what;
    float m_progress = 0.0f, m_shown = 0.0f;
    int m_coverFrames = 0;
    double m_coverMs = 0.0;
    double m_slowestDrawMs = 0.0; // the slowest loading frame (the first DLSS frame after an update can take seconds)
    std::chrono::steady_clock::time_point m_start, m_lastDraw, m_coverStart;
};

} // namespace sandbox::ui
