#include "showroom/CustomizeMenu.h"

#include "Cars.h"
#include "CarModels.h"
#include "showroom/NeonRoom.h"
#include "ui/Theme.h"

#include "redline/Overlay.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace sandbox::showroom {

namespace {
using redline::Rgba;
namespace theme = sandbox::ui::theme;

constexpr const char* kPages[] = {"PAINT", "FINISH", "WEAR", "WASH", "LIGHTS"};
constexpr int kPageCount = int(sizeof(kPages) / sizeof(kPages[0]));
constexpr const char* kPageHelp[] = {
    "The body colour. Highlight to see it on the car.",
    "Solid, or metallic: flake under the clear coat that sparkles in the light.",
    "How the years show: stone chips, faded clear coat, pitted chrome, rust.",
    "Road grime on the sills and arches, or a full mud wash.",
    "Parking lights and headlights, to see the lamps lit.",
};

Rgba mint(float a = 1.0f)
{
    const glm::vec3 c = glm::pow(glm::clamp(mintColor(), 0.0f, 1.0f), glm::vec3(1.0f / 2.2f));
    return {c.r, c.g, c.b, a};
}
Rgba pink(float a = 1.0f)
{
    const glm::vec3 c = glm::pow(glm::clamp(pinkColor(), 0.0f, 1.0f), glm::vec3(1.0f / 2.2f));
    return {c.r, c.g, c.b, a};
}
Rgba navy(float a) { return {0.035f, 0.045f, 0.09f, a}; }

const char* kWear[] = {"Showroom new", "A few years old", "Tired", "Rusting"};
const float kDirt[] = {0.0f, 0.35f, 0.65f, 1.0f};
const char* kDirtName[] = {"Just washed", "Road grime", "Filthy", "Mud wash"};
} // namespace

const std::vector<CustomizeMenu::Chip>& CustomizeMenu::paintChart()
{
    // Linear colours (what MeshInstance::params carries), each a real automotive shade.
    static const std::vector<Chip> chart = {
        {"Arctic White", {0.82f, 0.83f, 0.84f}},     {"Classic Black", {0.010f, 0.010f, 0.011f}},
        {"Gunmetal", {0.055f, 0.060f, 0.068f}},      {"Silver Frost", {0.46f, 0.47f, 0.49f}},
        {"Race Red", {0.62f, 0.018f, 0.018f}},       {"Candy Apple", {0.38f, 0.004f, 0.012f}},
        {"Lakefront Blue", {0.012f, 0.085f, 0.36f}}, {"Midnight Navy", {0.008f, 0.014f, 0.06f}},
        {"Lakefront Teal", {0.010f, 0.25f, 0.22f}},  {"Racing Green", {0.010f, 0.08f, 0.03f}},
        {"Taxi Yellow", {0.80f, 0.52f, 0.010f}},     {"Sunset Orange", {0.85f, 0.18f, 0.012f}},
        {"Neon Mint", {0.22f, 0.78f, 0.52f}},        {"Neon Pink", {0.80f, 0.12f, 0.50f}},
        {"Royal Purple", {0.12f, 0.025f, 0.32f}},    {"Desert Tan", {0.40f, 0.28f, 0.15f}},
    };
    return chart;
}

CustomizeMenu::Look CustomizeMenu::lookOf(const Car& car)
{
    return {car.paint.linear, car.paint.metallic, car.age, car.dirt, car.headlights};
}
void CustomizeMenu::apply(const Look& l, Car& car)
{
    car.paint.linear = l.paint;
    car.paint.metallic = l.metallic;
    car.age = l.age;
    car.dirt = l.dirt;
    car.headlights = l.headlights;
}

void CustomizeMenu::open(const Car& car, NeonRoom& room)
{
    m_open = true;
    m_carId = car.id;
    m_page = -1;
    m_row = m_topRow = 0;
    m_note.clear();
    room.setMenuSide(MenuSide::Left);
    room.frameWhole();
    room.snap();
}

std::vector<std::string> CustomizeMenu::rows(int page, const Car& car) const
{
    (void)car;
    std::vector<std::string> out;
    switch (page) {
    case -1:
        for (const char* p : kPages)
            out.push_back(p);
        break;
    case 0:
        for (const Chip& c : paintChart())
            out.push_back(c.name);
        break;
    case 1:
        out = {"Solid", "Metallic"};
        break;
    case 2:
        out.assign(std::begin(kWear), std::end(kWear));
        break;
    case 3:
        out.assign(std::begin(kDirtName), std::end(kDirtName));
        break;
    case 4:
        out = {"Off", "On"};
        break;
    default:
        break;
    }
    return out;
}

