#include "CarStructure.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::softbody {

const char* partName(PartKind kind)
{
    switch (kind) {
    case PartKind::Hood: return "hood";
    case PartKind::Trunk: return "trunk lid";
    case PartKind::DoorFrontLeft: return "front left door";
    case PartKind::DoorFrontRight: return "front right door";
    case PartKind::DoorRearLeft: return "rear left door";
    case PartKind::DoorRearRight: return "rear right door";
    case PartKind::BumperFront: return "front bumper";
    case PartKind::BumperRear: return "rear bumper";
    }
    return "part";
}

namespace {

// Stiffness (N/m), yield strain, break strain for each kind, for a 1500 kg car.
struct Material {
    float k, yield, breakStrain;
};
Material materialOf(BeamKind kind)
{
    switch (kind) {
    // Tuned toward GTA 6 rather than a lab crash test: a car dents where it's hit
    // and keeps its silhouette (stiffer shell, roof and sides; the crumple zones a
    // little stiffer too), so wrecks read as the car they were.
    case BeamKind::Crumple: return {6.2e6f, 0.018f, 0.55f};
    case BeamKind::Cabin: return {1.4e7f, 0.05f, 0.75f};
    case BeamKind::Side: return {3.0e6f, 0.024f, 0.6f};
    case BeamKind::Roof: return {3.6e6f, 0.024f, 0.65f};
    case BeamKind::Skin: return {1.5e5f, 0.03f, 0.12f};
    case BeamKind::Mount: return {3.0e6f, 0.03f, 0.22f};
    case BeamKind::Axle: return {2.0e7f, 0.0f, 0.0f};
    case BeamKind::Part: return {9.0e5f, 0.012f, 0.0f};
    case BeamKind::Hinge: return {6.0e6f, 0.0f, 0.0f};
    case BeamKind::Latch: return {4.0e6f, 0.0f, 0.0f};
    case BeamKind::Limit: return {3.0e6f, 0.0f, 0.0f};
    }
    return {1e6f, 0.02f, 0.5f};
}

// Ring positions around a station.
enum Ring { LowL = 0, LowR, MidL, MidR, TopL, TopR, RingSize };

} // namespace

