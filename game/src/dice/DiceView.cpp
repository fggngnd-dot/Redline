#include "dice/DiceView.h"

#include "Random.h"
#include "Simulation.h"
#include "Surfaces.h"
#include "dice/DiceSystem.h"
#include "dice/DiceTable.h"

#include <redline/Font.h>
#include <redline/MeshBuilder.h>
#include <redline/Textures.h>

#include <algorithm>
#include <cmath>
#include <glm/gtc/quaternion.hpp>
#include <iterator>

namespace sandbox::dice {

using redline::Material;
using redline::Mesh;
using redline::MeshBuilder;
using redline::Rgba;
using redline::TextAlign;

namespace {

// 12345 as "12,345".
std::string dollars(int n)
{
    std::string s = std::to_string(n);
    for (int i = int(s.size()) - 3; i > (n < 0 ? 1 : 0); i -= 3)
        s.insert(size_t(i), ",");
    return s;
}

constexpr float kPi = 3.14159265f;
constexpr float kNoteW = 0.156f, kNoteH = 0.066f; // real US banknotes
constexpr int kSheet = 1024, kCell = 341;         // three notes down the sheet
int g_noteLayer = -1;

// ---- The banknotes' artwork: the Kaskaw Reserve's finest -------------------------

struct Paint {
    std::vector<uint8_t>& img;
    int top;
    void dot(int x, int y, glm::vec3 c, float a) const
    {
        if (x < 0 || x >= kSheet || y < 0 || y >= kCell)
            return;
        uint8_t* p = &img[(size_t(top + y) * kSheet + size_t(x)) * 4];
        for (int i = 0; i < 3; ++i)
            p[i] = uint8_t(std::clamp(float(p[i]) + (c[i] * 255.0f - float(p[i])) * a, 0.0f, 255.0f));
    }
    void rect(int x0, int y0, int x1, int y1, glm::vec3 c, float a = 1.0f) const
    {
        for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x)
                dot(x, y, c, a);
    }
    void oval(float cx, float cy, float rx, float ry, glm::vec3 c, float a = 1.0f) const
    {
        for (int y = int(cy - ry) - 1; y <= int(cy + ry) + 1; ++y)
            for (int x = int(cx - rx) - 1; x <= int(cx + rx) + 1; ++x) {
                const float d = std::hypot((float(x) - cx) / rx, (float(y) - cy) / ry);
                dot(x, y, c, a * std::clamp((1.0f - d) * std::min(rx, ry), 0.0f, 1.0f));
            }
    }
};

void paintNote(std::vector<uint8_t>& img, int row, const char* value, const char* words, const glm::vec3& tint, const redline::Font& tall,
               const redline::Font& serif)
{
    // The sheet's cells are 3:1, notes 2.36:1: round things are drawn wide here to come out round.
    const float wide = float(kSheet) / float(kCell) / (kNoteW / kNoteH);
    const Paint p{img, row * kCell};
    const glm::vec3 paper{0.80f, 0.82f, 0.72f}, ink{0.10f, 0.17f, 0.12f};
    for (int y = 0; y < kCell; ++y)
        for (int x = 0; x < kSheet; ++x) {
            const float u = float(x) / float(kSheet), v = float(y) / float(kCell);
            // Paper going tinted to the middle, with fine engraved waves.
            const glm::vec3 base = glm::mix(paper, tint, 0.35f * std::exp(-std::pow((u - 0.5f) * 3.0f, 2.0f)));
            const float wave = std::sin((v * 46.0f + 1.6f * std::sin(u * 21.0f)) * 2.0f * kPi) * std::sin((v * 46.0f - 1.6f * std::sin(u * 17.0f)) * 2.0f * kPi);
            const float edge = std::min(std::min(u, 1.0f - u) * 1.2f, std::min(v, 1.0f - v) * 0.6f);
            const float lines = edge < 0.022f ? 0.0f : 0.16f + 0.16f * std::clamp(wave * 2.0f, -1.0f, 1.0f);
            p.dot(x, y, glm::mix(base, ink, lines), 1.0f);
        }
    const int bx = 38, by = 20;
    for (const int w : {0, 8}) { // the border
        p.rect(bx + w, by + w, kSheet - bx - w, by + w + 3, ink);
        p.rect(bx + w, kCell - by - w - 3, kSheet - bx - w, kCell - by - w, ink);
        p.rect(bx + w, by + w, bx + w + 3, kCell - by - w, ink);
        p.rect(kSheet - bx - w - 3, by + w, kSheet - bx - w, kCell - by - w, ink);
    }
    // The portrait: not a president. The pigeon of Shy Town, in an oval.
    const float cx = 512.0f, cy = 176.0f;
    p.oval(cx, cy, 108.0f * wide, 112.0f, ink);
    p.oval(cx, cy, 102.0f * wide, 106.0f, glm::vec3(0.66f, 0.70f, 0.60f));
    const glm::vec3 grey{0.24f, 0.29f, 0.27f}, light{0.50f, 0.55f, 0.49f};
    p.oval(cx + 8.0f * wide, cy + 72.0f, 66.0f * wide, 54.0f, grey);              // breast
    p.oval(cx - 2.0f * wide, cy + 18.0f, 30.0f * wide, 52.0f, light);             // neck, with its sheen
    p.oval(cx - 6.0f * wide, cy - 30.0f, 33.0f * wide, 30.0f, grey);              // head
    p.oval(cx - 44.0f * wide, cy - 22.0f, 17.0f * wide, 6.0f, ink);               // beak
    p.oval(cx - 30.0f * wide, cy - 33.0f, 9.0f * wide, 7.0f, paper);              // (the white bit over it)
    p.oval(cx - 14.0f * wide, cy - 36.0f, 8.0f * wide, 8.0f, glm::vec3(0.85f, 0.55f, 0.2f));
    p.oval(cx - 14.0f * wide, cy - 36.0f, 4.0f * wide, 4.0f, ink);
    p.oval(cx - 4.0f * wide, cy - 61.0f, 42.0f * wide, 7.0f, ink);                // a flat cap
    p.oval(cx + 2.0f * wide, cy - 68.0f, 30.0f * wide, 14.0f, ink);
    p.oval(790.0f, 190.0f, 52.0f * wide, 52.0f, tint, 0.8f); // the seal
    p.oval(790.0f, 190.0f, 42.0f * wide, 42.0f, paper, 0.8f);

    const uint8_t dark[3] = {24, 40, 30}, green[3] = {uint8_t(tint.r * 150), uint8_t(tint.g * 150), uint8_t(tint.b * 150)};
    auto centred = [&](const redline::Font& f, const std::string& s, float px, float x, float y, const uint8_t* c) {
        if (f.loaded())
            f.draw(img, kSheet, kSheet, s, x - f.measure(s, px) * 0.5f, float(p.top) + y, px, c);
    };
    centred(serif, "KASKAW RESERVE NOTE", 40.0f, 512.0f, 60.0f, dark);
    centred(serif, words, 34.0f, 512.0f, 316.0f, dark);
    centred(tall, "IN DICE WE TRUST", 30.0f, 240.0f, 132.0f, green);
    centred(tall, "SHY TOWN, KASKAW", 24.0f, 240.0f, 226.0f, dark);
    centred(tall, "K 0711" + std::string(value) + "3 C", 26.0f, 800.0f, 112.0f, green);
    centred(serif, "K", 62.0f, 790.0f, 212.0f, green);
    for (const float x : {112.0f, 912.0f}) {
        centred(serif, value, 74.0f, x, 92.0f, dark);
        centred(serif, value, 74.0f, x, 306.0f, dark);
    }
}

// ---- Meshes -----------------------------------------------------------------------------

// A 17 mm die: rounded edges, white drilled spots. Faces as DicePhysics has them.
redline::MeshData dieMesh()
{
    MeshBuilder mb;
    const float h = kDieSize * 0.5f, r = 0.0022f;
    const glm::vec3 red{0.62f, 0.035f, 0.045f}, spot{0.93f, 0.92f, 0.88f};
    for (int n = 1; n <= 6; ++n) {
        const glm::vec3 out = faceNormal(n);
        const glm::vec3 a = std::abs(out.y) > 0.5f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0), b = glm::cross(out, a);
        // The face as a grid whose rim is wrapped onto the rounded edges.
        constexpr int kN = 8;
        const float line[kN + 1] = {-h, -h + r * 0.15f, -h + r * 0.5f, -h + r, 0.0f, h - r, h - r * 0.5f, h - r * 0.15f, h};
        uint32_t id[kN + 1][kN + 1];
        for (int i = 0; i <= kN; ++i)
            for (int j = 0; j <= kN; ++j) {
                const glm::vec3 q = out * h + a * line[i] + b * line[j];
                const glm::vec3 core = glm::clamp(q, glm::vec3(-h + r), glm::vec3(h - r));
                const glm::vec3 normal = glm::normalize(q - core);
                redline::Vertex v;
                v.position = core + normal * r;
                v.normal = normal;
                v.color = red;
                v.material = float(Material::Plain);
                id[i][j] = mb.vertex(v);
            }
        for (int i = 0; i < kN; ++i)
            for (int j = 0; j < kN; ++j) {
                mb.addTriangle(id[i][j], id[i + 1][j], id[i + 1][j + 1]);
                mb.addTriangle(id[i][j], id[i + 1][j + 1], id[i][j + 1]);
            }
        // The spots.
        std::vector<glm::vec2> at;
        const float d = kDieSize * 0.27f;
        if (n % 2 == 1)
            at.push_back({0, 0});
        if (n >= 2)
            at.insert(at.end(), {{-d, -d}, {d, d}});
        if (n >= 4)
            at.insert(at.end(), {{-d, d}, {d, -d}});
        if (n == 6)
            at.insert(at.end(), {{-d, 0}, {d, 0}});
        for (const glm::vec2& c : at) {
            auto put = [&](const glm::vec2& o) {
                redline::Vertex v;
                v.position = out * (h + 0.00012f) + a * (c.x + o.x) + b * (c.y + o.y);
                v.normal = out;
                v.color = spot;
                v.material = float(Material::Plain);
                return mb.vertex(v);
            };
            const uint32_t mid = put({0, 0});
            constexpr int kSeg = 14;
            uint32_t ring[kSeg];
            for (int k = 0; k < kSeg; ++k) {
                const float t = float(k) / float(kSeg) * 2.0f * kPi;
                ring[k] = put(glm::vec2(std::cos(t), std::sin(t)) * 0.00165f);
            }
            for (int k = 0; k < kSeg; ++k)
                mb.addTriangle(mid, ring[k], ring[(k + 1) % kSeg]);
        }
    }
    return mb.data();
}

