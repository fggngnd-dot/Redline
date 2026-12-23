// Headless checks of Shy Town's street vendors (city/StreetVendors.cpp) on the real island.
//
//   * hours and weather: paleteros on warm afternoons, the tamale man at night in any cold,
//     hot dog carts weekday lunchtimes, Mister Melty only on hot days; menus priced from the
//     item table;
//   * a paletero pushes the cart round the block, ringing, stopping to sell;
//   * an elotero wheels a cart to a corner and sets up; people come over and buy; walk up
//     and E buys an elote (the wallet pays, Teo eats), N picks esquites;
//   * the tamale man walks the block with his cooler;
//   * a hot dog cart and a StreetWiser seller set up downtown-style on a corner;
//   * Mister Melty's truck drives in playing its tune, parks at the kerb, opens the window and
//     sells; traffic goes round it.
//
// Run RedlineStreetVendorChecks; non-zero exit if any check failed.

#include "Pedestrians.h"
#include "Simulation.h"
#include "World.h"
#include "ShyTown.h"

#include <redline/Audio.h>
#include "body/Consumables.h"
#include "city/CityAudio.h"
#include "city/CitySchedule.h"
#include "city/CityServices.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <glm/geometric.hpp>
#include <string>
#include <vector>

using namespace sandbox;
using namespace sandbox::city;

namespace {

int g_failures = 0;
std::vector<CityEvent> g_events;
CityAudio* g_audio = nullptr;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.2f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

float run(Simulation& sim, float seconds, const std::function<bool()>& done = {}, const SimInput& input = {})
{
    const float start = sim.time();
    const int steps = std::max(1, int(seconds * 60.0f));
    for (int i = 0; i < steps; ++i) {
        sim.update(input, Simulation::kStep);
        if (g_audio)
            g_audio->update(sim, sim.player().feet() + glm::vec3(0, 1.6f, 0), glm::vec3(1, 0, 0), false, Simulation::kStep);
        for (auto& e : sim.takeCityEvents()) {
            std::printf("    city event %d: %s ($%d)\n", int(e.kind), e.text.c_str(), e.amount);
            g_events.push_back(std::move(e));
        }
        if (done && i % 30 == 0 && done())
            break;
    }
    return sim.time() - start;
}

void freshScene(Simulation& sim)
{
    sim.resetAfterStressTest();
    run(sim, 10.0f);
}

const Crew* vendorOf(const CityServices& city, VendorKind k)
{
    for (auto it = city.crews().rbegin(); it != city.crews().rend(); ++it)
        if ((*it)->kind == CrewKind::Vendor && (*it)->vendor == k)
            return it->get();
    return nullptr;
}

const Crew* crewById(const CityServices& city, uint32_t id)
{
    for (const auto& c : city.crews())
        if (c->id == id)
            return c.get();
    return nullptr;
}

// The nearest block of houses with streets all round.
bool findHouseBlock(const World& w, glm::vec2 near, int& bx, int& bz)
{
    const int cx = w.blockX(near.x), cz = w.blockZ(near.y);
    for (int r = 0; r < 40; ++r)
        for (int dz = -r; dz <= r; ++dz)
            for (int dx = -r; dx <= r; ++dx) {
                if (std::max(std::abs(dx), std::abs(dz)) != r || !cityPickup(w, cx + dx, cz + dz))
                    continue;
                int streets = 0;
                for (int s = 0; s < 4; ++s)
                    streets += faceGeometry(w, {cx + dx, cz + dz, s}).street ? 1 : 0;
                if (streets == 4) {
                    bx = cx + dx;
                    bz = cz + dz;
                    return true;
                }
            }
    return false;
}

int eating(const Simulation& sim, motion::Activity a)
{
    int n = 0;
    for (const auto& p : sim.pedestrians().people())
        n += p->activity == a && p->unit == 0;
    return n;
}

} // namespace

