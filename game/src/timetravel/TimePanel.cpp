#include "timetravel/TimePanel.h"

#include <redline/MeshBuilder.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>

namespace sandbox::timetravel {

namespace {

const char* const kMonths[12] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};

std::string two(int n)
{
    char s[16];
    std::snprintf(s, sizeof s, "%02d", n);
    return s;
}

// The segments, 1 tall in the XY plane facing +Z, leaning a little to the right as real ones do.
constexpr float kDigitWide = 0.56f, kLetterWide = 0.62f, kThick = 0.095f, kSlant = 0.09f;

struct Segments {
    redline::MeshBuilder mb;
    glm::vec3 color;

    static glm::vec3 lean(glm::vec2 p) { return {p.x + kSlant * (p.y - 0.5f), p.y - 0.5f, 0.0f}; }
    // From a to b, pointed at both ends, a hair short of each so its neighbours stay apart.
    void bar(glm::vec2 a, glm::vec2 b, float thick)
    {
        const glm::vec2 along = glm::normalize(b - a), side(-along.y * thick * 0.5f, along.x * thick * 0.5f);
        a += along * 0.014f;
        b -= along * 0.014f;
        const glm::vec2 in = along * thick * 0.5f;
        mb.quad(lean(a + in - side), lean(b - in - side), lean(b - in + side), lean(a + in + side), color, redline::Material::Emissive);
        mb.triangle(lean(a), lean(a + in - side), lean(a + in + side), color, redline::Material::Emissive);
        mb.triangle(lean(b), lean(b - in + side), lean(b - in - side), color, redline::Material::Emissive);
    }
    std::unique_ptr<redline::Mesh> done()
    {
        for (const redline::Vertex& v : mb.data().vertices)
            mb.data().bounds.include(v.position);
        return std::make_unique<redline::Mesh>(mb.data());
    }
};

// Seven: 0 top, then clockwise to 5 top left, 6 middle.
constexpr int kSeven[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};

std::unique_ptr<redline::Mesh> sevenSegments(int on, const glm::vec3& color)
{
    Segments s{{}, color};
    const float h = kThick * 0.5f, l = -kDigitWide * 0.5f + h, r = -l, t = 1.0f - h, m = 0.5f, b = h;
    const glm::vec2 ends[7][2] = {{{l, t}, {r, t}}, {{r, t}, {r, m}}, {{r, m}, {r, b}}, {{l, b}, {r, b}}, {{l, b}, {l, m}}, {{l, m}, {l, t}}, {{l, m}, {r, m}}};
    for (int i = 0; i < 7; ++i)
        if (on >> i & 1)
            s.bar(ends[i][0], ends[i][1], kThick);
    return s.done();
}

// Fourteen: the same six round the outside, 6 and 7 the middle's halves, then the inner star:
// 8 upper left, 9 up, 10 upper right, 11 lower left, 12 down, 13 lower right.
int fourteenFor(char c)
{
    static const int letters[26] = {
        0x00F7, 0x128F, 0x0039, 0x120F, 0x00F9, 0x00F1, 0x00BD, 0x00F6, 0x1209, 0x001E, 0x2470, 0x0038, 0x0536, // A..M
        0x2136, 0x003F, 0x00F3, 0x203F, 0x20F3, 0x00ED, 0x1201, 0x003E, 0x0C30, 0x2836, 0x2D00, 0x1500, 0x0C09, // N..Z
    };
    if (c >= 'A' && c <= 'Z')
        return letters[c - 'A'];
    if (c >= '0' && c <= '9')
        return kSeven[c - '0'] | (kSeven[c - '0'] & 0x40 ? 0x80 : 0);
    return 0;
}

std::unique_ptr<redline::Mesh> fourteenSegments(int on, const glm::vec3& color)
{
    Segments s{{}, color};
    const float th = kThick * 0.86f, h = th * 0.5f, l = -kLetterWide * 0.5f + h, r = -l, t = 1.0f - h, m = 0.5f, b = h;
    const float in = th * 0.75f;
    const glm::vec2 ends[14][2] = {{{l, t}, {r, t}},
                                   {{r, t}, {r, m}},
                                   {{r, m}, {r, b}},
                                   {{l, b}, {r, b}},
                                   {{l, b}, {l, m}},
                                   {{l, m}, {l, t}},
                                   {{l, m}, {0.0f, m}},
                                   {{0.0f, m}, {r, m}},
                                   {{l + in, t - in}, {-in * 0.6f, m + in}},
                                   {{0.0f, t}, {0.0f, m}},
                                   {{in * 0.6f, m + in}, {r - in, t - in}},
                                   {{l + in, b + in}, {-in * 0.6f, m - in}},
                                   {{0.0f, b}, {0.0f, m}},
                                   {{in * 0.6f, m - in}, {r - in, b + in}}};
    for (int i = 0; i < 14; ++i)
        if (on >> i & 1)
            s.bar(ends[i][0], ends[i][1], th);
    return s.done();
}

std::unique_ptr<redline::Mesh> lamp(const glm::vec3& color)
{
    redline::MeshBuilder mb;
    mb.quad({-0.5f, -0.5f, 0.0f}, {0.5f, -0.5f, 0.0f}, {0.5f, 0.5f, 0.0f}, {-0.5f, 0.5f, 0.0f}, color, redline::Material::Emissive);
    for (const redline::Vertex& v : mb.data().vertices)
        mb.data().bounds.include(v.position);
    return std::make_unique<redline::Mesh>(mb.data());
}

int letterIndex(char c) { return c >= 'A' && c <= 'Z' ? c - 'A' : c >= '0' && c <= '9' ? 26 + c - '0' : -1; }

} // namespace

