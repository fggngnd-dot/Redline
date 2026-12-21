#include "props/Fences.h"

#include "Random.h"
#include "Surfaces.h"
#include "WorldMeshes.h"
#include "city/Zones.h"
#include "props/BackLots.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include <memory>

namespace sandbox::props {

using redline::Material;
using redline::MeshBuilder;

namespace {

constexpr float kPostSpacing = 2.4f; // fence sections, post to post

// Splits a run round whatever stands across its line (a cart by the back
// door, a pile of bags): the fence stops either side of it.
void addAround(std::vector<FenceRun>& out, const FenceRun& run, const std::vector<PlacedProp>& props)
{
    const glm::vec2 d = run.b - run.a;
    const float len = glm::length(d);
    if (len < 0.5f)
        return;
    const glm::vec2 dir = d / len, side{-dir.y, dir.x};
    std::vector<glm::vec2> cuts; // t ranges blocked
    for (const PlacedProp& p : props) {
        const glm::vec3 s = kitPropInfo(p.id).size;
        const float r = 0.5f * std::sqrt(s.x * s.x + s.z * s.z) + 0.15f;
        const glm::vec2 q = glm::vec2(p.position.x, p.position.z) - run.a;
        if (std::abs(glm::dot(q, side)) > r)
            continue;
        const float t = glm::dot(q, dir);
        if (t + r < 0.0f || t - r > len)
            continue;
        cuts.push_back({t - r, t + r});
    }
    // Neighbours share a lot line: where the house next door already has a
    // fence along this one, don't build a second through it.
    for (const FenceRun& o : out) {
        const glm::vec2 od = o.b - o.a;
        const float olen = glm::length(od);
        if (olen < 1e-3f || std::abs(dir.x * od.y - dir.y * od.x) > 0.01f * olen)
            continue; // not parallel
        if (std::abs(glm::dot(o.a - run.a, side)) > 0.05f)
            continue; // not on the same line
        const float t0 = glm::dot(o.a - run.a, dir), t1 = glm::dot(o.b - run.a, dir);
        if (std::max(t0, t1) <= 0.0f || std::min(t0, t1) >= len)
            continue;
        cuts.push_back({std::min(t0, t1), std::max(t0, t1)});
    }
    if (cuts.empty()) {
        out.push_back(run);
        return;
    }
    if (run.gate)
        return; // nowhere for the gate to swing: leave the gap open
    std::sort(cuts.begin(), cuts.end(), [](glm::vec2 a, glm::vec2 b) { return a.x < b.x; });
    float t = 0.0f;
    auto piece = [&](float t0, float t1) {
        if (t1 - t0 < 0.6f)
            return;
        FenceRun r = run;
        r.a = run.a + dir * t0;
        r.b = run.a + dir * t1;
        out.push_back(r);
    };
    for (glm::vec2 c : cuts) {
        piece(t, std::min(c.x, len));
        t = std::max(t, c.y);
    }
    piece(t, len);
}

// A run with a gate somewhere along it: the fence either side, the gate between.
void withGate(std::vector<FenceRun>& runs, FenceRun run, float at, float width)
{
    const glm::vec2 d = run.b - run.a;
    const float len = glm::length(d);
    if (len < width + 0.3f) {
        if (len >= 0.9f) {
            run.gate = true;
            runs.push_back(run);
        }
        return;
    }
    const glm::vec2 dir = d / len;
    const float g0 = std::clamp(at - width * 0.5f, 0.0f, len - width), g1 = g0 + width;
    FenceRun left = run, gate = run, right = run;
    left.b = run.a + dir * g0;
    gate.a = left.b;
    gate.b = run.a + dir * g1;
    gate.gate = true;
    right.a = gate.b;
    if (g0 > 0.3f)
        runs.push_back(left);
    runs.push_back(gate);
    if (len - g1 > 0.3f)
        runs.push_back(right);
}

glm::vec3 shade(glm::vec3 c, Random& rng, float amount) { return c * rng.range(1.0f - amount, 1.0f + amount); }

// Both faces of an upright sheet from a to b (y0..y1), for the see-through chain-link.
void sheet(MeshBuilder& mb, glm::vec3 a, glm::vec3 b, float y0, float y1, glm::vec3 colour)
{
    const glm::vec3 a0{a.x, y0, a.z}, b0{b.x, y0, b.z}, a1{a.x, y1, a.z}, b1{b.x, y1, b.z};
    mb.quad(a0, b0, b1, a1, colour, Material::Wire);
    mb.quad(b0, a0, a1, b1, colour, Material::Wire);
}

// A box along an axis-aligned line (a to b), `thick` across, y0..y1.
void bar(MeshBuilder& mb, glm::vec3 a, glm::vec3 b, float thick, float y0, float y1, glm::vec3 c, Material m = Material::Plain)
{
    const glm::vec3 lo = glm::min(a, b), hi = glm::max(a, b);
    const float h = thick * 0.5f;
    const bool alongX = hi.x - lo.x >= hi.z - lo.z;
    mb.box({lo.x - (alongX ? 0.0f : h), y0, lo.z - (alongX ? h : 0.0f)}, {hi.x + (alongX ? 0.0f : h), y1, hi.z + (alongX ? h : 0.0f)}, c, m);
}

void post(MeshBuilder& mb, glm::vec3 p, float half, float y1, glm::vec3 c)
{
    mb.box({p.x - half, p.y, p.z - half}, {p.x + half, y1, p.z + half}, c, Material::Plain);
}

void chainLink(MeshBuilder& mb, const FenceRun& r, float y, Random& rng)
{
    const glm::vec3 a{r.a.x, y, r.a.y}, b{r.b.x, y, r.b.y};
    const float len = glm::length(r.b - r.a);
    const glm::vec3 galv = shade({0.56f, 0.57f, 0.56f}, rng, 0.08f);
    const int n = std::max(1, int(std::ceil(len / kPostSpacing)));
    const glm::vec3 dir = (b - a) / std::max(len, 1e-3f);
    if (r.gate) {
        // A frame of tube round its own panel, hung off the first post, latched to the second.
        post(mb, a, 0.03f, y + r.height + 0.05f, galv);
        post(mb, b, 0.03f, y + r.height + 0.05f, galv);
        const glm::vec3 g0 = a + dir * 0.06f, g1 = b - dir * 0.06f;
        bar(mb, g0, g1, 0.03f, y + 0.06f, y + 0.09f, galv);
        bar(mb, g0, g1, 0.03f, y + r.height - 0.05f, y + r.height - 0.02f, galv);
        bar(mb, g0, g0 + dir * 0.03f, 0.03f, y + 0.06f, y + r.height - 0.02f, galv);
        bar(mb, g1 - dir * 0.03f, g1, 0.03f, y + 0.06f, y + r.height - 0.02f, galv);
        mb.texture = surfaces().chainLink;
        sheet(mb, g0, g1, y + 0.08f, y + r.height - 0.03f, glm::vec3(1.0f));
        mb.texture = -1;
        return;
    }
    for (int i = 0; i <= n; ++i)
        post(mb, a + dir * (len * float(i) / float(n)), i == 0 || i == n ? 0.03f : 0.022f, y + r.height + 0.05f, galv);
    bar(mb, a, b, 0.034f, y + r.height - 0.02f, y + r.height + 0.015f, galv); // the top rail
    mb.texture = surfaces().chainLink;
    sheet(mb, a, b, y + 0.03f, y + r.height, glm::vec3(1.0f));
    mb.texture = -1;
}

void wood(MeshBuilder& mb, const FenceRun& r, float y, Random& rng)
{
    const glm::vec3 a{r.a.x, y, r.a.y}, b{r.b.x, y, r.b.y};
    const float len = glm::length(r.b - r.a);
    const glm::vec3 dir = (b - a) / std::max(len, 1e-3f);
    const glm::vec3 across{-dir.z, 0.0f, dir.x};
    // Cedar, greyed with age on some, a fresh stain on others.
    const glm::vec3 cedar = rng.chance(0.35f) ? glm::vec3(0.47f, 0.44f, 0.4f) : (rng.chance(0.5f) ? glm::vec3(0.45f, 0.34f, 0.25f) : glm::vec3(0.36f, 0.3f, 0.25f));
    const int n = std::max(1, int(std::ceil(len / kPostSpacing)));
    for (int i = 0; i <= n; ++i)
        post(mb, a + dir * (len * float(i) / float(n)) + across * 0.05f, 0.045f, y + r.height + 0.08f, cedar * 0.8f);
    // Two rails behind the boards (on the yard side), then the boards, board by board.
    for (float h : {0.3f, r.height - 0.3f})
        bar(mb, a + across * 0.05f, b + across * 0.05f, 0.04f, y + h - 0.045f, y + h + 0.045f, cedar * 0.85f);
    const int boards = std::max(1, int(std::round(len / 0.14f)));
    const float bw = len / float(boards);
    for (int i = 0; i < boards; ++i) {
        const glm::vec3 p0 = a + dir * (bw * float(i)), p1 = a + dir * (bw * float(i + 1) - 0.006f);
        const float top = y + r.height + (r.gate ? 0.0f : 0.0f);
        const glm::vec3 c = shade(cedar, rng, 0.1f);
        // Front and back faces of the board, and its top.
        mb.quad({p0.x, y + 0.05f, p0.z}, {p1.x, y + 0.05f, p1.z}, {p1.x, top, p1.z}, {p0.x, top, p0.z}, c, Material::Plain);
        const glm::vec3 q0 = p0 + across * 0.02f, q1 = p1 + across * 0.02f;
        mb.quad({q1.x, y + 0.05f, q1.z}, {q0.x, y + 0.05f, q0.z}, {q0.x, top, q0.z}, {q1.x, top, q1.z}, c * 0.9f, Material::Plain);
        mb.quad({p0.x, top, p0.z}, {p1.x, top, p1.z}, {q1.x, top, q1.z}, {q0.x, top, q0.z}, c, Material::Plain);
    }
    if (r.gate) {
        // The gate's Z brace and its black strap hinges, on the yard side.
        const glm::vec3 z0 = a + across * 0.035f, z1 = b + across * 0.035f;
        bar(mb, z0, z1, 0.03f, y + 0.25f, y + 0.33f, cedar * 0.8f);
        bar(mb, z0, z1, 0.03f, y + r.height - 0.33f, y + r.height - 0.25f, cedar * 0.8f);
        for (float h : {0.29f, r.height - 0.29f})
            bar(mb, a - across * 0.004f, a + dir * 0.25f - across * 0.004f, 0.006f, y + h - 0.02f, y + h + 0.02f, glm::vec3(0.03f));
    }
}

void iron(MeshBuilder& mb, const FenceRun& r, float y, Random& rng)
{
    const glm::vec3 a{r.a.x, y, r.a.y}, b{r.b.x, y, r.b.y};
    const float len = glm::length(r.b - r.a);
    const glm::vec3 dir = (b - a) / std::max(len, 1e-3f);
    const glm::vec3 black = shade({0.035f, 0.035f, 0.038f}, rng, 0.15f);
    const int n = std::max(1, int(std::ceil(len / kPostSpacing)));
    for (int i = 0; i <= n; ++i) {
        const glm::vec3 p = a + dir * (len * float(i) / float(n));
        post(mb, p, 0.03f, y + r.height + 0.06f, black);
        mb.box({p.x - 0.045f, y + r.height + 0.06f, p.z - 0.045f}, {p.x + 0.045f, y + r.height + 0.1f, p.z + 0.045f}, black, Material::Plain);
    }
    for (float h : {0.12f, r.height - 0.12f})
        bar(mb, a, b, 0.025f, y + h - 0.0125f, y + h + 0.0125f, black);
    // Pickets every 12 cm, each with a spear point.
    const int pickets = std::max(1, int(std::round(len / 0.12f)));
    for (int i = 1; i < pickets; ++i) {
        const glm::vec3 p = a + dir * (len * float(i) / float(pickets));
        const float h = 0.008f;
        mb.box({p.x - h, y + 0.08f, p.z - h}, {p.x + h, y + r.height, p.z + h}, black, Material::Plain);
        const glm::vec3 tip{p.x, y + r.height + 0.07f, p.z};
        const glm::vec3 c0{p.x - 0.018f, y + r.height, p.z - 0.018f}, c1{p.x + 0.018f, y + r.height, p.z - 0.018f},
            c2{p.x + 0.018f, y + r.height, p.z + 0.018f}, c3{p.x - 0.018f, y + r.height, p.z + 0.018f};
        mb.triangle(c0, c1, tip, black, Material::Plain);
        mb.triangle(c1, c2, tip, black, Material::Plain);
        mb.triangle(c2, c3, tip, black, Material::Plain);
        mb.triangle(c3, c0, tip, black, Material::Plain);
    }
}

} // namespace

void yardFenceRuns(const World& world, int bx, int bz, std::vector<FenceRun>& out)
{
    const BlockPlan& block = world.planBlock(bx, bz);
    if (block.kind != BlockKind::Urban || block.coastTown != CoastTown::None || block.lots.empty())
        return;
    bool anyHouse = false;
    for (const Lot& lot : block.lots)
        anyHouse = anyHouse || lot.house;
    if (!anyHouse)
        return;
    std::vector<PlacedProp> props;
    backLotPropsForBlock(world, bx, bz, props);
    const float sw = world.settings().sidewalkWidth;
    for (const Lot& lot : block.lots) {
        if (!lot.house || lot.place != PlaceId::None || lot.utility || lotRemoved(lot.seed))
            continue;
        Random rng(hashOf(lot.seed, 97));
        if (rng.chance(0.1f))
            continue; // an open yard
        const int wealth = zoneAt(world, {(lot.x0 + lot.x1) * 0.5f, (lot.z0 + lot.z1) * 0.5f}).wealth;
        const HouseShape h = houseShape(lot);
        // Which sides face a street (the lot's edge near the block's), and the front: the first of them.
        const float edge[4] = {lot.z0 - block.z0, block.z1 - lot.z1, lot.x0 - block.x0, block.x1 - lot.x1};
        bool street[4];
        int front = -1;
        for (int s = 0; s < 4; ++s) {
            street[s] = edge[s] < sw + 3.2f;
            if (street[s] && front < 0)
                front = s;
        }
        // What the yard's fenced with: chain-link on the plainer streets, cedar further up.
        const FenceKind yard = wealth >= 6 ? FenceKind::Wood : wealth >= 4 && rng.chance(0.55f) ? FenceKind::Wood : FenceKind::ChainLink;
        const float yardH = yard == FenceKind::Wood ? 1.8f : 1.2f;
        std::vector<FenceRun> runs;
        auto run = [&](glm::vec2 a, glm::vec2 b, FenceKind k, float height) {
            FenceRun r;
            r.a = a, r.b = b, r.kind = k, r.height = height;
            return r;
        };
        // The lot's four edges, and where the house's front wall is.
        const glm::vec2 c00{lot.x0, lot.z0}, c10{lot.x1, lot.z0}, c01{lot.x0, lot.z1}, c11{lot.x1, lot.z1};
        const glm::vec2 edges[4][2] = {{c00, c10}, {c01, c11}, {c00, c01}, {c10, c11}};
        for (int s = 0; s < 4; ++s) {
            glm::vec2 a = edges[s][0], b = edges[s][1];
            if (s == front) {
                // Along the front: a low iron fence on the well-off streets, now and then chain-link, mostly open lawn.
                const bool ironFront = wealth >= 5 && rng.chance(0.6f);
                const bool chainFront = !ironFront && wealth <= 3 && rng.chance(0.3f);
                if (ironFront || chainFront)
                    withGate(runs, run(a, b, ironFront ? FenceKind::Iron : FenceKind::ChainLink, ironFront ? 1.1f : 1.0f),
                             glm::length(b - a) * 0.5f, 1.1f);
                continue;
            }
            const bool sideOfFront = front >= 0 && (s >> 1) != (front >> 1);
            if (sideOfFront) {
                // A side: from the house's front line back (the front yard stays open).
                const float line = front == 0 ? h.z0 : front == 1 ? h.z1 : front == 2 ? h.x0 : h.x1;
                if (front < 2) {
                    a.y = front == 0 ? line : lot.z0;
                    b.y = front == 0 ? lot.z1 : line;
                } else {
                    a.x = front == 2 ? line : lot.x0;
                    b.x = front == 2 ? lot.x1 : line;
                }
            }
            // A side on a street (a corner lot) gets the tall fence; so does a back on the street.
            const FenceKind k = street[s] ? (wealth >= 4 ? FenceKind::Wood : FenceKind::ChainLink) : yard;
            runs.push_back(run(a, b, k, k == FenceKind::Wood ? 1.8f : yardH));
        }
        if (front >= 0) {
            // From the house's front corners out to the side fences, a gate in one of them.
            glm::vec2 l0, l1, r0, r1;
            switch (front) {
            case 0: l0 = {lot.x0, h.z0}, l1 = {h.x0, h.z0}, r0 = {h.x1, h.z0}, r1 = {lot.x1, h.z0}; break;
            case 1: l0 = {lot.x0, h.z1}, l1 = {h.x0, h.z1}, r0 = {h.x1, h.z1}, r1 = {lot.x1, h.z1}; break;
            case 2: l0 = {h.x0, lot.z0}, l1 = {h.x0, h.z0}, r0 = {h.x0, h.z1}, r1 = {h.x0, lot.z1}; break;
            default: l0 = {h.x1, lot.z0}, l1 = {h.x1, h.z0}, r0 = {h.x1, h.z1}, r1 = {h.x1, lot.z1}; break;
            }
            const bool gateLeft = rng.chance(0.5f);
            const FenceRun left = run(l0, l1, yard, yardH), right = run(r0, r1, yard, yardH);
            if (gateLeft) {
                withGate(runs, left, glm::length(l1 - l0) * 0.5f, 1.0f);
                runs.push_back(right);
            } else {
                runs.push_back(left);
                withGate(runs, right, glm::length(r1 - r0) * 0.5f, 1.0f);
            }
        }
        for (const FenceRun& r : runs)
            addAround(out, r, props);
    }
}

void yardFences(MeshBuilder& mb, const World& world, int bx, int bz, bool forCollision)
{
    std::vector<FenceRun> runs;
    yardFenceRuns(world, bx, bz, runs);
    if (runs.empty())
        return;
    const float y = world.settings().kerbHeight;
    const int texture = mb.texture;
    mb.texture = -1;
    Random rng(hashOf(world.planBlock(bx, bz).seed, 98));
    for (const FenceRun& r : runs) {
        if (forCollision) {
            bar(mb, {r.a.x, y, r.a.y}, {r.b.x, y, r.b.y}, 0.06f, y, y + r.height, glm::vec3(1.0f));
            continue;
        }
        switch (r.kind) {
        case FenceKind::ChainLink: chainLink(mb, r, y, rng); break;
        case FenceKind::Wood: wood(mb, r, y, rng); break;
        case FenceKind::Iron: iron(mb, r, y, rng); break;
        }
    }
    mb.texture = texture;
}

redline::TextureLayerDesc chainLinkSheet()
{
    // 0.4 m square: 8 x 8 diamonds of 50 mm (wire to wire), 3.8 mm galvanised
    // wire drawn a touch heavy so it holds up at a distance, with the knuckles
    // where the wires twist round each other a little brighter.
    constexpr int N = 1024;
    constexpr float cell = float(N) / 8.0f;
    auto colour = std::make_shared<std::vector<uint8_t>>(size_t(N) * N * 4);
    auto arm = std::make_shared<std::vector<uint8_t>>(size_t(N) * N * 4);
    const float half = 5.5f; // wire half-width, pixels
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            const float u = (float(x) + 0.5f) / cell, v = (float(y) + 0.5f) / cell;
            // Distance (in pixels) to the nearest wire of each slant.
            const float s1 = u + v, s2 = u - v;
            const float d1 = std::abs(s1 - std::round(s1)) * cell * 0.7071f;
            const float d2 = std::abs(s2 - std::round(s2)) * cell * 0.7071f;
            const float d = std::min(d1, d2);
            const float cover = std::clamp(half + 0.5f - d, 0.0f, 1.0f);
            const float knuckle = std::max(0.0f, 1.0f - std::max(d1, d2) / (half * 2.5f));
            const float wire = 1.0f - std::min(d, half) / half; // round wire: brighter along the middle
            const float g = 0.42f + 0.22f * wire + 0.15f * knuckle;
            uint8_t* c = colour->data() + (size_t(y) * N + size_t(x)) * 4;
            const uint8_t grey = uint8_t(std::clamp(g, 0.0f, 1.0f) * 255.0f);
            c[0] = grey, c[1] = uint8_t(grey * 1.01f > 255 ? 255 : grey * 1.01f), c[2] = grey, c[3] = 255;
            uint8_t* m = arm->data() + (size_t(y) * N + size_t(x)) * 4;
            m[0] = uint8_t(cover * 255.0f); // the outline: below half, a hole
            m[1] = uint8_t(255.0f * (0.42f - 0.12f * knuckle)); // roughness
            m[2] = 220;                                         // metal
            m[3] = 255;
        }
    redline::TextureLayerDesc d;
    d.name = "chain_link_sheet";
    d.albedoPixels = colour;
    d.armPixels = arm;
    d.pixelsWidth = d.pixelsHeight = N;
    d.tileMetres = 0.4f;
    d.flatColor = glm::vec3(0.55f);
    return d;
}

} // namespace sandbox::props
