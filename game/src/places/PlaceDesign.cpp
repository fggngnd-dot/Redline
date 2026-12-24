#include "places/PlaceDesign.h"

#include "activities/ChessView.h"
#include "activities/Karts.h"
#include "activities/MiniGolf.h"
#include "activities/ParkChess.h"
#include "activities/Skate.h"

#include "GroundMeshes.h"
#include "Pedestrians.h"
#include "Random.h"
#include "Signs.h"
#include "Surfaces.h"
#include "places/PlaceArt.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include <redline/MeshBuilder.h>
#include <utility>

using redline::Material;
using redline::MeshBuilder;

namespace sandbox {

namespace {

constexpr float kPi = 3.14159265f;

// A surface finish: texture set, colour (multiplies the texture) and shading.
struct Style {
    int tex = -1;
    glm::vec3 color{1.0f};
    Material mat = Material::Interior;
};

// A hole in a wall: from a0 to a1 along it, y0 to y1 up.
struct Opening {
    float a0, a1, y0, y1;
};

// Builds a place in its own frame: u runs along the street front (as you
// face the building, left to right... or right to left: it doesn't
// matter, every place is a proper rotation), v runs from the front
// property line back into the plot, y is height above the sidewalk.
class Designer {
public:
    Designer(PlaceDesign& out, const PlaceSite& s, float baseY) : d(out), m_baseY(baseY)
    {
        switch (s.facing) {
        case 0: m_c = {s.x0, s.z0}; m_u = {1, 0}; m_v = {0, 1}; break;
        case 1: m_c = {s.x1, s.z1}; m_u = {-1, 0}; m_v = {0, -1}; break;
        case 2: m_c = {s.x0, s.z1}; m_u = {0, -1}; m_v = {1, 0}; break;
        default: m_c = {s.x1, s.z0}; m_u = {0, 1}; m_v = {-1, 0}; break;
        }
        W = s.facing <= 1 ? s.x1 - s.x0 : s.z1 - s.z0;
        D = s.facing <= 1 ? s.z1 - s.z0 : s.x1 - s.x0;
    }

    PlaceDesign& d;
    float W = 0.0f, D = 0.0f;
    mutable MeshBuilder shell, inner, far, glass;
    std::vector<redline::Bounds> glassSolids;

    glm::vec3 P(float u, float v, float y) const
    {
        const glm::vec2 p = m_c + m_u * u + m_v * v;
        return {p.x, m_baseY + y, p.y};
    }
    glm::vec3 dir(float du, float dv) const
    {
        const glm::vec2 p = m_u * du + m_v * dv;
        return {p.x, 0.0f, p.y};
    }
    // Yaw that turns a model's front (+Z) to face this frame direction.
    float yawFacing(float du, float dv) const
    {
        const glm::vec3 w = dir(du, dv);
        return std::atan2(w.x, w.z);
    }
    float baseY() const { return m_baseY; }

    // ---- Geometry ----
    void box(MeshBuilder& mb, float u0, float u1, float v0, float v1, float y0, float y1, const Style& s,
             bool bottom = false) const
    {
        const glm::vec3 a = P(u0, v0, y0), b = P(u1, v1, y1);
        mb.texture = s.tex;
        const size_t first = mb.vertexCount();
        mb.box(glm::min(a, b), glm::max(a, b), s.color, s.mat, !bottom);
        fixMetal(mb, first, s);
        mb.texture = -1;
    }
    // Metal reads its roughness from uv.x: give it a fixed one.
    static void fixMetal(MeshBuilder& mb, size_t first, const Style& s, float roughness = 0.32f)
    {
        if (s.mat != Material::Metal)
            return;
        for (size_t k = first; k < mb.vertexCount(); ++k)
            mb.data().vertices[k].uv = {roughness, 0.0f};
    }
    // A quad whose corners may come in either order: turned to face `n`.
    static void quadFacing(MeshBuilder& mb, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 e, const glm::vec3& n,
                           const Style& s)
    {
        if (glm::dot(glm::cross(b - a, c - a), n) < 0.0f)
            std::swap(b, e);
        mb.texture = s.tex;
        const size_t first = mb.vertexCount();
        mb.quad(a, b, c, e, s.color, s.mat);
        fixMetal(mb, first, s);
        mb.texture = -1;
    }
    void floor(MeshBuilder& mb, float u0, float u1, float v0, float v1, float y, const Style& s) const
    {
        quadFacing(mb, P(u0, v0, y), P(u1, v0, y), P(u1, v1, y), P(u0, v1, y), {0, 1, 0}, s);
    }
    void ceiling(MeshBuilder& mb, float u0, float u1, float v0, float v1, float y, const Style& s) const
    {
        quadFacing(mb, P(u0, v0, y), P(u1, v0, y), P(u1, v1, y), P(u0, v1, y), {0, -1, 0}, s);
    }
    // A vertical rectangle at constant v (facing +v or -v) or constant u.
    void faceV(MeshBuilder& mb, float v, float u0, float u1, float y0, float y1, float facing, const Style& s) const
    {
        quadFacing(mb, P(u0, v, y0), P(u1, v, y0), P(u1, v, y1), P(u0, v, y1), dir(0, facing), s);
    }
    void faceU(MeshBuilder& mb, float u, float v0, float v1, float y0, float y1, float facing, const Style& s) const
    {
        quadFacing(mb, P(u, v0, y0), P(u, v1, y0), P(u, v1, y1), P(u, v0, y1), dir(facing, 0), s);
    }

    // A wall with holes. alongU: runs along u at v in [f0, f1]; else along v at u in [f0, f1].
    // `neg` finishes the face toward -v (or -u), `pos` the face toward +v (or +u); the
    // reveals round each hole take the `neg` finish.
    void wall(MeshBuilder& mb, bool alongU, float f0, float f1, float a0, float a1, float y0, float y1,
              std::vector<Opening> ops, const Style& neg, const Style& pos, bool ends = true) const
    {
        std::sort(ops.begin(), ops.end(), [](const Opening& x, const Opening& y) { return x.a0 < y.a0; });
        auto at = [&](float a, float f, float y) { return alongU ? P(a, f, y) : P(f, a, y); };
        const glm::vec3 nNeg = alongU ? dir(0, -1) : dir(-1, 0);
        const glm::vec3 nA = alongU ? dir(1, 0) : dir(0, 1);
        auto rect = [&](float ra0, float ra1, float ry0, float ry1) {
            if (ra1 - ra0 < 1e-3f || ry1 - ry0 < 1e-3f)
                return;
            quadFacing(mb, at(ra0, f0, ry0), at(ra1, f0, ry0), at(ra1, f0, ry1), at(ra0, f0, ry1), nNeg, neg);
            quadFacing(mb, at(ra0, f1, ry0), at(ra1, f1, ry0), at(ra1, f1, ry1), at(ra0, f1, ry1), -nNeg, pos);
        };
        // Solid wall between the holes: cut into strips at every hole's edge,
        // each strip filled round the holes stacked in it (windows above a door...).
        std::vector<float> cuts{a0, a1};
        for (const Opening& o : ops) {
            cuts.push_back(std::clamp(o.a0, a0, a1));
            cuts.push_back(std::clamp(o.a1, a0, a1));
        }
        std::sort(cuts.begin(), cuts.end());
        for (size_t c = 0; c + 1 < cuts.size(); ++c) {
            const float c0 = cuts[c], c1 = cuts[c + 1];
            if (c1 - c0 < 1e-3f)
                continue;
            const float mid = (c0 + c1) * 0.5f;
            std::vector<std::pair<float, float>> holes;
            for (const Opening& o : ops)
                if (o.a0 <= mid && mid <= o.a1)
                    holes.push_back({o.y0, o.y1});
            std::sort(holes.begin(), holes.end());
            float y = y0;
            for (const auto& h : holes) {
                rect(c0, c1, y, h.first);
                y = std::max(y, h.second);
            }
            rect(c0, c1, y, y1);
        }
        for (const Opening& o : ops) {
            // Reveals: the thickness of the wall round the hole.
            quadFacing(mb, at(o.a0, f0, o.y0), at(o.a0, f1, o.y0), at(o.a0, f1, o.y1), at(o.a0, f0, o.y1), nA, neg);
            quadFacing(mb, at(o.a1, f0, o.y0), at(o.a1, f1, o.y0), at(o.a1, f1, o.y1), at(o.a1, f0, o.y1), -nA, neg);
            if (o.y0 > y0 + 1e-3f)
                quadFacing(mb, at(o.a0, f0, o.y0), at(o.a1, f0, o.y0), at(o.a1, f1, o.y0), at(o.a0, f1, o.y0), {0, 1, 0}, neg);
            if (o.y1 < y1 - 1e-3f)
                quadFacing(mb, at(o.a0, f0, o.y1), at(o.a1, f0, o.y1), at(o.a1, f1, o.y1), at(o.a0, f1, o.y1), {0, -1, 0}, neg);
        }
        quadFacing(mb, at(a0, f0, y1), at(a1, f0, y1), at(a1, f1, y1), at(a0, f1, y1), {0, 1, 0}, neg);
        if (ends) {
            quadFacing(mb, at(a0, f0, y0), at(a0, f1, y0), at(a0, f1, y1), at(a0, f0, y1), -nA, neg);
            quadFacing(mb, at(a1, f0, y0), at(a1, f1, y0), at(a1, f1, y1), at(a1, f0, y1), nA, neg);
        }
    }

    // A see-through pane (drawn in the glass pass), with a solid box for physics.
    void pane(bool alongU, float f, float a0, float a1, float y0, float y1, glm::vec3 tint = {0.82f, 0.9f, 0.92f})
    {
        auto at = [&](float a, float y) { return alongU ? P(a, f, y) : P(f, a, y); };
        const glm::vec3 n = alongU ? dir(0, 1) : dir(1, 0);
        const Style s{-1, tint, Material::Glass};
        quadFacing(glass, at(a0, y0), at(a1, y0), at(a1, y1), at(a0, y1), n, s);
        quadFacing(glass, at(a0, y0), at(a1, y0), at(a1, y1), at(a0, y1), -n, s);
        redline::Bounds b;
        const glm::vec3 t = n * 0.03f;
        b.include(at(a0, y0) - t);
        b.include(at(a1, y1) + t);
        glassSolids.push_back(b);
    }
    // A window frame round a hole (thin boxes in the pane's plane) and mullions.
    void frame(MeshBuilder& mb, bool alongU, float f, float a0, float a1, float y0, float y1, const Style& s,
               int mullions = 0, float bar = 0.06f, float depth = 0.07f) const
    {
        auto bx = [&](float ra0, float ra1, float ry0, float ry1) {
            if (alongU)
                box(mb, ra0, ra1, f - depth * 0.5f, f + depth * 0.5f, ry0, ry1, s, true);
            else
                box(mb, f - depth * 0.5f, f + depth * 0.5f, ra0, ra1, ry0, ry1, s, true);
        };
        bx(a0, a1, y0, y0 + bar);
        bx(a0, a1, y1 - bar, y1);
        bx(a0, a0 + bar, y0, y1);
        bx(a1 - bar, a1, y0, y1);
        for (int m = 1; m <= mullions; ++m) {
            const float a = a0 + (a1 - a0) * float(m) / float(mullions + 1);
            bx(a - bar * 0.5f, a + bar * 0.5f, y0, y1);
        }
    }
    // A glazed window in an opening: frame, pane, stone sill outside.
    void window(bool alongU, float fOut, float fIn, float a0, float a1, float y0, float y1, const Style& frameStyle,
                const Style& sill, int mullions = 0, bool transom = false)
    {
        const float mid = fOut + (fIn - fOut) * 0.45f;
        frame(shell, alongU, mid, a0, a1, y0, y1, frameStyle, mullions);
        if (transom) {
            const float ty = y1 - (y1 - y0) * 0.22f;
            if (alongU)
                box(shell, a0, a1, mid - 0.035f, mid + 0.035f, ty - 0.03f, ty + 0.03f, frameStyle, true);
            else
                box(shell, mid - 0.035f, mid + 0.035f, a0, a1, ty - 0.03f, ty + 0.03f, frameStyle, true);
        }
        pane(alongU, mid, a0, a1, y0, y1);
        const float out = fOut < fIn ? -0.08f : 0.08f;
        if (alongU)
            box(shell, a0 - 0.08f, a1 + 0.08f, std::min(fOut + out, mid), std::max(fOut + out, mid), y0 - 0.08f, y0, sill, true);
        else
            box(shell, std::min(fOut + out, mid), std::max(fOut + out, mid), a0 - 0.08f, a1 + 0.08f, y0 - 0.08f, y0, sill, true);
    }
    // A window on a floor nobody goes into: glass with a room painted behind it
    // (the shader's "interior mapping"), set into the wall at f.
    void fakeWindow(bool alongU, float f, float outward, float a0, float a1, float y0, float y1, uint64_t seed,
                    const Style& frameStyle)
    {
        auto at = [&](float a, float y) { return alongU ? P(a, f, y) : P(f, a, y); };
        const glm::vec3 n = alongU ? dir(0, outward) : dir(outward, 0);
        // Corners bottom-left, bottom-right, top-right, top-left as seen from outside.
        glm::vec3 bl = at(a0, y0), br = at(a1, y0), tr = at(a1, y1), tl = at(a0, y1);
        if (glm::dot(glm::cross(br - bl, tr - bl), n) < 0.0f) {
            std::swap(bl, br);
            std::swap(tl, tr);
        }
        Random rng(seed);
        const glm::vec3 roomInfo{rng.unit(), (a1 - a0) / 4.0f, (y1 - y0) / 4.0f};
        const size_t first = shell.vertexCount();
        shell.texture = -1;
        shell.quad(bl, br, tr, tl, roomInfo, Material::Window);
        const glm::vec2 uvs[4] = {{0, 1}, {1, 1}, {1, 0}, {0, 0}};
        for (size_t k = 0; k < 4; ++k)
            shell.data().vertices[first + k].uv = uvs[k];
        frame(shell, alongU, f + outward * 0.02f, a0, a1, y0, y1, frameStyle, 1, 0.05f, 0.04f);
    }

    // A printed picture (menu, poster, label...) at (u, v, y) centre, facing frame direction (du, dv).
    void art(MeshBuilder& mb, ArtId id, float u, float v, float y, float height, float du, float dv,
             Material m = Material::Interior, float maxWidth = 1e9f) const
    {
        const ArtRef& a = placeArt(id);
        float h = height, w = height * a.aspect;
        if (w > maxWidth) {
            w = maxWidth;
            h = w / a.aspect;
        }
        const glm::vec3 n = dir(du, dv);
        const glm::vec3 right = glm::normalize(glm::cross(glm::vec3(0, 1, 0), n));
        const glm::vec3 c = P(u, v, y) + n * 0.012f;
        const glm::vec3 r = right * (w * 0.5f), up{0, h * 0.5f, 0};
        const glm::vec3 bl = c - r - up, br = c + r - up, tr = c + r + up, tl = c - r + up;
        mb.texture = a.layer;
        const size_t first = mb.vertexCount();
        mb.quad(bl, br, tr, tl, glm::vec3(1.0f), a.layer >= 0 ? m : Material::Plain);
        auto& vs = mb.data().vertices;
        vs[first + 0].uv = {a.uv0.x, a.uv1.y};
        vs[first + 1].uv = {a.uv1.x, a.uv1.y};
        vs[first + 2].uv = {a.uv1.x, a.uv0.y};
        vs[first + 3].uv = {a.uv0.x, a.uv0.y};
        if (glm::dot(vs[first].normal, n) < 0.0f) {
            for (size_t k = 0; k < 4; ++k)
                vs[first + k].normal = -vs[first + k].normal;
            auto& idx = mb.data().indices;
            const size_t i = idx.size() - 6;
            std::swap(idx[i + 1], idx[i + 2]);
            std::swap(idx[i + 4], idx[i + 5]);
        }
        mb.texture = -1;
    }
    // A packaged product on a shelf: a box in its brand colour, its label on the front.
    void product(float u, float v, float y, float w, float dep, float h, float du, float dv, int label) const
    {
        const ArtId id = productLabel(label);
        static const glm::vec3 colors[] = {{0.95f, 0.8f, 0.1f}, {0.85f, 0.1f, 0.15f}, {0.95f, 0.5f, 0.1f}, {0.8f, 0.1f, 0.15f},
                                           {0.3f, 0.18f, 0.1f}, {0.35f, 0.22f, 0.15f}, {0.8f, 0.1f, 0.15f}, {0.95f, 0.95f, 0.95f},
                                           {0.8f, 0.05f, 0.1f}, {0.0f, 0.3f, 0.6f}, {0.1f, 0.5f, 0.2f}, {0.45f, 0.1f, 0.15f},
                                           {0.12f, 0.2f, 0.4f}, {0.4f, 0.7f, 0.9f}, {0.95f, 0.45f, 0.1f}, {0.08f, 0.08f, 0.08f},
                                           {0.1f, 0.4f, 0.75f}, {0.95f, 0.45f, 0.1f}, {0.05f, 0.45f, 0.25f}, {0.95f, 0.93f, 0.88f}};
        const glm::vec3 c = colors[size_t(int(id) - int(ArtId::LabelLazys))];
        const bool facesV = std::abs(dv) > 0.5f;
        if (facesV)
            box(inner, u - w * 0.5f, u + w * 0.5f, v - dep * 0.5f, v + dep * 0.5f, y, y + h, {-1, c, Material::Interior});
        else
            box(inner, u - dep * 0.5f, u + dep * 0.5f, v - w * 0.5f, v + w * 0.5f, y, y + h, {-1, c, Material::Interior});
        const float fu = u + du * (dep * 0.5f + 0.001f), fv = v + dv * (dep * 0.5f + 0.001f);
        art(inner, id, fu, fv, y + h * 0.5f, h * 0.92f, du, dv, Material::Interior, w * 0.96f);
    }
    // A row of products filling a shelf from a0 to a1 (along u when the shelf faces ±v).
    void shelfRow(float a0, float a1, float f, float y, float depth, float du, float dv, Random& rng) const
    {
        const bool facesV = std::abs(dv) > 0.5f;
        float a = a0 + 0.03f;
        while (a < a1 - 0.12f) {
            const int label = rng.range(0, kProductLabelCount - 1);
            const float w = std::min(rng.range(0.11f, 0.24f), a1 - a - 0.02f);
            const float h = rng.range(0.16f, 0.32f);
            const int facings = rng.range(1, 3);
            for (int k = 0; k < facings && a + w < a1; ++k) {
                if (facesV)
                    product(a + w * 0.5f, f, y, w, depth, h, du, dv, label);
                else
                    product(f, a + w * 0.5f, y, w, depth, h, du, dv, label);
                a += w + 0.012f;
            }
            a += 0.02f;
        }
    }

