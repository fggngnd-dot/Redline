// Headless shop checks (shops S2): the till's Chicago tax and pocket change,
// scratch-off odds, and the gas station mini-mart in the generated city:
// buying at the counter, prepaying a pump from it, settling a Gas & Go bill,
// and a gas can bought, carried and poured into a car that ran dry.
//
// Run RedlineShopChecks; non-zero exit if anything failed.

#include "Cars.h"
#include "CarModels.h"
#include "Player.h"
#include "Simulation.h"
#include "World.h"
#include "fuel/Forecourt.h"
#include "fuel/Refuel.h"
#include "places/PlaceSystem.h"
#include "destruction/GlassSystem.h"
#include "gear/GearProps.h"
#include "shops/Clerks.h"
#include "shops/Kiosk.h"
#include "Pedestrians.h"
#include "combat/Weapons.h"
#include "body/Body.h"
#include "shops/MiniMart.h"
#include "shops/Till.h"
#include "customs/Customs.h"
#include "customs/Garage.h"
#include "services/Services.h"

#include <algorithm>
#include <cmath>
#include <queue>
#include <redline/Textures.h>
#include <sstream>
#include <cstdio>
#include <memory>
#include <random>
#include <string>
#include <unordered_map>
#include <glm/gtc/quaternion.hpp>

using namespace sandbox;
using namespace sandbox::shops;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.3f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

struct Rig {
    Simulation& sim;
    PlaceSystem& places;
    fuel::Refuel& refuel;
    MiniMart& mart;
    void step(int n, fuel::RefuelInput in = {})
    {
        SimInput idle;
        for (int i = 0; i < n; ++i) {
            sim.update(idle, Simulation::kStep);
            refuel.update(sim, places, in, Simulation::kStep);
            mart.update(sim, places, refuel, {in.interact, in.browse, in.back}, Simulation::kStep);
            in.interact = in.back = false;
            in.browse = 0;
        }
    }
    void press()
    {
        fuel::RefuelInput in;
        in.interact = true;
        step(1, in);
        step(2);
    }
    // Moves the pick to the first row whose label has `text`.
    bool pick(const std::string& text)
    {
        for (int k = 0; k < 60; ++k) {
            const auto& rows = mart.rows();
            if (mart.selected() < int(rows.size()) && rows[size_t(mart.selected())].label.find(text) != std::string::npos)
                return true;
            fuel::RefuelInput in;
            in.browse = 1;
            step(1, in);
        }
        return false;
    }
};

} // namespace

