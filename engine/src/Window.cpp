#include "redline/Window.h"
#include "redline/Mesh.h"
#include "gl/GL.h"
#include "redline/Log.h"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#if defined(_WIN32)
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#endif

#include <algorithm>
#include <cmath>
#include <iterator>
#include <stdexcept>
#include <string>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace redline {

namespace {
int g_windowCount = 0;

void onGlfwError(int code, const char* description)
{
    log::error("GLFW error " + std::to_string(code) + ": " + description);
}

void* loadProc(const char* name)
{
    return reinterpret_cast<void*>(glfwGetProcAddress(name));
}

#if defined(_WIN32)
// Gamepad rumble through XInput, loaded by hand so nothing extra is linked
// (GLFW reads the pads but can't shake them).
struct XInputVibration {
    WORD left, right;
};
struct XInputGamepadState {
    DWORD packet;
    WORD buttons;
    BYTE lt, rt;
    SHORT lx, ly, rx, ry;
};
using XInputSetStateFn = DWORD(WINAPI*)(DWORD, XInputVibration*);
using XInputGetStateFn = DWORD(WINAPI*)(DWORD, XInputGamepadState*);
struct XInputApi {
    XInputSetStateFn setState = nullptr;
    XInputGetStateFn getState = nullptr;
    XInputApi()
    {
        for (const char* dll : {"xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll"})
            if (HMODULE m = LoadLibraryA(dll)) {
                setState = reinterpret_cast<XInputSetStateFn>(reinterpret_cast<void*>(GetProcAddress(m, "XInputSetState")));
                getState = reinterpret_cast<XInputGetStateFn>(reinterpret_cast<void*>(GetProcAddress(m, "XInputGetState")));
                if (setState && getState)
                    return;
            }
        setState = nullptr;
        getState = nullptr;
    }
};
void setPadMotors(float low, float high)
{
    static XInputApi api;
    if (!api.setState)
        return;
    XInputVibration v{WORD(std::clamp(low, 0.0f, 1.0f) * 65535.0f), WORD(std::clamp(high, 0.0f, 1.0f) * 65535.0f)};
    for (DWORD i = 0; i < 4; ++i) {
        XInputGamepadState st{};
        if (api.getState(i, &st) == 0)
            api.setState(i, &v);
    }
}
#else
void setPadMotors(float, float) {}
#endif
} // namespace

namespace input {
std::string codeName(int code)
{
    if (code < 0)
        return "-";
    if (isMouse(code)) {
        switch (code - kMouseBase) {
        case 0: return "Left Mouse";
        case 1: return "Right Mouse";
        case 2: return "Middle Mouse";
        default: return "Mouse " + std::to_string(code - kMouseBase + 1);
        }
    }
    if (code >= kPadAxisBase && code < kCodeCount) {
        const int axis = (code - kPadAxisBase) / 2;
        const bool pos = ((code - kPadAxisBase) % 2) == 1;
        switch (axis) {
        case LeftX: return pos ? "Left Stick Right" : "Left Stick Left";
        case LeftY: return pos ? "Left Stick Down" : "Left Stick Up";
        case RightX: return pos ? "Right Stick Right" : "Right Stick Left";
        case RightY: return pos ? "Right Stick Down" : "Right Stick Up";
        case LeftTrigger: return "LT";
        case RightTrigger: return "RT";
        default: return "Pad Axis";
        }
    }
    if (code >= kPadButtonBase) {
        static const char* names[] = {"Pad A", "Pad B", "Pad X", "Pad Y", "LB", "RB", "Back", "Start", "Guide",
                                      "L3", "R3", "D-Pad Up", "D-Pad Right", "D-Pad Down", "D-Pad Left"};
        const int b = code - kPadButtonBase;
        return b < PadButtonCount ? names[b] : "Pad " + std::to_string(b);
    }
    switch (Key(code)) {
    case Key::Space: return "Space";
    case Key::Escape: return "Esc";
    case Key::Enter: return "Enter";
    case Key::Tab: return "Tab";
    case Key::Backspace: return "Backspace";
    case Key::Insert: return "Insert";
    case Key::Delete: return "Delete";
    case Key::Right: return "Right Arrow";
    case Key::Left: return "Left Arrow";
    case Key::Down: return "Down Arrow";
    case Key::Up: return "Up Arrow";
    case Key::PageUp: return "Page Up";
    case Key::PageDown: return "Page Down";
    case Key::Home: return "Home";
    case Key::End: return "End";
    case Key::LeftShift: return "Left Shift";
    case Key::LeftControl: return "Left Ctrl";
    case Key::LeftAlt: return "Left Alt";
    case Key::RightShift: return "Right Shift";
    case Key::RightControl: return "Right Ctrl";
    case Key::RightAlt: return "Right Alt";
    default: break;
    }
    if (code >= GLFW_KEY_F1 && code <= GLFW_KEY_F25)
        return "F" + std::to_string(code - GLFW_KEY_F1 + 1);
    if (code >= GLFW_KEY_KP_0 && code <= GLFW_KEY_KP_9)
        return "Num " + std::to_string(code - GLFW_KEY_KP_0);
    switch (code) {
    case GLFW_KEY_KP_ENTER: return "Num Enter";
    case GLFW_KEY_KP_ADD: return "Num +";
    case GLFW_KEY_KP_SUBTRACT: return "Num -";
    case GLFW_KEY_KP_MULTIPLY: return "Num *";
    case GLFW_KEY_KP_DIVIDE: return "Num /";
    case GLFW_KEY_KP_DECIMAL: return "Num .";
    case GLFW_KEY_CAPS_LOCK: return "Caps Lock";
    case GLFW_KEY_MENU: return "Menu";
    default: break;
    }
    if (code >= 33 && code < 127) {
        // Letters, digits and punctuation: what the key prints on this keyboard layout.
        if (const char* n = glfwGetKeyName(code, 0)) {
            std::string s = n;
            for (char& c : s)
                if (c >= 'a' && c <= 'z')
                    c = char(c - 'a' + 'A');
            return s;
        }
        return std::string(1, char(code));
    }
    return "Key " + std::to_string(code);
}
} // namespace input

