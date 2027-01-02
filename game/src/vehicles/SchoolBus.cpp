// The one school bus Teo can have (vehicles/SchoolBus.h).

#include "vehicles/SchoolBus.h"

#include "CarModels.h"
#include "Cars.h"
#include "Simulation.h"
#include "World.h"
#include "buildings/MarinaGarage.h"
#include "city/CitySchedule.h"
#include "schools/ShutSchools.h"
#include "story/StoryState.h"

#include <glm/geometric.hpp>

namespace sandbox::vehicles {

namespace {

float flatLen(const glm::vec3& a, const glm::vec3& b) { return glm::length(glm::vec2(a.x - b.x, a.z - b.z)); }

Car* findCar(Simulation& sim, uint32_t id)
{
    if (!id)
        return nullptr;
    for (const auto& c : sim.cars().cars())
        if (c->id == id)
            return c.get();
    return nullptr;
}

// Take a car it spawned away (never the one Teo is in).
void drop(Simulation& sim, uint32_t id)
{
    if (Car* car = findCar(sim, id); car && car != sim.playerCar())
        sim.cars().remove(car);
}

int busModel() { return carModelWithLivery(Livery::SchoolBus); }

} // namespace

bool schoolBusWaits(double clock)
{
    if (!schools::schoolDay(city::weekday(clock)))
        return false;
    const float h = city::hourOf(clock);
    return (h >= 8.0f && h < 8.25f) || (h >= 15.75f && h < 16.0f);
}

bool schoolBusSpot(const World& world, glm::vec3& at, float& yaw)
{
    for (const SchoolSite& site : world.schoolSites()) {
        glm::vec2 c{0.0f};
        if (site.main && schools::busBay(world, site, c, yaw)) {
            at = {c.x, schools::siteGround(world), c.y};
            return true;
        }
    }
    return false;
}

void SchoolBusUnique::reset()
{
    m_wild = m_bay = m_out = 0;
}

bool SchoolBusUnique::update(Simulation& sim, story::StoryState& story, double clock, std::vector<std::string>& messages)
{
    const int model = busModel();
    if (model < 0)
        return false;
    const Car* driving = sim.playerCar();
    const glm::vec3 me = driving ? driving->current.position : sim.player().feet();
    // Forget buses that are gone (towed, tidied away, a load).
    if (m_wild && !findCar(sim, m_wild))
        m_wild = 0;
    if (m_bay && !findCar(sim, m_bay))
        m_bay = 0;
    if (m_out && !findCar(sim, m_out))
        m_out = 0;

    if (story.get(kSchoolBusKeptFlag) == 0) {
        glm::vec3 at{0.0f};
        float yaw = 0.0f;
        if (!m_wild && schoolBusWaits(clock) && schoolBusSpot(m_world, at, yaw) && flatLen(me, at) < kSpawnRange)
            if (Car* car = sim.spawnCar(model, 0u, at, yaw)) {
                car->keep = true; // (parked and empty: not traffic's to tidy away)
                m_wild = car->id;
            }
        if (!m_wild)
            return false;
        const Car* bus = findCar(sim, m_wild);
        const bool mine = driving && driving->id == m_wild;
        if (mine && !m_toldHow) {
            m_toldHow = true;
            messages.push_back("THE SCHOOL BUS: take it to Marina Towers' big-vehicle garage to keep it");
        }
        if (mine && buildings::inMarinaGarage(m_world, bus->current.position)) {
            story.set(kSchoolBusKeptFlag, 1);
            messages.push_back("THE SCHOOL BUS IS YOURS: it has its own bay down here");
            return true; // (stays the car you're in; taken up to its bay once you're out of it)
        }
        if (!mine && flatLen(me, bus->current.position) > kStayRange) {
            drop(sim, m_wild); // (back at the lane at the next start or end of a school day)
            m_wild = 0;
        }
        return false;
    }

    // Kept. The one delivered: once Teo is out of it, it's put in its bay.
    if (m_wild) {
        if (driving && driving->id == m_wild)
            return false;
        drop(sim, m_wild);
        m_wild = 0;
    }
    const int bayIndex = buildings::marinaGarageReserved(m_world, "school-bus");
    if (bayIndex < 0)
        return false;
    const buildings::GarageBay& bay = buildings::marinaGarageBays(m_world)[size_t(bayIndex)];
    if (m_out) {
        // Driven back into its own bay and left there: it's the one in the bay again.
        Car* bus = findCar(sim, m_out);
        if (bus && !bus->driven && flatLen(bus->current.position, bay.at) < 4.0f) {
            m_bay = m_out;
            m_out = 0;
        } else if (bus && bus != driving && flatLen(me, bus->current.position) > kStayRange) {
            drop(sim, m_out); // left somewhere: back in its bay next time
            m_out = 0;
        }
    }
    if (m_bay) {
        Car* bus = findCar(sim, m_bay);
        if (bus && flatLen(bus->current.position, bay.at) > 4.0f) {
            // Taken out for a drive. (It stays `keep`: the garage's keeper doesn't take it into another
            // bay, traffic doesn't tidy it away; left behind, it's back in its own bay next time.)
            m_out = m_bay;
            m_bay = 0;
        } else if (bus && !bus->driven && flatLen(me, bay.at) > kBayRange + 50.0f) {
            drop(sim, m_bay);
            m_bay = 0;
        }
    }
    // (Straight onto the bay's floor: a ray from above would find the plaza over it.)
    if (!m_bay && !m_out && flatLen(me, bay.at) < kBayRange)
        if (Car* car = sim.cars().spawn(model, 0u, bay.at + glm::vec3(0.0f, 0.05f, 0.0f), bay.yaw)) {
            car->keep = true;
            m_bay = car->id;
        }
    return false;
}

} // namespace sandbox::vehicles
