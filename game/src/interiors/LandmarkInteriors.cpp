#include "interiors/LandmarkInteriors.h"

#include "Random.h"
#include "World.h"
#include "buildings/MarinaPity.h"
#include "buildings/WheeliesTower.h"
#include "places/Furniture.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>

namespace sandbox::interiors {

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kHalfPi = kPi * 0.5f;

// The model's frame for a yaw (0: its front faces +Z), as the furniture is drawn.
glm::mat3 yawBasis(float yaw)
{
    const glm::vec3 front{std::sin(yaw), 0.0f, std::cos(yaw)};
    return glm::mat3(glm::vec3(front.z, 0.0f, -front.x), glm::vec3(0.0f, 1.0f, 0.0f), front);
}

// Puts things into one landmark's frame (local metres round its centre, y above the street).
class Dresser {
public:
    Dresser(LandmarkDressing& out, glm::vec2 centre, float base, uint64_t seed) : m_out(out), m_c(centre), m_base(base), m_seed(seed) {}

    glm::vec3 P(float x, float y, float z) const { return {m_c.x + x, m_base + y, m_c.y + z}; }

    void fit(FurnitureId id, float x, float y, float z, float yaw)
    {
        Fitting f;
        f.model = id;
        f.position = P(x, y, z);
        f.yaw = yaw;
        m_out.furniture.push_back(f);
    }
    void kit(Kit k, float x, float y, float z, float yaw)
    {
        m_out.kit.push_back({k, yawBasis(yaw), P(x, y, z)});
    }
    // A ceiling fitting hung from a ceiling at height `ceiling`.
    void light(Kit k, float x, float ceiling, float z, float yaw = 0.0f) { kit(k, x, ceiling - kitSize(k).y, z, yaw); }
    LandmarkProp& prop(Prop p, float x, float y, float z, float yaw, int value = 0)
    {
        LandmarkProp lp;
        lp.prop = p;
        lp.basis = yawBasis(yaw);
        lp.position = P(x, y, z);
        lp.key = hashOf(m_seed, 0x1A4D, uint64_t(m_out.props.size()), uint64_t(p));
        lp.value = value;
        m_out.props.push_back(lp);
        return m_out.props.back();
    }
    // Something on a piece of furniture's top: (along, toward its front) from its middle, in its frame.
    LandmarkProp& on(Prop p, glm::vec3 at, float yaw, float along, float forward, float top, float turn = 0.0f, int value = 0)
    {
        const glm::vec3 front{std::sin(yaw), 0.0f, std::cos(yaw)};
        const glm::vec3 right{front.z, 0.0f, -front.x};
        const glm::vec3 q = at + right * along + front * forward;
        return prop(p, q.x, at.y + top, q.z, yaw + turn, value);
    }
    // A picture on a wall whose face is at (x, z), facing `yaw`, its bottom at y.
    void hang(Prop p, float x, float y, float z, float yaw)
    {
        const glm::vec3 front{std::sin(yaw), 0.0f, std::cos(yaw)};
        const float d = propSize(p).z * 0.5f + 0.005f;
        prop(p, x + front.x * d, y, z + front.z * d, yaw);
    }

