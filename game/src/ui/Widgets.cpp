#include "ui/Widgets.h"
#include "ui/Controls.h"
#include "ui/Theme.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace sandbox::ui {

using redline::Key;
using redline::Rgba;
namespace in = redline::input;

MenuInput MenuInputReader::read(const redline::Window& w, float dt)
{
    MenuInput m;
    const glm::vec2 stick = w.padStick(false);
    const bool held[4] = {
        w.rawDown(in::key(Key::Up)) || w.rawDown(in::key(Key::W)) || w.rawDown(in::pad(in::PadUp)) || stick.y < -0.55f,
        w.rawDown(in::key(Key::Down)) || w.rawDown(in::key(Key::S)) || w.rawDown(in::pad(in::PadDown)) || stick.y > 0.55f,
        w.rawDown(in::key(Key::Left)) || w.rawDown(in::key(Key::A)) || w.rawDown(in::pad(in::PadLeft)) || stick.x < -0.55f,
        w.rawDown(in::key(Key::Right)) || w.rawDown(in::key(Key::D)) || w.rawDown(in::pad(in::PadRight)) || stick.x > 0.55f,
    };
    bool fire[4];
    for (int i = 0; i < 4; ++i) {
        // Fires on the press, then again after a pause, then quickly while held.
        fire[i] = false;
        if (held[i]) {
            const float before = m_hold[i];
            m_hold[i] += dt;
            if (before == 0.0f)
                fire[i] = true;
            else if (m_hold[i] > 0.38f) {
                const float rate = 0.065f;
                fire[i] = int((m_hold[i] - 0.38f) / rate) != int((before - 0.38f) / rate) || before <= 0.38f;
            }
        } else {
            m_hold[i] = 0.0f;
        }
    }
    m.up = fire[0];
    m.down = fire[1];
    m.left = fire[2];
    m.right = fire[3];
    m.confirm = w.rawPressed(in::key(Key::Enter)) || w.rawPressed(in::key(Key::Space)) || w.rawPressed(in::pad(in::PadA)) ||
                w.rawPressed(335 /* numpad Enter */);
    m.back = w.rawPressed(in::key(Key::Escape)) || w.rawPressed(in::key(Key::Backspace)) || w.rawPressed(in::pad(in::PadB));
    m.tabPrev = w.rawPressed(in::key(Key::Q)) || w.rawPressed(in::pad(in::PadLB)) || w.rawPressed(in::key(Key::PageUp));
    m.tabNext = w.rawPressed(in::key(Key::E)) || w.rawPressed(in::pad(in::PadRB)) || w.rawPressed(in::key(Key::PageDown)) ||
                w.rawPressed(in::key(Key::Tab));
    m.reset = w.rawPressed(in::key(Key::R)) || w.rawPressed(in::pad(in::PadY));
    m.click = w.rawPressed(in::mouse(redline::MouseButton::Left));
    m.mouseHeld = w.rawDown(in::mouse(redline::MouseButton::Left));
    m.pointer = w.cursorPosition();
    m.pointerMoved = w.cursorMoved();
    m.scroll = w.rawScroll();
    const int any = w.rawPressedAny();
    m.any = any != in::kNone;
    if (any != in::kNone)
        m_usingPad = in::isPad(any);
    if (m.pointerMoved || m.click)
        m_usingPad = false;
    if (stick.x != 0.0f || stick.y != 0.0f)
        m_usingPad = true;
    m.usingPad = m_usingPad;
    return m;
}

std::string percent(float v)
{
    return std::to_string(int(std::lround(v * 100.0f))) + "%";
}

std::string MenuItem::valueText() const
{
    switch (kind) {
    case Kind::Toggle: return getBool && getBool() ? "On" : "Off";
    case Kind::Slider: {
        const float v = getFloat ? getFloat() : 0.0f;
        if (format)
            return format(v);
        char b[32];
        std::snprintf(b, sizeof b, "%.2g", double(v));
        return b;
    }
    case Kind::Choice: {
        const int i = getInt ? getInt() : 0;
        return i >= 0 && size_t(i) < choices.size() ? choices[size_t(i)] : "";
    }
    default: return {};
    }
}

