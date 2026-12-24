#include "interiors/Clutter.h"
#include "interiors/HandBuilt.h"
#include "interiors/Business.h"

#include "Random.h"

#include <redline/Log.h>
#include <redline/MeshBuilder.h>
#include <redline/Model.h>
#include <redline/Textures.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>

namespace sandbox::interiors {

namespace {

constexpr float kPi = 3.14159265f;

struct PropInfo {
    const char* node;
    const char* name;
    glm::vec3 size; // x wide, y tall, z deep (as modelled)
    Mount mount;
    Loot loot = Loot::None;
    bool solid = false;
};

const std::array<PropInfo, kPropCount>& infos()
{
    using M = Mount;
    using L = Loot;
    static const std::array<PropInfo, kPropCount> t = {{
        {"books_row", "a row of books", {0.51f, 0.273f, 0.178f}, M::Surface},
        {"book_stack", "a stack of books", {0.305f, 0.124f, 0.242f}, M::Surface},
        {"magazines", "some magazines", {0.338f, 0.03f, 0.279f}, M::Surface},
        {"paper_stack", "a stack of papers", {0.253f, 0.056f, 0.306f}, M::Surface},
        {"binders_row", "some binders", {0.38f, 0.31f, 0.304f}, M::Surface},
        {"mug", "a mug", {0.123f, 0.095f, 0.084f}, M::Surface},
        {"plate_setting", "a place setting", {0.444f, 0.12f, 0.329f}, M::Surface},
        {"fruit_bowl", "a fruit bowl", {0.29f, 0.145f, 0.29f}, M::Surface},
        {"kettle", "a kettle", {0.251f, 0.259f, 0.19f}, M::Surface},
        {"toaster", "a toaster", {0.28f, 0.192f, 0.185f}, M::Surface},
        {"coffee_maker", "a coffee maker", {0.217f, 0.34f, 0.265f}, M::Surface},
        {"knife_block", "a knife block", {0.1f, 0.309f, 0.18f}, M::Surface},
        {"utensil_crock", "a utensil crock", {0.13f, 0.33f, 0.13f}, M::Surface},
        {"cutting_board", "a cutting board", {0.4f, 0.072f, 0.28f}, M::Surface},
        {"dish_rack", "a dish rack", {0.44f, 0.255f, 0.34f}, M::Surface},
        {"pot", "a pot", {0.3f, 0.186f, 0.22f}, M::Surface},
        {"frying_pan", "a frying pan", {0.436f, 0.071f, 0.27f}, M::Surface},
        {"canisters", "canisters", {0.342f, 0.237f, 0.112f}, M::Surface},
        {"paper_towel", "a paper towel roll", {0.16f, 0.31f, 0.16f}, M::Surface},
        {"wine_bottle", "a bottle of wine", {0.076f, 0.315f, 0.079f}, M::Surface},
        {"herb_pots", "pots of herbs", {0.328f, 0.198f, 0.108f}, M::Surface},
        {"beer_cans", "some beer", {0.222f, 0.122f, 0.172f}, M::Surface, L::Beer},
        {"pizza_box", "a pizza box", {0.4f, 0.053f, 0.4f}, M::Surface},
        {"ashtray", "an ashtray", {0.13f, 0.025f, 0.13f}, M::Surface},
        {"table_lamp", "a table lamp", {0.18f, 0.39f, 0.18f}, M::Surface},
        {"floor_lamp", "a floor lamp", {0.28f, 1.49f, 0.28f}, M::Floor, L::None, true},
        {"candles", "candlesticks", {0.22f, 0.33f, 0.1f}, M::Surface},
        {"vase_flowers", "a vase of flowers", {0.162f, 0.478f, 0.166f}, M::Surface},
        {"remote", "a remote", {0.05f, 0.021f, 0.18f}, M::Surface},
        {"game_console", "a games console", {0.36f, 0.097f, 0.301f}, M::Surface},
        {"picture_frame", "a photo", {0.15f, 0.2f, 0.099f}, M::Surface},
        {"throw_blanket", "a folded blanket", {0.5f, 0.07f, 0.36f}, M::Surface},
        {"cushion", "a floor cushion", {0.44f, 0.396f, 0.132f}, M::Floor},
        {"guitar", "a guitar", {0.36f, 1.169f, 0.271f}, M::Floor, L::None, true},
        {"dumbbells", "dumbbells", {0.087f, 0.3f, 0.22f}, M::Floor},
        {"toys", "toys", {0.337f, 0.16f, 0.45f}, M::Floor},
        {"pet_bed", "a pet bed", {0.83f, 0.137f, 0.528f}, M::Floor},
        {"trash_can", "a bin", {0.29f, 0.66f, 0.325f}, M::Floor, L::None, true},
        {"laundry_basket", "a laundry basket", {0.44f, 0.565f, 0.44f}, M::Floor, L::None, true},
        {"clothes_heap", "a heap of clothes", {0.629f, 0.106f, 0.569f}, M::Floor},
        {"shoes", "shoes", {0.21f, 0.084f, 0.26f}, M::Floor},
        {"sneakers", "sneakers", {0.226f, 0.09f, 0.28f}, M::Floor},
        {"umbrella_stand", "an umbrella stand", {0.22f, 0.91f, 0.22f}, M::Floor, L::None, true},
        {"coat_hooks", "coat hooks", {0.95f, 0.95f, 0.181f}, M::Wall},
        {"cardboard_boxes", "boxes", {0.5f, 0.602f, 0.4f}, M::Floor, L::None, true},
        {"art_blocks", "a painting", {0.62f, 0.82f, 0.033f}, M::Wall},
        {"art_lake", "a painting of the lake", {0.9f, 0.62f, 0.036f}, M::Wall},
        {"art_prairie", "a painting of the prairie", {0.7f, 0.5f, 0.036f}, M::Wall},
        {"art_grid", "a print", {0.56f, 0.76f, 0.033f}, M::Wall},
        {"art_poster", "a poster", {0.62f, 0.9f, 0.035f}, M::Wall},
        {"art_wide", "a wide painting", {1.2f, 0.5f, 0.036f}, M::Wall},
        {"mirror_round", "a mirror", {0.6f, 0.6f, 0.027f}, M::Wall},
        {"wall_clock", "a clock", {0.34f, 0.34f, 0.047f}, M::Wall},
        {"photo_frames", "family photos", {0.75f, 0.57f, 0.025f}, M::Wall},
        {"calendar", "a calendar", {0.3f, 0.46f, 0.008f}, M::Wall},
        {"towel_rail", "a towel", {0.624f, 0.512f, 0.075f}, M::Wall},
        {"towels", "towels", {0.32f, 0.15f, 0.24f}, M::Surface},
        {"toothbrush_cup", "toothbrushes", {0.158f, 0.18f, 0.076f}, M::Surface},
        {"shampoo", "shampoo", {0.174f, 0.244f, 0.036f}, M::Surface},
        {"toilet_paper", "toilet paper", {0.24f, 0.112f, 0.11f}, M::Floor},
        {"bath_mat", "a bath mat", {0.7f, 0.012f, 0.48f}, M::Floor},
        {"monitor", "a monitor", {0.6f, 0.47f, 0.18f}, M::Surface},
        {"keyboard", "a keyboard", {0.568f, 0.038f, 0.14f}, M::Surface},
        {"laptop", "a laptop", {0.32f, 0.216f, 0.271f}, M::Surface},
        {"desk_phone", "a desk phone", {0.224f, 0.084f, 0.264f}, M::Surface},
        {"pen_cup", "a cup of pens", {0.08f, 0.151f, 0.079f}, M::Surface},
        {"desk_plant", "a desk plant", {0.147f, 0.312f, 0.167f}, M::Surface},
        {"in_tray", "an in-tray", {0.28f, 0.11f, 0.34f}, M::Surface},
        {"desk_lamp", "a desk lamp", {0.29f, 0.36f, 0.14f}, M::Surface},
        {"wallet", "a wallet", {0.11f, 0.018f, 0.091f}, M::Surface, L::Wallet},
        {"cash_roll", "a roll of cash", {0.156f, 0.05f, 0.076f}, M::Surface, L::Cash},
        {"phone", "a phone", {0.074f, 0.009f, 0.156f}, M::Surface, L::Phone},
        {"watch", "a watch", {0.048f, 0.013f, 0.18f}, M::Surface, L::Watch},
        {"car_keys", "car keys", {0.048f, 0.014f, 0.14f}, M::Surface, L::Keys},
        {"pill_bottles", "pill bottles", {0.098f, 0.096f, 0.044f}, M::Surface, L::Pills},
        {"jewelry_box", "a jewelry box", {0.2f, 0.192f, 0.167f}, M::Surface, L::Jewelry},
        {"alarm_clock", "an alarm clock", {0.14f, 0.07f, 0.08f}, M::Surface},
        {"glasses", "glasses", {0.152f, 0.035f, 0.112f}, M::Surface},
    }};
    return t;
}

bool g_loaded = false;
std::array<glm::vec3, kPropCount> g_loadedSize{};

bool overlaps(const Rect& a, const Rect& b, float gap = 0.0f)
{
    return a.u0 < b.u1 + gap && b.u0 < a.u1 + gap && a.v0 < b.v1 + gap && b.v0 < a.v1 + gap;
}
bool inside(const Rect& a, const Rect& in, float pad = 0.0f)
{
    return a.u0 >= in.u0 - pad && a.u1 <= in.u1 + pad && a.v0 >= in.v0 - pad && a.v1 <= in.v1 + pad;
}

Rect footprint(glm::vec2 at, glm::vec2 front, glm::vec2 size)
{
    const float eu = std::abs(front.y) * size.x * 0.5f + std::abs(front.x) * size.y * 0.5f;
    const float ev = std::abs(front.x) * size.x * 0.5f + std::abs(front.y) * size.y * 0.5f;
    return {at.x - eu, at.y - ev, at.x + eu, at.y + ev};
}

float yawOf(glm::vec2 f) { return std::atan2(f.x, f.y); }
glm::vec2 dirOf(float yaw) { return {std::sin(yaw), std::cos(yaw)}; }
glm::vec2 sideFront(int side) // a wall's piece faces into the room
{
    switch (side) {
    case 0: return {0, 1};
    case 1: return {0, -1};
    case 2: return {1, 0};
    default: return {-1, 0};
    }
}

bool isHome(buildings::Use u)
{
    using U = buildings::Use;
    return u == U::House || u == U::TwoFlat || u == U::Greystone || u == U::Walkup || u == U::MixedUse || u == U::CornerShop ||
           u == U::Apartments || u == U::Loft;
}

// A top things can stand on: a table, a desk, a run of counter.
struct Surface {
    enum Kind : uint8_t { Coffee, Dining, Night, Side, Dresser, Desk, Counter, Range, TvTop, Vanity, Washer, Shelf };
    Kind kind;
    int room, floor;
    int on;            // piece index, or -(10 + kit index)
    glm::vec2 c;       // centre
    glm::vec2 f;       // its front (where people stand)
    float w, d;        // across its front, front to back
    float y;           // its top above the floor
    float clearance;   // headroom over it (wall cabinets)
    bool bottles = false; // a wine rack's shelf: bottles, not books
    std::vector<Rect> used;
    glm::vec2 local(float x, float z) const // x across (+ right), z from the middle (+ toward the front)
    {
        const glm::vec2 rt{f.y, -f.x};
        return c + rt * x + f * z;
    }
    Rect rect(float inset = 0.0f) const { return footprint(c, f, {w - 2.0f * inset, d - 2.0f * inset}); }
};

class Dresser {
public:
    Dresser(const FloorPlan& plan, const std::vector<Piece>& pieces, const std::vector<KitPart>& kit)
        : p(plan), pieces(pieces), kit(kit)
    {
        byRoom.resize(p.rooms.size());
        for (size_t i = 0; i < pieces.size(); ++i)
            if (pieces[i].room >= 0 && size_t(pieces[i].room) < p.rooms.size())
                byRoom[size_t(pieces[i].room)].push_back(int(i));
        households.reserve(p.units.size());
        for (size_t u = 0; u < p.units.size(); ++u)
            households.push_back(householdFor(p, int(u)));
        staff = householdFor(p, -1);
        makeSurfaces();
    }