    // A desk someone works at: screen, keyboard, phone, paper, a mug; `at` its middle on the floor (local).
    // `monitors`: false where the tower already draws its glowing screens (the trading floor).
    void desk(glm::vec3 at, float yaw, Random& rng, bool monitors, float wealth)
    {
        const glm::vec3 sz = furnitureSize(FurnitureId::OfficeDesk);
        const float top = sz.y, w = sz.x, d = sz.z;
        if (monitors) {
            if (rng.chance(0.25f)) {
                on(Prop::Laptop, at, yaw, -0.1f, 0.05f, top);
            } else {
                on(Prop::Monitor, at, yaw, -0.05f, -d * 0.28f, top);
                if (rng.chance(0.35f))
                    on(Prop::Monitor, at, yaw, 0.55f, -d * 0.24f, top, -0.35f);
            }
        }
        on(Prop::Keyboard, at, yaw, -0.05f, d * 0.12f, top);
        on(Prop::DeskPhone, at, yaw, w * 0.36f, -d * 0.1f, top, -0.3f);
        on(rng.chance(0.5f) ? Prop::PaperStack : Prop::InTray, at, yaw, -w * 0.36f, -d * 0.15f, top, 0.2f);
        if (rng.chance(0.7f))
            on(Prop::Mug, at, yaw, w * 0.22f, d * 0.22f, top, rng.range(0.0f, 6.0f));
        if (rng.chance(0.5f))
            on(Prop::PenCup, at, yaw, -w * 0.26f, d * 0.2f, top);
        if (rng.chance(0.35f))
            on(Prop::DeskPlant, at, yaw, -w * 0.42f, d * 0.25f, top);
        if (rng.chance(0.3f))
            on(Prop::PictureFrame, at, yaw, w * 0.4f, -d * 0.3f, top, -0.4f);
        if (rng.chance(0.2f))
            on(Prop::BindersRow, at, yaw, -w * 0.25f, -d * 0.36f, top);
        // Someone stepped away: their phone or wallet is still there.
        if (rng.chance(0.12f))
            on(Prop::Phone, at, yaw, 0.35f, d * 0.3f, top, 0.5f, int(180.0f + 300.0f * wealth * rng.range(0.6f, 1.4f)));
        else if (rng.chance(0.06f))
            on(Prop::Wallet, at, yaw, 0.4f, d * 0.3f, top, 0.3f, int(60.0f + 400.0f * wealth * rng.range(0.5f, 1.5f)));
        // The bin under it.
        const glm::vec3 front{std::sin(yaw), 0.0f, std::cos(yaw)};
        const glm::vec3 right{front.z, 0.0f, -front.x};
        const glm::vec3 b = at + right * (w * 0.5f + 0.22f) - front * (d * 0.25f);
        prop(Prop::TrashCan, b.x, at.y, b.z, yaw);
    }

private:
    LandmarkDressing& m_out;
    glm::vec2 m_c;
    float m_base;
    uint64_t m_seed;
};

// ---- Wheelie's Tower ----------------------------------------------------------------
// Its floor plates (buildings/WheeliesTower.cpp plans(): floor, tubes, ceiling height).
// Tubes: rows 0 north..2 south, columns 0 west..2 east, kTube on a side, the bundle
// centred on the frame. The core (six shafts and the lift lobby) is the centre tube's
// middle: kept clear.
struct TowerFloor {
    int floor;
    std::vector<glm::ivec2> tubes;
    float ceil;
};

float slabY(int floor) { return float(floor - 1) * buildings::kFloorHeight; }
glm::vec2 tubeMin(int r, int q) { return {-buildings::kHalfBase + float(q) * buildings::kTube, -buildings::kHalfBase + float(r) * buildings::kTube}; }
bool inCore(float x, float z) { return x > -9.4f && x < 6.0f && z > -6.4f && z < 6.4f; }

void dressWheelies(const World& world, LandmarkDressing& out)
{
    const buildings::TowerFrame F = buildings::wheeliesFrame(world);
    Dresser d(out, F.centre, F.base, 0x3EE1E5ull);
    Random rng(0x3EE1E5ull);
    const float h = kHalfPi;
    const std::vector<TowerFloor> floors = {
        {1, {{0, 0}, {0, 1}, {0, 2}, {1, 0}, {1, 1}, {1, 2}, {2, 0}, {2, 1}, {2, 2}}, 7.3f},
        {3, {{1, 0}, {1, 1}, {1, 2}, {2, 0}, {2, 1}, {2, 2}}, 3.6f},
        {33, {{1, 1}}, 3.4f},
        {40, {{1, 1}, {1, 0}}, 3.0f},
        {66, {{1, 1}}, 3.4f},
        {70, {{1, 1}, {1, 0}, {0, 1}}, 3.0f},
        {99, {{1, 1}, {1, 0}}, 3.4f},
        {103, {{1, 1}, {1, 0}}, 3.7f},
    };
    // ---- Light fittings ----
    for (const TowerFloor& f : floors) {
        const float y = slabY(f.floor), ceil = y + f.ceil;
        for (const glm::ivec2& t : f.tubes) {
            const glm::vec2 lo = tubeMin(t.x, t.y);
            if (f.floor == 1) {
                // The lobby's 7 m ceiling: big pendants on a 7.6 m grid.
                for (int i = 0; i < 3; ++i)
                    for (int j = 0; j < 3; ++j) {
                        const float x = lo.x + (float(i) + 0.5f) * buildings::kTube / 3.0f, z = lo.y + (float(j) + 0.5f) * buildings::kTube / 3.0f;
                        if (!inCore(x, z))
                            d.light(Kit::LightPendant, x, ceil, z);
                    }
                continue;
            }
            if (f.floor == 99)
                continue; // the Sky Room: pendants over its tables (below)
            // Offices and lobbies: troffers on a 3.2 m grid; the Skydeck and the museum: track spots.
            const bool spots = f.floor == 103 || f.floor == 3;
            const float step = spots ? 3.8f : 3.2f;
            const int n = std::max(1, int(std::round(buildings::kTube / step)));
            for (int i = 0; i < n; ++i)
                for (int j = 0; j < n; ++j) {
                    const float x = lo.x + (float(i) + 0.5f) * buildings::kTube / float(n);
                    const float z = lo.y + (float(j) + 0.5f) * buildings::kTube / float(n);
                    if (inCore(x, z))
                        continue;
                    d.light(spots ? Kit::LightShop : Kit::LightTroffer, x, ceil, z);
                }
        }
    }

    // ---- The lobby: the security desk ----
    {
        // The desk (x -17..-15.6, z -4..4, 1.1 high): the guards face the Wacky Drive doors (west).
        const float top = 1.1f, x = -16.3f;
        d.prop(Prop::Monitor, x + 0.35f, top, -1.6f, -h);
        d.prop(Prop::Monitor, x + 0.35f, top, -0.9f, -h - 0.3f);
        d.prop(Prop::Monitor, x + 0.35f, top, 1.2f, -h);
        d.prop(Prop::Keyboard, x - 0.1f, top, -1.3f, -h);
        d.prop(Prop::DeskPhone, x - 0.05f, top, 0.2f, -h + 0.3f);
        d.prop(Prop::PaperStack, x - 0.3f, top, 2.4f, -h + 0.1f); // the sign-in book
        d.prop(Prop::PenCup, x - 0.35f, top, 2.9f, -h);
        d.prop(Prop::Mug, x + 0.1f, top, -2.6f, 1.0f);
        d.prop(Prop::Magazines, x + 0.2f, top, 3.3f, -h);
        d.fit(FurnitureId::ModernArmChair, -15.0f, 0.0f, -1.2f, -h);
        d.fit(FurnitureId::ModernArmChair, -15.0f, 0.0f, 1.4f, -h);
        d.prop(Prop::UmbrellaStand, -26.0f, 0.0f, -32.8f, 0.0f);
        d.prop(Prop::TrashCan, -26.0f, 0.0f, 32.8f, kPi);
    }

    // ---- The sky lobbies (33, 66): art on the blind walls of the centre tube ----
    for (int fl : {33, 66}) {
        const float y = slabY(fl);
        const float wall = buildings::kTube * 0.5f - 0.15f;
        d.hang(Prop::ArtWide, -wall, y + 1.3f, 6.5f, h);
        d.hang(Prop::ArtLake, wall, y + 1.3f, 6.5f, -h);
        d.hang(Prop::WallClock, 0.0f, y + 2.4f, wall, kPi);
        d.prop(Prop::TrashCan, -9.0f, y, 10.6f, kPi);
        d.prop(Prop::UmbrellaStand, 9.0f, y, 10.6f, kPi);
    }

    // ---- 40: Brinkley & Vane LLP ----
    {
        const float y = slabY(40);
        // The associates' desks along the west windows (the tower's fittings: OfficeDesk at -31, facing west).
        for (int i = 0; i < 5; ++i) {
            const float z = -9.0f + float(i) * 4.5f;
            d.desk({-31.0f, y, z}, -h, rng, true, 0.8f);
        }
        // Reception: a coffee table's magazines, a lamp, the firm's books.
        d.on(Prop::Magazines, {-16.0f, y, -5.0f}, 0.0f, 0.0f, 0.1f, furnitureSize(FurnitureId::CoffeeTable).y);
        d.on(Prop::VaseFlowers, {-16.0f, y, -5.0f}, 0.0f, 0.1f, -0.25f, furnitureSize(FurnitureId::CoffeeTable).y);
        d.prop(Prop::FloorLamp, -15.6f, y, -9.6f, h);
        // The partners' conference room east of the core: a long table, chairs, the art.
        const glm::vec3 table{8.6f, y, 0.0f};
        d.fit(FurnitureId::DiningTable, table.x, y, table.z, 0.0f);
        const float tTop = furnitureSize(FurnitureId::DiningTable).y;
        for (int s = -1; s <= 1; s += 2)
            for (int k = 0; k < 3; ++k) {
                const float z = -0.75f + float(k) * 0.75f;
                d.fit(FurnitureId::ModernArmChair, table.x + float(s) * 1.05f, y, z, s > 0 ? -h : h);
                d.on(Prop::PaperStack, table, 0.0f, float(s) * 0.45f, z, tTop, float(s) * h);
            }
        d.on(Prop::DeskPhone, table, 0.0f, 0.0f, -0.9f, tTop);
        d.on(Prop::Laptop, table, 0.0f, 0.4f, 0.75f, tTop, -h);
        d.on(Prop::Mug, table, 0.0f, -0.35f, 0.2f, tTop, 0.7f);
        d.on(Prop::Mug, table, 0.0f, 0.3f, -0.4f, tTop, 2.1f);
        d.on(Prop::Watch, table, 0.0f, -0.4f, -0.6f, tTop, 0.4f, 2400); // a partner's, left by the laptop
        d.hang(Prop::ArtGrid, buildings::kTube * 0.5f - 0.15f, y + 1.1f, 0.0f, -h);
        d.fit(FurnitureId::Sideboard, 6.6f, y, 8.6f, h);
        d.on(Prop::WineBottle, {6.6f, y, 8.6f}, h, 0.6f, 0.0f, furnitureSize(FurnitureId::Sideboard).y);
        d.on(Prop::BooksRow, {6.6f, y, 8.6f}, h, -0.5f, 0.0f, furnitureSize(FurnitureId::Sideboard).y);
        d.fit(FurnitureId::PlantCalathea, 10.4f, y, -10.4f, 0.0f);
        d.hang(Prop::WallClock, -9.6f, y + 2.1f, -3.5f, -h); // on the core's west face, over reception
    }

    // ---- 70: Triple Witching Trading ----
    {
        const float y = slabY(70);
        for (int row = 0; row < 4; ++row)
            for (int i = 0; i < 6; ++i)
                d.desk({-31.0f + float(i) * 3.4f, y, -8.0f + float(row) * 4.4f}, 0.0f, rng, false, 0.7f);
        for (int i = 0; i < 5; ++i)
            d.desk({-6.0f + float(i) * 3.0f, y, -30.0f}, 0.0f, rng, true, 0.9f);
        // The board: market screens on the core's west face, the floor's clock.
        d.hang(Prop::WallClock, -9.6f, y + 2.3f, 0.0f, -h);
        d.prop(Prop::PizzaBox, -14.0f, y + 0.0f, 9.5f, 0.6f); // a late night on the desk
        d.prop(Prop::CardboardBoxes, -33.2f, y, 10.4f, h);
    }

    // ---- 99: The Sky Room ----
    {
        const float y = slabY(99), ceil = y + 3.4f;
        const float tTop = furnitureSize(FurnitureId::RoundTable).y;
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j) {
                const glm::vec3 t{-30.0f + float(i) * 6.5f, y, -7.0f + float(j) * 7.0f};
                d.light(Kit::LightPendant, t.x, ceil, t.z);
                for (int s = 0; s < 4; ++s) {
                    const float a = float(s) * h + 0.4f;
                    d.prop(Prop::PlateSetting, t.x + std::sin(a) * 0.32f, y + tTop, t.z + std::cos(a) * 0.32f, a + kPi);
                }
                d.on(Prop::Candles, t, 0.0f, 0.0f, 0.0f, tTop);
                if ((i + j) % 2 == 0)
                    d.on(Prop::WineBottle, t, 0.0f, 0.12f, -0.1f, tTop);
                else
                    d.on(Prop::VaseFlowers, t, 0.0f, -0.1f, 0.1f, tTop);
            }
        // The bar (x 6.8..7.8, z -10..-4, 1.1 high): bottles, glasses' worth of mugs, the till's cash.
        const float bar = 1.1f;
        for (int k = 0; k < 4; ++k)
            d.prop(Prop::WineBottle, 7.4f, y + bar, -9.4f + float(k) * 0.25f, -h);
        d.prop(Prop::BeerCans, 7.3f, y + bar, -6.5f, -h);
        d.prop(Prop::FruitBowl, 7.3f, y + bar, -5.4f, -h);
        d.prop(Prop::CashRoll, 7.5f, y + bar, -4.5f, h, 650); // the night's tips by the till
        // The back bar against the east wall.
        d.fit(FurnitureId::Sideboard, 10.6f, y, -7.0f, -h);
        const float sb = furnitureSize(FurnitureId::Sideboard).y;
        for (int k = 0; k < 6; ++k)
            d.on(Prop::WineBottle, {10.6f, y, -7.0f}, -h, -0.9f + float(k) * 0.36f, 0.0f, sb);
        d.hang(Prop::MirrorRound, buildings::kTube * 0.5f - 0.15f, y + 1.4f, -7.0f, -h);
        d.light(Kit::LightPendant, 7.3f, ceil, -8.5f);
        d.light(Kit::LightPendant, 7.3f, ceil, -5.5f);
    }

