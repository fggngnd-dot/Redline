#include "fuel/Refuel.h"

#include "Cars.h"
#include "Player.h"
#include "Random.h"
#include "Simulation.h"
#include "fuel/Forecourt.h"
#include "fuel/FuelSystem.h"
#include "places/PlaceSystem.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <ostream>
#include <sstream>

namespace sandbox::fuel {

namespace {

// AAA, City of Chicago, 2026-12-19: regular, mid-grade, premium, diesel ($/gal).
constexpr float kCityPrice[4] = {3.933f, 4.671f, 5.278f, 5.922f};

const CarDesign& designOf(const Car& c) { return carCatalogue()[size_t(c.model)]; }

float flat(const glm::vec3& a, const glm::vec3& b) { return glm::length(glm::vec2(a.x - b.x, a.z - b.z)); }

std::string money(float dollars)
{
    char b[32];
    std::snprintf(b, sizeof b, "$%.2f", double(dollars));
    return b;
}

} // namespace

BrandInfo brandInfo(const std::string& n)
{
    BrandInfo b;
    auto starts = [&](const char* p) { return n.rfind(p, 0) == 0; };
    if (starts("Shill")) {
        b = {"Shill", {0.96f, 0.80f, 0.06f}, {0.80f, 0.08f, 0.05f}, 0.10f, false};
    } else if (starts("Speedweigh")) {
        b = {"Speedweigh", {0.78f, 0.06f, 0.07f}, {0.92f, 0.92f, 0.90f}, 0.0f, false};
    } else if (starts("Big Profits")) {
        b = {"Big Profits", {0.05f, 0.45f, 0.20f}, {0.98f, 0.82f, 0.10f}, -0.12f, false};
    } else if (starts("Mara-thin")) {
        b = {"Mara-thin", {0.10f, 0.25f, 0.60f}, {0.85f, 0.15f, 0.12f}, -0.04f, false};
    } else if (starts("Gas & Go")) {
        b = {"Gas & Go", {0.85f, 0.85f, 0.82f}, {0.15f, 0.15f, 0.16f}, -0.18f, true};
    }
    return b;
}

float pricePerGallon(const std::string& siteName, Grade grade, int day)
{
    const BrandInfo b = brandInfo(siteName);
    // Each station wanders a little day to day (and every station its own way), up to about 8 cents.
    uint32_t h = 2166136261u;
    for (unsigned char c : siteName)
        h = (h ^ c) * 16777619u;
    Random r(hashOf(h, uint64_t(day)));
    const float wander = (r.unit() - 0.5f) * 0.16f;
    float p = kCityPrice[size_t(grade)] + b.offset + wander;
    // To the tenth of a cent, ending in 9 as every board does.
    p = std::floor(p * 100.0f) / 100.0f + 0.009f;
    return p;
}

std::string priceText(float price)
{
    char b[16];
    std::snprintf(b, sizeof b, "%.3f", double(price));
    return b;
}

float Refuel::prepayAmount(int pick)
{
    static const float kAmounts[kPrepayChoices] = {10.0f, 20.0f, 40.0f, 60.0f, 0.0f};
    return kAmounts[std::clamp(pick, 0, kPrepayChoices - 1)];
}

glm::vec3 Refuel::hosePostOf(const World& world, const FuelSite& site, int pump, int side)
{
    const ForecourtLayout L = forecourtLayout(site);
    if (pump < 0 || pump >= int(L.dispensers.size()))
        return glm::vec3(0.0f);
    return forecourtToWorld(world, site, L.dispensers[size_t(pump)] + glm::vec3(0.515f * float(side), 1.55f, 0.0f));
}

glm::vec3 Refuel::standPointOf(const World& world, const FuelSite& site, int pump, int side)
{
    const ForecourtLayout L = forecourtLayout(site);
    if (pump < 0 || pump >= int(L.dispensers.size()))
        return glm::vec3(0.0f);
    return forecourtToWorld(world, site, L.dispensers[size_t(pump)] + glm::vec3(1.05f * float(side), -0.18f, 0.0f));
}

glm::vec3 Refuel::fillerOf(const Car& car, const TankSpec& spec)
{
    const glm::vec3 local(spec.fillerX * float(spec.fillerSide), spec.fillerY, spec.fillerZ);
    return car.current.position + car.current.rotation * local;
}

Car* Refuel::parkAtPump(Simulation& sim, int siteIndex, int pump, int side, int model)
{
    const World& world = sim.world();
    const auto& sites = world.fuelSites();
    if (sites.empty())
        return nullptr;
    const FuelSite& site = sites[size_t(std::abs(siteIndex)) % sites.size()];
    const ForecourtLayout L = forecourtLayout(site);
    if (L.dispensers.empty())
        return nullptr;
    pump = std::abs(pump) % int(L.dispensers.size());
    side = side < 0 ? -1 : 1;
    const TankSpec spec = tankSpecFor(carCatalogue()[size_t(model)]);
    // Car +X is its left. Facing local +z, its left is local +x: the filler
    // must point back at the pump (local -side), so face +z when fillerSide
    // is -side, else turn round.
    const bool forward = spec.fillerSide == -side;
    const float dir = forward ? 1.0f : -1.0f;
    const glm::vec3 d = L.dispensers[size_t(pump)];
    const float halfWidth = 0.95f;
    // Pull up so the filler sits level with the pump.
    const glm::vec3 local(d.x + float(side) * (1.05f + 0.75f + halfWidth), 0.0f, d.z - dir * spec.fillerZ);
    const glm::vec3 at = forecourtToWorld(world, site, local);
    Car* car = sim.spawnCar(model, uint32_t(model * 7 + 3), at, site.yaw + (forward ? 0.0f : 3.14159265f));
    if (!car)
        return nullptr;
    sim.cars().lastCarId = car->id;
    const glm::vec3 stand = standPointOf(world, site, pump, side);
    const glm::vec3 face = hosePostOf(world, site, pump, side);
    sim.dropPlayerAt(stand.x, stand.z, std::atan2(face.x - stand.x, face.z - stand.z), stand.y + 2.0f);
    return car;
}

Car* Refuel::lastCar(Simulation& sim) const
{
    const uint32_t id = sim.cars().lastCarId;
    if (!id)
        return nullptr;
    for (const auto& c : sim.cars().cars())
        if (c->id == id)
            return c.get();
    return nullptr;
}

const Tank* Refuel::playerTank(const Simulation& sim) const
{
    const Car* c = sim.playerCar();
    return c ? tanks.find(c->id) : nullptr;
}

const Tank* Refuel::carTank(const Simulation& sim, uint32_t* id) const
{
    const Car* c = sim.playerCar();
    uint32_t want = c ? c->id : sim.cars().lastCarId;
    if (id)
        *id = want;
    return want ? tanks.find(want) : nullptr;
}

float Refuel::throttleFactor(const Simulation& sim) const
{
    const Car* c = sim.playerCar();
    if (!c)
        return 1.0f;
    float f = tanks.throttleFactor(c->id, sim.time());
    // A car that wants premium, run on regular: the knock sensor pulls a few percent of power.
    const TankSpec spec = tankSpecFor(designOf(*c));
    if (const Tank* t = tanks.find(c->id); t && spec.wants == Grade::Premium && t->lastGrade == Grade::Regular)
        f *= 0.96f;
    return f;
}

void Refuel::say(const std::string& toast)
{
    m_toast = toast;
    m_toastAge = 0.0f;
}

void Refuel::charge(PlaceSystem& places, float dollars)
{
    // The wallet keeps whole dollars: the cents are carried until they make one.
    m_cents += dollars * 100.0f;
    const int whole = int(std::floor(m_cents / 100.0f));
    if (whole > 0) {
        places.spend(std::min(whole, places.cash()));
        m_cents -= float(whole) * 100.0f;
    }
}

void Refuel::refund(PlaceSystem& places, float dollars)
{
    m_cents -= dollars * 100.0f;
    while (m_cents <= -100.0f) {
        places.addCash(1);
        m_cents += 100.0f;
    }
}

void Refuel::update(Simulation& sim, PlaceSystem& places, const RefuelInput& in, float dt)
{
    // The calendar (prices move day to day).
    const float hour = sim.hourOfDay();
    if (m_lastHour >= 0.0f && hour + 12.0f < m_lastHour)
        ++m_day;
    m_lastHour = hour;
    m_toastAge += dt;
    m_prompt.clear();
    m_keys = false;
    stepDriving(sim, dt);
    stepCounter(sim, places, in);
    if (m_counter < 0)
        stepPump(sim, places, in, dt);
}

void Refuel::stepDriving(Simulation& sim, float dt)
{
    const Car* c = sim.playerCar();
    const uint32_t now = c ? c->id : 0;
    // Driving off with the nozzle still in the filler: the breakaway coupling parts.
    if (now && hoseOut() && m_s.car == now) {
        event(RefuelEvent::Kind::Breakaway, m_nozzle);
        say("The hose's breakaway coupling snapped. The clerk is not happy.");
        m_s = PumpSession{};
    }
    m_drivenCar = now;
    if (!c)
        return;
    const CarDesign& d = designOf(*c);
    const float before = tanks.tank(c->id, d).fraction();
    tanks.burn(c->id, d, c->vehicle->settings(), c->vehicle->state(), dt);
    const Tank& t = *tanks.find(c->id);
    if (before > 0.125f && t.fraction() <= 0.125f)
        say("Low fuel");
    if (before > 0.0f && t.gallons <= 0.0f)
        say("Out of gas. Push it, call a tow, or walk to a station.");
    if (t.knock >= 1.0f && before > 0.0f)
        say("The engine choked on the wrong fuel. It needs draining.");
    // Gas & Go: drove off with fuel owed.
    if (m_owed > 0.0f && m_owedSite >= 0) {
        const auto& sites = sim.fuel().world().fuelSites();
        if (m_owedSite < int(sites.size())) {
            const glm::vec2 centre = sites[size_t(m_owedSite)].centre;
            if (glm::length(glm::vec2(c->current.position.x, c->current.position.z) - centre) > 45.0f) {
                event(RefuelEvent::Kind::DriveOff, c->current.position);
                sim.reportCrime(sim.openIncident(), glm::vec3(centre.x, c->current.position.y, centre.y),
                                "a gas drive-off at " + sites[size_t(m_owedSite)].name);
                say("Drove off without paying " + money(m_owed) + ". The clerk wrote down the plate.");
                m_owed = 0.0f;
                m_owedSite = -1;
            }
        }
    }
}

void Refuel::stepCounter(Simulation& sim, PlaceSystem& places, const RefuelInput& in)
{
    if (sim.playerCar() || sim.player().state() != Player::State::OnFoot) {
        m_counter = -1;
        return;
    }
    const World& world = sim.fuel().world();
    const auto& sites = world.fuelSites();
    const glm::vec3 me = sim.player().feet();
    int at = -1;
    for (size_t i = 0; i < sites.size() && at < 0; ++i) {
        const glm::vec2 c = sites[i].centre;
        if (glm::length(glm::vec2(me.x, me.z) - c) > 45.0f)
            continue;
        const ForecourtLayout L = forecourtLayout(sites[i]);
        const glm::vec3 door = forecourtToWorld(world, sites[i], L.kioskDoor + glm::vec3(0.0f, 0.0f, 0.7f));
        if (flat(me, door) < 1.7f)
            at = int(i);
    }
    if (at < 0) {
        m_counter = -1;
        return;
    }
    const FuelSite& site = sites[size_t(at)];
    // What the counter does for you: settle a Gas & Go bill, or take a prepay for the pump you asked at.
    if (m_owed > 0.0f && m_owedSite == at) {
        m_keys = true;
        m_prompt = "E  Pay for the gas: " + money(m_owed);
        if (in.interact) {
            if (places.cash() < int(std::ceil(m_owed))) {
                say("Not enough cash.");
            } else {
                charge(places, m_owed);
                places.noteSound(PlaceSoundKind::TillOpen, me);
                event(RefuelEvent::Kind::Paid, me);
                say("Paid " + money(m_owed) + ". Thanks, come again.");
                m_owed = 0.0f;
                m_owedSite = -1;
            }
        }
        return;
    }
    const bool waiting = m_s.stage == PumpStage::SeeCashier && m_s.site == at;
    if (!waiting) {
        if (m_counter >= 0)
            m_counter = -1;
        m_keys = true;
        m_prompt = brandInfo(site.name).cashOnly ? "Gas & Go: pump first, pay here after" : "Pick a pump and choose \"See cashier\" to prepay";
        return;
    }
    m_keys = true;
    if (m_counter < 0) {
        m_prompt = "E  Prepay for pump " + std::to_string(m_s.pump + 1);
        if (in.interact) {
            m_counter = at;
            m_counterPick = 1;
        }
        return;
    }
    if (in.back) {
        m_counter = -1;
        return;
    }
    m_counterPick = (m_counterPick + in.browse + kPrepayChoices) % kPrepayChoices;
    m_prompt = "N / M choose    E pay    Backspace leave";
    if (in.interact) {
        const float amount = prepayAmount(m_counterPick);
        const float hold = amount > 0.0f ? amount : 100.0f; // "fill it up": the clerk holds $100 and gives back the rest
        if (places.cash() < int(std::ceil(hold))) {
            say("Not enough cash for that.");
            return;
        }
        charge(places, hold);
        places.noteSound(PlaceSoundKind::TillOpen, me);
        event(RefuelEvent::Kind::Paid, me);
        m_s.pay = PayKind::Prepaid;
        m_s.limit = hold;
        m_s.stage = PumpStage::Grade;
        m_s.pick = 0;
        m_s.message = money(hold) + " on pump " + std::to_string(m_s.pump + 1) + ". Pick your grade.";
        say(m_s.message);
        m_counter = -1;
    }
}

void Refuel::stepPump(Simulation& sim, PlaceSystem& places, const RefuelInput& in, float dt)
{
    m_flow = 0.0f;
    const World& world = sim.fuel().world();
    const auto& sites = world.fuelSites();
    const glm::vec3 me = sim.player().feet();
    const bool onFoot = !sim.playerCar() && sim.player().state() == Player::State::OnFoot;
    Car* car = lastCar(sim);

    // Not at a pump yet: find the face of a dispenser the player stands at.
    if (m_s.stage == PumpStage::None || m_s.stage == PumpStage::SeeCashier) {
        if (!onFoot)
            return;
        int bestSite = -1, bestPump = -1, bestSide = 1;
        float best = 1.4f;
        for (size_t i = 0; i < sites.size(); ++i) {
            if (glm::length(glm::vec2(me.x, me.z) - sites[i].centre) > 40.0f)
                continue;
            const ForecourtLayout L = forecourtLayout(sites[i]);
            for (int p = 0; p < int(L.dispensers.size()); ++p)
                for (int side = -1; side <= 1; side += 2) {
                    const float d = flat(me, standPointOf(world, sites[i], p, side));
                    if (d < best) {
                        best = d;
                        bestSite = int(i);
                        bestPump = p;
                        bestSide = side;
                    }
                }
        }
        if (bestSite < 0)
            return;
        // A pump that's broken, burnt or switched off at the emergency stop does nothing.
        for (const Station& st : sim.fuel().stations())
            if (st.site == bestSite) {
                if (st.estop || st.kioskBurnt || (bestPump < int(st.dispensers.size()) && st.dispensers[size_t(bestPump)].broken)) {
                    m_keys = true;
                    m_prompt = "This pump is out of order";
                    return;
                }
            }
        if (m_s.stage == PumpStage::SeeCashier && m_s.site == bestSite && m_s.pump == bestPump) {
            m_keys = true;
            m_prompt = "See the cashier to prepay (the kiosk door)";
            if (in.back)
                m_s = PumpSession{};
            return;
        }
        m_keys = true;
        m_prompt = "E  Use pump " + std::to_string(bestPump + 1);
        if (!in.interact)
            return;
        m_s = PumpSession{};
        m_s.site = bestSite;
        m_s.pump = bestPump;
        m_s.side = bestSide;
        event(RefuelEvent::Kind::Beep, standPointOf(world, sites[size_t(bestSite)], bestPump, bestSide));
        if (brandInfo(sites[size_t(bestSite)].name).cashOnly) {
            m_s.pay = PayKind::CashAfter;
            m_s.stage = PumpStage::Grade;
            m_s.message = "Cash only. Pump first, pay inside.";
        } else {
            m_s.stage = PumpStage::Payment;
            m_s.message = "Insert card or see cashier";
        }
        return;
    }

    if (m_s.site < 0 || m_s.site >= int(sites.size())) {
        m_s = PumpSession{};
        return;
    }
    const FuelSite& site = sites[size_t(m_s.site)];
    const glm::vec3 post = hosePostOf(world, site, m_s.pump, m_s.side);
    const glm::vec3 stand = standPointOf(world, site, m_s.pump, m_s.side);
    m_post = post;
    const float fromPump = flat(me, stand);
    m_keys = true;

    auto cancel = [&] {
        if (m_s.pay == PayKind::Prepaid && m_s.limit > 0.0f && m_s.sale <= 0.0f) {
            refund(places, m_s.limit);
            say("Prepay refunded: " + money(m_s.limit));
        }
        m_s = PumpSession{};
    };

    switch (m_s.stage) {
    case PumpStage::Payment: {
        if (!onFoot || fromPump > 2.5f || in.back) {
            m_s = PumpSession{};
            return;
        }
        m_s.pick = (m_s.pick + in.browse + 2) % 2;
        m_prompt = "N / M choose    E select    Backspace cancel";
        if (in.interact) {
            event(RefuelEvent::Kind::Beep, stand);
            if (m_s.pick == 0) {
                m_s.pay = PayKind::Card;
                m_s.stage = PumpStage::Grade;
                m_s.pick = 0;
                m_s.message = "Approved. Lift nozzle, select grade.";
            } else {
                m_s.stage = PumpStage::SeeCashier;
                m_s.message = "See cashier";
                say("Prepay inside: the kiosk counter.");
            }
        }
        return;
    }
    case PumpStage::Grade: {
        if (!onFoot || fromPump > 2.5f || in.back) {
            cancel();
            return;
        }
        m_s.pick = (m_s.pick + in.browse + int(Grade::Count)) % int(Grade::Count);
        m_prompt = "N / M grade    E lift the nozzle    Backspace cancel";
        if (in.interact) {
            m_s.grade = Grade(m_s.pick);
            m_s.price = pricePerGallon(site.name, m_s.grade, m_day);
            m_s.stage = PumpStage::Carry;
            m_s.message = std::string(gradeOctane(m_s.grade)) + " " + gradeName(m_s.grade) + " selected. Begin fueling.";
            event(RefuelEvent::Kind::Lift, post);
        }
        return;
    }
    case PumpStage::Carry:
    case PumpStage::Pumping: {
        // The nozzle in Teo's hand (or in the filler): the hose follows.
        const float yaw = sim.player().yaw();
        const glm::vec3 hand = me + glm::vec3(std::sin(yaw) * 0.38f, 0.98f, std::cos(yaw) * 0.38f);
        const TankSpec spec = car ? tankSpecFor(designOf(*car)) : TankSpec{};
        const glm::vec3 filler = car ? fillerOf(*car, spec) : glm::vec3(1e9f);
        const bool atFiller = car && !spec.electric && flat(me, filler) < 1.25f && flat(filler, post) < kHoseReach;
        if (m_s.stage == PumpStage::Carry) {
            m_nozzle = hand;
            m_nozzleDir = glm::vec3(std::sin(yaw), -0.6f, std::cos(yaw));
            // Walked too far: the hose won't stretch, the nozzle goes back.
            if (flat(me, post) > kHoseReach + 0.9f || !onFoot) {
                event(RefuelEvent::Kind::Hang, post);
                say(flat(me, post) > kHoseReach + 0.9f ? "The hose doesn't reach that far." : "");
                m_s.stage = PumpStage::Grade;
                m_s.pick = int(m_s.grade);
                return;
            }
            if (car && spec.electric && flat(me, filler) < 2.0f) {
                m_prompt = "This one's electric: find a charger.";
                return;
            }
            if (car && !spec.electric && flat(me, filler) < 1.25f && flat(filler, post) >= kHoseReach) {
                m_prompt = "The hose won't reach: park with the filler on this side";
                return;
            }
            if (!atFiller) {
                m_prompt = car ? "Take the nozzle to the filler    E hang up" : "No car here to fill    E hang up";
                if (in.interact && fromPump < 2.2f) {
                    event(RefuelEvent::Kind::Hang, post);
                    m_s.stage = PumpStage::Grade;
                    m_s.pick = int(m_s.grade);
                }
                return;
            }
            // At the filler: a diesel nozzle won't go into a petrol car (it's wider).
            if (m_s.grade == Grade::Diesel && !spec.diesel) {
                m_prompt = "The diesel nozzle won't fit this filler    E hang up";
                if (in.interact) {
                    event(RefuelEvent::Kind::Hang, post);
                    m_s.stage = PumpStage::Grade;
                    m_s.pick = int(m_s.grade);
                }
                return;
            }
            m_prompt = "E  Put the nozzle in";
            if (in.interact) {
                m_s.stage = PumpStage::Pumping;
                m_s.car = car->id;
                m_s.capOff = m_s.nozzleIn = true;
                m_s.lastTap = -10.0f;
                event(RefuelEvent::Kind::CapOff, filler);
            }
            return;
        }
        // Pumping.
        if (!car || car->id != m_s.car) {
            m_s = PumpSession{};
            return;
        }
        m_nozzle = filler;
        m_nozzleDir = car->current.rotation * glm::vec3(-0.7f * float(spec.fillerSide), -0.55f, 0.0f);
        Tank& tank = tanks.tank(car->id, designOf(*car));
        // E held squeezes the trigger; two quick taps latch it (any tap lets it go again).
        const float now = sim.time();
        if (in.interact) {
            if (m_s.latched)
                m_s.latched = false;
            else if (now - m_s.lastTap < 0.45f && !m_s.full)
                m_s.latched = true;
            m_s.lastTap = now;
        }
        bool squeezing = in.interactHeld || m_s.latched;
        // Walked away from it: the nozzle stays in, a held trigger lets go (a latched one keeps going).
        if (flat(me, filler) > 1.6f)
            squeezing = m_s.latched;
        const bool prepayDone = m_s.pay == PayKind::Prepaid && m_s.sale >= m_s.limit - 0.005f;
        m_prompt = prepayDone   ? "Prepay reached    Backspace hang up"
                   : m_s.full   ? "Hold E to top off    Backspace hang up"
                   : m_s.latched ? "Latched: tap E to let go    Backspace hang up"
                                 : "Hold E to pump    Tap twice to latch    Backspace hang up";
        const bool brimFull = m_s.full && tank.capacity - tank.gallons <= 0.002f;
        if (brimFull)
            m_s.message = "Tank full";
        if (squeezing && !prepayDone && !brimFull && m_s.squeeze >= 0.0f) {
            if (m_s.squeeze <= 0.0f)
                event(RefuelEvent::Kind::Start, filler);
            m_s.squeeze += dt;
            // The flow ramps up as the valve opens, then runs at the pump's rate (~9.2 of the
            // 10 gal/min cap); topping off after the click goes in slow squirts.
            const float gpm = (m_s.full ? 2.0f : 9.2f) * std::min(1.0f, m_s.squeeze / 0.6f);
            m_flow = gpm;
            float gal = gpm / 60.0f * dt * timeScale;
            if (m_s.pay == PayKind::Prepaid && m_s.price > 0.0f)
                gal = std::min(gal, std::max(0.0f, (m_s.limit - m_s.sale) / m_s.price));
            const float room = std::max(0.0f, tank.capacity - tank.gallons);
            // The nozzle clicks off when the fuel reaches its tip, about 0.3 gal short of brim
            // full; topped off, it clicks again right at the brim.
            const float clickAt = m_s.full ? 0.0f : 0.3f;
            bool click = false;
            if (room - gal <= clickAt) {
                gal = std::max(0.0f, room - clickAt);
                click = true;
            }
            const float went = tanks.add(car->id, designOf(*car), m_s.grade, gal);
            m_s.gallons += went;
            m_s.sale = m_s.gallons * m_s.price;
            if (click || (m_s.pay == PayKind::Prepaid && m_s.sale >= m_s.limit - 0.005f)) {
                event(RefuelEvent::Kind::Shutoff, filler);
                m_s.full = m_s.full || click;
                m_s.latched = false;
                m_s.squeeze = -0.35f; // the trigger has to be let go and squeezed again
                m_s.message = click && room <= 0.31f && clickAt <= 0.0f ? "Tank full" : click ? "Click: full" : "Prepay reached";
            }
        } else if (!squeezing) {
            m_s.squeeze = 0.0f;
        } // (held after a click: nothing until the trigger is let go and squeezed again)
        if (in.back) {
            event(RefuelEvent::Kind::CapOn, filler);
            event(RefuelEvent::Kind::Hang, post);
            m_s.nozzleIn = m_s.capOff = false;
            m_s.latched = false;
            if (m_s.gallons <= 0.0f) {
                cancel();
                return;
            }
            m_s.stage = PumpStage::Receipt;
            m_s.pick = 0;
            finishSale(sim, places);
        }
        return;
    }
    case PumpStage::Receipt: {
        m_prompt = "N / M    E  Receipt: " + std::string(m_s.pick == 0 ? "No" : "Yes");
        m_s.pick = (m_s.pick + in.browse + 2) % 2;
        if (in.interact || fromPump > 3.5f || in.back || !onFoot) {
            if (in.interact && m_s.pick == 1)
                event(RefuelEvent::Kind::Receipt, stand);
            m_s = PumpSession{};
        }
        return;
    }
    default: m_s = PumpSession{}; return;
    }
}

void Refuel::finishSale(Simulation& sim, PlaceSystem& places)
{
    const FuelSite& site = sim.fuel().world().fuelSites()[size_t(m_s.site)];
    // To the cent, as the pump shows it.
    const float sale = std::round(m_s.sale * 100.0f) / 100.0f;
    char gal[32];
    std::snprintf(gal, sizeof gal, "%.3f gal", double(m_s.gallons));
    switch (m_s.pay) {
    case PayKind::Card:
        charge(places, sale);
        m_s.message = "Thank you. " + money(sale) + " charged.";
        break;
    case PayKind::Prepaid: {
        const float change = std::max(0.0f, m_s.limit - sale);
        if (change >= 0.01f) {
            refund(places, change);
            m_s.message = "Change " + money(change) + " back at the counter.";
        } else {
            m_s.message = "Prepay used. Thank you.";
        }
        break;
    }
    case PayKind::CashAfter:
        m_owed += sale;
        m_owedSite = m_s.site;
        m_s.message = "Please pay inside: " + money(m_owed);
        break;
    }
    say(std::string(gal) + "  " + money(sale) + "  at " + site.name);
}

void Refuel::setLastCarFuel(Simulation& sim, float fraction)
{
    Car* c = sim.playerCar() ? const_cast<Car*>(sim.playerCar()) : lastCar(sim);
    if (!c)
        return;
    Tank& t = tanks.tank(c->id, designOf(*c));
    t.gallons = t.capacity * std::clamp(fraction, 0.0f, 1.0f);
    t.wrongFuel = 0.0f;
    t.knock = 0.0f;
}

void Refuel::save(std::ostream& out, const Simulation& sim) const
{
    (void)sim; // car ids change from session to session: tanks aren't saved yet (a new game's cars start 20-90 % full)
    out << "fuel_day " << m_day << ' ' << m_cents << '\n';
}

bool Refuel::loadLine(const std::string& line)
{
    if (line.rfind("fuel_day ", 0) == 0) {
        std::istringstream in(line.substr(9));
        in >> m_day >> m_cents;
        return true;
    }
    return false;
}

} // namespace sandbox::fuel