    void fit(FurnitureId m, float u, float v, float y, float du, float dv, std::vector<Fitting>* list = nullptr) const
    {
        (list ? *list : d.fittings).push_back({m, P(u, v, y), yawFacing(du, dv)});
    }
    // A hanging lamp whose top is at the ceiling height `ceil`.
    void hang(FurnitureId m, float u, float v, float ceil, float drop = -1.0f) const
    {
        const float h = drop > 0.0f ? drop : furnitureSize(m).y;
        d.fittings.push_back({m, P(u, v, ceil - h), 0.0f});
    }
    void light(float u, float v, float y, float w, float l) const
    {
        box(inner, u - w * 0.5f, u + w * 0.5f, v - l * 0.5f, v + l * 0.5f, y - 0.03f, y, {-1, {1.0f, 0.97f, 0.9f}, Material::Emissive});
    }
    void room(float u0, float u1, float v0, float v1, float y0, float y1) const
    {
        redline::Bounds b;
        b.include(P(u0, v0, y0 - 0.3f));
        b.include(P(u1, v1, y1));
        d.rooms.push_back(b);
    }
    void floorArea(float u0, float u1, float v0, float v1, float y0, float y1) const
    {
        const glm::vec3 a = P(u0, v0, y0), b = P(u1, v1, y1);
        d.floors.push_back({glm::min(a, b), glm::max(a, b)});
    }
    void spot(SpotKind k, float u, float v, float y, float radius, int index = 0, float du = 0.0f, float dv = 1.0f) const
    {
        d.spots.push_back({k, P(u, v, y), radius, yawFacing(du, dv), index});
    }
    void staff(float u, float v, float y, float du, float dv, int look, int guards = -1) const
    {
        d.staff.push_back({P(u, v, y), yawFacing(du, dv), look, guards});
    }
    // A swinging door in a wall: hinge at (u, v) on the floor, closed across `alongU` or along v.
    DoorSpec& door(bool alongU, float a, float f, float y, float width, float height, float outward, DoorSpec::Lock lock,
                   const Style& s, bool glassDoor = false, bool hingeAtHighEnd = false) const
    {
        DoorSpec ds;
        ds.style = DoorSpec::Style::Swing;
        ds.lock = lock;
        const float h0 = hingeAtHighEnd ? a + width : a;
        ds.hinge = alongU ? P(h0, f, y) : P(f, h0, y);
        ds.along = (alongU ? dir(1, 0) : dir(0, 1)) * (hingeAtHighEnd ? -1.0f : 1.0f);
        ds.outward = alongU ? dir(0, outward) : dir(outward, 0);
        ds.width = width;
        ds.height = height;
        ds.color = s.color;
        ds.texture = s.tex;
        ds.glass = glassDoor;
        ds.autoOpen = true;
        d.doors.push_back(ds);
        return d.doors.back();
    }

private:
    glm::vec2 m_c{0.0f}, m_u{1, 0}, m_v{0, 1};
    float m_baseY = 0.0f;
};

// ---- Shared finishes ----
struct Finishes {
    Style brick, brickYellow, limestone, plasterOut, plaster, cream, white, wood, darkWood, parquet, plank, tile, bigTile,
        marble, granite, kitchenWood, concrete, garageFloor, linoleum, roof, grass, steel, chrome, blackMetal, sidewalk,
        fabric, beige;
};
Finishes finishes()
{
    const Surfaces& s = surfaces();
    Finishes f;
    f.brick = {s.brickRed, {1.0f, 1.0f, 1.0f}, Material::Plain};
    f.brickYellow = {s.brickYellow, {1.0f, 1.0f, 1.0f}, Material::Plain};
    f.limestone = {s.limestone, {1.08f, 1.06f, 1.0f}, Material::Plain};
    f.plasterOut = {s.plaster, {0.95f, 0.93f, 0.88f}, Material::Plain};
    f.plaster = {s.plaster, {1.3f, 1.27f, 1.2f}, Material::Interior};
    f.cream = {s.plaster, {1.35f, 1.25f, 1.02f}, Material::Interior};
    f.white = {-1, {0.88f, 0.87f, 0.84f}, Material::Interior};
    f.wood = {s.wood, {1.2f, 1.1f, 1.0f}, Material::Interior};
    f.darkWood = {s.wood, {0.8f, 0.72f, 0.66f}, Material::Interior};
    f.parquet = {s.wood, {1.25f, 1.12f, 0.98f}, Material::Interior};
    f.plank = {s.wood, {1.3f, 1.2f, 1.05f}, Material::Interior};
    f.tile = {s.floorTiles, {1.0f, 1.0f, 1.0f}, Material::Interior};
    f.bigTile = {s.floorTiles, {1.15f, 1.15f, 1.15f}, Material::Interior};
    f.marble = {s.marble, {1.1f, 1.08f, 1.05f}, Material::Interior};
    f.granite = {s.marble, {0.45f, 0.45f, 0.47f}, Material::Interior};
    f.kitchenWood = {s.wood, {1.4f, 1.3f, 1.15f}, Material::Interior};
    f.concrete = {s.concrete, {1.0f, 1.0f, 1.0f}, Material::Plain};
    f.garageFloor = {s.concrete, {0.85f, 0.85f, 0.85f}, Material::Interior};
    f.linoleum = {s.floorTiles, {1.25f, 1.25f, 1.22f}, Material::Interior};
    f.roof = {s.roofGravel, {1.0f, 1.0f, 1.0f}, Material::Plain};
    f.grass = {s.grass, {kLawnTint[0], kLawnTint[1], kLawnTint[2]}, Material::Foliage};
    f.steel = {-1, {0.72f, 0.73f, 0.75f}, Material::Metal};
    f.chrome = {-1, {0.9f, 0.9f, 0.92f}, Material::Metal};
    f.blackMetal = {-1, {0.06f, 0.06f, 0.065f}, Material::Plain};
    f.sidewalk = {s.sidewalk, {1.0f, 1.0f, 1.0f}, Material::Concrete};
    f.fabric = {s.cotton, {0.6f, 0.55f, 0.5f}, Material::Interior};
    f.beige = {s.plaster, {1.25f, 1.12f, 0.95f}, Material::Interior};
    return f;
}

// The extra photo-scanned finishes added for the places (looked up by name;
// a plain stand-in if they weren't downloaded).
struct ExtraSurfaces {
    int parquet = -1, plank = -1, kitchenWood = -1, granite = -1, marble = -1, bathTile = -1, beigeWall = -1,
        panelWood = -1, garageFloor = -1, wool = -1;
};
ExtraSurfaces g_extra;

Finishes placeFinishes()
{
    Finishes f = finishes();
    const ExtraSurfaces& e = g_extra;
    if (e.parquet >= 0) f.parquet = {e.parquet, {1.0f, 1.0f, 1.0f}, Material::Interior};
    if (e.plank >= 0) f.plank = {e.plank, {1.0f, 1.0f, 1.0f}, Material::Interior};
    if (e.kitchenWood >= 0) f.kitchenWood = {e.kitchenWood, {1.0f, 1.0f, 1.0f}, Material::Interior};
    if (e.granite >= 0) f.granite = {e.granite, {1.0f, 1.0f, 1.0f}, Material::Interior};
    if (e.marble >= 0) f.marble = {e.marble, {1.0f, 1.0f, 1.0f}, Material::Interior};
    if (e.bathTile >= 0) f.bigTile = {e.bathTile, {1.05f, 1.05f, 1.05f}, Material::Interior};
    if (e.beigeWall >= 0) f.beige = {e.beigeWall, {1.0f, 1.0f, 1.0f}, Material::Interior};
    if (e.panelWood >= 0) f.darkWood = {e.panelWood, {1.0f, 1.0f, 1.0f}, Material::Interior};
    if (e.garageFloor >= 0) f.garageFloor = {e.garageFloor, {1.0f, 1.0f, 1.0f}, Material::Interior};
    if (e.wool >= 0) f.fabric = {e.wool, {1.0f, 1.0f, 1.0f}, Material::Interior};
    return f;
}

Style tinted(Style s, glm::vec3 c)
{
    s.color = c;
    return s;
}
Style as(Style s, Material m)
{
    s.mat = m;
    return s;
}

// A flat roof: gravel, a parapet with a stone coping, an air-con unit.
void flatRoof(Designer& g, float u0, float u1, float v0, float v1, float y, float parapet, const Style& wallOut,
              const Finishes& f, bool aircon = true)
{
    g.box(g.shell, u0, u1, v0, v1, y - 0.3f, y, f.roof);
    const float t = 0.3f;
    g.box(g.shell, u0, u1, v0, v0 + t, y, y + parapet, wallOut);
    g.box(g.shell, u0, u1, v1 - t, v1, y, y + parapet, wallOut);
    g.box(g.shell, u0, u0 + t, v0, v1, y, y + parapet, wallOut);
    g.box(g.shell, u1 - t, u1, v0, v1, y, y + parapet, wallOut);
    const Style coping = tinted(f.limestone, {0.95f, 0.93f, 0.88f});
    g.box(g.shell, u0 - 0.05f, u1 + 0.05f, v0 - 0.05f, v0 + t + 0.05f, y + parapet, y + parapet + 0.08f, coping);
    if (aircon) {
        const float cu = (u0 + u1) * 0.5f, cv = (v0 + v1) * 0.6f;
        g.box(g.shell, cu - 0.9f, cu + 0.9f, cv - 0.6f, cv + 0.6f, y, y + 1.1f, {-1, {0.62f, 0.63f, 0.62f}, Material::Plain});
        g.box(g.shell, cu - 0.6f, cu + 0.6f, cv - 0.35f, cv + 0.35f, y + 1.1f, y + 1.16f, {-1, {0.2f, 0.2f, 0.21f}, Material::Plain});
    }
}

// Upper floors nobody goes into: walls with "interior mapped" windows.
void upperFloors(Designer& g, float u0, float u1, float v0, float v1, float y0, int floors, float storey,
                 const Style& wall, const Style& frameStyle, const Finishes& f, uint64_t seed, float bay = 2.6f)
{
    const float y1 = y0 + float(floors) * storey;
    // The slab between the ground floor and the first upper floor.
    for (int side = 0; side < 4; ++side) {
        const bool alongU = side < 2;
        const float fOut = side == 0 ? v0 : side == 1 ? v1 : side == 2 ? u0 : u1;
        const float outward = (side == 0 || side == 2) ? -1.0f : 1.0f;
        const float a0 = alongU ? u0 : v0, a1 = alongU ? u1 : v1;
        const float len = a1 - a0;
        const int n = std::max(1, int(len / bay));
        const float step = len / float(n);
        std::vector<Opening> ops;
        for (int fl = 0; fl < floors; ++fl)
            for (int k = 0; k < n; ++k) {
                const float c = a0 + step * (float(k) + 0.5f);
                ops.push_back({c - 0.6f, c + 0.6f, y0 + float(fl) * storey + 0.85f, y0 + float(fl) * storey + 2.45f});
            }
        // Wall slab 0.3 thick, outer face at fOut.
        const float fIn = fOut - outward * 0.3f;
        // Openings stack vertically: build the wall in horizontal bands instead.
        for (int fl = 0; fl < floors; ++fl) {
            const float yb = y0 + float(fl) * storey;
            std::vector<Opening> band;
            for (int k = 0; k < n; ++k) {
                const float c = a0 + step * (float(k) + 0.5f);
                band.push_back({c - 0.6f, c + 0.6f, yb + 0.85f, yb + 2.45f});
            }
            g.wall(g.shell, alongU, std::min(fOut, fIn), std::max(fOut, fIn), a0, a1, yb, yb + storey, band,
                   outward < 0 ? wall : f.plaster, outward < 0 ? f.plaster : wall, false);
            for (int k = 0; k < n; ++k) {
                const float c = a0 + step * (float(k) + 0.5f);
                g.fakeWindow(alongU, fOut - outward * 0.12f, outward, c - 0.6f, c + 0.6f, yb + 0.85f, yb + 2.45f,
                             hashOf(seed, side, fl, k), frameStyle);
                // Stone sill and lintel.
                const Style stone = tinted(f.limestone, {1.0f, 0.98f, 0.92f});
                if (alongU) {
                    g.box(g.shell, c - 0.7f, c + 0.7f, std::min(fOut, fOut + outward * 0.07f), std::max(fOut, fOut + outward * 0.07f),
                          yb + 0.77f, yb + 0.85f, stone);
                    g.box(g.shell, c - 0.7f, c + 0.7f, std::min(fOut, fOut + outward * 0.04f), std::max(fOut, fOut + outward * 0.04f),
                          yb + 2.45f, yb + 2.65f, stone);
                } else {
                    g.box(g.shell, std::min(fOut, fOut + outward * 0.07f), std::max(fOut, fOut + outward * 0.07f), c - 0.7f, c + 0.7f,
                          yb + 0.77f, yb + 0.85f, stone);
                    g.box(g.shell, std::min(fOut, fOut + outward * 0.04f), std::max(fOut, fOut + outward * 0.04f), c - 0.7f, c + 0.7f,
                          yb + 2.45f, yb + 2.65f, stone);
                }
            }
        }
        (void)ops;
    }
    // Floors and a dark inside behind the windows, so the walls aren't seen through.
    g.box(g.shell, u0 + 0.3f, u1 - 0.3f, v0 + 0.3f, v1 - 0.3f, y0 - 0.02f, y0 + 0.02f, f.plaster);
    flatRoof(g, u0, u1, v0, v1, y1, 0.9f, wall, f);
}

// ---- Portly's Italian Beef ---------------------------------------------------
void designPortlys(Designer& g, const Finishes& f, uint64_t seed)
{
    const float W = g.W, D = std::min(g.D, 24.0f);
    const float H = 3.7f;                 // ceiling
    const float t = 0.3f;                 // wall thickness
    const float doorU = W - 3.2f, doorW = 1.0f;
    const float counterV = std::min(7.2f, D * 0.42f);
    const float kitchenEnd = std::min(D - 3.6f, counterV + 6.2f);
    Random rng(seed);

    // --- Outside: brick, a big display window, the sign over it, an awning.
    const Style brick = f.brick;
    g.wall(g.shell, true, 0.0f, t, 0.0f, W, 0.0f, H + 0.3f,
           {{0.6f, doorU - 0.5f, 0.75f, 3.05f}, {doorU, doorU + doorW, 0.0f, 2.35f}, {doorU + doorW + 0.5f, W - 0.6f, 0.75f, 3.05f}},
           brick, f.cream);
    g.window(true, 0.0f, t, 0.6f, doorU - 0.5f, 0.75f, 3.05f, f.blackMetal, f.limestone, 3, true);
    g.window(true, 0.0f, t, doorU + doorW + 0.5f, W - 0.6f, 0.75f, 3.05f, f.blackMetal, f.limestone, 0, true);
    g.wall(g.shell, false, 0.0f, t, t, D, 0.0f, H + 0.3f, {{counterV + 2.5f, counterV + 4.0f, 1.2f, 2.4f}}, brick, f.cream);
    g.window(false, 0.0f, t, counterV + 2.5f, counterV + 4.0f, 1.2f, 2.4f, f.blackMetal, f.limestone, 1);
    g.wall(g.shell, false, W - t, W, t, D, 0.0f, H + 0.3f, {{2.0f, 5.0f, 0.75f, 2.6f}}, f.cream, brick);
    g.window(false, W, W - t, 2.0f, 5.0f, 0.75f, 2.6f, f.blackMetal, f.limestone, 1);
    g.wall(g.shell, true, D - t, D, t, W - t, 0.0f, H + 0.3f, {{1.0f, 2.0f, 0.0f, 2.2f}}, f.cream, brick);
    flatRoof(g, 0.0f, W, 0.0f, D, H + 0.3f, 1.2f, brick, f);
    // Sign band above the windows: the brand sign, lit at night.
    if (const SignRef* sign = signNamed("Portly's Italian Beef")) {
        g.box(g.shell, 0.3f, W - 0.3f, -0.25f, 0.0f, H - 0.3f, H + 1.35f, {-1, {0.07f, 0.14f, 0.32f}, Material::Plain});
        wallSign(g.shell, g.P(W * 0.5f, -0.26f, H + 0.52f), g.dir(0, -1), 1.05f, *sign, W - 1.2f);
    }
    // Striped awning over the window: alternating red and white slats, sloping out.
    for (float u = 0.4f; u < W - 0.4f; u += 0.5f) {
        const bool red = int((u - 0.4f) / 0.5f) % 2 == 0;
        const Style s{-1, red ? glm::vec3(0.72f, 0.08f, 0.1f) : glm::vec3(0.95f, 0.93f, 0.88f), Material::Plain};
        Designer::quadFacing(g.shell, g.P(u, 0.0f, 3.25f), g.P(std::min(u + 0.5f, W - 0.4f), 0.0f, 3.25f),
                             g.P(std::min(u + 0.5f, W - 0.4f), -1.3f, 2.7f), g.P(u, -1.3f, 2.7f), {0, 1, 0}, s);
        Designer::quadFacing(g.shell, g.P(u, 0.0f, 3.25f), g.P(std::min(u + 0.5f, W - 0.4f), 0.0f, 3.25f),
                             g.P(std::min(u + 0.5f, W - 0.4f), -1.3f, 2.7f), g.P(u, -1.3f, 2.7f), {0, -1, 0}, s);
    }
    g.art(g.shell, ArtId::PortlysPoster, 2.6f, t + 0.06f, 2.3f, 0.75f, 0, -1, Material::Sign);
    g.door(true, doorU, t * 0.5f, 0.0f, doorW, 2.3f, 1.0f, DoorSpec::Lock::Never, {-1, {0.1f, 0.1f, 0.11f}, Material::Plain}, true);

    // --- Inside: tiled floor, cream walls over a wooden wainscot, tin ceiling.
    g.floor(g.shell, t, W - t, t, D - t, 0.02f, f.tile);
    g.ceiling(g.shell, t, W - t, t, D - t, H, tinted(f.white, {1.3f, 1.3f, 1.28f}));
    for (float y : {1.1f})
        g.box(g.inner, t, W - t, t, t + 0.03f, 0.0f, y, f.darkWood); // wainscot under the window
    g.box(g.inner, t, t + 0.03f, t, counterV, 0.0f, 1.1f, f.darkWood);
    g.box(g.inner, W - t - 0.03f, W - t, t, counterV, 0.0f, 1.1f, f.darkWood);
    g.room(t, W - t, t, D - t, 0.0f, H);

    // Stand-up ledge along the window, with stools.
    g.box(g.inner, 0.6f, doorU - 0.6f, t, t + 0.42f, 1.02f, 1.07f, f.wood);
    for (float u = 1.1f; u < doorU - 0.9f; u += 0.85f)
        g.fit(FurnitureId::BarStool, u, t + 0.85f, 0.0f, 0, -1);
    // Two small tables with stools.
    for (int k = 0; k < 2; ++k) {
        const float u = 1.6f + float(k) * 2.6f, v = counterV - 2.4f;
        if (u > doorU - 1.0f)
            break;
        g.fit(FurnitureId::IndustrialTable, u, v, 0.0f, 0, 1);
        g.fit(FurnitureId::MetalStool, u - 0.65f, v, 0.0f, 1, 0);
        g.fit(FurnitureId::MetalStool, u + 0.65f, v, 0.0f, -1, 0);
    }
    // Pennants and the poster on the side wall.
    const ArtId pennants[] = {ArtId::PennantGrubs, ArtId::PennantBores, ArtId::PennantStox, ArtId::PennantBullies};
    for (int k = 0; k < 4; ++k)
        g.art(g.inner, pennants[k], t + 0.01f, 1.0f + float(k) * 1.3f, 2.75f + (k % 2) * 0.12f, 0.34f, 1, 0);

    // --- The counter: red laminate front, stainless top, register, napkins, a pass-through at the end.
    const float c0 = 0.8f, c1 = W - 2.0f;
    const Style laminate{-1, {0.62f, 0.07f, 0.09f}, Material::Interior};
    g.box(g.inner, c0, c1, counterV, counterV + 0.75f, 0.0f, 0.98f, laminate);
    g.box(g.inner, c0, c1, counterV - 0.02f, counterV + 0.02f, 0.06f, 0.94f, tinted(laminate, {0.5f, 0.05f, 0.07f}));
    g.box(g.inner, c0 - 0.03f, c1 + 0.03f, counterV - 0.05f, counterV + 0.78f, 0.98f, 1.03f, f.steel);
    g.box(g.inner, c0, c1, counterV - 0.12f, counterV - 0.02f, 0.0f, 0.12f, f.blackMetal); // kick plate
    // Sneeze guard over the front of the counter.
    g.box(g.inner, c0 + 0.1f, c1 - 0.1f, counterV + 0.05f, counterV + 0.08f, 1.38f, 1.41f, f.chrome);
    g.pane(true, counterV + 0.065f, c0 + 0.1f, c1 - 0.1f, 1.03f, 1.38f);
    const float regU = c0 + 1.2f;
    g.box(g.inner, regU - 0.22f, regU + 0.22f, counterV + 0.25f, counterV + 0.6f, 1.03f, 1.15f, f.blackMetal);
    g.box(g.inner, regU - 0.18f, regU + 0.18f, counterV + 0.42f, counterV + 0.46f, 1.15f, 1.45f, f.blackMetal);
    g.box(g.inner, regU - 0.16f, regU + 0.16f, counterV + 0.415f, counterV + 0.42f, 1.18f, 1.42f, {-1, {0.25f, 0.55f, 0.7f}, Material::Emissive});
    g.box(g.inner, regU + 0.5f, regU + 0.7f, counterV + 0.1f, counterV + 0.25f, 1.03f, 1.22f, f.chrome); // napkins
    for (int k = 0; k < 3; ++k) // ketchup-free condiment station: mustard, relish, peppers
        g.box(g.inner, regU + 0.9f + float(k) * 0.12f, regU + 0.97f + float(k) * 0.12f, counterV + 0.12f, counterV + 0.19f, 1.03f, 1.22f,
              {-1, k == 0 ? glm::vec3(0.9f, 0.75f, 0.1f) : k == 1 ? glm::vec3(0.1f, 0.55f, 0.15f) : glm::vec3(0.75f, 0.2f, 0.1f), Material::Interior});
    g.spot(SpotKind::FoodCounter, (c0 + c1) * 0.5f, counterV - 0.7f, 0.0f, 1.6f);
    g.spot(SpotKind::Register, regU, counterV - 0.6f, 0.0f, 2.5f, 0);
    // Menu boards hanging over the counter.
    const ArtId menus[] = {ArtId::MenuBeef, ArtId::MenuDogs, ArtId::MenuSides};
    const float mw = std::min(1.9f, (c1 - c0) / 3.0f - 0.1f);
    for (int k = 0; k < 3; ++k) {
        const float u = c0 + (c1 - c0) * (float(k) + 0.5f) / 3.0f;
        g.art(g.inner, menus[k], u, counterV + 0.36f, 2.75f, mw / (640.0f / 360.0f), 0, -1, Material::Sign);
        g.box(g.inner, u - mw * 0.5f - 0.02f, u + mw * 0.5f + 0.02f, counterV + 0.37f, counterV + 0.41f, 2.2f, 3.3f, f.blackMetal);
        g.box(g.inner, u - 0.01f, u + 0.01f, counterV + 0.38f, counterV + 0.4f, 3.3f, H, f.chrome);
    }
    for (int k = 0; k < 3; ++k)
        g.hang(FurnitureId::PendantLamp, c0 + (c1 - c0) * (float(k) + 0.5f) / 3.0f, counterV - 0.6f, H, 1.1f);

    // --- Kitchen line behind the counter: beef well, griddle, fryer, steamer, bread shelf.
    const Style tileWall = tinted(f.bigTile, {1.25f, 1.25f, 1.25f});
    g.box(g.inner, t, W - t, kitchenEnd - 0.03f, kitchenEnd, 0.0f, 2.2f, tileWall);
    const float kv = kitchenEnd - 0.75f;
    const float units[] = {1.6f, 1.2f, 0.9f, 1.0f};
    float u = 0.6f;
    for (int k = 0; k < 4 && u + units[k] < W - 0.6f; ++k) {
        g.box(g.inner, u, u + units[k] - 0.04f, kv, kitchenEnd - 0.03f, 0.0f, 0.9f, f.steel);
        const float uu = u + units[k] - 0.04f;
        switch (k) {
        case 0: // the beef well: thin-sliced beef soaking in its juice
            g.box(g.inner, u + 0.08f, uu - 0.08f, kv + 0.08f, kitchenEnd - 0.12f, 0.9f, 0.93f, {-1, {0.2f, 0.1f, 0.05f}, Material::Plain});
            g.box(g.inner, u + 0.1f, uu - 0.1f, kv + 0.1f, kitchenEnd - 0.14f, 0.93f, 0.95f, {-1, {0.32f, 0.16f, 0.08f}, Material::Plain});
            break;
        case 1: // flat-top griddle with a char dog or two
            g.box(g.inner, u + 0.04f, uu - 0.04f, kv + 0.04f, kitchenEnd - 0.08f, 0.9f, 0.94f, {-1, {0.08f, 0.08f, 0.08f}, Material::Plain});
            for (int dog = 0; dog < 4; ++dog)
                g.box(g.inner, u + 0.2f + float(dog) * 0.18f, u + 0.32f + float(dog) * 0.18f, kv + 0.2f, kv + 0.36f, 0.94f, 0.97f,
                      {-1, {0.45f, 0.18f, 0.1f}, Material::Plain});
            break;
        case 2: // fryer with two baskets
            g.box(g.inner, u + 0.08f, uu - 0.08f, kv + 0.1f, kitchenEnd - 0.12f, 0.9f, 0.92f, {-1, {0.55f, 0.4f, 0.1f}, Material::Plain});
            g.box(g.inner, u + 0.12f, u + 0.38f, kv + 0.15f, kv + 0.45f, 0.92f, 1.05f, f.chrome);
            g.box(g.inner, u + 0.45f, u + 0.71f, kv + 0.15f, kv + 0.45f, 0.92f, 1.05f, f.chrome);
            break;
        default: // hot dog steamer
            g.box(g.inner, u + 0.1f, uu - 0.1f, kv + 0.1f, kitchenEnd - 0.12f, 0.9f, 1.3f, f.chrome);
            g.pane(true, kv + 0.1f, u + 0.12f, uu - 0.12f, 0.95f, 1.28f);
            break;
        }
        u += units[k];
    }
    // Exhaust hood over the line.
    g.box(g.inner, 0.5f, std::min(W - 0.5f, 5.3f), kitchenEnd - 1.1f, kitchenEnd - 0.03f, 2.3f, 2.9f, f.steel);
    g.box(g.inner, 0.5f, std::min(W - 0.5f, 5.3f), kitchenEnd - 1.1f, kitchenEnd - 0.03f, 2.28f, 2.3f, {-1, {0.95f, 0.9f, 0.75f}, Material::Emissive});
    // Bread shelf: bags of French rolls.
    const float sv = (counterV + kitchenEnd) * 0.5f;
    g.box(g.inner, W - t - 0.45f, W - t, sv - 1.0f, sv + 1.0f, 1.2f, 1.24f, f.chrome);
    g.box(g.inner, W - t - 0.45f, W - t, sv - 1.0f, sv + 1.0f, 1.7f, 1.74f, f.chrome);
    for (int k = 0; k < 6; ++k)
        g.product(W - t - 0.22f, sv - 0.85f + float(k) * 0.33f, 1.24f + 0.5f * float(k % 2), 0.3f, 0.36f, 0.22f, -1, 0, int(ArtId::LabelBread) - int(ArtId::LabelLazys));
    g.light(W * 0.5f, (counterV + kitchenEnd) * 0.5f, H, 1.2f, 0.4f);
    for (float lu = 1.8f; lu < W - 1.0f; lu += 3.0f)
        for (float lv = 1.8f; lv < counterV - 0.5f; lv += 2.6f)
            g.hang(FurnitureId::CeilingLamp, lu, lv, H, 0.95f);

    // Back of house: storeroom and staff door.
    const float backWall = kitchenEnd;
    g.wall(g.shell, true, backWall, backWall + 0.15f, t, W - t, 0.0f, H, {{W - 2.6f, W - 1.6f, 0.0f, 2.1f}}, tileWall, f.plaster, false);
    g.door(true, W - 2.6f, backWall + 0.075f, 0.0f, 1.0f, 2.05f, 1.0f, DoorSpec::Lock::Always, {-1, {0.55f, 0.56f, 0.58f}, Material::Plain});
    g.room(t, W - t, backWall, D - t, 0.0f, H);
    g.light(W * 0.5f, (backWall + D) * 0.5f, H, 1.0f, 0.3f);
    for (int k = 0; k < 5; ++k)
        g.fit(FurnitureId::CardboardBox, 0.8f + float(k % 3) * 0.55f, D - 0.8f - float(k / 3) * 0.6f, 0.0f, 0, 1);

    // Staff: the cashier at the till, the cook at the line. Two regulars.
    g.staff(regU, counterV + 1.15f, 0.0f, 0, -1, 3, 0);
    g.staff(1.8f, kitchenEnd - 1.2f, 0.0f, 0, 1, 8);
    g.staff(1.9f, t + 1.3f, 0.0f, 0, -1, 14);
    g.staff((c0 + c1) * 0.5f + 0.6f, counterV - 0.9f, 0.0f, 0, 1, 19);

    g.d.entrance = g.P(doorU + doorW * 0.5f, -2.2f, 0.0f);
    g.d.entranceYaw = g.yawFacing(0, 1);
    g.d.inside = g.P(doorU + doorW * 0.5f, 1.4f, 0.0f);
    g.box(g.far, 0.0f, W, 0.0f, D, 0.0f, H + 1.5f, brick);
    (void)rng;
}

// ---- 7-Elevated #3 ------------------------------------------------------------
void designSevenElevated(Designer& g, const Finishes& f, uint64_t seed)
{
    const float W = g.W, D = std::min(g.D, 26.0f);
    const float H = 3.8f, t = 0.3f, groundTop = 4.3f;
    const float doorW = 1.9f, doorU = W * 0.38f;
    Random rng(seed);

    // --- Outside: a storefront of glass under a three-storey brick building.
    const Style brick = f.brick;
    const float w0 = 0.5f, w1 = W - 0.5f;
    g.wall(g.shell, true, 0.0f, t, 0.0f, W, 0.0f, groundTop,
           {{w0, doorU - 0.15f, 0.55f, 3.0f}, {doorU, doorU + doorW, 0.0f, 2.5f}, {doorU + doorW + 0.15f, w1, 0.55f, 3.0f}}, brick, f.white);
    g.window(true, 0.0f, t, w0, doorU - 0.15f, 0.55f, 3.0f, f.chrome, f.concrete, 2);
    g.window(true, 0.0f, t, doorU + doorW + 0.15f, w1, 0.55f, 3.0f, f.chrome, f.concrete, 3);
    g.box(g.shell, doorU - 0.1f, doorU + doorW + 0.1f, -0.04f, t * 0.5f, 2.5f, 3.0f, f.chrome); // transom over the doors
    g.pane(true, t * 0.4f, doorU, doorU + doorW, 2.55f, 2.95f);
    g.wall(g.shell, false, 0.0f, t, t, D, 0.0f, groundTop, {}, brick, f.white);
    g.wall(g.shell, false, W - t, W, t, D, 0.0f, groundTop, {}, f.white, brick);
    g.wall(g.shell, true, D - t, D, t, W - t, 0.0f, groundTop, {}, f.white, brick);
    upperFloors(g, 0.0f, W, 0.0f, D, groundTop, 2, 3.3f, brick, tinted(f.white, {0.9f, 0.9f, 0.88f}), f, hashOf(seed, 3));
    // The brand's sign band: white with green, orange and red stripes.
    if (const SignRef* sign = signNamed("7-Elevated")) {
        g.box(g.shell, 0.2f, W - 0.2f, -0.3f, 0.0f, 3.1f, 4.2f, {-1, {0.95f, 0.95f, 0.95f}, Material::Plain});
        const glm::vec3 stripes[] = {{0.95f, 0.42f, 0.13f}, {0.05f, 0.48f, 0.24f}, {0.85f, 0.1f, 0.12f}};
        for (int k = 0; k < 3; ++k)
            g.box(g.shell, 0.2f, W - 0.2f, -0.32f, -0.29f, 3.12f + float(k) * 0.1f, 3.2f + float(k) * 0.1f, {-1, stripes[k], Material::Sign});
        wallSign(g.shell, g.P(W * 0.5f, -0.31f, 3.82f), g.dir(0, -1), 0.62f, *sign, W - 1.5f);
    }
    // Posters taped inside the glass.
    g.art(g.inner, ArtId::SlurrpeePoster, w0 + 0.8f, t + 0.04f, 1.45f, 0.95f, 0, -1);
    g.art(g.inner, ArtId::LottoPoster, w0 + 1.6f, t + 0.04f, 1.45f, 0.95f, 0, -1);
    g.art(g.inner, ArtId::HotDogPoster, w1 - 0.8f, t + 0.04f, 1.45f, 0.95f, 0, -1);
    g.art(g.inner, ArtId::Open24, doorU + doorW + 0.9f, t + 0.04f, 2.65f, 0.36f, 0, -1, Material::Sign);
    g.art(g.shell, ArtId::NoLoitering, W - 1.0f, -0.01f, 1.6f, 0.4f, 0, -1);
    // Double glass doors.
    g.door(true, doorU, t * 0.5f, 0.0f, doorW * 0.5f, 2.45f, 1.0f, DoorSpec::Lock::Never, {-1, {0.8f, 0.8f, 0.82f}, Material::Metal}, true);
    g.door(true, doorU + doorW * 0.5f, t * 0.5f, 0.0f, doorW * 0.5f, 2.45f, 1.0f, DoorSpec::Lock::Never, {-1, {0.8f, 0.8f, 0.82f}, Material::Metal}, true, true);

    // --- Inside: bright, white walls, glossy floor, rows of tube lights.
    g.floor(g.shell, t, W - t, t, D - t, 0.02f, f.linoleum);
    g.ceiling(g.shell, t, W - t, t, D - t, H, f.white);
    g.box(g.shell, t, W - t, t, D - t, H, groundTop - 0.02f, f.white); // the slab above
    g.room(t, W - t, t, D - t, 0.0f, H);
    for (float lv = 1.6f; lv < D - 1.0f; lv += 2.4f)
        for (float lu = 1.6f; lu < W - 1.0f; lu += 2.8f)
            g.light(lu, lv, H, 0.3f, 1.25f);

    // The counter by the door, along the left wall; the clerk stands behind it.
    const float cu0 = 1.9f, cu1 = 2.65f, cv0 = 1.4f, cv1 = std::min(6.8f, D * 0.4f);
    const Style counterFront{-1, {0.1f, 0.42f, 0.22f}, Material::Interior};
    g.box(g.inner, cu0, cu1, cv0, cv1, 0.0f, 1.0f, counterFront);
    g.box(g.inner, cu0 - 0.05f, cu1 + 0.05f, cv0 - 0.05f, cv1 + 0.05f, 1.0f, 1.04f, f.granite);
    g.box(g.inner, cu1, cu1 + 0.02f, cv0, cv1, 0.3f, 0.36f, {-1, {0.95f, 0.42f, 0.13f}, Material::Interior});
    // Register, card reader, lottery printer, scratch-off case, roller grill.
    const float regV = cv0 + 1.2f;
    g.box(g.inner, cu0 + 0.1f, cu0 + 0.45f, regV - 0.22f, regV + 0.22f, 1.04f, 1.14f, f.blackMetal);
    g.box(g.inner, cu0 + 0.2f, cu0 + 0.24f, regV - 0.18f, regV + 0.18f, 1.14f, 1.42f, f.blackMetal);
    g.box(g.inner, cu0 + 0.24f, cu0 + 0.245f, regV - 0.16f, regV + 0.16f, 1.17f, 1.39f, {-1, {0.3f, 0.6f, 0.75f}, Material::Emissive});
    g.box(g.inner, cu1 - 0.2f, cu1 - 0.05f, regV + 0.35f, regV + 0.5f, 1.04f, 1.2f, f.blackMetal);
    g.box(g.inner, cu0 + 0.1f, cu1 - 0.1f, regV + 0.9f, regV + 1.5f, 1.04f, 1.2f, {-1, {0.15f, 0.15f, 0.2f}, Material::Interior});
    g.pane(false, cu1 - 0.12f, regV + 0.9f, regV + 1.5f, 1.04f, 1.2f);
    const float grillV = cv1 - 1.0f;
    g.box(g.inner, cu0 + 0.1f, cu1 - 0.05f, grillV - 0.35f, grillV + 0.35f, 1.04f, 1.12f, f.chrome);
    for (int k = 0; k < 7; ++k)
        g.box(g.inner, cu0 + 0.15f, cu1 - 0.1f, grillV - 0.3f + float(k) * 0.09f, grillV - 0.25f + float(k) * 0.09f, 1.12f, 1.16f,
              {-1, {0.55f, 0.22f, 0.12f}, Material::Plain});
    g.pane(true, grillV - 0.36f, cu0 + 0.1f, cu1 - 0.05f, 1.12f, 1.3f);
    g.pane(true, grillV + 0.36f, cu0 + 0.1f, cu1 - 0.05f, 1.12f, 1.3f);
    // Cigarette rack on the wall behind the clerk.
    g.box(g.inner, t, t + 0.28f, cv0 + 0.2f, cv1 - 0.4f, 1.1f, 2.5f, {-1, {0.15f, 0.15f, 0.17f}, Material::Interior});
    g.art(g.inner, ArtId::CigaretteRack, t + 0.29f, (cv0 + cv1) * 0.5f - 0.1f, 1.75f, 1.2f, 1, 0, Material::Interior, cv1 - cv0 - 0.8f);
    g.spot(SpotKind::Register, cu1 + 0.6f, regV, 0.0f, 2.5f, 0);
    g.spot(SpotKind::Safe, cu1 + 0.6f, regV + 0.4f, 0.0f, 2.5f, 0);
    g.staff(cu0 - 0.55f, regV, 0.0f, 1, 0, 6, 0);

    // ATM by the door.
    g.box(g.inner, W - t - 0.7f, W - t - 0.05f, 1.0f, 1.7f, 0.0f, 1.55f, {-1, {0.2f, 0.35f, 0.55f}, Material::Interior});
    g.box(g.inner, W - t - 0.72f, W - t - 0.7f, 1.12f, 1.58f, 1.0f, 1.35f, {-1, {0.2f, 0.5f, 0.75f}, Material::Emissive});
    g.art(g.inner, ArtId::AtmSign, W - t - 0.38f, 1.35f, 1.8f, 0.28f, -1, 0);

    // Aisles: gondola shelving full of parody snacks.
    const float av0 = std::max(cv1 + 1.2f, 4.2f), av1 = D - 2.6f;
    for (float au = cu1 + 1.8f; au + 0.9f < W - 2.0f; au += 2.3f) {
        g.box(g.inner, au, au + 0.95f, av0, av1, 0.0f, 0.12f, {-1, {0.25f, 0.25f, 0.27f}, Material::Interior});
        g.box(g.inner, au + 0.45f, au + 0.5f, av0, av1, 0.12f, 1.65f, {-1, {0.85f, 0.85f, 0.85f}, Material::Interior});
        g.box(g.inner, au, au + 0.95f, av0 - 0.03f, av0, 0.0f, 1.7f, {-1, {0.05f, 0.48f, 0.24f}, Material::Interior});
        g.box(g.inner, au, au + 0.95f, av1, av1 + 0.03f, 0.0f, 1.7f, {-1, {0.05f, 0.48f, 0.24f}, Material::Interior});
        for (float y : {0.15f, 0.55f, 0.95f, 1.35f}) {
            g.box(g.inner, au, au + 0.45f, av0, av1, y - 0.03f, y, {-1, {0.8f, 0.8f, 0.8f}, Material::Interior});
            g.box(g.inner, au + 0.5f, au + 0.95f, av0, av1, y - 0.03f, y, {-1, {0.8f, 0.8f, 0.8f}, Material::Interior});
            g.shelfRow(av0, av1, au + 0.2f, y, 0.3f, -1, 0, rng);
            g.shelfRow(av0, av1, au + 0.75f, y, 0.3f, 1, 0, rng);
        }
    }
    // Coolers across the back: lit cabinets behind real glass doors.
    const float qv = D - t - 0.85f;
    g.box(g.inner, cu1 + 1.0f, W - t, qv, D - t, 0.0f, 2.3f, {-1, {0.9f, 0.9f, 0.9f}, Material::Interior});
    for (float qu = cu1 + 1.15f; qu + 0.75f < W - t - 0.1f; qu += 0.8f) {
        g.box(g.inner, qu, qu + 0.75f, qv - 0.01f, qv + 0.6f, 0.15f, 2.15f, {-1, {0.75f, 0.85f, 0.95f}, Material::Interior});
        for (float y : {0.3f, 0.75f, 1.2f, 1.65f}) {
            g.box(g.inner, qu, qu + 0.75f, qv + 0.05f, qv + 0.6f, y - 0.02f, y, f.chrome);
            for (float pu = qu + 0.08f; pu < qu + 0.7f; pu += 0.12f)
                g.product(pu, qv + 0.25f, y, 0.08f, 0.08f, 0.26f, 0, -1, rng.range(8, 15));
        }
        g.box(g.inner, qu, qu + 0.75f, qv + 0.58f, qv + 0.6f, 0.15f, 2.15f, {-1, {0.85f, 0.95f, 1.0f}, Material::Emissive});
        g.frame(g.inner, true, qv - 0.04f, qu, qu + 0.75f, 0.15f, 2.15f, f.blackMetal, 0, 0.05f, 0.04f);
        g.pane(true, qv - 0.04f, qu + 0.05f, qu + 0.7f, 0.2f, 2.1f);
    }
    // Slurrpee and coffee along the right wall.
    const float bv = std::max(av0, 4.0f);
    g.box(g.inner, W - t - 0.75f, W - t, bv, bv + 3.0f, 0.0f, 0.95f, counterFront);
    g.box(g.inner, W - t - 0.78f, W - t, bv - 0.03f, bv + 3.03f, 0.95f, 0.99f, f.granite);
    for (int k = 0; k < 3; ++k) {
        const float mv = bv + 0.3f + float(k) * 0.55f;
        g.box(g.inner, W - t - 0.55f, W - t - 0.05f, mv, mv + 0.45f, 0.99f, 1.75f, f.chrome);
        const glm::vec3 slush = k == 0 ? glm::vec3(0.85f, 0.1f, 0.15f) : k == 1 ? glm::vec3(0.15f, 0.35f, 0.9f) : glm::vec3(0.2f, 0.8f, 0.25f);
        g.box(g.inner, W - t - 0.56f, W - t - 0.3f, mv + 0.05f, mv + 0.4f, 1.25f, 1.65f, {-1, slush, Material::Emissive});
    }
    g.box(g.inner, W - t - 0.5f, W - t - 0.05f, bv + 2.0f, bv + 2.8f, 0.99f, 1.6f, f.blackMetal); // coffee machine
    g.art(g.inner, ArtId::SlurrpeePoster, W - t - 0.01f, bv + 0.9f, 2.4f, 0.9f, -1, 0);

    // Back office (locked) in the back-left corner.
    const float ov0 = D - 4.0f;
    g.wall(g.shell, true, ov0, ov0 + 0.15f, t, cu1 + 0.8f, 0.0f, H, {{0.8f, 1.8f, 0.0f, 2.1f}}, f.white, f.white, false);
    g.wall(g.shell, false, cu1 + 0.8f, cu1 + 0.95f, ov0, D - t, 0.0f, H, {}, f.white, f.white, false);
    g.door(true, 0.8f, ov0 + 0.075f, 0.0f, 1.0f, 2.05f, -1.0f, DoorSpec::Lock::Always, {-1, {0.55f, 0.56f, 0.58f}, Material::Plain});
    g.art(g.inner, ArtId::StaffOnly, 1.3f, ov0 - 0.01f, 2.3f, 0.2f, 0, -1);
    g.box(g.inner, t + 0.2f, t + 0.9f, D - t - 0.8f, D - t - 0.1f, 0.0f, 0.9f, {-1, {0.25f, 0.27f, 0.28f}, Material::Metal}); // the safe
    g.fit(FurnitureId::OfficeDesk, (t + cu1 + 0.8f) * 0.5f + 0.4f, ov0 + 1.2f, 0.0f, 0, 1);
    g.room(t, cu1 + 0.8f, ov0, D - t, 0.0f, H);

    // Customers.
    g.staff(cu1 + 2.9f, av0 + 1.5f, 0.0f, 1, 0, 11);
    g.staff(W - t - 1.4f, bv + 1.0f, 0.0f, 1, 0, 17);

    g.d.entrance = g.P(doorU + doorW * 0.5f, -2.2f, 0.0f);
    g.d.entranceYaw = g.yawFacing(0, 1);
    g.d.inside = g.P(doorU + doorW * 0.5f, 1.4f, 0.0f);
    g.box(g.far, 0.0f, W, 0.0f, D, 0.0f, groundTop + 6.6f + 0.9f, brick);
}

// ---- Union Lake Bank HQ -----------------------------------------------------------
void designBank(Designer& g, const Finishes& f, uint64_t seed)
{
    const float W = g.W, D = g.D;
    const float H = 8.2f, t = 0.45f, hallTop = 9.0f;
    const float doorW = 2.6f, doorU = W * 0.5f - doorW * 0.5f;
    const float tellerV = std::min(D * 0.52f, 16.0f);
    const float backV = tellerV + 3.4f;       // wall behind the tellers
    const float vaultWallV = backV + 2.2f;    // the vault's thick wall
    const float vaultEnd = std::min(D - t, vaultWallV + 7.5f);
    const Style stone = f.limestone;
    Random rng(seed);

    // --- Outside: a limestone temple of money: columns, tall windows, bronze doors.
    const int bays = std::max(3, int(W / 5.0f));
    const float bay = W / float(bays);
    std::vector<Opening> front;
    for (int k = 0; k < bays; ++k) {
        const float c = bay * (float(k) + 0.5f);
        if (std::abs(c - W * 0.5f) < bay * 0.5f)
            front.push_back({doorU, doorU + doorW, 0.0f, 4.2f});
        else
            front.push_back({c - 1.0f, c + 1.0f, 1.4f, 7.0f});
    }
    g.wall(g.shell, true, 0.0f, t, 0.0f, W, 0.0f, hallTop, front, stone, f.beige);
    for (int k = 0; k < bays; ++k) {
        const float c = bay * (float(k) + 0.5f);
        if (std::abs(c - W * 0.5f) < bay * 0.5f) {
            g.window(true, 0.0f, t, doorU, doorU + doorW, 4.3f, 7.0f, {-1, {0.45f, 0.32f, 0.16f}, Material::Metal}, stone, 2);
            continue;
        }
        g.window(true, 0.0f, t, c - 1.0f, c + 1.0f, 1.4f, 7.0f, {-1, {0.45f, 0.32f, 0.16f}, Material::Metal}, stone, 1, true);
    }
    // Above the door: transom wall bit between the door and the window over it.
    g.box(g.shell, doorU, doorU + doorW, 0.0f, t, 4.2f, 4.3f, stone);
    // Columns between the bays, standing proud of the wall, with a plinth and capital.
    for (int k = 1; k < bays; ++k) {
        const float c = bay * float(k);
        g.shell.texture = stone.tex;
        g.shell.cylinder(g.P(c, -0.45f, 0.4f), 0.38f, 7.6f, stone.color, Material::Plain, 20, false, false);
        g.box(g.shell, c - 0.5f, c + 0.5f, -0.95f, 0.05f, 0.0f, 0.4f, stone);
        g.box(g.shell, c - 0.55f, c + 0.55f, -1.0f, 0.05f, 8.0f, 8.4f, stone);
    }
    // Entablature with the name, a cornice, steps up to the door.
    g.box(g.shell, -0.1f, W + 0.1f, -1.05f, 0.0f, 8.4f, 9.6f, stone);
    g.box(g.shell, -0.25f, W + 0.25f, -1.25f, 0.0f, 9.6f, 9.85f, tinted(stone, {1.12f, 1.1f, 1.04f}));
    g.art(g.shell, ArtId::ChasedLogo, W * 0.5f, -1.06f, 9.0f, 1.0f, 0, -1, Material::Sign, W - 2.0f);
    g.box(g.shell, doorU - 0.8f, doorU + doorW + 0.8f, -0.9f, 0.0f, 0.0f, 0.06f, stone);
    g.wall(g.shell, false, 0.0f, t, t, D, 0.0f, hallTop, {}, stone, f.beige);
    g.wall(g.shell, false, W - t, W, t, D, 0.0f, hallTop, {}, f.beige, stone);
    g.wall(g.shell, true, D - t, D, t, W - t, 0.0f, hallTop, {}, f.beige, stone);
    upperFloors(g, 0.0f, W, 0.0f, D, hallTop + 0.6f, 3, 3.6f, stone, {-1, {0.45f, 0.32f, 0.16f}, Material::Plain}, f, hashOf(seed, 5), 3.0f);
    g.box(g.shell, 0.0f, W, 0.0f, D, hallTop, hallTop + 0.6f, stone); // the band between the hall and the offices
    // Bronze doors.
    const Style bronze{-1, {0.55f, 0.38f, 0.18f}, Material::Metal};
    g.door(true, doorU, t * 0.5f, 0.0f, doorW * 0.5f, 4.15f, 1.0f, DoorSpec::Lock::Never, bronze, true);
    g.door(true, doorU + doorW * 0.5f, t * 0.5f, 0.0f, doorW * 0.5f, 4.15f, 1.0f, DoorSpec::Lock::Never, bronze, true, true);

    // --- The banking hall: marble floor, coffered ceiling, chandeliers.
    g.floor(g.shell, t, W - t, t, backV, 0.02f, f.marble);
    g.ceiling(g.shell, t, W - t, t, backV, H, tinted(f.white, {1.2f, 1.17f, 1.08f}));
    for (float cu = t + 1.6f; cu < W - t - 0.3f; cu += 3.2f) // coffer beams
        g.box(g.inner, cu - 0.12f, cu + 0.12f, t, backV, H - 0.45f, H, tinted(f.white, {1.15f, 1.12f, 1.02f}));
    for (float cv = t + 1.6f; cv < backV - 0.3f; cv += 3.2f)
        g.box(g.inner, t, W - t, cv - 0.12f, cv + 0.12f, H - 0.45f, H, tinted(f.white, {1.15f, 1.12f, 1.02f}));
    g.box(g.inner, t, W - t, t, t + 0.04f, 0.0f, 1.2f, f.darkWood);
    g.box(g.inner, t, t + 0.04f, t, backV, 0.0f, 1.2f, f.darkWood);
    g.box(g.inner, W - t - 0.04f, W - t, t, backV, 0.0f, 1.2f, f.darkWood);
    g.room(t, W - t, t, backV, 0.0f, H);
    for (float cv : {tellerV * 0.3f, tellerV * 0.7f})
        g.hang(FurnitureId::Chandelier, W * 0.5f, cv, H - 0.5f, 1.6f);
    for (float cv = 2.0f; cv < backV - 1.0f; cv += 3.2f)
        for (float cu = 2.0f; cu < W - 1.0f; cu += 6.4f)
            g.light(cu, cv, H - 0.46f, 0.8f, 0.8f);

    // The teller line: a dark wood counter with a marble top and glass above.
    const float c0 = 2.0f, c1 = W - 3.2f;
    g.box(g.inner, c0, c1, tellerV, tellerV + 0.8f, 0.0f, 1.08f, f.darkWood);
    g.box(g.inner, c0 - 0.05f, c1 + 0.05f, tellerV - 0.1f, tellerV + 0.85f, 1.08f, 1.14f, f.marble);
    g.box(g.inner, t, c0, tellerV + 0.3f, tellerV + 0.5f, 0.0f, 2.6f, f.darkWood); // end walls of the line
    g.box(g.inner, c1 + 1.0f, W - t, tellerV + 0.3f, tellerV + 0.5f, 0.0f, 2.6f, f.darkWood);
    const int windows = 4;
    const ArtId tellerSigns[] = {ArtId::Teller1, ArtId::Teller2, ArtId::Teller3, ArtId::Teller4};
    for (int k = 0; k < windows; ++k) {
        const float a = c0 + (c1 - c0) * float(k) / float(windows), b = c0 + (c1 - c0) * float(k + 1) / float(windows);
        const float m = (a + b) * 0.5f;
        g.box(g.inner, a - 0.04f, a + 0.04f, tellerV + 0.38f, tellerV + 0.46f, 1.14f, 2.6f, bronze);
        g.pane(true, tellerV + 0.42f, a + 0.04f, b - 0.04f, 1.32f, 2.55f);
        g.box(g.inner, a, b, tellerV + 0.38f, tellerV + 0.46f, 2.55f, 2.62f, bronze);
        g.art(g.inner, tellerSigns[k], m, tellerV + 0.37f, 2.9f, 0.32f, 0, -1, Material::Sign);
        // Behind the glass: the teller's station, screen and drawer.
        g.box(g.inner, m - 0.6f, m + 0.6f, tellerV + 0.9f, tellerV + 1.4f, 0.0f, 0.95f, f.darkWood);
        g.box(g.inner, m - 0.25f, m + 0.25f, tellerV + 1.1f, tellerV + 1.14f, 1.14f, 1.45f, f.blackMetal);
        g.box(g.inner, m - 0.23f, m + 0.23f, tellerV + 1.095f, tellerV + 1.1f, 1.16f, 1.43f, {-1, {0.25f, 0.5f, 0.7f}, Material::Emissive});
        g.spot(SpotKind::TellerDrawer, m, tellerV - 0.7f, 0.0f, 1.4f, k);
        g.staff(m, tellerV + 1.7f, 0.0f, 0, -1, 2 + k * 5, k);
    }
    g.art(g.inner, ArtId::ChasedLogo, W * 0.5f, backV - 0.16f, 5.2f, 1.5f, 0, -1, Material::Sign, W - 6.0f);
    // Velvet-rope queue to the tellers.
    for (int k = 0; k < 5; ++k) {
        const float qu = W * 0.5f - 2.0f + float(k), qv = tellerV - 3.0f;
        g.inner.cylinder(g.P(qu, qv, 0.0f), 0.04f, 0.95f, {0.55f, 0.38f, 0.18f}, Material::Metal, 10);
        g.inner.cylinder(g.P(qu, qv, 0.0f), 0.17f, 0.04f, {0.55f, 0.38f, 0.18f}, Material::Metal, 12);
        if (k < 4)
            g.box(g.inner, qu, qu + 1.0f, qv - 0.02f, qv + 0.02f, 0.82f, 0.86f, {-1, {0.45f, 0.05f, 0.08f}, Material::Interior});
    }
    // Writing island in the middle of the hall.
    g.box(g.inner, W * 0.5f - 1.2f, W * 0.5f + 1.2f, tellerV * 0.38f - 0.4f, tellerV * 0.38f + 0.4f, 0.0f, 1.0f, f.darkWood);
    g.box(g.inner, W * 0.5f - 1.3f, W * 0.5f + 1.3f, tellerV * 0.38f - 0.5f, tellerV * 0.38f + 0.5f, 1.0f, 1.06f, f.marble);
    // Bankers' desks along the left side; a waiting sofa on the right.
    for (int k = 0; k < 2; ++k) {
        const float dv = 3.0f + float(k) * 4.0f;
        if (dv > tellerV - 2.5f)
            break;
        g.fit(FurnitureId::OfficeDesk, t + 1.7f, dv, 0.0f, 1, 0);
        g.fit(FurnitureId::DiningChair, t + 0.9f, dv, 0.0f, 1, 0);
        g.fit(FurnitureId::DiningChair, t + 2.9f, dv - 0.4f, 0.0f, -1, 0);
        g.fit(FurnitureId::DiningChair, t + 2.9f, dv + 0.4f, 0.0f, -1, 0);
        g.fit(FurnitureId::DeskLamp, t + 1.5f, dv - 0.6f, 0.79f, 1, 0);
        g.fit(FurnitureId::PlantCalathea, t + 0.6f, dv + 1.5f, 0.0f, 1, 0);
        g.staff(t + 0.9f, dv, 0.0f, 1, 0, 21 + k);
    }
    g.fit(FurnitureId::Sofa, W - t - 0.6f, 4.0f, 0.0f, -1, 0);
    g.fit(FurnitureId::PlantAnthurium, W - t - 0.5f, 5.6f, 0.0f, -1, 0);
    g.fit(FurnitureId::SideTable, W - t - 0.5f, 2.6f, 0.0f, -1, 0);
    g.art(g.inner, ArtId::BankPosterLoans, W - t - 0.05f, 7.0f, 2.0f, 1.2f, -1, 0);
    g.art(g.inner, ArtId::BankPosterChecking, t + 0.05f, tellerV - 2.0f, 2.0f, 1.2f, 1, 0);
    // Customers in line.
    g.staff(W * 0.5f - 1.5f, tellerV - 2.2f, 0.0f, 0, 1, 9);
    g.staff(W * 0.5f + 0.5f, tellerV - 3.6f, 0.0f, 0, 1, 15);

    // --- Behind the tellers: the wall, a staff door, the corridor and the vault.
    g.wall(g.shell, true, backV, backV + 0.3f, t, W - t, 0.0f, H, {{W - t - 2.4f, W - t - 1.3f, 0.0f, 2.3f}}, f.beige, f.plaster, false);
    g.door(true, W - t - 2.4f, backV + 0.15f, 0.0f, 1.1f, 2.25f, 1.0f, DoorSpec::Lock::Never, f.darkWood);
    g.art(g.inner, ArtId::StaffOnly, W - t - 1.85f, backV - 0.01f, 2.6f, 0.22f, 0, -1);
    g.floor(g.shell, t, W - t, backV + 0.3f, vaultEnd, 0.02f, f.bigTile);
    g.ceiling(g.shell, t, W - t, backV + 0.3f, D - t, 3.4f, f.white);
    g.box(g.shell, t, W - t, backV + 0.3f, D - t, 3.4f, H, f.plaster); // above the low back rooms
    g.room(t, W - t, backV + 0.3f, vaultWallV, 0.0f, 3.4f);
    g.light(W * 0.5f, (backV + vaultWallV) * 0.5f + 0.15f, 3.4f, 2.0f, 0.3f);
    g.art(g.inner, ArtId::VaultSign, W * 0.5f, vaultWallV - 0.01f, 3.0f, 0.3f, 0, -1, Material::Sign);

    // The vault wall: 0.9 m of steel and concrete with a round door.
    const float vw0 = vaultWallV, vw1 = vaultWallV + 0.9f;
    const float vc = W * 0.5f, vy = 1.35f, vr = 1.2f;
    const Style vaultConcrete = tinted(f.concrete, {0.8f, 0.8f, 0.82f});
    const Style vaultConcreteIn = as(vaultConcrete, Material::Interior);
    // Left and right of the hole, then thin vertical strips above and below it.
    g.wall(g.shell, true, vw0, vw1, t, vc - vr, 0.0f, 3.4f, {}, vaultConcreteIn, vaultConcreteIn, false);
    g.wall(g.shell, true, vw0, vw1, vc + vr, W - t, 0.0f, 3.4f, {}, vaultConcreteIn, vaultConcreteIn, false);
    const int strips = 20;
    for (int k = 0; k < strips; ++k) {
        const float a = vc - vr + 2.0f * vr * float(k) / float(strips), b = vc - vr + 2.0f * vr * float(k + 1) / float(strips);
        const float dx = std::min(std::abs(a - vc), std::abs(b - vc));
        const float half = std::sqrt(std::max(0.0f, vr * vr - dx * dx));
        g.wall(g.shell, true, vw0, vw1, a, b, std::max(0.0f, vy + half), 3.4f, {}, vaultConcreteIn, vaultConcreteIn, false);
        if (vy - half > 0.0f)
            g.wall(g.shell, true, vw0, vw1, a, b, 0.0f, vy - half, {}, vaultConcreteIn, vaultConcreteIn, false);
    }
    // A polished steel ring round the opening, front and back.
    for (float fv : {vw0 - 0.06f, vw1})
        for (int k = 0; k < 32; ++k) {
            const float a0 = 2.0f * kPi * float(k) / 32.0f, a1 = 2.0f * kPi * float(k + 1) / 32.0f;
            const float ri = vr - 0.12f, ro = vr + 0.22f;
            auto at = [&](float r, float ang, float v) { return g.P(vc + std::cos(ang) * r, v, vy + std::sin(ang) * r); };
            const Style ring{-1, {0.75f, 0.76f, 0.78f}, Material::Metal};
            Designer::quadFacing(g.shell, at(ri, a0, fv), at(ro, a0, fv), at(ro, a1, fv), at(ri, a1, fv), g.dir(0, fv < vw0 ? -1.0f : 1.0f), ring);
            Designer::quadFacing(g.shell, at(ri, a0, fv), at(ri, a1, fv), at(ri, a1, fv + 0.06f), at(ri, a0, fv + 0.06f),
                                 g.P(vc, fv, vy) - at(ri, (a0 + a1) * 0.5f, fv), ring);
        }
    {
        DoorSpec v;
        v.style = DoorSpec::Style::Vault;
        v.lock = DoorSpec::Lock::VaultDrill;
        v.hinge = g.P(vc - vr - 0.05f, vw0 - 0.3f, vy);
        v.along = g.dir(1, 0);
        v.outward = g.dir(0, -1);
        v.width = 2.0f * vr + 0.25f;
        v.height = 2.0f * vr + 0.25f;
        v.thickness = 0.55f;
        v.color = {0.7f, 0.71f, 0.73f};
        v.autoOpen = false;
        g.d.doors.push_back(v);
    }
    g.spot(SpotKind::VaultDoor, vc + 1.6f, vw0 - 1.3f, 0.0f, 1.6f);

    // Inside the vault: walls of safe-deposit boxes, carts of cash.
    g.floor(g.inner, t, W - t, vw1, vaultEnd, 0.03f, tinted(f.concrete, {0.7f, 0.7f, 0.72f}));
    g.wall(g.shell, true, vaultEnd, vaultEnd + 0.3f, t, W - t, 0.0f, 3.4f, {}, vaultConcreteIn, f.plaster, false);
    g.room(t, W - t, vw1, vaultEnd, 0.0f, 3.4f);
    g.light(W * 0.5f, (vw1 + vaultEnd) * 0.5f, 3.4f, 2.4f, 0.25f);
    for (float y = 0.2f; y < 2.6f; y += 1.2f) {
        g.art(g.inner, ArtId::DepositBoxes, t + 0.01f, (vw1 + vaultEnd) * 0.5f - 1.2f, y + 0.6f, 1.2f, 1, 0);
        g.art(g.inner, ArtId::DepositBoxes, t + 0.01f, (vw1 + vaultEnd) * 0.5f + 0.0f, y + 0.6f, 1.2f, 1, 0);
        g.art(g.inner, ArtId::DepositBoxes, W - t - 0.01f, (vw1 + vaultEnd) * 0.5f - 1.2f, y + 0.6f, 1.2f, -1, 0);
        g.art(g.inner, ArtId::DepositBoxes, W - t - 0.01f, (vw1 + vaultEnd) * 0.5f + 0.0f, y + 0.6f, 1.2f, -1, 0);
        g.art(g.inner, ArtId::DepositBoxes, W * 0.5f - 0.6f, vaultEnd - 0.01f, y + 0.6f, 1.2f, 0, -1);
        g.art(g.inner, ArtId::DepositBoxes, W * 0.5f + 0.6f, vaultEnd - 0.01f, y + 0.6f, 1.2f, 0, -1);
    }
    const ArtRef& cashTop = placeArt(ArtId::CashTop);
    (void)cashTop;
    for (int k = 0; k < 4; ++k) {
        const float cu = W * 0.5f - 2.4f + float(k) * 1.6f, cvv = (vw1 + vaultEnd) * 0.5f + (k % 2 ? 0.5f : -0.5f);
        // A steel cart...
        g.box(g.inner, cu - 0.4f, cu + 0.4f, cvv - 0.3f, cvv + 0.3f, 0.35f, 0.4f, f.steel);
        g.box(g.inner, cu - 0.4f, cu + 0.4f, cvv - 0.3f, cvv + 0.3f, 0.95f, 1.0f, f.steel);
        for (float a : {-0.37f, 0.37f})
            for (float b : {-0.27f, 0.27f})
                g.box(g.inner, cu + a - 0.02f, cu + a + 0.02f, cvv + b - 0.02f, cvv + b + 0.02f, 0.08f, 1.0f, f.steel);
        // ...stacked with bricks of hundreds.
        for (float y : {0.4f, 1.0f})
            for (int r = 0; r < 3; ++r)
                for (int c = 0; c < 2; ++c) {
                    const float bu = cu - 0.33f + float(r) * 0.22f, bv = cvv - 0.25f + float(c) * 0.26f;
                    g.box(g.inner, bu, bu + 0.2f, bv, bv + 0.22f, y, y + 0.16f, {-1, {0.62f, 0.7f, 0.6f}, Material::Interior});
                    g.art(g.inner, ArtId::CashBand, bu + 0.1f, bv - 0.001f, y + 0.08f, 0.15f, 0, -1, Material::Interior, 0.2f);
                }
        g.spot(SpotKind::CashCart, cu, cvv - 0.8f, 0.0f, 1.0f, k);
    }

    g.d.entrance = g.P(W * 0.5f, -2.6f, 0.0f);
    g.d.entranceYaw = g.yawFacing(0, 1);
    g.d.inside = g.P(W * 0.5f, 2.0f, 0.0f);
    g.box(g.far, 0.0f, W, 0.0f, D, 0.0f, hallTop + 0.6f + 3.0f * 3.6f + 0.9f, stone);
    (void)rng;
}

// Steps up to a door: n risers from y0 to y1, running from v = va (bottom) to vb, between u0 and u1.
void steps(Designer& g, MeshBuilder& mb, float u0, float u1, float va, float vb, float y0, float y1, int n, const Style& s)
{
    for (int k = 0; k < n; ++k) {
        const float y = y0 + (y1 - y0) * float(k + 1) / float(n);
        const float v = va + (vb - va) * float(k) / float(n);
        g.box(mb, u0, u1, std::min(v, vb), std::max(v, vb), y0, y, s);
    }
}

// A cast-iron radiator under a window.
void radiator(Designer& g, float u0, float u1, float v, float y, float dv)
{
    const Style iron{-1, {0.85f, 0.84f, 0.8f}, Material::Interior};
    for (float u = u0; u < u1; u += 0.07f)
        g.box(g.inner, u, u + 0.05f, std::min(v, v + dv * 0.18f), std::max(v, v + dv * 0.18f), y + 0.08f, y + 0.68f, iron);
    g.box(g.inner, u0, u1, std::min(v, v + dv * 0.18f), std::max(v, v + dv * 0.18f), y + 0.12f, y + 0.16f, iron);
}

// A fitted kitchen along one wall: cabinets, a counter, sink, stove, fridge, wall cabinets.
void kitchenRun(Designer& g, const Finishes& f, bool alongU, float wallF, float dirIn, float a0, float a1, float y)
{
    const float depth = 0.62f;
    const float f0 = std::min(wallF, wallF + dirIn * depth), f1 = std::max(wallF, wallF + dirIn * depth);
    auto box = [&](float ra0, float ra1, float rf0, float rf1, float y0, float y1, const Style& s) {
        if (alongU)
            g.box(g.inner, ra0, ra1, rf0, rf1, y0, y1, s);
        else
            g.box(g.inner, rf0, rf1, ra0, ra1, y0, y1, s);
    };
    const Style fridge{-1, {0.8f, 0.81f, 0.82f}, Material::Metal};
    const float fridgeA = a1 - 0.8f;
    box(fridgeA, a1 - 0.05f, f0, f1, y, y + 1.85f, fridge);
    box(fridgeA + 0.05f, fridgeA + 0.08f, dirIn > 0 ? f1 : f0 - 0.02f, dirIn > 0 ? f1 + 0.02f : f0, y + 0.9f, y + 1.6f, f.chrome);
    // Base cabinets with door lines, a counter on top.
    box(a0, fridgeA - 0.05f, f0, f1, y + 0.1f, y + 0.88f, f.kitchenWood);
    box(a0, fridgeA - 0.05f, dirIn > 0 ? f0 + 0.05f : f0, dirIn > 0 ? f1 - 0.05f : f1 - 0.05f, y, y + 0.1f, f.blackMetal);
    for (float a = a0 + 0.6f; a < fridgeA - 0.1f; a += 0.6f)
        box(a - 0.005f, a + 0.005f, dirIn > 0 ? f1 : f0 - 0.004f, dirIn > 0 ? f1 + 0.004f : f0, y + 0.12f, y + 0.86f, f.blackMetal);
    box(a0 - 0.02f, fridgeA - 0.03f, std::min(f0, f1) - 0.02f, std::max(f0, f1) + 0.02f, y + 0.88f, y + 0.92f, f.granite);
    // Sink (a dark recess and a tap) and a four-burner stove.
    const float sinkA = a0 + (fridgeA - a0) * 0.3f, stoveA = a0 + (fridgeA - a0) * 0.72f;
    const float mid = (f0 + f1) * 0.5f;
    box(sinkA - 0.35f, sinkA + 0.35f, mid - 0.2f, mid + 0.2f, y + 0.91f, y + 0.925f, f.chrome);
    box(sinkA - 0.02f, sinkA + 0.02f, dirIn > 0 ? f0 + 0.05f : f1 - 0.09f, dirIn > 0 ? f0 + 0.09f : f1 - 0.05f, y + 0.92f, y + 1.2f, f.chrome);
    box(stoveA - 0.38f, stoveA + 0.38f, f0 + 0.02f, f1 - 0.02f, y + 0.9f, y + 0.94f, f.blackMetal);
    for (int k = 0; k < 4; ++k) {
        const float ba = stoveA + (k % 2 ? 0.18f : -0.18f), bf = mid + (k / 2 ? 0.14f : -0.14f);
        if (alongU)
            g.inner.cylinder(g.P(ba, bf, y + 0.94f), 0.09f, 0.015f, {0.15f, 0.15f, 0.15f}, Material::Plain, 12);
        else
            g.inner.cylinder(g.P(bf, ba, y + 0.94f), 0.09f, 0.015f, {0.15f, 0.15f, 0.15f}, Material::Plain, 12);
    }
    // Wall cabinets over the counter (not over the stove: a hood there).
    const float w0 = std::min(wallF, wallF + dirIn * 0.35f), w1 = std::max(wallF, wallF + dirIn * 0.35f);
    box(a0, stoveA - 0.45f, w0, w1, y + 1.45f, y + 2.2f, f.kitchenWood);
    box(stoveA + 0.45f, fridgeA - 0.05f, w0, w1, y + 1.45f, y + 2.2f, f.kitchenWood);
    box(stoveA - 0.42f, stoveA + 0.42f, w0, w1, y + 1.65f, y + 1.85f, f.steel);
    // Backsplash tile.
    const Style splash = tinted(f.bigTile, {1.3f, 1.3f, 1.3f});
    box(a0, fridgeA - 0.05f, dirIn > 0 ? wallF : wallF - 0.01f, dirIn > 0 ? wallF + 0.01f : wallF, y + 0.92f, y + 1.45f, splash);
}

// A bathroom: tub, toilet, vanity, mirror, tiled walls.
void bathroom(Designer& g, const Finishes& f, float u0, float u1, float v0, float v1, float y)
{
    const Style porcelain{-1, {0.95f, 0.95f, 0.93f}, Material::Interior};
    const Style tile = tinted(f.bigTile, {1.3f, 1.3f, 1.3f});
    g.floor(g.inner, u0, u1, v0, v1, y + 0.025f, tinted(f.bigTile, {1.0f, 1.0f, 1.0f}));
    g.box(g.inner, u0, u1, v1 - 0.02f, v1, y, y + 1.5f, tile);
    g.box(g.inner, u1 - 0.02f, u1, v0, v1, y, y + 1.5f, tile);
    // Tub along the back wall.
    g.box(g.inner, u0 + 0.05f, std::min(u1 - 0.05f, u0 + 1.75f), v1 - 0.78f, v1 - 0.02f, y, y + 0.55f, porcelain);
    g.box(g.inner, u0 + 0.12f, std::min(u1 - 0.12f, u0 + 1.68f), v1 - 0.7f, v1 - 0.1f, y + 0.55f, y + 0.56f, {-1, {0.75f, 0.8f, 0.82f}, Material::Interior});
    // Toilet.
    const float tu = u1 - 0.45f, tv = v0 + 0.9f;
    g.box(g.inner, tu - 0.2f, tu + 0.2f, tv - 0.25f, tv + 0.25f, y, y + 0.4f, porcelain);
    g.box(g.inner, tu - 0.05f, tu + 0.35f, tv - 0.22f, tv + 0.22f, y + 0.4f, y + 0.8f, porcelain);
    g.box(g.inner, tu - 0.22f, tu + 0.22f, tv - 0.27f, tv + 0.27f, y + 0.4f, y + 0.43f, porcelain);
    // Vanity and mirror.
    const float vv = v0 + 1.9f;
    if (vv + 0.5f < v1 - 0.8f) {
        g.box(g.inner, u1 - 0.55f, u1 - 0.02f, vv - 0.4f, vv + 0.4f, y, y + 0.85f, f.kitchenWood);
        g.box(g.inner, u1 - 0.57f, u1 - 0.02f, vv - 0.42f, vv + 0.42f, y + 0.85f, y + 0.89f, porcelain);
        g.box(g.inner, u1 - 0.03f, u1 - 0.02f, vv - 0.35f, vv + 0.35f, y + 1.15f, y + 1.85f, {-1, {0.85f, 0.88f, 0.9f}, Material::Metal});
    }
}

// ---- Mill Ave Two-Flat (the 2nd floor apartment) -------------------------------
void designTwoFlat(Designer& g, const Finishes& f, uint64_t seed)
{
    const float W = g.W, D = g.D;
    const float bu0 = 0.8f, bw = std::min(8.6f, W - 4.2f), bu1 = bu0 + bw;
    const float bv0 = 4.0f, bd = std::min(16.0f, D - 11.0f), bv1 = bv0 + bd;
    const float t = 0.35f;
    const float f1 = 1.0f, f2 = 4.1f, top = 7.0f; // floor levels: 1st, 2nd, and the 2nd's ceiling
    const Style brick = f.brick, stone = f.limestone;
    const Style frameStyle{-1, {0.93f, 0.92f, 0.88f}, Material::Plain};
    Random rng(seed);

    // --- The lot: lawn, a walk to the stoop, a driveway down the side to the parking pad.
    const float dr0 = bu1 + 0.6f, dr1 = W - 0.4f;
    g.floor(g.shell, 0.0f, W, 0.0f, D, 0.035f, f.grass);
    g.floor(g.shell, bu0 + 1.0f, bu0 + 2.4f, 0.0f, bv0, 0.05f, f.sidewalk);
    g.floor(g.shell, dr0, dr1, 0.0f, D - 0.5f, 0.06f, f.sidewalk);
    const float padV0 = bv1 + 1.0f, padV1 = std::min(D - 0.5f, padV0 + 6.2f);
    g.floor(g.shell, bu1 - 2.0f, dr1, padV0, padV1, 0.065f, tinted(f.concrete, {0.85f, 0.85f, 0.85f}));
    g.spot(SpotKind::GarageBay, (bu1 - 2.0f + dr1) * 0.5f, (padV0 + padV1) * 0.5f, 0.0f, 2.2f, 0, 0, 1);
    // A sign on a post at the pad.
    g.box(g.shell, dr1 - 0.1f, dr1 - 0.04f, padV1 - 0.2f, padV1 - 0.14f, 0.0f, 1.9f, f.blackMetal);
    g.art(g.shell, ArtId::ReservedUnit2, dr1 - 0.07f, padV1 - 0.21f, 1.5f, 0.45f, 0, -1);
    // Kerb ramp for the driveway (the street side of the sidewalk).
    {
        const float kerbV = -4.25f; // the block's edge: sidewalk (4 m) + the lot gap
        const Style ramp = f.sidewalk;
        Designer::quadFacing(g.shell, g.P(dr0, kerbV - 0.9f, -0.18f + 0.01f), g.P(dr1, kerbV - 0.9f, -0.18f + 0.01f),
                             g.P(dr1, kerbV, 0.0f), g.P(dr0, kerbV, 0.0f), {0, 1, 0}, ramp);
        g.floor(g.shell, dr0, dr1, kerbV, 0.0f, 0.015f, ramp);
    }

    // --- The building: limestone front, brick sides, flat roof with a cornice.
    const float doorU = bu0 + 1.2f, doorW = 1.0f;
    std::vector<Opening> frontOps = {{doorU, doorU + doorW, f1, f1 + 2.3f}};
    const float winW = 1.1f;
    const float winUs[] = {bu0 + 3.3f, bu0 + 5.0f, bu0 + 6.7f};
    for (float wu : winUs)
        if (wu + winW < bu1 - 0.3f) {
            frontOps.push_back({wu, wu + winW, f1 + 0.85f, f1 + 2.55f});
            frontOps.push_back({wu, wu + winW, f2 + 0.85f, f2 + 2.55f});
        }
    frontOps.push_back({doorU, doorU + doorW, f2 + 0.85f, f2 + 2.55f});
    g.wall(g.shell, true, bv0, bv0 + t, bu0, bu1, 0.0f, top + 0.4f, frontOps, stone, f.plaster);
    for (float wu : winUs)
        if (wu + winW < bu1 - 0.3f) {
            g.fakeWindow(true, bv0 + 0.12f, -1.0f, wu, wu + winW, f1 + 0.85f, f1 + 2.55f, hashOf(seed, 1, int(wu * 10)), frameStyle);
            g.window(true, bv0, bv0 + t, wu, wu + winW, f2 + 0.85f, f2 + 2.55f, frameStyle, stone, 0, true);
        }
    g.window(true, bv0, bv0 + t, doorU, doorU + doorW, f2 + 0.85f, f2 + 2.55f, frameStyle, stone, 0, true);
    // Cornice and the stone band between the floors.
    g.box(g.shell, bu0 - 0.15f, bu1 + 0.15f, bv0 - 0.45f, bv0 + 0.2f, top + 0.4f, top + 0.75f, tinted(stone, {1.1f, 1.08f, 1.02f}));
    g.box(g.shell, bu0 - 0.05f, bu1 + 0.05f, bv0 - 0.1f, bv0, f2 - 0.2f, f2, stone);
    // Side and back walls.
    std::vector<Opening> sideOps;
    const float kitchenV0 = bv0 + bd * 0.52f;
    for (float wv : {bv0 + 2.5f, kitchenV0 + 1.0f, bv1 - 2.4f})
        sideOps.push_back({wv, wv + 1.0f, f2 + 0.9f, f2 + 2.4f});
    g.wall(g.shell, false, bu1 - t, bu1, bv0 + t, bv1, 0.0f, top + 0.4f, sideOps, f.plaster, brick);
    for (const Opening& o : sideOps)
        g.window(false, bu1, bu1 - t, o.a0, o.a1, o.y0, o.y1, frameStyle, stone);
    for (float wv : {bv0 + 2.5f, bv1 - 2.4f})
        g.fakeWindow(false, bu1 - 0.12f, 1.0f, wv, wv + 1.0f, f1 + 0.9f, f1 + 2.4f, hashOf(seed, 2, int(wv)), frameStyle);
    g.wall(g.shell, false, bu0, bu0 + t, bv0 + t, bv1, 0.0f, top + 0.4f, {}, brick, f.plaster);
    const float backWinU = bu0 + bw * 0.5f;
    g.wall(g.shell, true, bv1 - t, bv1, bu0 + t, bu1 - t, 0.0f, top + 0.4f, {{backWinU, backWinU + 1.0f, f2 + 0.9f, f2 + 2.4f}}, f.plaster, brick);
    g.window(true, bv1, bv1 - t, backWinU, backWinU + 1.0f, f2 + 0.9f, f2 + 2.4f, frameStyle, stone);
    g.fakeWindow(true, bv1 - 0.12f, 1.0f, backWinU, backWinU + 1.0f, f1 + 0.9f, f1 + 2.4f, hashOf(seed, 3), frameStyle);
    flatRoof(g, bu0, bu1, bv0, bv1, top + 0.4f, 0.4f, brick, f, false);
    // Raised basement: the lower front, and a dark 1st floor behind its windows.
    g.box(g.shell, bu0 + t, bu1 - t, bv0 + t, bv1 - t, 0.0f, f1, tinted(f.concrete, {0.5f, 0.5f, 0.5f}));
    // Front stoop: stone steps and an iron rail.
    steps(g, g.shell, doorU - 0.2f, doorU + doorW + 0.2f, bv0 - 1.45f, bv0, 0.0f, f1, 5, stone);
    g.box(g.shell, doorU - 0.2f, doorU + doorW + 0.2f, bv0 - 0.3f, bv0, 0.0f, f1, stone);
    for (float ru : {doorU - 0.25f, doorU + doorW + 0.2f})
        for (int k = 0; k <= 5; ++k) {
            const float v = bv0 - 1.45f + 1.45f * float(k) / 5.0f, y = f1 * float(k) / 5.0f;
            g.box(g.shell, ru, ru + 0.04f, v, v + 0.04f, y, y + 0.95f, f.blackMetal);
        }
    g.art(g.shell, ArtId::HouseNumber, doorU + doorW + 0.55f, bv0 - 0.01f, f1 + 2.0f, 0.18f, 0, -1);
    g.d.saleSign = g.P(W - 1.5f, 1.6f, 0.0f);
    g.d.saleSignYaw = g.yawFacing(0, -1);
    g.spot(SpotKind::BuyHome, doorU + doorW * 0.5f, bv0 - 0.6f, f1, 1.6f);

    // --- Front door into the stair hall; the 1st floor flat's door (locked) on the right.
    const float hall0 = bu0 + t, hall1 = bu0 + 1.6f + t;
    g.door(true, doorU, bv0 + t * 0.5f, f1, doorW, 2.25f, 1.0f, DoorSpec::Lock::UntilOwned, {-1, {0.32f, 0.12f, 0.08f}, Material::Interior});
    const float stairV0 = bv0 + t + 1.3f, rise = (f2 - f1) / 15.0f, run = 0.27f;
    const float stairV1 = stairV0 + 15.0f * run;
    g.floor(g.shell, hall0, hall1, bv0 + t, stairV1 + 1.3f, f1 + 0.02f, f.plank);
    for (int k = 0; k < 15; ++k) {
        const float v = stairV0 + float(k) * run;
        g.box(g.shell, hall0, hall1, v, v + run, f1, f1 + rise * float(k + 1), f.plank);
    }
    g.floor(g.shell, hall0, hall1, stairV1, stairV1 + 1.3f, f2 + 0.02f, f.plank); // the landing
    g.box(g.shell, hall0, hall1, stairV1, stairV1 + 1.3f, f1, f2, tinted(f.plaster, {1.0f, 0.98f, 0.95f}));
    // Hall walls: the right side of the stairs, with the 1st floor flat's door down at the bottom.
    g.wall(g.shell, false, hall1, hall1 + 0.12f, bv0 + t, stairV1 + 1.3f, f1, top,
           {{bv0 + t + 0.15f, bv0 + t + 1.1f, f1, f1 + 2.1f}, {stairV1 + 0.15f, stairV1 + 1.1f, f2, f2 + 2.1f}}, f.cream, f.beige);
    g.door(false, bv0 + t + 0.15f, hall1 + 0.06f, f1, 0.95f, 2.05f, 1.0f, DoorSpec::Lock::Always, {-1, {0.32f, 0.12f, 0.08f}, Material::Interior});
    g.door(false, stairV1 + 0.15f, hall1 + 0.06f, f2, 0.95f, 2.05f, 1.0f, DoorSpec::Lock::UntilOwned, {-1, {0.32f, 0.12f, 0.08f}, Material::Interior});
    g.wall(g.shell, true, stairV1 + 1.3f, stairV1 + 1.42f, hall0, hall1, f1, top, {}, f.cream, f.beige, false);
    g.ceiling(g.shell, hall0, hall1, bv0 + t, stairV1 + 1.3f, top, f.white);
    g.room(hall0, hall1 + 0.1f, bv0 + t, stairV1 + 1.3f, f1, top);
    g.light((hall0 + hall1) * 0.5f, bv0 + t + 0.8f, top, 0.35f, 0.35f);
    g.light((hall0 + hall1) * 0.5f, stairV1 + 0.6f, top, 0.35f, 0.35f);
    // Handrail up the stairs.
    for (int k = 0; k <= 15; k += 3) {
        const float v = stairV0 + float(k) * run, y = f1 + rise * float(k);
        g.box(g.inner, hall1 - 0.08f, hall1 - 0.04f, v, v + 0.04f, y, y + 0.9f, f.darkWood);
    }

    // --- The apartment (2nd floor): living room at the front, kitchen and dining
    // in the middle, bedroom and bath at the back.
    const float a0 = hall1 + 0.12f, a1 = bu1 - t, av0 = bv0 + t, av1 = bv1 - t;
    g.floor(g.shell, a0, a1, av0, av1, f2 + 0.02f, f.parquet);
    g.floor(g.shell, bu0 + t, hall0 + 0.01f, stairV1 + 1.42f, av1, f2 + 0.02f, f.parquet);
    g.ceiling(g.shell, bu0 + t, a1, av0, av1, top, f.white);
    g.box(g.shell, bu0 + t, a1, av0, av1, f1 + 0.02f, f2, tinted(f.concrete, {0.4f, 0.4f, 0.4f})); // the 1st floor (not entered)
    // Crown moulding and baseboards all round.
    g.box(g.inner, a0, a1, av0, av0 + 0.03f, f2, f2 + 0.12f, f.white);
    g.box(g.inner, a0, a1, av0, av0 + 0.06f, top - 0.1f, top, f.white);
    const float livingEnd = std::min(stairV1 + 1.4f, av0 + 5.6f);
    const float diningEnd = kitchenV0 + 3.4f;
    // Living / dining wall with a wide cased opening; kitchen and back rooms.
    g.wall(g.shell, true, livingEnd, livingEnd + 0.12f, a0, a1, f2, top, {{a0 + 1.0f, a1 - 1.0f, f2, f2 + 2.3f}}, f.beige, f.beige, false);
    const float bedU1 = a0 + (a1 - a0) * 0.58f;
    g.wall(g.shell, true, diningEnd, diningEnd + 0.12f, bu0 + t, a1, f2, top,
           {{bu0 + t + 1.0f, bu0 + t + 1.9f, f2, f2 + 2.1f}, {bedU1 + 0.4f, bedU1 + 1.3f, f2, f2 + 2.1f}}, f.beige, f.beige, false);
    g.wall(g.shell, false, bedU1, bedU1 + 0.12f, diningEnd + 0.12f, av1, f2, top, {}, f.beige, tinted(f.bigTile, {1.3f, 1.3f, 1.3f}), false);
    g.room(bu0 + t, a1, av0, av1, f2, top);
    // Rooms' lights: a pendant over the dining table, flush lights elsewhere.
    g.light((a0 + a1) * 0.5f, (av0 + livingEnd) * 0.5f, top, 0.45f, 0.45f);
    g.light((bu0 + t + bedU1) * 0.5f, (diningEnd + av1) * 0.5f, top, 0.45f, 0.45f);
    g.light((bedU1 + a1) * 0.5f, (diningEnd + av1) * 0.5f, top, 0.3f, 0.3f);
    g.light(a1 - 1.2f, (livingEnd + diningEnd) * 0.5f, top, 0.9f, 0.3f);
    g.hang(FurnitureId::CeilingLamp, (bu0 + t + a1) * 0.5f - 0.8f, (livingEnd + diningEnd) * 0.5f, top, 0.95f);
    // Radiators under the windows, the TV on the wall.
    for (float wu : winUs)
        if (wu + winW < bu1 - 0.3f)
            radiator(g, wu + 0.1f, wu + winW - 0.1f, av0 + 0.02f, f2, 1.0f);
    {
        const float tvU = a0 + 0.06f, tvV = (av0 + livingEnd) * 0.5f + 0.4f;
        g.box(g.inner, tvU, tvU + 0.06f, tvV - 0.65f, tvV + 0.65f, f2 + 1.0f, f2 + 1.75f, f.blackMetal);
        g.art(g.inner, ArtId::TvPicture, tvU + 0.061f, tvV, f2 + 1.375f, 0.7f, 1, 0, Material::Sign, 1.24f);
        g.box(g.inner, tvU, tvU + 0.45f, tvV - 0.9f, tvV + 0.9f, f2, f2 + 0.5f, f.darkWood);
    }
    g.art(g.inner, ArtId::PaintingA, a1 - 0.02f, (av0 + livingEnd) * 0.5f, f2 + 1.6f, 0.8f, -1, 0);
    g.art(g.inner, ArtId::Calendar, a1 - 0.02f, kitchenV0 + 0.4f, f2 + 1.6f, 0.4f, -1, 0);
    // Kitchen run along the right (driveway) wall.
    kitchenRun(g, f, false, a1, -1.0f, livingEnd + 0.3f, diningEnd - 0.1f, f2);
    // Bathroom at the back right, bedroom at the back left.
    bathroom(g, f, bedU1 + 0.12f, a1, diningEnd + 0.12f, av1, f2);
    g.art(g.inner, ArtId::PaintingB, bu0 + t + 0.02f, (diningEnd + av1) * 0.5f, f2 + 1.6f, 0.7f, 1, 0);
    g.spot(SpotKind::SaveBed, (bu0 + t + bedU1) * 0.5f, (diningEnd + av1) * 0.5f, f2, 1.8f);
    g.spot(SpotKind::Decorate, (a0 + a1) * 0.5f, (av0 + livingEnd) * 0.5f, f2, 2.5f);

    // Where furniture can go, and what's in it when you move in.
    g.floorArea(a0 + 0.1f, a1 - 0.1f, av0 + 0.1f, livingEnd - 0.1f, f2 + 0.02f, top);
    g.floorArea(bu0 + t + 0.1f, a1 - 0.75f, livingEnd + 0.2f, diningEnd - 0.1f, f2 + 0.02f, top);
    g.floorArea(bu0 + t + 0.1f, bedU1 - 0.1f, diningEnd + 0.2f, av1 - 0.1f, f2 + 0.02f, top);
    auto& s = g.d.starterFurniture;
    g.fit(FurnitureId::Sofa, a1 - 0.45f, (av0 + livingEnd) * 0.5f + 0.4f, f2, -1, 0, &s);
    g.fit(FurnitureId::CoffeeTable, a0 + (a1 - a0) * 0.55f, (av0 + livingEnd) * 0.5f + 0.4f, f2, 0, 1, &s);
    g.fit(FurnitureId::ArmChair, a0 + 1.5f, av0 + 0.9f, f2, 0, 1, &s);
    g.fit(FurnitureId::PlantFern, a1 - 0.5f, av0 + 0.5f, f2, 0, 1, &s);
    g.fit(FurnitureId::RoundTable, (bu0 + t + a1) * 0.5f - 0.8f, (livingEnd + diningEnd) * 0.5f, f2, 0, 1, &s);
    g.fit(FurnitureId::WoodenChair, (bu0 + t + a1) * 0.5f - 1.6f, (livingEnd + diningEnd) * 0.5f, f2, 1, 0, &s);
    g.fit(FurnitureId::WoodenChair, (bu0 + t + a1) * 0.5f, (livingEnd + diningEnd) * 0.5f, f2, -1, 0, &s);
    g.fit(FurnitureId::Bed, (bu0 + t + bedU1) * 0.5f, av1 - 1.1f, f2, 0, -1, &s);
    g.fit(FurnitureId::Nightstand, bu0 + t + 0.4f, av1 - 0.3f, f2, 0, -1, &s);
    g.fit(FurnitureId::Dresser, bedU1 - 0.35f, diningEnd + 1.2f, f2, -1, 0, &s);
    (void)rng;

    g.d.entrance = g.P(doorU + doorW * 0.5f, -2.0f, 0.0f);
    g.d.entranceYaw = g.yawFacing(0, 1);
    g.d.inside = g.P((a0 + a1) * 0.5f, (av0 + livingEnd) * 0.5f, f2);
    g.box(g.far, bu0, bu1, bv0, bv1, 0.0f, top + 0.8f, brick);
}

// A hip roof over a rectangle: four sloping planes up to a short ridge.
void hipRoof(Designer& g, float u0, float u1, float v0, float v1, float y, float rise, const Style& s)
{
    const float o = 0.45f;
    u0 -= o; u1 += o; v0 -= o; v1 += o;
    const float inset = std::min(u1 - u0, v1 - v0) * 0.5f;
    const bool alongV = (v1 - v0) > (u1 - u0);
    const glm::vec3 r0 = alongV ? g.P((u0 + u1) * 0.5f, v0 + inset, y + rise) : g.P(u0 + inset, (v0 + v1) * 0.5f, y + rise);
    const glm::vec3 r1 = alongV ? g.P((u0 + u1) * 0.5f, v1 - inset, y + rise) : g.P(u1 - inset, (v0 + v1) * 0.5f, y + rise);
    const glm::vec3 c00 = g.P(u0, v0, y), c10 = g.P(u1, v0, y), c11 = g.P(u1, v1, y), c01 = g.P(u0, v1, y);
    g.shell.texture = s.tex;
    auto up = [](glm::vec3 a, glm::vec3 b, glm::vec3 c) {
        const glm::vec3 n = glm::cross(b - a, c - a);
        return n.y >= 0.0f;
    };
    auto tri = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c) {
        if (!up(a, b, c))
            std::swap(b, c);
        g.shell.triangle(a, b, c, s.color, s.mat);
        g.shell.triangle(a, c, b, s.color * 0.6f, s.mat); // the underside (eaves)
    };
    auto quad = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d) {
        tri(a, b, c);
        tri(a, c, d);
    };
    if (alongV) {
        tri(c00, c10, r0);
        tri(c11, c01, r1);
        quad(c10, c11, r1, r0);
        quad(c01, c00, r0, r1);
    } else {
        tri(c00, r0, c01);
        tri(c10, c11, r1);
        quad(c00, c10, r1, r0);
        quad(c11, c01, r0, r1);
    }
    g.shell.texture = -1;
}