    std::vector<PropPart> run()
    {
        for (size_t ri = 0; ri < p.rooms.size(); ++ri) {
            if (p.rooms[ri].floor >= p.floors)
                continue;
            room(int(ri));
        }
        return std::move(out);
    }

private:
    const FloorPlan& p;
    const std::vector<Piece>& pieces;
    const std::vector<KitPart>& kit;
    std::vector<std::vector<int>> byRoom;
    std::vector<Household> households;
    Household staff;
    std::vector<Surface> surfaces;
    std::vector<PropPart> out;
    // Per room while dressing it.
    int ri = -1;
    RoomRules rules;
    Random rng{1};
    const Household* hh = nullptr;
    std::vector<Rect> floorUsed;            // props on the floor
    std::vector<Rect> solidsExtra;          // the solid ones (walk test)
    struct WallUse { int side; float t0, t1, y0, y1; };
    std::vector<WallUse> wallUsed;

    glm::vec3 size(Prop pr) const { return propSize(pr); }

    // ---- Surfaces ----
    void addPiece(int i, Surface::Kind k, float y, float inset, float shrink = 1.0f)
    {
        const Piece& pc = pieces[size_t(i)];
        Surface s;
        s.kind = k;
        s.room = pc.room;
        s.floor = pc.floor;
        s.on = i;
        s.c = pc.at;
        s.f = pc.front();
        s.w = pc.size.x * shrink - 2.0f * inset;
        s.d = pc.size.y * shrink - 2.0f * inset;
        s.y = y;
        s.clearance = 2.0f;
        if (s.w > 0.12f && s.d > 0.08f)
            surfaces.push_back(s);
    }

    void makeSurfaces()
    {
        for (size_t i = 0; i < pieces.size(); ++i) {
            const Piece& pc = pieces[i];
            if (pc.fixture == Fixture::None) {
                const float h = topOf(pc.model, pc.look);
                if (h <= 0.0f)
                    continue; // a hand-built piece with no flat top
                switch (pc.model) {
                case FurnitureId::CoffeeTable:
                case FurnitureId::ModernCoffeeTable:
                case FurnitureId::IndustrialTable: addPiece(int(i), Surface::Coffee, h, 0.06f); break;
                case FurnitureId::DiningTable: addPiece(int(i), Surface::Dining, h, 0.05f); break;
                case FurnitureId::RoundTable: addPiece(int(i), Surface::Dining, h, 0.0f, 0.7f); break;
                case FurnitureId::Nightstand: addPiece(int(i), Surface::Night, h, 0.04f); break;
                case FurnitureId::SideTable: addPiece(int(i), Surface::Side, h, 0.0f, 0.72f); break;
                case FurnitureId::Sideboard: addPiece(int(i), Surface::Dresser, h, 0.05f); break;
                case FurnitureId::Dresser:
                    if (h < 1.35f)
                        addPiece(int(i), Surface::Dresser, h, 0.05f);
                    break;
                case FurnitureId::OfficeDesk: addPiece(int(i), Surface::Desk, h, 0.05f); break;
                case FurnitureId::Ottoman: addPiece(int(i), Surface::Side, h, 0.08f); break;
                default: break;
                }
                // A hand-built bookcase's or etagere's open shelves (under its top).
                if (pc.look != FurnitureId::Count)
                    for (const HandBuiltShelf& sh : handBuiltShelves(pc.look)) {
                        Surface s;
                        s.kind = Surface::Shelf;
                        s.room = pc.room;
                        s.floor = pc.floor;
                        s.on = int(i);
                        s.f = pc.front();
                        s.c = pc.at + glm::vec2(s.f.y, -s.f.x) * sh.across + s.f * sh.forward;
                        s.w = sh.width - 0.04f;
                        s.d = sh.depth - 0.02f;
                        s.y = sh.height;
                        s.clearance = sh.headroom;
                        s.bottles = furnitureInfo(pc.look).file.find("wine") != std::string::npos;
                        if (s.w > 0.15f && s.d > 0.1f)
                            surfaces.push_back(s);
                    }
            } else if (pc.fixture == Fixture::Counter) {
                addPiece(int(i), Surface::Counter, pc.height, 0.04f);
                Surface& s = surfaces.back();
                s.clearance = 2.0f;
                s.used.push_back(footprint(s.local(0.075f, 0.0f), s.f, {0.72f, s.d + 0.1f})); // the till
            } else if (pc.fixture == Fixture::WallShelf && pc.height <= 1.2f) {
                addPiece(int(i), Surface::Dresser, pc.height, 0.03f);
            } else if (pc.fixture == Fixture::TvStand) {
                addPiece(int(i), Surface::TvTop, kTvStandTop, 0.03f);
            }
        }
        // Kitchen counters, from the kit's cabinets (the range's top is pots only, the sink's none).
        for (size_t k = 0; k < kit.size(); ++k) {
            const KitPart& kp = kit[k];
            Surface::Kind kind;
            const glm::vec3 ks = kitSize(kp.kit);
            const glm::vec2 kf = sideFront(kp.facing);
            float top = kitSize(Kit::BaseWhite).y, inset = 0.04f;
            Rect basin{};
            bool hasBasin = false;
            switch (kp.kit) {
            case Kit::BaseWhite:
            case Kit::BaseSage:
            case Kit::BaseOak:
            case Kit::Dishwasher: kind = Surface::Counter; break;
            case Kit::Range: kind = Surface::Range; break;
            case Kit::VanityWhite:
            case Kit::VanityWalnut:
            case Kit::PedestalSink:
                kind = Surface::Vanity;
                top = kp.kit == Kit::PedestalSink ? 0.84f : 0.87f;
                inset = 0.0f;
                basin = footprint(kp.at, kf, {0.4f, ks.z});
                hasBasin = true;
                break;
            case Kit::Washer:
            case Kit::Dryer: kind = Surface::Washer; top = ks.y; break;
            case Kit::Tv: {
                // The set stands on its stand: keep its footprint clear.
                for (Surface& s : surfaces)
                    if (s.kind == Surface::TvTop && s.floor == kp.floor && s.rect().contains(kp.at, 0.05f))
                        s.used.push_back(footprint(kp.at, kf, {ks.x * kp.scaleX + 0.04f, ks.z + 0.02f}));
                continue;
            }
            default: continue;
            }
            Surface s;
            s.kind = kind;
            s.floor = kp.floor;
            s.room = p.roomAt(kp.floor, kp.at);
            s.on = -(10 + int(k));
            s.c = kp.at;
            s.f = sideFront(kp.facing); // facing 0..3 as a Piece's: 0 +v, 1 -v, 2 +u, 3 -u
            s.w = ks.x * kp.scaleX - inset;
            s.d = ks.z - 0.08f;
            s.y = top;
            s.clearance = kind == Surface::Vanity ? 1.15f - top - 0.02f // the medicine cabinet
                          : kind == Surface::Washer ? 2.0f
                                                    : 1.45f - top - 0.02f; // up to the wall cabinets
            if (hasBasin) {
                // The basin and the taps behind it.
                s.d = ks.z - 0.04f;
                s.used.push_back(basin);
            }
            if (s.room >= 0)
                surfaces.push_back(s);
        }
    }

    std::vector<Surface*> surfacesIn(int room, std::initializer_list<Surface::Kind> kinds)
    {
        std::vector<Surface*> r;
        for (Surface& s : surfaces)
            if (s.room == room && std::find(kinds.begin(), kinds.end(), s.kind) != kinds.end())
                r.push_back(&s);
        return r;
    }

    // Puts a prop on a top at local (x, z), turned by `turn` from the top's front.
    bool put(Surface& s, Prop pr, float x, float z, float turn = 0.0f)
    {
        const glm::vec3 sz = size(pr);
        if (sz.y > s.clearance)
            return false;
        PropPart pp;
        pp.prop = pr;
        pp.room = s.room;
        pp.floor = s.floor;
        pp.at = s.local(x, z);
        pp.y = s.y;
        pp.yaw = yawOf(s.f) + turn;
        pp.on = s.on;
        pp.seed = rng.next();
        const Rect r = pp.rect();
        if (!inside(r, s.rect(), 0.005f))
            return false;
        for (const Rect& u : s.used)
            if (overlaps(r, u, 0.015f))
                return false;
        s.used.push_back(r);
        out.push_back(pp);
        return true;
    }
    // Anywhere on it that's free: near the back (`back`), the front, or anywhere.
    enum Where { Anywhere, Back, Front, Left, Right, Middle };
    bool scatter(Surface& s, Prop pr, Where where = Anywhere, float jitter = 0.35f)
    {
        const glm::vec3 sz = size(pr);
        for (int attempt = 0; attempt < 24; ++attempt) {
            const float turn = rng.range(-jitter, jitter);
            const float hx = std::max(0.0f, (s.w - sz.x) * 0.5f - 0.02f), hz = std::max(0.0f, (s.d - sz.z) * 0.5f - 0.02f);
            float x = rng.range(-hx, hx), z = rng.range(-hz, hz);
            switch (where) {
            case Back: z = -hz + rng.range(0.0f, std::min(0.06f, hz)); break;
            case Front: z = hz - rng.range(0.0f, std::min(0.06f, hz)); break;
            case Left: x = -hx + rng.range(0.0f, std::min(0.1f, hx)); break;
            case Right: x = hx - rng.range(0.0f, std::min(0.1f, hx)); break;
            case Middle: x *= 0.3f; z *= 0.3f; break;
            default: break;
            }
            if (put(s, pr, x, z, turn))
                return true;
        }
        return false;
    }

    // ---- Walls ----
    float ceiling(int floor) const { return p.storeyHeight(floor) - p.shell.slab; }