// A banknote lying on the ground (both sides): 0 nearly flat, 1 folded in half once and half open, 2 curling up at the ends.
void addNote(MeshBuilder& mb, int denomination, int lie, float lift)
{
    constexpr int kN = 12;
    const float v0 = (float(denomination) * kCell + 2.0f) / kSheet, v1 = (float(denomination + 1) * kCell - 2.0f) / kSheet;
    auto shape = [&](float u) { // x across the note, y up
        const float x = (u - 0.5f) * kNoteW;
        switch (lie) {
        case 1: { // two halves leaning up off the crease
            const float half = std::abs(x);
            return glm::vec2(x * 0.985f, 0.0012f + half * 0.17f + 0.0015f * std::sin(u * 19.0f));
        }
        case 2: return glm::vec2(x * 0.97f, 0.001f + 4.2f * x * x * (0.7f + 0.3f * u));
        default: return glm::vec2(x, 0.0012f + 0.0012f * std::sin(u * 9.0f) * std::sin(u * 9.0f));
        }
    };
    for (const float side : {1.0f, -1.0f}) {
        uint32_t row[2][kN + 1];
        for (int i = 0; i <= kN; ++i) {
            const float u = float(i) / float(kN);
            const glm::vec2 p = shape(u), q = shape(std::min(1.0f, u + 0.02f)), o = shape(std::max(0.0f, u - 0.02f));
            const glm::vec2 t = glm::normalize(q - o);
            for (int k = 0; k < 2; ++k) {
                redline::Vertex v;
                v.position = {p.x, p.y + lift + (side > 0.0f ? 0.0002f : 0.0f), (float(k) - 0.5f) * kNoteH};
                v.normal = glm::vec3(-t.y, t.x, 0.0f) * side;
                v.color = side > 0.0f ? glm::vec3(1.0f) : glm::vec3(0.72f, 0.86f, 0.70f); // (the back's greener)
                v.material = float(Material::Plain);
                v.uv = {side > 0.0f ? u : 1.0f - u, k == 0 ? v0 : v1};
                v.layer = float(g_noteLayer);
                row[k][i] = mb.vertex(v);
            }
        }
        for (int i = 0; i < kN; ++i) {
            if (side > 0.0f) {
                mb.addTriangle(row[0][i], row[1][i], row[1][i + 1]);
                mb.addTriangle(row[0][i], row[1][i + 1], row[0][i + 1]);
            } else {
                mb.addTriangle(row[0][i], row[1][i + 1], row[1][i]);
                mb.addTriangle(row[0][i], row[0][i + 1], row[1][i + 1]);
            }
        }
    }
}