CarStructure buildCarStructure(const CarDesign& design, const CarModelData& model)
{
    CarStructure st;
    st.model = design.make + " " + design.model;
    const CarShape& sh = model.shape;
    if (sh.sections.empty())
        return st; // a placeholder number (NewSetCars.h addSmallVehicles): no body, never on the road
    Lattice& L = st.lattice;
    const float carMass = model.physics.mass;
    // Crush depth goes with weight over strength: heavier cars are built stronger.
    // Trucks and vans sit on a ladder frame: stiffer again for their weight.
    const float strength = std::clamp(carMass / 1500.0f, 0.6f, 14.0f) * (carMass > 3000.0f ? (carMass > 6000.0f ? 3.2f : 1.8f) : 1.0f);
    const float zTail = sh.sections.front().z, zNose = sh.sections.back().z;
    st.zNose = zNose;
    st.zTail = zTail;
    float minBottom = 10.0f;
    for (const CarSection& s : sh.sections)
        minBottom = std::min(minBottom, s.bottom);

    auto beam = [&](uint16_t a, uint16_t b, BeamKind kind, float scale = 1.0f, float breakForce = 0.0f) {
        const Material m = materialOf(kind);
        // The model's own stiffness mask (handling file): crumple zones and the cabin's safety cell.
        const float mask = kind == BeamKind::Crumple ? model.crumpleStrength
                           : kind == BeamKind::Cabin || kind == BeamKind::Side || kind == BeamKind::Roof ? model.cabinStrength
                                                                                                          : 1.0f;
        return L.addBeam(a, b, kind, m.k * scale * strength * mask, m.yield, m.breakStrain, breakForce,
                         kind == BeamKind::Crumple ? 0.12f : 0.3f);
    };

    // ---- Masses ----------------------------------------------------------------------
    const float engineMass = std::min(200.0f, carMass * 0.11f);
    const float hubMass = 24.0f, knuckleMass = 8.0f;
    const float tankMass = 45.0f;
    const float hoodMass = 16.0f, trunkMass = 11.0f, doorMass = 22.0f, bumperMass = 7.0f;

    // ---- Body rings -------------------------------------------------------------------
    const float span = zNose - zTail - 0.22f;
    const int rings = std::max(9, int(std::round(span / 0.42f)) + 1);
    st.ringCount = rings;
    std::vector<std::array<uint16_t, RingSize>> ring(static_cast<size_t>(rings));
    std::vector<float> ringZ(static_cast<size_t>(rings));
    // A cab-over (a kei truck, a van with its windscreen at the bumper) has no hood, but its front panel, bumper and
    // footwell still fold before the cabin does: at least 30 cm of crumple zone at the nose.
    const float frontCrushZ = std::min(sh.hoodRearZ - 0.05f, zNose - 0.30f);
    const float rearCrushZ = std::min(sh.rearAxleZ + 0.25f, sh.backlightZ);
    std::vector<bool> cabinRing(static_cast<size_t>(rings));
    for (int i = 0; i < rings; ++i) {
        const float z = zTail + 0.1f + span * float(i) / float(rings - 1);
        ringZ[size_t(i)] = z;
        const CarSection s = sh.at(z);
        const float hw = std::max(s.halfWidth, 0.35f);
        const float lowY = std::min(s.bottom, minBottom + 0.12f) + 0.05f;
        const bool cabin = s.cabin > 0.5f;
        cabinRing[size_t(i)] = cabin;
        const float topY = std::max(s.top - 0.025f, lowY + 0.25f);
        const float midY = cabin ? std::clamp(s.belt - 0.02f, lowY + 0.1f, topY - 0.1f) : 0.5f * (lowY + topY);
        const float topX = cabin ? std::max(s.roofHalf * 0.9f, 0.3f) : hw * 0.84f;
        const glm::vec3 p[RingSize] = {{hw * 0.86f, lowY, z}, {-hw * 0.86f, lowY, z}, {hw * 0.98f, midY, z},
                                       {-hw * 0.98f, midY, z}, {topX, topY, z},       {-topX, topY, z}};
        for (int k = 0; k < RingSize; ++k)
            ring[size_t(i)][size_t(k)] = L.addNode(p[k], 1.0f);
    }
    // The safety cell: cabin rings between the crumple zones (the A-pillar foot sits right at the front one).
    for (int i = 0; i < rings; ++i)
        if (cabinRing[size_t(i)] && ringZ[size_t(i)] < frontCrushZ - 0.1f && ringZ[size_t(i)] > rearCrushZ + 0.1f)
            for (int k = 0; k < RingSize; ++k)
                st.cabin.push_back(ring[size_t(i)][size_t(k)]);
    st.radiator = {ring[size_t(rings - 1)][MidL], ring[size_t(rings - 1)][MidR], ring[size_t(rings - 1)][TopL],
                   ring[size_t(rings - 1)][TopR]};

    auto kindAt = [&](float z, bool top, bool cabin, bool side) {
        if (z > frontCrushZ || z < rearCrushZ)
            return BeamKind::Crumple;
        if (top && cabin)
            return BeamKind::Roof;
        if (side)
            return BeamKind::Side;
        return BeamKind::Cabin;
    };
    // Progressive crush: softest at the bumper, stiffest at the bulkheads.
    auto crushScale = [&](float z) {
        if (z > frontCrushZ)
            return 0.45f + 1.1f * std::clamp((zNose - z) / std::max(zNose - frontCrushZ, 0.3f), 0.0f, 1.0f);
        if (z < rearCrushZ)
            return 0.45f + 1.0f * std::clamp((z - zTail) / std::max(rearCrushZ - zTail, 0.3f), 0.0f, 1.0f);
        return 1.0f;
    };
    auto add = [&](uint16_t a, uint16_t b, bool top, bool side, float scale = 1.0f) {
        const float z = 0.5f * (L.nodes[a].rest.z + L.nodes[b].rest.z);
        const CarSection s = sh.at(z);
        const BeamKind kind = kindAt(z, top, s.cabin > 0.5f, side);
        beam(a, b, kind, scale * crushScale(z));
    };
    for (int i = 0; i < rings; ++i) {
        const auto& r = ring[size_t(i)];
        const bool cabin = cabinRing[size_t(i)];
        // Around the ring.
        add(r[LowL], r[LowR], false, false);
        add(r[MidL], r[MidR], false, false, cabin ? 0.5f : 1.0f);
        add(r[TopL], r[TopR], true, false);
        add(r[LowL], r[MidL], false, true);
        add(r[LowR], r[MidR], false, true);
        add(r[MidL], r[TopL], true, false);
        add(r[MidR], r[TopR], true, false);
        add(r[LowL], r[MidR], false, false);
        add(r[LowR], r[MidL], false, false);
        if (!cabin) { // radiator support, strut towers, rear bulkhead: braced right across
            add(r[MidL], r[TopR], false, false);
            add(r[MidR], r[TopL], false, false);
        }
        if (i + 1 >= rings)
            continue;
        const auto& n = ring[size_t(i + 1)];
        const bool cabinNext = cabinRing[size_t(i + 1)];
        // Lengthwise.
        for (int k = 0; k < RingSize; ++k)
            add(r[size_t(k)], n[size_t(k)], k >= TopL, k == MidL || k == MidR);
        // Faces: floor, lower sides, roof (or hood / trunk), upper sides only where there's no glass.
        auto face = [&](int a, int b, bool top, bool side) {
            add(r[size_t(a)], n[size_t(b)], top, side);
            add(r[size_t(b)], n[size_t(a)], top, side);
        };
        face(LowL, LowR, false, false);
        face(LowL, MidL, false, true);
        face(LowR, MidR, false, true);
        face(TopL, TopR, true, false);
        if (!cabin || !cabinNext) {
            face(MidL, TopL, true, false);
            face(MidR, TopR, true, false);
        }
        // Rails: long beams over two bays resist bending.
        if (i + 2 < rings) {
            const auto& m = ring[size_t(i + 2)];
            add(r[LowL], m[LowL], false, false, 0.6f);
            add(r[LowR], m[LowR], false, false, 0.6f);
            add(r[MidL], m[MidL], false, true, 0.4f);
            add(r[MidR], m[MidR], false, true, 0.4f);
        }
    }

    auto nearestRing = [&](float z) {
        int best = 0;
        for (int i = 1; i < rings; ++i)
            if (std::abs(ringZ[size_t(i)] - z) < std::abs(ringZ[size_t(best)] - z))
                best = i;
        return best;
    };
    // The body nodes nearest a point.
    auto nearestBody = [&](const glm::vec3& p, int count) {
        std::vector<std::pair<float, uint16_t>> d;
        for (int i = 0; i < rings; ++i)
            for (int k = 0; k < RingSize; ++k) {
                const uint16_t id = ring[size_t(i)][size_t(k)];
                d.push_back({glm::length(L.nodes[id].rest - p), id});
            }
        std::partial_sort(d.begin(), d.begin() + count, d.end());
        std::vector<uint16_t> out;
        for (int i = 0; i < count; ++i)
            out.push_back(d[size_t(i)].second);
        return out;
    };
    // A body node at an exact point (where a hinge or latch is), tied to the shell around it.
    // p by value: it is often a node's own position, and addNode may move the node list.
    auto anchor = [&](glm::vec3 p) {
        const uint16_t a = L.addNode(p, 1.0f);
        for (uint16_t b : nearestBody(p, 4))
            add(a, b, false, false, 0.8f);
        return a;
    };

    // ---- Engine ------------------------------------------------------------------------
    {
        const float y = std::max(model.physics.wheelRadius + 0.2f, minBottom + 0.3f);
        const float zFront = std::min(sh.frontAxleZ + 0.12f, zNose - 0.45f);
        const float zBack = std::max(std::min(sh.hoodRearZ + 0.12f, zFront - 0.25f), sh.frontAxleZ - 0.3f);
        st.engineFront = L.addNode({0.0f, y, zFront}, engineMass * 0.55f);
        st.engineBack = L.addNode({0.0f, y, zBack}, engineMass * 0.45f);
        beam(st.engineFront, st.engineBack, BeamKind::Axle);
        for (uint16_t e : {st.engineFront, st.engineBack}) {
            const int i = nearestRing(L.nodes[e].rest.z);
            for (int k : {LowL, LowR, MidL, MidR})
                st.engineMounts.push_back(beam(e, ring[size_t(i)][size_t(k)], BeamKind::Mount, 0.6f));
        }
        // The radiator and its support: what's in front of the engine gets pushed into it.
        for (uint16_t r : st.radiator)
            beam(st.engineFront, r, BeamKind::Crumple, 0.25f * crushScale(zNose));
        float gap = 0.0f;
        for (uint16_t r : st.radiator)
            gap += L.nodes[r].rest.z - L.nodes[st.engineFront].rest.z;
        st.radiatorGap = std::max(gap / float(st.radiator.size()), 0.2f);
    }
    // ---- Fuel tank --------------------------------------------------------------------
    {
        const float z = std::min(sh.rearAxleZ + 0.4f, sh.doorRearZ);
        st.tank = L.addNode({0.0f, minBottom + 0.2f, z}, tankMass);
        const int i = nearestRing(z);
        for (int j : {i, std::max(i - 1, 0)})
            for (int k : {LowL, LowR})
                st.tankBeams.push_back(beam(st.tank, ring[size_t(j)][size_t(k)], BeamKind::Mount, 0.5f));
    }
    // ---- Wheels -------------------------------------------------------------------------
    for (int w = 0; w < 4; ++w) {
        const bool front = w < 2, left = (w % 2) == 0;
        const float sx = left ? 1.0f : -1.0f;
        const float track = front ? model.physics.frontTrack : model.physics.rearTrack;
        const float z = front ? sh.frontAxleZ : sh.rearAxleZ;
        WheelDef& wd = st.wheels[size_t(w)];
        wd.hub = L.addNode({sx * track * 0.5f, model.physics.wheelRadius, z}, hubMass);
        wd.knuckle = L.addNode({sx * (track * 0.5f - 0.3f), model.physics.wheelRadius + 0.05f, z}, knuckleMass);
        wd.axle = glm::normalize(L.nodes[wd.hub].rest - L.nodes[wd.knuckle].rest);
        beam(wd.hub, wd.knuckle, BeamKind::Axle);
        const int i = nearestRing(z);
        const int j = ringZ[size_t(i)] > z ? std::max(i - 1, 0) : std::min(i + 1, rings - 1);
        const int low = left ? LowL : LowR, mid = left ? MidL : MidR;
        for (int r : {i, j}) {
            wd.mounts.push_back(beam(wd.knuckle, ring[size_t(r)][size_t(low)], BeamKind::Mount));   // control arms
            wd.mounts.push_back(beam(wd.hub, ring[size_t(r)][size_t(low)], BeamKind::Mount, 0.5f));
        }
        wd.mounts.push_back(beam(wd.knuckle, ring[size_t(i)][size_t(mid)], BeamKind::Mount));      // strut top
        wd.mounts.push_back(beam(wd.hub, ring[size_t(i)][size_t(mid)], BeamKind::Mount, 0.6f));
    }

    // ---- Parts ----------------------------------------------------------------------------
    auto partNodes = [&](PartDef& part, const std::vector<glm::vec3>& pts, float mass) {
        const auto index = int16_t(st.parts.size());
        for (const glm::vec3& p : pts)
            part.nodes.push_back(L.addNode(p, mass / float(pts.size()), index));
        part.mass = mass;
        glm::vec3 lo(1e9f), hi(-1e9f);
        for (const glm::vec3& p : pts) {
            lo = glm::min(lo, p);
            hi = glm::max(hi, p);
        }
        part.halfExtents = glm::max((hi - lo) * 0.5f, glm::vec3(0.03f));
    };
    // A grid of nodes (nu x nv) tied into a plate.
    auto plate = [&](PartDef& part, int nu, int nv) {
        auto id = [&](int u, int v) { return part.nodes[size_t(v * nu + u)]; };
        for (int v = 0; v < nv; ++v)
            for (int u = 0; u < nu; ++u) {
                if (u + 1 < nu) beam(id(u, v), id(u + 1, v), BeamKind::Part);
                if (v + 1 < nv) beam(id(u, v), id(u, v + 1), BeamKind::Part);
                if (u + 1 < nu && v + 1 < nv) {
                    beam(id(u, v), id(u + 1, v + 1), BeamKind::Part);
                    beam(id(u + 1, v), id(u, v + 1), BeamKind::Part);
                }
                if (u + 2 < nu) beam(id(u, v), id(u + 2, v), BeamKind::Part, 0.5f);
            }
    };
    auto pin = [&](uint16_t partNode, BeamKind kind, float breakForce) {
        const uint16_t a = anchor(L.nodes[partNode].rest);
        const Material m = materialOf(kind);
        return L.addBeam(partNode, a, kind, m.k * strength, 0.0f, 0.0f, breakForce * std::sqrt(strength), 0.0f);
    };
    // Light ties from a panel to the frame under it: it follows the frame until they tear.
    auto support = [&](PartDef& part) {
        for (uint16_t n : part.nodes)
            for (uint16_t b : nearestBody(L.nodes[n].rest, 2))
                part.supports.push_back(beam(n, b, BeamKind::Skin));
    };
    auto stopsFor = [&](PartDef& part, const glm::vec3& normal) {
        for (uint16_t n : part.nodes) {
            Stop s;
            s.node = n;
            s.normal = normal;
            part.stops.push_back(L.stops.size());
            L.stops.push_back(s);
        }
    };
    auto strap = [&](PartDef& part, uint16_t node, const glm::vec3& to, float length) {
        const uint16_t a = anchor(to);
        const Material m = materialOf(BeamKind::Limit);
        const size_t b = L.addBeam(node, a, BeamKind::Limit, m.k * strength, 0.0f, 0.0f, 0.0f, 0.0f);
        L.beams[b].rest = length;
        part.strap = int(b);
    };

    // Hood: 3 x 3, hinged at the cowl, latched at the nose.
    {
        PartDef p;
        p.kind = PartKind::Hood;
        const float z0 = sh.hoodRearZ + 0.03f, z2 = zNose - 0.12f, z1 = 0.5f * (z0 + z2);
        std::vector<glm::vec3> pts;
        for (float z : {z0, z1, z2}) {
            const CarSection s = sh.at(z);
            for (float u : {0.8f, 0.0f, -0.8f})
                pts.push_back({u * s.halfWidth, s.top - 0.012f, z});
        }
        partNodes(p, pts, hoodMass);
        plate(p, 3, 3);
        p.hinges.push_back(pin(p.nodes[0], BeamKind::Hinge, 42000.0f));
        p.hinges.push_back(pin(p.nodes[2], BeamKind::Hinge, 42000.0f));
        p.latches.push_back(pin(p.nodes[7], BeamKind::Latch, 9000.0f));
        support(p);
        stopsFor(p, {0.0f, 1.0f, 0.0f});
        strap(p, p.nodes[7], L.nodes[p.nodes[7]].rest, (z2 - z0) * 1.35f);
        p.aeroArea = (z2 - z0) * sh.at(z1).halfWidth * 1.6f;
        p.zMin = sh.hoodRearZ;
        p.zMax = zNose;
        st.parts.push_back(std::move(p));
    }
    // Trunk lid.
    if (sh.trunkLid) {
        PartDef p;
        p.kind = PartKind::Trunk;
        const float z0 = sh.trunkFrontZ - 0.03f, z1 = zTail + 0.1f;
        std::vector<glm::vec3> pts;
        for (float z : {z0, z1}) {
            const CarSection s = sh.at(z);
            for (float u : {0.8f, 0.0f, -0.8f})
                pts.push_back({u * s.halfWidth, s.top - 0.012f, z});
        }
        partNodes(p, pts, trunkMass);
        plate(p, 3, 2);
        p.hinges.push_back(pin(p.nodes[0], BeamKind::Hinge, 22000.0f));
        p.hinges.push_back(pin(p.nodes[2], BeamKind::Hinge, 22000.0f));
        p.latches.push_back(pin(p.nodes[4], BeamKind::Latch, 8000.0f));
        support(p);
        stopsFor(p, {0.0f, 1.0f, 0.0f});
        strap(p, p.nodes[4], L.nodes[p.nodes[4]].rest, (z0 - z1) * 1.3f);
        p.aeroArea = (z0 - z1) * sh.at(z0).halfWidth * 1.6f;
        p.zMin = zTail;
        p.zMax = sh.trunkFrontZ;
        st.parts.push_back(std::move(p));
    }
    // Doors: 3 along x 2 high, hinged at the front edge, latched at the back.
    {
        struct DoorSpan {
            PartKind left, right;
            float z0, z1;
        };
        std::vector<DoorSpan> spans;
        if (sh.twoDoors) {
            spans.push_back({PartKind::DoorFrontLeft, PartKind::DoorFrontRight, sh.doorMiddleZ, sh.doorFrontZ});
        } else {
            spans.push_back({PartKind::DoorFrontLeft, PartKind::DoorFrontRight, sh.doorMiddleZ, sh.doorFrontZ});
            spans.push_back({PartKind::DoorRearLeft, PartKind::DoorRearRight, sh.doorRearZ, sh.doorMiddleZ});
        }
        for (const DoorSpan& span : spans)
            for (int side : {1, -1}) {
                PartDef p;
                p.kind = side > 0 ? span.left : span.right;
                p.side = side;
                const float zb = span.z0 + 0.03f, zf = span.z1 - 0.03f, zm = 0.5f * (zb + zf);
                std::vector<glm::vec3> pts;
                // Order: front edge first (u = 0 is the hinge side), low row then high row.
                for (int row = 0; row < 2; ++row)
                    for (float z : {zf, zm, zb}) {
                        const CarSection s = sh.at(z);
                        const float y = row == 0 ? s.bottom + 0.1f : s.belt - 0.04f;
                        pts.push_back({float(side) * s.halfWidth * 0.985f, y, z});
                    }
                partNodes(p, pts, span.z1 - span.z0 > 1.0f ? doorMass : doorMass * 0.85f);
                plate(p, 3, 2);
                p.hinges.push_back(pin(p.nodes[0], BeamKind::Hinge, 48000.0f));
                p.hinges.push_back(pin(p.nodes[3], BeamKind::Hinge, 48000.0f));
                p.latches.push_back(pin(p.nodes[5], BeamKind::Latch, 11000.0f));
                p.latches.push_back(pin(p.nodes[2], BeamKind::Latch, 11000.0f));
                support(p);
                stopsFor(p, {float(side), 0.0f, 0.0f});
                strap(p, p.nodes[5], L.nodes[p.nodes[5]].rest, (zf - zb) * 1.08f);
                p.aeroArea = (zf - zb) * 0.6f;
                p.zMin = span.z0;
                p.zMax = span.z1;
                st.parts.push_back(std::move(p));
            }
    }
    // Bumpers: on four clips each; lose two on one side and it hangs off the other.
    for (int end : {1, -1}) {
        PartDef p;
        p.kind = end > 0 ? PartKind::BumperFront : PartKind::BumperRear;
        const float zEnd = end > 0 ? zNose - 0.05f : zTail + 0.05f;
        const float zIn = zEnd - float(end) * 0.38f;
        const CarSection sEnd = sh.at(zEnd), sIn = sh.at(zIn);
        const float y = 0.5f * (sEnd.bottom + std::min(sEnd.top - 0.12f, 0.6f));
        std::vector<glm::vec3> pts = {{sIn.halfWidth * 0.9f, y, zIn}, {sEnd.halfWidth * 0.75f, y, zEnd},
                                      {0.0f, y, zEnd + float(end) * 0.02f}, {-sEnd.halfWidth * 0.75f, y, zEnd},
                                      {-sIn.halfWidth * 0.9f, y, zIn}};
        partNodes(p, pts, bumperMass);
        for (size_t i = 0; i + 1 < pts.size(); ++i)
            beam(p.nodes[i], p.nodes[i + 1], BeamKind::Part);
        for (size_t i = 0; i + 2 < pts.size(); ++i)
            beam(p.nodes[i], p.nodes[i + 2], BeamKind::Part, 0.6f);
        for (size_t i : {size_t(0), size_t(1), size_t(3), size_t(4)})
            p.latches.push_back(pin(p.nodes[i], BeamKind::Latch, 7000.0f));
        support(p);
        p.zMin = end > 0 ? sh.frontAxleZ + model.physics.wheelRadius + 0.1f : -1e9f;
        p.zMax = end > 0 ? 1e9f : sh.rearAxleZ - model.physics.wheelRadius - 0.1f;
        st.parts.push_back(std::move(p));
    }

    // ---- Masses for the shell: what's left of the car's weight, heavier low down ----------
    float fixedMass = 0.0f;
    std::vector<uint16_t> shell;
    for (size_t i = 0; i < L.nodes.size(); ++i) {
        const Node& n = L.nodes[i];
        const bool special = n.part >= 0 || i == st.engineFront || i == st.engineBack || i == st.tank;
        bool hub = false;
        for (const WheelDef& w : st.wheels)
            hub |= i == w.hub || i == w.knuckle;
        if (special || hub)
            fixedMass += n.mass;
        else
            shell.push_back(uint16_t(i));
    }
    const float shellMass = std::max(carMass - fixedMass, carMass * 0.4f);
    float weightSum = 0.0f;
    for (uint16_t i : shell)
        weightSum += L.nodes[i].rest.y < 0.6f ? 1.4f : 0.8f;
    for (uint16_t i : shell) {
        Node& n = L.nodes[i];
        n.mass = shellMass * (n.rest.y < 0.6f ? 1.4f : 0.8f) / weightSum;
        n.invMass = 1.0f / n.mass;
    }
    st.bodyMass = shellMass;
    st.skinBody = shell;

    // The cabin floor: the car's own frame of reference.
    for (int i = 0; i < rings; ++i) {
        const float z = ringZ[size_t(i)];
        if (z > rearCrushZ + 0.1f && z < frontCrushZ - 0.1f)
            for (int k : {LowL, LowR, MidL, MidR})
                st.core.push_back(ring[size_t(i)][size_t(k)]);
    }
    if (st.core.size() < 6)
        for (int k : {LowL, LowR, MidL, MidR})
            st.core.push_back(ring[size_t(rings / 2)][size_t(k)]);

    st.hull = model.physics.hullPoints;
    for (const glm::vec3& p : st.hull)
        st.hullSkin.push_back(bindPoint(L.nodes, st.skinBody, p));

    st.neighbours.assign(L.nodes.size(), {});
    for (const Beam& b : L.beams) {
        if (b.kind == BeamKind::Hinge || b.kind == BeamKind::Latch || b.kind == BeamKind::Limit || b.kind == BeamKind::Skin)
            continue;
        if (L.nodes[b.a].part != L.nodes[b.b].part)
            continue;
        st.neighbours[b.a].push_back(b.b);
        st.neighbours[b.b].push_back(b.a);
    }
    return st;
}