    // A prop hung on a wall of the room: centred near `pref` (0..1 along it),
    // its bottom at `y0` or higher (over what stands against the wall).
    bool hang(Prop pr, int side, float pref, float y0, bool overFurniture = true)
    {
        const Room& room = p.rooms[size_t(ri)];
        const glm::vec3 sz = size(pr);
        const Rect& in = rules.in;
        const float a0 = side <= 1 ? in.u0 : in.v0, a1 = side <= 1 ? in.u1 : in.v1;
        if (a1 - a0 < sz.x + 0.3f)
            return false;
        const float top = ceiling(room.floor) - 0.12f;
        const float target = a0 + 0.15f + sz.x * 0.5f + (a1 - a0 - 0.3f - sz.x) * std::clamp(pref, 0.0f, 1.0f);
        std::vector<float> ts;
        for (float t = a0 + 0.15f + sz.x * 0.5f; t <= a1 - 0.15f - sz.x * 0.5f + 1e-4f; t += 0.05f)
            ts.push_back(t);
        std::sort(ts.begin(), ts.end(), [&](float x, float y) { return std::abs(x - target) < std::abs(y - target); });
        // The kit parts by this room (once, not per spot tried): their footprints, and
        // whether they stand tall from the floor (fridges, showers).
        struct KitNear { Rect r; bool tall; };
        std::vector<KitNear> kitNear;
        const Rect around{in.u0 - 1.5f, in.v0 - 1.5f, in.u1 + 1.5f, in.v1 + 1.5f};
        for (const KitPart& kp : kit) {
            if (kp.floor != room.floor)
                continue;
            const glm::vec3 ks = kitSize(kp.kit);
            const Rect kr = footprint(kp.at, sideFront(kp.facing), {ks.x * kp.scaleX, ks.z});
            if (overlaps(kr, around, 0.0f))
                kitNear.push_back({kr, kp.y + ks.y > 1.3f && kp.y < 0.5f});
        }
        for (float t : ts) {
            const float t0 = t - sz.x * 0.5f, t1 = t + sz.x * 0.5f;
            bool ok = true;
            for (const WallSpan& w : rules.windows)
                if (w.side == side && t0 < w.t1 + 0.12f && w.t0 - 0.12f < t1)
                    ok = false;
            for (const WallSpan& d : rules.doors)
                if (d.side == side && t0 < d.t1 + 0.15f && d.t0 - 0.15f < t1)
                    ok = false;
            if (!ok)
                continue;
            // What stands against this stretch of wall: hang over it, or not at all.
            float bottom = y0;
            const Rect strip = band(side, t0, t1, 0.45f);
            for (int i : byRoom[size_t(ri)]) {
                const Piece& pc = pieces[size_t(i)];
                if (!pc.solid() || pieceTucks(pc) || !overlaps(pc.rect(), strip, -0.01f))
                    continue;
                const float h = pc.fixture == Fixture::None ? furnitureSize(pc.shown()).y : pc.height;
                const bool bed = pc.fixture == Fixture::None && pc.model == FurnitureId::Bed; // over the headboard is fine
                if (!overFurniture || (h > 1.3f && !bed))
                    ok = false;
                bottom = std::max(bottom, h + (bed ? 0.12f : 0.22f));
            }
            const Rect wide = band(side, t0 - 0.25f, t1 + 0.25f, 0.95f);
            for (const KitNear& k : kitNear) {
                if (overlaps(k.r, strip, -0.01f))
                    ok = false; // kitchen walls are cabinets and tile
                if (k.tall && overlaps(k.r, wide, -0.01f))
                    ok = false; // not squeezed in beside a fridge or a tub's shower
            }
            for (const Rect& r : floorUsed)
                if (overlaps(r, strip, -0.01f))
                    bottom = std::max(bottom, 1.0f);
            if (!ok || bottom + sz.y > top)
                continue;
            for (const WallUse& u : wallUsed)
                if (u.side == side && t0 < u.t1 + 0.2f && u.t0 - 0.2f < t1 && bottom < u.y1 + 0.1f && u.y0 - 0.1f < bottom + sz.y)
                    ok = false;
            if (!ok)
                continue;
            PropPart pp;
            pp.prop = pr;
            pp.room = ri;
            pp.floor = room.floor;
            const glm::vec2 f = sideFront(side);
            const float d = sz.z * 0.5f + 0.005f;
            switch (side) {
            case 0: pp.at = {t, in.v0 + d}; break;
            case 1: pp.at = {t, in.v1 - d}; break;
            case 2: pp.at = {in.u0 + d, t}; break;
            default: pp.at = {in.u1 - d, t}; break;
            }
            pp.y = bottom;
            pp.yaw = yawOf(f);
            pp.seed = rng.next();
            out.push_back(pp);
            wallUsed.push_back({side, t0, t1, bottom, bottom + sz.y});
            return true;
        }
        return false;
    }
    bool hangAny(Prop pr, float y0, float pref = 0.5f, bool overFurniture = true)
    {
        int sides[4] = {0, 1, 2, 3};
        for (int i = 3; i > 0; --i)
            std::swap(sides[i], sides[rng.range(0, i)]);
        // The longest blind wall first.
        std::sort(sides, sides + 4, [&](int a, int b) { return wallScore(a) > wallScore(b); });
        for (int s : sides)
            if (hang(pr, s, pref, y0, overFurniture))
                return true;
        return false;
    }
    float wallScore(int side) const
    {
        const Rect& in = rules.in;
        float score = side <= 1 ? in.width() : in.depth();
        for (const WallSpan& w : rules.windows)
            if (w.side == side)
                score -= w.t1 - w.t0;
        for (const WallSpan& d : rules.doors)
            if (d.side == side)
                score -= 1.0f;
        return score;
    }
    // A strip along a wall, `d` into the room, between t0 and t1 along it.
    Rect band(int side, float t0, float t1, float d) const
    {
        const Rect& in = rules.in;
        switch (side) {
        case 0: return {t0, in.v0, t1, in.v0 + d};
        case 1: return {t0, in.v1 - d, t1, in.v1};
        case 2: return {in.u0, t0, in.u0 + d, t1};
        default: return {in.u1 - d, t0, in.u1, t1};
        }
    }

    // ---- Floor ----
    // On the floor against a wall, its back to it, as near `near` as it goes.
    bool floorAt(Prop pr, glm::vec2 near, float maxDist = 99.0f, bool turnFree = false)
    {
        const Room& room = p.rooms[size_t(ri)];
        const glm::vec3 sz = size(pr);
        const Rect& in = rules.in;
        struct Cand { float d; glm::vec2 at; glm::vec2 f; };
        std::vector<Cand> cands;
        for (int side = 0; side < 4; ++side) {
            const float a0 = side <= 1 ? in.u0 : in.v0, a1 = side <= 1 ? in.u1 : in.v1;
            const float off = sz.z * 0.5f + 0.03f;
            for (float t = a0 + sz.x * 0.5f + 0.03f; t <= a1 - sz.x * 0.5f - 0.03f; t += 0.1f) {
                glm::vec2 at;
                switch (side) {
                case 0: at = {t, in.v0 + off}; break;
                case 1: at = {t, in.v1 - off}; break;
                case 2: at = {in.u0 + off, t}; break;
                default: at = {in.u1 - off, t}; break;
                }
                const float d = glm::length(at - near);
                if (d <= maxDist)
                    cands.push_back({d + rng.range(0.0f, 0.15f), at, sideFront(side)});
            }
        }
        std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.d < b.d; });
        int tried = 0;
        for (const Cand& c : cands) {
            if (++tried > 60)
                break;
            PropPart pp;
            pp.prop = pr;
            pp.room = ri;
            pp.floor = room.floor;
            pp.at = c.at;
            pp.y = 0.0f;
            pp.yaw = yawOf(c.f) + (turnFree ? rng.range(-0.6f, 0.6f) : rng.range(-0.12f, 0.12f));
            pp.seed = rng.next();
            const Rect r = pp.rect();
            if (!floorFree(r, pr))
                continue;
            if (propSolid(pr)) {
                solidsExtra.push_back(r);
                if (!walkableWith(p, ri, roomPieces(), solidsExtra)) {
                    solidsExtra.pop_back();
                    continue;
                }
            }
            floorUsed.push_back(r);
            out.push_back(pp);
            return true;
        }
        return false;
    }
    bool floorFree(const Rect& r, Prop pr) const
    {
        if (!inside(r, rules.in, 0.0f))
            return false;
        for (const Rect& z : rules.doorZones)
            if (overlaps(r, z, 0.02f))
                return false;
        for (const Rect& z : rules.lowZones)
            if (overlaps(r, z))
                return false;
        if (size(pr).y > 1.0f)
            for (const Rect& z : rules.tallZones)
                if (overlaps(r, z))
                    return false;
        for (int i : byRoom[size_t(ri)]) {
            const Piece& pc = pieces[size_t(i)];
            if (pc.fixture == Fixture::Rug && pr != Prop::BathMat)
                continue; // things stand on rugs
            if (overlaps(r, pc.rect(), 0.03f))
                return false;
            // Chairs pulled out: keep clear of a table's sides too.
        }
        for (const KitPart& kp : kit)
            if (kp.floor == p.rooms[size_t(ri)].floor && kp.y < 0.5f &&
                overlaps(r, footprint(kp.at, sideFront(kp.facing), {kitSize(kp.kit).x * kp.scaleX, kitSize(kp.kit).z}), 0.03f))
                return false;
        for (const Rect& u : floorUsed)
            if (overlaps(r, u, 0.04f))
                return false;
        return true;
    }
    std::vector<Piece> roomPieces() const
    {
        std::vector<Piece> r;
        for (int i : byRoom[size_t(ri)])
            r.push_back(pieces[size_t(i)]);
        return r;
    }
    glm::vec2 doorPoint() const
    {
        // The middle of the room's main door, a little inside.
        if (rules.doorZones.empty())
            return rules.in.centre();
        return rules.doorZones.front().centre();
    }
    const Piece* findPiece(std::initializer_list<FurnitureId> ms) const
    {
        for (int i : byRoom[size_t(ri)])
            if (pieces[size_t(i)].fixture == Fixture::None && std::find(ms.begin(), ms.end(), pieces[size_t(i)].model) != ms.end())
                return &pieces[size_t(i)];
        return nullptr;
    }
    const Piece* findFixture(Fixture f) const
    {
        for (int i : byRoom[size_t(ri)])
            if (pieces[size_t(i)].fixture == f)
                return &pieces[size_t(i)];
        return nullptr;
    }

    Prop pick(std::initializer_list<Prop> ps) { return *(ps.begin() + rng.range(0, int(ps.size()) - 1)); }
    // A picture for this room's walls: never one already hanging in it. Posters are for
    // the young and broke; money buys paintings and wide canvases.
    Prop art()
    {
        auto hung = [&](Prop pr) {
            for (const PropPart& pp : out)
                if (pp.room == ri && pp.prop == pr)
                    return true;
            return false;
        };
        std::vector<Prop> choice;
        if (hh->wealth < 0.3f)
            choice = {Prop::ArtPoster, Prop::ArtPoster, Prop::ArtGrid, Prop::ArtBlocks, Prop::ArtLake};
        else if (hh->wealth < 0.6f)
            choice = {Prop::ArtBlocks, Prop::ArtLake, Prop::ArtPrairie, Prop::ArtGrid, Prop::ArtPoster};
        else
            choice = {Prop::ArtLake, Prop::ArtPrairie, Prop::ArtBlocks, Prop::ArtWide, Prop::ArtGrid};
        std::erase_if(choice, hung);
        if (choice.empty())
            return Prop::PhotoFrames;
        return choice[size_t(rng.range(0, int(choice.size()) - 1))];
    }
    float mess() const { return 1.0f - hh->tidy; }

