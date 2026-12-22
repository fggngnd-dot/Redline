#pragma once
// The window's keys and mouse, or a script's: a run that tests the game or
// takes its pictures presses its own keys and never reads yours.
#include <redline/Window.h>

#include <set>

namespace farwake {

class Keys {
public:
    explicit Keys(redline::Window& w) : m_w(w) {}
    bool scripted = false;
    std::set<int> down, pressed; // raw codes (redline::input)
    glm::vec2 mouse{0.0f}, cursor{-100.0f};
    void next() { pressed.clear(), m_eaten.clear(); }
    void eat(redline::Key k) { m_eaten.insert(int(k)); } // done with this press: nothing else gets it

    bool isKeyDown(redline::Key k) const { return scripted ? down.count(int(k)) > 0 : m_w.isKeyDown(k); }
    bool wasKeyPressed(redline::Key k) const { return !m_eaten.count(int(k)) && (scripted ? pressed.count(int(k)) > 0 : m_w.wasKeyPressed(k)); }
    bool isMouseDown(redline::MouseButton b) const { return scripted ? down.count(redline::input::mouse(b)) > 0 : m_w.isMouseDown(b); }
    bool wasMousePressed(redline::MouseButton b) const { return scripted ? pressed.count(redline::input::mouse(b)) > 0 : m_w.wasMousePressed(b); }
    bool rawPressed(int c) const { return scripted ? pressed.count(c) > 0 : m_w.rawPressed(c); }
    glm::vec2 mouseDelta() const { return scripted ? mouse : m_w.mouseDelta(); }
    glm::vec2 padStick(bool right) const { return scripted ? glm::vec2(0.0f) : m_w.padStick(right); }
    float scrollDelta() const { return scripted ? 0.0f : m_w.scrollDelta(); }
    glm::vec2 cursorPosition() const { return scripted ? cursor : m_w.cursorPosition(); }
    glm::ivec2 framebufferSize() const { return m_w.framebufferSize(); }
    void setCursorCaptured(bool on)
    {
        if (!scripted)
            m_w.setCursorCaptured(on);
    }

private:
    redline::Window& m_w;
    std::set<int> m_eaten;
};

} // namespace farwake
