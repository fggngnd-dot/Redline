#include "tokyo/Signs.h"

#include "Core.h"

#include <redline/Log.h>
#include <redline/Textures.h>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <unordered_map>

namespace deck::tokyo {
namespace {

using redline::Material;
using redline::neon::Gas;
using Line2 = std::vector<glm::vec2>;

// --- The data ---

enum class Panel : uint8_t { None, Box, Board, Open };
enum class Kind : uint8_t { Text, Latin, Art, Frame };

struct MotifStroke {
    Gas gas = Gas::White;
    uint32_t group = 0;
    char kind = 'L'; // L straight, S smooth, O ellipse
    std::vector<float> v;
};
struct Piece {
    Kind kind = Kind::Text;
    Gas gas = Gas::White;
    bool ownGas = false; // a picture in its own colours
    uint32_t group = 0;
    char way = 'h';      // text: h, v, r. latin: b, s, r
    float size = 1.0f, x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f, radius = 0.0f;
    int lines = 1, seq = 0;
    std::string words;
};
struct Lamps {
    glm::vec2 a{0.0f}, b{0.0f};
    int count = 0, chase = 0;
};
struct Switching {
    uint32_t group = 0;
    float period = 1.0f, from = 0.0f, to = 1.0f;
};
struct Design {
    Panel panel = Panel::None;
    glm::vec3 face{0.1f}, edge{0.35f}, paint{0.5f};
    float on = 18.0f, off = 2.0f, wear = 0.0f;
    std::vector<Piece> pieces;
    std::vector<Lamps> lamps;
    std::vector<Switching> switching;
    std::vector<std::vector<std::pair<Gas, Gas>>> alternates;
};
struct Library {
    std::vector<SignEntry> entries;
    std::vector<Design> designs; // one for each entry
    std::unordered_map<std::string, size_t> byId;
    std::unordered_map<std::string, std::vector<MotifStroke>> motifs;
    std::unordered_map<char32_t, std::vector<Line2>> characters; // 1 tall, y up, centred on the origin
    std::vector<std::string> problems;
};

std::string& folder()
{
    static std::string f;
    return f;
}

std::vector<char32_t> codepoints(const std::string& s)
{
    std::vector<char32_t> out;
    for (size_t i = 0; i < s.size();) {
        const auto c = static_cast<unsigned char>(s[i]);
        const size_t n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
        char32_t v = n == 1 ? c : c & (0xFFu >> (n + 1));
        for (size_t k = 1; k < n && i + k < s.size(); ++k)
            v = (v << 6) | (static_cast<unsigned char>(s[i + k]) & 0x3Fu);
        out.push_back(v);
        i += n;
    }
    return out;
}

bool gasFrom(const std::string& name, Gas& out)
{
    static constexpr std::array<std::pair<const char*, Gas>, 9> kGases{{{"neon", Gas::Neon}, {"argon", Gas::Argon}, {"pink", Gas::Pink},
        {"purple", Gas::Purple}, {"green", Gas::Green}, {"gold", Gas::Gold}, {"turquoise", Gas::Turquoise}, {"white", Gas::White}, {"iceblue", Gas::IceBlue}}};
    for (const auto& [word, gas] : kGases)
        if (name == word) {
            out = gas;
            return true;
        }
    return false;
}

glm::vec3 colourFrom(const std::string& hex)
{
    const auto v = uint32_t(std::strtoul(hex.c_str(), nullptr, 16));
    return glm::vec3(float((v >> 16) & 255u), float((v >> 8) & 255u), float(v & 255u)) / 255.0f;
}

std::string restOf(std::istream& in)
{
    std::string s;
    std::getline(in >> std::ws, s);
    return s;
}

Library load()
{
    Library lib;
    const std::string dir = folder().empty() ? redline::assetPath("deck/data") : folder();
    auto problem = [&](const std::string& what) {
        redline::log::warn("signs: " + what);
        lib.problems.push_back(what);
    };
    auto open = [&](const char* name) {
        std::ifstream in(dir + "/" + name, std::ios::binary);
        if (!in)
            problem(std::string("can't open ") + dir + "/" + name);
        return in;
    };
    std::string line;
    auto next = [&](std::ifstream& in) {
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            if (!line.empty() && line[0] != '#')
                return true;
        }
        return false;
    };

    std::ifstream strokes = open("kanjivg_strokes.txt");
    while (next(strokes)) {
        const size_t space = line.find(' ');
        if (space == std::string::npos || space == 0)
            continue;
        std::vector<Line2>& glyph = lib.characters[codepoints(line.substr(0, space))[0]];
        const char* p = line.c_str() + space;
        while (*p) {
            Line2 stroke;
            while (*p && *p != '|') {
                char* end = nullptr;
                const float x = std::strtof(p, &end);
                if (end == p)
                    break;
                p = end;
                const float y = std::strtof(p, &end);
                p = end;
                stroke.push_back({x / 1090.0f - 0.5f, 0.5f - y / 1090.0f});
            }
            if (stroke.size() > 1)
                glyph.push_back(std::move(stroke));
            if (*p)
                ++p;
        }
    }

    std::ifstream pictures = open("sign_motifs.txt");
    std::vector<MotifStroke>* motif = nullptr;
    while (next(pictures)) {
        std::istringstream in(line);
        std::string word, kind;
        in >> word;
        if (word == "motif") {
            in >> word;
            motif = &lib.motifs[word];
            continue;
        }
        MotifStroke s;
        in >> s.group >> kind;
        for (float f; in >> f;)
            s.v.push_back(f);
        const bool points = (kind == "L" || kind == "S") && s.v.size() >= 4 && s.v.size() % 2 == 0;
        const bool round = kind == "O" && (s.v.size() == 4 || s.v.size() == 6);
        if (!gasFrom(word, s.gas) || !motif || !(points || round)) {
            problem("bad picture line: " + line);
            continue;
        }
        s.kind = kind[0];
        motif->push_back(std::move(s));
    }