// ---- Lorrance Ave Bungalow ------------------------------------------------------
void designBungalow(Designer& g, const Finishes& f, uint64_t seed)
{
    const float W = g.W, D = g.D;
    const float hu0 = 0.8f, hw = std::min(10.4f, W - 4.9f), hu1 = hu0 + hw;
    const float hv0 = 6.0f, hd = std::clamp(D - 15.2f, 10.0f, 14.5f), hv1 = hv0 + hd;
    const float t = 0.35f, fl = 0.9f, top = fl + 2.75f;
    const float dr0 = hu1 + 0.5f, dr1 = W - 0.6f;
    const float gw = 6.4f, gd = 6.6f, gu1 = W - 0.6f, gu0 = gu1 - gw, gv1 = D - 0.6f, gv0 = gv1 - gd;
    const Style brick = f.brick, stone = f.limestone;
    const Style frameStyle{-1, {0.95f, 0.95f, 0.93f}, Material::Plain};
    Random rng(seed);

    // --- Lot: lawn, front walk, driveway to the garage, kerb ramp.
    g.floor(g.shell, 0.0f, W, 0.0f, D, 0.035f, f.grass);
    const float doorU = hu0 + 1.4f, doorW = 1.0f;
    g.floor(g.shell, doorU - 0.2f, doorU + doorW + 0.2f, 0.0f, hv0 - 1.4f, 0.05f, f.sidewalk);
    g.floor(g.shell, dr0, dr1, 0.0f, gv0, 0.06f, f.sidewalk);
    g.floor(g.shell, gu0, gu1, gv0 - 1.5f, gv0, 0.065f, f.sidewalk);
    {
        const float kerbV = -6.5f; // sidewalk (4 m) + the wide gap between houses
        Designer::quadFacing(g.shell, g.P(dr0, kerbV - 0.9f, -0.17f), g.P(dr1, kerbV - 0.9f, -0.17f), g.P(dr1, kerbV, 0.0f),
                             g.P(dr0, kerbV, 0.0f), {0, 1, 0}, f.sidewalk);
        g.floor(g.shell, dr0, dr1, kerbV, 0.0f, 0.015f, f.sidewalk);
    }
    // Hedges along the front of the house.
    for (float u = hu0 + 0.3f; u < hu1 - 0.3f; u += 0.9f)
        if (u + 0.8f < doorU - 0.3f || u > doorU + doorW + 0.3f)
            g.shell.ellipsoid(g.P(u + 0.4f, hv0 - 0.6f, 0.45f), {0.5f, 0.5f, 0.45f}, {0.22f, 0.36f, 0.15f}, Material::Foliage, 10, 6);

    // --- The house: red brick on a raised floor, limestone trim, hip roof.
    std::vector<Opening> front = {{doorU, doorU + doorW, fl, fl + 2.15f}};
    const float lw0 = doorU + doorW + 0.7f;
    const float lwW = std::min(4.2f, hu1 - 0.6f - lw0);
    front.push_back({lw0, lw0 + lwW, fl + 0.7f, fl + 2.2f});
    g.wall(g.shell, true, hv0, hv0 + t, hu0, hu1, 0.0f, top + 0.15f, front, brick, f.cream);
    g.window(true, hv0, hv0 + t, lw0, lw0 + lwW, fl + 0.7f, fl + 2.2f, frameStyle, stone, 2, true);
    const float kitchenV0 = hv0 + t + 4.8f, bedV0 = kitchenV0 + 3.6f;
    const float splitU = hu0 + hw * 0.52f;
    std::vector<Opening> right = {{hv0 + 1.4f, hv0 + 2.6f, fl + 0.8f, fl + 2.2f},
                                  {kitchenV0 + 0.6f, kitchenV0 + 1.6f, fl, fl + 2.1f},     // side door to the drive
                                  {kitchenV0 + 2.1f, kitchenV0 + 3.1f, fl + 1.0f, fl + 2.1f}};
    if (bedV0 + 1.0f < hv1 - 1.0f)
        right.push_back({bedV0 + 0.6f, bedV0 + 1.4f, fl + 1.2f, fl + 2.0f});
    g.wall(g.shell, false, hu1 - t, hu1, hv0 + t, hv1, 0.0f, top + 0.15f, right, f.cream, brick);
    for (size_t k = 0; k < right.size(); ++k)
        if (k != 1)
            g.window(false, hu1, hu1 - t, right[k].a0, right[k].a1, right[k].y0, right[k].y1, frameStyle, stone, 0);
    std::vector<Opening> left = {{hv0 + 1.6f, hv0 + 3.0f, fl + 0.8f, fl + 2.2f}, {kitchenV0 + 1.0f, kitchenV0 + 2.4f, fl + 0.8f, fl + 2.2f}};
    if (bedV0 + 1.4f < hv1 - 0.5f)
        left.push_back({bedV0 + 0.7f, bedV0 + 1.9f, fl + 0.8f, fl + 2.2f});
    g.wall(g.shell, false, hu0, hu0 + t, hv0 + t, hv1, 0.0f, top + 0.15f, left, brick, f.cream);
    for (const Opening& o : left)
        g.window(false, hu0, hu0 + t, o.a0, o.a1, o.y0, o.y1, frameStyle, stone, 1);
    g.wall(g.shell, true, hv1 - t, hv1, hu0 + t, hu1 - t, 0.0f, top + 0.15f, {{hu0 + 1.5f, hu0 + 2.7f, fl + 0.8f, fl + 2.2f}}, f.cream, brick);
    g.window(true, hv1, hv1 - t, hu0 + 1.5f, hu0 + 2.7f, fl + 0.8f, fl + 2.2f, frameStyle, stone, 1);
    // Limestone water table at floor level, and a band under the eaves.
    g.box(g.shell, hu0 - 0.06f, hu1 + 0.06f, hv0 - 0.06f, hv1 + 0.06f, fl - 0.2f, fl, stone);
    g.box(g.shell, hu0 + t, hu1 - t, hv0 + t, hv1 - t, 0.0f, fl, tinted(f.concrete, {0.5f, 0.5f, 0.5f})); // under the floor
    hipRoof(g, hu0, hu1, hv0, hv1, top + 0.15f, 2.4f, {f.roof.tex >= 0 ? surfaces().asphalt : -1, {0.5f, 0.32f, 0.26f}, Material::Plain});
    g.box(g.shell, hu0 + t, hu1 - t, hv0 + t, hv1 - t, top + 0.12f, top + 0.15f, f.plaster); // attic floor (hides the roof's inside)
    // Chimney.
    g.box(g.shell, hu0 + 0.6f, hu0 + 1.3f, hv0 + hd * 0.55f, hv0 + hd * 0.55f + 0.7f, top, top + 3.3f, brick);
    // Front steps and the side steps down to the drive.
    steps(g, g.shell, doorU - 0.3f, doorU + doorW + 0.3f, hv0 - 1.2f, hv0, 0.0f, fl, 4, stone);
    g.box(g.shell, doorU - 0.3f, doorU + doorW + 0.3f, hv0 - 0.3f, hv0, 0.0f, fl, stone);
    {
        const float sv0 = right[1].a0 - 0.1f, sv1 = right[1].a1 + 0.1f;
        for (int k = 0; k < 4; ++k) {
            const float y = fl * float(4 - k) / 4.0f;
            g.box(g.shell, hu1, hu1 + 0.3f * float(k + 1), sv0, sv1, 0.0f, y, stone);
        }
    }
    g.art(g.shell, ArtId::HouseNumber, doorU - 0.5f, hv0 - 0.01f, fl + 1.8f, 0.17f, 0, -1);
    g.d.saleSign = g.P(hu0 + hw * 0.7f, 2.2f, 0.0f);
    g.d.saleSignYaw = g.yawFacing(0, -1);
    g.spot(SpotKind::BuyHome, doorU + doorW * 0.5f, hv0 - 0.55f, fl, 1.6f);
    g.door(true, doorU, hv0 + t * 0.5f, fl, doorW, 2.1f, 1.0f, DoorSpec::Lock::UntilOwned, {-1, {0.35f, 0.2f, 0.1f}, Material::Interior});
    g.door(false, right[1].a0, hu1 - t * 0.5f, fl, right[1].a1 - right[1].a0, 2.05f, -1.0f, DoorSpec::Lock::UntilOwned,
           {-1, {0.85f, 0.85f, 0.82f}, Material::Interior});

    // --- Inside: oak floors, plaster walls, a living room across the front.
    const float i0 = hu0 + t, i1 = hu1 - t, iv0 = hv0 + t, iv1 = hv1 - t;
    g.floor(g.shell, i0, i1, iv0, iv1, fl + 0.02f, f.plank);
    g.ceiling(g.shell, i0, i1, iv0, iv1, top, f.white);
    g.box(g.inner, i0, i1, iv0, iv0 + 0.025f, fl, fl + 0.12f, f.white);
    g.room(i0, i1, iv0, iv1, fl, top);
    g.wall(g.shell, true, kitchenV0, kitchenV0 + 0.12f, i0, i1, fl, top, {{i0 + 0.9f, i0 + 2.4f, fl, fl + 2.2f}, {splitU + 0.6f, splitU + 1.5f, fl, fl + 2.1f}},
           f.beige, f.beige, false);
    g.wall(g.shell, false, splitU, splitU + 0.12f, kitchenV0 + 0.12f, iv1, fl, top,
           {{kitchenV0 + 2.5f, kitchenV0 + 3.4f, fl, fl + 2.1f}}, f.beige, f.cream, false);
    if (bedV0 + 1.5f < iv1)
        g.wall(g.shell, true, bedV0, bedV0 + 0.12f, i0, splitU, fl, top, {{splitU - 1.3f, splitU - 0.4f, fl, fl + 2.1f}}, f.beige, f.beige, false);
    // Kitchen on the right (drive side), bath behind it if there's room.
    const float kEnd = std::min(iv1, kitchenV0 + 3.6f);
    kitchenRun(g, f, true, kEnd, -1.0f, splitU + 0.25f, i1 - 0.05f, fl);
    if (iv1 - kEnd > 2.2f) {
        g.wall(g.shell, true, kEnd, kEnd + 0.12f, splitU + 0.12f, i1, fl, top, {{splitU + 0.4f, splitU + 1.2f, fl, fl + 2.1f}}, f.cream, f.cream, false);
        bathroom(g, f, splitU + 0.12f, i1, kEnd + 0.12f, iv1, fl);
    }
    radiator(g, lw0 + 0.2f, lw0 + lwW - 0.2f, iv0 + 0.03f, fl, 1.0f);
    {
        const float tvU = i0 + 0.06f, tvV = (iv0 + kitchenV0) * 0.5f;
        g.box(g.inner, tvU, tvU + 0.06f, tvV - 0.65f, tvV + 0.65f, fl + 1.0f, fl + 1.75f, f.blackMetal);
        g.art(g.inner, ArtId::TvPicture, tvU + 0.061f, tvV, fl + 1.375f, 0.7f, 1, 0, Material::Sign, 1.24f);
        g.box(g.inner, tvU, tvU + 0.45f, tvV - 0.9f, tvV + 0.9f, fl, fl + 0.5f, f.darkWood);
    }
    g.art(g.inner, ArtId::PaintingC, (i0 + i1) * 0.5f, kitchenV0 - 0.01f, fl + 1.6f, 0.75f, 0, -1);
    g.art(g.inner, ArtId::PaintingA, i0 + 0.01f, (kitchenV0 + bedV0) * 0.5f, fl + 1.55f, 0.65f, 1, 0);
    g.light((i0 + i1) * 0.5f, (iv0 + kitchenV0) * 0.5f, top, 0.5f, 0.5f);
    g.light((splitU + i1) * 0.5f, (kitchenV0 + kEnd) * 0.5f, top, 0.9f, 0.35f);
    g.light((i0 + splitU) * 0.5f, (bedV0 + iv1) * 0.5f, top, 0.45f, 0.45f);
    g.hang(FurnitureId::Chandelier, (i0 + splitU) * 0.5f, (kitchenV0 + bedV0) * 0.5f, top, 0.8f);
    g.spot(SpotKind::SaveBed, (i0 + splitU) * 0.5f, (bedV0 + iv1) * 0.5f, fl, 1.8f);
    g.spot(SpotKind::Decorate, (i0 + i1) * 0.5f, (iv0 + kitchenV0) * 0.5f, fl, 2.5f);
    g.floorArea(i0 + 0.1f, i1 - 0.1f, iv0 + 0.1f, kitchenV0 - 0.1f, fl + 0.02f, top);
    g.floorArea(i0 + 0.1f, splitU - 0.1f, kitchenV0 + 0.2f, bedV0 - 0.1f, fl + 0.02f, top);
    g.floorArea(i0 + 0.1f, splitU - 0.1f, bedV0 + 0.2f, iv1 - 0.1f, fl + 0.02f, top);
    auto& s = g.d.starterFurniture;
    g.fit(FurnitureId::SofaChesterfield, (i0 + i1) * 0.5f + 0.6f, kitchenV0 - 0.55f, fl, 0, -1, &s);
    g.fit(FurnitureId::CoffeeTable, (i0 + i1) * 0.5f + 0.6f, kitchenV0 - 1.8f, fl, 0, -1, &s);
    g.fit(FurnitureId::LoungeChair, i1 - 0.9f, iv0 + 1.3f, fl, -1, 1, &s);
    g.fit(FurnitureId::Bookshelf, i1 - 0.35f, kitchenV0 - 1.6f, fl, -1, 0, &s);
    g.fit(FurnitureId::PlantCalathea, i0 + 0.45f, iv0 + 0.45f, fl, 1, 0, &s);
    g.fit(FurnitureId::DiningTable, (i0 + splitU) * 0.5f, (kitchenV0 + bedV0) * 0.5f, fl, 1, 0, &s);
    for (int k = 0; k < 2; ++k) {
        g.fit(FurnitureId::DiningChair, (i0 + splitU) * 0.5f - 0.5f + float(k), (kitchenV0 + bedV0) * 0.5f - 0.85f, fl, 0, 1, &s);
        g.fit(FurnitureId::DiningChair, (i0 + splitU) * 0.5f - 0.5f + float(k), (kitchenV0 + bedV0) * 0.5f + 0.85f, fl, 0, -1, &s);
    }
    g.fit(FurnitureId::VintageCabinet, i0 + 0.35f, (kitchenV0 + bedV0) * 0.5f, fl, 1, 0, &s);
    if (bedV0 + 1.5f < iv1) {
        g.fit(FurnitureId::Bed, (i0 + splitU) * 0.5f - 0.3f, iv1 - 1.1f, fl, 0, -1, &s);
        g.fit(FurnitureId::Nightstand, i0 + 0.35f, iv1 - 0.3f, fl, 0, -1, &s);
        g.fit(FurnitureId::Dresser, splitU - 0.35f, bedV0 + 0.9f, fl, -1, 0, &s);
    }

    // --- The garage: brick, an overhead door to the drive, a side door to the yard.
    const Style garageWall = brick;
    g.wall(g.shell, true, gv0, gv0 + 0.25f, gu0, gu1, 0.0f, 2.9f, {{gu0 + 0.6f, gu1 - 0.6f, 0.0f, 2.3f}}, garageWall, f.plaster);
    g.wall(g.shell, false, gu0, gu0 + 0.25f, gv0 + 0.25f, gv1, 0.0f, 2.9f, {{gv0 + 1.0f, gv0 + 1.95f, 0.0f, 2.05f}}, garageWall, f.plaster);
    g.wall(g.shell, false, gu1 - 0.25f, gu1, gv0 + 0.25f, gv1, 0.0f, 2.9f, {{gv0 + 3.0f, gv0 + 4.0f, 1.2f, 1.9f}}, f.plaster, garageWall);
    g.window(false, gu1, gu1 - 0.25f, gv0 + 3.0f, gv0 + 4.0f, 1.2f, 1.9f, frameStyle, stone, 1);
    g.wall(g.shell, true, gv1 - 0.25f, gv1, gu0 + 0.25f, gu1 - 0.25f, 0.0f, 2.9f, {}, f.plaster, garageWall);
    g.floor(g.shell, gu0 + 0.25f, gu1 - 0.25f, gv0 + 0.25f, gv1 - 0.25f, 0.08f, f.garageFloor);
    g.box(g.shell, gu0 - 0.3f, gu1 + 0.3f, gv0 - 0.3f, gv1 + 0.3f, 2.9f, 3.1f, {-1, {0.25f, 0.25f, 0.27f}, Material::Plain});
    g.box(g.shell, gu0 + 0.25f, gu1 - 0.25f, gv0 + 0.25f, gv1 - 0.25f, 2.89f, 2.9f, f.white);
    {
        DoorSpec od;
        od.style = DoorSpec::Style::Overhead;
        od.lock = DoorSpec::Lock::UntilOwned;
        od.hinge = g.P((gu0 + gu1) * 0.5f, gv0 + 0.12f, 2.3f);
        od.along = g.dir(1, 0);
        od.outward = g.dir(0, 1); // rolls up and back into the garage
        od.width = gw - 1.2f;
        od.height = 2.3f;
        od.thickness = 0.06f;
        od.color = {0.92f, 0.92f, 0.9f};
        od.texture = surfaces().shutter;
        g.d.doors.push_back(od);
    }
    g.door(false, gv0 + 1.0f, gu0 + 0.125f, 0.0f, 0.95f, 2.0f, 1.0f, DoorSpec::Lock::UntilOwned, {-1, {0.85f, 0.85f, 0.82f}, Material::Interior});
    g.room(gu0 + 0.25f, gu1 - 0.25f, gv0 + 0.25f, gv1 - 0.25f, 0.0f, 2.9f);
    g.hang(FurnitureId::FluorescentLight, (gu0 + gu1) * 0.5f - 1.4f, (gv0 + gv1) * 0.5f, 2.9f, 0.06f);
    g.hang(FurnitureId::FluorescentLight, (gu0 + gu1) * 0.5f + 1.4f, (gv0 + gv1) * 0.5f, 2.9f, 0.06f);
    g.light((gu0 + gu1) * 0.5f - 1.4f, (gv0 + gv1) * 0.5f, 2.84f, 0.05f, 0.9f);
    g.light((gu0 + gu1) * 0.5f + 1.4f, (gv0 + gv1) * 0.5f, 2.84f, 0.05f, 0.9f);
    // Workbench, shelves and tools along the back wall.
    g.box(g.inner, gu0 + 0.4f, gu0 + 2.4f, gv1 - 0.9f, gv1 - 0.25f, 0.85f, 0.92f, f.wood);
    for (float a : {gu0 + 0.45f, gu0 + 2.3f})
        g.box(g.inner, a, a + 0.06f, gv1 - 0.85f, gv1 - 0.3f, 0.0f, 0.85f, f.wood);
    g.fit(FurnitureId::Toolbox, gu0 + 1.0f, gv1 - 0.55f, 0.92f, 0, -1);
    g.fit(FurnitureId::SteelShelves, gu0 + 3.2f, gv1 - 0.5f, 0.0f, 0, -1);
    g.fit(FurnitureId::SteelShelves, gu0 + 4.4f, gv1 - 0.5f, 0.0f, 0, -1);
    g.fit(FurnitureId::ToolCart, gu1 - 0.9f, gv1 - 0.7f, 0.0f, -1, 0);
    g.fit(FurnitureId::MetalStool, gu0 + 1.8f, gv1 - 1.3f, 0.0f, 0, -1);
    g.spot(SpotKind::GarageBay, gu0 + gw * 0.27f, (gv0 + gv1) * 0.5f - 0.3f, 0.0f, 2.0f, 0, 0, 1);
    g.spot(SpotKind::GarageBay, gu0 + gw * 0.73f, (gv0 + gv1) * 0.5f - 0.3f, 0.0f, 2.0f, 1, 0, 1);
    g.floorArea(gu0 + 0.35f, gu1 - 0.35f, gv1 - 1.4f, gv1 - 0.3f, 0.08f, 2.9f);
    (void)rng;

    g.d.entrance = g.P(doorU + doorW * 0.5f, -2.0f, 0.0f);
    g.d.entranceYaw = g.yawFacing(0, 1);
    g.d.inside = g.P((i0 + i1) * 0.5f, (iv0 + kitchenV0) * 0.5f, fl);
    g.box(g.far, hu0, hu1, hv0, hv1, 0.0f, top + 1.0f, brick);
    g.box(g.far, gu0, gu1, gv0, gv1, 0.0f, 2.9f, brick);
}

} // namespace

