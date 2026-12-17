#include "redline/Window.h"
#include "gl/GL.h"
#include "redline/Log.h"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#if defined(_WIN32)
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#endif

#include <algorithm>
#include <iterator>
#include <stdexcept>
#include <string>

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
} // namespace

Window::Window(const WindowSettings& settings) : m_vsync(settings.vsync), m_openGL(settings.openGL)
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

void Window::endFrame()
{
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

void Window::pollInput()
{
    std::copy(std::begin(m_keys), std::end(m_keys), std::begin(m_prevKeys));
    std::copy(std::begin(m_mouse), std::end(m_mouse), std::begin(m_prevMouse));
    for (int k = GLFW_KEY_SPACE; k <= GLFW_KEY_LAST && k < 512; ++k)
        m_keys[k] = glfwGetKey(m_window, k) == GLFW_PRESS;
    for (int b = 0; b < 8; ++b)
        m_mouse[b] = glfwGetMouseButton(m_window, b) == GLFW_PRESS;

    glm::dvec2 cursor;
    glfwGetCursorPos(m_window, &cursor.x, &cursor.y);
    m_mouseDelta = m_hasLastCursor ? glm::vec2(cursor - m_lastCursor) : glm::vec2(0.0f);
    m_lastCursor = cursor;
    m_hasLastCursor = true;

    m_scrollDelta = m_scrollAccum;
    m_scrollAccum = 0.0f;
}

glm::vec2 Window::cursorPosition() const
{
    // The cursor is in window coordinates; the framebuffer can be bigger (high-DPI screens).
    int ww = 0, wh = 0, fw = 0, fh = 0;
    glfwGetWindowSize(m_window, &ww, &wh);
    glfwGetFramebufferSize(m_window, &fw, &fh);
    const glm::vec2 ratio = (ww > 0 && wh > 0) ? glm::vec2(float(fw) / float(ww), float(fh) / float(wh)) : glm::vec2(1.0f);
    return glm::vec2(m_lastCursor) * ratio;
}

bool Window::isKeyDown(Key key) const { return m_keys[int(key)]; }
bool Window::wasKeyPressed(Key key) const { return m_keys[int(key)] && !m_prevKeys[int(key)]; }
bool Window::isMouseDown(MouseButton b) const { return m_mouse[int(b)]; }
bool Window::wasMousePressed(MouseButton b) const { return m_mouse[int(b)] && !m_prevMouse[int(b)]; }

void Window::setCursorCaptured(bool captured)
{
    m_cursorCaptured = captured;
    glfwSetInputMode(m_window, GLFW_CURSOR, captured ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
    if (captured && glfwRawMouseMotionSupported())
        glfwSetInputMode(m_window, GLFW_RAW_MOUSE_MOTION, GLFW_TRUE);
    m_hasLastCursor = false; // avoid a big jump on the next frame
    m_mouseDelta = glm::vec2(0.0f);
}

} // namespace redline