    std::ifstream signs = open("signs.txt");
    while (next(signs)) {
        std::istringstream in(line);
        std::string word;
        in >> word;
        auto bad = [&] { problem((lib.entries.empty() ? std::string() : lib.entries.back().id + ": ") + "bad line: " + line); };
        if (word == "sign") {
            std::vector<std::string> f;
            std::istringstream fields(line.substr(5));
            for (std::string s; std::getline(fields, s, '|');)
                f.push_back(s);
            if (f.size() != 7) {
                bad();
                continue;
            }
            SignEntry e;
            e.id = f[0];
            e.japanese = f[1];
            e.reading = f[2];
            e.english = f[3];
            std::istringstream shape(f[4]);
            shape >> word >> e.size.x >> e.size.y;
            e.shape = word == "blade" ? SignShape::Blade : word == "rooftop" ? SignShape::Rooftop : word == "window" ? SignShape::Window : SignShape::Fascia;
            for (char c : f[5])
                if (c >= '0' && c <= '6')
                    e.districts |= 1u << (c - '0');
            e.weight = std::strtof(f[6].c_str(), nullptr);
            lib.byId[e.id] = lib.entries.size();
            lib.entries.push_back(std::move(e));
            lib.designs.emplace_back();
            continue;
        }
        if (lib.designs.empty()) {
            bad();
            continue;
        }
        Design& d = lib.designs.back();
        Piece p;
        std::string a, b, c;
        if (word == "panel") {
            in >> a >> b >> c;
            d.panel = a == "box" ? Panel::Box : a == "board" ? Panel::Board : Panel::Open;
            d.face = colourFrom(b);
            d.edge = colourFrom(c);
        } else if (word == "paint") {
            in >> a;
            d.paint = colourFrom(a);
        } else if (word == "hours") {
            in >> d.on >> d.off;
        } else if (word == "wear") {
            in >> d.wear;
        } else if (word == "text") {
            in >> a >> p.group >> p.way >> p.size >> p.x >> p.y;
            p.words = restOf(in);
            while (p.words.rfind("lines=", 0) == 0 || p.words.rfind("seq=", 0) == 0) {
                const size_t eq = p.words.find('='), space = p.words.find(' ');
                (p.words[0] == 'l' ? p.lines : p.seq) = std::atoi(p.words.c_str() + eq + 1);
                p.words.erase(0, space == std::string::npos ? space : space + 1);
            }
            if (!gasFrom(a, p.gas) || p.words.empty())
                bad();
            for (char32_t ch : codepoints(p.words))
                if (ch >= 128 && ch != 0x3000 && !lib.characters.count(ch))
                    problem(lib.entries.back().id + ": a character has no strokes: " + p.words);
            d.pieces.push_back(p);
        } else if (word == "latin") {
            p.kind = Kind::Latin;
            in >> a >> p.group >> b >> p.size >> p.x >> p.y;
            p.words = restOf(in);
            if (!gasFrom(a, p.gas) || p.words.empty() || b.empty()) {
                bad();
                continue;
            }
            p.way = b[0];
            d.pieces.push_back(p);
        } else if (word == "art") {
            p.kind = Kind::Art;
            in >> a >> p.group >> p.size >> p.x >> p.y >> p.words;
            p.ownGas = a == "-";
            if ((!p.ownGas && !gasFrom(a, p.gas)) || !lib.motifs.count(p.words))
                bad();
            else
                d.pieces.push_back(p);
        } else if (word == "frame") {
            p.kind = Kind::Frame;
            in >> a >> p.group >> p.w >> p.h >> p.radius;
            float x = 0.0f, y = 0.0f; // may be left out
            if (in >> x >> y)
                p.x = x, p.y = y;
            if (!gasFrom(a, p.gas))
                bad();
            d.pieces.push_back(p);
        } else if (word == "bulbs") {
            Lamps l;
            in >> l.a.x >> l.a.y >> l.b.x >> l.b.y >> l.count >> l.chase;
            d.lamps.push_back(l);
        } else if (word == "blink") {
            Switching s;
            in >> s.group >> s.period >> s.from >> s.to;
            d.switching.push_back(s);
        } else if (word == "cycle" || word == "fill") {
            uint32_t base = 0;
            int n = 1;
            float period = 1.0f;
            in >> base >> n >> period;
            for (int k = 0; k < n; ++k) {
                Switching s{base + uint32_t(k), period, float(k) / float(n), float(k + 1) / float(n)};
                if (word == "fill")
                    s = {base + uint32_t(k), period, float(k + 1) / float(n + 2), 1.0f};
                d.switching.push_back(s);
            }
        } else if (word == "alt") {
            std::vector<std::pair<Gas, Gas>> alt;
            while (in >> a) {
                const size_t gt = a.find('>');
                Gas from{}, to{};
                if (gt == std::string::npos || !gasFrom(a.substr(0, gt), from) || !gasFrom(a.substr(gt + 1), to))
                    bad();
                else
                    alt.push_back({from, to});
            }
            d.alternates.push_back(std::move(alt));
        } else {
            bad();
        }
    }
    return lib;
}

const Library& library()
{
    static const Library lib = load();
    return lib;
}

const Design& designOf(const SignEntry& e)
{
    static const Design nothing;
    const Library& lib = library();
    const auto it = lib.byId.find(e.id);
    return it == lib.byId.end() ? nothing : lib.designs[it->second];
}

// --- Drawing with strokes ---

struct Stroke {
    Line2 points;
    int part = 0; // which character
    Gas gas = Gas::White;
    uint32_t group = 0;
};

float cross2(glm::vec2 a, glm::vec2 b) { return a.x * b.y - a.y * b.x; }

float lengthOf(const Line2& l)
{
    float s = 0.0f;
    for (size_t k = 1; k < l.size(); ++k)
        s += glm::distance(l[k - 1], l[k]);
    return s;
}

// Shrunken kana (as in "kyatto"): in vertical writing they sit to the upper right.
bool smallKana(char32_t c)
{
    static const std::vector<char32_t> kSmall = codepoints("ぁぃぅぇぉっゃゅょゎァィゥェォッャュョヮ");
    return std::find(kSmall.begin(), kSmall.end(), c) != kSmall.end();
}

// Strokes for a run of text, centred on the origin. extent = the size of its box.
std::vector<Stroke> writeText(const std::string& words, float em, char way, glm::vec2* extent = nullptr)
{
    const Library& lib = library();
    std::vector<char32_t> chars = codepoints(words);
    if (way == 'r')
        std::reverse(chars.begin(), chars.end());
    const bool down = way == 'v';
    std::vector<Stroke> out;
    float at = 0.0f;
    for (size_t i = 0; i < chars.size(); ++i) {
        const char32_t c = chars[i];
        const int part = way == 'r' ? int(chars.size() - 1 - i) : int(i);
        if (c == U' ' || c == 0x3000) {
            at += c == U' ' ? em * 0.5f : em;
            continue;
        }
        if (c < 128) {
            float w = 0.0f;
            const float cap = em * 0.72f;
            const auto lines = redline::neon::strokeText(std::string(1, char(c)), redline::neon::Lettering::Block, cap, &w);
            const glm::vec2 o = down ? glm::vec2(-w * 0.5f, -at - em * 0.5f - cap * 0.5f) : glm::vec2(at, -cap * 0.5f);
            for (const auto& l : lines) {
                Stroke s;
                s.part = part;
                for (const glm::vec3& p : l)
                    s.points.push_back(glm::vec2(p) + o);
                out.push_back(std::move(s));
            }
            at += down ? em : w;
            continue;
        }
        const auto it = lib.characters.find(c);
        if (it != lib.characters.end()) {
            const glm::vec2 centre = down ? glm::vec2(0.0f, -at - em * 0.5f) : glm::vec2(at + em * 0.5f, 0.0f);
            const bool turn = down && (c == 0x30FC || c == 0x301C || c == 0xFF5E); // long marks stand upright
            const bool stop = down && (c == 0x3001 || c == 0x3002);                // comma and full stop
            const glm::vec2 nudge = stop ? glm::vec2(0.6f, 0.6f) : down && smallKana(c) ? glm::vec2(0.1f, 0.1f) : glm::vec2(0.0f);
            for (const Line2& l : it->second) {
                Stroke s;
                s.part = part;
                for (glm::vec2 p : l) {
                    if (turn)
                        p = {p.y, -p.x};
                    s.points.push_back(centre + (p + nudge) * em);
                }
                out.push_back(std::move(s));
            }
        }
        at += em;
    }
    const glm::vec2 shift = down ? glm::vec2(0.0f, at * 0.5f) : glm::vec2(-at * 0.5f, 0.0f);
    for (Stroke& s : out)
        for (glm::vec2& p : s.points)
            p += shift;
    if (extent)
        *extent = down ? glm::vec2(em, at) : glm::vec2(at, em);
    return out;
}

// A smooth curve through the points (Catmull-Rom); closed when it ends where it began.
Line2 smooth(const std::vector<float>& v, int steps)
{
    Line2 p;
    for (size_t k = 0; k + 1 < v.size(); k += 2)
        p.push_back({v[k], v[k + 1]});
    const int n = int(p.size());
    if (n < 3 || steps < 2)
        return p;
    const bool closed = glm::distance(p.front(), p.back()) < 1e-4f;
    auto at = [&](int k) {
        if (closed)
            return p[size_t((k % (n - 1) + n - 1) % (n - 1))];
        return k < 0 ? p[0] * 2.0f - p[1] : k >= n ? p[size_t(n - 1)] * 2.0f - p[size_t(n - 2)] : p[size_t(k)];
    };
    Line2 out{p.front()};
    for (int k = 0; k + 1 < n; ++k) {
        const glm::vec2 a = at(k - 1), b = at(k), c = at(k + 1), d = at(k + 2);
        for (int s = 1; s <= steps; ++s) {
            const float t = float(s) / float(steps), t2 = t * t, t3 = t2 * t;
            out.push_back(0.5f * (2.0f * b + (c - a) * t + (2.0f * a - 5.0f * b + 4.0f * c - d) * t2 + (3.0f * b - a - 3.0f * c + d) * t3));
        }
    }
    return out;
}

// The same line with fewer points, nowhere more than `slack` off: every bend in a tube costs triangles.
void thin(const Line2& in, size_t a, size_t b, float slack, Line2& out)
{
    float worst = 0.0f;
    size_t at = a;
    for (size_t k = a + 1; k < b; ++k) {
        const glm::vec2 d = in[b] - in[a];
        const float t = glm::clamp(glm::dot(in[k] - in[a], d) / std::max(glm::dot(d, d), 1e-9f), 0.0f, 1.0f);
        const float off = glm::distance(in[k], in[a] + d * t);
        if (off > worst)
            worst = off, at = k;
    }
    if (worst > slack) {
        thin(in, a, at, slack, out);
        thin(in, at, b, slack, out);
    } else {
        out.push_back(in[b]);
    }
}
Line2 thinned(const Line2& in, float slack)
{
    if (in.size() < 3)
        return in;
    Line2 out{in.front()};
    thin(in, 0, in.size() - 1, slack, out);
    return out;
}

// All the strokes of a piece, in sign space.
std::vector<Stroke> strokesOf(const Piece& p)
{
    std::vector<Stroke> out;
    auto add = [&](const std::vector<std::vector<glm::vec3>>& lines, glm::vec2 shift) {
        for (const auto& l : lines) {
            Stroke s;
            s.group = p.group;
            for (const glm::vec3& q : l)
                s.points.push_back(glm::vec2(q) + shift);
            out.push_back(std::move(s));
        }
    };
    if (p.kind == Kind::Text) {
        out = writeText(p.words, p.size, p.way);
        for (Stroke& s : out) {
            s.points = thinned(s.points, 0.006f * p.size);
            s.group = p.group + (p.seq > 0 ? uint32_t(s.part / p.seq) : 0u);
        }
    } else if (p.kind == Kind::Latin) {
        using redline::neon::Lettering;
        float w = 0.0f;
        const Lettering style = p.way == 's' ? Lettering::Script : p.way == 'r' ? Lettering::Roman : Lettering::Block;
        const auto lines = redline::neon::strokeText(p.words, style, p.size, &w);
        add(lines, glm::vec2(w, p.size) * -0.5f);
    } else if (p.kind == Kind::Frame) {
        const glm::vec2 h = glm::vec2(p.w, p.h) * 0.5f - p.radius;
        const int bend = p.radius > 0.2f ? 7 : 4;
        std::vector<glm::vec3> loop;
        for (int c = 0; c < 4; ++c)
            for (int k = 0; k <= bend; ++k) {
                const float a = (float(c) + float(k) / float(bend)) * kPi * 0.5f;
                loop.push_back({(c == 1 || c == 2 ? -h.x : h.x) + std::cos(a) * p.radius, (c > 1 ? -h.y : h.y) + std::sin(a) * p.radius, 0.0f});
            }
        loop.push_back(loop.front());
        add({loop}, {0.0f, 0.0f});
    } else {
        const float half = p.size * 0.5f;
        const int fine = p.size > 2.5f ? 6 : p.size > 1.2f ? 5 : 4;
        for (const MotifStroke& m : library().motifs.at(p.words)) {
            Stroke s;
            s.gas = m.gas;
            s.group = m.group ? m.group : p.group;
            if (m.kind == 'O') {
                const float from = m.v.size() == 6 ? m.v[4] : 90.0f, to = m.v.size() == 6 ? m.v[5] : 450.0f;
                const float r = std::max(m.v[2], m.v[3]) * half;
                const int n = std::max(3, int(std::ceil(std::abs(to - from) / 360.0f * std::clamp(17.0f + r * 10.0f, 12.0f, 32.0f))));
                for (int k = 0; k <= n; ++k) {
                    const float a = radians(from + (to - from) * float(k) / float(n));
                    s.points.push_back({m.v[0] + std::cos(a) * m.v[2], m.v[1] + std::sin(a) * m.v[3]});
                }
            } else {
                s.points = smooth(m.v, m.kind == 'S' ? fine : 1);
            }
            for (glm::vec2& q : s.points)
                q *= half;
            out.push_back(std::move(s));
        }
    }
    for (Stroke& s : out) {
        if (!p.ownGas)
            s.gas = p.gas;
        for (glm::vec2& q : s.points)
            q += glm::vec2(p.x, p.y);
    }
    return out;
}

// The line `d` to the left of another.
Line2 beside(const Line2& l, float d)
{
    if (d == 0.0f)
        return l;
    auto left = [](glm::vec2 a) {
        const float len = glm::length(a);
        return len > 1e-6f ? glm::vec2(-a.y, a.x) / len : glm::vec2(0.0f);
    };
    const bool closed = l.size() > 3 && glm::distance(l.front(), l.back()) < 1e-4f;
    Line2 out(l.size());
    const size_t last = l.size() - 1;
    for (size_t k = 0; k <= last; ++k) {
        glm::vec2 na = k > 0 ? left(l[k] - l[k - 1]) : closed ? left(l[last] - l[last - 1]) : glm::vec2(0.0f);
        glm::vec2 nb = k < last ? left(l[k + 1] - l[k]) : closed ? left(l[1] - l[0]) : glm::vec2(0.0f);
        if (glm::dot(na, na) < 0.5f)
            na = nb;
        if (glm::dot(nb, nb) < 0.5f)
            nb = na;
        glm::vec2 n = na + nb;
        n = glm::length(n) > 1e-3f ? glm::normalize(n) : nb;
        out[k] = l[k] + n * (d / std::max(glm::dot(n, nb), 0.6f));
    }
    return out;
}

float distanceTo(glm::vec2 p, glm::vec2 a, glm::vec2 b)
{
    const glm::vec2 d = b - a;
    const float t = glm::clamp(glm::dot(p - a, d) / std::max(glm::dot(d, d), 1e-9f), 0.0f, 1.0f);
    return glm::distance(p, a + d * t);
}
bool touching(const Line2& a, const Line2& b, float reach)
{
    for (size_t i = 1; i < a.size(); ++i)
        for (size_t j = 1; j < b.size(); ++j) {
            const glm::vec2 p = a[i - 1], q = a[i], r = b[j - 1], s = b[j];
            if (std::max(p.x, q.x) + reach < std::min(r.x, s.x) || std::max(r.x, s.x) + reach < std::min(p.x, q.x) ||
                std::max(p.y, q.y) + reach < std::min(r.y, s.y) || std::max(r.y, s.y) + reach < std::min(p.y, q.y))
                continue;
            if (cross2(q - p, r - p) * cross2(q - p, s - p) < 0.0f && cross2(s - r, p - r) * cross2(s - r, q - r) < 0.0f)
                return true;
            if (std::min({distanceTo(p, r, s), distanceTo(q, r, s), distanceTo(r, p, q), distanceTo(s, p, q)}) < reach)
                return true;
        }
    return false;
}

// Glass can't pass through glass: strokes that cross or meet stand at different
// heights, as few as will do.
std::vector<int> heights(const std::vector<Stroke>& strokes, float reach)
{
    std::vector<int> level(strokes.size(), 0);
    for (size_t i = 1; i < strokes.size(); ++i) {
        uint32_t used = 0;
        for (size_t j = 0; j < i; ++j)
            if (strokes[i].part == strokes[j].part && touching(strokes[i].points, strokes[j].points, reach))
                used |= 1u << level[j];
        while (level[i] < 4 && ((used >> level[i]) & 1u))
            ++level[i];
    }
    return level;
}

// How many tubes run side by side in each stroke, and how far apart: fewer and
// closer in a character crowded with strokes.
struct Bundle {
    int lines = 1;
    float apart = 0.0f;
};
std::vector<Bundle> bundles(const Piece& p, const std::vector<Stroke>& strokes)
{
    std::vector<Bundle> out(strokes.size());
    if (p.kind != Kind::Text)
        return out;
    std::unordered_map<int, size_t> count;
    for (const Stroke& s : strokes)
        ++count[s.part];
    for (size_t k = 0; k < strokes.size(); ++k) {
        const size_t n = count[strokes[k].part];
        const Line2& l = strokes[k].points;
        out[k].lines = glm::distance(l.front(), l.back()) < 1e-3f ? 1 : std::max(1, n > 11 ? std::min(p.lines, 2) : p.lines);
        out[k].apart = p.size * (n > 13 ? 0.034f : n > 9 ? 0.042f : 0.052f);
    }
    return out;
}

// --- Where things stand ---

float bladeThickness(const SignEntry& e) { return e.size.x > 0.85f ? 0.28f : 0.18f; }
float steelDepth(const SignEntry& e) { return std::clamp(e.size.y * 0.16f, 0.8f, 1.6f); }
// The front of the panel, from the origin.
float faceAt(const SignEntry& e, const Design& d)
{
    switch (e.shape) {
    case SignShape::Blade: return bladeThickness(e) * 0.5f;
    case SignShape::Rooftop: return steelDepth(e) + (d.panel == Panel::Box ? 0.35f : 0.08f);
    case SignShape::Window: return d.panel == Panel::None ? 0.02f : 0.05f;
    default: return d.panel == Panel::Box ? 0.2f : d.panel == Panel::Open ? 0.14f : 0.07f;
    }
}
// The painted letters are cut from sheet and stand proud of the panel.
float relief(const SignEntry& e, const Design& d) { return d.panel == Panel::None ? 0.0f : e.shape == SignShape::Rooftop ? 0.04f : 0.012f; }

// --- The unlit part ---

struct Shaper {
    redline::MeshBuilder& out;
    glm::mat4 place;
    glm::mat3 turn;
    Rng rng;

