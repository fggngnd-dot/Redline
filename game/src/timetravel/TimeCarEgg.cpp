#include "timetravel/TimeCarEgg.h"

#include "Cars.h"
#include "ShyTown.h"
#include "Simulation.h"
#include "roads/RoadNetwork.h"
#include "timetravel/TimeCircuits.h"
#include "timetravel/TimeTravelGame.h"

#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>
#include <ctime>

namespace sandbox::timetravel {

int shyTownEpoch(int year)
{
    if (shytown::woodenCity(year))
        return 1871; // the city on the eve of the fire stands in for the 1860s
    if (year < kNuclearAge)
        return 1926; // the one city of brick, setts and streetcars between the fire and today's
    return 0;
}

int epochFor(Town town, int year)
{
    return town == Town::ShyTown ? shyTownEpoch(year) : worldEpoch(year);
}

Date todayAt(float dayOfYear, float hour)
{
    std::time_t now = std::time(nullptr);
    std::tm today{};
#if defined(_WIN32)
    localtime_s(&today, &now);
#else
    localtime_r(&now, &today);
#endif
    const int year = std::clamp(today.tm_year + 1900, kNuclearAge, kLastYear);
    return dateFromDayOfYear(year, dayOfYear, hour);
}

bool hidingPlace(const World& w, glm::vec3& at, float& yaw)
{
    if (w.springfield() || w.settlements().empty())
        return false;
    // The city's middle, as the game's first spawn finds it.
    glm::vec3 spawn, look;
    w.findSpawn(spawn, look);
    const int cbx = w.blockX(spawn.x), cbz = w.blockZ(spawn.z);
    const float rw = w.roadWidth(), pitch = w.pitch();
    const float kerbSide = rw * 0.5f - 1.25f; // where parked cars stand (Cars.cpp)
    float best = 1e30f;
    bool found = false;
    constexpr int kReach = 40; // blocks each way
    for (int bz = cbz - kReach; bz <= cbz + kReach; ++bz)
        for (int bx = cbx - kReach; bx <= cbx + kReach; ++bx) {
            // The kerb of a city street on the low-Z side of a block on the river.
            if (w.roadX(bx, bz) != RoadKind::Street || !w.isUrban(bx, bz) || !w.roadAlongX(bx, bz))
                continue;
            bool river = false;
            for (int k = -1; k <= 1 && !river; ++k)
                for (int j = -1; j <= 1 && !river; ++j)
                    river = w.blockKind(bx + k, bz + j) == BlockKind::River;
            if (!river)
                continue;
            const float cx = w.origin().x + float(bx) * pitch, cz = w.origin().y + float(bz) * pitch;
            const glm::vec2 p(cx + rw + 14.0f, cz + rw * 0.5f + kerbSide);
            bool clear = true; // not across the front of a hand-built place
            for (const PlaceSite& site : w.placeSites())
                clear = clear && !(site.valid() && p.x > site.x0 - 14.0f && p.x < site.x1 + 14.0f && p.y > site.z0 - 14.0f && p.y < site.z1 + 14.0f);
            if (!clear)
                continue;
            // Best of all in the shade of the L's tracks.
            const float d = glm::length(p - glm::vec2(spawn.x, spawn.z)) - (w.elX(bx, bz) ? 600.0f : 0.0f);
            if (d < best) {
                best = d;
                found = true;
                at = {p.x, w.settings().kerbHeight, p.y};
                yaw = glm::half_pi<float>(); // heading +X, as the parked cars on that side do
            }
        }
    return found;
}

bool TimeCarEgg::update(Simulation& sim)
{
    const World& w = sim.world();
    if (m_world != &w) {
        reset();
        m_world = &w;
    }
    if (w.settings().year != 0) // it sleeps in today's city only
        return false;
    if (!m_looked) {
        m_looked = true;
        m_has = hidingPlace(w, m_at, m_yaw);
        keepKerbClear(m_at, m_has ? 7.0f : 0.0f); // no parked car in its place
    }
    if (!m_has)
        return false;
    const glm::vec3 teo = sim.player().feet();
    Car* car = carId ? sim.cars().byId(carId) : nullptr;
    if (!car) {
        carId = 0;
        const glm::vec2 d(teo.x - m_at.x, teo.z - m_at.z);
        if (glm::dot(d, d) > kParkWithin * kParkWithin)
            return false;
        car = sim.spawnCar(TimeTravelGame::carModel(), 0, m_at, m_yaw);
        if (!car)
            return false;
        car->keep = true;
        carId = car->id;
    }
    return sim.playerCar() == car;
}

} // namespace sandbox::timetravel
