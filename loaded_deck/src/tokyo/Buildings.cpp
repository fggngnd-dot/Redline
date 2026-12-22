// Tokyo's blocks in 1964, built lot by lot: tiled and mortar-faced concrete up
// to 31 m, two-storey timber shops with tiled pent roofs, tin warehouses.
#include "Wall.h"

#include <algorithm>

namespace deck::tokyo {
using namespace finish;
using redline::Material;

namespace {
const glm::vec3 kDyes[] = {{0.55f, 0.10f, 0.09f}, {0.10f, 0.30f, 0.22f}, {0.12f, 0.20f, 0.42f}, {0.72f, 0.60f, 0.30f}, {0.40f, 0.36f, 0.30f}};

// How a concrete building is dressed.
struct Style {
    Skin wall, trim;
    int windows = 0; // 0 punched, 1 ribbon, 2 fins, 3 tall bays between pilasters
    float bay = 2.8f, storey = 3.4f, ground = 4.0f;
    Room room = Room::Office;
};
Style styleOf(const Lot& l, Rng& rng)
{
    const Finishes& f = finishes();
    Style s;
    const uint32_t k = rng.below(10);
    s.wall = k < 2   ? tex(f.tile[0])
             : k < 4 ? tex(f.tile[1])
             : k < 5 ? tex(f.tile[2])
             : k < 7 ? tex(f.mortar, glm::vec3(rng.range(0.75f, 1.0f)))
             : k < 8 ? tex(f.stucco, {0.86f, 0.84f, 0.78f})
             : k < 9 ? tex(f.concrete, glm::vec3(0.95f))
                     : tex(f.stone, {0.9f, 0.88f, 0.84f});
    s.trim = tex(rng.below(3) ? f.concrete : f.stucco, glm::vec3(rng.range(0.7f, 0.95f)));
    s.windows = int(rng.below(l.height > 15.0f ? 4 : 2));
    s.bay = s.windows == 2 ? 1.5f : rng.range(2.4f, 3.4f);
    s.storey = rng.range(3.1f, 3.6f);
    s.room = l.district != District::Offices && rng.below(3) == 0 ? Room::Flat : Room::Office;
    return s;
}

// The shopfront at street level, up to `top`.
void shopfront(Builder& g, const Lot& l, const Frame& f, float top, Rng& rng, bool timber)
{
    const Finishes& fin = finishes();
    const float L = f.length, head = top - 0.85f, deep = timber ? 0.18f : 0.35f, edge = std::min(0.22f, L * 0.08f);
    const bool shut = rng.below(4) == 0;
    const Skin frame = timber ? paint({0.16f, 0.10f, 0.06f}) : rng.below(2) ? aluminium() : paint({0.10f, 0.11f, 0.12f});
    const Skin jamb = timber ? tex(fin.boards) : tex(fin.tile[rng.below(3)]);
    g.rect(f, 0, edge, 0, head, 0, jamb);
    g.rect(f, L - edge, L, 0, head, 0, jamb);
    const float u0 = edge, u1 = L - edge, y0 = kPave;
    g.reveal(f, u0, u1, y0, head, deep, frame);
    if (shut) {
        g.rect(f, u0, u1, y0, head, -deep, tex(fin.tin, {0.72f, 0.74f, 0.72f}));
        g.bar3(f, u0, u1, y0, y0 + 0.08f, -deep, -deep + 0.03f, frame);
    } else {
        const int n = std::max(1, int(std::round((u1 - u0) / (timber ? 0.92f : 1.7f))));
        const int door = int(rng.below(uint32_t(n)));
        const float pane = (u1 - u0) / float(n), room = rng.unit();
        for (int k = 0; k < n; ++k) {
            const float a = u0 + pane * float(k), b = a + pane, low = k == door ? y0 + 0.06f : y0 + 0.44f;
            if (k != door)
                g.bar3(f, a, b, y0, low, -deep, -deep + 0.07f, timber ? tex(fin.boards) : tex(fin.granite, glm::vec3(0.6f)));
            g.glass(f, a, b, low, head, -deep, Room::Shop, std::fmod(room + 0.13f * float(k), 1.0f));
            g.sash(f, a, b, low, head, -deep + 0.02f, timber ? 2 : 1, frame);
            if (timber) // lattice
                for (int q = 1; q < 6; ++q)
                    g.rect(f, a + pane * float(q) / 6 - 0.008f, a + pane * float(q) / 6 + 0.008f, low, head, -deep + 0.025f, frame);
            if (k == door)
                g.bar3(f, a + pane * 0.8f, a + pane * 0.8f + 0.03f, y0 + 0.9f, y0 + 1.25f, -deep, -deep + 0.06f, brass());
        }
        if (timber || rng.below(3) == 0) { // noren: split curtains over the door
            const float w = std::min(std::max(pane, 1.4f), u1 - u0), a = std::min(u0 + pane * float(door), u1 - w);
            const Skin dye = paint(kDyes[rng.below(5)] * 0.8f);
            for (int k = 0; k < 4; ++k)
                g.rect(f, a + w * float(k) / 4 + 0.012f, a + w * float(k + 1) / 4 - 0.012f, head - 0.62f, head - 0.04f, 0.03f + 0.012f * float(k % 2), dye);
            g.bar3(f, a - 0.05f, a + w + 0.05f, head - 0.05f, head - 0.02f, 0.02f, 0.05f, paint({0.4f, 0.3f, 0.18f}));
        }
    }
    // The name board and, on some, a striped awning.
    const glm::vec3 boards[] = {{0.82f, 0.78f, 0.68f}, {0.12f, 0.12f, 0.14f}, {0.50f, 0.08f, 0.07f}, {0.10f, 0.24f, 0.36f}, {0.70f, 0.52f, 0.20f}};
    g.bar3(f, 0.02f, L - 0.02f, head, top - 0.05f, 0.0f, 0.12f, paint(boards[rng.below(5)]));
    g.rect(f, 0, L, top - 0.05f, top, 0, paint(glm::vec3(0.2f)));
    if (timber || shut || rng.below(2) || l.district == District::Docks)
        return;
    const glm::vec3 dye = kDyes[rng.below(5)];
    const int stripes = std::max(2, int(L / 0.35f));
    for (int k = 0; k < stripes; ++k) {
        const float a = L * float(k) / float(stripes), b = L * float(k + 1) / float(stripes);
        const Skin s = paint(k % 2 ? glm::vec3(0.80f, 0.77f, 0.68f) : dye);
        const glm::vec3 p0 = f.at(a, head, 0.05f), p1 = f.at(b, head, 0.05f), p2 = f.at(b, head - 0.45f, 1.05f), p3 = f.at(a, head - 0.45f, 1.05f);
        g.face(p3, p2, p1, p0, s);
        g.face(p0, p1, p2, p3, s);
        g.rect(f, a, b, head - 0.65f, head - 0.45f, 1.05f, s);
    }
}

// An office block's stone base.
void officeBase(Builder& g, const Frame& f, float top, Rng& rng)
{
    const Finishes& fin = finishes();
    const Skin stone = tex(fin.stone);
    const float L = f.length, head = top - 0.5f;
    g.rect(f, 0, L, 0, 0.7f, 0.02f, tex(fin.granite, glm::vec3(0.55f)));
    const int n = std::max(1, int(L / 3.4f));
    const float b = L / float(n), pier = std::min(0.5f, b * 0.25f);
    for (int k = 0; k < n; ++k) {
        const float a = b * float(k) + pier, e = b * float(k + 1) - pier;
        g.rect(f, b * float(k), a, 0.7f, top, 0, stone);
        g.rect(f, e, b * float(k + 1), 0.7f, top, 0, stone);
        g.rect(f, a, e, head, top, 0, stone);
        g.reveal(f, a, e, 0.7f, head, 0.35f, stone);
        g.glass(f, a, e, 0.7f, head, -0.35f, Room::Office, rng.unit());
        g.sash(f, a, e, 0.7f, head, -0.33f, 3, brass());
    }
}

void rooftop(Builder& g, const Lot& l, float y, Rng& rng)
{
    const Finishes& f = finishes();
    const float base = y - 0.9f;
    g.roof(l.points, base, tex(f.concrete, glm::vec3(0.55f)));
    glm::vec2 lo(1e9f), hi(-1e9f);
    for (size_t i = 0; i < l.points.size(); ++i) {
        lo = glm::min(lo, l.points[i]);
        hi = glm::max(hi, l.points[i]);
        const Frame w = wallOf(l, i); // the parapet's inside and its top
        g.quad4(w.at(w.length, base, -0.18f), w.at(0, base, -0.18f), w.at(0, y, -0.18f), w.at(w.length, y, -0.18f), -w.n, tex(f.concrete), w.length, 0.9f);
        g.quad4(w.at(0, y, 0), w.at(w.length, y, 0), w.at(w.length, y, -0.18f), w.at(0, y, -0.18f), {0, 1, 0}, tex(f.concrete, glm::vec3(0.8f)), w.length, 0.18f);
    }
    const glm::vec2 size = hi - lo;
    const glm::vec3 m{l.middle.x, base, l.middle.y};
    if (std::min(size.x, size.y) > 6.0f) {
        const glm::vec3 c = m + glm::vec3(size.x * rng.range(-0.18f, 0.18f), 0, size.y * rng.range(-0.18f, 0.18f));
        g.block(c + glm::vec3(-1.5f, 0, -1.3f), c + glm::vec3(1.5f, 2.6f, 1.3f), 0.03f, tex(f.mortar, glm::vec3(0.85f))); // the stair head
        const glm::vec3 t = c + glm::vec3(rng.below(2) ? 3.0f : -3.0f, 0, rng.range(-1.0f, 1.0f)); // the water tank on its legs
        if (std::abs(t.x - m.x) < size.x * 0.4f) {
            for (float x : {-0.7f, 0.7f})
                for (float z : {-0.7f, 0.7f})
                    g.block(t + glm::vec3(x - 0.05f, 0, z - 0.05f), t + glm::vec3(x + 0.05f, 1.4f, z + 0.05f), 0.01f, gunmetal());
            g.turned(t + glm::vec3(0, 1.4f, 0), {{0, 0}, {0.95f, 0}, {0.95f, 1.7f}, {0.5f, 1.95f}, {0, 2.0f}}, tex(f.tin, {0.8f, 0.85f, 0.85f}), 18);
        }
    }
    for (uint32_t k = rng.below(3); k > 0; --k) { // television aerials
        const glm::vec3 a = m + glm::vec3(rng.range(-0.2f, 0.2f) * size.x, 0, rng.range(-0.2f, 0.2f) * size.y);
        const float h = rng.range(3.0f, 4.5f);
        g.bar({a, a + glm::vec3(0, h, 0)}, 0.018f, gunmetal(), 5);
        g.bar({a + glm::vec3(-0.6f, h - 0.1f, 0), a + glm::vec3(0.6f, h - 0.1f, 0)}, 0.010f, aluminium(), 4);
        for (int q = -3; q <= 3; ++q)
            g.bar({a + glm::vec3(0.18f * float(q), h - 0.1f, -0.30f), a + glm::vec3(0.18f * float(q), h - 0.1f, 0.30f)}, 0.006f, aluminium(), 4);
    }
}

// A wall with nothing on the other side but the neighbour.
void partyWall(Builder& g, const Frame& f, float H, float ground, float storey, int floors, const Skin& wall, const Skin& frame, Rng& rng)
{
    const float L = f.length;
    g.rect(f, 0, L, 0, H, 0, wall);
    if (L > 4.0f)
        for (int k = 0; k < floors; ++k)
            if (rng.below(3) == 0) {
                const float u = rng.range(0.8f, L - 1.8f), v = ground + storey * float(k) + 1.2f;
                g.glass(f, u, u + 0.8f, v, v + 0.9f, 0.012f, Room::Flat, rng.unit());
                g.sash(f, u, u + 0.8f, v, v + 0.9f, 0.022f, 2, frame);
            }
    if (L > 2.5f)
        g.bar({f.at(0.35f, 0.1f, 0.07f), f.at(0.35f, H - 0.9f, 0.07f)}, 0.05f, tex(finishes().tin, glm::vec3(0.6f)), 6);
}

void concrete(Builder& g, const Lot& l)
{
    Rng rng(l.seed);
    const Style s = styleOf(l, rng);
    const Finishes& fin = finishes();
    const float H = l.height, body = H - 0.9f;
    const int floors = std::max(1, int(std::round((body - s.ground) / s.storey)));
    const float storey = (body - s.ground) / float(floors), dayroom = rng.unit();
    const Skin frame = rng.below(2) ? aluminium() : paint({0.20f, 0.22f, 0.22f});
    for (size_t i = 0; i < l.points.size(); ++i) {
        const Frame f = wallOf(l, i);
        const float L = f.length;
        if (L < 0.05f)
            continue;
        Rng wr(l.seed ^ uint32_t(i * 7919 + 17));
        const bool street = l.street[i] > 0.0f;
        if (!street || L < 2.2f) {
            partyWall(g, f, H, s.ground, storey, floors, street ? s.wall : tex(fin.concrete, glm::vec3(0.72f)), frame, wr);
            continue;
        }
        if (l.district == District::Offices && wr.below(3))
            officeBase(g, f, s.ground, wr);
        else
            shopfront(g, l, f, s.ground, wr, false);
        g.bar3(f, 0, L, s.ground, s.ground + 0.18f, 0, 0.10f, s.trim);
        const int bays = std::max(1, int(std::round(L / s.bay)));
        const float bay = L / float(bays);
        const bool ribbon = s.windows == 1;
        const float edge = ribbon ? 0.45f : 0.0f, deep = 0.14f;
        for (int k = 0; k < floors; ++k) {
            const float v0 = s.ground + storey * float(k), v1 = v0 + storey;
            const float sill = v0 + (s.windows == 3 ? 0.5f : 0.95f), head = v1 - (ribbon ? 0.45f : 0.55f);
            g.rect(f, 0, L, v0, sill, 0, s.wall);
            g.rect(f, 0, L, head, v1, 0, s.wall);
            if (ribbon) {
                g.rect(f, 0, edge, sill, head, 0, s.wall);
                g.rect(f, L - edge, L, sill, head, 0, s.wall);
                g.reveal(f, edge, L - edge, sill, head, deep, s.trim);
                g.bar3(f, edge - 0.05f, L - edge + 0.05f, sill - 0.09f, sill, 0, 0.09f, s.trim);
            }
            for (int b = 0; b < bays; ++b) {
                const float a = bay * float(b), pier = s.windows == 2 ? 0.16f : bay * 0.17f;
                float u0 = a + pier, u1 = a + bay - pier;
                if (ribbon) {
                    u0 = std::max(a, edge);
                    u1 = std::min(a + bay, L - edge);
                } else {
                    g.rect(f, a, u0, sill, head, 0, s.wall);
                    g.rect(f, u1, a + bay, sill, head, 0, s.wall);
                    g.reveal(f, u0, u1, sill, head, deep, s.trim);
                    if (s.windows == 0)
                        g.bar3(f, u0 - 0.06f, u1 + 0.06f, sill - 0.10f, sill, 0, 0.10f, s.trim);
                }
                // Two bays share an office, so lights come on in pairs.
                const float seed = s.room == Room::Office ? std::fmod(dayroom + 0.317f * float(k) + 0.071f * float(b / 2), 1.0f) : wr.unit();
                g.glass(f, u0, u1, sill, head, -deep, s.room, seed);
                g.sash(f, u0, u1, sill, head, -deep + 0.02f, s.windows == 2 ? 1 : 2, frame);
                if (wr.below(14) == 0 && u1 - u0 > 0.8f) // a window air conditioner: new money
                    g.bar3(f, u0 + 0.08f, u0 + 0.72f, sill, sill + 0.42f, -deep, 0.32f, tex(fin.tin, {0.85f, 0.84f, 0.78f}));
            }
            if (s.windows == 0 && k % 2 == 1)
                g.bar3(f, 0, L, v1 - 0.12f, v1, 0, 0.05f, s.trim);
        }
        if (s.windows >= 2) { // fins or pilasters the whole height
            const float half = s.windows == 2 ? 0.07f : 0.2f, out = s.windows == 2 ? 0.38f : 0.16f;
            for (int b = 0; b <= bays; ++b) {
                const float u = std::clamp(bay * float(b), half, L - half);
                g.bar3(f, u - half, u + half, s.ground + 0.18f, body, 0, out, s.trim);
            }
        }
        g.rect(f, 0, L, body, H, 0, s.wall);
        g.bar3(f, 0, L, H - 0.12f, H + 0.03f, 0, 0.12f, s.trim);
    }
    rooftop(g, l, H, rng);
}

// Two storeys of timber: a shop or a workshop below, someone's home above.
void timber(Builder& g, const Lot& l, bool detail)
{
    Rng rng(l.seed);
    const Finishes& fin = finishes();
    const uint32_t face = rng.below(5);
    const Skin wall = face < 2 ? tex(fin.boards) : face < 4 ? tex(fin.mortar, glm::vec3(rng.range(0.7f, 0.95f))) : tex(fin.tin, {0.55f, 0.72f, 0.62f});
    const Skin frame = paint({0.19f, 0.12f, 0.07f}), tiles = tex(fin.kawara);
    const float eaves = l.height > 6.8f ? 5.6f : 5.2f, upper = 3.05f;
    // The longest wall gives the ridge its direction.
    Frame ridge = wallOf(l, 0);
    for (size_t i = 1; i < l.points.size(); ++i)
        if (const Frame w = wallOf(l, i); w.length > ridge.length)
            ridge = w;
    float s0 = 1e9f, s1 = -1e9f, c0 = 1e9f, c1 = -1e9f;
    for (const glm::vec2& p : l.points) {
        const glm::vec3 q = glm::vec3(p.x, 0, p.y) - ridge.o;
        s0 = std::min(s0, glm::dot(q, ridge.t));
        s1 = std::max(s1, glm::dot(q, ridge.t));
        c0 = std::min(c0, glm::dot(q, ridge.n));
        c1 = std::max(c1, glm::dot(q, ridge.n));
    }
    const float mid = (c0 + c1) * 0.5f, half = std::max((c1 - c0) * 0.5f, 0.1f), rise = std::min(half * 0.5f, 2.6f);
    auto across = [&](const glm::vec3& p) { return glm::dot(glm::vec3(p.x, 0, p.z) - ridge.o, ridge.n) - mid; };
    auto roofAt = [&](const glm::vec3& p) { return eaves + rise * (1.0f - std::min(1.0f, std::abs(across(p)) / half)); };
    for (size_t i = 0; i < l.points.size(); ++i) {
        const Frame f = wallOf(l, i);
        const float L = f.length;
        if (L < 0.05f)
            continue;
        Rng wr(l.seed ^ uint32_t(i * 7919 + 17));
        const bool street = l.street[i] > 0.0f && L > 1.8f;
        if (street && detail && (l.district != District::Shiba || wr.below(3) == 0))
            shopfront(g, l, f, upper, wr, true);
        else {
            g.rect(f, 0, L, 0, upper, 0, wall);
            if (street && detail) { // a sliding front door
                const float d = std::min(1.7f, L * 0.5f), u = L * 0.12f;
                g.glass(f, u, u + d, kPave + 0.1f, 2.1f, 0.02f, Room::Flat, wr.unit());
                g.sash(f, u, u + d, kPave + 0.1f, 2.1f, 0.03f, 2, frame);
                for (int q = 1; q < 9; ++q)
                    g.rect(f, u + d * float(q) / 9 - 0.007f, u + d * float(q) / 9 + 0.007f, kPave + 0.1f, 2.1f, 0.034f, frame);
            }
        }
        g.rect(f, 0, L, upper, eaves, 0, wall);
        if (detail && L > 2.0f && (street || wr.below(3) == 0)) {
            const int n = std::max(1, int(L / 2.8f));
            const float v0 = upper + 0.75f, v1 = eaves - 0.35f;
            for (int k = 0; k < n; ++k) {
                const float a = L / float(n) * float(k) + 0.35f, b = L / float(n) * float(k + 1) - 0.35f;
                g.glass(f, a, b, v0, v1, 0.02f, Room::Flat, wr.unit());
                g.sash(f, a, b, v0, v1, 0.04f, 2, frame);
                if (!street)
                    continue;
                g.bar3(f, a - 0.1f, b + 0.1f, v0 + 0.42f, v0 + 0.46f, 0.36f, 0.40f, frame); // a rail outside for the washing
                g.bar3(f, a - 0.1f, b + 0.1f, v0 - 0.04f, v0, 0.02f, 0.40f, frame);
                for (int q = 0; q <= 6; ++q) {
                    const float u = a - 0.1f + (b - a + 0.17f) * float(q) / 6;
                    g.bar3(f, u, u + 0.025f, v0, v0 + 0.42f, 0.37f, 0.395f, frame);
                }
            }
        }
        if (street && detail) { // the pent roof over the shop
            const glm::vec3 a = f.at(-0.05f, upper + 0.42f, 0), b = f.at(L + 0.05f, upper + 0.42f, 0), c = f.at(L + 0.05f, upper + 0.02f, 0.85f),
                            d = f.at(-0.05f, upper + 0.02f, 0.85f), drop(0, 0.08f, 0);
            const glm::vec3 up = glm::normalize(glm::cross(c - d, b - c));
            g.quad4(d, c, b, a, up, tiles, L, 0.95f);
            g.quad4(d - drop, c - drop, c, d, f.n, frame, L, 0.08f);
            g.quad4(f.at(-0.05f, upper - 0.06f, 0), f.at(L + 0.05f, upper - 0.06f, 0), c - drop, d - drop, {0, -1, 0}, frame, L, 0.85f);
        }
        // The wall on up to the slope of the roof.
        std::vector<float> us{0.0f, L};
        const float ca = across(f.at(0, 0, 0)), cb = across(f.at(L, 0, 0));
        if (ca * cb < 0)
            us.insert(us.begin() + 1, L * ca / (ca - cb));
        for (size_t k = 0; k + 1 < us.size(); ++k) {
            const float ya = roofAt(f.at(us[k], 0, 0)), yb = roofAt(f.at(us[k + 1], 0, 0));
            const uint32_t q = g.put(f.at(us[k], eaves, 0), f.n, wall, {us[k], -eaves});
            g.put(f.at(us[k + 1], eaves, 0), f.n, wall, {us[k + 1], -eaves});
            g.put(f.at(us[k + 1], yb, 0), f.n, wall, {us[k + 1], -yb});
            g.put(f.at(us[k], ya, 0), f.n, wall, {us[k], -ya});
            g.addTriangle(q, q + 1, q + 2);
            g.addTriangle(q, q + 2, q + 3);
        }
    }
    // Two slopes with an overhang, and a ridge of round tiles.
    const float over = 0.32f, slope = rise / half, run = half + over, w = s1 - s0 + 0.4f, h = run * std::sqrt(1 + slope * slope);
    auto R = [&](float s, float c, float y) { return ridge.o + ridge.t * s + ridge.n * c + glm::vec3(0, y, 0); };
    for (float side : {-1.0f, 1.0f}) {
        const float l0 = side > 0 ? s0 - 0.2f : s1 + 0.2f, l1 = side > 0 ? s1 + 0.2f : s0 - 0.2f;
        const glm::vec3 a = R(l0, mid + side * run, eaves - over * slope), b = R(l1, mid + side * run, eaves - over * slope), c = R(l1, mid, eaves + rise),
                        d = R(l0, mid, eaves + rise);
        const glm::vec3 n = glm::normalize(ridge.n * side * slope + glm::vec3(0, 1, 0)), lift = n * 0.07f;
        g.quad4(a + lift, b + lift, c + lift, d + lift, n, face == 4 ? wall : tiles, w, h);
        if (detail) {
            g.quad4(b, a, d, c, -n, frame, w, h); // the underside
            g.quad4(a, b, b + lift, a + lift, ridge.n * side, frame, w, 0.07f);
        }
    }
    if (detail)
        g.bar({R(s0 - 0.24f, mid, eaves + rise + 0.10f), R(s1 + 0.24f, mid, eaves + rise + 0.10f)}, 0.11f, paint({0.27f, 0.29f, 0.31f}), 8);
}

void warehouse(Builder& g, const Lot& l, bool detail)
{
    Rng rng(l.seed);
    const Finishes& fin = finishes();
    const Skin wall = rng.below(3) == 0 ? tex(fin.brick) : tex(fin.tin, glm::mix(glm::vec3(0.75f), glm::vec3(0.45f, 0.60f, 0.62f), rng.unit()));
    const float H = l.height;
    for (size_t i = 0; i < l.points.size(); ++i) {
        const Frame f = wallOf(l, i);
        g.rect(f, 0, f.length, 0, 1.0f, 0.02f, tex(fin.concrete, glm::vec3(0.75f)));
        g.rect(f, 0, f.length, 1.0f, H, 0, wall);
        if (!detail || f.length < 7.0f)
            continue;
        Rng wr(l.seed ^ uint32_t(i * 7919 + 17));
        const int n = int(f.length / 7.0f);
        for (int k = 0; k < n; ++k) {
            const float m = f.length * (float(k) + 0.5f) / float(n);
            if (l.street[i] > 0 && k % 2 == 0) { // a sliding door on its rail, a lamp over it
                g.rect(f, m - 1.8f, m + 1.8f, 0.05f, 3.4f, 0.05f, tex(fin.boards, {1.2f, 1.1f, 0.9f}));
                g.bar3(f, m - 2.0f, m + 2.6f, 3.45f, 3.55f, 0, 0.12f, gunmetal());
                g.bar3(f, m - 0.03f, m + 0.03f, 0.05f, 3.4f, 0.05f, 0.07f, gunmetal());
                g.bar({f.at(m, 4.6f, 0), f.at(m, 4.75f, 0.55f), f.at(m, 4.5f, 0.75f)}, 0.022f, gunmetal(), 6);
                g.ellipsoid(f.at(m, 4.42f, 0.76f), glm::vec3(0.07f), {1.0f, 0.75f, 0.42f}, Material::Emissive, 8, 6);
            }
            g.glass(f, m - 2.0f, m + 2.0f, H - 2.0f, H - 0.9f, 0.02f, Room::Warehouse, wr.unit());
            g.sash(f, m - 2.0f, m + 2.0f, H - 2.0f, H - 0.9f, 0.03f, 8, gunmetal());
        }
    }
    g.roof(l.points, H, tex(fin.tin, glm::vec3(0.55f)));
}

// Far off: a box whose windows the shader draws, picking each building's from its colour.
void plainBox(Builder& g, const Lot& l)
{
    Rng rng(l.seed);
    const Style s = styleOf(l, rng);
    const glm::vec3 c = glm::mix(glm::vec3(0.62f, 0.56f, 0.48f), glm::vec3(0.40f, 0.42f, 0.43f), rng.unit()) * rng.range(0.7f, 1.1f);
    const Skin side = tex(finishes().concrete, glm::vec3(0.7f));
    for (size_t i = 0; i < l.points.size(); ++i) {
        const Frame f = wallOf(l, i);
        g.rect(f, 0, f.length, 0, l.height, 0, l.street[i] > 0 && l.kind == 0 ? Skin{c, Material::Facade, s.wall.layer} : side);
    }
    g.roof(l.points, l.height - 0.4f, tex(finishes().concrete, glm::vec3(0.55f)));
}
} // namespace

void buildLot(Builder& g, const Lot& l, int lod)
{
    if (l.kind == 0)
        lod == 0 ? concrete(g, l) : plainBox(g, l);
    else if (l.kind == 1)
        timber(g, l, lod == 0);
    else
        warehouse(g, l, lod == 0);
}

void buildSolid(Builder& g, const Lot& l)
{
    for (size_t i = 0; i < l.points.size(); ++i) {
        const Frame f = wallOf(l, i);
        g.rect(f, 0, f.length, 0, l.height, 0, paint(glm::vec3(1)));
    }
    g.roof(l.points, l.height, paint(glm::vec3(1)));
}

} // namespace deck::tokyo