    void quad(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& d, const glm::vec3& low, const glm::vec3& high, Material m, float rough)
    {
        const glm::vec3 n = glm::cross(b - a, d - a);
        if (glm::dot(n, n) < 1e-14f)
            return;
        const glm::vec3 normal = glm::normalize(turn * glm::normalize(n));
        auto put = [&](const glm::vec3& p, const glm::vec3& col) {
            return out.vertex({glm::vec3(place * glm::vec4(p, 1.0f)), normal, col, float(m), {rough, 0.0f}, -1.0f});
        };
        const uint32_t i = put(a, low);
        put(b, low);
        put(c, high);
        put(d, high);
        out.addTriangle(i, i + 1, i + 2);
        out.addTriangle(i, i + 2, i + 3);
    }
    void quad(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& d, const glm::vec3& col, Material m = Material::Plain, float rough = 0.5f)
    {
        quad(a, b, c, d, col, col, m, rough);
    }
    void box(const glm::vec3& lo, const glm::vec3& hi, const glm::vec3& col, Material m = Material::Plain, float rough = 0.5f)
    {
        const glm::vec3 a(lo.x, lo.y, hi.z), b(hi.x, lo.y, hi.z), c(hi.x, hi.y, hi.z), d(lo.x, hi.y, hi.z);
        const glm::vec3 e(lo.x, lo.y, lo.z), f(hi.x, lo.y, lo.z), g(hi.x, hi.y, lo.z), h(lo.x, hi.y, lo.z);
        quad(a, b, c, d, col, m, rough);
        quad(f, e, h, g, col, m, rough);
        quad(b, f, g, c, col, m, rough);
        quad(e, a, d, h, col, m, rough);
        quad(d, c, g, h, col, m, rough);
        quad(e, f, b, a, col, m, rough);
    }
    // An angle iron from a to b, its two flanges along `u` and `v`.
    void angle(const glm::vec3& a, const glm::vec3& b, const glm::vec3& u, const glm::vec3& v, float size, const glm::vec3& col)
    {
        for (const glm::vec3& s : {u * size, v * size}) {
            quad(a, b, b + s, a + s, col, Material::Metal, 0.62f);
            quad(b, a, a + s, b + s, col, Material::Metal, 0.62f);
        }
    }
    // A square bar between any two points.
    void bar(const glm::vec3& a, const glm::vec3& b, float size, const glm::vec3& col, Material m = Material::Metal, float rough = 0.55f)
    {
        const glm::vec3 t = glm::normalize(b - a);
        const glm::vec3 s = glm::normalize(glm::cross(t, std::abs(t.y) > 0.9f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0))) * (size * 0.5f);
        const glm::vec3 r = glm::cross(t, s);
        const std::array<glm::vec3, 4> k{s + r, r - s, -s - r, s - r};
        for (size_t i = 0; i < 4; ++i)
            quad(a + k[i], a + k[(i + 1) % 4], b + k[(i + 1) % 4], b + k[i], col, m, rough);
    }
    glm::vec3 worn(const glm::vec3& c, float by) { return glm::clamp(c * (1.0f + rng.range(-by, by)), 0.0f, 1.0f); }

