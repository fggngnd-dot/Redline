#include "buildings/CollectionView.h"

#include "CarModels.h"
#include "OneOffCars.h"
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
#include <glm/gtc/quaternion.hpp>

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
        // (On the car as it rests, so the sheet sits where its body is drawn.)
        inst.rotation = glm::mat3_cast(car->current.rotation);
        inst.position = car->current.position;
        out.push_back(inst);
    }
}

// A dust sheet thrown over a modelled car (car frame: +Z forward, ground at 0):
// it rests on the body's highest points and hangs straight down from the widest
// ones, so nothing of the car shows through it. Built from the body's own
// vertices in slices along the car.
redline::MeshData fittedCoverMesh(const redline::MeshData& body)
{
    redline::MeshBuilder mb;
    if (body.vertices.empty())
        return mb.data();
    constexpr int kSlices = 28, kBands = 12;
    float z0 = 1e9f, z1 = -1e9f, top = 0.0f;
    for (const redline::Vertex& v : body.vertices) {
        z0 = std::min(z0, v.position.z);
        z1 = std::max(z1, v.position.z);
        top = std::max(top, v.position.y);
    }
    const float slack = 0.05f;   // the sheet stands this far off the paint
    const float step = (z1 - z0) / kSlices;
    // Per slice: the highest point, and the widest |x| in each height band.
    std::vector<float> high(kSlices, 0.0f), wide(size_t(kSlices) * kBands, 0.0f);
    for (const redline::Vertex& v : body.vertices) {
        const int s = std::clamp(int((v.position.z - z0) / step), 0, kSlices - 1);
        const int b = std::clamp(int(v.position.y / top * kBands), 0, kBands - 1);
        high[size_t(s)] = std::max(high[size_t(s)], v.position.y);
        float& w = wide[size_t(s) * kBands + size_t(b)];
        w = std::max(w, std::abs(v.position.x));
    }
    // A slice also covers its neighbours' outline (the sheet spans between them), and the cloth
    // hangs straight down from the widest point above any height.
    std::vector<float> h2(kSlices), w2(wide.size());
    for (int s = 0; s < kSlices; ++s) {
        h2[size_t(s)] = high[size_t(s)];
        for (int b = 0; b < kBands; ++b)
            w2[size_t(s) * kBands + size_t(b)] = wide[size_t(s) * kBands + size_t(b)];
        for (int n : {s - 1, s + 1}) {
            if (n < 0 || n >= kSlices)
                continue;
            h2[size_t(s)] = std::max(h2[size_t(s)], high[size_t(n)]);
            for (int b = 0; b < kBands; ++b)
                w2[size_t(s) * kBands + size_t(b)] = std::max(w2[size_t(s) * kBands + size_t(b)], wide[size_t(n) * kBands + size_t(b)]);
        }
        for (int b = kBands - 2; b >= 0; --b)
            w2[size_t(s) * kBands + size_t(b)] = std::max(w2[size_t(s) * kBands + size_t(b)], w2[size_t(s) * kBands + size_t(b + 1)]);
    }
    // One ring a slice edge (kSlices + 1), each: up the right side, over the top, down the left.
    const glm::vec3 cloth(0.50f, 0.48f, 0.44f);
    const int perSide = kBands + 1, ringN = perSide * 2 + 1;
    std::vector<glm::vec3> pts;
    auto ringAt = [&](int e) {
        const int a = std::clamp(e - 1, 0, kSlices - 1), c = std::clamp(e, 0, kSlices - 1);
        const float z = z0 + step * float(e) + (e == 0 ? -slack : e == kSlices ? slack : 0.0f);
        const float h = std::max(h2[size_t(a)], h2[size_t(c)]) + slack;
        std::vector<glm::vec3> r(static_cast<size_t>(ringN));
        for (int b = 0; b < perSide; ++b) {
            // Point b sits at the top of band b - 1, so it must be as wide as that band
            // (the bands below are no narrower: the cloth hangs straight down).
            const int band = std::max(b - 1, 0);
            float w = std::max(w2[size_t(a) * kBands + size_t(band)], w2[size_t(c) * kBands + size_t(band)]);
            const float y = std::min(top * float(b) / float(kBands), h - 0.02f);
            w = w > 0.0f ? w + slack : 0.0f;
            r[size_t(b)] = {w, b == 0 ? 0.02f : y, z};
            r[size_t(ringN - 1 - b)] = {-w, b == 0 ? 0.02f : y, z};
        }
        r[size_t(perSide)] = {0.0f, h, z};
        return r;
    };
    for (int e = 0; e <= kSlices; ++e) {
        auto r = ringAt(e);
        pts.insert(pts.end(), r.begin(), r.end());
    }
    // Ends: a fan to each end ring's middle, partway up.
    const size_t rings = size_t(kSlices + 1);
    const glm::vec3 front = {0.0f, h2.back() * 0.5f, pts[(rings - 1) * size_t(ringN)].z};
    const glm::vec3 back = {0.0f, h2.front() * 0.5f, pts[0].z};
    std::vector<glm::vec3> normals(pts.size() + 2, glm::vec3(0.0f));
    std::vector<uint32_t> tris;
    pts.push_back(back);
    pts.push_back(front);
    const uint32_t backI = uint32_t(pts.size() - 2), frontI = uint32_t(pts.size() - 1);
    auto tri = [&](uint32_t a, uint32_t b, uint32_t c) {
        tris.insert(tris.end(), {a, b, c});
        const glm::vec3 n = glm::cross(pts[b] - pts[a], pts[c] - pts[a]);
        normals[a] += n;
        normals[b] += n;
        normals[c] += n;
    };
    for (size_t e = 0; e + 1 < rings; ++e)
        for (int k = 0; k + 1 < ringN; ++k) {
            const uint32_t a = uint32_t(e * size_t(ringN) + size_t(k)), b = a + 1;
            const uint32_t c = a + uint32_t(ringN), d = b + uint32_t(ringN);
            // (Wound so the faces look out: along +Z, from the right side up over to the left.)
            tri(a, b, c);
            tri(b, d, c);
        }
    for (int k = 0; k + 1 < ringN; ++k) {
        tri(backI, uint32_t(k + 1), uint32_t(k));
        const uint32_t f = uint32_t((rings - 1) * size_t(ringN));
        tri(frontI, f + uint32_t(k), f + uint32_t(k + 1));
    }
    std::vector<uint32_t> ids(pts.size());
    for (size_t k = 0; k < pts.size(); ++k) {
        redline::Vertex v{};
        v.position = pts[k];
        v.normal = glm::length(normals[k]) > 1e-8f ? glm::normalize(normals[k]) : glm::vec3(0.0f, 1.0f, 0.0f);
        v.color = cloth;
        v.material = float(redline::Material::Plain);
        v.layer = -1.0f;
        ids[k] = mb.vertex(v);
    }
    for (size_t k = 0; k < tris.size(); k += 3)
        mb.addTriangle(ids[tris[k]], ids[tris[k + 1]], ids[tris[k + 2]]);
    return mb.data();
}