    // ---- Rooms ----
    void room(int index)
    {
        ri = index;
        const Room& room = p.rooms[size_t(index)];
        rules = roomRules(p, index);
        rng = Random(hashOf(p.seed, 0xC1A77E5u, uint64_t(index)));
        hh = room.unit >= 0 && size_t(room.unit) < households.size() ? &households[size_t(room.unit)] : &staff;
        floorUsed.clear();
        solidsExtra.clear();
        wallUsed.clear();
        const Condition cond = unitCondition(p, room.unit);
        if (cond.burnt)
            return; // burnt out: what was here is ash (the soot and char are Wear's)
        if (hh->vacant && !hh->squat) {
            if (cond.upkeep == Upkeep::Derelict)
                leftBehind(); // long empty: what the last people and the scrappers left
            return;           // between tenants: swept and empty
        }
        if (hh->squat) {
            squat();
            return;
        }
        switch (room.kind) {
        case RoomKind::Living: living(); break;
        case RoomKind::Dining: dining(); break;
        case RoomKind::Kitchen: kitchen(); break;
        case RoomKind::Bedroom: bedroom(); break;
        case RoomKind::HotelRoom: hotelRoom(); break;
        case RoomKind::Bath: bath(); break;
        case RoomKind::Washroom: washroom(); break;
        case RoomKind::Hall: hall(); break;
        case RoomKind::Closet: closet(); break;
        case RoomKind::Porch: porch(); break;
        case RoomKind::OpenOffice:
        case RoomKind::Office:
        case RoomKind::BackOffice: office(); break;
        case RoomKind::Meeting: meeting(); break;
        case RoomKind::Breakroom: breakroom(); break;
        case RoomKind::Lobby: lobby(); break;
        case RoomKind::Loft: loft(); break;
        case RoomKind::Workshop: workshop(); break;
        case RoomKind::StockRoom:
        case RoomKind::Warehouse: storage(); break;
        case RoomKind::ShopFloor: shop(); break;
        default: break;
        }
        shelves();
    }

    // Open shelves: books in rows along them (binders in offices, boxes in workshops), now and then a
    // stack lying flat, a frame, a plant or a candle in a gap; fuller where someone reads.
    void shelves()
    {
        const Room& room = p.rooms[size_t(ri)];
        const bool office = room.kind == RoomKind::OpenOffice || room.kind == RoomKind::Office || room.kind == RoomKind::BackOffice ||
                            room.kind == RoomKind::Meeting;
        const bool store = room.kind == RoomKind::Workshop || room.kind == RoomKind::Warehouse || room.kind == RoomKind::StockRoom;
        const float full = office || store ? 0.8f : std::clamp(0.45f + (hh->reader ? 0.4f : 0.0f) + 0.15f * hh->tidy, 0.3f, 0.95f);
        for (Surface* s : surfacesIn(ri, {Surface::Shelf})) {
            const int rows = std::max(1, int(s->w / 0.3f));
            if (s->bottles) { // laid in the rack's bays
                for (int k = 0; k < rows * 2; ++k)
                    if (rng.chance(full))
                        scatter(*s, Prop::WineBottle, Anywhere, 0.1f);
                continue;
            }
            for (int k = 0; k < rows; ++k) {
                if (!rng.chance(full))
                    continue;
                Prop pr = store ? Prop::CardboardBoxes : office ? (rng.chance(0.7f) ? Prop::BindersRow : Prop::BooksRow) : Prop::BooksRow;
                if (!store && !office && rng.chance(0.12f))
                    pr = rng.chance(0.5f) ? Prop::BookStack : rng.chance(0.5f) ? Prop::PictureFrame : rng.chance(0.5f) ? Prop::DeskPlant : Prop::Candles;
                scatter(*s, pr, pr == Prop::BooksRow || pr == Prop::BindersRow ? Back : Anywhere, pr == Prop::BooksRow ? 0.02f : 0.25f);
            }
        }
    }

    // A long-empty flat: boxes, a bag of rubbish, cans, a heap of old clothes, against the walls.
    void leftBehind()
    {
        const Room& room = p.rooms[size_t(ri)];
        if (!habitable(room.kind) && room.kind != RoomKind::Hall && room.kind != RoomKind::Porch && room.kind != RoomKind::StairHall)
            return;
        const glm::vec2 c = room.r.centre();
        const Prop junk[] = {Prop::CardboardBoxes, Prop::PizzaBox, Prop::BeerCans, Prop::ClothesHeap, Prop::PaperStack,
                             Prop::Magazines, Prop::TrashCan, Prop::Shoes};
        const int n = rng.range(1, 4);
        for (int k = 0; k < n; ++k)
            floorAt(junk[rng.next() % 8], c + glm::vec2(rng.range(-3.0f, 3.0f), rng.range(-3.0f, 3.0f)), 99.0f, true);
    }
    // Someone sleeping rough in a derelict building: a nest of what they have.
    void squat()
    {
        leftBehind();
        const Room& room = p.rooms[size_t(ri)];
        if (room.kind != RoomKind::Living && room.kind != RoomKind::Bedroom && room.kind != RoomKind::Loft)
            return;
        const glm::vec2 c = room.r.centre();
        floorAt(Prop::ThrowBlanket, c, 99.0f, true);
        floorAt(Prop::BeerCans, c, 99.0f, true);
        floorAt(Prop::Candles, c, 99.0f, true);
        if (rng.chance(0.6f))
            floorAt(Prop::Ashtray, c, 99.0f, true);
        if (rng.chance(0.5f))
            floorAt(Prop::LaundryBasket, c, 99.0f, true);
    }

    void living()
    {
        const Household& h = *hh;
        for (Surface* s : surfacesIn(ri, {Surface::Coffee})) {
            scatter(*s, Prop::Remote, Anywhere, 0.6f);
            if (h.reader || rng.chance(0.5f))
                scatter(*s, rng.chance(0.5f) ? Prop::BookStack : Prop::Magazines, Anywhere, 0.4f);
            if (rng.chance(0.4f + 0.4f * mess()))
                scatter(*s, Prop::Mug, Anywhere, kPi);
            if (mess() > 0.5f && rng.chance(0.6f))
                scatter(*s, Prop::Mug, Anywhere, kPi);
            if (h.drinker && rng.chance(0.4f + 0.5f * mess()))
                scatter(*s, Prop::BeerCans, Anywhere, kPi);
            if (mess() > 0.55f && rng.chance(0.55f))
                scatter(*s, Prop::PizzaBox, Anywhere, 0.5f);
            if (h.smoker)
                scatter(*s, Prop::Ashtray, Anywhere, kPi);
            if (h.tidy > 0.6f && rng.chance(0.6f))
                scatter(*s, rng.chance(0.5f) ? Prop::Candles : Prop::VaseFlowers, Middle, 0.3f);
            if (rng.chance(0.25f))
                scatter(*s, Prop::Phone, Anywhere, 0.8f);
            if (rng.chance(0.15f))
                scatter(*s, Prop::CarKeys, Anywhere, kPi);
        }
        for (Surface* s : surfacesIn(ri, {Surface::TvTop})) {
            if (h.gamer && !scatter(*s, Prop::GameConsole, rng.chance(0.5f) ? Left : Right, 0.1f))
                floorAt(Prop::GameConsole, s->c, 1.4f); // stood on the floor beside the stand
            if (rng.chance(0.6f))
                scatter(*s, Prop::PictureFrame, rng.chance(0.5f) ? Left : Right, 0.3f);
            if (h.reader && rng.chance(0.6f))
                scatter(*s, Prop::BookStack, Anywhere, 0.3f);
            if (rng.chance(0.4f))
                scatter(*s, Prop::DeskPlant, Anywhere, kPi);
        }
        for (Surface* s : surfacesIn(ri, {Surface::Side, Surface::Night})) {
            if (s->on >= 0 && pieces[size_t(s->on)].model == FurnitureId::Ottoman) {
                if (rng.chance(0.6f))
                    scatter(*s, Prop::ThrowBlanket, Middle, 0.3f);
                else
                    scatter(*s, rng.chance(0.5f) ? Prop::Magazines : Prop::BookStack, Anywhere, 0.4f);
                continue;
            }
            scatter(*s, Prop::TableLamp, Middle, kPi);
            if (rng.chance(0.5f))
                scatter(*s, h.reader ? Prop::BookStack : Prop::Mug, Anywhere, 0.6f);
        }
        for (Surface* s : surfacesIn(ri, {Surface::Dresser})) {
            scatter(*s, Prop::TableLamp, rng.chance(0.5f) ? Left : Right, kPi);
            scatter(*s, h.tidy > 0.5f ? Prop::VaseFlowers : Prop::BooksRow, Anywhere, 0.2f);
            scatter(*s, Prop::PictureFrame, Anywhere, 0.4f);
        }
        // Walls: a big picture over the sofa, more if they care.
        if (const Piece* sofa = findPiece({FurnitureId::Sofa, FurnitureId::SofaChesterfield, FurnitureId::SofaSectional})) {
            const int side = sideOf(*sofa);
            if (side >= 0)
                hang(rng.chance(h.wealth > 0.6f ? 0.6f : 0.4f) ? Prop::ArtWide : art(), side, along(side, sofa->at), 1.15f);
        }
        hangAny(art(), 1.25f, rng.range(0.2f, 0.8f));
        if (h.tidy > 0.5f || h.wealth > 0.5f)
            hangAny(rng.chance(0.5f) ? Prop::PhotoFrames : art(), 1.2f, rng.range(0.2f, 0.8f));
        if (rng.chance(0.35f))
            hangAny(Prop::WallClock, 1.7f, rng.range(0.1f, 0.9f));
        // The floor: a lamp in a corner, their things.
        if (h.wealth > 0.35f || rng.chance(0.4f))
            floorAt(Prop::FloorLamp, corner());
        if (h.musician)
            floorAt(Prop::Guitar, corner(), 99.0f);
        if (h.kids)
            floorAt(Prop::Toys, rules.in.centre(), 99.0f, true);
        if ((h.kids || h.gamer) && rng.chance(0.5f))
            floorAt(Prop::Cushion, rules.in.centre(), 99.0f, true); // a floor cushion
        if (h.pet)
            floorAt(Prop::PetBed, corner(), 99.0f);
        if (h.fit && rng.chance(0.5f))
            floorAt(Prop::Dumbbells, corner());
        if (mess() > 0.6f && rng.chance(0.4f))
            floorAt(Prop::CardboardBoxes, corner());
    }

