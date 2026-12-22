#include "Sites.h"

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace farwake {

namespace sd = sandbox::destruction;
using glm::vec3;

const char* siteName(SiteKind k)
{
    static const char* n[] = {"Crash site", "Sealed vault", "Hollow", "Settlement", "Standing stone"};
    return n[int(k)];
}

namespace {
void element(sd::StructureSpec& s, sd::ConvexCell shape, sd::StructMat mat, const sd::Skin& skin, float cell, const char* role)
{
    sd::Element e;
    e.shape = std::move(shape);
    e.mat = mat;
    e.skins.assign(8, skin);
    e.core = skin;
    e.core.tint *= 0.72f;
    e.cellSize = vec3(cell);
    e.role = role;
    vec3 lo, hi;
    e.shape.bounds(lo, hi);
    if (s.elements.empty()) {
        s.lo = {lo.x, lo.z};
        s.hi = {hi.x, hi.z};
        s.topY = hi.y;
    }
    s.lo = glm::min(s.lo, glm::vec2(lo.x, lo.z));
    s.hi = glm::max(s.hi, glm::vec2(hi.x, hi.z));
    s.topY = std::max(s.topY, hi.y);
    s.elements.push_back(std::move(e));
}
void box(sd::StructureSpec& s, const vec3& lo, const vec3& hi, sd::StructMat mat, const sd::Skin& skin, float cell, const char* role)
{
    element(s, sd::ConvexCell::box(lo, hi), mat, skin, cell, role);
}
// An upright prism over a convex outline (counter-clockwise from above, x and z).
sd::ConvexCell prism(const std::vector<glm::vec2>& p, float y0, float y1)
{
    std::vector<sd::Plane> planes{{{0, -1, 0}, -y0, 2}, {{0, 1, 0}, y1, 3}};
    glm::vec2 mid(0), lo(1e9f), hi(-1e9f);
    for (const glm::vec2& q : p) {
        mid += q / float(p.size());
        lo = glm::min(lo, q);
        hi = glm::max(hi, q);
    }
    for (size_t i = 0; i < p.size(); ++i) {
        const glm::vec2 a = p[i], b = p[(i + 1) % p.size()];
        glm::vec2 n = glm::normalize(glm::vec2(b.y - a.y, a.x - b.x));
        if (glm::dot(n, mid - a) > 0)
            n = -n;
        planes.push_back({{n.x, 0, n.y}, glm::dot(n, a), int(4 + i % 4)});
    }
    return sd::ConvexCell::fromPlanes(planes, vec3(lo.x - 1, y0 - 1, lo.y - 1), vec3(hi.x + 1, y1 + 1, hi.y + 1));
}

std::string story(Rng& r, const std::string& who, const std::string& ship, const Planet& p, std::string& cause, bool survivor, bool ambush)
{
    static const char* start[] = {"Day one. ", "Recording, in case it matters. ", "This is ", "Log entry nine. ", "To whoever finds this: "};
    static const char* why[][2] = {{"Pirates", "They came out of the ring with their lights off. We lost the port engine in the first pass and the argument in the second."},
                                   {"Storm", "The storm was not on any chart. One moment stars, the next moment ground."},
                                   {"Bad fuel", "I refined the nectar too fast. The tank sang for an hour, and then it stopped singing."},
                                   {"Pilot asleep", "Forty hours awake. I closed my eyes on approach. That is all it was."},
                                   {"Meteor", "Something the size of a fist went in one side of us and out the other."},
                                   {"Mutiny", "Half of us wanted to turn back. The other half had the keys to the engine room."},
                                   {"Unknown", "The instruments all agreed we were already on the ground. We were not."}};
    static const char* then[] = {"The local animals come at night and look at the lights. They do not touch anything. ", "I buried two of us on the ridge, where it is quiet. ",
                                 "The water here is safe if you boil it twice. ", "I can hear something digging under the hull. ", "The beacon has power for a year. After that it is just me. ",
                                 "There is a building out there with no door. I walked round it four times. "};
    static const char* last[] = {"The good parts are in the crate. Take them. Fly.", "If you have room for one more, I eat very little.", "Tell the station I was right about the numbers.",
                                 "Whatever broke us, the drive is sound. Use it better than we did.", "I have decided to like it here."};
    const int w = r.pick(7);
    cause = why[w][0];
    const int s = r.pick(5);
    std::string t = start[s];
    if (s == 2)
        t += who + ", " + ship + ". ";
    t += why[w][1];
    t += " ";
    t += then[r.pick(6)];
    if (p.hazardKind == 2)
        t += "The cold gets in through the seals first. ";
    else if (p.hazardKind == 3)
        t += "Do not take your helmet off, whatever it smells like. ";
    t += survivor ? last[1] : last[r.pick(5)];
    if (ambush)
        t += " And if there are bootprints that are not mine, leave.";
    return t;
}
} // namespace

Site makeSite(const Globe& globe, const StarSystem& system, SiteKind kind, uint64_t id, const glm::dvec3& dirIn, const Look& look)
{
    const Planet& p = globe.planet();
    Site s;
    Rng r(id);
    s.id = id;
    s.kind = kind;
    const glm::dvec3 dir = glm::normalize(dirIn);
    const float h = globe.terrain().height(dir);
    s.at = dir * (p.radius + double(h));
    s.axes = axesFor(dir, glm::dvec3(r.range(-1, 1), r.range(-1, 1), r.range(-1, 1)));
    s.spec.id = id;
    s.spec.baseY = 0;
    const int rock = look.ground.rock[size_t(std::clamp(p.rockTexture, 0, 1))];
    const sd::Skin stone{rock, p.rock * 1.5f, redline::Material::Plain};
    auto spotAt = [&](float x, float z) { return (s.at + s.axes * glm::dvec3(x, 0, z)); };
    auto thing = [&](SiteThing::Kind k, const vec3& at, int item = -1, int amount = 0) {
        SiteThing t;
        t.kind = k;
        t.at = at;
        t.item = item;
        t.amount = amount;
        t.yaw = r.range(0, 6.28f);
        t.id = hashOf(id, 60, int64_t(s.things.size()));
        s.things.push_back(t);
    };
    auto partFor = [&]() {
        const float x = r.unit();
        return int(x < 0.22f ? Item::PartJump : (x < 0.4f ? Item::PartPulse : (x < 0.54f ? Item::PartShield : (x < 0.66f ? Item::PartGun : (x < 0.78f ? Item::PartScanner : (x < 0.9f ? Item::PartGulf : (x < 0.95f ? Item::PartVeil : Item::PartThruster)))))));
    };
    switch (kind) {
    case SiteKind::Wreck: {
        const float x = r.unit();
        s.ship = x < 0.45f ? 0 : (x < 0.75f ? 1 : (x < 0.93f ? 2 : 3));
        s.who = makeName(hashOf(id, 5)) + " " + makeName(hashOf(id, 6), 1);
        const std::string ship = makeName(hashOf(id, 7), 1) + "'s " + (r.chance(0.5f) ? "Folly" : (r.chance(0.5f) ? "Promise" : "Errand"));
        s.survivor = r.chance(0.3f);
        s.ambush = !s.survivor && r.chance(0.15f + system.piracy * 0.4f);
        s.name = "Wreck of " + ship;
        s.log = story(r, s.who, ship, p, s.cause, s.survivor, s.ambush);
        static const float len[] = {10.5f, 20, 36, 82}, tall[] = {1.0f, 1.4f, 1.9f, 3.0f};
        const float l = len[s.ship];
        s.radius = l * 0.7f + 6;
        s.lie = glm::mat3(glm::rotate(glm::rotate(glm::mat4(1.0f), r.range(-0.12f, -0.03f), vec3(1, 0, 0)), r.range(-0.45f, 0.45f), vec3(0, 0, 1)));
        s.sunk = {0, tall[s.ship] * 0.15f, 0};
        // The furrow it ploughed coming in, and the scorched hole where it stopped.
        for (int i = 0; i < 6; ++i)
            s.edits.push_back({Edit::Dig, spotAt(r.range(-0.6f, 0.6f), l * 0.4f + float(i) * l * 0.32f), l * (0.17f - 0.018f * float(i)), l * (0.045f - 0.006f * float(i))});
        s.edits.push_back({Edit::Crater, s.at, l * 0.36f, l * 0.05f});
        thing(SiteThing::Log, {l * 0.24f + 1.4f, 0, -l * 0.1f});
        thing(SiteThing::Crate, {-l * 0.24f - 1.6f, 0, l * 0.08f}, partFor(), 1);
        thing(SiteThing::Crate, {l * 0.2f + 2.6f, 0, l * 0.24f}, int(r.chance(0.5f) ? Item::Plate : Item::Circuit), 3 + r.pick(5));
        if (s.ship > 1)
            thing(SiteThing::Crate, {-l * 0.2f - 3.0f, 0, -l * 0.2f}, partFor(), 1);
        if (s.survivor)
            thing(SiteThing::Survivor, {l * 0.24f + 3.4f, 0, l * 0.02f});
        if (s.ambush)
            for (int i = 0; i < 3 + r.pick(2); ++i)
                thing(SiteThing::Raider, {std::cos(float(i) * 1.7f) * (l * 0.5f + 14), 0, std::sin(float(i) * 1.7f) * (l * 0.5f + 14)});
        break;
    }
    case SiteKind::Vault: {
        s.name = "Vault " + makeName(hashOf(id, 5));
        s.radius = 24;
        const float deep = 4.2f;
        s.edits.push_back({Edit::Level, s.at, 13.0f, h - deep});
        s.at = dir * (p.radius + double(h - deep));
        const sd::Skin wall{look.concrete, glm::mix(p.rock * 1.4f, vec3(0.55f, 0.56f, 0.6f), 0.5f), redline::Material::Plain}, dark{look.concrete, vec3(0.3f, 0.31f, 0.35f), redline::Material::Plain};
        const float x = 8, z = 6, t = 0.7f, y = 4.4f;
        box(s.spec, {-x, 0, -z}, {-x + t, y, z}, sd::StructMat::Concrete, wall, 2.0f, "wall");
        box(s.spec, {x - t, 0, -z}, {x, y, z}, sd::StructMat::Concrete, wall, 2.0f, "wall");
        box(s.spec, {-x + t, 0, -z}, {x - t, y, -z + t}, sd::StructMat::Concrete, wall, 2.0f, "wall");
        box(s.spec, {-x + t, 0, z - t}, {x - t, y, z}, sd::StructMat::Concrete, wall, 2.0f, "wall");
        box(s.spec, {-0.3f, 0, -z + t}, {0.3f, y, -1.4f}, sd::StructMat::Concrete, dark, 1.8f, "wall"); // a wall inside, with a way through
        box(s.spec, {-0.3f, 0, 1.4f}, {0.3f, y, z - t}, sd::StructMat::Concrete, dark, 1.8f, "wall");
        for (float a : {-4.2f, 4.2f})
            for (float b : {-2.6f, 2.6f})
                box(s.spec, {a - 0.35f, 0, b - 0.35f}, {a + 0.35f, y, b + 0.35f}, sd::StructMat::Concrete, dark, 1.5f, "wall");
        for (int i = 0; i < 4; ++i)
            box(s.spec, {-x - 0.4f + 4.2f * float(i), y, -z - 0.4f}, {-x - 0.4f + 4.2f * float(i + 1), y + 0.6f, z + 0.4f}, sd::StructMat::Concrete, wall, 2.4f, "slab");
        thing(SiteThing::Relic, {5.8f, 0, 0}, int(Item::Relic), 1 + r.pick(3));
        thing(SiteThing::Crate, {-5.6f, 0, 3.6f}, r.chance(0.3f) ? int(Item::PartVeil) : partFor(), 1);
        thing(SiteThing::Crate, {-5.6f, 0, -3.6f}, int(Item::Voidglass), 6 + r.pick(12));
        break;
    }
    case SiteKind::Cave: {
        s.name = makeName(hashOf(id, 5)) + " Hollow";
        s.radius = 26;
        const float deep = 6.0f;
        s.edits.push_back({Edit::Level, s.at, 13.5f, h - deep});
        s.at = dir * (p.radius + double(h - deep));
        // A ring of leaning stones and a few inside, holding up a lid of wedge-shaped slabs.
        const int n = 9;
        const float ring = 11.8f, y = 5.4f;
        for (int i = 0; i < n; ++i) {
            const float a = float(i) * 6.2831853f / float(n), w = r.range(1.0f, 1.5f);
            std::vector<glm::vec2> out;
            for (int k = 0; k < 6; ++k)
                out.push_back(glm::vec2(std::cos(a) * ring, std::sin(a) * ring) + glm::vec2(std::cos(float(k) * 1.0472f + a), std::sin(float(k) * 1.0472f + a)) * w * r.range(0.8f, 1.1f));
            element(s.spec, prism(out, 0, y), sd::StructMat::Concrete, stone, 2.0f, "wall");
        }
        for (int i = 0; i < 4; ++i) {
            const float a = float(i) * 1.5708f + 0.4f;
            std::vector<glm::vec2> out;
            for (int k = 0; k < 6; ++k)
                out.push_back(glm::vec2(std::cos(a), std::sin(a)) * 5.0f + glm::vec2(std::cos(float(k) * 1.0472f), std::sin(float(k) * 1.0472f)) * r.range(0.7f, 1.0f));
            element(s.spec, prism(out, 0, y), sd::StructMat::Concrete, stone, 1.8f, "wall");
        }
        for (int i = 0; i < n; ++i) {
            const float a0 = (float(i) - 0.5f) * 6.2831853f / float(n), a1 = a0 + 6.2831853f / float(n), out = ring + r.range(1.4f, 2.4f);
            const glm::vec2 e0(std::cos(a0), std::sin(a0)), e1(std::cos(a1), std::sin(a1));
            element(s.spec, prism({e0 * 5.4f, e0 * out, e1 * out, e1 * 5.4f}, y, y + r.range(1.0f, 1.7f)), sd::StructMat::Concrete, stone, 2.8f, "slab");
        }
        std::vector<glm::vec2> mid;
        for (int i = 0; i < n; ++i)
            mid.push_back(glm::vec2(std::cos((float(i) - 0.5f) * 6.2831853f / float(n)), std::sin((float(i) - 0.5f) * 6.2831853f / float(n))) * 5.4f);
        element(s.spec, prism(mid, y, y + 1.3f), sd::StructMat::Concrete, stone, 2.6f, "slab");
        thing(SiteThing::Crate, {1.5f, 0, 1.0f}, int(Item::Lumen), 25 + r.pick(30));
        if (r.chance(0.5f))
            thing(SiteThing::Relic, {-2.0f, 0, -1.4f}, int(Item::Relic), 1);
        break;
    }
    case SiteKind::Settlement: {
        s.name = makeName(hashOf(id, 5));
        s.radius = 42;
        s.edits.push_back({Edit::Level, s.at, 30.0f, h});
        const vec3 clay = glm::mix(p.soil, vec3(0.75f, 0.66f, 0.55f), 0.6f);
        const sd::Skin wall{look.concrete, clay * 1.25f, redline::Material::Plain}, roof{look.panel, glm::mix(p.leaf2, vec3(0.5f), 0.3f), redline::Material::Plain};
        const int huts = 4 + r.pick(3);
        for (int i = 0; i < huts; ++i) {
            const float a = float(i) * 6.2831853f / float(huts) + r.range(-0.15f, 0.15f), d = 17.5f;
            const vec3 c(std::round(std::cos(a) * d), 0, std::round(std::sin(a) * d));
            const float w = 2.8f + r.unit(), l = 3.0f + r.unit(), y = 2.9f, t = 0.3f;
            const bool face = std::abs(c.x) > std::abs(c.z); // the door looks at the middle
            const float dz = c.z > 0 ? -l : l, dx = c.x > 0 ? -w : w;
            auto side = [&](const vec3& lo, const vec3& hi, bool door) {
                if (!door) {
                    box(s.spec, c + lo, c + hi, sd::StructMat::Brick, wall, 1.4f, "wall");
                    return;
                }
                const int run = hi.x - lo.x > hi.z - lo.z ? 0 : 2;
                vec3 a1 = hi, b0 = lo, l0 = lo, l1 = hi;
                const float m = (lo[run] + hi[run]) * 0.5f;
                a1[run] = m - 0.65f;
                b0[run] = m + 0.65f;
                l0[run] = m - 0.65f;
                l1[run] = m + 0.65f;
                l0.y = 2.15f;
                box(s.spec, c + lo, c + a1, sd::StructMat::Brick, wall, 1.4f, "wall");
                box(s.spec, c + b0, c + hi, sd::StructMat::Brick, wall, 1.4f, "wall");
                box(s.spec, c + l0, c + l1, sd::StructMat::Brick, wall, 1.4f, "wall");
            };
            side({-w, 0, -l}, {w, y, -l + t}, !face && dz < 0);
            side({-w, 0, l - t}, {w, y, l}, !face && dz > 0);
            side({-w, 0, -l + t}, {-w + t, y, l - t}, face && dx < 0);
            side({w - t, 0, -l + t}, {w, y, l - t}, face && dx > 0);
            box(s.spec, c + vec3(-w - 0.4f, y, -l - 0.4f), c + vec3(w + 0.4f, y + 0.25f, l + 0.4f), sd::StructMat::WoodFrame, roof, 2.0f, "roof");
            thing(i == 0 ? SiteThing::Trader : SiteThing::Settler, c * 0.62f);
        }
        thing(SiteThing::Settler, {r.range(-5, 5), 0, r.range(-5, 5)});
        thing(SiteThing::Settler, {r.range(-7, 7), 0, r.range(-7, 7)});
        break;
    }
    default: {
        s.name = "Stone of " + makeName(hashOf(id, 5));
        s.radius = 10;
        std::vector<sd::Plane> planes{{{0, -1, 0}, 0.0f, 0}, {glm::normalize(vec3(0.3f, 1, 0.1f)), 8.2f, 1}};
        for (int i = 0; i < 6; ++i) {
            const float a = float(i) * 1.0472f;
            planes.push_back({glm::normalize(vec3(std::cos(a), 0.09f, std::sin(a))), 1.25f, 2 + i});
        }
        element(s.spec, sd::ConvexCell::fromPlanes(planes, vec3(-3, -1, -3), vec3(3, 12, 3)), sd::StructMat::Concrete, {look.concrete, vec3(0.16f, 0.16f, 0.2f), redline::Material::Plain}, 2.0f, "wall");
        thing(SiteThing::Stone, {0, 0, 2.2f});
        break;
    }
    }
    return s;
}

std::vector<Site> sitesNear(const Globe& globe, const StarSystem& system, const glm::dvec3& at, double radius, const Look& look)
{
    std::vector<Site> out;
    const Planet& p = globe.planet();
    const int level = std::max(2, int(std::round(std::log2(p.radius * kPi / 2.0 / 1300.0))));
    const double side = double(1u << level), cell = p.radius * kPi / 2.0 / side;
    const glm::dmat3 a = axesFor(at, glm::dvec3(0, 0, 1));
    std::unordered_set<uint64_t> seen;
    const int n = int(radius / (cell * 0.6)) + 1;
    for (int x = -n; x <= n; ++x)
        for (int y = -n; y <= n; ++y) {
            double u, v;
            const int f = sphereToCube(glm::normalize(glm::normalize(at) * p.radius + (a[0] * double(x) + a[2] * double(y)) * (cell * 0.6)), u, v);
            const int64_t cx = int64_t((u + 1) * 0.5 * side), cy = int64_t((v + 1) * 0.5 * side);
            const uint64_t id = hashOf(p.seed, 900, f, cx, cy);
            if (!seen.insert(id).second)
                continue;
            Rng r(hashOf(id, 1));
            if (!r.chance(0.72f))
                continue;
            const double pu = (double(cx) + r.range(0.2f, 0.8f)) * 2 / side - 1, pv = (double(cy) + r.range(0.2f, 0.8f)) * 2 / side - 1;
            const glm::dvec3 dir = cubeToSphere(f, pu, pv);
            if (glm::distance(dir * p.radius, glm::normalize(at) * p.radius) > radius)
                continue;
            const float h = globe.terrain().height(dir);
            if (p.sea && h < 4.0f)
                continue;
            const double slope = 1.0 - glm::dot(globe.terrain().normal(dir, nullptr, 12.0), dir);
            const float k = r.unit();
            const bool folk = Faction::Settlers != Faction::None && system.trade > 0.45f && !p.airless() && p.hazard < 0.6f;
            SiteKind kind = k < 0.44f ? SiteKind::Wreck : (k < 0.6f ? SiteKind::Vault : (k < 0.78f ? SiteKind::Cave : (k < 0.92f && folk ? SiteKind::Settlement : SiteKind::Obelisk)));
            if (slope > 0.12 && kind != SiteKind::Wreck)
                kind = SiteKind::Obelisk;
            if (slope > 0.25)
                continue;
            out.push_back(makeSite(globe, system, kind, id, dir, look));
        }
    return out;
}

const PieceInfo& pieceInfo(Piece p)
{
    constexpr Item N = Item::Count;
    static const PieceInfo k[] = {
        {"Floor", "Four metres square. Build up from here.", true, {{{Item::Silica, 6}, {Item::Iron, 2}, {N, 0}}}},
        {"Wall", "Keeps the weather on the other side.", true, {{{Item::Silica, 6}, {Item::Iron, 2}, {N, 0}}}},
        {"Doorway", "A wall you can walk through.", true, {{{Item::Silica, 5}, {Item::Iron, 2}, {N, 0}}}},
        {"Window wall", "For looking out at what you found.", true, {{{Item::Silica, 8}, {Item::Iron, 2}, {N, 0}}}},
        {"Roof", "A floor, higher up. Needs walls or pillars.", true, {{{Item::Silica, 5}, {Item::Iron, 3}, {N, 0}}}},
        {"Ramp", "Up a storey, slowly.", true, {{{Item::Silica, 6}, {Item::Iron, 2}, {N, 0}}}},
        {"Pillar", "Holds things up.", true, {{{Item::Iron, 4}, {N, 0}, {N, 0}}}},
        {"Tower", "A solid block. Stands up to a lot.", true, {{{Item::Silica, 14}, {Item::Iron, 6}, {N, 0}}}},
        {"Storage", "Shares one hold with every other one you own.", false, {{{Item::Iron, 10}, {N, 0}, {N, 0}}}},
        {"Refiner", "Makes fuel, plates, circuits and cells.", false, {{{Item::Iron, 14}, {Item::Copper, 6}, {N, 0}}}},
        {"Workbench", "Repairs gear, makes charges and medkits.", false, {{{Item::Iron, 12}, {Item::Carbon, 8}, {N, 0}}}},
        {"Bed", "Sleep till morning. You wake here if you die.", false, {{{Item::Carbon, 14}, {N, 0}, {N, 0}}}},
        {"Lamp", "Light. It helps.", false, {{{Item::Lumen, 2}, {Item::Iron, 2}, {N, 0}}}},
        {"Landmark beacon", "Marks a place for good. Seen from orbit.", false, {{{Item::Iron, 6}, {Item::Copper, 4}, {Item::Lumen, 4}}}},
        {"Turret", "Shoots at raiders and anything with teeth.", false, {{{Item::Iron, 18}, {Item::Circuit, 1}, {N, 0}}}},
        {"Planter", "Grows nectar for your tanks.", false, {{{Item::Silica, 6}, {Item::Carbon, 6}, {N, 0}}}},
        {"Landing pad", "Traders set down here. Ships refuel here.", false, {{{Item::Silica, 24}, {Item::Iron, 12}, {Item::Copper, 6}}}},
    };
    return k[int(p)];
}

void addPiece(sd::StructureSpec& spec, Piece p, const vec3& at, int turns, const Look& look)
{
    const sd::Skin wall{look.concrete, vec3(0.82f, 0.83f, 0.86f), redline::Material::Plain}, floor{look.floor, vec3(0.6f, 0.62f, 0.66f), redline::Material::Plain}, metal{look.plate, vec3(0.7f, 0.68f, 0.62f), redline::Material::Plain};
    const bool turned = turns % 2 != 0;
    // A wall stands on one edge of its cell: turns 0..3 = the -Z, -X, +Z, +X edge.
    auto edge = [&](float a0, float a1, float y0, float y1) {
        const float in = 0.24f, e = turns == 0 || turns == 1 ? -2.0f : 2.0f - in;
        const vec3 lo = turned ? vec3(e, y0, a0) : vec3(a0, y0, e), hi = turned ? vec3(e + in, y1, a1) : vec3(a1, y1, e + in);
        box(spec, at + lo, at + hi, sd::StructMat::Concrete, wall, 1.5f, "wall");
    };
    switch (p) {
    case Piece::Floor:
        box(spec, at + vec3(-2, 0, -2), at + vec3(2, 0.25f, 2), sd::StructMat::Concrete, floor, 2.0f, "slab");
        break;
    case Piece::Roof:
        box(spec, at + vec3(-2, 3.25f, -2), at + vec3(2, 3.5f, 2), sd::StructMat::Concrete, metal, 2.0f, "slab");
        break;
    case Piece::Wall:
        edge(-2, 2, 0.25f, 3.25f);
        break;
    case Piece::Door:
        edge(-2, -0.75f, 0.25f, 3.25f);
        edge(0.75f, 2, 0.25f, 3.25f);
        edge(-0.75f, 0.75f, 2.5f, 3.25f);
        break;
    case Piece::Window:
        edge(-2, 2, 0.25f, 1.15f);
        edge(-2, -1.5f, 1.15f, 2.65f);
        edge(1.5f, 2, 1.15f, 2.65f);
        edge(-2, 2, 2.65f, 3.25f);
        break;
    case Piece::Ramp: {
        // A wedge up along the way it faces.
        vec3 n = glm::normalize(vec3(0, 4.0f, 3.25f)), lo(-2, 0, -2), hi(2, 3.5f, 2);
        if (turned)
            n = {n.z, n.y, 0};
        if (turns == 2 || turns == 3)
            n = {-n.x, n.y, -n.z};
        const vec3 foot = turned ? vec3(turns == 1 ? 2 : -2, 0.25f, 0) : vec3(0, 0.25f, turns == 0 ? 2 : -2);
        sd::ConvexCell c = sd::ConvexCell::box(at + lo, at + hi);
        c.clip({n, glm::dot(n, at + foot), 3});
        element(spec, std::move(c), sd::StructMat::Concrete, floor, 2.0f, "slab");
        break;
    }
    case Piece::Pillar:
        box(spec, at + vec3(-0.25f, 0.25f, -0.25f), at + vec3(0.25f, 3.25f, 0.25f), sd::StructMat::Concrete, metal, 1.5f, "wall");
        break;
    case Piece::Dome:
        box(spec, at + vec3(-2, 0.25f, -2), at + vec3(2, 3.25f, 2), sd::StructMat::Concrete, wall, 2.0f, "wall");
        break;
    default:
        break;
    }
}

redline::MeshData pieceMesh(Piece p, const Look& look)
{
    redline::MeshBuilder b;
    const vec3 steel(0.62f, 0.64f, 0.67f), dark(0.17f, 0.18f, 0.2f), orange(0.92f, 0.45f, 0.1f);
    constexpr auto M = redline::Material::Plain;
    constexpr auto E = redline::Material::Emissive;
    if (pieceInfo(p).structure) { // a ghost to place
        sd::StructureSpec s;
        addPiece(s, p, vec3(0), 0, look);
        for (const sd::Element& e : s.elements)
            for (const sd::Face& f : e.shape.faces)
                for (size_t k = 1; k + 1 < f.points.size(); ++k)
                    b.triangle(f.points[0], f.points[k], f.points[k + 1], {0.2f, 0.7f, 1.0f}, E);
        return b.data();
    }
    b.texture = look.plate;
    switch (p) {
    case Piece::Storage:
        b.box({-0.8f, 0, -0.5f}, {0.8f, 1.1f, 0.5f}, steel, M);
        b.texture = -1;
        b.box({-0.84f, 0.8f, -0.54f}, {0.84f, 0.9f, 0.54f}, orange, M);
        b.box({-0.1f, 0.55f, 0.5f}, {0.1f, 0.65f, 0.54f}, {0.3f, 0.8f, 1.0f}, E);
        break;
    case Piece::Refiner:
        b.box({-0.7f, 0, -0.55f}, {0.7f, 0.9f, 0.55f}, steel, M);
        b.cylinder({-0.25f, 0.9f, 0}, 0.36f, 0.9f, steel * 0.8f, M, 20);
        b.cylinder({0.42f, 0.9f, 0}, 0.14f, 1.3f, dark, M, 12);
        b.texture = -1;
        b.cylinder({-0.25f, 1.25f, 0}, 0.37f, 0.16f, {0.4f, 1.0f, 0.5f}, E, 20);
        break;
    case Piece::Workbench:
        b.box({-1.1f, 0.82f, -0.45f}, {1.1f, 0.95f, 0.45f}, steel, M, false);
        for (float x : {-1.0f, 0.9f})
            b.box({x, 0, -0.4f}, {x + 0.1f, 0.82f, 0.4f}, dark, M);
        b.box({-0.9f, 0.95f, -0.42f}, {0.9f, 1.55f, -0.36f}, dark, M);
        b.texture = -1;
        b.box({-0.8f, 1.05f, -0.36f}, {0.1f, 1.45f, -0.35f}, {0.2f, 0.6f, 1.0f}, E);
        b.box({0.3f, 0.95f, -0.1f}, {0.7f, 1.12f, 0.2f}, orange, M);
        break;
    case Piece::Bed:
        b.box({-0.5f, 0, -1.05f}, {0.5f, 0.35f, 1.05f}, steel, M);
        b.texture = -1;
        b.box({-0.47f, 0.35f, -1.0f}, {0.47f, 0.52f, 1.0f}, {0.85f, 0.85f, 0.82f}, M);
        b.box({-0.48f, 0.52f, -0.4f}, {0.48f, 0.57f, 1.0f}, {0.2f, 0.32f, 0.5f}, M);
        break;
    case Piece::Lamp:
        b.cylinder({0, 0, 0}, 0.16f, 0.08f, dark, M, 12);
        b.cylinder({0, 0.08f, 0}, 0.04f, 2.1f, steel, M, 10);
        b.texture = -1;
        b.ellipsoid({0, 2.3f, 0}, vec3(0.17f), {1.0f, 0.85f, 0.6f}, E, 14, 10);
        break;
    case Piece::Beacon:
        b.cylinder({0, 0, 0}, 0.9f, 0.25f, dark, M, 24);
        for (int i = 0; i < 3; ++i) {
            const float a = float(i) * 2.0944f;
            b.loft({{{std::cos(a) * 0.7f, 0.2f, std::sin(a) * 0.7f}, 0.07f, 0.07f, steel}, {{0, 5.0f, 0}, 0.05f, 0.05f, steel}}, {1, 0, 0}, {0, 0, 1}, 8, M);
        }
        b.texture = -1;
        b.ellipsoid({0, 5.2f, 0}, vec3(0.3f), {0.3f, 0.9f, 1.0f}, E, 16, 12);
        b.cylinder({0, 5.3f, 0}, 0.05f, 90.0f, {0.08f, 0.3f, 0.4f}, E, 8);
        break;
    case Piece::Turret:
        b.cylinder({0, 0, 0}, 0.55f, 0.3f, dark, M, 20);
        b.cylinder({0, 0.3f, 0}, 0.2f, 0.9f, steel, M, 14);
        b.box({-0.35f, 1.2f, -0.4f}, {0.35f, 1.65f, 0.4f}, steel, M, false);
        for (float x : {-0.18f, 0.18f})
            b.box({x - 0.05f, 1.38f, -1.2f}, {x + 0.05f, 1.48f, -0.4f}, dark, M, false);
        b.texture = -1;
        b.box({-0.08f, 1.52f, -0.42f}, {0.08f, 1.6f, -0.4f}, {1, 0.2f, 0.1f}, E, false);
        break;
    case Piece::Planter:
        b.box({-1.0f, 0, -0.6f}, {1.0f, 0.5f, 0.6f}, steel, M);
        b.texture = -1;
        b.quadXZ(-0.92f, -0.52f, 0.92f, 0.52f, 0.505f, {0.2f, 0.13f, 0.08f}, M);
        for (int i = 0; i < 6; ++i) {
            const vec3 at(-0.75f + 0.3f * float(i), 0.5f, i % 2 ? 0.2f : -0.2f);
            b.cylinder(at, 0.02f, 0.5f, {0.3f, 0.5f, 0.2f}, M, 6);
            b.ellipsoid(at + vec3(0, 0.6f, 0), {0.1f, 0.15f, 0.1f}, {1.0f, 0.65f, 0.2f}, E, 10, 8);
        }
        break;
    case Piece::Pad:
        b.cylinder({0, 0, 0}, 9.0f, 0.18f, steel * 0.6f, M, 40);
        b.texture = -1;
        for (int i = 0; i < 24; ++i) {
            const float a = float(i) * 0.2618f;
            const vec3 q(std::cos(a) * 8.5f, 0.18f, std::sin(a) * 8.5f);
            b.box(q - vec3(0.12f, 0, 0.12f), q + vec3(0.12f, 0.06f, 0.12f), i % 2 ? orange : vec3(0.3f, 0.8f, 1.0f), E);
        }
        break;
    default:
        break;
    }
    return b.data();
}

} // namespace farwake
