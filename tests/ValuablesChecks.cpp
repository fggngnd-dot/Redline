// Headless checks of the valuables (game/src/valuables/, GemProject G1):
//
//   * the catalogue: all 509 of vvslov's gems and the bullion, coins, jewelry,
//     cash and papers load, with real sizes, masses that match their metal's
//     density, and values that follow the spot prices;
//   * the gem meshes: every cut is there and comes out at the stone's size;
//   * the loot physics: a gold bar, a coin, a ruby, a pearl, a banknote and a
//     chain dropped on a floor all come to rest lying on it (not in it, not
//     floating), the note takes longer to come down than the coin (it flutters),
//     the chain lies out flat, a coin rolls when flicked, and the gem stays put;
//   * the haul: pockets take small things and refuse a 12 kg bar, a duffel bag
//     takes it, cash goes into your money, a fence pays its share, and the
//     save lines bring it all back.
//
// Run RedlineValuablesChecks; it returns non-zero if any check failed.

#include "valuables/LootPhysics.h"
#include "valuables/LootSystem.h"
#include "valuables/VehicleStash.h"
#include "Cars.h"
#include "valuables/Valuables.h"
#include "CarModels.h"
#include "vehicles/ArmoredTruck.h"
#include "redline/physics/Vehicle.h"
#include "redline/physics/PhysicsWorld.h"

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <sstream>
#include <string>

using namespace sandbox::valuables;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.4f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    std::fflush(stdout);
    if (!ok)
        ++g_failures;
}

void catalogueChecks(Catalogue& c)
{
    std::printf("Catalogue\n");
    check(c.ofFamily(Family::Gem).size() == 509, "all of GemProject's 509 gems", double(c.ofFamily(Family::Gem).size()));
    check(c.count() >= 540, "plus bullion, coins, jewelry, cash, papers, gadgets, bags", c.count());
    const Kind& bar = c.kind(c.find("gold_kilobar"));
    check(std::abs(bar.mass - 1.0f) < 1e-4f, "a kilobar weighs a kilo", bar.mass);
    // Gold is 19.32 g/cm3: a cast bar's trapezoid holds about 0.85 of its box.
    const float density = bar.mass / (bar.volumeLitres() * 0.85f);
    check(density > 17.0f && density < 21.5f, "and its size fits gold's density (kg/l)", density);
    const Kind& big = c.kind(c.find("gold_400oz"));
    check(std::abs(float(big.value) / float(bar.value) - 12.441f) < 0.3f, "a 400 oz bar is worth 12.44 kilobars", float(big.value) / float(bar.value));
    int bad = 0;
    float heaviest = 0.0f;
    for (int g : c.ofFamily(Family::Gem)) {
        const Kind& k = c.kind(g);
        const float mm = std::max(k.size.x, std::max(k.size.y, k.size.z)) * 1000.0f;
        bad += (mm < 2.0f || mm > 80.0f || k.mass <= 0.0f || k.value <= 0 || k.cut < 0 || k.ior < 1.0f) ? 1 : 0;
        heaviest = std::max(heaviest, k.mass);
    }
    check(bad == 0, "every gem has a size (2-80 mm), mass, value, cut and refractive index", bad);
    check(heaviest < 0.2f, "no stone weighs more than 200 g", heaviest);
    const Kind& ruby = c.kind(c.find("ruby"));
    check(ruby.carats > 0.5f && ruby.carats < 5.0f && ruby.ior > 1.75f && ruby.ior < 1.78f, "a ruby: 1-5 carats, n = 1.76-1.77", ruby.carats);
    const Kind& vvs = c.kind(c.find("vvsdiamond"));
    check(std::abs(vvs.ior - 2.417f) < 0.01f && vvs.optic == 0 && vvs.value > ruby.value, "a VVS diamond: n = 2.417, clear, worth more", vvs.ior);
    bool namesOk = true;
    for (const Kind& k : c.kinds())
        for (const std::string& f : k.facts)
            namesOk = namesOk && f.find("Diana") == std::string::npos && f.find('$') == std::string::npos;
    check(namesOk, "no gem fact names real royals or prices", 1.0);
}

