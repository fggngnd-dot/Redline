#include "destruction/Convex.h"

#include "Random.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <numeric>

namespace sandbox::destruction {

float Face::area() const
{
    glm::vec3 sum(0.0f);
    for (size_t i = 1; i + 1 < points.size(); ++i)
        sum += glm::cross(points[i] - points[0], points[i + 1] - points[0]);
    return 0.5f * glm::length(sum);
}

glm::vec3 Face::centre() const
{
    glm::vec3 c(0.0f);
    for (const glm::vec3& p : points)
        c += p;
    return points.empty() ? c : c / float(points.size());
}

void ConvexCell::clip(const Plane& pl, float eps)
{
    if (faces.empty())
        return;
    bool anyOut = false, anyIn = false;
    for (const Face& f : faces)
        for (const glm::vec3& p : f.points) {
            const float d = glm::dot(pl.n, p) - pl.d;
            if (d > eps)
                anyOut = true;
            else
                anyIn = true;
        }
    if (!anyOut)
        return; // wholly inside: nothing to cut
    if (!anyIn) {
        faces.clear(); // wholly outside
        return;
    }

    std::vector<Face> kept;
    kept.reserve(faces.size() + 1);
    std::vector<glm::vec3> onPlane;
    for (const Face& f : faces) {
        Face out;
        out.n = f.n;
        out.tag = f.tag;
        const size_t n = f.points.size();
        for (size_t i = 0; i < n; ++i) {
            const glm::vec3& a = f.points[i];
            const glm::vec3& b = f.points[(i + 1) % n];
            const float da = glm::dot(pl.n, a) - pl.d;
            const float db = glm::dot(pl.n, b) - pl.d;
            const bool ina = da <= eps, inb = db <= eps;
            if (ina)
                out.points.push_back(a);
            if (ina != inb) {
                const float t = da / (da - db);
                const glm::vec3 x = a + (b - a) * std::clamp(t, 0.0f, 1.0f);
                out.points.push_back(x);
                onPlane.push_back(x);
            } else if (ina && std::abs(da) <= eps) {
                onPlane.push_back(a); // a corner lying on the plane
            }
        }
        if (out.points.size() >= 3 && out.area() > 1e-7f)
            kept.push_back(std::move(out));
    }

    // The cap: the points where the cut crosses the old faces, in order round the plane's normal.
    if (onPlane.size() >= 3) {
        glm::vec3 c(0.0f);
        for (const glm::vec3& p : onPlane)
            c += p;
        c /= float(onPlane.size());
        const glm::vec3 helper = std::abs(pl.n.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
        const glm::vec3 u = glm::normalize(glm::cross(helper, pl.n));
        const glm::vec3 v = glm::cross(pl.n, u);
        std::vector<std::pair<float, glm::vec3>> ring;
        for (const glm::vec3& p : onPlane) {
            const glm::vec3 r = p - c;
            ring.push_back({std::atan2(glm::dot(r, v), glm::dot(r, u)), p});
        }
        std::sort(ring.begin(), ring.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        Face cap;
        cap.n = pl.n;
        cap.tag = pl.tag;
        for (const auto& [angle, p] : ring)
            if (cap.points.empty() || glm::length(p - cap.points.back()) > 1e-4f)
                cap.points.push_back(p);
        if (cap.points.size() >= 3 && glm::length(cap.points.front() - cap.points.back()) <= 1e-4f)
            cap.points.pop_back();
        if (cap.points.size() >= 3 && cap.area() > 1e-7f)
            kept.push_back(std::move(cap));
    }
    faces = std::move(kept);
    if (faces.size() < 4)
        faces.clear();
}

float ConvexCell::volume() const
{
    if (faces.empty())
        return 0.0f;
    const glm::vec3 o = faces[0].points[0];
    float v = 0.0f;
    for (const Face& f : faces)
        for (size_t i = 1; i + 1 < f.points.size(); ++i)
            v += glm::dot(f.points[0] - o, glm::cross(f.points[i] - o, f.points[i + 1] - o));
    return std::abs(v) / 6.0f;
}

glm::vec3 ConvexCell::centroid() const
{
    if (faces.empty())
        return glm::vec3(0.0f);
    const glm::vec3 o = faces[0].points[0];
    float total = 0.0f;
    glm::vec3 c(0.0f);
    for (const Face& f : faces)
        for (size_t i = 1; i + 1 < f.points.size(); ++i) {
            const glm::vec3 a = f.points[0] - o, b = f.points[i] - o, d = f.points[i + 1] - o;
            const float v = glm::dot(a, glm::cross(b, d));
            total += v;
            c += v * (a + b + d) * 0.25f;
        }
    if (std::abs(total) < 1e-12f)
        return faces[0].centre();
    return o + c / total;
}

void ConvexCell::bounds(glm::vec3& lo, glm::vec3& hi) const
{
    lo = glm::vec3(1e30f);
    hi = glm::vec3(-1e30f);
    for (const Face& f : faces)
        for (const glm::vec3& p : f.points) {
            lo = glm::min(lo, p);
            hi = glm::max(hi, p);
        }
}

std::vector<glm::vec3> ConvexCell::corners(float merge) const
{
    std::vector<glm::vec3> out;
    for (const Face& f : faces)
        for (const glm::vec3& p : f.points) {
            bool seen = false;
            for (const glm::vec3& q : out)
                if (glm::length(p - q) <= merge) {
                    seen = true;
                    break;
                }
            if (!seen)
                out.push_back(p);
        }
    return out;
}

float ConvexCell::radiusFrom(const glm::vec3& c) const
{
    float r = 0.0f;
    for (const Face& f : faces)
        for (const glm::vec3& p : f.points)
            r = std::max(r, glm::length(p - c));
    return r;
}

ConvexCell ConvexCell::box(const glm::vec3& lo, const glm::vec3& hi)
{
    ConvexCell c;
    const glm::vec3 p[8] = {{lo.x, lo.y, lo.z}, {hi.x, lo.y, lo.z}, {hi.x, hi.y, lo.z}, {lo.x, hi.y, lo.z},
                            {lo.x, lo.y, hi.z}, {hi.x, lo.y, hi.z}, {hi.x, hi.y, hi.z}, {lo.x, hi.y, hi.z}};
    auto face = [&](int a, int b, int cc, int d, glm::vec3 n, int tag) {
        Face f;
        f.points = {p[a], p[b], p[cc], p[d]};
        f.n = n;
        f.tag = tag;
        c.faces.push_back(f);
    };
    face(0, 4, 7, 3, {-1, 0, 0}, 0);
    face(1, 2, 6, 5, {1, 0, 0}, 1);
    face(0, 1, 5, 4, {0, -1, 0}, 2);
    face(3, 7, 6, 2, {0, 1, 0}, 3);
    face(0, 3, 2, 1, {0, 0, -1}, 4);
    face(4, 5, 6, 7, {0, 0, 1}, 5);
    return c;
}

ConvexCell ConvexCell::fromPlanes(const std::vector<Plane>& planes, const glm::vec3& lo, const glm::vec3& hi)
{
    ConvexCell c = box(lo, hi);
    for (Face& f : c.faces)
        f.tag = 1000 + f.tag; // the starting box's own faces: should all be cut away
    for (const Plane& p : planes)
        c.clip(p);
    return c;
}

std::vector<glm::vec3> jitteredSeeds(const glm::vec3& lo, const glm::vec3& hi, const glm::vec3& cellSize, float jitter,
                                     uint64_t seed)
{
    const glm::vec3 size = hi - lo;
    const int nx = std::max(1, int(std::lround(size.x / std::max(cellSize.x, 1e-3f))));
    const int ny = std::max(1, int(std::lround(size.y / std::max(cellSize.y, 1e-3f))));
    const int nz = std::max(1, int(std::lround(size.z / std::max(cellSize.z, 1e-3f))));
    const glm::vec3 step = size / glm::vec3(float(nx), float(ny), float(nz));
    Random rng(seed);
    std::vector<glm::vec3> out;
    out.reserve(size_t(nx * ny * nz));
    for (int z = 0; z < nz; ++z)
        for (int y = 0; y < ny; ++y)
            for (int x = 0; x < nx; ++x) {
                glm::vec3 p = lo + step * (glm::vec3(float(x), float(y), float(z)) + 0.5f);
                p += step * glm::vec3(rng.range(-jitter, jitter), rng.range(-jitter, jitter), rng.range(-jitter, jitter));
                out.push_back(p);
            }
    return out;
}

std::vector<ConvexCell> voronoiFracture(const ConvexCell& cell, const std::vector<glm::vec3>& seeds)
{
    std::vector<ConvexCell> out(seeds.size());
    if (seeds.size() == 1) {
        out[0] = cell;
        return out;
    }
    std::vector<size_t> order(seeds.size());
    for (size_t i = 0; i < seeds.size(); ++i) {
        // Nearest seeds first: their planes cut the most, and once the shard is
        // smaller than half the distance to the next seed, no further plane can touch it.
        std::iota(order.begin(), order.end(), size_t(0));
        const glm::vec3 si = seeds[i];
        std::sort(order.begin(), order.end(), [&](size_t a, size_t b) {
            const float da = glm::dot(seeds[a] - si, seeds[a] - si), db = glm::dot(seeds[b] - si, seeds[b] - si);
            return da != db ? da < db : a < b;
        });
        ConvexCell c = cell;
        for (size_t j : order) {
            if (j == i)
                continue;
            const glm::vec3 diff = seeds[j] - si;
            const float dist = glm::length(diff);
            if (dist < 1e-6f)
                continue;
            if (dist * 0.5f > c.radiusFrom(si))
                break;
            Plane p;
            p.n = diff / dist;
            p.d = glm::dot(p.n, (si + seeds[j]) * 0.5f);
            p.tag = cutTag(int(j));
            c.clip(p);
            if (c.empty())
                break;
        }
        out[i] = std::move(c);
    }
    return out;
}

} // namespace sandbox::destruction
