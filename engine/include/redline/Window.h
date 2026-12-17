#pragma once
#include <glm/vec2.hpp>
#include <string>

struct GLFWwindow;

namespace redline {

// Keys the engine knows about. Values match GLFW key codes.
enum class Key : int {
    Space = 32, A = 65, B = 66, C = 67, D = 68, E = 69, F = 70, G = 71, H = 72, I = 73, J = 74, K = 75, L = 76,
    M = 77, N = 78, O = 79, P = 80, Q = 81, R = 82, S = 83, T = 84, U = 85, V = 86, W = 87, X = 88, Y = 89, Z = 90,
    Num0 = 48, Num1 = 49, Num2 = 50, Num3 = 51, Num4 = 52, Num5 = 53, Num6 = 54, Num7 = 55, Num8 = 56, Num9 = 57,
    Escape = 256, Enter = 257, Tab = 258, Backspace = 259, F1 = 290, F2 = 291, F3 = 292, F4 = 293, F5 = 294, F6 = 295, F7 = 296, F8 = 297, F9 = 298,
    F10 = 299, LeftShift = 340, LeftControl = 341, LeftAlt = 342,
};

enum class MouseButton : int { Left = 0, Right = 1, Middle = 2 };

struct WindowSettings {
    std::string title = "Redline";
    int width = 1600;
    int height = 900;
    bool vsync = true;
    int msaaSamples = 4; // OpenGL only
    // true: the window gets an OpenGL 3.3 context. false: a bare window that
    // Direct3D 12 draws into.
    bool openGL = true;
};

// An operating-system window (with an OpenGL 3.3 context, if asked for),
// plus keyboard and mouse input for it.
class Window {
public:
    explicit Window(const WindowSettings& settings);
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    bool isOpen() const;
    void close();

    // Call once per frame: shows the finished frame and reads new input.
    void endFrame();

    void setTitle(const std::string& title);
    bool vsync() const { return m_vsync; }
    bool hasOpenGL() const { return m_openGL; }
    // The operating system's handle for the window (an HWND on Windows).
    void* nativeHandle() const;
    glm::ivec2 framebufferSize() const;

    bool isKeyDown(Key key) const;
    bool wasKeyPressed(Key key) const; // true only on the frame it went down
    bool isMouseDown(MouseButton button) const;
    bool wasMousePressed(MouseButton button) const;
    glm::vec2 mouseDelta() const { return m_mouseDelta; }
    float scrollDelta() const { return m_scrollDelta; }
    // Where the mouse pointer is, in framebuffer pixels from the top-left
    // corner (for menus and the map, while the cursor isn't captured).
    glm::vec2 cursorPosition() const;

    // Hides the cursor and locks it to the window, for mouse-look.
    void setCursorCaptured(bool captured);
    bool isCursorCaptured() const { return m_cursorCaptured; }

    // Seconds since the window opened.
    double time() const;

private:
    static void onScroll(GLFWwindow* w, double dx, double dy);
    void pollInput();

    GLFWwindow* m_window = nullptr;
    bool m_vsync = true;
    bool m_openGL = true;
    bool m_cursorCaptured = false;
    bool m_keys[512] = {};
    bool m_prevKeys[512] = {};
    bool m_mouse[8] = {};
    bool m_prevMouse[8] = {};
    glm::dvec2 m_lastCursor{0.0};
    bool m_hasLastCursor = false;
    glm::vec2 m_mouseDelta{0.0f};
    float m_scrollDelta = 0.0f;
    float m_scrollAccum = 0.0f;
};

} // namespace redline