DashRow dashRow(const Date& d)
{
    DashRow r;
    r.month = kMonths[std::clamp(d.month, 1, 12) - 1];
    r.day = two(d.day);
    char y[16];
    std::snprintf(y, sizeof y, "%04d", d.year);
    r.year = y;
    r.hour = two(d.hour % 12 == 0 ? 12 : d.hour % 12);
    r.minute = two(d.minute);
    r.half = d.hour >= 12 ? 1 : 0;
    r.colon = true;
    return r;
}

DashRow dashRow(const std::string& typed, int half)
{
    DashRow r;
    auto take = [&](std::string& field, size_t at) {
        for (size_t i = 0; i < field.size() && at + i < typed.size(); ++i)
            field[i] = typed[at + i];
    };
    std::string month = "  ";
    take(month, 0);
    const int m = typed.size() >= 2 ? std::stoi(month) : 0;
    r.month = m >= 1 && m <= 12 ? std::string(kMonths[m - 1]) : month + " ";
    take(r.day, 2);
    take(r.year, 4);
    take(r.hour, 8);
    take(r.minute, 10);
    r.colon = typed.size() > 8;
    r.half = half >= 0 ? half : typed.size() < 10 ? -1 : std::stoi(r.hour) >= 12 ? 1 : 0;
    return r;
}

DashRow destinationRow(const TimeCircuits& c)
{
    if (!c.typed().empty() || c.typedHalf() >= 0)
        return dashRow(c.typed(), c.typedHalf());
    if (const Date* d = c.picked())
        return dashRow(*d);
    return c.hasDestination ? dashRow(c.destination) : DashRow{};
}

std::string dateText(const Date& d)
{
    const DashRow r = dashRow(d);
    return r.month + " " + r.day + " " + r.year + " " + r.hour + ":" + r.minute + (r.half ? " PM" : " AM");
}

TimePanelSpec::Row TimePanelSpec::laidOut(const glm::vec3& centre, const glm::vec3& right, const glm::vec3& up, float width, float height)
{
    Row row;
    row.right = glm::normalize(right);
    row.up = glm::normalize(up);
    // Thirteen figures, a gap between the fields and the lamps' column before the hour.
    const float cell = width / 16.4f, tall = std::min(height * 0.8f, cell * 1.6f);
    float x = -width * 0.5f;
    auto field = [&](Field& f, int figures) {
        f.width = cell * float(figures);
        f.height = tall;
        f.centre = centre + row.right * (x + f.width * 0.5f);
        x += f.width;
    };
    field(row.month, 3), x += cell * 0.6f;
    field(row.day, 2), x += cell * 0.6f;
    field(row.year, 4), x += cell * 0.5f;
    for (int i = 0; i < 2; ++i) {
        Field& f = i ? row.pm : row.am;
        f.width = f.height = tall * 0.16f;
        f.centre = centre + row.right * (x + cell * 0.2f) + row.up * (tall * (i ? -0.25f : 0.25f));
    }
    x += cell * 0.6f;
    field(row.hour, 2);
    for (int i = 0; i < 2; ++i) {
        Field& f = row.colon[size_t(i)];
        f.width = f.height = tall * 0.12f;
        f.centre = centre + row.right * (x + cell * 0.3f) + row.up * (tall * (i ? -0.2f : 0.2f));
    }
    x += cell * 0.6f;
    field(row.minute, 2);
    return row;
}

