#include "Paint.h"

#include <algorithm>
#include <memory>

namespace deck {

Canvas::Canvas(int width, int height, glm::vec3 background) : m_w(width), m_h(height), m_px(size_t(width) * size_t(height), background) {}

void Canvas::blend(int x, int y, const glm::vec3& c, float a)
{
    if (x < 0 || y < 0 || x >= m_w || y >= m_h || a <= 0.0f)
        return;
    glm::vec3& p = m_px[size_t(y) * size_t(m_w) + size_t(x)];
    p += (c - p) * std::min(a, 1.0f);
}
glm::vec3 Canvas::at(int x, int y) const
{
    return m_px[size_t(std::clamp(y, 0, m_h - 1)) * size_t(m_w) + size_t(std::clamp(x, 0, m_w - 1))];
}

// Fills where the signed distance is negative, softened over one pixel.
void Canvas::shape(glm::vec2 lo, glm::vec2 hi, Ink ink, const std::function<float(glm::vec2)>& distance)
{
    const int x0 = std::max(0, int(lo.x) - 2), x1 = std::min(m_w - 1, int(hi.x) + 2);
    const int y0 = std::max(0, int(lo.y) - 2), y1 = std::min(m_h - 1, int(hi.y) + 2);
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x)
            if (const float a = std::clamp(0.5f - distance({float(x) + 0.5f, float(y) + 0.5f}), 0.0f, 1.0f); a > 0.0f)
                blend(x, y, ink.color, a * ink.alpha);
}

void Canvas::roundRect(glm::vec2 a, glm::vec2 b, float radius, Ink ink, float outline)
{
    const glm::vec2 c = (a + b) * 0.5f, h = (b - a) * 0.5f - radius;
    shape(a, b, ink, [=](glm::vec2 p) {
        const glm::vec2 q = glm::abs(p - c) - h;
        const float d = glm::length(glm::max(q, glm::vec2(0.0f))) + std::min(std::max(q.x, q.y), 0.0f) - radius;
        return outline > 0.0f ? std::max(d, -outline - d) : d;
    });
}
void Canvas::rect(glm::vec2 a, glm::vec2 b, Ink ink) { roundRect(a, b, 0.0f, ink); }
void Canvas::frame(glm::vec2 a, glm::vec2 b, float width, Ink ink) { roundRect(a, b, 0.0f, ink, width); }

void Canvas::ellipse(glm::vec2 c, glm::vec2 r, Ink ink)
{
    shape(c - r, c + r, ink, [=](glm::vec2 p) { return (glm::length((p - c) / r) - 1.0f) * std::min(r.x, r.y); });
}
void Canvas::ring(glm::vec2 c, float inner, float outer, Ink ink, float a0, float a1)
{
    shape(c - outer, c + outer, ink, [=](glm::vec2 p) {
        const float r = glm::length(p - c), d = std::max(inner - r, r - outer);
        if (a1 - a0 >= kTau)
            return d;
        const float mid = (a0 + a1) * 0.5f, half = (a1 - a0) * 0.5f;
        const float off = std::abs(wrapPi(std::atan2(p.y - c.y, p.x - c.x) - mid));
        return std::max(d, (off - half) * r);
    });
}
void Canvas::line(glm::vec2 a, glm::vec2 b, float width, Ink ink)
{
    const glm::vec2 d = b - a;
    const float len2 = std::max(glm::dot(d, d), 1e-6f);
    shape(glm::min(a, b) - width, glm::max(a, b) + width, ink, [=](glm::vec2 p) {
        const float t = std::clamp(glm::dot(p - a, d) / len2, 0.0f, 1.0f);
        return glm::length(p - a - d * t) - width * 0.5f;
    });
}
void Canvas::polygon(const std::vector<glm::vec2>& pts, Ink ink)
{
    glm::vec2 lo(1e9f), hi(-1e9f);
    for (const glm::vec2& p : pts) {
        lo = glm::min(lo, p);
        hi = glm::max(hi, p);
    }
    shape(lo, hi, ink, [&](glm::vec2 p) {
        float best = 1e9f;
        bool in = false;
        for (size_t i = 0, j = pts.size() - 1; i < pts.size(); j = i++) {
            const glm::vec2 a = pts[j], d = pts[i] - a, q = p - a;
            const float t = std::clamp(glm::dot(q, d) / std::max(glm::dot(d, d), 1e-6f), 0.0f, 1.0f);
            best = std::min(best, glm::length(q - d * t));
            if ((pts[i].y > p.y) != (a.y > p.y) && p.x < d.x * (p.y - a.y) / d.y + a.x)
                in = !in;
        }
        return in ? -best : best;
    });
}
void Canvas::star(glm::vec2 c, float outer, float inner, int points, Ink ink, float turn)
{
    std::vector<glm::vec2> p;
    for (int i = 0; i < points * 2; ++i) {
        const float a = turn - kPi * 0.5f + kPi * float(i) / float(points), r = i % 2 ? inner : outer;
        p.push_back(c + r * glm::vec2(std::cos(a), std::sin(a)));
    }
    polygon(p, ink);
}

