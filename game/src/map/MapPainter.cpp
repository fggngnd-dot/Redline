#include "map/MapPainter.h"

#include <algorithm>
#include <glm/glm.hpp>
#include <cmath>

namespace sandbox::map {

using redline::Rgba;

void MapView::worldBounds(glm::vec2& mn, glm::vec2& mx) const
{
    const glm::vec2 corners[4] = {clipMin, {clipMax.x, clipMin.y}, clipMax, {clipMin.x, clipMax.y}};
    mn = glm::vec2(1e30f);
    mx = glm::vec2(-1e30f);
    for (const glm::vec2& c : corners) {
        const glm::vec2 w = toWorld(c);
        mn = glm::min(mn, w);
        mx = glm::max(mx, w);
    }
}

void MapPainter::convexScreen(const glm::vec2* pts, int count, Rgba color)
{
    if (count < 3 || color.a <= 0.0f)
        return;
    glm::vec2 mn = pts[0], mx = pts[0];
    for (int i = 1; i < count; ++i) {
        mn = glm::min(mn, pts[i]);
        mx = glm::max(mx, pts[i]);
    }
    const glm::vec2 lo = m_view.clipMin, hi = m_view.clipMax;
    if (mx.x < lo.x || mx.y < lo.y || mn.x > hi.x || mn.y > hi.y)
        return;
    const bool needsClip = m_view.clip && (mn.x < lo.x || mn.y < lo.y || mx.x > hi.x || mx.y > hi.y);
    if (!needsClip) {
        for (int i = 1; i + 1 < count; ++i)
            m_canvas.triangle(pts[0], pts[i], pts[i + 1], color);
        return;
    }
    // Sutherland-Hodgman against the four sides of the frame.
    m_a.assign(pts, pts + count);
    for (int side = 0; side < 4 && m_a.size() >= 3; ++side) {
        const int axis = side & 1;
        const bool keepAbove = side < 2;
        const float edge = keepAbove ? lo[axis] : hi[axis];
        auto in = [&](glm::vec2 p) { return keepAbove ? p[axis] >= edge : p[axis] <= edge; };
        m_b.clear();
        for (size_t i = 0; i < m_a.size(); ++i) {
            const glm::vec2 p = m_a[i], q = m_a[(i + 1) % m_a.size()];
            const bool pi = in(p), qi = in(q);
            if (pi)
                m_b.push_back(p);
            if (pi != qi) {
                const float t = (edge - p[axis]) / (q[axis] - p[axis]);
                m_b.push_back(p + (q - p) * t);
            }
        }
        std::swap(m_a, m_b);
    }
    for (size_t i = 1; i + 1 < m_a.size(); ++i)
        m_canvas.triangle(m_a[0], m_a[i], m_a[i + 1], color);
}

bool MapPainter::clipNear(glm::vec2& a, glm::vec2& b) const
{
    const float lim = m_view.nearAlong();
    const float ra = m_view.along(a), rb = m_view.along(b);
    if (ra >= lim && rb >= lim)
        return true;
    if (ra < lim && rb < lim)
        return false;
    const glm::vec2 cut = a + (b - a) * ((lim - ra) / (rb - ra));
    (ra < lim ? a : b) = cut;
    return true;
}

void MapPainter::convexWorld(const glm::vec2* pts, int count, Rgba color)
{
    glm::vec2 s[9];
    count = std::min(count, 8);
    const float lim = m_view.nearAlong();
    bool behind = false;
    for (int i = 0; i < count && !behind; ++i)
        behind = m_view.along(pts[i]) < lim;
    if (!behind) {
        for (int i = 0; i < count; ++i)
            s[i] = m_view.toScreen(pts[i]);
        convexScreen(s, count, color);
        return;
    }
    // Tilted, part of it behind the eye: cut it at the near line first.
    int n = 0;
    for (int i = 0; i < count; ++i) {
        const glm::vec2 p = pts[i], q = pts[(i + 1) % count];
        const float rp = m_view.along(p), rq = m_view.along(q);
        if (rp >= lim)
            s[n++] = p;
        if ((rp >= lim) != (rq >= lim))
            s[n++] = p + (q - p) * ((lim - rp) / (rq - rp));
    }
    for (int i = 0; i < n; ++i)
        s[i] = m_view.toScreen(s[i]);
    convexScreen(s, n, color);
}

void MapPainter::rectWorld(glm::vec2 mn, glm::vec2 mx, Rgba color)
{
    const glm::vec2 p[4] = {mn, {mx.x, mn.y}, mx, {mn.x, mx.y}};
    convexWorld(p, 4, color);
}

// Whether a screen box (a point or segment grown by `pad` pixels) misses the frame entirely. Off-screen
// pieces were most of the minimap's cost (12-30: 1.9 ms a frame on vvslov's PC): every expressway, the
// rail line and the rivers were drawn joint by joint across the whole island, each joint a disc of
// 8-10 sines and cosines, only for convexScreen to throw them away.
bool MapPainter::offScreen(glm::vec2 a, glm::vec2 b, float pad) const
{
    const glm::vec2 lo = m_view.clipMin - glm::vec2(pad), hi = m_view.clipMax + glm::vec2(pad);
    return std::max(a.x, b.x) < lo.x || std::max(a.y, b.y) < lo.y || std::min(a.x, b.x) > hi.x || std::min(a.y, b.y) > hi.y;
}

void MapPainter::lineScreen(glm::vec2 a, glm::vec2 b, float w, Rgba color)
{
    if (offScreen(a, b, w * 0.5f))
        return;
    glm::vec2 d = b - a;
    const float len = std::sqrt(d.x * d.x + d.y * d.y);
    if (len < 1e-3f)
        return;
    d /= len;
    const glm::vec2 n = glm::vec2(-d.y, d.x) * (w * 0.5f);
    const glm::vec2 q[4] = {a + n, b + n, b - n, a - n};
    convexScreen(q, 4, color);
}

void MapPainter::lineWorld(glm::vec2 a, glm::vec2 b, float w, Rgba color, bool roundEnds)
{
    if (!clipNear(a, b))
        return;
    const glm::vec2 sa = m_view.toScreen(a), sb = m_view.toScreen(b);
    if (m_view.perspective())
        w *= m_view.scaleAt((a + b) * 0.5f) / m_view.scale; // thinner into the distance
    lineScreen(sa, sb, w, color);
    if (roundEnds && w > 3.0f) {
        discScreen(sa, w * 0.5f, color, 10);
        discScreen(sb, w * 0.5f, color, 10);
    }
}

void MapPainter::polylineWorld(const std::vector<glm::vec2>& pts, float w, Rgba color)
{
    if (pts.size() < 2)
        return;
    if (m_view.perspective() && m_view.tilt > 1e-3f) {
        // Tilted: segment by segment, cut where it passes behind the eye.
        for (size_t i = 1; i < pts.size(); ++i)
            lineWorld(pts[i - 1], pts[i], w, color, w > 2.5f);
        return;
    }
    glm::vec2 prev = m_view.toScreen(pts[0]);
    const float w0 = w;
    for (size_t i = 1; i < pts.size(); ++i) {
        const glm::vec2 s = m_view.toScreen(pts[i]);
        if (m_view.perspective())
            w = w0 * m_view.scaleAt(pts[i]) / m_view.scale; // thinner into the distance
        if (!offScreen(prev, s, w)) {
            lineScreen(prev, s, w, color);
            if (w > 2.5f && i + 1 < pts.size())
                discScreen(s, w * 0.5f, color, 8); // a round joint
        }
        prev = s;
    }
}

void MapPainter::discScreen(glm::vec2 c, float r, Rgba color, int segments)
{
    if (offScreen(c, c, r))
        return;
    if (segments <= 0)
        segments = std::clamp(int(r * 0.9f), 10, 64);
    if (!m_view.clip || m_view.inside(c, -r)) {
        m_canvas.arc(c, 0.0f, r, 0.0f, 6.2831853f, color, segments);
        return;
    }
    // Cut: as a polygon (a disc is convex).
    glm::vec2 pts[64];
    segments = std::min(segments, 64);
    for (int i = 0; i < segments; ++i) {
        const float a = 6.2831853f * float(i) / float(segments);
        pts[i] = c + glm::vec2(std::cos(a), std::sin(a)) * r;
    }
    convexScreen(pts, segments, color);
}

void MapPainter::ringScreen(glm::vec2 c, float r, float width, Rgba color, int segments)
{
    if (segments <= 0)
        segments = std::clamp(int(r * 0.6f), 16, 160);
    const float r0 = r - width * 0.5f, r1 = r + width * 0.5f;
    for (int i = 0; i < segments; ++i) {
        const float a0 = 6.2831853f * float(i) / float(segments), a1 = 6.2831853f * float(i + 1) / float(segments);
        const glm::vec2 d0(std::cos(a0), std::sin(a0)), d1(std::cos(a1), std::sin(a1));
        const glm::vec2 q[4] = {c + d0 * r0, c + d0 * r1, c + d1 * r1, c + d1 * r0};
        convexScreen(q, 4, color);
    }
}

} // namespace sandbox::map
