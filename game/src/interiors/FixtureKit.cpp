#include "interiors/FixtureKit.h"
#include "interiors/Business.h"

#include "Random.h"
#include "buildings/Catalog.h"
#include <redline/Log.h>
#include <redline/MeshBuilder.h>
#include <redline/Model.h>
#include <redline/Textures.h>

#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace sandbox::interiors {

namespace {

struct KitInfo {
    const char* node;
    glm::vec3 size; // as modelled: width, height, depth
};

const std::array<KitInfo, kKitCount>& infos()
{
    static const std::array<KitInfo, kKitCount> t = {{
        {"base_white", {0.6f, 0.91f, 0.64f}},
        {"base_sage", {0.6f, 0.91f, 0.64f}},
        {"base_oak", {0.6f, 0.91f, 0.64f}},
        {"sink_white", {0.8f, 1.26f, 0.64f}},
        {"sink_sage", {0.8f, 1.26f, 0.64f}},
        {"sink_oak", {0.8f, 1.26f, 0.64f}},
        {"wall_white", {0.6f, 0.73f, 0.36f}},
        {"wall_sage", {0.6f, 0.73f, 0.36f}},
        {"wall_oak", {0.6f, 0.73f, 0.36f}},
        {"dishwasher", {0.6f, 0.91f, 0.64f}},
        {"range", {0.76f, 1.02f, 0.7f}},
        {"hood", {0.76f, 0.95f, 0.5f}},
        {"fridge_steel", {0.9f, 1.78f, 0.79f}},
        {"fridge_white", {0.9f, 1.78f, 0.79f}},
        {"toilet", {0.43f, 0.79f, 0.62f}},
        {"vanity_white", {0.62f, 1.0f, 0.52f}},
        {"vanity_walnut", {0.62f, 1.0f, 0.52f}},
        {"pedestal_sink", {0.56f, 0.93f, 0.46f}},
        {"tub_alcove", {1.55f, 1.97f, 0.78f}},
        {"tub_clawfoot", {1.52f, 0.92f, 0.72f}},
        {"medicine_cabinet", {0.6f, 0.76f, 0.16f}},
        {"washer", {0.6f, 0.85f, 0.66f}},
        {"dryer", {0.6f, 0.85f, 0.66f}},
        {"light_dome", {0.34f, 0.13f, 0.34f}},
        {"light_pendant", {0.26f, 0.73f, 0.26f}},
        {"light_troffer", {0.6f, 0.09f, 1.2f}},
        {"light_shop", {0.46f, 0.5f, 0.46f}},
        {"tv", {1.23f, 0.79f, 0.22f}},
    }};
    return t;
}

std::array<glm::vec3, kKitCount> g_loadedSize{};
bool g_loaded = false;

bool oldBuilding(const FloorPlan& p)
{
    return p.use == buildings::Use::TwoFlat || p.use == buildings::Use::Greystone || p.use == buildings::Use::Walkup ||
           p.use == buildings::Use::MixedUse;
}

// A kitchen's style: painted shaker in the old flats, oak slab or white in the newer ones.
int kitchenStyle(const FloorPlan& p, uint64_t seed)
{
    Random rng(hashOf(seed, 0x5717));
    if (oldBuilding(p))
        return rng.chance(0.65f) ? 0 : 1; // white, sage
    return rng.chance(0.5f) ? 2 : 0;      // oak, white
}

// Placing parts along a fixture piece: x across its width from its centre,
// `back` how far its own back stands off the piece's back.
struct Along {
    const Piece& pc;
    glm::vec2 fw, rt, back;
    explicit Along(const Piece& p) : pc(p), fw(p.front()), rt{fw.y, -fw.x}, back(p.at - fw * (p.size.y * 0.5f)) {}
    KitPart part(Kit k, float x, float y, float off = 0.0f, float sx = 1.0f, float sy = 1.0f) const
    {
        KitPart kp;
        kp.kit = k;
        kp.floor = pc.floor;
        kp.at = back + rt * x + fw * (off + kitSize(k).z * 0.5f);
        kp.y = y;
        kp.facing = pc.facing;
        kp.scaleX = sx;
        kp.scaleY = sy;
        return kp;
    }
};

void kitchenRun(const FloorPlan& plan, const Piece& pc, std::vector<KitPart>& out)
{
    Random rng(hashOf(pc.seed, 0x4B17));
    const int style = kitchenStyle(plan, pc.seed);
    const Kit base = style == 0 ? Kit::BaseWhite : style == 1 ? Kit::BaseSage : Kit::BaseOak;
    const Kit sink = style == 0 ? Kit::SinkWhite : style == 1 ? Kit::SinkSage : Kit::SinkOak;
    const Kit wall = style == 0 ? Kit::WallWhite : style == 1 ? Kit::WallSage : Kit::WallOak;
    const Kit fridge = rng.chance(oldBuilding(plan) ? 0.45f : 0.7f) ? Kit::FridgeSteel : Kit::FridgeWhite;
    const Along a(pc);
    const float w = pc.size.x;
    const bool fridgeRight = rng.chance(0.5f);
    const float fw = kitSize(fridge).x;
    // The modules between the fridge and the far end, in order from the fridge:
    // a little worktop, the range, worktop, the sink, the dishwasher.
    enum Mod { Base, RangeM, SinkM, Dish };
    std::vector<Mod> mods;
    float avail = w - fw - 0.01f;
    const float rangeW = kitSize(Kit::Range).x, sinkW = kitSize(sink).x, dishW = kitSize(Kit::Dishwasher).x, baseW = 0.6f;
    const bool hasRange = avail >= rangeW + sinkW;
    const bool hasDish = hasRange && avail >= rangeW + sinkW + dishW + baseW && rng.chance(oldBuilding(plan) ? 0.5f : 0.85f);
    float rest = avail - sinkW - (hasRange ? rangeW : 0.0f) - (hasDish ? dishW : 0.0f);
    int bases = std::max(0, int(std::floor(rest / baseW + 0.001f)));
    float leftover = rest - float(bases) * baseW;
    if (bases == 0 && leftover > 0.25f) {
        bases = 1;
        leftover -= baseW; // a narrow one, squeezed below
    }
    // Bases: one beside the fridge (a landing for the groceries), the rest between range and sink.
    const int nearFridge = bases > 0 ? 1 : 0;
    for (int i = 0; i < nearFridge; ++i)
        mods.push_back(Base);
    if (hasRange)
        mods.push_back(RangeM);
    for (int i = nearFridge; i < bases; ++i)
        mods.push_back(Base);
    mods.push_back(SinkM);
    if (hasDish)
        mods.push_back(Dish);
    // The bases (or the sink) take up what's left so the run meets the wall.
    const float baseScale = bases > 0 ? (float(bases) * baseW + leftover) / (float(bases) * baseW) : 1.0f;
    const float sinkScale = bases > 0 ? 1.0f : std::clamp((sinkW + leftover) / sinkW, 0.7f, 1.5f);
    const float dir = fridgeRight ? -1.0f : 1.0f; // from the fridge's end toward the other
    float x = fridgeRight ? w * 0.5f : -w * 0.5f;
    out.push_back(a.part(fridge, x + dir * fw * 0.5f, 0.0f, 0.0f));
    // Over the fridge: a short cabinet.
    const float ceilingRoom = plan.storeyHeight(pc.floor) - plan.shell.slab;
    out.push_back(a.part(wall, x + dir * fw * 0.5f, 1.84f, 0.0f, fw / 0.6f, std::min(0.45f, (ceilingRoom - 1.86f) / 0.73f)));
    x += dir * (fw + 0.01f);
    for (Mod m : mods) {
        Kit k = base;
        float mw = baseW * baseScale, sx = baseScale;
        switch (m) {
        case RangeM: k = Kit::Range; mw = rangeW; sx = 1.0f; break;
        case SinkM: k = sink; mw = sinkW * sinkScale; sx = sinkScale; break;
        case Dish: k = Kit::Dishwasher; mw = dishW; sx = 1.0f; break;
        default: break;
        }
        const float cx = x + dir * mw * 0.5f;
        out.push_back(a.part(k, cx, 0.0f, 0.0f, sx));
        if (m == RangeM)
            out.push_back(a.part(Kit::Hood, cx, 1.55f));
        else if (ceilingRoom > 2.3f)
            out.push_back(a.part(wall, cx, 1.45f, 0.0f, mw / 0.6f));
        x += dir * mw;
    }
}

void bathFixture(const FloorPlan& plan, const Piece& pc, std::vector<KitPart>& out)
{
    const Along a(pc);
    Random rng(hashOf(pc.seed, 0xBA7));
    const bool old = oldBuilding(plan);
    switch (pc.fixture) {
    case Fixture::Toilet:
        out.push_back(a.part(Kit::Toilet, 0.0f, 0.0f));
        break;
    case Fixture::Vanity: {
        const bool pedestal = old && rng.chance(0.55f);
        if (pedestal) {
            out.push_back(a.part(Kit::PedestalSink, 0.0f, 0.0f));
        } else {
            const Kit v = rng.chance(0.6f) ? Kit::VanityWhite : Kit::VanityWalnut;
            out.push_back(a.part(v, 0.0f, 0.0f, 0.0f, std::clamp(pc.size.x / kitSize(v).x, 0.8f, 1.4f)));
        }
        out.push_back(a.part(Kit::MedicineCabinet, 0.0f, 1.15f));
        break;
    }
    case Fixture::Tub: {
        const bool claw = old && rng.chance(0.4f);
        const Kit t = claw ? Kit::TubClawfoot : Kit::TubAlcove;
        out.push_back(a.part(t, 0.0f, 0.0f, 0.0f, std::clamp(pc.size.x / kitSize(t).x, 0.85f, 1.2f)));
        break;
    }
    default:
        break;
    }
}

} // namespace

