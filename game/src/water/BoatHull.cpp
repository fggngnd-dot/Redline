#include "water/BoatHull.h"

#include "water/WaterSystem.h"

#include <glm/geometric.hpp>
#include <glm/mat3x3.hpp>

#include <algorithm>
#include <cmath>

namespace sandbox::water {

namespace {

float smooth(float a, float b, float x)
{
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// Superellipse taper: 1 at f = 0, 0 at f = 1. e = 1 a straight (knife) line, 4 nearly square.
float taper(float f, float e)
{
    f = std::clamp(f, 0.0f, 1.0f);
    return std::pow(std::max(1.0f - std::pow(f, e), 0.0f), 1.0f / e);
}

} // namespace

HullModel::Station HullModel::station(float t) const
{
    const HullShape& s = shape;
    Station st;
    st.z = -s.length * 0.5f + t * s.length;
    const float fore = t > s.parallel ? (t - s.parallel) / (1.0f - s.parallel) : 0.0f;
    const float e = 1.0f + 3.0f * s.bowFullness;
    // Aft of the parallel body the hull may narrow to the transom.
    const float aft = s.transomBeam + (1.0f - s.transomBeam) * smooth(0.0f, std::max(s.parallel, 0.01f), t);
    const float chineW = std::pow(taper(fore, e), 1.3f) * aft;
    const float sheerW = taper(fore, e + 0.5f) * (0.5f + 0.5f * aft);
    st.chine = s.chineBeam * 0.5f * chineW;
    st.keelY = s.stemRise * std::pow(std::max(t - 0.55f, 0.0f) / 0.45f, 2.2f);
    st.sheerY = s.depth + s.sheerRise * t * t;
    const float beta = glm::radians(s.deadrise + (s.bowDeadrise - s.deadrise) * smooth(0.25f, 0.95f, t));
    st.chineY = std::min(st.keelY + st.chine * std::tan(beta), st.sheerY - 0.12f);
    st.sheer = std::max(st.chine + (s.beam * 0.5f * sheerW - st.chine) * s.flare, st.chine);
    return st;
}

float HullModel::halfWidthAt(const Station& st, float y)
{
    // keel -> chine (straight), chine -> topside bulge -> gunwale, as buildHull lays them.
    const float sideX = st.chine + (st.sheer - st.chine) * 0.62f, sideY = st.chineY + (st.sheerY - st.chineY) * 0.5f;
    const glm::vec2 pts[4] = {{0.0f, st.keelY}, {st.chine, st.chineY}, {sideX, sideY}, {st.sheer, st.sheerY}};
    if (y <= pts[0].y)
        return 0.0f;
    for (int i = 0; i < 3; ++i)
        if (y <= pts[i + 1].y) {
            const float s = (y - pts[i].y) / std::max(pts[i + 1].y - pts[i].y, 1e-5f);
            return pts[i].x + (pts[i + 1].x - pts[i].x) * s;
        }
    return st.sheer;
}

namespace {

HullModel buildSingleHull(const HullShape& shape)
{
    HullModel h;
    h.shape = shape;
    h.length = shape.length;
    h.beam = shape.beam;
    h.depth = shape.depth;
    const int n = std::max(shape.stations, 4);
    constexpr int kRow = 9; // port sheer .. keel .. starboard sheer
    std::vector<float> refY(size_t(n + 1));
    for (int r = 0; r <= n; ++r) {
        const float t = float(r) / float(n);
        const HullModel::Station st = h.station(t);
        const float bottomMidY = st.keelY + (st.chineY - st.keelY) * 0.5f;
        // Topsides bulge a touch between chine and gunwale.
        const float sideX = st.chine + (st.sheer - st.chine) * 0.62f, sideY = st.chineY + (st.sheerY - st.chineY) * 0.5f;
        const glm::vec2 side[4] = {{st.sheer, st.sheerY}, {sideX, sideY}, {st.chine, st.chineY}, {st.chine * 0.5f, bottomMidY}};
        for (int i = 0; i < kRow; ++i) {
            glm::vec3 p;
            if (i < 4)
                p = {-side[i].x, side[i].y, st.z};
            else if (i == 4)
                p = {0.0f, st.keelY, st.z};
            else
                p = {side[8 - i].x, side[8 - i].y, st.z};
            h.vertices.push_back(p);
        }
        refY[size_t(r)] = (st.keelY + st.sheerY) * 0.5f;
    }
    h.sheerAft = h.station(0.0f).sheerY;
    h.sheerFore = h.station(1.0f).sheerY;

    bool transom = false, lid = false;
    auto add = [&](int a, int b, int c, const glm::vec3& inside) {
        const glm::vec3 pa = h.vertices[size_t(a)], pb = h.vertices[size_t(b)], pc = h.vertices[size_t(c)];
        glm::vec3 cr = glm::cross(pb - pa, pc - pa);
        const float len = glm::length(cr);
        if (len < 2e-6f)
            return;
        HullTriangle tri;
        tri.area = 0.5f * len;
        tri.normal = cr / len;
        tri.a = uint16_t(a), tri.b = uint16_t(b), tri.c = uint16_t(c);
        const glm::vec3 centre = (pa + pb + pc) / 3.0f;
        if (glm::dot(tri.normal, centre - inside) < 0.0f) {
            tri.normal = -tri.normal;
            std::swap(tri.b, tri.c);
        }
        tri.transom = transom;
        tri.lid = lid;
        h.triangles.push_back(tri);
    };
    for (int r = 0; r < n; ++r)
        for (int i = 0; i < kRow - 1; ++i) {
            const int a = r * kRow + i, b = r * kRow + i + 1, c = (r + 1) * kRow + i + 1, d = (r + 1) * kRow + i;
            const float zMid = (h.vertices[size_t(a)].z + h.vertices[size_t(d)].z) * 0.5f;
            const glm::vec3 inside(0.0f, (refY[size_t(r)] + refY[size_t(r + 1)]) * 0.5f, zMid);
            add(a, b, c, inside);
            add(a, c, d, inside);
        }
    // The transom: a fan from the keel round the stern's outline (its top edge closes it).
    {
        const glm::vec3 inside(0.0f, refY[0], -shape.length * 0.5f + 1.0f);
        const int keel = 4;
        const int ring[] = {5, 6, 7, 8, 0, 1, 2, 3};
        transom = true;
        for (int i = 0; i + 1 < 8; ++i)
            add(keel, ring[i], ring[i + 1], inside);
    }
    // The lid: gunwale to gunwale, station to station (closes the shell; see HullTriangle::lid).
    transom = false;
    lid = true;
    for (int r = 0; r < n; ++r) {
        const int a = r * kRow, b = r * kRow + kRow - 1, c = (r + 1) * kRow + kRow - 1, d = (r + 1) * kRow;
        const glm::vec3 inside(0.0f, std::min(h.vertices[size_t(a)].y, h.vertices[size_t(d)].y) - 0.3f,
                               (h.vertices[size_t(a)].z + h.vertices[size_t(d)].z) * 0.5f);
        add(a, b, c, inside);
        add(a, c, d, inside);
    }
    h.collisionPoints = h.vertices;
    return h;
}

} // namespace

HullModel buildHull(const HullShape& shape)
{
    HullModel one = buildSingleHull(shape);
    if (shape.hulls <= 1)
        return one;
    // Catamarans and pontoons: the same hull side by side, `hullSpacing` apart.
    HullModel h = one;
    h.vertices.clear();
    h.triangles.clear();
    for (int k = 0; k < shape.hulls; ++k) {
        const float x = (float(k) - float(shape.hulls - 1) * 0.5f) * shape.hullSpacing;
        const uint16_t base = uint16_t(h.vertices.size());
        for (const glm::vec3& v : one.vertices)
            h.vertices.push_back(v + glm::vec3(x, 0.0f, 0.0f));
        for (HullTriangle t : one.triangles) {
            t.a = uint16_t(t.a + base), t.b = uint16_t(t.b + base), t.c = uint16_t(t.c + base);
            h.triangles.push_back(t);
        }
    }
    h.beam = shape.beam + shape.hullSpacing * float(shape.hulls - 1);
    h.collisionPoints = h.vertices;
    return h;
}

float ittcFriction(float reynolds)
{
    const float l = std::log10(std::max(reynolds, 1.0e5f)) - 2.0f;
    return 0.075f / (l * l);
}

float SeaSampler::height(glm::vec2 xz)
{
    if (!wakes)
        return water.heightAt(xz);
    return water.heightAt(xz, nullptr, 0.0f, false) + wakeHeight(wakes->data(), wakes->size(), xz);
}

glm::vec3 SeaSampler::velocity(glm::vec2 xz)
{
    if (!wakes)
        return water.velocityAt(xz);
    glm::vec3 w(0.0f);
    wakeHeight(wakes->data(), wakes->size(), xz, nullptr, &w);
    return water.velocityAt(xz, 0.0f, false) + w;
}

void SeaPatch::build(glm::vec2 centre, glm::vec2 forward, float halfLength, float halfWidth, int maxPoints)
{
    const float l = glm::length(forward);
    along = l > 1e-4f ? forward / l : glm::vec2(0.0f, 1.0f);
    across = {along.y, -along.x};
    spacing = std::max(0.5f, std::sqrt(4.0f * halfLength * halfWidth / float(std::max(maxPoints, 4))));
    nu = int(std::ceil(2.0f * halfLength / spacing)) + 1;
    nv = int(std::ceil(2.0f * halfWidth / spacing)) + 1;
    origin = centre - along * (0.5f * spacing * float(nu - 1)) - across * (0.5f * spacing * float(nv - 1));
    heights.resize(size_t(nu) * size_t(nv));
    flows.resize(heights.size());
    for (int i = 0; i < nu; ++i)
        for (int j = 0; j < nv; ++j) {
            const glm::vec2 p = origin + along * (spacing * float(i)) + across * (spacing * float(j));
            heights[size_t(i) * size_t(nv) + size_t(j)] = base.height(p);
            flows[size_t(i) * size_t(nv) + size_t(j)] = base.velocity(p);
        }
}

bool SeaPatch::cell(glm::vec2 xz, int& i, int& j, float& fu, float& fv) const
{
    const glm::vec2 r = xz - origin;
    const float u = glm::dot(r, along) / spacing, v = glm::dot(r, across) / spacing;
    if (nu < 2 || nv < 2 || !(u >= 0.0f && v >= 0.0f && u <= float(nu - 1) && v <= float(nv - 1)))
        return false;
    i = std::min(int(u), nu - 2);
    j = std::min(int(v), nv - 2);
    fu = u - float(i);
    fv = v - float(j);
    return true;
}

float SeaPatch::height(glm::vec2 xz)
{
    int i, j;
    float fu, fv;
    if (!cell(xz, i, j, fu, fv))
        return base.height(xz);
    const float* r0 = &heights[size_t(i) * size_t(nv)];
    const float* r1 = r0 + nv;
    const float a = r0[j] + (r0[j + 1] - r0[j]) * fv;
    const float b = r1[j] + (r1[j + 1] - r1[j]) * fv;
    return a + (b - a) * fu;
}

glm::vec3 SeaPatch::velocity(glm::vec2 xz)
{
    int i, j;
    float fu, fv;
    if (!cell(xz, i, j, fu, fv))
        return base.velocity(xz);
    const glm::vec3* r0 = &flows[size_t(i) * size_t(nv)];
    const glm::vec3* r1 = r0 + nv;
    const glm::vec3 a = r0[j] + (r0[j + 1] - r0[j]) * fv;
    const glm::vec3 b = r1[j] + (r1[j + 1] - r1[j]) * fv;
    return a + (b - a) * fu;
}

HydroForces hullForces(const HullModel& hull, const HullPose& pose, WaterSampler& water, const HydroTuning& tuning,
                       HydroMemory& memory, float dt)
{
    HydroForces out;
    const glm::mat3 R = glm::mat3_cast(pose.rotation);
    const size_t nv = hull.vertices.size();
    // Every corner's height above the water right there (negative: under).
    thread_local std::vector<glm::vec3> world;
    thread_local std::vector<float> above;
    world.resize(nv);
    above.resize(nv);
    for (size_t i = 0; i < nv; ++i) {
        world[i] = pose.position + R * hull.vertices[i];
        above[i] = world[i].y - water.height({world[i].x, world[i].z});
    }
    if (memory.wetArea.size() != hull.triangles.size())
        memory.wetArea.assign(hull.triangles.size(), 0.0f);

    const glm::vec3 flowHere = water.velocity({pose.centreOfMass.x, pose.centreOfMass.z});
    out.waterSpeed = glm::length(pose.velocity - flowHere);
    const float reynolds = std::max(out.waterSpeed, 0.05f) * hull.length / kWaterViscosity;
    const float cf = ittcFriction(reynolds) * tuning.formFactor;
    constexpr float rhoG = kWaterDensity * 9.81f;
    // Fast enough, the water leaves the transom clean: no pressure, no suction there. How fast goes by how deep the
    // transom sits (its Froude number on that depth, v / sqrt(g T)): it starts to clear at 1.5 and runs dry by 3.5, so
    // ~2.5-6 m/s for a runabout's 30 cm, never for a laden ship's 8 m (her stern wave keeps it wet at any speed she makes).
    // (Only while the transom breaks the surface: wholly under, as a sinking boat is, it's wet all over.)
    bool transomBreaks = false;
    float transomDepth = 0.0f;
    for (const HullTriangle& tri : hull.triangles)
        if (tri.transom) {
            transomBreaks = transomBreaks || above[tri.a] > 0.0f || above[tri.b] > 0.0f || above[tri.c] > 0.0f;
            transomDepth = std::max({transomDepth, -above[tri.a], -above[tri.b], -above[tri.c]});
        }
    const float transomFroude = out.waterSpeed / std::sqrt(9.81f * std::max(transomDepth, 0.02f));
    const float transomWet = transomBreaks ? 1.0f - std::clamp((transomFroude - 1.5f) / 2.0f, 0.0f, 1.0f) : 1.0f;
    glm::vec3 buoyMoment(0.0f);
    float buoyY = 0.0f;

    auto push = [&](const glm::vec3& f, const glm::vec3& at) {
        out.force += f;
        out.torque += glm::cross(at - pose.centreOfMass, f);
    };

    for (size_t t = 0; t < hull.triangles.size(); ++t) {
        const HullTriangle& tri = hull.triangles[t];
        const uint16_t id[3] = {tri.a, tri.b, tri.c};
        int wet = 0;
        for (uint16_t i : id)
            wet += above[i] < 0.0f;
        if (wet == 0) {
            memory.wetArea[t] = 0.0f;
            continue;
        }
        // Cut the triangle at the waterline: up to two wet pieces, each corner with its height.
        struct Piece { glm::vec3 p[3]; float h[3]; };
        Piece pieces[2];
        int count = 0;
        glm::vec3 P[3];
        float H[3];
        for (int k = 0; k < 3; ++k) {
            P[k] = world[id[k]];
            H[k] = above[id[k]];
        }
        auto cut = [&](int from, int to) { // the waterline point on edge from -> to
            const float s = H[from] / (H[from] - H[to]);
            return P[from] + (P[to] - P[from]) * s;
        };
        if (wet == 3) {
            pieces[0] = {{P[0], P[1], P[2]}, {H[0], H[1], H[2]}};
            count = 1;
        } else if (wet == 2) {
            // One corner (d) is dry: the wet part is a quad, two triangles.
            int d = 0;
            while (H[d] < 0.0f)
                ++d;
            const int a = (d + 1) % 3, b = (d + 2) % 3;
            const glm::vec3 ia = cut(a, d), ib = cut(b, d);
            pieces[0] = {{P[a], P[b], ib}, {H[a], H[b], 0.0f}};
            pieces[1] = {{P[a], ib, ia}, {H[a], 0.0f, 0.0f}};
            count = 2;
        } else {
            // One corner (w) is wet: a small triangle.
            int w = 0;
            while (H[w] >= 0.0f)
                ++w;
            const int a = (w + 1) % 3, b = (w + 2) % 3;
            pieces[0] = {{P[w], cut(w, a), cut(w, b)}, {H[w], 0.0f, 0.0f}};
            count = 1;
        }

        const glm::vec3 n = R * tri.normal;
        float wetArea = 0.0f;
        glm::vec3 wetCentre(0.0f);
        for (int k = 0; k < count; ++k) {
            const Piece& pc = pieces[k];
            const float area = 0.5f * glm::length(glm::cross(pc.p[1] - pc.p[0], pc.p[2] - pc.p[0]));
            if (area < 1e-8f)
                continue;
            const glm::vec3 centre = (pc.p[0] + pc.p[1] + pc.p[2]) / 3.0f;
            float depth = std::max(-(pc.h[0] + pc.h[1] + pc.h[2]) / 3.0f, 0.0f);
            if (tri.transom)
                depth *= transomWet;
            // Hydrostatic pressure, square on the panel.
            const glm::vec3 fh = -rhoG * depth * area * n;
            push(fh, centre);
            out.buoyancy += fh;
            buoyMoment += centre * fh.y;
            buoyY += fh.y;
            wetArea += area;
            wetCentre += centre * area;
        }
        if (wetArea <= 1e-8f || tri.lid) {
            memory.wetArea[t] = 0.0f;
            continue;
        }
        wetCentre /= wetArea;
        out.wetArea += wetArea;

        // How this bit of hull moves through the water.
        const glm::vec3 flow = water.velocity({wetCentre.x, wetCentre.z});
        const glm::vec3 v = pose.velocity + glm::cross(pose.angularVelocity, wetCentre - pose.centreOfMass) - flow;
        const float speed = glm::length(v);
        if (speed > 1e-3f) {
            // Skin friction, along the surface.
            const glm::vec3 vt = v - n * glm::dot(v, n);
            push(-0.5f * kWaterDensity * cf * wetArea * glm::length(vt) * vt, wetCentre);
            // Pressure drag pushing in, a little suction pulling away.
            const float cosT = glm::dot(n, v) / speed;
            glm::vec3 fp(0.0f);
            if (cosT > 0.0f)
                fp = -(tuning.pressureLinear * speed + tuning.pressureQuadratic * speed * speed) * wetArea *
                     std::pow(cosT, tuning.pressureFalloff) * n;
            else if (!tri.transom)
                fp = (tuning.suctionLinear * speed + tuning.suctionQuadratic * speed * speed) * wetArea *
                     std::pow(-cosT, tuning.suctionFalloff) * n;
            if (tuning.fairShare < 1.0f) {
                const glm::vec3 fore = R * glm::vec3(0.0f, 0.0f, 1.0f);
                fp -= (1.0f - tuning.fairShare) * glm::dot(fp, fore) * fore;
            }
            push(fp, wetCentre);
            out.dynamicLift += std::max(fp.y, 0.0f);
            // Slamming: this panel just went from dry to wet, fast, while driving into the water.
            const float grown = (wetArea - memory.wetArea[t]) / std::max(tri.area, 1e-6f);
            if (cosT > 0.0f && grown > 0.0f && dt > 0.0f) {
                const float rate = std::clamp(grown / dt / 12.0f, 0.0f, 1.0f); // fully wet within ~1/12 s: a full slam
                const float vn = speed * cosT;
                const float f = tuning.slam * std::pow(rate, tuning.slamPower) * tuning.pressureQuadratic * vn * vn * wetArea;
                push(-f * n, wetCentre);
                // The impact: everything pushing on panels the water is only now reaching.
                out.slam += f + glm::length(fp) * rate;
            }
        }
        memory.wetArea[t] = wetArea;
    }
    out.displaced = std::max(out.buoyancy.y, 0.0f) / rhoG;
    {
        // The waves the hull makes: drag along the way it moves through the water.
        glm::vec3 v = pose.velocity - flowHere;
        v.y = 0.0f;
        const float speed = glm::length(v);
        if (speed > 0.05f && out.displaced > 0.0f) {
            const float fn = speed / std::sqrt(9.81f * hull.length);
            const float x = fn / 0.55f;
            const float share = tuning.waveMaking * fn * fn * fn * fn * std::exp(-x * x * x * x);
            out.force -= v / speed * (share * rhoG * out.displaced);
        }
    }
    out.buoyancyCentre = buoyY > 1e-3f ? buoyMoment / buoyY : pose.centreOfMass;
    return out;
}

} // namespace sandbox::water