// Three limestone steps up to a front door (pit space: the wall at z = 0).
redline::MeshData stoopMesh()
{
    MeshBuilder mb;
    const Surfaces& s = surfaces();
    const glm::vec3 stone{0.86f, 0.84f, 0.79f}, worn{0.74f, 0.72f, 0.68f}, trim{0.90f, 0.88f, 0.83f};
    mb.texture = s.limestone;
    for (const Pit::Box& b : stoopBoxes()) {
        const glm::vec3 lo = b.centre - b.half, hi = b.centre + b.half;
        mb.box({lo.x + 0.02f, lo.y, lo.z}, {hi.x - 0.02f, hi.y - 0.045f, hi.z - 0.025f}, worn, Material::Concrete);
        mb.box({lo.x, hi.y - 0.045f, lo.z}, hi, stone, Material::Concrete, false); // the tread's nose
    }
    // The doorway: stone either side and over the top.
    const float cx = 2.35f, floor = 0.54f, top = floor + 2.12f;
    mb.box({cx - 0.68f, floor, 0.0f}, {cx - 0.50f, top + 0.40f, 0.09f}, trim, Material::Concrete);
    mb.box({cx + 0.50f, floor, 0.0f}, {cx + 0.68f, top + 0.40f, 0.09f}, trim, Material::Concrete);
    mb.box({cx - 0.76f, top + 0.40f, 0.0f}, {cx + 0.76f, top + 0.62f, 0.12f}, trim, Material::Concrete, false);
    mb.box({cx - 0.82f, top + 0.62f, 0.0f}, {cx + 0.82f, top + 0.68f, 0.17f}, stone, Material::Concrete, false);
    mb.texture = -1;
    const glm::vec3 wood{0.10f, 0.19f, 0.16f}, panel{0.075f, 0.145f, 0.12f}, brass{0.72f, 0.55f, 0.24f};
    mb.box({cx - 0.50f, floor, 0.0f}, {cx + 0.50f, top, 0.035f}, wood, Material::Plain);
    for (const float x : {-0.23f, 0.23f}) {
        mb.box({cx + x - 0.17f, floor + 0.20f, 0.035f}, {cx + x + 0.17f, floor + 0.92f, 0.044f}, panel, Material::Plain);
        mb.box({cx + x - 0.17f, floor + 1.10f, 0.035f}, {cx + x + 0.17f, floor + 1.95f, 0.044f}, panel, Material::Plain);
    }
    mb.box({cx - 0.46f, floor + 0.02f, 0.035f}, {cx + 0.46f, floor + 0.15f, 0.040f}, brass, Material::Metal); // kick plate
    mb.ellipsoid({cx - 0.42f, floor + 1.00f, 0.085f}, {0.03f, 0.03f, 0.03f}, brass, Material::Metal, 14, 10);
    mb.box({cx - 0.12f, floor + 0.98f, 0.035f}, {cx + 0.12f, floor + 1.03f, 0.048f}, brass, Material::Metal);  // mail slot
    mb.box({cx - 0.50f, top, 0.0f}, {cx + 0.50f, top + 0.05f, 0.05f}, wood, Material::Plain);
    mb.box({cx - 0.50f, top + 0.05f, 0.0f}, {cx + 0.50f, top + 0.40f, 0.02f}, {0.10f, 0.12f, 0.13f}, Material::Glass); // transom
    return mb.data();
}