// ---- Shy Town P.D. 1st District (and the city's 911 dispatch room) ---------------
void designPoliceHQ(Designer& g, const Finishes& f, uint64_t seed)
{
    const float W = std::min(g.W, 34.0f), D = std::min(g.D, 28.0f);
    const float H = 4.0f, t = 0.35f, groundTop = 4.5f;
    const float doorW = 2.2f, doorU = W * 0.5f - doorW * 0.5f;
    Random rng(seed);
    const Style stone = f.limestone;
    const Style brick = tinted(f.brick, {0.85f, 0.8f, 0.78f});
    const Style navy{-1, {0.05f, 0.09f, 0.18f}, Material::Plain};
    const Style blueLamp{-1, {0.25f, 0.45f, 1.0f}, Material::Emissive};

    // --- Outside: a limestone front, tall windows, glass doors under the sign, blue lamps either side.
    std::vector<Opening> front;
    std::vector<std::pair<float, float>> windows;
    for (float wu = 1.2f; wu + 1.6f < doorU - 1.0f; wu += 2.6f)
        windows.push_back({wu, wu + 1.6f});
    for (float wu = doorU + doorW + 1.0f; wu + 1.6f < W - 1.0f; wu += 2.6f)
        windows.push_back({wu, wu + 1.6f});
    for (const auto& [a0, a1] : windows)
        front.push_back({a0, a1, 1.0f, 3.2f});
    front.push_back({doorU, doorU + doorW, 0.0f, 2.6f});
    g.wall(g.shell, true, 0.0f, t, 0.0f, W, 0.0f, groundTop, front, stone, f.plaster);
    for (size_t k = 0; k < windows.size(); ++k)
        g.window(true, 0.0f, t, windows[k].first, windows[k].second, 1.0f, 3.2f, navy, stone, 1, true);
    g.wall(g.shell, false, 0.0f, t, t, D, 0.0f, groundTop, {}, brick, f.plaster);
    g.wall(g.shell, false, W - t, W, t, D, 0.0f, groundTop, {}, f.plaster, brick);
    g.wall(g.shell, true, D - t, D, t, W - t, 0.0f, groundTop, {}, f.plaster, brick);
    upperFloors(g, 0.0f, W, 0.0f, D, groundTop, 2, 3.4f, stone, tinted(f.white, {0.85f, 0.87f, 0.9f}), f, hashOf(seed, 5));
    // A stone band and the sign over the doors.
    g.box(g.shell, -0.15f, W + 0.15f, -0.2f, 0.0f, 3.45f, 3.7f, tinted(stone, {0.9f, 0.9f, 0.88f}));
    if (const SignRef* sign = signNamed("SHY TOWN POLICE")) {
        g.box(g.shell, doorU - 3.2f, doorU + doorW + 3.2f, -0.28f, -0.2f, 3.75f, 4.35f, navy);
        wallSign(g.shell, g.P(W * 0.5f, -0.29f, 4.05f), g.dir(0, -1), 0.5f, *sign, doorW + 6.0f);
    }
    if (const SignRef* sign = signNamed("1st DISTRICT"))
        wallSign(g.shell, g.P(W * 0.5f, -0.21f, 3.1f), g.dir(0, -1), 0.34f, *sign, doorW + 0.4f);
    // The blue lamps that mark every police station in the city.
    for (float side : {-1.0f, 1.0f}) {
        const float lu = W * 0.5f + side * (doorW * 0.5f + 0.7f);
        g.box(g.shell, lu - 0.04f, lu + 0.04f, -0.35f, 0.0f, 2.55f, 2.6f, f.blackMetal);
        g.box(g.shell, lu - 0.14f, lu + 0.14f, -0.5f, -0.22f, 2.3f, 2.75f, blueLamp);
        g.box(g.shell, lu - 0.16f, lu + 0.16f, -0.52f, -0.2f, 2.75f, 2.8f, f.blackMetal);
    }
    // Wide steps and a ramp.
    g.box(g.shell, doorU - 1.0f, doorU + doorW + 1.0f, -1.2f, 0.0f, -0.02f, 0.02f, tinted(stone, {0.85f, 0.85f, 0.83f}));
    g.door(true, doorU, t * 0.5f, 0.0f, doorW * 0.5f, 2.55f, 1.0f, DoorSpec::Lock::Never, {-1, {0.75f, 0.76f, 0.78f}, Material::Metal}, true);
    g.door(true, doorU + doorW * 0.5f, t * 0.5f, 0.0f, doorW * 0.5f, 2.55f, 1.0f, DoorSpec::Lock::Never,
           {-1, {0.75f, 0.76f, 0.78f}, Material::Metal}, true, true);

    // --- The lobby: terrazzo floor, a high front desk behind glass, benches.
    const float lobbyEnd = 9.0f;
    const Style terrazzo = tinted(f.bigTile, {0.92f, 0.9f, 0.86f});
    g.floor(g.shell, t, W - t, t, lobbyEnd, 0.02f, terrazzo);
    g.ceiling(g.shell, t, W - t, t, D - t, H, f.white);
    g.box(g.shell, t, W - t, t, D - t, H, groundTop - 0.02f, f.white);
    g.room(t, W - t, t, lobbyEnd, 0.0f, H);
    for (float lv = 2.0f; lv < lobbyEnd - 0.5f; lv += 3.0f)
        for (float lu = 2.0f; lu < W - 1.0f; lu += 3.4f)
            g.light(lu, lv, H, 0.3f, 1.25f);
    const float du0 = W * 0.5f - 3.4f, du1 = W * 0.5f + 3.4f, dv0 = 5.6f, dv1 = 6.5f;
    const Style deskFront = tinted(f.darkWood, {0.8f, 0.8f, 0.85f});
    g.box(g.inner, du0, du1, dv0, dv1, 0.0f, 1.2f, deskFront);
    g.box(g.inner, du0 - 0.05f, du1 + 0.05f, dv0 - 0.08f, dv1, 1.2f, 1.25f, f.granite);
    g.pane(true, dv0 + 0.05f, du0, du1, 1.25f, 2.35f, {0.8f, 0.86f, 0.9f}); // the glass screen
    g.box(g.inner, du0, du1, dv0 + 0.02f, dv0 + 0.08f, 2.35f, 2.45f, f.chrome);
    g.box(g.inner, du0 + 0.5f, du0 + 0.9f, dv0 + 0.3f, dv0 + 0.6f, 1.25f, 1.55f, f.blackMetal); // a monitor
    g.box(g.inner, du0 + 0.52f, du0 + 0.88f, dv0 + 0.29f, dv0 + 0.3f, 1.28f, 1.52f, {-1, {0.3f, 0.5f, 0.7f}, Material::Emissive});
    g.box(g.inner, du0, du1, dv1 - 0.03f, dv1 + 0.6f, 0.75f, 0.8f, f.darkWood); // writing shelf behind
    g.staff(W * 0.5f, dv1 + 0.9f, 0.0f, 0, -1, kCivilianLooks + int(ResponderLook::OfficerMale)); // the desk sergeant
    if (const SignRef* sign = signNamed("1st DISTRICT"))
        wallSign(g.inner, g.P(W * 0.5f, dv0 - 0.09f, 0.75f), g.dir(0, -1), 0.3f, *sign, 3.0f);
    // Benches along both side walls, and a notice board.
    for (float bu : {t + 0.25f, W - t - 0.25f}) {
        const float s = bu < W * 0.5f ? 1.0f : -1.0f;
        g.box(g.inner, std::min(bu, bu + s * 0.5f), std::max(bu, bu + s * 0.5f), 1.6f, 4.8f, 0.42f, 0.48f, f.darkWood);
        for (float lv : {1.8f, 4.5f})
            g.box(g.inner, std::min(bu, bu + s * 0.45f), std::max(bu, bu + s * 0.45f), lv, lv + 0.1f, 0.0f, 0.42f, f.blackMetal);
    }
    g.box(g.inner, t, t + 0.04f, 5.4f, 7.8f, 1.2f, 2.3f, {-1, {0.55f, 0.42f, 0.3f}, Material::Interior}); // cork board
    for (int k = 0; k < 7; ++k) {
        const float pv = 5.6f + float(k % 4) * 0.52f, py = 1.4f + float(k / 4) * 0.45f;
        g.box(g.inner, t + 0.04f, t + 0.05f, pv, pv + 0.36f, py, py + 0.36f, {-1, glm::vec3(0.9f, 0.88f, 0.8f) * rng.range(0.8f, 1.0f), Material::Interior});
    }
    g.fit(FurnitureId::PlantFern, W - t - 0.6f, lobbyEnd - 0.8f, 0.0f, -1, 0);

    // The wall behind the desk, with the door to the back (staff only, but nobody locks it in a busy station).
    const float backDoorU = du1 + 0.8f;
    g.wall(g.shell, true, lobbyEnd, lobbyEnd + 0.2f, t, W - t, 0.0f, H, {{backDoorU, backDoorU + 1.0f, 0.0f, 2.1f}}, f.plaster, f.plaster, false);
    g.door(true, backDoorU, lobbyEnd + 0.1f, 0.0f, 1.0f, 2.05f, 1.0f, DoorSpec::Lock::Never, {-1, {0.35f, 0.38f, 0.45f}, Material::Plain});
    g.art(g.inner, ArtId::StaffOnly, backDoorU + 0.5f, lobbyEnd - 0.01f, 2.3f, 0.2f, 0, -1);

    // --- The 911 room: dim, carpeted, a row of radio consoles facing the big wall map.
    const float rackW = 4.2f, commsU1 = W - t - rackW - 0.15f;
    const float cv0 = lobbyEnd + 0.2f, cv1 = D - t;
    g.floor(g.shell, t, W - t, cv0, cv1, 0.02f, tinted(f.fabric, {0.35f, 0.38f, 0.45f}));
    g.room(t, commsU1, cv0, cv1, 0.0f, H);
    for (float lu = 2.5f; lu < commsU1 - 1.0f; lu += 4.0f)
        for (float lv = cv0 + 2.0f; lv < cv1 - 1.0f; lv += 4.0f)
            g.light(lu, lv, H, 0.25f, 0.8f);
    if (const SignRef* sign = signNamed("911 COMMUNICATIONS"))
        wallSign(g.inner, g.P(commsU1 * 0.5f, cv0 + 0.01f, 3.3f), g.dir(0, 1), 0.36f, *sign, 5.0f);
    // The wall map: a big lit screen of the city's streets, units as dots.
    const float mapU0 = 1.5f, mapU1 = std::max(mapU0 + 4.0f, commsU1 - 1.5f);
    g.box(g.inner, mapU0 - 0.1f, mapU1 + 0.1f, cv1 - 0.08f, cv1, 1.05f, 3.35f, f.blackMetal);
    g.box(g.inner, mapU0, mapU1, cv1 - 0.09f, cv1 - 0.08f, 1.15f, 3.25f, {-1, {0.04f, 0.1f, 0.2f}, Material::Emissive});
    for (float gu = mapU0 + 0.4f; gu < mapU1; gu += 0.55f)
        g.box(g.inner, gu, gu + 0.025f, cv1 - 0.095f, cv1 - 0.09f, 1.15f, 3.25f, {-1, {0.15f, 0.35f, 0.55f}, Material::Emissive});
    for (float gy = 1.4f; gy < 3.2f; gy += 0.4f)
        g.box(g.inner, mapU0, mapU1, cv1 - 0.095f, cv1 - 0.09f, gy, gy + 0.025f, {-1, {0.15f, 0.35f, 0.55f}, Material::Emissive});
    for (int k = 0; k < 12; ++k) {
        const float pu = rng.range(mapU0 + 0.2f, mapU1 - 0.2f), py = rng.range(1.3f, 3.1f);
        const glm::vec3 c = k < 3 ? glm::vec3(1.0f, 0.25f, 0.2f) : glm::vec3(0.3f, 0.9f, 0.4f);
        g.box(g.inner, pu, pu + 0.07f, cv1 - 0.1f, cv1 - 0.095f, py, py + 0.07f, {-1, c, Material::Emissive});
    }
    // The consoles: a curved run of desks, three screens each, a radio panel and a headset.
    const float consoleV = cv0 + 3.2f;
    int console = 0;
    for (float cu = 1.4f; cu + 2.0f < commsU1 - 0.6f && console < 4; cu += 2.4f, ++console) {
        const float cu1 = cu + 2.0f;
        g.box(g.inner, cu, cu1, consoleV, consoleV + 0.85f, 0.0f, 0.72f, {-1, {0.22f, 0.23f, 0.26f}, Material::Interior});
        g.box(g.inner, cu - 0.03f, cu1 + 0.03f, consoleV - 0.05f, consoleV + 0.88f, 0.72f, 0.76f, {-1, {0.55f, 0.55f, 0.57f}, Material::Interior});
        for (int m = 0; m < 3; ++m) {
            const float mu = cu + 0.1f + float(m) * 0.62f;
            g.box(g.inner, mu, mu + 0.56f, consoleV + 0.6f, consoleV + 0.66f, 0.95f, 1.32f, f.blackMetal);
            g.box(g.inner, mu + 0.02f, mu + 0.54f, consoleV + 0.59f, consoleV + 0.6f, 0.97f, 1.3f,
                  {-1, m == 1 ? glm::vec3(0.1f, 0.3f, 0.45f) : glm::vec3(0.2f, 0.35f, 0.3f), Material::Emissive});
            g.box(g.inner, mu + 0.25f, mu + 0.31f, consoleV + 0.62f, consoleV + 0.68f, 0.76f, 0.95f, f.blackMetal);
        }
        g.box(g.inner, cu + 0.5f, cu + 1.5f, consoleV + 0.15f, consoleV + 0.4f, 0.76f, 0.79f, f.blackMetal); // keyboard and radio panel
        for (int b = 0; b < 6; ++b)
            g.box(g.inner, cu + 0.55f + float(b) * 0.15f, cu + 0.62f + float(b) * 0.15f, consoleV + 0.33f, consoleV + 0.38f, 0.79f, 0.8f,
                  {-1, b == 0 ? glm::vec3(0.9f, 0.2f, 0.15f) : glm::vec3(0.2f, 0.8f, 0.3f), Material::Emissive});
        g.fit(FurnitureId::WoodenChair, cu + 1.0f, consoleV - 0.75f, 0.0f, 0, 1);
    }
    // Two dispatchers on the radio, a call-taker beside them.
    g.staff(1.4f + 1.0f, consoleV - 0.45f, 0.0f, 0, 1, 7);
    g.d.staff.back().duty = 1;
    if (console > 1) {
        g.staff(1.4f + 2.4f + 1.0f, consoleV - 0.45f, 0.0f, 0, 1, 18);
        g.d.staff.back().duty = 1;
    }
    if (console > 2)
        g.staff(1.4f + 4.8f + 1.0f, consoleV - 0.45f, 0.0f, 0, 1, 12);
    // A supervisor's desk at the back of the room.
    g.fit(FurnitureId::OfficeDesk, 2.4f, cv0 + 1.1f, 0.0f, 0, 1);
    g.fit(FurnitureId::DeskLamp, 2.0f, cv0 + 1.1f, 0.76f, 0, 1);

    // --- The radio room: racks of equipment behind a glass wall.
    const float ru0 = commsU1 + 0.15f;
    g.wall(g.shell, false, commsU1, commsU1 + 0.15f, cv0, cv1, 0.0f, H, {{cv0 + 0.6f, cv0 + 1.6f, 0.0f, 2.1f}, {cv0 + 2.4f, cv1 - 0.8f, 1.0f, 2.4f}},
           f.plaster, f.plaster, false);
    g.pane(false, commsU1 + 0.075f, cv0 + 2.4f, cv1 - 0.8f, 1.0f, 2.4f);
    g.door(false, cv0 + 0.6f, commsU1 + 0.075f, 0.0f, 1.0f, 2.05f, 1.0f, DoorSpec::Lock::Never, {-1, {0.35f, 0.38f, 0.45f}, Material::Plain});
    g.floor(g.shell, ru0, W - t, cv0, cv1, 0.03f, f.linoleum);
    g.room(ru0, W - t, cv0, cv1, 0.0f, H);
    g.light(ru0 + rackW * 0.5f, (cv0 + cv1) * 0.5f, H, 0.3f, 1.25f);
    const float rackU = W - t - 0.75f;
    for (float rv = cv0 + 1.6f; rv + 0.65f < cv1 - 0.3f; rv += 0.7f) {
        g.box(g.inner, rackU, W - t - 0.05f, rv, rv + 0.62f, 0.0f, 2.1f, f.blackMetal);
        for (float ly = 0.3f; ly < 2.0f; ly += 0.18f)
            g.box(g.inner, rackU - 0.01f, rackU, rv + 0.06f + rng.range(0.0f, 0.4f), rv + 0.1f + rng.range(0.05f, 0.1f) + 0.06f, ly, ly + 0.025f,
                  {-1, rng.chance(0.75f) ? glm::vec3(0.2f, 1.0f, 0.3f) : glm::vec3(1.0f, 0.6f, 0.1f), Material::Emissive});
    }
    g.spot(SpotKind::RadioRack, rackU - 0.7f, (cv0 + cv1) * 0.5f + 0.6f, 0.0f, 1.6f, 0, 1, 0);

    g.d.entrance = g.P(W * 0.5f, -2.4f, 0.0f);
    g.d.entranceYaw = g.yawFacing(0, 1);
    g.d.inside = g.P(W * 0.5f, 1.6f, 0.0f);
    g.box(g.far, 0.0f, W, 0.0f, D, 0.0f, groundTop + 6.8f + 0.9f, stone);
}

