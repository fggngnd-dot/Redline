#pragma once
#include <thread>
#include <glm/vec2.hpp>
#include <string>
#include <vector>

struct GLFWwindow;

namespace redline {

// Keys the engine knows about. Values match GLFW key codes.
enum class Key : int {
    Space = 32, A = 65, B = 66, C = 67, D = 68, E = 69, F = 70, G = 71, H = 72, I = 73, J = 74, K = 75, L = 76,
    M = 77, N = 78, O = 79, P = 80, Q = 81, R = 82, S = 83, T = 84, U = 85, V = 86, W = 87, X = 88, Y = 89, Z = 90,
    Comma = 44, GraveAccent = 96, Num0 = 48, Num1 = 49, Num2 = 50, Num3 = 51, Num4 = 52, Num5 = 53, Num6 = 54, Num7 = 55, Num8 = 56, Num9 = 57,
    Escape = 256, Enter = 257, Tab = 258, Backspace = 259, Insert = 260, Delete = 261, Right = 262, Left = 263,
    Down = 264, Up = 265, PageUp = 266, PageDown = 267, Home = 268, End = 269, F1 = 290, F2 = 291, F3 = 292, F4 = 293, F5 = 294, F6 = 295, F7 = 296, F8 = 297, F9 = 298,
    F10 = 299, F11 = 300, F12 = 301, LeftShift = 340, LeftControl = 341, LeftAlt = 342, RightShift = 344,
    RightControl = 345, RightAlt = 346,
};

enum class MouseButton : int { Left = 0, Right = 1, Middle = 2 };

// One number for any button on any device, for key bindings:
//   keyboard keys          their Key value (0..511)
//   mouse buttons          512 + button
//   gamepad buttons        600 + PadButton
//   gamepad stick/trigger  640 + axis * 2 + (1 if pushed toward +, else 0)
namespace input {
constexpr int kNone = -1;
constexpr int kMouseBase = 512, kPadButtonBase = 600, kPadAxisBase = 640, kCodeCount = 656;
// Xbox names (a PlayStation pad has the same buttons in the same places).
enum PadButton { PadA = 0, PadB, PadX, PadY, PadLB, PadRB, PadBack, PadStart, PadGuide, PadLS, PadRS,
                 PadUp, PadRight, PadDown, PadLeft, PadButtonCount };
enum PadAxis { LeftX = 0, LeftY, RightX, RightY, LeftTrigger, RightTrigger, PadAxisCount };
constexpr int key(Key k) { return int(k); }
constexpr int mouse(MouseButton b) { return kMouseBase + int(b); }
constexpr int pad(PadButton b) { return kPadButtonBase + int(b); }
// The stick pushed one way (y: up is negative, as on the screen) or a trigger pulled (positive).
constexpr int padAxis(PadAxis a, bool positive) { return kPadAxisBase + int(a) * 2 + (positive ? 1 : 0); }
inline bool isKeyboard(int code) { return code >= 0 && code < kMouseBase; }
inline bool isMouse(int code) { return code >= kMouseBase && code < kMouseBase + 8; }
inline bool isPad(int code) { return code >= kPadButtonBase && code < kCodeCount; }
// A short name to show in menus: "W", "Space", "Mouse 2", "Pad A", "Left stick up", "RT".
std::string codeName(int code);
} // namespace input

// What a game action is bound to. `action` is the code the game asks the
// window about (isKeyDown(Key::W), isMouseDown(Right)...); the window
// answers from whichever buttons are bound to it. Actions without a
// binding answer from their own button, as before.
struct InputBinding {
    int action = input::kNone;
    int keys[2] = {input::kNone, input::kNone}; // keyboard or mouse: main and alternative
    int pad = input::kNone;                     // gamepad button or stick direction
    bool toggle = false;                        // press once to hold, press again to let go (accessibility)
};

// How mouse and gamepad turn the camera.
struct LookSettings {
    float mouseSensitivity = 1.0f; // multiplies mouseDelta()
    bool invertMouseY = false;
    float padLookSpeed = 1.0f;     // the right stick moves mouseDelta() too: 1 = about 1000 px/s at full tilt
    bool invertPadY = false;
    float padDeadzone = 0.18f;     // stick travel ignored around the middle (0..0.6)
};

enum class WindowMode { Windowed, Borderless, Fullscreen };

struct DisplayMode {
    int width = 0, height = 0, refreshRate = 0;
};

struct WindowSettings {
    std::string title = "Redline";
    int width = 1600;
    int height = 900;
    bool vsync = true;
    int msaaSamples = 4; // OpenGL only
    // true: the window gets an OpenGL 3.3 context. false: a bare window that
    // Direct3D 12 draws into.
    bool openGL = true;
    // false: never shown and never takes focus. For automatic pictures and timing.
    bool visible = true;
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
    void setVsync(bool on);
    // Windowed (at width x height), borderless full screen (the desktop's
    // resolution), or exclusive full screen (at width x height).
    void setWindowMode(WindowMode mode, int width, int height);
    WindowMode windowMode() const { return m_mode; }
    // Resolutions the main monitor offers (each once, at its best refresh rate), smallest first.
    std::vector<DisplayMode> displayModes() const;
    DisplayMode desktopMode() const;
    bool hasOpenGL() const { return m_openGL; }
    // The operating system's handle for the window (an HWND on Windows).
    void* nativeHandle() const;
    glm::ivec2 framebufferSize() const;