std::unique_ptr<Mesh> upload(const redline::MeshData& d) { return std::make_unique<Mesh>(d); }

// The pit's axes in the world.
glm::mat3 siteTurn(const Site& s) { return glm::mat3_cast(s.rotation()); }

// A die drawn flat on the HUD.
void hudDie(redline::OverlayCanvas& hud, glm::vec2 at, float size, int n, float alpha)
{
    hud.rect(at + glm::vec2(size * 0.05f), glm::vec2(size), Rgba::black(0.4f * alpha));
    hud.rect(at, glm::vec2(size), Rgba{0.72f, 0.08f, 0.10f, alpha});
    const glm::vec2 mid = at + glm::vec2(size * 0.5f);
    const float d = size * 0.27f, r = size * 0.095f;
    auto spot = [&](float x, float y) { hud.disc(mid + glm::vec2(x, y) * d, r, Rgba{0.97f, 0.96f, 0.92f, alpha}); };
    if (n % 2 == 1)
        spot(0, 0);
    if (n >= 2)
        spot(-1, -1), spot(1, 1);
    if (n >= 4)
        spot(-1, 1), spot(1, -1);
    if (n == 6)
        spot(-1, 0), spot(1, 0);
}

} // namespace

redline::MeshData barDieMesh() { return dieMesh(); }

