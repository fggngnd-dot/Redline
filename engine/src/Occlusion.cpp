#include <redline/Occlusion.h>

#include <algorithm>
#include <cmath>

namespace redline {

namespace {
constexpr float kNearW = 0.05f; // clip just in front of the eye
}

void OcclusionBuffer::begin(const glm::mat4& viewProj, const glm::vec3& cameraPos)
{
    m_viewProj = viewProj;
    m_camera = cameraPos;
    m_triangles = 0;
    m_ready = false;
    if (m_levels.empty()) {
        int w = kWidth, h = kHeight;
        while (true) {
            m_sizes.push_back({w, h});
            m_levels.emplace_back(size_t(w) * size_t(h), 0.0f);
            if (w == 1 && h == 1)
                break;
            w = std::max(1, (w + 1) / 2);
            h = std::max(1, (h + 1) / 2);
        }
    }
    std::fill(m_levels[0].begin(), m_levels[0].end(), 0.0f);
}

glm::vec3 OcclusionBuffer::toScreen(const glm::vec4& c) const
{
    const float inv = 1.0f / c.w;
    return {(c.x * inv * 0.5f + 0.5f) * float(kWidth), (0.5f - c.y * inv * 0.5f) * float(kHeight), inv};
}

void OcclusionBuffer::addBox(const OccluderBox& box)
{
    const glm::vec3 lo = box.min, hi = box.max;
    if (lo.x >= hi.x || lo.y >= hi.y || lo.z >= hi.z)
        return;
    glm::vec4 corner[8];
    for (int i = 0; i < 8; ++i) {
        const glm::vec3 p{(i & 1) ? hi.x : lo.x, (i & 2) ? hi.y : lo.y, (i & 4) ? hi.z : lo.z};
        corner[i] = m_viewProj * glm::vec4(p, 1.0f);
    }
    // Quick reject: all corners on the outside of one clip plane.
    for (int axis = 0; axis < 3; ++axis)
        for (float sign : {-1.0f, 1.0f}) {
            bool allOut = true;
            for (int i = 0; i < 8 && allOut; ++i)
                allOut = sign * corner[i][axis] > corner[i].w;
            if (allOut)
                return;
        }
    // The faces turned towards the camera (each as 4 corners, any winding).
    struct Face {
        int axis;
        bool high;
        int c[4];
    };
    static const Face faces[6] = {
        {0, false, {0, 2, 6, 4}}, {0, true, {1, 3, 7, 5}}, {1, false, {0, 1, 5, 4}},
        {1, true, {2, 3, 7, 6}},  {2, false, {0, 1, 3, 2}}, {2, true, {4, 5, 7, 6}},
    };
    for (const Face& f : faces) {
        const float plane = f.high ? hi[f.axis] : lo[f.axis];
        const bool facing = f.high ? m_camera[f.axis] > plane : m_camera[f.axis] < plane;
        if (facing == box.farSide)
            continue;
        const glm::vec4 q[4] = {corner[f.c[0]], corner[f.c[1]], corner[f.c[2]], corner[f.c[3]]};
        drawQuad(q);
    }
}

void OcclusionBuffer::drawQuad(const glm::vec4 c[4])
{
    // Clip against the near plane (w >= kNearW): at most 5 corners.
    glm::vec4 poly[8];
    int n = 0;
    for (int i = 0; i < 4; ++i) {
        const glm::vec4& a = c[i];
        const glm::vec4& b = c[(i + 1) % 4];
        const bool ina = a.w >= kNearW, inb = b.w >= kNearW;
        if (ina)
            poly[n++] = a;
        if (ina != inb) {
            const float t = (kNearW - a.w) / (b.w - a.w);
            poly[n++] = a + (b - a) * t;
        }
    }
    if (n < 3)
        return;
    glm::vec3 s[8];
    for (int i = 0; i < n; ++i)
        s[i] = toScreen(poly[i]);
    for (int i = 1; i + 1 < n; ++i)
        drawTriangle(s[0], s[i], s[i + 1]);
}

void OcclusionBuffer::drawTriangle(glm::vec3 a, glm::vec3 b, glm::vec3 c)
{
    float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
    if (std::abs(area) < 1e-6f)
        return;
    if (area < 0.0f) {
        std::swap(b, c);
        area = -area;
    }
    const int x0 = std::max(0, int(std::floor(std::min({a.x, b.x, c.x}))));
    const int x1 = std::min(kWidth - 1, int(std::ceil(std::max({a.x, b.x, c.x}))));
    const int y0 = std::max(0, int(std::floor(std::min({a.y, b.y, c.y}))));
    const int y1 = std::min(kHeight - 1, int(std::ceil(std::max({a.y, b.y, c.y}))));
    if (x0 > x1 || y0 > y1)
        return;
    ++m_triangles;
    const float inv = 1.0f / area;
    // Edge functions, stepped per pixel.
    auto edge = [](const glm::vec3& p, const glm::vec3& q, float x, float y) {
        return (q.x - p.x) * (y - p.y) - (q.y - p.y) * (x - p.x);
    };
    const float px = float(x0) + 0.5f, py = float(y0) + 0.5f;
    float w0row = edge(b, c, px, py), w1row = edge(c, a, px, py), w2row = edge(a, b, px, py);
    const float w0dx = -(c.y - b.y), w1dx = -(a.y - c.y), w2dx = -(b.y - a.y);
    const float w0dy = c.x - b.x, w1dy = a.x - c.x, w2dy = b.x - a.x;
    std::vector<float>& depth = m_levels[0];
    for (int y = y0; y <= y1; ++y) {
        float w0 = w0row, w1 = w1row, w2 = w2row;
        float* row = depth.data() + size_t(y) * kWidth;
        for (int x = x0; x <= x1; ++x) {
            if (w0 >= 0.0f && w1 >= 0.0f && w2 >= 0.0f) {
                const float z = (w0 * a.z + w1 * b.z + w2 * c.z) * inv;
                if (z > row[x])
                    row[x] = z;
            }
            w0 += w0dx;
            w1 += w1dx;
            w2 += w2dx;
        }
        w0row += w0dy;
        w1row += w1dy;
        w2row += w2dy;
    }
}

void OcclusionBuffer::finish()
{
    for (size_t l = 1; l < m_levels.size(); ++l) {
        const glm::ivec2 src = m_sizes[l - 1], dst = m_sizes[l];
        const std::vector<float>& s = m_levels[l - 1];
        std::vector<float>& d = m_levels[l];
        for (int y = 0; y < dst.y; ++y)
            for (int x = 0; x < dst.x; ++x) {
                float v = 1e30f;
                for (int dy = 0; dy < 2; ++dy)
                    for (int dx = 0; dx < 2; ++dx) {
                        const int sx = x * 2 + dx, sy = y * 2 + dy;
                        if (sx < src.x && sy < src.y)
                            v = std::min(v, s[size_t(sy) * size_t(src.x) + size_t(sx)]);
                    }
                d[size_t(y) * size_t(dst.x) + size_t(x)] = v;
            }
    }
    m_ready = true;
}

bool OcclusionBuffer::occluded(const Bounds& bounds) const
{
    if (!m_ready)
        return false;
    float minX = 1e30f, minY = 1e30f, maxX = -1e30f, maxY = -1e30f, nearest = 0.0f;
    for (int i = 0; i < 8; ++i) {
        const glm::vec3 p{(i & 1) ? bounds.max.x : bounds.min.x, (i & 2) ? bounds.max.y : bounds.min.y,
                          (i & 4) ? bounds.max.z : bounds.min.z};
        const glm::vec4 c = m_viewProj * glm::vec4(p, 1.0f);
        if (c.w < kNearW)
            return false; // reaches past the eye: never cull
        const glm::vec3 s = toScreen(c);
        minX = std::min(minX, s.x);
        maxX = std::max(maxX, s.x);
        minY = std::min(minY, s.y);
        maxY = std::max(maxY, s.y);
        nearest = std::max(nearest, s.z);
    }
    // One pixel of margin all round (occluders only cover pixel centres).
    const int x0 = std::max(0, int(std::floor(minX)) - 1), x1 = std::min(kWidth - 1, int(std::floor(maxX)) + 1);
    const int y0 = std::max(0, int(std::floor(minY)) - 1), y1 = std::min(kHeight - 1, int(std::floor(maxY)) + 1);
    if (x0 > x1 || y0 > y1)
        return false; // off screen: the frustum test decides
    // The level where the rectangle spans at most ~4 texels a side.
    int level = 0;
    while (level + 1 < int(m_levels.size()) && std::max(x1 - x0, y1 - y0) >> level > 3)
        ++level;
    const glm::ivec2 size = m_sizes[size_t(level)];
    const std::vector<float>& d = m_levels[size_t(level)];
    const int tx0 = x0 >> level, tx1 = std::min(size.x - 1, x1 >> level);
    const int ty0 = y0 >> level, ty1 = std::min(size.y - 1, y1 >> level);
    float farthest = 1e30f;
    for (int y = ty0; y <= ty1; ++y)
        for (int x = tx0; x <= tx1; ++x)
            farthest = std::min(farthest, d[size_t(y) * size_t(size.x) + size_t(x)]);
    // Hidden if even its nearest point is behind the farthest occluder there.
    return nearest < farthest * 0.995f;
}

std::vector<uint8_t> OcclusionBuffer::debugImage() const
{
    std::vector<uint8_t> out(size_t(kWidth) * kHeight, 0);
    if (m_levels.empty())
        return out;
    for (size_t i = 0; i < out.size(); ++i) {
        const float z = m_levels[0][i];
        out[i] = z > 0.0f ? uint8_t(std::clamp(40.0f + 215.0f * std::sqrt(std::min(1.0f, z * 20.0f)), 0.0f, 255.0f)) : 0;
    }
    return out;
}

} // namespace redline