void meshChecks(Catalogue& c)
{
    std::printf("Gem meshes\n");
    int missing = 0, wrong = 0;
    for (int g : c.ofFamily(Family::Gem)) {
        const redline::MeshData m = c.meshFor(g);
        const Kind& k = c.kind(g);
        if (m.empty() || m.vertices.front().material != float(redline::Material::Gem)) {
            ++missing;
            continue;
        }
        const glm::vec3 size = m.bounds.max - m.bounds.min;
        for (int a = 0; a < 3; ++a)
            if (std::abs(size[a] - k.size[a]) > k.size[a] * 0.05f + 0.0002f)
                ++wrong;
    }
    check(missing == 0, "every gem has its cut, shaded as a gem", missing);
    check(wrong == 0, "every gem comes out at its real size", wrong);
}

struct Drop {
    const char* id;
    float x;
};

void physicsChecks(Catalogue& c)
{
    std::printf("Loot physics\n");
    LootPhysics phys;
    phys.addFloor({0.0f, -0.05f, 0.0f}, {3.0f, 0.05f, 3.0f}); // a floor, top at y = 0
    const Drop drops[] = {{"gold_kilobar", -1.0f}, {"gold_coin", -0.6f}, {"ruby", -0.3f}, {"tahitianpearl", 0.0f},
                          {"note_100", 0.3f}, {"cuban_chain", 0.9f}, {"gold_400oz", 1.6f}};
    std::vector<int> handles;
    std::vector<float> landed;
    for (const Drop& d : drops) {
        const int k = c.find(d.id);
        Pose p;
        p.position = {d.x, 1.0f, 0.0f};
        p.rotation = glm::angleAxis(0.4f, glm::normalize(glm::vec3(1.0f, 0.3f, 0.2f)));
        if (c.kind(k).shape == Shape::Chain)
            p.rotation = glm::angleAxis(1.2f, glm::vec3(1.0f, 0.0f, 0.0f)); // dropped hanging
        std::vector<glm::vec3> hull;
        if (c.kind(k).shape == Shape::Hull) {
            const redline::MeshData m = c.meshFor(k);
            for (const redline::Vertex& v : m.vertices)
                hull.push_back(v.position);
        }
        handles.push_back(phys.add(c.kind(k), p, hull));
        if (std::getenv("LOOT_TRACE"))
            std::printf("    %s handle %d\n", d.id, handles.back());
        landed.push_back(-1.0f);
    }
    float t = 0.0f;
    for (; t < 12.0f; t += 1.0f / 60.0f) {
        phys.step(1.0f / 60.0f);
        for (size_t i = 0; i < handles.size(); ++i)
            if (landed[i] < 0.0f && phys.pose(handles[i]).position.y < 0.05f)
                landed[i] = t;
        if (std::getenv("LOOT_TRACE") && int(t * 60.0f) % 6 == 0) {
            const Pose n = phys.pose(handles[4]);
            std::printf("    t %.2f note y %.3f up %.2f\n", t, n.position.y, (n.rotation * glm::vec3(0, 1, 0)).y);
        }
        if (t > 2.0f && phys.awakeCount() == 0)
            break;
    }
    check(phys.awakeCount() == 0, "everything comes to rest (s)", t);
    for (size_t i = 0; i < handles.size(); ++i)
        if (!phys.sleeping(handles[i]))
            std::printf("    still moving: %s at %.3f m/s\n", drops[i].id, double(glm::length(phys.velocity(handles[i]))));
    for (size_t i = 0; i < handles.size(); ++i) {
        const Kind& k = c.kind(c.find(drops[i].id));
        std::vector<Pose> links;
        phys.links(handles[i], links);
        float low = 1e9f, high = -1e9f;
        for (const Pose& l : links) {
            low = std::min(low, l.position.y);
            high = std::max(high, l.position.y);
        }
        const glm::vec3 up = phys.pose(handles[i]).rotation * glm::vec3(0, 1, 0);
        const float lift = phys.pose(handles[i]).position.y;
        const float half = std::max(k.size.y * 0.5f, 0.0005f);
        if (k.shape == Shape::Chain) {
            check(high < 0.02f && low > -0.002f, std::string(k.name) + ": lies out flat on the floor (top link, m)", high);
        } else if (k.shape == Shape::Sheet || k.family == Family::Metal || k.shape == Shape::Cylinder) {
            check(lift > -0.001f && lift < half + 0.004f && std::abs(up.y) > 0.95f,
                  std::string(k.name) + ": lies flat on the floor (centre height, m)", lift);
        } else {
            const float r = 0.5f * std::max(k.size.x, std::max(k.size.y, k.size.z));
            check(lift > 0.0005f && lift < r + 0.003f, std::string(k.name) + ": rests on the floor (centre height, m)", lift);
        }
    }
    check(landed[4] > landed[1] + 0.25f, "the banknote flutters down well after the coin (s later)", landed[4] - landed[1]);
    // A flick sends the coin rolling or sliding; a gem on its pavilion stays put.
    const glm::vec3 before = phys.pose(handles[1]).position;
    phys.push(handles[1], {0.03393f * 1.2f, 0.0f, 0.0f});
    for (int i = 0; i < 180; ++i)
        phys.step(1.0f / 60.0f);
    const float moved = glm::length(phys.pose(handles[1]).position - before);
    check(moved > 0.05f && moved < 1.5f, "a flicked coin goes a little way (m)", moved);
    check(phys.bodyCount() > 20, "the chain is a string of links", phys.bodyCount());
}