void registerDiceArt(redline::TextureLibrary& library)
{
    redline::Font tall, serif;
    tall.load(redline::assetPath("fonts/bebasneue/BebasNeue-Regular.ttf"));
    serif.load(redline::assetPath("fonts/abrilfatface/AbrilFatface-Regular.ttf"));
    auto pixels = std::make_shared<std::vector<uint8_t>>(size_t(kSheet) * kSheet * 4, uint8_t(255));
    paintNote(*pixels, 0, "10", "TEN BUCKS", {0.88f, 0.68f, 0.42f}, tall, serif);
    paintNote(*pixels, 1, "20", "TWENTY BUCKS", {0.50f, 0.72f, 0.52f}, tall, serif);
    paintNote(*pixels, 2, "100", "ONE HUNDRED BUCKS", {0.46f, 0.64f, 0.78f}, tall, serif);
    redline::TextureLayerDesc d;
    d.name = "dice_notes";
    d.albedoPixels = pixels;
    d.pixelsWidth = d.pixelsHeight = kSheet;
    d.flatRoughness = 0.85f;
    d.normalStrength = 0.0f;
    g_noteLayer = library.add(d);
}

DiceView::DiceView()
{
    m_die = upload(dieMesh());
    m_stoop = upload(stoopMesh());
    for (int d = 0; d < 3; ++d)
        for (int lie = 0; lie < 3; ++lie) {
            MeshBuilder mb;
            addNote(mb, d, lie, 0.0f);
            m_note[size_t(d)][size_t(lie)] = upload(mb.data());
        }
    // A folded wad for the hand: a dozen notes, not quite square on each other.
    MeshBuilder mb;
    for (int i = 0; i < 12; ++i) {
        const size_t first = mb.vertexCount();
        addNote(mb, i == 11 ? 2 : i % 3 == 0 ? 0 : 1, 0, 0.0f);
        const float a = 0.05f * std::sin(float(i) * 2.4f);
        mb.transformFrom(first, glm::mat3_cast(glm::angleAxis(a, glm::vec3(0, 1, 0))), {0.0f, float(i) * 0.0007f, 0.002f * std::cos(float(i) * 3.0f)});
    }
    m_wad = upload(mb.data());
}

DiceView::~DiceView() = default;

// `amount` dollars dropped round `at`.
void DiceView::notes(const glm::vec3& at, const glm::mat3& turn, int amount, uint32_t seed, float spread,
                     std::vector<redline::MeshInstance>& out) const
{
    Random rng(seed * 2654435761u + 17u);
    int left = amount;
    for (int i = 0; i < 14 && left > 0; ++i) {
        const int d = left >= 200 || (left >= 100 && left % 40 == 20) ? 2 : left >= 20 ? 1 : 0;
        left -= d == 2 ? 100 : d == 1 ? 20 : 10;
        const float angle = rng.range(0.0f, 2.0f * kPi), far = spread * std::sqrt(rng.range(0.0f, 1.0f));
        const glm::quat lie = glm::angleAxis(rng.range(0.0f, 2.0f * kPi), glm::vec3(0, 1, 0));
        const int how = rng.range(0, 2);
        out.push_back({m_note[size_t(d)][size_t(how)].get(), turn * glm::mat3_cast(lie),
                       at + turn * glm::vec3(std::cos(angle) * far, 0.002f + float(i) * 0.0016f, std::sin(angle) * far)});
    }
}