    void dining()
    {
        const Household& h = *hh;
        for (Surface* s : surfacesIn(ri, {Surface::Dining})) {
            // A tidy household sets the table: a place at every chair.
            bool set = false;
            if (h.tidy > 0.65f && rng.chance(0.7f)) {
                for (int i : byRoom[size_t(ri)]) {
                    const Piece& ch = pieces[size_t(i)];
                    if (!pieceTucks(ch))
                        continue;
                    const glm::vec2 toChair = ch.at - s->c;
                    // In the table's own frame.
                    const glm::vec2 rt{s->f.y, -s->f.x};
                    const float x = glm::dot(toChair, rt), z = glm::dot(toChair, s->f);
                    const float lx = std::clamp(x, -s->w * 0.5f + 0.24f, s->w * 0.5f - 0.24f);
                    const float lz = std::clamp(z, -s->d * 0.5f + 0.18f, s->d * 0.5f - 0.18f);
                    // The plate faces the chair.
                    const float turn = std::atan2(glm::dot(glm::normalize(toChair), rt), glm::dot(glm::normalize(toChair), s->f));
                    // Its local x/z depend on which edge it's on: pull it to that edge.
                    float px = lx, pz = lz;
                    if (std::abs(z) / std::max(0.01f, s->d) > std::abs(x) / std::max(0.01f, s->w))
                        pz = z > 0 ? s->d * 0.5f - 0.17f : -s->d * 0.5f + 0.17f;
                    else
                        px = x > 0 ? s->w * 0.5f - 0.17f : -s->w * 0.5f + 0.17f;
                    // A setting turned to face the chair: snap to the nearest quarter turn.
                    const float snapped = std::round(turn / (kPi * 0.5f)) * (kPi * 0.5f);
                    set = put(*s, Prop::PlateSetting, px, pz, snapped) || set;
                }
            }
            if (set)
                scatter(*s, rng.chance(0.5f) ? Prop::Candles : Prop::VaseFlowers, Middle, 0.2f);
            else {
                scatter(*s, Prop::FruitBowl, Middle, kPi);
                if (h.drinker || rng.chance(0.3f))
                    scatter(*s, Prop::WineBottle, Anywhere, kPi);
                if (mess() > 0.4f) {
                    scatter(*s, rng.chance(0.5f) ? Prop::PaperStack : Prop::Magazines, Anywhere, 0.5f);
                    scatter(*s, Prop::Mug, Anywhere, kPi);
                }
                if (h.homeOffice)
                    scatter(*s, Prop::Laptop, Anywhere, 0.4f);
            }
        }
        for (Surface* s : surfacesIn(ri, {Surface::Dresser, Surface::Side})) {
            if (h.reader && rng.chance(0.5f))
                scatter(*s, Prop::BooksRow, Back, 0.03f);
            scatter(*s, Prop::Candles, Anywhere, 0.2f);
            scatter(*s, rng.chance(0.5f) ? Prop::FruitBowl : Prop::VaseFlowers, Anywhere, 0.3f);
            if (h.drinker)
                scatter(*s, Prop::WineBottle, Anywhere, kPi);
        }
        hangAny(art(), 1.3f, rng.range(0.3f, 0.7f));
        if (rng.chance(0.4f))
            hangAny(Prop::MirrorRound, 1.3f);
    }

    void kitchen()
    {
        const Household& h = *hh;
        auto counters = surfacesIn(ri, {Surface::Counter});
        // Shuffle (keep it deterministic), longest pieces of counter first.
        std::sort(counters.begin(), counters.end(), [](const Surface* a, const Surface* b) { return a->w > b->w; });
        // The sink's neighbours get the dish rack; the range gets the pots.
        Surface* bySink = nullptr;
        for (const KitPart& kp : kit) {
            if (kp.kit != Kit::SinkWhite && kp.kit != Kit::SinkSage && kp.kit != Kit::SinkOak)
                continue;
            if (p.roomAt(kp.floor, kp.at) != ri)
                continue;
            float best = 9.0f;
            for (Surface* s : counters) {
                const float d = glm::length(s->c - kp.at);
                if (d < best) {
                    best = d;
                    bySink = s;
                }
            }
        }
        auto first = [&](Prop pr, Where w, float jit) {
            for (Surface* s : counters)
                if (scatter(*s, pr, w, jit))
                    return true;
            return false;
        };
        if (bySink && (mess() > 0.25f || rng.chance(0.5f)))
            scatter(*bySink, Prop::DishRack, Anywhere, 0.1f);
        first(Prop::Kettle, Back, 0.5f);
        if (rng.chance(0.7f))
            first(Prop::Toaster, Back, 0.15f);
        if (rng.chance(0.6f))
            first(Prop::CoffeeMaker, Back, 0.1f);
        first(Prop::KnifeBlock, Back, 0.3f);
        if (h.cook || rng.chance(0.4f))
            first(Prop::UtensilCrock, Back, kPi);
        if (rng.chance(0.6f))
            first(Prop::Canisters, Back, 0.05f);
        if (rng.chance(0.5f))
            first(Prop::PaperTowel, Back, kPi);
        if (h.cook)
            first(Prop::CuttingBoard, Front, 0.2f);
        if (rng.chance(0.5f))
            first(Prop::FruitBowl, Anywhere, kPi);
        if (h.cook && rng.chance(0.6f))
            first(Prop::HerbPots, Back, 0.05f);
        if (h.drinker)
            first(Prop::WineBottle, Back, kPi);
        if (mess() > 0.5f) {
            first(Prop::Mug, Anywhere, kPi);
            first(Prop::Mug, Anywhere, kPi);
        }
        if (h.drinker && mess() > 0.5f)
            first(Prop::BeerCans, Anywhere, kPi);
        if (rng.chance(0.2f))
            first(Prop::Phone, Front, 0.6f);
        for (Surface* s : surfacesIn(ri, {Surface::Range})) {
            if (h.cook || mess() > 0.5f)
                put(*s, Prop::Pot, -s->w * 0.22f, -0.13f, rng.range(-0.4f, 0.4f));
            if (h.cook && rng.chance(0.6f))
                put(*s, Prop::FryingPan, s->w * 0.12f, 0.135f, rng.range(-0.15f, 0.15f)) ||
                    put(*s, Prop::FryingPan, 0.0f, 0.0f, rng.range(-0.15f, 0.15f));
        }
        // Dining in the kitchen (a table off the run).
        for (Surface* s : surfacesIn(ri, {Surface::Dining})) {
            scatter(*s, rng.chance(0.6f) ? Prop::FruitBowl : Prop::VaseFlowers, Middle, kPi);
            if (mess() > 0.4f)
                scatter(*s, Prop::Mug, Anywhere, kPi);
            if (rng.chance(0.3f))
                scatter(*s, Prop::Magazines, Anywhere, 0.4f);
        }
        hangAny(Prop::Calendar, 1.25f, rng.range(0.1f, 0.9f), false);
        if (rng.chance(0.5f))
            hangAny(Prop::WallClock, 1.75f, rng.range(0.1f, 0.9f), false);
        floorAt(Prop::TrashCan, kitchenEnd(), 2.5f);
        if (h.pet)
            floorAt(Prop::PetBed, corner(), 99.0f);
    }

    void bedroom()
    {
        const Household& h = *hh;
        auto nights = surfacesIn(ri, {Surface::Night});
        for (size_t i = 0; i < nights.size(); ++i) {
            Surface& s = *nights[i];
            scatter(s, Prop::TableLamp, Back, kPi);
            if (i == 0) {
                scatter(s, Prop::AlarmClock, Anywhere, 0.4f);
                scatter(s, Prop::Phone, Front, 0.5f);
                if (rng.chance(0.5f))
                    scatter(s, Prop::Watch, Anywhere, kPi);
                if (rng.chance(0.4f))
                    scatter(s, Prop::Wallet, Anywhere, kPi);
                if (rng.chance(0.2f))
                    scatter(s, Prop::PillBottles, Anywhere, kPi);
            } else {
                if (h.reader || rng.chance(0.4f))
                    scatter(s, Prop::BookStack, Anywhere, 0.4f);
                if (rng.chance(0.3f))
                    scatter(s, Prop::PictureFrame, Anywhere, 0.4f);
                if (rng.chance(0.12f + 0.2f * h.wealth))
                    scatter(s, Prop::JewelryBox, Anywhere, 0.3f);
                if (rng.chance(0.08f + 0.12f * h.wealth))
                    scatter(s, Prop::CashRoll, Anywhere, kPi); // the rainy-day roll
                if (rng.chance(0.5f))
                    scatter(s, Prop::Glasses, Anywhere, kPi);
                if (rng.chance(0.3f))
                    scatter(s, Prop::Mug, Anywhere, kPi);
            }
        }
        for (Surface* s : surfacesIn(ri, {Surface::Dresser})) {
            if (rng.chance(0.4f))
                scatter(*s, Prop::ThrowBlanket, Anywhere, 0.2f);
            if (h.wealth > 0.3f || rng.chance(0.5f))
                scatter(*s, Prop::JewelryBox, Anywhere, 0.3f);
            scatter(*s, Prop::PictureFrame, Anywhere, 0.4f);
            if (rng.chance(0.15f + 0.2f * h.wealth))
                scatter(*s, Prop::CashRoll, Anywhere, kPi);
            if (rng.chance(0.3f))
                scatter(*s, Prop::CarKeys, Front, kPi);
            if (mess() > 0.5f)
                scatter(*s, Prop::Mug, Anywhere, kPi);
        }
        for (Surface* s : surfacesIn(ri, {Surface::Desk, Surface::Side}))
            desk(*s, true);
        // Over the bed.
        if (const Piece* bed = findPiece({FurnitureId::Bed})) {
            const int side = sideOf(*bed);
            if (side >= 0)
                hang(rng.chance(0.5f) ? Prop::ArtWide : Prop::ArtPrairie, side, along(side, bed->at), 1.35f) ||
                    hang(Prop::PhotoFrames, side, along(side, bed->at), 1.35f);
            // Shoes by the bed, a heap of clothes if they're messy.
            floorAt(rng.chance(0.5f) ? Prop::Shoes : Prop::Sneakers, bed->at + bed->front() * (bed->size.y * 0.5f), 2.0f, true);
        }
        if (rng.chance(0.5f))
            hangAny(Prop::MirrorRound, 1.1f, rng.range(0.2f, 0.8f), false);
        if (mess() > 0.45f)
            floorAt(Prop::ClothesHeap, rules.in.centre(), 99.0f, true);
        if (rng.chance(0.5f))
            floorAt(Prop::LaundryBasket, corner());
        if (h.kids && rng.chance(0.5f))
            floorAt(Prop::Toys, rules.in.centre(), 99.0f, true);
        if (h.kids && rng.chance(0.5f))
            floorAt(Prop::Cushion, corner(), 99.0f, true);
        if (h.musician && rng.chance(0.3f))
            floorAt(Prop::Guitar, corner());
        if (h.fit && rng.chance(0.4f))
            floorAt(Prop::Dumbbells, corner());
    }

    void hotelRoom()
    {
        for (Surface* s : surfacesIn(ri, {Surface::Night})) {
            scatter(*s, Prop::TableLamp, Back, 0.0f);
            if (rng.chance(0.5f))
                scatter(*s, Prop::AlarmClock, Anywhere, 0.2f);
            if (rng.chance(0.15f))
                scatter(*s, Prop::Phone, Anywhere, 0.5f);
        }
        bool deskLamp = false;
        for (Surface* s : surfacesIn(ri, {Surface::Desk, Surface::Dresser, Surface::Side, Surface::TvTop})) {
            // Every hotel desk has its lamp.
            if ((s->kind == Surface::Desk && !deskLamp) || rng.chance(0.3f))
                deskLamp = scatter(*s, Prop::DeskLamp, Back, 0.2f) || deskLamp;
            if (rng.chance(0.35f))
                scatter(*s, Prop::Laptop, Anywhere, 0.3f);
            if (rng.chance(0.3f))
                scatter(*s, Prop::Remote, Anywhere, 0.6f);
            if (rng.chance(0.2f))
                scatter(*s, Prop::Wallet, Anywhere, kPi);
        }
        if (const Piece* bed = findPiece({FurnitureId::Bed})) {
            const int side = sideOf(*bed);
            if (side >= 0)
                hang(Prop::ArtWide, side, along(side, bed->at), 1.3f);
        }
        hangAny(art(), 1.3f);
        // A reading lamp standing in the sitting corner.
        floorAt(Prop::FloorLamp, corner());
        if (rng.chance(0.3f))
            floorAt(Prop::Sneakers, doorPoint(), 2.0f, true);
    }

