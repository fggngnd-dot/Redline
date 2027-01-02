// The working machines' moving joints, on small made-up machines (no packs needed): a linkage that keeps its
// link's length (PieceDriver::Reach), a bucket that two levers move together (a grid), hoses and ropes that stay
// fixed at both ends and bend or stretch between them (PieceDriver::Strap), a hook that hangs the way it's swung
// (PieceDriver::Dangle, OneOffPose::sway) and track shoes that run round their loop with the drive
// (PieceDriver::Tread). vvslov's first machine critique (2027-01-01): no clipping, hoses that connect to something
// and bend with what they feed, hooks with physics, tracks that turn.
//
// Run RedlineLinkageChecks; it returns non-zero if any check failed.

#include "../game/src/CarModels.h"
#include "../game/src/OneOffCars.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <memory>
#include <string>
#include <vector>

using namespace sandbox;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.4f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

PiecePart piece(const std::string& name, int parent, PieceDriver driver, glm::vec3 pivot, glm::vec3 axis = {1, 0, 0})
{
    PiecePart p;
    p.name = name;
    p.parent = parent;
    p.driver = driver;
    p.pivot = pivot;
    p.axis = axis;
    p.degrees = 1.0f;
    return p;
}

glm::vec3 at(const std::vector<glm::mat3>& t, const std::vector<glm::vec3>& s, int i, glm::vec3 p)
{
    return i < 0 ? p : t[size_t(i)] * p + s[size_t(i)];
}

// An arm on the body (lever 0, 0..80 degrees up: about -x, as the machines' files have it), a rocker on the arm kept a link's length from a pin on
// the body, a bucket on the arm levelled by a grid over its own lever (1) and the arm's.
CarModelData loader()
{
    CarModelData d;
    PiecePart arm = piece("arm", -1, PieceDriver::Work, {0, 1, 0}, {-1, 0, 0});
    arm.which = 0;
    arm.table = {{-1, 0}, {1, 80}};
    d.parts.push_back(arm);                                                           // 0
    d.parts.push_back(piece("rocker", 0, PieceDriver::Reach, {0, 1, 1}));              // 1
    d.parts.push_back(piece("rocker_pin", 1, PieceDriver::Fixed, {0, 1.5f, 1}));       // 2
    d.parts.push_back(piece("frame_pin", -1, PieceDriver::Fixed, {0, 1.5f, 0.2f}));    // 3
    d.parts[1].reachMine = 2;
    d.parts[1].reachOther = 3;
    d.parts[1].reachTable = {{-1, 0.8f}, {1, 0.8f}};
    PiecePart bucket = piece("bucket", 0, PieceDriver::Work, {0, 1, 2}, {-1, 0, 0});
    bucket.which = 1;
    bucket.table = {{-1, -30}, {1, 30}};
    bucket.gridControl = 0;
    bucket.gridX = {-1, 1};
    bucket.gridY = {-1, 1};
    bucket.gridV = {-30, 30, -110, -50}; // (held level: 80 degrees of arm taken back off at the top)
    d.parts.push_back(bucket);                                                        // 4
    d.workNames = {"arm_lift", "arm_tilt"};
    return d;
}

} // namespace