float Canvas::text(const redline::Font& font, const std::string& s, glm::vec2 c, float size, Ink ink, float angle, float stretch)
{
    if (!font.loaded() || s.empty())
        return 0.0f;
    // Lettered straight at the right size on a scrap, then laid down turned.
    const float px = size * 100.0f / std::max(1.0f, font.ascent(100.0f));
    const float w = font.measure(s, px), up = font.ascent(px), down = font.descent(px);
    const int tw = int(w) + 8, th = int(up + down) + 8;
    std::vector<uint8_t> scrap(size_t(tw) * size_t(th) * 4, 0);
    const uint8_t white[3] = {255, 255, 255};
    font.draw(scrap, tw, th, s, 4.0f, 4.0f + up, px, white);
    const glm::vec2 mid(float(tw) * 0.5f, 4.0f + up * 0.5f);
    const float ca = std::cos(angle), sa = std::sin(angle);
    const float reach = glm::length(glm::vec2(float(tw) * stretch, float(th)));
    auto sample = [&](float x, float y) {
        const int ix = int(std::floor(x)), iy = int(std::floor(y));
        const float fx = x - float(ix), fy = y - float(iy);
        auto g = [&](int i, int j) {
            return i < 0 || j < 0 || i >= tw || j >= th ? 0.0f : float(scrap[(size_t(j) * size_t(tw) + size_t(i)) * 4]) / 255.0f;
        };
        return glm::mix(glm::mix(g(ix, iy), g(ix + 1, iy), fx), glm::mix(g(ix, iy + 1), g(ix + 1, iy + 1), fx), fy);
    };
    for (int y = std::max(0, int(c.y - reach)); y <= std::min(m_h - 1, int(c.y + reach)); ++y)
        for (int x = std::max(0, int(c.x - reach)); x <= std::min(m_w - 1, int(c.x + reach)); ++x) {
            const glm::vec2 d(float(x) + 0.5f - c.x, float(y) + 0.5f - c.y);
            const glm::vec2 q((d.x * ca + d.y * sa) / stretch, -d.x * sa + d.y * ca);
            if (std::abs(q.x) < float(tw) * 0.5f && std::abs(q.y) < float(th))
                blend(x, y, ink.color, sample(q.x + mid.x - 0.5f, q.y + mid.y - 0.5f) * ink.alpha);
        }
    return w * stretch;
}

void Canvas::textArc(const redline::Font& font, const std::string& s, glm::vec2 c, float radius, float midAngle, float size, Ink ink,
                     bool outward)
{
    if (!font.loaded())
        return;
    const float px = size * 100.0f / std::max(1.0f, font.ascent(100.0f));
    const float total = font.measure(s, px), way = outward ? 1.0f : -1.0f;
    for (size_t i = 0; i < s.size(); ++i) {
        const float before = font.measure(s.substr(0, i), px), own = font.measure(s.substr(i, 1), px);
        const float a = midAngle + way * (before + own * 0.5f - total * 0.5f) / radius;
        text(font, s.substr(i, 1), c + radius * glm::vec2(std::cos(a), std::sin(a)), size, ink, a + way * kPi * 0.5f);
    }
}

void Canvas::suit(int which, glm::vec2 c, float h, Ink ink, bool upsideDown)
{
    const float r = h * 0.5f, f = upsideDown ? -1.0f : 1.0f;
    auto P = [&](float x, float y) { return c + r * glm::vec2(x, y * f); };
    // Curved outlines, sampled from the curve of each pip.
    std::vector<glm::vec2> p;
    if (which == 2) {
        for (int k = 0; k < 4; ++k)
            for (int i = 0; i < 8; ++i) {
                const float t = float(i) / 8.0f;
                const glm::vec2 a[] = {{0, -1}, {0.74f, 0}, {0, 1}, {-0.74f, 0}};
                const glm::vec2 q = glm::mix(a[k], a[(k + 1) % 4], t) * (1.0f - 0.28f * t * (1.0f - t));
                p.push_back(P(q.x, q.y));
            }
        polygon(p, ink);
        return;
    }
    if (which == 3) {
        ellipse(P(0, -0.50f), glm::vec2(r * 0.44f), ink);
        ellipse(P(-0.47f, 0.16f), glm::vec2(r * 0.44f), ink);
        ellipse(P(0.47f, 0.16f), glm::vec2(r * 0.44f), ink);
        ellipse(P(0, 0.0f), glm::vec2(r * 0.25f), ink);
    } else {
        const float flip = which == 0 ? -1.0f : 1.0f, lift = which == 0 ? -0.10f : 0.0f, k = which == 0 ? 0.88f : 1.0f;
        for (int i = 0; i < 64; ++i) {
            const float t = float(i) / 64.0f * kTau, s = std::sin(t);
            const float x = 16.0f * s * s * s;
            const float y = 13.0f * std::cos(t) - 5.0f * std::cos(2 * t) - 2.0f * std::cos(3 * t) - std::cos(4 * t);
            p.push_back(P(x / 17.5f, (-(y + 2.5f) / 14.5f * flip) * k + lift));
        }
        polygon(p, ink);
    }
    if (which != 1)
        polygon({P(-0.04f, 0.1f), P(0.04f, 0.1f), P(0.10f, 0.70f), P(0.34f, 1.0f), P(-0.34f, 1.0f), P(-0.10f, 0.70f)}, ink);
}

