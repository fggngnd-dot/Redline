#include "trees/Impostors.h"

#include "trees/TreeField.h"
#include "Surfaces.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <thread>
#include <cmath>
#include <glm/geometric.hpp>
#include <redline/Log.h>

namespace sandbox::trees {

using redline::Material;
using redline::MeshBuilder;
using redline::MeshData;
using redline::TextureLayerDesc;
using redline::Vertex;

namespace {

// The atlas: 21 x 10 cells of 48 x 100 pixels (taller than wide, like most
// trees), one per species x variant x view: 16 x 4 x 3 = 192.
constexpr int kAtlasSize = 1024; // one look's quarter of the sheet
constexpr int kSheet = kAtlasSize * 2;  // the texture: 2 x 2 looks
constexpr int kCellW = 38, kCellH = 80; // 26 x 12 cells: 26 species x 4 trees x 3 views
constexpr int kCols = kAtlasSize / kCellW;
constexpr int kSuper = 2; // drawn at 2 x 2 samples a pixel, then averaged
constexpr int kTrees = kSpecies * kVariants;
static_assert(kTrees * kImpostorViews <= kCols * (kAtlasSize / kCellH), "the impostor atlas is too small");

int cellIndex(int tree, int view) { return tree * kImpostorViews + view; }
glm::ivec2 cellOrigin(int cell) { return {(cell % kCols) * kCellW, (cell / kCols) * kCellH}; }

// How big each prepared tree is: half its width (round the trunk, any
// direction) and its height. The cards are that size; the tree's picture
// is drawn to fill the cell with the same proportions.
struct Extent {
    float halfWidth = 1.0f, top = 1.0f, bottom = 0.0f;
};

const std::array<Extent, kTrees>& extents()
{
    static const std::array<Extent, kTrees> table = [] {
        std::array<Extent, kTrees> t{};
        for (int s = 0; s < kSpecies; ++s)
            for (int v = 0; v < kVariants; ++v) {
                const MeshData d = buildTree(Species(s), v, 0, Season::Summer);
                Extent e;
                e.halfWidth = 0.5f;
                e.top = 1.0f;
                e.bottom = 0.0f;
                for (const Vertex& x : d.vertices) {
                    e.halfWidth = std::max({e.halfWidth, std::abs(x.position.x), std::abs(x.position.z)});
                    e.top = std::max(e.top, x.position.y);
                    e.bottom = std::min(e.bottom, x.position.y);
                }
                e.halfWidth *= 1.02f;
                e.top += 0.1f;
                t[size_t(s * kVariants + v)] = e;
            }
        return t;
    }();
    return table;
}

// The part of a cell the picture fills (pixels from the cell's corner): the
// tree's width x height, scaled to fit, standing on the cell's bottom edge.
struct Fit {
    float scale; // pixels a metre
    float x0, y0, w, h;
};

Fit fitIn(const Extent& e)
{
    const float W = e.halfWidth * 2.0f, H = e.top - e.bottom;
    const float scale = std::min(float(kCellW - 2) / W, float(kCellH - 2) / H);
    Fit f{};
    f.scale = scale;
    f.w = W * scale;
    f.h = H * scale;
    f.x0 = (float(kCellW) - f.w) * 0.5f;
    f.y0 = float(kCellH) - 1.0f - f.h;
    return f;
}

// The view directions: the card for view k faces along `facing`, its picture's
// right is `right`.
glm::vec3 viewFacing(int view)
{
    const float a = 3.14159265f / float(kImpostorViews) * float(view);
    return {std::cos(a), 0.0f, std::sin(a)};
}
glm::vec3 viewRight(int view)
{
    const glm::vec3 f = viewFacing(view);
    return {-f.z, 0.0f, f.x};
}

struct Sampler {
    const uint8_t* albedo = nullptr;
    const uint8_t* arm = nullptr;
    int size = 0;
    int leavesLayer = -1;
    bool texel(glm::vec2 uv, glm::vec3& colour) const
    {
        const int x = std::clamp(int(uv.x * float(size)), 0, size - 1);
        const int y = std::clamp(int(uv.y * float(size)), 0, size - 1);
        const size_t i = (size_t(y) * size_t(size) + size_t(x)) * 4;
        if (arm && arm[i] < 128)
            return false; // a gap between the leaves
        colour = albedo ? glm::vec3(albedo[i], albedo[i + 1], albedo[i + 2]) / 255.0f : glm::vec3(0.3f, 0.45f, 0.2f);
        return true;
    }
};

// One cell's drawing surface, kSuper x kSuper samples a pixel.
struct Target {
    static constexpr int W = kCellW * kSuper, H = kCellH * kSuper;
    std::vector<float> depth = std::vector<float>(size_t(W) * H, -1e30f);
    std::vector<glm::vec3> colour = std::vector<glm::vec3>(size_t(W) * H, glm::vec3(0.0f));
    std::vector<glm::vec3> normal = std::vector<glm::vec3>(size_t(W) * H, glm::vec3(0.0f, 0.0f, 1.0f));
    std::vector<uint8_t> hit = std::vector<uint8_t>(size_t(W) * H, 0);
};

// Bark has its own photographed texture; seen from afar it averages to this.
const glm::vec3 kBarkMean(0.24f, 0.18f, 0.13f);

void drawTree(Target& t, const MeshData& d, const Fit& fit, const Extent& e, int view, const Sampler& leaves)
{
    const glm::vec3 right = viewRight(view), facing = viewFacing(view), up(0, 1, 0);
    const float s = fit.scale * float(kSuper);
    auto project = [&](const glm::vec3& p) {
        return glm::vec3((fit.x0 + (glm::dot(p, right) + e.halfWidth) * fit.scale) * float(kSuper),
                         (fit.y0 + (e.top - p.y) * fit.scale) * float(kSuper), glm::dot(p, facing));
    };
    (void)s;
    for (size_t i = 0; i + 2 < d.indices.size(); i += 3) {
        const Vertex* v[3] = {&d.vertices[d.indices[i]], &d.vertices[d.indices[i + 1]], &d.vertices[d.indices[i + 2]]};
        const glm::vec3 a = project(v[0]->position), b = project(v[1]->position), c = project(v[2]->position);
        const float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
        if (std::abs(area) < 1e-6f)
            continue;
        const int x0 = std::max(0, int(std::floor(std::min({a.x, b.x, c.x})))), x1 = std::min(Target::W - 1, int(std::ceil(std::max({a.x, b.x, c.x}))));
        const int y0 = std::max(0, int(std::floor(std::min({a.y, b.y, c.y})))), y1 = std::min(Target::H - 1, int(std::ceil(std::max({a.y, b.y, c.y}))));
        const bool leafy = int(v[0]->layer) == leaves.leavesLayer && v[0]->material == float(Material::Leaves);
        const bool textured = v[0]->layer >= 0.0f;
        // The face's own normal, toward the viewer (both sides of a card show).
        glm::vec3 faceN = glm::cross(v[1]->position - v[0]->position, v[2]->position - v[0]->position);
        faceN = glm::length(faceN) > 1e-9f ? glm::normalize(faceN) : facing;
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                const float px = float(x) + 0.5f, py = float(y) + 0.5f;
                float w0 = ((b.x - px) * (c.y - py) - (b.y - py) * (c.x - px)) / area;
                float w1 = ((c.x - px) * (a.y - py) - (c.y - py) * (a.x - px)) / area;
                float w2 = 1.0f - w0 - w1;
                if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f)
                    continue;
                const float z = a.z * w0 + b.z * w1 + c.z * w2;
                const size_t k = size_t(y) * Target::W + size_t(x);
                if (z <= t.depth[k])
                    continue;
                glm::vec3 col = v[0]->color * w0 + v[1]->color * w1 + v[2]->color * w2;
                if (leafy) {
                    const glm::vec2 uv = v[0]->uv * w0 + v[1]->uv * w1 + v[2]->uv * w2;
                    glm::vec3 tex;
                    if (!leaves.texel(uv, tex))
                        continue;
                    col *= tex * 0.72f; // the crossed cards miss the shade deep inside a real crown
                } else if (textured) {
                    col *= kBarkMean;
                }
                // Leaf cards carry a "shade" normal bent out of the crown: use it;
                // trunks and limbs their own surface.
                glm::vec3 n = leafy ? v[0]->normal * w0 + v[1]->normal * w1 + v[2]->normal * w2 : faceN;
                if (glm::dot(n, facing) < 0.0f && !leafy)
                    n = -n;
                n = glm::length(n) > 1e-6f ? glm::normalize(n) : facing;
                t.depth[k] = z;
                t.colour[k] = glm::clamp(col, glm::vec3(0.0f), glm::vec3(1.0f));
                t.normal[k] = glm::vec3(glm::dot(n, right), glm::dot(n, up), glm::dot(n, facing));
                t.hit[k] = 1;
            }
    }
}