int CustomizeMenu::current(int page, const Look& car) const
{
    switch (page) {
    case 0: {
        int best = 0;
        float bestD = 1e9f;
        for (size_t i = 0; i < paintChart().size(); ++i) {
            const float d = glm::length(paintChart()[i].linear - car.paint);
            if (d < bestD) {
                bestD = d;
                best = int(i);
            }
        }
        return bestD < 0.02f ? best : -1; // its factory colour (not on the chart): nothing ticked
    }
    case 1: return car.metallic ? 1 : 0;
    case 2: return std::clamp(car.age, 0, 3);
    case 3: {
        int best = 0;
        for (int i = 0; i < 4; ++i)
            if (std::abs(kDirt[i] - car.dirt) < std::abs(kDirt[best] - car.dirt))
                best = i;
        return best;
    }
    case 4: return car.headlights ? 1 : 0;
    default: return -1;
    }
}

void CustomizeMenu::preview(int page, int row, Car& car)
{
    apply(m_pageStart, car);
    switch (page) {
    case 0: car.paint.linear = paintChart()[size_t(std::clamp(row, 0, int(paintChart().size()) - 1))].linear; break;
    case 1: car.paint.metallic = row == 1; break;
    case 2: car.age = std::clamp(row, 0, 3); break;
    case 3: car.dirt = kDirt[std::clamp(row, 0, 3)]; break;
    case 4: car.headlights = row == 1; break;
    default: break;
    }
}

void CustomizeMenu::aim(int page, const CarModelData& model, NeonRoom& room)
{
    const glm::vec3 h = model.halfExtents, c = model.center;
    const float len = h.z;
    switch (page) {
    case 2: // wear: along the side, where chips and fading show
        room.focus(glm::vec3(0.0f, c.y, c.z), std::max(len * 1.55f, 3.0f), 1.35f, 0.12f);
        break;
    case 3: // wash: the front wheel arch and sill
        room.focus(glm::vec3(h.x * 0.6f, c.y * 0.55f, c.z + len * 0.55f), std::max(len * 0.85f, 2.0f), 0.9f, 0.06f);
        break;
    case 4: // lights: the nose, head on
        room.focus(glm::vec3(0.0f, c.y * 0.8f, c.z + len * 0.8f), std::max(len * 1.05f, 2.4f), 0.28f, 0.10f);
        break;
    default: // paint, finish, the top list: the whole thing, three-quarter front
        room.frameWhole();
        break;
    }
}

void CustomizeMenu::go(int page, int row, Car& car, const CarModelData& model, NeonRoom& room)
{
    m_page = std::clamp(page, -1, kPageCount - 1);
    m_pageStart = lookOf(car);
    m_row = std::max(row, 0);
    const int n = int(rows(m_page, car).size());
    m_row = n > 0 ? std::min(m_row, n - 1) : 0;
    if (m_page >= 0) {
        m_topRow = m_page;
        preview(m_page, m_row, car);
    }
    aim(m_page, model, room);
}

CustomizeMenu::Result CustomizeMenu::handle(const Input& in, Car& car, const CarModelData& model, NeonRoom& room)
{
    if (!m_open)
        return Result::None;
    m_noteTime = std::max(m_noteTime - 1.0f / 60.0f, 0.0f);
    room.orbit(in.orbit.x, in.orbit.y);
    if (in.zoom != 0.0f)
        room.zoom(std::pow(0.9f, in.zoom));
    if (in.resetView)
        aim(m_page, model, room);
    const int n = int(rows(m_page, car).size());
    if (n > 0 && (in.up || in.down)) {
        m_row = (m_row + (in.down ? 1 : -1) + n) % n;
        if (m_page >= 0)
            preview(m_page, m_row, car);
    }
    if (in.confirm) {
        if (m_page < 0) {
            m_topRow = m_row;
            m_page = m_row;
            m_pageStart = lookOf(car);
            const int now = current(m_page, m_pageStart);
            m_row = std::max(now, 0);
            preview(m_page, m_row, car);
            aim(m_page, model, room);
        } else {
            m_note = std::string("Kept: ") + rows(m_page, car)[size_t(m_row)];
            m_noteTime = 2.5f;
            m_pageStart = lookOf(car); // kept
            m_page = -1;
            m_row = m_topRow;
            aim(m_page, model, room);
        }
    } else if (in.back) {
        if (m_page < 0) {
            m_open = false;
            return Result::Closed;
        }
        apply(m_pageStart, car); // as it was
        m_page = -1;
        m_row = m_topRow;
        aim(m_page, model, room);
    }
    return Result::None;
}