    void bath()
    {
        for (Surface* s : surfacesIn(ri, {Surface::Vanity})) {
            // Turned side-on, it fits beside the basin.
            const float side = rng.chance(0.5f) ? 1.0f : -1.0f;
            put(*s, Prop::ToothbrushCup, side * (s->w * 0.5f - 0.05f), -0.02f, kPi * 0.5f) ||
                put(*s, Prop::ToothbrushCup, -side * (s->w * 0.5f - 0.05f), -0.02f, kPi * 0.5f);
            if (rng.chance(0.4f))
                scatter(*s, Prop::PillBottles, Anywhere, kPi);
        }
        if (const Piece* tub = findFixture(Fixture::Tub)) {
            // Shampoo on the tub's wall end; a mat in front.
            (void)tub;
            floorAt(Prop::BathMat, tub->at + tub->front() * (tub->size.y * 0.5f + 0.3f), 1.4f);
        }
        hangAny(Prop::TowelRail, 0.95f, rng.range(0.2f, 0.8f), false);
        if (const Piece* wc = findFixture(Fixture::Toilet))
            floorAt(Prop::ToiletPaper, wc->at, 1.2f);
        if (mess() > 0.6f)
            floorAt(Prop::ClothesHeap, rules.in.centre(), 99.0f, true);
    }

    void washroom()
    {
        for (Surface* s : surfacesIn(ri, {Surface::Vanity}))
            scatter(*s, Prop::Shampoo, Anywhere, 0.3f); // soap bottles
        floorAt(Prop::TrashCan, doorPoint(), 3.0f);
    }

    void hall()
    {
        const Household& h = *hh;
        const glm::vec2 d = doorPoint();
        hangAny(Prop::CoatHooks, 0.95f, 0.15f, false);
        floorAt(Prop::Shoes, d, 2.5f, true);
        if (h.people > 1 || rng.chance(0.5f))
            floorAt(Prop::Sneakers, d, 2.5f, true);
        if (rng.chance(0.4f))
            floorAt(Prop::UmbrellaStand, d, 2.5f);
        if (rng.chance(0.6f))
            hangAny(Prop::MirrorRound, 1.15f, 0.5f, false);
        if (rng.chance(0.5f))
            hangAny(art(), 1.3f, rng.range(0.3f, 0.7f), false);
        if (rng.chance(0.4f))
            hangAny(Prop::PhotoFrames, 1.2f, rng.range(0.3f, 0.7f), false);
    }

    void closet()
    {
        for (Surface* s : surfacesIn(ri, {Surface::Washer})) {
            scatter(*s, rng.chance(0.7f) ? Prop::Towels : Prop::ThrowBlanket, Anywhere, 0.15f);
            if (rng.chance(0.5f))
                scatter(*s, Prop::Shampoo, Back, 0.2f); // detergent
        }
        if (findFixture(Fixture::Washer))
            floorAt(Prop::LaundryBasket, rules.in.centre());
        else if (rng.chance(0.6f))
            floorAt(Prop::CardboardBoxes, rules.in.centre());
    }

    void porch()
    {
        floorAt(Prop::TrashCan, doorPoint(), 99.0f);
        if (rng.chance(0.5f))
            floorAt(Prop::CardboardBoxes, rules.in.centre());
        if (hh->smoker && rng.chance(0.5f))
            floorAt(Prop::UmbrellaStand, doorPoint());
    }

    void desk(Surface& s, bool home)
    {
        if (home && rng.chance(0.6f))
            scatter(s, Prop::Laptop, Middle, 0.3f);
        else if (!home || hh->homeOffice) {
            put(s, Prop::Monitor, rng.range(-0.15f, 0.15f), -s.d * 0.5f + size(Prop::Monitor).z * 0.5f + 0.05f, rng.range(-0.1f, 0.1f)) ||
                scatter(s, Prop::Monitor, Back, 0.1f);
            put(s, Prop::Keyboard, rng.range(-0.1f, 0.1f), s.d * 0.5f - size(Prop::Keyboard).z * 0.5f - 0.12f, rng.range(-0.08f, 0.08f));
        }
        if (rng.chance(home ? 0.5f : 0.8f))
            scatter(s, Prop::DeskLamp, rng.chance(0.5f) ? Left : Right, 0.3f);
        if (!home)
            scatter(s, Prop::DeskPhone, rng.chance(0.5f) ? Left : Right, 0.4f);
        if (rng.chance(0.7f))
            scatter(s, Prop::Mug, Anywhere, kPi);
        if (rng.chance(0.6f))
            scatter(s, Prop::PaperStack, Anywhere, 0.3f);
        if (!home && rng.chance(0.5f))
            scatter(s, Prop::InTray, Back, 0.1f);
        if (rng.chance(0.5f))
            scatter(s, Prop::PenCup, Anywhere, kPi);
        if (rng.chance(0.35f))
            scatter(s, Prop::DeskPlant, Back, kPi);
        if (!home && rng.chance(0.35f))
            scatter(s, Prop::BindersRow, Back, 0.05f);
        if (rng.chance(0.2f))
            scatter(s, Prop::Phone, Anywhere, 0.7f);
        if ((home ? hh->reader : true) && rng.chance(0.3f))
            scatter(s, Prop::BooksRow, Back, 0.03f);
    }

    void office()
    {
        for (Surface* s : surfacesIn(ri, {Surface::Desk}))
            desk(*s, false);
        for (Surface* s : surfacesIn(ri, {Surface::Dresser, Surface::Side, Surface::Coffee})) {
            scatter(*s, Prop::BindersRow, Back, 0.05f);
            if (rng.chance(0.5f))
                scatter(*s, Prop::DeskPlant, Anywhere, kPi);
        }
        hangAny(rng.chance(0.5f) ? Prop::ArtGrid : art(), 1.3f, rng.range(0.2f, 0.8f));
        if (rng.chance(0.5f))
            hangAny(Prop::WallClock, 1.9f, rng.range(0.2f, 0.8f), false);
        if (rng.chance(0.4f))
            hangAny(Prop::Calendar, 1.2f, rng.range(0.2f, 0.8f), false);
        // A bin by every couple of desks.
        int desks = int(surfacesIn(ri, {Surface::Desk}).size());
        for (int i = 0; i < std::max(1, desks / 3); ++i)
            floorAt(Prop::TrashCan, rules.in.centre(), 99.0f);
        if (rng.chance(0.4f))
            floorAt(Prop::CardboardBoxes, corner());
    }

    void meeting()
    {
        for (Surface* s : surfacesIn(ri, {Surface::Dining, Surface::Desk, Surface::Coffee})) {
            for (int i = 0; i < 3; ++i)
                scatter(*s, i == 0 ? Prop::Laptop : (rng.chance(0.5f) ? Prop::PaperStack : Prop::Mug), Anywhere, 0.6f);
            scatter(*s, Prop::DeskPhone, Middle, 0.0f);
        }
        hangAny(Prop::ArtWide, 1.2f);
        hangAny(Prop::WallClock, 1.9f, 0.5f, false);
    }

    void breakroom()
    {
        for (Surface* s : surfacesIn(ri, {Surface::Counter})) {
            scatter(*s, Prop::CoffeeMaker, Back, 0.1f);
            scatter(*s, Prop::Kettle, Back, 0.4f);
            scatter(*s, Prop::Mug, Anywhere, kPi);
            scatter(*s, Prop::Mug, Anywhere, kPi);
            scatter(*s, Prop::PaperTowel, Back, kPi);
        }
        for (Surface* s : surfacesIn(ri, {Surface::Dining})) {
            scatter(*s, Prop::Mug, Anywhere, kPi);
            if (rng.chance(0.5f))
                scatter(*s, Prop::PizzaBox, Anywhere, 0.4f);
            if (rng.chance(0.5f))
                scatter(*s, Prop::Magazines, Anywhere, 0.4f);
        }
        hangAny(Prop::Calendar, 1.2f, 0.5f, false);
        floorAt(Prop::TrashCan, doorPoint(), 99.0f);
    }

    void lobby()
    {
        for (Surface* s : surfacesIn(ri, {Surface::Coffee, Surface::Side}))
            scatter(*s, rng.chance(0.5f) ? Prop::Magazines : Prop::VaseFlowers, Middle, 0.3f);
        hangAny(Prop::ArtWide, 1.3f);
        hangAny(art(), 1.3f);
    }

    void loft()
    {
        living();
        // A loft is one big room: it also sleeps and works there.
        for (Surface* s : surfacesIn(ri, {Surface::Night}))
            scatter(*s, Prop::AlarmClock, Anywhere, 0.4f);
        for (Surface* s : surfacesIn(ri, {Surface::Desk}))
            desk(*s, true);
        hangAny(Prop::ArtWide, 1.3f, rng.range(0.2f, 0.8f));
        if (rng.chance(0.5f))
            floorAt(Prop::CardboardBoxes, corner());
    }

    void workshop()
    {
        for (Surface* s : surfacesIn(ri, {Surface::Desk, Surface::Dining, Surface::Coffee}))
            desk(*s, true);
        hangAny(art(), 1.3f);
        hangAny(Prop::ArtPoster, 1.3f);
        floorAt(Prop::CardboardBoxes, corner());
        floorAt(Prop::TrashCan, doorPoint(), 99.0f);
    }

    // Plates at every seat round the room's tables.
    void setTables(float chance)
    {
        for (Surface* s : surfacesIn(ri, {Surface::Dining})) {
            if (!rng.chance(chance)) {
                scatter(*s, rng.chance(0.5f) ? Prop::Mug : Prop::VaseFlowers, Middle, kPi);
                continue;
            }
            for (int i : byRoom[size_t(ri)]) {
                const Piece& ch = pieces[size_t(i)];
                if (!pieceTucks(ch) || glm::length(ch.at - s->c) > 1.2f)
                    continue;
                const glm::vec2 to = glm::normalize(ch.at - s->c);
                const glm::vec2 rt{s->f.y, -s->f.x};
                const float x = glm::dot(to, rt), z = glm::dot(to, s->f);
                const float turn = std::round(std::atan2(x, z) / (kPi * 0.5f)) * (kPi * 0.5f);
                put(*s, Prop::PlateSetting, x * std::max(0.0f, s->w * 0.5f - 0.17f), z * std::max(0.0f, s->d * 0.5f - 0.17f), turn);
            }
        }
    }

