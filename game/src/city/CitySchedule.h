#pragma once
// When and where Shy Town's city crews work: which blocks get their garbage
// picked up on which weekday, which side of which street is swept on which
// day, and where every house's garbage cart stands. All of it is worked out
// from the world plan (the same block always has the same day), so nothing
// needs saving and every part of the game agrees.
//
// Modelled on how Chicago's Department of Streets and Sanitation runs it:
//   * garbage: weekly, Monday to Friday, crews out from about 4:30 AM, one
//     driver and a laborer or two per truck, 95-gallon black carts. City
//     crews serve houses and two- to four-flats; bigger buildings and shops
//     pay private haulers (so downtown towers get no city carts);
//   * street sweeping: April to November, each side of a street on its own
//     day (two dates a month), orange "no parking" signs go up the day
//     before, $60 ticket, and cars still there get towed.
// Kaskaw has no seasons yet, so sweeping runs all year in the game.

#include "../World.h"

#include <cstdint>
#include <glm/vec2.hpp>
#include <vector>

namespace sandbox::city {

// ---- The calendar ----------------------------------------------------------------
// The game clock is game hours since the start (body::Body::clock: day 1, 8 AM = 8).
// Day 1 is a Monday.
inline int dayIndex(double clockHours) { return int(clockHours / 24.0); } // 0 = day 1
inline int weekday(double clockHours) { return dayIndex(clockHours) % 7; } // 0 Monday .. 6 Sunday
inline float hourOf(double clockHours)
{
    const double h = clockHours - 24.0 * double(dayIndex(clockHours));
    return float(h);
}
const char* weekdayName(int weekday);

// ---- Block faces ------------------------------------------------------------------
// One side of a city block: the block and which side (0 low Z, 1 high Z, 2 low X,
// 3 high X), the same numbering as ParkedSlot's face.
struct Face {
    int bx = 0, bz = 0, side = 0;
    bool operator==(const Face& o) const { return bx == o.bx && bz == o.bz && side == o.side; }
};
uint64_t faceKey(const Face& f);
uint64_t blockKey(int bx, int bz);

struct FaceGeometry {
    bool street = false;     // a city street runs along it (not a park edge, river or country road)
    glm::vec2 from{0.0f}, to{0.0f}; // the kerb, in the direction traffic in the near lane drives
    glm::vec2 out{0.0f};     // from the block toward the street
    glm::vec2 drive{0.0f};   // the way traffic in the lane next to the kerb goes (block on its right)
    float kerbToLane = 0.0f; // kerb to the middle of the near lane (metres)
    // A point in the near lane level with `along` metres from `from`.
    glm::vec2 lane(float along) const { return from + drive * along + out * kerbToLane; }
    glm::vec2 kerb(float along, float inset = 0.0f) const { return from + drive * along - out * inset; }
    float length() const;
};
FaceGeometry faceGeometry(const World& world, const Face& f);
// The block face whose kerb lane `p` is in (within `reach` metres of the kerb, on the road side). False if none.
bool faceAt(const World& world, glm::vec2 p, Face& out, float reach = 4.5f);

// ---- Garbage --------------------------------------------------------------------
// Does the city pick up this block's garbage (houses, two-flats)? Which weekday
// (0..4), and roughly when in the shift its truck gets there (hours, 5.5 .. 14).
bool cityPickup(const World& world, int bx, int bz);
int pickupWeekday(const World& world, int bx, int bz);
float pickupHour(const World& world, int bx, int bz);
constexpr float kShiftStart = 5.0f, kShiftEnd = 14.5f;

// A garbage cart: where it stands on collection day (at the kerb) and the
// rest of the week (beside the house).
struct CartSpot {
    uint64_t id = 0;
    glm::vec2 kerb{0.0f}, home{0.0f};
    float yaw = 0.0f;   // facing the street
    Face face;
    float along = 0.0f; // metres along the face from its start
    int lid = 0;        // which cart colour variant (0 black, 1 a faded one, 2 green: an old one)
};
void cartsForBlock(const World& world, int bx, int bz, std::vector<CartSpot>& out);

// ---- Street sweeping ------------------------------------------------------------
// Which day of the fortnight a face is swept (0..13, never a weekend), when the
// sweeper gets there (hours, 9 .. 14.5), and whether it's today.
int sweepDay(const World& world, const Face& f);
bool sweepToday(const World& world, const Face& f, double clockHours);
bool sweepTomorrow(const World& world, const Face& f, double clockHours);
float sweepHour(const World& world, const Face& f);
constexpr float kSweepFrom = 9.0f, kSweepTo = 15.0f; // the orange signs: no parking 9 AM - 3 PM

// The odd driver who didn't move their car for the sweeper (gets the ticket, maybe the tow).
bool scofflaw(uint64_t slotId);

// ---- Snow bans (winter S4b) --------------------------------------------------------
// Modelled on a big snowy city's two winter parking rules:
//   * the Winter Overnight Parking Ban: on its main arterials (Shy Town's mile
//     streets), no parking 3 AM - 7 AM from December 1 to April 1, snow or not,
//     so the plows can get to the kerb. Permanent signs; towed if you're there.
//   * the 2-Inch Snow Route Ban: on the arterials (mile and half-mile streets),
//     no parking any time once two inches of snow is on the street, until the
//     city lifts it after the plows have been through. Snow route signs.
// Breaking either: a ticket and a tow to the auto pound (tow fee and storage).
enum class SnowBan : uint8_t { None, Overnight, TwoInch };
bool overnightBanStreet(const World& world, const Face& f); // the mile arterials
bool snowRoute(const World& world, const Face& f);          // mile and half-mile arterials
bool overnightBanSeason(float dayOfYear);                   // Dec 1 .. Apr 1
constexpr float kBanFrom = 3.0f, kBanTo = 7.0f;             // the overnight ban's hours
constexpr int kSnowBanTicket = 60;
// Dibs: on side streets after a big snow, the people who dug their cars out keep
// the spot with whatever's to hand (a kitchen chair, a cone, a laundry basket)
// while they're out. Which spots, and what's in them (0 none, else 1..kDibsKinds).
constexpr int kDibsKinds = 7;
int dibsItem(uint64_t slotId, int day);

// ---- Potholes ---------------------------------------------------------------------
// Modelled on Chicago's Dept. of Transportation: potholes open up on side streets
// all year (worst after a freeze), residents report them to 311, and a crew with a
// hot-patch truck fills most of them three to six days later, on the day shift
// (7 AM to 3:30 PM). A filled one leaves a darker square of new asphalt; weeks
// later the road may break up again nearby.
struct Pothole {
    uint64_t id = 0;
    Face face;
    float along = 0.0f;     // metres along the face
    glm::vec2 at{0.0f};     // middle, in the near lane (where the right-hand wheels run)
    float radius = 0.35f;   // metres
    float depth = 0.06f;    // metres
    // Spring S9: a frost pothole, where the winter's freeze-thaw has loosened
    // the asphalt: it only breaks out while pothole season is past this
    // (0 = an all-year one; frost ones 0.05..1, so a hard March opens them all).
    float frost = 0.0f;
};
// Every pothole a block's faces can have: the all-year ones and, after the
// all-year ones, up to three frost ones a face (Shy Town fills ~1,000 a day
// at the March peak against ~150 in summer).
void potholesForBlock(const World& world, int bx, int bz, std::vector<Pothole>& out);
// Each pothole lives through cycles of kPotholeCycle days: it opens on openDay and the
// crew is due on fixDay at fixHour (absolute day indices, as dayIndex()).
constexpr int kPotholeCycle = 21;
struct PotholeTimes {
    int cycle = 0;
    int openDay = 0, fixDay = 0;
    float fixHour = 9.0f;
};
PotholeTimes potholeTimes(uint64_t id, double clockHours);
uint64_t potholeKey(uint64_t id, int cycle);
constexpr float kRoadShiftStart = 7.0f, kRoadShiftEnd = 15.5f;

// The city's prices.
constexpr int kStreetCleaningTicket = 60;
constexpr int kTowFee = 150;
constexpr int kStoragePerDay = 25;

} // namespace sandbox::city