void haulChecks(Catalogue& c)
{
    std::printf("The haul\n");
    LootSystem loot(c);
    long long cash = 0;
    loot.onCash = [&](int d) { cash += d; };
    check(loot.take(c.find("ruby"), "Wexler & Daughters"), "a ruby goes in a pocket", 1);
    check(loot.take(c.find("gold_kilobar"), {}), "so does a kilobar", 1);
    std::string why;
    const bool tooBig = !loot.take(c.find("gold_400oz"), {}, &why);
    check(tooBig, "a 12 kg bar won't: " + why, 0);
    check(loot.take(c.find("strap_100"), {}) && cash == 10000, "a strap of hundreds is $10,000 in your money", double(cash));
    check(loot.take(c.find("duffel_bag"), {}) && loot.hasBag(), "pick up a duffel bag", 1);
    check(loot.take(c.find("gold_400oz"), {}), "now the 400 oz bar fits", 1);
    check(loot.take(c.find("gold_400oz"), {}), "and a second", 1);
    const bool third = !loot.take(c.find("gold_400oz"), {}, &why);
    check(third, "but not a third (30 kg strap): " + why, 0);
    const long long street = loot.haulValue(), fence = loot.fenceValue();
    check(fence > street / 3 && fence < street, "a fence pays a share of the street value", double(fence) / double(street));
    std::ostringstream save;
    loot.save(save);
    LootSystem again(c);
    std::istringstream in(save.str());
    std::string line;
    while (std::getline(in, line))
        again.loadLine(line);
    check(again.haul().size() == loot.haul().size() && again.hasBag() && again.haulValue() == street, "the save brings the haul back",
          double(again.haul().size()));
    const long long paid = again.sellToFence();
    check(paid == fence && again.haul().empty(), "selling it all empties the haul", double(paid));
}

void layOutChecks(Catalogue& c)
{
    std::printf("A display spread\n");
    LootSystem loot(c);
    loot.physics().addFloor({0.0f, -0.05f, 0.0f}, {4.0f, 0.05f, 4.0f});
    std::vector<std::vector<int>> rows;
    for (Family f : {Family::Gem, Family::Coin, Family::Jewelry, Family::Metal, Family::Cash, Family::Paper, Family::Gadget, Family::Bag}) {
        const std::vector<int> kinds = c.ofFamily(f);
        const int n = std::min<int>(int(kinds.size()), 12);
        std::vector<int> row;
        for (int i = 0; i < n; ++i)
            row.push_back(kinds[(size_t(i) * kinds.size()) / size_t(n)]);
        rows.push_back(row);
    }
    const std::vector<uint32_t> ids = loot.layOut(rows, {0.0f, 0.0f, -0.5f}, {0.0f, 0.0f, -1.0f});
    std::vector<glm::vec3> at;
    for (uint32_t id : ids)
        at.push_back(loot.item(id)->pose.position);
    LootInput in;
    in.feet = {0.0f, 0.0f, 0.0f};
    for (int i = 0; i < 60 * 8; ++i)
        loot.update(1.0f / 60.0f, in);
    float worst = 0.0f, lowest = 1.0f;
    std::string who;
    for (size_t i = 0; i < ids.size(); ++i) {
        const LootItem* it = loot.item(ids[i]);
        const glm::vec3 d = it->pose.position - at[i];
        const float slide = std::sqrt(d.x * d.x + d.z * d.z);
        if (slide > 0.04f)
            std::printf("    %s slid %.3f m\n", c.kind(it->kind).name.c_str(), slide);
        if (slide > worst) {
            worst = slide;
            who = c.kind(it->kind).name;
        }
        lowest = std::min(lowest, it->pose.position.y);
    }
    check(ids.size() > 40, "lays out every family in rows", double(ids.size()));
    check(worst < 0.12f, "nothing is knocked about as it settles (most slid, m): " + who, worst);
    check(lowest > -0.005f, "nothing sinks through the table (lowest centre, m)", lowest);
}

