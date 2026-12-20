#pragma once
// What's on in Shy Town: the city's calendar of happenings that draw crowds out of
// doors (life/Life.h adds their visitors to the blocks round them; the phone's news
// and the map can list them). Fixed by the date, so every playthrough's year is the same:
//   * farmers markets, Wednesdays and Saturdays, May to October, 7 AM to 1 PM;
//   * block parties on summer weekends, noon till 10;
//   * the Kelly Green Day parade (the Saturday before March 17, when the river's dyed green);
//   * the Shy Town Marathon, the second Sunday of October;
//   * the Lakefront Air & Water Show, a mid-August weekend;
//   * the Holiday Lights parade, the Saturday before Thanksgiving, after dark;
//   * the holiday market at Millennial Park, late November to Christmas Eve.
#include <glm/vec2.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace sandbox::life {

enum class HappeningKind : uint8_t { FarmersMarket, BlockParty, Parade, Marathon, AirShow, HolidayMarket, Count };
const char* happeningKindName(HappeningKind k);

struct Happening {
    HappeningKind kind = HappeningKind::FarmersMarket;
    std::string name;                 // "Kelly Green Day Parade"
    float start = 0.0f, end = 0.0f;   // hours of the day
    std::vector<glm::ivec2> blocks;   // where (a route's blocks in order)
    float crowd = 0.0f;               // people per block at the busiest, on its blocks
    bool route = false;               // people line it (a parade, the marathon)
    bool on(float hour) const { return hour >= start && hour < end; }
};

} // namespace sandbox::life