SkinWeights bindPoint(const std::vector<Node>& nodes, const std::vector<uint16_t>& candidates, const glm::vec3& p)
{
    // The five nearest: the first four carry it, the fifth sets where their pull fades out.
    std::array<std::pair<float, uint16_t>, 5> best;
    best.fill({1e30f, 0});
    for (uint16_t c : candidates) {
        const glm::vec3 d = nodes[c].rest - p;
        const float dd = glm::dot(d, d);
        if (dd >= best[4].first)
            continue;
        size_t i = 4;
        while (i > 0 && best[i - 1].first > dd) {
            best[i] = best[i - 1];
            --i;
        }
        best[i] = {dd, c};
    }
    SkinWeights s;
    const float reach = std::sqrt(best[4].first) * 1.0001f + 1e-4f;
    float total = 0.0f;
    for (size_t i = 0; i < 4; ++i) {
        s.node[i] = best[i].second;
        if (best[i].first >= 1e29f)
            continue;
        const float f = std::max(0.0f, 1.0f - std::sqrt(best[i].first) / reach);
        s.weight[i] = f * f + 1e-6f;
        total += s.weight[i];
    }
    if (total <= 0.0f) {
        s.weight = {1.0f, 0.0f, 0.0f, 0.0f};
        return s;
    }
    for (float& w : s.weight)
        w /= total;
    return s;
}