const char* kitNodeName(Kit k) { return infos()[size_t(k)].node; }

glm::vec3 kitSize(Kit k) { return g_loaded ? g_loadedSize[size_t(k)] : infos()[size_t(k)].size; }

bool kitIsLight(Kit k) { return k == Kit::LightDome || k == Kit::LightPendant || k == Kit::LightTroffer || k == Kit::LightShop; }

bool kitDraws(Fixture f)
{
    return f == Fixture::KitchenRun || f == Fixture::Tub || f == Fixture::Toilet || f == Fixture::Vanity || f == Fixture::Washer;
}

void kitParts(const FloorPlan& plan, const Piece& pc, std::vector<KitPart>& out)
{
    switch (pc.fixture) {
    case Fixture::KitchenRun: kitchenRun(plan, pc, out); break;
    case Fixture::Toilet:
    case Fixture::Vanity:
    case Fixture::Tub: bathFixture(plan, pc, out); break;
    case Fixture::Washer: {
        const Along a(pc);
        const float ww = kitSize(Kit::Washer).x;
        if (pc.size.x >= ww * 2.0f + 0.02f) {
            out.push_back(a.part(Kit::Washer, -ww * 0.5f - 0.01f, 0.0f));
            out.push_back(a.part(Kit::Dryer, ww * 0.5f + 0.01f, 0.0f));
        } else {
            out.push_back(a.part(Kit::Washer, 0.0f, 0.0f));
        }
        break;
    }
    case Fixture::TvStand: {
        const Along a(pc);
        // A set that leaves room either side (a 55 in on a wide stand, a 40 in on a narrow one), to the back.
        const float sx = std::clamp((pc.size.x - 0.4f) / kitSize(Kit::Tv).x, 0.6f, 1.0f);
        out.push_back(a.part(Kit::Tv, 0.0f, kTvStandTop, 0.02f, sx, sx));
        break;
    }
    default:
        break;
    }
}

