#include "redline/TextureUse.h"

#include "redline/Frustum.h"
#include "redline/Textures.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <numeric>

namespace redline {

namespace {
constexpr double kRecentSeconds = 10.0;
constexpr float kOffScreenReach = 6.0f; // metres: off-screen meshes this close still count (the camera can turn)
constexpr float kLeadSeconds = 1.5f;    // look ahead this far along the camera's speed (a load + its fade-in)

float distanceTo(const Bounds& b, const glm::vec3& p)
{
    const glm::vec3 q = glm::max(glm::max(b.min - p, p - b.max), glm::vec3(0.0f));
    return glm::length(q);
}

// BC1 + BC5 + BC1: 2 bytes a pixel, a full chain of mips 4/3 of the top one.
double setMB(uint32_t size, bool top)
{
    const double topBytes = double(size) * size * 2.0;
    return (top ? topBytes * 4.0 / 3.0 : topBytes / 3.0) / (1024.0 * 1024.0);
}
} // namespace

void TextureUseMeter::setLayers(std::vector<float> uvScale, std::vector<std::string> names, uint32_t size)
{
    m_uvScale = std::move(uvScale);
    m_names = std::move(names);
    m_size = size;
    const size_t n = m_uvScale.size();
    m_now.assign(n, 99.0f);
    m_finest.assign(n, 99.0f);
    m_topLast.assign(n, -1e9);
    m_topSeconds.assign(n, 0.0);
    m_seen.assign(n, 0);
}

void TextureUseMeter::note(const std::vector<const Mesh*>& meshes, const std::vector<MeshInstance>& instances,
                           const CameraView& camera, glm::ivec2 viewport, float mipBias, double now)
{
    if (!ready() || viewport.y <= 0)
        return;
    const double dt = m_last < 0.0 ? 0.0 : std::min(now - m_last, 0.5);
    if (dt > 0.0) {
        const float v = glm::length(camera.position - m_lastPos) / float(now - m_last);
        // (a teleport isn't speed: anything over ~250 km/h is taken as a jump)
        m_speed = v > 70.0f ? m_speed : m_speed + (v - m_speed) * std::min(1.0f, float(dt) * 4.0f);
    }
    m_lastPos = camera.position;
    const float lead = m_speed * kLeadSeconds;
    m_last = now;
    m_now_t = now;
    std::fill(m_now.begin(), m_now.end(), 99.0f);
    const Frustum frustum(camera.projection * camera.view);
    const float height = m_height > 0 ? float(m_height) : float(viewport.y);
    const float focal = height * camera.projection[1][1] * 0.5f; // pixels per metre at 1 m
    const float log2Size = std::log2(float(m_size));
    auto look = [&](const Mesh* mesh, const Bounds& whole, const MeshInstance* in) {
        if (!mesh || !whole.valid() || mesh->layerDensity().empty())
            return;
        if (distanceTo(whole, camera.position) > kOffScreenReach + lead && !frustum.intersects(whole))
            return;
        for (const LayerDensity& ld : mesh->layerDensity()) {
            if (ld.layer >= m_uvScale.size())
                continue;
            // The part of the mesh this set covers (a city block's asphalt, its brick, its shop signs).
            Bounds b;
            if (!in) {
                b.min = ld.min;
                b.max = ld.max;
            } else {
                for (int k = 0; k < 8; ++k)
                    b.include(in->rotation * glm::vec3((k & 1) ? ld.max.x : ld.min.x, (k & 2) ? ld.max.y : ld.min.y,
                                                       (k & 4) ? ld.max.z : ld.min.z) + in->position);
            }
            const float d = std::max(distanceTo(b, camera.position) - lead, 0.0f);
            if (d > kOffScreenReach && !frustum.intersects(b))
                continue;
            // texels per pixel = size * uvScale * density / (focal / d); mip = log2 of that + bias. The eye is never
            // nearer a surface than ~0.3 m (inside a box: something of it may be that close).
            const float base = log2Size + std::log2(std::max(d, 0.3f) / focal) + mipBias;
            const float mip = base + std::log2(std::max(m_uvScale[ld.layer] * ld.uvPerMetre, 1e-6f));
            if (mip < m_finest[ld.layer] - 0.5f && std::getenv("REDLINE_TEXTURE_USE_DEBUG"))
                std::printf("[texture use] %s: mip %.1f at %.2f m, %.2f uv/m x %.3f, box %.1f x %.1f x %.1f\n",
                            ld.layer < m_names.size() ? m_names[ld.layer].c_str() : "?", double(mip), double(d),
                            double(ld.uvPerMetre), double(m_uvScale[ld.layer]), double(b.max.x - b.min.x),
                            double(b.max.y - b.min.y), double(b.max.z - b.min.z));
            float& n = m_now[ld.layer];
            n = std::min(n, mip);
            m_seen[ld.layer] = 1;
        }
    };
    for (const Mesh* m : meshes)
        if (m)
            look(m, m->bounds(), nullptr);
    for (const MeshInstance& in : instances)
        if (in.mesh)
            look(in.mesh, in.worldBounds(), &in);
    for (size_t i = 0; i < m_now.size(); ++i) {
        m_finest[i] = std::min(m_finest[i], m_now[i]);
        if (m_now[i] < 1.0f) {
            m_topLast[i] = now;
            m_topSeconds[i] += dt;
        }
    }
}

TextureUseMeter::Summary TextureUseMeter::summary() const
{
    Summary s;
    s.sets = int(m_uvScale.size());
    for (size_t i = 0; i < m_uvScale.size(); ++i) {
        const bool recent = m_now_t - m_topLast[i] <= kRecentSeconds;
        s.topNow += m_now[i] < 1.0f;
        s.secondNow += m_now[i] >= 1.0f && m_now[i] < 2.0f;
        s.topRecent += recent;
        s.topEver += m_finest[i] < 1.0f;
        s.allMB += setMB(m_size, true);
        s.recentMB += setMB(m_size, recent);
    }
    return s;
}

std::string TextureUseMeter::line() const
{
    const Summary s = summary();
    char buf[256];
    std::snprintf(buf, sizeof buf,
                  "%d of %d sets want their top mip now (%d in the last 10 s, %d in the run; %d want mip 1): "
                  "%.0f MB with only those, instead of %.0f",
                  s.topNow, s.sets, s.topRecent, s.topEver, s.secondNow, s.recentMB, s.allMB);
    return buf;
}

std::string TextureUseMeter::report(int top) const
{
    std::vector<size_t> order(m_uvScale.size());
    std::iota(order.begin(), order.end(), size_t(0));
    std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return m_finest[a] < m_finest[b]; });
    std::string out;
    int shown = 0, unseen = 0;
    for (size_t i : order) {
        if (!m_seen[i]) {
            ++unseen;
            continue;
        }
        if (shown++ >= top)
            continue;
        char buf[200];
        std::snprintf(buf, sizeof buf, "  %-36s finest mip %5.1f, top mip wanted %6.1f s\n",
                      i < m_names.size() ? m_names[i].c_str() : "?", double(m_finest[i]), m_topSeconds[i]);
        out += buf;
    }
    char tail[120];
    std::snprintf(tail, sizeof tail, "  (%d sets never drawn)\n", unseen);
    return out + tail;
}

} // namespace redline