void Canvas::each(const std::function<void(int, int, glm::vec3&)>& f)
{
    for (int y = 0; y < m_h; ++y)
        for (int x = 0; x < m_w; ++x)
            f(x, y, m_px[size_t(y) * size_t(m_w) + size_t(x)]);
}

std::shared_ptr<const std::vector<uint8_t>> Canvas::pixels() const
{
    auto out = std::make_shared<std::vector<uint8_t>>(m_px.size() * 4);
    for (size_t i = 0; i < m_px.size(); ++i) {
        for (int k = 0; k < 3; ++k)
            (*out)[i * 4 + size_t(k)] = uint8_t(std::clamp(m_px[i][k], 0.0f, 1.0f) * 255.0f + 0.5f);
        (*out)[i * 4 + 3] = 255;
    }
    return out;
}

float tileNoise(float x, float y, int period, uint32_t seed)
{
    const int ix = int(std::floor(x)), iy = int(std::floor(y));
    const float fx = x - float(ix), fy = y - float(iy);
    auto h = [&](int i, int j) {
        i = ((i % period) + period) % period;
        j = ((j % period) + period) % period;
        uint32_t v = uint32_t(i) * 374761393u + uint32_t(j) * 668265263u + seed * 2246822519u;
        v = (v ^ (v >> 13)) * 1274126177u;
        return float((v ^ (v >> 16)) & 0xffffu) / 65535.0f;
    };
    const float sx = fx * fx * (3.0f - 2.0f * fx), sy = fy * fy * (3.0f - 2.0f * fy);
    return glm::mix(glm::mix(h(ix, iy), h(ix + 1, iy), sx), glm::mix(h(ix, iy + 1), h(ix + 1, iy + 1), sx), sy);
}

int addPainted(redline::TextureLibrary& lib, const std::string& name, const Canvas& art, float tileMetres, const Finish& f)
{
    const int w = art.width(), h = art.height();
    redline::TextureLayerDesc d;
    d.name = name;
    d.albedoPixels = art.pixels();
    d.pixelsWidth = w;
    d.pixelsHeight = h;
    d.tileMetres = tileMetres;
    d.flatRoughness = f.roughness;
    if (f.rough || f.metal || f.metalness > 0.0f) {
        auto arm = std::make_shared<std::vector<uint8_t>>(size_t(w) * size_t(h) * 4, uint8_t(255));
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                uint8_t* p = arm->data() + (size_t(y) * size_t(w) + size_t(x)) * 4;
                p[1] = uint8_t(std::clamp(f.rough ? f.rough(x, y) : f.roughness, 0.0f, 1.0f) * 255.0f);
                p[2] = uint8_t(std::clamp(f.metal ? f.metal(x, y) : f.metalness, 0.0f, 1.0f) * 255.0f);
            }
        d.armPixels = arm;
    }
    if (f.height && f.relief > 0.0f) {
        std::vector<float> z(size_t(w) * size_t(h));
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                z[size_t(y) * size_t(w) + size_t(x)] = f.height(x, y);
        auto normal = std::make_shared<std::vector<uint8_t>>(size_t(w) * size_t(h) * 4, uint8_t(255));
        auto g = [&](int x, int y) { return z[size_t((y + h) % h) * size_t(w) + size_t((x + w) % w)]; };
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const glm::vec3 n = glm::normalize(
                    glm::vec3((g(x - 1, y) - g(x + 1, y)) * f.relief, (g(x, y + 1) - g(x, y - 1)) * f.relief, 1.0f)); // green = up
                uint8_t* p = normal->data() + (size_t(y) * size_t(w) + size_t(x)) * 4;
                for (int k = 0; k < 3; ++k)
                    p[k] = uint8_t((n[k] * 0.5f + 0.5f) * 255.0f + 0.5f);
            }
        d.normalPixels = normal;
    }
    return lib.add(d);
}

} // namespace deck
