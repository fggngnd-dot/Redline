#include "customs/Customs.h"

#include "Cars.h"
#include "Simulation.h"
#include "places/PlaceSystem.h"
#include "services/Services.h"
#include "shops/Till.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox::customs {

namespace {

constexpr float kPi = 3.14159265f;
// A commercial roll-up door's motor lifts about a foot a second; a 14 ft door
// takes ~14 s. The game runs it about 3.5x quicker (still a visible roll).
constexpr float kDoorRate = 1.0f / 4.0f;
constexpr float kLiftRate = 1.0f / 3.5f;
constexpr float kRollTime = 3.5f;
constexpr float kRepairTime = 7.0f;
constexpr float kResprayTime = 6.0f;
constexpr float kApronReach = 3.6f; // how close to a bay's apron spot the car must stop
constexpr float kToast = 4.0f;

glm::vec3 toLinear(const glm::vec3& c) { return glm::pow(c, glm::vec3(2.2f)); }

float ease(float t)
{
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

} // namespace

const std::vector<PaintChip>& paintChart()
{
    // A body shop's chart: solids (single-stage urethane) and metallics (base coat
    // with flake under a clear coat cost more: more material, another coat).
    static const std::vector<PaintChip> chart = {
        {"Gloss Black", {0.03f, 0.03f, 0.035f}, false, 120000},
        {"Polar White", {0.92f, 0.92f, 0.9f}, false, 120000},
        {"Redline Red", {0.78f, 0.05f, 0.04f}, false, 125000},
        {"Taxi Yellow", {0.96f, 0.74f, 0.05f}, false, 120000},
        {"Racing Green", {0.05f, 0.24f, 0.13f}, false, 120000},
        {"Lake Blue", {0.08f, 0.3f, 0.62f}, false, 120000},
        {"Safety Orange", {0.95f, 0.36f, 0.04f}, false, 120000},
        {"Primer Grey", {0.42f, 0.42f, 0.41f}, false, 60000},
        {"Midnight Metallic", {0.04f, 0.06f, 0.14f}, true, 165000},
        {"Gunmetal", {0.2f, 0.21f, 0.23f}, true, 165000},
        {"Silver Frost", {0.68f, 0.69f, 0.7f}, true, 165000},
        {"Candy Apple", {0.55f, 0.02f, 0.04f}, true, 210000},
        {"Kessick Teal", {0.03f, 0.4f, 0.42f}, true, 175000},
        {"Champagne", {0.72f, 0.62f, 0.45f}, true, 170000},
        {"Plum Crazy", {0.32f, 0.06f, 0.36f}, true, 185000},
        {"Lime Rush", {0.4f, 0.75f, 0.06f}, true, 185000},
    };
    return chart;
}

void repairQuote(const Car& car, int& parts, int& labour)
{
    parts = labour = 0;
    int flats = 0, lost = 0;
    if (car.vehicle)
        for (int w = 0; w < 4; ++w) {
            lost += car.vehicle->wheelDetached(w) ? 1 : 0;
            flats += !car.vehicle->wheelDetached(w) && car.vehicle->flat(w) ? 1 : 0;
        }
    const float engine = car.vehicle ? 1.0f - car.vehicle->enginePower() : 0.0f;
    const int dents = int(car.dents.size());
    if (car.damage <= 0.001f && dents == 0 && flats == 0 && lost == 0 && engine < 0.01f)
        return;
    // A scuffed bumper is a few hundred dollars; a car folded up is most of its value. Body
    // shop money in Shy Town (2026): panels, glass and lamps are most of the bill.
    const float d = std::clamp(car.damage, 0.0f, 1.0f);
    parts = int(std::round((90.0f * float(std::min(dents, 40)) + 9500.0f * d * d + 1800.0f * d + 3200.0f * engine) / 5.0f)) * 500;
    parts += flats * 18500 + lost * 42000;
    // Labour: an hour to look it over, then by how much there is to pull, fit and blend
    // (about $85 an hour on a Chicago body shop floor).
    const float hours = 1.0f + 0.25f * float(std::min(dents, 40)) + 38.0f * d + 6.0f * engine + 0.5f * float(flats) + 1.5f * float(lost);
    labour = int(std::round(hours * 85.0f)) * 100;
}

RedlineCustoms::RedlineCustoms(const World& world)
    : m_world(world)
{
    for (const ModShopSite& s : world.modShops()) {
        m_layouts.push_back(garageLayout(s));
        m_bays.emplace_back(m_layouts.back().bays.size());
    }
}

void RedlineCustoms::say(const std::string& s)
{
    m_toast = s;
    m_toastTime = kToast;
}

Car* RedlineCustoms::car(Simulation& sim) const
{
    for (const auto& c : sim.cars().cars())
        if (c->id == m_carId)
            return c.get();
    return nullptr;
}

void RedlineCustoms::place(Simulation& sim, Car& c, const glm::vec3& local, float yawLocal)
{
    (void)sim;
    const ModShopSite& site = m_world.modShops()[size_t(m_site)];
    const glm::vec3 at = garageToWorld(m_world, site, local);
    const glm::quat rot = glm::angleAxis(site.yaw + yawLocal, glm::vec3(0.0f, 1.0f, 0.0f));
    c.vehicle->teleport(at, rot);
    c.current = {at, rot};
}

void RedlineCustoms::update(Simulation& sim, PlaceSystem& places, shops::Till& till, const CustomsInput& in, float dt)
{
    m_toastTime = std::max(0.0f, m_toastTime - dt);
    m_prompt.clear();
    const auto& sites = m_world.modShops();

    // Doors and lifts run toward where the shop wants them.
    for (size_t s = 0; s < m_bays.size(); ++s)
        for (size_t b = 0; b < m_bays[s].size(); ++b) {
            BayState& bay = m_bays[s][b];
            const bool ours = int(s) == m_site && int(b) == m_bay;
            const bool doorWanted = ours && (m_stage == CustomsStage::DoorUp || m_stage == CustomsStage::RollIn ||
                                             m_stage == CustomsStage::RollOut);
            const bool liftWanted = ours && m_stage == CustomsStage::Working && m_job == Job::Repair &&
                                    m_timer < m_workTime - 1.0f / kLiftRate;
            const glm::vec3 at = garageToWorld(m_world, sites[s], {m_layouts[s].bays[b].doorX, 2.0f, m_layouts[s].shellMax.z});
            const float door = std::clamp(bay.door + (doorWanted ? dt : -dt) * kDoorRate, 0.0f, 1.0f);
            if (door != bay.door && (bay.door == 0.0f || bay.door == 1.0f))
                m_events.push_back({CustomsEvent::Kind::DoorMotor, at});
            if (door == 0.0f && bay.door > 0.0f)
                m_events.push_back({CustomsEvent::Kind::DoorShut, at});
            bay.door = door;
            const float lift = std::clamp(bay.lift + (liftWanted ? dt : -dt) * kLiftRate, 0.0f, 1.0f);
            if (lift > bay.lift && bay.lift == 0.0f)
                m_events.push_back({CustomsEvent::Kind::LiftUp, at});
            if (lift < bay.lift && bay.lift == 1.0f)
                m_events.push_back({CustomsEvent::Kind::LiftDown, at});
            bay.lift = lift;
        }

    if (m_stage == CustomsStage::None) {
        const Car* c = sim.playerCar();
        if (!c || !c->vehicle)
            return;
        const glm::vec3 p = c->vehicle->state().position;
        for (size_t s = 0; s < sites.size(); ++s) {
            if (!onGarageLot(m_world, sites[s], p, 4.0f))
                continue;
            const glm::vec3 l = worldToGarage(m_world, sites[s], p);
            for (size_t b = 0; b < m_layouts[s].bays.size(); ++b) {
                const GarageBay& bay = m_layouts[s].bays[b];
                if (glm::length(glm::vec2(l.x - bay.apron.x, l.z - bay.apron.z)) > kApronReach || m_bays[s][b].car)
                    continue;
                if (std::abs(c->vehicle->state().forwardSpeed) > 2.0f) {
                    m_prompt = "Stop at the door";
                    return;
                }
                m_prompt = "E  Redline Customs";
                if (!in.interact)
                    return;
                if (sim.cars().coupledTo(*c)) {
                    say("A rig won't fit through a 12 ft door. Drop the trailer.");
                    m_events.push_back({CustomsEvent::Kind::Refused, p});
                    return;
                }
                if (sim.services().wanted().stars() > 0) {
                    say("They won't open the door with the police after you.");
                    m_events.push_back({CustomsEvent::Kind::Refused, p});
                    return;
                }
                m_site = int(s);
                m_bay = int(b);
                m_carId = c->id;
                m_bays[s][b].car = c->id;
                m_stage = CustomsStage::DoorUp;
                m_timer = 0.0f;
                m_ownPaint = c->paint.linear;
                m_ownMetallic = c->paint.metallic;
                // Ride height: where the body sits over the apron (the physics body's origin).
                m_ride = std::clamp(p.y - garageToWorld(m_world, sites[s], glm::vec3(0.0f)).y, 0.3f, 1.6f);
                return;
            }
        }
        return;
    }

    Car* c = car(sim);
    if (!c || !c->vehicle) {
        // The car's gone (blown up, towed): the shop shuts.
        if (m_site >= 0 && m_bay >= 0)
            m_bays[size_t(m_site)][size_t(m_bay)].car = 0;
        m_stage = CustomsStage::None;
        m_site = m_bay = -1;
        m_rows.clear();
        return;
    }
    const GarageLayout& L = m_layouts[size_t(m_site)];
    const GarageBay& bay = L.bays[size_t(m_bay)];
    BayState& bs = m_bays[size_t(m_site)][size_t(m_bay)];
    const float rideFloor = m_ride;
    m_timer += dt;
    switch (m_stage) {
    case CustomsStage::DoorUp: {
        // Hold the car where it stopped, lined up with the door.
        const glm::vec3 l = worldToGarage(m_world, m_world.modShops()[size_t(m_site)], c->vehicle->state().position);
        place(sim, *c, {bay.doorX, rideFloor, std::max(l.z, L.shellMax.z + 3.0f)}, kPi);
        if (bs.door >= 1.0f) {
            m_stage = CustomsStage::RollIn;
            m_timer = 0.0f;
        }
        break;
    }
    case CustomsStage::RollIn: {
        const float t = ease(m_timer / kRollTime);
        const glm::vec3 from{bay.doorX, rideFloor, bay.apron.z}, to{bay.doorX, rideFloor + 0.02f, bay.car.z};
        place(sim, *c, glm::mix(from, to, t), kPi);
        if (m_timer >= kRollTime) {
            m_stage = CustomsStage::DoorDown;
            m_timer = 0.0f;
        }
        break;
    }
    case CustomsStage::DoorDown:
        place(sim, *c, {bay.doorX, rideFloor + 0.02f, bay.car.z}, kPi);
        if (bs.door <= 0.0f)
            openMenu(sim);
        break;
    case CustomsStage::Menu: {
        place(sim, *c, {bay.doorX, rideFloor + 0.02f, bay.car.z}, kPi);
        const int n = int(m_rows.size());
        if (n > 0 && in.browse != 0) {
            m_pick = (m_pick + in.browse + n) % n;
            if (m_menu == Menu::Paint) {
                const PaintChip& chip = paintChart()[size_t(m_pick)];
                c->paint.linear = toLinear(chip.srgb);
                c->paint.metallic = chip.metallic;
            }
        }
        if (in.back) {
            if (m_menu == Menu::Paint) {
                c->paint.linear = m_ownPaint;
                c->paint.metallic = m_ownMetallic;
                m_menu = Menu::Main;
                m_pick = 1;
            } else {
                m_stage = CustomsStage::RollOut;
                m_timer = 0.0f;
            }
        } else if (in.interact && m_pick >= 0 && m_pick < n) {
            if (m_menu == Menu::Main) {
                if (m_pick == 0) {
                    int parts = 0, labour = 0;
                    repairQuote(*c, parts, labour);
                    if (parts + labour == 0) {
                        say("Nothing to fix.");
                    } else {
                        shops::Receipt r = shops::Till::ring({{"Body and mechanical parts", parts, 1, shops::TaxClass::General},
                                                              {"Labour", labour, 1, shops::TaxClass::TaxIncluded}});
                        if (!till.pay(places, r)) {
                            say("Not enough money for the repair (" + shops::cents(r.total) + ").");
                        } else {
                            m_events.push_back({CustomsEvent::Kind::Paid, c->vehicle->state().position});
                            m_job = Job::Repair;
                            m_workTime = kRepairTime;
                            m_stage = CustomsStage::Working;
                            m_timer = 0.0f;
                        }
                    }
                } else if (m_pick == 1) {
                    m_menu = Menu::Paint;
                    m_pick = 0;
                    const PaintChip& chip = paintChart()[0];
                    c->paint.linear = toLinear(chip.srgb);
                    c->paint.metallic = chip.metallic;
                } else {
                    m_stage = CustomsStage::RollOut;
                    m_timer = 0.0f;
                }
            } else {
                const PaintChip& chip = paintChart()[size_t(m_pick)];
                shops::Receipt r = shops::Till::ring({{std::string("Respray: ") + chip.name, chip.cents, 1, shops::TaxClass::General}});
                if (!till.pay(places, r)) {
                    say("Not enough money for the respray (" + shops::cents(r.total) + ").");
                } else {
                    m_events.push_back({CustomsEvent::Kind::Paid, c->vehicle->state().position});
                    m_job = Job::Respray;
                    m_jobChip = m_pick;
                    m_workTime = kResprayTime;
                    m_stage = CustomsStage::Working;
                    m_timer = 0.0f;
                }
            }
        }
        if (m_stage == CustomsStage::RollOut && m_menu == Menu::Main)
            m_rows.clear();
        break;
    }
    case CustomsStage::Working: {
        place(sim, *c, {bay.doorX, rideFloor + 0.02f + bs.lift * GarageLayout::kLiftRise, bay.car.z}, kPi);
        if (m_job == Job::Respray && int(m_timer * 3.0f) != int((m_timer - dt) * 3.0f))
            m_events.push_back({CustomsEvent::Kind::Spray, c->vehicle->state().position});
        if (m_job == Job::Repair && int(m_timer * 1.7f) != int((m_timer - dt) * 1.7f) && bs.lift > 0.9f)
            m_events.push_back({CustomsEvent::Kind::Impact, c->vehicle->state().position});
        if (m_timer >= m_workTime && bs.lift <= 0.0f)
            finishJob(sim);
        break;
    }
    case CustomsStage::RollOut: {
        // Door up, then the car rolls back out onto the apron, nose to the door.
        if (bs.door < 1.0f) {
            place(sim, *c, {bay.doorX, rideFloor + 0.02f, bay.car.z}, kPi);
            m_timer = 0.0f;
            break;
        }
        const float t = ease(m_timer / kRollTime);
        place(sim, *c, glm::mix(glm::vec3{bay.doorX, rideFloor + 0.02f, bay.car.z}, glm::vec3{bay.doorX, rideFloor, bay.apron.z}, t), kPi);
        if (m_timer >= kRollTime) {
            bs.car = 0;
            m_stage = CustomsStage::None;
            m_site = m_bay = -1;
            m_carId = 0;
            m_rows.clear();
            m_title.clear();
        }
        break;
    }
    default:
        break;
    }
    if (m_stage == CustomsStage::Menu)
        buildRows(sim, places, till);
}

bool RedlineCustoms::takeIn(Simulation& sim, int site, int bay)
{
    const Car* pc = sim.playerCar();
    if (!pc || !pc->vehicle || m_stage != CustomsStage::None || site < 0 || site >= int(m_layouts.size()))
        return false;
    bay = std::abs(bay) % int(m_layouts[size_t(site)].bays.size());
    if (m_bays[size_t(site)][size_t(bay)].car)
        return false;
    m_site = site;
    m_bay = bay;
    m_carId = pc->id;
    m_bays[size_t(site)][size_t(bay)].car = pc->id;
    m_ownPaint = pc->paint.linear;
    m_ownMetallic = pc->paint.metallic;
    m_ride = std::clamp(pc->vehicle->state().position.y - garageToWorld(m_world, m_world.modShops()[size_t(site)], glm::vec3(0.0f)).y, 0.3f, 1.6f);
    Car* c = car(sim);
    const GarageBay& b = m_layouts[size_t(site)].bays[size_t(bay)];
    place(sim, *c, {b.doorX, m_ride + 0.02f, b.car.z}, kPi);
    c->previous = c->current;
    openMenu(sim);
    return true;
}

void RedlineCustoms::openMenu(Simulation& sim)
{
    (void)sim;
    m_stage = CustomsStage::Menu;
    m_menu = Menu::Main;
    m_pick = 0;
    m_timer = 0.0f;
}

void RedlineCustoms::buildRows(const Simulation& sim, const PlaceSystem& places, const shops::Till& till)
{
    m_rows.clear();
    const Car* c = nullptr;
    for (const auto& k : sim.cars().cars())
        if (k->id == m_carId)
            c = k.get();
    if (!c)
        return;
    if (m_menu == Menu::Main) {
        m_title = "REDLINE CUSTOMS";
        int parts = 0, labour = 0;
        repairQuote(*c, parts, labour);
        if (parts + labour == 0) {
            m_rows.push_back({"Repair", "Nothing to fix", false});
        } else {
            const shops::Receipt r = shops::Till::ring(
                {{"Parts", parts, 1, shops::TaxClass::General}, {"Labour", labour, 1, shops::TaxClass::TaxIncluded}});
            m_rows.push_back({"Repair", shops::cents(r.total), till.canPay(places, r.total)});
        }
        m_rows.push_back({"Respray", "", true});
        m_rows.push_back({"Leave", "", true});
    } else {
        m_title = "RESPRAY";
        for (const PaintChip& chip : paintChart()) {
            const shops::Receipt r = shops::Till::ring({{chip.name, chip.cents, 1, shops::TaxClass::General}});
            const std::string name = chip.name;
            m_rows.push_back({name + (chip.metallic && name.find("Metallic") == std::string::npos ? "  (metallic)" : ""), shops::cents(r.total), till.canPay(places, r.total)});
        }
    }
}

void RedlineCustoms::finishJob(Simulation& sim)
{
    Car* c = car(sim);
    if (c && m_job == Job::Repair) {
        const glm::vec3 at = c->vehicle->state().position;
        const glm::quat rot = c->vehicle->state().rotation;
        sim.cars().repair(*c, at, rot);
        ++m_repairs;
        say("Good as new.");
    } else if (c && m_job == Job::Respray && m_jobChip >= 0) {
        const PaintChip& chip = paintChart()[size_t(m_jobChip)];
        c->paint.linear = toLinear(chip.srgb);
        c->paint.metallic = chip.metallic;
        m_ownPaint = c->paint.linear;
        m_ownMetallic = c->paint.metallic;
        ++m_resprays;
        say(std::string("Resprayed ") + chip.name + ".");
    }
    m_job = Job::None;
    m_jobChip = -1;
    m_stage = CustomsStage::Menu;
    m_menu = Menu::Main;
    m_pick = 0;
    m_timer = 0.0f;
}

bool RedlineCustoms::shopCamera(const World& world, glm::vec3& eye, glm::vec3& target) const
{
    if (m_stage == CustomsStage::None || m_stage == CustomsStage::DoorUp || m_site < 0)
        return false;
    const ModShopSite& site = world.modShops()[size_t(m_site)];
    const GarageLayout& L = m_layouts[size_t(m_site)];
    const GarageBay& bay = L.bays[size_t(m_bay)];
    const BayState& bs = m_bays[size_t(m_site)][size_t(m_bay)];
    if (m_stage == CustomsStage::RollIn || m_stage == CustomsStage::RollOut) {
        // From the apron's corner, watching the car go through the door.
        eye = garageToWorld(world, site, {bay.doorX + 4.5f, 2.6f, L.shellMax.z + 8.5f});
        target = garageToWorld(world, site, {bay.doorX, 1.0f, L.shellMax.z - 1.0f});
        return true;
    }
    // Inside, in the bay's front corner: the car three-quarter on, the lift and the back wall.
    const float side = bay.doorX + 2.6f < bay.x1 - 0.3f ? 1.0f : -1.0f;
    eye = garageToWorld(world, site, {bay.doorX + side * 2.7f, 2.3f + bs.lift * 0.8f, L.shellMax.z - 0.9f});
    target = garageToWorld(world, site, {bay.doorX, 0.8f + bs.lift * GarageLayout::kLiftRise, bay.car.z});
    return true;
}

} // namespace sandbox::customs
