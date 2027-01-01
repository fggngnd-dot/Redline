#include "redline/Neon.h"

#include "redline/Mesh.h"
#include "redline/Renderer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <tuple>

#include <glm/gtc/matrix_transform.hpp>

namespace redline::neon {

namespace {
#include "HersheyFonts.inl"

constexpr float kPi = 3.14159265f;
constexpr float kStandoff = 0.05f;  // tubes stand this far off the backing (sign space, metres)
constexpr float kJumpBack = 0.025f; // blockout jumps between strokes run this far behind the letters
constexpr int kSides = 6;           // round the tube

// --- Hershey fonts ---

struct Glyph {
    int left = 0, right = 0;
    std::vector<std::vector<glm::vec2>> strokes; // Hershey units, y down
};
using Font = std::array<Glyph, 96>; // ASCII 32..127

Font parseFont(const char* data)
{
    Font font{};
    size_t glyph = 0;
    const char* p = data;
    while (*p && glyph < font.size()) {
        const char* end = std::strchr(p, '\n');
        const size_t len = end ? size_t(end - p) : std::strlen(p);
        if (len >= 10) {
            const int count = std::atoi(std::string(p + 5, 3).c_str());
            Glyph& g = font[glyph++];
            g.left = p[8] - 'R';
            g.right = p[9] - 'R';
            std::vector<glm::vec2> stroke;
            for (int k = 1; k < count && size_t(10 + 2 * k) <= len; ++k) {
                const char a = p[8 + 2 * k], b = p[9 + 2 * k];
                if (a == ' ' && b == 'R') { // pen up
                    if (stroke.size() > 1)
                        g.strokes.push_back(stroke);
                    stroke.clear();
                    continue;
                }
                stroke.push_back({float(a - 'R'), float(b - 'R')});
            }
            if (stroke.size() > 1)
                g.strokes.push_back(stroke);
        }
        if (!end)
            break;
        p = end + 1;
    }
    return font;
}

const Font& font(Lettering style)
{
    static const Font simplex = parseFont(kHersheySimplex);
    static const Font script = parseFont(kHersheyScript);
    static const Font roman = parseFont(kHersheyRoman);
    switch (style) {
    case Lettering::Script: return script;
    case Lettering::Roman: return roman;
    default: return simplex;
    }
}

// The same hash the shaders use (Hoskins' hash11 without sine): same numbers on CPU and GPU.
float hash11(float p)
{
    p = p * 0.1031f;
    p -= std::floor(p);
    p *= p + 33.33f;
    p *= p + p;
    return p - std::floor(p);
}

glm::vec3 transformPoint(const glm::mat4& m, const glm::vec3& p) { return glm::vec3(m * glm::vec4(p, 1.0f)); }

// --- Tube geometry ---

struct Path {
    std::vector<glm::vec3> points;
    std::vector<uint8_t> painted; // per segment (points.size() - 1)
};

// Bends every corner round, the way heated glass bends: an arc of radius ~2.5 tube
// radii (less where the segments are short), each half keeping its segment's paint.
Path roundCorners(const Path& in, float bend)
{
    if (in.points.size() < 3)
        return in;
    Path out;
    out.points.push_back(in.points.front());
    for (size_t k = 1; k + 1 < in.points.size(); ++k) {
        const glm::vec3 a = in.points[k - 1], p = in.points[k], b = in.points[k + 1];
        const float la = glm::length(a - p), lb = glm::length(b - p);
        if (la < 1e-5f || lb < 1e-5f) {
            out.painted.push_back(in.painted[k - 1]);
            out.points.push_back(p);
            continue;
        }
        const glm::vec3 da = (a - p) / la, db = (b - p) / lb;
        const float cosA = std::clamp(glm::dot(da, db), -1.0f, 1.0f);
        const float inner = std::acos(cosA);      // angle at the corner (pi = straight on)
        const float turn = kPi - inner;           // how far the tube turns
        if (turn < 0.12f) {
            out.painted.push_back(in.painted[k - 1]);
            out.points.push_back(p);
            continue;
        }
        float t = bend / std::tan(std::max(inner, 0.05f) * 0.5f);
        t = std::min(t, 0.45f * std::min(la, lb));
        const glm::vec3 s = p + da * t, e = p + db * t;
        const int n = std::max(2, int(std::ceil(turn / 0.3f)));
        out.painted.push_back(in.painted[k - 1]);
        out.points.push_back(s);
        for (int i = 1; i <= n; ++i) {
            const float u = float(i) / float(n);
            const glm::vec3 q = (1 - u) * (1 - u) * s + 2 * (1 - u) * u * p + u * u * e; // quadratic: close to the arc
            out.painted.push_back(i <= n / 2 ? in.painted[k - 1] : in.painted[k]);
            out.points.push_back(q);
        }
    }
    out.painted.push_back(in.painted.back());
    out.points.push_back(in.points.back());
    return out;
}

glm::vec3 anyPerpendicular(const glm::vec3& t)
{
    const glm::vec3 a = std::abs(t.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
    return glm::normalize(glm::cross(t, a));
}

struct Writer {
    MeshData& out;
    glm::mat4 toWorld;
    glm::mat3 normalToWorld;
    float scale;

    void vertex(const glm::vec3& signPos, const glm::vec3& signNormal, const glm::vec3& color, Material m, glm::vec2 uv,
                float layer)
    {
        Vertex v;
        v.position = transformPoint(toWorld, signPos) - out.origin;
        v.normal = glm::normalize(normalToWorld * signNormal);
        v.color = color;
        v.material = float(uint32_t(m));
        v.uv = uv;
        v.layer = layer;
        out.vertices.push_back(v);
        out.bounds.include(v.position + out.origin);
    }
    void quad(uint32_t a, uint32_t b, uint32_t c, uint32_t d)
    {
        out.indices.insert(out.indices.end(), {a, b, c, a, c, d});
    }
};

// A glass tube along `path` (sign space). Lit segments and painted ones get their own
// rings, so a vertex never blends the two codes.
void tubeMesh(Writer& w, const Path& path, float radius, const glm::vec3& glow, float codeBase, float blink)
{
    const size_t n = path.points.size();
    if (n < 2)
        return;
    std::vector<glm::vec3> tangents(n), normals(n);
    for (size_t k = 0; k < n; ++k) {
        const glm::vec3 prev = path.points[k > 0 ? k - 1 : 0], next = path.points[k + 1 < n ? k + 1 : n - 1];
        glm::vec3 t = next - prev;
        tangents[k] = glm::length(t) > 1e-7f ? glm::normalize(t) : (k > 0 ? tangents[k - 1] : glm::vec3(1, 0, 0));
    }
    // Parallel transport: the ring turns with the tube, never twists.
    normals[0] = anyPerpendicular(tangents[0]);
    for (size_t k = 1; k < n; ++k) {
        glm::vec3 nk = normals[k - 1] - tangents[k] * glm::dot(normals[k - 1], tangents[k]);
        normals[k] = glm::length(nk) > 1e-6f ? glm::normalize(nk) : anyPerpendicular(tangents[k]);
    }
    const float layer = -(1.0f + radius * w.scale * 10.0f);
    auto ring = [&](size_t k, float code) {
        const uint32_t base = uint32_t(w.out.vertices.size());
        const glm::vec3 b = glm::cross(tangents[k], normals[k]);
        for (int s = 0; s < kSides; ++s) {
            const float a = 2.0f * kPi * float(s) / float(kSides);
            const glm::vec3 radial = normals[k] * std::cos(a) + b * std::sin(a);
            w.vertex(path.points[k] + radial * radius, radial, glow, Material::Neon, {code, blink}, layer);
        }
        return base;
    };
    uint32_t prevRing = 0;
    int prevPaint = -1;
    for (size_t k = 0; k + 1 < n; ++k) {
        const int paint = path.painted[k];
        const float code = codeBase + (paint ? 8.0f : 0.0f);
        if (paint != prevPaint)
            prevRing = ring(k, code);
        const uint32_t next = ring(k + 1, code);
        for (int s = 0; s < kSides; ++s) {
            const uint32_t s1 = uint32_t((s + 1) % kSides);
            w.quad(prevRing + uint32_t(s), prevRing + s1, next + s1, next + uint32_t(s));
        }
        prevRing = next;
        prevPaint = paint;
    }
}

// A plain cylinder from a to b (stand-offs, electrode boots).
void cylinder(Writer& w, const glm::vec3& a, const glm::vec3& b, float radius, const glm::vec3& srgb, Material m,
              float uvx, int sides)
{
    const glm::vec3 axis = b - a;
    const float len = glm::length(axis);
    if (len < 1e-5f)
        return;
    const glm::vec3 t = axis / len, n = anyPerpendicular(t), bn = glm::cross(t, n);
    const uint32_t base = uint32_t(w.out.vertices.size());
    for (int s = 0; s < sides; ++s) {
        const float ang = 2.0f * kPi * float(s) / float(sides);
        const glm::vec3 r = n * std::cos(ang) + bn * std::sin(ang);
        w.vertex(a + r * radius, r, srgb, m, {uvx, 0.0f}, -1.0f);
        w.vertex(b + r * radius, r, srgb, m, {uvx, 0.0f}, -1.0f);
    }
    for (int s = 0; s < sides; ++s) {
        const uint32_t s0 = base + uint32_t(2 * s), s1 = base + uint32_t(2 * ((s + 1) % sides));
        w.quad(s0, s1, s1 + 1, s0 + 1);
    }
    // Flat cap on the b end.
    const uint32_t c = uint32_t(w.out.vertices.size());
    w.vertex(b, t, srgb, m, {uvx, 0.0f}, -1.0f);
    for (int s = 0; s < sides; ++s) {
        const float ang = 2.0f * kPi * float(s) / float(sides);
        w.vertex(b + (n * std::cos(ang) + bn * std::sin(ang)) * radius, t, srgb, m, {uvx, 0.0f}, -1.0f);
    }
    for (int s = 0; s < sides; ++s)
        w.out.indices.insert(w.out.indices.end(), {c, c + 1 + uint32_t(s), c + 1 + uint32_t((s + 1) % sides)});
}

// An axis-aligned box in sign space.
void box(Writer& w, const glm::vec3& lo, const glm::vec3& hi, const glm::vec3& srgb, Material m, float uvx)
{
    static const glm::vec3 kNormals[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    for (const glm::vec3& nrm : kNormals) {
        const glm::vec3 u = std::abs(nrm.x) > 0.5f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
        const glm::vec3 v = glm::cross(nrm, u);
        const glm::vec3 c = (lo + hi) * 0.5f, h = (hi - lo) * 0.5f;
        const uint32_t base = uint32_t(w.out.vertices.size());
        const glm::vec3 fc = c + nrm * h;
        for (int k = 0; k < 4; ++k) {
            const float su = (k == 0 || k == 3) ? -1.0f : 1.0f, sv = (k < 2) ? -1.0f : 1.0f;
            w.vertex(fc + u * h * su + v * h * sv, nrm, srgb, m, {uvx, 0.0f}, -1.0f);
        }
        // Wind so the face points along nrm (u x v = nrm).
        w.out.indices.insert(w.out.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
    }
}

// A frosted bulb: a small sphere of Material::Neon (phosphor-coated look: white when off).
void bulbMesh(Writer& w, const glm::vec3& c, float radius, const glm::vec3& glow, float codeBase, float blink)
{
    constexpr int kRings = 4, kSeg = 6;
    const float layer = -(1.0f + radius * w.scale * 10.0f);
    const uint32_t base = uint32_t(w.out.vertices.size());
    for (int r = 0; r <= kRings; ++r) {
        const float th = kPi * float(r) / float(kRings);
        for (int k = 0; k < kSeg; ++k) {
            const float ph = 2.0f * kPi * float(k) / float(kSeg);
            const glm::vec3 n(std::sin(th) * std::cos(ph), std::cos(th), std::sin(th) * std::sin(ph));
            w.vertex(c + n * radius, n, glow, Material::Neon, {codeBase, blink}, layer);
        }
    }
    for (int r = 0; r < kRings; ++r)
        for (int k = 0; k < kSeg; ++k) {
            const uint32_t a = base + uint32_t(r * kSeg + k), b = base + uint32_t(r * kSeg + (k + 1) % kSeg);
            w.quad(a, b, b + kSeg, a + kSeg);
        }
}

// The blink code that makes bulb `index` of a chasing row light in its turn.
float chaseCode(const BulbRow& row, size_t index)
{
    if (row.chase <= 0)
        return 0.0f;
    const int n = std::min(row.chase, 16);
    const float period20 = std::clamp(std::round(row.step * float(n) * 20.0f), 1.0f, 60000.0f);
    const float duty = std::clamp(std::round(float(std::clamp(row.chaseOn, 1, n)) / float(n) * 16.0f) - 1.0f, 0.0f, 15.0f);
    // Later bulbs light later: the lit ones march along the row.
    const float phase = std::fmod(16.0f - std::round(float(index % size_t(n)) / float(n) * 16.0f), 16.0f);
    return period20 * 256.0f + duty * 16.0f + phase;
}

glm::vec3 toSrgb(const glm::vec3& linear) { return glm::pow(glm::max(linear, glm::vec3(0.0f)), glm::vec3(1.0f / 2.2f)); }

glm::vec3 tubeGlow(const Tube& t)
{
    const glm::vec3 c = (t.colorOverride.r < 0.0f || t.colorOverride.g < 0.0f || t.colorOverride.b < 0.0f)
                            ? gasColor(t.gas)
                            : t.colorOverride;
    return c * t.brightness;
}

float tubeLength(const Tube& t)
{
    float len = 0.0f;
    for (size_t k = 1; k < t.points.size(); ++k)
        len += glm::length(t.points[k] - t.points[k - 1]);
    return len;
}

float signScale(const glm::mat4& m) { return (glm::length(glm::vec3(m[0])) + glm::length(glm::vec3(m[1])) + glm::length(glm::vec3(m[2]))) / 3.0f; }

} // namespace

// --- Lettering and shapes ---

std::vector<std::vector<glm::vec3>> strokeText(const std::string& text, Lettering style, float height, float* widthOut)
{
    const Font& f = font(style);
    const float scale = height / 21.0f; // Hershey capitals: 21 units from the top (-12) to the baseline (9)
    std::vector<std::vector<glm::vec3>> lines;
    float cursor = 0.0f;
    for (char ch : text) {
        int code = static_cast<unsigned char>(ch);
        if (code < 32 || code > 127)
            code = '?';
        const Glyph& g = f[size_t(code - 32)];
        for (const auto& stroke : g.strokes) {
            std::vector<glm::vec3> line;
            line.reserve(stroke.size());
            for (const glm::vec2& p : stroke)
                line.push_back({cursor + (p.x - float(g.left)) * scale, (9.0f - p.y) * scale, 0.0f});
            lines.push_back(std::move(line));
        }
        cursor += float(g.right - g.left) * scale;
    }
    if (widthOut)
        *widthOut = cursor;
    return lines;
}

std::vector<std::vector<glm::vec3>> arrow(float size)
{
    const float h = size * 0.5f;
    return {{{-h, 0, 0}, {h, 0, 0}}, {{h - size * 0.28f, size * 0.2f, 0}, {h, 0, 0}, {h - size * 0.28f, -size * 0.2f, 0}}};
}

std::vector<std::vector<glm::vec3>> border(glm::vec2 size, float cornerRadius)
{
    const glm::vec2 h = size * 0.5f;
    const float r = std::clamp(cornerRadius, 0.0f, std::min(h.x, h.y));
    std::vector<glm::vec3> loop;
    const glm::vec2 centres[4] = {{h.x - r, h.y - r}, {-h.x + r, h.y - r}, {-h.x + r, -h.y + r}, {h.x - r, -h.y + r}};
    for (int c = 0; c < 4; ++c)
        for (int k = 0; k <= 4; ++k) {
            const float a = (float(c) + float(k) / 4.0f) * kPi * 0.5f;
            loop.push_back({centres[c].x + std::cos(a) * r, centres[c].y + std::sin(a) * r, 0.0f});
        }
    loop.push_back(loop.front());
    return {loop};
}

std::vector<std::vector<glm::vec3>> martiniGlass(float size)
{
    const float s = size;
    std::vector<std::vector<glm::vec3>> lines;
    // Bowl: a V with its rim.
    lines.push_back({{-0.45f * s, 0.45f * s, 0}, {0.45f * s, 0.45f * s, 0}, {0.0f, 0.0f, 0}, {-0.45f * s, 0.45f * s, 0}});
    // Stem and foot.
    lines.push_back({{0, 0, 0}, {0, -0.4f * s, 0}});
    lines.push_back({{-0.22f * s, -0.45f * s, 0}, {0, -0.4f * s, 0}, {0.22f * s, -0.45f * s, 0}});
    // The olive, on its pick.
    std::vector<glm::vec3> olive;
    for (int k = 0; k <= 10; ++k) {
        const float a = float(k) / 10.0f * 2.0f * kPi;
        olive.push_back({0.1f * s + std::cos(a) * 0.07f * s, 0.27f * s + std::sin(a) * 0.07f * s, 0});
    }
    lines.push_back(olive);
    lines.push_back({{-0.05f * s, 0.15f * s, 0}, {0.3f * s, 0.42f * s, 0}});
    return lines;
}

std::vector<std::vector<glm::vec3>> star(float size, int points)
{
    points = std::max(points, 3);
    std::vector<glm::vec3> loop;
    for (int k = 0; k <= points * 2; ++k) {
        const float a = kPi * 0.5f + float(k) * kPi / float(points);
        const float r = (k % 2 == 0 ? 0.5f : 0.21f) * size;
        loop.push_back({std::cos(a) * r, std::sin(a) * r, 0.0f});
    }
    return {loop};
}

void addTubes(Sign& sign, const std::vector<std::vector<glm::vec3>>& lines, Gas gas, uint32_t group, const glm::mat4& place)
{
    // One tube per run of strokes, the way a bender makes a word from one length of
    // glass: strokes close together join through a blockout-painted jump behind the
    // letters; a tube ends (electrodes) after ~2.2 m of glass or at a wide gap.
    constexpr float kJoin = 0.45f, kMaxGlass = 2.2f;
    Tube current;
    float glass = 0.0f;
    auto flush = [&]() {
        if (current.points.size() > 1) {
            current.seed = uint32_t(sign.tubes.size()) * 2654435761u ^ group;
            sign.tubes.push_back(current);
        }
        current = Tube{};
        glass = 0.0f;
    };
    for (const auto& line : lines) {
        if (line.size() < 2)
            continue;
        std::vector<glm::vec3> pts;
        pts.reserve(line.size());
        for (const glm::vec3& p : line)
            pts.push_back(transformPoint(place, p));
        float len = 0.0f;
        for (size_t k = 1; k < pts.size(); ++k)
            len += glm::length(pts[k] - pts[k - 1]);
        if (!current.points.empty()) {
            const float gap = glm::length(pts.front() - current.points.back());
            if (gap > kJoin || glass + gap + len > kMaxGlass)
                flush();
        }
        if (current.points.empty()) {
            current.gas = gas;
            current.group = group;
            current.points = pts;
            current.blockout.assign(pts.size() - 1, 0);
            glass = len;
            continue;
        }
        // A painted jump: back from the end, across behind the letters, forward to the next stroke.
        const glm::vec3 back(0.0f, 0.0f, -kJumpBack);
        const glm::vec3 a = current.points.back(), b = pts.front();
        current.points.push_back(a + back);
        current.points.push_back(b + back);
        current.blockout.insert(current.blockout.end(), {1, 1, 1});
        glass += glm::length(a - b) + 2.0f * kJumpBack;
        current.points.insert(current.points.end(), pts.begin(), pts.end());
        current.blockout.insert(current.blockout.end(), pts.size() - 1, 0);
        glass += len;
    }
    flush();
}

// --- Shared with the shaders ---

glm::vec3 gasColor(Gas gas)
{
    switch (gas) {
    case Gas::Neon: return {1.0f, 0.18f, 0.04f};
    case Gas::Argon: return {0.35f, 0.55f, 1.0f};
    case Gas::Pink: return {1.0f, 0.25f, 0.55f};
    case Gas::Purple: return {0.6f, 0.2f, 1.0f};
    case Gas::Green: return {0.2f, 1.0f, 0.3f};
    case Gas::Gold: return {1.0f, 0.65f, 0.15f};
    case Gas::Turquoise: return {0.1f, 0.9f, 0.8f};
    case Gas::White: return {1.0f, 0.9f, 0.8f};
    case Gas::IceBlue: return {0.6f, 0.85f, 1.0f};
    case Gas::Uv: return {0.35f, 0.05f, 1.0f};
    default: return {1.0f, 0.18f, 0.04f};
    }
}

bool phosphor(Gas gas) { return gas != Gas::Neon && gas != Gas::Argon; }

float level(State state, float seed01, float blinkCode, float time)
{
    // Keep the clock small enough that float steps stay fine (the shaders do the same).
    const float t = std::fmod(std::max(time, 0.0f), 3600.0f);
    const float seed = seed01 * 1000.0f;
    float lvl = 1.0f;
    if (blinkCode >= 1.0f) {
        const float period = std::floor(blinkCode / 256.0f) / 20.0f;
        const float duty = (std::fmod(std::floor(blinkCode / 16.0f), 16.0f) + 1.0f) / 16.0f;
        const float phase = std::fmod(std::floor(blinkCode), 16.0f) / 16.0f;
        if (period > 0.0f) {
            float c = t / period + phase;
            c -= std::floor(c);
            if (c >= duty)
                lvl = 0.0f;
        }
    }
    switch (state) {
    case State::Dead: return 0.0f;
    case State::Failing: {
        // Mostly dark: now and then it struggles on in fits.
        const float fit = hash11(std::floor(t * 0.4f) + seed);
        const float stutter = hash11(std::floor(t * 22.0f) + seed * 3.1f);
        return lvl * (fit > 0.6f ? (stutter > 0.45f ? 0.85f : 0.08f) : 0.04f);
    }
    case State::Flicker: {
        // Steady, with short stuttering spells.
        const float spell = hash11(std::floor(t * 0.7f) + seed);
        const float stutter = hash11(std::floor(t * 30.0f) + seed * 1.7f);
        return lvl * (spell > 0.8f ? (stutter > 0.35f ? 1.0f : 0.2f) : 1.0f);
    }
    default: return lvl;
    }
}

float blinkCode(const Sign& sign, uint32_t group)
{
    for (const Blink& b : sign.blink) {
        if (b.group != group || b.period <= 0.0f)
            continue;
        const float period20 = std::clamp(std::round(b.period * 20.0f), 1.0f, 60000.0f);
        const float duty = std::clamp(std::round(b.duty * 16.0f) - 1.0f, 0.0f, 15.0f);
        const float period = period20 / 20.0f;
        float phase = std::round(b.offset / period * 16.0f);
        phase = std::fmod(std::fmod(phase, 16.0f) + 16.0f, 16.0f);
        return period20 * 256.0f + duty * 16.0f + phase;
    }
    return 0.0f;
}

float switchedOn(const Sign& sign, float hour)
{
    if (sign.onHour == sign.offHour)
        return 1.0f;
    const float h = std::fmod(std::fmod(hour, 24.0f) + 24.0f, 24.0f);
    return sign.onHour < sign.offHour ? float(h >= sign.onHour && h < sign.offHour)
                                      : float(h >= sign.onHour || h < sign.offHour);
}

// --- Geometry ---

void buildMesh(const Sign& sign, MeshData& out)
{
    if (out.vertices.empty())
        out.origin = glm::vec3(sign.transform[3]);
    Writer w{out, sign.transform, glm::mat3(sign.transform), signScale(sign.transform)};

    glm::vec3 lo(1e9f), hi(-1e9f);
    for (const Tube& t : sign.tubes)
        for (const glm::vec3& p : t.points) {
            lo = glm::min(lo, p);
            hi = glm::max(hi, p);
        }
    for (const BulbRow& row : sign.bulbs)
        for (const glm::vec3& p : row.points) {
            lo = glm::min(lo, p);
            hi = glm::max(hi, p);
        }
    if (lo.x > hi.x) {
        if (sign.backing == Backing::None || sign.backingSize.x <= 0.0f)
            return;
        lo = hi = glm::vec3(0.0f); // a bare backing (a wall for signs), centred on the origin
    }

    for (size_t ti = 0; ti < sign.tubes.size(); ++ti) {
        const Tube& t = sign.tubes[ti];
        if (t.points.size() < 2)
            continue;
        Path path;
        // Electrode legs: the tube bends back through the backing at both ends.
        const glm::vec3 back(0.0f, 0.0f, -kStandoff);
        path.points.push_back(t.points.front() + back);
        path.painted.push_back(1);
        for (size_t k = 0; k < t.points.size(); ++k) {
            path.points.push_back(t.points[k]);
            if (k + 1 < t.points.size())
                path.painted.push_back(uint8_t(t.paintedAt(k)));
        }
        path.painted.push_back(1);
        path.points.push_back(t.points.back() + back);
        const float r = std::max(t.radius, 0.002f);
        const Path round = roundCorners(path, 2.5f * r);
        const float seed01 = float(t.seed % 997u) / 997.0f * 0.99f;
        const float codeBase = float(uint32_t(t.state)) + (phosphor(t.gas) ? 16.0f : 0.0f) + seed01;
        tubeMesh(w, round, r, tubeGlow(t), codeBase, blinkCode(sign, t.group));

        // Electrode boots where the legs meet the backing, and stand-offs (clear
        // posts with a clip) every ~35 cm along the lit glass.
        const glm::vec3 boot(0.03f, 0.03f, 0.03f);
        for (const glm::vec3& end : {t.points.front(), t.points.back()})
            cylinder(w, end + back - glm::vec3(0, 0, 0.002f), end + back * 0.45f, r * 1.9f, boot, Material::Plain, 0.0f, 6);
        float along = 0.0f;
        for (size_t k = 1; k < t.points.size(); ++k) {
            const glm::vec3 a = t.points[k - 1], b = t.points[k];
            if (t.paintedAt(k - 1))
                continue;
            const float len = glm::length(b - a);
            float next = 0.35f - along;
            while (next < len) {
                const glm::vec3 p = a + (b - a) * (next / len);
                cylinder(w, p + back, p - glm::vec3(0, 0, r * 0.8f), 0.0035f, glm::vec3(0.62f, 0.64f, 0.66f), Material::Metal,
                         0.35f, 5);
                next += 0.35f;
            }
            along = len - (next - 0.35f);
        }
    }

    // Marquee bulbs, each on a little dark socket.
    for (size_t ri = 0; ri < sign.bulbs.size(); ++ri) {
        const BulbRow& row = sign.bulbs[ri];
        const float seed01 = float((uint32_t(ri) * 2654435761u) % 997u) / 997.0f * 0.99f;
        const float codeBase = float(uint32_t(row.state)) + 16.0f + seed01;
        const float steady = blinkCode(sign, row.group);
        for (size_t k = 0; k < row.points.size(); ++k) {
            const glm::vec3 p = row.points[k];
            bulbMesh(w, p, row.radius, row.color * row.brightness, codeBase, row.chase > 0 ? chaseCode(row, k) : steady);
            cylinder(w, p - glm::vec3(0, 0, row.radius * 2.2f), p - glm::vec3(0, 0, row.radius * 0.6f), row.radius * 0.6f,
                     glm::vec3(0.08f, 0.07f, 0.06f), Material::Plain, 0.0f, 6);
        }
    }

    // The backing.
    if (sign.backing != Backing::None) {
        const glm::vec3 c = (lo + hi) * 0.5f;
        glm::vec2 size = sign.backingSize;
        float depth = 0.02f;
        switch (sign.backing) {
        case Backing::Raceway:
            if (size.x <= 0.0f)
                size = {hi.x - lo.x + 0.16f, std::max(0.1f, (hi.y - lo.y) * 0.22f)};
            depth = 0.075f;
            break;
        case Backing::Box:
            if (size.x <= 0.0f)
                size = {hi.x - lo.x + 0.3f, hi.y - lo.y + 0.3f};
            depth = 0.2f;
            break;
        default:
            if (size.x <= 0.0f)
                size = {hi.x - lo.x + 0.24f, hi.y - lo.y + 0.24f};
            depth = 0.02f;
            break;
        }
        const glm::vec3 blo(c.x - size.x * 0.5f, c.y - size.y * 0.5f, -kStandoff - depth);
        const glm::vec3 bhi(c.x + size.x * 0.5f, c.y + size.y * 0.5f, -kStandoff);
        box(w, blo, bhi, toSrgb(sign.backingColor), Material::Plain, 0.0f);
        if (sign.backing == Backing::Box) {
            // A raised lip round the face, like a can sign's retainer.
            const float lip = 0.025f, t = 0.02f;
            const glm::vec3 srgb = toSrgb(sign.backingColor * 0.7f);
            box(w, {blo.x, bhi.y - t, bhi.z}, {bhi.x, bhi.y, bhi.z + lip}, srgb, Material::Plain, 0.0f);
            box(w, {blo.x, blo.y, bhi.z}, {bhi.x, blo.y + t, bhi.z + lip}, srgb, Material::Plain, 0.0f);
            box(w, {blo.x, blo.y, bhi.z}, {blo.x + t, bhi.y, bhi.z + lip}, srgb, Material::Plain, 0.0f);
            box(w, {bhi.x - t, blo.y, bhi.z}, {bhi.x, bhi.y, bhi.z + lip}, srgb, Material::Plain, 0.0f);
        }
    }
}

std::vector<TubeLight> tubeLights(const Sign& sign, size_t maxLights)
{
    // Group the lit glass by colour, blink group and (for misbehaving tubes) the tube
    // itself, so a failing letter's light fails with it.
    struct Acc {
        glm::vec3 lo{1e9f}, hi{-1e9f};
        glm::vec3 glow{0.0f};
        float length = 0.0f;
        State state = State::On;
        float seed = 0.0f, blink = 0.0f;
    };
    std::map<std::tuple<int, int, int, uint32_t, int>, Acc> groups;
    for (size_t ti = 0; ti < sign.tubes.size(); ++ti) {
        const Tube& t = sign.tubes[ti];
        if (t.painted || t.state == State::Dead || t.points.size() < 2)
            continue;
        const glm::vec3 g = tubeGlow(t);
        const bool own = t.state == State::Flicker || t.state == State::Failing;
        const auto key = std::make_tuple(int(g.r * 16.0f), int(g.g * 16.0f), int(g.b * 16.0f), t.group, own ? int(ti) : -1);
        Acc& a = groups[key];
        float len = 0.0f;
        for (size_t k = 1; k < t.points.size(); ++k) {
            if (t.paintedAt(k - 1))
                continue;
            a.lo = glm::min(a.lo, glm::min(t.points[k - 1], t.points[k]));
            a.hi = glm::max(a.hi, glm::max(t.points[k - 1], t.points[k]));
            len += glm::length(t.points[k] - t.points[k - 1]);
        }
        a.glow += g * len;
        a.length += len;
        a.state = own ? t.state : a.state;
        a.seed = float(t.seed % 997u) / 997.0f * 0.99f;
        a.blink = blinkCode(sign, t.group);
    }
    std::vector<TubeLight> lights;
    const float s = signScale(sign.transform);
    for (const BulbRow& row : sign.bulbs) {
        if (row.points.empty() || row.state == State::Dead)
            continue;
        glm::vec3 blo(1e9f), bhi(-1e9f);
        for (const glm::vec3& p : row.points) {
            blo = glm::min(blo, p);
            bhi = glm::max(bhi, p);
        }
        const glm::vec3 c = (blo + bhi) * 0.5f, ext = (bhi - blo) * 0.5f;
        TubeLight l;
        l.centre = transformPoint(sign.transform, c + glm::vec3(0.0f, 0.0f, 0.2f));
        l.half = glm::mat3(sign.transform) * (ext.x >= ext.y ? glm::vec3(ext.x, 0, 0) : glm::vec3(0, ext.y, 0)) * 0.85f;
        // A chase keeps the same share of bulbs lit, so its light stays steady.
        const float lit = row.chase > 0 ? float(std::clamp(row.chaseOn, 1, row.chase)) / float(row.chase) : 1.0f;
        l.color = row.color * row.brightness * std::min(0.3f * float(row.points.size()) * lit, 12.0f);
        l.radius = std::clamp(5.0f + 3.0f * std::sqrt(glm::length(ext) * 2.0f * s), 5.0f, 16.0f);
        l.state = row.state;
        l.blink = row.chase > 0 ? 0.0f : blinkCode(sign, row.group);
        lights.push_back(l);
    }
    for (const auto& [key, a] : groups) {
        if (a.length <= 0.0f)
            continue;
        TubeLight l;
        const glm::vec3 c = (a.lo + a.hi) * 0.5f, ext = (a.hi - a.lo) * 0.5f;
        // The line runs along the group's long side, a little out from the glass.
        const glm::vec3 axis = ext.x >= ext.y ? glm::vec3(ext.x, 0, 0) : glm::vec3(0, ext.y, 0);
        const glm::vec3 centre = c + glm::vec3(0.0f, 0.0f, 0.2f);
        l.centre = transformPoint(sign.transform, centre);
        l.half = glm::mat3(sign.transform) * (axis * 0.85f);
        const float len = a.length * s;
        const glm::vec3 avg = a.glow / a.length;
        l.color = avg * std::min(2.5f + 2.5f * len, 14.0f);
        l.radius = std::clamp(6.0f + 3.5f * std::sqrt(len), 6.0f, 20.0f);
        l.state = a.state;
        l.seed = a.seed;
        l.blink = a.blink;
        lights.push_back(l);
    }
    // Keep the strongest; fold the rest into the nearest kept one.
    std::sort(lights.begin(), lights.end(), [](const TubeLight& x, const TubeLight& y) {
        return x.color.r + x.color.g + x.color.b > y.color.r + y.color.g + y.color.b;
    });
    if (lights.size() > maxLights) {
        for (size_t k = maxLights; k < lights.size(); ++k) {
            size_t best = 0;
            float bestD = 1e30f;
            for (size_t j = 0; j < maxLights; ++j) {
                const float d = glm::length(lights[j].centre - lights[k].centre);
                if (d < bestD) {
                    bestD = d;
                    best = j;
                }
            }
            lights[best].color += lights[k].color * 0.7f;
        }
        lights.resize(maxLights);
    }
    return lights;
}

// --- SignSet ---

struct SignSet::Entry {
    SignHandle handle = 0;
    int64_t chunk = -1;
    Sign sign;
    std::vector<TubeLight> lights;
    glm::vec3 centre{0.0f};
    float radius = 0.0f;
    std::unique_ptr<Mesh> mesh;
    uint64_t triangles = 0;
    struct Noisy {
        glm::vec3 position;
        State state;
        float seed, blink, length;
    };
    std::vector<Noisy> noisy;
};

SignSet::SignSet() = default;
SignSet::~SignSet() = default;

SignHandle SignSet::add(const Sign& sign, int64_t chunkKey)
{
    auto e = std::make_unique<Entry>();
    e->handle = m_next++;
    if (m_next == 0)
        m_next = 1;
    e->chunk = chunkKey;
    e->sign = sign;
    e->lights = tubeLights(sign);
    glm::vec3 lo(1e9f), hi(-1e9f);
    auto grow = [&](const glm::vec3& p) {
        const glm::vec3 wp = transformPoint(sign.transform, p);
        lo = glm::min(lo, wp);
        hi = glm::max(hi, wp);
    };
    for (const Tube& t : sign.tubes)
        for (const glm::vec3& p : t.points)
            grow(p);
    for (const BulbRow& row : sign.bulbs)
        for (const glm::vec3& p : row.points)
            grow(p);
    if (lo.x > hi.x)
        lo = hi = glm::vec3(sign.transform[3]);
    e->centre = (lo + hi) * 0.5f;
    e->radius = glm::length(hi - lo) * 0.5f + 0.3f;
    for (const Tube& t : sign.tubes)
        if ((t.state == State::Buzz || t.state == State::Failing || t.state == State::Flicker) && t.points.size() > 1) {
            glm::vec3 c(0.0f);
            for (const glm::vec3& p : t.points)
                c += p;
            c /= float(t.points.size());
            e->noisy.push_back({transformPoint(sign.transform, c), t.state, float(t.seed % 997u) / 997.0f * 0.99f,
                                blinkCode(sign, t.group), tubeLength(t) * signScale(sign.transform)});
        }
    const SignHandle h = e->handle;
    m_entries.push_back(std::move(e));
    return h;
}

void SignSet::remove(SignHandle handle)
{
    m_entries.erase(std::remove_if(m_entries.begin(), m_entries.end(), [&](const auto& e) { return e->handle == handle; }),
                    m_entries.end());
}

void SignSet::removeChunk(int64_t chunkKey)
{
    m_entries.erase(std::remove_if(m_entries.begin(), m_entries.end(), [&](const auto& e) { return e->chunk == chunkKey; }),
                    m_entries.end());
}

void SignSet::clear() { m_entries.clear(); }

size_t SignSet::size() const { return m_entries.size(); }

const Sign* SignSet::find(SignHandle handle) const
{
    for (const auto& e : m_entries)
        if (e->handle == handle)
            return &e->sign;
    return nullptr;
}

void SignSet::draw(const DrawContext& ctx, std::vector<MeshInstance>& instances, std::vector<LocalLight>& lights)
{
    m_stats = {};
    const float lightFade = std::clamp((ctx.darkness - 0.08f) / 0.4f, 0.0f, 1.0f);
    for (auto& e : m_entries) {
        const float d = glm::length(e->centre - ctx.viewPos) - e->radius;
        if (d > ctx.meshDistance)
            continue;
        if (!e->mesh) {
            MeshData data;
            buildMesh(e->sign, data);
            if (data.empty())
                continue;
            e->triangles = data.indices.size() / 3;
            e->mesh = std::make_unique<Mesh>(data);
            ++m_stats.meshesBuilt;
        }
        float on = switchedOn(e->sign, ctx.hour);
        if (e->sign.onTheGrid && ctx.power)
            on *= std::clamp(ctx.power({e->centre.x, e->centre.z}), 0.0f, 1.0f);
        MeshInstance inst;
        inst.mesh = e->mesh.get();
        inst.params = glm::vec4(on, 0.0f, 0.0f, 0.0f);
        instances.push_back(inst);
        ++m_stats.signsDrawn;
        m_stats.triangles += e->triangles;
        if (on <= 0.0f || lightFade <= 0.0f || d > ctx.lightDistance)
            continue;
        for (const TubeLight& tl : e->lights) {
            const float lv = level(tl.state, tl.seed, tl.blink, ctx.time) * on * lightFade;
            if (lv <= 0.01f)
                continue;
            LocalLight l;
            l.position = tl.centre;
            l.lineHalf = tl.half;
            l.radius = tl.radius;
            l.color = tl.color * lv;
            lights.push_back(l);
            ++m_stats.lights;
        }
    }
}

std::vector<NoisyTube> SignSet::noisyTubes(const DrawContext& ctx, float range, size_t max) const
{
    std::vector<NoisyTube> out;
    for (const auto& e : m_entries) {
        if (glm::length(e->centre - ctx.viewPos) - e->radius > range)
            continue;
        float on = switchedOn(e->sign, ctx.hour);
        if (e->sign.onTheGrid && ctx.power)
            on *= std::clamp(ctx.power({e->centre.x, e->centre.z}), 0.0f, 1.0f);
        if (on <= 0.0f)
            continue;
        for (const Entry::Noisy& n : e->noisy) {
            if (glm::length(n.position - ctx.viewPos) > range)
                continue;
            out.push_back({n.position, level(n.state, n.seed, n.blink, ctx.time) * on, n.state, n.length});
        }
    }
    std::sort(out.begin(), out.end(), [&](const NoisyTube& a, const NoisyTube& b) {
        return glm::length(a.position - ctx.viewPos) < glm::length(b.position - ctx.viewPos);
    });
    if (out.size() > max)
        out.resize(max);
    return out;
}

} // namespace redline::neon
