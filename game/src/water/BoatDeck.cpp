#include "water/BoatDeck.h"

#include "water/Boats.h"

#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/OffsetCenterOfMassShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>

namespace sandbox::water {

namespace {

JPH::Vec3 jv(const glm::vec3& v) { return JPH::Vec3(v.x, v.y, v.z); }
glm::vec3 gv(JPH::Vec3Arg v) { return {v.GetX(), v.GetY(), v.GetZ()}; }

// The hull's half-width at height y, at station st, out from the centreline (single hull).
float halfAt(const HullModel::Station& st, float y) { return HullModel::halfWidthAt(st, y); }

// Sub-hull centre offsets across the boat.
std::vector<float> hullOffsets(const HullShape& s)
{
    std::vector<float> x;
    const int n = std::max(s.hulls, 1);
    for (int k = 0; k < n; ++k)
        x.push_back((float(k) - float(n - 1) * 0.5f) * s.hullSpacing);
    return x;
}

bool addHull(JPH::StaticCompoundShapeSettings& c, const std::vector<glm::vec3>& pts, int& pieces)
{
    if (pts.size() < 4)
        return false;
    JPH::Array<JPH::Vec3> a;
    for (const glm::vec3& p : pts)
        a.push_back(jv(p));
    JPH::ConvexHullShapeSettings hs(a, 0.02f);
    JPH::Shape::ShapeResult r = hs.Create();
    if (r.HasError())
        return false;
    c.AddShape(JPH::Vec3::sZero(), JPH::Quat::sIdentity(), r.Get());
    ++pieces;
    return true;
}

} // namespace

float soleHeight(const BoatDesign& d, const HullModel& hull, float t)
{
    const HullModel::Station s = hull.station(std::clamp(t, 0.0f, 1.0f));
    // As BoatMeshes lays the sole: never lower than a fifth of the way up the hull, never above the gunwale.
    return std::min(std::max(d.deckY, s.keelY + 0.22f * d.hull.depth), s.sheerY - 0.04f);
}

BoatShape buildBoatShape(const BoatDesign& d, const HullModel& hull)
{
    BoatShape out;
    const HullShape& hs = d.hull;
    const int n = std::max(hs.stations, 8);
    const std::vector<float> offsets = hullOffsets(hs);
    const bool multi = offsets.size() > 1;
    const float t0 = std::clamp(d.cockpitAft, 0.0f, 1.0f), t1 = std::clamp(d.cockpitFore, t0, 1.0f);
    JPH::StaticCompoundShapeSettings comp;
    int pieces = 0;

    // A station's cross-section cut off at height `top` (hull frame points, one sub-hull at x0).
    auto section = [&](const HullModel::Station& st, float top, float x0, std::vector<glm::vec3>& pts) {
        pts.push_back({x0, st.keelY, st.z});
        const float y = std::min(top, st.sheerY);
        for (float side : {-1.0f, 1.0f}) {
            if (st.chineY < y)
                pts.push_back({x0 + side * st.chine, st.chineY, st.z});
            const float sideY = st.chineY + (st.sheerY - st.chineY) * 0.5f;
            if (sideY < y)
                pts.push_back({x0 + side * (st.chine + (st.sheer - st.chine) * 0.62f), sideY, st.z});
            pts.push_back({x0 + side * halfAt(st, y), y, st.z});
        }
    };

    // Lengthwise chunks: the hull is curved fore and aft, so a convex piece per few stations
    // follows it (and the sole steps up toward the bow, as the drawn one does).
    const int chunk = 3;
    for (float x0 : offsets) {
        for (int r = 0; r < n; r += chunk) {
            const int r1 = std::min(r + chunk, n);
            std::vector<glm::vec3> below, solid;
            bool outside = false;
            for (int k = r; k <= r1; ++k) {
                const float t = float(k) / float(n);
                const bool open = !multi && t >= t0 - 1e-4f && t <= t1 + 1e-4f;
                if (open)
                    section(hull.station(t), soleHeight(d, hull, t), x0, below);
                else
                    outside = true;
            }
            if (below.size() >= 6)
                addHull(comp, below, pieces);
            if (outside) {
                // Decked over to the gunwale; a station inside the cockpit is moved to the cockpit's edge,
                // so the deck meets the cockpit wall with no gap.
                for (int k = r; k <= r1; ++k) {
                    float t = float(k) / float(n);
                    if (!multi && t >= t0 && t <= t1)
                        t = (t - t0 < t1 - t) ? t0 : t1;
                    const HullModel::Station st = hull.station(t);
                    section(st, st.sheerY, x0, solid);
                }
                addHull(comp, solid, pieces);
            }
        }
    }

    // Multi-hulls (pontoons, catamarans): a deck platform across the hulls at deckY.
    if (multi) {
        const float w = overallBeam(hs) * 0.5f;
        const HullModel::Station a = hull.station(t0), b = hull.station(t1);
        const float top = d.deckY, bottom = d.deckY - 0.12f;
        std::vector<glm::vec3> pts = {{-w, bottom, a.z}, {w, bottom, a.z}, {-w, top, a.z}, {w, top, a.z},
                                      {-w, bottom, b.z}, {w, bottom, b.z}, {-w, top, b.z}, {w, top, b.z}};
        addHull(comp, pts, pieces);
    } else {
        // The cockpit walls: a slab per station each side from the sole up to the gunwale, `liner` thick.
        const int segs = std::max(4, int(std::ceil((t1 - t0) * float(n))));
        const float liner = std::max(d.liner, 0.04f);
        for (int i = 0; i < segs; ++i) {
            const float ta = t0 + (t1 - t0) * float(i) / float(segs), tb = t0 + (t1 - t0) * float(i + 1) / float(segs);
            const HullModel::Station sa = hull.station(ta), sb = hull.station(tb);
            const float ya = soleHeight(d, hull, ta) - 0.05f, yb = soleHeight(d, hull, tb) - 0.05f;
            for (float side : {-1.0f, 1.0f}) {
                std::vector<glm::vec3> pts;
                for (const auto& [st, y] : {std::pair{sa, ya}, std::pair{sb, yb}}) {
                    const float xs = halfAt(st, st.sheerY), xl = halfAt(st, y);
                    pts.push_back({side * xs, st.sheerY, st.z});
                    pts.push_back({side * std::max(xs - liner, 0.02f), st.sheerY, st.z});
                    pts.push_back({side * xl, y, st.z});
                    pts.push_back({side * std::max(xl - liner, 0.02f), y, st.z});
                }
                addHull(comp, pts, pieces);
            }
        }
        // The transom's inside, if the cockpit runs right aft.
        if (t0 <= 1e-4f) {
            const HullModel::Station s = hull.station(0.0f);
            const float y = soleHeight(d, hull, 0.0f) - 0.05f;
            std::vector<glm::vec3> pts;
            for (float dz : {0.0f, liner + 0.03f}) {
                for (float side : {-1.0f, 1.0f}) {
                    pts.push_back({side * halfAt(s, s.sheerY), s.sheerY, s.z + dz});
                    pts.push_back({side * halfAt(s, y), y, s.z + dz});
                }
            }
            addHull(comp, pts, pieces);
        }
    }

    // The design's blocks: console, seats, cabin.
    for (const BoatDesign::Block& bl : d.blocks) {
        const glm::vec3 half = glm::max((bl.hi - bl.lo) * 0.5f, glm::vec3(0.02f));
        const glm::vec3 centre = (bl.hi + bl.lo) * 0.5f;
        JPH::RefConst<JPH::Shape> box = new JPH::BoxShape(jv(half), std::min(0.02f, half.x * 0.5f));
        comp.AddShape(jv(centre), JPH::Quat::sIdentity(), box);
        ++pieces;
    }

    JPH::Shape::ShapeResult cr = comp.Create();
    JPH::RefConst<JPH::Shape> compound = cr.Get();

    // Mass and inertia from the plain solid hull (as the boat always had), so it handles the same.
    {
        JPH::Array<JPH::Vec3> pts;
        for (const glm::vec3& p : hull.collisionPoints)
            pts.push_back(jv(p));
        JPH::ConvexHullShapeSettings solidS(pts, 0.03f);
        JPH::RefConst<JPH::Shape> solid = solidS.Create().Get();
        out.mass = solid->GetMassProperties();
        out.mass.ScaleToMass(d.mass);
    }
    const glm::vec3 com = gv(compound->GetCenterOfMass());
    JPH::OffsetCenterOfMassShapeSettings off(jv(d.centreOfMass - com), compound);
    out.shape = off.Create().Get();
    out.pieces = pieces;
    return out;
}

std::vector<BoatGrip> boatGrips(const BoatDesign& d, const HullModel& hull, float restWaterline)
{
    std::vector<BoatGrip> grips;
    const float t0 = std::clamp(d.cockpitAft, 0.0f, 1.0f), t1 = std::clamp(d.cockpitFore, t0, 1.0f);
    const float wide = overallBeam(d.hull) * 0.5f;
    const bool multi = d.hull.hulls > 1;
    // Along both sides of the open cockpit, every half metre or so (the deck edge on a multi-hull).
    const int steps = std::max(2, int((t1 - t0) * d.hull.length / 0.6f));
    for (int i = 0; i <= steps; ++i) {
        const float t = t0 + (t1 - t0) * (0.08f + 0.84f * float(i) / float(steps));
        const HullModel::Station st = hull.station(t);
        const float sole = multi ? d.deckY : soleHeight(d, hull, t);
        const float top = multi ? d.deckY + 0.02f : st.sheerY;
        const float x = multi ? wide : halfAt(st, st.sheerY);
        for (float side : {-1.0f, 1.0f}) {
            BoatGrip g;
            g.point = {side * x, top, st.z};
            g.normal = {side, 0.0f, 0.0f};
            g.standAt = {side * std::max(x - 0.55f, 0.0f), sole, st.z};
            g.freeboard = top - restWaterline;
            grips.push_back(g);
        }
    }
    // Over the transom (the swim platform side), the easiest way up.
    if (!multi && t0 <= 0.05f) {
        const HullModel::Station st = hull.station(0.0f);
        BoatGrip g;
        g.point = {0.0f, st.sheerY, st.z};
        g.normal = {0.0f, 0.0f, -1.0f};
        g.standAt = {0.0f, soleHeight(d, hull, 0.08f), st.z + 0.6f};
        g.freeboard = st.sheerY - restWaterline;
        grips.push_back(g);
    }
    return grips;
}

} // namespace sandbox::water
