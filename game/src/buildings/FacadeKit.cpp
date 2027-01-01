#include "buildings/FacadeKit.h"

#include <redline/Log.h>
#include <redline/Textures.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <memory>
#include <unordered_map>
#include <mutex>
#include <string>
#include <vector>

namespace sandbox::buildings {

namespace {

enum Part : uint8_t {
    Trim = 0, Brick = 1, Iron = 2, Frame = 3, Dark = 4, Galv = 5, Wood = 6, Glass = 7,
    Canvas = 8, SignBoard = 9, Letter = 10, Canvas2 = 11, Safety = 12
};

struct KitVertex {
    glm::vec3 p, n;
    glm::vec2 uv, ex;
    uint8_t part;
    float shade;
};

struct Piece {
    std::string name;
    float designWidth = 0.0f, cap = 0.0f, centreHalf = 0.0f, designHeight = 0.0f, capY = 0.0f, designDepth = 0.0f;
    float xMin = 0.0f, xMax = 0.0f, yMax = 0.0f, zMax = 0.0f;
    bool glass = false; // has window panes (what windowPanes keeps)
    std::vector<std::array<glm::vec3, 4>> panes; // its windows' glazed areas (findPanes), as modelled
    std::vector<KitVertex> verts;
    std::vector<uint32_t> indices;
};

// The pieces' windows as the destruction and fire code sees them (windowPanes): one rectangle per window. A sash's
// lites (and a double-hung's two sashes, a few cm apart) are separate panes in the model; here those that lie in one
// plane, near enough (a muntin or meeting rail between), are joined into the window's whole glazed area. Corners in
// the order windowPanes reads them: bottom left, bottom right, top right, top left, seen from outside.
void findPanes(Piece& p)
{
    struct Rect { float x0, x1, y0, y1, z; };
    std::vector<Rect> rects;
    std::vector<uint32_t> up(p.verts.size());
    for (uint32_t i = 0; i < uint32_t(up.size()); ++i)
        up[i] = i;
    auto root = [&](uint32_t i) {
        while (up[i] != i)
            i = up[i] = up[up[i]];
        return i;
    };
    for (size_t i = 0; i + 2 < p.indices.size(); i += 3) {
        const uint32_t a = p.indices[i], b = p.indices[i + 1], c = p.indices[i + 2];
        if (p.verts[a].part != Glass || p.verts[b].part != Glass || p.verts[c].part != Glass)
            continue;
        up[root(b)] = root(a);
        up[root(c)] = root(a);
    }
    std::unordered_map<uint32_t, Rect> byRoot;
    for (uint32_t i = 0; i < uint32_t(p.verts.size()); ++i) {
        const KitVertex& v = p.verts[i];
        if (v.part != Glass || std::abs(v.n.z) < 0.9f) // (panes facing out of the wall only)
            continue;
        auto [it, fresh] = byRoot.try_emplace(root(i), Rect{v.p.x, v.p.x, v.p.y, v.p.y, v.p.z});
        Rect& r = it->second;
        r.x0 = std::min(r.x0, v.p.x), r.x1 = std::max(r.x1, v.p.x);
        r.y0 = std::min(r.y0, v.p.y), r.y1 = std::max(r.y1, v.p.y);
    }
    for (const auto& kv : byRoot)
        if (kv.second.x1 - kv.second.x0 > 0.02f && kv.second.y1 - kv.second.y0 > 0.02f)
            rects.push_back(kv.second);
    // Join neighbours until nothing changes.
    for (bool joined = true; joined;) {
        joined = false;
        for (size_t i = 0; i < rects.size() && !joined; ++i)
            for (size_t k = i + 1; k < rects.size() && !joined; ++k) {
                Rect& a = rects[i];
                const Rect& b = rects[k];
                const float gx = std::max(a.x0, b.x0) - std::min(a.x1, b.x1), gy = std::max(a.y0, b.y0) - std::min(a.y1, b.y1);
                if (std::abs(a.z - b.z) > 0.12f || gx > 0.2f || gy > 0.2f)
                    continue;
                a = {std::min(a.x0, b.x0), std::max(a.x1, b.x1), std::min(a.y0, b.y0), std::max(a.y1, b.y1), std::max(a.z, b.z)};
                rects.erase(rects.begin() + std::ptrdiff_t(k));
                joined = true;
            }
    }
    for (const Rect& r : rects)
        p.panes.push_back({glm::vec3(r.x0, r.y0, r.z), glm::vec3(r.x1, r.y0, r.z), glm::vec3(r.x1, r.y1, r.z), glm::vec3(r.x0, r.y1, r.z)});
}

const char* const kNames[int(KitPiece::Count)] = {
    "cornice_metal", "cornice_metal_end", "cornice_stone", "coping", "belt", "sill",
    "arch2_10", "arch2_13", "arch2_18", "arch2_24", "arch3_18", "arch3_24",
    "lintel_keystone", "window_cap", "fe_landing", "fe_stair_r", "fe_stair_l", "fe_ladder",
    "bay_dh_arch", "bay_dh_arch3_22", "bay_dh_lintel", "bay_dh_cap", "bay_dh_soldier", "bay_dh_arch_ac",
    "bay_dh_soldier_ac", "bay_chicago", "bay_steel", "gf_dh_lintel", "gf_entry", "sf_display", "sf_pier", "sf_entry",
    "wall_floor", "wall_ground", "frieze", "frieze_plain", "parapet", "roof_deck", "rtu", "condenser", "exhaust_fan",
    "vent_stack", "gooseneck", "roof_hatch", "chimney", "sat_dish", "skylight", "stair_bulkhead", "water_tank",
    "downspout", "sf_shutter", "sf_awning", "plinth", "quoin", "wall_ground_rustic", "gf_garage", "gf_loading"};

struct Kit {
    bool ok = false;
    Piece pieces[int(KitPiece::Count)];
    Piece glyphs[128]; // channel letters by character (glyph_<hex>), empty where the kit has none
    int glyphCount = 0;
};

Kit g_kit;
std::once_flag g_once;

template <typename T>
bool readValue(const std::vector<uint8_t>& b, size_t& at, T& v)
{
    if (at + sizeof(T) > b.size())
        return false;
    std::memcpy(&v, b.data() + at, sizeof(T));
    at += sizeof(T);
    return true;
}

void load()
{
    const std::string path = redline::assetPath("buildings/facade_kit.rfk");
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) {
        redline::log::warn("Facade kit: " + path + " not found, old procedural faces");
        return;
    }
    std::vector<uint8_t> b;
    uint8_t buf[65536];
    for (size_t n; (n = std::fread(buf, 1, sizeof(buf), f)) > 0;)
        b.insert(b.end(), buf, buf + n);
    std::fclose(f);
    size_t at = 4;
    uint32_t count = 0;
    if (b.size() < 8 || std::memcmp(b.data(), "RFK2", 4) != 0 || !readValue(b, at, count)) {
        redline::log::warn("Facade kit: " + path + " is not a kit file (RFK2)");
        return;
    }
    int found = 0;
    for (uint32_t i = 0; i < count; ++i) {
        uint8_t len = 0;
        if (!readValue(b, at, len) || at + len > b.size())
            return;
        Piece p;
        p.name.assign(reinterpret_cast<const char*>(b.data() + at), len);
        at += len;
        uint32_t nv = 0, ni = 0;
        if (!readValue(b, at, p.designWidth) || !readValue(b, at, p.cap) || !readValue(b, at, p.centreHalf) ||
            !readValue(b, at, p.designHeight) || !readValue(b, at, p.capY) || !readValue(b, at, p.designDepth) ||
            !readValue(b, at, nv) || !readValue(b, at, ni))
            return;
        p.verts.resize(nv);
        p.xMin = 1e9f, p.xMax = -1e9f;
        for (KitVertex& v : p.verts) {
            float q[10];
            uint8_t part = 0, shade = 0;
            for (float& x : q)
                if (!readValue(b, at, x))
                    return;
            if (!readValue(b, at, part) || !readValue(b, at, shade))
                return;
            v.p = {q[0], q[1], q[2]};
            v.n = {q[3], q[4], q[5]};
            v.uv = {q[6], q[7]};
            v.ex = {q[8], q[9]};
            v.part = part;
            p.glass = p.glass || part == Glass;
            v.shade = float(shade) / 255.0f * 1.25f;
            p.xMin = std::min(p.xMin, v.p.x);
            p.xMax = std::max(p.xMax, v.p.x);
            p.yMax = std::max(p.yMax, v.p.y);
            p.zMax = std::max(p.zMax, v.p.z);
        }
        p.indices.resize(ni);
        for (uint32_t& x : p.indices)
            if (!readValue(b, at, x) || x >= nv)
                return;
        if (p.glass)
            findPanes(p);
        if (p.name.rfind("glyph_", 0) == 0) {
            const int c = int(std::strtol(p.name.c_str() + 6, nullptr, 16));
            if (c > 32 && c < 128) {
                g_kit.glyphs[c] = std::move(p);
                ++g_kit.glyphCount;
            }
            continue;
        }
        for (int k = 0; k < int(KitPiece::Count); ++k)
            if (p.name == kNames[k]) {
                g_kit.pieces[k] = std::move(p);
                ++found;
                break;
            }
    }
    g_kit.ok = found == int(KitPiece::Count);
    redline::log::info("Facade kit: " + std::to_string(found) + " of " + std::to_string(int(KitPiece::Count)) + " pieces, " +
                       std::to_string(g_kit.glyphCount) + " letters");
}

const Piece* piece(KitPiece k)
{
    if (!facadeKitReady())
        return nullptr;
    return &g_kit.pieces[int(k)];
}

// Fits a coordinate centred on 0 (x) to a new width: caps at both ends and the middle keep their size.
float fitCentred(float x, float design, float cap, float centreHalf, float width, float& stretch)
{
    stretch = 1.0f;
    if (width <= 0.0f || design <= 0.0f)
        return x;
    const float halfD = design * 0.5f, halfW = width * 0.5f;
    const float a = std::abs(x), s = x < 0.0f ? -1.0f : 1.0f;
    if (cap <= 0.0f && centreHalf <= 0.0f) {
        stretch = width / design;
        return x * stretch;
    }
    if (a <= centreHalf)
        return x;
    const float innerD = halfD - cap, innerW = std::max(halfW - cap, centreHalf + 0.01f);
    if (a >= innerD)
        return s * (innerW + (a - innerD));
    const float span = innerD - centreHalf;
    stretch = span > 1e-4f ? (innerW - centreHalf) / span : 1.0f;
    return s * (centreHalf + (a - centreHalf) * stretch);
}

// Fits a coordinate from 0 up (y) to a new height: capY at the bottom and top keep their size.
float fitUp(float y, float design, float cap, float height, float& stretch)
{
    stretch = 1.0f;
    if (height <= 0.0f || design <= 0.0f)
        return y;
    if (cap <= 0.0f) {
        stretch = height / design;
        return y * stretch;
    }
    if (y <= cap)
        return y;
    if (y >= design - cap)
        return height - (design - y);
    const float span = design - 2.0f * cap;
    stretch = span > 1e-4f ? std::max(height - 2.0f * cap, 0.0f) / span : 1.0f;
    return cap + (y - cap) * stretch;
}

} // namespace