    // A panel of metal sheets side by side, darker toward the foot where the rain
    // leaves its dirt. toward: +1 faces front, -1 back.
    void sheets(const glm::vec2& lo, const glm::vec2& hi, float z, float toward, const glm::vec3& col)
    {
        const int nx = std::max(1, int(std::lround((hi.x - lo.x) / 0.95f))), ny = std::max(1, int(std::lround((hi.y - lo.y) / 1.8f)));
        const glm::vec2 step = (hi - lo) / glm::vec2(float(nx), float(ny));
        auto facing = [&](glm::vec2 a, glm::vec2 b, float at, const glm::vec3& low, const glm::vec3& high) {
            if (toward < 0.0f)
                std::swap(a.x, b.x);
            quad({a.x, a.y, at}, {b.x, a.y, at}, {b.x, b.y, at}, {a.x, b.y, at}, low, high, Material::Plain, 0.0f);
        };
        facing(lo, hi, z - toward * 0.006f, col * 0.35f, col * 0.35f); // the dark of the seams
        for (int y = 0; y < ny; ++y)
            for (int x = 0; x < nx; ++x) {
                const glm::vec2 a = lo + step * glm::vec2(float(x), float(y)) + 0.004f, b = lo + step * glm::vec2(float(x + 1), float(y + 1)) - 0.004f;
                const glm::vec3 c = worn(col, 0.09f);
                facing(a, b, z, c * 0.8f, c * 1.08f);
            }
    }
    // A raised strip along a stroke, `width` across, from z0 up to z1.
    void strip(const Line2& stroke, float width, float z0, float z1, const glm::vec3& col, bool back)
    {
        Line2 l = stroke;
        l.erase(std::unique(l.begin(), l.end(), [](glm::vec2 a, glm::vec2 b) { return glm::distance(a, b) < 1e-5f; }), l.end());
        if (l.size() < 2)
            return;
        if (glm::distance(l.front(), l.back()) > 1e-3f) { // square ends, a little past the glass
            const glm::vec2 a = glm::normalize(l[0] - l[1]), b = glm::normalize(l[l.size() - 1] - l[l.size() - 2]);
            l.front() += a * (width * 0.3f);
            l.back() += b * (width * 0.3f);
        }
        const Line2 left = beside(l, width * 0.5f), right = beside(l, -width * 0.5f);
        const glm::vec3 side = col * 0.55f;
        auto p = [](glm::vec2 q, float z) { return glm::vec3(q, z); };
        for (size_t k = 1; k < l.size(); ++k) {
            quad(p(right[k - 1], z1), p(right[k], z1), p(left[k], z1), p(left[k - 1], z1), col);
            quad(p(right[k - 1], z0), p(right[k], z0), p(right[k], z1), p(right[k - 1], z1), side);
            quad(p(left[k], z0), p(left[k - 1], z0), p(left[k - 1], z1), p(left[k], z1), side);
            if (back)
                quad(p(right[k], z0), p(right[k - 1], z0), p(left[k - 1], z0), p(left[k], z0), side);
        }
        const size_t e = l.size() - 1;
        quad(p(left[0], z0), p(right[0], z0), p(right[0], z1), p(left[0], z1), side);
        quad(p(right[e], z0), p(left[e], z0), p(left[e], z1), p(right[e], z1), side);
    }
};