// A 7 ft bar-box pool table, its long axis along v, centred at (cu, cv): the slate under green
// cloth at 31" (0.79 m), cushions, wooden rails with their diamonds, six pockets, a coin box and
// legs, and the lamp over it. The balls and cues are drawn by activities/PoolView.
void poolTable(Designer& g, const Finishes& f, float cu, float cv)
{
    const float cw = 0.9906f * 0.5f, cl = 1.9812f * 0.5f; // the cloth inside the cushion noses
    const float cloth = 0.79f, rail = 0.14f, cushion = 0.05f;
    const Style felt{-1, {0.025f, 0.2f, 0.11f}, Material::Interior};      // bar-box green worsted
    const Style feltDark{-1, {0.02f, 0.15f, 0.085f}, Material::Interior}; // the cushions, same cloth in shadow
    const Style wood = tinted(f.darkWood, {0.8f, 0.62f, 0.5f});
    const Style black{-1, {0.02f, 0.02f, 0.02f}, Material::Plain};
    // The bed (cloth on slate) and the cabinet under it.
    g.box(g.inner, cu - cw, cu + cw, cv - cl, cv + cl, cloth - 0.04f, cloth, felt);
    g.box(g.inner, cu - cw - rail, cu + cw + rail, cv - cl - rail, cv + cl + rail, cloth - 0.24f, cloth - 0.04f, wood);
    g.box(g.inner, cu - cw + 0.05f, cu + cw - 0.05f, cv - cl + 0.1f, cv + cl - 0.1f, 0.12f, cloth - 0.24f, wood);
    // Legs: four heavy turned posts (square here), on levellers.
    for (int sx = -1; sx <= 1; sx += 2)
        for (int sz = -1; sz <= 1; sz += 2) {
            const float u = cu + float(sx) * (cw - 0.02f), v = cv + float(sz) * (cl - 0.1f);
            g.box(g.inner, u - 0.09f, u + 0.09f, v - 0.09f, v + 0.09f, 0.0f, cloth - 0.24f, wood);
            g.box(g.inner, u - 0.06f, u + 0.06f, v - 0.06f, v + 0.06f, 0.0f, 0.03f, black);
        }
    // The coin box at the foot end, its slide and the ball return window.
    g.box(g.inner, cu - 0.16f, cu + 0.16f, cv - cl - rail - 0.02f, cv - cl - rail, cloth - 0.22f, cloth - 0.08f, f.chrome);
    g.box(g.inner, cu - 0.3f, cu + 0.3f, cv + cl + rail, cv + cl + rail + 0.01f, 0.38f, 0.5f, black);
    // The cushions (green rubber, nose 1.4" above the cloth) and the rails, gapped at the pockets.
    const float gc = 0.1207f / std::sqrt(2.0f), gs = 0.1334f * 0.5f;
    const float top = cloth + 0.037f;
    auto railRun = [&](bool alongV, float fixed, float a0, float a1, float out) {
        // `fixed`: the nose line; `out`: +1/-1 the way off the cloth.
        const float n0 = fixed, n1 = fixed + out * cushion, r1 = fixed + out * (cushion + rail - 0.02f);
        if (alongV) {
            g.box(g.inner, std::min(n0, n1), std::max(n0, n1), a0, a1, cloth, top, feltDark);
            g.box(g.inner, std::min(n1, r1), std::max(n1, r1), a0 - 0.06f, a1 + 0.06f, cloth - 0.04f, top + 0.005f, wood);
        } else {
            g.box(g.inner, a0, a1, std::min(n0, n1), std::max(n0, n1), cloth, top, feltDark);
            g.box(g.inner, a0 - 0.06f, a1 + 0.06f, std::min(n1, r1), std::max(n1, r1), cloth - 0.04f, top + 0.005f, wood);
        }
    };
    railRun(true, cu - cw, cv - cl + gc, cv - gs, -1.0f);
    railRun(true, cu - cw, cv + gs, cv + cl - gc, -1.0f);
    railRun(true, cu + cw, cv - cl + gc, cv - gs, 1.0f);
    railRun(true, cu + cw, cv + gs, cv + cl - gc, 1.0f);
    railRun(false, cv - cl, cu - cw + gc, cu + cw - gc, -1.0f);
    railRun(false, cv + cl, cu - cw + gc, cu + cw - gc, 1.0f);
    // Pockets: black leather drops with the rail's corner castings round them.
    for (int sx = -1; sx <= 1; sx += 2)
        for (int sv = -1; sv <= 1; ++sv) {
            const float u = cu + float(sx) * (cw + 0.035f), v = cv + float(sv) * (cl + 0.035f);
            const float r = sv == 0 ? 0.062f : 0.065f;
            g.box(g.inner, u - r, u + r, v - r, v + r, cloth - 0.12f, cloth - 0.005f, black);
            g.box(g.inner, u - r - 0.025f, u + r + 0.025f, v - r - 0.025f, v + r + 0.025f, cloth - 0.04f, cloth - 0.015f, f.chrome);
        }
    // Diamonds: three between each pair of pockets, inlaid mother-of-pearl.
    const Style pearl{-1, {0.92f, 0.92f, 0.88f}, Material::Interior};
    for (int k = 1; k <= 7; ++k) {
        if (k == 4)
            continue;
        const float v = cv - cl + float(k) * (2.0f * cl / 8.0f);
        for (int sx = -1; sx <= 1; sx += 2) {
            const float u = cu + float(sx) * (cw + cushion + rail * 0.5f);
            g.box(g.inner, u - 0.008f, u + 0.008f, v - 0.012f, v + 0.012f, top + 0.005f, top + 0.008f, pearl);
        }
    }
    for (int k = 1; k <= 3; ++k) {
        const float u = cu - cw + float(k) * (2.0f * cw / 4.0f);
        for (int sv = -1; sv <= 1; sv += 2) {
            const float v = cv + float(sv) * (cl + cushion + rail * 0.5f);
            g.box(g.inner, u - 0.012f, u + 0.012f, v - 0.008f, v + 0.008f, top + 0.005f, top + 0.008f, pearl);
        }
    }
    // The lamp: a long green shade on chains, three bulbs, about a metre over the cloth.
    const Style shade{-1, {0.08f, 0.3f, 0.14f}, Material::Metal};
    g.box(g.inner, cu - 0.22f, cu + 0.22f, cv - 0.75f, cv + 0.75f, cloth + 0.98f, cloth + 1.12f, shade);
    g.box(g.inner, cu - 0.18f, cu + 0.18f, cv - 0.7f, cv + 0.7f, cloth + 0.96f, cloth + 0.98f, {-1, {1.0f, 0.95f, 0.82f}, Material::Emissive});
    for (int sv = -1; sv <= 1; sv += 2)
        g.box(g.inner, cu - 0.005f, cu + 0.005f, cv + float(sv) * 0.6f - 0.005f, cv + float(sv) * 0.6f + 0.005f, cloth + 1.12f, 3.6f, f.blackMetal);
}

// ---- Packers Tavern (Stockyards) ----------------------------------------------
// A corner tap of the old kind: a long bar down one side, booths down the
// other, a pool table and a dart board in the back room (gigs J7: activities/),
// a jukebox, a TV over the bar and the game on it.
// A 22 ft table shuffleboard along u, its playfield centred on (cu, cv): legs, the cabinet, the maple
// playfield under its poured finish, a padded alley down each side and off each end, the scoring
// lines at both ends (foul 6 ft, 2s 12", 3s 6"), the climate adjuster knobs under it, a wax tin.
void shuffleboardTable(Designer& g, const Finishes& f, float cu, float cv)
{
    const float L = 6.706f, half = L * 0.5f, w = 0.254f, alley = 0.075f, rail = 0.05f, endAlley = 0.24f;
    const float top = 0.79f;
    const Style maple{-1, {0.5f, 0.36f, 0.21f}, Material::Interior}; // under the poured finish: honey, not raw
    const Style pad{-1, {0.05f, 0.05f, 0.05f}, Material::Interior};
    const Style ink{-1, {0.12f, 0.08f, 0.06f}, Material::Interior};
    const Style red{-1, {0.6f, 0.07f, 0.06f}, Material::Interior};
    const float outer = w + alley + rail, endOuter = half + endAlley + rail;
    // Legs: six pairs, square, with a stretcher.
    for (int k = 0; k < 6; ++k) {
        const float u = cu - endOuter + 0.25f + float(k) * (2.0f * endOuter - 0.5f) / 5.0f;
        for (float sv : {-1.0f, 1.0f})
            g.box(g.inner, u - 0.05f, u + 0.05f, cv + sv * (outer - 0.12f) - 0.05f, cv + sv * (outer - 0.12f) + 0.05f, 0.0f, 0.62f, f.darkWood);
        g.box(g.inner, u - 0.03f, u + 0.03f, cv - outer + 0.12f, cv + outer - 0.12f, 0.12f, 0.17f, f.darkWood);
        // The climate adjusters: a bolt and knob under the cabinet at each leg pair.
        g.box(g.inner, u - 0.02f, u + 0.02f, cv - 0.02f, cv + 0.02f, 0.58f, 0.62f, f.chrome);
        g.box(g.inner, u - 0.035f, u + 0.035f, cv - 0.035f, cv + 0.035f, 0.55f, 0.58f, f.blackMetal);
    }
    // The cabinet: the base the playfield sits in, the alleys sunk below it, the rails around.
    g.box(g.inner, cu - endOuter, cu + endOuter, cv - outer, cv + outer, 0.62f, 0.7f, f.darkWood);
    g.box(g.inner, cu - endOuter, cu + endOuter, cv - outer + rail, cv + outer - rail, 0.7f, 0.715f, pad); // the alleys' padding
    g.box(g.inner, cu - half, cu + half, cv - w, cv + w, 0.715f, top - 0.002f, f.darkWood);            // the playfield's body
    g.box(g.inner, cu - half, cu + half, cv - w, cv + w, top - 0.002f, top, maple);                     // the maple top
    for (float sv : {-1.0f, 1.0f}) // side rails
        g.box(g.inner, cu - endOuter, cu + endOuter, sv > 0 ? cv + outer - rail : cv - outer, sv > 0 ? cv + outer : cv - outer + rail, 0.7f, 0.86f, f.darkWood);
    for (float su : {-1.0f, 1.0f}) { // end bumpers: padded inside
        const float u0 = su > 0 ? cu + endOuter - rail : cu - endOuter, u1 = u0 + rail;
        g.box(g.inner, u0, u1, cv - outer, cv + outer, 0.7f, 0.86f, f.darkWood);
        g.box(g.inner, su > 0 ? u0 - 0.02f : u1, su > 0 ? u0 : u1 + 0.02f, cv - outer + rail, cv + outer - rail, 0.715f, 0.8f, pad);
    }
    // The lines, the same at both ends; the foul line in red, the scoring lines in black with the zone numbers'
    // marks (one, two, three dots) between them.
    for (float su : {-1.0f, 1.0f}) {
        const float e = cu + su * half;
        auto line = [&](float d, const Style& st) {
            const float u = e - su * d;
            g.box(g.inner, u - 0.006f, u + 0.006f, cv - w, cv + w, top, top + 0.0004f, st); // 1/2" painted lines
        };
        line(1.8288f, red);
        line(0.3048f, ink);
        line(0.1524f, ink);
        auto dots = [&](float d, int n) {
            const float u = e - su * d;
            for (int k = 0; k < n; ++k) {
                const float v = cv + (float(k) - float(n - 1) * 0.5f) * 0.03f;
                g.box(g.inner, u - 0.008f, u + 0.008f, v - 0.008f, v + 0.008f, top, top + 0.0004f, ink);
            }
        };
        dots(0.076f, 3);
        dots(0.229f, 2);
        dots(1.07f, 1);
    }
    // A tin of shuffleboard wax (the silicone beads) on the end rail.
    g.box(g.inner, cu - endOuter + 0.005f, cu - endOuter + 0.045f, cv + outer - 0.2f, cv + outer - 0.12f, 0.86f, 0.97f, {-1, {0.85f, 0.75f, 0.2f}, Material::Metal});
}