int main()
{
    std::printf("The till:\n");
    {
        const Receipt r = Till::ring({{"Candy bar", 219, 1, TaxClass::General}});
        check(r.tax == 22 && r.total == 241, "$2.19 candy: 10.25% tax = 22c, $2.41", r.total);
        const Receipt g = Till::ring({{"Chips", 249, 1, TaxClass::Grocery}, {"Banana", 79, 1, TaxClass::Grocery}});
        check(g.tax == 3 && g.total == 331, "groceries: 1% city tax only", g.total);
        const Receipt l = Till::ring({{"Ticket", 500, 1, TaxClass::Lottery}, {"Gas", 786, 1, TaxClass::TaxIncluded}});
        check(l.tax == 0, "lottery and fuel: no sales tax at the till", l.tax);
        const Receipt h = Till::ring({{"Half cent", 200, 1, TaxClass::General}});
        check(h.tax == 21, "20.5c of tax rounds half up", h.tax);

        WorldSettings ws;
        auto world = std::make_shared<const World>(ws);
        PlaceSystem wallet(*world);
        wallet.spend(wallet.cash());
        wallet.addCash(5);
        Till till;
        Receipt a = Till::ring({{"Coffee", 229, 1, TaxClass::General}}); // $2.52
        check(till.pay(wallet, a) && wallet.cash() == 2 && till.coins() == 48, "pay $2.52 with $3: 48c change in the pocket",
              till.coins());
        Receipt b = Till::ring({{"Banana", 79, 1, TaxClass::Grocery}}); // 80c: the coins cover it
        check(till.pay(wallet, b) && wallet.cash() == 1 && till.coins() == 68, "an 80c banana: 48c in coins + a dollar, 68c back",
              till.coins());
        Receipt c = Till::ring({{"Smokes", 1475, 1, TaxClass::General}});
        check(!till.pay(wallet, c) && wallet.cash() == 1, "short: nothing taken", wallet.cash());
    }

    std::printf("Scratch-offs:\n");
    {
        std::mt19937 rng(7);
        std::uniform_real_distribution<float> roll(0.0f, 1.0f);
        for (int g = 0; g < kScratchGames; ++g) {
            const int n = 400000;
            long long won = 0;
            int wins = 0;
            for (int i = 0; i < n; ++i) {
                const int p = scratchPrize(g, roll(rng));
                won += p;
                wins += p > 0;
            }
            const double payback = double(won) / (double(n) * scratchGame(g).price);
            const double oneIn = double(n) / std::max(wins, 1);
            std::printf("    %s: 1 in %.2f wins, %.1f%% paid back\n", scratchGame(g).name, oneIn, payback * 100.0);
            check(oneIn > 3.5 && oneIn < 5.5, std::string(scratchGame(g).name) + ": real overall odds", oneIn);
            check(payback > 0.45 && payback < 0.65, std::string(scratchGame(g).name) + ": real payback", payback);
        }
    }

    WorldSettings settings;
    auto world = std::make_shared<const World>(settings);
    Simulation::deterministic = true;
    Simulation sim(world);
    PlaceSystem places(*world);
    fuel::Refuel refuel;
    MiniMart mart;
    Rig rig{sim, places, refuel, mart};
    int site = 0;
    for (size_t i = 0; i < world->fuelSites().size(); ++i)
        if (!fuel::brandInfo(world->fuelSites()[i].name).cashOnly) {
            site = int(i);
            break;
        }
    const FuelSite& fs = world->fuelSites()[size_t(site)];
    auto toCounter = [&] {
        const glm::vec3 c = fuel::Refuel::counterPoint(*world, fs);
        sim.dropPlayerAt(c.x, c.z, 0.0f, c.y + 2.0f);
        rig.step(30);
    };

    std::printf("The mini-mart at %s:\n", fs.name.c_str());
    {
        toCounter();
        check(mart.keysTaken() && !mart.open(), "at the counter: E to shop", 1);
        rig.press();
        check(mart.open() && !mart.rows().empty(), "the shelf list opened", double(mart.rows().size()));
        check(!mart.rows()[size_t(mart.selected())].header, "the pick starts on something for sale", mart.selected());
        const int cash0 = places.cash();
        const int coins0 = mart.till().coins();
        check(rig.pick("Coffee"), "found the coffee", mart.selected());
        rig.press();
        const int paid = (cash0 * 100 + coins0) - (places.cash() * 100 + mart.till().coins());
        check(paid == 252, "coffee: $2.29 + tax = $2.52 out of pocket", paid);
        check(mart.lastReceipt().total == 252 && mart.receiptAge() < 1.0f, "a receipt printed", mart.lastReceipt().total);
        check(rig.pick("scratch-off"), "found the scratch-offs", mart.selected());
        rig.press();
        check(mart.ticketsBought == 1, "bought a ticket", mart.ticketsBought);
        fuel::RefuelInput back;
        back.back = true;
        rig.step(1, back);
        check(!mart.open(), "Backspace: walked away from the counter", 1);
    }

    std::printf("Prepay a pump from the counter:\n");
    {
        Car* car = fuel::Refuel::parkAtPump(sim, site, 0, 1, 0);
        rig.step(30);
        refuel.setLastCarFuel(sim, 0.2f);
        rig.press(); // the pump's screen wakes
        fuel::RefuelInput down;
        down.browse = 1;
        rig.step(1, down); // "See cashier"
        rig.press();
        check(refuel.session().stage == fuel::PumpStage::SeeCashier, "the pump says see the cashier", int(refuel.session().stage));
        toCounter();
        rig.press();
        check(mart.open() && mart.rows().size() > 2 && mart.rows()[1].kind == RowKind::Prepay, "the counter offers the prepay first",
              mart.open());
        const int cash0 = places.cash();
        check(rig.pick("$20 prepay"), "picked $20", mart.selected());
        rig.press();
        std::printf("    toast: %s / %s, stage %d\n", mart.toast().c_str(), refuel.toast().c_str(), int(refuel.session().stage));
        check(places.cash() == cash0 - 20, "$20 held", cash0 - places.cash());
        check(refuel.session().stage == fuel::PumpStage::Grade && refuel.session().limit == 20.0f, "the pump is ready to pick a grade",
              refuel.session().limit);
        (void)car;
    }

    std::printf("A gas can for a car that ran dry:\n");
    {
        // Out of the forecourt's way: a fresh car on the street, bone dry.
        rig.step(10);
        fuel::RefuelInput back;
        back.back = true;
        rig.step(1, back);
        Car* car = fuel::Refuel::parkAtPump(sim, site, 1, -1, 0);
        rig.step(20);
        refuel.setLastCarFuel(sim, 0.0f);
        check(refuel.tanks.throttleFactor(car->id, sim.time()) == 0.0f, "dry: the engine won't run", 0);
        toCounter();
        rig.press();
        check(rig.pick("gas can"), "found the gas can", mart.selected());
        const int cash0 = places.cash();
        rig.press();
        check(refuel.cans().size() == 1 && places.cash() < cash0 - 20, "bought a filled can", double(cash0 - places.cash()));
        const fuel::TankSpec spec = fuel::tankSpecFor(carCatalogue()[size_t(car->model)]);
        const glm::vec3 f = fuel::Refuel::fillerOf(*car, spec);
        const glm::vec3 out = car->current.rotation * glm::vec3(float(spec.fillerSide), 0.0f, 0.0f);
        sim.dropPlayerAt(f.x + out.x * 0.6f, f.z + out.z * 0.6f, 0.0f, f.y + 2.0f);
        rig.step(30);
        check(refuel.keysTaken() && refuel.prompt().find("gas can") != std::string::npos, "at the filler: pour the can", 1);
        rig.press();
        check(refuel.pouring(), "pouring", 1);
        rig.step(60 * 40);
        const fuel::Tank* t = refuel.tanks.find(car->id);
        std::printf("    %.2f gal in the tank, %zu cans left\n", t ? double(t->gallons) : -1.0, refuel.cans().size());
        check(t && t->gallons > 1.9f && refuel.cans().empty(), "two gallons went in, the can's empty", t ? t->gallons : -1);
        check(refuel.tanks.throttleFactor(car->id, sim.time()) > 0.5f, "the engine runs again", refuel.tanks.throttleFactor(car->id, sim.time()));
    }

    std::printf("The walk-in kiosks:\n");
    {
        std::unordered_map<std::string, redline::MeshData> kit;
        std::string error;
        const bool loaded = gear::GearProps::loadKit(redline::assetPath("models/kiosk/kiosk_kit.gltf"), kit, &error);
        check(loaded && kit.size() >= 11, "the Blender kit loads: " + (loaded ? std::to_string(kit.size()) + " pieces" : error), double(kit.size()));

        int bad = 0, unreachable = 0, items = 0, panes = 0;
        for (size_t si = 0; si < world->fuelSites().size(); ++si) {
            const KioskLayout k = kioskLayout(world->fuelSites()[si]);
            items += int(k.items.size());
            panes += int(k.panes.size());
            std::vector<redline::Bounds> solid;
            for (const KioskItem& it : k.items) {
                if (it.outside)
                    continue;
                const redline::Bounds& b = it.box;
                if (b.min.x < k.inMin.x - 0.02f || b.max.x > k.inMax.x + 0.02f || b.min.z < k.inMin.z - 0.02f || b.max.z > k.inMax.z + 0.02f) {
                    std::printf("    %s: %s sticks through the wall\n", world->fuelSites()[si].name.c_str(), it.node.c_str());
                    ++bad;
                }
                for (const redline::Bounds& o : solid)
                    if (b.min.x < o.max.x - 0.03f && b.max.x > o.min.x + 0.03f && b.min.z < o.max.z - 0.03f && b.max.z > o.min.z + 0.03f) {
                        std::printf("    %s: %s overlaps another piece\n", world->fuelSites()[si].name.c_str(), it.node.c_str());
                        ++bad;
                    }
                solid.push_back(b);
            }
            // Walk it on a 10 cm grid with a 0.25 m body: in through the doors, to the counter,
            // round behind it to the clerk's spot, and up to every cooler door.
            const float cell = 0.1f, body = 0.25f;
            const int nx = int((k.inMax.x - k.inMin.x) / cell), nz = int((k.inMax.z - k.inMin.z) / cell);
            auto free = [&](int i, int j) {
                const float x = k.inMin.x + (float(i) + 0.5f) * cell, z = k.inMin.z + (float(j) + 0.5f) * cell;
                if (x < k.inMin.x + body || x > k.inMax.x - body || z < k.inMin.z + body || z > k.inMax.z - body)
                    return false;
                for (const redline::Bounds& b : solid)
                    if (x > b.min.x - body && x < b.max.x + body && z > b.min.z - body && z < b.max.z + body)
                        return false;
                return true;
            };
            std::vector<uint8_t> seen(size_t(nx * nz), 0);
            std::queue<std::pair<int, int>> open;
            const int di = int((k.doorX - k.inMin.x) / cell), dj = nz - 4;
            if (di >= 0 && di < nx && free(di, dj)) {
                open.push({di, dj});
                seen[size_t(dj * nx + di)] = 1;
            }
            while (!open.empty()) {
                const auto [i, j] = open.front();
                open.pop();
                const int d[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                for (const auto& v : d) {
                    const int a = i + v[0], b = j + v[1];
                    if (a < 0 || b < 0 || a >= nx || b >= nz || seen[size_t(b * nx + a)] || !free(a, b))
                        continue;
                    seen[size_t(b * nx + a)] = 1;
                    open.push({a, b});
                }
            }
            auto reach = [&](const glm::vec3& p, float slack) {
                for (int j = 0; j < nz; ++j)
                    for (int i = 0; i < nx; ++i)
                        if (seen[size_t(j * nx + i)] &&
                            glm::length(glm::vec2(k.inMin.x + (float(i) + 0.5f) * cell - p.x, k.inMin.z + (float(j) + 0.5f) * cell - p.z)) < slack)
                            return true;
                return false;
            };
            std::vector<std::pair<std::string, glm::vec3>> goals = {{"the counter", k.customer}, {"the clerk's spot", k.clerk}};
            for (const KioskItem& it : k.items)
                if (it.node == "cooler" || it.node == "coffee" || it.node == "atm")
                    goals.push_back({it.node, it.local + glm::mat3_cast(glm::angleAxis(it.yaw, glm::vec3(0, 1, 0))) * glm::vec3(0.0f, 0.0f, 0.9f)});
            for (const auto& [what, p] : goals)
                if (!reach(p, 0.35f)) {
                    std::printf("    %s: can't walk to %s\n", world->fuelSites()[si].name.c_str(), what.c_str());
                    ++unreachable;
                }
        }
        std::printf("    %zu kiosks, %d pieces of furniture, %d storefront panes\n", world->fuelSites().size(), items, panes);
        check(bad == 0, "every piece inside the walls, none on top of another", bad);
        check(unreachable == 0, "in through the doors to the counter, behind it, to every cooler, the coffee and the ATM", unreachable);

        // The storefront glass.
        Kiosks kiosks(*world);
        std::vector<destruction::GlassBreak> breaks;
        const WindowPane p0 = kiosks.pane(0, 0);
        const glm::vec3 mid = (p0.corner[0] + p0.corner[2]) * 0.5f;
        const int hit = kiosks.strike(mid, 0.04f, mid + p0.normal * 10.0f, breaks);
        check(hit == 1 && kiosks.glass(0).panes[0] == PaneState::Broken && breaks.size() == 1, "a round through one pane breaks that pane", hit);
        const FuelSite& s1 = world->fuelSites()[1 % world->fuelSites().size()];
        const KioskLayout& k1 = kiosks.layout(1 % kiosks.size());
        const glm::vec3 bomb = fuel::forecourtToWorld(*world, s1, {k1.doorX, 1.0f, k1.shellMax.z + 8.0f});
        breaks.clear();
        kiosks.blast(bomb, 5.0f, 200.0f, breaks); // a car bomb's worth, 8 m off the doors
        int gone = 0;
        for (PaneState st : kiosks.glass(1 % kiosks.size()).panes)
            gone += st == PaneState::Broken;
        check(gone == int(k1.panes.size()), "5 kg of TNT 8 m out takes the whole storefront", gone);
        breaks.clear();
        Kiosks quiet(*world);
        quiet.blast(bomb + fuel::forecourtRotation(s1) * glm::vec3(0.0f, 0.0f, 400.0f), 5.0f, 1000.0f, breaks);
        check(quiet.brokenPanes() == 0, "the same 400 m off: nothing", quiet.brokenPanes());
        std::ostringstream saved;
        kiosks.save(saved);
        Kiosks again(*world);
        std::istringstream lines(saved.str());
        for (std::string line; std::getline(lines, line);)
            again.loadLine(line);
        check(again.brokenPanes() == kiosks.brokenPanes() && again.brokenPanes() > 0, "broken panes saved and loaded", again.brokenPanes());
        const glm::vec3 far = bomb + glm::vec3(5000.0f, 0.0f, 0.0f);
        for (int i = 0; i < 200; ++i)
            kiosks.step(1.0f, sim.fuel(), far, breaks);
        check(kiosks.glass(1 % kiosks.size()).panes[0] == PaneState::Boarded, "plywood over the holes after a few minutes out of sight", 0);
        for (int i = 0; i < 1100; ++i)
            kiosks.step(1.0f, sim.fuel(), far, breaks);
        check(kiosks.brokenPanes() == 0, "new glass in after twenty minutes", kiosks.brokenPanes());
    }

    std::printf("The clerk, a hold-up and the time-delay safe:\n");
    {
        Kiosks kiosks(*world);
        KioskClerks clerks(*world);
        mart.clerks = &clerks;
        const KioskLayout& k = kiosks.layout(size_t(site));
        // One step of everything with the camera at `cam` looking along `dir` (aiming if `aim`).
        auto tick = [&](int n, bool aim, glm::vec3 cam, glm::vec3 dir, bool press, bool held) {
            for (int i = 0; i < n; ++i) {
                SimInput in;
                in.combat.aim = aim;
                in.combat.cameraPos = cam;
                in.combat.cameraDir = dir;
                sim.update(in, Simulation::kStep);
                refuel.update(sim, places, {}, Simulation::kStep);
                mart.update(sim, places, refuel, {}, Simulation::kStep);
                clerks.update(sim, places, kiosks, {cam, dir, press && i == 0, held}, Simulation::kStep);
            }
        };
        toCounter();
        const glm::vec3 none(0.0f, 0.0f, 1.0f);
        tick(30, false, sim.player().focus(), none, false, false);
        const ClerkState& cs = clerks.state(size_t(site));
        const Pedestrian* clerk = cs.here ? sim.pedestrians().find(cs.staffId) : nullptr;
        check(clerk != nullptr, "a clerk at the till", cs.staffId);
        check(clerks.serving(sim, site), "serving", 1);
        if (clerk) {
            const glm::vec3 post = fuel::forecourtToWorld(*world, fs, k.clerk);
            check(glm::length(glm::vec2(clerk->position.x - post.x, clerk->position.z - post.z)) < 0.6f, "standing behind the counter",
                  glm::length(glm::vec2(clerk->position.x - post.x, clerk->position.z - post.z)));
            SimInput draw;
            draw.combat.select = int(combat::WeaponId::Pistol);
            sim.update(draw, Simulation::kStep);
            tick(60, false, sim.player().focus(), none, false, false);
            const int cash0 = places.cash();
            auto aimDir = [&] {
                const glm::vec3 cam = sim.player().focus() + glm::vec3(0.0f, 0.1f, 0.0f);
                return std::make_pair(cam, glm::normalize(clerk->position + glm::vec3(0.0f, 1.3f, 0.0f) - cam));
            };
            auto [cam, dir] = aimDir();
            tick(30, true, cam, dir, false, false);
            check(cs.stage != HoldUpStage::None && clerk->state == Pedestrian::State::HandsUp, "a gun on the clerk: hands up", int(cs.stage));
            check(!clerks.serving(sim, site), "no sales during a hold-up", 0);
            tick(60 * 8, true, cam, dir, false, false);
            check(cs.stage == HoldUpStage::Cash && cs.till >= 50 && cs.till <= 200, "the drawer's cash on the counter: $" + std::to_string(cs.till), cs.till);
            const int till = cs.till;
            tick(60 * 2, true, cam, dir, false, true);
            check(places.cash() == cash0 + till && cs.stage == HoldUpStage::Safe, "held E: the drawer's cash taken", places.cash() - cash0);
            tick(5, true, cam, dir, true, false);
            const int safe = cs.safe;
            tick(int(60 * (KioskClerks::kSafeDelay - 2.0f)), true, cam, dir, false, false);
            check(cs.stage == HoldUpStage::Safe, "the time-delay lock still running near the end", int(cs.stage));
            tick(60 * 4, true, cam, dir, false, false);
            check(cs.stage == HoldUpStage::SafeOpen, "two minutes: the safe opens", int(cs.stage));
            tick(60 * 3, true, cam, dir, false, true);
            check(places.cash() == cash0 + till + safe && cs.stage == HoldUpStage::Over,
                  "the safe's cash taken: $" + std::to_string(safe) + " ($" + std::to_string(till + safe) + " in all)", places.cash() - cash0);
            check(cs.incident != 0, "an incident on the police's books", cs.incident);
            tick(60, false, sim.player().focus(), none, false, false);
            check(!clerks.serving(sim, site) && mart.prompt().find("Closed") != std::string::npos, "closed while the police take statements", 0);
        }
    }

    std::printf("Shoplifting:\n");
    {
        Kiosks kiosks(*world);
        KioskClerks clerks(*world);
        int other = (site + 1) % int(world->fuelSites().size());
        const FuelSite& os = world->fuelSites()[size_t(other)];
        const KioskLayout& k = kiosks.layout(size_t(other));
        // The cooler furthest from the clerk's eye (behind them, along the back wall), and the gondola end in full view.
        const KioskItem* cooler = nullptr;
        for (const KioskItem& it : k.items)
            if (it.node == "cooler" && (!cooler || it.local.x > cooler->local.x))
                cooler = &it;
        auto lift = [&](const KioskItem& it, float out) {
            const glm::vec3 front = fuel::forecourtToWorld(*world, os, it.local + glm::mat3_cast(glm::angleAxis(it.yaw, glm::vec3(0, 1, 0))) *
                                                                                    glm::vec3(0.0f, 0.0f, out));
            sim.dropPlayerAt(front.x, front.z, 0.0f, front.y + 1.5f);
            for (int i = 0; i < 40; ++i) {
                SimInput idle;
                sim.update(idle, Simulation::kStep);
                clerks.update(sim, places, kiosks, {sim.player().focus(), glm::vec3(0, 0, 1), false, false}, Simulation::kStep);
            }
            const std::string prompt = clerks.prompt();
            SimInput idle;
            sim.update(idle, Simulation::kStep);
            clerks.update(sim, places, kiosks, {sim.player().focus(), glm::vec3(0, 0, 1), true, false}, Simulation::kStep);
            return prompt;
        };
        int before = 0;
        for (body::ItemId id : {body::ItemId::Beer, body::ItemId::EnergyDrink})
            before += sim.body().pocketCount(id);
        const std::string p = cooler ? lift(*cooler, 0.95f) : std::string();
        int after = 0;
        for (body::ItemId id : {body::ItemId::Beer, body::ItemId::EnergyDrink})
            after += sim.body().pocketCount(id);
        std::printf("    at the cooler: \"%s\" -> %s\n", p.c_str(), clerks.toast().c_str());
        check(p.find("Pocket") != std::string::npos && after == before + 1 && clerks.lifted == 1, "a drink from the cooler into the pocket", after - before);
        // Right in front of the counter: seen (85 %), so try a few times, waiting out the shelves' cooldown.
        const KioskItem* end = nullptr;
        for (const KioskItem& it : k.items)
            if (it.node == "gondola_end" && std::abs(it.yaw) < 0.1f && (!end || it.local.x > end->local.x))
                end = &it;
        for (int t = 0; t < 4 && end && clerks.caught == 0; ++t) {
            for (int i = 0; i < 60 * 21; ++i)
                clerks.update(sim, places, kiosks, {sim.player().focus(), glm::vec3(0, 0, 1), false, false}, Simulation::kStep);
            lift(*end, 0.8f);
        }
        std::printf("    %d lifted, %d seen\n", clerks.lifted, clerks.caught);
        check(!sim.pedestriansEnabled || clerks.caught >= 1, "in full view of the clerk: they call it in", clerks.caught);
    }

    std::printf("Redline Customs:\n");
    {
        using namespace sandbox::customs;
        const auto& shops = world->modShops();
        check(shops.size() >= 2, "Redline Customs garages on the map", double(shops.size()));
        int badBays = 0, blocked = 0;
        for (const ModShopSite& m : shops) {
            const GarageLayout g = garageLayout(m);
            std::printf("    %s at (%.0f, %.0f), plot %.0f x %.0f m, %zu bays\n", m.name.c_str(), double(m.centre.x), double(m.centre.y),
                        double(m.half.x * 2.0f), double(m.half.y * 2.0f), g.bays.size());
            badBays += g.bays.size() < 2 || g.bays.size() > 3 ? 1 : 0;
            for (const GarageBay& b : g.bays)
                badBays += b.x1 - b.x0 < 5.2f || b.car.z < g.shellMin.z + 3.0f || b.car.z > g.shellMax.z - 3.0f ? 1 : 0;
            // The way in: a car's width (2.1 m) from the apron to the lift, door height, clear of every collider.
            std::vector<redline::Bounds> parts;
            garageColliders(m, parts);
            for (const GarageBay& b : g.bays) {
                const redline::Bounds lane{{b.doorX - 1.05f, 0.1f, b.car.z - 2.4f}, {b.doorX + 1.05f, 1.9f, b.apron.z}};
                for (const redline::Bounds& c : parts) {
                    const bool overlap = c.min.x < lane.max.x && c.max.x > lane.min.x && c.min.y < lane.max.y && c.max.y > lane.min.y &&
                                         c.min.z < lane.max.z && c.max.z > lane.min.z;
                    blocked += overlap ? 1 : 0;
                }
            }
            for (const FuelSite& f : world->fuelSites())
                badBays += glm::length(f.centre - m.centre) < 40.0f ? 1 : 0;
        }
        check(badBays == 0, "2-3 real-size bays each, lifts inside, not on top of a gas station", badBays);
        check(blocked == 0, "every bay: a clear lane from the apron through the door to the lift", blocked);

        RedlineCustoms shop(*world);
        Till& till = mart.till();
        places.addCash(40000);
        const ModShopSite& m = shops[0];
        const GarageLayout g = garageLayout(m);
        const GarageBay& bay = g.bays[0];
        auto stepC = [&](int n, CustomsInput in = {}) {
            for (int i = 0; i < n; ++i) {
                SimInput idle;
                sim.update(idle, Simulation::kStep);
                shop.update(sim, places, till, in, Simulation::kStep);
                in = {};
            }
        };
        auto untilStage = [&](CustomsStage s, float seconds) {
            for (int i = 0; i < int(seconds * 60.0f) && shop.stage() != s; ++i)
                stepC(1);
            return shop.stage() == s;
        };
        const glm::vec3 apron = garageToWorld(*world, m, bay.apron + glm::vec3(0.0f, 0.9f, 0.0f));
        sim.spawnPlayerInCar(0, apron, m.yaw + 3.14159265f);
        stepC(90);
        check(shop.prompt().find("Redline Customs") != std::string::npos, "stopped at a bay door: E for Redline Customs", 1);
        stepC(1, {true, 0, false});
        check(shop.stage() == CustomsStage::DoorUp && shop.keysTaken(), "E: the door rolls up", int(shop.stage()));
        const bool menu = untilStage(CustomsStage::Menu, 20.0f);
        const Car* car = sim.playerCar();
        const glm::vec3 inBay = garageToWorld(*world, m, bay.car);
        const float off = car ? glm::length(glm::vec2(car->current.position.x - inBay.x, car->current.position.z - inBay.z)) : 99.0f;
        check(menu && off < 0.5f && shop.bayState(0, 0).door == 0.0f, "rolled onto the lift, the door down behind it, the menu up", off);
        if (car)
            std::printf("    as it came in: damage %.3f, %zu dents, engine %.2f, \"%s\"\n", double(car->damage), car->dents.size(),
                        double(car->vehicle->enginePower()), shop.rows().empty() ? "" : shop.rows()[0].price.c_str());
        check(shop.rows().size() == 3 && !shop.rows()[0].enabled, "a car with nothing wrong: nothing to fix", double(shop.rows().size()));

        // Wreck it: dents, crumple, a flat, a tired engine.
        Car* wreck = const_cast<Car*>(car);
        wreck->damage = 0.45f;
        for (int k = 0; k < 14; ++k)
            wreck->dents.push_back({glm::vec3(0.0f, 0.6f, float(k) * 0.3f - 2.0f), glm::vec3(1.0f, 0.0f, 0.0f), 0.08f, 0.35f});
        wreck->vehicle->setEnginePower(0.55f);
        wreck->vehicle->setTyreCondition(1, redline::physics::TyreCondition::Flat);
        stepC(2);
        int parts = 0, labour = 0;
        repairQuote(*wreck, parts, labour);
        const Receipt quote = Till::ring({{"Parts", parts, 1, TaxClass::General}, {"Labour", labour, 1, TaxClass::TaxIncluded}});
        std::printf("    the quote: parts %s, labour %s, %s with tax\n", cents(parts).c_str(), cents(labour).c_str(), cents(quote.total).c_str());
        check(quote.total > 300000 && quote.total < 1500000 && shop.rows()[0].enabled, "a banged-up sedan: a few thousand dollars", quote.total / 100.0);
        const int cash0 = places.cash() * 100 + till.coins();
        stepC(1, {true, 0, false});
        check(shop.stage() == CustomsStage::Working, "E on Repair: paid, onto the lift", int(shop.stage()));
        float topLift = 0.0f;
        for (int i = 0; i < 60 * 20 && shop.stage() == CustomsStage::Working; ++i) {
            stepC(1);
            topLift = std::max(topLift, shop.bayState(0, 0).lift);
        }
        const Car* fixed = sim.playerCar();
        const int spent = cash0 - (places.cash() * 100 + till.coins());
        check(topLift > 0.99f && shop.stage() == CustomsStage::Menu, "the lift went all the way up and back down", topLift);
        check(fixed && fixed->damage == 0.0f && fixed->dents.empty() && !fixed->vehicle->flat(1) && fixed->vehicle->enginePower() > 0.99f &&
                  !fixed->crash,
              "good as new: no dents, no crumple, the tyre up, full power", fixed ? fixed->damage : -1.0f);
        check(spent == quote.total && shop.repairs() == 1, "paid exactly the quote", spent / 100.0);

        // Respray: browse the chart (shown on the car), back out (the old colour back), then buy one.
        const glm::vec3 own = fixed->paint.linear;
        stepC(1, {false, 1, false});
        stepC(1, {true, 0, false});
        check(shop.title() == "RESPRAY" && shop.rows().size() == paintChart().size(), "the colour chart", double(shop.rows().size()));
        stepC(1, {false, 1, false});
        stepC(1, {false, 1, false});
        const glm::vec3 shown = sim.playerCar()->paint.linear;
        const glm::vec3 want = glm::pow(paintChart()[2].srgb, glm::vec3(2.2f));
        check(glm::length(shown - want) < 1e-4f, "browsing paints the car as you go", glm::length(shown - want));
        stepC(1, {false, 0, true});
        check(glm::length(sim.playerCar()->paint.linear - own) < 1e-4f && shop.title() == "REDLINE CUSTOMS", "Backspace: its own colour back", 1);
        stepC(1, {true, 0, false}); // (the pick is on Respray)
        for (int k = 0; k < 9; ++k)
            stepC(1, {false, 1, false});
        const PaintChip& chip = paintChart()[9];
        const int cash1 = places.cash() * 100 + till.coins();
        stepC(1, {true, 0, false});
        untilStage(CustomsStage::Menu, 20.0f);
        const int paid = cash1 - (places.cash() * 100 + till.coins());
        check(shop.resprays() == 1 && sim.playerCar()->paint.metallic == chip.metallic &&
                  glm::length(sim.playerCar()->paint.linear - glm::pow(chip.srgb, glm::vec3(2.2f))) < 1e-4f,
              std::string("resprayed ") + chip.name, shop.resprays());
        check(paid == Till::ring({{"x", chip.cents, 1, TaxClass::General}}).total, "paid the chart price plus tax", paid / 100.0);

        // Leave: door up, rolled back out onto the apron.
        stepC(1, {false, 1, false});
        stepC(1, {false, 1, false});
        stepC(1, {true, 0, false});
        const bool out = untilStage(CustomsStage::None, 20.0f);
        const glm::vec3 l = worldToGarage(*world, m, sim.playerCar()->current.position);
        check(out && l.z > g.shellMax.z + 2.0f && !shop.keysTaken(), "Leave: rolled back out onto the apron, the keys back", l.z);
        stepC(60 * 6);
        check(shop.bayState(0, 0).door == 0.0f && shop.bayState(0, 0).car == 0, "the door comes down behind it", shop.bayState(0, 0).door);
        // It still drives: hold the brake (it backs up) for two seconds.
        {
            const glm::vec3 p0 = sim.playerCar()->current.position;
            for (int i = 0; i < 120; ++i) {
                SimInput drive;
                drive.drive.brake = 1.0f;
                sim.update(drive, Simulation::kStep);
                shop.update(sim, places, till, {}, Simulation::kStep);
            }
            const float moved = glm::length(sim.playerCar()->current.position - p0);
            check(moved > 1.0f, "the mended car drives (backs off the apron)", moved);
        }

        // Wanted: they won't open up.
        {
            const glm::vec3 a = garageToWorld(*world, m, g.bays[1].apron + glm::vec3(0.0f, 0.9f, 0.0f));
            sim.spawnPlayerInCar(0, a, m.yaw + 3.14159265f);
            stepC(90);
            sim.services().crime(2, a, float(sim.time()), SuspectDescription{}, true);
            stepC(1, {true, 0, false});
            std::printf("    wanted (%d stars): \"%s\"\n", sim.services().wanted().stars(), shop.toast().c_str());
            check(sim.services().wanted().stars() == 0 || (shop.stage() == CustomsStage::None && shop.toast().find("police") != std::string::npos),
                  "with the police after you: the door stays shut", int(shop.stage()));
        }
    }

    std::printf("%s\n", g_failures ? "SOME CHECKS FAILED" : "All shop checks passed");
    return g_failures ? 1 : 0;
}
