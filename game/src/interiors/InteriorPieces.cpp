#include "interiors/InteriorPieces.h"

#include <algorithm>
#include <cmath>

namespace sandbox::interiors {

const char* materialName(PieceMaterial m)
{
    switch (m) {
    case PieceMaterial::Wood: return "wood";
    case PieceMaterial::Upholstery: return "upholstery";
    case PieceMaterial::Glass: return "glass";
    case PieceMaterial::Metal: return "metal";
    case PieceMaterial::Ceramic: return "ceramic";
    case PieceMaterial::Paper: return "paper";
    case PieceMaterial::Plastic: return "plastic";
    case PieceMaterial::Stone: return "stone";
    case PieceMaterial::Plant: return "plant";
    }
    return "?";
}

const char* constructionName(Construction c) { return c == Construction::Masonry ? "masonry" : "drywall"; }

PieceMaterial furnitureMaterial(FurnitureId id)
{
    using F = FurnitureId;
    switch (id) {
    case F::Sofa: case F::SofaChesterfield: case F::SofaSectional: case F::ArmChair: case F::ModernArmChair:
    case F::LoungeChair: case F::Ottoman: case F::Bed:
        return PieceMaterial::Upholstery;
    case F::IndustrialTable: case F::MetalStool: case F::SteelShelves: case F::ToolCart: case F::ToolChest:
    case F::OfficeDesk: case F::DeskLamp: case F::FluorescentLight: case F::PendantLamp: case F::Toolbox: case F::BarStool:
        return PieceMaterial::Metal;
    case F::ModernCoffeeTable: return PieceMaterial::Stone; // a stone slab on gold legs
    case F::CeilingLamp: case F::Chandelier: return PieceMaterial::Glass;
    case F::PlantCalathea: case F::PlantAnthurium: case F::PlantFern: return PieceMaterial::Plant;
    case F::CardboardBox: return PieceMaterial::Paper;
    case F::Crate: return PieceMaterial::Plastic;
    default: return PieceMaterial::Wood;
    }
}

float furnitureMass(FurnitureId id)
{
    using F = FurnitureId;
    switch (id) {
    case F::Sofa: return 45.0f;
    case F::SofaChesterfield: return 60.0f;
    case F::SofaSectional: return 85.0f;
    case F::ArmChair: case F::ModernArmChair: return 22.0f;
    case F::LoungeChair: return 28.0f;
    case F::Ottoman: return 8.0f;
    case F::CoffeeTable: return 18.0f;
    case F::ModernCoffeeTable: return 70.0f;
    case F::IndustrialTable: return 30.0f;
    case F::DiningTable: return 55.0f;
    case F::DiningChair: case F::WoodenChair: return 6.0f;
    case F::RoundTable: return 16.0f;
    case F::Bed: return 75.0f;
    case F::Nightstand: return 12.0f;
    case F::Dresser: return 45.0f;
    case F::Sideboard: return 60.0f;
    case F::VintageCabinet: return 40.0f;
    case F::Bookshelf: return 35.0f;
    case F::SideTable: return 6.0f;
    case F::WallShelf: return 5.0f;
    case F::BarStool: case F::MetalStool: return 7.0f;
    case F::SteelShelves: return 25.0f;
    case F::ToolCart: return 40.0f;
    case F::ToolChest: return 90.0f;
    case F::OfficeDesk: return 65.0f;
    case F::DeskLamp: return 2.0f;
    case F::CeilingLamp: case F::PendantLamp: case F::FluorescentLight: return 3.0f;
    case F::Chandelier: return 15.0f;
    case F::PlantCalathea: case F::PlantAnthurium: case F::PlantFern: return 8.0f;
    case F::CardboardBox: return 4.0f;
    case F::DisplayShelves: return 30.0f;
    case F::Crate: return 3.0f;
    case F::Toolbox: return 9.0f;
    default: return 20.0f;
    }
}

PieceMaterial kitMaterial(Kit k)
{
    switch (k) {
    case Kit::BaseWhite: case Kit::BaseSage: case Kit::BaseOak: case Kit::SinkWhite: case Kit::SinkSage: case Kit::SinkOak:
    case Kit::WallWhite: case Kit::WallSage: case Kit::WallOak: case Kit::VanityWhite: case Kit::VanityWalnut:
        return PieceMaterial::Wood;
    case Kit::Toilet: case Kit::PedestalSink: case Kit::TubAlcove: case Kit::TubClawfoot: return PieceMaterial::Ceramic;
    case Kit::MedicineCabinet: case Kit::LightDome: case Kit::LightPendant: case Kit::LightShop: case Kit::Tv: return PieceMaterial::Glass;
    default: return PieceMaterial::Metal; // appliances, the troffer
    }
}

float kitMass(Kit k)
{
    switch (k) {
    case Kit::FridgeSteel: case Kit::FridgeWhite: return 90.0f;
    case Kit::Range: return 60.0f;
    case Kit::Dishwasher: return 40.0f;
    case Kit::Washer: return 70.0f;
    case Kit::Dryer: return 45.0f;
    case Kit::Toilet: return 40.0f;
    case Kit::TubAlcove: return 120.0f;
    case Kit::TubClawfoot: return 140.0f; // cast iron
    case Kit::PedestalSink: return 25.0f;
    case Kit::Hood: return 12.0f;
    case Kit::Tv: return 15.0f;
    case Kit::LightDome: case Kit::LightPendant: case Kit::LightTroffer: case Kit::LightShop: return 3.0f;
    case Kit::MedicineCabinet: return 8.0f;
    default: return 30.0f; // a run of cabinet
    }
}

PieceMaterial propMaterial(Prop p)
{
    using P = Prop;
    switch (p) {
    case P::BooksRow: case P::BookStack: case P::Magazines: case P::PaperStack: case P::BindersRow: case P::PizzaBox:
    case P::CardboardBoxes: case P::Calendar: case P::ArtPoster: case P::ToiletPaper: case P::PaperTowel: case P::InTray:
        return PieceMaterial::Paper;
    case P::Mug: case P::PlateSetting: case P::FruitBowl: case P::Ashtray: case P::VaseFlowers: case P::ToothbrushCup:
    case P::HerbPots: case P::Canisters:
        return PieceMaterial::Ceramic;
    case P::WineBottle: case P::MirrorRound: case P::PictureFrame: case P::PhotoFrames: case P::Candles: case P::Glasses:
    case P::Monitor:
        return PieceMaterial::Glass;
    case P::Kettle: case P::Toaster: case P::Pot: case P::FryingPan: case P::BeerCans: case P::Dumbbells: case P::TowelRail:
    case P::UmbrellaStand: case P::CoatHooks: case P::DeskLamp: case P::FloorLamp: case P::Watch: case P::CarKeys:
        return PieceMaterial::Metal;
    case P::ThrowBlanket: case P::Cushion: case P::PetBed: case P::LaundryBasket: case P::ClothesHeap: case P::Shoes:
    case P::Sneakers: case P::Towels: case P::BathMat: case P::Wallet:
        return PieceMaterial::Upholstery;
    case P::KnifeBlock: case P::UtensilCrock: case P::CuttingBoard: case P::Guitar: case P::ArtBlocks: case P::ArtLake:
    case P::ArtPrairie: case P::ArtGrid: case P::ArtWide: case P::WallClock: case P::JewelryBox:
        return PieceMaterial::Wood;
    case P::DeskPlant: return PieceMaterial::Plant;
    default: return PieceMaterial::Plastic;
    }
}

float propMass(Prop p)
{
    using P = Prop;
    switch (p) {
    case P::Dumbbells: return 20.0f;
    case P::Guitar: return 3.5f;
    case P::CardboardBoxes: return 12.0f;
    case P::LaundryBasket: case P::ClothesHeap: return 4.0f;
    case P::BooksRow: case P::BindersRow: return 6.0f;
    case P::FloorLamp: case P::TrashCan: case P::PetBed: return 4.0f;
    case P::Monitor: return 4.5f;
    case P::Laptop: return 1.8f;
    case P::Kettle: case P::Toaster: case P::CoffeeMaker: case P::Pot: return 1.8f;
    case P::WineBottle: return 1.3f;
    case P::BeerCans: return 2.2f;
    case P::PizzaBox: return 0.6f;
    default: break;
    }
    const glm::vec3 s = propSize(p);
    // Most of the rest: a light thing about a third full of its box, mostly air.
    return std::clamp(s.x * s.y * s.z * 250.0f, 0.05f, 10.0f);
}

namespace {

bool masonryRoom(const FloorPlan& p, RoomKind k)
{
    if (k == RoomKind::LiftShaft || k == RoomKind::LightCourt)
        return true;
    // Offices, hotels and the high-rises have concrete stair cores; the walk-ups' stairs are plaster on stud.
    const bool framed = p.use == buildings::Use::Office || p.use == buildings::Use::OfficeTower || p.use == buildings::Use::Hotel ||
                        p.use == buildings::Use::Apartments;
    return framed && k == RoomKind::StairHall;
}

} // namespace

std::vector<WallPiece> planWalls(const PlacedPlan& placed)
{
    const FloorPlan& p = placed.plan;
    const Frame& fr = placed.frame;
    std::vector<WallPiece> out;
    const float e = 0.03f;
    auto emit = [&](int floor, bool alongU, float line, float t0, float t1, float y0, float y1, float thick, float inward, int a, int b,
                    Construction c) {
        if (t1 - t0 < 0.05f || y1 - y0 < 0.05f)
            return;
        const float mid = (t0 + t1) * 0.5f, at = line + inward * thick * 0.5f;
        const glm::vec2 q = alongU ? glm::vec2(mid, at) : glm::vec2(at, mid);
        WallPiece w;
        const glm::vec3 x = alongU ? fr.dir(1.0f, 0.0f) : fr.dir(0.0f, 1.0f);
        const glm::vec3 z = alongU ? fr.dir(0.0f, 1.0f) : fr.dir(1.0f, 0.0f);
        w.basis = glm::mat3(x, glm::vec3(0.0f, 1.0f, 0.0f), z);
        w.centre = fr.P(q.x, q.y, (y0 + y1) * 0.5f);
        w.half = {(t1 - t0) * 0.5f, (y1 - y0) * 0.5f, thick * 0.5f};
        w.floor = floor;
        w.roomA = a;
        w.roomB = b;
        w.construction = c;
        out.push_back(w);
    };
    // A span of wall with the doors on its line cut out (a lintel left over each).
    auto span = [&](int floor, bool alongU, float line, float t0, float t1, float thick, float inward, int a, int b, Construction c) {
        const float y0 = p.floorY(floor), y1 = p.ceilingY(floor);
        std::vector<std::pair<float, float>> holes;
        std::vector<float> heads;
        for (const Door& d : p.doors)
            if (d.floor == floor && d.alongU == alongU && std::abs(d.line - line) < 0.12f && d.t1 > t0 && d.t0 < t1) {
                holes.push_back({std::max(d.t0, t0), std::min(d.t1, t1)});
                heads.push_back(d.height);
            }
        std::vector<size_t> order(holes.size());
        for (size_t i = 0; i < order.size(); ++i)
            order[i] = i;
        std::sort(order.begin(), order.end(), [&](size_t i, size_t j) { return holes[i].first < holes[j].first; });
        float from = t0;
        for (size_t i : order) {
            emit(floor, alongU, line, from, holes[i].first, y0, y1, thick, inward, a, b, c);
            emit(floor, alongU, line, holes[i].first, holes[i].second, y0 + heads[i], y1, thick, inward, a, b, c); // the lintel
            from = std::max(from, holes[i].second);
        }
        emit(floor, alongU, line, from, t1, y0, y1, thick, inward, a, b, c);
    };
    for (size_t ri = 0; ri < p.rooms.size(); ++ri) {
        const Room& r = p.rooms[ri];
        for (int side = 0; side < 4; ++side) {
            const bool alongU = side <= 1;
            const float line = side == 0 ? r.r.v0 : side == 1 ? r.r.v1 : side == 2 ? r.r.u0 : r.r.u1;
            const float t0 = alongU ? r.r.u0 : r.r.v0, t1 = alongU ? r.r.u1 : r.r.v1;
            const float len = alongU ? p.shell.D : p.shell.W;
            const float out1 = side == 0 || side == 2 ? -1.0f : 1.0f; // outward along the normal
            if (line < e || line > len - e) {
                // The outside shell: brick (party walls on the sides too), from its face inward.
                span(r.floor, alongU, line, t0, t1, kOuterWallInset, -out1, int(ri), -1, Construction::Masonry);
                continue;
            }
            // Inside: the rooms across it, span by span; each wall once (from the lower-numbered room).
            int cur = -2;
            float from = t0;
            const float step = 0.1f;
            for (float t = t0 + step * 0.5f;; t += step) {
                const bool end = t > t1;
                int nb = -2;
                if (!end) {
                    const glm::vec2 probe = alongU ? glm::vec2(t, line + out1 * 0.15f) : glm::vec2(line + out1 * 0.15f, t);
                    nb = p.roomAt(r.floor, probe);
                }
                if (end || nb != cur) {
                    const float to = end ? t1 : t - step * 0.5f;
                    if (cur != -2 && (cur > int(ri) || cur < 0)) {
                        const bool masonry = masonryRoom(p, r.kind) || (cur >= 0 && masonryRoom(p, p.rooms[size_t(cur)].kind)) || cur < 0;
                        span(r.floor, alongU, line, from, to, kPartitionHalf * 2.0f, 0.0f, int(ri), cur,
                             masonry ? Construction::Masonry : Construction::Drywall);
                    }
                    if (end)
                        break;
                    cur = nb;
                    from = to;
                }
            }
        }
    }
    return out;
}

std::vector<std::vector<RoomLink>> roomGraph(const FloorPlan& p)
{
    std::vector<std::vector<RoomLink>> g(p.rooms.size());
    for (size_t di = 0; di < p.doors.size(); ++di) {
        const Door& d = p.doors[di];
        if (d.a < 0)
            continue;
        // Cased openings have no leaf; interior doors stand open (InteriorMeshes); the rest have leaves.
        const bool open = d.kind == DoorKind::Cased || d.kind == DoorKind::Interior;
        RoomLink l;
        l.to = d.b;
        l.door = int(di);
        l.openAir = open;
        g[size_t(d.a)].push_back(l);
        if (d.b >= 0) {
            l.to = d.a;
            g[size_t(d.b)].push_back(l);
        }
    }
    for (size_t si = 0; si < p.stairs.size(); ++si) {
        const Stair& s = p.stairs[si];
        const int lo = p.roomAt(s.floor, s.hall.centre()), hi = p.roomAt(s.floor + 1, s.hall.centre());
        if (lo < 0 || hi < 0)
            continue;
        RoomLink l;
        l.stair = int(si);
        l.to = hi;
        g[size_t(lo)].push_back(l);
        l.to = lo;
        g[size_t(hi)].push_back(l);
    }
    // Lift shafts: one open chimney floor to floor.
    for (size_t i = 0; i < p.rooms.size(); ++i) {
        const Room& r = p.rooms[i];
        if (r.kind != RoomKind::LiftShaft)
            continue;
        const int up = p.roomAt(r.floor + 1, r.r.centre());
        if (up < 0 || p.rooms[size_t(up)].kind != RoomKind::LiftShaft)
            continue;
        RoomLink l;
        l.door = -2;
        l.to = up;
        g[i].push_back(l);
        l.to = int(i);
        g[size_t(up)].push_back(l);
    }
    return g;
}

} // namespace sandbox::interiors