void designPackersTavern(Designer& g, const Finishes& f, uint64_t seed)
{
    const float W = g.W, D = std::min(g.D, 26.0f);
    const float H = 3.6f, t = 0.3f;
    const float doorU = 2.2f, doorW = 1.0f;
    const float barEnd = std::min(11.0f, D * 0.5f); // the front room's depth
    const float backWall = D - 3.2f;                // behind the game room: the washrooms and the back door
    Random rng(seed);

    // --- Outside: brick, two small windows with the beer signs lit in them, a projecting sign.
    const Style brick = tinted(f.brick, {0.82f, 0.72f, 0.66f});
    g.wall(g.shell, true, 0.0f, t, 0.0f, W, 0.0f, H + 0.4f,
           {{doorU, doorU + doorW, 0.0f, 2.3f}, {doorU + 1.8f, doorU + 4.2f, 1.1f, 2.4f}, {W - 4.2f, W - 1.0f, 1.1f, 2.4f}}, brick, f.darkWood);
    g.window(true, 0.0f, t, doorU + 1.8f, doorU + 4.2f, 1.1f, 2.4f, f.blackMetal, f.limestone, 2, true);
    g.window(true, 0.0f, t, W - 4.2f, W - 1.0f, 1.1f, 2.4f, f.blackMetal, f.limestone, 2, true);
    g.wall(g.shell, false, 0.0f, t, t, D, 0.0f, H + 0.4f, {}, brick, f.darkWood);
    g.wall(g.shell, false, W - t, W, t, D, 0.0f, H + 0.4f, {}, f.darkWood, brick);
    g.wall(g.shell, true, D - t, D, t, W - t, 0.0f, H + 0.4f, {{W - 2.2f, W - 1.2f, 0.0f, 2.1f}}, f.plaster, brick);
    flatRoof(g, 0.0f, W, 0.0f, D, H + 0.4f, 1.0f, brick, f);
    // Neon in the windows: a beer script in red, OPEN in blue (emissive tubes on a black backer).
    for (int k = 0; k < 2; ++k) {
        const float u0 = k == 0 ? doorU + 2.0f : W - 4.0f;
        g.box(g.inner, u0, u0 + 2.0f, t + 0.08f, t + 0.1f, 1.45f, 2.2f, {-1, {0.03f, 0.03f, 0.03f}, Material::Plain});
        const glm::vec3 neon = k == 0 ? glm::vec3(1.0f, 0.15f, 0.12f) : glm::vec3(0.2f, 0.45f, 1.0f);
        for (int s = 0; s < 4; ++s)
            g.box(g.inner, u0 + 0.2f + float(s) * 0.42f, u0 + 0.5f + float(s) * 0.42f, t + 0.11f, t + 0.13f, 1.65f + 0.1f * float(s % 2),
                  1.69f + 0.1f * float(s % 2) + (k ? 0.18f : 0.0f), {-1, neon, Material::Emissive});
        g.box(g.inner, u0 + 0.15f, u0 + 1.85f, t + 0.11f, t + 0.13f, 1.98f, 2.01f, {-1, neon, Material::Emissive});
    }
    // The blade sign over the door: white, lettered red, lit.
    g.box(g.shell, doorU - 0.65f, doorU - 0.55f, -1.4f, -0.05f, 2.9f, 3.9f, {-1, {0.92f, 0.9f, 0.84f}, Material::Emissive});
    g.box(g.shell, doorU - 0.68f, doorU - 0.52f, -1.45f, 0.0f, 3.9f, 3.98f, f.blackMetal);
    g.box(g.shell, doorU - 0.69f, doorU - 0.51f, -1.3f, -0.15f, 3.1f, 3.7f, {-1, {0.75f, 0.06f, 0.06f}, Material::Plain});
    g.door(true, doorU, t * 0.5f, 0.0f, doorW, 2.25f, 1.0f, DoorSpec::Lock::Never, {-1, {0.22f, 0.13f, 0.08f}, Material::Plain});

    // --- Inside: old hex tile up front, worn plank in back, a pressed-tin ceiling, wood panelling.
    g.floor(g.shell, t, W - t, t, barEnd, 0.02f, f.tile);
    g.floor(g.shell, t, W - t, barEnd, D - t, 0.02f, f.plank);
    g.ceiling(g.shell, t, W - t, t, D - t, H, tinted(f.white, {0.9f, 0.85f, 0.75f}));
    for (float v0 : {t})
        (void)v0;
    g.box(g.inner, t, t + 0.03f, t, D - t, 0.0f, 1.2f, f.darkWood);         // wainscot, left
    g.box(g.inner, W - t - 0.03f, W - t, t, D - t, 0.0f, 1.2f, f.darkWood); // and right
    g.box(g.inner, t, t + 0.04f, t, D - t, 1.2f, 1.26f, f.wood);            // chair rail
    g.box(g.inner, W - t - 0.04f, W - t, t, D - t, 1.2f, 1.26f, f.wood);
    g.room(t, W - t, t, D - t, 0.0f, H);

    // --- The bar down the left: back bar with bottles and a mirror, the counter, the stools, the taps.
    const float bu = t + 0.55f;          // the back bar's front
    const float cu0 = 1.85f, cu1 = 2.45f; // the counter
    const float b0 = 2.2f, b1 = barEnd - 1.2f;
    g.box(g.inner, t, bu, b0, b1, 0.0f, 0.95f, f.darkWood);                        // back bar cabinets
    g.box(g.inner, t, bu + 0.03f, b0 - 0.03f, b1 + 0.03f, 0.95f, 0.99f, f.granite); // its top
    g.box(g.inner, t, t + 0.04f, b0, b1, 1.25f, 2.35f, {-1, {0.75f, 0.78f, 0.8f}, Material::Metal}); // the mirror
    for (float y : {1.3f, 1.75f, 2.2f}) {
        g.box(g.inner, t + 0.04f, t + 0.3f, b0 + 0.2f, b1 - 0.2f, y - 0.03f, y, f.chrome); // glass shelves
        // Bottles: whiskey amber, gin clear, a green one, vodka, the house rail stuff.
        for (float v = b0 + 0.3f; v < b1 - 0.3f; v += rng.range(0.09f, 0.14f)) {
            static const glm::vec3 glassTints[] = {{0.55f, 0.28f, 0.06f}, {0.8f, 0.85f, 0.82f}, {0.1f, 0.35f, 0.12f},
                                                   {0.6f, 0.62f, 0.66f}, {0.35f, 0.12f, 0.05f}, {0.7f, 0.5f, 0.1f}};
            const glm::vec3 c = glassTints[size_t(rng.range(0, 5))];
            const float h = rng.range(0.24f, 0.33f);
            g.box(g.inner, t + 0.1f, t + 0.18f, v - 0.035f, v + 0.035f, y, y + h, {-1, c, Material::CarGlass});
            g.box(g.inner, t + 0.125f, t + 0.155f, v - 0.012f, v + 0.012f, y + h, y + h + 0.07f, {-1, c * 0.6f, Material::CarGlass});
        }
    }
    g.box(g.inner, cu0, cu1, b0, b1, 0.0f, 1.04f, f.darkWood);                                // counter body
    g.box(g.inner, cu0 - 0.06f, cu1 + 0.08f, b0 - 0.06f, b1 + 0.06f, 1.04f, 1.1f, f.wood);    // the top, varnished
    g.box(g.inner, cu1 + 0.02f, cu1 + 0.05f, b0, b1, 0.18f, 0.22f, f.chrome);                 // brass foot rail
    // Taps: a row of handles on a chrome tower, the drip tray under them.
    const float tapV = (b0 + b1) * 0.5f;
    g.box(g.inner, cu0 + 0.1f, cu0 + 0.2f, tapV - 0.6f, tapV + 0.6f, 1.1f, 1.45f, f.chrome);
    for (int k = 0; k < 6; ++k) {
        static const glm::vec3 handles[] = {{0.9f, 0.8f, 0.2f}, {0.1f, 0.2f, 0.6f}, {0.75f, 0.1f, 0.1f},
                                            {0.1f, 0.1f, 0.1f}, {0.15f, 0.5f, 0.2f}, {0.95f, 0.95f, 0.9f}};
        const float v = tapV - 0.5f + float(k) * 0.2f;
        g.box(g.inner, cu0 + 0.2f, cu0 + 0.26f, v - 0.02f, v + 0.02f, 1.32f, 1.36f, f.chrome);
        g.box(g.inner, cu0 + 0.13f, cu0 + 0.17f, v - 0.02f, v + 0.02f, 1.45f, 1.62f, {-1, handles[k], Material::Interior});
    }
    g.box(g.inner, cu0 + 0.15f, cu0 + 0.45f, tapV - 0.65f, tapV + 0.65f, 1.1f, 1.12f, f.blackMetal);
    for (float v = b0 + 0.6f; v < b1 - 0.3f; v += 0.75f)
        g.fit(FurnitureId::BarStool, cu1 + 0.55f, v, 0.0f, -1, 0);
    const float regV = b0 + 0.5f;
    g.box(g.inner, cu0 + 0.05f, cu0 + 0.4f, regV - 0.22f, regV + 0.22f, 1.1f, 1.22f, f.blackMetal);
    g.box(g.inner, cu0 + 0.05f, cu0 + 0.09f, regV - 0.18f, regV + 0.18f, 1.22f, 1.48f, f.blackMetal);
    g.box(g.inner, cu0 + 0.09f, cu0 + 0.095f, regV - 0.16f, regV + 0.16f, 1.25f, 1.45f, {-1, {0.25f, 0.6f, 0.4f}, Material::Emissive});
    g.spot(SpotKind::Register, cu1 + 0.5f, regV, 0.0f, 2.2f, 0);
    // Bar dice: the leather cup and five dice live by the till; the stool next to it is where you shake.
    g.spot(SpotKind::BarDice, cu1 + 0.5f, regV + 0.95f, 0.0f, 1.2f, 0, -1.0f, 0.0f);
    g.box(g.inner, cu0 + 0.5f, cu0 + 0.58f, regV + 0.55f, regV + 0.63f, 1.1f, 1.2f, {-1, {0.2f, 0.1f, 0.05f}, Material::Interior}); // the cup
    // The TV over the end of the bar, the game on.
    g.box(g.inner, cu0 - 0.3f, cu0 - 0.22f, b1 - 0.2f, b1 + 1.0f, 2.4f, 3.08f, f.blackMetal);
    g.box(g.inner, cu0 - 0.221f, cu0 - 0.215f, b1 - 0.15f, b1 + 0.95f, 2.44f, 3.04f, {-1, {0.2f, 0.45f, 0.25f}, Material::Emissive});
    for (float v = b0 + 0.8f; v < b1; v += 2.0f)
        g.hang(FurnitureId::PendantLamp, cu0 + 0.2f, v, H, 1.0f);

    // --- Booths down the right: high-backed benches, a table between each pair.
    const Style vinyl{-1, {0.42f, 0.08f, 0.07f}, Material::Interior};
    for (float v = 1.6f; v + 2.0f < barEnd; v += 2.3f) {
        const float u0 = W - t - 1.6f, u1 = W - t;
        for (int side = 0; side < 2; ++side) {
            const float v0 = side == 0 ? v : v + 1.55f;
            g.box(g.inner, u0, u1, v0, v0 + 0.5f, 0.0f, 0.46f, vinyl);                             // seat
            const float back0 = side == 0 ? v0 : v0 + 0.38f;
            g.box(g.inner, u0, u1, back0, back0 + 0.12f, 0.46f, 1.25f, vinyl);                     // back
            g.box(g.inner, u0, u1, back0 - 0.01f, back0 + 0.13f, 1.25f, 1.3f, f.darkWood);         // its cap
        }
        g.box(g.inner, u0 + 0.15f, u1 - 0.05f, v + 0.62f, v + 1.43f, 0.72f, 0.76f, f.wood); // table top
        g.box(g.inner, (u0 + u1) * 0.5f - 0.05f, (u0 + u1) * 0.5f + 0.05f, v + 0.98f, v + 1.08f, 0.0f, 0.72f, f.blackMetal);
        g.box(g.inner, u1 - 0.02f, u1, v + 0.85f, v + 1.2f, 1.6f, 1.9f, {-1, {1.0f, 0.75f, 0.45f}, Material::Emissive}); // sconce
    }
    // The jukebox at the end of the booths: wood cabinet, lit dome.
    const float jv = barEnd - 0.8f;
    g.box(g.inner, W - t - 0.7f, W - t, jv - 0.5f, jv + 0.5f, 0.0f, 1.5f, f.darkWood);
    g.box(g.inner, W - t - 0.72f, W - t - 0.7f, jv - 0.42f, jv + 0.42f, 0.9f, 1.45f, {-1, {1.0f, 0.55f, 0.2f}, Material::Emissive});
    g.box(g.inner, W - t - 0.72f, W - t - 0.7f, jv - 0.42f, jv + 0.42f, 0.15f, 0.55f, {-1, {0.3f, 0.15f, 0.6f}, Material::Emissive});
    for (float lu = 2.5f; lu < W - 1.5f; lu += 3.2f)
        g.light(lu, barEnd * 0.5f, H, 0.5f, 0.5f);

    // --- The game room: through a wide opening, the pool table under its lamp, the dart board.
    g.wall(g.shell, true, barEnd, barEnd + 0.15f, t, W - t, 0.0f, H, {{2.8f, W - 1.4f, 0.0f, 2.5f}}, f.darkWood, f.darkWood, false);
    g.room(t, W - t, barEnd, backWall, 0.0f, H);
    const float tu = W * 0.5f + 0.4f, tv = barEnd + (backWall - barEnd) * 0.5f; // the table's centre
    poolTable(g, f, tu, tv);
    g.spot(SpotKind::PoolTable, tu, tv, 0.0f, 2.2f, 0, 0.0f, 1.0f);
    // A cue rack on the left wall, cues standing in it, a chalk cup.
    g.box(g.inner, t, t + 0.06f, tv - 0.7f, tv + 0.7f, 0.6f, 0.68f, f.darkWood);
    g.box(g.inner, t, t + 0.06f, tv - 0.7f, tv + 0.7f, 1.5f, 1.58f, f.darkWood);
    for (int k = 0; k < 8; ++k) {
        const float v = tv - 0.6f + float(k) * 0.17f;
        g.box(g.inner, t + 0.08f, t + 0.1f, v - 0.008f, v + 0.008f, 0.08f, 1.55f, f.wood);       // shaft
        g.box(g.inner, t + 0.076f, t + 0.104f, v - 0.013f, v + 0.013f, 0.08f, 0.55f, f.darkWood); // butt
    }
    // The dart board on the right wall, its cabinet doors open, a rubber mat and the oche (7' 9.25").
    const float dv = barEnd + 1.6f;
    g.box(g.inner, W - t - 0.05f, W - t, dv - 0.42f, dv + 0.42f, 1.31f, 2.15f, f.darkWood);
    g.box(g.inner, W - t - 0.09f, W - t - 0.05f, dv - 0.23f, dv + 0.23f, 1.5f, 1.96f, {-1, {0.1f, 0.09f, 0.08f}, Material::Interior});
    // (the board's face itself is drawn by activities/DartsView: sixty-two beds and the number ring)
    g.box(g.inner, W - t - 2.6f, W - t, dv - 0.45f, dv + 0.45f, 0.02f, 0.03f, {-1, {0.08f, 0.08f, 0.08f}, Material::Plain});
    g.box(g.inner, W - t - 2.37f - 0.05f, W - t - 2.37f, dv - 0.35f, dv + 0.35f, 0.03f, 0.05f, f.chrome);
    g.spot(SpotKind::Dartboard, W - t - 0.095f - 2.37f, dv, 0.0f, 1.2f, 0, 1.0f, 0.0f); // at the oche, facing the board
    // Table shuffleboard along the back of the game room, between the washroom doors.
    const float su0 = std::max(t + 3.9f, 3.0f), scu = su0 + 3.353f, scv = backWall - 0.75f;
    shuffleboardTable(g, f, scu, scv);
    g.spot(SpotKind::Shuffleboard, scu, scv, 0.0f, 4.0f, 0, 1.0f, 0.0f);
    // The score abacus over it: a wire of red beads and one of blue on a board.
    g.box(g.inner, scu - 0.7f, scu + 0.7f, backWall - 0.03f, backWall, 1.55f, 1.85f, f.darkWood);
    for (int k = 0; k < 2; ++k) {
        const float y = 1.65f + float(k) * 0.1f;
        g.box(g.inner, scu - 0.65f, scu + 0.65f, backWall - 0.05f, backWall - 0.04f, y - 0.002f, y + 0.002f, f.chrome);
        for (int b = 0; b < 15; ++b) {
            const float u = scu - 0.62f + float(b) * 0.04f + (b >= 5 ? 0.25f : 0.0f);
            g.box(g.inner, u, u + 0.03f, backWall - 0.065f, backWall - 0.03f, y - 0.015f, y + 0.015f,
                  {-1, k == 0 ? glm::vec3(0.7f, 0.08f, 0.06f) : glm::vec3(0.08f, 0.18f, 0.6f), Material::Interior});
        }
    }
    g.box(g.inner, W - t - 0.03f, W - t, dv + 0.6f, dv + 1.2f, 1.2f, 2.0f, {-1, {0.1f, 0.1f, 0.12f}, Material::Interior}); // chalk scoreboard
    for (float lu = 2.0f; lu < W - 1.0f; lu += 4.0f)
        g.light(lu, barEnd + 0.8f, H, 0.4f, 0.4f);

    // --- Back: washrooms and the alley door.
    g.wall(g.shell, true, backWall, backWall + 0.15f, t, W - t, 0.0f, H, {{1.2f, 2.1f, 0.0f, 2.1f}, {W - 2.3f, W - 1.3f, 0.0f, 2.1f}},
           f.darkWood, f.plaster, false);
    g.door(true, 1.2f, backWall + 0.075f, 0.0f, 0.9f, 2.05f, 1.0f, DoorSpec::Lock::Always, {-1, {0.25f, 0.16f, 0.1f}, Material::Plain});
    g.door(true, W - 2.3f, backWall + 0.075f, 0.0f, 1.0f, 2.05f, 1.0f, DoorSpec::Lock::Never, {-1, {0.25f, 0.16f, 0.1f}, Material::Plain});
    g.room(t, W - t, backWall, D - t, 0.0f, H);
    g.light(W * 0.5f, (backWall + D) * 0.5f, H, 0.8f, 0.3f);
    for (int k = 0; k < 4; ++k)
        g.fit(FurnitureId::CardboardBox, 1.0f + float(k % 2) * 0.6f, D - 0.8f - float(k / 2) * 0.55f, 0.0f, 0, 1); // empties

    // Staff: the bartender (guards the till), a regular on a stool, the pool hustler by the table,
    // a darts player at the oche.
    g.staff(cu0 - 0.6f, regV + 0.6f, 0.0f, 1, 0, 11, 0);
    g.staff(cu1 + 0.55f, b0 + 2.1f, 0.0f, -1, 0, 6);
    g.staff(tu - 1.15f, tv + 0.4f, 0.0f, 1, 0, 17);
    g.staff(W - t - 2.6f, dv + 0.6f, 0.0f, 1, 0, 9);
    g.staff(su0 - 0.55f, scv - 0.75f, 0.0f, 1, 0, 4); // the shuffleboard regular, by the near end

    g.d.entrance = g.P(doorU + doorW * 0.5f, -2.2f, 0.0f);
    g.d.entranceYaw = g.yawFacing(0, 1);
    g.d.inside = g.P(doorU + doorW * 0.5f, 1.4f, 0.0f);
    g.box(g.far, 0.0f, W, 0.0f, D, 0.0f, H + 1.4f, brick);
}

// Kessick Yard Beer Garden (gigs J8): an open-air garden behind a board fence off the street. Gravel
// underfoot, long picnic tables under string lights and market umbrellas, a bar shack with a shed roof
// at the back, and two bags lanes down the side (boards 27 ft apart, drawn by activities/CornholeView).
void designKessickYard(Designer& g, const Finishes& f, uint64_t seed)
{
    const float W = g.W, D = std::min(g.D, 30.0f), t = 0.08f, fenceH = 1.9f;
    const float gateW = 1.6f, gateU = std::max(6.4f, W * 0.5f - 0.8f); // clear of the bags lanes on the left
    Random rng(seed);
    const Style boards = tinted(f.wood, {0.62f, 0.5f, 0.4f});
    const Style gravel{f.roof.tex, {1.15f, 1.05f, 0.92f}, Material::Plain}; // the gravel texture, warmed to pea gravel
    // The fence: vertical boards on posts, the gate in front, a sign board over it.
    g.wall(g.shell, true, 0.0f, t, 0.0f, W, 0.0f, fenceH, {{gateU, gateU + gateW, 0.0f, fenceH}}, boards, boards);
    g.wall(g.shell, false, 0.0f, t, t, D, 0.0f, fenceH, {}, boards, boards);
    g.wall(g.shell, false, W - t, W, t, D, 0.0f, fenceH, {}, boards, boards);
    g.wall(g.shell, true, D - t, D, t, W - t, 0.0f, fenceH, {}, boards, boards);
    for (float u = 0.0f; u <= W; u += 2.4f) // posts with caps
        g.box(g.shell, u - 0.05f, u + 0.05f, -0.03f, t + 0.03f, 0.0f, fenceH + 0.08f, f.darkWood);
    g.box(g.shell, gateU - 0.2f, gateU + gateW + 0.2f, -0.06f, 0.02f, fenceH + 0.1f, fenceH + 0.75f, {-1, {0.1f, 0.22f, 0.14f}, Material::Plain});
    g.box(g.shell, gateU - 0.05f, gateU + gateW + 0.05f, -0.07f, -0.06f, fenceH + 0.3f, fenceH + 0.55f, {-1, {0.95f, 0.85f, 0.55f}, Material::Emissive});
    g.door(true, gateU, t * 0.5f, 0.0f, gateW, fenceH, 1.0f, DoorSpec::Lock::Never, boards);
    // Underfoot: pea gravel, a paved strip in from the gate to the bar.
    g.floor(g.shell, t, W - t, t, D - t, 0.05f, gravel);
    g.floor(g.shell, gateU, gateU + gateW, t, D - 4.0f, 0.06f, f.concrete);

    // The bar shack across the back: a counter under a shed roof, taps, a cooler, the menu board.
    const float shack = D - 3.4f;
    g.box(g.inner, 1.0f, W - 1.0f, shack, shack + 0.6f, 0.0f, 1.05f, f.darkWood);
    g.box(g.inner, 0.95f, W - 0.95f, shack - 0.08f, shack + 0.65f, 1.05f, 1.1f, f.wood);
    g.box(g.inner, 1.0f, W - 1.0f, D - t - 0.3f, D - t, 0.0f, 2.6f, f.darkWood);                       // the back wall of it
    g.box(g.shell, 0.8f, W - 0.8f, shack - 0.6f, D - t, 2.6f, 2.75f, {-1, {0.25f, 0.26f, 0.28f}, Material::Metal}); // tin roof
    for (float u : {1.0f, W - 1.0f})
        g.box(g.inner, u - 0.08f, u + 0.08f, shack - 0.55f, shack - 0.4f, 0.0f, 2.6f, f.darkWood);
    for (int k = 0; k < 8; ++k) { // tap handles along the back bar
        const float u = W * 0.5f - 1.4f + float(k) * 0.4f;
        g.box(g.inner, u - 0.02f, u + 0.02f, D - t - 0.36f, D - t - 0.3f, 1.25f, 1.45f,
              {-1, glm::vec3(rng.range(0.1f, 0.9f), rng.range(0.1f, 0.6f), rng.range(0.05f, 0.4f)), Material::Interior});
    }
    g.box(g.inner, W * 0.5f - 1.6f, W * 0.5f + 1.6f, D - t - 0.32f, D - t - 0.3f, 1.6f, 2.4f, {-1, {0.06f, 0.07f, 0.06f}, Material::Interior}); // chalk menu
    g.spot(SpotKind::Register, W * 0.5f + 2.0f, shack - 0.5f, 0.0f, 2.2f, 0);
    g.staff(W * 0.5f + 2.0f, D - t - 0.8f, 0.0f, 0, -1, 11, 0);

    // The bags lanes down the left side: each lane's middle, facing down the garden (boards drawn by the game).
    const float laneLen = 8.2296f + 1.2192f * 2.0f;
    const float laneV0 = 1.5f, laneMid = laneV0 + laneLen * 0.5f;
    for (int lane = 0; lane < 2; ++lane) {
        const float lu = 1.6f + float(lane) * 2.6f;
        g.spot(SpotKind::Cornhole, lu, laneMid, 0.0f, 6.0f, lane, 0.0f, 1.0f);
    }
    // The regulars by the far boards (the bags crowd), one per lane.
    g.staff(1.6f + 1.0f, laneV0 + laneLen - 0.4f, 0.0f, 0, -1, 4);
    g.staff(1.6f + 2.6f + 1.0f, laneV0 + laneLen - 0.4f, 0.0f, 0, -1, 9);

    // Picnic tables down the right: long tables, benches both sides, an umbrella over every other.
    for (float v = 2.5f; v + 2.2f < shack - 1.0f; v += 3.2f) {
        const float u0 = W * 0.5f + 1.2f, u1 = W - 1.2f;
        if (u1 - u0 < 2.0f)
            break;
        g.box(g.inner, u0, u1, v, v + 0.8f, 0.72f, 0.77f, f.wood);                       // top
        for (float bv : {v - 0.45f, v + 0.95f})
            g.box(g.inner, u0, u1, bv, bv + 0.3f, 0.42f, 0.46f, f.wood);                 // benches
        for (float u : {u0 + 0.3f, u1 - 0.3f})
            g.box(g.inner, u - 0.05f, u + 0.05f, v - 0.45f, v + 1.25f, 0.0f, 0.72f, f.darkWood); // A-frame legs
        if (int(v) % 2 == 0) {
            const float cu = (u0 + u1) * 0.5f, cv = v + 0.4f;
            g.box(g.inner, cu - 0.025f, cu + 0.025f, cv - 0.025f, cv + 0.025f, 0.77f, 2.4f, f.steel);
            g.box(g.inner, cu - 1.3f, cu + 1.3f, cv - 1.3f, cv + 1.3f, 2.4f, 2.45f, {-1, {0.75f, 0.12f, 0.1f}, Material::Plain});
        }
    }
    // String lights zigzagging across on wires: warm bulbs every half metre.
    for (int k = 0; k < 5; ++k) {
        const float v = 2.0f + float(k) * (shack - 3.0f) / 4.0f;
        for (float u = 0.6f; u < W - 0.6f; u += 0.5f) {
            const float sag = 2.9f - 0.35f * std::sin(3.14159f * u / W);
            g.box(g.inner, u - 0.03f, u + 0.03f, v - 0.03f, v + 0.03f, sag - 0.07f, sag, {-1, {1.0f, 0.78f, 0.45f}, Material::Emissive});
        }
    }
    for (float u = 2.0f; u < W - 1.0f; u += 4.0f)
        g.light(u, shack * 0.5f, 3.0f, 0.6f, 0.6f);
    g.room(t, W - t, t, D - t, 0.0f, 3.2f);

    g.d.entrance = g.P(gateU + gateW * 0.5f, -2.2f, 0.0f);
    g.d.entranceYaw = g.yawFacing(0, 1);
    g.d.inside = g.P(gateU + gateW * 0.5f, 1.4f, 0.0f);
    g.box(g.far, 0.0f, W, 0.0f, D, 0.0f, fenceH, boards);
}

// Check Point Chess Pavilion (gigs J8): a lakefront park pavilion, open on every side. A long concrete
// canopy on slim round-cornered columns shades six stone chess tables (granite tops with the board inlaid,
// two concrete stools each); the regulars hold the far stool of every table and play anyone for money.
// Lawn round it, a paved plaza underneath, benches for the kibitzers, bins, park lamps, the name on the fascia.
void designCheckPoint(Designer& g, const Finishes& f, uint64_t seed)
{
    const float W = g.W, D = std::min(g.D, 30.0f);
    Random rng(seed);
    (void)rng;
    const Style concrete{f.concrete.tex, {0.92f, 0.9f, 0.86f}, Material::Plain};
    const Style paint{-1, {0.18f, 0.42f, 0.44f}, Material::Plain}; // the canopy's lakefront teal fascia
    const Style granite = f.granite;
    const Style light{-1, {activities::kChessLight[0], activities::kChessLight[1], activities::kChessLight[2]}, Material::Interior};
    const Style dark{-1, {activities::kChessDark[0], activities::kChessDark[1], activities::kChessDark[2]}, Material::Interior};
    // Ground: lawn over the whole lot, the plaza paved under and round the canopy, a path in from the street.
    g.floor(g.shell, 0.0f, W, 0.0f, D, 0.02f, f.grass);
    const float px0 = 2.0f, px1 = W - 2.0f, pv0 = 3.0f, pv1 = std::min(D - 2.0f, 15.0f);
    g.floor(g.shell, px0, px1, pv0, pv1, 0.05f, concrete);
    g.floor(g.shell, W * 0.5f - 1.2f, W * 0.5f + 1.2f, 0.0f, pv0, 0.05f, concrete);
    // The canopy: a slab on two rows of columns, a teal fascia with the name lit along the street side.
    const float cu0 = px0 + 0.8f, cu1 = px1 - 0.8f, cv0 = pv0 + 1.0f, cv1 = pv1 - 1.0f, roofY = 3.3f;
    g.box(g.shell, cu0 - 0.6f, cu1 + 0.6f, cv0 - 0.6f, cv1 + 0.6f, roofY, roofY + 0.22f, concrete, true);
    for (float v : {cv0 - 0.6f, cv1 + 0.6f})
        g.box(g.shell, cu0 - 0.62f, cu1 + 0.62f, v - 0.03f, v + 0.03f, roofY - 0.08f, roofY + 0.42f, paint);
    for (float u : {cu0 - 0.6f, cu1 + 0.6f})
        g.box(g.shell, u - 0.03f, u + 0.03f, cv0 - 0.62f, cv1 + 0.62f, roofY - 0.08f, roofY + 0.42f, paint);
    g.box(g.shell, W * 0.5f - 2.4f, W * 0.5f + 2.4f, cv0 - 0.64f, cv0 - 0.63f, roofY + 0.02f, roofY + 0.34f,
          {-1, {0.98f, 0.92f, 0.78f}, Material::Emissive}); // the name board's lit panel (CHECK POINT)
    const int cols = std::max(2, int((cu1 - cu0) / 3.2f) + 1);
    for (int k = 0; k < cols; ++k) {
        const float u = cu0 + (cu1 - cu0) * float(k) / float(cols - 1);
        for (float v : {cv0, cv1}) {
            g.box(g.shell, u - 0.14f, u + 0.14f, v - 0.14f, v + 0.14f, 0.05f, roofY, concrete);
            g.box(g.shell, u - 0.17f, u + 0.17f, v - 0.17f, v + 0.17f, 0.05f, 0.35f, concrete); // the plinth
        }
    }
    for (float u = cu0 + 1.6f; u < cu1 - 1.0f; u += 3.2f)
        g.light(u, (cv0 + cv1) * 0.5f, roofY - 0.01f, 0.25f, 1.4f);

    // The tables: two rows of three, Teo's stool to -u, the regular's to +u. Each: a pedestal, a granite
    // top with a bevelled edge, the 8 x 8 inlay (a1 dark at white's left, whichever side white is), stools.
    const float S = activities::ParkChess::kSquare, top = activities::ParkChess::kTableTop;
    const int perRow = std::clamp(int((cu1 - cu0) / 2.6f), 1, 3);
    const float rowV[2] = {cv0 + (cv1 - cv0) * 0.3f, cv0 + (cv1 - cv0) * 0.72f};
    const int looks[6] = {7, 13, 2, 19, 5, 22};
    int index = 0;
    for (int row = 0; row < 2; ++row)
        for (int k = 0; k < perRow; ++k, ++index) {
            const float tu = cu0 + (cu1 - cu0) * (float(k) + 0.5f) / float(perRow), tv = rowV[row];
            g.box(g.inner, tu - 0.16f, tu + 0.16f, tv - 0.16f, tv + 0.16f, 0.05f, top - 0.06f, concrete);      // pedestal
            g.box(g.inner, tu - 0.26f, tu + 0.26f, tv - 0.26f, tv + 0.26f, 0.05f, 0.12f, concrete);           // its foot
            g.box(g.inner, tu - 0.38f, tu + 0.38f, tv - 0.38f, tv + 0.38f, top - 0.06f, top - 0.012f, granite); // the slab
            g.box(g.inner, tu - 0.37f, tu + 0.37f, tv - 0.37f, tv + 0.37f, top - 0.012f, top - 0.001f, granite);
            // The inlay, and a darker border round it.
            g.box(g.inner, tu - 4.0f * S - 0.012f, tu + 4.0f * S + 0.012f, tv - 4.0f * S - 0.012f, tv + 4.0f * S + 0.012f, top - 0.001f,
                  top - 0.0004f, {-1, {0.1f, 0.1f, 0.1f}, Material::Interior});
            const glm::vec3 c = g.P(tu, tv, 0.0f), up(0.0f, 1.0f, 0.0f);
            const float yaw = g.yawFacing(1.0f, 0.0f);
            const glm::vec3 wf(std::sin(yaw), 0.0f, std::cos(yaw)), wr = glm::cross(wf, up);
            for (int i = 0; i < 8; ++i)
                for (int j = 0; j < 8; ++j) {
                    const float u0 = tu + (float(i) - 4.0f) * S, v0 = tv + (float(j) - 4.0f) * S;
                    const glm::vec3 w = g.P(u0 + S * 0.5f, v0 + S * 0.5f, 0.0f) - c;
                    const int file = int(std::lround(glm::dot(w, wr) / S + 3.5f)), rank = int(std::lround(glm::dot(w, wf) / S + 3.5f));
                    g.box(g.inner, u0, u0 + S, v0, v0 + S, top - 0.0004f, top, (file + rank) % 2 == 0 ? dark : light);
                }
            for (float side : {-1.0f, 1.0f}) // stools: a squat concrete drum each side
                g.box(g.inner, tu + side * 0.55f - 0.17f, tu + side * 0.55f + 0.17f, tv - 0.17f, tv + 0.17f, 0.05f, 0.47f, concrete);
            g.spot(SpotKind::ChessTable, tu, tv, 0.0f, 1.4f, index, 1.0f, 0.0f);
            g.staff(tu + 0.55f, tv, 0.05f, -1.0f, 0.0f, looks[index % 6]);
            g.d.staff.back().seat = 0.42f;
        }
    // Benches for the kibitzers along both long sides, bins at the ends, park lamps on the lawn.
    for (float v : {pv0 + 0.5f, pv1 - 0.5f})
        for (float u = px0 + 1.5f; u + 1.8f < px1 - 1.0f; u += 4.0f) {
            for (float lu : {u + 0.15f, u + 1.45f})
                g.box(g.inner, lu - 0.07f, lu + 0.07f, v - 0.22f, v + 0.22f, 0.05f, 0.42f, concrete);
            for (int sl = 0; sl < 4; ++sl)
                g.box(g.inner, u, u + 1.6f, v - 0.22f + float(sl) * 0.115f, v - 0.22f + float(sl) * 0.115f + 0.09f, 0.42f, 0.46f, f.darkWood);
        }
    for (float u : {px0 + 0.4f, px1 - 0.4f})
        g.box(g.inner, u - 0.22f, u + 0.22f, pv0 + 0.4f, pv0 + 0.84f, 0.05f, 0.95f, {-1, {0.12f, 0.24f, 0.16f}, Material::Plain});
    for (float u : {1.0f, W - 1.0f})
        for (float v : {1.5f, std::min(D - 1.5f, pv1 + 1.5f)}) {
            g.box(g.shell, u - 0.06f, u + 0.06f, v - 0.06f, v + 0.06f, 0.0f, 3.9f, f.blackMetal);
            g.box(g.shell, u - 0.2f, u + 0.2f, v - 0.2f, v + 0.2f, 3.9f, 4.3f, {-1, {1.0f, 0.9f, 0.7f}, Material::Emissive});
        }

    g.d.entrance = g.P(W * 0.5f, -2.0f, 0.0f);
    g.d.entranceYaw = g.yawFacing(0, 1);
    g.d.inside = g.P(W * 0.5f, pv0 + 0.6f, 0.0f);
    g.box(g.far, cu0 - 0.6f, cu1 + 0.6f, cv0 - 0.6f, cv1 + 0.6f, roofY, roofY + 0.22f, concrete);
}

