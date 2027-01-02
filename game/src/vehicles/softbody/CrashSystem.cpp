#include "CrashSystem.h"

#include <redline/Log.h>

#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <chrono>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/matrix.hpp>

namespace sandbox::softbody {

namespace {
constexpr int kDentSmoothPasses = 2;   // rounding off dents for the mesh (see publish)
constexpr float kDentSmooth = 0.45f;   // how far toward the neighbours' dent each pass goes
constexpr float kDentKeep = 0.9f;      // ...but each keeps at least this much of its depth
constexpr float kMaxShear = 0.55f;     // how far a node's bend may stray from a plain turn (no shards)
} // namespace

using namespace redline::physics;

namespace {

// A number in [0, 1) from a few integers (deterministic "randomness").
float hash01(uint32_t a, uint32_t b, uint32_t c = 0)
{
    uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA77u ^ (c + 0x165667B1u) * 0xC2B2AE3Du;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    h *= 0x297A2D39u;
    h ^= h >> 15;
    return float(h & 0xFFFFFF) / float(0x1000000);
}

glm::vec3 restNormalOf(const PartDef& p)
{
    switch (p.kind) {
    case PartKind::Hood:
    case PartKind::Trunk: return {0.0f, 1.0f, 0.0f};
    case PartKind::BumperFront: return {0.0f, 0.0f, 1.0f};
    case PartKind::BumperRear: return {0.0f, 0.0f, -1.0f};
    default: return {float(p.side), 0.0f, 0.0f};
    }
}

bool hinged(const PartDef& p) { return !p.hinges.empty(); }

// The shortest rotation taking unit vector a onto unit vector b.
glm::quat rotationBetween(const glm::vec3& a, const glm::vec3& b)
{
    const float d = glm::dot(a, b);
    if (d > 0.99999f)
        return glm::quat(1, 0, 0, 0);
    if (d < -0.99999f)
        return glm::angleAxis(3.14159265f, glm::vec3(0, 1, 0));
    const glm::vec3 c = glm::cross(a, b);
    return glm::normalize(glm::quat(1.0f + d, c.x, c.y, c.z));
}

} // namespace

// ---- One car's lattice ---------------------------------------------------------------

CarCrash::CarCrash(const CarStructure& structure) : m_structure(&structure), m_lattice(structure.lattice)
{
    m_parts.assign(structure.parts.size(), PartState::Shut);
    m_partVelocity.assign(structure.parts.size(), glm::vec3(0.0f));
    Result scratch;
    publish(scratch, false);
    m_view = m_work;
}

void CarCrash::run(std::vector<Hit> hits, const Motion& motion, Result& out)
{
    const auto start = std::chrono::steady_clock::now();
    out = Result{};
    out.wheels = m_work.wheels;
    lastSubsteps = 0;
    for (const Hit& h : hits)
        solveHit(h, out);
    bool swung = false;
    if (motion.swing) {
        for (PartState s : m_parts)
            swung |= s == PartState::Loose;
        if (swung)
            swing(motion);
    }
    updateParts(out);
    publish(out, out.crashed || !out.detachedParts.empty() || !out.poppedParts.empty());
    if (swung)
        ++m_work.swingVersion;
    lastJobMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count();
}

void CarCrash::solveHit(const Hit& hit, Result& out)
{
    Lattice& L = m_lattice;
    const CarStructure& st = *m_structure;
    std::vector<glm::vec3> before(L.nodes.size());
    for (size_t i = 0; i < L.nodes.size(); ++i) {
        Node& n = L.nodes[i];
        before[i] = n.pos;
        n.prev = n.pos;
        n.invMass = n.gone ? 0.0f : 1.0f / n.mass;
        if (hit.blast) {
            const glm::vec3 d = n.pos - hit.point + glm::vec3(0.0f, 0.25f, 0.0f);
            const float dist = glm::length(d);
            const float near = std::clamp(1.25f - dist / 3.0f, 0.15f, 1.0f);
            n.vel = (dist > 1e-4f ? d / dist : glm::vec3(0, 1, 0)) * hit.blastStrength * near;
            // The car's own tank and engine going up throws its doors, lids and bumpers, but the shell itself only
            // bulges: its roof lifts and its sides bow out, and it sits there a burnt-out car. (It was blown out
            // as hard as the panels: at rest a ring of black jagged shards, vvslov's 12-26 PC run.)
            if (hit.selfBlast && n.part < 0)
                n.vel *= 0.22f;
        } else {
            n.vel = hit.velocity;
        }
    }
    for (Stop& s : L.stops)
        s.active = false;
    if (hit.selfBlast) {
        // The tank and the engine going up: latches, most hinges and every panel tie let go.
        for (size_t b = 0; b < L.beams.size(); ++b) {
            Beam& beam = L.beams[b];
            if (beam.kind == BeamKind::Latch || beam.kind == BeamKind::Skin ||
                (beam.kind == BeamKind::Hinge && hash01(uint32_t(b), 77) < 0.65f))
                beam.broken = true;
        }
    }

    Impactor im;
    if (!hit.blast) {
        im.point = hit.point + hit.normal * 0.03f;
        im.normal = hit.normal;
        const glm::vec3 helper = std::abs(hit.normal.y) < 0.8f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
        im.tangentU = glm::normalize(glm::cross(hit.normal, helper));
        im.tangentV = glm::cross(hit.normal, im.tangentU);
        im.halfU = hit.footprint.x;
        im.halfV = hit.footprint.y;
        im.friction = 0.35f;
        im.boxed = hit.boxed;
        im.boxCenter = hit.boxCenter;
        im.boxHalf = hit.boxHalf;
        for (int k = 0; k < 3; ++k)
            im.boxAxis[k] = hit.boxAxis[k];
    }
    // Damage only where it's hit (vvslov 12-26: a tap on the back bent the front, smashed its lamps and chipped
    // its paint). The whole car stops against what it hit in a few milliseconds, and in the lattice that
    // jolt alone was enough to fold the soft crumple rails and pop the latches at the far end, a long way
    // past anything a real car's far end feels. A real crash bends metal from the contact inward as far as
    // the crush reaches, and the rest only rides along. So beyond a reach that grows with the hit, beams stay
    // springy for this hit (no bending for good, no tearing, no latches popping), and once it's over the far
    // nodes settle back where they were.
    struct Held { size_t beam; float yieldStrain, breakStrain, breakForce; };
    std::vector<Held> held;
    float reach = 1e9f;
    auto farFrom = [&](size_t i) { return glm::length(before[i] - hit.point); };
    if (!hit.blast) {
        // (A truck's lattice has its rings further apart and its crush runs longer: the reach grows with its length.)
        // (About 2.4 m at 70 km/h: a clipped corner pushes its wheel back through the knuckle and the arms' inner
        // mounts, which reach well into the car; a shorter reach held those springy and the wheel sprang back.
        // A light knock still only reaches a metre and a bit.)
        reach = std::clamp(0.9f + 0.08f * hit.speed, 1.0f, 3.5f) * std::max(1.0f, (st.zNose - st.zTail) / 4.6f);
        for (size_t b = 0; b < L.beams.size(); ++b) {
            Beam& beam = L.beams[b];
            if (beam.broken || std::min(farFrom(beam.a), farFrom(beam.b)) <= reach)
                continue;
            held.push_back({b, beam.yieldStrain, beam.breakStrain, beam.breakForce});
            beam.yieldStrain = 0.0f; // 0: springs back, whatever the strain
            beam.breakStrain = 0.0f;
            beam.breakForce = 0.0f;
        }
    }
    const float mass = L.totalMass();
    L.maxSpeed = (hit.blast ? hit.blastStrength : glm::length(hit.velocity)) * 1.5f + 15.0f;
    const float h = 1.0f / 1200.0f;
    const float tMax = hit.blast ? 0.06f : 0.3f;
    SolveStats stats;
    float t = 0.0f;
    while (t < tMax) {
        L.substep(h, glm::vec3(0.0f), nullptr, hit.blast ? nullptr : &im, 1.5f, stats);
        t += h;
        if (!hit.blast && t > 0.02f && (stats.substeps % 12) == 0) {
            const float along = glm::dot(L.momentum(), -hit.normal);
            if (along < 0.02f * mass * hit.speed)
                break;
        }
    }
    lastSubsteps += stats.substeps;
    if (std::getenv("REDLINE_CRASH_DEBUG") && !hit.blast)
        for (const WheelDef& wd : st.wheels)
            std::fprintf(stderr, "  reach %.2f: wheel hub %.2f knuckle %.2f from the hit\n", reach, farFrom(wd.hub), farFrom(wd.knuckle));
    if (std::getenv("REDLINE_CRASH_DEBUG"))
        std::fprintf(stderr, "hit p(%.2f %.2f %.2f) n(%.2f %.2f %.2f) v %.1f fp %.2f %.2f blast %d: t %.3f s, %d substeps, work %.0f J, broke %d, maxPin %.0f\n",
                     hit.point.x, hit.point.y, hit.point.z, hit.normal.x, hit.normal.y, hit.normal.z, hit.speed,
                     hit.footprint.x, hit.footprint.y, int(hit.blast), t, stats.substeps, stats.plasticWork, stats.brokeBeams, stats.maxPin);

    // How the parts were moving relative to the cabin (for pieces flung off).
    glm::vec3 coreVel(0.0f);
    for (uint16_t c : st.core)
        coreVel += L.nodes[c].vel;
    coreVel /= float(std::max<size_t>(st.core.size(), 1));
    for (size_t p = 0; p < st.parts.size(); ++p) {
        glm::vec3 v(0.0f);
        for (uint16_t n : st.parts[p].nodes)
            v += L.nodes[n].vel;
        v = v / float(std::max<size_t>(st.parts[p].nodes.size(), 1)) - coreVel;
        if (glm::length(v) > glm::length(m_partVelocity[p]))
            m_partVelocity[p] = v;
    }

    align();
    if (!held.empty()) {
        for (const Held& k : held) {
            Beam& beam = L.beams[k.beam];
            beam.yieldStrain = k.yieldStrain;
            beam.breakStrain = k.breakStrain;
            beam.breakForce = k.breakForce;
        }
        // The far end only rode along: back where it was (a half-metre blend into the crushed part).
        for (size_t i = 0; i < L.nodes.size(); ++i) {
            Node& n = L.nodes[i];
            if (n.gone)
                continue;
            const float w = glm::smoothstep(reach, reach + 0.5f, farFrom(i));
            if (w <= 0.0f)
                continue;
            n.pos = glm::mix(n.pos, before[i], w);
            n.prev = n.pos;
            n.vel *= 1.0f - w;
        }
        // (No second align(): the one above already set the frame, and fitting again would nudge every far node by
        // a hair, so a knock's re-bend would redo the whole car's vertices.)
    }

    // How deep it folded where it was hit.
    float crush = 0.0f;
    for (size_t i = 0; i < L.nodes.size(); ++i) {
        if (L.nodes[i].gone)
            continue;
        const glm::vec3 r = before[i] - hit.point;
        const glm::vec3 across = r - hit.normal * glm::dot(r, hit.normal);
        if (glm::length(across) > 0.8f)
            continue;
        crush = std::max(crush, glm::dot(L.nodes[i].pos - before[i], hit.normal));
    }
    lastCrush = crush;
    out.crashed = true;
    out.crashSpeed = std::max(out.crashSpeed, hit.blast ? hit.blastStrength : hit.speed);
    // Loose panels still can't swing in through the body.
    for (size_t p = 0; p < st.parts.size(); ++p)
        if (m_parts[p] == PartState::Loose)
            for (size_t si : st.parts[p].stops) {
                Stop& stop = L.stops[si];
                stop.offset = std::min(stop.offset, glm::dot(stop.normal, L.nodes[stop.node].pos) - 0.012f);
                stop.active = !L.nodes[stop.node].gone;
            }
    if (hit.shiftToward && crush > 0.05f) {
        // Sideways only: a floor crushed on a kerb's edge doesn't pull the car down into the kerb
        // (it did, and the solver threw it out of there metres into the air: vvslov's playtest,
        // 12-24). The car settles on its wheels; only a wall's gap is closed.
        glm::vec3 close = -hit.normal * std::min(crush * 0.85f, 0.6f);
        close.y = 0.0f;
        out.shift += close;
    }
}

void CarCrash::clampFolds()
{
    Lattice& L = m_lattice;
    // However hard and however often it's hit, metal only folds so far: no node
    // goes further from where it was built than a real crumple zone can push
    // it, and the cabin least of all. (Without this, a car hit over and over in
    // a pile-up kept folding until its nodes flew out into long spikes.)
    // Panels hanging loose or gone are left alone: they swing on their hinges.
    for (Node& n : L.nodes) {
        if (n.gone)
            continue;
        if (n.part >= 0 && size_t(n.part) < m_parts.size() && m_parts[size_t(n.part)] != PartState::Shut)
            continue;
        const float reach = n.part >= 0 ? kMaxPanelFold : kMaxBodyFold;
        const glm::vec3 d = n.pos - n.rest;
        const float len = glm::length(d);
        if (len > reach) {
            n.pos = n.rest + d * (reach / len);
            n.prev = n.pos;
            n.vel = glm::vec3(0.0f);
        }
    }
}

void CarCrash::align()
{
    Lattice& L = m_lattice;
    glm::mat3 r;
    glm::vec3 t;
    L.rigidFit(m_structure->core, r, t, true);
    const glm::mat3 inv = glm::transpose(r);
    for (Node& n : L.nodes) {
        n.pos = inv * (n.pos - t);
        n.vel = inv * n.vel;
        n.prev = n.pos;
    }
    clampFolds();
    // Crushed metal stacks up from where it is now.
    for (Beam& b : L.beams) {
        if (!b.solid || b.broken)
            continue;
        const glm::vec3 d = L.nodes[b.b].pos - L.nodes[b.a].pos;
        const float len = glm::length(d);
        if (len > 1e-3f)
            b.axis = d / len;
        b.minRest = std::min(b.minRest, len * 0.9f);
    }
}

void CarCrash::swing(const Motion& motion)
{
    Lattice& L = m_lattice;
    const CarStructure& st = *m_structure;
    for (Node& n : L.nodes)
        n.invMass = 0.0f;
    std::vector<int> loose;
    for (size_t p = 0; p < st.parts.size(); ++p)
        if (m_parts[p] == PartState::Loose) {
            loose.push_back(int(p));
            for (uint16_t n : st.parts[p].nodes)
                if (!L.nodes[n].gone)
                    L.nodes[n].invMass = 1.0f / L.nodes[n].mass;
        }
    if (loose.empty())
        return;
    m_extraAccel.assign(L.nodes.size(), glm::vec3(0.0f));
    // Wind on each loose panel: pushes along its face's normal.
    for (int p : loose) {
        const PartDef& def = st.parts[size_t(p)];
        if (def.aeroArea <= 0.0f)
            continue;
        glm::mat3 r;
        glm::vec3 t;
        L.rigidFit(def.nodes, r, t, true);
        const glm::vec3 n = r * restNormalOf(def);
        const float vn = glm::dot(motion.airflow, n);
        const float force = 0.5f * 1.225f * 1.1f * def.aeroArea * vn * std::abs(vn);
        const glm::vec3 a = n * std::clamp(force / def.mass, -60.0f, 60.0f);
        for (uint16_t id : def.nodes)
            m_extraAccel[id] += a;
    }
    const int steps = 8;
    const float h = motion.dt / float(steps);
    SolveStats stats;
    for (int s = 0; s < steps; ++s) {
        // The car is spinning: centrifugal and Coriolis pulls in its frame.
        for (int p : loose)
            for (uint16_t id : st.parts[size_t(p)].nodes) {
                const Node& n = L.nodes[id];
                const glm::vec3 spin = -glm::cross(motion.omega, glm::cross(motion.omega, n.pos)) -
                                       2.0f * glm::cross(motion.omega, n.vel);
                L.nodes[id].vel += spin * h;
            }
        L.substep(h, motion.accel, &m_extraAccel, nullptr, 0.8f, stats);
        // Hinges flapping wear out (and a bumper on its last clips).
        for (int p : loose) {
            const PartDef& def = st.parts[size_t(p)];
            for (const std::vector<size_t>* pins : {&def.hinges, &def.latches})
                for (size_t b : *pins) {
                    Beam& beam = L.beams[b];
                    if (beam.broken || beam.breakForce <= 0.0f)
                        continue;
                    const float f = std::abs(beam.force) / beam.breakForce;
                    if (f > 0.25f)
                        beam.fatigue += f * h * 1.2f;
                    if (beam.fatigue >= 1.0f)
                        beam.broken = true;
                }
        }
    }
    lastSubsteps += stats.substeps;
}

void CarCrash::updateParts(Result& out)
{
    Lattice& L = m_lattice;
    const CarStructure& st = *m_structure;
    for (size_t p = 0; p < st.parts.size(); ++p) {
        const PartDef& def = st.parts[p];
        if (m_parts[p] == PartState::Gone)
            continue;
        int pins = 0, broken = 0;
        for (const std::vector<size_t>* list : {&def.hinges, &def.latches})
            for (size_t b : *list) {
                ++pins;
                broken += L.beams[b].broken ? 1 : 0;
            }
        if (m_parts[p] == PartState::Shut && broken > 0) {
            m_parts[p] = PartState::Loose;
            out.poppedParts.push_back(int(p));
            for (size_t b : def.supports)
                L.beams[b].broken = true; // it's off the frame now
            // Its stops sit where it is now (it can swing out, not in).
            for (size_t s : def.stops) {
                Stop& stop = L.stops[s];
                stop.offset = glm::dot(stop.normal, L.nodes[stop.node].pos) - 0.012f;
                stop.active = true;
            }
        }
        // Off: every pin gone, or hanging by a single clip that's too weak to hold a hinged panel.
        const bool off = broken >= pins || (!hinged(def) && pins - broken <= 0);
        if (m_parts[p] == PartState::Loose && off) {
            m_parts[p] = PartState::Gone;
            out.detachedParts.push_back(int(p));
            for (uint16_t n : def.nodes)
                L.nodes[n].gone = true;
            if (def.strap >= 0)
                L.beams[size_t(def.strap)].broken = true;
        }
    }
    for (Stop& s : L.stops)
        s.active = s.active && !L.nodes[s.node].gone;

    // Wheels.
    for (int w = 0; w < 4; ++w) {
        const WheelDef& wd = st.wheels[size_t(w)];
        WheelDamage& wdmg = out.wheels[size_t(w)];
        if (m_wheelOff[size_t(w)]) {
            wdmg.off = true;
            continue;
        }
        int holding = 0;
        for (size_t b : wd.mounts)
            holding += L.beams[b].broken ? 0 : 1;
        const Node& hub = L.nodes[wd.hub];
        const Node& knuckle = L.nodes[wd.knuckle];
        glm::vec3 offset = hub.pos - hub.rest;
        const bool off = holding <= 1 || glm::length(offset) > 0.45f;
        if (off) {
            m_wheelOff[size_t(w)] = true;
            wdmg.off = true;
            out.wheelsOff.push_back(w);
            out.wheelsChanged = true;
            L.nodes[wd.hub].gone = L.nodes[wd.knuckle].gone = true;
            continue;
        }
        if (glm::length(offset) > 0.25f)
            offset *= 0.25f / glm::length(offset);
        glm::vec3 axle = hub.pos - knuckle.pos;
        axle = glm::length(axle) > 1e-4f ? glm::normalize(axle) : wd.axle;
        glm::quat tilt = rotationBetween(wd.axle, axle);
        const float angle = glm::angle(tilt);
        if (angle > glm::radians(22.0f))
            tilt = glm::slerp(glm::quat(1, 0, 0, 0), tilt, glm::radians(22.0f) / angle);
        // Bent this far, a driveshaft or half-shaft on this corner snaps (or its joint pops out).
        out.hubBent[size_t(w)] = glm::length(offset) > 0.12f || angle > glm::radians(12.0f);
        if (w < 2)
            out.frontHubsBack = std::max(out.frontHubsBack, -offset.z);
        if (glm::length(offset - wdmg.offset) > 0.002f || glm::angle(tilt * glm::inverse(wdmg.tilt)) > 0.002f) {
            wdmg.offset = offset;
            wdmg.tilt = tilt;
            out.wheelsChanged = true;
        }
    }

    // The engine: radiator pushed into it, the block shoved back, mounts torn.
    float intrusion = 0.0f;
    const Node& ef = L.nodes[st.engineFront];
    for (uint16_t r : st.radiator) {
        const float restGap = L.nodes[r].rest.z - ef.rest.z;
        const float gap = L.nodes[r].pos.z - ef.pos.z;
        intrusion = std::max(intrusion, restGap - gap);
    }
    float health = 1.0f - std::clamp((intrusion - 0.08f) / (st.radiatorGap * 0.9f), 0.0f, 1.0f);
    const Node& eb = L.nodes[st.engineBack];
    const float shove = std::max(0.0f, eb.rest.z - eb.pos.z);
    health -= std::max(0.0f, shove - 0.04f) * 2.5f;
    out.mountsBroken = 0;
    for (size_t b : st.engineMounts)
        if (L.beams[b].broken) {
            health -= 0.1f;
            ++out.mountsBroken;
        }
    out.engineHealth = std::clamp(health, 0.0f, 1.0f);
    out.radiatorSplit = intrusion;
    out.engineShove = shove;

    // The safety cell: how far any of its nodes moved in (the lattice is lined up on the cabin floor).
    float cabin = 0.0f;
    for (uint16_t n : st.cabin)
        if (!L.nodes[n].gone)
            cabin = std::max(cabin, glm::length(L.nodes[n].pos - L.nodes[n].rest));
    out.cabinIntrusion = cabin;

    // The tank: squashed, torn off its straps.
    for (size_t b : st.tankBeams) {
        const Beam& beam = L.beams[b];
        m_tankStrain = std::max(m_tankStrain, beam.broken ? 1.0f : (beam.original - beam.rest) / std::max(beam.original, 1e-3f));
    }
    out.tankRuptured = m_tankStrain > 0.14f;
}

void CarCrash::publish(Result& out, bool shapeChanged)
{
    Lattice& L = m_lattice;
    const CarStructure& st = *m_structure;
    DamageSnapshot& s = m_work;
    if (shapeChanged)
        clampFolds();
    const size_t n = L.nodes.size();
    s.pos.resize(n);
    s.grad.resize(n);
    s.crumple.resize(n);
    for (size_t i = 0; i < n; ++i)
        s.pos[i] = L.nodes[i].pos;
    s.parts = m_parts;
    s.partRot.resize(st.parts.size());
    s.partPos.resize(st.parts.size());
    for (size_t p = 0; p < st.parts.size(); ++p)
        L.rigidFit(st.parts[p].nodes, s.partRot[p], s.partPos[p], true);
    s.wheels = out.wheels;
    bool anyLoose = false;
    for (PartState ps : m_parts)
        anyLoose |= ps == PartState::Loose;
    if (!shapeChanged && !anyLoose && s.shapeVersion != 0)
        return; // nothing moved
    std::vector<int> partOfNode(n, -1);
    for (size_t p = 0; p < st.parts.size(); ++p)
        for (uint16_t id : st.parts[p].nodes)
            partOfNode[id] = int(p);
    // GTA-style dents, not foil: the shell's dents are rounded off for the mesh
    // (each body node's dent is eased toward its neighbours' a little), so the
    // skin shows smooth hollows instead of sharp creases and shards. Only the
    // look: the lattice keeps its real shape.
    {
        std::vector<glm::vec3> dent(n), eased(n);
        for (size_t i = 0; i < n; ++i)
            dent[i] = L.nodes[i].pos - L.nodes[i].rest;
        for (int pass = 0; pass < kDentSmoothPasses; ++pass) {
            for (size_t i = 0; i < n; ++i) {
                eased[i] = dent[i];
                if (partOfNode[i] >= 0 || L.nodes[i].gone || st.neighbours[i].empty())
                    continue;
                glm::vec3 sum(0.0f);
                int count = 0;
                for (uint16_t j : st.neighbours[i])
                    if (partOfNode[j] < 0 && !L.nodes[j].gone) {
                        sum += dent[j];
                        ++count;
                    }
                if (count > 0)
                    eased[i] = glm::mix(dent[i], sum / float(count), kDentSmooth);
            }
            dent.swap(eased);
        }
        // Rounded, but just as deep: a dent keeps (nearly) its depth, only its edges soften.
        for (size_t i = 0; i < n; ++i) {
            const float was = glm::length(L.nodes[i].pos - L.nodes[i].rest), now = glm::length(dent[i]);
            if (now > 1e-5f && now < was * kDentKeep)
                dent[i] *= was * kDentKeep / now;
        }
        // (Dents are in the car frame, like the rest; a body that has moved as a whole
        // keeps that move, since every node shares it.)
        for (size_t i = 0; i < n; ++i)
            if (partOfNode[i] < 0 && !L.nodes[i].gone)
                s.pos[i] = L.nodes[i].rest + dent[i];
    }
    // Each node's deformation, from its beams: F = (sum d r^T)(sum r r^T)^-1, nudged
    // toward its part's rotation so flat panels keep a sensible normal.
    const float eps = 0.02f;
    for (size_t i = 0; i < n; ++i) {
        const glm::mat3 r = partOfNode[i] >= 0 ? s.partRot[size_t(partOfNode[i])] : glm::mat3(1.0f);
        glm::mat3 a = r * eps, b = glm::mat3(1.0f) * eps;
        for (uint16_t j : st.neighbours[i]) {
            const glm::vec3 X = L.nodes[j].rest - L.nodes[i].rest;
            const glm::vec3 x = L.nodes[j].pos - L.nodes[i].pos;
            a += glm::outerProduct(x, X);
            b += glm::outerProduct(X, X);
        }
        glm::mat3 f = a * glm::inverse(b);
        // Keep it sane however mangled the metal is: a badly sheared node would stretch
        // its vertices into long shards, so how far it may stray from a plain turn is capped.
        const float det = glm::determinant(f);
        if (!(det > 0.05f && det < 8.0f))
            f = r;
        const glm::mat3 off = f - r;
        const float stray = std::sqrt(glm::dot(off[0], off[0]) + glm::dot(off[1], off[1]) + glm::dot(off[2], off[2]));
        if (stray > kMaxShear)
            f = r + off * (kMaxShear / stray);
        s.grad[i] = f;
        s.crumple[i] = 0.0f;
    }
    // How far each node was pushed out of place (a panel's nodes: off the panel's own swing).
    std::vector<float> pushed(n, 0.0f);
    for (size_t i = 0; i < n; ++i) {
        const int p = partOfNode[i];
        const glm::vec3 was = p >= 0 ? s.partRot[size_t(p)] * L.nodes[i].rest + s.partPos[size_t(p)] : L.nodes[i].rest;
        pushed[i] = glm::length(L.nodes[i].pos - was);
    }
    for (const Beam& b : L.beams) {
        if (b.kind == BeamKind::Hinge || b.kind == BeamKind::Latch || b.kind == BeamKind::Limit || b.original <= 0.0f)
            continue;
        const float c = std::clamp((b.original - b.rest) / b.original * 4.0f + (b.broken ? 0.3f : 0.0f), 0.0f, 1.0f);
        // The fold is where the metal moved: a long beam (a cross brace, a sill rail) shortened by a hit at one end
        // marks that end only, not a node metres away that never moved (vvslov's 12-26 PC run: a front corner
        // hit drew creases and scraped paint back to the rear quarter).
        s.crumple[b.a] = std::max(s.crumple[b.a], c * glm::smoothstep(0.004f, 0.02f, pushed[b.a]));
        s.crumple[b.b] = std::max(s.crumple[b.b], c * glm::smoothstep(0.004f, 0.02f, pushed[b.b]));
    }
    // Only a real change of shape (a crash, a panel popping or falling off)
    // re-bends the mesh; a loose panel swinging just moves its piece.
    if (shapeChanged || s.shapeVersion == 0) {
        ++m_shapeVersion;
        s.shapeVersion = m_shapeVersion;
        out.shapeChanged = true;
    }

    if (out.crashed) {
        out.hull.resize(st.hull.size());
        for (size_t i = 0; i < st.hull.size(); ++i) {
            out.hull[i] = deformPoint(st.hullSkin[i], st.lattice.nodes, s, st.hull[i]);
            // A crumpled nose sags, but not into the road (it would drag the car round).
            out.hull[i].y = std::max(out.hull[i].y, std::min(st.hull[i].y, 0.12f));
        }
        float worst = 0.0f;
        for (float c : s.crumple)
            worst += c;
        severity = std::max(severity, std::clamp(worst / float(std::max<size_t>(n, 1)) * 3.0f, 0.0f, 1.0f));
    }
}

// ---- The system ------------------------------------------------------------------------

CrashSystem::CrashSystem(PhysicsWorld& physics, const std::vector<CarModelData>& models)
    : m_physics(physics), m_models(models), m_pool(WorkerPool::shared())
{
    const auto& catalogue = carCatalogue();
    m_structures.reserve(models.size());
    for (size_t i = 0; i < models.size(); ++i)
        m_structures.push_back(buildCarStructure(catalogue[std::min(i, catalogue.size() - 1)], models[i]));
}

CrashSystem::~CrashSystem()
{
    m_pool.wait();
    m_running.clear();
    for (Debris& d : m_debris)
        m_physics.removeAndDestroy(d.body);
}

void CrashSystem::impact(Car& car, const glm::vec3& point, const glm::vec3& normal, const glm::vec3& velocity,
                         float closingSpeed, float otherMass, JPH::BodyID other, const glm::vec3& before)
{
    const float self = car.vehicle->settings().mass;
    const float share = otherMass > 0.0f ? otherMass / (self + otherMass) : 1.0f;
    const float speed = closingSpeed * share;
    if (closingSpeed < kMinCrashSpeed || speed < kMinCrashSpeed * 0.5f)
        return;
    if (!(glm::dot(normal, normal) > 1e-12f) || !std::isfinite(point.x + point.y + point.z + velocity.x + velocity.y + velocity.z))
        return; // a contact with no direction: a NaN hit would poison the whole lattice
    if (!car.crash)
        car.crash = std::make_shared<CarCrash>(m_structures[size_t(car.model)]);
    if (m_time - car.crash->lastHitAt < kHitGap && speed < car.crash->lastHitSpeed * 1.5f + 2.0f)
        return; // still settling from the last crash: resting contact, not a new one
    // The hardest hit of this moment: how the car was going into it (for what tears off, CrashSystem::carried).
    if (std::isfinite(before.x + before.y + before.z)) {
        CarCrash& cc = *car.crash;
        if (m_time - cc.impactAt > 0.3f || speed > cc.impactSpeed) {
            cc.impactBefore = before;
            cc.impactToward = glm::normalize(normal);
            cc.impactAt = m_time;
            cc.impactSpeed = speed;
            cc.impactStatic = otherMass <= 0.0f;
        }
    }
    const glm::quat inv = glm::inverse(car.current.rotation);
    CarCrash::Hit hit;
    hit.point = inv * (point - car.current.position);
    hit.normal = glm::normalize(inv * -normal);
    hit.speed = speed;
    hit.shiftToward = otherMass <= 0.0f;
    // How big is what it hit, across the hit? (a lamp post or a wall)
    glm::vec2 half{2.5f, 2.5f};
    if (!other.IsInvalid()) {
        const JPH::AABox box = m_physics.bodies().GetTransformedShape(other).GetWorldSpaceBounds();
        const glm::vec3 ext = toGlm(box.GetExtent());
        const glm::vec3 n = glm::abs(glm::normalize(normal));
        // Extent across the normal, roughly: the two biggest of the box's extents not along it.
        const glm::vec3 across = ext * (glm::vec3(1.0f) - n * n);
        float a = across.x, b = across.y, c = across.z;
        if (a < b) std::swap(a, b);
        if (b < c) std::swap(b, c);
        if (a < b) std::swap(a, b);
        half = {std::clamp(a, 0.08f, 2.5f), std::clamp(b, 0.08f, 2.5f)};
        if (half.y < 0.35f) // a post: tall and thin, whichever way round
            half = {half.y, 2.5f};
        if (std::max(ext.x, std::max(ext.y, ext.z)) < 30.0f) { // not a whole block of the city
            hit.boxed = true;
            hit.boxCenter = inv * (toGlm(box.GetCenter()) - car.current.position);
            hit.boxHalf = ext;
            hit.boxAxis[0] = inv * glm::vec3(1, 0, 0);
            hit.boxAxis[1] = inv * glm::vec3(0, 1, 0);
            hit.boxAxis[2] = inv * glm::vec3(0, 0, 1);
        }
    }
    // Never narrower than the gap between two rings of nodes (the skin between them spreads the load).
    hit.footprint = glm::max(half, glm::vec2(0.26f));
    // Which face of it the car ran into: for a box, the face the car was moving
    // toward (an edge's contact normal points off at an angle; the crush goes
    // along the travel). Otherwise the contact normal.
    const glm::vec3 vLocal = inv * velocity * share;
    if (hit.boxed && glm::length(vLocal) > 0.5f) {
        const glm::vec3 dir = glm::normalize(vLocal);
        int k = 0;
        for (int i = 1; i < 3; ++i)
            if (std::abs(glm::dot(hit.boxAxis[i], dir)) > std::abs(glm::dot(hit.boxAxis[k], dir)))
                k = i;
        const glm::vec3 nIn = hit.boxAxis[k] * (glm::dot(hit.boxAxis[k], dir) > 0.0f ? -1.0f : 1.0f);
        if (glm::dot(nIn, hit.normal) > 0.2f) { // only if it's plausibly the face that was touched
            hit.normal = nIn;
            hit.point = hit.point - nIn * glm::dot(hit.point - (hit.boxCenter + nIn * hit.boxHalf[k]), nIn);
        }
    }
    // Into the face at the closing speed; along it a little (scraping crumples too, but mostly it slides).
    const float along = std::max(glm::dot(vLocal, -hit.normal), hit.speed);
    const glm::vec3 slide = vLocal - (-hit.normal) * glm::dot(vLocal, -hit.normal);
    hit.speed = along;
    hit.velocity = -hit.normal * along + slide * 0.25f;
    // Glass and bits off the struck corner: the harder the hit, the more, once per crash (the other
    // contact points of the same crash, and the resting contacts after it, add none).
    {
        CarCrash& cc = *car.crash;
        if (along > 7.0f && (m_time - cc.shardsAt > 0.5f || along > cc.shardSpeed * 1.5f + 3.0f)) {
            cc.shardsAt = m_time;
            cc.shardSpeed = along;
            const int count = int(std::clamp((along - 7.0f) * 4.0f, 6.0f, 90.0f));
            // (The glass and bits go on as the car was going into it: the car's body has already been stopped.)
            const glm::vec3 carV = carried(car, toGlm(m_physics.bodies().GetLinearVelocity(car.vehicle->body())), uint32_t(m_time * 1000.0f));
            spray(car, point, normal * (-0.25f * along), carV, count, hit.point, glm::normalize(normal));
        }
    }
    auto& pending = car.crash->m_pending;
    // Several contacts in one crash: keep the hardest few.
    if (pending.size() >= 3) {
        auto weakest = std::min_element(pending.begin(), pending.end(),
                                        [](const CarCrash::Hit& a, const CarCrash::Hit& b) { return a.speed < b.speed; });
        if (weakest->speed < hit.speed)
            *weakest = hit;
        return;
    }
    // The same crash reported twice (several contact points): merge.
    for (CarCrash::Hit& h : pending)
        if (!h.blast && glm::length(h.point - hit.point) < 0.5f && glm::dot(h.normal, hit.normal) > 0.8f) {
            h.speed = std::max(h.speed, hit.speed);
            return;
        }
    pending.push_back(hit);
}

void CrashSystem::bullet(Car& car, const glm::vec3& p)
{
    if (!car.crash)
        car.crash = std::make_shared<CarCrash>(m_structures[size_t(car.model)]);
    CarCrash& c = *car.crash;
    const CarStructure& st = c.structure();
    const glm::vec3 tank = st.lattice.nodes[st.tank].rest;
    if (glm::length(p - tank) < 0.5f && p.y < tank.y + 0.4f) {
        ++c.m_tankShots;
        if (!c.tankHoled) {
            c.tankHoled = true;
            redline::log::info("Fuel tank holed: leaking");
        } else if (!c.m_ignitionSent && hash01(car.id, uint32_t(c.m_tankShots), 5) < 0.22f) {
            c.m_ignitionSent = true;
            m_ignitions.push_back({car.id, 0.5f, true}); // a spark in the fuel
        }
    }
    const glm::vec3 engine = st.lattice.nodes[st.engineFront].rest;
    if (std::abs(p.z - engine.z) < 0.7f && std::abs(p.x) < 0.7f && p.y < engine.y + 0.5f) {
        c.shotDamage = std::min(1.0f, c.shotDamage + 0.06f);
        c.engineHealth = std::min(c.engineHealth, 1.0f - c.shotDamage);
        car.vehicle->setEnginePower(c.enginePower());
    }
}

void CrashSystem::blast(Car& car, const glm::vec3& centre, float radius, float strength, bool self)
{
    if (!car.crash)
        car.crash = std::make_shared<CarCrash>(m_structures[size_t(car.model)]);
    CarCrash& c = *car.crash;
    const glm::quat inv = glm::inverse(car.current.rotation);
    CarCrash::Hit hit;
    hit.blast = true;
    if (self) {
        const CarStructure& st = c.structure();
        hit.point = 0.5f * (st.lattice.nodes[st.engineBack].rest + st.lattice.nodes[st.tank].rest);
        hit.blastStrength = 26.0f;
        hit.selfBlast = true;
        c.exploded = true;
        c.engineHealth = 0.0f;
        car.vehicle->setEnginePower(0.0f);
        for (int w = 0; w < 4; ++w)
            car.vehicle->puncture(w);
        // Every window and lamp goes: a shower of it, mostly up and out.
        const glm::vec3 carV = toGlm(m_physics.bodies().GetLinearVelocity(car.vehicle->body()));
        const glm::vec3 mid = car.current.position + car.current.rotation * glm::vec3(0.0f, 0.9f, 0.0f);
        spray(car, mid, glm::vec3(0.0f, 9.0f, 0.0f), carV, 260, glm::vec3(0.0f, 0.9f, 0.0f));
    } else {
        hit.point = inv * (centre - car.current.position);
        const float dist = glm::length(centre - car.current.position);
        const float falloff = 1.0f - dist / (radius * 1.5f);
        if (falloff <= 0.0f)
            return;
        hit.blastStrength = strength * falloff * 0.8f;
        if (hit.blastStrength < 3.0f)
            return;
        // A blast nearby blows the glass in on the near side and out of the far.
        const glm::vec3 away = car.current.position - centre;
        const glm::vec3 dir = glm::length(away) > 0.1f ? glm::normalize(away) : glm::vec3(0.0f, 1.0f, 0.0f);
        const glm::vec3 carV = toGlm(m_physics.bodies().GetLinearVelocity(car.vehicle->body()));
        spray(car, car.current.position + glm::vec3(0.0f, 0.9f, 0.0f), (dir + glm::vec3(0.0f, 0.5f, 0.0f)) * (hit.blastStrength * 0.6f), carV,
              int(std::clamp(hit.blastStrength * 5.0f, 10.0f, 120.0f)), inv * (centre - car.current.position) * 0.3f);
    }
    c.m_pending.push_back(hit);
}

std::vector<CrashSystem::Ignition> CrashSystem::takeIgnitions()
{
    std::vector<Ignition> out;
    out.swap(m_ignitions);
    return out;
}

std::vector<CrashEvent> CrashSystem::takeEvents()
{
    std::vector<CrashEvent> out;
    out.swap(m_events);
    return out;
}

void CrashSystem::finish(std::vector<std::unique_ptr<Car>>& cars)
{
    m_pool.wait();
    for (auto& c : cars)
        if (c->crash && c->crash->m_busy) {
            c->crash->m_busy = false;
            apply(*c, *c->crash);
        }
    m_running.clear();
}

bool CrashSystem::inSight(const glm::vec3& p) const
{
    const glm::vec3 from = m_viewSet ? m_viewPos : m_focus;
    const glm::vec3 d = p - from;
    const float dist = glm::length(d);
    if (dist < 25.0f)
        return true; // round about you: you'd turn and see it gone
    if (dist > kSightRange)
        return false;
    if (!m_viewSet || glm::length(m_viewDir) < 0.5f)
        return true;
    return glm::dot(d / dist, m_viewDir) > 0.25f; // ahead of the camera (a wide view, with room)
}

void CrashSystem::spray(Car& car, const glm::vec3& point, const glm::vec3& push, const glm::vec3& carVelocity, int count,
                        const glm::vec3& where, const glm::vec3& blocked)
{
    if (count <= 0)
        return;
    // Where they come to rest: the ground under the spot (one look for the whole spray).
    // (Looked for a little back from what it hit: straight down at a wall's face the ray can catch the wall.)
    const glm::vec3 look = point - blocked * 0.8f;
    const redline::physics::RayHit ground = m_physics.castRay(look + glm::vec3(0.0f, 0.5f, 0.0f), look - glm::vec3(0.0f, 60.0f, 0.0f), true);
    const float groundY = ground.hit ? ground.point.y : point.y - 60.0f;
    // What breaks here. Car frame: +z the nose; lamps at the ends, side glass and trim along the sides.
    const CarDesign& d = carCatalogue()[std::min(size_t(car.model), carCatalogue().size() - 1)];
    const float halfLength = std::max(d.length * 0.5f, 1.0f);
    const bool front = where.z > halfLength * 0.55f, rear = where.z < -halfLength * 0.55f;
    const bool all = where.y > 0.6f && std::abs(where.z) < 0.3f && std::abs(where.x) < 0.3f; // the car itself going up
    const uint32_t seed = car.id * 7919u + uint32_t(m_shards.size()) * 31u + uint32_t(m_time * 997.0f);
    const float pushLen = glm::length(push);
    for (int i = 0; i < count; ++i) {
        const uint32_t h = seed + uint32_t(i) * 2654435761u;
        const float r = hash01(h, 1);
        Shard s;
        if (all)
            s.kind = r < 0.5f ? ShardKind::Glass : r < 0.6f ? ShardKind::HeadLens : r < 0.68f ? ShardKind::TailLens : r < 0.72f ? ShardKind::Amber
                     : r < 0.85f ? ShardKind::Plastic : r < 0.94f ? ShardKind::Paint : ShardKind::Metal;
        else if (front)
            s.kind = r < 0.3f ? ShardKind::HeadLens : r < 0.38f ? ShardKind::Amber : r < 0.62f ? ShardKind::Plastic : r < 0.8f ? ShardKind::Glass
                     : r < 0.92f ? ShardKind::Paint : ShardKind::Metal;
        else if (rear)
            s.kind = r < 0.32f ? ShardKind::TailLens : r < 0.38f ? ShardKind::Amber : r < 0.62f ? ShardKind::Plastic : r < 0.82f ? ShardKind::Glass
                     : r < 0.94f ? ShardKind::Paint : ShardKind::Metal;
        else
            s.kind = r < 0.62f ? ShardKind::Glass : r < 0.78f ? ShardKind::Plastic : r < 0.93f ? ShardKind::Paint : ShardKind::Metal;
        // Tempered glass breaks into ~1 cm pebbles that fly as little clumps; lens and plastic in 3-12 cm shards.
        s.size = s.kind == ShardKind::Glass ? 0.025f + 0.035f * hash01(h, 2) : 0.03f + 0.09f * hash01(h, 3) * hash01(h, 4);
        const glm::vec3 jitter(hash01(h, 5) - 0.5f, hash01(h, 6) * 0.8f + 0.1f, hash01(h, 7) - 0.5f);
        s.position = point + glm::vec3(jitter.x * 0.6f, (jitter.y - 0.5f) * 0.4f, jitter.z * 0.6f);
        // The car's own speed (the debris field runs on past the impact the way the cars went), the
        // hit's push, and a spread: lighter bits fly further off line.
        const float spread = 1.5f + 0.35f * pushLen;
        s.velocity = carVelocity * (0.55f + 0.4f * hash01(h, 8)) + push * (0.6f + 0.8f * hash01(h, 9)) +
                     glm::vec3(jitter.x, jitter.y, jitter.z) * spread;
        const float into = glm::dot(s.velocity, blocked);
        if (into > 0.0f) // a wall or the other car is there: it bounces back off it instead
            s.velocity -= blocked * (into * (1.25f + 0.3f * hash01(h, 15)));
        s.spinAxis = glm::normalize(glm::vec3(hash01(h, 10) - 0.5f, hash01(h, 11) - 0.5f, hash01(h, 12) - 0.5f) + glm::vec3(1e-3f));
        s.spin = 8.0f + 30.0f * hash01(h, 13);
        s.rotation = glm::angleAxis(6.2831853f * hash01(h, 14), s.spinAxis);
        s.groundY = groundY;
        s.paint = car.paint.linear;
        m_shards.push_back(s);
    }
    // Over budget: the oldest out of sight go, then (past the hard cap) the oldest anywhere.
    if (int(m_shards.size()) > kMaxShards) {
        const size_t over = m_shards.size() - size_t(kMaxShards);
        size_t removed = 0;
        auto out = std::remove_if(m_shards.begin(), m_shards.end(), [&](const Shard& s) {
            if (removed >= over || inSight(s.position))
                return false;
            ++removed;
            return true;
        });
        m_shards.erase(out, m_shards.end());
        if (int(m_shards.size()) > kHardMaxShards)
            m_shards.erase(m_shards.begin(), m_shards.begin() + std::ptrdiff_t(m_shards.size() - size_t(kHardMaxShards)));
    }
}

void CrashSystem::stepShards(float dt)
{
    for (Shard& s : m_shards) {
        s.age += dt;
        if (s.resting)
            continue;
        s.velocity.y -= 9.81f * dt;
        s.velocity *= 1.0f - std::min(dt * (s.kind == ShardKind::Glass ? 0.25f : 0.6f), 0.5f); // air: flat shards flutter
        s.position += s.velocity * dt;
        s.rotation = glm::normalize(glm::angleAxis(s.spin * dt, s.spinAxis) * s.rotation);
        const float rest = s.groundY + 0.004f;
        if (s.position.y <= rest) {
            s.position.y = rest;
            if (s.bounces < 1 && s.velocity.y < -2.0f) {
                // One skip off the road, then it slides to a stop.
                ++s.bounces;
                s.velocity = glm::vec3(s.velocity.x * 0.45f, -s.velocity.y * 0.22f, s.velocity.z * 0.45f);
                s.spin *= 0.5f;
            } else {
                s.resting = true;
                s.velocity = glm::vec3(0.0f);
                // Lying flat, its own way round.
                const glm::vec3 f = s.rotation * glm::vec3(0, 0, 1);
                s.rotation = glm::angleAxis(std::atan2(f.x, f.z), glm::vec3(0, 1, 0));
            }
        }
    }
    // Fallen into nothing, or forgotten long since out of sight.
    m_shards.erase(std::remove_if(m_shards.begin(), m_shards.end(),
                                  [&](const Shard& s) { return s.position.y < s.groundY - 1.0f || (s.age > 600.0f && !inSight(s.position)); }),
                   m_shards.end());
}

void CrashSystem::trimDebris()
{
    while (int(m_debris.size()) > kMaxDebris) {
        size_t pick = m_debris.size();
        for (size_t i = 0; i < m_debris.size(); ++i)
            if (!inSight(m_debris[i].current.position)) {
                pick = i; // the oldest out of sight
                break;
            }
        if (pick == m_debris.size()) {
            if (int(m_debris.size()) <= kHardMaxDebris)
                return; // everything in view: keep it all for now
            pick = 0;
        }
        m_physics.removeAndDestroy(m_debris[pick].body);
        m_debris.erase(m_debris.begin() + std::ptrdiff_t(pick));
    }
}

void CrashSystem::update(std::vector<std::unique_ptr<Car>>& cars, const glm::vec3& focus, float dt)
{
    m_focus = focus;
    m_time += dt;
    // 1. Last step's jobs.
    finish(cars);
    m_lastStepWorkMs = float(m_workMicros.exchange(0)) / 1000.0f;
    m_totalWorkMs += m_lastStepWorkMs;

    // Pieces on the road.
    JPH::BodyInterface& bi = m_physics.bodies();
    for (size_t i = 0; i < m_debris.size();) {
        Debris& d = m_debris[i];
        d.age += dt;
        d.previous = d.current;
        JPH::RVec3 p;
        JPH::Quat q;
        bi.GetPositionAndRotation(d.body, p, q);
        d.current = {toGlm(JPH::Vec3(p)), toGlm(q)};
        // Fallen through the world, or long since forgotten out of sight.
        if (d.current.position.y < -40.0f || (d.age > 600.0f && !inSight(d.current.position))) {
            m_physics.removeAndDestroy(d.body);
            m_debris.erase(m_debris.begin() + std::ptrdiff_t(i));
            continue;
        }
        ++i;
    }
    trimDebris(); // the view moved: pieces kept while seen can go now
    stepShards(dt);

    // 2. Who swings their loose panels this step: the nearest few.
    std::vector<std::pair<float, Car*>> swingers;
    for (auto& c : cars) {
        if (!c->crash)
            continue;
        bool loose = false;
        for (PartState s : c->crash->m_parts)
            loose |= s == PartState::Loose;
        if (!loose)
            continue;
        const float d = glm::length(c->current.position - focus);
        if (d < kSwingRange)
            swingers.push_back({d, c.get()});
    }
    std::sort(swingers.begin(), swingers.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    if (swingers.size() > size_t(kMaxSwinging))
        swingers.resize(size_t(kMaxSwinging));
    m_swinging = int(swingers.size());

    // 3. This step's jobs.
    int crashJobs = 0;
    const glm::vec3 gravity = m_physics.gravity();
    for (auto& cp : cars) {
        Car& car = *cp;
        if (!car.crash)
            continue;
        CarCrash& c = *car.crash;
        const VehicleState& vs = car.vehicle->state();
        const glm::quat inv = glm::inverse(car.current.rotation);
        CarCrash::Motion motion;
        motion.dt = dt;
        const glm::vec3 accel = c.m_haveVelocity ? (vs.velocity - c.m_lastVelocity) / dt : glm::vec3(0.0f);
        // A crash's spike isn't something a hinge "feels" as a steady pull.
        const glm::vec3 felt = glm::length(accel) > 60.0f ? accel * (60.0f / glm::length(accel)) : accel;
        c.m_lastVelocity = vs.velocity;
        c.m_haveVelocity = true;
        motion.accel = inv * (gravity - felt);
        motion.omega = inv * toGlm(bi.GetAngularVelocity(car.vehicle->body()));
        motion.airflow = inv * -vs.velocity;
        for (const auto& s : swingers)
            motion.swing |= s.second == &car;

        // Coolant running out of a split radiator, and the engine cooking without it.
        if (c.coolantLeak > 0.0f && c.coolant > 0.0f)
            c.coolant = std::max(0.0f, c.coolant - dt * c.coolantLeak / 45.0f); // a wide split empties in ~45 s
        if (!c.seized && !c.exploded) {
            const VehicleSettings& set = car.vehicle->settings();
            const float load = std::clamp(vs.rpm / std::max(set.redlineRpm, 1000.0f), 0.0f, 1.0f) * (0.4f + 0.6f * vs.throttle);
            const float dry = std::clamp(1.0f - c.coolant / 0.45f, 0.0f, 1.0f); // the pump moves enough until ~half is gone
            const float before = c.heat;
            if (car.vehicle->enginePower() <= 0.0f)
                c.heat = std::max(0.0f, c.heat - dt * 0.01f);            // off: it slowly cools
            else
                c.heat = std::max(0.0f, c.heat + dt * (dry * (0.15f + 0.85f * load) / 50.0f - (1.0f - dry) * 0.01f));
            if (c.heat >= CarCrash::kSeizeHeat) {
                c.seized = true;
                redline::log::info("Engine seized: it ran without coolant");
            }
            if (c.seized || (c.heat > 1.0f && std::abs(c.heat - before) > 0.0f))
                car.vehicle->setEnginePower(c.enginePower());
            else if (before > 1.0f && c.heat <= 1.0f)
                car.vehicle->setEnginePower(c.enginePower());
        }

        // Fuel dribbling out of a holed tank.
        if (c.leaking()) {
            c.fuel = std::max(0.0f, c.fuel - dt * 0.004f);
            c.m_leakClock += dt;
            if (c.m_leakClock > 0.5f && glm::length(car.current.position - focus) < 250.0f) {
                c.m_leakClock = 0.0f;
                const CarStructure& st = c.structure();
                glm::vec3 drop = car.current.position + car.current.rotation * st.lattice.nodes[st.tank].rest;
                // Fuel runs down to the road (or whatever's under the tank): find
                // the ground below the tank, never the car's own height. Nothing
                // under it within a few metres (on a heap of wrecks): no puddle.
                const redline::physics::RayHit ground =
                    m_physics.castRay(drop + glm::vec3(0.0f, 0.3f, 0.0f), drop - glm::vec3(0.0f, 4.0f, 0.0f), true);
                const bool onGround = ground.hit && ground.normal.y > 0.6f;
                drop.y = ground.point.y + 0.015f;
                if (onGround && (c.puddles.empty() || glm::length(c.puddles.back() - drop) > 0.25f)) {
                    c.puddles.push_back(drop);
                    if (c.puddles.size() > 40)
                        c.puddles.erase(c.puddles.begin());
                }
            }
        }

        std::vector<CarCrash::Hit> hits;
        if (!c.m_pending.empty() && crashJobs < 6) {
            hits.swap(c.m_pending);
            ++crashJobs;
            c.lastHitAt = m_time;
            c.lastHitSpeed = 0.0f;
            for (const CarCrash::Hit& h : hits)
                if (!h.blast)
                    c.lastHitSpeed = std::max(c.lastHitSpeed, h.speed);
        }
        if (hits.empty() && !motion.swing)
            continue;
        c.m_busy = true;
        std::shared_ptr<CarCrash> keep = car.crash;
        m_running.push_back(keep);
        m_crashesSolved += int(hits.size());
        m_pool.submit([this, keep, hits = std::move(hits), motion]() mutable {
            keep->run(std::move(hits), motion, keep->m_result);
            m_workMicros.fetch_add(int(keep->lastJobMs * 1000.0f));
        });
    }
}

void CrashSystem::apply(Car& car, CarCrash& c)
{
    CarCrash::Result& r = c.m_result;
    c.m_view = c.m_work;
    Vehicle& v = *car.vehicle;
    JPH::BodyInterface& bi = m_physics.bodies();
    if (r.crashed) {
        ++car.damageVersion;
        car.damage = std::max(car.damage, std::max(c.severity, std::clamp(c.lastCrush / 0.9f, 0.0f, 1.0f)));
        if (!r.hull.empty())
            v.setHull(r.hull);
        if (glm::length(r.shift) > 0.01f) {
            const glm::vec3 move = car.current.rotation * r.shift;
            const glm::vec3 at = toGlm(JPH::Vec3(bi.GetPosition(v.body())));
            bi.SetPosition(v.body(), toJolt(at + move), JPH::EActivation::Activate);
            car.current.position += move;
            car.previous.position += move;
        }
    }
    if (r.wheelsChanged)
        for (int w = 0; w < 4; ++w) {
            const WheelDamage& wd = r.wheels[size_t(w)];
            if (wd.off) {
                if (!v.wheelDetached(w)) {
                    spawnWheelDebris(car, w);
                    v.detachWheel(w);
                    CrashEvent e;
                    e.position = car.wheels[size_t(w)].position;
                    e.speed = 8.0f;
                    e.involvesPlayer = car.driven;
                    m_events.push_back(e);
                }
            } else {
                v.setWheelAlignment(w, wd.offset, wd.tilt);
            }
        }
    c.engineHealth = std::min(r.engineHealth, 1.0f - c.shotDamage);
    if (c.exploded)
        c.engineHealth = 0.0f;
    applyDrivetrain(car, c);
    if (r.tankRuptured && !c.tankHoled) {
        c.tankHoled = true;
        redline::log::info("Fuel tank ruptured in the crash: leaking");
    }
    // A wrecked engine (or a very hard hit) catches fire.
    if (!c.m_ignitionSent && !c.exploded) {
        const bool wrecked = c.engineHealth < 0.1f;
        const bool violent = r.crashSpeed > 24.0f && hash01(car.id, uint32_t(c.m_shapeVersion), 9) < 0.35f;
        if (wrecked || violent) {
            c.m_ignitionSent = true;
            m_ignitions.push_back({car.id, wrecked ? 10.0f + 20.0f * hash01(car.id, 3) : 4.0f, c.tankHoled});
        }
    }
    for (size_t i = 0; i < r.poppedParts.size(); ++i) {
        CrashEvent e;
        e.position = car.current.position;
        e.speed = 3.0f;
        e.involvesPlayer = car.driven;
        m_events.push_back(e);
    }
    for (int p : r.detachedParts) {
        spawnPartDebris(car, c, p);
        CrashEvent e;
        e.position = car.current.position;
        e.speed = 6.0f;
        e.involvesPlayer = car.driven;
        m_events.push_back(e);
    }
}

void CrashSystem::rebuildStructures(std::vector<std::unique_ptr<Car>>& cars)
{
    finish(cars); // no job may be reading a structure while it's replaced
    const auto& catalogue = carCatalogue();
    for (size_t i = 0; i < m_structures.size() && i < m_models.size(); ++i) {
        CarStructure fresh = buildCarStructure(catalogue[std::min(i, catalogue.size() - 1)], m_models[i]);
        // Same shape, only stiffer or softer: cars already carrying a lattice copy still match it.
        if (fresh.lattice.nodes.size() == m_structures[i].lattice.nodes.size() &&
            fresh.lattice.beams.size() == m_structures[i].lattice.beams.size())
            m_structures[i] = std::move(fresh);
    }
}

float CarCrash::enginePower() const
{
    if (seized || engineHealth < 0.06f)
        return 0.0f;
    float p = 0.25f + 0.75f * engineHealth;
    // Overheating: the computer pulls timing, then it starts to knock and lose compression.
    if (heat > 1.0f)
        p *= std::max(0.2f, 1.0f - (heat - 1.0f) * 2.2f);
    return p;
}

void CrashSystem::applyDrivetrain(Car& car, CarCrash& c)
{
    CarCrash::Result& r = c.m_result;
    Vehicle& v = *car.vehicle;
    const VehicleSettings& vs = v.settings();
    const float leak0 = c.coolantLeak, box0 = c.gearbox;
    const std::array<bool, 2> axles0 = c.axleBroken;
    // Damage only gets worse (the lattice can spring back a little between jobs).
    c.cabinIntrusion = std::max(c.cabinIntrusion, r.cabinIntrusion);
    // A radiator pushed back onto the fan splits: coolant runs out, then the engine cooks. The bumper
    // beam and its crush cans take the first ~10 cm (a parking knock or a nudge leaves it sealed).
    if (r.radiatorSplit > 0.1f)
        c.coolantLeak = std::max(c.coolantLeak, std::clamp((r.radiatorSplit - 0.1f) / 0.2f, 0.15f, 1.0f));
    // The block shoved back into the gearbox, or torn off its mounts: gears strip, the clutch cooks.
    const float box = 1.0f - std::clamp((r.engineShove - 0.06f) / 0.24f, 0.0f, 1.0f) - 0.15f * float(r.mountsBroken);
    c.gearbox = std::min(c.gearbox, std::clamp(box, 0.0f, 1.0f));
    // Drive shafts: a driven corner bent far out of line snaps its half-shaft. The block shoved
    // far back takes the front axles (transaxle) on a front-driver, the prop shaft on the others.
    for (int w = 0; w < 4; ++w)
        if (r.hubBent[size_t(w)])
            c.axleBroken[size_t(w / 2)] = true;
    if (r.engineShove > 0.3f)
        c.axleBroken[vs.drive == redline::physics::DriveLayout::FrontWheel ? 0 : 1] = true;
    c.steering = std::min(c.steering, 1.0f - std::clamp((r.frontHubsBack - 0.05f) / 0.2f, 0.0f, 0.6f));

    if (c.coolantLeak > leak0 || c.gearbox < box0 - 0.05f || c.axleBroken != axles0) {
        char line[200];
        std::snprintf(line, sizeof line, "Car %u (%s) drivetrain: radiator leak %.2f, gearbox %.2f, shafts %s%s, steering %.2f",
                      car.id, m_structures[size_t(car.model)].model.c_str(), double(c.coolantLeak), double(c.gearbox),
                      c.axleBroken[0] ? "F" : "-", c.axleBroken[1] ? "R" : "-", double(c.steering));
        redline::log::info(line);
    }
    redline::physics::DrivetrainDamage d;
    const int gears = int(vs.gearRatios.size());
    if (c.gearbox < 0.85f)
        d.topGear = std::max(1, int(std::ceil(float(gears) * c.gearbox)));
    d.clutch = c.gearbox < 0.12f ? 0.15f : 1.0f - (1.0f - c.gearbox) * 0.45f;
    d.axleBroken = c.axleBroken;
    d.steering = c.steering;
    v.setDrivetrainDamage(d);
    v.setEnginePower(c.enginePower());
}

glm::vec3 CrashSystem::carried(const Car& car, const glm::vec3& now, uint32_t seed) const
{
    // The crash solves a step or two after the contact, by when the body has been stopped (or thrown back) by what it
    // hit. A door, a hood, a wheel that tears off isn't held by it any more: it goes on with most of what the car had,
    // less what the obstacle took. Into a standing wall or post that's none of the speed straight at it (it glances up
    // and off to the side instead); into another car, whose front gives and moves on, a share of it.
    if (!car.crash || m_time - car.crash->impactAt > 1.5f)
        return now;
    const CarCrash& c = *car.crash;
    const glm::vec3 lost = c.impactBefore - now;
    const glm::vec3 n = c.impactToward;
    float into = glm::dot(lost, n);
    const glm::vec3 across = lost - n * into;
    // Only what it was going in with: a parked car shunted from behind "lost" speed toward the car that hit it, but
    // nothing of its own flies on that way (its torn bumper goes with it, shoved along).
    into = std::min(into, std::max(glm::dot(c.impactBefore, n), 0.0f));
    const float keep = 0.55f + 0.35f * hash01(seed, 21); // (it was slowed a little while it crumpled and tore)
    glm::vec3 v = now + across * keep;
    if (into > 0.0f) {
        const glm::vec3 up(0.0f, 1.0f, 0.0f);
        glm::vec3 side = glm::cross(n, up);
        side = glm::dot(side, side) > 1e-4f ? glm::normalize(side) : glm::vec3(1.0f, 0.0f, 0.0f);
        const float sway = (hash01(seed, 22) - 0.5f) * 0.5f;
        if (c.impactStatic)
            v += (up * (0.2f + 0.2f * hash01(seed, 23)) + side * sway) * into;
        else
            v += (n * (0.35f + 0.3f * hash01(seed, 24)) + up * 0.12f + side * sway * 0.6f) * into;
    }
    return v;
}

void CrashSystem::spawnPartDebris(Car& car, CarCrash& c, int part)
{
    const CarStructure& st = c.structure();
    const PartDef& def = st.parts[size_t(part)];
    const DamageSnapshot& s = c.m_view;
    const glm::mat3 r = s.partRot[size_t(part)];
    const glm::vec3 t = s.partPos[size_t(part)];
    glm::vec3 c0(0.0f);
    for (uint16_t n : def.nodes)
        c0 += st.lattice.nodes[n].rest;
    c0 /= float(def.nodes.size());
    Debris d;
    d.id = m_nextDebris++;
    d.carId = car.id;
    d.model = car.model;
    d.part = part;
    d.paint = car.paint;
    d.burnt = c.exploded ? 0.85f : 0.0f; // (a cook-off comes after the fire has had the paint a while)
    d.centre = c0;
    const glm::mat3 rt = glm::transpose(r);
    for (uint16_t n : def.nodes)
        d.nodes.push_back(rt * (s.pos[n] - t));
    const glm::quat rot = car.current.rotation * glm::quat_cast(r);
    const glm::vec3 pos = car.current.position + car.current.rotation * (r * c0 + t);
    glm::vec3 half = def.halfExtents;
    half = glm::max(half, glm::vec3(0.025f));
    JPH::RefConst<JPH::Shape> box = new JPH::BoxShape(toJolt(half), 0.01f);
    d.body = m_physics.addDynamic(box, pos, rot, def.mass, 0.55f, 0.15f);
    JPH::BodyInterface& bi = m_physics.bodies();
    const glm::vec3 base = carried(car, toGlm(bi.GetPointVelocity(car.vehicle->body(), JPH::RVec3(toJolt(pos)))), d.id);
    glm::vec3 fling = car.current.rotation * c.m_partVelocity[size_t(part)];
    if (c.impactStatic == false && m_time - c.impactAt < 1.5f) {
        // Against another car the lattice's crush (solved as if what it hit stood still) isn't flight: the two fronts
        // are moving on together, so the panel's push back into its own car (or forward, the one shunted) mostly goes.
        const float along = glm::dot(fling, c.impactToward);
        fling -= c.impactToward * along * 0.8f;
    }
    if (glm::length(fling) > 25.0f)
        fling *= 25.0f / glm::length(fling);
    bi.SetLinearVelocity(d.body, toJolt(base + fling));
    bi.SetAngularVelocity(d.body, toJolt(glm::vec3(hash01(d.id, 1) - 0.5f, hash01(d.id, 2) - 0.5f, hash01(d.id, 3) - 0.5f) *
                                         (2.0f + glm::length(fling) * 0.4f)));
    d.current = d.previous = {pos, rot};
    m_debris.push_back(std::move(d));
    trimDebris();
    // Tearing off, it sheds its clips, trim and chips of paint (and its window, a door's or the hatch's).
    spray(car, pos, fling * 0.5f, base, 14 + int(glm::length(fling)), c0);
    redline::log::info(std::string("The ") + partName(def.kind) + " came off");
}

void CrashSystem::spawnWheelDebris(Car& car, int wheel)
{
    const VehicleSettings& vs = car.vehicle->settings();
    Debris d;
    d.id = m_nextDebris++;
    d.carId = car.id;
    d.model = car.model;
    d.wheel = wheel;
    d.paint = car.paint;
    const glm::vec3 pos = car.wheels[size_t(wheel)].position;
    const glm::quat rot = car.wheels[size_t(wheel)].steering;
    JPH::RefConst<JPH::Shape> cyl =
        JPH::RotatedTranslatedShapeSettings(JPH::Vec3::sZero(), JPH::Quat::sRotation(JPH::Vec3::sAxisZ(), 1.5707963f),
                                            new JPH::CylinderShape(vs.wheelWidth * 0.5f + 0.02f, vs.wheelRadius, 0.02f))
            .Create()
            .Get();
    d.body = m_physics.addDynamic(cyl, pos, rot, 22.0f, 0.9f, 0.3f);
    JPH::BodyInterface& bi = m_physics.bodies();
    const glm::vec3 base = carried(car, toGlm(bi.GetPointVelocity(car.vehicle->body(), JPH::RVec3(toJolt(pos)))), d.id);
    const glm::vec3 outward = car.current.rotation * glm::vec3((wheel % 2) == 0 ? 1.0f : -1.0f, 0.3f, 0.0f);
    const glm::vec3 v = base + outward * 2.5f;
    bi.SetLinearVelocity(d.body, toJolt(v));
    // Still turning at road speed as it tears away: it rolls off down the road, wobbles and falls over.
    const glm::vec3 axle = rot * glm::vec3(1.0f, 0.0f, 0.0f);
    const glm::vec3 roll = glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(v.x, 0.0f, v.z)) / std::max(vs.wheelRadius, 0.2f);
    bi.SetAngularVelocity(d.body, toJolt(axle * glm::dot(roll, axle)));
    spray(car, pos, outward * 2.0f, base, 10, glm::inverse(car.current.rotation) * (pos - car.current.position));
    d.current = d.previous = {pos, rot};
    m_debris.push_back(std::move(d));
    trimDebris();
    redline::log::info("A wheel was torn off");
}

} // namespace sandbox::softbody
