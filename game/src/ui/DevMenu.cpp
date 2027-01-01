#include "ui/DevMenu.h"
#include "ui/Theme.h"

#include <algorithm>
#include <cstdio>

namespace sandbox::ui {

using redline::Rgba;

DevMenu::Category& DevMenu::category(const std::string& name)
{
    for (Category& c : m_categories)
        if (c.name == name)
            return c;
    m_categories.push_back({name, {}});
    return m_categories.back();
}

void DevMenu::addButton(const std::string& cat, const std::string& label, const std::string& help, std::function<void()> action)
{
    category(cat).items.push_back(button(label, help, std::move(action)));
}

bool DevMenu::press(const std::string& label)
{
    for (Category& c : m_categories)
        for (MenuItem& m : c.items)
            if (m.kind == MenuItem::Kind::Button && m.label == label && m.action) {
                m.action();
                return true;
            }
    return false;
}

void DevMenu::addToggle(const std::string& cat, const std::string& label, const std::string& help, std::function<bool()> get,
                        std::function<void(bool)> set)
{
    MenuItem m;
    m.kind = MenuItem::Kind::Toggle;
    m.label = label;
    m.help = help;
    m.getBool = std::move(get);
    m.setBool = std::move(set);
    category(cat).items.push_back(std::move(m));
}

void DevMenu::addChoice(const std::string& cat, const std::string& label, const std::string& help,
                        std::vector<std::string> choices, std::function<int()> get, std::function<void(int)> set)
{
    MenuItem m;
    m.kind = MenuItem::Kind::Choice;
    m.label = label;
    m.help = help;
    m.choices = std::move(choices);
    m.getInt = std::move(get);
    m.setInt = std::move(set);
    category(cat).items.push_back(std::move(m));
}

void DevMenu::addSlider(const std::string& cat, const std::string& label, const std::string& help, float min, float max,
                        float step, std::function<float()> get, std::function<void(float)> set,
                        std::function<std::string(float)> format)
{
    MenuItem m;
    m.kind = MenuItem::Kind::Slider;
    m.label = label;
    m.help = help;
    m.min = min;
    m.max = max;
    m.step = step;
    m.getFloat = std::move(get);
    m.setFloat = std::move(set);
    m.format = std::move(format);
    category(cat).items.push_back(std::move(m));
}

void DevMenu::addHeader(const std::string& cat, const std::string& label) { category(cat).items.push_back(header(label)); }

void DevMenu::selectTab(size_t tab)
{
    if (m_categories.empty())
        return;
    m_tab = std::min(tab, m_categories.size() - 1);
    m_list.setItems(m_categories[m_tab].items);
}

void DevMenu::setOpen(bool open)
{
    if (open && !m_open)
        selectTab(m_tab);
    m_open = open;
}

void DevMenu::handle(const MenuInput& in, float dt)
{
    m_messageTime = std::max(0.0f, m_messageTime - dt);
    m_moved = false;
    if (!m_open || m_categories.empty())
        return;
    if (in.tabPrev || in.tabNext) {
        selectTab((m_tab + m_categories.size() + (in.tabNext ? 1 : m_categories.size() - 1)) % m_categories.size());
        m_moved = true;
        return;
    }
    m_list.handle(in);
    m_moved = m_list.moved || m_list.changed;
}

std::string DevMenu::spoken() const
{
    const MenuItem* it = m_list.current();
    if (!it)
        return {};
    const std::string v = it->valueText();
    return it->label + (v.empty() ? "" : ", " + v);
}

void DevMenu::draw(redline::OverlayCanvas& c, glm::ivec2 screen, float s, int textFont) const
{
    if (!m_open)
        return;
    const glm::vec2 size(screen);
    const float w = std::min(620.0f * s, size.x * 0.5f);
    const glm::vec2 top{size.x - w - 24.0f * s, 24.0f * s};
    const glm::vec2 panel{w, size.y - 48.0f * s};
    c.rect(top, panel, theme::panel(0.88f));
    c.rect(top, {panel.x, 4.0f * s}, theme::gold());
    c.setFont(theme::kTitleFont);
    c.text("DEV MENU", {top.x + 22.0f * s, top.y + 52.0f * s}, 40.0f * s, theme::gold());
    c.setFont(textFont);
    c.text("~ close   Q / E tab   R reset", {top.x + w - 22.0f * s, top.y + 46.0f * s}, 17.0f * s, theme::muted(0.8f),
           redline::TextAlign::Right);
    // Tabs: as many rows as they need, so every tab stays inside the panel however many there are.
    const float left = top.x + 22.0f * s, right = top.x + w - 16.0f * s;
    const float tabSize = 21.0f * s, rowH = 34.0f * s;
    float x = left;
    float ty = top.y + 92.0f * s;
    c.setFont(theme::kTitleFont);
    for (size_t i = 0; i < m_categories.size(); ++i) {
        const float tw = c.textWidth(m_categories[i].name, tabSize);
        if (x > left && x + tw > right) { // the next row
            x = left;
            ty += rowH;
        }
        if (i == m_tab)
            c.rect({x - 6.0f * s, ty - 22.0f * s}, {tw + 12.0f * s, 30.0f * s}, theme::gold(0.9f));
        c.text(m_categories[i].name, {x, ty}, tabSize, i == m_tab ? Rgba::black() : theme::text(0.75f));
        x += tw + 20.0f * s;
    }
    // The list.
    const float listTop = ty + 22.0f * s;
    const float helpH = 86.0f * s;
    ListStyle st;
    st.scale = s * 0.9f;
    st.textFont = textFont;
    st.valueColumn = 0.55f;
    m_list.draw(c, {top.x + 10.0f * s, listTop}, {w - 36.0f * s, panel.y - (listTop - top.y) - helpH}, st, nullptr, -1, false);
    // Help for the focused row, and the last thing that happened.
    c.setFont(textFont);
    float hy = top.y + panel.y - helpH + 26.0f * s;
    if (const MenuItem* it = m_list.current(); it && !it->help.empty())
        for (const std::string& line : theme::wrap(c, it->help, 18.0f * s, w - 44.0f * s)) {
            c.text(line, {top.x + 22.0f * s, hy}, 18.0f * s, theme::muted(0.95f));
            hy += 24.0f * s;
        }
    if (m_messageTime > 0.0f)
        c.text(m_message, {top.x + 22.0f * s, top.y + panel.y - 16.0f * s}, 19.0f * s, theme::gold(std::min(1.0f, m_messageTime)));
    c.setFont(theme::kTitleFont);
}

void DevMenu::recordFrame(float ms)
{
    m_frames[m_frameAt] = ms;
    m_frameAt = (m_frameAt + 1) % m_frames.size();
}

void DevMenu::drawStats(redline::OverlayCanvas& c, glm::ivec2 screen, float s, int textFont) const
{
    (void)screen;
    if (!showStats)
        return;
    std::vector<std::string> lines = statsLines ? statsLines() : std::vector<std::string>{};
    float avg = 0.0f, worst = 0.0f;
    for (float f : m_frames) {
        avg += f;
        worst = std::max(worst, f);
    }
    avg /= float(m_frames.size());
    char head[96];
    std::snprintf(head, sizeof head, "%.0f FPS   %.1f ms   worst %.1f ms", avg > 0.0f ? 1000.0f / avg : 0.0, double(avg), double(worst));
    lines.insert(lines.begin(), head);
    const float w = 430.0f * s, lineH = 21.0f * s, graphH = 60.0f * s;
    const glm::vec2 top{18.0f * s, 18.0f * s};
    const float h = 14.0f * s + lineH * float(lines.size()) + graphH + 12.0f * s;
    c.rect(top, {w, h}, Rgba::black(0.6f));
    c.setFont(textFont);
    float y = top.y + 24.0f * s;
    for (size_t i = 0; i < lines.size(); ++i) {
        c.text(lines[i], {top.x + 12.0f * s, y}, 17.0f * s, i == 0 ? theme::gold() : theme::text(0.9f));
        y += lineH;
    }
    // Frame-time graph: green under 16.7 ms (60 FPS), amber to 33 ms, red beyond.
    const glm::vec2 g{top.x + 12.0f * s, y};
    const float gw = w - 24.0f * s;
    c.rect({g.x, g.y + graphH - graphH * (16.7f / 50.0f)}, {gw, 1.0f}, theme::text(0.25f));
    const float bw = gw / float(m_frames.size());
    for (size_t i = 0; i < m_frames.size(); ++i) {
        const float f = m_frames[(m_frameAt + i) % m_frames.size()];
        const float bh = std::min(f / 50.0f, 1.0f) * graphH;
        const Rgba col = f < 17.5f ? Rgba{0.35f, 0.9f, 0.45f, 0.9f} : f < 34.0f ? Rgba{1.0f, 0.75f, 0.25f, 0.9f} : theme::red(0.95f);
        c.rect({g.x + bw * float(i), g.y + graphH - bh}, {std::max(bw - 0.5f, 1.0f), bh}, col);
    }
    c.setFont(theme::kTitleFont);
}

} // namespace sandbox::ui