// The letters and pictures in paint, behind the glass: what you read by day.
void paintLetters(Shaper& s, const SignEntry& e, const Design& d)
{
    const float face = faceAt(e, d), up = relief(e, d);
    const bool open = d.panel == Panel::Open;
    for (const Piece& p : d.pieces) {
        if (p.kind == Kind::Frame && !open)
            continue;
        const std::vector<Stroke> strokes = strokesOf(p);
        const std::vector<Bundle> bundle = bundles(p, strokes);
        for (size_t k = 0; k < strokes.size(); ++k) {
            const Stroke& stroke = strokes[k];
            const bool moving = p.kind == Kind::Art && stroke.group != p.group;
            if (moving && !open)
                continue; // only what's always there is painted: an animation's frames would lie over each other
            float width = 0.05f;
            glm::vec3 col = d.edge * 0.6f;
            if (p.kind == Kind::Text) {
                width = std::max(0.075f * p.size, float(bundle[k].lines - 1) * bundle[k].apart + 0.035f + 0.02f * p.size);
                col = d.paint;
            } else if (p.kind == Kind::Latin) {
                width = 0.14f * p.size;
                col = d.paint;
            } else if (p.kind == Kind::Art) {
                width = std::clamp(0.022f * p.size, 0.022f, 0.07f);
                if (!moving)
                    col = glm::pow(redline::neon::gasColor(stroke.gas), glm::vec3(1.0f / 2.2f)) * 0.42f + 0.05f;
            }
            s.strip(stroke.points, width, open ? face - 0.03f : face, face + up, col, open);
        }
    }
}