int main()
{
    std::printf("A linkage keeps its link's length\n");
    {
        const CarModelData d = loader();
        float worst = 0.0f;
        for (float v = -1.0f; v <= 1.0f; v += 0.25f) {
            OneOffPose pose;
            pose.work[0] = v;
            std::vector<glm::mat3> t;
            std::vector<glm::vec3> s;
            posePieces(d, pose, t, s);
            const float len = glm::length(at(t, s, 1, d.parts[2].pivot) - at(t, s, -1, d.parts[3].pivot));
            worst = std::max(worst, std::abs(len - 0.8f));
            if (std::getenv("REDLINE_TRACE"))
                std::printf("    arm %.2f: %.3f m\n", double(v), double(len));
        }
        check(worst < 0.002f, "the rocker turns to hold its pin 0.8 m from the frame's pin, arm down to up (worst miss, m)", worst);
    }

    std::printf("A bucket two levers move together\n");
    {
        const CarModelData d = loader();
        auto bucketTurn = [&](float lift, float tilt) {
            OneOffPose pose;
            pose.work[0] = lift;
            pose.work[1] = tilt;
            std::vector<glm::mat3> t;
            std::vector<glm::vec3> s;
            posePieces(d, pose, t, s);
            const glm::vec3 fwd = t[4] * glm::vec3(0, 0, 1);
            return glm::degrees(std::atan2(fwd.y, fwd.z)); // (its pitch to the ground; + nose up... about -x)
        };
        const float down = bucketTurn(-1.0f, -1.0f), up = bucketTurn(1.0f, -1.0f);
        check(std::abs(down - up) < 0.5f, "held at the same angle to the ground with the arm down and up (degrees apart)", std::abs(down - up));
        check(std::abs(bucketTurn(-1.0f, 1.0f) - down) > 50.0f, "its own lever still tips it (degrees)", std::abs(bucketTurn(-1.0f, 1.0f) - down));
    }

    std::printf("A hose stays on its fittings and bends between them\n");
    {
        CarModelData d = loader();
        auto line = std::make_shared<PieceLine>();
        line->from = -1;
        line->to = 0;
        line->fromAt = {0.2f, 1.0f, -0.2f};
        line->toAt = {0.2f, 1.0f, 1.0f};
        line->fromOut = {0, 0, 1};
        line->toOut = {0, 0, -1};
        line->length = 1.5f;
        line->segments = 8;
        std::vector<glm::vec3> rest;
        hoseBend(line->fromAt, line->fromOut, line->toAt, line->toOut, line->length, {0, -1, 0}, line->segments, rest);
        const int first = int(d.parts.size());
        for (int k = 0; k < line->segments; ++k) {
            PiecePart seg = piece("hose_" + std::to_string(k), -1, PieceDriver::Strap, rest[size_t(k)],
                                  glm::normalize(rest[size_t(k) + 1] - rest[size_t(k)]));
            seg.slide = glm::length(rest[size_t(k) + 1] - rest[size_t(k)]);
            seg.line = line;
            seg.lineSeg = k;
            d.parts.push_back(seg);
        }
        float gap = 0.0f, offEnd = 0.0f, longest = 0.0f, shortest = 1e9f, sag = 0.0f;
        for (float v = -1.0f; v <= 1.0f; v += 0.25f) {
            OneOffPose pose;
            pose.work[0] = v;
            std::vector<glm::mat3> t;
            std::vector<glm::vec3> s;
            posePieces(d, pose, t, s);
            glm::vec3 was = at(t, s, -1, line->fromAt);
            offEnd = std::max(offEnd, glm::length(at(t, s, first, rest[0]) - was));
            float run = 0.0f;
            for (int k = 0; k < line->segments; ++k) {
                const PiecePart& q = d.parts[size_t(first + k)];
                const glm::vec3 a = at(t, s, first + k, q.pivot), b = at(t, s, first + k, q.pivot + q.axis * q.slide);
                gap = std::max(gap, glm::length(a - was));
                run += glm::length(b - a);
                was = b;
                sag = std::max(sag, 1.0f - b.y);
            }
            offEnd = std::max(offEnd, glm::length(was - at(t, s, 0, line->toAt)));
            longest = std::max(longest, run);
            shortest = std::min(shortest, run);
        }
        check(offEnd < 0.001f, "its two ends stay on their fittings, the arm down to up (worst, m)", offEnd);
        check(gap < 0.001f, "its segments stay joined end to end (worst gap, m)", gap);
        // (its segments are chords of its bend: a tight loop's run a little short of it)
        check(shortest > 1.2f && longest < 1.55f, "it keeps about its own length while there's slack, never pulled taut (shortest of 1.5 m)", shortest);
        check(sag > 0.05f, "and bows down under its weight (m)", sag);
    }

    std::printf("A rope runs straight, end to end\n");
    {
        CarModelData d = loader();
        auto line = std::make_shared<PieceLine>();
        line->from = 0;
        line->to = -1;
        line->fromAt = {0, 1, 2};
        line->toAt = {0, 0, 2};
        line->segments = 1;
        PiecePart rope = piece("rope", -1, PieceDriver::Strap, line->fromAt, {0, -1, 0});
        rope.slide = 1.0f;
        rope.line = line;
        d.parts.push_back(rope);
        OneOffPose pose;
        pose.work[0] = 1.0f;
        std::vector<glm::mat3> t;
        std::vector<glm::vec3> s;
        posePieces(d, pose, t, s);
        const int i = int(d.parts.size()) - 1;
        const glm::vec3 top = at(t, s, 0, line->fromAt), bottom = at(t, s, i, rope.pivot + rope.axis);
        check(glm::length(at(t, s, i, rope.pivot) - top) < 0.001f && glm::length(bottom - line->toAt) < 0.001f,
              "raised, it still runs from the arm's tip to its other end (m off)", glm::length(bottom - line->toAt));
    }

    std::printf("A hook hangs the way it swings\n");
    {
        CarModelData d;
        PiecePart hook = piece("hook", -1, PieceDriver::Dangle, {0, 3, 0});
        hook.hang = {0, 2, 0};
        hook.which = 0;
        d.parts.push_back(hook);
        std::vector<glm::mat3> t;
        std::vector<glm::vec3> s;
        OneOffPose still;
        posePieces(d, still, t, s);
        check(glm::length(at(t, s, 0, hook.hang) - hook.hang) < 0.001f, "with no swing it hangs plumb (m off)", glm::length(at(t, s, 0, hook.hang) - hook.hang));
        std::vector<glm::vec3> sway = {glm::normalize(glm::vec3(0.5f, -1.0f, 0.0f))};
        OneOffPose swung;
        swung.sway = &sway;
        posePieces(d, swung, t, s);
        const glm::vec3 dir = glm::normalize(at(t, s, 0, hook.hang) - hook.pivot);
        check(glm::dot(dir, sway[0]) > 0.9999f, "swung out, its weight hangs along the swing (cos)", glm::dot(dir, sway[0]));
        check(glm::length(at(t, s, 0, hook.pivot) - hook.pivot) < 0.001f, "still hanging from its rope's end (m off)", glm::length(at(t, s, 0, hook.pivot) - hook.pivot));
    }

    std::printf("A hook on its rope swings with the machine (swingHooks)\n");
    {
        CarModelData d;
        PiecePart hook = piece("hook", -1, PieceDriver::Dangle, {0, 6, 0});
        hook.hang = {0, 3, 0};
        hook.which = 0;
        d.parts.push_back(hook);
        d.dangles = 1;
        HookSwing swing;
        OneOffPose pose;
        const glm::quat still(1, 0, 0, 0);
        glm::vec3 pos(0.0f);
        const float dt = 1.0f / 60.0f;
        for (int i = 0; i < 60; ++i)
            swingHooks(d, pose, pos, still, dt, swing);
        check(glm::dot(swing.sway[0], glm::vec3(0, -1, 0)) > 0.9999f, "standing still it hangs plumb (cos)", glm::dot(swing.sway[0], glm::vec3(0, -1, 0)));
        // Drive off at 1.5 m/s^2 along +x for 2 s: it lags behind (hangs toward -x).
        float v = 0.0f, lag = 0.0f;
        for (int i = 0; i < 120; ++i) {
            v += 1.5f * dt;
            pos.x += v * dt;
            swingHooks(d, pose, pos, still, dt, swing);
            lag = std::min(lag, swing.sway[0].x);
        }
        check(lag < -0.05f, "pulled away, it swings back behind the machine (sway x)", lag);
        // Stop dead: it swings on past plumb, ahead of the machine.
        float ahead = -1.0f, rope = 0.0f;
        for (int i = 0; i < 90; ++i) {
            swingHooks(d, pose, pos, still, dt, swing);
            ahead = std::max(ahead, swing.sway[0].x);
            rope = std::max(rope, glm::length(swing.at[0] - (pos + hook.pivot)) - 3.0f); // (it may go slack, as a real rope does on a hard stop)
        }
        check(ahead > 0.05f, "stopped dead, it swings on ahead of the machine (sway x)", ahead);
        check(rope < 0.01f, "its rope never stretches past its length (m over)", rope);
        // Slewing round (the machine turning under it) throws it out too.
        CarModelData jib = d; // (its rope hangs from a jib 4 m out from the slewing axis)
        jib.parts[0].pivot = {0, 6, 4};
        jib.parts[0].hang = {0, 3, 4};
        HookSwing turning;
        for (int i = 0; i < 60; ++i)
            swingHooks(jib, pose, glm::vec3(0.0f), still, dt, turning);
        float out = 0.0f;
        for (int i = 0; i < 90; ++i) {
            const glm::quat r = glm::angleAxis(0.6f * float(i) * dt, glm::vec3(0, 1, 0));
            swingHooks(jib, pose, glm::vec3(0.0f), r, dt, turning);
            out = std::max(out, std::sqrt(turning.sway[0].x * turning.sway[0].x + turning.sway[0].z * turning.sway[0].z));
        }
        check(out > 0.02f, "a slew with the rope off its pivot's axis swings it out (sideways share)", out);
        // On the ground it rests there and doesn't fall through.
        HookSwing low;
        for (int i = 0; i < 120; ++i)
            swingHooks(d, pose, glm::vec3(0.0f), still, dt, low, 4.0f);
        check(low.at[0].y >= 4.15f - 1e-4f, "with the ground above its rope's length it rests on the ground (m)", low.at[0].y);
    }

    std::printf("Track shoes run round their loop\n");
    {
        auto loop = std::make_shared<TreadLoop>();
        loop->path = {{0.2f, 1.0f}, {0.2f, -1.0f}, {0.8f, -1.0f}, {0.8f, 1.0f}};
        loop->at = {0.0f};
        for (size_t k = 0; k < loop->path.size(); ++k)
            loop->at.push_back(loop->at.back() + glm::length(loop->path[(k + 1) % loop->path.size()] - loop->path[k]));
        loop->perDegree = 0.01f;
        const float whole = loop->at.back();
        CarModelData d;
        PiecePart shoe = piece("shoe", -1, PieceDriver::Tread, {1.0f, 0.2f, 0.5f});
        shoe.tread = loop;
        shoe.treadAt = 0.5f;
        d.parts.push_back(shoe);
        auto where = [&](float turn) {
            OneOffPose pose;
            pose.wheelTurn = turn;
            pose.wheelRun = turn;
            std::vector<glm::mat3> t;
            std::vector<glm::vec3> s;
            posePieces(d, pose, t, s);
            return at(t, s, 0, shoe.pivot);
        };
        const glm::vec3 a = where(0.0f), b = where(50.0f), c = where(whole / loop->perDegree);
        check(std::abs(glm::length(b - a) - 0.5f) < 0.01f, "50 degrees of drive at 1 cm a degree runs it 0.5 m along (m)", glm::length(b - a));
        check(glm::length(c - a) < 0.002f, "a whole loop's worth brings it back (m off)", glm::length(c - a));
        const glm::vec3 round = where(1.5f / loop->perDegree); // (past the first corner: on the far run)
        check(std::abs(round.y - 0.8f) < 0.01f || std::abs(round.z - (-1.0f)) < 0.01f, "round the corner it's on the loop still (height, m)", round.y);
    }

    std::printf("\n%s: %d failure(s)\n", g_failures ? "FAILED" : "PASSED", g_failures);
    return g_failures ? 1 : 0;
}