    // Game input, through the key bindings (see setBindings), with the look
    // settings applied. Everything reads as released while input is suspended.
    bool isKeyDown(Key key) const;
    bool wasKeyPressed(Key key) const; // true only on the frame it went down
    bool isMouseDown(MouseButton button) const;
    bool wasMousePressed(MouseButton button) const;
    glm::vec2 mouseDelta() const { return m_suspended ? glm::vec2(0.0f) : m_mouseDelta; }
    float scrollDelta() const { return m_suspended ? 0.0f : m_scrollDelta; }

    void setBindings(const std::vector<InputBinding>& bindings);
    const std::vector<InputBinding>& bindings() const { return m_bindings; }
    void setLook(const LookSettings& look) { m_look = look; }
    const LookSettings& look() const { return m_look; }
    // Menus open: the game sees no input at all (menus read the raw state below).
    void setInputSuspended(bool suspended);
    bool inputSuspended() const { return m_suspended; }
    // Forget what was just pressed (so the click that closed a menu doesn't
    // also fire a gun) and let go of every toggled action.
    void swallowPresses();

    // The buttons themselves, ignoring bindings and suspension (for menus and rebinding).
    bool rawDown(int code) const { return code >= 0 && code < input::kCodeCount && m_raw[code]; }
    bool rawPressed(int code) const { return rawDown(code) && !m_prevRaw[code]; }
    // A button that went down this frame (keyboard, mouse or gamepad), or input::kNone.
    int rawPressedAny() const;
    // Where the cursor is, in framebuffer pixels from the top-left corner.
    glm::vec2 cursorPosition() const { return m_cursor; }
    bool cursorMoved() const { return m_cursorMoved; }
    float rawScroll() const { return m_scrollDelta; }

    // Gamepad (the first one plugged in).
    bool gamepadConnected() const { return m_padConnected; }
    const std::string& gamepadName() const { return m_padName; }
    // A stick, -1..1 with the dead zone taken out (y: up is negative).
    glm::vec2 padStick(bool right) const { return right ? m_padRight : m_padLeft; }
    // Shakes the gamepad: low = the heavy motor, high = the light one (0..1),
    // for `seconds`. Windows (XInput pads) only; does nothing elsewhere.
    void rumble(float low, float high, float seconds);

    // Hides the cursor and locks it to the window, for mouse-look. Let go of
    // by itself whenever the window loses focus (Alt+Tab, Ctrl+Alt+Del, a
    // debugger break), so the game can never hold the mouse hostage.
    void setCursorCaptured(bool captured);
    bool isCursorCaptured() const { return m_cursorCaptured; }

    // Whether the window has the keyboard. focusLost() is true for one frame
    // after it lost it (the menus pause the game then).
    bool isFocused() const { return m_focused; }
    bool focusLost() const { return m_focusLost; }

    // Seconds since the window opened.
    double time() const;

    // While the game starts, before the renderer can draw anything: answer
    // the window's messages (so Windows never calls it "not responding") and,
    // on Windows, keep a plain REDLINE splash painted in it. Cheap to call
    // often (from any thread: only the window's own does anything), and it
    // does something at most every 100 ms. The first endFrame()
    // takes the splash down.
    void keepAnswering();

private:
    static void onScroll(GLFWwindow* w, double dx, double dy);
    static void onFocus(GLFWwindow* w, int focused);
    void pollInput();

    void updateBindings();
    void paintSplash();

    GLFWwindow* m_window = nullptr;
    bool m_splash = true;
    double m_lastAnswer = 0.0;
    std::thread::id m_thread = std::this_thread::get_id(); // the one that may pump the window's messages
    WindowMode m_mode = WindowMode::Windowed;
    glm::ivec2 m_windowedPos{100, 100}, m_windowedSize{1600, 900};
    std::vector<InputBinding> m_bindings;
    LookSettings m_look;
    bool m_suspended = false;
    bool m_raw[input::kCodeCount] = {};
    bool m_prevRaw[input::kCodeCount] = {};
    bool m_logical[input::kCodeCount] = {};
    bool m_prevLogical[input::kCodeCount] = {};
    bool m_toggled[input::kCodeCount] = {};
    glm::vec2 m_cursor{0.0f};
    bool m_cursorMoved = false;
    bool m_padConnected = false;
    std::string m_padName;
    glm::vec2 m_padLeft{0.0f}, m_padRight{0.0f};
    double m_lastPoll = 0.0;
    double m_rumbleUntil = 0.0;
    bool m_rumbling = false;
    bool m_vsync = true;
    bool m_openGL = true;
    bool m_visible = true;
    bool m_cursorCaptured = false;
    bool m_focused = true;
    bool m_focusLost = false, m_focusLostAccum = false;
    glm::dvec2 m_lastCursor{0.0};
    bool m_hasLastCursor = false;
    glm::vec2 m_mouseDelta{0.0f};
    float m_scrollDelta = 0.0f;
    float m_scrollAccum = 0.0f;
};

} // namespace redline