    void shop()
    {
        const Business biz = businessFor(p, p.rooms[size_t(ri)].unit);
        auto counters = surfacesIn(ri, {Surface::Counter});
        auto onCounter = [&](Prop pr, Where w, float jit) {
            for (Surface* s : counters)
                if (scatter(*s, pr, w, jit))
                    return true;
            return false;
        };
        switch (biz) {
        case Business::Tavern:
            for (int k = 0; k < 4; ++k)
                onCounter(pick({Prop::BeerCans, Prop::WineBottle, Prop::Mug, Prop::Ashtray}), Anywhere, kPi);
            for (Surface* s : surfacesIn(ri, {Surface::Dining})) {
                scatter(*s, rng.chance(0.6f) ? Prop::BeerCans : Prop::WineBottle, Anywhere, kPi);
                if (rng.chance(0.5f))
                    scatter(*s, Prop::Candles, Middle, 0.3f);
            }
            hangAny(Prop::ArtPoster, 1.4f, 0.3f, false);
            hangAny(Prop::ArtPoster, 1.4f, 0.7f, false);
            hangAny(Prop::WallClock, 1.9f, 0.5f, false);
            floorAt(Prop::TrashCan, doorPoint(), 99.0f);
            break;
        case Business::Diner:
        case Business::Pizzeria:
        case Business::Bakery:
            onCounter(Prop::CoffeeMaker, Back, 0.1f);
            onCounter(biz == Business::Pizzeria ? Prop::PizzaBox : Prop::FruitBowl, Anywhere, 0.3f);
            onCounter(Prop::Mug, Anywhere, kPi);
            onCounter(Prop::PaperTowel, Back, kPi);
            if (biz == Business::Pizzeria)
                onCounter(Prop::PizzaBox, Anywhere, 0.3f);
            if (biz == Business::Bakery) {
                onCounter(Prop::Canisters, Back, 0.1f);
                onCounter(Prop::CuttingBoard, Anywhere, 0.2f);
            }
            setTables(biz == Business::Diner ? 0.8f : 0.4f);
            hangAny(art(), 1.4f, 0.3f, false);
            hangAny(Prop::Calendar, 1.3f, 0.8f, false);
            floorAt(Prop::TrashCan, doorPoint(), 99.0f);
            break;
        case Business::Barber:
            for (Surface* s : surfacesIn(ri, {Surface::Dresser})) {
                for (int k = 0; k < 3; ++k)
                    scatter(*s, pick({Prop::Shampoo, Prop::Towels, Prop::ToothbrushCup}), Anywhere, 0.3f);
                // A mirror over the shelf at each chair.
                const int side = sideOf(pieces[size_t(s->on)]);
                if (side >= 0)
                    for (float t = 0.15f; t < 0.9f; t += 0.3f)
                        hang(Prop::MirrorRound, side, t, 1.25f);
            }
            hangAny(Prop::ArtPoster, 1.4f, 0.5f, false);
            floorAt(Prop::TrashCan, doorPoint(), 99.0f);
            break;
        case Business::Laundromat:
            for (Surface* s : surfacesIn(ri, {Surface::Washer}))
                if (rng.chance(0.35f))
                    scatter(*s, pick({Prop::Towels, Prop::ThrowBlanket, Prop::Shampoo, Prop::Magazines}), Anywhere, 0.3f);
            for (Surface* s : surfacesIn(ri, {Surface::Coffee, Surface::Dining}))
                for (int k = 0; k < 3; ++k)
                    scatter(*s, pick({Prop::Towels, Prop::ThrowBlanket, Prop::Magazines}), Anywhere, 0.5f);
            for (int k = 0; k < 3; ++k)
                floorAt(Prop::LaundryBasket, rules.in.centre(), 99.0f);
            hangAny(Prop::WallClock, 1.9f, 0.5f, false);
            hangAny(Prop::Calendar, 1.3f, 0.2f, false);
            break;
        case Business::Boutique:
            onCounter(Prop::VaseFlowers, Anywhere, 0.3f);
            onCounter(Prop::PictureFrame, Anywhere, 0.4f);
            hangAny(Prop::MirrorRound, 1.0f, 0.5f, false);
            hangAny(Prop::ArtGrid, 1.4f, 0.3f, false);
            hangAny(Prop::ArtBlocks, 1.4f, 0.7f, false);
            break;
        case Business::Lounge:
            for (int k = 0; k < 6; ++k)
                onCounter(pick({Prop::WineBottle, Prop::WineBottle, Prop::Candles, Prop::Ashtray}), Anywhere, kPi);
            for (Surface* s : surfacesIn(ri, {Surface::Coffee, Surface::Dining}))
                scatter(*s, Prop::Candles, Middle, 0.3f);
            hangAny(Prop::ArtWide, 1.5f, 0.5f, false);
            hangAny(Prop::MirrorRound, 1.4f, 0.2f, false);
            onCounter(Prop::CashRoll, Back, 0.2f);
            break;
        case Business::Takeout:
            for (int k = 0; k < 3; ++k)
                onCounter(pick({Prop::PizzaBox, Prop::PaperTowel, Prop::BeerCans}), Anywhere, 0.4f);
            onCounter(Prop::Phone, Back, 0.3f); // the order line
            hangAny(Prop::ArtPoster, 1.6f, 0.3f, false); // the menu board
            hangAny(Prop::ArtPoster, 1.6f, 0.7f, false);
            hangAny(Prop::WallClock, 2.0f, 0.5f, false);
            floorAt(Prop::TrashCan, doorPoint(), 99.0f);
            break;
        case Business::Tattoo:
            for (Surface* s : surfacesIn(ri, {Surface::Dresser}))
                for (int k = 0; k < 4; ++k)
                    scatter(*s, pick({Prop::Shampoo, Prop::Towels, Prop::PenCup, Prop::PaperStack}), Anywhere, 0.4f);
            onCounter(Prop::BindersRow, Anywhere, 0.2f); // the flash books
            onCounter(Prop::Laptop, Anywhere, 0.3f);
            for (int k = 0; k < 4; ++k)
                hangAny(k % 2 ? Prop::ArtPoster : Prop::PhotoFrames, 1.4f, 0.15f + 0.23f * float(k), false); // the flash wall
            break;
        case Business::Liquor:
            onCounter(Prop::WineBottle, Anywhere, 0.4f);
            onCounter(Prop::BeerCans, Anywhere, 0.4f);
            onCounter(Prop::CashRoll, Back, 0.2f);
            hangAny(Prop::Calendar, 1.3f, 0.5f, false);
            floorAt(Prop::CardboardBoxes, corner(), 99.0f);
            floorAt(Prop::TrashCan, doorPoint(), 99.0f);
            break;
        case Business::Pawn:
            for (int k = 0; k < 3; ++k)
                onCounter(pick({Prop::Watch, Prop::JewelryBox, Prop::Phone, Prop::Laptop}), Anywhere, 0.6f);
            floorAt(Prop::Guitar, corner(), 99.0f);
            for (int k = 0; k < 3; ++k)
                hangAny(k == 0 ? Prop::ArtLake : Prop::WallClock, 1.6f, 0.2f + 0.3f * float(k), false);
            break;
        default: // corner store, pharmacy, hardware store
            onCounter(biz == Business::Pharmacy ? Prop::PillBottles : Prop::Phone, Anywhere, 0.5f);
            onCounter(Prop::PaperStack, Anywhere, 0.3f);
            onCounter(Prop::Mug, Anywhere, kPi);
            hangAny(Prop::Calendar, 1.3f, 0.5f, false);
            hangAny(Prop::WallClock, 1.9f, 0.5f, false);
            floorAt(Prop::TrashCan, doorPoint(), 99.0f);
            break;
        }
    }

    void storage()
    {
        const int n = std::clamp(int(rules.in.area() / 25.0f), 1, 6);
        for (int i = 0; i < n; ++i)
            floorAt(Prop::CardboardBoxes, corner(), 99.0f, true);
        if (rng.chance(0.5f))
            hangAny(Prop::Calendar, 1.3f, 0.5f, false);
    }

    // ---- Helpers ----
    // Which wall a piece's back is against (-1: none).
    int sideOf(const Piece& pc) const
    {
        const Rect r = pc.rect();
        const Rect& in = rules.in;
        const glm::vec2 f = pc.front();
        if (f.y > 0.5f && r.v0 < in.v0 + 0.12f) return 0;
        if (f.y < -0.5f && r.v1 > in.v1 - 0.12f) return 1;
        if (f.x > 0.5f && r.u0 < in.u0 + 0.12f) return 2;
        if (f.x < -0.5f && r.u1 > in.u1 - 0.12f) return 3;
        return -1;
    }
    // 0..1 along a wall for a point.
    float along(int side, glm::vec2 at) const
    {
        const Rect& in = rules.in;
        return side <= 1 ? (at.x - in.u0) / std::max(0.01f, in.width()) : (at.y - in.v0) / std::max(0.01f, in.depth());
    }
    // A corner of the room, away from the doors.
    glm::vec2 corner()
    {
        const Rect& in = rules.in;
        const glm::vec2 cs[4] = {{in.u0, in.v0}, {in.u1, in.v0}, {in.u0, in.v1}, {in.u1, in.v1}};
        const glm::vec2 d = doorPoint();
        int best = 0;
        float bestScore = -1e9f;
        for (int i = 0; i < 4; ++i) {
            const float score = glm::length(cs[i] - d) + rng.range(0.0f, 2.0f);
            if (score > bestScore) {
                bestScore = score;
                best = i;
            }
        }
        return cs[best];
    }
    // The end of the kitchen's run (the bin goes there).
    glm::vec2 kitchenEnd()
    {
        glm::vec2 best = rules.in.centre();
        float far = -1.0f;
        for (const KitPart& kp : kit) {
            if (kp.kit != Kit::BaseWhite && kp.kit != Kit::BaseSage && kp.kit != Kit::BaseOak)
                continue;
            if (p.roomAt(kp.floor, kp.at) != ri)
                continue;
            const float d = glm::length(kp.at - doorPoint());
            if (d > far) {
                far = d;
                best = kp.at;
            }
        }
        return best;
    }
};

} // namespace

const char* propNodeName(Prop p) { return infos()[size_t(p)].node; }
const char* propName(Prop p) { return infos()[size_t(p)].name; }
glm::vec3 propSize(Prop p) { return g_loaded ? g_loadedSize[size_t(p)] : infos()[size_t(p)].size; }
Mount propMount(Prop p) { return infos()[size_t(p)].mount; }
Loot propLoot(Prop p) { return infos()[size_t(p)].loot; }
bool propSolid(Prop p) { return infos()[size_t(p)].solid; }

glm::vec2 PropPart::front() const { return dirOf(yaw); }
Rect PropPart::rect() const
{
    const glm::vec3 s = propSize(prop);
    return footprint(at, front(), {s.x, s.z});
}

namespace {
// What the building's upkeep says about who lives there (I11b): richer in a smart
// building, tidier in a kept one, nobody at all in an empty or burnt one.
void applyCondition(Household& h, const Condition& c)
{
    static const float wealthShift[] = {-0.35f, -0.2f, -0.08f, 0.0f, 0.15f, 0.32f};
    h.wealth = std::clamp(h.wealth + wealthShift[std::min(int(c.upkeep), 5)], 0.0f, 1.0f);
    h.tidy = std::clamp(h.tidy + (0.3f - c.grime) * 0.6f, 0.0f, 1.0f);
    h.vacant = c.vacant || c.burnt;
    h.squat = c.upkeep == Upkeep::Derelict && !h.vacant;
    if (h.vacant || h.squat) {
        h.kids = h.cook = h.reader = h.gamer = h.musician = h.fit = h.pet = h.homeOffice = false;
        h.people = h.vacant ? 0 : 1;
        h.tidy = h.squat ? 0.05f : h.tidy;
        h.smoker = h.drinker = h.squat;
    }
}
} // namespace

