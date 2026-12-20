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
#include "shops/MiniMart.h"
#include "shops/Till.h"

#include <cmath>
#include <cstdio>
#include <memory>
#include <random>
#include <string>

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

    std::printf("%s\n", g_failures ? "SOME CHECKS FAILED" : "All shop checks passed");
    return g_failures ? 1 : 0;
}
