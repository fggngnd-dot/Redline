#include "CityView.h"

#include <redline/MeshBuilder.h>

namespace deck::tokyo {

namespace {
redline::StreamerSettings streaming(const City& c)
{
    redline::StreamerSettings s;
    s.chunkSize = kChunk;
    s.minChunk = c.minCell;
    s.maxChunk = c.maxCell;
    s.lodRanges = {170.0f, 520.0f, 6000.0f};
    s.layerSplit = {4, 2, 1};
    s.lodFadeBand = 25.0f;
    s.unloadMargin = 80.0f;
    return s;
}
redline::physics::CollisionStreamerSettings solid(const City& c)
{
    redline::physics::CollisionStreamerSettings s;
    s.chunkSize = kChunk;
    s.minChunk = c.minCell;
    s.maxChunk = c.maxCell;
    s.loadRange = 180.0f;
    return s;
}
redline::MeshData sea()
{
    redline::MeshBuilder b;
    constexpr float cell = 500.0f;
    for (int x = -24; x < 24; ++x)
        for (int z = -24; z < 24; ++z)
            b.quadXZ(float(x) * cell, float(z) * cell, float(x + 1) * cell, float(z + 1) * cell, kSea, glm::vec3(1.0f), redline::Material::Water);
    return std::move(b.data());
}
} // namespace

CityView::CityView(const City& city, redline::physics::PhysicsWorld& physics)
    : m_city(city), m_streamer(streaming(city), [&city](redline::ChunkCoord c, int layer) { return chunkMesh(city, c, layer); }),
      m_solid(physics, solid(city), [&city](redline::ChunkCoord c) { return chunkCollision(city, c); }), m_sea(std::make_unique<redline::Mesh>(sea())), m_signs(city)
{
    m_signs.upload();
}

void CityView::preload(const glm::vec3& at)
{
    m_solid.preload(at, 60.0f);
    m_streamer.preload(at, 600.0f, 60.0f);
}

void CityView::update(const glm::vec3& eye, const glm::vec3& forward, const std::vector<glm::vec3>& solidAround)
{
    m_streamer.update(eye, forward);
    m_solid.update(solidAround);
}

void CityView::draw(const glm::vec3& eye, float hour, float seconds, float nightLights, std::vector<const redline::Mesh*>& meshes, std::vector<redline::MeshInstance>& instances,
                    std::vector<redline::LocalLight>& lights) const
{
    std::vector<std::pair<const redline::Mesh*, float>> fading;
    m_streamer.collectMeshes(eye, meshes, &fading);
    for (const auto& [mesh, fade] : fading) {
        redline::MeshInstance i;
        i.mesh = mesh;
        i.fade = fade;
        instances.push_back(i);
    }
    redline::MeshInstance water;
    water.mesh = m_sea.get();
    water.params.w = 16.0f;
    instances.push_back(water);
    m_signs.draw(eye, hour, seconds, nightLights, instances, lights);
    if (nightLights < 0.02f)
        return;
    const redline::ChunkCoord here = m_streamer.chunkAt(eye);
    for (int x = here.x - 2; x <= here.x + 2; ++x)
        for (int z = here.z - 2; z <= here.z + 2; ++z)
            if (const City::Cell* c = m_city.cell({x, z}))
                for (int i : c->posts) {
                    const Post& p = m_city.posts[size_t(i)];
                    const glm::vec3 b{p.at.x, kPave, p.at.y}, in{p.toRoad.x, 0, p.toRoad.y};
                    if (glm::length(b - eye) > 240.0f)
                        continue;
                    redline::LocalLight l;
                    if (p.kind == 0) {
                        l.position = b + glm::vec3(0, 4.25f, 0);
                        l.radius = 17.0f;
                        l.color = glm::vec3(1.0f, 0.80f, 0.55f) * 7.0f * nightLights;
                    } else {
                        l.position = b + in + glm::vec3(0, 4.95f, 0);
                        l.radius = 12.0f;
                        l.color = glm::vec3(1.0f, 0.70f, 0.40f) * 4.5f * nightLights;
                    }
                    lights.push_back(l);
                }
}

} // namespace deck::tokyo
