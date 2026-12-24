#pragma once
// Redline's easter egg: the time car, parked among the cars on a street by
// the river under the L in today's Shy Town. Nothing points to it. Sit at its wheel and the dash wakes: from then
// on the crime game has the time travel game's keypad, fuel and jump
// (TimeTravelGame), and the city it takes you to is old Shy Town:
//
//   * 1860 to 1871: the wooden city the Great Fire burnt (shytown::woodenCity);
//   * 1872 to 1959: the city of 1926, gaslight gone, streetcars on its streets;
//   * 1960 on: today's.
//
// It is the same car and the same jump as the time travel game's: nothing here
// knows which car it is beyond TimeTravelGame::carModel().

#include "World.h"
#include "timetravel/TimeCircuits.h"

#include <glm/vec3.hpp>

#include <cstdint>

namespace sandbox {
class Simulation;
}

namespace sandbox::timetravel {

constexpr int kShyTownFirstYear = 1860; // the keypad's earliest year in Shy Town

// The Shy Town a year gets (WorldSettings::year): 1871, 1926 or 0 for today's.
int shyTownEpoch(int year);
// The city a year gets in a town: Shy Town's own, or worldEpoch's (Springfield).
int epochFor(Town town, int year);

// Today, by the computer's calendar year, on the game's day of the year and hour.
Date todayAt(float dayOfYear, float hour);

// Where the car waits: parked at the kerb like any other car, on a street by
// the river near the city's middle, under the L's tracks where there are any.
// False in a world with no such street (Springfield).
bool hidingPlace(const World& world, glm::vec3& at, float& yaw);

class TimeCarEgg {
public:
    // Each frame of the crime game while the car sleeps. It is parked at the
    // hiding place once Teo comes near (again if it has gone). True on the
    // frame he sits at its wheel: carId is that car.
    bool update(Simulation& sim);
    uint32_t carId = 0;
    // A new world (or a new story): look again, park again.
    void reset() { m_looked = m_has = false; carId = 0; }

    static constexpr float kParkWithin = 220.0f; // metres from Teo

private:
    const World* m_world = nullptr;
    bool m_looked = false, m_has = false;
    glm::vec3 m_at{0.0f};
    float m_yaw = 0.0f;
};

} // namespace sandbox::timetravel