bool facadeKitReady()
{
    std::call_once(g_once, load);
    return g_kit.ok;
}

bool facadeKitOn()
{
    static const bool off = [] {
        const char* e = std::getenv("REDLINE_FACADE_KIT");
        return e && e[0] == '0';
    }();
    return !off && facadeKitReady();
}

float kitWidth(KitPiece k)
{
    const Piece* p = piece(k);
    return p ? (p->designWidth > 0.0f ? p->designWidth : p->xMax - p->xMin) : 1.0f;
}

float kitHeight(KitPiece k)
{
    const Piece* p = piece(k);
    return p ? (p->designHeight > 0.0f ? p->designHeight : p->yMax) : 1.0f;
}

size_t kitTriangles(KitPiece k)
{
    const Piece* p = piece(k);
    return p ? p->indices.size() / 3 : 0;
}

KitPiece archFor(float width, int rings)
{
    if (rings >= 3)
        return width < 2.1f ? KitPiece::Arch3_18 : KitPiece::Arch3_24;
    if (width < 1.15f)
        return KitPiece::Arch2_10;
    if (width < 1.55f)
        return KitPiece::Arch2_13;
    return width < 2.1f ? KitPiece::Arch2_18 : KitPiece::Arch2_24;
}

// windowPanes builds a lot's building only for its panes (a blast walking through hundreds of lots): the kit then
// writes nothing but its glass.
thread_local bool t_panesOnly = false;