void DiceView::draw(const Simulation& sim, float blend, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out)
{
    const DiceSystem& dice = sim.dice();
    for (const Site& s : dice.stoops())
        out.push_back({m_stoop.get(), siteTurn(s), s.wall});
    for (const auto& gp : dice.games()) {
        const Game& g = *gp;
        const float far = glm::length(g.site.wall - viewPos);
        const glm::mat3 turn = siteTurn(g.site);
        if (far < diceDistance && g.diceOut)
            for (size_t i = 0; i < 2; ++i) {
                const glm::vec3 p = glm::mix(g.previous[i].position, g.shown[i].position, blend);
                const glm::quat q = glm::slerp(g.previous[i].rotation, g.shown[i].rotation, blend);
                out.push_back({m_die.get(), turn * glm::mat3_cast(q), g.site.toWorld(p)});
            }
        if (far > moneyDistance)
            continue;
        for (const Seat& s : g.seats) {
            // What each of them has down, in front of their feet.
            if (const int down = g.pot.riding(s.id); down > 0) {
                const glm::vec3 spot = spotAt(s.spot);
                const glm::vec3 at = s.spot == kShooterSpot ? glm::vec3(0.40f, 0.0f, 1.28f) : glm::mix(spot, kMiddle, 0.42f);
                notes(g.site.toWorld(at), turn, down, g.id * 31u + uint32_t(s.id), 0.07f, out);
            }
            // The roll in somebody's left hand.
            if (s.stance.cash > 0.6f && s.stance.blend > 0.6f && !s.player)
                if (const Pedestrian* p = sim.pedestrians().find(s.ped); p && p->state == Pedestrian::State::Responding && !p->hidden) {
                    const auto& before = p->previousBones[redline::physics::ForeArmL];
                    const auto& now = p->bones[redline::physics::ForeArmL];
                    const glm::quat q = glm::slerp(before.rotation, now.rotation, blend);
                    const glm::vec3 at = glm::mix(before.position, now.position, blend) + q * glm::vec3(0.0f, -0.36f, 0.015f);
                    out.push_back({m_wad.get(), glm::mat3_cast(q) * glm::mat3_cast(glm::angleAxis(kPi * 0.5f, glm::vec3(0, 0, 1))), at});
                }
        }
    }
    for (const LooseCash& l : dice.loose())
        if (glm::length(l.position - viewPos) < moneyDistance)
            notes(l.position, glm::mat3(1.0f), l.amount, uint32_t(l.amount) * 7u + uint32_t(std::abs(l.position.x) * 100.0f), 0.28f, out);
}

bool DiceView::camera(const Simulation& sim, float blend, float dt, glm::vec3& position, glm::vec3& lookAt, float& fovY)
{
    const Game* g = sim.dice().playerGame();
    const Seat* me = sim.dice().playerSeat();
    if (!g || !me || !ownCamera) {
        m_camGame = 0;
        return false;
    }
    using Phase = Game::Phase;
    // Over the shooter's shoulder, down into the pit; then in on the dice as they're read.
    glm::vec3 at{0.45f, 2.65f, 2.45f}, look{0.0f, 0.10f, 0.72f};
    float fov = 54.0f;
    if (g->diceOut && (g->phase == Phase::Roll || g->phase == Phase::Read)) {
        const glm::vec3 d = glm::mix((g->previous[0].position + g->previous[1].position) * 0.5f,
                                     (g->shown[0].position + g->shown[1].position) * 0.5f, blend);
        const float apart = glm::length(g->shown[0].position - g->shown[1].position);
        if (g->phase == Phase::Read && g->t < 2.2f) {
            at = d + glm::vec3(0.05f, 0.62f + apart * 0.7f, 0.42f + apart * 0.3f);
            look = d;
            fov = 34.0f;
        } else {
            look = glm::mix(look, glm::vec3(d.x, 0.05f, d.z), 0.7f);
            fov = 46.0f;
        }
    }
    if (m_camGame != g->id) { // coming in from wherever the normal camera was
        m_camGame = g->id;
        m_camAt = g->site.toPit(position);
        m_camLook = g->site.toPit(lookAt);
        m_camFov = fovY;
    }
    const float k = 1.0f - std::exp(-dt * (g->phase == Phase::Read ? 5.5f : 3.2f));
    m_camAt = glm::mix(m_camAt, at, k);
    m_camLook = glm::mix(m_camLook, look, std::min(1.0f, k * 1.6f));
    m_camFov += (fov - m_camFov) * k;
    position = g->site.toWorld(m_camAt);
    lookAt = g->site.toWorld(m_camLook);
    fovY = m_camFov;
    return true;
}