void roomLights(const FloorPlan& plan, int ri, std::vector<KitPart>& out)
{
    const Room& room = plan.rooms[size_t(ri)];
    const Rect in = innerRect(plan, room.r);
    const float ceiling = plan.ceilingY(room.floor) - plan.floorY(room.floor);
    auto hang = [&](Kit k, glm::vec2 at, int facing = 0) {
        KitPart kp;
        kp.kit = k;
        kp.floor = room.floor;
        kp.at = at;
        kp.y = ceiling - kitSize(k).y;
        kp.facing = facing;
        out.push_back(kp);
    };
    // A grid of fittings `step` apart, at least one.
    auto grid = [&](Kit k, float step) {
        const int nu = std::max(1, int(std::round(in.width() / step))), nv = std::max(1, int(std::round(in.depth() / step)));
        const int facing = in.depth() > in.width() ? 0 : 2; // troffers run the long way
        for (int j = 0; j < nv; ++j)
            for (int i = 0; i < nu; ++i)
                hang(k, {in.u0 + (float(i) + 0.5f) * in.width() / float(nu), in.v0 + (float(j) + 0.5f) * in.depth() / float(nv)},
                     facing);
    };
    switch (room.kind) {
    case RoomKind::LightCourt:
    case RoomKind::LiftShaft:
        return;
    case RoomKind::ShopFloor:
        // Somewhere you sit, get your hair cut or browse clothes: warm pendants, not office panels.
        switch (businessFor(plan, room.unit)) {
        case Business::Tavern:
        case Business::Diner:
        case Business::Pizzeria:
        case Business::Bakery:
        case Business::Barber:
        case Business::Lounge:
        case Business::Tattoo:
        case Business::Boutique: grid(Kit::LightPendant, 2.2f); return;
        default: grid(Kit::LightTroffer, 2.4f); return;
        }
    case RoomKind::OpenOffice:
    case RoomKind::Office:
    case RoomKind::Meeting:
    case RoomKind::Breakroom:
    case RoomKind::BackOffice:
    case RoomKind::Washroom:
    case RoomKind::Lobby:
        grid(Kit::LightTroffer, 2.4f);
        return;
    case RoomKind::Warehouse:
    case RoomKind::StockRoom:
    case RoomKind::Workshop:
    case RoomKind::Loft:
    case RoomKind::Utility:
        grid(Kit::LightShop, 4.0f);
        return;
    case RoomKind::Kitchen:
    case RoomKind::Dining:
        if (in.width() > 3.2f || in.depth() > 3.2f) {
            // Two pendants down the long way.
            const bool longU = in.width() >= in.depth();
            const glm::vec2 c = in.centre(), d = longU ? glm::vec2(in.width() * 0.22f, 0) : glm::vec2(0, in.depth() * 0.22f);
            hang(Kit::LightPendant, c - d);
            hang(Kit::LightPendant, c + d);
        } else {
            hang(Kit::LightPendant, in.centre());
        }
        return;
    case RoomKind::Corridor:
    case RoomKind::Hall:
    case RoomKind::StairHall:
        if (in.width() > 5.0f || in.depth() > 5.0f) {
            grid(Kit::LightDome, 3.5f);
            return;
        }
        hang(Kit::LightDome, in.centre());
        return;
    default:
        hang(Kit::LightDome, in.centre());
        return;
    }
}