// A rim of angle iron round a panel, bolted through.
void rim(Shaper& s, glm::vec2 half, float z, float toward, const glm::vec3& col, bool bolts)
{
    const float w = 0.035f, z1 = z + 0.022f * toward, z2 = z1 + 0.006f * toward;
    auto rail = [&](glm::vec2 a, glm::vec2 b) {
        s.box({a.x, a.y, std::min(z, z1)}, {b.x, b.y, std::max(z, z1)}, col, Material::Metal, 0.5f);
        if (!bolts)
            return;
        const glm::vec2 run = b - a, mid = (a + b) * 0.5f;
        const bool across = run.x > run.y;
        const int n = std::max(2, int((across ? run.x : run.y) / 0.45f));
        for (int k = 0; k < n; ++k) {
            const float t = (float(k) + 0.5f) / float(n);
            const glm::vec2 c = across ? glm::vec2(a.x + run.x * t, mid.y) : glm::vec2(mid.x, a.y + run.y * t);
            s.box({c.x - 0.008f, c.y - 0.008f, std::min(z1, z2)}, {c.x + 0.008f, c.y + 0.008f, std::max(z1, z2)}, col * 1.3f, Material::Metal, 0.4f);
        }
    };
    rail({-half.x, half.y - w}, {half.x, half.y});
    rail({-half.x, -half.y}, {half.x, -half.y + w});
    rail({-half.x, -half.y + w}, {-half.x + w, half.y - w});
    rail({half.x - w, -half.y + w}, {half.x, half.y - w});
}

// What holds a sign up on a roof: posts of angle iron front and back, laced
// together, with a walk behind for the man who changes the tubes.
void rooftopSteel(Shaper& s, const SignEntry& e, const Design& d)
{
    const float w = e.size.x, h = e.size.y, deep = steelDepth(e), bottom = -h * 0.5f - kRooftopLegs, top = h * 0.5f;
    const glm::vec3 steel = d.panel == Panel::Open ? d.edge : d.edge * 0.75f;
    const int bays = std::max(2, int(std::lround(w / 2.1f))), floors = std::max(2, int(std::lround((h + kRooftopLegs) / 1.7f)));
    const float inset = 0.12f, back = 0.02f, front = deep - 0.02f;
    auto postX = [&](int k) { return -w * 0.5f + inset + (w - 2.0f * inset) * float(k) / float(bays); };
    auto floorY = [&](int k) { return bottom + (top - 0.05f - bottom) * float(k) / float(floors); };
    const glm::vec3 X(1, 0, 0), Y(0, 1, 0), Z(0, 0, 1);
    for (int b = 0; b <= bays; ++b) {
        const float x = postX(b), flange = b == bays ? -1.0f : 1.0f;
        s.angle({x, bottom, front}, {x, floorY(floors), front}, X * flange, -Z, 0.1f, s.worn(steel, 0.1f));
        s.angle({x, bottom, back}, {x, floorY(floors), back}, X * flange, Z, 0.1f, s.worn(steel, 0.1f));
        s.box({x - 0.14f, bottom, front - 0.2f}, {x + 0.14f, bottom + 0.05f, front + 0.08f}, steel * 0.7f, Material::Metal, 0.7f); // feet
        s.box({x - 0.14f, bottom, 0.0f}, {x + 0.14f, bottom + 0.05f, 0.24f}, steel * 0.7f, Material::Metal, 0.7f);
        for (int f = 0; f < floors; ++f) {
            const bool in = (f + b) % 2 == 0;
            s.angle({x, floorY(f), in ? back : front}, {x, floorY(f + 1), in ? front : back}, X * flange, Y, 0.06f, s.worn(steel, 0.12f));
            s.angle({x, floorY(f + 1), back}, {x, floorY(f + 1), front}, X * flange, -Y, 0.06f, steel);
        }
        if (b == bays)
            continue;
        const float x1 = postX(b + 1);
        for (int f = 0; f < floors; ++f) { // crossed braces up the back
            s.angle({x, floorY(f), back + 0.02f}, {x1, floorY(f + 1), back + 0.02f}, Y, Z, 0.05f, s.worn(steel, 0.12f));
            s.angle({x1, floorY(f), back + 0.05f}, {x, floorY(f + 1), back + 0.05f}, Y, Z, 0.05f, s.worn(steel, 0.12f));
        }
    }
    for (int f = 1; f <= floors; ++f) {
        s.angle({-w * 0.5f + inset, floorY(f), front}, {w * 0.5f - inset, floorY(f), front}, -Y, -Z, 0.08f, s.worn(steel, 0.08f));
        s.angle({-w * 0.5f + inset, floorY(f), back}, {w * 0.5f - inset, floorY(f), back}, -Y, Z, 0.08f, s.worn(steel, 0.08f));
    }
    if (d.panel == Panel::Open) { // the bars the letters are bolted to
        const float z = faceAt(e, d) - 0.05f;
        const int up = std::max(4, int(w / 0.75f)), along = std::max(4, int(h / 0.7f));
        for (int k = 0; k <= up; ++k) {
            const float x = -w * 0.5f + w * float(k) / float(up);
            s.bar({x, -h * 0.5f, z}, {x, top, z}, 0.03f, steel);
        }
        for (int k = 0; k <= along; ++k) {
            const float y = -h * 0.5f + h * float(k) / float(along);
            s.bar({-w * 0.5f, y, z - 0.03f}, {w * 0.5f, y, z - 0.03f}, 0.03f, steel);
        }
    }
    // The plank walk with its rail and ladder, and the transformers with their cables.
    const float walk = -h * 0.5f + 0.12f, plank = (deep - 0.42f) / 3.0f;
    for (int k = 0; k < 3; ++k) {
        const float z = 0.16f + plank * float(k);
        s.box({-w * 0.5f + 0.2f, walk - 0.04f, z}, {w * 0.5f - 0.2f, walk, z + plank - 0.02f}, s.worn({0.30f, 0.25f, 0.19f}, 0.12f));
    }
    s.bar({-w * 0.5f + 0.2f, walk + 0.95f, 0.06f}, {w * 0.5f - 0.2f, walk + 0.95f, 0.06f}, 0.035f, steel);
    const float ladder = w * 0.5f - 0.75f;
    for (float side : {-0.2f, 0.2f})
        s.bar({ladder + side, bottom, 0.02f}, {ladder + side, top + 0.4f, 0.02f}, 0.035f, steel);
    for (float y = bottom + 0.3f; y < top + 0.3f; y += 0.3f)
        s.bar({ladder - 0.2f, y, 0.02f}, {ladder + 0.2f, y, 0.02f}, 0.02f, steel);
    const int transformers = std::max(2, int(w / 2.2f));
    const glm::vec3 rubber(0.04f);
    for (int k = 0; k < transformers; ++k) {
        const float x = -w * 0.5f + 0.7f + (w - 2.4f) * float(k) / float(transformers - 1), z = deep - 0.4f;
        s.box({x, walk, z}, {x + 0.34f, walk + 0.42f, z + 0.22f}, s.worn({0.27f, 0.30f, 0.29f}, 0.15f));
        s.bar({x + 0.08f, walk + 0.42f, z + 0.1f}, {x + 0.08f, h * 0.18f, front - 0.05f}, 0.018f, rubber, Material::Plain, 0.0f);
        s.bar({x + 0.25f, walk + 0.42f, z + 0.1f}, {x + 0.45f, 0.0f, front - 0.05f}, 0.018f, rubber, Material::Plain, 0.0f);
    }
}