struct Planes {
    std::vector<glm::vec3> colour, normal;
    std::vector<float> cover;
    Planes() : colour(size_t(kSheet) * kSheet, glm::vec3(0.0f)), normal(colour.size(), glm::vec3(0, 0, 1)), cover(colour.size(), 0.0f) {}
};

// Seasons share pictures: spring and summer are green, late fall and winter
// mostly bare. Each look has a quarter of the sheet.
constexpr Season kLookSeason[kImpostorLooks] = {Season::Summer, Season::EarlyFall, Season::PeakFall, Season::Winter};
glm::ivec2 lookOrigin(int look) { return {(look % 2) * kAtlasSize, (look / 2) * kAtlasSize}; }

// Averages a cell's samples down into the atlas.
void resolve(const Target& t, Planes& out, glm::ivec2 origin)
{
    for (int y = 0; y < kCellH; ++y)
        for (int x = 0; x < kCellW; ++x) {
            glm::vec3 c(0.0f), n(0.0f);
            int hits = 0;
            for (int sy = 0; sy < kSuper; ++sy)
                for (int sx = 0; sx < kSuper; ++sx) {
                    const size_t k = size_t(y * kSuper + sy) * Target::W + size_t(x * kSuper + sx);
                    if (!t.hit[k])
                        continue;
                    c += t.colour[k];
                    n += t.normal[k];
                    ++hits;
                }
            const size_t o = size_t(origin.y + y) * kSheet + size_t(origin.x + x);
            if (hits == 0)
                continue;
            out.colour[o] = c / float(hits);
            out.normal[o] = glm::length(n) > 1e-6f ? glm::normalize(n) : glm::vec3(0, 0, 1);
            out.cover[o] = float(hits) / float(kSuper * kSuper);
        }
}

