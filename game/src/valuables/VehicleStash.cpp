#include "valuables/VehicleStash.h"

#include "CarModels.h"
#include "Cars.h"

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace sandbox::valuables {

namespace {

constexpr float kReach = 1.25f;    // from the trunk point to your feet, to open it
constexpr float kWalkOff = 2.4f;   // the lid shuts once you're this far away

glm::vec3 flat(glm::vec3 v)
{
    v.y = 0.0f;
    const float l = glm::length(v);
    return l > 1e-4f ? v / l : glm::vec3(0.0f, 0.0f, 1.0f);
}

} // namespace

VehicleStash::VehicleStash(LootSystem& loot, const std::vector<CarModelData>& models) : m_loot(loot), m_models(models) {}

void VehicleStash::noteDriven(const Car& car)
{
    if (car.model == carModelWithLivery(Livery::Armored))
        return; // its cash rides in the hold
    if (!isYours(car.id))
        m_yours.push_back(car.id);
    bool known = false;
    for (auto& [id, model] : m_carModels)
        if (id == car.id) {
            model = car.model;
            known = true;
        }
    if (!known)
        m_carModels.push_back({car.id, car.model});
}

bool VehicleStash::isYours(uint32_t carId) const
{
    return std::find(m_yours.begin(), m_yours.end(), carId) != m_yours.end();
}

bool VehicleStash::bigCar(uint32_t carId) const
{
    for (const auto& [id, model] : m_carModels)
        if (id == carId && model >= 0 && size_t(model) < m_models.size()) {
            const glm::vec3 h = m_models[size_t(model)].halfExtents;
            // Pickups, vans, SUVs and trucks: a long or a tall body.
            return h.z > 2.55f || h.y > 0.92f;
        }
    return false;
}

int VehicleStash::bagSlots(uint32_t carId) const { return bigCar(carId) ? 4 : 2; }
int VehicleStash::gunSlots(uint32_t carId) const { return bigCar(carId) ? 4 : 2; }

const Trunk* VehicleStash::trunk(uint32_t carId) const
{
    for (const Trunk& t : m_trunks)
        if (t.car == carId)
            return &t;
    return nullptr;
}

Trunk& VehicleStash::trunkFor(uint32_t carId)
{
    for (Trunk& t : m_trunks)
        if (t.car == carId)
            return t;
    m_trunks.push_back(Trunk{carId, {}, {}});
    return m_trunks.back();
}

glm::vec3 VehicleStash::trunkPoint(const Car& car) const
{
    const CarModelData& m = m_models[size_t(car.model)];
    const glm::quat r = car.current.rotation;
    // Behind the back bumper's middle, at waist height (the car frame's +z is forward).
    const glm::vec3 local(m.center.x, 0.0f, m.center.z - m.halfExtents.z - 0.45f);
    return car.current.position + r * local;
}

void VehicleStash::forget(uint32_t carId)
{
    m_trunks.erase(std::remove_if(m_trunks.begin(), m_trunks.end(), [&](const Trunk& t) { return t.car == carId; }), m_trunks.end());
    m_yours.erase(std::remove(m_yours.begin(), m_yours.end(), carId), m_yours.end());
    if (m_open == carId)
        m_open = 0;
}

void VehicleStash::reset()
{
    m_trunks.clear();
    m_yours.clear();
    m_carModels.clear();
    m_open = 0;
    m_rows.clear();
    m_message.clear();
}

void VehicleStash::say(const std::string& m)
{
    m_message = m;
    m_messageAge = 0.0f;
}

void VehicleStash::buildRows(const Car& car)
{
    m_rows.clear();
    const Trunk* t = trunk(car.id);
    const auto& carried = m_loot.bags();
    const int bags = t ? int(t->bags.size()) : 0, guns = t ? int(t->guns.size()) : 0;
    // The bag in hand goes in first (the list mirrors the trunk's own: stow, then take).
    for (int i = int(carried.size()) - 1; i >= 0; --i) {
        const StashBag& b = carried[size_t(i)];
        Row r{Row::Kind::StowBag, i, "Stow stash bag (" + money(m_loot.bagValue(b)) + ")", {}};
        r.detail = bags >= bagSlots(car.id) ? "The trunk's full" : (i == 0 ? "From your back" : "From your hand");
        m_rows.push_back(r);
    }
    for (int i = 0; i < bags; ++i) {
        const StashBag& b = t->bags[size_t(i)];
        Row r{Row::Kind::TakeBag, i, "Take stash bag (" + money(m_loot.bagValue(b)) + ")", {}};
        char d[64];
        std::snprintf(d, sizeof d, "%.0f%% full, %.1f kg", double(m_loot.bagFill(b) * 100.0f), double(m_loot.bagKg(b)));
        r.detail = d;
        m_rows.push_back(r);
    }
    if (ownedLongGuns)
        for (int w : ownedLongGuns()) {
            Row r{Row::Kind::StowGun, w, "Stow " + (gunName ? gunName(w) : std::string("long gun")), {}};
            r.detail = guns >= gunSlots(car.id) ? "No room for another" : "Into the gun rack";
            m_rows.push_back(r);
        }
    for (int i = 0; i < guns; ++i) {
        const StoredGun& g = t->guns[size_t(i)];
        Row r{Row::Kind::TakeGun, i, "Take " + (gunName ? gunName(g.weapon) : std::string("long gun")), {}};
        r.detail = std::to_string(g.rounds) + " rounds";
        m_rows.push_back(r);
    }
    m_rows.push_back(Row{Row::Kind::Close, -1, "Close", {}});
    char h[96];
    std::snprintf(h, sizeof h, "TRUNK   bags %d/%d   long guns %d/%d", bags, bagSlots(car.id), guns, gunSlots(car.id));
    m_header = h;
    m_selected = std::clamp(m_selected, 0, int(m_rows.size()) - 1);
}

void VehicleStash::choose(int row)
{
    if (row < 0 || row >= int(m_rows.size()) || m_open == 0)
        return;
    const Row r = m_rows[size_t(row)];
    Trunk& t = trunkFor(m_open);
    switch (r.kind) {
    case Row::Kind::StowBag: {
        if (int(t.bags.size()) >= bagSlots(m_open)) {
            say("The trunk's full");
            break;
        }
        // (A bag from the back has to come off first: the hand bag is the last carried.)
        std::vector<StashBag> held(m_loot.bags().begin(), m_loot.bags().end());
        if (r.index < 0 || r.index >= int(held.size()))
            break;
        StashBag out;
        std::vector<StashBag> keep;
        // Hand everything over, keep the others.
        while (m_loot.giveUpBag(out))
            keep.insert(keep.begin(), out);
        StashBag stowed = keep[size_t(r.index)];
        keep.erase(keep.begin() + r.index);
        for (StashBag& b : keep)
            m_loot.takeBag(b);
        say("Stowed a stash bag (" + money(m_loot.bagValue(stowed)) + ")");
        t.bags.push_back(std::move(stowed));
        break;
    }
    case Row::Kind::TakeBag: {
        if (r.index < 0 || r.index >= int(t.bags.size()))
            break;
        std::string why;
        if (!m_loot.takeBag(t.bags[size_t(r.index)], &why)) {
            say(why);
            break;
        }
        say("Took a stash bag (" + money(m_loot.bagValue(t.bags[size_t(r.index)])) + ")");
        t.bags.erase(t.bags.begin() + r.index);
        break;
    }
    case Row::Kind::StowGun: {
        if (int(t.guns.size()) >= gunSlots(m_open)) {
            say("No room for another long gun");
            break;
        }
        if (!takeGun)
            break;
        const int rounds = takeGun(r.index);
        t.guns.push_back({r.index, rounds});
        say("Stowed the " + (gunName ? gunName(r.index) : std::string("long gun")));
        break;
    }
    case Row::Kind::TakeGun: {
        if (r.index < 0 || r.index >= int(t.guns.size()) || !giveGun)
            break;
        const StoredGun g = t.guns[size_t(r.index)];
        t.guns.erase(t.guns.begin() + r.index);
        giveGun(g.weapon, g.rounds);
        say("Took the " + (gunName ? gunName(g.weapon) : std::string("long gun")));
        break;
    }
    case Row::Kind::Close:
        m_open = 0;
        break;
    }
}

void VehicleStash::update(float dt, const StashInput& in, const std::vector<Car*>& cars)
{
    m_messageAge += dt;
    m_prompt.clear();
    // Forget cars that are gone (nothing in them: a car with something stowed is kept).
    m_trunks.erase(std::remove_if(m_trunks.begin(), m_trunks.end(),
                                  [&](const Trunk& t) {
                                      return std::none_of(cars.begin(), cars.end(), [&](const Car* c) { return c->id == t.car; });
                                  }),
                   m_trunks.end());
    const Car* openCar = nullptr;
    for (const Car* c : cars)
        if (c->id == m_open)
            openCar = c;
    if (m_open != 0) {
        // Walk off (or drive off) and the lid comes down.
        if (!openCar || !in.onFoot || glm::length(in.feet - trunkPoint(*openCar)) > kWalkOff || openCar->driven) {
            m_open = 0;
            openCar = nullptr;
        }
    }
    if (openCar) {
        buildRows(*openCar);
        if (in.up)
            m_selected = (m_selected + int(m_rows.size()) - 1) % int(m_rows.size());
        if (in.down)
            m_selected = (m_selected + 1) % int(m_rows.size());
        if (in.use) {
            choose(m_selected);
            if (m_open)
                buildRows(*openCar);
        }
        return;
    }
    if (!in.onFoot)
        return;
    // A shut trunk of one of yours, close behind it and facing it.
    const Car* best = nullptr;
    float bestD = kReach;
    for (const Car* c : cars) {
        if (!isYours(c->id) || c->driven || size_t(c->model) >= m_models.size())
            continue;
        const glm::vec3 at = trunkPoint(*c);
        const float d = glm::length(glm::vec2(in.feet.x - at.x, in.feet.z - at.z));
        if (d > bestD || std::abs(in.feet.y - c->current.position.y) > 1.5f)
            continue;
        const glm::vec3 toCar = flat(c->current.position - in.feet);
        if (glm::dot(toCar, flat(in.facing)) < 0.3f)
            continue;
        best = c;
        bestD = d;
    }
    if (!best)
        return;
    const Trunk* t = trunk(best->id);
    const int n = t ? int(t->bags.size() + t->guns.size()) : 0;
    m_prompt = n ? "E  Open the trunk  (" + std::to_string(n) + (n == 1 ? " thing" : " things") + " in it)" : "E  Open the trunk";
    if (in.use) {
        m_open = best->id;
        m_selected = 0;
        buildRows(*best);
        // Whatever's in it keeps the car from being tidied away.
        for (Car* c : cars)
            if (c->id == best->id)
                c->keep = true;
    }
}

} // namespace sandbox::valuables