void DiceView::notice(const std::string& text, float time)
{
    m_notice = text;
    m_noticeTime = time;
}

void DiceView::update(Simulation& sim, const glm::vec3& listener)
{
    for (const DiceBark& b : sim.dice().takeBarks()) {
        glm::vec3 at = listener;
        if (b.who)
            if (const Pedestrian* p = sim.pedestrians().find(b.who))
                at = p->position;
        if (glm::length(at - listener) < 11.0f) // near enough to hear
            m_lines.push_back({b.name, b.line, b.time});
    }
    const float now = sim.time();
    m_lines.erase(std::remove_if(m_lines.begin(), m_lines.end(), [&](const Line& l) { return now > l.time + 3.2f || l.time > now + 10.0f; }),
                  m_lines.end());
}

void DiceView::drawHud(redline::OverlayCanvas& hud, glm::ivec2 size, const Simulation& sim, int wallet, bool pad, bool hidden) const
{
    if (hidden || size.y <= 0)
        return;
    const DiceSystem& dice = sim.dice();
    const float s = float(size.y) / 1080.0f, now = sim.time(), mid = float(size.x) * 0.5f;
    const Rgba gold{1.0f, 0.78f, 0.30f, 1.0f}, soft = Rgba::white(0.72f), good{0.45f, 0.90f, 0.50f, 1.0f}, bad{1.0f, 0.42f, 0.36f, 1.0f};
    const std::string act = pad ? "RB" : "E", fire = pad ? "RT" : "LEFT MOUSE";

    // What people are saying (the last two lines).
    {
        float y = float(size.y) - 330.0f * s;
        int shown = 0;
        for (auto l = m_lines.rbegin(); l != m_lines.rend() && shown < 2; ++l) {
            if (now < l->time)
                continue;
            const float a = std::clamp((l->time + 3.2f - now) * 2.0f, 0.0f, 1.0f) * (shown ? 0.6f : 1.0f);
            hud.shadowedText(l->who + ":  " + l->text, {mid, y}, 27.0f * s, Rgba::white(a), TextAlign::Center);
            y -= 34.0f * s;
            ++shown;
        }
    }
    // Won, lost, robbed.
    if (const float age = now - m_noticeTime; !m_notice.empty() && age >= 0.0f && age < 4.5f) {
        const float a = std::clamp(age * 4.0f, 0.0f, 1.0f) * std::clamp(4.5f - age, 0.0f, 1.0f);
        const float px = 34.0f * s, w = hud.textWidth(m_notice, px) + 56.0f * s;
        hud.rect({mid - w * 0.5f, 208.0f * s}, {w, 52.0f * s}, Rgba::black(0.55f * a));
        hud.shadowedText(m_notice, {mid, 246.0f * s}, px, gold.withAlpha(a), TextAlign::Center);
    }

    const Game* g = dice.playerGame();
    const Seat* me = dice.playerSeat();
    if (!g || !me) {
        if (!dice.prompt().empty()) {
            const std::string line = dice.takesKeys() ? act + ": " + dice.prompt() : dice.prompt();
            const float px = 30.0f * s, w = hud.textWidth(line, px) + 40.0f * s, y = float(size.y) - 236.0f * s;
            hud.rect({mid - w * 0.5f, y - 33.0f * s}, {w, 46.0f * s}, Rgba::black(0.5f));
            hud.shadowedText(line, {mid, y}, px, Rgba::white(), TextAlign::Center);
        }
        return;
    }

    using Phase = Game::Phase;
    // The roll, large, as it's read.
    if (g->phase == Phase::Read && g->t < 2.6f) {
        const float a = std::clamp(g->t * 5.0f, 0.0f, 1.0f) * std::clamp((2.6f - g->t) * 3.0f, 0.0f, 1.0f), d = 84.0f * s, y = 282.0f * s;
        const bool counts = g->call != Call::NoRoll;
        if (counts) {
            hudDie(hud, {mid - d - 8.0f * s, y}, d, g->faces[0], a);
            hudDie(hud, {mid + 8.0f * s, y}, d, g->faces[1], a);
        }
        hud.shadowedText(g->shout, {mid, y + (counts ? d + 48.0f * s : 44.0f * s)}, 46.0f * s,
                         (shooterWins(g->call) ? good : shooterLoses(g->call) ? bad : Rgba::white()).withAlpha(a), TextAlign::Center);
    }

    // The game: bottom centre.
    const float w = 620.0f * s, x = mid - w * 0.5f;
    const float bottom = float(size.y) - 40.0f * s;
    const auto& choices = dice.choices();
    const bool mine = dice.myThrow();
    const float rows = mine ? 2.2f : float(std::max<size_t>(choices.size(), 1));
    const float h = (96.0f + rows * 36.0f + 14.0f) * s, y = bottom - h;
    hud.rect({x, y}, {w, h}, Rgba::black(0.62f));
    hud.rect({x, y}, {w, 3.0f * s}, gold);
    const Seat& shooter = g->seats[size_t(g->shooter)];
    const std::string who = shooter.player ? "YOUR DICE" : shooter.name + " SHOOTS";
    hud.text(who, {x + 20.0f * s, y + 40.0f * s}, 32.0f * s, Rgba::white());
    const int point = g->round.point();
    hud.text(point ? "POINT " + std::to_string(point) : std::string("COME-OUT"), {mid, y + 40.0f * s}, 32.0f * s, gold, TextAlign::Center);
    const int net = dice.playerNet();
    hud.text((net < 0 ? "-$" : "+$") + dollars(std::abs(net)), {x + w - 20.0f * s, y + 40.0f * s}, 32.0f * s,
             net > 0 ? good : net < 0 ? bad : soft, TextAlign::Right);
    std::string onGround = "On the ground $" + dollars(g->pot.total());
    if (const int down = g->pot.riding(me->id); down > 0)
        onGround += "   yours $" + dollars(down);
    hud.text(onGround, {x + 20.0f * s, y + 72.0f * s}, 24.0f * s, soft);
    hud.text("Wallet $" + dollars(wallet), {x + w - 20.0f * s, y + 72.0f * s}, 24.0f * s, soft, TextAlign::Right);

    float row = y + 114.0f * s;
    if (mine) {
        // Shaking: the swing builds and falls; the mark is about where it reaches the wall nicely.
        const float power = dice.power(), bw = w - 40.0f * s;
        hud.text(power < 0.0f ? "Hold " + fire + " to shake, let go to throw" : std::string("Let it go..."), {x + 20.0f * s, row}, 27.0f * s, Rgba::white());
        row += 18.0f * s;
        hud.rect({x + 20.0f * s, row}, {bw, 14.0f * s}, Rgba::white(0.14f));
        hud.rect({x + 20.0f * s + bw * 0.45f, row}, {bw * 0.37f, 14.0f * s}, good.withAlpha(0.35f));
        if (power >= 0.0f)
            hud.rect({x + 20.0f * s, row}, {bw * power, 14.0f * s}, gold);
    } else if (choices.empty()) {
        const char* line = g->phase == Phase::Roll ? "Dice are out..." : me->decided ? "Watching the hand" : "Waiting on the game";
        hud.text(line, {x + 20.0f * s, row}, 26.0f * s, soft);
    } else {
        for (size_t i = 0; i < choices.size(); ++i) {
            const bool on = int(i) == dice.choice();
            if (on)
                hud.rect({x + 10.0f * s, row - 27.0f * s}, {w - 20.0f * s, 35.0f * s}, gold.withAlpha(0.22f));
            hud.text(choices[i].label, {x + 20.0f * s, row}, 27.0f * s, on ? Rgba::white() : soft);
            if (on && choices[i].amount)
                hud.text("<  $  >", {x + w - 20.0f * s, row}, 24.0f * s, gold, TextAlign::Right);
            row += 36.0f * s;
        }
    }
    const std::string keys = pad ? "RB do it     LEFT STICK choose, amount     Y walk away" : "E do it     W / S choose     A / D amount     F walk away     C camera";
    hud.shadowedText(keys, {mid, bottom + 26.0f * s}, 20.0f * s, Rgba::white(0.7f), TextAlign::Center);
}

} // namespace sandbox::dice
