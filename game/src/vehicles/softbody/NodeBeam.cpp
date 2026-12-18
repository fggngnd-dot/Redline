#include "NodeBeam.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox::softbody {

uint16_t Lattice::addNode(const glm::vec3& p, float mass, int16_t part)
{
    Node n;
    n.rest = n.pos = n.prev = p;
    n.mass = mass;
    n.invMass = mass > 0.0f ? 1.0f / mass : 0.0f;
    n.part = part;
    nodes.push_back(n);
    return uint16_t(nodes.size() - 1);
}

size_t Lattice::addBeam(uint16_t a, uint16_t b, BeamKind kind, float stiffness, float yieldStrain, float breakStrain,
                        float breakForce, float minRestFraction)
{
    Beam beam;
    beam.a = a;
    beam.b = b;
    beam.kind = kind;
    beam.original = beam.rest = glm::length(nodes[b].rest - nodes[a].rest);
    beam.compliance = stiffness > 0.0f ? 1.0f / stiffness : 0.0f;
    beam.yieldStrain = yieldStrain;
    beam.breakStrain = breakStrain;
    beam.breakForce = breakForce;
    beam.minRest = beam.original * minRestFraction;
    if (beam.original > 1e-4f)
        beam.axis = (nodes[b].rest - nodes[a].rest) / beam.original;
    beam.solid = kind == BeamKind::Crumple || kind == BeamKind::Cabin || kind == BeamKind::Side || kind == BeamKind::Roof;
    beams.push_back(beam);
    return beams.size() - 1;
}

void Lattice::substep(float h, const glm::vec3& accel, const std::vector<glm::vec3>* nodeAccel, const Impactor* impactor,
                      float damping, SolveStats& stats)
{
    ++stats.substeps;
    const float keep = std::max(0.0f, 1.0f - damping * h);
    for (size_t i = 0; i < nodes.size(); ++i) {
        Node& n = nodes[i];
        n.prev = n.pos;
        if (n.invMass == 0.0f || n.gone)
            continue;
        glm::vec3 a = accel;
        if (nodeAccel)
            a += (*nodeAccel)[i];
        n.vel = (n.vel + a * h) * keep;
        n.pos += n.vel * h;
    }

    const float invH2 = 1.0f / (h * h);
    for (Beam& b : beams) {
        if (b.broken)
            continue;
        Node& na = nodes[b.a];
        Node& nb = nodes[b.b];
        if (na.gone || nb.gone)
            continue;
        const float w = na.invMass + nb.invMass;
        if (w == 0.0f)
            continue;
        const glm::vec3 d = nb.pos - na.pos;
        const float len = glm::length(d);
        if (len < 1e-7f) {
            b.force = 0.0f;
            continue;
        }
        float c = len - b.rest;
        if (b.kind == BeamKind::Limit && c <= 0.0f) {
            b.force = 0.0f;
            continue; // a strap only pulls
        }
        const float alpha = b.compliance * invH2;
        const float dl = -c / (w + alpha);
        const glm::vec3 corr = d * (dl / len);
        na.pos -= corr * na.invMass;
        nb.pos += corr * nb.invMass;
        b.force = -dl * invH2; // + pulling, - pushing

        if (b.breakForce > 0.0f) {
            const float f = std::abs(b.force);
            stats.maxPin = std::max(stats.maxPin, f);
            if (f > b.breakForce) {
                b.broken = true;
                ++stats.brokeBeams;
                continue;
            }
        }
        // Bent past its yield point: it stays bent (the rest length follows).
        if (b.yieldStrain > 0.0f) {
            const float limit = b.yieldStrain * b.original;
            const float elastic = len - b.rest;
            float moved = 0.0f;
            if (elastic > limit)
                moved = elastic - limit;
            else if (elastic < -limit)
                moved = elastic + limit;
            if (moved != 0.0f) {
                const float before = b.rest;
                b.rest = std::max(b.rest + moved, b.minRest);
                stats.plasticWork += std::abs(b.rest - before) * std::abs(b.force);
            }
        }
        if (b.breakStrain > 0.0f && len > b.original * (1.0f + b.breakStrain)) {
            b.broken = true;
            ++stats.brokeBeams;
            continue;
        }
        if (b.solid && len < b.original) {
            const float along = glm::dot(nb.pos - na.pos, b.axis);
            if (along < b.minRest) {
                const float gap = std::min(b.minRest - along, 0.01f); // a centimetre a substep at most
                const glm::vec3 push = b.axis * (gap / w);
                na.pos -= push * na.invMass;
                nb.pos += push * nb.invMass;
            }
        }
    }

    for (const Stop& s : stops) {
        if (!s.active)
            continue;
        Node& n = nodes[s.node];
        if (n.invMass == 0.0f || n.gone)
            continue;
        const float dist = glm::dot(s.normal, n.pos) - s.offset;
        if (dist < 0.0f)
            n.pos -= s.normal * dist;
    }

    if (impactor) {
        const Impactor& im = *impactor;
        for (Node& n : nodes) {
            if (n.invMass == 0.0f || n.gone)
                continue;
            const glm::vec3 r = n.pos - im.point;
            const float s = glm::dot(r, im.normal);
            if (s >= 0.0f)
                continue;
            if (std::abs(glm::dot(r, im.tangentU)) > im.halfU || std::abs(glm::dot(r, im.tangentV)) > im.halfV)
                continue;
            if (im.boxed) {
                bool inside = true;
                const glm::vec3 q = n.pos - im.boxCenter;
                for (int k = 0; k < 3 && inside; ++k)
                    if (std::abs(glm::dot(im.boxAxis[k], im.normal)) < 0.7f) // across the hit, not along it
                        inside = std::abs(glm::dot(q, im.boxAxis[k])) <= im.boxHalf[k] + 0.12f;
                if (!inside)
                    continue;
            }
            n.pos -= im.normal * s;
            // Friction: drag it along the face a little less than it wanted to slide.
            glm::vec3 slide = n.pos - n.prev;
            slide -= im.normal * glm::dot(slide, im.normal);
            const float sl = glm::length(slide);
            if (sl > 1e-9f)
                n.pos -= slide * (std::min(sl, -s * im.friction) / sl);
        }
    }

    const float invH = 1.0f / h;
    for (Node& n : nodes)
        if (n.invMass != 0.0f && !n.gone) {
            n.vel = (n.pos - n.prev) * invH;
            // Nothing in a car crash moves at 300 km/h relative to the rest of it: a
            // tangle of constraints fighting each other must not fling nodes off.
            const float v2 = glm::dot(n.vel, n.vel);
            if (v2 > maxSpeed * maxSpeed)
                n.vel *= maxSpeed / std::sqrt(v2);
        }
}