Window::Window(const WindowSettings& settings) : m_vsync(settings.vsync), m_openGL(settings.openGL), m_visible(settings.visible)
{
    if (g_windowCount == 0) {
        glfwSetErrorCallback(onGlfwError);
        if (!glfwInit())
            throw std::runtime_error("Could not initialise GLFW");
    }

    glfwDefaultWindowHints();
    if (m_openGL) {
        glfwWindowHint(GLFW_CLIENT_API, GLFW_OPENGL_API);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
        glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
        glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
        glfwWindowHint(GLFW_SAMPLES, settings.msaaSamples);
        glfwWindowHint(GLFW_SRGB_CAPABLE, GLFW_TRUE);
    } else {
        glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API); // Direct3D 12 makes its own swap chain
    }
    glfwWindowHint(GLFW_SCALE_TO_MONITOR, GLFW_TRUE);
    if (!settings.visible) {
        glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
        glfwWindowHint(GLFW_FOCUSED, GLFW_FALSE);
        glfwWindowHint(GLFW_FOCUS_ON_SHOW, GLFW_FALSE);
    }

    m_windowedSize = {settings.width, settings.height};
    m_window = glfwCreateWindow(settings.width, settings.height, settings.title.c_str(), nullptr, nullptr);
    if (!m_window) {
        if (g_windowCount == 0)
            glfwTerminate();
        throw std::runtime_error(m_openGL ? "Could not create a window with OpenGL 3.3. Are your graphics drivers up to date?"
                                          : "Could not create a window");
    }
    ++g_windowCount;
    glfwSetWindowUserPointer(m_window, this);
    glfwSetScrollCallback(m_window, &Window::onScroll);
    glfwSetWindowFocusCallback(m_window, &Window::onFocus);
    m_focused = glfwGetWindowAttrib(m_window, GLFW_FOCUSED) == GLFW_TRUE;

    paintSplash();
    if (!m_openGL) {
        pollInput();
        return;
    }

    glfwMakeContextCurrent(m_window);
    glfwSwapInterval(settings.vsync ? 1 : 0);

    if (!gl::loadFunctions(&loadProc))
        throw std::runtime_error("Your graphics driver is missing OpenGL 3.3 functions");

    log::info(std::string("OpenGL ") + reinterpret_cast<const char*>(glGetString(GL_VERSION)) + " on " +
              reinterpret_cast<const char*>(glGetString(GL_RENDERER)));

    pollInput();
}

Window::~Window()
{
    if (m_rumbling)
        setPadMotors(0.0f, 0.0f);
    if (m_window)
        glfwDestroyWindow(m_window);
    if (--g_windowCount == 0)
        glfwTerminate();
}