int CarStructure::partOf(const CarShape& shape, const glm::vec3& c, const glm::vec3& n, bool glass) const
{
    const CarSection s = shape.at(c.z);
    for (size_t i = 0; i < parts.size(); ++i) {
        const PartDef& p = parts[i];
        switch (p.kind) {
        case PartKind::Hood:
        case PartKind::Trunk:
            if (glass)
                break;
            if (c.z > p.zMin + 0.006f && c.z < p.zMax && c.y > s.top - 0.07f && n.y > 0.3f &&
                std::abs(c.x) < s.halfWidth * 0.93f)
                return int(i);
            break;
        case PartKind::DoorFrontLeft:
        case PartKind::DoorFrontRight:
        case PartKind::DoorRearLeft:
        case PartKind::DoorRearRight: {
            const float side = float(p.side);
            if (c.z <= p.zMin + 0.004f || c.z >= p.zMax - 0.004f || c.x * side < s.halfWidth * 0.5f)
                break;
            if (glass) {
                if (std::abs(n.x) > 0.3f)
                    return int(i);
                break;
            }
            if (n.x * side > 0.3f && c.y > s.bottom + 0.012f && c.y < s.belt + 0.035f)
                return int(i);
            // Its inside too (the door card, the armrest, the speaker, the shut faces): everything in the
            // door's band within a hand's width of the skin, so an open door shows its trim.
            if (c.x * side > s.halfWidth - 0.15f && c.y > s.bottom + 0.012f && c.y < s.belt + 0.035f && std::abs(n.y) < 0.8f)
                return int(i);
            break;
        }
        case PartKind::BumperFront:
        case PartKind::BumperRear: {
            if (glass)
                break;
            const bool frontEnd = p.kind == PartKind::BumperFront;
            const bool inZone = frontEnd ? c.z > p.zMin : c.z < p.zMax;
            const float top = std::min(s.top - 0.13f, 0.62f);
            const bool facing = (frontEnd ? n.z > 0.1f : n.z < -0.1f) || std::abs(n.x) > 0.4f;
            if (inZone && facing && c.y < top && c.y > s.bottom - 0.02f)
                return int(i);
            break;
        }
        }
    }
    return -1;
}

} // namespace sandbox::softbody