void worldChecks(Catalogue& c)
{
    std::printf("On the city's own ground\n");
    // The game's pavements are triangle meshes in the real physics world; loot copies
    // them into its own (scaled) world the moment something is put down.
    redline::physics::PhysicsWorld world;
    JPH::TriangleList tris;
    const float y = 0.21f;
    tris.push_back(JPH::Triangle(JPH::Float3(-20, y, -20), JPH::Float3(-20, y, 20), JPH::Float3(20, y, 20)));
    tris.push_back(JPH::Triangle(JPH::Float3(-20, y, -20), JPH::Float3(20, y, 20), JPH::Float3(20, y, -20)));
    JPH::MeshShapeSettings ms(tris);
    JPH::ShapeSettings::ShapeResult r = ms.Create();
    world.addStatic(r.Get(), glm::vec3(900.0f, 0.0f, -500.0f));
    world.system().OptimizeBroadPhase();
    LootSystem loot(c);
    loot.setWorld(&world);
    LootInput in;
    in.feet = {900.0f, y, -500.0f};
    // A frame or two of nothing first, as in the game.
    for (int i = 0; i < 30; ++i)
        loot.update(1.0f / 60.0f, in);
    std::vector<std::vector<int>> rows = {{c.find("gold_kilobar"), c.find("gold_coin"), c.find("ruby")},
                                          {c.find("note_100"), c.find("cuban_chain"), c.find("duffel_bag")}};
    const std::vector<uint32_t> ids = loot.layOut(rows, in.feet + glm::vec3(0.0f, 0.0f, -0.7f), {0.0f, 0.0f, -1.0f});
    // Long, slow frames (a hitch) must not let anything through.
    int clinks = 0, coinClinks = 0;
    for (int i = 0; i < 40; ++i) {
        loot.update(1.0f / 15.0f, in);
        for (const Clink& k : loot.takeClinks()) {
            ++clinks;
            coinClinks += k.family == Family::Coin;
        }
    }
    check(coinClinks > 0 && clinks < 40 * 48, "landing things report hits for their sounds (coin hits)", coinClinks);
    float lowest = 1.0f;
    for (uint32_t id : ids)
        lowest = std::min(lowest, loot.item(id)->pose.position.y - y);
    check(lowest > -0.002f, "dropped loot lands on the pavement mesh (lowest centre above it, m)", lowest);
    check(loot.physics().mirroredCount() >= 1, "the pavement was copied into the loot's world", loot.physics().mirroredCount());
}

