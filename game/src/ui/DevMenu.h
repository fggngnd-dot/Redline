#pragma once
// The dev menu (` in game, the key under Esc): a panel of quick tools for playtesting.
// The game adds the entries (see addDevTools in main.cpp); any system can add
// its own, and each category becomes a tab:
//   dev.addButton("World", "Jump to Navel Pier", "", [&] { ... });
//   dev.addToggle("Cheats", "God mode", "", [&] { return god; }, [&](bool v) { god = v; });

#include "ui/Widgets.h"

#include <functional>
#include <string>
#include <vector>

namespace sandbox::ui {

class DevMenu {
public:
    void addButton(const std::string& category, const std::string& label, const std::string& help, std::function<void()> action);
    void addToggle(const std::string& category, const std::string& label, const std::string& help, std::function<bool()> get,
                   std::function<void(bool)> set);
    void addChoice(const std::string& category, const std::string& label, const std::string& help,
                   std::vector<std::string> choices, std::function<int()> get, std::function<void(int)> set);
    void addSlider(const std::string& category, const std::string& label, const std::string& help, float min, float max,
                   float step, std::function<float()> get, std::function<void(float)> set,
                   std::function<std::string(float)> format = {});
    void addHeader(const std::string& category, const std::string& label);

    // A line at the top of the panel saying what just happened ("Teleported to Navel Pier").
    void notify(const std::string& message) { m_message = message; m_messageTime = 3.0f; }

    // Presses the button with this label (any tab); false if there is none. For --dev-test.
    bool press(const std::string& label);
    bool isOpen() const { return m_open; }
    // The tab on show ("SPAWN", "WORLD"...); empty if there are none.
    std::string tabName() const { return m_tab < m_categories.size() ? m_categories[m_tab].name : std::string(); }
    void setOpen(bool open);
    // Returns true while it wants to stay open.
    void handle(const MenuInput& in, float dt);
    void draw(redline::OverlayCanvas& canvas, glm::ivec2 screen, float scale, int textFont) const;
    // The focused row, for narration.
    std::string spoken() const;
    bool selectionMoved() const { return m_moved; }

    // Live numbers for the stats corner (FPS, frame time, draw calls...), filled in by the game.
    std::function<std::vector<std::string>()> statsLines;
    bool showStats = false;
    // Set by the game while the neon room shows behind the menu: the room's mint and pink in
    // place of red and gold, and the stats shrink to one line and a graph at the bottom left.
    bool neonLook = false;
    void recordFrame(float ms);
    void drawStats(redline::OverlayCanvas& canvas, glm::ivec2 screen, float scale, int textFont) const;

private:
    struct Category {
        std::string name;
        std::vector<MenuItem> items;
    };
    Category& category(const std::string& name);
    void selectTab(size_t tab);

    std::vector<Category> m_categories;
    size_t m_tab = 0;
    mutable ListView m_list;
    bool m_open = false;
    bool m_moved = false;
    std::string m_message;
    float m_messageTime = 0.0f;
    std::vector<float> m_frames = std::vector<float>(180, 0.0f);
    size_t m_frameAt = 0;
};

} // namespace sandbox::ui