void CustomizeMenu::draw(redline::OverlayCanvas& c, glm::ivec2 screen, float s, int titleFont, int textFont, const Car& car,
                         const CarDesign& design) const
{
    if (!m_open)
        return;
    const glm::vec2 size(screen);
    const float w = std::min(470.0f * s, size.x * 0.4f);
    const glm::vec2 top{48.0f * s, 64.0f * s};
    // The vehicle's name, big, over the room (top left), in the tubes' colours.
    c.setFont(titleFont);
    c.text(design.make, {top.x, top.y + 20.0f * s}, 24.0f * s, pink(0.95f));
    c.text(design.model, {top.x, top.y + 76.0f * s}, 58.0f * s, theme::text());
    c.rect({top.x, top.y + 92.0f * s}, {120.0f * s, 3.0f * s}, mint());
    // The list: a dark glass panel with a thin neon edge.
    const float listTop = top.y + 124.0f * s;
    const std::vector<std::string> list = rows(m_page, car);
    const float rowH = 46.0f * s;
    const float headH = 54.0f * s;
    // The page's help sits inside the panel, under the rows (on the open floor below it, it stood on
    // the tubes' bright reflections and couldn't be read).
    c.setFont(textFont);
    const std::vector<std::string> help = m_page >= 0 ? theme::wrap(c, kPageHelp[m_page], 18.0f * s, w - 44.0f * s)
                                                       : std::vector<std::string>{};
    const float helpH = help.empty() ? 0.0f : 20.0f * s + 24.0f * float(help.size()) * s;
    const float panelH = headH + rowH * float(list.size()) + 16.0f * s + helpH;
    c.rect({top.x, listTop}, {w, panelH}, navy(0.72f));
    c.frame({top.x, listTop}, {w, panelH}, 1.5f * s, mint(0.55f));
    c.setFont(titleFont);
    const std::string head = m_page < 0 ? "CUSTOMIZE" : kPages[m_page];
    c.text(head, {top.x + 22.0f * s, listTop + 38.0f * s}, 30.0f * s, mint());
    if (m_page >= 0)
        c.text("CUSTOMIZE", {top.x + w - 22.0f * s, listTop + 36.0f * s}, 18.0f * s, theme::muted(0.7f), redline::TextAlign::Right);
    // The highlighted row is what the car wears now (a preview); "on now" marks what it had when the page opened.
    const int startTick = m_page >= 0 ? current(m_page, m_pageStart) : -1;
    c.setFont(textFont);
    for (size_t i = 0; i < list.size(); ++i) {
        const float y = listTop + headH + rowH * float(i);
        const bool on = int(i) == m_row;
        if (on) {
            c.horizontalGradient({top.x + 6.0f * s, y + 4.0f * s}, {w - 12.0f * s, rowH - 8.0f * s}, mint(0.30f), pink(0.10f));
            c.rect({top.x + 6.0f * s, y + 4.0f * s}, {4.0f * s, rowH - 8.0f * s}, mint());
        }
        float x = top.x + 26.0f * s;
        if (m_page == 0) { // a paint chip
            const glm::vec3 lin = paintChart()[i].linear;
            const glm::vec3 srgb = glm::pow(glm::clamp(lin, 0.0f, 1.0f), glm::vec3(1.0f / 2.2f));
            c.rect({x, y + 12.0f * s}, {22.0f * s, 22.0f * s}, Rgba{srgb.r, srgb.g, srgb.b, 1.0f});
            c.frame({x, y + 12.0f * s}, {22.0f * s, 22.0f * s}, 1.0f * s, theme::text(0.4f));
            x += 36.0f * s;
        }
        c.text(list[i], {x, y + 31.0f * s}, 22.0f * s, on ? theme::text() : theme::text(0.72f));
        if (m_page < 0)
            c.text(">", {top.x + w - 26.0f * s, y + 31.0f * s}, 22.0f * s, on ? mint() : theme::muted(0.5f), redline::TextAlign::Right);
        else if (int(i) == startTick && !on)
            c.text("on now", {top.x + w - 26.0f * s, y + 31.0f * s}, 17.0f * s, pink(0.8f), redline::TextAlign::Right);
    }
    // Help for the page (inside the panel), what was just kept, and the keys.
    float hy = listTop + headH + rowH * float(list.size()) + 16.0f * s;
    if (!help.empty()) {
        c.rect({top.x + 22.0f * s, hy}, {w - 44.0f * s, std::max(1.0f, 1.0f * s)}, mint(0.25f));
        hy += 26.0f * s;
        c.setFont(textFont);
        for (const std::string& line : help) {
            c.text(line, {top.x + 22.0f * s, hy}, 18.0f * s, theme::muted(0.95f));
            hy += 24.0f * s;
        }
    }
    if (m_noteTime > 0.0f) {
        const float ny = listTop + panelH + 12.0f * s;
        c.rect({top.x, ny}, {w, 36.0f * s}, navy(0.8f * std::min(m_noteTime, 1.0f)));
        c.text(m_note, {top.x + 22.0f * s, ny + 25.0f * s}, 20.0f * s, mint(std::min(m_noteTime, 1.0f)));
    }
    c.verticalGradient({0.0f, size.y - 90.0f * s}, {size.x, 90.0f * s}, navy(0.0f), navy(0.95f));
    c.text("ENTER  choose     BACKSPACE  back     DRAG / Q E  turn     WHEEL  zoom     R  reset view",
           {size.x * 0.5f, size.y - 34.0f * s}, 17.0f * s, theme::muted(0.75f), redline::TextAlign::Center);
}

} // namespace sandbox::showroom
