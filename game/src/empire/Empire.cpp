#include "empire/Empire.h"

#include "Cars.h"
#include "ShyTown.h"
#include "Simulation.h"
#include "empire/EmpireApps.h"
#include "map/MapPlaces.h"
#include "phone/Phone.h"
#include "places/PlaceCatalog.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>

namespace sandbox::empire {

namespace {

float flat(const glm::vec3& a, const glm::vec3& b) { return glm::length(glm::vec2(a.x - b.x, a.z - b.z)); }

} // namespace

Empire::Empire(const World& world)
    : m_world(world), m_props(std::make_unique<Properties>(world)), m_holdings(std::make_unique<Holdings>(*m_props))
{
    // Chased Bank's branches: the map draft's, plus the hand-built HQ in The Ring.
    for (const map::DraftPlace& d : map::draftPlaces())
        if (std::string(d.type) == "Bank" && std::string(d.name).rfind("Chased Bank", 0) == 0)
            m_branches.push_back({d.name, shytown::toWorld(d.map, world.origin())});
    const PlaceSite& hq = world.placeSite(PlaceId::ChasedBankHQ);
    if (hq.valid()) {
        const glm::vec2 c{(hq.x0 + hq.x1) * 0.5f, (hq.z0 + hq.z1) * 0.5f};
        bool have = false;
        for (Branch& b : m_branches)
            if (b.name == "Chased Bank HQ") {
                b.position = c;
                have = true;
            }
        if (!have)
            m_branches.push_back({"Chased Bank HQ", c});
    }
    m_zellout = makeZellout(*this);
    m_chased = makeChased(*this);
}

Empire::~Empire() = default;

phone::PhoneApp* Empire::zelloutApp() { return m_zellout.get(); }
phone::PhoneApp* Empire::chasedApp() { return m_chased.get(); }

void Empire::say(const std::string& text)
{
    m_message = text;
    m_messageAge = 0.0f;
}

float Empire::distanceTo(const Property& p) const { return flat(p.door, m_player); }

const Branch* Empire::nearestBranch(float* distance) const
{
    const Branch* best = nullptr;
    float bd = 1e30f;
    for (const Branch& b : m_branches) {
        const float d = glm::length(b.position - glm::vec2(m_player.x, m_player.z));
        if (d < bd) {
            bd = d;
            best = &b;
        }
    }
    if (distance)
        *distance = bd;
    return best;
}

bool Empire::atBranch() const
{
    float d = 0.0f;
    // A branch's map point is mid-building: the pavement out front is within ~45 m.
    return nearestBranch(&d) && d < 45.0f;
}

int Empire::kerbSlots(const Property& p) const { return std::min(p.carSlots, 4); }

void Empire::slot(const Property& p, int i, glm::vec3& at, float& yaw) const
{
    const int n = std::max(1, kerbSlots(p));
    const float off = (float(i) - float(n - 1) * 0.5f) * 6.4f;
    if (p.onStreet) {
        const glm::vec2 dir(std::sin(p.kerbYaw), std::cos(p.kerbYaw));
        const glm::vec2 c = glm::vec2(p.kerb.x, p.kerb.z) + dir * off;
        at = {c.x, m_world.groundHeight(c), c.y};
        yaw = p.kerbYaw;
    } else {
        // Out in the country: side by side on the yard, nose to the house.
        const glm::vec2 c = glm::vec2(p.door.x, p.door.z) + glm::vec2(off, 6.0f);
        at = {c.x, m_world.groundHeight(c), c.y};
        yaw = 3.14159265f;
    }
}

void Empire::signsNear(const glm::vec3& at, float reach, std::vector<Sign>& out) const
{
    for (const Property& p : m_props->all()) {
        if (p.rentWeek > 0 || classOf(p.kind) == Class::Racket)
            continue; // rentals and back-room deals don't put signs up
        if (flat(p.door, at) > reach)
            continue;
        const Holding& h = m_holdings->holding(p.id);
        const bool sold = h.owned && m_holdings->day() - h.since < 2;
        if (!sold && !m_holdings->listed(p.id))
            continue;
        // A step in from the pavement, facing the street.
        const glm::vec3 in(std::sin(p.doorYaw), 0.0f, std::cos(p.doorYaw));
        glm::vec3 pos = p.door + in * 1.6f;
        pos.y = m_world.groundHeight({pos.x, pos.z});
        out.push_back({pos, p.doorYaw + 3.14159265f, sold});
    }
}

void Empire::update(Simulation& sim, const EmpireInput& in, float dt)
{
    m_clock += dt;
    m_messageAge += dt;
    m_player = sim.playerCar() ? sim.playerCar()->current.position : sim.player().feet();
    m_holdings->advanceTo(sim.body().clock(), m_wallet);
    updatePrompt(sim, in);
    updateCars(sim);
}

void Empire::updatePrompt(Simulation& sim, const EmpireInput& in)
{
    m_prompt.clear();
    if (sim.playerCar() || !in.keyFree)
        return;
    const int id = m_props->nearest(m_player, 3.2f);
    if (id < 0)
        return;
    const Property& p = m_props->all()[size_t(id)];
    const Holding& h = m_holdings->holding(id);
    if (h.owned) {
        if (h.safe > 0) {
            m_prompt = "E  Collect " + money(h.safe) + (dirtyIncome(p.kind) ? " (dirty) " : " ") + "from the safe";
            if (in.interact) {
                const long long got = m_holdings->collect(id, m_wallet);
                say("Collected " + money(got) + (dirtyIncome(p.kind) ? " dirty. It's in the stash." : "."));
                if (onPersist)
                    onPersist();
            }
        } else if (isHome(p.kind)) {
            m_prompt = "E  Rest at " + p.name + " (saves the game)";
            if (in.interact && onRest)
                onRest(p);
        } else {
            m_prompt = p.name + ": yours. The safe is empty.";
        }
        return;
    }
    if (!m_holdings->listed(id)) {
        m_prompt = p.name + ": not on the market this week";
        return;
    }
    const bool rental = p.rentWeek > 0;
    const std::string price = rental ? money(p.rentWeek) + " a week" : money(p.price);
    if (m_confirmId == id && m_clock < m_confirmUntil) {
        m_prompt = "E again to " + std::string(rental ? "rent " : "buy ") + p.name + " for " + price;
        if (in.interact) {
            std::string why;
            const bool ok = m_holdings->buy(id, m_wallet, why);
            say(why);
            m_confirmId = -1;
            if (ok && onPersist)
                onPersist();
        }
        return;
    }
    m_prompt = "E  " + std::string(rental ? "Rent " : "Buy ") + p.name + "  " + price + "  (" + kindInfo(p.kind).name + ", " + p.area + ")";
    if (in.interact) {
        m_confirmId = id;
        m_confirmUntil = m_clock + 4.0f;
    }
}

void Empire::updateCars(Simulation& sim)
{
    CarSystem& cars = sim.cars();
    auto findCar = [&](uint32_t id) -> Car* {
        for (const auto& c : cars.cars())
            if (c->id == id)
                return c.get();
        return nullptr;
    };
    bool changed = false;
    const Car* driving = sim.playerCar();
    for (const Property& p : m_props->all()) {
        if (!m_holdings->owned(p.id) || p.carSlots <= 0)
            continue;
        const float dist = flat(p.door, m_player);
        if (dist > 180.0f)
            continue;
        std::vector<KeptCar>& kept = m_holdings->cars(p.id);
        // Driven off (or towed away by the city): no longer kept.
        for (size_t i = 0; i < kept.size();) {
            KeptCar& k = kept[i];
            if (k.carId) {
                const Car* car = findCar(k.carId);
                if (!car) {
                    k.carId = 0; // tidied away with Teo far off: it comes back when he does
                } else if (flat(car->current.position, k.position) > 3.5f) {
                    kept.erase(kept.begin() + std::ptrdiff_t(i));
                    changed = true;
                    continue;
                }
            }
            ++i;
        }
        // Kept cars stand at the kerb again when Teo comes near (the first few; the rest are inside).
        const int visible = kerbSlots(p);
        if (dist < 120.0f) {
            int shown = 0;
            for (KeptCar& k : kept) {
                if (shown >= visible)
                    break;
                ++shown;
                if (k.carId)
                    continue;
                // Something already standing there (a parked car the street put down): wait.
                bool blocked = false;
                for (const auto& c : cars.cars())
                    if (flat(c->current.position, k.position) < 2.6f)
                        blocked = true;
                if (blocked)
                    continue;
                if (Car* car = cars.spawn(k.model, k.paint, k.position + glm::vec3(0.0f, 0.15f, 0.0f), k.yaw))
                    k.carId = car->id;
            }
        }
        // A car Teo leaves standing in a free kerb spot is kept.
        if (dist < 40.0f && int(kept.size()) < p.carSlots) {
            for (int s = 0; s < visible; ++s) {
                glm::vec3 at;
                float yaw = 0.0f;
                slot(p, s, at, yaw);
                const bool taken = std::any_of(kept.begin(), kept.end(), [&](const KeptCar& k) { return flat(k.position, at) < 3.0f; });
                if (taken)
                    continue;
                for (const auto& c : cars.cars()) {
                    if (c.get() == driving || c->traffic || c->driven || c->slot != 0)
                        continue;
                    if (flat(c->current.position, at) > 3.0f || std::abs(c->current.position.y - at.y) > 2.0f)
                        continue;
                    if (glm::length(c->current.position - c->previous.position) > 0.01f)
                        continue; // still rolling
                    const bool already = std::any_of(kept.begin(), kept.end(), [&](const KeptCar& k) { return k.carId == c->id; });
                    if (already)
                        continue;
                    const glm::vec3 fwd = c->current.rotation * glm::vec3(0, 0, 1);
                    KeptCar k;
                    k.model = c->model;
                    k.paint = c->paintPick;
                    k.position = c->current.position;
                    k.yaw = std::atan2(fwd.x, fwd.z);
                    k.carId = c->id;
                    kept.push_back(k);
                    changed = true;
                    say("Car kept at " + p.name + " (" + std::to_string(kept.size()) + " of " + std::to_string(p.carSlots) + ").");
                    break;
                }
            }
        }
    }
    if (changed && onPersist)
        onPersist();
}

void Empire::shutdown(Simulation& sim)
{
    CarSystem& cars = sim.cars();
    for (const Property& p : m_props->all()) {
        if (!m_holdings->owned(p.id))
            continue;
        for (KeptCar& k : m_holdings->cars(p.id)) {
            if (!k.carId)
                continue;
            for (const auto& c : cars.cars())
                if (c->id == k.carId) {
                    cars.remove(c.get());
                    break;
                }
            k.carId = 0;
        }
    }
}

} // namespace sandbox::empire