void TimePanel::lay(const TimePanelSpec& spec)
{
    m_spec = spec;
    m_down.assign(spec.keys.size(), 10.0f);
}

void TimePanel::load()
{
    // Lit no brighter than a real display: indoors the picture's exposure opens up, and any more would bleach them white.
    const glm::vec3 colors[3] = {glm::vec3(1.0f, 0.045f, 0.03f) * 0.2f, glm::vec3(0.05f, 1.0f, 0.16f) * 0.14f, glm::vec3(1.0f, 0.42f, 0.03f) * 0.18f};
    for (size_t i = 0; i < 3; ++i) {
        Glyphs& g = m_glyphs[i];
        for (int d = 0; d < 10; ++d)
            g.digits[size_t(d)] = sevenSegments(kSeven[d], colors[i]);
        for (int k = 0; k < 36; ++k)
            g.letters[size_t(k)] = fourteenSegments(fourteenFor(k < 26 ? char('A' + k) : char('0' + k - 26)), colors[i]);
        const glm::vec3 dark = colors[i] * 0.05f;
        g.digitDark = sevenSegments(0x7F, dark);
        g.letterDark = fourteenSegments(0x3FFF, dark);
        g.dot = lamp(colors[i]);
        g.dotDark = lamp(dark * 1.6f);
    }
    m_ready = true;
}

void TimePanel::press(const std::string& key)
{
    for (size_t i = 0; i < m_spec.keys.size(); ++i)
        if (m_spec.keys[i].name == key)
            m_down[i] = 0.0f;
}

void TimePanel::update(float dt)
{
    m_clock += dt;
    m_error = std::max(m_error - dt, 0.0f);
    for (float& t : m_down)
        t = std::min(t + dt, 10.0f);
}

float TimePanel::pressed(const std::string& key) const
{
    for (size_t i = 0; i < m_spec.keys.size(); ++i)
        if (m_spec.keys[i].name == key) {
            const float t = m_down[i]; // 40 ms down, held 50, 80 back up
            return std::clamp(t < 0.09f ? (t + 0.016f) / 0.04f : 1.0f - (t - 0.09f) / 0.08f, 0.0f, 1.0f);
        }
    return 0.0f;
}

const TimePanelSpec::Key* TimePanel::keyAt(const glm::vec3& from, const glm::vec3& along) const
{
    const TimePanelSpec::Key* best = nullptr;
    float nearest = 1e9f;
    for (const TimePanelSpec::Key& k : m_spec.keys) {
        const float toward = glm::dot(along, k.normal);
        if (toward > -1e-4f)
            continue; // from behind
        const float t = glm::dot(k.centre - from, k.normal) / toward;
        const glm::vec3 p = from + along * t - k.centre;
        if (t > 0.0f && t < nearest && std::abs(glm::dot(p, k.right)) <= k.width * 0.55f && std::abs(glm::dot(p, k.up)) <= k.height * 0.55f) {
            nearest = t;
            best = &k;
        }
    }
    return best;
}