MenuItem header(const std::string& label)
{
    MenuItem m;
    m.kind = MenuItem::Kind::Header;
    m.label = label;
    return m;
}

MenuItem button(const std::string& label, const std::string& help, std::function<void()> action)
{
    MenuItem m;
    m.kind = MenuItem::Kind::Button;
    m.label = label;
    m.help = help;
    m.action = std::move(action);
    return m;
}

MenuItem toggle(const std::string& label, const std::string& help, bool* value)
{
    MenuItem m;
    m.kind = MenuItem::Kind::Toggle;
    m.label = label;
    m.help = help;
    m.getBool = [value] { return *value; };
    m.setBool = [value](bool v) { *value = v; };
    return m;
}

MenuItem slider(const std::string& label, const std::string& help, float* value, float min, float max, float step,
                std::function<std::string(float)> format)
{
    MenuItem m;
    m.kind = MenuItem::Kind::Slider;
    m.label = label;
    m.help = help;
    m.getFloat = [value] { return *value; };
    m.setFloat = [value](float v) { *value = v; };
    m.min = min;
    m.max = max;
    m.step = step;
    m.format = std::move(format);
    return m;
}

MenuItem choice(const std::string& label, const std::string& help, int* value, std::vector<std::string> choices)
{
    MenuItem m;
    m.kind = MenuItem::Kind::Choice;
    m.label = label;
    m.help = help;
    m.getInt = [value] { return *value; };
    m.setInt = [value](int v) { *value = v; };
    m.choices = std::move(choices);
    return m;
}

void ListView::setItems(std::vector<MenuItem> list)
{
    items = std::move(list);
    selected = 0;
    m_scroll = 0;
    column = 0;
    if (!items.empty() && !selectable(0))
        move(1);
}

bool ListView::selectable(size_t i) const { return i < items.size() && items[i].kind != MenuItem::Kind::Header; }

void ListView::move(int dir)
{
    if (items.empty())
        return;
    size_t i = selected;
    for (size_t n = 0; n < items.size(); ++n) {
        i = (i + items.size() + size_t(dir < 0 ? -1 : 1)) % items.size();
        if (selectable(i)) {
            if (i != selected)
                moved = true;
            selected = i;
            return;
        }
    }
}

void ListView::adjust(MenuItem& item, int dir)
{
    if (item.enabled && !item.enabled()) {
        ++rejected;
        return;
    }
    switch (item.kind) {
    case MenuItem::Kind::Toggle:
        item.setBool(!item.getBool());
        changed = true;
        break;
    case MenuItem::Kind::Slider: {
        const float v = std::clamp(item.getFloat() + item.step * float(dir), item.min, item.max);
        // Land exactly on the steps (no 0.30000001).
        const float snapped = item.min + std::round((v - item.min) / item.step) * item.step;
        if (snapped != item.getFloat()) {
            item.setFloat(std::clamp(snapped, item.min, item.max));
            changed = true;
        }
        break;
    }
    case MenuItem::Kind::Choice: {
        const int n = int(item.choices.size());
        if (n > 0) {
            item.setInt((item.getInt() + dir + n) % n);
            changed = true;
        }
        break;
    }
    default: break;
    }
}