void setKitPanesOnly(bool on)
{
    t_panesOnly = on;
}

static void writePiece(redline::MeshBuilder& mb, const Piece* p, const glm::vec3& origin, const glm::vec3& right, const glm::vec3& out,
                float width, const KitPaint& paint, const KitMitre& mitre, float height, float depth)
{
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const auto base = uint32_t(mb.vertexCount());
    std::vector<uint32_t> remap(p->verts.size(), UINT32_MAX);
    const float zScale = depth > 0.0f && p->designDepth > 0.0f ? depth / p->designDepth : 1.0f;
    if (t_panesOnly) {
        // Only the windows, each its four corners in a row (what windowPanes keeps).
        for (const auto& q : p->panes) {
            const auto b0 = uint32_t(mb.vertexCount());
            for (const glm::vec3& c : q) {
                float sx = 1.0f, sy = 1.0f;
                float x = fitCentred(c.x, p->designWidth, p->cap, p->centreHalf, width, sx);
                x = std::clamp(x, mitre.xMin - c.z, mitre.xMax + c.z);
                const float y = fitUp(c.y, p->designHeight, p->capY, height, sy);
                redline::Vertex o{};
                o.position = origin + right * x + up * y + out * (c.z * zScale);
                o.normal = out;
                o.material = float(redline::Material::Window);
                o.layer = -1.0f;
                mb.vertex(o);
            }
            mb.data().indices.insert(mb.data().indices.end(), {b0, b0 + 1, b0 + 2, b0, b0 + 2, b0 + 3});
        }
        return;
    }
    uint32_t written = 0;
    for (size_t i = 0; i < p->verts.size(); ++i) {
        const KitVertex& v = p->verts[i];
        if (v.part == Glass && !paint.glass)
            continue;
        float sx = 1.0f, sy = 1.0f;
        float x = fitCentred(v.p.x, p->designWidth, p->cap, p->centreHalf, width, sx);
        x = std::clamp(x, mitre.xMin - v.p.z, mitre.xMax + v.p.z);
        const float y = fitUp(v.p.y, p->designHeight, p->capY, height, sy);
        const float z = v.p.z * zScale;
        glm::vec3 n = glm::normalize(glm::vec3{v.n.x / sx, v.n.y / sy, v.n.z / zScale});
        redline::Vertex o{};
        o.position = origin + right * x + up * y + out * z;
        o.normal = glm::normalize(right * n.x + up * n.y + out * n.z);
        o.material = float(redline::Material::Plain);
        int tex = -1;
        glm::vec3 c{1.0f};
        switch (v.part) {
        case Brick: tex = paint.brickTexture; c = paint.brick; break;
        case Iron: tex = paint.ironTexture; c = paint.iron; break;
        case Frame: c = paint.frame; break;
        case Dark: c = paint.dark; break;
        case Galv: tex = paint.metalTexture; c = paint.metal; break;
        case Wood: tex = paint.woodTexture; c = paint.wood; break;
        case Canvas: c = paint.canvas; break;
        case Canvas2: c = paint.canvas2; break;
        case SignBoard: c = paint.signBoard; break;
        case Letter: c = paint.letters; break;
        case Safety: c = paint.safety; break;
        case Glass: break;
        default: tex = paint.trimTexture; c = paint.trim; break;
        }
        if (v.part == Glass) {
            // The room shader: colour = (room code, pane width / 4 m, height / 4 m), uv 0..1 over the pane.
            o.material = float(redline::Material::Window);
            o.color = {paint.room, v.ex.x * sx, v.ex.y * sy};
            o.uv = v.uv;
            o.layer = -1.0f;
        } else if (v.part == Letter) {
            o.material = float(redline::Material::Sign); // lit from inside after dark
            o.color = c * std::min(v.shade, 1.0f);
            o.uv = glm::vec2(0.0f);
            o.layer = -1.0f;
        } else {
            o.color = c * v.shade;
            o.uv = redline::MeshBuilder::planarUV(o.position, o.normal) + mb.textureOffset;
            o.layer = float(tex);
        }
        remap[i] = base + written++;
        mb.vertex(o);
    }
    auto& idx = mb.data().indices;
    idx.reserve(idx.size() + p->indices.size());
    const auto& vs = mb.data().vertices;
    for (size_t i = 0; i + 2 < p->indices.size(); i += 3) {
        const uint32_t a = remap[p->indices[i]], b = remap[p->indices[i + 1]], c = remap[p->indices[i + 2]];
        if (a == UINT32_MAX || b == UINT32_MAX || c == UINT32_MAX)
            continue;
        // Mitred-away triangles collapse to nothing: skip them.
        if (glm::length(glm::cross(vs[b].position - vs[a].position, vs[c].position - vs[a].position)) < 1e-7f)
            continue;
        idx.insert(idx.end(), {a, b, c});
    }
}