// GemProject G2: the Lockjaw armored truck. Its pack loads, its rear doors fold clear of the
// body, and its hold is really hollow: cargo stowed on the floor and shelves rests there, in
// the loot physics copying the truck's own body, and stays when the doors swing open.
void stashChecks(Catalogue& c)
{
    std::printf("Stash bags\n");
    LootSystem loot(c);
    long long cash = 0;
    loot.onCash = [&](int d) { cash += d; };
    std::string why;
    const int duffel = c.find("duffel_bag");
    const bool noBag = !loot.take(c.find("atm_cassette"), "Lockjaw Armored truck 214", &why);
    check(noBag, "a cash cassette needs a bag: " + why, 0);
    check(loot.take(duffel, {}) && loot.take(duffel, {}), "two duffels: one on the back, one in hand", int(loot.bags().size()));
    const bool third = !loot.take(duffel, {}, &why);
    check(third, "but not a third: " + why, int(loot.bags().size()));
    check(loot.take(c.find("atm_cassette"), "Lockjaw Armored truck 214") && cash == 0,
          "a cassette rides in the bag as marked bills (not money yet)", double(cash));
    check(loot.take(c.find("note_20"), {}) && cash == 20, "a loose twenty is money at once", double(cash));
    const float before = loot.carrySpeed();
    for (int i = 0; i < 4; ++i)
        loot.take(c.find("gold_400oz"), "Chased Bank HQ vault");
    const bool fifth = !loot.take(c.find("gold_400oz"), {}, &why);
    check(fifth, "a fifth 400 oz bar won't go: " + why, 0);
    const float after = loot.carrySpeed();
    check(after < before && after > 0.55f, "bars in the bags slow him (speed, times normal)", after);
    check(!loot.carryCanSprint(), "and with 57 kg in two bags he can't run", loot.carriedKg());
    const auto& bags = loot.bags();
    check(bags[0].contents.size() == 3 && bags[1].contents.size() == 2, "the back bag fills first, then the one in hand",
          double(bags[0].contents.size() * 10 + bags[1].contents.size()));
    const std::vector<sandbox::valuables::BagLine> lines = loot.bagLines(bags[0]);
    check(!lines.empty() && lines.front().label == "GOLD & SILVER", "the card lists the bag by kind, biggest first: " +
          (lines.empty() ? std::string("none") : lines.front().label), double(lines.size()));
    check(loot.bagFill(bags[0]) > 0.9f, "two 12.4 kg bars and a cassette fill a 30 kg duffel", loot.bagFill(bags[0]));
    // Drop the bag in hand: it lies there full; pick it up and it's all still in it.
    loot.physics().addFloor({0.0f, -0.05f, 0.0f}, {4.0f, 0.05f, 4.0f});
    const long long inHand = loot.bagValue(bags[1]);
    check(loot.dropLast({0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}) && loot.bags().size() == 1, "G puts the hand bag down whole", 1);
    const sandbox::valuables::LootItem* lying = nullptr;
    for (const auto& it : loot.items())
        if (it.alive && it.kind == duffel)
            lying = &it;
    check(lying && lying->contents.size() == 2, "the dropped bag keeps what's in it", lying ? double(lying->contents.size()) : 0.0);
    for (int i = 0; i < 90; ++i)
        loot.update(1.0f / 60.0f, {});
    sandbox::valuables::LootInput in;
    in.onFoot = true;
    in.feet = {0.0f, 0.0f, -0.6f};
    in.viewPos = {0.0f, 1.0f, -0.6f};
    for (const auto& it : loot.items())
        if (it.alive && it.kind == duffel)
            in.viewDir = glm::normalize(it.pose.position - in.viewPos);
    in.take = true;
    loot.update(1.0f / 60.0f, in);
    check(loot.bags().size() == 2 && loot.bagValue(loot.bags()[1]) == inHand, "picked up again, it's the same bag", double(loot.bagValue(loot.bags()[1])));
    // The save keeps each bag and its contents.
    std::ostringstream save;
    loot.save(save);
    LootSystem again(c);
    std::istringstream sin(save.str());
    std::string line;
    while (std::getline(sin, line))
        again.loadLine(line);
    check(again.bags().size() == 2 && again.bags()[0].contents.size() == 3 && again.haulValue() == loot.haulValue(),
          "the save brings both bags back, full", double(again.bags().size()));
    const long long laundered = again.fenceValue();
    check(laundered < again.haulValue(), "marked bills and bullion pay a share, not face value", double(laundered) / double(again.haulValue()));

    // A car's trunk: stow both bags and a long gun, take them back.
    std::vector<sandbox::CarModelData> models(1);
    models[0].halfExtents = {0.9f, 0.7f, 2.3f};
    sandbox::Car car;
    car.id = 7;
    car.model = 0;
    car.current.position = {10.0f, 0.0f, 0.0f};
    sandbox::valuables::VehicleStash stash(loot, models);
    std::vector<int> guns = {6}; // the pump shotgun
    int stowedGun = -1;
    stash.ownedLongGuns = [&] { return guns; };
    stash.takeGun = [&](int w) { guns.clear(); stowedGun = w; return 38; };
    stash.giveGun = [&](int w, int) { guns.push_back(w); };
    std::vector<sandbox::Car*> cars = {&car};
    sandbox::valuables::StashInput si;
    si.onFoot = true;
    si.feet = stash.trunkPoint(car);
    si.facing = {0.0f, 0.0f, 1.0f};
    stash.update(0.016f, si, cars);
    check(stash.prompt().empty(), "a stranger's car: no trunk for you", 0);
    stash.noteDriven(car);
    stash.update(0.016f, si, cars);
    check(!stash.prompt().empty(), "a car you've driven: " + stash.prompt(), 1);
    si.use = true;
    stash.update(0.016f, si, cars);
    check(stash.open() && car.keep, "E opens it (and the car is kept from now on)", double(stash.rows().size()));
    si.use = false;
    auto pick = [&](sandbox::valuables::VehicleStash::Row::Kind k) {
        for (size_t i = 0; i < stash.rows().size(); ++i)
            if (stash.rows()[i].kind == k) {
                stash.choose(int(i));
                stash.update(0.016f, si, cars);
                return true;
            }
        return false;
    };
    using RK = sandbox::valuables::VehicleStash::Row::Kind;
    const long long carried = loot.haulValue();
    pick(RK::StowBag);
    pick(RK::StowBag);
    check(loot.bags().empty() && stash.trunk(7) && stash.trunk(7)->bags.size() == 2, "both bags go in the trunk", 2);
    check(!pick(RK::StowBag), "a coupe's trunk takes two", double(stash.bagSlots(7)));
    pick(RK::StowGun);
    check(stowedGun == 6 && stash.trunk(7)->guns.size() == 1 && stash.trunk(7)->guns[0].rounds == 38, "the shotgun goes in the rack, rounds and all",
          stowedGun);
    pick(RK::TakeGun);
    pick(RK::TakeBag);
    pick(RK::TakeBag);
    check(loot.bags().size() == 2 && loot.haulValue() == carried && guns.size() == 1, "and they all come back out", double(loot.haulValue()));
    si.feet += glm::vec3(0.0f, 0.0f, -3.0f);
    stash.update(0.016f, si, cars);
    check(!stash.open(), "walk off and the lid comes down", 0);
}