bool Window::isOpen() const { return !glfwWindowShouldClose(m_window); }
void Window::close() { glfwSetWindowShouldClose(m_window, GLFW_TRUE); }
void Window::setTitle(const std::string& title) { glfwSetWindowTitle(m_window, title.c_str()); }
double Window::time() const { return glfwGetTime(); }

glm::ivec2 Window::framebufferSize() const
{
    int w = 0, h = 0;
    glfwGetFramebufferSize(m_window, &w, &h);
    return {w, h};
}

void* Window::nativeHandle() const
{
#if defined(_WIN32)
    return glfwGetWin32Window(m_window);
#else
    return nullptr;
#endif
}

void Window::keepAnswering()
{
    if (std::this_thread::get_id() != m_thread)
        return;
    const double now = glfwGetTime();
    if (now - m_lastAnswer < 0.1)
        return;
    m_lastAnswer = now;
    glfwPollEvents();
    // Dragging or uncovering the window wipes what GDI painted: paint it again.
    if (m_splash)
        paintSplash();
}

void Window::paintSplash()
{
#if defined(_WIN32)
    if (!m_splash || !m_window)
        return;
    HWND hwnd = glfwGetWin32Window(m_window);
    RECT rc{};
    if (!hwnd || !GetClientRect(hwnd, &rc) || rc.right <= 0 || rc.bottom <= 0)
        return;
    HDC dc = GetDC(hwnd);
    if (!dc)
        return;
    const int w = rc.right, h = rc.bottom;
    HBRUSH back = CreateSolidBrush(RGB(9, 9, 10));
    FillRect(dc, &rc, back);
    DeleteObject(back);

    // The same layout as the game's own loading screen: the name, a red bar, what is happening.
    const int titleH = std::max(24, h / 7);
    HFONT title = CreateFontW(-titleH, 0, 0, 0, FW_HEAVY, TRUE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                              CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    HFONT captionFont = CreateFontW(-std::max(12, h / 40), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                              OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS,
                              L"Segoe UI");
    SetBkMode(dc, TRANSPARENT);
    HGDIOBJ old = SelectObject(dc, title);
    SetTextColor(dc, RGB(236, 233, 228));
    RECT t{0, h / 2 - titleH - titleH / 3, w, h / 2 - titleH / 6};
    DrawTextW(dc, L"REDLINE", -1, &t, DT_CENTER | DT_BOTTOM | DT_SINGLELINE | DT_NOPREFIX);
    RECT bar{w / 2 - titleH * 2, h / 2 - titleH / 12, w / 2 + titleH * 2, h / 2 + titleH / 24};
    HBRUSH red = CreateSolidBrush(RGB(226, 30, 45));
    FillRect(dc, &bar, red);
    DeleteObject(red);
    SelectObject(dc, captionFont);
    SetTextColor(dc, RGB(150, 150, 155));
    RECT l{0, h / 2 + titleH / 2, w, h / 2 + titleH};
    DrawTextW(dc, L"STARTING THE GRAPHICS CARD", -1, &l, DT_CENTER | DT_TOP | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dc, old);
    DeleteObject(title);
    DeleteObject(captionFont);
    ReleaseDC(hwnd, dc);
    // Nothing else paints this window yet: call the picture good, so Windows
    // doesn't ask again and again.
    ValidateRect(hwnd, nullptr);
#else
    m_splash = false;
#endif
}

void Window::endFrame()
{
    releaseFreedMeshes();
    m_splash = false;
    if (m_openGL)
        glfwSwapBuffers(m_window);
    glfwPollEvents();
    pollInput();
}

void Window::onScroll(GLFWwindow* w, double, double dy)
{
    auto* self = static_cast<Window*>(glfwGetWindowUserPointer(w));
    self->m_scrollAccum += float(dy);
}

void Window::onFocus(GLFWwindow* w, int focused)
{
    auto* self = static_cast<Window*>(glfwGetWindowUserPointer(w));
    self->m_focused = focused == GLFW_TRUE;
    if (!self->m_focused) {
        self->m_focusLostAccum = true;
        // Hand the mouse back to Windows straight away: never keep it hidden
        // and clipped to a window the player has left. A click in the game
        // takes it again.
        if (self->m_cursorCaptured)
            self->setCursorCaptured(false);
    }
}

void Window::pollInput()
{
    m_focusLost = m_focusLostAccum;
    m_focusLostAccum = false;
    std::copy(std::begin(m_raw), std::end(m_raw), std::begin(m_prevRaw));
    std::copy(std::begin(m_logical), std::end(m_logical), std::begin(m_prevLogical));
    const double now = glfwGetTime();
    const float dt = m_lastPoll > 0.0 ? float(std::clamp(now - m_lastPoll, 0.0, 0.1)) : 0.0f;
    m_lastPoll = now;

    // Keyboard and mouse.
    for (int k = GLFW_KEY_SPACE; k <= GLFW_KEY_LAST && k < input::kMouseBase; ++k)
        m_raw[k] = glfwGetKey(m_window, k) == GLFW_PRESS;
    for (int b = 0; b < 8; ++b)
        m_raw[input::kMouseBase + b] = glfwGetMouseButton(m_window, b) == GLFW_PRESS;

    // Gamepad: the first joystick GLFW recognises as one.
    GLFWgamepadstate pad{};
    m_padConnected = false;
    for (int j = GLFW_JOYSTICK_1; j <= GLFW_JOYSTICK_LAST && !m_padConnected; ++j)
        if (glfwJoystickIsGamepad(j) && glfwGetGamepadState(j, &pad)) {
            m_padConnected = true;
            const char* name = glfwGetGamepadName(j);
            m_padName = name ? name : "Gamepad";
        }
    auto deadzone = [&](glm::vec2 v) {
        const float len = std::sqrt(v.x * v.x + v.y * v.y);
        const float dz = std::clamp(m_look.padDeadzone, 0.0f, 0.6f);
        if (len <= dz)
            return glm::vec2(0.0f);
        return v / len * std::min(1.0f, (len - dz) / (1.0f - dz));
    };
    if (m_padConnected) {
        m_padLeft = deadzone({pad.axes[GLFW_GAMEPAD_AXIS_LEFT_X], pad.axes[GLFW_GAMEPAD_AXIS_LEFT_Y]});
        m_padRight = deadzone({pad.axes[GLFW_GAMEPAD_AXIS_RIGHT_X], pad.axes[GLFW_GAMEPAD_AXIS_RIGHT_Y]});
        for (int b = 0; b < input::PadButtonCount; ++b)
            m_raw[input::kPadButtonBase + b] = b <= GLFW_GAMEPAD_BUTTON_LAST && pad.buttons[b] == GLFW_PRESS;
        const float stick[4] = {m_padLeft.x, m_padLeft.y, m_padRight.x, m_padRight.y};
        for (int a = 0; a < 4; ++a) {
            m_raw[input::padAxis(input::PadAxis(a), false)] = stick[a] < -0.5f;
            m_raw[input::padAxis(input::PadAxis(a), true)] = stick[a] > 0.5f;
        }
        // Triggers rest at -1 and go to +1.
        for (int a = 4; a < 6; ++a) {
            m_raw[input::padAxis(input::PadAxis(a), false)] = false;
            m_raw[input::padAxis(input::PadAxis(a), true)] = pad.axes[a] > -0.4f;
        }
    } else {
        m_padLeft = m_padRight = glm::vec2(0.0f);
        for (int c = input::kPadButtonBase; c < input::kCodeCount; ++c)
            m_raw[c] = false;
    }

    glm::dvec2 cursor;
    glfwGetCursorPos(m_window, &cursor.x, &cursor.y);
    m_mouseDelta = m_hasLastCursor ? glm::vec2(cursor - m_lastCursor) : glm::vec2(0.0f);
    m_lastCursor = cursor;
    m_hasLastCursor = true;
    {
        // Window coordinates to framebuffer pixels (they differ on high-DPI screens).
        int ww = 0, wh = 0, fw = 0, fh = 0;
        glfwGetWindowSize(m_window, &ww, &wh);
        glfwGetFramebufferSize(m_window, &fw, &fh);
        const glm::vec2 scale(ww > 0 ? float(fw) / float(ww) : 1.0f, wh > 0 ? float(fh) / float(wh) : 1.0f);
        const glm::vec2 c = glm::vec2(cursor) * scale;
        m_cursorMoved = glm::vec2(c - m_cursor) != glm::vec2(0.0f);
        m_cursor = c;
    }
    m_mouseDelta *= m_look.mouseSensitivity;
    if (m_look.invertMouseY)
        m_mouseDelta.y = -m_mouseDelta.y;
    // The right stick turns the camera like the mouse does (a curve keeps small pushes precise).
    if (m_padConnected && m_cursorCaptured) {
        glm::vec2 r = m_padRight;
        r *= std::sqrt(r.x * r.x + r.y * r.y);
        if (m_look.invertPadY)
            r.y = -r.y;
        m_mouseDelta += r * (1000.0f * m_look.padLookSpeed * dt) * glm::vec2(1.0f, 0.7f);
    }

    m_scrollDelta = m_scrollAccum;
    m_scrollAccum = 0.0f;

    updateBindings();

    if (m_rumbling && now >= m_rumbleUntil) {
        setPadMotors(0.0f, 0.0f);
        m_rumbling = false;
    }
}

void Window::updateBindings()
{
    // Everything answers from its own button first...
    std::copy(std::begin(m_raw), std::end(m_raw), std::begin(m_logical));
    // ...then bound actions answer from their bindings instead.
    for (const InputBinding& b : m_bindings) {
        if (b.action < 0 || b.action >= input::kCodeCount)
            continue;
        bool down = false, pressed = false;
        auto take = [&](int code) {
            if (code >= 0 && code < input::kCodeCount) {
                down = down || m_raw[code];
                pressed = pressed || (m_raw[code] && !m_prevRaw[code]);
            }
        };
        take(b.keys[0]);
        take(b.keys[1]);
        take(b.pad);
        if (b.toggle) {
            if (pressed)
                m_toggled[b.action] = !m_toggled[b.action];
            down = m_toggled[b.action];
        }
        m_logical[b.action] = down;
    }
}

void Window::setBindings(const std::vector<InputBinding>& bindings)
{
    m_bindings = bindings;
    std::fill(std::begin(m_toggled), std::end(m_toggled), false);
    updateBindings();
    std::copy(std::begin(m_logical), std::end(m_logical), std::begin(m_prevLogical));
}

void Window::setInputSuspended(bool suspended)
{
    if (suspended == m_suspended)
        return;
    m_suspended = suspended;
    swallowPresses();
}

void Window::swallowPresses()
{
    std::fill(std::begin(m_toggled), std::end(m_toggled), false);
    updateBindings();
    std::copy(std::begin(m_logical), std::end(m_logical), std::begin(m_prevLogical));
    m_mouseDelta = glm::vec2(0.0f);
    m_scrollDelta = 0.0f;
}

int Window::rawPressedAny() const
{
    for (int c = 0; c < input::kCodeCount; ++c)
        if (m_raw[c] && !m_prevRaw[c])
            return c;
    return input::kNone;
}

bool Window::isKeyDown(Key key) const { return !m_suspended && m_logical[int(key)]; }
bool Window::wasKeyPressed(Key key) const { return !m_suspended && m_logical[int(key)] && !m_prevLogical[int(key)]; }
bool Window::isMouseDown(MouseButton b) const { return !m_suspended && m_logical[input::mouse(b)]; }
bool Window::wasMousePressed(MouseButton b) const
{
    return !m_suspended && m_logical[input::mouse(b)] && !m_prevLogical[input::mouse(b)];
}

void Window::rumble(float low, float high, float seconds)
{
    if (seconds <= 0.0f || (low <= 0.0f && high <= 0.0f))
        return;
    setPadMotors(low, high);
    m_rumbling = true;
    m_rumbleUntil = std::max(m_rumbleUntil, glfwGetTime() + double(seconds));
}

void Window::setVsync(bool on)
{
    m_vsync = on;
    if (m_openGL) {
        glfwMakeContextCurrent(m_window);
        glfwSwapInterval(on ? 1 : 0);
    }
}

DisplayMode Window::desktopMode() const
{
    GLFWmonitor* monitor = glfwGetPrimaryMonitor();
    const GLFWvidmode* m = monitor ? glfwGetVideoMode(monitor) : nullptr;
    if (!m)
        return {1920, 1080, 60};
    return {m->width, m->height, m->refreshRate};
}

std::vector<DisplayMode> Window::displayModes() const
{
    std::vector<DisplayMode> out;
    GLFWmonitor* monitor = glfwGetPrimaryMonitor();
    int count = 0;
    const GLFWvidmode* modes = monitor ? glfwGetVideoModes(monitor, &count) : nullptr;
    for (int i = 0; i < count; ++i) {
        if (modes[i].width < 1024 || modes[i].height < 600)
            continue;
        auto same = std::find_if(out.begin(), out.end(), [&](const DisplayMode& d) {
            return d.width == modes[i].width && d.height == modes[i].height;
        });
        if (same == out.end())
            out.push_back({modes[i].width, modes[i].height, modes[i].refreshRate});
        else
            same->refreshRate = std::max(same->refreshRate, modes[i].refreshRate);
    }
    if (out.empty())
        out.push_back(desktopMode());
    std::sort(out.begin(), out.end(), [](const DisplayMode& a, const DisplayMode& b) {
        return a.width * a.height < b.width * b.height || (a.width * a.height == b.width * b.height && a.width < b.width);
    });
    return out;
}

void Window::setWindowMode(WindowMode mode, int width, int height)
{
    if (!m_visible)
        return; // changing monitors would put a hidden window on the screen
    GLFWmonitor* current = glfwGetWindowMonitor(m_window);
    if (!current && m_mode == WindowMode::Windowed) {
        // Remember where the window was, to go back there.
        glfwGetWindowPos(m_window, &m_windowedPos.x, &m_windowedPos.y);
        glfwGetWindowSize(m_window, &m_windowedSize.x, &m_windowedSize.y);
    }
#if defined(_WIN32)
    // Exclusive full screen makes an always-on-top window that owns the
    // screen. If a debugger is attached and stops the game (a breakpoint, or
    // F12, which Windows turns into a break), that frozen window covers
    // Visual Studio and Task Manager. Never do that while debugging.
    if (mode == WindowMode::Fullscreen && IsDebuggerPresent()) {
        log::warn("A debugger is attached: using borderless full screen instead of exclusive full screen");
        mode = WindowMode::Borderless;
    }
#endif
    GLFWmonitor* monitor = glfwGetPrimaryMonitor();
    const GLFWvidmode* desktop = monitor ? glfwGetVideoMode(monitor) : nullptr;
    if (mode == WindowMode::Fullscreen && monitor && desktop) {
        glfwSetWindowAttrib(m_window, GLFW_AUTO_ICONIFY, GLFW_TRUE); // Alt+Tab minimises it
        glfwSetWindowMonitor(m_window, monitor, 0, 0, width > 0 ? width : desktop->width,
                             height > 0 ? height : desktop->height, GLFW_DONT_CARE);
    } else if (mode == WindowMode::Borderless && monitor && desktop) {
        // An ordinary window without a frame that covers the monitor. Unlike
        // GLFW's monitor-attached "windowed full screen" it is not always on
        // top, so Alt+Tab, Task Manager and a debugger can always come in
        // front of it.
        int mx = 0, my = 0;
        glfwGetMonitorPos(monitor, &mx, &my);
        if (current)
            glfwSetWindowMonitor(m_window, nullptr, mx, my, desktop->width, desktop->height, 0);
        glfwSetWindowAttrib(m_window, GLFW_DECORATED, GLFW_FALSE);
        glfwSetWindowAttrib(m_window, GLFW_FLOATING, GLFW_FALSE);
        glfwSetWindowAttrib(m_window, GLFW_RESIZABLE, GLFW_FALSE);
        glfwSetWindowMonitor(m_window, nullptr, mx, my, desktop->width, desktop->height, 0);
    } else {
        mode = WindowMode::Windowed;
        const int w = width > 0 ? width : m_windowedSize.x, h = height > 0 ? height : m_windowedSize.y;
        glfwSetWindowAttrib(m_window, GLFW_DECORATED, GLFW_TRUE);
        glfwSetWindowAttrib(m_window, GLFW_FLOATING, GLFW_FALSE);
        glfwSetWindowAttrib(m_window, GLFW_RESIZABLE, GLFW_TRUE);
        glfwSetWindowMonitor(m_window, nullptr, m_windowedPos.x, m_windowedPos.y, w, h, 0);
    }
    m_mode = mode;
    if (m_openGL)
        glfwSwapInterval(m_vsync ? 1 : 0);
    m_hasLastCursor = false;
}

void Window::setCursorCaptured(bool captured)
{
    // Only a window that has the keyboard may take the mouse.
    if (captured && !glfwGetWindowAttrib(m_window, GLFW_FOCUSED))
        captured = false;
    m_cursorCaptured = captured;
    glfwSetInputMode(m_window, GLFW_CURSOR, captured ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
    if (captured && glfwRawMouseMotionSupported())
        glfwSetInputMode(m_window, GLFW_RAW_MOUSE_MOTION, GLFW_TRUE);
    m_hasLastCursor = false; // avoid a big jump on the next frame
    m_mouseDelta = glm::vec2(0.0f);
}

} // namespace redline