namespace {

// The shared variants (KitMode::Record).
struct Variants {
    std::mutex lock;
    std::unordered_map<std::string, uint32_t> ids;
    std::deque<std::unique_ptr<redline::MeshData>> data;
    size_t triangles = 0, bytes = 0;
    size_t perPiece[int(KitPiece::Count)] = {};
};
Variants& variants()
{
    static Variants v;
    return v;
}
thread_local std::vector<KitPlacement>* t_sink = nullptr;
thread_local redline::MeshBuilder* t_chunkMb = nullptr;
struct DeferredPiece {
    size_t placement;
    const Piece* piece;
    glm::vec3 origin, right, out;
    float width, height, depth;
    KitPaint paint;
    KitMitre mitre;
    glm::vec2 textureOffset;
};
thread_local std::vector<DeferredPiece> t_deferred;

void keyInt(std::string& key, float v, float step)
{
    const auto q = int32_t(std::lround(std::clamp(v, -1.0e6f, 1.0e6f) / step));
    key.append(reinterpret_cast<const char*>(&q), sizeof(q));
}
float quant(float v, float step) { return float(std::lround(v / step)) * step; }

} // namespace

void setKitRecord(std::vector<KitPlacement>* sink) { t_sink = sink; }
void setKitChunkBuilder(redline::MeshBuilder* chunk)
{
    t_chunkMb = chunk;
    t_deferred.clear();
}
std::vector<KitPlacement>* kitRecordSink() { return t_sink; }

