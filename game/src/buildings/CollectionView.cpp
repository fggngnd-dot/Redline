#include "buildings/CollectionView.h"

#include "CarModels.h"
#include "Cars.h"
#include "Simulation.h"
#include "buildings/MarinaPity.h"
#include "story/StoryState.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <redline/Textures.h>
#include <redline/MeshBuilder.h>

namespace sandbox::buildings {

redline::MeshData coverMesh(const CarDesign& d)
{
    // Rings along the car (car frame: +Z forward, ground at 0): each an ellipse sitting on the
    // ground, as wide as the body and as tall as its outline there, the sheet hanging slack.
    const float half = d.length * 0.5f;
    auto zAt = [&](float fromFront) { return half - fromFront; };
    struct P { float z, h, w; };
    const float w = d.width * 0.53f;
    const std::vector<P> profile = {
        {-half - 0.02f, d.tailHeight * 0.55f, w * 0.80f},
        {-half + 0.12f, d.tailHeight * 0.95f, w * 0.96f},
        {zAt(d.backlightBase), d.deckHeight + 0.03f, w},
        {zAt(d.roofBack), d.roofHeight + 0.04f, w * 0.97f},
        {zAt((d.roofBack + d.roofFront) * 0.5f), d.roofHeight + 0.06f, w * 0.98f},
        {zAt(d.roofFront), d.roofHeight + 0.04f, w * 0.97f},
        {zAt(d.windshieldBase), d.cowlHeight + 0.03f, w},
        {half - 0.14f, d.noseHeight * 0.96f, w * 0.96f},
        {half + 0.02f, d.noseHeight * 0.55f, w * 0.80f},
    };
    std::vector<redline::LoftRing> rings;
    const glm::vec3 cloth(0.50f, 0.48f, 0.44f);
    for (size_t i = 0; i < profile.size(); ++i) {
        // (Slight sag between the high points: alternate rings a touch lower.)
        const float sag = (i % 2) ? 0.0f : 0.015f;
        redline::LoftRing r;
        r.center = {0.0f, profile[i].h * 0.5f - sag, profile[i].z};
        r.ra = profile[i].w;
        r.rb = profile[i].h * 0.5f + 0.01f;
        r.color = cloth;
        rings.push_back(r);
    }
    redline::MeshBuilder mb;
    mb.loft(rings, {1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, 24, redline::Material::Plain, true, true);
    return mb.data();
}

CollectionView::CollectionView() = default;
CollectionView::~CollectionView() = default;

void CollectionView::loadHud() { m_hudReady = m_hud.loadFont(redline::assetPath("fonts/bebasneue/BebasNeue-Regular.ttf")); }

const redline::Mesh* CollectionView::cover(int model)
{
    auto it = m_covers.find(model);
    if (it == m_covers.end())
        it = m_covers.emplace(model, std::make_unique<redline::Mesh>(coverMesh(carCatalogue()[size_t(model)]))).first;
    return it->second.get();
}

void CollectionView::draw(const World& world, const story::StoryState& story, const glm::vec3& viewPos,
                          std::vector<redline::MeshInstance>& out)
{
    if (!marinaPlacement(world))
        return; // (another town, or before it was built: no bays to cover)
    if (!inMarinaPity(world, viewPos) && glm::length(glm::vec2(viewPos.x, viewPos.z) - glm::vec2(collectionBay(world, collection()[0]).x,
                                                                                                    collectionBay(world, collection()[0]).z)) > kCoverRange)
        return;
    for (const OneOff& c : collection()) {
        if (collectionFound(story, c))
            continue;
        const int model = collectionModel(c);
        if (model < 0)
            continue;
        float yaw = 0.0f;
        const glm::vec3 at = collectionBay(world, c, &yaw);
        if (glm::length(at - viewPos) > kCoverRange)
            continue;
        redline::MeshInstance inst;
        inst.mesh = cover(model);
        inst.rotation = glm::mat3(glm::rotate(glm::mat4(1.0f), yaw, glm::vec3(0.0f, 1.0f, 0.0f)));
        inst.position = at;
        out.push_back(inst);
    }
}

void CollectionView::drawBackLots(const World& world, const CollectionSystem& system, const Simulation& sim,
                                  const story::StoryState& story, const glm::vec3& playerFeet, std::vector<redline::MeshInstance>& out)
{
    const auto& list = collection();
    for (size_t i = 0; i < list.size(); ++i) {
        const OneOff& c = list[i];
        if (!c.backLot || collectionFound(story, c) || m_uncovered[c.id])
            continue;
        const uint32_t id = system.wildCar(i);
        const int model = collectionModel(c);
        glm::vec3 at;
        float yaw = 0.0f;
        if (!id || model < 0 || !collectionBackLot(world, c, at, yaw))
            continue;
        const Car* car = nullptr;
        for (const auto& k : sim.cars().cars())
            if (k->id == id)
                car = k.get();
        if (!car)
            continue;
        const glm::vec2 moved = glm::vec2(car->current.position.x - at.x, car->current.position.z - at.z);
        const glm::vec2 near = glm::vec2(playerFeet.x - at.x, playerFeet.z - at.z);
        if (glm::length(moved) > 0.6f || glm::length(near) < kUncoverRange || sim.playerCar() == car) {
            m_uncovered[c.id] = true; // (pulled off: it stays off)
            continue;
        }
        redline::MeshInstance inst;
        inst.mesh = bigCover(model);
        inst.rotation = glm::mat3(glm::rotate(glm::mat4(1.0f), yaw, glm::vec3(0.0f, 1.0f, 0.0f)));
        inst.position = {at.x, at.y - 0.1f, at.z};
        out.push_back(inst);
    }
}

const redline::Mesh* CollectionView::bigCover(int model)
{
    auto it = m_bigCovers.find(model);
    if (it != m_bigCovers.end())
        return it->second.get();
    CarDesign d = carCatalogue()[size_t(model)];
    d.length *= 1.05f;
    d.width *= 1.12f;
    for (float* h : {&d.tailHeight, &d.deckHeight, &d.roofHeight, &d.cowlHeight, &d.noseHeight})
        *h *= 1.05f;
    auto mesh = std::make_unique<redline::Mesh>(coverMesh(d));
    const redline::Mesh* out = mesh.get();
    m_bigCovers[model] = std::move(mesh);
    return out;
}

void CollectionView::drawHud(const CollectionSystem& system, const story::StoryState& story, const glm::vec3& playerFeet,
                             redline::Renderer& renderer, glm::ivec2 size, bool hidden)
{
    const int i = system.nearBay(playerFeet);
    if (hidden || size.x <= 0 || !m_hudReady || i < 0)
        return;
    const OneOff& c = collection()[size_t(i)];
    const bool found = collectionFound(story, c);
    m_hud.begin(m_scratch);
    const float W = float(size.x), H = float(size.y), u = H / 1080.0f;
    using redline::Rgba;
    const std::string title = found ? std::string(c.name) + "  -  " + c.maker + ", " + std::to_string(c.year) : std::string("NOT YET FOUND");
    const std::string body = found ? std::string(c.story) : std::string("Somewhere in Shy Town. Find it and drive it in.");
    const float tw = std::max(m_hud.textWidth(title, 38.0f * u), m_hud.textWidth(body, 26.0f * u));
    const float y = H - 190.0f * u;
    m_hud.rect({W * 0.5f - tw * 0.5f - 26.0f * u, y - 46.0f * u}, {tw + 52.0f * u, 98.0f * u}, Rgba{0.07f, 0.055f, 0.035f, 0.82f});
    m_hud.rect({W * 0.5f - tw * 0.5f - 26.0f * u, y + 48.0f * u}, {tw + 52.0f * u, 4.0f * u}, Rgba{0.89f, 0.69f, 0.24f, 1.0f});
    m_hud.text(title, {W * 0.5f, y}, 38.0f * u, Rgba{0.89f, 0.69f, 0.24f, 1.0f}, redline::TextAlign::Center);
    m_hud.text(body, {W * 0.5f, y + 36.0f * u}, 26.0f * u, Rgba::white(0.92f), redline::TextAlign::Center);
    renderer.overlay.insert(renderer.overlay.end(), m_scratch.begin(), m_scratch.end());
}

} // namespace sandbox::buildings