// Bogey Bay Mini Golf (gigs J8): nine holes of adventure golf on a lakefront lot, a nautical theme (a
// striped lighthouse, rope-and-post fence, a lift bridge over a moat, a lagoon either side of a causeway,
// a mock El girder to putt under). Every rail, ramp, moat and post here is built from the same data the
// ball rolls on (activities/MiniGolf.h golfCourse()), so what Teo sees is what the ball feels.
void designBogeyBay(Designer& g, const Finishes& f, uint64_t seed)
{
    using activities::GolfHole;
    const float W = g.W, D = g.D;
    Random rng(seed);
    const float u0 = std::max(1.0f, (W - 21.0f) * 0.5f), v0 = 3.6f; // the course's corner
    const Style concrete{f.concrete.tex, {0.9f, 0.88f, 0.84f}, Material::Plain};
    const Style rail{-1, {0.45f, 0.3f, 0.18f}, Material::Interior};      // stained timber edging
    const Style railCap{-1, {0.55f, 0.38f, 0.22f}, Material::Interior};
    const glm::vec3 carpet{0.10f, 0.40f, 0.15f}, water{0.05f, 0.16f, 0.22f};
    MeshBuilder& mb = g.inner;
    auto at = [&](const GolfHole& h, glm::vec2 p, float y) { return g.P(u0 + h.offset.x + p.x, v0 + h.offset.y + p.y, y); };
    auto tri = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 col) {
        if (glm::cross(b - a, c - a).y < 0.0f)
            std::swap(b, c);
        mb.triangle(a, b, c, col, Material::Interior);
    };
    auto flatQuad = [&](const GolfHole& h, glm::vec2 a, glm::vec2 b, float ya, float yb, glm::vec3 col, bool alongY) {
        // a rectangle a..b, its height running ya -> yb along y (or x)
        const glm::vec3 p00 = at(h, {a.x, a.y}, ya), p10 = at(h, {b.x, a.y}, alongY ? ya : yb), p11 = at(h, {b.x, b.y}, yb),
                        p01 = at(h, {a.x, b.y}, alongY ? yb : ya);
        tri(p00, p10, p11, col);
        tri(p00, p11, p01, col);
    };
    // Ground: lawn, a paved apron along the street with the booth on it, the path round the holes.
    g.floor(g.shell, 0.0f, W, 0.0f, D, 0.02f, f.grass);
    g.floor(g.shell, 0.0f, W, 0.0f, v0 - 0.4f, 0.04f, concrete);
    for (int k = 0; k < 3; ++k) // paths between the columns of holes, from the apron up
        g.floor(g.shell, u0 + 7.0f * float(k) - 0.55f, u0 + 7.0f * float(k) + 0.45f, v0 - 0.4f, v0 + 27.0f, 0.035f, concrete);

    for (const GolfHole& h : activities::golfCourse()) {
        const activities::GolfBall probe(h);
        // The carpet: a fan from the outline's last corner (every outline is star-shaped from there).
        const auto& o = h.outline;
        for (size_t i = 0; i + 2 < o.size(); ++i)
            tri(at(h, o.back(), 0.06f), at(h, o[i], 0.06f), at(h, o[i + 1], 0.06f), carpet);
        // Ramps over it, with their skirts.
        for (const activities::GolfSlope& sl : h.slopes) {
            const float y0 = 0.063f + sl.base, y1 = 0.063f + sl.base + sl.grad.y * (sl.r.max.y - sl.r.min.y);
            flatQuad(h, sl.r.min, sl.r.max, y0, y1, carpet * 1.08f, true);
            for (float x : {sl.r.min.x, sl.r.max.x}) {
                const glm::vec3 a = at(h, {x, sl.r.min.y}, 0.06f), b = at(h, {x, sl.r.max.y}, 0.06f);
                const glm::vec3 c = at(h, {x, sl.r.max.y}, y1), d = at(h, {x, sl.r.min.y}, y0);
                mb.quad(a, b, c, d, {0.42f, 0.3f, 0.2f}, Material::Interior);
                mb.quad(a, d, c, b, {0.42f, 0.3f, 0.2f}, Material::Interior);
            }
        }
        // Water: a dark pool set into the carpet, coping round it.
        for (const activities::GolfRect& w : h.water) {
            flatQuad(h, w.min, w.max, 0.045f, 0.045f, water, true);
            for (float y : {w.min.y, w.max.y})
                g.box(g.inner, u0 + h.offset.x + w.min.x, u0 + h.offset.x + w.max.x, v0 + h.offset.y + y - 0.03f, v0 + h.offset.y + y + 0.03f, 0.03f,
                      0.07f, concrete);
        }
        // Rails: timber on edge along every side and inner wall, its top 9 cm over the carpet's highest point along it.
        auto railAlong = [&](glm::vec2 a, glm::vec2 b, glm::vec2 out, float thick) {
            float top = 0.0f;
            for (int k = 0; k <= 8; ++k)
                top = std::max(top, probe.heightAt(a + (b - a) * (float(k) / 8.0f) - out * 0.05f));
            const glm::vec2 lo = glm::min(a, b) + glm::min(out * thick, glm::vec2(0.0f)) - glm::abs(glm::vec2(out.y, out.x)) * 0.0f,
                            hi = glm::max(a, b) + glm::max(out * thick, glm::vec2(0.0f));
            const float ox = u0 + h.offset.x, oy = v0 + h.offset.y;
            g.box(g.inner, ox + lo.x - 0.001f, ox + hi.x + 0.001f, oy + lo.y - 0.001f, oy + hi.y + 0.001f, 0.0f, 0.06f + top + 0.09f, rail);
            g.box(g.inner, ox + lo.x - 0.008f, ox + hi.x + 0.008f, oy + lo.y - 0.008f, oy + hi.y + 0.008f, 0.06f + top + 0.09f, 0.06f + top + 0.105f,
                  railCap);
        };
        for (size_t i = 0; i < o.size(); ++i) {
            const glm::vec2 a = o[i], b = o[(i + 1) % o.size()], e = glm::normalize(b - a);
            railAlong(a, b, glm::vec2(e.y, -e.x), 0.06f); // outward of a counter-clockwise outline
        }
        for (const activities::GolfWall& w : h.walls) {
            const glm::vec2 e = glm::normalize(w.b - w.a);
            railAlong(w.a - glm::vec2(e.y, -e.x) * 0.03f, w.b - glm::vec2(e.y, -e.x) * 0.03f, glm::vec2(e.y, -e.x), 0.06f);
        }
        // Bumper posts: red, a white cap.
        for (const activities::GolfBumper& bp : h.bumpers) {
            mb.cylinder(at(h, bp.c, 0.06f), bp.r, 0.12f, {0.75f, 0.08f, 0.07f}, Material::Plain, 16);
            mb.cylinder(at(h, bp.c, 0.18f), bp.r * 0.9f, 0.02f, {0.95f, 0.95f, 0.93f}, Material::Plain, 16);
        }
        // The cup, its flag (numbered by colour round the course), the tee mat.
        mb.cylinder(at(h, h.cup, 0.0605f), 0.054f, 0.0015f, {0.02f, 0.02f, 0.02f}, Material::Interior, 20);
        const float cupY = probe.heightAt(h.cup);
        const glm::vec3 pole = at(h, h.cup + glm::vec2(0.0f, 0.0f), 0.062f + cupY);
        mb.cylinder(pole, 0.006f, 1.05f, {0.92f, 0.92f, 0.9f}, Material::Plain, 8);
        const glm::vec3 flagCol = glm::vec3(rng.range(0.6f, 0.95f), rng.range(0.1f, 0.8f), rng.range(0.05f, 0.4f));
        const glm::vec3 fx = g.dir(1.0f, 0.0f);
        mb.box(pole + glm::vec3(0.0f, 0.82f, 0.0f) + glm::min(fx * 0.28f, glm::vec3(0.0f)) - glm::vec3(0.002f, 0.0f, 0.002f),
               pole + glm::vec3(0.0f, 1.02f, 0.0f) + glm::max(fx * 0.28f, glm::vec3(0.0f)) + glm::vec3(0.002f, 0.0f, 0.002f), flagCol, Material::Plain);
        flatQuad(h, h.tee - glm::vec2(0.25f, 0.15f), h.tee + glm::vec2(0.25f, 0.15f), 0.064f + probe.heightAt(h.tee), 0.064f + probe.heightAt(h.tee),
                 {0.05f, 0.18f, 0.07f}, true);
        // The hole's sign by the tee: a white board on a post.
        const float su = u0 + h.offset.x + o[0].x - 0.35f, sv = v0 + h.offset.y + 0.6f;
        g.box(g.inner, su - 0.03f, su + 0.03f, sv - 0.03f, sv + 0.03f, 0.0f, 0.9f, f.darkWood);
        g.box(g.inner, su - 0.2f, su + 0.2f, sv - 0.02f, sv + 0.02f, 0.62f, 0.9f, {-1, {0.93f, 0.9f, 0.82f}, Material::Plain});
        if (h.name == "Under the El") {
            // The footings in concrete, the girder overhead on two steel posts, rivet-grey.
            for (float x0 : {2.0f, 3.16f})
                g.box(g.inner, u0 + h.offset.x + x0, u0 + h.offset.x + x0 + 0.84f, v0 + h.offset.y + 4.0f, v0 + h.offset.y + 5.2f, 0.0f, 0.55f, concrete);
            const Style girder{-1, {0.24f, 0.25f, 0.24f}, Material::Metal};
            for (float x : {1.5f, 4.5f})
                g.box(g.inner, u0 + h.offset.x + x - 0.12f, u0 + h.offset.x + x + 0.12f, v0 + h.offset.y + 4.48f, v0 + h.offset.y + 4.72f, 0.0f, 2.1f, girder);
            g.box(g.inner, u0 + h.offset.x + 1.2f, u0 + h.offset.x + 4.8f, v0 + h.offset.y + 4.3f, v0 + h.offset.y + 4.9f, 2.1f, 2.55f, girder);
            g.box(g.inner, u0 + h.offset.x + 1.2f, u0 + h.offset.x + 4.8f, v0 + h.offset.y + 4.32f, v0 + h.offset.y + 4.88f, 2.55f, 2.6f, f.darkWood); // ties
        }
    }
    // The lighthouse at the back corner: red and white bands, the lamp room lit.
    {
        const float lu = std::min(W - 1.6f, u0 + 21.0f + 0.4f), lv = std::min(D - 1.6f, v0 + 25.5f);
        for (int k = 0; k < 6; ++k) {
            const float r = 0.95f - float(k) * 0.08f;
            g.box(g.inner, lu - r, lu + r, lv - r, lv + r, float(k) * 0.75f, float(k + 1) * 0.75f,
                  {-1, k % 2 ? glm::vec3(0.95f, 0.95f, 0.92f) : glm::vec3(0.72f, 0.1f, 0.08f), Material::Plain});
        }
        g.box(g.inner, lu - 0.5f, lu + 0.5f, lv - 0.5f, lv + 0.5f, 4.5f, 5.2f, {-1, {1.0f, 0.92f, 0.6f}, Material::Emissive});
        g.box(g.inner, lu - 0.6f, lu + 0.6f, lv - 0.6f, lv + 0.6f, 5.2f, 5.35f, f.blackMetal);
    }
    // The fence: rope swags between timber posts, a gap at the booth.
    for (float u = 0.4f; u < W - 0.3f; u += 2.0f) {
        if (std::abs(u - W * 0.5f) < 1.5f)
            continue;
        g.box(g.shell, u - 0.06f, u + 0.06f, 0.2f, 0.32f, 0.0f, 0.95f, f.darkWood);
        if (u + 2.0f < W - 0.3f && std::abs(u + 2.0f - W * 0.5f) >= 1.5f)
            g.box(g.shell, u, u + 2.0f, 0.245f, 0.275f, 0.72f, 0.75f, {-1, {0.75f, 0.65f, 0.45f}, Material::Interior});
    }
    // The booth: a little clapboard hut on the apron with a service window, the putters racked beside it.
    const float bu = W * 0.5f + 3.0f, bv = 1.6f;
    g.box(g.inner, bu - 1.2f, bu + 1.2f, bv - 0.8f, bv + 0.8f, 0.0f, 0.95f, {-1, {0.85f, 0.88f, 0.9f}, Material::Plain});
    g.box(g.inner, bu - 1.2f, bu + 1.2f, bv - 0.8f, bv + 0.8f, 1.85f, 2.4f, {-1, {0.85f, 0.88f, 0.9f}, Material::Plain});
    for (float u : {bu - 1.2f, bu + 1.15f})
        g.box(g.inner, u, u + 0.05f, bv - 0.8f, bv + 0.8f, 0.95f, 1.85f, {-1, {0.85f, 0.88f, 0.9f}, Material::Plain});
    g.box(g.inner, bu - 1.2f, bu + 1.2f, bv + 0.75f, bv + 0.8f, 0.95f, 1.85f, {-1, {0.85f, 0.88f, 0.9f}, Material::Plain});
    g.box(g.inner, bu - 1.25f, bu + 1.25f, bv - 0.95f, bv - 0.75f, 0.95f, 1.0f, f.wood); // the counter
    g.box(g.inner, bu - 1.4f, bu + 1.4f, bv - 1.0f, bv + 1.0f, 2.4f, 2.5f, {-1, {0.15f, 0.35f, 0.55f}, Material::Plain}); // roof
    for (int k = 0; k < 8; ++k) {
        const float u = bu + 1.45f + float(k) * 0.07f;
        g.box(g.inner, u - 0.006f, u + 0.006f, bv - 0.5f, bv - 0.49f, 0.0f, 0.88f, {-1, {0.75f, 0.75f, 0.78f}, Material::Metal});
    }
    g.staff(bu, bv, 0.0f, 0.0f, -1.0f, 15, 0);
    g.spot(SpotKind::Register, bu, bv - 0.5f, 0.0f, 1.6f, 0);
    g.spot(SpotKind::MiniGolf, bu, bv - 1.4f, 0.0f, 1.6f, 0);
    g.spot(SpotKind::MiniGolf, u0, v0, 0.06f, 0.5f, 1); // on the carpet's surface: the ball's height 0
    g.spot(SpotKind::MiniGolf, u0 + 1.0f, v0, 0.06f, 0.5f, 2);
    g.spot(SpotKind::MiniGolf, u0, v0 + 1.0f, 0.06f, 0.5f, 3);
    for (float u = 2.0f; u < W - 1.0f; u += 6.0f)
        for (float v = v0 + 4.5f; v < v0 + 27.0f; v += 9.0f) {
            g.box(g.shell, u - 0.05f, u + 0.05f, v - 0.05f, v + 0.05f, 0.0f, 3.6f, f.blackMetal);
            g.box(g.shell, u - 0.18f, u + 0.18f, v - 0.18f, v + 0.18f, 3.6f, 3.9f, {-1, {1.0f, 0.9f, 0.7f}, Material::Emissive});
        }

    g.d.entrance = g.P(W * 0.5f, -2.0f, 0.0f);
    g.d.entranceYaw = g.yawFacing(0, 1);
    g.d.inside = g.P(W * 0.5f, 1.2f, 0.0f);
    g.box(g.far, 0.0f, W, 0.0f, D, 0.0f, 0.1f, {-1, carpet, Material::Plain});
}

// Sweet Spot Batting Cages (gigs J8): five cages side by side under a frame of galvanised pipe and black
// netting, a wheel pitching machine behind an L-screen at the end of each, a rubber mat and plate, the
// speed painted on a board over every gate, a token machine and benches out front.
// Lead Foot Raceway (gigs J8): an outdoor rental kart track that fills a whole
// block. The track's own centreline (activities/Karts.h) lays the asphalt, the
// kerbs and the tyre walls, so what you see is what the karts drive on.
void designLeadFoot(Designer& g, const Finishes& f, uint64_t seed)
{
    using V2 = glm::vec2;
    const activities::KartTrack& t = activities::kartTrack();
    const float W = g.W, D = g.D;
    Random rng(seed);
    // The walls span local 0.3..52.6 x 0.3..53.7: centre that in the plot.
    const float u0 = W * 0.5f - 26.45f, v0 = D * 0.5f - 27.0f;
    auto L = [&](V2 p, float y) { return g.P(u0 + p.x, v0 + p.y, y); };
    const Style asphalt{surfaces().asphalt, {0.62f, 0.62f, 0.64f}, Material::Plain};
    const Style apron{surfaces().asphalt, {0.85f, 0.85f, 0.86f}, Material::Plain};
    MeshBuilder& mb = g.inner;
    auto flat = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, const Style& s) {
        Designer::quadFacing(mb, a, b, c, d, {0, 1, 0}, s);
    };
    const size_t n = t.centre.size();
    auto tangent = [&](size_t i) { return glm::normalize(t.centre[(i + 1) % n] - t.centre[(i + n - 1) % n]); };
    auto leftOf = [&](size_t i) { const V2 e = tangent(i); return V2(-e.y, e.x); };
    // Ground: the block paved (old lot), grass in the infield pockets would need their outlines: paved it is.
    g.floor(g.shell, 0.0f, W, 0.0f, D, 0.02f, apron);
    // The racing surface: a ribbon 6 m wide, fresh dark asphalt, a white edge line each side.
    const float half = t.width * 0.5f;
    for (size_t i = 0; i < n; ++i) {
        const size_t j = (i + 1) % n;
        const V2 a = t.centre[i], b = t.centre[j], la = leftOf(i), lb = leftOf(j);
        flat(L(a - la * half, 0.04f), L(b - lb * half, 0.04f), L(b + lb * half, 0.04f), L(a + la * half, 0.04f), asphalt);
        for (float side : {-1.0f, 1.0f}) {
            const float o0 = side * (half - 0.25f), o1 = side * (half - 0.15f);
            flat(L(a + la * o0, 0.045f), L(b + lb * o0, 0.045f), L(b + lb * o1, 0.045f), L(a + la * o1, 0.045f),
                 {-1, {0.85f, 0.85f, 0.82f}, Material::Plain});
        }
    }
    // Kerbs: red and white, on the inside of every real corner, a metre a block.
    for (size_t i = 0; i < n; ++i) {
        const float k = t.curvature[i];
        if (std::abs(k) < 0.09f)
            continue;
        const size_t j = (i + 1) % n;
        const float side = k > 0.0f ? 1.0f : -1.0f; // the inside: left in a left-hander
        const V2 a = t.centre[i], b = t.centre[j], la = leftOf(i), lb = leftOf(j);
        const glm::vec3 col = (i / 1) % 2 ? glm::vec3(0.75f, 0.07f, 0.06f) : glm::vec3(0.92f, 0.92f, 0.9f);
        flat(L(a + la * side * (half - 0.7f), 0.06f), L(b + lb * side * (half - 0.7f), 0.06f), L(b + lb * side * half, 0.07f),
             L(a + la * side * half, 0.07f), {-1, col, Material::Plain});
    }
    // The start/finish line: a chequered band across the straight, and the grid's slots behind it.
    {
        const V2 c = t.at(0.0f), e = glm::normalize(t.at(0.5f) - t.at(-0.5f)), l(-e.y, e.x);
        for (int r = 0; r < 2; ++r)
            for (int q = 0; q < 12; ++q) {
                const float o0 = -half + 0.5f * float(q), a0 = 0.3f * float(r) - 0.3f;
                const glm::vec3 col = (q + r) % 2 ? glm::vec3(0.05f) : glm::vec3(0.93f);
                flat(L(c + l * o0 + e * a0, 0.05f), L(c + l * o0 + e * (a0 + 0.3f), 0.05f), L(c + l * (o0 + 0.5f) + e * (a0 + 0.3f), 0.05f),
                     L(c + l * (o0 + 0.5f) + e * a0, 0.05f), {-1, col, Material::Plain});
            }
        for (int slot = 0; slot < 6; ++slot) {
            const float s = -4.0f - float(slot / 2) * 3.5f;
            const V2 p = t.at(s), es = glm::normalize(t.at(s + 0.5f) - t.at(s - 0.5f)), ls(-es.y, es.x);
            const V2 m = p + ls * (slot % 2 ? -1.3f : 1.3f) + es * 0.9f;
            flat(L(m - ls * 0.6f, 0.05f), L(m - ls * 0.6f + es * 0.08f, 0.05f), L(m + ls * 0.6f + es * 0.08f, 0.05f), L(m + ls * 0.6f, 0.05f),
                 {-1, {0.9f, 0.9f, 0.88f}, Material::Plain});
        }
        // The gantry over the line: two posts, a beam, the five-light box (activities/KartView lights it).
        for (float side : {-1.0f, 1.0f}) {
            const glm::vec3 base = L(c + l * side * (half + 0.9f), 0.0f);
            mb.cylinder(base, 0.09f, 3.6f, {0.15f, 0.15f, 0.16f}, Material::Plain, 12);
        }
        const glm::vec3 b0 = L(c - l * (half + 0.9f), 3.3f), b1 = L(c + l * (half + 0.9f), 3.3f);
        const glm::vec3 up(0.0f, 1.0f, 0.0f), along = glm::normalize(b1 - b0), across = glm::cross(up, along);
        const size_t first = mb.vertexCount();
        mb.box({-glm::length(b1 - b0) * 0.5f, -0.12f, -0.12f}, {glm::length(b1 - b0) * 0.5f, 0.12f, 0.12f}, {0.15f, 0.15f, 0.16f}, Material::Plain,
               false);
        mb.box({-0.8f, -0.55f, -0.16f}, {0.8f, -0.12f, 0.16f}, {0.04f, 0.04f, 0.045f}, Material::Plain, false);
        mb.transformFrom(first, glm::mat3(along, up, across), (b0 + b1) * 0.5f);
    }
    // Tyre walls: stacks of three old tyres just off each edge, white-painted ones on the corners'
    // outsides so you see them coming. Where two parts of the track run close, one wall serves both.
    std::vector<V2> stacks;
    for (float side : {-1.0f, 1.0f}) {
        // Walk each edge in small steps and set a stack down every tyre's width, so they touch.
        V2 last(1e9f);
        for (float sAlong = 0.0f; sAlong < t.length; sAlong += 0.05f) {
            const V2 c0 = t.at(sAlong), e = glm::normalize(t.at(sAlong + 0.5f) - t.at(sAlong - 0.5f)), l(-e.y, e.x);
            const V2 p = c0 + l * side * (half + 0.36f);
            if (glm::length(p - last) < 0.6f)
                continue;
            bool skip = false;
            for (size_t m = 0; m < n && !skip; ++m) {
                const float ds = std::abs(t.along[m] - sAlong);
                if (std::min(ds, t.length - ds) > 6.0f && glm::length(t.centre[m] - p) < half + 0.32f)
                    skip = true;
            }
            for (size_t q = stacks.size() > 400 ? stacks.size() - 400 : 0; q < stacks.size() && !skip; ++q)
                if (glm::length(stacks[q] - p) < 0.5f)
                    skip = true;
            const V2 gate = p - V2(27.0f, 4.0f); // the walk-in gap across the start straight
            if (std::abs(gate.x) < 1.3f && std::abs(gate.y) < 4.5f)
                skip = true;
            if (skip)
                continue;
            last = p;
            stacks.push_back(p);
            const float k = t.curvatureAt(sAlong);
            const bool outside = side * k < -0.08f;
            const bool white = outside && (stacks.size() % 2 == 0);
            for (int h = 0; h < 3; ++h) {
                const float r = 0.29f - 0.012f * float(h % 2) + 0.01f * rng.range(-1.0f, 1.0f);
                const glm::vec3 col = white ? glm::vec3(0.82f, 0.82f, 0.8f) : glm::vec3(0.035f, 0.035f, 0.038f);
                mb.cylinder(L(p, 0.2f * float(h)), r, 0.2f, col, Material::Plain, 10, false, h == 2);
            }
        }
    }
    // The infield pit: the booth on the inside of the start straight (walk in across the line),
    // the rental karts lined up beside it (drawn by activities/KartView), a timing screen.
    const V2 booth{27.0f, 11.0f};
    const float bu = u0 + booth.x, bv = v0 + booth.y;
    const Style hut{-1, {0.92f, 0.92f, 0.9f}, Material::Plain}, red{-1, {0.72f, 0.08f, 0.07f}, Material::Plain};
    g.box(g.inner, bu - 1.6f, bu + 1.6f, bv - 1.0f, bv + 1.0f, 0.0f, 1.0f, hut);
    g.box(g.inner, bu - 1.6f, bu + 1.6f, bv - 1.0f, bv + 1.0f, 2.0f, 2.5f, hut);
    for (float u : {bu - 1.6f, bu + 1.55f})
        g.box(g.inner, u, u + 0.05f, bv - 1.0f, bv + 1.0f, 1.0f, 2.0f, hut);
    g.box(g.inner, bu - 1.6f, bu + 1.6f, bv + 0.95f, bv + 1.0f, 1.0f, 2.0f, hut);
    g.box(g.inner, bu - 1.65f, bu + 1.65f, bv - 1.15f, bv - 0.95f, 1.0f, 1.05f, f.steel); // the counter
    g.box(g.inner, bu - 1.8f, bu + 1.8f, bv - 1.3f, bv + 1.2f, 2.5f, 2.62f, red);
    // Helmets on the shelf behind the counter: open-face rental lids in a run of colours.
    const glm::vec3 lids[] = {{0.85f, 0.85f, 0.85f}, {0.1f, 0.1f, 0.12f}, {0.75f, 0.1f, 0.08f}, {0.1f, 0.25f, 0.6f}, {0.9f, 0.75f, 0.1f}};
    g.box(g.inner, bu - 1.4f, bu + 1.4f, bv + 0.6f, bv + 0.95f, 1.35f, 1.38f, f.wood);
    for (int k = 0; k < 9; ++k)
        mb.ellipsoid(g.P(bu - 1.25f + 0.31f * float(k), bv + 0.78f, 1.5f), {0.13f, 0.12f, 0.14f}, lids[k % 5], Material::Plain, 12, 8);
    // The timing screen: a black panel on a post, its board lit (KartView writes the times on the HUD).
    g.box(g.inner, bu + 2.6f, bu + 2.7f, bv - 0.1f, bv + 0.0f, 0.0f, 2.2f, f.blackMetal);
    g.box(g.inner, bu + 1.9f, bu + 3.4f, bv - 0.16f, bv - 0.1f, 2.2f, 3.1f, f.blackMetal);
    g.box(g.inner, bu + 1.95f, bu + 3.35f, bv - 0.18f, bv - 0.16f, 2.25f, 3.05f, {-1, {0.15f, 0.55f, 0.25f}, Material::Emissive});
    g.staff(bu, bv + 0.3f, 0.0f, 0.0f, -1.0f, 6, 0);
    g.spot(SpotKind::Register, bu, bv - 0.6f, 0.0f, 1.6f, 0);
    g.spot(SpotKind::KartTrack, bu, bv - 1.6f, 0.0f, 1.6f, 0);
    g.spot(SpotKind::KartTrack, u0, v0, 0.0f, 0.5f, 1);
    g.spot(SpotKind::KartTrack, u0 + 1.0f, v0, 0.0f, 0.5f, 2);
    g.spot(SpotKind::KartTrack, u0, v0 + 1.0f, 0.0f, 0.5f, 3);
    // A marshal with a flag post at the gate.
    g.staff(u0 + 25.4f, v0 + 9.0f, 0.0f, 0.0f, -1.0f, 9, 0);
    // The perimeter: a block wall to knee height, a post-and-wire fence above it, the sign over the gate.
    const Style block{f.concrete.tex, {0.78f, 0.78f, 0.76f}, Material::Plain};
    for (int side = 0; side < 4; ++side) {
        const bool alongU = side < 2;
        const float fixed = side == 0 ? 0.0f : side == 1 ? D - 0.2f : side == 2 ? 0.0f : W - 0.2f;
        const float len = alongU ? W : D;
        for (float a = 0.0f; a < len - 0.01f; a += 3.0f) {
            const float a1 = std::min(len, a + 3.0f);
            const bool gate = side == 0 && a1 > u0 + 25.5f && a < u0 + 28.5f;
            if (gate)
                continue;
            if (alongU) {
                g.box(g.shell, a, a1, fixed, fixed + 0.2f, 0.0f, 0.6f, block);
                g.box(g.shell, a, a + 0.06f, fixed + 0.07f, fixed + 0.13f, 0.6f, 2.6f, f.steel);
                g.box(g.shell, a, a1, fixed + 0.08f, fixed + 0.12f, 2.55f, 2.6f, f.steel);
                for (float y : {1.2f, 1.9f})
                    g.box(g.inner, a, a1, fixed + 0.095f, fixed + 0.105f, y, y + 0.01f, f.steel); // tension wires
            } else {
                g.box(g.shell, fixed, fixed + 0.2f, a, a1, 0.0f, 0.6f, block);
                g.box(g.shell, fixed + 0.07f, fixed + 0.13f, a, a + 0.06f, 0.6f, 2.6f, f.steel);
                g.box(g.shell, fixed + 0.08f, fixed + 0.12f, a, a1, 2.55f, 2.6f, f.steel);
                for (float y : {1.2f, 1.9f})
                    g.box(g.inner, fixed + 0.095f, fixed + 0.105f, a, a1, y, y + 0.01f, f.steel);
            }
        }
    }
    for (float u : {u0 + 25.4f, u0 + 28.6f})
        g.box(g.shell, u - 0.12f, u + 0.12f, -0.12f, 0.12f, 0.0f, 4.4f, f.blackMetal);
    g.box(g.shell, u0 + 25.3f, u0 + 28.7f, -0.1f, 0.1f, 3.5f, 4.4f, {-1, {0.07f, 0.07f, 0.07f}, Material::Plain});
    if (const SignRef* sign = signNamed("LEAD FOOT RACEWAY"))
        wallSign(g.shell, g.P(u0 + 27.0f, -0.11f, 3.95f), g.dir(0, -1), 0.75f, *sign, 3.3f);
    // Floodlights: a mast in each corner, two lamps on a bar.
    for (V2 c : {V2{1.0f, 1.0f}, V2{W - 1.0f, 1.0f}, V2{1.0f, D - 1.0f}, V2{W - 1.0f, D - 1.0f}}) {
        g.box(g.shell, c.x - 0.12f, c.x + 0.12f, c.y - 0.12f, c.y + 0.12f, 0.0f, 9.0f, f.steel);
        g.box(g.shell, c.x - 0.9f, c.x + 0.9f, c.y - 0.08f, c.y + 0.08f, 9.0f, 9.15f, f.steel);
        for (float o : {-0.6f, 0.6f})
            g.box(g.shell, c.x + o - 0.28f, c.x + o + 0.28f, c.y - 0.2f, c.y + 0.2f, 8.75f, 9.0f, {-1, {1.0f, 0.97f, 0.9f}, Material::Emissive});
    }

    g.d.entrance = g.P(u0 + 27.0f, -2.0f, 0.0f);
    g.d.entranceYaw = g.yawFacing(0, 1);
    g.d.inside = g.P(u0 + 27.0f, 1.2f, 0.0f);
    g.box(g.far, 0.0f, W, 0.0f, D, 0.0f, 0.1f, {-1, {0.25f, 0.25f, 0.26f}, Material::Plain});
}