std::vector<KitPart> buildingKit(const FloorPlan& plan, const std::vector<Piece>& pieces)
{
    std::vector<KitPart> out;
    for (const Piece& pc : pieces)
        if (pc.fixture != Fixture::None)
            kitParts(plan, pc, out);
    for (size_t ri = 0; ri < plan.rooms.size(); ++ri)
        if (plan.rooms[ri].floor < plan.floors)
            roomLights(plan, int(ri), out);
    return out;
}

glm::mat3 kitMatrix(const KitPart& part, const glm::vec3& worldU, const glm::vec3& worldV)
{
    glm::vec2 f;
    switch (part.facing) {
    case 0: f = {0, 1}; break;
    case 1: f = {0, -1}; break;
    case 2: f = {1, 0}; break;
    default: f = {-1, 0}; break;
    }
    const glm::vec3 front = glm::normalize(worldU * f.x + worldV * f.y);
    const glm::vec3 right{front.z, 0.0f, -front.x}; // model +X, as a yaw turns it
    return glm::mat3(right * part.scaleX, glm::vec3(0.0f, part.scaleY, 0.0f), front);
}

std::vector<redline::MeshData> loadFixtureKit(redline::TextureLibrary& textures)
{
    std::vector<redline::MeshData> out(static_cast<size_t>(kKitCount));
    int missing = 0;
    size_t triangles = 0;
    const std::string file = redline::assetPath("models/redline_interior/interior_kit.gltf");
    for (int k = 0; k < kKitCount; ++k) {
        const KitInfo& info = infos()[size_t(k)];
        redline::ModelLoadOptions opt;
        opt.nodes = {info.node};
        opt.material = redline::Material::Interior;
        std::string error;
        redline::MeshData data;
        if (redline::loadGltfModel(file, textures, data, opt, &error) && !data.indices.empty()) {
            // Its glowing parts (bulbs, diffusers), if any, drawn emissive in warm white.
            redline::MeshData glow;
            redline::ModelLoadOptions gopt = opt;
            gopt.nodes = {std::string(info.node) + "_glow"};
            if (redline::loadGltfModel(file, textures, glow, gopt, nullptr) && !glow.indices.empty()) {
                const uint32_t base = uint32_t(data.vertices.size());
                for (redline::Vertex v : glow.vertices) {
                    v.material = float(redline::Material::Emissive);
                    v.color = kitIsLight(Kit(k)) ? glm::vec3(0.34f, 0.31f, 0.26f) : glm::vec3(0.22f, 0.21f, 0.19f);
                    v.layer = -1.0f;
                    data.vertices.push_back(v);
                    data.bounds.include(v.position);
                }
                for (uint32_t i : glow.indices)
                    data.indices.push_back(base + i);
            }
            // Standing on y = 0, centred in x and z (as the loader would, but body and glow together).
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
            mb.box({-s.x * 0.5f, 0.0f, -s.z * 0.5f}, {s.x * 0.5f, s.y, s.z * 0.5f}, {0.8f, 0.8f, 0.78f}, redline::Material::Interior);
            g_loadedSize[size_t(k)] = s;
            out[size_t(k)] = std::move(mb.data());
        }
    }
    g_loaded = true;
    char note[160];
    std::snprintf(note, sizeof note, "Interior kit: %d fixtures, %zu triangles%s", kKitCount - missing, triangles,
                  missing ? " (some missing: boxes stand in)" : "");
    redline::log::info(note);
    return out;
}

} // namespace sandbox::interiors