void ListView::handle(const MenuInput& in)
{
    changed = moved = activated = false;
    captureColumn = -1;
    rejected = 0;
    if (items.empty())
        return;
    if (in.up)
        move(-1);
    if (in.down)
        move(1);
    MenuItem& item = items[selected];
    if (item.kind == MenuItem::Kind::Binding) {
        if (in.left && column > 0) {
            --column;
            moved = true;
        }
        if (in.right && column < 2) {
            ++column;
            moved = true;
        }
        if (in.confirm)
            captureColumn = column;
    } else {
        if (in.left)
            adjust(item, -1);
        if (in.right)
            adjust(item, 1);
        if (in.confirm) {
            if (item.kind == MenuItem::Kind::Button) {
                if (item.enabled && !item.enabled())
                    ++rejected;
                else if (item.action) {
                    item.action();
                    activated = true;
                }
            } else {
                adjust(item, 1);
            }
        }
    }
    if (in.reset && item.reset) {
        item.reset();
        changed = true;
    }

    // Mouse: hover picks a row, clicking changes it.
    const glm::vec2 p = in.pointer - m_top;
    const bool inside = p.x >= 0.0f && p.y >= 0.0f && p.x < m_size.x && p.y < m_size.y;
    if (in.scroll != 0.0f && m_visible > 0) {
        const int maxScroll = std::max(0, int(items.size()) - int(m_visible));
        m_scroll = size_t(std::clamp(int(m_scroll) - int(in.scroll * 2.0f), 0, maxScroll));
    }
    if (inside && (in.pointerMoved || in.click)) {
        const size_t row = m_scroll + size_t(p.y / m_rowH);
        if (selectable(row) && row != selected) {
            selected = row;
            moved = true;
        }
        if (selectable(row) && in.click) {
            MenuItem& it = items[row];
            const float vx = in.pointer.x - m_valueX;
            if (it.kind == MenuItem::Kind::Binding) {
                if (vx >= 0.0f) {
                    column = std::clamp(int(vx / (m_valueW / 3.0f)), 0, 2);
                    captureColumn = column;
                }
            } else if (it.kind == MenuItem::Kind::Slider && vx >= 0.0f) {
                if (!it.enabled || it.enabled()) {
                    const float k = std::clamp(vx / (m_valueW * 0.62f), 0.0f, 1.0f);
                    const float v = it.min + std::round(k * (it.max - it.min) / it.step) * it.step;
                    it.setFloat(std::clamp(v, it.min, it.max));
                    changed = true;
                }
            } else if (it.kind == MenuItem::Kind::Choice && vx >= 0.0f) {
                adjust(it, vx < m_valueW * 0.25f ? -1 : 1);
            } else if (it.kind == MenuItem::Kind::Button) {
                if (it.enabled && !it.enabled())
                    ++rejected;
                else if (it.action) {
                    it.action();
                    activated = true;
                }
            } else {
                adjust(it, 1);
            }
        }
    }
    // Dragging a slider.
    if (inside && in.mouseHeld && !in.click && selectable(selected) && items[selected].kind == MenuItem::Kind::Slider &&
        in.pointerMoved) {
        MenuItem& it = items[selected];
        const float vx = in.pointer.x - m_valueX;
        if (vx >= 0.0f && vx <= m_valueW * 0.7f && (!it.enabled || it.enabled())) {
            const float k = std::clamp(vx / (m_valueW * 0.62f), 0.0f, 1.0f);
            const float v = std::clamp(it.min + std::round(k * (it.max - it.min) / it.step) * it.step, it.min, it.max);
            if (v != it.getFloat()) {
                it.setFloat(v);
                changed = true;
            }
        }
    }
}