// Grindhouse Skate Plaza (gigs J8): a concrete street plaza in Wicker Row. The plaza's own shapes
// (activities/Skate.h: two quarter pipes facing each other, a funbox, a round rail, a waxed ledge)
// lay the concrete, so what you see is what the board rides. Out front, Wheel Bite: a shipping
// container turned skate shop, rental boards on the wall, its window onto the street.
void designGrindhouse(Designer& g, const Finishes& f, uint64_t seed)
{
    using V2 = glm::vec2;
    const activities::SkatePlaza& plaza = activities::skatePlaza();
    const float W = g.W, D = g.D;
    Random rng(seed);
    const float u0 = (W - activities::kSkateW) * 0.5f, v0 = std::max(5.5f, D - activities::kSkateD - 0.8f);
    auto L = [&](float x, float y, float z) { return g.P(u0 + x, v0 + y, z); };
    auto N = [&](glm::vec3 n) { return glm::normalize(g.dir(n.x, n.y) + glm::vec3(0.0f, n.z, 0.0f)); };
    MeshBuilder& mb = g.shell;
    const Style slab{f.concrete.tex, {0.86f, 0.85f, 0.82f}, Material::Plain};    // the plaza's poured, steel-trowelled slab
    const Style smooth{f.concrete.tex, {0.93f, 0.92f, 0.89f}, Material::Plain};  // ramps: smoother, paler, scuffed by wheels
    const Style sideWall{f.concrete.tex, {0.72f, 0.71f, 0.69f}, Material::Plain};
    const Style steel{-1, {0.62f, 0.63f, 0.66f}, Material::Metal};
    const Style joint{-1, {0.3f, 0.3f, 0.3f}, Material::Plain};
    auto quad = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec3 n, const Style& s) { Designer::quadFacing(mb, a, b, c, d, n, s); };
    // The ground: the street-side apron (broom-finished sidewalk) and the plaza's slab with saw-cut joints every 3 m.
    g.floor(g.shell, 0.0f, W, 0.0f, D, 0.02f, f.sidewalk);
    g.floor(g.shell, u0, u0 + activities::kSkateW, v0, v0 + activities::kSkateD, 0.03f, slab);
    for (float x = 3.0f; x < activities::kSkateW; x += 3.0f)
        g.box(g.inner, u0 + x - 0.006f, u0 + x + 0.006f, v0, v0 + activities::kSkateD, 0.03f, 0.033f, joint);
    for (float y = 3.0f; y < activities::kSkateD; y += 3.0f)
        g.box(g.inner, u0, u0 + activities::kSkateW, v0 + y - 0.006f, v0 + y + 0.006f, 0.03f, 0.033f, joint);
    // Quarter pipes: the transition laid as a strip of the ramp's own curve, steel coping on the lip, the deck
    // behind it, side walls closing the profile, a back wall down to the ground, a ladder up to each deck.
    for (const activities::SkateQuarter& q : plaza.quarters) {
        const float th = std::acos(1.0f - q.height / q.radius), ext = q.radius * std::sin(th);
        const int segs = 18;
        std::vector<float> ys, zs;
        for (int i = 0; i <= segs; ++i) {
            const float d = ext * (1.0f - float(i) / float(segs)); // out from the coping
            const float y = q.copingY + d * q.dir;
            ys.push_back(y);
            zs.push_back(plaza.height({(q.x0 + q.x1) * 0.5f, y}));
        }
        for (int i = 0; i < segs; ++i) {
            const float ym = (ys[size_t(i)] + ys[size_t(i + 1)]) * 0.5f;
            glm::vec3 n;
            plaza.height({(q.x0 + q.x1) * 0.5f, ym}, &n);
            quad(L(q.x0, ys[size_t(i)], zs[size_t(i)] + 0.03f), L(q.x1, ys[size_t(i)], zs[size_t(i)] + 0.03f),
                 L(q.x1, ys[size_t(i + 1)], zs[size_t(i + 1)] + 0.03f), L(q.x0, ys[size_t(i + 1)], zs[size_t(i + 1)] + 0.03f), N(n), smooth);
            // Side walls: the profile closed down to the ground at each end.
            for (float x : {q.x0, q.x1})
                quad(L(x, ys[size_t(i)], 0.03f), L(x, ys[size_t(i + 1)], 0.03f), L(x, ys[size_t(i + 1)], zs[size_t(i + 1)] + 0.03f),
                     L(x, ys[size_t(i)], zs[size_t(i)] + 0.03f), N({x == q.x0 ? -1.0f : 1.0f, 0.0f, 0.0f}), sideWall);
        }
        // Wheel scuffs: darker bands up the transition where everyone carves.
        for (int k = 0; k < 7; ++k) {
            const float x = rng.range(q.x0 + 2.0f, q.x1 - 2.0f), w = rng.range(0.3f, 0.9f);
            for (int i = 2; i < segs - 2; ++i)
                quad(L(x, ys[size_t(i)], zs[size_t(i)] + 0.034f), L(x + w, ys[size_t(i)], zs[size_t(i)] + 0.034f),
                     L(x + w, ys[size_t(i + 1)], zs[size_t(i + 1)] + 0.034f), L(x, ys[size_t(i + 1)], zs[size_t(i + 1)] + 0.034f),
                     N({0.0f, -q.dir, 1.0f}), {f.concrete.tex, {0.66f, 0.65f, 0.63f}, Material::Plain});
        }
        // The deck, its back wall and the coping (a 60 mm steel pipe set into the lip).
        const float yBack = q.copingY - q.deck * q.dir;
        const float ya = std::min(q.copingY, yBack), yb = std::max(q.copingY, yBack);
        g.box(g.shell, u0 + q.x0, u0 + q.x1, v0 + ya, v0 + yb, 0.0f, q.height + 0.03f, smooth);
        {
            const glm::vec3 a = L(q.x0, q.copingY, q.height + 0.03f), b = L(q.x1, q.copingY, q.height + 0.03f);
            const glm::vec3 along = glm::normalize(b - a), up(0.0f, 1.0f, 0.0f);
            mb.loft({{a, 0.03f, 0.03f, steel.color}, {b, 0.03f, 0.03f, steel.color}}, glm::cross(up, along), up, 10, Material::Metal);
        }
        // Deck rail along the back (a pipe guardrail), a steel ladder at one end.
        for (float x = q.x0 + 0.2f; x <= q.x1 - 0.19f; x += (q.x1 - q.x0 - 0.4f) / 7.0f)
            g.box(g.shell, u0 + x - 0.025f, u0 + x + 0.025f, v0 + yBack - 0.025f * q.dir - 0.025f, v0 + yBack - 0.025f * q.dir + 0.025f,
                  q.height, q.height + 1.0f, steel);
        g.box(g.shell, u0 + q.x0 + 0.2f, u0 + q.x1 - 0.2f, v0 + yBack - 0.05f * q.dir - 0.025f, v0 + yBack - 0.05f * q.dir + 0.025f,
              q.height + 0.97f, q.height + 1.02f, steel);
        for (float side : {0.0f, 0.5f})
            g.box(g.shell, u0 + q.x1 + 0.1f + side, u0 + q.x1 + 0.14f + side, v0 + yBack - 0.3f, v0 + yBack + 0.3f, 0.0f, q.height + 0.9f, steel);
        for (float z = 0.3f; z < q.height; z += 0.3f)
            g.box(g.shell, u0 + q.x1 + 0.1f, u0 + q.x1 + 0.64f, v0 + yBack - 0.02f, v0 + yBack + 0.02f, z, z + 0.035f, steel);
        // Neon under the lip of each deck's back wall (the plaza glows at night).
        const glm::vec3 neon = q.dir > 0.0f ? glm::vec3(1.0f, 0.18f, 0.62f) : glm::vec3(0.15f, 0.95f, 0.88f);
        g.box(g.inner, u0 + q.x0, u0 + q.x1, v0 + yBack - 0.04f * q.dir - 0.02f, v0 + yBack - 0.04f * q.dir + 0.02f, 0.15f, 0.19f,
              {-1, neon, Material::Emissive});
    }
    // The funbox: kicker ramps up both ends to a flat top, steel angle on its top corners, painted sides.
    for (const activities::SkateBox& b : plaza.boxes) {
        const float y1 = b.min.y + b.ramp, y2 = b.max.y - b.ramp, hgt = b.height + 0.03f;
        quad(L(b.min.x, b.min.y, 0.03f), L(b.max.x, b.min.y, 0.03f), L(b.max.x, y1, hgt), L(b.min.x, y1, hgt), N({0.0f, -b.height / b.ramp, 1.0f}), smooth);
        quad(L(b.min.x, y2, hgt), L(b.max.x, y2, hgt), L(b.max.x, b.max.y, 0.03f), L(b.min.x, b.max.y, 0.03f), N({0.0f, b.height / b.ramp, 1.0f}), smooth);
        quad(L(b.min.x, y1, hgt), L(b.max.x, y1, hgt), L(b.max.x, y2, hgt), L(b.min.x, y2, hgt), N({0.0f, 0.0f, 1.0f}), smooth);
        for (float x : {b.min.x, b.max.x}) {
            const glm::vec3 n = N({x == b.min.x ? -1.0f : 1.0f, 0.0f, 0.0f});
            quad(L(x, b.min.y, 0.03f), L(x, y1, hgt), L(x, y2, hgt), L(x, b.max.y, 0.03f), n, sideWall);
            g.box(g.inner, u0 + x - 0.03f, u0 + x + 0.03f, v0 + y1, v0 + y2, hgt - 0.03f, hgt + 0.004f, steel); // the angle iron
            // A painted band on each side: the plaza's colours, pink over teal.
            const float off = x == b.min.x ? -0.004f : 0.004f;
            g.box(g.inner, u0 + x + off - 0.002f, u0 + x + off + 0.002f, v0 + y1, v0 + y2, 0.12f, 0.26f, {-1, {0.95f, 0.2f, 0.6f}, Material::Plain});
            g.box(g.inner, u0 + x + off - 0.002f, u0 + x + off + 0.002f, v0 + y1, v0 + y2, 0.26f, 0.36f, {-1, {0.1f, 0.75f, 0.7f}, Material::Plain});
        }
    }
    // The round rail: 1.5" steel on three posts, its ends kinked down into the slab, waxed shiny on top.
    for (const activities::SkateRail& r : plaza.rails) {
        if (r.ledge)
            continue;
        const glm::vec3 a = L(r.a.x, r.a.y, r.height + 0.03f), b = L(r.b.x, r.b.y, r.height + 0.03f);
        const glm::vec3 along = glm::normalize(b - a), up(0.0f, 1.0f, 0.0f);
        const glm::vec3 col{0.25f, 0.27f, 0.3f};
        mb.loft({{a, 0.024f, 0.024f, col}, {b, 0.024f, 0.024f, col}}, glm::cross(up, along), up, 12, Material::Metal);
        for (float t : {0.0f, 0.5f, 1.0f}) {
            const V2 p = r.a + (r.b - r.a) * t;
            const glm::vec3 top = L(p.x, p.y, r.height + 0.03f), foot = L(p.x, p.y, 0.03f);
            mb.loft({{foot, 0.03f, 0.03f, col}, {top - up * 0.02f, 0.03f, 0.03f, col}}, glm::cross(along, up), along, 10, Material::Metal);
            g.box(g.inner, u0 + p.x - 0.08f, u0 + p.x + 0.08f, v0 + p.y - 0.08f, v0 + p.y + 0.08f, 0.03f, 0.04f, steel); // base plate
        }
    }
    // The ledge: a cast block with steel angle on both top edges, its top black with wax.
    for (const activities::SkateLedge& l : plaza.ledges) {
        g.box(g.shell, u0 + l.min.x, u0 + l.max.x, v0 + l.min.y, v0 + l.max.y, 0.0f, l.height + 0.03f, {f.concrete.tex, {0.6f, 0.6f, 0.62f}, Material::Plain});
        for (float x : {l.min.x, l.max.x})
            g.box(g.inner, u0 + x - 0.03f, u0 + x + 0.03f, v0 + l.min.y, v0 + l.max.y, l.height + 0.005f, l.height + 0.036f, steel);
        for (int k = 0; k < 9; ++k) {
            const float y = rng.range(l.min.y + 0.2f, l.max.y - 1.2f);
            g.box(g.inner, u0 + l.min.x + 0.02f, u0 + l.max.x - 0.02f, v0 + y, v0 + y + rng.range(0.3f, 1.0f), l.height + 0.031f, l.height + 0.033f,
                  {-1, {0.18f, 0.17f, 0.16f}, Material::Plain}); // wax smears
        }
    }
    // The plaza's fence: a black steel picket fence round the slab, open at the front corners to walk in.
    const Style fence{-1, {0.05f, 0.05f, 0.055f}, Material::Metal};
    const float fx0 = u0 - 0.3f, fx1 = u0 + activities::kSkateW + 0.3f, fy0 = v0 - 0.3f, fy1 = v0 + activities::kSkateD + 0.3f;
    auto fenceRun = [&](bool alongU, float fixed, float a, float b) {
        for (float s = a; s < b - 0.01f; s += 0.14f)
            alongU ? g.box(g.shell, s, s + 0.02f, fixed, fixed + 0.02f, 0.0f, 1.1f, fence) : g.box(g.shell, fixed, fixed + 0.02f, s, s + 0.02f, 0.0f, 1.1f, fence);
        for (float y : {0.1f, 1.05f})
            alongU ? g.box(g.shell, a, b, fixed - 0.01f, fixed + 0.03f, y, y + 0.04f, fence) : g.box(g.shell, fixed - 0.01f, fixed + 0.03f, a, b, y, y + 0.04f, fence);
    };
    fenceRun(true, fy0, fx0 + 3.0f, fx1 - 3.0f);
    fenceRun(true, fy1, fx0, fx1);
    fenceRun(false, fx0, fy0, fy1);
    fenceRun(false, fx1, fy0, fy1);
    // Floodlights: four tall poles with LED heads, and neon on the gate's sign frame.
    for (V2 c : {V2{fx0 - 0.4f, fy0}, V2{fx1 + 0.4f, fy0}, V2{fx0 - 0.4f, fy1}, V2{fx1 + 0.4f, fy1}}) {
        g.box(g.shell, c.x - 0.1f, c.x + 0.1f, c.y - 0.1f, c.y + 0.1f, 0.0f, 8.0f, f.steel);
        g.box(g.shell, c.x - 0.45f, c.x + 0.45f, c.y - 0.3f, c.y + 0.3f, 7.8f, 8.0f, f.blackMetal);
        g.box(g.shell, c.x - 0.4f, c.x + 0.4f, c.y - 0.25f, c.y + 0.25f, 7.77f, 7.8f, {-1, {1.0f, 0.98f, 0.94f}, Material::Emissive});
    }
    // Wheel Bite: a 20 ft container on the apron at the front left, window to the street, boards on the racks.
    const float cu0 = 1.0f, cu1 = 7.06f, cv0 = 0.8f, cv1 = 3.24f;
    const Style box{-1, {0.95f, 0.78f, 0.12f}, Material::Plain}; // painted Wheel Bite yellow
    g.box(g.shell, cu0, cu1, cv0, cv1, 0.0f, 0.08f, f.blackMetal);
    g.box(g.shell, cu0, cu1, cv1 - 0.06f, cv1, 0.08f, 2.59f, box);
    g.box(g.shell, cu0, cu0 + 0.06f, cv0, cv1, 0.08f, 2.59f, box);
    g.box(g.shell, cu1 - 0.06f, cu1, cv0, cv1, 0.08f, 2.59f, box);
    g.box(g.shell, cu0, cu1, cv0, cv1, 2.53f, 2.59f, box);
    // The street side: corrugated (ribs), the window cut in it with a fold-down counter and an awning.
    const float wu0 = cu0 + 1.6f, wu1 = cu0 + 4.4f;
    for (float u = cu0; u < cu1 - 0.01f; u += 0.14f) {
        const bool window = u > wu0 && u < wu1;
        g.box(g.shell, u, u + 0.07f, cv0, cv0 + 0.05f, 0.08f, window ? 1.0f : 2.53f, box);
        if (window)
            g.box(g.shell, u, u + 0.07f, cv0, cv0 + 0.05f, 2.2f, 2.53f, box);
        g.box(g.shell, u + 0.07f, u + 0.14f, cv0 + 0.03f, cv0 + 0.06f, 0.08f, window ? 1.0f : 2.53f, box);
    }
    g.box(g.inner, wu0, wu1, cv0 - 0.4f, cv0 + 0.05f, 1.0f, 1.05f, f.blackMetal); // the counter
    g.box(g.shell, wu0 - 0.3f, wu1 + 0.3f, cv0 - 1.1f, cv0, 2.35f, 2.4f, {-1, {0.1f, 0.1f, 0.11f}, Material::Plain}); // awning
    for (float s : {wu0 - 0.25f, wu1 + 0.22f})
        g.box(g.shell, s, s + 0.03f, cv0 - 1.1f, cv0 - 0.4f, 2.38f, 2.4f, f.steel); // awning struts
    // Inside: decks racked on the back wall (each a different graphic colour), wheels in a glass case, a light.
    const glm::vec3 graphics[] = {{0.9f, 0.2f, 0.55f}, {0.15f, 0.7f, 0.65f}, {0.95f, 0.85f, 0.2f}, {0.2f, 0.25f, 0.8f},
                                  {0.85f, 0.3f, 0.1f}, {0.1f, 0.1f, 0.1f}, {0.95f, 0.95f, 0.92f}, {0.5f, 0.15f, 0.7f}};
    for (int k = 0; k < 14; ++k) {
        const float u = cu0 + 0.35f + 0.38f * float(k);
        if (u > cu1 - 0.4f)
            break;
        g.box(g.inner, u - 0.1f, u + 0.1f, cv1 - 0.1f, cv1 - 0.08f, 0.9f, 1.7f, {-1, graphics[k % 8], Material::Plain}); // a deck on end, graphic out
        g.box(g.inner, u - 0.1f, u + 0.1f, cv1 - 0.08f, cv1 - 0.06f, 0.9f, 1.7f, {-1, {0.03f, 0.03f, 0.03f}, Material::Plain}); // its grip
    }
    g.box(g.inner, cu1 - 1.4f, cu1 - 0.2f, cv0 + 0.8f, cv0 + 1.4f, 0.08f, 0.95f, {-1, {0.15f, 0.15f, 0.16f}, Material::Plain}); // the case
    for (int k = 0; k < 12; ++k)
        g.box(g.inner, cu1 - 1.35f + 0.1f * float(k), cu1 - 1.29f + 0.1f * float(k), cv0 + 1.0f, cv0 + 1.06f, 0.95f, 1.01f,
              {-1, k % 3 ? glm::vec3(0.95f, 0.95f, 0.9f) : glm::vec3(0.95f, 0.5f, 0.1f), Material::Plain}); // wheels
    g.light((cu0 + cu1) * 0.5f, (cv0 + cv1) * 0.5f, 2.52f, 3.0f, 0.3f);
    g.room(cu0, cu1, cv0, cv1, 0.08f, 2.53f);
    if (const SignRef* sign = signNamed("WHEEL BITE")) {
        // On a steel frame on the roof, over the window, where the street sees it.
        g.box(g.shell, wu0 - 0.4f, wu1 + 0.4f, cv0 + 0.1f, cv0 + 0.2f, 2.59f, 3.35f, f.blackMetal);
        wallSign(g.shell, g.P((wu0 + wu1) * 0.5f, cv0 + 0.09f, 2.97f), g.dir(0, -1), 0.55f, *sign, wu1 - wu0 + 0.6f);
    }
    g.staff((wu0 + wu1) * 0.5f, cv0 + 0.6f, 0.08f, 0.0f, -1.0f, 4, 0);
    g.spot(SpotKind::Register, (wu0 + wu1) * 0.5f, cv0 - 0.7f, 0.0f, 1.5f, 0);
    g.spot(SpotKind::SkatePark, (wu0 + wu1) * 0.5f, cv0 - 0.7f, 0.0f, 1.5f, 0);
    g.spot(SpotKind::SkatePark, u0, v0, 0.0f, 0.5f, 1);
    g.spot(SpotKind::SkatePark, u0 + 1.0f, v0, 0.0f, 0.5f, 2);
    g.spot(SpotKind::SkatePark, u0, v0 + 1.0f, 0.0f, 0.5f, 3);
    // The gate: a steel frame over the walk-in at the front right, GRINDHOUSE on it in neon-edged letters.
    const float gu = std::min(W - 3.0f, u0 + activities::kSkateW - 1.0f);
    for (float s : {gu - 2.6f, gu + 2.6f})
        g.box(g.shell, s - 0.1f, s + 0.1f, fy0 - 0.1f - 1.4f, fy0 + 0.1f - 1.4f, 0.0f, 4.2f, f.blackMetal);
    g.box(g.shell, gu - 2.7f, gu + 2.7f, fy0 - 1.55f, fy0 - 1.25f, 3.3f, 4.2f, {-1, {0.06f, 0.06f, 0.07f}, Material::Plain});
    g.box(g.inner, gu - 2.7f, gu + 2.7f, fy0 - 1.57f, fy0 - 1.55f, 3.28f, 3.32f, {-1, {1.0f, 0.18f, 0.62f}, Material::Emissive});
    g.box(g.inner, gu - 2.7f, gu + 2.7f, fy0 - 1.57f, fy0 - 1.55f, 4.18f, 4.22f, {-1, {0.15f, 0.95f, 0.88f}, Material::Emissive});
    if (const SignRef* sign = signNamed("GRINDHOUSE"))
        wallSign(g.shell, g.P(gu, fy0 - 1.56f, 3.75f), g.dir(0, -1), 0.7f, *sign, 5.0f);
    // Benches on the apron, where the locals sit and heckle; bins.
    for (float u = 9.0f; u + 2.0f < gu - 3.0f; u += 4.0f) {
        g.box(g.inner, u, u + 1.8f, 1.4f, 1.8f, 0.44f, 0.5f, f.wood);
        for (float lu : {u + 0.15f, u + 1.55f})
            g.box(g.inner, lu - 0.05f, lu + 0.05f, 1.45f, 1.75f, 0.0f, 0.44f, f.blackMetal);
    }
    g.staff(9.6f, 1.6f, 0.0f, 0.0f, 1.0f, 7, -1);
    g.d.staff.back().seat = 0.5f;
    g.staff(10.6f, 1.6f, 0.0f, 0.0f, 1.0f, 11, -1);
    g.d.staff.back().seat = 0.5f;

    g.d.entrance = g.P(gu, -2.0f, 0.0f);
    g.d.entranceYaw = g.yawFacing(0, 1);
    g.d.inside = g.P(gu, fy0 - 0.5f, 0.0f);
    g.box(g.far, u0, u0 + activities::kSkateW, v0, v0 + activities::kSkateD, 0.0f, 0.6f, slab);
    g.box(g.far, cu0, cu1, cv0, cv1, 0.0f, 2.6f, box);
}

void designSweetSpot(Designer& g, const Finishes& f, uint64_t seed)
{
    (void)seed;
    const float W = g.W, D = std::min(g.D, 26.0f);
    const int cages = std::clamp(int((W - 1.0f) / 4.4f), 1, 5);
    const float u0 = (W - 4.4f * float(cages)) * 0.5f, plateV = 4.0f, machineV = plateV + 14.0f, endV = std::min(D - 0.5f, plateV + 18.5f);
    const Style pipe{-1, {0.62f, 0.64f, 0.66f}, Material::Metal};
    const Style turf{f.grass.tex, {0.55f, 0.7f, 0.5f}, Material::Plain};
    const Style concrete{f.concrete.tex, {0.9f, 0.88f, 0.84f}, Material::Plain};
    const glm::vec3 net{0.16f, 0.17f, 0.17f};
    g.floor(g.shell, 0.0f, W, 0.0f, D, 0.03f, concrete);
    for (int k = 0; k < cages; ++k) {
        const float a = u0 + 4.4f * float(k), b = a + 4.4f, mid = (a + b) * 0.5f;
        g.floor(g.shell, a + 0.05f, b - 0.05f, plateV - 1.6f, endV, 0.05f, turf); // worn artificial turf down the cage
        g.box(g.inner, mid - 0.75f, mid + 0.75f, plateV - 1.0f, plateV + 1.0f, 0.05f, 0.065f, {-1, {0.08f, 0.08f, 0.08f}, Material::Interior}); // rubber mat
        g.box(g.inner, mid - 0.215f, mid + 0.215f, plateV - 0.2f, plateV + 0.22f, 0.065f, 0.075f, {-1, {0.95f, 0.95f, 0.93f}, Material::Interior}); // plate
        // The frame: hoops of pipe every 3 m, ridge and eaves, netting down both sides, over the top, across the end.
        for (float v = plateV - 2.5f; v <= endV + 0.01f; v += 3.0f) {
            for (float u : {a, b})
                g.box(g.shell, u - 0.03f, u + 0.03f, v - 0.03f, v + 0.03f, 0.0f, 3.7f, pipe);
            g.box(g.shell, a, b, v - 0.03f, v + 0.03f, 3.67f, 3.73f, pipe);
        }
        for (float u : {a, b})
            g.box(g.shell, u - 0.03f, u + 0.03f, plateV - 2.5f, endV, 3.67f, 3.73f, pipe);
        if (k == 0)
            g.pane(false, a, plateV - 2.5f, endV, 0.0f, 3.7f, net);
        g.pane(false, b, plateV - 2.5f, endV, 0.0f, 3.7f, net);
        g.pane(true, endV, a, b, 0.0f, 3.7f, net);
        g.box(g.glass, a, b, plateV - 2.5f, endV, 3.7f, 3.701f, {-1, net, Material::Glass});
        // Behind the plate: the backstop (a padded wall), the gate to one side with the speed board over it.
        g.box(g.inner, a + 0.1f, b - 1.3f, plateV - 2.5f, plateV - 2.4f, 0.0f, 2.4f, {-1, {0.1f, 0.18f, 0.35f}, Material::Interior});
        g.box(g.inner, b - 1.25f, b - 0.15f, plateV - 2.55f, plateV - 2.5f, 2.2f, 2.65f, {-1, {0.95f, 0.85f, 0.2f}, Material::Plain}); // the speed board
        // The machine: tripod legs, the wheel housings and the chute, behind an L-screen of padded net.
        const float mv = machineV;
        for (float du : {-0.35f, 0.35f})
            g.box(g.inner, mid + du - 0.025f, mid + du + 0.025f, mv - 0.02f, mv + 0.4f, 0.05f, 1.05f, pipe);
        g.box(g.inner, mid - 0.025f, mid + 0.025f, mv + 0.3f, mv + 0.7f, 0.05f, 1.05f, pipe);
        g.box(g.inner, mid - 0.32f, mid + 0.32f, mv + 0.05f, mv + 0.35f, 1.05f, 1.45f, {-1, {0.12f, 0.12f, 0.13f}, Material::Plain}); // wheels' housing
        g.box(g.inner, mid - 0.05f, mid + 0.05f, mv + 0.3f, mv + 1.1f, 1.4f, 1.5f, pipe); // the feed chute
        g.box(g.inner, mid - 0.25f, mid + 0.25f, mv + 0.9f, mv + 1.3f, 1.5f, 1.95f, {-1, {0.7f, 0.12f, 0.1f}, Material::Plain}); // the hopper
        g.box(g.inner, mid - 1.4f, mid - 0.15f, mv - 0.5f, mv - 0.45f, 0.05f, 2.0f, {-1, {0.15f, 0.15f, 0.16f}, Material::Interior}); // L-screen
        g.box(g.inner, mid - 0.15f, mid + 0.7f, mv - 0.5f, mv - 0.45f, 0.05f, 1.1f, {-1, {0.15f, 0.15f, 0.16f}, Material::Interior});
        g.spot(SpotKind::BattingCage, mid, plateV, 0.065f, 2.2f, cages >= 5 ? k : std::min(4, k + 1), 0.0f, 1.0f);
        for (float v = plateV + 3.0f; v < endV; v += 6.0f)
            g.light(mid, v, 3.65f, 0.3f, 1.2f);
    }
    // Out front: the token machine, benches, a helmet rack, bins.
    g.box(g.inner, 0.6f, 1.2f, 0.6f, 1.0f, 0.0f, 1.6f, {-1, {0.2f, 0.35f, 0.7f}, Material::Plain});
    g.box(g.inner, 0.7f, 1.1f, 0.99f, 1.01f, 1.1f, 1.4f, {-1, {0.9f, 0.95f, 1.0f}, Material::Emissive});
    for (float u = 2.0f; u + 1.8f < W - 0.5f; u += 4.4f) {
        g.box(g.inner, u, u + 1.6f, 0.8f, 1.2f, 0.42f, 0.47f, f.wood);
        for (float lu : {u + 0.15f, u + 1.45f})
            g.box(g.inner, lu - 0.05f, lu + 0.05f, 0.85f, 1.15f, 0.0f, 0.42f, pipe);
    }
    g.d.entrance = g.P(W * 0.5f, -2.0f, 0.0f);
    g.d.entranceYaw = g.yawFacing(0, 1);
    g.d.inside = g.P(W * 0.5f, 1.5f, 0.0f);
    g.box(g.far, 0.0f, W, 2.0f, endV, 0.0f, 3.7f, {-1, net, Material::Plain});
}

void registerPlaceSurfaces(redline::TextureLibrary& lib)
{
    auto add = [&](const char* name, float tileMetres, glm::vec3 flat, float flatRough) {
        redline::TextureLayerDesc d;
        d.name = name;
        const std::string dirName = std::string("textures/") + name + "/" + name;
        d.albedo = redline::assetPath(dirName + "_diff.jpg");
        d.normal = redline::assetPath(dirName + "_nor_gl.jpg");
        d.arm = redline::assetPath(dirName + "_arm.jpg");
        d.tileMetres = tileMetres;
        d.flatColor = flat;
        d.flatRoughness = flatRough;
        return lib.add(d);
    };
    ExtraSurfaces& e = g_extra;
    e.parquet = add("herringbone_parquet", 1.6f, {0.5f, 0.35f, 0.22f}, 0.45f);
    e.plank = add("wood_floor", 2.0f, {0.55f, 0.4f, 0.26f}, 0.45f);
    e.kitchenWood = add("kitchen_wood", 1.2f, {0.62f, 0.5f, 0.36f}, 0.5f);
    e.granite = add("granite_tile", 1.2f, {0.35f, 0.35f, 0.36f}, 0.3f);
    e.marble = add("marble_01", 2.4f, {0.85f, 0.84f, 0.8f}, 0.2f);
    e.bathTile = add("large_grey_tiles", 0.7f, // smaller: bathroom-sized tiles, not flagstones
                      {0.8f, 0.8f, 0.8f}, 0.3f);
    e.beigeWall = add("beige_wall_001", 2.5f, {0.8f, 0.74f, 0.64f}, 0.85f);
    e.panelWood = add("dark_paneled_wood", 2.0f, {0.3f, 0.2f, 0.13f}, 0.5f);
    e.garageFloor = add("concrete_floor_painted", 3.0f, {0.55f, 0.55f, 0.55f}, 0.6f);
    e.wool = add("poly_wool_herringbone", 0.6f, {0.5f, 0.48f, 0.45f}, 0.9f);
}

PlaceSurfaceIds placeSurfaceIds()
{
    const ExtraSurfaces& e = g_extra;
    PlaceSurfaceIds out;
    out.parquet = e.parquet;
    out.plank = e.plank;
    out.kitchenWood = e.kitchenWood;
    out.granite = e.granite;
    out.marble = e.marble;
    out.bathTile = e.bathTile;
    out.beigeWall = e.beigeWall;
    out.panelWood = e.panelWood;
    out.garageFloor = e.garageFloor;
    out.wool = e.wool;
    return out;
}

PlaceDesign designPlace(const World& world, const PlaceSite& site)
{
    PlaceDesign d;
    d.id = site.id;
    d.site = site;
    if (!site.valid())
        return d;
    Designer g(d, site, world.settings().kerbHeight);
    const Finishes f = placeFinishes();
    const uint64_t seed = hashOf(world.settings().seed, 4242, int(site.id));
    switch (site.id) {
    case PlaceId::PortlysBeef: designPortlys(g, f, seed); break;
    case PlaceId::SevenElevated: designSevenElevated(g, f, seed); break;
    case PlaceId::ChasedBankHQ: designBank(g, f, seed); break;
    case PlaceId::MillAveTwoFlat: designTwoFlat(g, f, seed); break;
    case PlaceId::LorranceBungalow: designBungalow(g, f, seed); break;
    case PlaceId::PoliceHQ: designPoliceHQ(g, f, seed); break;
    case PlaceId::PackersTavern: designPackersTavern(g, f, seed); break;
    case PlaceId::KessickYard: designKessickYard(g, f, seed); break;
    case PlaceId::CheckPoint: designCheckPoint(g, f, seed); break;
    case PlaceId::BogeyBay: designBogeyBay(g, f, seed); break;
    case PlaceId::SweetSpot: designSweetSpot(g, f, seed); break;
    case PlaceId::LeadFoot: designLeadFoot(g, f, seed); break;
    case PlaceId::Grindhouse: designGrindhouse(g, f, seed); break;
    default: break;
    }
    d.shell = std::move(g.shell.data());
    d.inner = std::move(g.inner.data());
    d.far = std::move(g.far.data());
    d.glass = std::move(g.glass.data());
    d.glassSolids = std::move(g.glassSolids);
    return d;
}

void buildPlaceGeometry(MeshBuilder& mb, const World& world, const Lot& lot, int layer)
{
    if (lot.place == PlaceId::None)
        return;
    const PlaceDesign d = designPlace(world, world.placeSite(lot.place));
    const redline::MeshData& part = layer == 0 ? d.shell : layer == 1 ? d.far : d.inner;
    mb.append(part, glm::mat3(1.0f), glm::vec3(0.0f));
}

redline::Bounds fittingBounds(const Fitting& f)
{
    const glm::vec3 s = furnitureSize(f.model);
    const float c = std::abs(std::cos(f.yaw)), sn = std::abs(std::sin(f.yaw));
    const float hx = 0.5f * (s.x * c + s.z * sn), hz = 0.5f * (s.x * sn + s.z * c);
    redline::Bounds b;
    b.min = f.position + glm::vec3(-hx, 0.0f, -hz);
    b.max = f.position + glm::vec3(hx, s.y, hz);
    return b;
}

void placeColliders(const World& world, const Lot& lot, std::vector<redline::Bounds>& out)
{
    if (lot.place == PlaceId::None)
        return;
    const PlaceDesign d = designPlace(world, world.placeSite(lot.place));
    for (const Fitting& f : d.fittings) {
        if (furnitureInfo(f.model).hangs)
            continue; // overhead: nothing to bump into
        redline::Bounds b = fittingBounds(f);
        b.max.y = std::min(b.max.y, b.min.y + 2.2f);
        out.push_back(b);
    }
    for (const redline::Bounds& g : d.glassSolids)
        out.push_back(g);
}

} // namespace sandbox