void armoredChecks(Catalogue& c)
{
    std::printf("The armored truck\n");
    using namespace sandbox::vehicles;
    using namespace sandbox::vehicles::armored;
    const int model = sandbox::carModelWithLivery(sandbox::Livery::Armored);
    check(model >= 0, "the catalogue has the armored truck", model);
    if (model < 0)
        return;
    const sandbox::CarModelData m = sandbox::buildCarModel(sandbox::carCatalogue()[size_t(model)]);
    check(m.body.indices.size() / 3 > 60000, "its Blender-built body loaded from the pack (triangles)", int(m.body.indices.size() / 3));
    check(!m.physics.bodyBoxes.empty() && m.physics.hullPoints.empty(), "its body is boxes (a hollow hold), no hull",
          int(m.physics.bodyBoxes.size()));
    check(armoredParts().loaded, "both rear doors loaded", armoredParts().loaded ? 1 : 0);
    // The doors: shut, the free edge meets the middle; folded open, the whole leaf is outside the
    // body's side (1.46 m) and behind the cab.
    for (int side = 0; side < 2; ++side) {
        const float sx = side == 0 ? 1.0f : -1.0f;
        const glm::vec3 edge = glm::vec3(armoredDoorFrame(side, 0.0f) * glm::vec4(-sx * kDoorWidth, 1.0f, 0.0f, 1.0f));
        check(std::abs(edge.x) < 0.02f && std::abs(edge.z - kHingeZ) < 0.02f, "a shut door's free edge meets the middle (m)", edge.x);
        float inner = 1e9f;
        for (float x : {0.0f, -sx * kDoorWidth})
            for (float z : {-0.06f, 0.04f}) {
                const glm::vec3 p = glm::vec3(armoredDoorFrame(side, kOpenAngle) * glm::vec4(x, 1.0f, z, 1.0f));
                inner = std::min(inner, sx * p.x);
            }
        check(inner > 1.47f, "a door folded open lies clear of the side (innermost x, m)", inner);
    }
    // The hold in the physics: the truck on the pavement, cargo laid in.
    redline::physics::PhysicsWorld world;
    JPH::TriangleList tris;
    tris.push_back(JPH::Triangle(JPH::Float3(-30, 0, -30), JPH::Float3(-30, 0, 30), JPH::Float3(30, 0, 30)));
    tris.push_back(JPH::Triangle(JPH::Float3(-30, 0, -30), JPH::Float3(30, 0, 30), JPH::Float3(30, 0, -30)));
    JPH::MeshShapeSettings ms(tris);
    world.addStatic(ms.Create().Get(), glm::vec3(0.0f));
    const glm::quat rot = glm::angleAxis(0.6f, glm::vec3(0, 1, 0));
    redline::physics::Vehicle truck(world, m.physics, glm::vec3(2.0f, 0.02f, 3.0f), rot);
    world.system().OptimizeBroadPhase();
    for (int i = 0; i < 120; ++i) { // settle on its springs
        truck.park();
        world.step(1.0f / 60.0f);
        truck.afterPhysics();
    }
    const glm::vec3 tp = truck.state().position;
    const glm::quat tr = truck.state().rotation;
    LootSystem loot(c);
    loot.setWorld(&world);
    LootInput in;
    in.feet = tp + tr * glm::vec3(0.0f, 0.0f, -6.0f);
    struct Stowed {
        uint32_t id;
        glm::vec3 local;
    };
    std::vector<Stowed> stowed;
    auto put = [&](const char* kind, glm::vec3 local) {
        const int k = c.find(kind);
        if (k < 0)
            return;
        local.y += c.kind(k).size.y * 0.5f + 0.003f;
        Pose p;
        p.position = tp + tr * local;
        p.rotation = tr * glm::angleAxis(1.5708f, glm::vec3(0, 1, 0));
        stowed.push_back({loot.spawn(k, p), local});
    };
    const float shelfX = (kShelfIn + kHoldHalfX) * 0.5f;
    put("atm_cassette", {shelfX, kShelfTops[0], -0.6f});
    put("atm_cassette", {shelfX, kShelfTops[1], -1.0f});
    put("currency_bag", {shelfX - 0.02f, kShelfTops[2], -0.8f});
    put("coin_bag", {-0.3f, kHoldFloor, -0.7f});
    put("coin_bag", {0.12f, kHoldFloor, -1.1f});
    check(stowed.size() == 5, "the cargo kinds are in the catalogue", int(stowed.size()));
    auto run = [&](int frames) {
        for (int i = 0; i < frames; ++i) {
            truck.park();
            world.step(1.0f / 60.0f);
            truck.afterPhysics();
            loot.update(1.0f / 60.0f, in);
        }
    };
    auto worst = [&]() {
        float w = 0.0f;
        for (const Stowed& s : stowed) {
            const glm::vec3 local = glm::inverse(tr) * (loot.item(s.id)->pose.position - tp);
            w = std::max(w, glm::length(local - s.local));
        }
        return w;
    };
    run(180);
    check(worst() < 0.05f, "stowed cargo rests on the hold's floor and shelves (most moved, m)", worst());
    truck.setBodyBoxes(armoredBodyBoxes(ArmoredDoors::Open));
    run(120);
    check(worst() < 0.05f, "and stays put when the doors fold open (most moved, m)", worst());
    int inside = 0;
    for (const Stowed& s : stowed)
        inside += insideArmoredHold(glm::inverse(tr) * (loot.item(s.id)->pose.position - tp));
    check(inside == int(stowed.size()), "everything is still inside the hold", inside);
}

} // namespace

int main()
{
    Catalogue c;
    if (!c.load()) {
        std::printf("no catalogue (assets/models/valuables)\n");
        return 1;
    }
    catalogueChecks(c);
    meshChecks(c);
    physicsChecks(c);
    haulChecks(c);
    layOutChecks(c);
    worldChecks(c);
    stashChecks(c);
    armoredChecks(c);
    std::printf("%s: %d failure(s)\n", g_failures ? "FAILED" : "PASSED", g_failures);
    return g_failures ? 1 : 0;
}