// Spreads colour and normals into the empty pixels round the trees, so the
// smaller mip levels don't blend dark edges into the crowns.
void bleed(Planes& p)
{
    std::vector<uint8_t> filled(p.cover.size());
    for (size_t i = 0; i < p.cover.size(); ++i)
        filled[i] = p.cover[i] > 0.0f;
    for (int pass = 0; pass < 6; ++pass) {
        std::vector<uint8_t> next = filled;
        for (int y = 0; y < kSheet; ++y)
            for (int x = 0; x < kSheet; ++x) {
                const size_t i = size_t(y) * kSheet + size_t(x);
                if (filled[i])
                    continue;
                glm::vec3 c(0.0f), n(0.0f);
                int k = 0;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) {
                        const int xx = x + dx, yy = y + dy;
                        if (xx < 0 || yy < 0 || xx >= kSheet || yy >= kSheet)
                            continue;
                        const size_t j = size_t(yy) * kSheet + size_t(xx);
                        if (!filled[j])
                            continue;
                        c += p.colour[j];
                        n += p.normal[j];
                        ++k;
                    }
                if (k == 0)
                    continue;
                p.colour[i] = c / float(k);
                p.normal[i] = glm::length(n) > 1e-6f ? glm::normalize(n) : glm::vec3(0, 0, 1);
                next[i] = 1;
            }
        filled.swap(next);
    }
}

