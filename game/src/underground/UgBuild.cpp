#include "underground/UgBuild.h"

#include "Random.h"
#include "Surfaces.h"
#include "gear/GearProps.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <mutex>
#include <redline/Textures.h>
#include <unordered_map>

namespace sandbox::underground::build {

using redline::Vertex;

void finishSite(Site& s)
{
    Box e{glm::vec3(1e9f), glm::vec3(-1e9f)};
    auto grow = [&](const Box& b) {
        e.lo = glm::min(e.lo, b.lo);
        e.hi = glm::max(e.hi, b.hi);
    };
    for (const Room& r : s.rooms)
        grow(r.box);
    for (const Box& c : s.cuts)
        grow({glm::min(glm::vec3(c.lo.x, -0.5f, c.lo.z), glm::vec3(c.hi.x, 3.0f, c.hi.z)),
              glm::max(glm::vec3(c.lo.x, -0.5f, c.lo.z), glm::vec3(c.hi.x, 3.0f, c.hi.z))});
    s.extent = e;
}


// Civil-defence paint: institutional green up to the dado, cream above.



// One rectangle of a face, its front toward `normal`.
void faceQuad(MeshBuilder& mb, glm::vec3 p00, glm::vec3 p10, glm::vec3 p11, glm::vec3 p01, const glm::vec3& normal,
              const glm::vec3& colour, Material m)
{
    if (glm::dot(glm::cross(p10 - p00, p01 - p00), normal) >= 0.0f)
        mb.quad(p00, p10, p11, p01, colour, m);
    else
        mb.quad(p00, p01, p11, p10, colour, m);
}

// A room's six faces, seen from inside (or outside: `outward`), with holes
// wherever one of `openings` passes through a face.
void shell(MeshBuilder& mb, const Box& room, const std::vector<Box>& openings, const Paint& paint, bool outward,
           unsigned skipFaces)
{
    for (int axis = 0; axis < 3; ++axis)
        for (int side = 0; side < 2; ++side) {
            if (skipFaces & (1u << (axis * 2 + side)))
                continue;
            const float at = side ? room.hi[axis] : room.lo[axis];
            glm::vec3 n(0.0f);
            n[axis] = (side ? -1.0f : 1.0f) * (outward ? -1.0f : 1.0f);
            const int i = (axis + 1) % 3, j = (axis + 2) % 3;
            std::vector<float> us{room.lo[i], room.hi[i]}, vs{room.lo[j], room.hi[j]};
            std::vector<const Box*> holes;
            for (const Box& o : openings)
                if (o.lo[axis] <= at + 0.02f && o.hi[axis] >= at - 0.02f && o.hi[i] > room.lo[i] && o.lo[i] < room.hi[i] &&
                    o.hi[j] > room.lo[j] && o.lo[j] < room.hi[j]) {
                    holes.push_back(&o);
                    us.push_back(std::clamp(o.lo[i], room.lo[i], room.hi[i]));
                    us.push_back(std::clamp(o.hi[i], room.lo[i], room.hi[i]));
                    vs.push_back(std::clamp(o.lo[j], room.lo[j], room.hi[j]));
                    vs.push_back(std::clamp(o.hi[j], room.lo[j], room.hi[j]));
                }
            const bool wall = axis != 1;
            // Inside, the walls run 3 cm past the floor and ceiling, so the corner seams never open
            // onto what's behind them (a hair-thin line of fog or sea showed there).
            if (wall && !outward && !(skipFaces & (3u << 2))) { // (closed rooms: not the cellar's arch or stair well)
                std::vector<float>& ys = i == 1 ? us : vs;
                for (float& y : ys) {
                    if (std::abs(y - room.lo.y) < 1e-4f)
                        y = room.lo.y - 0.03f;
                    else if (std::abs(y - room.hi.y) < 1e-4f)
                        y = room.hi.y + 0.03f;
                }
            }
            // The paint line on the walls (y is axis 1: i or j).
            if (wall && paint.dado > 0.0f) {
                const float y = room.lo.y + paint.dado;
                (i == 1 ? us : vs).push_back(std::clamp(y, room.lo.y, room.hi.y));
            }
            std::sort(us.begin(), us.end());
            us.erase(std::unique(us.begin(), us.end(), [](float a, float b) { return std::abs(a - b) < 1e-4f; }), us.end());
            std::sort(vs.begin(), vs.end());
            vs.erase(std::unique(vs.begin(), vs.end(), [](float a, float b) { return std::abs(a - b) < 1e-4f; }), vs.end());
            mb.texture = wall ? paint.wallTex : paint.floorTex;
            for (size_t a = 0; a + 1 < us.size(); ++a)
                for (size_t b = 0; b + 1 < vs.size(); ++b) {
                    const float um = (us[a] + us[a + 1]) * 0.5f, vm = (vs[b] + vs[b + 1]) * 0.5f;
                    bool hole = false;
                    for (const Box* o : holes)
                        hole = hole || (um > o->lo[i] && um < o->hi[i] && vm > o->lo[j] && vm < o->hi[j]);
                    if (hole)
                        continue;
                    auto P = [&](float u, float v) {
                        glm::vec3 p(0.0f);
                        p[axis] = at;
                        p[i] = u;
                        p[j] = v;
                        return p;
                    };
                    glm::vec3 colour;
                    if (axis == 1)
                        colour = side ? paint.ceiling : paint.floor;
                    else {
                        const float y = i == 1 ? um : vm;
                        colour = y < room.lo.y + paint.dado ? paint.wallLow : paint.wallHigh;
                    }
                    faceQuad(mb, P(us[a], vs[b]), P(us[a + 1], vs[b]), P(us[a + 1], vs[b + 1]), P(us[a], vs[b + 1]), n, colour,
                             paint.material);
                }
        }
    mb.texture = -1;
}

// The sides of an opening through a wall (the reveal): its four faces along the
// passage, facing in. The passage runs along the box's thinnest side.
void reveal(MeshBuilder& mb, const Box& o, const glm::vec3& colour, int tex)
{
    const glm::vec3 size = o.hi - o.lo;
    int axis = 0;
    for (int a = 1; a < 3; ++a)
        if (size[a] < size[axis])
            axis = a;
    Paint p;
    p.wallLow = p.wallHigh = p.floor = p.ceiling = colour;
    p.dado = 0.0f;
    p.wallTex = p.floorTex = tex;
    shell(mb, o, {}, p, false, 3u << (axis * 2));
}

// A solid box (fittings, steps, slabs), seen from outside.
void solid(MeshBuilder& mb, glm::vec3 lo, glm::vec3 hi, const glm::vec3& colour, Material m, int tex)
{
    mb.texture = tex;
    mb.box(glm::min(lo, hi), glm::max(lo, hi), colour, m, false);
    mb.texture = -1;
}

void cylinderAlong(MeshBuilder& mb, glm::vec3 a, glm::vec3 b, float r, const glm::vec3& colour, Material m, int seg)
{
    // An upright cylinder, turned to run from a to b.
    const glm::vec3 d = b - a;
    const float len = glm::length(d);
    if (len < 1e-4f)
        return;
    const size_t first = mb.vertexCount();
    mb.cylinder(glm::vec3(0.0f), r, len, colour, m, seg);
    const glm::vec3 y = d / len;
    const glm::vec3 helper = std::abs(y.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
    const glm::vec3 x = glm::normalize(glm::cross(helper, y));
    const glm::vec3 z = glm::cross(x, y);
    mb.transformFrom(first, glm::mat3(x, y, z), a);
}

// A flight of steps going down from `top` (the first tread's front edge, its
// height) along `dir` (+z or -z), `width` across x from x0.
void flight(MeshBuilder& mb, float x0, float x1, float zTop, float yTop, float dirZ, int treads, float riser, float tread,
            float thick, const glm::vec3& colour, int tex)
{
    for (int k = 0; k < treads; ++k) {
        const float y = yTop - riser * float(k + 1);
        const float za = zTop + dirZ * tread * float(k), zb = zTop + dirZ * tread * float(k + 1);
        solid(mb, {x0, y - thick, std::min(za, zb)}, {x1, y, std::max(za, zb)}, colour, Material::Plain, tex);
    }
}

// A ladder against a wall: two rails and rungs every 0.3 m.
void ladder(MeshBuilder& mb, glm::vec3 base, glm::vec3 across, float height, const glm::vec3& colour)
{
    const glm::vec3 a = base - across * 0.5f, b = base + across * 0.5f;
    cylinderAlong(mb, a, a + glm::vec3(0, height, 0), 0.025f, colour, Material::Plain, 6);
    cylinderAlong(mb, b, b + glm::vec3(0, height, 0), 0.025f, colour, Material::Plain, 6);
    for (float y = 0.3f; y < height; y += 0.3f)
        cylinderAlong(mb, a + glm::vec3(0, y, 0), b + glm::vec3(0, y, 0), 0.016f, colour, Material::Plain, 6);
}

// ---- The prop kit -----------------------------------------------------------------------------
// Water drums, cracker tins, crates, cartons, cans, jars, the lantern, the diesel set, the shelter
// sign and the steel door, modelled in Blender (tools/blender/make_underground_kit.py ->
// assets/models/underground/underground_kit.gltf). Each item's front looks +z, its origin on the
// floor at the middle of its footprint. Metal parts become Plain: underground everything is lit by
// the room's light, and the shader's metal has no diffuse to take it.
const MeshData* kitMesh(const std::string& name)
{
    static std::once_flag once;
    static std::unordered_map<std::string, MeshData> kit;
    std::call_once(once, [] {
        if (!gear::GearProps::loadKit(redline::assetPath("models/underground/underground_kit.gltf"), kit))
            kit.clear();
        // The city cellars' kit (kegs, the boiler, the bar's things) beside it.
        std::unordered_map<std::string, MeshData> city;
        if (gear::GearProps::loadKit(redline::assetPath("models/underground/city_kit.gltf"), city))
            for (auto& [n, md] : city)
                kit[n] = std::move(md);
        for (auto& [n, md] : kit)
            for (Vertex& v : md.vertices)
                if (v.material == float(Material::Metal)) {
                    v.material = float(Material::Plain);
                    v.uv = glm::vec2(0.0f);
                    v.color *= 0.8f;
                }
    });
    auto it = kit.find(name);
    return it == kit.end() || it->second.empty() ? nullptr : &it->second;
}

// Turns a kit item's front (+z) to look along `facing` (level).
glm::mat3 facingTurn(glm::vec3 facing)
{
    facing.y = 0.0f;
    facing = glm::length(facing) > 1e-4f ? glm::normalize(facing) : glm::vec3(0, 0, 1);
    return glm::mat3(glm::cross(glm::vec3(0, 1, 0), facing), glm::vec3(0, 1, 0), facing);
}

// Puts one kit item down at `at` (its foot), front toward `facing`. False if the kit isn't there.
bool prop(MeshBuilder& mb, const std::string& name, glm::vec3 at, glm::vec3 facing)
{
    const MeshData* md = kitMesh(name);
    if (!md)
        return false;
    mb.append(*md, facingTurn(facing), at);
    return true;
}

// Shelves of jars and cans along a wall (lo..hi): `levels` boards, the goods' fronts toward
// `facing` (into the room). Home canning in a cellar, shelter stores in a bunker.
void shelves(MeshBuilder& mb, glm::vec3 lo, glm::vec3 hi, int levels, uint64_t seed, int goods, glm::vec3 facing)
{
    const bool jars = goods == kJars;
    Random r(seed);
    const int tex = surfaces().wood;
    const bool alongX = (hi.x - lo.x) >= (hi.z - lo.z);
    const glm::vec3 run = alongX ? glm::vec3(1, 0, 0) : glm::vec3(0, 0, 1);
    const float len = alongX ? hi.x - lo.x : hi.z - lo.z, depth = alongX ? hi.z - lo.z : hi.x - lo.x;
    // The uprights at both ends.
    for (float t : {0.0f, len - 0.04f}) {
        const glm::vec3 a = lo + run * t, b = glm::vec3(alongX ? a.x + 0.04f : hi.x, hi.y, alongX ? hi.z : a.z + 0.04f);
        solid(mb, a, b, kWood, Material::Plain, tex);
    }
    static const char* kJars[] = {"jar_tomato", "jar_peach", "jar_bean", "jar_pickle", "jar_jam", "jar_corn", "jar_beet", "jar_pear"};
    static const char* kCans[] = {"can_tomato", "can_beans", "can_milk", "can_meat"};
    for (int k = 0; k < levels; ++k) {
        const float y = lo.y + 0.12f + (hi.y - lo.y - 0.2f) * float(k) / float(std::max(levels - 1, 1));
        solid(mb, {lo.x, y - 0.025f, lo.z}, {hi.x, y, hi.z}, kWood, Material::Plain, tex);
        if (k == levels - 1 && levels > 1)
            continue; // the top board stays clear
        // What stands on it: runs of one kind, as people shelve them.
        const glm::vec3 mid = glm::vec3(alongX ? 0.0f : (lo.x + hi.x) * 0.5f, y, alongX ? (lo.z + hi.z) * 0.5f : 0.0f);
        if (goods == kMixed) {
            const glm::vec3 front = alongX ? glm::vec3(0, 0, facing.z > 0 ? 1.0f : -1.0f) : glm::vec3(facing.x > 0 ? 1.0f : -1.0f, 0, 0);
            const glm::vec3 side = run;
            auto along = [&](float t, float back) {
                glm::vec3 at = alongX ? glm::vec3(lo.x + t, y, mid.z) : glm::vec3(mid.x, y, lo.z + t);
                return at + front * (depth * 0.5f - back);
            };
            // Dust on the boards: a grey film over the wood, thickest at the back.
            solid(mb, glm::vec3(lo.x, y, lo.z) + glm::vec3(0.005f), glm::vec3(hi.x, y + 0.0015f, hi.z) - glm::vec3(0.005f, 0, 0.005f),
                  glm::vec3(0.21f, 0.20f, 0.18f), Material::Plain, -1);
            const float room = (hi.y - lo.y - 0.2f) / float(std::max(levels - 1, 1)) - 0.06f; // headroom to the board above
            float t = r.range(0.04f, 0.2f);
            while (t < len - 0.12f) {
                const float pick = r.unit();
                if (pick < 0.16f) { // a gap where the last ones went
                    t += r.range(0.12f, 0.45f);
                    continue;
                }
                const float twist = r.range(-0.12f, 0.12f);
                const glm::vec3 f = glm::normalize(front + side * twist);
                if (pick < 0.40f) {
                    // Cardboard cases, a second one on top now and then.
                    const float w = r.range(0.26f, 0.44f), d = std::min(depth - 0.04f, r.range(0.24f, 0.34f)), h = std::min(room, r.range(0.17f, 0.3f));
                    if (t + w > len - 0.05f)
                        break;
                    const glm::vec3 c = along(t + w * 0.5f, d * 0.5f + r.range(0.0f, 0.04f));
                    const glm::vec3 half = alongX ? glm::vec3(w * 0.5f, 0, d * 0.5f) : glm::vec3(d * 0.5f, 0, w * 0.5f);
                    const glm::vec3 card = glm::vec3(0.50f, 0.38f, 0.25f) * r.range(0.75f, 1.05f);
                    solid(mb, c - half, c + half + glm::vec3(0, h, 0), card, Material::Plain, -1);
                    // The packing tape down the middle of the lid.
                    const glm::vec3 tape = alongX ? glm::vec3(0.025f, 0, d * 0.5f) : glm::vec3(d * 0.5f, 0, 0.025f);
                    solid(mb, c - tape + glm::vec3(0, h, 0), c + tape + glm::vec3(0, h + 0.002f, 0), card * 1.25f, Material::Plain, -1);
                    if (h * 2.0f < room && r.chance(0.35f)) {
                        const glm::vec3 c2 = c + glm::vec3(0, h, 0) + side * r.range(-0.03f, 0.03f);
                        solid(mb, c2 - half * 0.92f, c2 + half * 0.92f + glm::vec3(0, h * 0.9f, 0), card * r.range(0.85f, 1.1f), Material::Plain, -1);
                    }
                    t += w + r.range(0.01f, 0.05f);
                } else if (pick < 0.52f && k < 2) {
                    // A sack of something on the low boards, slumped.
                    const float w = r.range(0.3f, 0.42f);
                    if (t + w > len - 0.05f)
                        break;
                    const glm::vec3 c = along(t + w * 0.5f, depth * 0.5f);
                    const glm::vec3 rad = alongX ? glm::vec3(w * 0.5f, 0.11f, depth * 0.42f) : glm::vec3(depth * 0.42f, 0.11f, w * 0.5f);
                    mb.ellipsoid(c + glm::vec3(0, 0.07f, 0), rad, glm::vec3(0.50f, 0.42f, 0.30f) * r.range(0.85f, 1.05f), Material::Plain, 10, 5);
                    mb.ellipsoid(c + glm::vec3(0, 0.15f, 0) + side * (w * 0.32f), rad * glm::vec3(0.35f, 0.6f, 0.6f),
                                 glm::vec3(0.46f, 0.39f, 0.28f), Material::Plain, 8, 4); // the tied neck
                    t += w + 0.03f;
                } else {
                    // A short run of tins, bottles or (now and then) jars.
                    static const char* kCans[] = {"can_tomato", "can_beans", "can_milk", "can_meat"};
                    static const char* kBottles[] = {"bottle_rye", "bottle_gin", "bottle_brandy", "bottle_square", "bottle_green", "bottle_clear"};
                    static const char* kJarsMixed[] = {"jar_pickle", "jar_bean", "jar_corn"};
                    const float sort = r.unit();
                    const bool bottle = sort < 0.4f && room > 0.32f, tin = !bottle && sort < 0.62f, jar = !bottle && !tin && sort < 0.78f;
                    const char* name = bottle ? kBottles[r.range(0, 5)] : tin ? "cracker_tin" : jar ? kJarsMixed[r.range(0, 2)] : kCans[r.range(0, 3)];
                    const float w = bottle ? 0.09f : tin ? 0.31f : jar ? 0.1f : 0.17f;
                    const int count = tin ? 1 : r.range(2, bottle ? 6 : 4);
                    for (int c = 0; c < count && t + w < len - 0.05f; ++c) {
                        const glm::vec3 at = along(t + w * 0.5f, w * 0.5f + r.range(0.02f, std::max(0.03f, depth - w - 0.02f)));
                        if (!prop(mb, name, at, glm::normalize(f + side * r.range(-0.2f, 0.2f))))
                            mb.cylinder(at, w * 0.45f, 0.15f, {0.55f, 0.5f, 0.4f}, Material::Plain, 8);
                        t += w + r.range(0.004f, 0.025f);
                    }
                    // One lying on its side, now and then.
                    if (!tin && r.chance(0.15f) && t + 0.25f < len - 0.05f) {
                        const glm::vec3 at = along(t + 0.12f, 0.06f);
                        cylinderAlong(mb, at + glm::vec3(0, 0.035f, 0) - side * 0.1f, at + glm::vec3(0, 0.035f, 0) + side * 0.1f, 0.035f,
                                      {0.45f, 0.30f, 0.14f}, Material::Plain, 8);
                        t += 0.25f;
                    }
                    t += r.range(0.03f, 0.1f);
                }
            }
            continue;
        }
        float t = 0.07f;
        while (t < len - 0.1f) {
            std::string name;
            float w = 0.0f, deep = 0.0f;
            int count = 1;
            if (jars) {
                name = kJars[r.range(0, 7)];
                w = 0.095f, deep = 0.1f, count = r.range(2, 6);
            } else {
                const float pick = r.range(0.0f, 1.0f);
                if (pick < 0.55f)
                    name = kCans[r.range(0, 3)], w = 0.165f, deep = 0.17f, count = r.range(2, 5);
                else if (pick < 0.8f)
                    name = "cracker_tin", w = 0.31f, deep = 0.31f, count = r.range(1, 2);
                else
                    name = "med_carton", w = 0.47f, deep = 0.32f, count = 1;
            }
            if (deep > depth - 0.02f)
                break;
            for (int c = 0; c < count && t + w < len - 0.04f; ++c) {
                if (!r.chance(0.08f)) {
                    // Set back from the board's front edge a little, each one turned a touch.
                    const float back = (depth - deep) * r.range(0.25f, 0.6f) + deep * 0.5f;
                    glm::vec3 at = (alongX ? glm::vec3(lo.x + t + w * 0.5f, y, 0.0f) : glm::vec3(0.0f, y, lo.z + t + w * 0.5f));
                    const glm::vec3 front = alongX ? glm::vec3(0, 0, facing.z) : glm::vec3(facing.x, 0, 0);
                    if (alongX)
                        at.z = mid.z + (depth * 0.5f - back) * (front.z > 0 ? 1.0f : -1.0f);
                    else
                        at.x = mid.x + (depth * 0.5f - back) * (front.x > 0 ? 1.0f : -1.0f);
                    const float twist = r.range(-0.25f, 0.25f);
                    const glm::vec3 f = glm::normalize(front + run * twist);
                    if (!prop(mb, name, at, f))
                        mb.cylinder(at, w * 0.45f, 0.15f, {0.55f, 0.5f, 0.4f}, Material::Plain, 8); // (no kit: a stand-in)
                    // A second can on top, now and then.
                    if (name.rfind("can_", 0) == 0 && r.chance(0.35f))
                        prop(mb, kCans[r.range(0, 3)], at + glm::vec3(0, 0.18f, 0), f);
                }
                t += w + r.range(0.004f, 0.02f);
            }
            t += r.range(0.02f, 0.08f);
        }
    }
}

// A steel bunk: posts and `tiers` mattresses, its long side along x from lo.
void bunk(MeshBuilder& mb, glm::vec3 lo, float length, float depth, int tiers, uint64_t seed)
{
    Random r(seed);
    const float top = lo.y + 0.35f + 0.85f * float(tiers - 1) + 0.25f;
    for (float x : {lo.x, lo.x + length - 0.05f})
        for (float z : {lo.z, lo.z + depth - 0.05f})
            solid(mb, {x, lo.y, z}, {x + 0.05f, top, z + 0.05f}, kSteel);
    for (int t = 0; t < tiers; ++t) {
        const float y = lo.y + 0.35f + 0.85f * float(t);
        solid(mb, {lo.x, y - 0.05f, lo.z}, {lo.x + length, y, lo.z + depth}, kSteel);
        solid(mb, {lo.x + 0.04f, y, lo.z + 0.04f}, {lo.x + length - 0.04f, y + 0.11f, lo.z + depth - 0.04f}, {0.62f, 0.60f, 0.52f});
        // A wool blanket folded at the foot, a pillow at the head.
        static const glm::vec3 kBlanket[] = {{0.33f, 0.36f, 0.26f}, {0.45f, 0.18f, 0.15f}, {0.25f, 0.27f, 0.33f}};
        solid(mb, {lo.x + length - 0.55f, y + 0.11f, lo.z + 0.05f}, {lo.x + length - 0.08f, y + 0.18f, lo.z + depth - 0.05f},
              kBlanket[r.range(0, 2)]);
        solid(mb, {lo.x + 0.08f, y + 0.11f, lo.z + 0.15f}, {lo.x + 0.45f, y + 0.2f, lo.z + depth - 0.15f}, {0.80f, 0.79f, 0.74f});
    }
}

// A fluorescent fitting's housing (the tube's glow is glowMesh's).
void tubeFitting(MeshBuilder& mb, const Lamp& l)
{
    const glm::vec3 h = l.lineHalf;
    const glm::vec3 across = std::abs(h.x) > std::abs(h.z) ? glm::vec3(0, 0, 0.09f) : glm::vec3(0.09f, 0, 0);
    // The housing (a white steel channel) above the tubes, the end caps that hold them, the hanger rods.
    // (Grey enamel, not white: against it the lit tubes read as light, not as more white paint.)
    solid(mb, l.at - h - across + glm::vec3(0, 0.03f, 0), l.at + h + across + glm::vec3(0, 0.09f, 0), {0.42f, 0.43f, 0.41f});
    const glm::vec3 dir = glm::normalize(h);
    for (float e : {-1.0f, 1.0f}) {
        const glm::vec3 c = l.at + h * e;
        solid(mb, c - across * 0.8f - dir * 0.02f + glm::vec3(0, -0.03f, 0), c + across * 0.8f + dir * 0.02f + glm::vec3(0, 0.03f, 0),
              {0.36f, 0.37f, 0.35f});
        cylinderAlong(mb, l.at + h * e * 0.7f + glm::vec3(0, 0.09f, 0), l.at + h * e * 0.7f + glm::vec3(0, 0.4f, 0), 0.006f, kSteel,
                      Material::Plain, 4);
    }
}


} // namespace sandbox::underground::build
