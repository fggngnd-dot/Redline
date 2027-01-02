#include "places/PlacesView.h"

#include "places/PlaceArt.h"

#include <redline/Textures.h>
#include <redline/Log.h>
#include <redline/MeshBuilder.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/glm.hpp>

namespace sandbox {

using redline::Material;
using redline::MeshBuilder;
using redline::MeshData;
using redline::Rgba;

namespace {

constexpr float kPi = 3.14159265f;

glm::mat3 yawMatrix(float yaw)
{
    const float c = std::cos(yaw), s = std::sin(yaw);
    return {glm::vec3(c, 0, -s), glm::vec3(0, 1, 0), glm::vec3(s, 0, c)};
}

// A textured rectangle facing +Z (and its back facing -Z, blank).
void artQuad(MeshBuilder& mb, const ArtRef& art, glm::vec3 c, float w, float h, const glm::vec3& color)
{
    auto add = [&](glm::vec3 p, glm::vec3 n, glm::vec2 uv, int layer, Material m) {
        redline::Vertex v;
        v.position = p;
        v.normal = n;
        v.color = color;
        v.material = float(uint32_t(m));
        v.uv = uv;
        v.layer = float(layer);
        return mb.vertex(v);
    };
    const float x0 = c.x - w * 0.5f, x1 = c.x + w * 0.5f, y0 = c.y - h * 0.5f, y1 = c.y + h * 0.5f;
    const bool tex = art.layer >= 0;
    const uint32_t a = add({x0, y0, c.z}, {0, 0, 1}, {art.uv0.x, art.uv1.y}, tex ? art.layer : -1, Material::Sign);
    const uint32_t b = add({x1, y0, c.z}, {0, 0, 1}, {art.uv1.x, art.uv1.y}, tex ? art.layer : -1, Material::Sign);
    const uint32_t d = add({x1, y1, c.z}, {0, 0, 1}, {art.uv1.x, art.uv0.y}, tex ? art.layer : -1, Material::Sign);
    const uint32_t e = add({x0, y1, c.z}, {0, 0, 1}, {art.uv0.x, art.uv0.y}, tex ? art.layer : -1, Material::Sign);
    mb.addTriangle(a, b, d);
    mb.addTriangle(a, d, e);
}

MeshData saleSign(ArtId art)
{
    MeshBuilder mb;
    const glm::vec3 post{0.9f, 0.9f, 0.88f};
    mb.box({-0.04f, 0.0f, -0.04f}, {0.04f, 1.55f, 0.04f}, post, Material::Plain, false);       // the stake
    mb.box({-0.04f, 1.47f, -0.04f}, {0.62f, 1.53f, 0.04f}, post, Material::Plain, false);      // the arm
    mb.box({0.5f, 0.92f, -0.012f}, {0.52f, 1.47f, 0.012f}, {0.2f, 0.2f, 0.2f}, Material::Metal); // hooks
    mb.box({0.06f, 0.83f, -0.015f}, {0.92f, 1.4f, 0.015f}, {0.95f, 0.95f, 0.95f}, Material::Plain, false);
    const ArtRef& a = placeArt(art);
    const float h = 0.53f, w = std::min(0.84f, h * a.aspect);
    artQuad(mb, a, {0.49f, 1.115f, 0.0165f}, w, h, glm::vec3(1.0f));
    const size_t first = mb.vertexCount();
    artQuad(mb, a, {0.49f, 1.115f, 0.0f}, w, h, glm::vec3(1.0f));
    // The back face: the same print, turned round.
    mb.transformFrom(first, yawMatrix(kPi), {0.98f, 0.0f, -0.0165f});
    return mb.data();
}

// A door in its own frame: hinge at the origin, across +X, up +Y, thickness along Z.
void doorMeshes(const DoorSpec& d, MeshData& panel, MeshData& pane)
{
    MeshBuilder mb, glass;
    const float w = d.width, h = d.height, t = d.thickness;
    const glm::vec3 steel{0.62f, 0.63f, 0.65f};
    switch (d.style) {
    case DoorSpec::Style::Swing:
        if (d.glass) {
            // A shop door: a metal frame round a full-height pane, push bar across.
            const float s = 0.075f, top = 0.11f, bottom = 0.24f;
            mb.box({0.0f, 0.0f, -t * 0.5f}, {s, h, t * 0.5f}, d.color, Material::Metal, false);
            mb.box({w - s, 0.0f, -t * 0.5f}, {w, h, t * 0.5f}, d.color, Material::Metal, false);
            mb.box({s, h - top, -t * 0.5f}, {w - s, h, t * 0.5f}, d.color, Material::Metal, false);
            mb.box({s, 0.0f, -t * 0.5f}, {w - s, bottom, t * 0.5f}, d.color, Material::Metal, false);
            for (float z : {-t * 0.5f - 0.06f, t * 0.5f + 0.03f})
                mb.box({0.12f, 1.0f, z}, {w - 0.1f, 1.04f, z + 0.03f}, steel, Material::Metal);
            const glm::vec3 tint{0.82f, 0.9f, 0.92f};
            glass.quad({s, bottom, 0.0f}, {w - s, bottom, 0.0f}, {w - s, h - top, 0.0f}, {s, h - top, 0.0f}, tint, Material::Glass);
            glass.quad({w - s, bottom, 0.0f}, {s, bottom, 0.0f}, {s, h - top, 0.0f}, {w - s, h - top, 0.0f}, tint, Material::Glass);
        } else {
            mb.texture = d.texture;
            mb.box({0.0f, 0.0f, -t * 0.5f}, {w, h, t * 0.5f}, d.color, Material::Plain, false);
            mb.texture = -1;
            // Raised panels on both faces, and a handle each side.
            const glm::vec3 trim = d.color * 0.86f;
            for (float side : {-1.0f, 1.0f}) {
                const float z0 = side > 0 ? t * 0.5f : -t * 0.5f - 0.008f, z1 = z0 + 0.008f;
                for (int r = 0; r < 2; ++r) {
                    const float y0 = r == 0 ? 0.2f : h * 0.5f + 0.05f, y1 = r == 0 ? h * 0.5f - 0.05f : h - 0.2f;
                    mb.box({0.14f, y0, z0}, {w - 0.14f, y1, z1}, trim, Material::Plain);
                }
                const float zh = side > 0 ? t * 0.5f : -t * 0.5f;
                mb.box({w - 0.12f, 0.98f, std::min(zh, zh + side * 0.06f)}, {w - 0.06f, 1.02f, std::max(zh, zh + side * 0.06f)},
                       {0.78f, 0.66f, 0.38f}, Material::Metal);
                mb.box({w - 0.12f, 0.98f, zh + side * 0.05f - 0.01f}, {w - 0.22f, 1.02f, zh + side * 0.05f + 0.01f},
                       {0.78f, 0.66f, 0.38f}, Material::Metal);
            }
        }
        break;
    case DoorSpec::Style::Overhead: {
        // Hangs from the origin: x across -w/2..w/2, y down to -h.
        mb.texture = d.texture;
        mb.box({-w * 0.5f, -h, -t * 0.5f}, {w * 0.5f, 0.0f, t * 0.5f}, d.color, Material::Plain, false);
        mb.texture = -1;
        for (int i = 1; i < 4; ++i) {
            const float y = -h * float(i) / 4.0f;
            for (float z : {t * 0.5f, -t * 0.5f - 0.006f})
                mb.box({-w * 0.5f, y - 0.012f, z}, {w * 0.5f, y + 0.012f, z + 0.006f}, d.color * 0.8f, Material::Plain);
        }
        mb.box({-0.15f, -h + 0.25f, t * 0.5f}, {0.15f, -h + 0.29f, t * 0.5f + 0.04f}, steel, Material::Metal);
        break;
    }
    case DoorSpec::Style::Vault: {
        // A round steel door, its centre half a width along from the hinge (the origin).
        const float r = w * 0.5f;
        const size_t first = mb.vertexCount();
        mb.cylinder({0.0f, -t * 0.5f, 0.0f}, r, t, d.color, Material::Metal, 48);
        mb.cylinder({0.0f, t * 0.5f, 0.0f}, r * 0.62f, 0.04f, d.color * 0.9f, Material::Metal, 40);
        // The wheel: a hub, a rim of short bars, spokes.
        mb.cylinder({0.0f, t * 0.5f + 0.04f, 0.0f}, 0.09f, 0.22f, steel, Material::Metal, 20);
        for (int k = 0; k < 24; ++k) {
            const float a = 2.0f * kPi * float(k) / 24.0f;
            const glm::vec3 c{std::cos(a) * 0.42f, t * 0.5f + 0.24f, std::sin(a) * 0.42f};
            mb.box(c - glm::vec3(0.03f), c + glm::vec3(0.03f), steel, Material::Metal);
        }
        for (int k = 0; k < 3; ++k) {
            const float a = 2.0f * kPi * float(k) / 3.0f;
            for (int j = 1; j < 7; ++j) {
                const glm::vec3 c{std::cos(a) * 0.06f * float(j), t * 0.5f + 0.24f, std::sin(a) * 0.06f * float(j)};
                mb.box(c - glm::vec3(0.022f), c + glm::vec3(0.022f), steel, Material::Metal);
            }
        }
        // Locking bolts round the edge.
        for (int k = 0; k < 12; ++k) {
            const float a = 2.0f * kPi * float(k) / 12.0f;
            const glm::vec3 c{std::cos(a) * (r - 0.02f), 0.0f, std::sin(a) * (r - 0.02f)};
            mb.box(c - glm::vec3(0.06f, t * 0.3f, 0.06f), c + glm::vec3(0.06f, t * 0.3f, 0.06f), {0.8f, 0.8f, 0.82f}, Material::Metal);
        }
        // Stood up (the cylinder's axis turned from +Y to +Z), centre at (r, 0, 0).
        const glm::mat3 upToZ{glm::vec3(1, 0, 0), glm::vec3(0, 0, 1), glm::vec3(0, -1, 0)};
        mb.transformFrom(first, upToZ, {r, 0.0f, 0.0f});
        break;
    }
    }
    panel = mb.data();
    pane = glass.data();
}

// Where a door stands at its current swing.
void doorTransform(const DoorSpec& d, float open, glm::mat3& rot, glm::vec3& pos)
{
    const glm::vec3 up{0, 1, 0};
    const float s = open * open * (3.0f - 2.0f * open);
    if (d.style == DoorSpec::Style::Overhead) {
        const float a = s * kPi * 0.5f;
        const glm::vec3 y = std::cos(a) * up - std::sin(a) * d.outward;
        const glm::vec3 x = d.along;
        rot = glm::mat3(x, y, glm::cross(x, y));
        pos = d.hinge + up * (0.08f * s);
        return;
    }
    const float a = s * (d.style == DoorSpec::Style::Vault ? kPi * 0.55f : kPi * 0.52f);
    const glm::vec3 x = std::cos(a) * d.along + std::sin(a) * d.outward;
    rot = glm::mat3(x, up, glm::cross(x, up));
    pos = d.hinge;
}

} // namespace

PlacesView::PlacesView(const PlaceSystem& places, std::vector<MeshData> furniture)
{
    for (const MeshData& m : furniture)
        m_furniture.push_back(std::make_unique<redline::Mesh>(m));
    const auto& all = places.places();
    m_glass.resize(all.size());
    m_doors.resize(all.size());
    for (size_t i = 0; i < all.size(); ++i) {
        const PlaceDesign& d = all[i].design;
        if (d.id == PlaceId::None)
            continue;
        if (!d.glass.empty())
            m_glass[i] = std::make_unique<redline::Mesh>(d.glass);
        for (const DoorSpec& spec : d.doors) {
            MeshData panel, pane;
            doorMeshes(spec, panel, pane);
            DoorMeshes dm;
            if (!panel.empty())
                dm.panel = std::make_unique<redline::Mesh>(panel);
            if (!pane.empty())
                dm.pane = std::make_unique<redline::Mesh>(pane);
            m_doors[i].push_back(std::move(dm));
        }
    }
    m_saleSign = std::make_unique<redline::Mesh>(saleSign(ArtId::ForSale));
    m_soldSign = std::make_unique<redline::Mesh>(saleSign(ArtId::Sold));
}

PlacesView::~PlacesView() = default;

void PlacesView::loadHud()
{
    // The same font, baked the same way, as the weapons HUD: the overlay's one
    // image works for both.
    m_hudReady = m_hud.loadFont(redline::assetPath("fonts/bebasneue/BebasNeue-Regular.ttf"));
}

void PlacesView::draw(const PlaceSystem& places, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out)
{
    constexpr float kGlassFlag = 32.0f;
    const auto& all = places.places();
    auto furniture = [&](const Fitting& f) {
        const size_t k = size_t(int(f.model));
        if (k < m_furniture.size())
            out.push_back({m_furniture[k].get(), yawMatrix(f.yaw), f.position});
    };
    for (size_t i = 0; i < all.size(); ++i) {
        const PlaceState& p = all[i];
        const PlaceDesign& d = p.design;
        if (d.id == PlaceId::None)
            continue;
        const glm::vec3 c{(d.site.x0 + d.site.x1) * 0.5f, viewPos.y, (d.site.z0 + d.site.z1) * 0.5f};
        const float dist = glm::length(c - viewPos);
        if (dist > 450.0f)
            continue;
        if (m_glass[i])
            out.push_back({m_glass[i].get(), glm::mat3(1.0f), glm::vec3(0.0f), glm::vec4(0, 0, 0, kGlassFlag)});
        if (dist > 160.0f)
            continue;
        for (const Fitting& f : d.fittings)
            furniture(f);
        if (p.owned)
            for (const Fitting& f : p.furniture)
                furniture(f);
        for (size_t k = 0; k < d.doors.size() && k < m_doors[i].size(); ++k) {
            glm::mat3 rot;
            glm::vec3 pos;
            doorTransform(d.doors[k], p.doors[k].open, rot, pos);
            if (m_doors[i][k].panel)
                out.push_back({m_doors[i][k].panel.get(), rot, pos});
            if (m_doors[i][k].pane)
                out.push_back({m_doors[i][k].pane.get(), rot, pos, glm::vec4(0, 0, 0, kGlassFlag)});
        }
        if (placeInfo(d.id).kind == PlaceKind::Home && glm::length(d.saleSign) > 0.0f)
            out.push_back({(p.owned ? m_soldSign : m_saleSign).get(), yawMatrix(d.saleSignYaw), d.saleSign});
    }
    if (places.decorating() && !places.decorPiece())
        furniture(places.decorGhost());
}

namespace {
// Calls `use` for every catalogue piece standing in an owned home within `reach`.
template <class F>
void eachPiece(const PlaceSystem& places, const furniture::FurnitureStream& stream, const glm::vec3& viewPos, float reach, F use)
{
    auto one = [&](const HomePiece& h) {
        furniture::Placed at;
        at.piece = stream.find(h.id);
        if (at.piece < 0 || glm::length(h.position - viewPos) > reach)
            return;
        const furniture::Piece& piece = stream.pieces()[size_t(at.piece)];
        at.variant = piece.variantIndex(h.variant);
        at.position = h.position;
        at.yaw = h.yaw;
        at.open = h.open.size() == piece.moving.size() && !h.open.empty() ? &h.open : &piece.rest;
        at.satOn = true;
        at.rock = h.rock;
        use(piece, at);
    };
    for (const PlaceState& p : places.places())
        if (p.owned)
            for (const HomePiece& h : p.pieces)
                one(h);
    if (places.decorating() && places.decorPiece())
        one(*places.decorPiece());
}
} // namespace

void PlacesView::drawPieces(const PlaceSystem& places, furniture::FurnitureStream& stream, const glm::vec3& viewPos,
                            std::vector<redline::MeshInstance>& out) const
{
    eachPiece(places, stream, viewPos, 60.0f,
              [&](const furniture::Piece&, const furniture::Placed& at) { stream.draw(at, viewPos, out); });
}

void PlacesView::lightPieces(const PlaceSystem& places, const furniture::FurnitureStream& stream, const glm::vec3& viewPos,
                             std::vector<redline::LocalLight>& out) const
{
    eachPiece(places, stream, viewPos, 25.0f,
              [&](const furniture::Piece& piece, const furniture::Placed& at) { furniture::addLamps(piece, at, out); });
}

void PlacesView::shadePieces(const PlaceSystem& places, const furniture::FurnitureStream& stream, const glm::vec3& viewPos,
                             std::vector<redline::GroundOccluder>& out) const
{
    eachPiece(places, stream, viewPos, 15.0f,
              [&](const furniture::Piece& piece, const furniture::Placed& at) { furniture::addContactShade(piece, at, out); });
}

void PlacesView::drawHud(const PlaceSystem& places, redline::Renderer& renderer, glm::ivec2 size, bool hidden)
{
    if (hidden || size.x <= 0)
        return;
    m_hud.begin(m_scratch);
    const float W = float(size.x), H = float(size.y);
    const float u = H / 1080.0f;

    // (Cash is on the main HUD, top right: hud/Hud.h.)
    // A prompt, bottom middle, with a progress bar for hold actions.
    const float baseY = H - 150.0f * u;
    if (!places.prompt().empty()) {
        const float tw = m_hud.textWidth(places.prompt(), 34.0f * u);
        m_hud.rect({W * 0.5f - tw * 0.5f - 22.0f * u, baseY - 40.0f * u}, {tw + 44.0f * u, 54.0f * u}, Rgba::black(0.55f));
        m_hud.text(places.prompt(), {W * 0.5f, baseY}, 34.0f * u, Rgba::white(), redline::TextAlign::Center);
        if (places.progress() >= 0.0f) {
            const float bw = std::max(tw, 260.0f * u);
            m_hud.rect({W * 0.5f - bw * 0.5f, baseY + 22.0f * u}, {bw, 8.0f * u}, Rgba::black(0.6f));
            m_hud.rect({W * 0.5f - bw * 0.5f, baseY + 22.0f * u}, {bw * places.progress(), 8.0f * u}, {0.95f, 0.78f, 0.25f, 1.0f});
        }
    }
    if (!places.status().empty())
        m_hud.shadowedText(places.status(), {W * 0.5f, 120.0f * u}, 34.0f * u, {1.0f, 0.55f, 0.35f, 1.0f},
                           redline::TextAlign::Center);
    // The latest message, fading after a few seconds.
    if (!places.message().empty() && places.messageAge() < 6.0f) {
        const float a = std::clamp(6.0f - places.messageAge(), 0.0f, 1.0f);
        m_hud.shadowedText(places.message(), {W * 0.5f, H - 230.0f * u}, 32.0f * u, Rgba::white(a), redline::TextAlign::Center);
    }
    // Furniture mode: what you're about to buy.
    if (places.decorating()) {
        const FurnitureInfo& f = furnitureInfo(places.decorItem());
        const float x = 40.0f * u, y = H * 0.5f - 90.0f * u;
        m_hud.rect({x - 16.0f * u, y - 46.0f * u}, {690.0f * u, 190.0f * u}, Rgba::black(0.55f));
        m_hud.text("FURNITURE", {x, y}, 28.0f * u, {0.95f, 0.78f, 0.25f, 1.0f});
        const HomePiece* mine = places.decorPiece();
        const furniture::Piece* piece = mine ? places.cataloguePiece(mine->id) : nullptr;
        m_hud.text(piece ? piece->name.c_str() : f.name, {x, y + 44.0f * u}, 38.0f * u, Rgba::white());
        char line[160];
        if (piece) {
            std::string colour = mine->variant.empty() ? "as shown" : mine->variant;
            std::replace(colour.begin(), colour.end(), '_', ' ');
            std::snprintf(line, sizeof line, "$%d  -  %s (%d of %d)", piece->price, colour.c_str(),
                          piece->variantIndex(mine->variant) + 2, int(piece->variants.size()) + 1);
        } else {
            std::snprintf(line, sizeof line, "%s  -  $%d", furnitureCategoryName(f.category), f.price);
        }
        m_hud.text(line, {x, y + 82.0f * u}, 28.0f * u, Rgba::white(0.85f));
        m_hud.text(places.decorGhostValid() ? "N / M browse   Shift + N / M colour   Z / C turn   Enter buy   Backspace sell   E done"
                                            : "Stand in a room to place it",
                   {x, y + 122.0f * u}, 22.0f * u, Rgba::white(0.75f));
    }
    renderer.overlay.insert(renderer.overlay.end(), m_scratch.begin(), m_scratch.end());
}

} // namespace sandbox