void Lattice::rigidFit(const std::vector<uint16_t>& ids, glm::mat3& rotation, glm::vec3& translation, bool fromRest) const
{
    rotation = glm::mat3(1.0f);
    translation = glm::vec3(0.0f);
    if (ids.empty())
        return;
    glm::vec3 c0(0.0f), c(0.0f);
    for (uint16_t i : ids) {
        c0 += fromRest ? nodes[i].rest : nodes[i].prev;
        c += nodes[i].pos;
    }
    c0 /= float(ids.size());
    c /= float(ids.size());
    glm::mat3 a(0.0f);
    for (uint16_t i : ids) {
        const glm::vec3 q = (fromRest ? nodes[i].rest : nodes[i].prev) - c0;
        const glm::vec3 p = nodes[i].pos - c;
        a += glm::outerProduct(p, q);
    }
    rotation = extractRotation(a);
    translation = c - rotation * c0;
}

glm::vec3 Lattice::momentum() const
{
    glm::vec3 m(0.0f);
    for (const Node& n : nodes)
        if (n.invMass != 0.0f && !n.gone)
            m += n.vel * n.mass;
    return m;
}

float Lattice::totalMass() const
{
    float m = 0.0f;
    for (const Node& n : nodes)
        if (!n.gone)
            m += n.mass;
    return m;
}

glm::mat3 extractRotation(const glm::mat3& a, glm::mat3 r, int iterations)
{
    // Müller et al., "A Robust Method to Extract the Rotational Part of Deformations" (2016).
    for (int it = 0; it < iterations; ++it) {
        const glm::vec3 omega = (glm::cross(r[0], a[0]) + glm::cross(r[1], a[1]) + glm::cross(r[2], a[2])) /
                                (std::abs(glm::dot(r[0], a[0]) + glm::dot(r[1], a[1]) + glm::dot(r[2], a[2])) + 1e-9f);
        const float w = glm::length(omega);
        if (w < 1e-9f)
            break;
        r = glm::mat3_cast(glm::angleAxis(w, omega / w)) * r;
        // Keep it orthonormal.
        r[0] = glm::normalize(r[0]);
        r[2] = glm::normalize(glm::cross(r[0], r[1]));
        r[1] = glm::cross(r[2], r[0]);
    }
    return r;
}

} // namespace sandbox::softbody