void ListView::draw(redline::OverlayCanvas& c, glm::vec2 top, glm::vec2 size, const ListStyle& st,
                    const std::vector<redline::InputBinding>* bindings, int capturing, bool usingPad)
{
    (void)usingPad;
    const float s = st.scale;
    const float rowH = rowHeight(st);
    m_top = top;
    m_size = size;
    m_rowH = rowH;
    m_visible = size_t(std::max(1.0f, std::floor(size.y / rowH)));
    // Keep the selection on screen.
    if (selected < m_scroll)
        m_scroll = selected;
    if (selected >= m_scroll + m_visible)
        m_scroll = selected - m_visible + 1;
    if (m_scroll > 0 && m_scroll < items.size() && selectable(m_scroll) && items[m_scroll - 1].kind == MenuItem::Kind::Header &&
        selected == m_scroll)
        --m_scroll; // show the heading of the first section on screen
    const float valueX = top.x + size.x * st.valueColumn;
    const float valueW = size.x - (valueX - top.x) - 18.0f * s;
    m_valueX = valueX;
    m_valueW = valueW;
    const float px = 22.0f * s;
    // The list's highlight colours: red and gold, or the neon room's pink and mint.
    auto accent = [&](float a = 1.0f) { return st.neon ? Rgba{0.86f, 0.42f, 1.0f, a} : theme::red(a); };
    auto accent2 = [&](float a = 1.0f) { return st.neon ? Rgba{0.42f, 1.0f, 0.78f, a} : theme::gold(a); };
    const Rgba labelOn = theme::text(st.highContrast ? 1.0f : 0.92f);
    const Rgba labelOff = theme::muted(st.highContrast ? 0.75f : 0.5f);

    for (size_t i = m_scroll; i < items.size() && i < m_scroll + m_visible; ++i) {
        const MenuItem& it = items[i];
        const float y = top.y + float(i - m_scroll) * rowH;
        const float base = y + rowH * 0.5f + c.capHeight(px) * 0.5f;
        if (it.kind == MenuItem::Kind::Header) {
            c.setFont(theme::kTitleFont);
            c.text(it.label, {top.x + 18.0f * s, y + rowH * 0.78f}, 26.0f * s, accent(0.95f));
            const float w = c.textWidth(it.label, 26.0f * s);
            c.rect({top.x + 30.0f * s + w, y + rowH * 0.62f}, {size.x - w - 48.0f * s, std::max(1.0f, 1.5f * s)},
                   accent(0.35f));
            continue;
        }
        const bool sel = i == selected;
        const bool on = !it.enabled || it.enabled();
        if (sel) {
            c.horizontalGradient({top.x, y + 2.0f * s}, {size.x, rowH - 4.0f * s}, accent(st.highContrast ? 0.55f : 0.34f),
                                 accent(0.05f));
            c.rect({top.x, y + 2.0f * s}, {4.0f * s, rowH - 4.0f * s}, accent());
            if (st.highContrast)
                c.frame({top.x, y + 2.0f * s}, {size.x, rowH - 4.0f * s}, 2.0f * s, theme::text(0.9f));
        } else if (st.highContrast) {
            c.rect({top.x, y + 2.0f * s}, {size.x, rowH - 4.0f * s}, Rgba::black(0.5f));
        }
        c.setFont(st.textFont);
        c.text(it.label, {top.x + 20.0f * s, base}, px, on ? (sel ? theme::text() : labelOn) : labelOff);

        const Rgba valCol = on ? theme::text(sel ? 1.0f : 0.85f) : labelOff;
        switch (it.kind) {
        case MenuItem::Kind::Toggle: {
            const bool v = it.getBool();
            const glm::vec2 sw{valueX, y + rowH * 0.5f - 11.0f * s};
            const glm::vec2 swSize{48.0f * s, 22.0f * s};
            c.rect(sw, swSize, v ? accent(on ? 0.95f : 0.4f) : Rgba{1, 1, 1, 0.12f});
            c.frame(sw, swSize, std::max(1.0f, 1.5f * s), theme::text(on ? 0.6f : 0.25f));
            const float knob = 16.0f * s;
            c.rect({v ? sw.x + swSize.x - knob - 3.0f * s : sw.x + 3.0f * s, sw.y + 3.0f * s}, {knob, knob}, theme::text(on ? 1.0f : 0.4f));
            c.text(v ? "ON" : "OFF", {sw.x + swSize.x + 14.0f * s, base}, px * 0.9f, valCol);
            break;
        }
        case MenuItem::Kind::Slider: {
            const float v = it.getFloat();
            const float k = it.max > it.min ? (v - it.min) / (it.max - it.min) : 0.0f;
            const float tw = valueW * 0.62f;
            const float ty = y + rowH * 0.5f;
            c.rect({valueX, ty - 2.0f * s}, {tw, 4.0f * s}, Rgba{1, 1, 1, 0.16f});
            c.rect({valueX, ty - 2.0f * s}, {tw * k, 4.0f * s}, accent(on ? 1.0f : 0.4f));
            c.rect({valueX + tw * k - 5.0f * s, ty - 10.0f * s}, {10.0f * s, 20.0f * s}, theme::text(on ? 1.0f : 0.4f));
            c.text(it.valueText(), {valueX + valueW, base}, px * 0.9f, valCol, redline::TextAlign::Right);
            break;
        }
        case MenuItem::Kind::Choice: {
            const float cx = valueX + valueW * 0.5f, ay = y + rowH * 0.5f, a = 6.0f * s;
            const Rgba arrow = sel && on ? accent() : theme::muted(on ? 0.7f : 0.3f);
            c.triangle({valueX + 4.0f * s, ay}, {valueX + 4.0f * s + a * 1.4f, ay - a}, {valueX + 4.0f * s + a * 1.4f, ay + a}, arrow);
            c.triangle({valueX + valueW - 4.0f * s, ay}, {valueX + valueW - 4.0f * s - a * 1.4f, ay + a},
                       {valueX + valueW - 4.0f * s - a * 1.4f, ay - a}, arrow);
            c.text(it.valueText(), {cx, base}, px * 0.9f, valCol, redline::TextAlign::Center);
            break;
        }
        case MenuItem::Kind::Button: {
            const float ay = y + rowH * 0.5f, a = 6.0f * s;
            const float ax = valueX + valueW - 6.0f * s;
            c.triangle({ax, ay}, {ax - a * 1.4f, ay + a}, {ax - a * 1.4f, ay - a}, sel && on ? accent() : theme::muted(on ? 0.6f : 0.25f));
            break;
        }
        case MenuItem::Kind::Binding: {
            if (!bindings || it.binding >= bindings->size())
                break;
            const redline::InputBinding& b = (*bindings)[it.binding];
            const int codes[3] = {b.keys[0], b.keys[1], b.pad};
            const float cw = valueW / 3.0f;
            for (int col = 0; col < 3; ++col) {
                const glm::vec2 cell{valueX + cw * float(col) + 3.0f * s, y + 6.0f * s};
                const glm::vec2 cellSize{cw - 6.0f * s, rowH - 12.0f * s};
                const bool active = sel && column == col;
                c.rect(cell, cellSize, active ? Rgba{1, 1, 1, 0.14f} : Rgba{1, 1, 1, 0.05f});
                if (active)
                    c.frame(cell, cellSize, std::max(1.0f, 2.0f * s), accent());
                std::string label;
                Rgba col2 = theme::text(0.9f);
                if (sel && capturing == col) {
                    label = col == 2 ? "PRESS A BUTTON" : "PRESS A KEY";
                    col2 = accent2();
                } else {
                    label = codes[col] < 0 ? "-" : redline::input::codeName(codes[col]);
                    if (codes[col] >= 0 && !clashes(*bindings, it.binding, codes[col]).empty())
                        col2 = Rgba{1.0f, 0.45f, 0.4f, 1.0f};
                    if (codes[col] < 0)
                        col2 = theme::muted(0.5f);
                }
                float lp = px * 0.78f;
                while (lp > 10.0f && c.textWidth(label, lp) > cellSize.x - 10.0f * s)
                    lp *= 0.9f;
                c.text(label, {cell.x + cellSize.x * 0.5f, cell.y + cellSize.y * 0.5f + c.capHeight(lp) * 0.5f}, lp, col2,
                       redline::TextAlign::Center);
            }
            if (b.toggle)
                c.text("TOGGLE", {valueX - 12.0f * s, base}, px * 0.6f, accent2(0.9f), redline::TextAlign::Right);
            break;
        }
        default: break;
        }
    }
    // Scroll bar.
    if (items.size() > m_visible) {
        const float h = size.y * float(m_visible) / float(items.size());
        const float yb = top.y + (size.y - h) * float(m_scroll) / float(items.size() - m_visible);
        c.rect({top.x + size.x + 6.0f * s, top.y}, {3.0f * s, size.y}, Rgba{1, 1, 1, 0.08f});
        c.rect({top.x + size.x + 6.0f * s, yb}, {3.0f * s, h}, accent(0.8f));
    }
    c.setFont(theme::kTitleFont);
}

} // namespace sandbox::ui