size_t kitVariantCount()
{
    Variants& v = variants();
    std::lock_guard<std::mutex> g(v.lock);
    return v.data.size();
}

const redline::MeshData* kitVariantData(uint32_t id)
{
    Variants& v = variants();
    std::lock_guard<std::mutex> g(v.lock);
    return id < v.data.size() ? v.data[id].get() : nullptr;
}

void releaseKitVariantData(uint32_t id)
{
    Variants& v = variants();
    std::lock_guard<std::mutex> g(v.lock);
    if (id < v.data.size() && v.data[id]) {
        // Keep the (empty) record: ids stay valid, the vertices go.
        v.data[id]->vertices = {};
        v.data[id]->indices = {};
    }
}

KitVariantStats kitVariantStats()
{
    Variants& v = variants();
    std::lock_guard<std::mutex> g(v.lock);
    KitVariantStats st{v.data.size(), v.triangles, v.bytes, {}};
    for (int i = 0; i < int(KitPiece::Count); ++i)
        if (v.perPiece[i])
            st.byPiece += std::string(kNames[i]) + " " + std::to_string(v.perPiece[i]) + ", ";
    return st;
}

static void placeAny(redline::MeshBuilder& mb, const Piece* p, int k, const glm::vec3& origin, const glm::vec3& right,
                     const glm::vec3& out, float width, const KitPaint& paint, const KitMitre& mitre, float height, float depth);

void placeKit(redline::MeshBuilder& mb, KitPiece k, const glm::vec3& origin, const glm::vec3& right, const glm::vec3& out,
              float width, const KitPaint& paint, const KitMitre& mitre, float height, float depth)
{
    const Piece* p = piece(k);
    if (!p || p->verts.empty())
        return;
    placeAny(mb, p, int(k), origin, right, out, width, paint, mitre, height, depth);
}

