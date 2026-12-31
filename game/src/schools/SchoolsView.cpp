#include "schools/SchoolsView.h"

#include "World.h"
#include "schools/ShutSchools.h"

#include <glm/geometric.hpp>

namespace sandbox::schools {

namespace {
constexpr float kNear = 260.0f, kFar = 1800.0f;

template <typename S, typename Build>
void drawSites(const World& world, const std::vector<S>& sites, std::vector<SchoolsView::Site>& meshes, const glm::vec3& viewPos,
               std::vector<redline::MeshInstance>& out, Build build)
{
    if (meshes.size() < sites.size())
        meshes.resize(sites.size());
    for (size_t i = 0; i < sites.size(); ++i) {
        const S& s = sites[i];
        const glm::vec3 origin = siteToWorld(world, s.centre, s.yaw, glm::vec3(0.0f));
        const float dist = glm::length(origin - viewPos);
        if (dist > kFar)
            continue;
        const bool near = dist < kNear;
        auto& m = near ? meshes[i].near : meshes[i].far;
        if (!m)
            m = std::make_unique<redline::Mesh>(build(s, !near));
        out.push_back({m.get(), siteRotation(s.yaw), origin});
    }
}
} // namespace

void SchoolsView::draw(const World& world, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out)
{
    drawSites(world, world.schoolSites(), m_schools, viewPos, out, [](const SchoolSite& s, bool far) { return buildSchool(s, far); });
    drawSites(world, world.scrapSites(), m_scrap, viewPos, out, [](const ScrapSite& s, bool far) { return buildScrapyard(s, far); });
}

} // namespace sandbox::schools
