#pragma once
// Menu building blocks: what the player pressed this frame (keyboard, mouse
// or gamepad, with key repeat), and a scrolling list of settings rows that
// draws itself and handles that input. Used by the settings screens and the
// dev menu.

#include <redline/Overlay.h>
#include <redline/Window.h>

#include <functional>
#include <string>
#include <vector>

namespace sandbox::ui {

struct MenuInput {
    bool up = false, down = false, left = false, right = false; // with repeat while held
    bool confirm = false, back = false, tabPrev = false, tabNext = false;
    bool reset = false;    // R / pad Y: put this setting back to its default
    bool click = false;    // left mouse went down
    bool mouseHeld = false;
    bool pointerMoved = false;
    glm::vec2 pointer{0.0f};
    float scroll = 0.0f;
    bool any = false;      // any button at all (for "press any key")
    bool usingPad = false; // the last thing touched was the gamepad (shows pad button names)
};

class MenuInputReader {
public:
    MenuInput read(const redline::Window& window, float dt);

private:
    float m_hold[4] = {0, 0, 0, 0};
    bool m_usingPad = false;
};

struct MenuItem {
    enum class Kind { Header, Button, Toggle, Slider, Choice, Binding };
    Kind kind = Kind::Button;
    std::string label;
    std::string help;
    std::function<bool()> enabled;                  // greyed out when false

    std::function<void()> action;                   // Button
    std::function<bool()> getBool;                  // Toggle
    std::function<void(bool)> setBool;
    std::function<float()> getFloat;                // Slider
    std::function<void(float)> setFloat;
    float min = 0.0f, max = 1.0f, step = 0.1f;
    std::function<std::string(float)> format;
    std::function<int()> getInt;                    // Choice
    std::function<void(int)> setInt;
    std::vector<std::string> choices;
    size_t binding = 0;                             // Binding: index into ui::actions()
    std::function<void()> reset;                    // what R does (if anything)

    std::string valueText() const;                  // for narration and the right-hand column
};

MenuItem header(const std::string& label);
MenuItem button(const std::string& label, const std::string& help, std::function<void()> action);
MenuItem toggle(const std::string& label, const std::string& help, bool* value);
MenuItem slider(const std::string& label, const std::string& help, float* value, float min, float max, float step,
                std::function<std::string(float)> format = {});
MenuItem choice(const std::string& label, const std::string& help, int* value, std::vector<std::string> choices);
std::string percent(float v);

struct ListStyle {
    float scale = 1.0f;
    bool highContrast = false;
    int textFont = 1;
    float valueColumn = 0.52f; // where values start, as a fraction of the width
    // The neon room's colours (vvslov's picture): pink-purple where the list is red, mint where it's gold.
    bool neon = false;
};

class ListView {
public:
    std::vector<MenuItem> items;
    size_t selected = 0;
    int column = 0;            // Binding rows: 0 key, 1 second key, 2 gamepad
    bool changed = false;      // a value changed this frame
    bool moved = false;        // the selection moved this frame
    bool activated = false;    // a button ran this frame
    int captureColumn = -1;    // a binding cell was picked: wait for the next button (owner handles it)
    int rejected = 0;          // tried to change a greyed-out row

    void setItems(std::vector<MenuItem> list);
    void handle(const MenuInput& in);
    void draw(redline::OverlayCanvas& canvas, glm::vec2 topLeft, glm::vec2 size, const ListStyle& style,
              const std::vector<redline::InputBinding>* bindings, int capturingColumn, bool usingPad);
    const MenuItem* current() const { return selected < items.size() ? &items[selected] : nullptr; }

private:
    bool selectable(size_t i) const;
    void move(int dir);
    void adjust(MenuItem& item, int dir);
    float rowHeight(const ListStyle& s) const { return 46.0f * s.scale; }

    size_t m_scroll = 0;
    // Where things were drawn last frame (for the mouse).
    glm::vec2 m_top{0.0f}, m_size{0.0f};
    float m_rowH = 46.0f, m_valueX = 0.0f, m_valueW = 0.0f;
    size_t m_visible = 0;
};

} // namespace sandbox::ui