bool kitLetters(redline::MeshBuilder& mb, const char* text, const glm::vec3& centre, const glm::vec3& right,
                const glm::vec3& out, float height, float maxWidth, const KitPaint& paint)
{
    if (t_panesOnly)
        return true; // (no glass in a letter)
    if (!facadeKitReady() || g_kit.glyphCount == 0 || !text || !*text)
        return false;
    const float gap = 0.08f, space = 0.3f; // in cap heights
    float total = 0.0f;
    int n = 0;
    for (const char* c = text; *c; ++c) {
        const int ch = int(static_cast<unsigned char>(*c));
        if (ch == ' ') {
            total += space;
            continue;
        }
        if (ch < 128 && !g_kit.glyphs[ch].verts.empty()) {
            total += g_kit.glyphs[ch].designWidth + (n++ ? gap : 0.0f);
        }
    }
    if (n == 0 || total <= 0.0f)
        return false;
    const float h = std::min(height, maxWidth / total);
    float x = -total * h * 0.5f;
    bool first = true;
    for (const char* c = text; *c; ++c) {
        const int ch = int(static_cast<unsigned char>(*c));
        if (ch == ' ') {
            x += space * h;
            continue;
        }
        if (ch >= 128 || g_kit.glyphs[ch].verts.empty())
            continue;
        const Piece& g = g_kit.glyphs[ch];
        if (!first)
            x += gap * h;
        first = false;
        const float w = g.designWidth * h;
        placeAny(mb, &g, 128 + ch, centre + right * (x + w * 0.5f) - glm::vec3(0.0f, h * 0.5f, 0.0f), right, out, w, paint, {},
                 h, std::min(h, 0.6f) * 0.05f);
        x += w;
    }
    return true;
}

static void placeAny(redline::MeshBuilder& mb, const Piece* p, int k, const glm::vec3& origin, const glm::vec3& right,
                     const glm::vec3& out, float width, const KitPaint& paint, const KitMitre& mitre, float height, float depth)
{
    if (t_panesOnly) { // (windowPanes: only the panes, written in place)
        if (!p->panes.empty() && paint.glass)
            writePiece(mb, p, origin, right, out, width, paint, mitre, height, depth);
        return;
    }
    if (!t_sink || p->indices.size() <= 12) {
        // (a piece of a face or two costs less written in place than as a copy: it's nearly always a size of its own)
        writePiece(mb, p, origin, right, out, width, paint, mitre, height, depth);
        return;
    }
    // Sizes to 2 mm (the gap that leaves is hidden in the pieces' overlaps), directions to 1/1000.
    constexpr float kSize = 0.002f, kDir = 0.001f;
    const float w = width > 0.0f ? quant(width, kSize) : 0.0f, h = height > 0.0f ? quant(height, kSize) : 0.0f;
    const float d = depth > 0.0f ? quant(depth, kSize) : 0.0f;
    // A mitre that clips nothing of this piece is no mitre (otherwise every repeat of a run would be
    // its own variant): the piece reaches about half its fitted width past its ears, plus its depth.
    const float ears = std::max(std::abs(p->xMin), std::abs(p->xMax)) - (p->designWidth > 0.0f ? p->designWidth * 0.5f : 0.0f);
    const float reach = (w > 0.0f ? w * 0.5f + std::max(ears, 0.0f) : std::max(std::abs(p->xMin), std::abs(p->xMax))) + p->zMax + 0.02f;
    const KitMitre m{mitre.xMin < -reach ? -1e9f : quant(mitre.xMin, kSize), mitre.xMax > reach ? 1e9f : quant(mitre.xMax, kSize)};
    const glm::vec3 r = glm::normalize(glm::vec3(quant(right.x, kDir), quant(right.y, kDir), quant(right.z, kDir)));
    const glm::vec3 o = glm::normalize(glm::vec3(quant(out.x, kDir), quant(out.y, kDir), quant(out.z, kDir)));
    const glm::vec2 tex(quant(mb.textureOffset.x, kDir), quant(mb.textureOffset.y, kDir));
    std::string key;
    key.reserve(128);
    key.append(reinterpret_cast<const char*>(&k), sizeof(k));
    for (float v : {w, h, d, std::max(m.xMin, -999.0f), std::min(m.xMax, 999.0f)})
        keyInt(key, v, kSize);
    for (float v : {r.x, r.y, r.z, o.x, o.y, o.z, tex.x, tex.y})
        keyInt(key, v, kDir);
    for (int t : {paint.trimTexture, paint.brickTexture, paint.ironTexture, paint.metalTexture, paint.woodTexture, int(paint.glass)})
        key.append(reinterpret_cast<const char*>(&t), sizeof(t));
    // Colours to 1/64 (buildings' random tints then share copies across a street; a step that small doesn't show).
    // The glass's room seed goes with the copy (MeshInstance params.x, see KitField), not the variant.
    KitPaint shared = paint;
    constexpr float kTint = 1.0f / 64.0f;
    for (glm::vec3* c : {&shared.trim, &shared.brick, &shared.iron, &shared.frame, &shared.dark, &shared.metal, &shared.wood,
                         &shared.canvas, &shared.canvas2, &shared.signBoard, &shared.letters, &shared.safety})
        for (int i = 0; i < 3; ++i) {
            (*c)[i] = quant((*c)[i], kTint);
            keyInt(key, (*c)[i], kTint);
        }
    const float roomSeed = paint.room - std::floor(paint.room);
    shared.room = std::floor(paint.room) + 0.5f;
    keyInt(key, shared.room, 1.0f / 256.0f);
    Variants& vs = variants();
    uint32_t id = 0;
    {
        std::lock_guard<std::mutex> g(vs.lock);
        auto it = vs.ids.find(key);
        if (it != vs.ids.end())
            id = it->second;
        else
            id = UINT32_MAX;
    }
    if (id == UINT32_MAX) {
        // Built outside the lock (another thread may make the same one: the first in wins).
        redline::MeshBuilder local;
        local.textureOffset = tex;
        writePiece(local, p, glm::vec3(0.0f), r, o, w, shared, m, h, d);
        auto data = std::make_unique<redline::MeshData>(std::move(local.data()));
        std::lock_guard<std::mutex> g(vs.lock);
        auto [it, added] = vs.ids.emplace(key, uint32_t(vs.data.size()));
        if (added) {
            vs.triangles += data->indices.size() / 3;
            vs.bytes += data->vertices.size() * sizeof(redline::Vertex) + data->indices.size() * 4;
            vs.data.push_back(std::move(data));
            if (k < int(KitPiece::Count))
                ++vs.perPiece[k];
        }
        id = it->second;
    }
    if (&mb == t_chunkMb)
        t_deferred.push_back({t_sink->size(), p, origin, right, out, width, height, depth, paint, mitre, mb.textureOffset});
    t_sink->push_back({id, origin, roomSeed, paint.roomGlow});
}