void bladeBody(Shaper& s, const SignEntry& e, const Design& d)
{
    const glm::vec2 half = e.size * 0.5f;
    const float t = bladeThickness(e) * 0.5f, in = t - 0.007f;
    // The case's four edges, then a face a side.
    s.box({-half.x, half.y - 0.012f, -in}, {half.x, half.y, in}, d.edge, Material::Metal, 0.6f);
    s.box({-half.x, -half.y, -in}, {half.x, -half.y + 0.012f, in}, d.edge * 0.6f, Material::Metal, 0.7f);
    s.box({-half.x, -half.y, -in}, {-half.x + 0.012f, half.y, in}, d.edge, Material::Metal, 0.6f);
    s.box({half.x - 0.012f, -half.y, -in}, {half.x, half.y, in}, d.edge, Material::Metal, 0.6f);
    s.sheets(-half, half, t, 1.0f, d.face);
    s.sheets(-half, half, -t, -1.0f, d.face);
    rim(s, half, t, 1.0f, d.edge, true);
    rim(s, half, -t, -1.0f, d.edge, true);
    s.box({-half.x - 0.02f, half.y, -t - 0.03f}, {half.x + 0.02f, half.y + 0.025f, t + 0.03f}, d.edge * 0.8f, Material::Metal, 0.6f); // rain cap
    // Brackets back to the wall, stays from above, the cable in.
    const int arms = std::max(2, int(std::lround(e.size.y / 1.6f)));
    const float wall = -half.x - kBladeGap;
    for (int k = 0; k < arms; ++k) {
        const float y = -half.y + e.size.y * (float(k) + 0.5f) / float(arms);
        s.box({wall, y - 0.03f, -0.03f}, {-half.x, y + 0.03f, 0.03f}, d.edge * 0.7f, Material::Metal, 0.6f);
        s.box({wall, y - 0.1f, -0.09f}, {wall + 0.012f, y + 0.1f, 0.09f}, d.edge * 0.7f, Material::Metal, 0.65f);
    }
    if (e.size.y > 3.0f) {
        const float out = half.x * 0.6f, reach = out - wall;
        for (float z : {-t * 0.7f, t * 0.7f})
            s.bar({out, half.y + 0.02f, z}, {wall, half.y + reach * 0.7f, z}, 0.016f, d.edge * 0.6f);
    }
    s.box({wall, half.y - 0.34f, t * 0.4f}, {wall + 0.1f, half.y - 0.12f, t * 0.4f + 0.12f}, {0.22f, 0.23f, 0.23f});
    s.bar({wall + 0.05f, half.y - 0.23f, t * 0.4f + 0.05f}, {-half.x, half.y - 0.3f, 0.02f}, 0.014f, glm::vec3(0.03f), Material::Plain, 0.0f);
}

// No case: the glass is wired to two rails and hung in the window with its transformer.
void windowBody(Shaper& s, glm::vec2 half)
{
    const glm::vec3 black(0.05f);
    for (float y : {-half.y * 0.5f, half.y * 0.5f})
        s.box({-half.x, y - 0.006f, 0.008f}, {half.x, y + 0.006f, 0.02f}, black);
    for (float x : {-half.x * 0.8f, half.x * 0.8f}) {
        s.bar({x, half.y * 0.5f, 0.008f}, {x, half.y + 0.18f, 0.008f}, 0.005f, glm::vec3(0.4f, 0.38f, 0.34f));
        s.bar({x, -half.y * 0.5f, 0.012f}, {x, half.y * 0.5f, 0.012f}, 0.008f, black, Material::Plain, 0.0f);
        s.bar({x, -half.y * 0.5f, 0.014f}, {x * 0.05f, -half.y - 0.03f, 0.03f}, 0.006f, black, Material::Plain, 0.0f);
    }
    s.box({-0.09f, -half.y - 0.1f, 0.0f}, {0.09f, -half.y - 0.01f, 0.07f}, {0.10f, 0.11f, 0.11f});
}

} // namespace

// --- What the game calls ---

void setSignFolder(const std::string& f) { folder() = f; }
const std::vector<SignEntry>& signCatalogue() { return library().entries; }
const std::vector<std::string>& signProblems() { return library().problems; }
const SignEntry* findSign(const std::string& id)
{
    const auto it = library().byId.find(id);
    return it == library().byId.end() ? nullptr : &library().entries[it->second];
}
float signDepth(const SignEntry& e) { return e.shape == SignShape::Blade ? bladeThickness(e) : faceAt(e, designOf(e)); }

std::vector<std::vector<glm::vec3>> strokeJapanese(const std::string& utf8, float height, bool vertical, glm::vec2* sizeOut)
{
    glm::vec2 box{0.0f};
    std::vector<std::vector<glm::vec3>> out;
    for (const Stroke& s : writeText(utf8, height, vertical ? 'v' : 'h', &box)) {
        out.emplace_back();
        for (glm::vec2 p : s.points)
            out.back().push_back(glm::vec3(p + box * 0.5f, 0.0f));
    }
    if (sizeOut)
        *sizeOut = box;
    return out;
}