const redline::Mesh* CollectionView::bigCover(int model)
{
    auto it = m_bigCovers.find(model);
    if (it != m_bigCovers.end())
        return it->second.get();
    // A modelled car gets a sheet fitted to its own body; the others one from its outline numbers.
    CarModelData pack;
    redline::MeshData sheet;
    const CarDesign& source = carCatalogue()[size_t(model)];
    // (Its light pack's body: the same outline as the near one, doors shut.)
    if (!source.slug.empty())
        for (auto& [name, m] : readOneOffPack(oneOffPackPath(source.slug, false)))
            if (name == "body")
                sheet = fittedCoverMesh(m);
    if (sheet.vertices.empty() && !source.slug.empty() && loadCarPack(source.slug, pack))
        sheet = fittedCoverMesh(pack.bodyFar.vertices.empty() ? pack.body : pack.bodyFar);
    if (sheet.vertices.empty()) {
        CarDesign d = source;
        d.length *= 1.05f;
        d.width *= 1.12f;
        for (float* h : {&d.tailHeight, &d.deckHeight, &d.roofHeight, &d.cowlHeight, &d.noseHeight})
            *h *= 1.05f;
        sheet = coverMesh(d);
    }
    auto mesh = std::make_unique<redline::Mesh>(sheet);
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
