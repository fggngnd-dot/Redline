#include "timetravel/Newspaper.h"

#include "Random.h"
#include "springfield/Calendar.h"

#include <redline/Log.h>
#include <redline/Textures.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <glm/common.hpp>
#include <glm/vec3.hpp>
#include <sstream>

namespace sandbox::timetravel {

using redline::Font;
using redline::Rgba;

namespace {

constexpr int W = Typesetter::kWidth, H = Typesetter::kHeight;
constexpr float kMargin = 46.0f, kGutter = 22.0f;
constexpr int kColumns = 5;
constexpr float kColumn = (float(W) - kMargin * 2.0f - kGutter * float(kColumns - 1)) / float(kColumns);

float columnX(int c) { return kMargin + float(c) * (kColumn + kGutter); }
float columnsWide(int n) { return kColumn * float(n) + kGutter * float(n - 1); }

float smooth(float t)
{
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// How each age sets its paper.
struct Look {
    const Font *name, *head, *deck, *text, *bold, *caption;
    float nameSize = 150.0f, headScale = 1.0f;
    bool centred = true, colour = false;
    glm::vec3 paper{0.885f, 0.868f, 0.815f};
    uint8_t ink[3] = {34, 31, 29};
    uint8_t second[3] = {34, 31, 29}; // the other ink: a flag, an advert
};

class Press {
public:
    Press(redline::image::Rgba& out, const Look& look, uint64_t seed) : m_out(out), m_look(look)
    {
        // Newsprint: grey-yellow, uneven, with flecks of wood in it.
        Random r(seed);
        std::array<float, 65 * 49> cloud{};
        for (float& c : cloud)
            c = r.range(-1.0f, 1.0f);
        uint32_t n = uint32_t(seed) | 1u;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                const float u = float(x) / 32.0f, v = float(y) / 32.0f;
                const int i = int(u), j = int(v);
                const float a = smooth(u - float(i)), b = smooth(v - float(j));
                const auto at = [&](int p, int q) { return cloud[size_t(std::min(q, 48) * 65 + std::min(p, 64))]; };
                float shade = 0.012f * glm::mix(glm::mix(at(i, j), at(i + 1, j), a), glm::mix(at(i, j + 1), at(i + 1, j + 1), a), b);
                n = n * 1664525u + 1013904223u;
                shade += (float(n >> 24) / 255.0f - 0.5f) * 0.035f;
                // The fold down the middle, where it was in a pocket, and the one along the bottom.
                const float fold = std::abs(float(x) - float(W) * 0.5f);
                shade -= 0.07f * std::exp(-fold * 0.35f) - 0.03f * std::exp(-std::abs(fold - 7.0f) * 0.25f);
                shade -= 0.10f * std::exp(-(float(H) - float(y)) * 0.035f);
                uint8_t* p = &m_out.pixels[size_t(y * W + x) * 4];
                for (int c = 0; c < 3; ++c)
                    p[c] = uint8_t(std::clamp(look.paper[c] + shade, 0.0f, 1.0f) * 255.0f);
                p[3] = 255;
            }
        for (int k = 0; k < 2600; ++k) {
            const int x = r.range(0, W - 8), y = r.range(0, H - 3), len = r.range(2, 7);
            for (int i = 0; i < len; ++i)
                blend(x + i, y + (i > len / 2 ? 1 : 0), {0.45f, 0.38f, 0.28f}, 0.16f);
        }
    }

    void blend(int x, int y, const glm::vec3& c, float a)
    {
        if (x < 0 || y < 0 || x >= W || y >= H)
            return;
        uint8_t* p = &m_out.pixels[size_t(y * W + x) * 4];
        for (int i = 0; i < 3; ++i)
            p[i] = uint8_t(glm::mix(float(p[i]), c[i] * 255.0f, a));
    }
    glm::vec3 ink() const { return glm::vec3(m_look.ink[0], m_look.ink[1], m_look.ink[2]) / 255.0f; }

    void rect(float x, float y, float w, float h, float a = 0.92f)
    {
        for (int j = int(std::lround(y)); j < int(std::lround(y + h)); ++j)
            for (int i = int(std::lround(x)); i < int(std::lround(x + w)); ++i)
                blend(i, j, ink(), a);
    }
    void frame(float x, float y, float w, float h, float t)
    {
        rect(x, y, w, t);
        rect(x, y + h - t, w, t);
        rect(x, y, t, h);
        rect(x + w - t, y, t, h);
    }
    void type(const Font& f, const std::string& s, float x, float base, float px, const uint8_t* c = nullptr)
    {
        f.draw(m_out.pixels, W, H, s, x, base, px, c ? c : m_look.ink);
    }
    void centred(const Font& f, const std::string& s, float x, float w, float base, float px, const uint8_t* c = nullptr)
    {
        type(f, s, x + (w - f.measure(s, px)) * 0.5f, base, px, c);
    }
    // The largest size up to `px` at which it fits in `w`.
    static float fitted(const Font& f, const std::string& s, float w, float px)
    {
        const float wide = f.measure(s, px);
        return wide > w ? px * w / wide : px;
    }

    // A photograph: a screen of dots at 45 degrees, or in colour from the 1980s on. It is cropped to the frame.
    void photo(const std::string& name, float x, float y, float w, float h)
    {
        const redline::image::Rgba full = redline::image::read(redline::assetPath("newspaper/" + name + ".jpg"));
        const int pw = int(w), ph = int(h), px = int(x), py = int(y);
        if (full.empty() || pw < 8 || ph < 8) {
            frame(x, y, w, h, 2.0f);
            return;
        }
        const redline::image::Rgba pic = redline::image::fit(full, uint32_t(pw), uint32_t(ph));
        // Stretch its tones to the paper's and the ink's.
        std::array<int, 256> count{};
        auto grey = [&](int i, int j) {
            const uint8_t* p = &pic.pixels[size_t(j * pw + i) * 4];
            return 0.30f * float(p[0]) + 0.59f * float(p[1]) + 0.11f * float(p[2]);
        };
        for (int j = 0; j < ph; ++j)
            for (int i = 0; i < pw; ++i)
                ++count[size_t(std::clamp(int(grey(i, j)), 0, 255))];
        int lo = 0, hi = 255;
        for (int sum = 0; lo < 254 && (sum += count[size_t(lo)]) < pw * ph / 100; ++lo) {}
        for (int sum = 0; hi > lo + 1 && (sum += count[size_t(hi)]) < pw * ph / 100; --hi) {}
        for (int j = 0; j < ph; ++j)
            for (int i = 0; i < pw; ++i) {
                const uint8_t* p = &pic.pixels[size_t(j * pw + i) * 4];
                if (m_look.colour) {
                    const float gain = 255.0f / float(hi - lo);
                    const glm::vec3 c = glm::clamp((glm::vec3(p[0], p[1], p[2]) - float(lo)) * gain / 255.0f, 0.0f, 1.0f);
                    blend(px + i, py + j, c * m_look.paper + glm::vec3(0.05f) * (1.0f - c), 0.97f);
                    continue;
                }
                const float t = std::pow(std::clamp((grey(i, j) - float(lo)) / float(hi - lo), 0.0f, 1.0f), 0.8f);
                const float s = 0.7853982f; // 2 pi / (4 pixels x sqrt 2 x sqrt 2)
                const float screen = 0.25f * (std::cos(float(i + j) * s) + std::cos(float(i - j) * s)) + 0.5f;
                const float dark = std::clamp((1.0f - t - screen) * 2.2f + 0.5f, 0.0f, 1.0f);
                blend(px + i, py + j, ink(), 0.06f + 0.86f * dark);
            }
    }

    struct Line {
        std::vector<std::string> words;
        float width = 0.0f; // of the words alone
        bool last = false;  // of its paragraph: not stretched
    };
    static std::vector<Line> wrap(const Font& f, const std::string& s, float px, float w)
    {
        std::vector<Line> out;
        std::istringstream in(s);
        std::string word;
        const float space = f.measure("n n", px) - f.measure("nn", px);
        Line line;
        while (in >> word) {
            const float wide = f.measure(word, px);
            if (!line.words.empty() && line.width + wide + space * float(line.words.size()) > w) {
                out.push_back(std::move(line));
                line = {};
            }
            line.width += wide;
            line.words.push_back(word);
        }
        if (!line.words.empty()) {
            line.last = true;
            out.push_back(std::move(line));
        }
        return out;
    }
    // The same, with its lines about as long as each other: no word alone on the last (headlines).
    static std::vector<Line> even(const Font& f, const std::string& s, float px, float w)
    {
        std::vector<Line> best = wrap(f, s, px, w);
        const size_t n = best.size();
        for (float narrower = w * 0.97f; n > 1 && narrower > w * 0.45f; narrower -= w * 0.03f) {
            std::vector<Line> l = wrap(f, s, px, narrower);
            if (l.size() != n || std::any_of(l.begin(), l.end(), [&](const Line& k) { return k.width > narrower; }))
                break;
            best = std::move(l);
        }
        return best;
    }
    void set(const Font& f, const Line& line, float x, float base, float px, float w, bool stretch, bool centre)
    {
        const float normal = f.measure("n n", px) - f.measure("nn", px);
        const float gaps = float(line.words.size()) - 1.0f;
        float space = normal;
        if (stretch && !line.last && gaps > 0.0f)
            space = (w - line.width) / gaps;
        if (space > normal * 4.0f) // a few long words: better ragged than full of holes
            space = normal * 1.5f;
        if (centre)
            x += (w - line.width - space * gaps) * 0.5f;
        for (const std::string& s : line.words) {
            type(f, s, x, base, px);
            x += f.measure(s, px) + space;
        }
    }

    // One story in a box `cols` columns wide and at most `high`. Its photo, if it has one and `photoCols` isn't 0,
    // sits at the top right of its columns. Returns the height it took.
    float story(const Article& a, int col, int cols, float y, float high, float headPx, int headLines, int photoCols, float photoHigh, float textPx,
                bool deck)
    {
        const float x = columnX(col), w = columnsWide(cols), top = y;
        // The headline, as large as fits its lines.
        const Font& hf = *m_look.head;
        float px = headPx * m_look.headScale;
        std::vector<Line> head = wrap(hf, a.headline, px, w);
        while (px > 18.0f && (int(head.size()) > headLines || std::any_of(head.begin(), head.end(), [&](const Line& l) { return l.words.size() == 1 && l.width > w; })))
            head = wrap(hf, a.headline, px *= 0.96f, w);
        if (head.size() == 1 && cols > 1) // one line: fill the width
            if (const float wide = hf.measure(a.headline, px); wide < w * 0.94f) {
                px = std::min(px * w * 0.98f / wide, headPx * m_look.headScale * 1.25f);
                head = wrap(hf, a.headline, px, w);
            }
        head = even(hf, a.headline, px, w);
        for (const Line& l : head) {
            y += px * 0.86f;
            set(hf, l, x, y, px, w, false, m_look.centred);
            y += px * 0.08f;
        }
        y += 12.0f;
        if (deck && !a.deck.empty()) {
            const float dp = cols >= 3 ? 36.0f : 31.0f;
            for (const Line& l : even(*m_look.deck, a.deck, dp, w)) {
                y += dp * 0.86f;
                set(*m_look.deck, l, x, y, dp, w, false, m_look.centred);
                y += dp * 0.16f;
            }
            y += 6.0f;
            if (m_look.centred) {
                rect(x + w * 0.5f - 45.0f, y, 90.0f, 2.0f);
                y += 12.0f;
            } else
                y += 4.0f;
        }
        // The columns, and what the photo leaves of them.
        const float lead = textPx * 1.13f;
        std::vector<float> from(size_t(cols), y);
        if (photoCols > 0 && !a.photo.empty()) {
            const float left = columnX(col + cols - photoCols), wide = columnsWide(photoCols);
            const std::vector<Line> cap = wrap(*m_look.caption, a.caption, 24.0f, wide);
            const float ph = std::min(photoHigh, high - (y - top) - 27.0f * float(cap.size()) - 20.0f);
            photo(a.photo, left, y + 4.0f, wide, ph);
            float cy = y + ph + 6.0f;
            for (const Line& l : cap) {
                cy += 26.0f;
                set(*m_look.caption, l, left, cy - 3.0f, 24.0f, wide, false, false);
            }
            for (int c = cols - photoCols; c < cols; ++c)
                from[size_t(c)] = cy + 16.0f;
        }
        std::vector<Line> text = wrap(*m_look.text, "   " + a.body, textPx, kColumn);
        // The lowest line it can stop on with everything in: the columns end together.
        auto holds = [&](float bottom) {
            int n = 0;
            for (float f : from)
                n += std::max(int((bottom - f) / lead), 0);
            return n;
        };
        const float limit = top + high;
        float bottom = std::max(y + lead * 2.0f, *std::max_element(from.begin(), from.end()));
        while (bottom < limit && holds(bottom) < int(text.size()))
            bottom += 4.0f;
        bottom = std::min(bottom, limit);
        const int room = holds(bottom);
        const bool cut = room < int(text.size());
        size_t at = 0;
        float used = y;
        for (int c = 0; c < cols; ++c)
            for (int k = 0, n = std::max(int((bottom - from[size_t(c)]) / lead), 0); k < n && at < text.size(); ++k, ++at) {
                const float base = from[size_t(c)] + lead * (float(k) + 0.8f);
                if (cut && int(at) == room - 1) {
                    const std::string turn = "(Turn to Page " + std::to_string(2 + a.headline.size() % 11) + ")";
                    type(*m_look.caption, turn, columnX(col + c) + kColumn - m_look.caption->measure(turn, textPx), base, textPx);
                    at = text.size();
                } else
                    set(*m_look.text, text[at], columnX(col + c), base, textPx, kColumn, true, false);
                used = std::max(used, base + lead * 0.2f);
            }
        for (float f : from)
            used = std::max(used, f - 16.0f);
        for (int c = 1; c < cols; ++c) // hairlines between
            rect(columnX(col + c) - kGutter * 0.5f - 0.5f, from[size_t(c)] > y + 1.0f && from[size_t(c - 1)] > y + 1.0f ? from[size_t(c)] : y, 1.0f,
                 std::max(used - (from[size_t(c)] > y + 1.0f && from[size_t(c - 1)] > y + 1.0f ? from[size_t(c)] : y), 0.0f), 0.55f);
        return used - top;
    }

    // What fills a column that came up short: a line or two each, under a small heading.
    void briefs(const std::vector<std::string>& items, size_t& next, float x, float y, float high)
    {
        const float px = 25.0f, lead = px * 1.13f;
        if (high < 150.0f || next >= items.size())
            return;
        rect(x + kColumn * 0.5f - 60.0f, y + 8.0f, 120.0f, 2.0f);
        centred(*m_look.bold, "ABOUT TOWN", x, kColumn, y + 44.0f, 28.0f);
        const float end = y + high;
        y += 58.0f;
        while (next < items.size()) {
            const std::vector<Line> text = wrap(*m_look.text, "   " + items[next], px, kColumn);
            if (y + lead * float(text.size()) > end)
                return;
            for (const Line& l : text) {
                y += lead;
                set(*m_look.text, l, x, y - lead * 0.2f, px, kColumn, true, false);
            }
            y += 14.0f;
            ++next;
        }
    }

    void advert(const Advert& a, float x, float y, float w, float h)
    {
        frame(x, y, w, h, 3.0f);
        frame(x + 6.0f, y + 6.0f, w - 12.0f, h - 12.0f, 1.0f);
        const float inside = w - 44.0f;
        const float nameHigh = std::min(fitted(*m_look.bold, a.name, inside, 110.0f), h * 0.36f);
        size_t lines = a.lines.size(); // a shallow box holds the first few, large enough to read
        auto lineHigh = [&] { return (h - nameHigh - 40.0f) / float(std::max<size_t>(lines, 1)) * 0.85f; };
        while (lines > 1 && lineHigh() < 23.0f)
            --lines;
        const float linePx = std::clamp(lineHigh(), 15.0f, 32.0f);
        const float total = nameHigh * 0.95f + float(lines) * linePx * 1.16f;
        float at = y + (h - total) * 0.5f + nameHigh * 0.78f;
        centred(*m_look.bold, a.name, x, w, at, nameHigh, m_look.second);
        at += nameHigh * 0.12f;
        for (size_t i = 0; i < lines; ++i) {
            const std::string& l = a.lines[i];
            at += linePx * 1.16f;
            centred(*m_look.text, l, x, w, at, fitted(*m_look.text, l, inside, linePx));
        }
    }

private:
    redline::image::Rgba& m_out;
    const Look& m_look;
};

} // namespace

bool Typesetter::load()
{
    struct Face {
        Font& f;
        const char* path;
    };
    const Face faces[] = {
        {m_black, "fonts/unifrakturcook/UnifrakturCook-Bold.ttf"}, {m_text, "fonts/oldstandardtt/OldStandard-Regular.ttf"},
        {m_bold, "fonts/oldstandardtt/OldStandard-Bold.ttf"},      {m_italic, "fonts/oldstandardtt/OldStandard-Italic.ttf"},
        {m_ptText, "fonts/ptserif/PT_Serif-Web-Regular.ttf"},      {m_ptBold, "fonts/ptserif/PT_Serif-Web-Bold.ttf"},
        {m_ptItalic, "fonts/ptserif/PT_Serif-Web-Italic.ttf"},     {m_fat, "fonts/abrilfatface/AbrilFatface-Regular.ttf"},
        {m_poster, "fonts/anton/Anton-Regular.ttf"},               {m_sans, "fonts/barlow/Barlow-SemiBold.ttf"},
        {m_condensed, "fonts/bebasneue/BebasNeue-Regular.ttf"},
    };
    m_ready = true;
    for (const Face& f : faces)
        if (!f.f.load(redline::assetPath(f.path)))
            m_ready = false;
    if (!m_ready)
        redline::log::warn("Newspaper: its typefaces are missing (configure again to download them)");
    return m_ready;
}

redline::image::Rgba Typesetter::setPage(const FrontPage& page) const
{
    redline::image::Rgba out;
    out.width = uint32_t(W);
    out.height = uint32_t(H);
    out.pixels.assign(size_t(W) * size_t(H) * 4, 255);
    if (!m_ready)
        return out;
    const int year = page.date.year;
    Look look{&m_black, &m_bold, &m_italic, &m_text, &m_bold, &m_italic};
    if (year < 1930) {
        look.paper = {0.872f, 0.850f, 0.788f};
    } else if (year < 1970) {
        look.head = &m_condensed; // bold and narrow, shouted across the page
        look.headScale = 1.16f;
    } else {
        look.name = year < 1985 ? &m_black : &m_fat;
        look.nameSize = year < 1985 ? 150.0f : 128.0f;
        look.head = &m_ptBold;
        look.deck = look.caption = &m_ptItalic;
        look.text = &m_ptText;
        look.bold = year < 1985 ? &m_poster : &m_fat;
        look.headScale = 0.86f;
        look.centred = false;
        look.colour = year >= 1985;
        look.paper = {0.905f, 0.898f, 0.868f};
        if (look.colour)
            look.second[0] = 134, look.second[1] = 28, look.second[2] = 24;
    }
    Press press(out, look, 0x9A6E5ull); // (the same sheet every time: only the ink changes)

    // The nameplate, a box either side of it, and the line under it.
    const float wide = float(W) - kMargin * 2.0f;
    const std::string name = "The Queen City Courier";
    const float ear = 286.0f, nameSize = Press::fitted(*look.name, name, wide - ear * 2.0f - 60.0f, look.nameSize);
    press.centred(*look.name, name, kMargin, wide, 158.0f, nameSize);
    auto box = [&](float x, const std::string& a, const std::string& b, const std::string& c) {
        press.frame(x, 48.0f, ear, 122.0f, 2.0f);
        press.centred(*look.bold, a, x, ear, 88.0f, Press::fitted(*look.bold, a, ear - 24.0f, 30.0f));
        press.centred(*look.text, b, x, ear, 122.0f, Press::fitted(*look.text, b, ear - 24.0f, 28.0f));
        press.centred(*look.caption, c, x, ear, 153.0f, Press::fitted(*look.caption, c, ear - 24.0f, 25.0f));
    };
    box(kMargin, "THE WEATHER", page.weather, "For the city and the hills");
    box(float(W) - kMargin - ear, year < 1970 ? "HOME EDITION" : "PARK CENTRAL", page.price, year < 1970 ? "All the Ozarks, every morning" : "Every morning since 1900");
    press.rect(kMargin, 188.0f, wide, 4.0f);
    static const char* const days[] = {"SUNDAY", "MONDAY", "TUESDAY", "WEDNESDAY", "THURSDAY", "FRIDAY", "SATURDAY"};
    static const char* const months[] = {"JANUARY", "FEBRUARY", "MARCH", "APRIL", "MAY", "JUNE", "JULY", "AUGUST", "SEPTEMBER", "OCTOBER", "NOVEMBER", "DECEMBER"};
    const std::string date = std::string(days[size_t(springfield::weekday(page.date))]) + ", " + months[size_t(page.date.month - 1)] + " " +
                             std::to_string(page.date.day) + ", " + std::to_string(year);
    press.type(*look.text, page.edition, kMargin + 4.0f, 219.0f, 27.0f);
    press.centred(*look.text, "SPRINGFIELD, MISSOURI, " + date, kMargin, wide, 219.0f, 29.0f);
    press.type(*look.text, page.price, float(W) - kMargin - 4.0f - look.text->measure(page.price, 27.0f), 219.0f, 27.0f);
    press.rect(kMargin, 230.0f, wide, 2.0f);

    const float top = 244.0f, end = float(H) - 26.0f;
    if (page.articles.empty())
        return out;
    // The lead over three columns; the next story over two, an advert under it if there's room.
    const float upper = press.story(page.articles[0], 0, 3, top, 760.0f, 136.0f, 2, 2, 400.0f, 27.0f, true);
    float deep = upper;
    if (page.articles.size() > 1) {
        const Article& a = page.articles[1];
        const float used = press.story(a, 3, 2, top, std::max(upper, 560.0f), 74.0f, 2, a.photo.empty() ? 0 : 1, 230.0f, 26.0f, true);
        const float left = upper - used - 18.0f;
        if (left > 110.0f && !page.adverts.empty())
            press.advert(page.adverts[0], columnX(3), top + used + 18.0f, columnsWide(2), left);
        deep = std::max(deep, used);
    }
    press.rect(columnX(3) - kGutter * 0.5f - 0.5f, top, 1.0f, deep, 0.7f);
    const float mid = top + deep + 18.0f;
    press.rect(kMargin, mid - 8.0f, wide, 2.0f);
    const float low = end - mid - 6.0f;
    if (low < 160.0f)
        return out;
    if (page.articles.size() > 2) {
        const Article& a = page.articles[2];
        const float used = press.story(a, 0, 2, mid + 4.0f, low, 60.0f, 2, a.photo.empty() ? 0 : 1, low * 0.62f, 26.0f, true);
        if (low - used > 120.0f && page.adverts.size() > 2)
            press.advert(page.adverts[2], columnX(0), mid + 4.0f + used + 16.0f, columnsWide(2), low - used - 16.0f);
    }
    size_t brief = 0;
    for (size_t i = 3; i < page.articles.size() && i < 5; ++i) {
        const float used = press.story(page.articles[i], int(i) - 1, 1, mid + 4.0f, low, 42.0f, 4, 0, 0.0f, 25.0f, false);
        press.briefs(page.briefs, brief, columnX(int(i) - 1), mid + 4.0f + used, low - used);
        press.rect(columnX(int(i) - 1) - kGutter * 0.5f - 0.5f, mid, 1.0f, low, 0.7f);
    }
    press.rect(columnX(4) - kGutter * 0.5f - 0.5f, mid, 1.0f, low, 0.7f);
    if (page.adverts.size() > 1)
        press.advert(page.adverts[1], columnX(4), mid + 6.0f, kColumn, std::min(low - 4.0f, 380.0f));
    if (low > 560.0f)
        press.briefs(page.briefs, brief, columnX(4), mid + 390.0f, low - 390.0f);
    return out;
}

// --- The paper in his hands ----------------------------------------------------------------------------

NewspaperView::NewspaperView() = default;
NewspaperView::~NewspaperView()
{
    if (m_setting.valid())
        m_setting.wait();
}

void NewspaperView::load() { m_type.load(); }

bool NewspaperView::has(const Date& printed) const
{
    return std::any_of(m_papers.begin(), m_papers.end(), [&](const Date& d) { return springfield::stamp(d) == springfield::stamp(printed); });
}

void NewspaperView::take(const Date& printed)
{
    for (size_t i = 0; i < m_papers.size(); ++i)
        if (springfield::stamp(m_papers[i]) == springfield::stamp(printed)) {
            turnTo(i);
            return;
        }
    if (m_papers.size() >= 8) { // the oldest but the first goes in a bin
        m_papers.erase(m_papers.begin() + 1);
        m_pages.erase(m_pages.begin() + 1);
        m_seen.erase(m_seen.begin() + 1);
        m_changed = m_changed == 1 || m_changed == size_t(-1) ? size_t(-1) : m_changed > 1 ? m_changed - 1 : m_changed;
    }
    Date d = printed;
    d.hour = 8;
    d.minute = 0;
    m_papers.push_back(d);
    m_pages.emplace_back();
    m_seen.emplace_back();
    turnTo(m_papers.size() - 1);
}

void NewspaperView::clear()
{
    m_papers.clear();
    m_pages.clear();
    m_seen.clear();
    m_at = 0;
    m_changed = size_t(-1);
    m_open = false;
}

void NewspaperView::turnTo(size_t paper)
{
    m_at = std::min(paper, m_papers.empty() ? 0 : m_papers.size() - 1);
    m_wantPage = true;
}

void NewspaperView::turn(int by)
{
    if (by != 0 && m_papers.size() > 1)
        turnTo((m_at + size_t(by + int(m_papers.size()))) % m_papers.size());
}

bool NewspaperView::refresh(const TownRecord& done, const FlagLookup& flags)
{
    bool changed = false;
    for (size_t i = 0; i < m_papers.size(); ++i) {
        FrontPage now = frontPage(m_papers[i], done, flags);
        if (now.mark == m_pages[i].mark)
            continue;
        const bool first = m_pages[i].mark == 0;
        m_pages[i] = std::move(now);
        if (first) {
            m_seen[i] = m_pages[i];
        } else if (m_pages[i].mark != m_seen[i].mark) {
            m_changed = i;
            changed = true;
        }
        if (i == m_at)
            m_wantPage = true;
    }
    return changed;
}

void NewspaperView::setOpen(bool open)
{
    if (open == m_open || (open && m_papers.empty()))
        return;
    m_open = open;
    if (open) {
        if (m_changed < m_papers.size())
            m_at = m_changed;
        m_wantPage = true;
        m_shown = false;
    }
}

bool NewspaperView::update(redline::Renderer& renderer, float dt)
{
    m_raise = std::clamp(m_raise + (m_open ? dt : -dt) / 0.35f, 0.0f, 1.0f);
    if (m_shown && m_raise >= 1.0f)
        m_rewrite = std::min(m_rewrite + dt / 3.2f, 1.0f);
    if (m_open && m_wantPage && !m_setting.valid() && m_at < m_pages.size()) {
        m_wantPage = false;
        const FrontPage now = m_pages[m_at], before = m_seen[m_at];
        m_settingTwo = before.mark != 0 && before.mark != now.mark;
        m_settingMark = now.mark;
        m_seen[m_at] = now;
        if (m_changed == m_at)
            m_changed = size_t(-1);
        if (m_shown && !m_settingTwo && m_settingMark == m_shownMark)
            return false;
        m_setting = std::async(std::launch::async, [this, now, before, two = m_settingTwo] {
            std::pair<redline::image::Rgba, redline::image::Rgba> made;
            made.second = m_type.setPage(now);
            if (two)
                made.first = m_type.setPage(before);
            return made;
        });
    }
    if (!m_setting.valid() || m_setting.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
        return false;
    auto made = m_setting.get();
    m_two = m_settingTwo;
    m_shownMark = m_settingMark;
    m_atlas.width = uint32_t(W);
    m_atlas.height = uint32_t(H) * (m_two ? 2u : 1u);
    m_atlas.pixels = std::move(made.second.pixels);
    if (m_two)
        m_atlas.pixels.insert(m_atlas.pixels.end(), made.first.pixels.begin(), made.first.pixels.end());
    renderer.setOverlayPictures(m_atlas.width, m_atlas.height, m_atlas.pixels);
    m_atlas = {};
    m_shown = true;
    m_rewrite = m_two ? 0.0f : 1.0f;
    return true;
}

void NewspaperView::finish()
{
    if (m_setting.valid())
        m_setting.wait();
    if (m_open)
        m_raise = 1.0f;
}

void NewspaperView::draw(redline::OverlayCanvas& c, glm::ivec2 screen) const
{
    if (m_raise <= 0.0f)
        return;
    const float up = smooth(m_raise), s = float(screen.y) / 1080.0f;
    const glm::vec2 size(screen);
    c.rect({0.0f, 0.0f}, size, Rgba{0.0f, 0.0f, 0.0f, 0.55f * up});
    if (!m_shown)
        return;
    float high = size.y * 0.92f, wide = high * float(W) / float(H);
    if (wide > size.x * 0.94f) {
        wide = size.x * 0.94f;
        high = wide * float(H) / float(W);
    }
    const glm::vec2 at{(size.x - wide) * 0.5f, size.y * 0.02f + (1.0f - up) * size.y};
    for (int i = 6; i > 0; --i) { // its shadow
        const float g = float(i) * 5.0f * s;
        c.rect(at - g * 0.5f + glm::vec2(0.0f, g * 0.6f), glm::vec2(wide, high) + g, Rgba{0.0f, 0.0f, 0.0f, 0.07f});
    }
    const float half = m_two ? 0.5f : 1.0f;
    if (m_two && m_rewrite < 1.0f)
        c.picture(at, {wide, high}, {0.0f, 0.5f}, {1.0f, 1.0f});
    if (!m_two || m_rewrite >= 1.0f) {
        c.picture(at, {wide, high}, {0.0f, 0.0f}, {1.0f, half});
    } else {
        // The ink runs into its new shape patch by patch.
        constexpr int nx = 60, ny = 44;
        for (int j = 0; j < ny; ++j)
            for (int i = 0; i < nx; ++i) {
                const float wave = 0.5f + 0.25f * std::sin(float(i) * 0.21f + float(j) * 0.13f) + 0.25f * std::sin(float(j) * 0.29f - float(i) * 0.11f);
                const float order = 0.55f * wave + 0.45f * float(hashOf(uint64_t(j * nx + i), 0x1Eull) % 1000u) / 1000.0f;
                const float a = smooth((m_rewrite * 1.3f - order) / 0.3f);
                if (a <= 0.0f)
                    continue;
                const glm::vec2 t0{float(i) / float(nx), float(j) / float(ny)}, t1{float(i + 1) / float(nx), float(j + 1) / float(ny)};
                c.picture(at + t0 * glm::vec2(wide, high), (t1 - t0) * glm::vec2(wide, high), t0 * glm::vec2(1.0f, half), t1 * glm::vec2(1.0f, half), Rgba::white(a));
            }
    }
    c.setFont(1);
    c.shadowedText(m_papers.size() > 1 ? "N: PUT IT AWAY     LEFT / RIGHT: YOUR OTHER PAPERS" : "N: PUT IT AWAY", {size.x * 0.5f, size.y - 22.0f * s + (1.0f - up) * 60.0f},
                   21.0f * s, Rgba::white(0.9f), redline::TextAlign::Center);
}

void NewspaperView::save(story::StoryState& flags) const
{
    flags.erasePrefix("tt.paper");
    flags.set("tt.papers", int(m_papers.size()));
    for (size_t i = 0; i < m_papers.size(); ++i)
        flags.set("tt.paper" + std::to_string(i), springfield::stamp(m_papers[i]));
}

void NewspaperView::restore(const story::StoryState& flags)
{
    clear();
    for (int i = 0, n = std::clamp(flags.get("tt.papers"), 0, 8); i < n; ++i)
        if (const Date d = springfield::fromStamp(flags.get("tt.paper" + std::to_string(i))); d.valid())
            take(d);
    m_at = 0;
}

} // namespace sandbox::timetravel