void TimePanel::draw(const TimeCircuits& c, const glm::mat3& car, const glm::vec3& place, bool near, std::vector<redline::MeshInstance>& out) const
{
    if (!m_ready)
        return;
    auto put = [&](const redline::Mesh* mesh, const glm::vec3& at, const glm::vec3& right, const glm::vec3& up, float wide, float tall, float lift) {
        if (!mesh)
            return;
        const glm::vec3 face = glm::normalize(glm::cross(right, up));
        redline::MeshInstance m;
        m.mesh = mesh;
        m.rotation = car * glm::mat3(right * wide, up * tall, face * tall);
        m.position = place + car * (at + face * lift);
        out.push_back(m);
    };
    // Figures spread over a field, the dark segments behind the lit ones.
    auto figures = [&](const Glyphs& g, const std::string& text, const TimePanelSpec::Field& f, const glm::vec3& right, const glm::vec3& up, bool letters) {
        if (f.width <= 0.0f || text.empty())
            return;
        const float cell = f.width / float(text.size()), wide = letters ? kLetterWide : kDigitWide;
        const float tall = std::min(f.height, cell * 0.86f / wide);
        for (size_t i = 0; i < text.size(); ++i) {
            const glm::vec3 at = f.centre + right * (cell * (float(i) + 0.5f) - f.width * 0.5f);
            const int k = letters ? letterIndex(text[i]) : text[i] >= '0' && text[i] <= '9' ? text[i] - '0' : -1;
            put((letters ? g.letterDark : g.digitDark).get(), at, right, up, tall, tall, 0.0006f);
            if (k >= 0)
                put((letters ? g.letters[size_t(k)] : g.digits[size_t(k)]).get(), at, right, up, tall, tall, 0.0012f);
        }
    };
    auto dot = [&](const Glyphs& g, bool on, const TimePanelSpec::Field& f, const glm::vec3& right, const glm::vec3& up) {
        if (f.width > 0.0f)
            put((on ? g.dot : g.dotDark).get(), f.centre, right, up, f.width, f.height, 0.0012f);
    };

    const bool beat = std::fmod(m_clock, 1.0f) < 0.5f;
    const DashRow shown[3] = {destinationRow(c), dashRow(c.present), c.hasDeparted ? dashRow(c.departed) : DashRow{}};
    for (size_t r = 0; r < 3; ++r) {
        const TimePanelSpec::Row& s = m_spec.rows[r];
        const Glyphs& g = m_glyphs[r];
        const DashRow& t = shown[r];
        figures(g, t.month, s.month, s.right, s.up, true);
        figures(g, t.day, s.day, s.right, s.up, false);
        figures(g, t.year, s.year, s.right, s.up, false);
        figures(g, t.hour, s.hour, s.right, s.up, false);
        figures(g, t.minute, s.minute, s.right, s.up, false);
        dot(g, t.half == 0, s.am, s.right, s.up);
        dot(g, t.half == 1, s.pm, s.right, s.up);
        for (const TimePanelSpec::Field& f : s.colon)
            dot(g, t.colon && (r != 1 || beat), f, s.right, s.up); // the present's ticks
    }

    // The lamps: primed and ready, no fuel for the next jump, a date it won't take.
    if (!m_spec.keys.empty()) {
        const TimePanelSpec::Key& k = m_spec.keys.front(); // they face the way the keypad does
        dot(m_glyphs[1], c.hasDestination && c.primed, m_spec.lamps[0], k.right, k.up);
        dot(m_glyphs[2], c.fuel.jumpsLeft(c.present.year) < 1 && beat, m_spec.lamps[1], k.right, k.up);
        dot(m_glyphs[0], m_error > 0.0f && std::fmod(m_error, 0.3f) > 0.12f, m_spec.lamps[2], k.right, k.up);
        const bool primed = c.hasDestination && c.primed;
        dot(m_glyphs[0], !primed, m_spec.leverLamps[0], m_spec.leverRight, m_spec.leverUp);
        dot(m_glyphs[1], primed, m_spec.leverLamps[1], m_spec.leverRight, m_spec.leverUp);
    }

    // The log: every time it has left before, the newest first.
    const TimePanelSpec::Log& l = m_spec.log;
    if (!near || l.rows < 1 || l.width <= 0.0f)
        return;
    const int first = c.logTop(l.rows);
    for (int i = 0; i < l.rows; ++i) {
        const Date* d = c.been(first + i);
        if (!d)
            break;
        const bool on = first + i == c.pickedRow();
        const Glyphs& g = m_glyphs[on ? 0 : 2];
        std::string text = dateText(*d);
        const float pitch = l.height / float(l.rows);
        const float cell = l.width / float(text.size()), tall = std::min(pitch * 0.7f, cell * 0.84f / kLetterWide);
        const float y = l.height * 0.5f - pitch * (float(i) + 0.5f);
        for (size_t k = 0; k < text.size(); ++k) {
            const glm::vec3 at = l.centre + l.right * (cell * (float(k) + 0.5f) - l.width * 0.5f) + l.up * y;
            if (const int index = letterIndex(text[k]); index >= 0)
                put(g.letters[size_t(index)].get(), at, l.right, l.up, tall, tall, 0.0012f);
            else if (text[k] == ':')
                for (float off : {-0.18f, 0.18f})
                    put(g.dot.get(), at + l.up * (off * tall), l.right, l.up, tall * 0.13f, tall * 0.13f, 0.0012f);
        }
    }
}

} // namespace sandbox::timetravel