void finishKitChunk(std::vector<KitPlacement>& placements)
{
    redline::MeshBuilder* mb = t_chunkMb;
    t_chunkMb = nullptr;
    if (!mb || t_deferred.empty()) {
        t_deferred.clear();
        return;
    }
    std::unordered_map<uint32_t, int> uses;
    for (const KitPlacement& pl : placements)
        ++uses[pl.variant];
    std::vector<char> drop(placements.size(), 0);
    const glm::vec2 keepOffset = mb->textureOffset;
    for (const DeferredPiece& d : t_deferred) {
        if (d.placement >= placements.size() || uses[placements[d.placement].variant] >= kKitMinCopies)
            continue;
        mb->textureOffset = d.textureOffset;
        writePiece(*mb, d.piece, d.origin, d.right, d.out, d.width, d.paint, d.mitre, d.height, d.depth);
        drop[d.placement] = 1;
    }
    mb->textureOffset = keepOffset;
    t_deferred.clear();
    size_t n = 0;
    for (size_t i = 0; i < placements.size(); ++i)
        if (!drop[i])
            placements[n++] = placements[i];
    placements.resize(n);
}

void kitRun(redline::MeshBuilder& mb, KitPiece k, const glm::vec3& origin, const glm::vec3& right, const glm::vec3& out,
            float length, const KitPaint& paint, bool mitreEnds, float missing, uint64_t gapSeed, float height)
{
    const Piece* p = piece(k);
    if (!p || length <= 0.05f)
        return;
    const float reach = mitreEnds ? p->zMax + 0.05f : 0.0f;
    const float from = -reach, to = length + reach;
    const float design = p->designWidth > 0.0f ? p->designWidth : 1.0f;
    const int n = std::max(1, int(std::round((to - from) / design)));
    const float w = (to - from) / float(n);
    KitMitre m;
    if (mitreEnds) {
        m.xMin = 0.0f;
        m.xMax = length;
    }
    for (int i = 0; i < n; ++i) {
        if (missing > 0.0f && i > 0 && i + 1 < n) {
            uint64_t h = gapSeed ^ (uint64_t(i) * 0x9E3779B97F4A7C15ull);
            h ^= h >> 31;
            h *= 0xBF58476D1CE4E5B9ull;
            h ^= h >> 29;
            if (float(h >> 40) / float(1ull << 24) < missing)
                continue;
        }
        const float c = from + w * (float(i) + 0.5f);
        KitMitre local{m.xMin - c, m.xMax - c};
        placeKit(mb, k, origin + right * c, right, out, w, paint, local, height);
    }
}

} // namespace sandbox::buildings