Household householdFor(const FloorPlan& plan, int unit)
{
    Random r(hashOf(plan.seed, 0x4005E401Du, uint64_t(unit + 1)));
    Household h;
    using U = buildings::Use;
    float wealth = 0.5f;
    switch (plan.use) {
    case U::House: wealth = 0.62f; break;
    case U::Greystone: wealth = 0.58f; break;
    case U::TwoFlat: wealth = 0.45f; break;
    case U::Walkup: wealth = 0.32f; break;
    case U::Apartments: wealth = 0.45f; break;
    case U::MixedUse:
    case U::CornerShop: wealth = 0.38f; break;
    case U::Loft: wealth = 0.66f; break;
    case U::Office:
    case U::OfficeTower: wealth = 0.6f; break;
    case U::Hotel: wealth = 0.55f; break;
    default: wealth = 0.35f; break;
    }
    h.wealth = std::clamp(wealth + r.range(-0.25f, 0.25f), 0.0f, 1.0f);
    // Tidiness: most people are fairly tidy; a few aren't at all.
    h.tidy = std::clamp(0.35f + 0.6f * r.unit() * r.unit() + 0.35f * r.unit() - 0.1f, 0.0f, 1.0f);
    if (unit < 0 || !isHome(plan.use)) {
        h.tidy = std::clamp(0.55f + r.range(-0.2f, 0.3f), 0.0f, 1.0f); // a workplace
        h.people = 8;
        applyCondition(h, unitCondition(plan, unit));
        return h;
    }
    h.people = r.range(1, 4);
    h.kids = h.people >= 3 && r.chance(0.6f);
    h.smoker = r.chance(0.18f);
    h.drinker = r.chance(0.35f);
    h.reader = r.chance(0.45f);
    h.cook = r.chance(0.4f + 0.2f * h.wealth);
    h.gamer = r.chance(h.kids ? 0.6f : 0.35f);
    h.musician = r.chance(0.12f);
    h.fit = r.chance(0.22f);
    h.pet = r.chance(0.3f);
    h.homeOffice = r.chance(0.25f + 0.2f * h.wealth);
    if (h.kids)
        h.tidy = std::max(0.0f, h.tidy - 0.15f);
    applyCondition(h, unitCondition(plan, unit));
    return h;
}

std::string describe(const Household& h)
{
    char buf[256];
    std::snprintf(buf, sizeof buf, "%d %s, %s, %s", h.people, h.people == 1 ? "person" : "people",
                  h.tidy > 0.7f ? "tidy" : h.tidy > 0.4f ? "lived-in" : "messy",
                  h.wealth > 0.65f ? "well off" : h.wealth > 0.35f ? "getting by" : "broke");
    std::string s = buf;
    const std::pair<bool, const char*> traits[] = {{h.kids, "kids"},     {h.smoker, "smoker"},     {h.drinker, "drinker"},
                                                   {h.reader, "reader"}, {h.cook, "cook"},         {h.gamer, "gamer"},
                                                   {h.musician, "plays guitar"}, {h.fit, "lifts"}, {h.pet, "pet"},
                                                   {h.homeOffice, "works from home"}};
    for (const auto& t : traits)
        if (t.first) {
            s += ", ";
            s += t.second;
        }
    return s;
}

std::vector<PropPart> dressPlan(const FloorPlan& plan, const std::vector<Piece>& pieces, const std::vector<KitPart>& kit)
{
    if (!plan.valid())
        return {};
    Dresser d(plan, pieces, kit);
    return d.run();
}

std::vector<std::string> checkClutter(const FloorPlan& plan, const std::vector<Piece>& pieces, const std::vector<PropPart>& props)
{
    std::vector<std::string> out;
    char buf[256];
    auto fail = [&](const char* fmt, auto... args) {
        std::snprintf(buf, sizeof buf, fmt, args...);
        out.emplace_back(buf);
    };
    std::vector<std::vector<const PropPart*>> byRoom(plan.rooms.size());
    for (const PropPart& pp : props) {
        if (pp.room < 0 || size_t(pp.room) >= plan.rooms.size()) {
            fail("%s has no room", propName(pp.prop));
            continue;
        }
        byRoom[size_t(pp.room)].push_back(&pp);
    }
    for (size_t ri = 0; ri < byRoom.size(); ++ri) {
        const auto& list = byRoom[ri];
        if (list.empty())
            continue;
        const RoomRules rules = roomRules(plan, int(ri));
        const char* rn = roomName(plan.rooms[ri].kind);
        const float ceil = plan.storeyHeight(plan.rooms[ri].floor) - plan.shell.slab;
        std::vector<Rect> solids;
        for (size_t i = 0; i < list.size(); ++i) {
            const PropPart& a = *list[i];
            const Rect r = a.rect();
            const Mount m = propMount(a.prop);
            if (!inside(r, rules.in, 0.01f))
                fail("%s in room %zu (%s) pokes through a wall", propName(a.prop), ri, rn);
            if (a.y + propSize(a.prop).y > ceil + 0.01f)
                fail("%s in room %zu (%s) goes through the ceiling", propName(a.prop), ri, rn);
            if (m == Mount::Surface) {
                if (a.on >= 0) {
                    const Piece& pc = pieces[size_t(a.on)];
                    const float topK = pc.fixture == Fixture::None ? topOf(pc.model, pc.look)
                                       : pc.fixture == Fixture::TvStand ? kTvStandTop
                                                                        : pc.height;
                    if (!inside(r, pc.rect(), 0.02f))
                        fail("%s in room %zu (%s) hangs off its %s", propName(a.prop), ri, rn,
                             pc.fixture == Fixture::None ? furnitureInfo(pc.model).name : fixtureName(pc.fixture));
                    if (std::abs(a.y - topK) > 0.02f)
                        fail("%s in room %zu (%s) floats or sinks (%.2f vs top %.2f)", propName(a.prop), ri, rn, a.y, topK);
                } else if (a.on > -10 && a.y != 0.0f) {
                    fail("%s in room %zu (%s) stands on nothing", propName(a.prop), ri, rn);
                }
            }
            if (m == Mount::Floor || (m == Mount::Surface && a.on == -1)) {
                if (a.y != 0.0f)
                    fail("%s in room %zu (%s) isn't on the floor", propName(a.prop), ri, rn);
                for (const Rect& z : rules.doorZones)
                    if (overlaps(r, z, -0.01f))
                        fail("%s in room %zu (%s) blocks a door", propName(a.prop), ri, rn);
                for (const Piece& pc : pieces)
                    if (pc.room == int(ri) && pc.fixture != Fixture::Rug && overlaps(r, pc.rect(), -0.01f))
                        fail("%s in room %zu (%s) stands in a %s", propName(a.prop), ri, rn,
                             pc.fixture == Fixture::None ? furnitureInfo(pc.model).name : fixtureName(pc.fixture));
                if (propSolid(a.prop))
                    solids.push_back(r);
            } else if (m == Mount::Wall) {
                for (const WallSpan& w : rules.windows) {
                    const float t0 = w.side <= 1 ? r.u0 : r.v0, t1 = w.side <= 1 ? r.u1 : r.v1;
                    const bool onWall = w.side == 0 ? r.v0 < rules.in.v0 + 0.1f : w.side == 1 ? r.v1 > rules.in.v1 - 0.1f
                                       : w.side == 2 ? r.u0 < rules.in.u0 + 0.1f : r.u1 > rules.in.u1 - 0.1f;
                    if (onWall && t0 < w.t1 - 0.01f && w.t0 + 0.01f < t1)
                        fail("%s in room %zu (%s) hangs across a window", propName(a.prop), ri, rn);
                }
            }
            for (size_t j = i + 1; j < list.size(); ++j) {
                const PropPart& b = *list[j];
                if (propMount(b.prop) != m || (m == Mount::Surface && b.on != a.on))
                    continue;
                if (m == Mount::Wall) {
                    const float ay1 = a.y + propSize(a.prop).y, by1 = b.y + propSize(b.prop).y;
                    if (!(a.y < by1 && b.y < ay1))
                        continue;
                }
                if (overlaps(r, b.rect(), -0.005f))
                    fail("%s and %s overlap in room %zu (%s)", propName(a.prop), propName(b.prop), ri, rn);
            }
        }
        if (!solids.empty()) {
            std::vector<Piece> ps;
            for (const Piece& pc : pieces)
                if (pc.room == int(ri))
                    ps.push_back(pc);
            if (!walkableWith(plan, int(ri), ps, solids))
                fail("room %zu (%s): can't get round the clutter", ri, rn);
        }
    }
    return out;
}

glm::mat3 propMatrix(const PropPart& part, const glm::vec3& worldU, const glm::vec3& worldV)
{
    const glm::vec2 f = part.front();
    const glm::vec3 front = glm::normalize(worldU * f.x + worldV * f.y);
    const glm::vec3 right{front.z, 0.0f, -front.x};
    return glm::mat3(right, glm::vec3(0.0f, 1.0f, 0.0f), front);
}

std::vector<redline::MeshData> loadClutterKit(redline::TextureLibrary& textures)
{
    std::vector<redline::MeshData> out(static_cast<size_t>(kPropCount));
    int missing = 0;
    size_t triangles = 0;
    const std::string file = redline::assetPath("models/redline_interior/clutter_kit.gltf");
    for (int k = 0; k < kPropCount; ++k) {
        const PropInfo& info = infos()[size_t(k)];
        redline::ModelLoadOptions opt;
        opt.nodes = {info.node};
        opt.material = redline::Material::Interior;
        redline::MeshData data;
        if (redline::loadGltfModel(file, textures, data, opt, nullptr) && !data.indices.empty()) {
            redline::MeshData glow;
            redline::ModelLoadOptions gopt = opt;
            gopt.nodes = {std::string(info.node) + "_glow"};
            if (redline::loadGltfModel(file, textures, glow, gopt, nullptr) && !glow.indices.empty()) {
                const uint32_t base = uint32_t(data.vertices.size());
                for (redline::Vertex v : glow.vertices) {
                    v.material = float(redline::Material::Emissive);
                    v.color = glm::vec3(0.26f, 0.22f, 0.16f);
                    v.layer = -1.0f;
                    data.vertices.push_back(v);
                    data.bounds.include(v.position);
                }
                for (uint32_t i : glow.indices)
                    data.indices.push_back(base + i);
            }
            const glm::vec3 shift{-(data.bounds.min.x + data.bounds.max.x) * 0.5f, -data.bounds.min.y,
                                  -(data.bounds.min.z + data.bounds.max.z) * 0.5f};
            data.bounds = redline::Bounds{};
            for (redline::Vertex& v : data.vertices) {
                v.position += shift;
                data.bounds.include(v.position);
            }
            g_loadedSize[size_t(k)] = data.bounds.max - data.bounds.min;
            triangles += data.indices.size() / 3;
            out[size_t(k)] = std::move(data);
        } else {
            ++missing;
            redline::MeshBuilder mb;
            const glm::vec3 s = info.size;
            mb.box({-s.x * 0.5f, 0.0f, -s.z * 0.5f}, {s.x * 0.5f, s.y, s.z * 0.5f}, {0.6f, 0.55f, 0.5f}, redline::Material::Interior);
            g_loadedSize[size_t(k)] = s;
            out[size_t(k)] = std::move(mb.data());
        }
    }
    g_loaded = true;
    char note[160];
    std::snprintf(note, sizeof note, "Clutter kit: %d props, %zu triangles%s", kPropCount - missing, triangles,
                  missing ? " (some missing: boxes stand in)" : "");
    redline::log::info(note);
    return out;
}

} // namespace sandbox::interiors
