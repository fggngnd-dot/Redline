// Headless checks for the property empire (game/src/empire, plan E1):
//
//   * the map's places become a property list: homes, garages, fronts,
//     clubs, rackets, with prices and takings in the plan's ranges, dearer in
//     Gold Shore than in the Stockyards, each with a spot on the pavement;
//   * nothing is for sale until its building has an interior (vvslov 12-19);
//   * clean money buys property, cash on hand doesn't (over $10,000);
//   * deposits over $10,000 a day file a report, days just under it look
//     like structuring, and enough of both brings an audit;
//   * every game day fills the safes (dirty for rackets), takes property tax,
//     charges garage rent, and fronts wash dirty money at their fee, capped;
//   * selling brings the price less 8%; saving and loading keep it all;
//   * the Zellout and Chased phone apps browse, buy and deposit.
//
// Run RedlineEmpireChecks; it prints what happened and returns non-zero if any check failed.

#include "World.h"
#include "empire/Empire.h"
#include "empire/Holdings.h"
#include "empire/Properties.h"
#include "phone/Phone.h"

#include <cmath>
#include <cstdio>
#include <map>
#include <sstream>
#include <string>

using namespace sandbox;
using namespace sandbox::empire;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value = 0.0)
{
    std::printf("  [%s] %s (%.2f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

// A wallet like the places system's.
struct TestWallet {
    long long cash = 0;
    Wallet wallet()
    {
        return {[this] { return cash; },
                [this](long long d) {
                    if (d > cash)
                        return false;
                    cash -= d;
                    return true;
                },
                [this](long long d) { cash += d; }};
    }
};

int firstOf(const Properties& props, Kind k)
{
    for (const Property& p : props.all())
        if (p.kind == k && p.price > 0)
            return p.id;
    return -1;
}

} // namespace

int main()
{
    WorldSettings settings;
    const World world(settings);

    std::printf("Properties\n");
    Properties props(world);
    check(props.all().size() >= 150, "the map's places give a long property list", double(props.all().size()));
    check(props.count(Class::Home) >= 60, "homes", props.count(Class::Home));
    check(props.count(Class::Garage) >= 20, "garages", props.count(Class::Garage));
    check(props.count(Class::Front) >= 50, "fronts (bars, diners, car washes...)", props.count(Class::Front));
    check(props.count(Class::Club) >= 1, "nightclubs", props.count(Class::Club));
    check(props.count(Class::Racket) >= 10, "rackets (chop shops, tow yards, pawn)", props.count(Class::Racket));
    check(props.find("Club Velvet") == nullptr, "Club Velvet's cash office is a heist target, not a listing");
    check(props.find("Pemberton Estate") == nullptr, "the Pemberton Estate is a heist target, not a listing");
    check(props.find("Mill Ave Two-Flat, 2nd floor") == nullptr, "the hand-built homes are bought at their own doors");
    check(props.openCount() == 0, "nothing is for sale until its building has an interior", props.openCount());

    bool inRange = true, doorsOk = true;
    std::map<std::string, std::pair<double, int>> byArea;
    for (const Property& p : props.all()) {
        const KindInfo& k = kindInfo(p.kind);
        if (p.rentWeek == 0 && (p.price < k.priceMin * 0.98 || p.price > k.priceMax * 1.02))
            inRange = false;
        if (k.revenueMax > 0 && (p.revenue < k.revenueMin * 0.98 || p.revenue > k.revenueMax * 1.02))
            inRange = false;
        if (!std::isfinite(p.door.y) || glm::length(glm::vec2(p.door.x, p.door.z) - p.position) > 80.0f)
            doorsOk = false;
        if (p.kind == Kind::House) {
            byArea[p.area].first += p.price;
            byArea[p.area].second += 1;
        }
    }
    check(inRange, "every price and day's takings is inside its kind's range");
    check(doorsOk, "every property has a pavement spot near where the map puts it");
    const Property* gold = nullptr;
    const Property* yards = nullptr;
    for (const Property& p : props.all()) {
        if (p.area == "Gold Shore" && classOf(p.kind) == Class::Home && !gold)
            gold = &p;
        if ((p.area == "Stockyards" || p.area == "Steel Harbor" || p.area == "Garfield Flats") && classOf(p.kind) == Class::Front && !yards)
            yards = &p;
    }
    check(districtWealth("gold") > districtWealth("stockyards") * 2.0f, "Gold Shore is far dearer than the Stockyards");
    check(money(244900) == "$244,900" && money(-1500) == "-$1,500" && moneyShort(1385000) == "$1.39M", "money reads like money");

    props.openAll();
    std::printf("\nBuying\n");
    TestWallet tw;
    tw.cash = 300000;
    Holdings h(props);
    h.advanceTo(8.0, tw.wallet()); // day 1, 8 AM
    const int house = firstOf(props, Kind::House);
    check(house >= 0, "there's a house to buy");
    int listedCount = 0;
    for (const Property& p : props.all())
        if (h.listed(p.id))
            ++listedCount;
    const double share = double(listedCount) / double(props.all().size());
    check(share > 0.6 && share < 0.9, "about seven in ten are on the market this week", share);
    // Find a listed house.
    int target = -1;
    for (const Property& p : props.all())
        if (p.kind == Kind::House && h.listed(p.id))
            target = p.id;
    std::string why;
    check(target >= 0 && !h.buy(target, tw.wallet(), why), "a house can't be bought with cash on hand");
    check(h.bank() == 0 && tw.cash == 300000, "and nothing was taken", double(tw.cash));
    h.addBank(1000000, "test");
    check(h.buy(target, tw.wallet(), why), "with the money in the bank it's bought: " + why);
    check(h.owned(target) && h.bank() == 1000000 - props.all()[size_t(target)].price, "wired from the bank",
          double(h.bank()));
    check(!h.buy(target, tw.wallet(), why), "it can't be bought twice");

    std::printf("\nThe bank\n");
    Holdings b(props);
    b.advanceTo(8.0, tw.wallet());
    tw.cash = 100000;
    check(b.deposit(tw.wallet(), 9000, why) && b.auditHeat() == 0.0f, "a $9,000 deposit files nothing", b.auditHeat());
    check(b.deposit(tw.wallet(), 5000, why) && b.auditHeat() > 0.0f, "going over $10,000 in a day files a report", b.auditHeat());
    const float afterCtr = b.auditHeat();
    for (int d = 0; d < 3; ++d) {
        b.advanceTo(24.0 * (d + 1) + 8.0, tw.wallet());
        b.deposit(tw.wallet(), 9500, why);
    }
    b.advanceTo(24.0 * 4 + 8.0, tw.wallet());
    check(b.auditHeat() > afterCtr, "three days just under the line look like structuring", b.auditHeat());
    check(b.withdraw(tw.wallet(), 1000, why) && tw.cash > 0, "a withdrawal comes back as cash");
    // An audit: push the heat over the line.
    tw.cash = 500000;
    b.addBank(200000, "test");
    for (int i = 0; i < 6; ++i)
        b.deposit(tw.wallet(), 40000, why);
    const long long before = b.bank();
    b.advanceTo(24.0 * 5 + 8.0, tw.wallet());
    check(b.bank() < before, "an audit takes a penalty", double(before - b.bank()));

    std::printf("\nA day's business\n");
    Holdings d(props);
    TestWallet w2;
    w2.cash = 0;
    d.advanceTo(8.0, w2.wallet());
    const int bar = firstOf(props, Kind::Bar);
    const int chop = firstOf(props, Kind::ChopShop);
    const int garage = [&] {
        for (const Property& p : props.all())
            if (p.rentWeek > 0)
                return p.id;
        return -1;
    }();
    d.giveForTest(bar);
    d.giveForTest(chop);
    d.addBank(100000, "test");
    d.advanceTo(24.0 + 8.0, w2.wallet()); // day 2
    check(d.holding(bar).safe > 0, "the bar's safe has the day's takings", double(d.holding(bar).safe));
    check(d.holding(chop).safe > 0, "the chop shop's safe has dirty money", double(d.holding(chop).safe));
    check(d.bank() < 100000, "Crook County took its property tax", double(100000 - d.bank()));
    const long long barSafe = d.holding(bar).safe;
    d.collect(bar, w2.wallet());
    check(w2.cash == barSafe && d.holding(bar).safe == 0, "collecting the bar's safe puts it in the wallet", double(w2.cash));
    const long long chopSafe = d.holding(chop).safe;
    d.collect(chop, w2.wallet());
    check(d.dirty() == chopSafe && w2.cash == barSafe, "the chop shop's goes in the stash, not the wallet", double(d.dirty()));
    // Laundering.
    d.addDirty(100000, "test");
    d.setLaunder(bar, true);
    const long long dirtyBefore = d.dirty(), bankBefore = d.bank();
    d.advanceTo(48.0 + 8.0, w2.wallet()); // day 3
    const long long washed = dirtyBefore - d.dirty();
    check(washed > 0 && washed <= d.launderCap(bar), "the bar washes dirty money, no more than its cap", double(washed));
    const double gained = double(d.bank() - bankBefore);
    check(gained > washed * 0.7, "the washed money lands in the bank less the bar's fee", gained);
    d.setLaunder(chop, true);
    check(!d.holding(chop).launder, "a chop shop can't wash money (it isn't a front)");
    // Rackets' safes fill up.
    for (int day = 4; day < 12; ++day)
        d.advanceTo(24.0 * (day - 1) + 8.0, w2.wallet());
    check(d.holding(chop).safe == (long long)props.all()[size_t(chop)].revenue * 5, "a racket's safe stops at five days' take",
          double(d.holding(chop).safe));
    bool fullNote = false;
    for (const EmpireNote& n : d.takeNotes())
        if (n.text.find("safe is full") != std::string::npos)
            fullNote = true;
    check(fullNote, "and the phone says so");
    // Rent.
    if (garage >= 0) {
        TestWallet broke;
        Holdings r(props);
        r.advanceTo(8.0, broke.wallet());
        r.addBank(props.all()[size_t(garage)].rentWeek, "test");
        check(r.buy(garage, broke.wallet(), why), "a garage is rented for its first week: " + why);
        r.advanceTo(24.0 * 8 + 8.0, broke.wallet());
        check(!r.owned(garage), "with no money for the next week, the lease ends");
    }

    std::printf("\nSelling and saving\n");
    const long long sale = h.saleValue(target);
    const int price = props.all()[size_t(target)].price;
    check(sale < price && sale > price * 0.9, "selling brings the price less fees", double(sale));
    h.cars(target).push_back({1, 2, {1, 2, 3}, 0.5f, 0});
    check(!h.sell(target, why), "kept cars have to go first: " + why);
    std::ostringstream out;
    h.save(out);
    Holdings loaded(props);
    std::istringstream in(out.str());
    std::string line;
    while (std::getline(in, line))
        loaded.loadLine(line);
    check(loaded.owned(target) && loaded.bank() == h.bank() && loaded.cars(target).size() == 1, "a save keeps homes, money and kept cars");
    h.cars(target).clear();
    const long long bankBeforeSale = h.bank();
    check(h.sell(target, why) && h.bank() == bankBeforeSale + sale, "sold: " + why);

    std::printf("\nPhone apps\n");
    Empire e(world);
    TestWallet ew;
    ew.cash = 50000;
    e.setWallet(ew.wallet());
    check(e.properties().openCount() == 0, "the game's empire starts with nothing on the market");
    e.properties().openAll();
    e.holdings().addBank(5000000, "test");
    phone::Phone ph;
    ph.addApp(e.zelloutApp());
    ph.addApp(e.chasedApp());
    check(ph.openAppByName("zellout") && ph.openApp() == e.zelloutApp(), "Zellout opens on the phone");
    std::vector<phone::AppRow> rows;
    e.zelloutApp()->rows(rows);
    check(rows.size() >= 7, "its menu lists the kinds of listing", double(rows.size()));
    // Homes -> the first listing -> buy.
    int homesRow = -1;
    for (size_t i = 0; i < rows.size(); ++i)
        if (rows[i].title == "Homes")
            homesRow = int(i);
    e.zelloutApp()->select(homesRow);
    rows.clear();
    e.zelloutApp()->rows(rows);
    check(rows.size() > 5, "the homes list", double(rows.size()));
    e.zelloutApp()->select(1); // the first listing (row 0 is the sort heading)
    rows.clear();
    e.zelloutApp()->rows(rows);
    int buyRow = -1;
    for (size_t i = 0; i < rows.size(); ++i)
        if (rows[i].title == "Buy it")
            buyRow = int(i);
    check(buyRow >= 0, "a listing has a Buy row");
    const int ownedBefore = e.holdings().ownedCount();
    e.zelloutApp()->select(buyRow);
    check(e.holdings().ownedCount() == ownedBefore + 1, "buying from the app", e.holdings().ownedCount());
    check(e.zelloutApp()->back() && e.zelloutApp()->back() && !e.zelloutApp()->back(), "Back climbs out page by page");
    // Chased: deposits need a branch.
    e.chasedApp()->opened();
    rows.clear();
    e.chasedApp()->rows(rows);
    check(rows.size() >= 8, "Chased lists the accounts and banking", double(rows.size()));
    check(!e.atBranch(), "Teo isn't at a branch at the start");

    std::printf("\n%s (%d failed)\n", g_failures ? "FAILED" : "All empire checks passed", g_failures);
    return g_failures ? 1 : 0;
}