    // ---- 103: the Skydeck's gift shop ----
    {
        const float y = slabY(103), counter = 1.0f;
        d.prop(Prop::Magazines, 8.0f, y + counter, 8.5f, kPi);   // postcards
        d.prop(Prop::PictureFrame, 8.8f, y + counter, 8.4f, kPi + 0.3f);
        d.prop(Prop::Mug, 9.5f, y + counter, 8.6f, kPi);         // souvenir mugs
        d.prop(Prop::Mug, 9.75f, y + counter, 8.45f, kPi + 1.0f);
        d.prop(Prop::CashRoll, 10.1f, y + counter, 8.7f, kPi, 420);
        d.prop(Prop::TrashCan, 5.0f, y, 10.6f, kPi);
    }
}

// ---- Marina Pity: The Husk -------------------------------------------------------------
// The east cob's crown: a round glass drum 15.2 m across the radius, 7.6 m tall, the lift
// core in its middle (MarinaPity.cpp). Its furniture stays the buildings thread's; this adds
// the kitchen run, a freestanding tub, art on the core and everything on the tables.
// Nothing here can be pocketed: it's the city's one penthouse, and it may be Teo's.
void dressHusk(const World& world, LandmarkDressing& out)
{
    const buildings::TowerLayout& L = buildings::marinaLayout(world);
    if (L.banks.size() < 2)
        return;
    const glm::vec2 o = buildings::cobCentre(1);
    const float floorY = float(buildings::kCobTurns[1] + 1) * buildings::kCobPitch + 0.02f;
    const float ceil = 7.6f - 0.25f; // heights below are above the Husk's floor
    Dresser d(out, L.frame.centre + o, L.frame.base + floorY, 0x4A5Cull);
    const float h = kHalfPi;
    // The kitchen: a run behind the island (island x 3.5..8.5, z -5.6..-4.6), facing it.
    {
        const float z = -7.6f;
        const Kit run[] = {Kit::FridgeSteel, Kit::BaseOak, Kit::SinkOak, Kit::Dishwasher, Kit::BaseOak, Kit::Range, Kit::BaseOak};
        float x = 3.0f;
        for (Kit k : run) {
            const float w = kitSize(k).x;
            d.kit(k, x + w * 0.5f, 0.0f, z, 0.0f);
            x += w;
        }
        const float worktop = kitSize(Kit::BaseOak).y;
        d.prop(Prop::KnifeBlock, 4.3f, worktop, z - 0.1f, 0.0f);
        d.prop(Prop::CoffeeMaker, 6.9f, worktop, z - 0.15f, 0.0f);
        d.prop(Prop::Canisters, 7.6f, worktop, z - 0.15f, 0.0f);
        d.prop(Prop::DishRack, 4.9f, worktop, z - 0.05f, 0.0f);
        // On the island.
        d.prop(Prop::FruitBowl, 5.0f, 1.05f, -5.1f, 0.0f);
        d.prop(Prop::WineBottle, 7.2f, 1.05f, -5.2f, 0.0f);
        d.prop(Prop::CuttingBoard, 6.2f, 1.05f, -5.15f, 0.2f);
        d.prop(Prop::HerbPots, 8.0f, 1.05f, -5.0f, 0.0f);
        for (float x2 : {4.5f, 6.0f, 7.5f})
            d.light(Kit::LightPendant, x2, ceil, -5.1f);
    }
    // The dining table (DiningTable at -7, 6, turned): six places, candles, flowers.
    {
        const glm::vec3 t{-7.0f, 0.0f, 6.0f};
        const float top = furnitureSize(FurnitureId::DiningTable).y;
        for (float dz : {-1.0f, 0.0f, 1.0f}) {
            d.prop(Prop::PlateSetting, t.x - 0.42f, top, t.z + dz, h);
            d.prop(Prop::PlateSetting, t.x + 0.42f, top, t.z + dz, -h);
        }
        d.prop(Prop::Candles, t.x, top, t.z - 0.5f, 0.0f);
        d.prop(Prop::VaseFlowers, t.x, top, t.z + 0.3f, 0.0f);
        d.prop(Prop::WineBottle, t.x + 0.1f, top, t.z - 0.1f, 0.0f);
        d.light(Kit::LightPendant, t.x, ceil, t.z - 0.7f);
        d.light(Kit::LightPendant, t.x, ceil, t.z + 0.7f);
    }
    // The living room (sectional at 6, 7.5 facing north, slab table at 6, 5).
    {
        const float top = furnitureSize(FurnitureId::ModernCoffeeTable).y;
        d.prop(Prop::Magazines, 6.0f, top, 4.6f, 0.2f);
        d.prop(Prop::Candles, 6.05f, top, 5.4f, 0.0f);
        d.prop(Prop::Remote, 5.9f, top, 5.0f, 1.2f);
        d.prop(Prop::FloorLamp, 10.6f, 0.0f, 8.2f, -2.4f);
        d.prop(Prop::FloorLamp, 1.4f, 0.0f, 8.2f, 2.4f);
        d.prop(Prop::Guitar, 11.8f, 0.0f, 2.0f, -h);
    }
    // The bedroom (bed at -6, -8; nightstands either side; the screen wall to the south).
    {
        const float ns = furnitureSize(FurnitureId::Nightstand).y;
        d.prop(Prop::TableLamp, -7.6f, ns, -9.25f, 0.0f);
        d.prop(Prop::TableLamp, -4.4f, ns, -9.25f, 0.0f);
        d.prop(Prop::AlarmClock, -4.2f, ns, -9.05f, 0.3f);
        d.prop(Prop::BookStack, -7.75f, ns, -9.0f, 0.2f);
        d.prop(Prop::Glasses, -7.4f, ns, -8.95f, 0.6f);
        d.prop(Prop::ThrowBlanket, -6.0f, 0.55f, -7.0f, 0.0f);
        // A freestanding tub by the glass, the city below.
        d.kit(Kit::TubClawfoot, -10.4f, 0.0f, -7.2f, h);
        d.prop(Prop::Towels, -10.4f, 0.0f, -5.9f, h);
        d.prop(Prop::BathMat, -9.4f, 0.0f, -7.2f, h);
    }
    // Art on the stone core (its faces 1.76 m from the middle; the lift doors face south).
    {
        const float f = 1.78f;
        d.hang(Prop::ArtLake, 0.0f, 1.3f, -f, kPi);
        d.hang(Prop::ArtWide, -f, 1.3f, 0.0f, -h);
        d.hang(Prop::ArtBlocks, f, 1.3f, 0.0f, h);
    }
}

} // namespace

LandmarkDressing landmarkDressing(const World& world, int bx, int bz)
{
    LandmarkDressing out;
    if (const LandmarkPlacement* w = buildings::wheeliesPlacement(world))
        if (w->bx0 == bx && w->bz0 == bz)
            dressWheelies(world, out);
    if (const LandmarkPlacement* m = buildings::marinaPlacement(world))
        if (m->bx0 == bx && m->bz0 == bz)
            dressHusk(world, out);
    return out;
}

} // namespace sandbox::interiors