int main()
{
    WorldSettings settings;
    auto world = std::make_shared<const World>(settings);
    const World& w = *world;
    const auto t0 = std::chrono::steady_clock::now();
    redline::audio::AudioDevice mixer(false);
    CityAudio cityAudio(mixer);
    g_audio = &cityAudio;

    std::printf("Hours, weather and menus:\n");
    {
        using V = VendorKind;
        check(CityServices::vendorOut(V::Paletero, 15.0f, 2, 27.0f, 0.0f), "a paletero on a warm afternoon", 1);
        check(!CityServices::vendorOut(V::Paletero, 15.0f, 2, 8.0f, 0.0f), "no paletas when it's cold", 0);
        check(!CityServices::vendorOut(V::Paletero, 15.0f, 2, 27.0f, 3.0f), "no paletero in the rain", 0);
        check(!CityServices::vendorOut(V::Paletero, 22.0f, 2, 27.0f, 0.0f), "paleteros go home before dark", 0);
        check(CityServices::vendorOut(V::TamaleMan, 22.5f, 4, -6.0f, 0.0f) && CityServices::vendorOut(V::TamaleMan, 0.5f, 5, -6.0f, 0.0f),
              "the tamale man at night, any cold", 1);
        check(!CityServices::vendorOut(V::TamaleMan, 13.0f, 4, 10.0f, 0.0f), "no tamale man at lunchtime", 0);
        check(CityServices::vendorOut(V::HotDog, 12.5f, 1, 5.0f, 0.0f) && !CityServices::vendorOut(V::HotDog, 12.5f, 6, 5.0f, 0.0f),
              "hot dog carts weekday lunchtimes only", 1);
        check(CityServices::vendorOut(V::IceCream, 16.0f, 5, 29.0f, 0.0f) && !CityServices::vendorOut(V::IceCream, 16.0f, 5, 18.0f, 0.0f),
              "Mister Melty only on hot days", 1);
        check(CityServices::vendorOut(V::StreetWiser, 8.0f, 0, -3.0f, 0.0f), "StreetWiser sellers out from the morning, cold or not", 1);
        bool priced = true;
        size_t rows = 0;
        for (int k = 0; k < int(V::Count); ++k)
            for (const auto& v : CityServices::vendorMenu(V(k))) {
                ++rows;
                priced = priced && v.price > 0 && v.price == body::itemInfo(body::ItemId(v.item)).price;
            }
        check(rows >= 10 && priced, "every menu priced from the item table", double(rows));
    }

    Simulation::deterministic = true;
    Simulation sim(world);
    sim.pedestrians().maxPeople = 110; // (a busy afternoon: customers about)
    run(sim, 4.0f);
    CityServices& city = sim.city();
    sim.cityEnabled = true;
    city.scheduledRuns = false; // (only what each scene sends)

    std::printf("A paletero walks the block:\n");
    freshScene(sim);
    {
        int bx = 0, bz = 0;
        const glm::vec3 me = sim.player().feet();
        const bool found = findHouseBlock(w, {me.x, me.z}, bx, bz);
        check(found, "a house block with streets all round", found);
        const glm::vec2 corner = w.blockMin(bx, bz) + glm::vec2(1.2f);
        sim.dropPlayerAt(corner.x, corner.y, 0.0f);
        run(sim, 2.0f);
        const int bells = city.bellRings();
        const bool sent = city.sendVendor(w, sim.traffic(), sim.pedestrians(), VendorKind::Paletero, corner);
        check(sent, "a paletero sent", sent);
        const Crew* c = vendorOf(city, VendorKind::Paletero);
        const uint32_t id = c ? c->id : 0;
        glm::vec2 last = c ? c->cartAt : glm::vec2(0.0f);
        float pushed = 0.0f;
        bool stopped = false, sidewalk = true, cartAhead = true;
        int routeLen = c ? int(c->route.size()) : 0;
        run(sim, 240.0f, [&] {
            const Crew* v = crewById(city, id);
            if (!v)
                return true;
            pushed += glm::length(v->cartAt - last);
            last = v->cartAt;
            stopped |= v->selling;
            // On the block's sidewalk, never out in the road.
            const glm::vec2 lo = w.blockMin(bx, bz), hi = lo + glm::vec2(w.settings().blockSize);
            sidewalk = sidewalk && v->cartAt.x > lo.x - 0.3f && v->cartAt.y > lo.y - 0.3f && v->cartAt.x < hi.x + 0.3f && v->cartAt.y < hi.y + 0.3f;
            // (While he's pushing it: not when he's walking back to it after being knocked over or
            // shoved off it.)
            if (!v->people.empty() && v->cartInHand)
                if (const Pedestrian* p = sim.pedestrians().find(v->people.front()); p && !v->selling && glm::length(p->velocity) > 0.3f &&
                    p->state == Pedestrian::State::Responding && glm::length(v->cartAt - glm::vec2(p->position.x, p->position.z)) < 1.5f)
                    cartAhead = cartAhead && glm::dot(v->cartAt - glm::vec2(p->position.x, p->position.z), glm::normalize(p->velocity)) > 0.5f;
            return false;
        });
        check(routeLen >= 6, "a loop round the block's sidewalk", routeLen);
        check(pushed > 40.0f, "the cart pushed along", pushed);
        check(sidewalk, "kept to the sidewalk", sidewalk);
        check(cartAhead, "the cart goes ahead of the paletero", cartAhead);
        check(stopped, "stopped to sell", stopped);
        check(city.bellRings() - bells >= 5, "the bells rung as he goes", city.bellRings() - bells);
    }

    std::printf("An elotero sets up on a corner; people buy; so do you:\n");
    freshScene(sim);
    {
        const glm::vec3 me = sim.player().feet();
        int bx = 0, bz = 0;
        findHouseBlock(w, {me.x, me.z}, bx, bz);
        const glm::vec2 near = w.blockMin(bx, bz) + glm::vec2(w.settings().blockSize * 0.5f);
        const int sales = city.vendorSales();
        const bool sent = city.sendVendor(w, sim.traffic(), sim.pedestrians(), VendorKind::Elotero, near);
        check(sent, "an elotero sent", sent);
        const Crew* c = vendorOf(city, VendorKind::Elotero);
        const uint32_t id = c ? c->id : 0;
        bool setUp = false;
        float tookSetUp = run(sim, 120.0f, [&] {
            const Crew* v = crewById(city, id);
            setUp = v && v->selling;
            return !v || setUp;
        });
        check(setUp, "the cart wheeled in and set up", tookSetUp);
        c = crewById(city, id);
        bool onCorner = false;
        if (c) {
            const FaceGeometry g = faceGeometry(w, c->face);
            const float along = glm::dot(c->cartAt - g.from, g.drive), in = glm::dot(g.from - c->cartAt, g.out);
            onCorner = along > g.length() - 12.0f && in > 0.5f && in < w.settings().sidewalkWidth;
        }
        check(onCorner, "on the sidewalk near the corner", onCorner);
        // Customers.
        int queued = 0;
        run(sim, 300.0f, [&] {
            const Crew* v = crewById(city, id);
            if (v)
                queued = std::max(queued, int(v->queue.size()));
            return city.vendorSales() > sales + 1;
        });
        check(queued > 0, "people came over and lined up", queued);
        check(city.vendorSales() > sales, "and bought", city.vendorSales() - sales);
        check(eating(sim, motion::Activity::EatElote) > 0 || city.vendorSales() == sales, "walking off eating", eating(sim, motion::Activity::EatElote));
        // You walk up.
        c = crewById(city, id);
        if (c) {
            sim.dropPlayerAt(c->servePoint.x + c->serveFacing.x * 0.4f, c->servePoint.y + c->serveFacing.y * 0.4f, 0.0f);
            run(sim, 1.5f);
            SimInput in;
            in.cash = 100;
            run(sim, 0.5f, {}, in);
            const std::string first = city.prompt();
            check(first.find("E: buy an elote ($5)") != std::string::npos, "the prompt offers an elote: " + first, 1);
            SimInput browse = in;
            browse.cityBrowse = true;
            run(sim, 1.0f / 60.0f, {}, browse);
            run(sim, 0.1f, {}, in);
            const std::string second = city.prompt();
            check(second.find("esquites") != std::string::npos, "N: esquites instead: " + second, 1);
            const size_t before = g_events.size();
            const int bought = city.playerPurchases();
            SimInput buy = in;
            buy.cityAct = true;
            run(sim, 1.0f / 60.0f, {}, buy);
            run(sim, 0.2f, {}, in);
            bool event = false;
            for (size_t i = before; i < g_events.size(); ++i)
                event |= g_events[i].kind == CityEvent::Kind::Bought && g_events[i].item == int(body::ItemId::Esquites) && g_events[i].amount == 5;
            check(event && city.playerPurchases() == bought + 1, "E bought a cup of esquites for $5", city.playerPurchases() - bought);
            SimInput broke;
            broke.cash = 2;
            run(sim, 0.2f, {}, broke);
            check(city.prompt().find("not enough cash") != std::string::npos, "short of cash: it says so", 1);
        } else {
            check(false, "the elotero still there", 0);
        }
    }

    std::printf("The tamale man walks the block with his cooler:\n");
    freshScene(sim);
    {
        const glm::vec3 me = sim.player().feet();
        const bool sent = city.sendVendor(w, sim.traffic(), sim.pedestrians(), VendorKind::TamaleMan, {me.x, me.z});
        check(sent, "the tamale man sent", sent);
        const Crew* c = vendorOf(city, VendorKind::TamaleMan);
        const uint32_t id = c ? c->id : 0;
        bool carry = false, stopped = false;
        float close = 1e9f;
        run(sim, 150.0f, [&] {
            const Crew* v = crewById(city, id);
            if (!v || v->people.empty())
                return !v;
            if (const Pedestrian* p = sim.pedestrians().find(v->people.front())) {
                carry |= p->orders.action == Pedestrian::Action::Carry;
                if (!v->selling)
                    close = std::min(close, glm::length(v->cartAt - glm::vec2(p->position.x, p->position.z)));
            }
            stopped |= v->selling;
            return false;
        });
        check(carry && close < 0.8f, "the cooler held in front of him", close);
        check(stopped, "stopped to sell", stopped);
    }

    std::printf("A hot dog cart and a StreetWiser seller on corners:\n");
    freshScene(sim);
    {
        const glm::vec3 me = sim.player().feet();
        const bool dog = city.sendVendor(w, sim.traffic(), sim.pedestrians(), VendorKind::HotDog, {me.x, me.z});
        const bool wiser = city.sendVendor(w, sim.traffic(), sim.pedestrians(), VendorKind::StreetWiser, {me.x, me.z});
        check(dog && wiser, "both sent", dog && wiser);
        const Crew* a = vendorOf(city, VendorKind::HotDog);
        const Crew* b = vendorOf(city, VendorKind::StreetWiser);
        const uint32_t ia = a ? a->id : 0, ib = b ? b->id : 0;
        bool sa = false, sb = false, holdingUp = false;
        run(sim, 150.0f, [&] {
            const Crew* x = crewById(city, ia);
            const Crew* y = crewById(city, ib);
            sa |= x && x->selling;
            sb |= y && y->selling;
            if (y && !y->people.empty())
                if (const Pedestrian* p = sim.pedestrians().find(y->people.front()))
                    holdingUp |= p->activity == motion::Activity::SellMagazine;
            return sa && sb && holdingUp;
        });
        check(sa, "the hot dog cart open", sa);
        check(sb && holdingUp, "the StreetWiser held up for sale", sb && holdingUp);
        check(!(a && b && a->bx == b->bx && a->bz == b->bz && a->face.side == b->face.side), "not on the same corner", 1);
    }

    std::printf("Mister Melty's ice cream truck:\n");
    freshScene(sim);
    {
        int bx = 0, bz = 0;
        const glm::vec3 me = sim.player().feet();
        findHouseBlock(w, {me.x, me.z}, bx, bz);
        const glm::vec2 corner = w.blockMin(bx, bz) + glm::vec2(1.2f);
        sim.dropPlayerAt(corner.x, corner.y, 0.0f);
        run(sim, 2.0f);
        const bool sent = city.sendVendor(w, sim.traffic(), sim.pedestrians(), VendorKind::IceCream, corner);
        check(sent, "the truck sent", sent);
        const Crew* c = vendorOf(city, VendorKind::IceCream);
        const uint32_t id = c ? c->id : 0;
        bool truck = false, tune = false, parked = false, window = false, zone = false;
        float tuneHeard = 0.0f;
        run(sim, 300.0f, [&] {
            const Crew* v = crewById(city, id);
            if (!v)
                return true;
            if (const TrafficAgent* a = sim.traffic().findAgent(v->agent))
                truck |= a->model >= 0;
            tune |= v->tune;
            tuneHeard = std::max(tuneHeard, g_audio->iceCreamTuneGain());
            if (v->phase == Crew::Phase::Working && v->selling) {
                parked = true;
                if (!v->people.empty())
                    if (const Pedestrian* p = sim.pedestrians().find(v->people.front()))
                        window |= !p->hidden && p->raised > 0.5f;
                zone |= !city.workZones().empty();
            }
            return parked && window;
        });
        check(truck, "the step van", truck);
        check(tune, "playing its tune", tune);
        check(parked, "parked at the kerb, window open", parked);
        check(window, "the server at the window", window);
        check(zone, "traffic goes round it", zone);
        c = crewById(city, id);
        if (c && parked) {
            sim.dropPlayerAt(c->servePoint.x, c->servePoint.y, 0.0f);
            run(sim, 1.0f);
            SimInput in;
            in.cash = 40;
            run(sim, 0.3f, {}, in);
            check(city.prompt().find("E: buy") != std::string::npos, "at the window: " + city.prompt(), 1);
            const int bought = city.playerPurchases();
            SimInput buy = in;
            buy.cityAct = true;
            run(sim, 1.0f / 60.0f, {}, buy);
            check(city.playerPurchases() == bought + 1, "bought one", city.playerPurchases() - bought);
        }
        bool leaving = false;
        run(sim, 400.0f, [&] {
            const Crew* v = crewById(city, id);
            leaving = !v || v->phase == Crew::Phase::Leaving || v->busAt > 0;
            return leaving;
        });
        check(leaving, "drove on to the next stop", leaving);
        check(tuneHeard > 0.02f, "the tune heard (recorded)", tuneHeard);
    }

    std::printf("Out by themselves: the tamale man in Pilsner at night, gone by 3 AM:\n");
    freshScene(sim);
    {
        // A house block in Pilsner (the district's tamale men walk the bars and corners at night).
        int px = 0, pz = 0;
        bool found = false;
        const glm::vec3 me = sim.player().feet();
        const int cx = w.blockX(me.x), cz = w.blockZ(me.y);
        for (int r = 0; r < 260 && !found; r += 1)
            for (int dz = -r; dz <= r && !found; ++dz)
                for (int dx = -r; dx <= r && !found; ++dx) {
                    if (std::max(std::abs(dx), std::abs(dz)) != r)
                        continue;
                    const int bx = cx + dx, bz = cz + dz;
                    const glm::vec2 mid = w.blockMin(bx, bz) + glm::vec2(w.settings().blockSize * 0.5f);
                    const District* d = w.districtAt(mid);
                    if (!d || std::string(d->id) != "pilsner" || !cityPickup(w, bx, bz))
                        continue;
                    px = bx;
                    pz = bz;
                    found = true;
                }
        check(found, "a house block in Pilsner", found);
        const glm::vec2 corner = w.blockMin(px, pz) + glm::vec2(1.2f);
        sim.dropPlayerAt(corner.x, corner.y, 0.0f);
        const float hour = float(std::fmod(sim.body().clock(), 24.0));
        sim.body().passTime(std::fmod(21.0f - hour + 24.0f, 24.0f), false);
        run(sim, 3.0f);
        city.scheduledRuns = true;
        const Crew* tamale = nullptr;
        const float took = run(sim, 240.0f, [&] {
            tamale = vendorOf(city, VendorKind::TamaleMan);
            return tamale != nullptr;
        });
        check(tamale != nullptr, "the tamale man came round by himself", took);
        const uint32_t id = tamale ? tamale->id : 0;
        // Small hours: he goes home.
        sim.body().passTime(6.0f, false);
        bool packed = false;
        run(sim, 60.0f, [&] {
            const Crew* v = crewById(city, id);
            packed = !v || v->phase == Crew::Phase::Leaving;
            return packed;
        });
        check(packed, "home after 2 AM", packed);
        city.scheduledRuns = false;
    }

    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("\n%s (%d failed, %.1f s)\n", g_failures ? "FAILED" : "All street vendor checks passed", g_failures, secs);
    return g_failures ? 1 : 0;
}