redline::neon::Sign buildSign(const SignEntry& e, uint32_t seed)
{
    using namespace redline::neon;
    const Design& d = designOf(e);
    Rng rng(uint64_t(seed) * 0x9E3779B97F4A7C15ull + 11u);
    Sign sign;
    sign.onHour = std::fmod(d.on, 24.0f);
    sign.offHour = std::fmod(d.off, 24.0f);

    // Colours: the first scheme, or one of its alternates.
    const uint32_t scheme = rng.below(uint32_t(d.alternates.size()) + 1u);
    auto coloured = [&](Gas g) {
        if (scheme > 0)
            for (const auto& [from, to] : d.alternates[scheme - 1])
                if (from == g)
                    return to;
        return g;
    };

    // The engine keeps a blink in sixteenths of a period: round to those here, so the
    // frames of an animation follow each other without a gap or an overlap.
    const float start = float(rng.below(16));
    for (const Switching& s : d.switching) {
        const float period = std::max(std::round(s.period * 20.0f), 1.0f) / 20.0f;
        const float from = std::round(s.from * 16.0f), to = std::max(std::round(s.to * 16.0f), from + 1.0f);
        sign.blink.push_back({s.group, period, (to - from) / 16.0f, (start - from) / 16.0f * period});
    }

    const float radius = e.shape == SignShape::Rooftop ? 0.0075f : 0.006f;
    const float base = faceAt(e, d) + relief(e, d) + 0.05f;
    // Nobody bends a tube much over two metres: a longer run is several, end to end.
    auto glass = [&](const Line2& line, float z, Gas gas, uint32_t group) {
        const float whole = lengthOf(line);
        if (line.size() < 2 || whole < 0.004f)
            return;
        const int cuts = std::max(1, int(std::ceil(whole / 2.3f)));
        const float each = whole / float(cuts), gap = 0.012f;
        size_t k = 1;
        float before = 0.0f; // glass before line[k - 1]
        auto span = [&] { return glm::distance(line[k - 1], line[k]); };
        auto at = [&](float s) {
            const float len = span();
            return glm::vec3(glm::mix(line[k - 1], line[k], len > 0.0f ? glm::clamp((s - before) / len, 0.0f, 1.0f) : 0.0f), z);
        };
        auto reach = [&](float s, Tube* t) { // on to the segment that holds s, bending the tube through what's passed
            while (k + 1 < line.size() && before + span() < s - 1e-4f) {
                before += span();
                if (t)
                    t->points.push_back(glm::vec3(line[k], z));
                ++k;
            }
        };
        for (int c = 0; c < cuts; ++c) {
            Tube t;
            t.radius = radius;
            t.gas = gas;
            t.group = group;
            t.seed = rng.next();
            const float from = each * float(c) + (c ? gap : 0.0f), to = each * float(c + 1) - (c + 1 < cuts ? gap : 0.0f);
            reach(from, nullptr);
            t.points.push_back(at(from));
            reach(to, &t);
            t.points.push_back(at(to));
            sign.tubes.push_back(std::move(t));
        }
    };
    for (const Piece& p : d.pieces) {
        const std::vector<Stroke> strokes = strokesOf(p);
        const std::vector<Bundle> bundle = bundles(p, strokes);
        const float across = p.kind == Kind::Text ? float(p.lines - 1) * 0.052f * p.size : 0.0f;
        const std::vector<int> level = heights(strokes, across + radius * 2.2f);
        const float rise = radius * 2.3f;
        if (p.kind == Kind::Frame || p.kind == Kind::Art || p.lines > 1 || p.size >= 0.7f) {
            for (size_t k = 0; k < strokes.size(); ++k) {
                // Side by side means up and back down again: one tube doubled over at the ends.
                Line2 run;
                for (int n = 0; n < bundle[k].lines; ++n) {
                    Line2 one = beside(strokes[k].points, (float(n) - float(bundle[k].lines - 1) * 0.5f) * bundle[k].apart);
                    if (n % 2)
                        std::reverse(one.begin(), one.end());
                    run.insert(run.end(), one.begin(), one.end());
                }
                glass(run, base + float(level[k]) * rise, coloured(strokes[k].gas), strokes[k].group);
            }
            continue;
        }
        // Small letters: as many strokes to a tube as it will reach, blacked out between.
        const size_t first = sign.tubes.size();
        for (size_t k = 0; k < strokes.size();) {
            const uint32_t group = strokes[k].group;
            std::vector<std::vector<glm::vec3>> lines;
            for (; k < strokes.size() && strokes[k].group == group; ++k) {
                lines.emplace_back();
                for (glm::vec2 q : strokes[k].points)
                    lines.back().push_back(glm::vec3(q, base + float(level[k]) * rise));
            }
            addTubes(sign, lines, coloured(p.gas), group);
        }
        for (size_t k = first; k < sign.tubes.size(); ++k) {
            sign.tubes[k].radius = radius;
            sign.tubes[k].seed = rng.next();
        }
    }

    // Tired glass.
    for (float chance = d.wear; !sign.tubes.empty() && rng.unit() < chance; chance *= 0.4f) {
        Tube& t = sign.tubes[rng.below(uint32_t(sign.tubes.size()))];
        const float how = rng.unit();
        t.state = how < 0.4f ? State::Flicker : how < 0.6f ? State::Buzz : how < 0.85f ? State::Failing : State::Dead;
    }

    for (const Lamps& l : d.lamps) {
        BulbRow row;
        row.radius = e.shape == SignShape::Rooftop ? 0.045f : 0.028f;
        row.chase = l.chase;
        row.chaseOn = std::max(1, l.chase - 1);
        row.step = 0.15f;
        const float z = faceAt(e, d) + row.radius * 2.2f + 0.022f;
        for (int k = 0; k < l.count; ++k)
            row.points.push_back(glm::vec3(glm::mix(l.a, l.b, l.count > 1 ? float(k) / float(l.count - 1) : 0.5f), z));
        sign.bulbs.push_back(std::move(row));
    }
    return sign;
}

std::vector<redline::neon::Sign> placeSign(const SignEntry& e, uint32_t seed, const glm::mat4& place)
{
    std::vector<redline::neon::Sign> out{buildSign(e, seed)};
    out[0].transform = place;
    if (e.shape == SignShape::Blade) {
        out.push_back(out[0]);
        out[1].transform = place * glm::rotate(glm::mat4(1.0f), kPi, glm::vec3(0, 1, 0));
    }
    return out;
}

void addSignBody(redline::MeshBuilder& out, const SignEntry& e, const glm::mat4& place, bool letters)
{
    const Design& d = designOf(e);
    uint64_t name = 1469598103934665603ull;
    for (char c : e.id)
        name = (name ^ static_cast<unsigned char>(c)) * 1099511628211ull;
    Shaper s{out, place, glm::mat3(place), Rng(name)};
    const glm::vec2 half = e.size * 0.5f;
    const float face = faceAt(e, d);

    if (e.shape == SignShape::Blade) {
        bladeBody(s, e, d);
        if (!letters)
            return;
        paintLetters(s, e, d);
        s.place = place * glm::rotate(glm::mat4(1.0f), kPi, glm::vec3(0, 1, 0));
        s.turn = glm::mat3(s.place);
        paintLetters(s, e, d);
        return;
    }
    if (d.panel == Panel::None) {
        windowBody(s, half);
        return;
    }
    if (e.shape == SignShape::Rooftop)
        rooftopSteel(s, e, d);
    if (d.panel != Panel::Open) {
        const float back = e.shape == SignShape::Rooftop ? steelDepth(e) : 0.0f;
        s.box({-half.x, -half.y, back}, {half.x, half.y, face - 0.007f}, d.edge * 0.8f, Material::Metal, 0.6f);
        s.sheets(-half, half, face, 1.0f, d.face);
        rim(s, half, face, 1.0f, d.edge, e.shape != SignShape::Rooftop);
    } else if (e.shape != SignShape::Rooftop) { // rails off the wall
        for (float y : {-half.y * 0.55f, half.y * 0.55f}) {
            s.box({-half.x, y - 0.03f, face - 0.07f}, {half.x, y + 0.03f, face - 0.03f}, d.edge, Material::Metal, 0.6f);
            for (float x = -half.x + 0.2f; x < half.x; x += 1.0f)
                s.box({x - 0.02f, y - 0.02f, 0.0f}, {x + 0.02f, y + 0.02f, face - 0.07f}, d.edge * 0.7f, Material::Metal, 0.65f);
        }
    }
    if (letters)
        paintLetters(s, e, d);
}

} // namespace deck::tokyo