int g_layer = -1;

} // namespace

int impostorLook(Season season)
{
    switch (season) {
    case Season::Spring:
    case Season::Summer: return 0;
    case Season::EarlyFall: return 1;
    case Season::PeakFall: return 2;
    default: return 3;
    }
}

TextureLayerDesc bakeImpostorAtlas(const TextureLayerDesc& leaves, double* bakeMs)
{
    const auto t0 = std::chrono::steady_clock::now();
    Sampler sampler;
    sampler.albedo = leaves.albedoPixels ? leaves.albedoPixels->data() : nullptr;
    sampler.arm = leaves.armPixels ? leaves.armPixels->data() : nullptr;
    sampler.size = leaves.pixelsWidth;
    sampler.leavesLayer = surfaces().leaves;
    extents(); // sized once, before the threads
    Planes planes;
    // Each look on its own thread (they write separate quarters of the sheet).
    std::vector<std::thread> workers;
    for (int look = 0; look < kImpostorLooks; ++look)
        workers.emplace_back([&, look] {
            for (int s = 0; s < kSpecies; ++s)
                for (int v = 0; v < kVariants; ++v) {
                    const int tree = s * kVariants + v;
                    const Extent& e = extents()[size_t(tree)];
                    const Fit fit = fitIn(e);
                    const MeshData d = buildTree(Species(s), v, 0, kLookSeason[look]);
                    for (int view = 0; view < kImpostorViews; ++view) {
                        Target t;
                        drawTree(t, d, fit, e, view, sampler);
                        resolve(t, planes, lookOrigin(look) + cellOrigin(cellIndex(tree, view)));
                    }
                }
        });
    for (std::thread& w : workers)
        w.join();
    bleed(planes);

    const size_t n = size_t(kSheet) * kSheet;
    auto albedo = std::make_shared<std::vector<uint8_t>>(n * 4);
    auto normal = std::make_shared<std::vector<uint8_t>>(n * 4);
    auto arm = std::make_shared<std::vector<uint8_t>>(n * 4);
    auto unorm = [](float v) { return uint8_t(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
    for (size_t i = 0; i < n; ++i) {
        uint8_t* a = &(*albedo)[i * 4];
        a[0] = unorm(planes.colour[i].r);
        a[1] = unorm(planes.colour[i].g);
        a[2] = unorm(planes.colour[i].b);
        a[3] = 255;
        uint8_t* nn = &(*normal)[i * 4];
        nn[0] = unorm(planes.normal[i].x * 0.5f + 0.5f);
        nn[1] = unorm(planes.normal[i].y * 0.5f + 0.5f);
        nn[2] = unorm(std::abs(planes.normal[i].z) * 0.5f + 0.5f);
        nn[3] = 255;
        uint8_t* r = &(*arm)[i * 4];
        // Outline: a pixel half covered or more is solid; the rest fade out.
        const float c = planes.cover[i];
        r[0] = unorm(c >= 0.5f ? 1.0f : c * 0.9f);
        r[1] = unorm(0.7f);
        r[2] = 0;
        r[3] = 255;
    }
    TextureLayerDesc d;
    d.name = "tree_impostors";
    d.pixelsWidth = d.pixelsHeight = kSheet;
    d.albedoPixels = albedo;
    d.normalPixels = normal;
    d.armPixels = arm;
    d.tileMetres = 1.0f;
    d.normalStrength = 0.7f;
    d.flatColor = {0.15f, 0.25f, 0.1f};
    d.flatRoughness = 0.7f;
    if (bakeMs)
        *bakeMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    return d;
}

void registerImpostors(redline::TextureLibrary& library)
{
    const int leaves = surfaces().leaves;
    if (leaves < 0)
        return;
    double ms = 0.0;
    g_layer = library.add(bakeImpostorAtlas(library.layer(leaves), &ms));
    char msg[120];
    std::snprintf(msg, sizeof msg, "Trees: far-tree pictures (%d looks) taken in %.0f ms%s", kImpostorLooks, ms,
                  g_layer < 0 ? ", but the texture library is full" : "");
    redline::log::info(msg);
}

bool impostorsReady() { return g_layer >= 0; }

int impostorLayer() { return g_layer; }

void impostorCards(MeshBuilder& mb, Species species, int variant, int layer, Season season)
{
    const glm::vec2 sheet = glm::vec2(lookOrigin(impostorLook(season)));
    const int tree = int(species) * kVariants + variant;
    const Extent& e = extents()[size_t(tree)];
    const Fit fit = fitIn(e);
    const float mat = float(Material::Leaves);
    const float lay = float(layer);
    for (int view = 0; view < kImpostorViews; ++view) {
        const glm::vec2 o = sheet + glm::vec2(cellOrigin(cellIndex(tree, view)));
        const glm::vec2 lo = (o + glm::vec2(fit.x0, fit.y0)) / float(kSheet);
        const glm::vec2 hi = (o + glm::vec2(fit.x0 + fit.w, fit.y0 + fit.h)) / float(kSheet);
        const glm::vec3 right = viewRight(view) * e.halfWidth, facing = viewFacing(view);
        const glm::vec3 bottom(0.0f, e.bottom, 0.0f), top(0.0f, e.top, 0.0f);
        const glm::vec3 p[4] = {bottom - right, bottom + right, top + right, top - right};
        const glm::vec2 t[4] = {{lo.x, hi.y}, {hi.x, hi.y}, {hi.x, lo.y}, {lo.x, lo.y}};
        // Normals lean out from the trunk and up, so the crown shades round.
        const glm::vec3 nrm[4] = {glm::normalize(facing - right * 0.6f / e.halfWidth + glm::vec3(0, 0.05f, 0)),
                                  glm::normalize(facing + right * 0.6f / e.halfWidth + glm::vec3(0, 0.05f, 0)),
                                  glm::normalize(facing + right * 0.6f / e.halfWidth + glm::vec3(0, 0.45f, 0)),
                                  glm::normalize(facing - right * 0.6f / e.halfWidth + glm::vec3(0, 0.45f, 0))};
        uint32_t idx[4];
        for (int i = 0; i < 4; ++i)
            idx[i] = mb.vertex(Vertex{p[i], nrm[i], glm::vec3(1.0f), mat, t[i], lay});
        mb.addTriangle(idx[0], idx[1], idx[2]);
        mb.addTriangle(idx[0], idx[2], idx[3]);
        mb.addTriangle(idx[0], idx[2], idx[1]);
        mb.addTriangle(idx[0], idx[3], idx[2]);
    }
}

float impostorCoverage(const TextureLayerDesc& atlas, Season season, Species species, int variant, int view)
{
    const glm::ivec2 o = lookOrigin(impostorLook(season)) + cellOrigin(cellIndex(int(species) * kVariants + variant, view));
    int covered = 0;
    for (int y = 0; y < kCellH; ++y)
        for (int x = 0; x < kCellW; ++x) {
            const size_t i = (size_t(o.y + y) * kSheet + size_t(o.x + x)) * 4;
            covered += (*atlas.armPixels)[i] >= 128;
        }
    return float(covered) / float(kCellW * kCellH);
}

} // namespace sandbox::trees
