#include "Orca.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::ai {

namespace {

constexpr float kEps = 1e-5f;

float det(glm::vec2 a, glm::vec2 b) { return a.x * b.y - a.y * b.x; }

// The best point on line `i` (inside the speed circle) given lines before it.
bool onLine(const std::vector<OrcaLine>& lines, size_t i, float radius, glm::vec2 opt, bool direction, glm::vec2& result)
{
    const OrcaLine& L = lines[i];
    const float d = glm::dot(L.point, L.direction);
    const float disc = d * d + radius * radius - glm::dot(L.point, L.point);
    if (disc < 0.0f)
        return false; // the speed circle misses this line entirely
    const float root = std::sqrt(disc);
    float tLeft = -d - root, tRight = -d + root;
    for (size_t j = 0; j < i; ++j) {
        const OrcaLine& M = lines[j];
        const float denom = det(L.direction, M.direction);
        const float numer = det(M.direction, L.point - M.point);
        if (std::abs(denom) <= kEps) {
            if (numer < 0.0f)
                return false; // parallel and on the wrong side
            continue;
        }
        const float t = numer / denom;
        if (denom >= 0.0f)
            tRight = std::min(tRight, t);
        else
            tLeft = std::max(tLeft, t);
        if (tLeft > tRight)
            return false;
    }
    if (direction) {
        result = L.point + L.direction * (glm::dot(opt, L.direction) > 0.0f ? tRight : tLeft);
    } else {
        const float t = std::clamp(glm::dot(L.direction, opt - L.point), tLeft, tRight);
        result = L.point + L.direction * t;
    }
    return true;
}

// Incremental 2D linear program: returns how many lines were satisfied before one failed.
size_t solve2(const std::vector<OrcaLine>& lines, float radius, glm::vec2 opt, bool direction, glm::vec2& result)
{
    if (direction)
        result = opt * radius;
    else if (glm::dot(opt, opt) > radius * radius)
        result = glm::normalize(opt) * radius;
    else
        result = opt;
    for (size_t i = 0; i < lines.size(); ++i) {
        if (det(lines[i].direction, lines[i].point - result) > 0.0f) {
            const glm::vec2 keep = result;
            if (!onLine(lines, i, radius, opt, direction, result)) {
                result = keep;
                return i;
            }
        }
    }
    return lines.size();
}

// When no velocity meets them all: the one that breaks the people lines least
// (by distance). The first `walls` lines are walls and stay hard.
void solve3(const std::vector<OrcaLine>& lines, size_t walls, size_t begin, float radius, glm::vec2& result)
{
    float distance = 0.0f;
    std::vector<OrcaLine> projected;
    for (size_t i = begin; i < lines.size(); ++i) {
        if (det(lines[i].direction, lines[i].point - result) <= distance)
            continue;
        projected.assign(lines.begin(), lines.begin() + std::ptrdiff_t(walls));
        for (size_t j = walls; j < i; ++j) {
            OrcaLine line;
            const float d = det(lines[i].direction, lines[j].direction);
            if (std::abs(d) <= kEps) {
                if (glm::dot(lines[i].direction, lines[j].direction) > 0.0f)
                    continue; // same way
                line.point = 0.5f * (lines[i].point + lines[j].point);
            } else {
                line.point = lines[i].point + lines[i].direction * (det(lines[j].direction, lines[i].point - lines[j].point) / d);
            }
            const glm::vec2 dd = lines[j].direction - lines[i].direction;
            const float len = glm::length(dd);
            if (len <= kEps)
                continue;
            line.direction = dd / len;
            projected.push_back(line);
        }
        const glm::vec2 keep = result;
        const glm::vec2 opt(-lines[i].direction.y, lines[i].direction.x);
        if (solve2(projected, radius, opt, true, result) < projected.size())
            result = keep; // (rounding: keep what we had)
        distance = det(lines[i].direction, lines[i].point - result);
    }
}

} // namespace

OrcaLine orcaLine(glm::vec2 position, glm::vec2 velocity, const OrcaNeighbour& other, const OrcaSettings& s, float dt)
{
    const glm::vec2 relPos = other.position - position;
    const glm::vec2 relVel = velocity - other.velocity;
    const float distSq = glm::dot(relPos, relPos);
    const float r = s.radius + other.radius;
    const float rSq = r * r;
    OrcaLine line;
    glm::vec2 u;
    if (distSq > rSq) {
        // Not touching: the velocity obstacle is a truncated cone.
        const float invTau = 1.0f / s.horizon;
        const glm::vec2 w = relVel - invTau * relPos;
        const float wLenSq = glm::dot(w, w);
        const float dot1 = glm::dot(w, relPos);
        if (dot1 < 0.0f && dot1 * dot1 > rSq * wLenSq) {
            // Out to the round end.
            const float wLen = std::sqrt(wLenSq);
            const glm::vec2 unitW = w / std::max(wLen, kEps);
            line.direction = {unitW.y, -unitW.x};
            u = (r * invTau - wLen) * unitW;
        } else {
            // Out to a side of the cone.
            const float leg = std::sqrt(std::max(distSq - rSq, 0.0f));
            if (det(relPos, w) > 0.0f)
                line.direction = glm::vec2(relPos.x * leg - relPos.y * r, relPos.x * r + relPos.y * leg) / distSq;
            else
                line.direction = -glm::vec2(relPos.x * leg + relPos.y * r, -relPos.x * r + relPos.y * leg) / distSq;
            u = glm::dot(relVel, line.direction) * line.direction - relVel;
        }
    } else {
        // Already touching: get apart within this step.
        const float invDt = 1.0f / std::max(dt, 1e-3f);
        const glm::vec2 w = relVel - invDt * relPos;
        const float wLen = glm::length(w);
        const glm::vec2 unitW = w / std::max(wLen, kEps);
        line.direction = {unitW.y, -unitW.x};
        u = (r * invDt - wLen) * unitW;
    }
    line.point = velocity + (1.0f - other.share) * u;
    return line;
}

glm::vec2 orcaPrefer(glm::vec2 want, float side)
{
    const float a = 0.09f * side; // (about 5 degrees; + turns toward rightOf(want))
    const float c = std::cos(a), s = std::sin(a);
    return {want.x * c - want.y * s, want.x * s + want.y * c};
}

OrcaLine wallLine(glm::vec2 normal)
{
    OrcaLine line;
    line.point = glm::vec2(0.0f);
    line.direction = {normal.y, -normal.x};
    return line;
}

glm::vec2 orcaSolve(const std::vector<OrcaLine>& lines, size_t walls, glm::vec2 preferred, float maxSpeed)
{
    walls = std::min(walls, lines.size());
    glm::vec2 result{0.0f};
    const size_t failed = solve2(lines, maxSpeed, preferred, false, result);
    if (failed < lines.size()) {
        if (failed < walls)
            return glm::vec2(0.0f); // boxed in by walls alone (a corner): stand still
        solve3(lines, walls, failed, maxSpeed, result);
    }
    return result;
}

} // namespace sandbox::ai
